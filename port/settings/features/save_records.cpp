// The records that go with a save (save_records.h): gathered, written as one pack, and read back with care.
#include "save_records.h"

#include "port/cardsave_pc.h"
#include "port/file_in_play.h"
#include "port/settings.h"
#include "../file_util.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace portrec {
namespace {

constexpr size_t kSlot = PORT_CARD_SLOT_SIZE, kGciHeader = 0x40, kMeta = PORT_CARD_META_SIZE;
constexpr char kMagic[9] = "PCRECPAK";
constexpr uint32_t kVersion = 1;
constexpr size_t kHead = 8 + 4 + 4 + 8;       // the magic, the version, the body's size and its checksum
constexpr size_t kMaxRecord = 256u << 10;     // (the records are a few KB)
constexpr size_t kMaxPicture = 16u << 20;
constexpr size_t kMaxOwnPack = 1024u << 20;   // (a whole backup of this device's, with every picture)
constexpr size_t kMaxRecords = 64, kMaxPictures = 2000; // a file's

const char* regionDir(char release) { return release == 'J' ? "JAP" : release == 'P' ? "EUR" : "USA"; }
std::string library(char release) {
  return std::string(portSettingsUserPath()) + "/Save files/" + regionDir(release);
}

uint64_t hashOf(const uint8_t* data, size_t size) {
  uint64_t h = 14695981039346656037ull;
  for (size_t i = 0; i < size; i++) {
    h = (h ^ data[i]) * 1099511628211ull;
  }
  return h;
}

bool isFile(const std::string& path) {
  SDL_PathInfo pi;
  return SDL_GetPathInfo(path.c_str(), &pi) && pi.type == SDL_PATHTYPE_FILE;
}

std::string valueOf(const std::string& text, const std::string& key) {
  const size_t at = ("\n" + text).find("\n" + key + "=");
  if (at == std::string::npos) {
    return {};
  }
  const size_t from = at + key.size() + 1, end = text.find_first_of("\r\n", from);
  return text.substr(from, end == std::string::npos ? std::string::npos : end - from);
}

// the file a record is read from: itself, or its backup when it is gone or was emptied (record_file.h); "" neither
std::string recordAt(const std::string& path) {
  SDL_PathInfo pi;
  const std::string backup = path + ".prev";
  if (SDL_GetPathInfo(path.c_str(), &pi) && pi.type == SDL_PATHTYPE_FILE && (pi.size != 0 || !isFile(backup))) {
    return path;
  }
  return isFile(backup) ? backup : std::string();
}

// a picture's file as the Scrapbook names it ("039_1_1.png", "shot_1.png") or its book: never a path, nor hidden
bool pictureName(const std::string& name) {
  return name == "book.txt" ||
         (name.size() > 4 && name.size() < 40 && name.ends_with(".png") &&
          name.find_first_not_of("0123456789abcdefghijklmnopqrstuvwxyz_-.") == std::string::npos && name[0] != '.' &&
          name.find("..") == std::string::npos);
}

// a record as this version has it: a text of a few KB, or a chapter replay's kept story by its first word
bool sound(const std::string& kept, const std::vector<uint8_t>& bytes) {
  if (kept.ends_with(".bin")) {
    uint32_t magic = 0;
    if (bytes.size() < sizeof(magic) || bytes.size() > kMaxRecord) {
      return false;
    }
    std::memcpy(&magic, bytes.data(), sizeof(magic));
    return magic == 0x50434331u || magic == 0x50434332u; // (chapters_aurora.c, which checks the rest as it reads it)
  }
  return bytes.size() <= kMaxRecord && std::find(bytes.begin(), bytes.end(), uint8_t(0)) == bytes.end();
}

const Record* known(const std::vector<Record>& all, const std::string& name) {
  for (const Record& r : all) {
    if (!r.folder && r.kept == name) {
      return &r;
    }
  }
  return nullptr;
}

std::vector<std::string> picturesIn(const std::string& dir) {
  std::vector<std::string> names;
  int count = 0;
  char** found = SDL_GlobDirectory(dir.c_str(), "*", 0, &count);
  for (int i = 0; found != nullptr && i < count; i++) {
    if (pictureName(found[i]) && isFile(dir + "/" + found[i])) {
      names.push_back(found[i]);
    }
  }
  SDL_free(found);
  return names;
}

// the player's name the records in a slot are under ("" when none says, or in another alphabet: the game's own encoding)
std::string recordsName(const std::vector<Record>& records) {
  for (const Record& r : records) {
    if (r.kept == "stats.txt" || r.kept == "stickers.txt" || r.kept == "achievements.txt") {
      const std::vector<uint8_t> bytes = portfile::readAll(r.path);
      const std::string name = valueOf(std::string(bytes.begin(), bytes.end()), "name");
      if (!name.empty()) {
        return std::all_of(name.begin(), name.end(), [](char c) { return c >= ' ' && c <= '~'; }) ? name : std::string();
      }
    }
  }
  return {};
}

bool keptIn(const std::vector<Record>& records, const std::string& entry) {
  return std::any_of(records.begin(), records.end(), [&](const Record& r) {
    return r.folder ? !picturesIn(entry + "/" + r.kept).empty() : isFile(entry + "/" + r.kept);
  });
}

struct Writer {
  std::vector<uint8_t> out;
  void num(uint64_t v, int bytes) {
    for (int i = 0; i < bytes; i++) {
      out.push_back(uint8_t(v >> (8 * i)));
    }
  }
  void text(const std::string& s) { // (names and ids: short)
    const size_t n = std::min<size_t>(s.size(), 255);
    num(n, 1);
    out.insert(out.end(), s.begin(), s.begin() + long(n));
  }
};

struct Reader {
  const uint8_t* at;
  size_t left;
  bool ok = true;
  uint64_t num(int bytes) {
    if (left < size_t(bytes)) {
      ok = false;
      return 0;
    }
    uint64_t v = 0;
    for (int i = 0; i < bytes; i++) {
      v |= uint64_t(at[i]) << (8 * i);
    }
    at += bytes;
    left -= size_t(bytes);
    return v;
  }
  std::string text() {
    const size_t n = size_t(num(1));
    if (!ok || left < n) {
      ok = false;
      return {};
    }
    const std::string s(reinterpret_cast<const char*>(at), n);
    at += n;
    left -= n;
    return s;
  }
};

} // namespace

