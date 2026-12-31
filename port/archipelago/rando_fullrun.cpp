// The full-seed playthrough's planner (port/include/port/rando_fullrun.h; the game's side is
// port/src/common/rando_fullrun_pc.c, the runs tests/port/rando_fullrun.py): which place comes next, in an order
// the seed's logic allows, from what the file holds now. Paper Cut's open world plays by its own logic over the
// file's seed (the tracker's: ttyd_rando::track); an Archipelago file by the apworld's (the generator's
// kOpenWorld logic, the same rules) over the server's placements, with the items the server sent.
#include "port/rando_fullrun.h"
#include "port/rando_walk.h"
#include "port/mods.h"
#include "port/open_world.h"
#include "ap_client.h"
#include "ap_native_session.h"
#include "open_world_file.h"
#include "rando_gen.h"
#include "rando_needs.h"
#include "ttyd_ap.h"
#include "ttyd_ap_data.h"
#include "ttyd_rando_logic.h"

#include <algorithm>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <cstring>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace {

constexpr int kLocs = int(sizeof(kTtydApLocations) / sizeof(kTtydApLocations[0]));

struct Plan {
  bool ok = false, ap = false;
  ttyd_rando::Options o;
  std::vector<ttyd_rando::Placement> placements;
  std::string key; // what it was made for (the seed and its rules)
  std::vector<std::vector<int>> spheres; // the playthrough (ttyd_rando::playthrough)
} sPlan;

std::string keyOf(const ttyd_rando::Options& o) {
  char b[96];
  std::snprintf(b, sizeof(b), "|%u|%d|%d|%d|%d|%u|%u|%u", o.pools, o.goalStars, o.goalShines, o.pcLogic, o.logicLevel,
                o.tricks, o.extra, o.entrances);
  return o.seed + b;
}

int indexOf(int64_t id) {
  for (int i = 0; i < kLocs; i++) {
    if (kTtydApLocations[i].id == id) return i;
  }
  return -1;
}

// the file's seed, made again only when it changes
bool plan() {
  if (portOpenApFile()) {
    sPlan.ap = true;
    sPlan.o = ttyd_rando::Options();
    sPlan.o.logic = ttyd_rando::kOpenWorld;
    sPlan.placements.clear();
    for (int i = 0; i < kLocs; i++) {
      int64_t item = 0;
      int player = 0;
      if (kTtydApLocations[i].name[0] != '\0' && port_ap_native::sessionPlacement(kTtydApLocations[i].id, item, player)) {
        // (another world's item counts for nothing here: the logic is this slot's)
        const port_ap::Client* c = port_ap_native::sessionClient();
        sPlan.placements.push_back({i, c == nullptr || player == c->slot() ? item : 0, true});
      }
    }
    sPlan.ok = !sPlan.placements.empty();
    return sPlan.ok;
  }
  ttyd_rando::Options o;
  if (!portOpenFileOptions(o)) return false;
  const std::string key = keyOf(o);
  if (sPlan.ok && !sPlan.ap && sPlan.key == key) return true;
  sPlan = Plan();
  sPlan.key = key;
  sPlan.o = o;
  const ttyd_rando::Result r = ttyd_rando::generate(o);
  sPlan.ok = r.ok;
  sPlan.placements = r.placements;
  if (!r.ok) std::printf("[fullrun] the file's seed can't be made: %s\n", r.error.c_str());
  return sPlan.ok;
}

// what the file holds and has found, as the logic counts them
void state(std::vector<int64_t>& held, std::vector<int>& found) {
  if (!sPlan.ap) {
    portOpenFileState(sPlan.placements, held, found);
    return;
  }
  held = port_ap_native::sessionReceived();
  found.clear();
  const std::set<int64_t>& checked = port_ap_native::sessionChecked();
  for (int i = 0; i < kLocs; i++) {
    if (checked.count(kTtydApLocations[i].id)) found.push_back(i);
  }
  // (what a place outside the slot's shuffle gave, a dish cooked: the server never sends it, the logic counts it:
  // Meteor Meal, Zess Dynamite and two more read out of logic at the end of ap_crystalstars)
  std::set<int> placed;
  for (const ttyd_rando::Placement& p : sPlan.placements) placed.insert(p.location);
  for (const TtydRandoLocation& l : kTtydRandoLocations) {
    const int i = indexOf(l.id);
    if (i < 0 || placed.count(i) || l.vanilla == 0) continue;
    const TtydApLocation& a = kTtydApLocations[i];
    if (a.gswOffset != 0 && portOpenPlaceFound(a.gswType, a.gswOffset, a.gswValue)) {
      held.push_back(l.vanilla);
      if (!checked.count(l.id)) found.push_back(i);
    }
  }
}

