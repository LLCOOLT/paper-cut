// Archipelago's seed file chosen in the game (ap_seed_file.h, docs/ARCHIPELAGO.md).
//
// The file is the player's, from a room's host: untrusted. It is read whole only up to kFileMax, through
// portfile::readPicked (a phone picker's content:// URI too), written into <user>/archipelago/seeds as a copy
// (whole or not at all), and checked there with what the seed loader itself reads it with: Paper Cut's zip reader
// (portModsZipList / portModsReadZip, which checks a zip's directory against the file before reading) and its JSON
// parser. Nothing in it is run or unpacked: options.json and locations.json are read (each under a size cap, from
// the zip's directory, before a byte of it is inflated), and the copy is named as the next start's seed only when
// options.json is a seed's (a seed name, a player name and a slot). A refused file's copy is deleted.
#include "ap_seed_file.h"

#include "../file_util.h"
#include "../../archipelago/ttyd_ap.h"
#include "../../archipelago/ttyd_ap_options.h"
#include "port/json.h"
#include "port/mods.h"
#include "port/offscreen.h"
#include "port/settings.h"
#include "port/tr.h"

#include <SDL3/SDL.h>
#ifdef __APPLE__
#include <TargetConditionals.h>
#endif
#if defined(__APPLE__) && TARGET_OS_IPHONE
#include "port/ios_pc.h" // portIosPickedDone
#endif

#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <vector>