std::vector<Record> list(char release, int file) {
  const std::string user = portSettingsUserPath(), game = std::string("G8M") + release + "01", n = std::to_string(file + 1);
  const std::string v = release == 'J' ? "jp" : release == 'P' ? "eu" : "us";
  return {
      {user + "/Achievements/" + game + "/file" + n + ".txt", "achievements.txt"},       // achievements_pc.c
      {user + "/Stats/" + game + "/file" + n + ".txt", "stats.txt"},                     // stats_pc.c
      {user + "/AreaMaps/" + game + "/file" + n + ".txt", "area_maps.txt"},              // area_maps_pc.c
      {user + "/AreaMaps/" + game + "/file" + n + ".saved.txt", "area_maps.saved.txt"},  // (as of the card's save)
      {user + "/Stickers/" + game + "/file" + n + ".txt", "stickers.txt"},               // sticker_pc.c
      {user + "/Recipes/" + game + "/file" + n + ".txt", "recipes.txt"},                 // pm64_food_pc.c
      {user + "/gameplus_" + v + "_file" + n + ".txt", "gameplus.txt"},                  // gameplus2_pc.c
      {user + "/journal_" + v + "_file" + n + ".txt", "journal.txt"},                    // journal_quests_aurora.c
      {user + "/chapter_replay_" + std::to_string(file) + ".bin", "chapter_replay.bin"}, // chapters_aurora.c
      {user + "/Album/" + game + "/file" + n + ".txt", "album.txt"},                     // album_aurora.c
      {user + "/Seals/" + game + "/file" + n + ".txt", "seals.txt"},                     // seals_aurora.c
      {user + "/TattleCounts/" + game + "/file" + n + ".txt", "tattle_counts.txt"},      // tlog_counts_pc.c
      {user + "/ShopLedger/" + game + "/file" + n + ".txt", "shop_ledger.txt"},          // shop_ledger_pc.c
      {user + "/Recap/" + game + "/file" + n + ".txt", "recap.txt"},                     // story_recap_aurora.c
      {user + "/Scrapbook/" + game + "/file" + n, "scrapbook", true},                    // scrapbook_aurora.c
      // (the one the card's save needs, while a newer one is in its place)
      {user + "/chapter_replay_" + std::to_string(file) + ".other.bin", "chapter_replay.other.bin"},
  };
}