std::vector<char> sSkip(size_t(kLocs), 0);
bool sReachableOnly = false; // (the real playthrough: portFullrunReachableOnly)
int sReachable = -1; // the last place offered: the logic reaches it from what the file holds (1), not (0)
std::string sText;

} // namespace

// The story chain's segments (tests/port/full_run/NN_*.txt, $TTYD_FULLRUN_SEGMENTS): each one's first room (and way
// in), the story it starts at and ends at, its first partner out; read once
struct Checkpoint {
  int story;       // a press_until_story's value
  std::string map; // the room Mario is in then (the last room its steps went to)
};
struct Segment {
  std::string path, map, bero;
  int start = -1, end = -1, partner = 0;
  std::vector<Checkpoint> marks; // where it can be taken up partway
};
static std::vector<Segment> sSegments;
static std::set<std::string> sSegmentsFailed;
static bool sSegmentsRead;
static std::string sSegmentNow;

static int field(const std::string& line, const char* key) {
  const size_t at = line.find(key);
  return at == std::string::npos ? -1 : std::atoi(line.c_str() + at + std::strlen(key));
}

static void readSegments() {
  if (sSegmentsRead) return;
  sSegmentsRead = true;
  const char* dirs = std::getenv("TTYD_FULLRUN_SEGMENTS");
  if (dirs == nullptr || !dirs[0]) return;
  std::error_code ec;
  std::vector<std::string> files;
  // (';' between directories: the story chain's, then the walk's own for an open world's starts the chain lacks)
  for (std::string rest = dirs; !rest.empty();) {
    const size_t semi = rest.find(';');
    const std::string dir = rest.substr(0, semi);
    rest = semi == std::string::npos ? "" : rest.substr(semi + 1);
    for (const auto& e : std::filesystem::directory_iterator(dir, ec)) {
      if (e.path().extension() == ".txt") files.push_back(e.path().string());
    }
  }
  std::sort(files.begin(), files.end());
  // the room each story step of the chain's own run was in (tools/port/rando_legs.py: <segment> <story> <room>): the
  // steps alone don't say which room a door led to
  std::map<std::string, std::vector<Checkpoint>> ran;
  if (const char* legs = std::getenv("TTYD_RWALK_LEGS")) {
    if (FILE* fp = std::fopen((std::string(legs) + "/story_rooms.txt").c_str(), "r")) {
      char buf[256], name[96], room[32];
      int story;
      while (std::fgets(buf, sizeof(buf), fp) != nullptr) {
        if (buf[0] != '#' && std::sscanf(buf, "%95s %d %31s", name, &story, room) == 3) ran[name].push_back({story, room});
      }
      std::fclose(fp);
    }
  }
  for (const std::string& f : files) {
    FILE* fp = std::fopen(f.c_str(), "r");
    if (fp == nullptr) continue;
    Segment seg;
    seg.path = f;
    char buf[512];
    std::string room;
    for (int n = 0; std::fgets(buf, sizeof(buf), fp) != nullptr; n++) {
      const std::string line(buf);
      char cmd[48] = {}, a1[48] = {}, a2[48] = {};
      if (line[0] != '#' && std::sscanf(buf, "%47s %47s %47s", cmd, a1, a2) >= 2) {
        if ((std::strcmp(cmd, "press_until_map") == 0 && a2[0]) ) room = a2;
        else if (std::strcmp(cmd, "wait_map") == 0) room = a1;
        else if (std::strcmp(cmd, "press_until_story") == 0 && a2[0] && !room.empty()) {
          seg.marks.push_back({std::atoi(a2), room});
        }
      }
      if (line.rfind("#start ", 0) == 0) {
        seg.start = field(line, "story=");
        const size_t m = line.find("map=");
        if (m != std::string::npos) {
          std::string v = line.substr(m + 4, line.find_first_of(" \r\n", m + 4) - (m + 4));
          const size_t comma = v.find(',');
          seg.map = v.substr(0, comma);
          if (comma != std::string::npos) seg.bero = v.substr(comma + 1);
        }
        seg.partner = field(line, "party=");
      } else if (line.rfind("#mark ", 0) == 0) {
        // (#mark story=N map=M: the step waiting for story N leaves Mario in M, a room no step before it names)
        const size_t m = line.find("map=");
        if (m != std::string::npos) {
          seg.marks.push_back({field(line, "story="), line.substr(m + 4, line.find_first_of(" \r\n", m + 4) - (m + 4))});
        }
      } else if (line.rfind("#end ", 0) == 0) {
        seg.end = field(line, "story=");
      }
    }
    std::fclose(fp);
    const auto known = ran.find(std::filesystem::path(f).stem().string());
    if (known != ran.end()) {
      for (const Checkpoint& c : known->second) {
        bool had = false;
        for (Checkpoint& m : seg.marks) {
          if (m.story == c.story) m.map = c.map, had = true;
        }
        if (!had) seg.marks.push_back(c);
      }
    }
    if (seg.start >= 0 && seg.end >= seg.start && !seg.map.empty()) sSegments.push_back(seg);
  }
  std::printf("[fullrun] the story chain: %d segments\n", int(sSegments.size()));
}