namespace port_ap_seed {
namespace {

using port_json::Json;

// A seed file is a few hundred KB (its placements, the enemy tables, a tracker); anything much bigger isn't one
constexpr uint64_t kFileMax = 16u * 1024 * 1024;
constexpr uint32_t kOptionsMax = 1u * 1024 * 1024;   // options.json, inflated
constexpr uint32_t kLocationsMax = 8u * 1024 * 1024; // locations.json, inflated
constexpr size_t kShownMax = 32;                     // a seed's or a player's name as shown

constexpr char kNotSeed[] = "That isn't an Archipelago seed (.apttyd).";
constexpr char kTooBig[] = "That file is too big for a seed.";
constexpr char kUnreadable[] = "That file couldn't be read.";
constexpr char kNoCopy[] = "The seed couldn't be copied to the user folder.";
constexpr char kNoPicker[] = "Couldn't open the file picker.";
constexpr char kLoaded[] = "Seed loaded.";

std::mutex& sLock = *new std::mutex; // (never destroyed: the picker's thread may answer at exit)
std::string& sPicked = *new std::string;   // the picker's answer (sLock)
std::string& sPickError = *new std::string; // its error, in the menu language (sLock)
std::atomic<bool> sPending{false};          // sPicked or sPickError set
std::atomic<bool> sPicking{false};          // a picker out
std::atomic<bool> sCopying{false};          // the copy and check running

// the copy's outcome (sLock), put in place by work()
struct Done {
  bool ready = false;
  const char* error = nullptr; // English, nullptr: loaded
  std::string dest;            // the copy, relative to the user folder
  Summary summary;
};
Done& sDone = *new Done;

std::string sOutcome;
std::string sDetail;
bool sError = false;
int sLoads = 0;
std::string sChosenPath; // chosen()'s cache key
Summary sChosen;

std::string userPath() { return portSettingsUserPath() != nullptr ? portSettingsUserPath() : "."; }

// a name from the file, safe in the game's text: printable ASCII and UTF-8 letters, no tag marks, short
std::string shown(const std::string& in) {
  std::string out;
  for (const char c : in) {
    const unsigned char u = static_cast<unsigned char>(c);
    if (u < 0x20 || u == 0x7F || c == '<' || c == '>' || c == '\\') continue;
    out += c;
  }
  if (out.size() > kShownMax) {
    size_t cut = kShownMax;
    while (cut > 0 && (static_cast<unsigned char>(out[cut]) & 0xC0) == 0x80) cut--; // (never inside a letter)
    out.resize(cut);
  }
  return out;
}

// a name for the copy's file: letters, digits, '-' and '_' only
std::string fileWord(const std::string& in, size_t max) {
  std::string out;
  for (const char c : in) {
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_') {
      out += c;
    } else if (!out.empty() && out.back() != '_') {
      out += '_';
    }
    if (out.size() >= max) break;
  }
  return out;
}

// a member's inflated size from the zip's directory (its path at the top, or under the one folder the reader skips)
bool memberSize(const std::vector<std::pair<std::string, uint32_t>>& files, const char* name, uint32_t& size) {
  const size_t n = std::strlen(name);
  for (const auto& [path, s] : files) {
    if (path == name || (path.size() > n && path[path.size() - n - 1] == '/' &&
                         path.compare(path.size() - n, n, name) == 0 && path.find('/') == path.size() - n - 1)) {
      size = s;
      return true;
    }
  }
  return false;
}

std::string optionValue(const TtydApOption& o, const Json& v) {
  if (v.type == Json::String) return shown(v.s);
  if (v.type == Json::Array) return std::to_string(v.items.size());
  if (v.type != Json::Number && v.type != Json::Bool) return std::string();
  const int n = v.type == Json::Bool ? int(v.b) : int(std::lround(v.n));
  switch (o.kind) {
  case TTYD_AP_OPT_TOGGLE:
    return n != 0 ? "On" : "Off"; // (English: translated where shown, on the page's thread)
  case TTYD_AP_OPT_CHOICE:
    for (int i = 0; i < o.choiceCount; i++) {
      const TtydApChoice& c = kTtydApChoices[o.firstChoice + i];
      if (c.value == n) {
        std::string name = c.name;
        for (char& ch : name) ch = ch == '_' ? ' ' : ch;
        return name;
      }
    }
    return std::to_string(n);
  default:
    return std::to_string(n);
  }
}

// The seed loader's own reads of a seed file (ttyd_ap.cpp's loadSeed): options.json (a seed's: its seed, its
// player and slot) and locations.json, each from the zip's directory, under its cap, before it is read
const char* check(const std::string& path, Summary& out) {
  out = Summary{};
  std::vector<std::pair<std::string, uint32_t>> files;
  std::string why;
  if (!portModsZipList(path, files, why)) {
    std::printf("[apseed] not a seed: %s\n", why.c_str());
    return kNotSeed;
  }
  uint32_t optionsSize = 0, locationsSize = 0;
  if (!memberSize(files, "options.json", optionsSize) || optionsSize > kOptionsMax) {
    std::printf("[apseed] not a seed: no options.json, or one too big (%u)\n", unsigned(optionsSize));
    return kNotSeed;
  }
  const bool hasLocations = memberSize(files, "locations.json", locationsSize);
  if (hasLocations && locationsSize > kLocationsMax) {
    std::printf("[apseed] not a seed: locations.json too big (%u)\n", unsigned(locationsSize));
    return kNotSeed;
  }
  std::vector<uint8_t> bytes;
  Json options;
  if (!portModsReadZip(path, "options.json", bytes) || !port_json::parseJson(bytes, options, why) ||
      options.type != Json::Object) {
    std::printf("[apseed] not a seed: options.json isn't a JSON object (%s)\n", why.c_str());
    return kNotSeed;
  }
  const Json* player = options.get("player");
  const std::string seedName = options.str("seed_name"), playerName = options.str("player_name");
  if (seedName.empty() || playerName.empty() || player == nullptr || player->type != Json::Number || player->n < 1 ||
      player->n > 65535) {
    std::printf("[apseed] not a seed: options.json has no seed_name, player_name or player\n");
    return kNotSeed;
  }
  out.seedName = shown(seedName);
  out.playerName = shown(playerName);
  out.slot = int(player->n);
  if (hasLocations) {
    Json locations;
    bytes.clear();
    if (!portModsReadZip(path, "locations.json", bytes) || !port_json::parseJson(bytes, locations, why) ||
        locations.type != Json::Object) {
      std::printf("[apseed] not a seed: locations.json isn't a JSON object (%s)\n", why.c_str());
      return kNotSeed;
    }
    for (const auto& [name, v] : locations.fields) out.places += v.items.size() >= 3 ? 1 : 0; // (as loadSeed takes them)
  }
  for (const TtydApOption& o : kTtydApOptions) {
    if (const Json* v = options.get(o.key)) {
      const std::string value = optionValue(o, *v);
      if (!value.empty()) out.options.emplace_back(o.display, value);
    }
  }
  out.ok = true;
  return nullptr;
}

// The picked file copied in and checked, on a thread of its own (a phone's content:// read, a slow card)
struct Job {
  std::string from;
};

int copyThread(void* user) {
  Job* job = static_cast<Job*>(user);
  Done done;
  done.ready = true;
  uint64_t size = 0;
  std::vector<uint8_t> bytes;
  const std::string folder = portfile::join(portfile::join(userPath(), "archipelago"), "seeds");
  const std::string checkPath = portfile::join(folder, "picked.apttyd.check");
  if (!portfile::pickedInfo(job->from, &size)) {
    done.error = kUnreadable;
  } else if (size > kFileMax) {
    done.error = kTooBig;
  } else if (!portfile::readPicked(job->from, kFileMax, bytes)) {
    done.error = bytes.size() > kFileMax ? kTooBig : kUnreadable;
  } else if (!SDL_CreateDirectory(folder.c_str()) || !portfile::writeAll(checkPath, bytes.data(), bytes.size())) {
    std::printf("[apseed] the copy failed: %s\n", SDL_GetError());
    done.error = kNoCopy;
  } else if ((done.error = check(checkPath, done.summary)) == nullptr) {
    // its own name, from what it is: the same seed and slot chosen again is the same file
    std::string name = fileWord(done.summary.seedName, 40);
    if (name.empty()) name = "seed";
    name += "_P" + std::to_string(done.summary.slot);
    const std::string who = fileWord(done.summary.playerName, 16);
    if (!who.empty()) name += "_" + who;
    name += ".apttyd";
    const std::string dest = portfile::join(folder, name);
    if (SDL_RenamePath(checkPath.c_str(), dest.c_str())) {
      done.dest = "archipelago/seeds/" + name;
    } else {
      std::printf("[apseed] the copy couldn't be named %s: %s\n", name.c_str(), SDL_GetError());
      done.error = kNoCopy;
    }
  }
  SDL_RemovePath(checkPath.c_str()); // (a refused file's copy, or one left over)
  std::printf("[apseed] %s: %s (%llu bytes)\n", done.error == nullptr ? "copied" : "refused", job->from.c_str(),
              (unsigned long long)size);
  std::fflush(stdout);
#if defined(__APPLE__) && TARGET_OS_IPHONE
  portIosPickedDone(job->from.c_str()); // (the picker's copy in tmp/: read, so gone)
#endif
  delete job;
  {
    std::lock_guard<std::mutex> lock(sLock);
    sDone = std::move(done);
  }
  sCopying = false;
  return 0;
}

void startCopy(const std::string& from) {
  sCopying = true;
  Job* job = new Job{from};
  if (SDL_Thread* t = SDL_CreateThread(copyThread, "ap seed copy", job)) {
    SDL_DetachThread(t);
  } else {
    copyThread(job); // (no thread: here, as small as a seed is)
  }
}

void SDLCALL picked(void*, const char* const* files, int) {
  std::lock_guard<std::mutex> lock(sLock);
  if (files == nullptr) { // (an error, not a cancel)
    char why[1024];
    portPickerError(why, sizeof(why), nullptr);
    sPickError = why;
    sPending = true;
  } else if (files[0] != nullptr) {
    sPicked = files[0];
    sPending = true;
  }
  sPicking = false;
}

// tests: $TTYD_AP_SEED_PICK answers the picker as the player would, each pick the next path (';' between)
bool testPick() {
  const char* want = SDL_getenv("TTYD_AP_SEED_PICK");
  if (want == nullptr || want[0] == '\0') return false;
  static size_t next = 0;
  std::string all = want, one;
  size_t at = 0;
  for (size_t i = 0; i <= next; i++) {
    const size_t semi = all.find(';', at);
    one = all.substr(at, semi == std::string::npos ? std::string::npos : semi - at);
    if (semi == std::string::npos) break; // (past the last: the last again)
    at = semi + 1;
  }
  next++;
  std::printf("[apseed] picker (TTYD_AP_SEED_PICK): %s\n", one.c_str());
  std::fflush(stdout);
  std::lock_guard<std::mutex> lock(sLock);
  sPicked = one;
  sPending = true;
  return true;
}

} // namespace