bool validId(const std::string& id) {
  return !id.empty() && id.size() <= 24 &&
         std::all_of(id.begin(), id.end(), [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
}

std::string unnamedId(const uint8_t* image) {
  char id[32];
  std::snprintf(id, sizeof(id), "f0%016llx", static_cast<unsigned long long>(hashOf(image, kSlot)));
  return id;
}

const uint8_t* cardSave(const std::vector<uint8_t>& gci, int file, PortSaveInfo* info) {
  const uint8_t* save = nullptr;
  PortSaveInfo best;
  for (const int at : {file, file + 4}) {
    const size_t from = kGciHeader + kMeta + static_cast<size_t>(at) * kSlot;
    PortSaveInfo one;
    if (gci.size() >= from + kSlot && portSaveImageInfo(gci.data() + from, &one) &&
        (save == nullptr || (one.saveCount != best.saveCount ? one.saveCount > best.saveCount : one.saveTime > best.saveTime))) {
      save = gci.data() + from;
      best = one;
    }
  }
  if (info != nullptr && save != nullptr) {
    *info = best;
  }
  return save;
}

std::string arrivingPath(char release) { return library(release) + "/arriving.bin"; }

File match(const std::vector<uint8_t>& gci, int slot, const Pack* came) {
  File f;
  f.slot = slot;
  const uint8_t* image = cardSave(gci, slot);
  if (image == nullptr) {
    return f;
  }
  const char* extra = portCardImageExtra(image);
  f.id = extra != nullptr ? valueOf(extra, "id") : std::string();
  f.id = validId(f.id) ? f.id : unnamedId(image);
  f.image = hashOf(image, kSlot);
  const File* best = nullptr;
  int bestScore = 0;
  for (size_t i = 0; came != nullptr && i < came->files.size(); i++) {
    const File& c = came->files[i];
    // (that very save, then that file, then where it was: two of a card's files can have one id)
    const int score = c.id.empty() ? 0 : (c.image == f.image ? 4 : 0) + (c.id == f.id ? 2 : 0);
    if (score > 0 && score + (c.slot == slot) > bestScore) {
      bestScore = score + (c.slot == slot);
      best = &c;
    }
  }
  if (best != nullptr && best->has) {
    f.has = true;
    f.records = best->records;
  }
  return f;
}

Pack gather(char release, const std::vector<uint8_t>& gci, bool pictures) {
  if (release == PORT_GAME_ID[3]) {
    portFileRecordsFlush(); // (what the game holds in memory of them)
  }
  Pack pack, arriving;
  pack.release = release;
  bool read1 = false, read2 = false;
  const std::string owners = portfile::readKeptSoon(library(release) + "/record_owners.txt", read1);
  const std::string moving = portfile::readKeptSoon(library(release) + "/moving.txt", read2);
  // (what came for a release that hasn't started since is there still)
  bool read3 = false;
  const std::string waits = portfile::readKeptSoon(arrivingPath(release), read3);
  const bool waiting = read(reinterpret_cast<const uint8_t*>(waits.data()), waits.size(), arriving, true);
  for (int k = 0; k < 4; k++) {
    File f = match(gci, k, waiting ? &arriving : nullptr);
    PortSaveInfo info;
    if (f.id.empty() || f.has || cardSave(gci, k, &info) == nullptr) {
      pack.files.push_back(std::move(f));
      continue;
    }
    const std::vector<Record> records = list(release, k);
    const std::string entry = library(release) + "/" + f.id + "/slot";
    const std::string n = std::to_string(k + 1), owner = valueOf(owners, "file" + n);
    const bool nobody = owner.empty() && valueOf(owners, "nobody").find(n) != std::string::npos;
    const bool kept = keptIn(records, entry), moves = valueOf(moving, "file") == n;
    const bool comes = moves && valueOf(moving, "in") == f.id, leaves = moves && valueOf(moving, "out") == f.id;
    // (whose the slot's are, as a load tells it: save_files.cpp's slotHas and recordsLeaveAs)
    const std::string theirs = recordsName(records);
    const bool another = !theirs.empty() && info.name[0] != '\0' && theirs != info.name;
    const bool here = owner == f.id || (owner.empty() ? !nobody && !another : !kept && owner.rfind("c0", 0) != 0 && !another);
    const auto from = [&](const Record& r, const std::string& part) {
      const std::string own = part.empty() ? recordAt(r.path) : r.path + part, in = entry + "/" + r.kept + part;
      const std::string there = part.empty() ? recordAt(in) : in;
      if (comes) {
        const std::string coming = r.path + ".in" + part;
        return isFile(coming) ? coming : !there.empty() && isFile(there) ? there : isFile(r.path + ".gone") ? own : std::string();
      }
      return leaves ? (!own.empty() && isFile(own) ? own : there) : here ? own : there;
    };
    for (const Record& r : records) {
      std::vector<std::string> parts = {""};
      if (r.folder) {
        parts.clear();
        for (const std::string& dir : {r.path, r.path + ".in", entry + "/" + r.kept}) {
          for (const std::string& name : pictures ? picturesIn(dir) : std::vector<std::string>()) {
            if (std::find(parts.begin(), parts.end(), "/" + name) == parts.end()) {
              parts.push_back("/" + name);
            }
          }
        }
      }
      for (const std::string& part : parts) {
        const std::string path = from(r, part);
        std::vector<uint8_t> bytes = path.empty() ? std::vector<uint8_t>() : portfile::readAll(path);
        if (!bytes.empty() && (r.folder ? bytes.size() <= kMaxPicture : sound(r.kept, bytes))) {
          f.records[r.kept + part] = std::move(bytes);
        }
      }
    }
    f.has = !f.records.empty();
    pack.files.push_back(std::move(f));
  }
  return pack;
}

bool any(const Pack& pack) {
  return std::any_of(pack.files.begin(), pack.files.end(), [](const File& f) { return f.has; });
}

std::vector<uint8_t> write(const Pack& pack) {
  Writer body;
  body.num(uint8_t(pack.release), 1);
  body.num(pack.files.size(), 1);
  for (const File& f : pack.files) {
    body.num(uint64_t(f.slot), 1);
    body.text(f.id);
    body.num(f.image, 8);
    body.text(f.was);
    body.text(f.wasName);
    body.num(f.wasImage, 8);
    body.num(f.has, 1);
    body.num(f.records.size(), 2);
    for (const auto& [name, bytes] : f.records) {
      body.text(name);
      body.num(bytes.size(), 4);
      body.out.insert(body.out.end(), bytes.begin(), bytes.end());
    }
  }
  Writer all;
  all.out.assign(kMagic, kMagic + 8);
  all.num(kVersion, 4);
  all.num(body.out.size(), 4);
  all.num(hashOf(body.out.data(), body.out.size()), 8);
  all.out.insert(all.out.end(), body.out.begin(), body.out.end());
  return std::move(all.out);
}

bool read(const uint8_t* data, size_t size, Pack& pack, bool pictures) {
  pack = Pack{};
  if (size < kHead || std::memcmp(data, kMagic, 8) != 0) {
    return false;
  }
  Reader head{data + 8, kHead - 8};
  const uint64_t version = head.num(4), bodySize = head.num(4), sum = head.num(8);
  // (after the body: a card's blocks are whole, so there may be more)
  if (version != kVersion || bodySize > size - kHead || bodySize > (pictures ? kMaxOwnPack : kMaxPack) ||
      hashOf(data + kHead, size_t(bodySize)) != sum) {
    return false;
  }
  Reader r{data + kHead, size_t(bodySize)};
  Pack out;
  out.release = char(r.num(1));
  const size_t files = size_t(r.num(1));
  if (!r.ok || (out.release != 'J' && out.release != 'E' && out.release != 'P') || files > 4) {
    return false;
  }
  const std::vector<Record> names = list(out.release, 0);
  int slots = 0;
  for (size_t i = 0; i < files; i++) {
    File f;
    f.slot = int(r.num(1));
    f.id = r.text();
    f.image = r.num(8);
    f.was = r.text();
    f.wasName = r.text();
    f.wasImage = r.num(8);
    f.has = r.num(1) == 1;
    const size_t count = size_t(r.num(2));
    if (!r.ok || f.slot > 3 || (slots & (1 << f.slot)) != 0 || (!f.id.empty() && !validId(f.id)) ||
        (!f.was.empty() && !validId(f.was)) || count > (pictures ? kMaxPictures : kMaxRecords)) {
      return false;
    }
    slots |= 1 << f.slot;
    for (size_t k = 0; k < count; k++) {
      const std::string name = r.text();
      const size_t bytes = size_t(r.num(4));
      if (!r.ok || bytes > r.left) {
        return false;
      }
      const bool picture = pictures && name.rfind("scrapbook/", 0) == 0 && pictureName(name.substr(10)) && bytes <= kMaxPicture;
      // (one this version hasn't: a newer one's, left out)
      if (const Record* record = known(names, name); picture || record != nullptr) {
        std::vector<uint8_t> content(r.at, r.at + bytes);
        if (!picture && !sound(record->kept, content)) {
          return false;
        }
        f.records[name] = std::move(content);
      }
      r.at += bytes;
      r.left -= bytes;
    }
    f.has = f.has && !f.id.empty() && !f.records.empty();
    out.files.push_back(std::move(f));
  }
  pack = std::move(out);
  return true;
}

} // namespace portrec

const char* portSaveRecordsSaid(int came) {
  return came == PORT_RECORDS_CAME ? "Its achievements and visited places came along."
         : came == PORT_RECORDS_DAMAGED
             ? "The achievements and visited places in it are damaged and were left out. The save itself is fine."
             : "No achievements or visited places came with it. Those of a save it replaced are kept with that save's backup.";
}