extern "C" {

int portFullrunPlan(void) { return plan() ? 1 : 0; }

const char* portRandoWalkLead(const char* room, const char* bero, const char* to) {
  // (the sewers' chapter pipes, open_world_pc.c's kGates, then the room doors and the ways between areas)
  static const struct { const char *room, *to; } kPipes[] = {
      {"tik_02", "hei_00"}, {"tik_03", "win_06"}, {"tik_08", "usu_00"}, {"tik_07", "bom_00"}};
  if (!plan() || sPlan.ap || room == nullptr || bero == nullptr || to == nullptr) return nullptr;
  if (sPlan.o.entrances & ttyd_rando::kEntranceGates) {
    for (int g = 0; g < 4; g++) {
      if (std::strcmp(room, kPipes[g].room) == 0 && std::strcmp(to, kPipes[g].to) == 0) {
        return kPipes[ttyd_rando::gateTarget(sPlan.o, g)].to;
      }
      if (std::strcmp(room, kPipes[g].to) == 0 && std::strcmp(to, kPipes[g].room) == 0) {
        for (int from = 0; from < 4; from++) {
          if (ttyd_rando::gateTarget(sPlan.o, from) == g) return kPipes[from].room;
        }
      }
    }
  }
  if (sPlan.o.entrances & (ttyd_rando::kEntranceRooms | ttyd_rando::kEntranceMix)) {
    static std::string madeFor;
    static std::vector<int> targets;
    if (madeFor != sPlan.key) {
      madeFor = sPlan.key;
      targets = ttyd_rando::doorTargets(sPlan.o);
    }
    const std::vector<ttyd_rando::DoorHalf>& halves = ttyd_rando::doorHalves();
    for (size_t h = 0; h < halves.size() && h < targets.size(); h++) {
      if (std::strcmp(halves[h].map, room) == 0 && std::strcmp(halves[h].bero, bero) == 0) {
        return halves[size_t(targets[h])].map;
      }
    }
  }
  return nullptr;
}

void portFullrunReachableOnly(int on) { sReachableOnly = on != 0; }

int portRandoWalkNeeds(int gameItem) {
  if (gameItem < 0) return 1; // (a partner)
  if (gameItem == 0) return 0;
  for (const TtydRandoItem& it : kTtydRandoItems) {
    if (it.id != 0 && ttyd_rando::partnerOf(it.id) == 0 && ttyd_rando::gameItemOf(it.id) == gameItem) return 1;
  }
  return 0;
}

// a trouble's place (its reward, the things it hands Mario): the logic counts nothing on troubles and puts nothing the
// seed needs there, so track() never calls one reachable, while playthrough() lists them (Options::kExtraTroubles)
static bool isTrouble(int location) {
  static std::vector<char> is;
  if (is.empty()) {
    is.assign(size_t(kLocs), 0);
    for (const TtydRandoLocation& l : kTtydRandoLocations) {
      const int i = (l.tags & RANDO_TAG_TROUBLE) ? indexOf(l.id) : -1;
      if (i >= 0) is[size_t(i)] = 1;
    }
  }
  return location >= 0 && location < kLocs && is[size_t(location)] != 0;
}

const char* portRandoWalkReadable(const char* path) {
  static std::string out;
  out = path;
#ifdef _WIN32
  FILE* in = std::fopen(path, "rb");
  if (in == nullptr) return out.c_str();
  std::string text;
  char buf[4096];
  size_t n;
  while ((n = std::fread(buf, 1, sizeof(buf), in)) > 0) text.append(buf, n);
  std::fclose(in);
  const int wide = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), int(text.size()), nullptr, 0);
  if (wide <= 0) return out.c_str(); // (Shift-JIS already)
  std::wstring w(size_t(wide), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), w.data(), wide);
  const int sj = WideCharToMultiByte(932, 0, w.data(), wide, nullptr, 0, nullptr, nullptr);
  std::string bytes(size_t(sj), '\0');
  WideCharToMultiByte(932, 0, w.data(), wide, bytes.data(), sj, nullptr, nullptr);
  const char* tmp = std::getenv("TEMP");
  const std::string copy = std::string(tmp != nullptr ? tmp : ".") + "/ttyd_rwalk_leg_" +
                           std::to_string(GetCurrentProcessId()) + ".txt";
  if (FILE* o = std::fopen(copy.c_str(), "wb")) {
    std::fwrite(bytes.data(), 1, bytes.size(), o);
    std::fclose(o);
    out = copy;
  }