void pick() {
  if (busy()) return; // (one at a time: its answer comes)
  {
    std::lock_guard<std::mutex> lock(sLock);
    sOutcome.clear(); // (touched only on the page's thread, but cleared before the answer can come)
    sDetail.clear();
    sError = false;
  }
  if (testPick()) return;
  static SDL_DialogFileFilter kFilters[] = {{nullptr, "apttyd"}, {nullptr, "*"}};
  kFilters[0].name = portTr("Archipelago seed"); // (kept until the dialog answers)
  kFilters[1].name = portTr("All files");
  if (!portOffscreen()) sPicking = true; // (offscreen: not shown, never answered)
  std::printf("[apseed] the file picker\n");
  std::fflush(stdout);
  portShowOpenFileDialog(picked, nullptr, SDL_GetKeyboardFocus(), kFilters, 2, nullptr, false);
}

void work() {
  if (sPending) {
    std::string path, error;
    {
      std::lock_guard<std::mutex> lock(sLock);
      path.swap(sPicked);
      error.swap(sPickError);
      sPending = false;
    }
    if (!error.empty()) {
      sOutcome = kNoPicker;
      sDetail = error;
      sError = true;
    } else if (!path.empty() && !sCopying) {
      startCopy(path);
    }
  }
  Done done;
  {
    std::lock_guard<std::mutex> lock(sLock);
    if (!sDone.ready) return;
    done = std::move(sDone);
    sDone = Done{};
  }
  if (done.error != nullptr) {
    sOutcome = done.error;
    sError = true;
    return;
  }
  portApSetSeed(done.dest.c_str());
  sChosenPath = done.dest;
  sChosen = done.summary;
  sOutcome = kLoaded;
  sError = false;
  sLoads++;
  std::printf("[apseed] loaded: seed %s, %s (slot %d), %d places, %d options, for the next start: %s\n",
              sChosen.seedName.c_str(), sChosen.playerName.c_str(), sChosen.slot, sChosen.places,
              int(sChosen.options.size()), done.dest.c_str());
  std::fflush(stdout);
}

bool busy() { return sPicking || sCopying || sPending; }

const std::string& outcome() { return sOutcome; }

bool outcomeIsError() { return sError; }

const std::string& outcomeDetail() { return sDetail; }

int loads() { return sLoads; }

std::string resolve(const std::string& seed) {
  const bool absolute = seed.empty() || portfile::isSeparator(seed[0]) || (seed.size() > 1 && seed[1] == ':') ||
                        seed.find("://") != std::string::npos;
  return absolute ? seed : portfile::join(userPath(), seed);
}

const Summary& chosen() {
  const std::string path = portApSeedPath();
  if (path != sChosenPath) {
    sChosenPath = path;
    sChosen = Summary{};
    if (!path.empty()) check(resolve(path), sChosen); // (a seed named before: read once, never copied)
  }
  return sChosen;
}

void clear() {
  portApSetSeed("");
  sOutcome.clear();
  sDetail.clear();
  sError = false;
  std::printf("[apseed] cleared: no seed file for the next start\n");
  std::fflush(stdout);
}

} // namespace port_ap_seed