#endif
  return out.c_str();
}

int portRandoLedger(short* counts, short* partners) {
  if (!plan() || sPlan.ap) return 0;
  static std::string made;
  static std::vector<int> items; // each place's needed item (0: none)
  if (items.empty() || made != sPlan.key) {
    made = sPlan.key;
    items.assign(size_t(kLocs), 0);
    for (int i = 0; i < kLocs; i++) {
      const TtydApLocation& l = kTtydApLocations[i];
      if (l.name[0] == '\0' || l.gswOffset == 0) continue;
      const int item = portFullrunGameItem(i);
      if (portRandoWalkNeeds(item)) items[size_t(i)] = item;
    }
  }
  std::memset(counts, 0, 0x200 * sizeof(short));
  std::memset(partners, 0, 8 * sizeof(short));
  for (int i = 0; i < kLocs; i++) {
    const int item = items[size_t(i)];
    if (item == 0 || !portFullrunDone(i)) continue;
    if (item < 0) {
      if (item > -8) partners[-item]++;
    } else if (item < 0x200) {
      counts[item]++;
    }
  }
  return 1;
}

// $TTYD_FULLRUN_ONLY "id,id,...": only these places are walked (their Archipelago location ids), and no goal after
int portFullrunOnly(void) {
  static const char* only = std::getenv("TTYD_FULLRUN_ONLY");
  return only != nullptr && only[0] != '\0' ? 1 : 0;
}
static bool walked(int loc) {
  if (!portFullrunOnly()) return true;
  for (const char* p = std::getenv("TTYD_FULLRUN_ONLY"); *p != '\0';) {
    char* end;
    if (std::strtoll(p, &end, 10) == kTtydApLocations[loc].id) return true;
    if (*end != ',') break;
    p = end + 1;
  }
  return false;
}

int portFullrunNext(const char* room, int* reachableOut, int* leftOut) {
  if (!plan()) return -3;
  std::set<int> inReach;
  if (sReachableOnly) {
    std::vector<int64_t> h;
    std::vector<int> f;
    state(h, f);
    std::vector<ttyd_rando::Placement> every = sPlan.placements;
    for (ttyd_rando::Placement& p : every) p.shuffled = true;
    for (const std::vector<int>& sp : sPlan.spheres) {
      for (int loc : sp) {
        if (std::none_of(every.begin(), every.end(), [&](const ttyd_rando::Placement& p) { return p.location == loc; }))
          every.push_back({loc, kTtydApLocations[loc].vanilla, true});
      }
    }
    for (const ttyd_rando::Tracked& k : ttyd_rando::track(sPlan.o, every, h, f)) {
      if (k.reachable) inReach.insert(k.location);
    }
  }
  if (sPlan.spheres.empty()) {
    sPlan.spheres = ttyd_rando::playthrough(sPlan.o, sPlan.placements);
    if (portFullrunOnly()) { // (a place asked for that no sphere has, the Pit's and Dazzle's side places: last)
      std::vector<int> more;
      for (int i = 0; i < int(sizeof(kTtydApLocations) / sizeof(kTtydApLocations[0])); i++) {
        bool in = !walked(i);
        for (const std::vector<int>& sp : sPlan.spheres) in = in || std::find(sp.begin(), sp.end(), i) != sp.end();
        if (!in) more.push_back(i);
      }
      if (!more.empty()) sPlan.spheres.push_back(more);
    }
    int n = 0;
    for (const std::vector<int>& sp : sPlan.spheres) n += int(sp.size());
    std::printf("[fullrun] the playthrough: %d spheres, %d places\n", int(sPlan.spheres.size()), n);
    std::fflush(stdout);
  }
  // the earliest sphere with a place left; in it, the room Mario is in first, then its area
  int left = 0, best = -1, bestScore = -1, sphere = 0;
  for (size_t k = 0; k < sPlan.spheres.size(); k++) {
    for (int loc : sPlan.spheres[k]) {
      const TtydApLocation& l = kTtydApLocations[loc];
      if (l.name[0] == '\0' || l.gswOffset == 0 || sSkip[size_t(loc)] || portFullrunDone(loc) || !walked(loc)) continue;
      if (sReachableOnly && isTrouble(loc)) { // (on foot: not walked yet, and said so)
        sSkip[size_t(loc)] = 1;
        // (what the way to the end can ask for, not every item a rule names: portRandoWalkNeeds counts the dishes'
        // Mushrooms and Jammin' Jellies too)
        if (ttyd_rando::storyNeeds(portFullrunItem(loc), sPlan.o.goalShines)) {
          std::printf("[rwalk] NOT WALKED: %s (a trouble)\n", l.name);
          std::printf("[rcheck] FAIL trouble: %s holds %s, which the way to the end can ask for\n", l.name,
                      portFullrunItemName(portFullrunItem(loc)));
        } else {
          std::printf("[rwalk] NOT WALKED: %s (a trouble; nothing the seed needs is there)\n", l.name);
        }
        continue;
      }
      left++;
      if (sReachableOnly && !inReach.count(loc)) continue;
      if (best >= 0 && int(k) + 1 != sphere && !sReachableOnly) continue; // (on foot: the nearest in reach first)
      int score = 1;
      for (int i = l.first; i < l.first + l.count; i++) {
        const char* name = kTtydApTargets[i].name;
        const char* sep = std::strstr(name, "::");
        if (room != nullptr && sep != nullptr && std::strncmp(name, room, size_t(sep - name)) == 0 &&
            room[sep - name] == '\0') {
          score = 3;
        } else if (room != nullptr && score < 2 && std::strncmp(name, room, 3) == 0) {
          score = 2;
        }
      }
      if (score > bestScore) {
        bestScore = score;
        best = loc;
        sphere = int(k) + 1;
      }
    }
  }
  if (reachableOut != nullptr) *reachableOut = sphere;
  if (leftOut != nullptr) *leftOut = left;
  if (best < 0) return sReachableOnly && left > 0 ? -2 : -1;
  // the logic's own say from what the file holds now: a place it can't reach is a find that never came (a
  // soft-lock for a player without the harness's warps)
  std::vector<int64_t> held;
  std::vector<int> found;
  state(held, found);
  std::vector<ttyd_rando::Placement> all = sPlan.placements;
  bool listed = false;
  for (ttyd_rando::Placement& p : all) {
    p.shuffled = true;
    listed = listed || p.location == best;
  }
  if (!listed) all.push_back({best, kTtydApLocations[best].vanilla, true});
  sReachable = -1;
  for (const ttyd_rando::Tracked& k : ttyd_rando::track(sPlan.o, all, held, found)) {
    if (k.location == best) sReachable = k.reachable ? 1 : 0;
  }
  if (isTrouble(best)) sReachable = -1; // (the logic has no say on it: 29 of randofull_pc_heavy's "out of logic")
  return best;
}

int portFullrunReachable(void) { return portFullrunOnly() ? -1 : sReachable; }

void portFullrunSkip(int location) {
  if (location >= 0 && location < kLocs) sSkip[size_t(location)] = 1;
}

const char* portFullrunName(int location) {
  return location >= 0 && location < kLocs ? kTtydApLocations[location].name : "";
}

int portFullrunFlag(int location, int* type, int* offset, int* value) {
  if (location < 0 || location >= kLocs) return 0;
  const TtydApLocation& l = kTtydApLocations[location];
  *type = l.gswType;
  *offset = l.gswOffset;
  *value = l.gswValue;
  return 1;
}

int portFullrunIsShop(int location) {
  return location >= 0 && location < kLocs && (kTtydApLocations[location].flags & TTYD_AP_SHOP) != 0;
}

int portFullrunTargetCount(int location) {
  return location >= 0 && location < kLocs ? kTtydApLocations[location].count : 0;
}

const char* portFullrunTarget(int location, int i, int* lowmem) {
  const TtydApLocation& l = kTtydApLocations[location];
  const TtydApTarget& t = kTtydApTargets[l.first + i];
  if (lowmem != nullptr) *lowmem = t.kind == TTYD_AP_LOWMEM;
  return t.name;
}

long long portFullrunItem(int location) {
  if (!sPlan.ap) return portOpenPlacedAt(location); // (a test's own placement counted: $TTYD_OPEN_PLACE)
  for (const ttyd_rando::Placement& p : sPlan.placements) {
    if (p.location == location) return p.item;
  }
  return -1; // (not shuffled: the place's own)
}

const char* portFullrunItemName(long long item) {
  if (item == 0) return "another world's item";
  if (item < 0) return "its own item";
  return ttyd_rando::itemName(item);
}

int portFullrunGameItem(int location) {
  const long long item = portFullrunItem(location);
  if (item < 0) {
    // (the apworld's "10 Coins" is its game item 0x53, which the open world's Bobbery token also is:
    // a place's own coins are the game's 10 coins)
    const int own = kTtydApLocations[location].vanilla;
    return own == 0x53 ? 0x79 : own;
  }
  if (item == 0) return 0;
  if (const int partner = ttyd_rando::partnerOf(item)) return -partner; // (a partner: joins)
  const char* name = ttyd_rando::itemName(item);
  if (std::strcmp(name, "Progressive Boots") == 0) return 0x07;
  if (std::strcmp(name, "Progressive Hammer") == 0) return 0x0A;
  if (std::strcmp(name, "10 Coins") == 0) return 0x79;
  return ttyd_rando::gameItemOf(item);
}

int portFullrunDone(int location) {
  if (location < 0 || location >= kLocs) return 0;
  if (sPlan.ap) return port_ap_native::sessionChecked().count(kTtydApLocations[location].id) ? 1 : 0;
  const TtydApLocation& l = kTtydApLocations[location];
  return portOpenPlaceFound(l.gswType, l.gswOffset, l.gswValue);
}

int portFullrunModFlag(int location) {
  if (location < 0 || location >= kLocs) return 0;
  const TtydApLocation& l = kTtydApLocations[location];
  return (l.gswType == 1 && l.gswOffset >= PORT_GSWF_AP_LOCATIONS_FIRST && l.gswOffset <= PORT_GSWF_AP_LOCATIONS_LAST) ||
         (l.gswType == 0 && l.gswOffset >= PORT_GSW_AP_LOCATIONS_FIRST && l.gswOffset <= PORT_GSW_AP_LOCATIONS_LAST);
}

int portFullrunIsAp(void) { return sPlan.ap ? 1 : 0; }

void* portFullrunAddress(const char* name) {
  std::string why;
  return portModsGameAddress(name, why);
}

long long portFullrunLocationId(int location) {
  return location >= 0 && location < kLocs ? kTtydApLocations[location].id : 0;
}

// the segment of a story track to play now: the one starting where the track is (else the one it is inside);
// its path, room, way in ("" the room's first), first partner and end; nullptr when the chain has none
const char* portFullrunSegment(int track, int now, char* map, int mapMax, char* bero, int beroMax, int* partner,
                               int* end, int exact, int* from) {
  readSegments();
  const Segment* best = nullptr;
  int mark = -1;
  std::string markMap;
  for (const Segment& seg : sSegments) {
    // (one that came to nothing is left out only at the story it was tried at: 56_trail_back tried early, at 200,
    // plays at its own 202)
    if (sSegmentsFailed.count(seg.path + "@" + std::to_string(now)) ||
        portOpenStoryTrackOf(seg.start, seg.map.c_str()) != track)
      continue;
    // (a chapter's segment from a Rogueport room only once that room is the chapter's: the harbour is chapter 5's
    // from Bobbery's yes with Rogueport's story at rest, Flavio on the ship only then)
    if (track != 0 && seg.map.compare(0, 4, "gor_") == 0 && portOpenMapChapter(seg.map.c_str()) != track) continue;
    // (one that starts where the track is; else the next a step or two on, the story's own steps there as Mario
    // comes in: a chapter's track starts where the chain's segment ends mid-way, the open world's entry)
    if (seg.start == now) {
      best = &seg;
      break;
    }
    if (!exact && seg.start > now && seg.start <= now + 2 && (best == nullptr || seg.start < best->start)) best = &seg;
  }
  if (best == nullptr) {
    // none starting here: one taken up at its step waiting for this story (the open world's own way there, a
    // chapter's arrival scene: Twilight Town's at 178, the chain's segment from the sewers' pipe at 177)
    for (const Segment& seg : sSegments) {
      if (portOpenStoryTrackOf(seg.start, seg.map.c_str()) != track) continue;
      for (const Checkpoint& c : seg.marks) {
        // (nor at the story it ends with: 77d taken up at its own 346 put Bowser back on his last stage)
        if (c.story != now || now >= seg.end || sSegmentsFailed.count(seg.path + "@" + std::to_string(now))) continue;
        best = &seg;
        mark = now;
        markMap = c.map;
        break;
      }
      if (best != nullptr) break;
    }
  }
  if (best == nullptr) return nullptr;
  *from = mark;
  // the steps as the game reads them: Japanese NPC names (walk_to npc 村長) in Shift-JIS, as testpass.py gives
  // the chain's segments (the files are UTF-8)
  static std::string sCopy;
  sCopy = best->path;
#ifdef _WIN32
  if (FILE* in = std::fopen(best->path.c_str(), "rb")) {
    std::string text;
    char buf[4096];
    size_t n;
    while ((n = std::fread(buf, 1, sizeof(buf), in)) > 0) text.append(buf, n);
    std::fclose(in);
    const int wide = MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), nullptr, 0);
    std::wstring w(size_t(wide), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), int(text.size()), w.data(), wide);
    const int sj = WideCharToMultiByte(932, 0, w.data(), wide, nullptr, 0, nullptr, nullptr);
    std::string out(size_t(sj), '\0');
    WideCharToMultiByte(932, 0, w.data(), wide, out.data(), sj, nullptr, nullptr);
    // (the copy's name carries this process's id: games side by side in one %TEMP% each read their own, never one
    // another rewrites; the last one made is removed when the next is, and at exit)
    static std::string sMade;
    static bool sAtExit = false;
    if (!sAtExit) {
      sAtExit = true;
      std::atexit([] {
        if (!sMade.empty()) std::remove(sMade.c_str());
      });
    }
    const char* tmp = std::getenv("TEMP");
    const std::string copy = std::string(tmp != nullptr ? tmp : ".") + "/ttyd_fullrun_segment_" +
                             std::to_string(GetCurrentProcessId()) + "_" +
                             std::filesystem::path(best->path).filename().string();
    if (!sMade.empty() && sMade != copy) std::remove(sMade.c_str());
    sMade.clear();
    if (FILE* o = std::fopen(copy.c_str(), "wb")) {
      std::fwrite(out.data(), 1, out.size(), o);
      std::fclose(o);
      sCopy = copy;
      sMade = copy;
    }
  }
#endif
  sSegmentNow = best->path + "@" + std::to_string(now);
  std::snprintf(map, size_t(mapMax), "%s", mark >= 0 ? markMap.c_str() : best->map.c_str());
  std::snprintf(bero, size_t(beroMax), "%s", mark >= 0 ? "" : best->bero.c_str());
  *partner = best->partner;
  *end = best->end;
  return sCopy.c_str();
}

void portFullrunSegmentFailed(const char* path) {
  (void)path;
  if (!sSegmentNow.empty()) sSegmentsFailed.insert(sSegmentNow); // (the one portFullrunSegment gave last)
}

} // extern "C"
