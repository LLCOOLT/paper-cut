// The built-in randomizer's seed generator (port/archipelago/rando_gen.h).
//
// Open world: the apworld's way (Fill.py's fill_restrictive, "assumed fill"):
// the progression items are placed one at a time, each where it can be
// reached with every progression item not yet placed assumed in hand, so
// whatever order they are found in, each one's place opens before it is
// needed; then the rest go anywhere. Vanilla story: a plain shuffle of items
// the story never asks for.
#include "rando_gen.h"
#include "rando_pool.h"
#include "ttyd_ap_data.h"
#include "ttyd_rando_logic.h"
#include "pc_world.h"
#include "pc_doors.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <vector>

namespace ttyd_rando {
namespace {

constexpr int kLocationCount = int(sizeof(kTtydRandoLocations) / sizeof(kTtydRandoLocations[0]));
constexpr int kItemCount = int(sizeof(kTtydRandoItems) / sizeof(kTtydRandoItems[0]));
constexpr int kStarsItem = 0;  // kTtydRandoItems[0]: the Crystal Stars collected
constexpr int kMaxAttempts = 100;
PlanLookup sPlanLookup; // (setPlanLookup: the device's plans; none on the host's tests)
constexpr int kStarPiece = 0x7D, kShineSprite = 0x57;
constexpr int64_t kStartingPartnerLocation = 78780002; // Rogueport Center: Goombella
const char* const kPartners[] = {"Goombella", "Koops", "Flurrie", "Yoshi", "Vivian", "Bobbery", "Ms. Mowz"};

// xoshiro256** seeded by splitmix64: small, fast, the same on every compiler
struct Rng {
  uint64_t s[4];
  explicit Rng(uint64_t seed) {
    for (uint64_t& v : s) {
      seed += 0x9E3779B97F4A7C15ull;
      uint64_t z = seed;
      z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
      z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
      v = z ^ (z >> 31);
    }
  }
  static uint64_t rotl(uint64_t x, int k) { return (x << k) | (x >> (64 - k)); }
  uint64_t next() {
    const uint64_t result = rotl(s[1] * 5, 7) * 9;
    const uint64_t t = s[1] << 17;
    s[2] ^= s[0];
    s[3] ^= s[1];
    s[1] ^= s[2];
    s[0] ^= s[3];
    s[2] ^= t;
    s[3] = rotl(s[3], 45);
    return result;
  }
  // uniform in [0, n), without modulo bias
  uint32_t below(uint32_t n) {
    const uint64_t limit = UINT64_MAX - UINT64_MAX % n;
    uint64_t x;
    do {
      x = next();
    } while (x >= limit);
    return uint32_t(x % n);
  }
  template <typename T>
  void shuffle(std::vector<T>& v) {
    for (size_t i = v.size(); i > 1; i--) {
      std::swap(v[i - 1], v[below(uint32_t(i))]);
    }
  }
};

const TtydApItem* apItem(int64_t id) {
  for (const TtydApItem& i : kTtydApItems) {
    if (i.id == id) return &i;
  }
  return nullptr;
}

bool isStar(int64_t id) {
  for (int64_t s : kTtydRandoStars) {
    if (s == id) return true;
  }
  return false;
}

// The logic's item index of an Archipelago item, or -1
int logicItem(int64_t id) {
  static const std::map<int64_t, int> map = [] { // (built once, thread-safely)
    std::map<int64_t, int> m;
    for (int i = 0; i < kItemCount; i++) {
      if (kTtydRandoItems[i].id != 0) m[kTtydRandoItems[i].id] = i;
    }
    return m;
  }();
  const auto it = map.find(id);
  return it == map.end() ? -1 : it->second;
}

// kTtydApLocations' index of a location id, or -1
int apLocation(int64_t id) {
  static const std::map<int64_t, int> map = [] {
    std::map<int64_t, int> m;
    const int n = int(sizeof(kTtydApLocations) / sizeof(kTtydApLocations[0]));
    for (int i = 0; i < n; i++) m[kTtydApLocations[i].id] = i;
    return m;
  }();
  const auto it = map.find(id);
  return it == map.end() ? -1 : it->second;
}

// --- the logic: what can be reached with what is in hand ---
struct Sweep {
  std::vector<int> have = std::vector<int>(kItemCount, 0);
  std::vector<char> region = std::vector<char>(RANDO_REGION_COUNT, 0);
  std::vector<char> reached = std::vector<char>(kLocationCount, 0);

  void collect(int64_t item) {
    const int i = logicItem(item);
    if (i >= 0) have[i]++;
    if (isStar(item)) have[kStarsItem]++;
  }

  bool eval(int node) const {
    if (node < 0) return true;
    const TtydRandoNode& n = kTtydRandoNodes[node];
    switch (n.op) {
    case RANDO_HAS: return have[n.first] >= n.count;
    case RANDO_REACH_LOCATION: return reached[n.first] != 0;
    case RANDO_REACH_REGION: return region[n.first] != 0;
    default: {
      int ok = 0;
      for (int k = 0; k < n.n && ok < n.count; k++) ok += eval(kTtydRandoKids[n.first + k]) ? 1 : 0;
      return ok >= n.count;
    }
    }
  }

  void regions() {
    region[RANDO_REGION_MENU] = 1;
    for (bool changed = true; changed;) {
      changed = false;
      for (const TtydRandoEdge& e : kTtydRandoEdges) {
        if (region[e.from] && !region[e.to] && eval(e.rule)) {
          region[e.to] = 1;
          changed = true;
        }
      }
    }
  }

  // Everything reachable, collecting each reached location's item (item[i];
  // 0: nothing known there yet). inLogic: the locations that count.
  // sphere: only one round (what is reachable with what was in hand), its
  // locations returned.
  std::vector<int> run(const std::vector<int64_t>& item, const std::vector<char>& inLogic, bool sphere = false) {
    std::vector<int> found;
    for (bool changed = true; changed;) {
      changed = false;
      regions();
      std::vector<int> round;
      for (int i = 0; i < kLocationCount; i++) {
        if (!inLogic[i] || reached[i]) continue;
        const TtydRandoLocation& l = kTtydRandoLocations[i];
        if (region[l.region] && eval(l.rule)) {
          reached[i] = 1;
          round.push_back(i);
          changed = true;
          if (!sphere && item[i] != 0) collect(item[i]);
        }
      }
      if (sphere) {
        for (int i : round) {
          if (item[i] != 0) collect(item[i]);
        }
        regions();
        return round;
      }
    }
    return found;
  }
};

// The game item id of the apworld's "10 Coins" (the TTYD AP mod's own)
constexpr int kModCoins = 0x53;

// Whether every word of a location's item is placed on this version (the
// apworld's offsets are the US disc's; ttyd_ap_data.h's JP and PAL tables
// leave a place out, with an empty name, where that disc has it otherwise).
bool placedHere(const TtydApLocation& loc) {
  for (int i = loc.first; i < loc.first + loc.count; i++) {
    if (kTtydApTargets[i].name[0] == '\0') return false;
  }
  return true;
}

// Whether every disc can write a location's item: kTtydApNotEveryDisc lists
// the ones a disc can't (the JP disc's Pirate's Grotto Staircase block). A
// seed treats them alike on every disc, so its draws, and every placement
// after them, are the same everywhere.
bool onEveryDisc(int64_t id) {
  return std::find(std::begin(kTtydApNotEveryDisc), std::end(kTtydApNotEveryDisc), id) ==
         std::end(kTtydApNotEveryDisc);
}

// Places whose word in the apworld's data isn't an item the game's own
// script gives there (the TTYD AP mod reworks them): Whacka's bumps (words
// in the middle of muj_00's koburon_dead) and the Excess Express madam's 30
// coins (evt_sub_get_coin's count). Checked against the disc's RELs: every
// other script word is an item, or a Shine Sprite or coin block's word the
// port reads as one (evt_mobj.c), or a black chest's, which the open world
// asks for by its place (open_world.cpp).
bool notItemWord(int64_t id) {
  static const int64_t kNotItemWords[] = {78780454, 78780455, 78780456, 78780457, 78780458,
                                          78780459, 78780460, 78780806, 78780515};
  return std::find(std::begin(kNotItemWords), std::end(kNotItemWords), id) != std::end(kNotItemWords);
}

// A vanilla-story location: its item given by the game's own script, nothing
// of the TTYD AP mod's (its low-memory tables, the DOL's shop and Dazzle
// tables), and nothing the story itself hands over. everyDisc: a place some
// disc can't write (onEveryDisc) is judged as on the discs that write it, so
// every disc draws alike, and as 0.4.1 drew (it had one table, the US disc's,
// for every disc); generate() then leaves it unwritten where !placedHere.
bool plainScriptLocation(const TtydApLocation& loc, const TtydRandoLocation& r, bool troubles = false,
                         bool everyDisc = false) {
  const bool elsewhere = everyDisc && !onEveryDisc(loc.id) && !placedHere(loc);
  const auto placed = [&] { return elsewhere || placedHere(loc); };
  const auto scriptWords = [&] {
    if (elsewhere) return true; // (a script word on the discs that have the place)
    for (int i = loc.first; i < loc.first + loc.count; i++) {
      const TtydApTarget& t = kTtydApTargets[i];
      if (t.kind != TTYD_AP_SCRIPT || t.area[0] == '\0' || t.price) return false;
    }
    return true;
  };
  // A trouble's reward (Options::extra's kExtraTroubles) is a script's word
  // as the others, when it is an item: the many that pay coins have the
  // apworld's "10 Coins" there (the TTYD AP mod's own item: the word is
  // evt_sub_get_coin's count), and they stay out.
  if ((r.tags & RANDO_TAG_TROUBLE) && troubles && !(r.tags & RANDO_TAG_PARTNER) && loc.vanilla != kModCoins &&
      loc.count > 0 && placed()) {
    return scriptWords();
  }
  if (notItemWord(loc.id)) return false;
  if (loc.count == 0 || (loc.flags & (TTYD_AP_SHOP | TTYD_AP_TATTLE)) || !placed()) return false;
  if (r.tags & (RANDO_TAG_SHOP | RANDO_TAG_TROUBLE | RANDO_TAG_COOKING | RANDO_TAG_DAZZLE | RANDO_TAG_PIT_FLOOR |
                RANDO_TAG_STAR | RANDO_TAG_PARTNER)) {
    return false;
  }
  return scriptWords();
}

// An item the vanilla game can be given anywhere and never needs for its story
bool vanillaSafe(int64_t item) {
  const TtydApItem* it = apItem(item);
  if (it == nullptr) return false;
  if (std::string(itemName(item)) == "Briefcase") return false; // (the story's own: see gameItemOf)
  const int rom = it->romId;
  if (rom == kStarPiece || rom == kShineSprite) return true;
  if (rom >= 0xF0 && rom < 0x200) return true;           // badges: never asked for
  return rom >= 0x7E && rom <= 0xEF && it->cls != 1;      // items nothing needs (not coins, hearts)
}

// The common items (Options::common): the ones a shop restocks for good, so wherever a seed puts a block's one nobody
// is left without. (An item only some place gives, a Coconut or a Mystic Egg, stays where the story and the troubles
// look for it)
bool commonItem(int64_t item) {
  static const char* const kCommon[] = {"10 Coins",    "Courage Shell", "Fire Flower",   "Honey Syrup", "Ice Storm",
                                        "Jammin' Jelly", "Life Shroom", "Mushroom",      "Point Swap",  "Ruin Powder",
                                        "Shooting Star", "Slow Shroom", "Super Shroom",  "Ultra Shroom", "Volt Shroom"};
  const std::string name = itemName(item);
  return std::find(std::begin(kCommon), std::end(kCommon), name) != std::end(kCommon);
}

// A place that takes part with them: not the lottery's prize (days of luck away) or the Excess Express passenger's
// thanks, which can be missed
bool commonPlace(const TtydRandoLocation& l) {
  return commonItem(l.vanilla) && l.id != 78780082 && l.id != 78780532;
}

std::string hex(uint64_t v) {
  char text[24];
  std::snprintf(text, sizeof(text), "%016llX", static_cast<unsigned long long>(v));
  return text;
}

// What the logic level and tricks add to a seed's random numbers: nothing
// when glitchless, so those seeds stay as they were.
uint64_t logicSalt(const Options& o) {
  if (o.logicLevel == kGlitchless) return 0;
  const uint64_t tricks = o.logicLevel == kTricks ? o.tricks : 0u;
  return (uint64_t(o.logicLevel) << 36) ^ (tricks << 24);
}

// The spoiler log's line for them
std::string logicLine(const Options& o) {
  std::string s = std::string("Logic level: ") + logicLevelName(o.logicLevel);
  if (o.logicLevel == kTricks) {
    std::string names;
    for (const PcTrick& t : pcTricks()) {
      if (o.tricks & t.bit) names += (names.empty() ? "" : ", ") + std::string(t.name);
    }
    s += " (" + (names.empty() ? std::string("none chosen") : names) + ")";
  }
  return s + "\n";
}

std::string locationName(int i) {
  const int ap = apLocation(kTtydRandoLocations[i].id);
  return ap >= 0 ? kTtydApLocations[ap].name : "?";
}

} // namespace

std::vector<TrickInfo> tricks() {
  std::vector<TrickInfo> out;
  for (const PcTrick& t : pcTricks()) out.push_back({t.bit, t.name});
  return out;
}

const char* logicLevelName(int level) {
  switch (level) {
  case kTricks: return "tricks";
  case kNoLogic: return "no logic";
  default: return "glitchless";
  }
}

uint64_t seedHash(const std::string& text) {
  uint64_t h = 0xCBF29CE484222325ull;
  for (unsigned char c : text) {
    h ^= c;
    h *= 0x100000001B3ull;
  }
  return h;
}

std::string seedText(uint64_t entropy) {
  static const char kChars[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789"; // no 0/O, 1/I
  Rng rng(entropy);
  std::string s;
  for (int i = 0; i < 10; i++) s += kChars[rng.below(32)];
  return s;
}

const char* itemName(int64_t id) {
  if (findRom(id) != 0) return findName(id);
  for (const TtydRandoItem& i : kTtydRandoItemNames) {
    if (i.id == id) return i.name;
  }
  return "?";
}

std::string poolsText(unsigned pools) {
  static const std::pair<unsigned, const char*> kNames[] = {
      {kBadges, "badges"}, {kItems, "items"}, {kKeyItems, "key items"},
      {kStarPieces, "Star Pieces"}, {kShineSprites, "Shine Sprites"}};
  std::string s;
  for (const auto& [bit, name] : kNames) {
    if (pools & bit) s += (s.empty() ? "" : ", ") + std::string(name);
  }
  return s.empty() ? "nothing" : s;
}

unsigned poolOf(int64_t item) {
  const char* name = itemName(item);
  for (const char* p : kPartners) {
    if (std::string(name) == p) return kKeyItems; // (the open world's partners are items)
  }
  if (isStar(item)) return 0;
  const TtydApItem* it = apItem(item);
  if (it == nullptr || it->romId <= 0) return 0;
  const int rom = it->romId;
  if (rom == kStarPiece) return kStarPieces;
  if (rom == kShineSprite) return kShineSprites;
  if (rom >= 0xF0) return kBadges;
  if (rom >= 0x79) return kItems;
  return it->cls == 0 ? kItems : kKeyItems; // (the mod's own "10 Coins" is filler)
}

// The apworld names the TTYD AP mod's own item for the Briefcase (the mod
// reworks Zip Toad's scene); in the game's own story it is the game's key
// item, which rsh_02's evt_toron_catch2 asks for until Mario hands it over.
int gameItemOf(int64_t item) {
  if (const int find = findRom(item)) return find;
  if (std::string(itemName(item)) == "Briefcase") return 0x51; // ITEM_BRIEFCASE
  const TtydApItem* it = apItem(item);
  return it != nullptr ? it->romId : 0;
}

unsigned paperCutPoolOf(int64_t item) {
  return std::string(itemName(item)) == "Briefcase" ? unsigned(kKeyItems) : poolOf(item);
}

int partnerOf(int64_t item) {
  static const std::pair<const char*, int> kIds[] = {{"Goombella", 1}, {"Koops", 2},   {"Bobbery", 3}, {"Yoshi", 4},
                                                     {"Flurrie", 5},   {"Vivian", 6}, {"Ms. Mowz", 7}};
  const char* name = itemName(item);
  for (const auto& [n, id] : kIds) {
    if (std::string(name) == n) return id;
  }
  return 0;
}

int64_t itemByName(const char* name) {
  for (const TtydRandoItem& i : kTtydRandoItemNames) {
    if (std::string(i.name) == name) return i.id;
  }
  return 0;
}

int apRuleHolds(int64_t location, const std::vector<int64_t>& held, const std::vector<int64_t>& reached) {
  int at = -1;
  for (int i = 0; i < kLocationCount; i++) {
    if (kTtydRandoLocations[i].id == location) {
      at = i;
      break;
    }
  }
  if (at < 0) return -1;
  Sweep s;
  for (const int64_t item : held) s.collect(item);
  for (const int64_t id : reached) {
    for (int i = 0; i < kLocationCount; i++) {
      if (kTtydRandoLocations[i].id == id) s.reached[i] = 1;
    }
  }
  s.regions(); // (the apworld's own regions with these items: a rule's "can_reach" of one; the place's own
               // region is the caller's to know, by the room Mario is in)
  return s.eval(kTtydRandoLocations[at].rule) ? 1 : 0;
}

bool scriptWordIsItem(const TtydApLocation& loc, long long now) {
  if (now == loc.vanilla) return true;
  if (notItemWord(loc.id)) return false;
  // the black chests' curses (items 2 to 5): their word is the chest's scene's, not the item
  if (loc.vanilla >= 2 && loc.vanilla <= 5) return false;
  for (const TtydRandoLocation& r : kTtydRandoLocations) {
    if (r.id != loc.id) continue;
    // a partner's joining scene: its words are the scene's (a camera's curve, a position), never an item
    if ((r.tags & RANDO_TAG_PARTNER) || partnerOf(r.vanilla) != 0) return false;
    // a trouble that pays coins: the word is evt_sub_get_coin's count
    if ((r.tags & RANDO_TAG_TROUBLE) && loc.vanilla == kModCoins) return false;
    // the apworld's Briefcase is the mod's own item; the game's word there is the story's (gameItemOf)
    if (std::string(itemName(r.vanilla)) == "Briefcase") return false;
    break;
  }
  // otherwise an item id (another of the same kind: a numbered key, a coin), or the empty word of a
  // Shine Sprite or coin block the port reads as the item (evt_mobj.c); never a pointer or a script's code
  return now >= 0 && now < 0x200;
}

// --- more finds (Options::finds; rando_pool.h) ---

static const char* (*sFindNames)(int gameItem);
void setFindNames(const char* (*name)(int gameItem)) { sFindNames = name; }

int findGameItem(int64_t item) { return findRom(item); }

unsigned findPartner(int64_t item, int* index) {
  const int rom = findRom(item);
  static const struct {
    int first, count;
    unsigned kind;
  } kKinds[] = {{PORT_FIND_PM64, 8, kFindPm64},
                {PORT_FIND_PIXL, 13, kFindPixls},
                {PORT_FIND_LUIGI, 6, kFindLuigi},
                {PORT_FIND_KERSTI, 1, kFindKersti}};
  for (const auto& k : kKinds) {
    if (rom < k.first || rom >= k.first + k.count) continue;
    if (index != nullptr) *index = rom - k.first + 1;
    return k.kind;
  }
  return 0;
}

unsigned findPartnerKind(int64_t item, int* index) { return findPartner(item, index); }

const char* findName(int64_t item) {
  static std::mutex lock;
  const int rom = findRom(item);
  const char* own = sFindNames != nullptr ? sFindNames(rom) : nullptr;
  std::string text = own != nullptr ? own : "";
  if (text.empty()) {
    int n = 0;
    switch (findPartner(item, &n)) {
    case kFindPm64: text = "Paper Mario 64 partner " + std::to_string(n); break;
    case kFindPixls: text = "Pixl " + std::to_string(n); break;
    case kFindLuigi: text = "Luigi's partner " + std::to_string(n); break;
    case kFindKersti: text = "Kersti"; break;
    default: text = "badge " + std::to_string(rom); break;
    }
  }
  std::lock_guard<std::mutex> hold(lock);
  static std::set<std::string> all; // (kept: callers keep the pointer, and a design's name may change)
  return all.insert(text).first->c_str();
}

std::vector<int64_t> findList(const Options& o) {
  std::vector<int64_t> v;
  const auto range = [&](unsigned bit, int first, int count) {
    for (int k = 0; (o.finds & bit) && k < count; k++) v.push_back(findItem(first + k));
  };
  range(kFindPm64, PORT_FIND_PM64, 8);
  range(kFindPixls, PORT_FIND_PIXL, 13);
  range(kFindLuigi, PORT_FIND_LUIGI, 6);
  range(kFindKersti, PORT_FIND_KERSTI, 1);
  range(kFindBadges, PORT_BADGE_SET_MIN, PORT_BADGE_SET_COUNT);
  if (o.finds & kFindBadges) {
    // the badges cut from the game (port/directors_cut.h): Triple Dip, Lucky Start P, Auto Command, Mega Jump,
    // Mega Smash, Mega Quake, Super Charge, Super Charge P (mario_pouch.h's ids)
    for (int rom : {0x149, 0x14A, 0x14B, 0x14C, 0x14D, 0x14E, 0x151, 0x152}) v.push_back(findItem(rom));
  }
  for (int k = 0; k < PORT_BADGE_CUSTOM_COUNT; k++) {
    if ((o.finds & kFindDesigns) && (o.designs >> k & 1u)) v.push_back(findItem(PORT_BADGE_CUSTOM_MIN + k));
  }
  range(kFindPm64Badges, PORT_PM64_BADGE_MIN, PORT_PM64_BADGE_COUNT);
  range(kFindPm64Badges, PORT_PM64_BADGE2_MIN, 1); // (the 17th: pm64_badges_pc.c)
  return v;
}

bool freeOnShelf(int64_t item) {
  if (findPartner(item, nullptr) != 0 || partnerOf(item) != 0 || isStar(item)) return true;
  return (paperCutPoolOf(item) & (kKeyItems | kStarPieces | kShineSprites)) != 0;
}

namespace {

// --- Paper Cut's own open world (pc_world.h) ---
struct PcLogic {
  const PcWorld& w = pcWorld();
  std::vector<char> regionOn = std::vector<char>(regionCount(), 0);
  std::vector<char> hub = std::vector<char>(regionCount(), 0);
  std::vector<int> regionAt = std::vector<int>(kLocationCount, 0); // each place's region (pcEntryRegions' own, if on)
  struct Edge {
    int from, to;
    const PcRule* rule;
  };
  std::vector<Edge> edges;
  std::vector<const PcRule*> extra = std::vector<const PcRule*>(kLocationCount, nullptr);
  std::vector<const PcRule*> replaced = std::vector<const PcRule*>(kLocationCount, nullptr); // a trick's, for the apworld's
  std::vector<char> hubScene = std::vector<char>(kLocationCount, 0); // a Rogueport scene that may hold a key item
  std::map<std::string, int> locationIndex; // by name: kTtydRandoLocations' index
  std::map<std::string, int> itemIndex;     // by name: kTtydRandoItems' index
  std::map<std::string, int64_t> otherItem; // by name: items no apworld rule names (the Briefcase), their ids
  std::vector<int> goal;                    // the goal places' indexes
  struct Trip {
    int entry;
    std::vector<char> inside; // by region
    int exitPlace = -1, exitRegion = -1;
    bool revisit;
  };
  std::vector<Trip> trips;
  std::vector<int> tripOf = std::vector<int>(regionCount(), -1); // a trip's way-in region: its index
  std::string error;

  // the apworld's regions, then pcEntryRegions'
  static int regionCount() { return RANDO_REGION_COUNT + int(pcEntryRegions().size()); }
  static int region(const char* name) {
    for (int i = 0; i < RANDO_REGION_COUNT; i++) {
      if (std::string(kTtydRandoRegions[i]) == name) return i;
    }
    for (size_t i = 0; i < pcEntryRegions().size(); i++) {
      if (std::string(pcEntryRegions()[i].name) == name) return RANDO_REGION_COUNT + int(i);
    }
    return -1;
  }
  // the entry region of the way from -> to, or nullptr
  static const PcEntryRegion* entryOf(const char* from, const char* to) {
    for (const PcEntryRegion& r : pcEntryRegions()) {
      if (std::string(r.from) == from && std::string(r.to) == to) return &r;
    }
    return nullptr;
  }

  bool check(const PcRule& r) {
    if (r.op == PcRule::kHas && !itemIndex.count(r.name)) {
      if (const int64_t id = itemByName(r.name.c_str())) otherItem[r.name] = id;
      else error = "pc_world.h: no item \"" + r.name + "\"";
    } else if (r.op == PcRule::kReach && !locationIndex.count(r.name)) {
      error = "pc_world.h: no place \"" + r.name + "\"";
    } else if (r.op == PcRule::kRegion && region(r.name.c_str()) < 0) {
      error = "pc_world.h: no region \"" + r.name + "\"";
    }
    for (const PcRule& k : r.kids) check(k);
    return error.empty();
  }

  // The chapter gates (Options::entrances' kEntranceGates): the sewers' four
  // chapter pipes' ways, each to the chapter perm[its gate] (pcGateRegions'
  // order); the gate's own rule stays (it is the pipe room's).
  static int gateOf(const char* region) {
    for (int g = 0; g < 4; g++) {
      if (std::string(pcGateRegions()[g]) == region) return g;
    }
    return -1;
  }
  static bool sewer(const char* region) {
    return std::string(region).rfind("Rogueport Sewers", 0) == 0;
  }

  // the entrance shuffle's own rules (a mixed way's or ride's two rules
  // together); a deque, so the edges' pointers stay
  std::deque<PcRule> owned;

  PcLogic(unsigned tricks, unsigned gates, const std::vector<int>& doors, unsigned rides, bool entries) {
    for (int i = 0; i < kLocationCount; i++) {
      const TtydRandoLocation& l = kTtydRandoLocations[i];
      regionAt[i] = l.region;
      const int at = entries ? apLocation(l.id) : -1;
      if (at < 0) continue;
      const std::string target = kTtydApTargets[kTtydApLocations[at].first].name;
      for (const PcEntryRegion& r : pcEntryRegions()) {
        if (region(r.from) != l.region) continue;
        for (const char* room : r.rooms) {
          if (target.rfind(std::string(room) + "::", 0) == 0) regionAt[i] = region(r.name);
        }
      }
    }
    const int perm[4] = {int(gates & 3), int(gates >> 2 & 3), int(gates >> 4 & 3), int(gates >> 6 & 3)};
    auto to = [&](const char* from, const char* dest) {
      const int g = gates != 0 && sewer(from) ? gateOf(dest) : -1;
      return g >= 0 ? region(pcGateRegions()[perm[g]]) : region(dest);
    };
    // The ways between areas and the rides the shuffle moved: their edges in
    // the game are replaced by where they lead now (pc_doors.h)
    const int roomHalves = int(pcRoomDoors().size()) * 2;
    auto worldRule = [&](const char* from, const char* dest) -> const PcRule* {
      const PcRule* found = nullptr;
      for (const PcEdge& e : w.edges) {
        if (std::string(e.from) != from || std::string(e.to) != dest) continue;
        if (found != nullptr) error = std::string("pc_world.h: two edges ") + from + " -> " + dest + " (pc_doors.h needs one)";
        found = &e.rule;
      }
      if (found == nullptr) error = std::string("pc_world.h: no edge ") + from + " -> " + dest + " (pc_doors.h)";
      return found;
    };
    std::vector<std::pair<std::string, std::string>> replacedEdges;
    struct Added {
      const char* from;
      const char* to;
      const PcRule* rule;
    };
    std::vector<Added> added;
    if (!doors.empty()) {
      const std::vector<PcWay>& ways = pcWays();
      for (size_t k = 0; k < ways.size(); k++) {
        const int exit = roomHalves + int(k) * 2;
        const int p = (doors[exit] - roomHalves) / 2;
        if (p == int(k)) continue;
        const PcRule* a = worldRule(ways[k].from, ways[k].to);
        const PcRule* b = worldRule(ways[p].from, ways[p].to);
        if (a == nullptr || b == nullptr) continue;
        replacedEdges.push_back({ways[k].from, ways[k].to});
        // (into an entry region a way asks for nothing: its rule stands behind that)
        const PcEntryRegion* mine = entries ? entryOf(ways[k].from, ways[k].to) : nullptr;
        const PcEntryRegion* there = entries ? entryOf(ways[p].from, ways[p].to) : nullptr;
        owned.push_back(pcAll({mine != nullptr ? pcTrue() : *a, there != nullptr ? pcTrue() : *b}));
        added.push_back({ways[k].from, there != nullptr ? there->name : ways[p].to, &owned.back()});
      }
      // room doors: the regions whose rooms now join up through them reach
      // one another (a shuffle that cut a region apart was drawn again)
      std::map<std::string, std::string> root;
      std::function<std::string(const std::string&)> find = [&](const std::string& m) -> std::string {
        auto it = root.find(m);
        if (it == root.end() || it->second == m) return m;
        return it->second = find(it->second);
      };
      const std::vector<DoorHalf>& halves = doorHalves();
      auto regionOf = [&](int h) { return pcRoomDoors()[h / 2].region; };
      for (int h = 0; h < roomHalves; h++) {
        root.emplace(halves[h].map, halves[h].map);
        root.emplace(halves[doors[h]].map, halves[doors[h]].map);
        root[find(halves[h].map)] = find(halves[doors[h]].map);
      }
      std::map<std::string, std::vector<const char*>> joined;
      for (int h = 0; h < roomHalves; h++) {
        std::vector<const char*>& list = joined[find(halves[h].map)];
        const std::string mine = regionOf(h);
        if (std::find_if(list.begin(), list.end(), [&](const char* r) { return mine == r; }) == list.end()) {
          list.push_back(regionOf(h));
        }
      }
      for (const auto& [room, list] : joined) {
        for (const char* a : list) {
          for (const char* b : list) {
            if (a != b) added.push_back({a, b, &owned.emplace_back()});
          }
        }
      }
    }
    if (rides != 0) {
      const std::vector<PcRide>& r = pcRides();
      for (size_t k = 0; k < r.size(); k++) {
        const int p = int(rides >> (k * 2) & 3);
        if (p == int(k) || p >= int(r.size())) continue;
        replacedEdges.push_back({r[k].from, r[k].to});
        owned.push_back(pcAll({r[k].leave, r[p].arrive}));
        added.push_back({r[k].from, r[p].to, &owned.back()});
      }
    }
    auto isReplaced = [&](const PcEdge& e) {
      for (const auto& [f, t] : replacedEdges) {
        if (f == e.from && t == e.to) return true;
      }
      return false;
    };
    for (int i = 0; i < kItemCount; i++) itemIndex[kTtydRandoItems[i].name] = i;
    for (int i = 0; i < kLocationCount; i++) locationIndex[locationName(i)] = i;
    for (const char* n : w.regions) {
      if (region(n) < 0) error = std::string("pc_world.h: no region \"") + n + "\"";
      else regionOn[region(n)] = 1;
    }
    for (const char* n : w.hubRegions) {
      if (region(n) >= 0) hub[region(n)] = 1;
    }
    for (const PcEdge& e : w.edges) {
      const int a = region(e.from), b = to(e.from, e.to);
      if (a < 0 || b < 0) {
        error = std::string("pc_world.h: an edge's region ") + e.from + " -> " + e.to;
        continue;
      }
      check(e.rule);
      if (const PcEntryRegion* entry = entries ? entryOf(e.from, e.to) : nullptr) {
        const int in = region(entry->name);
        regionOn[in] = 1;
        if (!isReplaced(e)) edges.push_back({a, in, &owned.emplace_back()});
        edges.push_back({in, b, &e.rule});
        continue;
      }
      if (isReplaced(e)) continue;
      edges.push_back({a, b, &e.rule});
    }
    for (const Added& e : added) {
      const int a = region(e.from), b = region(e.to);
      if (a < 0 || b < 0) {
        error = std::string("pc_doors.h: a region ") + e.from + " -> " + e.to;
        continue;
      }
      check(*e.rule);
      edges.push_back({a, b, e.rule});
    }
    auto placeRules = [&](const std::vector<PcPlaceRule>& list, bool scene) {
      for (const PcPlaceRule& p : list) {
        const auto it = locationIndex.find(p.location);
        if (it == locationIndex.end()) {
          error = std::string("pc_world.h: no place \"") + p.location + "\"";
          continue;
        }
        if (extra[it->second] != nullptr) error = std::string("pc_world.h: two rules for \"") + p.location + "\"";
        check(p.rule);
        extra[it->second] = &p.rule;
        hubScene[it->second] = scene;
      }
    };
    placeRules(w.places, false);
    placeRules(w.hubScenes, true);
    // the chosen tricks: their ways, and their places' own rules
    for (const PcTrick& t : pcTricks()) {
      if (!(tricks & t.bit)) continue;
      for (const PcEdge& e : t.edges) {
        const int a = region(e.from), b = to(e.from, e.to);
        if (a < 0 || b < 0) {
          error = std::string("pc_world.h: ") + t.name + "'s region " + e.from + " -> " + e.to;
          continue;
        }
        check(e.rule);
        edges.push_back({a, b, &e.rule});
      }
      for (const PcPlaceRule& p : t.replace) {
        const auto it = locationIndex.find(p.location);
        if (it == locationIndex.end()) {
          error = std::string("pc_world.h: ") + t.name + ": no place \"" + p.location + "\"";
          continue;
        }
        check(p.rule);
        replaced[it->second] = &p.rule;
      }
    }
    for (int64_t id : w.goal) {
      int at = -1;
      for (int i = 0; i < kLocationCount; i++) {
        if (kTtydRandoLocations[i].id == id) at = i;
      }
      if (at < 0) error = "pc_world.h: no goal place " + std::to_string(id);
      else goal.push_back(at);
    }
    for (const char* n : w.extraItems) {
      if (itemByName(n) == 0) error = std::string("pc_world.h: no item \"") + n + "\" to place";
    }
    for (const PcTrip& t : w.trips) {
      Trip trip;
      trip.entry = region(t.entry);
      trip.inside.assign(regionCount(), 0);
      for (const char* n : t.inside) {
        if (region(n) < 0) error = std::string("pc_world.h: a trip's region \"") + n + "\"";
        else trip.inside[region(n)] = 1;
      }
      if (t.exitPlace != nullptr) {
        const auto it = locationIndex.find(t.exitPlace);
        if (it == locationIndex.end()) error = std::string("pc_world.h: a trip's end \"") + t.exitPlace + "\"";
        else trip.exitPlace = it->second;
      }
      if (t.exitRegion != nullptr) trip.exitRegion = region(t.exitRegion);
      trip.revisit = t.revisit;
      if (trip.entry < 0 || (trip.exitPlace < 0 && trip.exitRegion < 0)) {
        error = std::string("pc_world.h: the trip to ") + t.entry;
        continue;
      }
      tripOf[trip.entry] = int(trips.size());
      trips.push_back(trip);
    }
  }
};

// The tricks the logic being run counts (generatePaperCut and pcTripCanEnd set
// it for their call: TricksScope); each set of tricks has its own PcLogic.
thread_local unsigned tTricks = 0;
thread_local unsigned tGates = 0; // the chapter gates' permutation (2 bits a gate), 0: as the game has them
thread_local std::vector<int> tDoors; // the doors' targets (doorTargets), empty: as the game has them
thread_local unsigned tRides = 0;     // the rides' permutation (2 bits a ride), 0: as the game has them
thread_local bool tStarItems = false; // kFindStars: a star held isn't a chapter done
thread_local int tGoalShines = 0;     // the Shine Sprite hunt's goal (Options::goalShines), 0: the Crystal Stars
thread_local int tLogicVersion = Options::kPcLogicVersion; // the logic's version (Options::pcLogic): pcSince
thread_local bool tEntries = true;    // pcEntryRegions are regions of their own (from logic 3; for what is so in play, always)
thread_local bool tGameNow = false;   // what the game no longer asks for, whatever the file's logic says (lostBehindWays)

// the Shine Sprite's Archipelago id
int64_t shineItem() {
  static const int64_t id = itemByName("Shine Sprite");
  return id;
}

// The gates a seed's options shuffle to: a permutation of the four, from the
// seed alone (its own numbers), 0 when they aren't shuffled or it is the
// game's own order.
unsigned gatesOf(const Options& o) {
  if (o.logic != kPaperCut || !(o.entrances & kEntranceGates)) return 0;
  Rng rng(seedHash(o.seed) ^ 0x4741544553474154ull);
  std::vector<int> p = {0, 1, 2, 3};
  rng.shuffle(p);
  const unsigned code = unsigned(p[0] | p[1] << 2 | p[2] << 4 | p[3] << 6);
  return code == 0xE4u ? 0u : code; // (0 1 2 3: the game's own)
}

std::vector<int> doorsOf(const Options& o);
unsigned ridesOf(const Options& o);

// The PcLogic of the tricks, gates, doors and rides in force. Only the last
// few made are kept: with the doors shuffled every seed has its own, and
// keeping them all would grow for as long as the game runs (each check, new
// seed and tracker refresh). The scope in force holds its own (tLogic), so one
// dropped from the cache lives on while a call still uses it.
thread_local std::shared_ptr<const PcLogic> tLogic;

std::shared_ptr<const PcLogic> logicInForce() {
  constexpr size_t kKept = 8;
  static std::map<std::string, std::shared_ptr<const PcLogic>> byKey;
  static std::deque<std::string> made; // (oldest first)
  static std::mutex lock;
  std::lock_guard<std::mutex> hold(lock);
  std::string key = std::to_string(tTricks) + "/" + std::to_string(tGates) + "/" + std::to_string(tRides) + "/" +
                    (tEntries ? "e/" : "/");
  for (int d : tDoors) key += std::to_string(d) + ",";
  const auto it = byKey.find(key);
  if (it != byKey.end()) return it->second;
  std::shared_ptr<const PcLogic> l = std::make_shared<const PcLogic>(tTricks, tGates, tDoors, tRides, tEntries);
  byKey[key] = l;
  made.push_back(key);
  while (made.size() > kKept) {
    byKey.erase(made.front());
    made.pop_front();
  }
  return l;
}

struct TricksScope {
  unsigned saved, savedGates, savedRides;
  int savedShines, savedVersion;
  bool savedStars;
  bool savedEntries;
  std::vector<int> savedDoors;
  std::shared_ptr<const PcLogic> savedLogic;
  // inPlay: the rooms behind a mixed way as they are in the game, not as an older logic placed by (what a player asks)
  explicit TricksScope(const Options& o, bool inPlay = false)
      : saved(tTricks), savedGates(tGates), savedRides(tRides), savedShines(tGoalShines), savedVersion(tLogicVersion),
        savedStars(tStarItems), savedEntries(tEntries), savedDoors(tDoors), savedLogic(tLogic) {
    tLogicVersion = o.pcLogic;
    tEntries = inPlay || o.pcLogic >= 3;
    tStarItems = o.logic == kPaperCut && (o.finds & kFindStars) != 0;
    tGoalShines = o.logic == kPaperCut && o.goalShines > 0 ? o.goalShines : 0;
    tTricks = o.logicLevel == kTricks ? o.tricks : 0u;
    tGates = gatesOf(o);
    tDoors = doorsOf(o);
    tRides = ridesOf(o);
    tLogic = logicInForce();
  }
  ~TricksScope() {
    tTricks = saved;
    tGates = savedGates;
    tDoors.swap(savedDoors); // (a swap: a copy could throw in a destructor)
    tRides = savedRides;
    tGoalShines = savedShines;
    tStarItems = savedStars;
    tLogicVersion = savedVersion;
    tEntries = savedEntries;
    tLogic.swap(savedLogic);
  }
};

const PcLogic& pcLogic() {
  if (!tLogic) tLogic = logicInForce(); // (outside any scope: the game's own logic)
  return *tLogic;
}

// The entrance shuffle's doors (pc_doors.h), from the seed alone (their own
// numbers, so the items' placements are drawn as without them): the room
// doors paired anew within each area until every region's rooms still join up
// through them (else as the game has them), and the ways between areas until
// every region can be reached from the start with everything in hand. Empty:
// nothing moved.
std::vector<int> doorsOf(const Options& o) {
  if (o.logic != kPaperCut || !(o.entrances & (kEntranceRooms | kEntranceMix))) return {};
  const std::vector<DoorHalf>& halves = doorHalves();
  const std::vector<PcRoomDoor>& rooms = pcRoomDoors();
  const int roomHalves = int(rooms.size()) * 2;
  std::vector<int> t(halves.size());
  for (size_t h = 0; h < t.size(); h++) t[h] = int(h ^ 1);
  const std::vector<int> game = t;
  if (o.entrances & kEntranceRooms) {
    Rng rng(seedHash(o.seed) ^ 0x524F4F4D444F4F52ull);
    std::map<std::string, std::vector<int>> areas; // (by name: the same order everywhere)
    for (int h = 0; h < roomHalves; h++) areas[rooms[h / 2].area].push_back(h);
    for (const auto& [area, list] : areas) {
      for (int attempt = 0; attempt < 200; attempt++) {
        std::vector<int> order = list;
        rng.shuffle(order);
        bool ok = true;
        std::map<std::string, std::string> root;
        std::function<std::string(const std::string&)> find = [&](const std::string& m) -> std::string {
          auto it = root.find(m);
          if (it == root.end() || it->second == m) return m;
          return it->second = find(it->second);
        };
        for (size_t k = 0; k + 1 < order.size(); k += 2) {
          const std::string a = halves[order[k]].map, b = halves[order[k + 1]].map;
          if (a == b) ok = false; // (a door into its own room)
          root.emplace(a, a);
          root.emplace(b, b);
          root[find(a)] = find(b);
        }
        // each region's rooms joined up
        std::map<std::string, std::string> regionRoot;
        for (int h : list) {
          const std::string r = find(halves[h].map);
          auto [it, fresh] = regionRoot.emplace(rooms[h / 2].region, r);
          if (!fresh && it->second != r) ok = false;
        }
        if (!ok) continue;
        for (size_t k = 0; k + 1 < order.size(); k += 2) {
          t[order[k]] = order[k + 1];
          t[order[k + 1]] = order[k];
        }
        break;
      }
    }
  }
  if (o.entrances & kEntranceMix) {
    const std::vector<PcWay>& ways = pcWays();
    const PcWorld& w = pcWorld();
    Rng rng(seedHash(o.seed) ^ 0x57415953574159ull);
    std::vector<int> perm(ways.size());
    for (size_t k = 0; k < perm.size(); k++) perm[k] = int(k);
    for (int attempt = 0; attempt < 200; attempt++) {
      rng.shuffle(perm);
      // every region reached from the start, by the game's edges with the
      // ways moved (what they ask for assumed in hand)
      std::vector<std::pair<int, int>> edges;
      for (const PcEdge& e : w.edges) {
        bool way = false;
        for (const PcWay& x : ways) way = way || (std::string(x.from) == e.from && std::string(x.to) == e.to);
        if (!way) edges.push_back({PcLogic::region(e.from), PcLogic::region(e.to)});
      }
      for (size_t k = 0; k < ways.size(); k++) {
        edges.push_back({PcLogic::region(ways[k].from), PcLogic::region(ways[perm[k]].to)});
      }
      std::vector<char> seen(RANDO_REGION_COUNT, 0);
      seen[RANDO_REGION_MENU] = 1;
      for (bool changed = true; changed;) {
        changed = false;
        for (const auto& [a, b] : edges) {
          if (a >= 0 && b >= 0 && seen[a] && !seen[b]) seen[b] = changed = true;
        }
      }
      bool ok = true;
      for (const char* n : w.regions) ok = ok && seen[PcLogic::region(n)];
      if (!ok) continue;
      for (size_t k = 0; k < ways.size(); k++) {
        const int exit = roomHalves + int(k) * 2, entrance = roomHalves + perm[k] * 2 + 1;
        t[exit] = entrance;
        t[entrance] = exit;
      }
      break;
    }
  }
  return t == game ? std::vector<int>() : t;
}

// The rides' permutation (2 bits a ride, pcRides' order), 0: as the game has them
unsigned ridesOf(const Options& o) {
  if (o.logic != kPaperCut || !(o.entrances & kEntranceTransports)) return 0;
  Rng rng(seedHash(o.seed) ^ 0x5249444553524944ull);
  std::vector<int> p = {0, 1, 2};
  rng.shuffle(p);
  const unsigned code = unsigned(p[0] | p[1] << 2 | p[2] << 4);
  return code == 0x24u ? 0u : code; // (0 1 2: the game's own)
}

struct PcSweep : Sweep {
  const PcLogic& L = pcLogic();
  int need = 0;                  // the goal's Crystal Stars (0: all of them)
  int needShines = tGoalShines;  // the Shine Sprite hunt's (0: none; the scope's, TricksScope)
  int shines = 0;                // Shine Sprites in hand
  bool starItems = tStarItems;   // Crystal Stars found anywhere: "stars" in a Rogueport rule is chapters done
  std::map<int64_t, int> other;  // items in hand that no apworld rule names
  const std::vector<char>* handed = nullptr; // places counted where the apworld has them (lostBehindWays)

  PcSweep() { region.assign(size_t(PcLogic::regionCount()), 0); }

  void collect(int64_t item) {
    Sweep::collect(item);
    for (const auto& [name, id] : L.otherItem) other[id] += id == item;
    shines += item == shineItem();
    version++;
  }

  int goalStars() const { return need > 0 && need < int(L.goal.size()) ? need : int(L.goal.size()); }
  // the goal's door open: the Shine Sprites of the hunt, else the Crystal Stars
  bool doorOpen() const { return needShines > 0 ? shines >= needShines : have[kStarsItem] >= goalStars(); }

  // the chapters done: their stars' places reached (each one's scene ends its chapter, whatever it gives)
  int chaptersDone() const {
    int n = 0;
    for (int i : L.goal) n += reached[i] != 0;
    return n;
  }

  bool evalPc(const PcRule& r) const {
    switch (r.op) {
    case PcRule::kTrue: return true;
    case PcRule::kHas: {
      const auto it = L.itemIndex.find(r.name);
      if (it != L.itemIndex.end() && it->second == kStarsItem && starItems) return chaptersDone() >= r.count;
      if (it != L.itemIndex.end()) return have[it->second] >= r.count;
      const auto oi = L.otherItem.find(r.name);
      if (oi == L.otherItem.end()) return false;
      const auto o = other.find(oi->second);
      return o != other.end() && o->second >= r.count;
    }
    case PcRule::kGoal: return doorOpen();
    case PcRule::kSince: // (with a need: nothing before that version)
      return r.kids.empty() ? tGameNow || tLogicVersion >= r.count : tLogicVersion < r.count || evalPc(r.kids[0]);
    case PcRule::kReach: {
      const auto li = L.locationIndex.find(r.name);
      return li != L.locationIndex.end() && reached[li->second] != 0;
    }
    case PcRule::kRegion: {
      const int ri = PcLogic::region(r.name.c_str());
      return ri >= 0 && ri < int(region.size()) && region[ri] != 0;
    }
    case PcRule::kAll:
      for (const PcRule& k : r.kids) {
        if (!evalPc(k)) return false;
      }
      return true;
    case PcRule::kAny:
      for (const PcRule& k : r.kids) {
        if (evalPc(k)) return true;
      }
      return false;
    }
    return false;
  }

  // the one-way trips (pc_world.h's trips): taken, and when last tried
  const std::vector<int64_t>* items = nullptr; // (the run's)
  const std::vector<char>* logic = nullptr;
  std::vector<char> tripDone = std::vector<char>(L.trips.size(), 0);
  std::vector<int> tripTried = std::vector<int>(L.trips.size(), -1);
  std::vector<int> tripFound; // places a trip reached (a sphere's, for the playthrough)
  int version = 0;            // bumped by whatever could let a trip end
  bool tripsOff = false;      // no trip taken (pcTripCanEnd: only what is in hand)
  bool legacy = false;        // the logic before the trips (Options::pcLogic 0): their ways as any others
  // the tracker's (reachedNow): what a trip's places hold, so a trip whose end lies in what it finds on the way is
  // taken; nothing it finds counts as in hand outside it (only its places are reached)
  const std::vector<int64_t>* tripItems = nullptr;
  bool palm = false; // a trip's Coconut is the palm's own, whatever the seed left there (pcTripCanEnd)

  // A trip taken from here: if it can be finished with what is in hand and
  // what it finds on the way, it is, and what it reached is collected.
  bool takeTrip(int k) {
    const PcLogic::Trip& t = L.trips[k];
    if (tripTried[k] == version) return false; // (nothing new since it last couldn't)
    tripTried[k] = version;
    PcSweep s(*this);
    s.region[t.entry] = 1;
    std::vector<int> found;
    bool ends = false;
    static const int kPalm = [] { // Keelhaul Key Jungle Bridge: Coconut 1
      int i = 0;
      while (i < kLocationCount - 1 && kTtydRandoLocations[i].id != 78780483) i++;
      return i;
    }();
    for (bool changed = true; changed;) {
      changed = false;
      if (s.palm && t.inside[L.regionAt[kPalm]] && s.placeOpen(kPalm)) {
        s.palm = false;
        s.collect(kTtydRandoLocations[kPalm].vanilla);
        changed = true;
      }
      for (const PcLogic::Edge& e : L.edges) {
        if (!s.region[e.from] || !t.inside[e.from]) continue;
        if (e.to == t.exitRegion) {
          ends = ends || s.evalPc(*e.rule);
          continue;
        }
        if (!t.inside[e.to] || s.region[e.to] || !s.evalPc(*e.rule)) continue;
        s.region[e.to] = 1;
        changed = true;
      }
      for (int i = 0; i < kLocationCount; i++) {
        if (!(*logic)[i] || s.reached[i] || !t.inside[L.regionAt[i]] || !s.placeOpen(i)) continue;
        s.reached[i] = 1;
        found.push_back(i);
        changed = true;
        const int64_t got = tripItems != nullptr ? (*tripItems)[i] : (*items)[i];
        if (got != 0) s.collect(got);
      }
    }
    ends = ends || (t.exitPlace >= 0 && s.reached[t.exitPlace]);
    if (!ends) return false;
    if (tripItems == nullptr) {
      have = s.have;
      other = s.other;
      shines = s.shines;
    }
    reached = s.reached;
    for (int r = 0; r < PcLogic::regionCount(); r++) {
      if (t.revisit && t.inside[r]) region[r] = 1;
    }
    if (t.exitRegion >= 0) region[t.exitRegion] = 1;
    tripDone[k] = 1;
    tripFound.insert(tripFound.end(), found.begin(), found.end());
    version++;
    return true;
  }

  // The regions reached by the ways open; true if any new. A trip that can be
  // gone back to is taken as soon as it can be finished; one that can't
  // (late), only once nothing else opens, so what lies in it waits for all
  // that can be found before.
  bool pcRegions(bool late = false) {
    region[RANDO_REGION_MENU] = 1;
    bool any = false;
    for (bool changed = true; changed;) {
      changed = false;
      for (const PcLogic::Edge& e : L.edges) {
        if (region[e.from] && !region[e.to] && evalPc(*e.rule)) {
          const int k = legacy ? -1 : L.tripOf[e.to];
          if (k >= 0 && tripsOff) continue;
          if (k >= 0 && !tripDone[k]) {
            if (L.trips[k].revisit || late) changed = takeTrip(k) || changed;
            continue;
          }
          if (k >= 0 && !L.trips[k].revisit) continue; // (done, and not to be gone back to)
          region[e.to] = 1;
          version++;
          changed = true;
        }
      }
      any = any || changed;
    }
    return any;
  }

  bool placeOpen(int i) const {
    const TtydRandoLocation& l = kTtydRandoLocations[i];
    const bool own = L.replaced[i] != nullptr ? evalPc(*L.replaced[i]) : eval(l.rule);
    const int at = handed != nullptr && (*handed)[size_t(i)] ? int(l.region) : L.regionAt[i];
    return region[at] && own && (L.extra[i] == nullptr || evalPc(*L.extra[i]));
  }

  // As Sweep::run, by this world's ways
  std::vector<int> run(const std::vector<int64_t>& item, const std::vector<char>& inLogic, bool sphere = false) {
    items = &item;
    logic = &inLogic;
    for (bool changed = true; changed;) {
      tripFound.clear();
      pcRegions();
      std::vector<int> round = tripFound;
      changed = !tripFound.empty();
      for (int i = 0; i < kLocationCount; i++) {
        if (!inLogic[i] || reached[i] || !placeOpen(i)) continue;
        reached[i] = 1;
        version++;
        round.push_back(i);
        changed = true;
        if (!sphere && item[i] != 0) collect(item[i]);
      }
      if (sphere) {
        for (size_t k = tripFound.size(); k < round.size(); k++) {
          if (item[round[k]] != 0) collect(item[round[k]]);
        }
        tripFound.clear();
        pcRegions();
        if (round.empty() && tripFound.empty()) pcRegions(true); // (nothing else: a trip with no way back)
        round.insert(round.end(), tripFound.begin(), tripFound.end());
        return round;
      }
      if (!changed) {
        tripFound.clear();
        changed = pcRegions(true); // (nothing else opens: a trip with no way back, if one ends)
      }
    }
    return {};
  }

  // the goal's Crystal Stars reached (the hunt's: its Shine Sprites in hand)
  bool goal() const {
    if (needShines > 0) return shines >= needShines;
    if (starItems) return doorOpen(); // (the stars themselves, wherever they lay)
    return chaptersDone() >= goalStars();
  }
};

// A hub place's item is the room's own (an init script's item, block or
// chest), not a scene's that waits for a later chapter: there a key item is
// sure to be found while the hub's story stands still.
bool roomOwnItem(const TtydApLocation& loc) {
  for (int i = loc.first; i < loc.first + loc.count; i++) {
    const std::string name = kTtydApTargets[i].name;
    const size_t colon = name.rfind("::");
    const std::string sym = colon == std::string::npos ? name : name.substr(colon + 2);
    const bool init = sym.size() > 9 && sym.compare(sym.size() - 9, 9, "_init_evt") == 0;
    if (!init && sym.rfind("mobj_box", 0) != 0) return false;
  }
  return loc.count > 0;
}

// The items this logic's rules name that a player can eat, sell or use up:
// not key items, partners or Crystal Stars (the Coconut that Keelhaul Key's
// Chuckola Cola and the Grotto's Skull Gem ask for). The generator counts an
// item as in hand for good once found, the game only while it is carried
// (heldOf), so from logic 2 their places keep them (generatePaperCut): their
// item is where the logic counts on it, and the game's one-way trips' check
// can't refuse for good because one was eaten. Only the places that can hold
// the story's items count (cooking, shops, Dazzle, the Pit and troubles never do).
std::set<int64_t> eatenNeeds(const PcLogic& L) {
  std::set<std::string> names;
  const std::function<void(const PcRule&)> pc = [&](const PcRule& r) {
    if (r.op == PcRule::kHas) names.insert(r.name);
    for (const PcRule& k : r.kids) pc(k);
  };
  const std::function<void(int)> node = [&](int n) {
    if (n < 0) return;
    const TtydRandoNode& x = kTtydRandoNodes[n];
    if (x.op == RANDO_HAS) {
      names.insert(kTtydRandoItems[x.first].name);
    } else if (x.op != RANDO_REACH_LOCATION && x.op != RANDO_REACH_REGION) {
      for (int k = 0; k < x.n; k++) node(kTtydRandoKids[x.first + k]);
    }
  };
  for (const PcLogic::Edge& e : L.edges) pc(*e.rule);
  for (int i = 0; i < kLocationCount; i++) {
    const TtydRandoLocation& l = kTtydRandoLocations[i];
    if (!L.regionOn[l.region] || (l.tags & (RANDO_TAG_TROUBLE | RANDO_TAG_SHOP | RANDO_TAG_DAZZLE |
                                            RANDO_TAG_PIT_FLOOR | RANDO_TAG_COOKING))) {
      continue;
    }
    if (L.replaced[i] != nullptr) pc(*L.replaced[i]);
    else node(l.rule);
    if (L.extra[i] != nullptr) pc(*L.extra[i]);
  }
  std::set<int64_t> out;
  for (const std::string& n : names) {
    const int64_t id = itemByName(n.c_str());
    if (id != 0 && !isStar(id) && partnerOf(id) == 0 && paperCutPoolOf(id) != kKeyItems) out.insert(id);
  }
  return out;
}

// --- the places the finds add (Options::finds) ---

// A shop's shelf that can hold a find (kFindShops): its item and price are a table's in an area's REL; not the
// three the story buys from (storyShelf).
bool findShelf(const TtydApLocation& loc, const TtydRandoLocation& l) {
  if (!(l.tags & RANDO_TAG_SHOP) || !(loc.flags & TTYD_AP_SHOP) || loc.count == 0 || !placedHere(loc) ||
      !onEveryDisc(loc.id) || storyShelf(loc.id)) {
    return false;
  }
  for (int t = loc.first; t < loc.first + loc.count; t++) {
    if (kTtydApTargets[t].kind != TTYD_AP_DATA || kTtydApTargets[t].area[0] == '\0') return false;
  }
  const TtydApItem* it = apItem(l.vanilla);
  return it != nullptr && it->romId >= 0x79 && it->romId < 0xF0;
}

// The Pit of 100 Trials' rewards and Dazzle's (kFindPit): never for a thing the logic needs (fifty floors, a
// hundred Star Pieces)
bool findPitOrDazzle(const TtydApLocation& loc, const TtydRandoLocation& l) {
  return (l.tags & (RANDO_TAG_PIT_FLOOR | RANDO_TAG_DAZZLE)) != 0 && loc.count > 0 && placedHere(loc) &&
         onEveryDisc(loc.id) && (poolOf(l.vanilla) & (kBadges | kItems)) != 0; // (floor 50 keeps its Strange Sack)
}

// Places where coins make no sense, or whose scene can't give them: a shelf, the Pit, Dazzle, a Crystal Star's
bool noCoinPlace(const TtydRandoLocation& l) {
  return (l.tags & (RANDO_TAG_SHOP | RANDO_TAG_PIT_FLOOR | RANDO_TAG_DAZZLE | RANDO_TAG_STAR)) != 0;
}
bool coinItem(int64_t item) {
  const int rom = gameItemOf(item);
  return rom == 0x79 || (rom == kModCoins && findRom(item) == 0); // (ITEM_COIN, the apworld's 10 Coins)
}

// A place of the shuffle for the passes after it: its kTtydRandoLocations index and what it holds now
struct FindSlot {
  int at;
  int64_t* item;
  bool planned; // the player's own choice (Plan your own): left as it is
  bool once;    // seen on one visit only (oneVisit): nothing a player would look for later
};

// (for the checkers: every place an option adds)
std::vector<FindPlace> findPlacesImpl() {
  std::vector<FindPlace> v;
  for (const TtydRandoLocation& l : kTtydRandoLocations) {
    for (const TtydApLocation& loc : kTtydApLocations) {
      if (loc.id != l.id) continue;
      if (findShelf(loc, l)) v.push_back({l.id, kFindShops, true});
      if (findPitOrDazzle(loc, l)) v.push_back({l.id, kFindPit, false});
      if ((l.tags & RANDO_TAG_STAR) && placedHere(loc)) v.push_back({l.id, kFindStars, true});
    }
  }
  return v;
}

// Coins off the places that can't give them, each swapped with the first other place's item that nothing needs
void moveCoins(std::vector<FindSlot>& slots) {
  for (FindSlot& s : slots) {
    if (s.planned || !noCoinPlace(kTtydRandoLocations[s.at]) || !coinItem(*s.item)) continue;
    for (FindSlot& t : slots) {
      if (t.planned || noCoinPlace(kTtydRandoLocations[t.at]) || coinItem(*t.item) || poolOf(*t.item) != kItems ||
          logicItem(*t.item) >= 0) {
        continue;
      }
      std::swap(*s.item, *t.item);
      break;
    }
  }
}

// The finds themselves (findList): each takes the place of an item nothing needs (a consumable or coins no rule
// names), the partners first and never at a trouble, the Pit or Dazzle. Their own numbers, so the rest of the seed
// is drawn as without them.
void placeFinds(const Options& o, Result& r, std::vector<FindSlot>& slots) {
  const std::vector<int64_t> list = findList(o);
  if (list.empty()) return;
  std::vector<size_t> open;
  for (size_t k = 0; k < slots.size(); k++) {
    const int64_t item = *slots[k].item;
    if (!slots[k].planned && poolOf(item) == kItems && logicItem(item) < 0) open.push_back(k);
  }
  Rng rng(r.hash ^ 0x46494E4453504F4Full ^ (uint64_t(o.logic) << 60)); // ("FINDSPOO")
  rng.shuffle(open);
  for (int64_t find : list) {
    const bool partner = findPartner(find, nullptr) != 0;
    size_t k = 0;
    while (k < open.size() && partner &&
           (slots[open[k]].once || (kTtydRandoLocations[slots[open[k]].at].tags &
                                    (RANDO_TAG_TROUBLE | RANDO_TAG_PIT_FLOOR | RANDO_TAG_DAZZLE)) != 0)) {
      k++;
    }
    if (k >= open.size()) {
      r.findsLeft++;
      continue;
    }
    *slots[open[k]].item = find;
    open.erase(open.begin() + long(k));
    r.finds++;
  }
}

// The spoiler log's line for them
std::string findsLine(const Options& o, const Result& r) {
  static const std::pair<unsigned, const char*> kNames[] = {
      {kFindStars, "Crystal Stars"}, {kFindBadges, "Paper Cut badges"}, {kFindDesigns, "your badges"},
      {kFindPm64Badges, "Paper Mario 64 badges"}, {kFindShops, "shop finds"}, {kFindPit, "the Pit and Dazzle"},
      {kFindPm64, "Paper Mario 64 partners"}, {kFindPixls, "Pixls"}, {kFindLuigi, "Luigi's partners"},
      {kFindKersti, "Kersti"}};
  if (o.finds == 0) return "";
  std::string s;
  for (const auto& [bit, name] : kNames) {
    if (o.finds & bit) s += (s.empty() ? "" : ", ") + std::string(name);
  }
  s = "More finds: " + s + " (" + std::to_string(r.finds) + " placed";
  if (r.findsLeft > 0) s += ", no place left for " + std::to_string(r.findsLeft);
  return s + ")\n";
}

// A place on a trip that is made once (the X-Naut Fortress), but the one whose scene ends it: what a player leaves
// there, for want of a thing the way out doesn't ask for, is gone for good. With more finds nothing the logic needs
// waits there, nor a partner.
// Nor at a key's place its room makes only below a story value another key or way in can pass first: what lay there is
// gone once it has (Hooktail's Castle, Twilight Trail, the steeple, the station, the fortress, the palace).
bool passingPlace(int64_t location) {
  for (int64_t id : {78780194, 78780196, 78780200, 78780324, 78780435, 78780536, 78780539, 78780545, 78780546, 78780595,
                     78780609, 78780626}) {
    if (location == id) return true;
  }
  return false;
}

bool oneVisit(const PcLogic& L, int place) {
  for (const PcLogic::Trip& t : L.trips) {
    if (!t.revisit && t.inside[kTtydRandoLocations[place].region] && place != t.exitPlace) return true;
  }
  return passingPlace(kTtydRandoLocations[place].id);
}

// Plan your own: the plan's places among the slots, their items taken out of what is left to place (a key item
// or partner out of the progression, else the rest). false and why when a place doesn't take part, an item has no
// copy left to place, or (progOk) a place can't hold a key item.
bool takePlan(const Plan& plan, const std::vector<int>& slots, std::vector<int64_t>& progression,
              std::vector<int64_t>& rest, const std::vector<char>* progOk, std::vector<std::pair<int, int64_t>>& placed,
              std::string& why) {
  placed.clear();
  for (const auto& [loc, item] : plan) {
    int at = -1;
    for (int i : slots) {
      if (kTtydRandoLocations[i].id == loc) {
        at = i;
        break;
      }
    }
    if (at < 0) {
      why = "the plan's place " + placeName(loc) + " doesn't take part with these settings";
      return false;
    }
    for (const auto& p : placed) {
      if (p.first == at) {
        why = "the plan gives " + placeName(loc) + " two items";
        return false;
      }
    }
    auto takeFrom = [&](std::vector<int64_t>& from) {
      const auto it = std::find(from.begin(), from.end(), item);
      if (it == from.end()) return false;
      from.erase(it);
      return true;
    };
    const bool prog = takeFrom(progression);
    if (!prog && !takeFrom(rest)) {
      why = std::string("the plan places one ") + itemName(item) + " too many, or it isn't shuffled with these settings";
      return false;
    }
    if (prog && progOk != nullptr && !(*progOk)[size_t(at)]) {
      why = "the plan's place " + placeName(loc) + " can't hold a key item or partner";
      return false;
    }
    placed.push_back({at, item});
  }
  return true;
}

Result generatePaperCut(const Options& o, const Plan& plan) {
  const TricksScope scope(o);
  Result r;
  r.hash = seedHash(o.seed);
  const PcLogic& L = pcLogic();
  if (!L.error.empty()) {
    r.error = L.error;
    return r;
  }
  const unsigned pools = o.pools | kKeyItems; // key items and partners always move here
  if ((pools & (kBadges | kItems | kStarPieces)) == 0) {
    r.error = "the open world needs badges, items or Star Pieces shuffled too";
    return r;
  }
  const int stars = int(L.goal.size());
  const int need = o.goalStars > 0 && o.goalStars < stars ? o.goalStars : stars;
  const bool legacy = o.pcLogic < 1; // (a file made before the one-way trips: its placements as then)
  // Logic 2: the places of what a player can eat (eatenNeeds) and the places
  // a disc can't write (onEveryDisc) keep their items, on every disc alike
  const bool keepEaten = o.pcLogic >= 2;
  const std::set<int64_t> eaten = keepEaten ? eatenNeeds(L) : std::set<int64_t>();
  const auto kept = [&](const TtydRandoLocation& l) {
    return keepEaten && (!onEveryDisc(l.id) || eaten.count(l.vanilla) != 0);
  };

  // In logic: this stage's places but troubles (the game gives them, nothing
  // counts on them). Written: those whose item sits in a REL's script, and
  // the partners' own (their scene gives what is placed there). Crystal
  // Stars, shops, cooking, Dazzle and the Pit keep theirs.
  std::vector<char> inLogic(kLocationCount, 0), part(kLocationCount, 0), progOk(kLocationCount, 0);
  std::vector<char> trouble(kLocationCount, 0);
  std::vector<int> ap(kLocationCount, -1);
  std::vector<int64_t> vanilla(kLocationCount);
  for (int i = 0; i < kLocationCount; i++) {
    const TtydRandoLocation& l = kTtydRandoLocations[i];
    vanilla[i] = l.vanilla;
    ap[i] = apLocation(l.id);
    if (ap[i] < 0) {
      r.error = "location " + std::to_string(l.id) + " is not in ttyd_ap_data.h (regenerate both from one apworld)";
      return r;
    }
    if (L.regionOn[l.region] && (l.tags & RANDO_TAG_TROUBLE) && (o.extra & kExtraTroubles)) {
      // a trouble's reward: out of the logic (nothing counts on a trouble),
      // so it only takes the rest's items, never a key item
      const unsigned pool = paperCutPoolOf(l.vanilla) & pools & ~unsigned(kKeyItems);
      trouble[i] = pool != 0 && plainScriptLocation(kTtydApLocations[ap[i]], l, true) && !kept(l);
      part[i] = trouble[i];
      continue;
    }
    if ((o.finds & kFindPit) && (l.tags & RANDO_TAG_PIT_FLOOR) && findPitOrDazzle(kTtydApLocations[ap[i]], l)) {
      trouble[i] = part[i] = 1; // (out of the logic, as a trouble: the rest's items only)
      continue;
    }
    if (!L.regionOn[l.region] || (l.tags & RANDO_TAG_TROUBLE)) continue;
    inLogic[i] = 1;
    if ((o.finds & kFindShops) && findShelf(kTtydApLocations[ap[i]], l) && !kept(l)) {
      part[i] = progOk[i] = 1; // (what the logic needs costs nothing there: freeOnShelf)
      continue;
    }
    if ((o.finds & kFindPit) && (l.tags & RANDO_TAG_DAZZLE) && findPitOrDazzle(kTtydApLocations[ap[i]], l)) {
      part[i] = 1;
      continue;
    }
    if (tStarItems && (l.tags & RANDO_TAG_STAR) && placedHere(kTtydApLocations[ap[i]])) {
      part[i] = progOk[i] = 1;
      continue;
    }
    const TtydApLocation& loc = kTtydApLocations[ap[i]];
    const bool partner = (l.tags & RANDO_TAG_PARTNER) != 0 || partnerOf(l.vanilla) != 0;
    const bool script = plainScriptLocation(loc, l);
    if (!(script || partner) || (l.tags & RANDO_TAG_STAR) || !placedHere(loc) || kept(l)) continue;
    if (std::find(L.w.fixed.begin(), L.w.fixed.end(), l.id) != L.w.fixed.end()) continue;
    if ((paperCutPoolOf(l.vanilla) & pools) == 0) continue;
    part[i] = 1;
    progOk[i] = !L.hub[l.region] || roomOwnItem(loc) || L.hubScene[i];
    if (o.finds != 0 && oneVisit(L, i)) progOk[i] = 0;
  }

  // What can't be reached even with everything in hand stays as it is (it
  // belongs to a later stage: Yoshi, Bobbery, the Ultra Boots...).
  std::vector<int64_t> progression, rest;
  {
    std::vector<int64_t> none = vanilla;
    PcSweep s;
    s.legacy = legacy;
    s.need = need;
    for (int i = 0; i < kLocationCount; i++) {
      if (part[i]) {
        none[i] = 0;
        s.collect(vanilla[i]);
      }
    }
    for (const char* n : L.w.extraItems) s.collect(itemByName(n));
    s.run(none, inLogic);
    if (!s.goal()) {
      r.error = tGoalShines > 0 ? "the logic can't reach " + std::to_string(tGoalShines) +
                                      " Shine Sprites before the door, even with every key item in hand"
                                : std::string("the logic can't reach the goal's Crystal Stars even with every key item "
                                              "in hand");
      return r;
    }
    for (int i = 0; i < kLocationCount; i++) {
      if (part[i] && !trouble[i] && !s.reached[i]) part[i] = 0;
    }
  }
  std::vector<int> slots;
  for (int i = 0; i < kLocationCount; i++) {
    if (!part[i]) continue;
    slots.push_back(i);
    r.shuffled++;
    const bool hunted = tGoalShines > 0 && vanilla[i] == shineItem(); // (the hunt's: placed by the logic)
    (paperCutPoolOf(vanilla[i]) == kKeyItems || hunted || isStar(vanilla[i]) ? progression : rest).push_back(vanilla[i]);
  }
  // A key item whose own place this stage can't reach (the Old Letter) is
  // placed anyway, in the place of one other item.
  for (const char* name : L.w.extraItems) {
    const int64_t id = itemByName(name);
    if (std::find(progression.begin(), progression.end(), id) != progression.end()) continue;
    if (rest.empty()) {
      r.error = std::string("no room for ") + name;
      return r;
    }
    rest.pop_back();
    progression.push_back(id);
  }

  const bool noLogic = o.logicLevel == kNoLogic;
  // the player's plan in its places first (the rest go round it), checked by the same sweep the fill uses
  std::vector<std::pair<int, int64_t>> placed;
  if (!takePlan(plan, slots, progression, rest, &progOk, placed, r.error)) {
    return r;
  }
  if (!placed.empty() && !noLogic) {
    std::vector<int64_t> at0 = vanilla;
    for (int i : slots) at0[i] = 0;
    for (const auto& p : placed) at0[size_t(p.first)] = p.second;
    PcSweep s;
    s.legacy = legacy;
    s.need = need;
    for (int64_t p : progression) s.collect(p);
    s.run(at0, inLogic);
    if (!s.goal()) {
      r.error = "the plan can't be finished: a key item or partner it places is behind what it opens";
      return r;
    }
  }

  Rng rng(r.hash ^ (uint64_t(pools) << 56) ^ (uint64_t(kPaperCut) << 62) ^ (uint64_t(L.w.stage) << 48) ^
          (uint64_t(need) << 40) ^ (uint64_t(tGoalShines) << 32) ^ logicSalt(o));
  std::vector<int64_t> at;
  for (r.attempts = 1; r.attempts <= kMaxAttempts; r.attempts++) {
    at = vanilla;
    for (int i : slots) at[i] = 0;
    for (const auto& p : placed) at[size_t(p.first)] = p.second;
    if (noLogic) {
      // no logic: every item anywhere among the places, nothing checked
      std::vector<int64_t> items = progression;
      items.insert(items.end(), rest.begin(), rest.end());
      rng.shuffle(items);
      std::vector<int> blank;
      for (int i : slots) {
        if (at[i] == 0) blank.push_back(i);
      }
      for (size_t k = 0; k < blank.size(); k++) at[blank[k]] = items[k];
      r.chaptersReached = 0;
      break;
    }
    std::vector<int64_t> prog = progression;
    rng.shuffle(prog);
    bool failed = false;
    while (!prog.empty()) {
      const int64_t item = prog.back();
      prog.pop_back();
      PcSweep s;
      s.legacy = legacy;
      s.need = need;
      for (int64_t p : prog) s.collect(p);
      s.run(at, inLogic);
      std::vector<int> open;
      for (int i : slots) {
        if (at[i] == 0 && progOk[i] && s.reached[i]) open.push_back(i);
      }
      if (open.empty()) {
        failed = true;
        break;
      }
      at[open[rng.below(uint32_t(open.size()))]] = item;
    }
    if (failed) continue;
    std::vector<int> empty;
    for (int i : slots) {
      if (at[i] == 0) empty.push_back(i);
    }
    std::vector<int64_t> items = rest;
    rng.shuffle(items);
    for (size_t k = 0; k < empty.size(); k++) at[empty[k]] = items[k];
    // the goal, and every chapter's way in (what lies past the goal too:
    // assumed fill leaves every key item reachable; this checks it)
    PcSweep s;
    s.legacy = legacy;
    s.need = need;
    s.run(at, inLogic);
    bool ways = true;
    for (const char* way : L.w.ways) ways = ways && s.region[PcLogic::region(way)];
    // and the end: the Shadow Queen (her chapter needs no more stars than the goal)
    ways = ways && (legacy || s.region[PcLogic::region("Shadow Queen")]);
    if (s.goal() && ways) {
      r.chaptersReached = int(L.w.ways.size());
      break;
    }
  }
  if (r.attempts > kMaxAttempts) {
    r.error = placed.empty() ? "no placement found in " + std::to_string(kMaxAttempts) + " tries"
                             : "no way to finish was found round the plan in " + std::to_string(kMaxAttempts) + " tries";
    return r;
  }
  if (o.finds != 0) {
    std::vector<FindSlot> places;
    for (int i : slots) {
      bool planned = false;
      for (const auto& p : placed) planned = planned || p.first == i;
      places.push_back({i, &at[size_t(i)], planned, oneVisit(L, i)});
    }
    moveCoins(places);
    placeFinds(o, r, places);
  }
  for (int i : slots) {
    r.placements.push_back({ap[i], at[i], true});
    r.moved += at[i] != vanilla[i];
  }

  std::string& t = r.spoiler;
  t += "Paper Cut built-in randomizer\n";
  t += "Seed: " + o.seed + " (" + hex(r.hash) + ")\n";
  t += "Logic: Paper Cut's open world, stage " + std::to_string(L.w.stage) + " (Rogueport, chapters";
  for (size_t c = 0; c < L.w.chapters.size(); c++) t += (c ? ", " : " ") + std::to_string(L.w.chapters[c]);
  t += ")\nLogic version: " + std::to_string(o.pcLogic) +
       (legacy ? " (before the one-way trips: the ship, the train's first ride and the moon)" : "") + "\n";
  t += logicLine(o);
  if (const unsigned g = gatesOf(o)) {
    static const char* const kPipes[4] = {"tik_02's pipe", "tik_03's pipe", "tik_08's pipe", "tik_07's pipe"};
    t += "Chapter gates:";
    for (int k = 0; k < 4; k++) {
      t += std::string(k ? ";" : "") + " " + kPipes[k] + " -> " + pcGateRegions()[g >> (k * 2) & 3];
    }
    t += "\n";
  }
  if (const std::vector<int> d = doorsOf(o); !d.empty()) {
    const std::vector<DoorHalf>& h = doorHalves();
    const int roomHalves = int(pcRoomDoors().size()) * 2;
    std::string rooms, ways;
    for (int k = 0; k < roomHalves; k++) {
      if (d[k] != (k ^ 1) && k < d[k]) {
        rooms += std::string(rooms.empty() ? "" : ";") + " " + h[k].map + "." + h[k].bero + " <-> " + h[d[k]].map + "." +
                 h[d[k]].bero;
      }
    }
    for (size_t k = 0; k < pcWays().size(); k++) {
      const int p = (d[roomHalves + int(k) * 2] - roomHalves) / 2;
      if (p != int(k)) ways += std::string(ways.empty() ? "" : ";") + " " + pcWays()[k].name + " -> " + pcWays()[p].to;
    }
    if (!rooms.empty()) t += "Room doors:" + rooms + "\n";
    if (!ways.empty()) t += "Ways between areas:" + ways + "\n";
  }
  if (const unsigned rides = ridesOf(o)) {
    t += "Rides:";
    for (int k = 0; k < 3; k++) {
      t += std::string(k ? ";" : "") + " " + pcRides()[k].name + " -> " + pcRides()[rides >> (k * 2) & 3].to;
    }
    t += "\n";
  }
  if (tGoalShines > 0) {
    t += "Goal: a Shine Sprite hunt, " + std::to_string(tGoalShines) + " Shine Sprites open the Thousand-Year Door\n";
  } else {
    t += "Goal: " + std::to_string(need) + " of the " + std::to_string(stars) + " Crystal Stars\n";
  }
  t += "Shuffled: " + poolsText(pools) + "\n";
  t += findsLine(o, r);
  if (!placed.empty()) t += "Planned by the player: " + std::to_string(placed.size()) + " places\n";
  t += std::to_string(r.shuffled) + " locations, " + std::to_string(r.moved) + " items moved\n";
  if (!L.w.extraItems.empty()) {
    t += "Placed without a place of their own here:";
    for (const char* n : L.w.extraItems) t += std::string(" ") + n;
    t += "\n";
  }
  t += "\nPlaythrough (what the logic expects, sphere by sphere; key items and partners):\n";
  {
    PcSweep s;
    s.legacy = legacy;
    s.need = need;
    for (int sphere = 1;; sphere++) {
      const std::vector<int> round = s.run(at, inLogic, true);
      if (round.empty()) break;
      std::string line;
      for (int i : round) {
        if (part[i] && (paperCutPoolOf(at[i]) == kKeyItems || (tStarItems && isStar(at[i])) || (tGoalShines > 0 && at[i] == shineItem()))) {
          line += "  " + locationName(i) + ": " + itemName(at[i]) + "\n";
        }
      }
      if (!line.empty()) t += "Sphere " + std::to_string(sphere) + "\n" + line;
    }
  }
  t += "\nLocations:\n";
  for (int region = 0; region < RANDO_REGION_COUNT; region++) {
    bool header = false;
    for (int i : slots) {
      if (kTtydRandoLocations[i].region != region) continue;
      if (!header) {
        t += std::string("[") + kTtydRandoRegions[region] + "]\n";
        header = true;
      }
      t += "  " + locationName(i) + ": " + itemName(at[i]) + (at[i] == vanilla[i] ? " (unchanged)" : "") + "\n";
    }
  }
  r.ok = true;
  return r;
}

} // namespace

bool pcTripCanEnd(const Options& o, const std::vector<Placement>& placements, int trip,
                  const std::vector<int64_t>& held, const std::vector<int>& found) {
  const TricksScope scope(o, true);
  if (o.logicLevel == kNoLogic) return true; // (no logic: Mario goes where he likes)
  const PcLogic& L = pcLogic();
  if (!L.error.empty() || trip < 0 || trip >= int(L.trips.size())) return true;
  static const std::map<int64_t, int> kIndex = [] { // Archipelago location id -> kTtydRandoLocations index
    std::map<int64_t, int> m;
    for (int i = 0; i < kLocationCount; i++) m[kTtydRandoLocations[i].id] = i;
    return m;
  }();
  // the places in the logic and what they hold, as generatePaperCut has them
  std::vector<int64_t> at(kLocationCount);
  std::vector<char> inLogic(kLocationCount, 0);
  for (int i = 0; i < kLocationCount; i++) {
    const TtydRandoLocation& l = kTtydRandoLocations[i];
    at[i] = l.vanilla;
    inLogic[i] = L.regionOn[l.region] && !(l.tags & RANDO_TAG_TROUBLE);
  }
  for (const Placement& p : placements) {
    const auto it = kIndex.find(kTtydApLocations[p.location].id);
    if (it != kIndex.end()) at[it->second] = p.item;
  }
  PcSweep s;
  s.need = o.goalStars;
  s.tripsOff = true;
  // Before logic 2 the Coconuts were shuffled away from Keelhaul Key's palm, and one eaten or sold was missing here
  // for good. The palm gives its own again once the seed's item there is found (muj_04; portApOnceItem), on any visit
  s.palm = o.pcLogic < 2;
  s.items = &at;
  s.logic = &inLogic;
  for (int64_t h : held) s.collect(h);
  for (int f : found) {
    const auto it = kIndex.find(kTtydApLocations[f].id);
    if (it != kIndex.end()) s.reached[it->second] = 1;
  }
  s.pcRegions(); // (the regions what is in hand opens: some rules on the way ask for one)
  return s.takeTrip(trip);
}

std::vector<int64_t> heldOf(const Options& o, const std::vector<Placement>& placements, const FileView& f) {
  (void)o;
  static const std::map<int64_t, int> kIndex = [] { // Archipelago location id -> kTtydRandoLocations index
    std::map<int64_t, int> m;
    for (int i = 0; i < kLocationCount; i++) m[kTtydRandoLocations[i].id] = i;
    return m;
  }();
  // the copies the places found gave: their placements, else their own items
  const int apCount = int(sizeof(kTtydApLocations) / sizeof(kTtydApLocations[0]));
  std::map<int, int64_t> placedAt;
  for (const Placement& p : placements) placedAt[p.location] = p.item;
  std::map<int64_t, int> given;
  for (int f0 : f.found) {
    if (f0 < 0 || f0 >= apCount) continue;
    const auto p = placedAt.find(f0);
    if (p != placedAt.end()) {
      given[p->second]++;
    } else if (const auto it = kIndex.find(kTtydApLocations[f0].id); it != kIndex.end()) {
      given[kTtydRandoLocations[it->second].vanilla]++;
    }
  }
  std::vector<int64_t> held;
  std::set<int64_t> seen;
  for (const TtydRandoItem& i : kTtydRandoItemNames) {
    if (i.id == 0 || isStar(i.id) || !seen.insert(i.id).second) continue;
    if (const int p = partnerOf(i.id)) {
      if (f.partner && f.partner(p)) held.push_back(i.id);
      continue;
    }
    int count = 0;
    if (f.pouch) {
      if (std::strcmp(i.name, "Progressive Boots") == 0) {
        count = (f.pouch(0x07) > 0) + (f.pouch(0x08) > 0); // the Super, the Ultra Boots
      } else if (std::strcmp(i.name, "Progressive Hammer") == 0) {
        count = (f.pouch(0x0A) > 0) + (f.pouch(0x0B) > 0); // the Super, the Ultra Hammer
      } else if (const int rom = gameItemOf(i.id); rom > 0) {
        count = f.pouch(rom);
      }
    }
    // (Star Pieces and Shine Sprites are the pouch's counters, which pouchCheckItem never counts, and the
    // Dazzle and Merlon spend them: the logic's rules count every one found, so the finds count them too. The
    // pouch read 0 for them, so the tracker held every Dazzle reward locked however many were found)
    static const int64_t kStarPiece = itemByName("Star Piece");
    if (paperCutPoolOf(i.id) == kKeyItems || i.id == kStarPiece || i.id == shineItem()) {
      const auto g = given.find(i.id);
      if (g != given.end()) count = std::max(count, g->second);
    }
    for (int k = 0; k < count; k++) held.push_back(i.id);
  }
  const int stars = int(sizeof(kTtydRandoStars) / sizeof(kTtydRandoStars[0]));
  for (int k = 0; k < f.stars && k < stars; k++) held.push_back(kTtydRandoStars[k]);
  return held;
}

bool storyShelf(int64_t location) {
  switch (location) {
  case 78780030: // Rogueport Center Shop: Mushroom (its words are goods_list2's first too: the Contact Lens)
  case 78780072: // Rogueport Westside Shop: Dizzy Dial (gor_03's uraguchi_check: the password)
  case 78780073: // Rogueport Westside Shop: Dried Shroom (the same)
    return true;
  default:
    return false;
  }
}

namespace {

// Shop stock (Options::extra's kExtraShops): the shops' shelves of items
// (not badges, which a shop would sell again and again) swap their items
// among themselves; the price on a shelf becomes its new item's own (the
// game side writes the item table's buy price where the apworld has the
// shelf's price). The shelves are the shop tables in the areas' RELs.
void shuffleShops(const Options& o, Result& r) {
  if (!(o.extra & kExtraShops) || o.logic == kOpenWorld) return;
  std::vector<int> shelves;
  std::vector<int64_t> stock;
  for (int i = 0; i < kLocationCount; i++) {
    const TtydRandoLocation& l = kTtydRandoLocations[i];
    const int ap = apLocation(l.id);
    if (ap < 0 || !(l.tags & RANDO_TAG_SHOP)) continue;
    const TtydApLocation& loc = kTtydApLocations[ap];
    if (!(loc.flags & TTYD_AP_SHOP) || loc.count == 0 || !placedHere(loc)) continue;
    bool ok = true;
    for (int t = loc.first; t < loc.first + loc.count; t++) {
      ok = ok && kTtydApTargets[t].kind == TTYD_AP_DATA && kTtydApTargets[t].area[0] != '\0';
    }
    const TtydApItem* it = apItem(l.vanilla);
    if (!ok || it == nullptr || it->romId < 0x79 || it->romId >= 0xF0) continue;
    shelves.push_back(ap);
    stock.push_back(l.vanilla);
  }
  const std::vector<int64_t> own = stock;
  Rng rng(r.hash ^ 0x53484F5053484F50ull ^ (uint64_t(o.logic) << 60)); // (its own numbers: the rest stays as it was)
  rng.shuffle(stock);
  // The story's shelves (storyShelf) get their own items back: the shelf that
  // drew one gives it up for what the story's shelf drew, so every other
  // shelf keeps this draw (GitHub #111)
  for (size_t k = 0; k < shelves.size(); k++) {
    if (!storyShelf(kTtydApLocations[shelves[k]].id) || stock[k] == own[k]) continue;
    for (size_t j = 0; j < shelves.size(); j++) {
      if (j != k && stock[j] == own[k] && !(storyShelf(kTtydApLocations[shelves[j]].id) && own[j] == own[k])) {
        std::swap(stock[j], stock[k]);
        break;
      }
    }
  }
  int kept = 0;
  for (size_t k = 0; k < shelves.size(); k++) {
    if (storyShelf(kTtydApLocations[shelves[k]].id)) {
      kept++;
      continue; // (unwritten: the shelf as the disc has it, the Contact Lens's slot with it)
    }
    if (o.finds & kFindShops) {
      r.stock.emplace_back(shelves[k], stock[k]); // (a place already: this is what it sells once its find is sold)
      continue;
    }
    r.placements.push_back({shelves[k], stock[k], true});
    r.moved += stock[k] != own[k];
  }
  if (!(o.finds & kFindShops)) r.shuffled += int(shelves.size()) - kept;
  r.spoiler += "\nShop stock (" + std::to_string(shelves.size() - kept) + " shelves; the " + std::to_string(kept) +
               " the story needs keep their items):\n";
  for (size_t k = 0; k < shelves.size(); k++) {
    if (storyShelf(kTtydApLocations[shelves[k]].id)) continue;
    r.spoiler += std::string("  ") + kTtydApLocations[shelves[k]].name + ": " + itemName(stock[k]) + "\n";
  }
}

// Paper Mario 64's partners (Options::extra's kExtraPm64): eight places whose item is filler (an item nothing
// needs) each wait for one of the eight partners. The place still gives its item; finding it is what brings the
// partner (the game side, ttyd_ap.cpp). Only a place the game itself saves a flag for can say it was found: not
// the TTYD AP mod's own flags (GSWF 6002..6456, GSW 1700..1789: port/include/port/save_words.h), which nothing
// sets without the mod. Its own numbers, so a seed's other draws stay as they were.
// They are finds, not progression: each one stands in his TTYD host's party slot with the host's abilities
// (port/src/common/pm64_partner_pc.c's kWho: Kooper on Koops, Parakarry on Yoshi, Sushie and Bow on Vivian...)
// and joins only once that host has joined (its hostJoined), so none of them clears anything his host's own item
// doesn't. Their field extras (pm64_field_pc.c: Parakarry's longer carry, Sushie's swim, Lakilester's ride over
// spikes and lava) were laid out to reach no door, pipe or story trigger their hosts don't, and Sushie never swims
// the boat's channels or its tunnels' exits; Watt's light opens nothing. So the logic counts none of them.
// reachable (kTtydApLocations index, the open world's logic): only places the seed's logic reaches with the
// shuffled places' items in hand (the tracker's view: never one behind a Crystal Star's door), so each partner
// can be found; null: every place (the vanilla story reaches them all).
void placePm64Partners(const Options& o, Result& r, const std::vector<char>* reachable) {
  if (!(o.extra & kExtraPm64) || o.logic == kPaperCut) return;
  std::vector<int> fit;
  for (const Placement& p : r.placements) {
    if (!p.shuffled || poolOf(p.item) != kItems || logicItem(p.item) >= 0) continue;
    if (reachable != nullptr && !(*reachable)[size_t(p.location)]) continue;
    const TtydApLocation& loc = kTtydApLocations[p.location];
    if ((loc.flags & (TTYD_AP_SHOP | TTYD_AP_TATTLE)) || loc.gswOffset == 0) continue;
    const bool mod = loc.gswType == 1 ? loc.gswOffset >= 6002 && loc.gswOffset <= 6456
                                      : loc.gswOffset >= 1700 && loc.gswOffset <= 1789;
    if (!mod) fit.push_back(p.location);
  }
  Rng rng(r.hash ^ 0x504D363450415254ull ^ (uint64_t(o.logic) << 60)); // ("PM64PART")
  rng.shuffle(fit);
  static const char* const kNames[] = {"Goombario", "Kooper", "Bombette", "Parakarry", "Watt", "Sushie",
                                       "Lakilester", "Bow"};
  r.spoiler += "\nPaper Mario 64 partners (found with the item of their place):\n";
  for (size_t k = 0; k < fit.size() && k < 8; k++) {
    r.pm64.emplace_back(fit[k], int(k) + 1);
    r.spoiler += std::string("  ") + kTtydApLocations[fit[k]].name + ": " + kNames[k] + "\n";
  }
  if (r.pm64.size() < 8) r.spoiler += "  (only " + std::to_string(r.pm64.size()) + " places could hold one)\n";
}

// Partner moves as items (Options::extra's kExtraMoves): the fourteen rank-up moves each wait at a place whose item is
// filler, as the Paper Mario 64 partners do (the place still gives its item; finding it teaches the move: the game
// side, move_items.cpp). Only a place the game saves a flag for, never a mod's flag, a shop's shelf or a tattle, and
// none a PM64 partner waits at. They are never progression (no rule names a move), so every logic takes them as they
// are; in the TTYD AP mod's open world only places its logic reaches with everything in hand, so each can be found.
// Its own numbers, so a seed's other draws stay as they were.
void placeMoves(const Options& o, Result& r, const std::vector<char>* reachable) {
  if (!(o.extra & kExtraMoves)) return;
  std::vector<int> fit;
  for (const Placement& p : r.placements) {
    if (!p.shuffled || poolOf(p.item) != kItems || logicItem(p.item) >= 0) continue;
    if (reachable != nullptr && !(*reachable)[size_t(p.location)]) continue;
    const TtydApLocation& loc = kTtydApLocations[p.location];
    if ((loc.flags & (TTYD_AP_SHOP | TTYD_AP_TATTLE)) || loc.gswOffset == 0) continue;
    const bool mod = loc.gswType == 1 ? loc.gswOffset >= 6002 && loc.gswOffset <= 6456
                                      : loc.gswOffset >= 1700 && loc.gswOffset <= 1789;
    bool taken = false;
    for (const auto& [at, who] : r.pm64) taken = taken || at == p.location;
    if (!mod && !taken) fit.push_back(p.location);
  }
  Rng rng(r.hash ^ 0x4D4F56454954454Dull ^ (uint64_t(o.logic) << 60)); // ("MOVEITEM")
  rng.shuffle(fit);
  r.spoiler += "\nPartner moves (learned with the item of their place):\n";
  for (int k = 0; k < kMoveCount && size_t(k) < fit.size(); k++) {
    r.moves.emplace_back(fit[size_t(k)], k);
    r.spoiler += std::string("  ") + kTtydApLocations[fit[size_t(k)]].name + ": " + movePartnerName(k) + "'s " +
                 moveName(k) + "\n";
  }
  if (r.moves.size() < size_t(kMoveCount)) {
    r.spoiler += "  (only " + std::to_string(r.moves.size()) + " places could hold one; the rest come with the "
                 "partner's rank as in the game)\n";
  }
}

} // namespace

const char* moveName(int move) {
  // (each partner's Super rank's move, then its Ultra rank's: the units' menus, unit_party_*.c)
  static const char* const kNames[kMoveCount] = {
      "Multibonk", "Rally Wink",  // Goombella
      "Shell Shield", "Shell Slam", // Koops
      "Hold Fast", "Bob-ombast",  // Bobbery
      "Mini-Egg", "Stampede",     // Yoshi
      "Lip Lock", "Dodgy Fog",    // Flurrie
      "Fiery Jinx", "Infatuate",  // Vivian
      "Tease", "Smooch",          // Ms. Mowz
  };
  return move >= 0 && move < kMoveCount ? kNames[move] : "?";
}

const char* movePartnerName(int move) {
  static const char* const kNames[7] = {"Goombella", "Koops", "Bobbery", "Yoshi", "Flurrie", "Vivian", "Ms. Mowz"};
  return move >= 0 && move < kMoveCount ? kNames[move / 2] : "?";
}

int gateTarget(const Options& o, int gate) {
  const unsigned g = gatesOf(o);
  if (gate < 0 || gate > 3 || g == 0) return gate;
  return int(g >> (gate * 2) & 3);
}

const std::vector<DoorHalf>& doorHalves() {
  static const std::vector<DoorHalf> h = [] {
    std::vector<DoorHalf> v;
    for (const PcRoomDoor& d : pcRoomDoors()) {
      v.push_back({d.a.map, d.a.bero});
      v.push_back({d.b.map, d.b.bero});
    }
    for (const PcWay& w : pcWays()) {
      v.push_back({w.exit.map, w.exit.bero});
      v.push_back({w.entrance.map, w.entrance.bero});
    }
    return v;
  }();
  return h;
}

std::vector<int> doorTargets(const Options& o) {
  std::vector<int> t = doorsOf(o);
  if (t.empty()) {
    t.resize(doorHalves().size());
    for (size_t h = 0; h < t.size(); h++) t[h] = int(h ^ 1);
  }
  return t;
}

int rideTarget(const Options& o, int ride) {
  const unsigned r = ridesOf(o);
  if (ride < 0 || ride > 2 || r == 0) return ride;
  return int(r >> (ride * 2) & 3);
}

const char* regionName(int region) {
  return region >= 0 && region < RANDO_REGION_COUNT ? kTtydRandoRegions[region] : "?";
}

namespace {

// Archipelago location id -> kTtydRandoLocations index
const std::map<int64_t, int>& randoIndex() {
  static const std::map<int64_t, int> m = [] {
    std::map<int64_t, int> out;
    for (int i = 0; i < kLocationCount; i++) out[kTtydRandoLocations[i].id] = i;
    return out;
  }();
  return m;
}

bool hasLogic(const Options& o) { return o.logicLevel != kNoLogic && (o.logic == kPaperCut || o.logic == kOpenWorld); }

// What the logic reaches with `held` in hand and the places `found` (kTtydApLocations indexes) found, nothing more
// collected: by kTtydRandoLocations index. The caller's TricksScope says which tricks count.
std::vector<char> reachedNow(const Options& o, const std::vector<int64_t>& held, const std::vector<int>& found,
                             const std::vector<int64_t>* tripItems = nullptr) {
  const std::map<int64_t, int>& kIndex = randoIndex();
  const std::vector<int64_t> none(kLocationCount, 0); // (nothing more collected: what is in hand now)
  std::vector<char> inLogic(kLocationCount, 0);
  if (o.logic == kPaperCut) {
    const PcLogic& L = pcLogic();
    for (int i = 0; i < kLocationCount; i++) {
      const TtydRandoLocation& l = kTtydRandoLocations[i];
      // (troubles too, where their rewards take part: the generator counts nothing on one, but the player is asking
      // whether it can be taken on, and each showed as locked for good)
      inLogic[i] = L.regionOn[l.region] && (!(l.tags & RANDO_TAG_TROUBLE) || (o.extra & kExtraTroubles));
    }
    PcSweep s;
    s.need = o.goalStars;
    s.legacy = o.pcLogic < 1;
    std::vector<int64_t> trip; // (a one-way trip's end counts on no trouble's reward either, as when generated)
    if (tripItems != nullptr && (o.extra & kExtraTroubles)) {
      trip = *tripItems;
      for (int i = 0; i < kLocationCount; i++) {
        if (kTtydRandoLocations[i].tags & RANDO_TAG_TROUBLE) trip[size_t(i)] = 0;
      }
      tripItems = &trip;
    }
    s.tripItems = tripItems;
    for (int64_t h : held) s.collect(h);
    for (int f : found) {
      const auto it = kIndex.find(kTtydApLocations[f].id);
      if (it != kIndex.end()) s.reached[it->second] = 1;
    }
    s.run(none, inLogic);
    if (o.finds & kFindPit) {
      // (the Pit is out of this world's logic: its floors by the apworld's own way in and rules, for the tracker)
      for (const TtydRandoEdge& e : kTtydRandoEdges) {
        if (std::strcmp(kTtydRandoRegions[e.to], "Pit of 100 Trials") != 0 || !s.region[e.from] || !s.eval(e.rule)) continue;
        for (int i = 0; i < kLocationCount; i++) {
          const TtydRandoLocation& l = kTtydRandoLocations[i];
          if (l.region == e.to && (l.tags & RANDO_TAG_PIT_FLOOR) && s.eval(l.rule)) s.reached[i] = 1;
        }
      }
    }
    return s.reached;
  }
  for (int i = 0; i < kLocationCount; i++) inLogic[i] = (kTtydRandoLocations[i].tags & RANDO_TAG_TROUBLE) == 0;
  Sweep s;
  for (int64_t h : held) s.collect(h);
  s.run(none, inLogic);
  return s.reached;
}

} // namespace

// each logic place's item (kTtydRandoLocations order): the placement's, else its own
static std::vector<int64_t> placeItems(const std::vector<Placement>& placements) {
  const std::map<int64_t, int>& kIndex = randoIndex();
  const size_t apCount = sizeof(kTtydApLocations) / sizeof(kTtydApLocations[0]);
  std::vector<int64_t> at(kLocationCount, 0);
  for (int i = 0; i < kLocationCount; i++) at[size_t(i)] = kTtydRandoLocations[i].vanilla;
  for (const Placement& p : placements) {
    if (p.location < 0 || size_t(p.location) >= apCount) continue;
    const auto ix = kIndex.find(kTtydApLocations[p.location].id);
    if (ix != kIndex.end()) at[size_t(ix->second)] = p.item;
  }
  return at;
}

std::vector<Tracked> track(const Options& o, const std::vector<Placement>& placements,
                           const std::vector<int64_t>& held, const std::vector<int>& found) {
  const TricksScope scope(o, true);
  const std::map<int64_t, int>& kIndex = randoIndex();
  std::vector<char> isFound(sizeof(kTtydApLocations) / sizeof(kTtydApLocations[0]), 0);
  for (int f : found) {
    if (f >= 0 && size_t(f) < isFound.size()) isFound[size_t(f)] = 1;
  }
  // (a one-way trip open from what is in hand when its own places hold its end: the ship's Keelhaul Key showed
  // locked with the Old Letter, Yoshi and Tube Mode held, Bobbery and the Skull Gem being the trip's own)
  const std::vector<int64_t> at = placeItems(placements);
  const std::vector<char> reached =
      hasLogic(o) ? reachedNow(o, held, found, &at) : std::vector<char>(kLocationCount, 1);
  std::vector<Tracked> out;
  for (const Placement& p : placements) {
    if (!p.shuffled) continue;
    const auto it = kIndex.find(kTtydApLocations[p.location].id);
    if (it == kIndex.end()) continue;
    const bool f = isFound[size_t(p.location)] != 0;
    out.push_back({p.location, kTtydRandoLocations[it->second].region, f, f || reached[it->second] != 0});
  }
  return out;
}

std::vector<int> lostBehindWays(const Options& o, const std::vector<Placement>& placements) {
  std::vector<int> out;
  if (o.logic != kPaperCut || o.pcLogic >= 3 || !hasLogic(o) || !(o.entrances & kEntranceMix)) return out;
  const TricksScope scope(o, true);
  const PcLogic& L = pcLogic();
  if (!L.error.empty()) return out;
  struct GameNow {
    bool saved = tGameNow;
    GameNow() { tGameNow = true; }
    ~GameNow() { tGameNow = saved; }
  } now;
  const std::vector<int64_t> at = placeItems(placements);
  std::vector<char> inLogic(kLocationCount, 0);
  std::vector<int> behind;
  for (int i = 0; i < kLocationCount; i++) {
    const TtydRandoLocation& l = kTtydRandoLocations[i];
    inLogic[size_t(i)] = L.regionOn[l.region] && !(l.tags & RANDO_TAG_TROUBLE);
    if (inLogic[size_t(i)] && L.regionAt[i] != l.region) behind.push_back(i);
  }
  const int shadowQueen = PcLogic::region("Shadow Queen");
  const auto finishes = [&](unsigned set) {
    std::vector<char> handed(kLocationCount, 0);
    for (size_t k = 0; k < behind.size(); k++) handed[size_t(behind[k])] = set >> k & 1u;
    PcSweep s;
    s.need = o.goalStars;
    s.legacy = o.pcLogic < 1;
    s.handed = &handed;
    s.run(at, inLogic);
    return s.goal() && s.region[size_t(shadowQueen)] != 0;
  };
  if (finishes(0)) return out;
  const unsigned all = (1u << behind.size()) - 1;
  for (size_t n = 1; n <= behind.size(); n++) { // (the fewest first)
    for (unsigned set = 1; set <= all; set++) {
      size_t bits = 0;
      for (size_t k = 0; k < behind.size(); k++) bits += set >> k & 1u;
      if (bits != n || !finishes(set)) continue;
      for (size_t k = 0; k < behind.size(); k++) {
        if (set >> k & 1u) out.push_back(apLocation(kTtydRandoLocations[behind[k]].id));
      }
      return out;
    }
  }
  return out;
}

std::vector<std::vector<int>> playthrough(const Options& o, const std::vector<Placement>& placements) {
  const TricksScope scope(o);
  const std::map<int64_t, int>& kIndex = randoIndex();
  const int apCount = int(sizeof(kTtydApLocations) / sizeof(kTtydApLocations[0]));
  std::vector<int> apOf(kLocationCount, -1);
  for (int i = 0; i < apCount; i++) {
    const auto it = kIndex.find(kTtydApLocations[i].id);
    if (it != kIndex.end()) apOf[size_t(it->second)] = i;
  }
  // each place's item: the placement's, else its own (a place the seed left as it is still gives it)
  std::vector<int64_t> at(kLocationCount, 0);
  for (int i = 0; i < kLocationCount; i++) at[size_t(i)] = kTtydRandoLocations[i].vanilla;
  for (const Placement& p : placements) {
    if (p.location < 0 || p.location >= apCount) continue;
    const auto it = kIndex.find(kTtydApLocations[p.location].id);
    if (it != kIndex.end()) at[size_t(it->second)] = p.item;
  }
  std::vector<char> inLogic(kLocationCount, 0);
  std::vector<std::vector<int>> out;
  auto add = [&](const std::vector<int>& round) {
    std::vector<int> r;
    for (int i : round) {
      if (apOf[size_t(i)] >= 0) r.push_back(apOf[size_t(i)]);
    }
    out.push_back(r);
  };
  if (o.logic == kPaperCut) {
    const PcLogic& L = pcLogic();
    for (int i = 0; i < kLocationCount; i++) {
      inLogic[size_t(i)] = L.regionOn[kTtydRandoLocations[i].region] &&
                           (!(kTtydRandoLocations[i].tags & RANDO_TAG_TROUBLE) || (o.extra & kExtraTroubles));
      inLogic[size_t(i)] = inLogic[size_t(i)] || ((o.finds & kFindPit) && (kTtydRandoLocations[i].tags & RANDO_TAG_PIT_FLOOR));
    }
    PcSweep s;
    s.need = o.goalStars;
    s.legacy = o.pcLogic < 1;
    for (;;) {
      const std::vector<int> round = s.run(at, inLogic, true);
      if (round.empty()) break;
      add(round);
    }
    return out;
  }
  for (int i = 0; i < kLocationCount; i++) inLogic[size_t(i)] = (kTtydRandoLocations[i].tags & RANDO_TAG_TROUBLE) == 0;
  Sweep s;
  for (;;) {
    const std::vector<int> round = s.run(at, inLogic, true);
    if (round.empty()) break;
    add(round);
  }
  return out;
}

Why why(const Options& o, const std::vector<Placement>& placements, const std::vector<int64_t>& held,
        const std::vector<int>& found, int location) {
  // (what is in hand is the reason, not what lies about: the tracker's sweep collects nothing, a one-way trip's own
  // places aside, as track() counts them)
  const std::vector<int64_t> items = placeItems(placements);
  Why w;
  w.logic = hasLogic(o);
  if (!w.logic || location < 0 || size_t(location) >= sizeof(kTtydApLocations) / sizeof(kTtydApLocations[0])) return w;
  const auto it = randoIndex().find(kTtydApLocations[location].id);
  if (it == randoIndex().end()) return w;
  const int at = it->second;
  // A found place counts as unfound here: what took Mario there is the question, not that he was
  std::vector<int> others;
  for (int f : found) {
    if (f != location) others.push_back(f);
  }
  auto reaches = [&](const Options& with, const std::vector<int64_t>& in) {
    const TricksScope scope(with, true);
    return reachedNow(with, in, others, &items)[size_t(at)] != 0;
  };
  if (!reaches(o, held)) return w;
  w.reachable = true;
  // the tricks it needs: each one left out that it doesn't
  Options lean = o;
  if (o.logic == kPaperCut && o.logicLevel == kTricks) {
    for (const TrickInfo& t : tricks()) {
      if (!(lean.tricks & t.bit)) continue;
      Options without = lean;
      without.tricks &= ~t.bit;
      if (reaches(without, held)) lean = without;
      else w.tricks.push_back(t.name);
    }
  }
  // the items: each kind as few copies as still reach it (none: not needed). Crystal Stars as one kind.
  std::vector<int64_t> kinds;
  std::map<int64_t, int> count;
  for (int64_t h : held) {
    const int64_t k = isStar(h) ? 0 : h;
    if (count[k]++ == 0) kinds.push_back(k);
  }
  auto inHand = [&]() {
    std::vector<int64_t> v;
    for (const auto& [k, n] : count) {
      if (k != 0) {
        for (int c = 0; c < n; c++) v.push_back(k);
        continue;
      }
      int stars = 0; // (the Crystal Stars held, first ones first: any star counts as one)
      for (int64_t h : held) {
        if (isStar(h) && stars < n) {
          v.push_back(h);
          stars++;
        }
      }
    }
    return v;
  };
  // (the last ones taken in hand first are tried first: a later find is the likelier reason, and partners and
  // key items, listed first by heldOf, are what the tracker's reader expects to see)
  const TricksScope scope(lean, true); // (one scope for every try: the doors' shuffle is worked out once)
  for (auto k = kinds.rbegin(); k != kinds.rend(); ++k) {
    while (count[*k] > 0) {
      count[*k]--;
      if (reachedNow(lean, inHand(), others, &items)[size_t(at)] != 0) continue;
      count[*k]++;
      break;
    }
  }
  for (int64_t k : kinds) {
    if (count[k] > 0) w.items.emplace_back(k, count[k]);
  }
  return w;
}

std::string planText(const Plan& plan) {
  auto b36 = [](int64_t v) {
    std::string out;
    uint64_t u = uint64_t(v);
    do {
      out.insert(out.begin(), "0123456789abcdefghijklmnopqrstuvwxyz"[u % 36]);
      u /= 36;
    } while (u != 0);
    return out;
  };
  std::string t;
  for (const auto& [loc, item] : plan) t += (t.empty() ? "" : ",") + b36(loc) + "." + b36(item);
  return t;
}

bool planFromText(const std::string& text, Plan& out) {
  out.clear();
  int64_t v[2] = {0, 0};
  int part = 0, digits = 0;
  for (size_t i = 0; i <= text.size(); i++) {
    const char c = i < text.size() ? text[i] : ',';
    if (c == '.' && part == 0 && digits > 0) {
      part = 1;
      digits = 0;
    } else if (c == ',' && part == 1 && digits > 0) {
      out.push_back({v[0], v[1]});
      v[0] = v[1] = 0;
      part = digits = 0;
    } else if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z')) {
      const int d = c <= '9' ? c - '0' : c >= 'a' ? c - 'a' + 10 : c - 'A' + 10;
      if (++digits > 12) return false;
      v[part] = v[part] * 36 + d;
    } else if (!(c == ',' && i == text.size() && text.empty())) {
      return false;
    }
  }
  return true;
}

std::string planId(const Plan& plan) {
  const std::string t = planText(plan);
  uint32_t h = 2166136261u;
  for (unsigned char c : t) h = (h ^ c) * 16777619u;
  char out[9];
  std::snprintf(out, sizeof(out), "%08x", h);
  return out;
}

std::string planSeedId(const std::string& seed) {
  const size_t t = seed.rfind('~');
  if (t == std::string::npos || seed.size() - t != 9) return "";
  for (size_t i = t + 1; i < seed.size(); i++) {
    if (!std::isxdigit(static_cast<unsigned char>(seed[i]))) return "";
  }
  return seed.substr(t + 1);
}

std::string planSeedBase(const std::string& seed) {
  return planSeedId(seed).empty() ? seed : seed.substr(0, seed.size() - 9);
}

void setPlanLookup(PlanLookup lookup) { sPlanLookup = lookup; }

std::string placeName(int64_t location) {
  const int ap = apLocation(location);
  return ap >= 0 && kTtydApLocations[ap].name != nullptr && kTtydApLocations[ap].name[0] != 0 ? kTtydApLocations[ap].name
                                                                                              : "?";
}

std::vector<Plannable> plannable(const Options& options, std::string* why) {
  Options o = options;
  o.plan.clear();
  o.seed = planSeedBase(o.seed); // (the places don't hang on the seed: its plan left out)
  const Result r = generate(o);
  std::vector<Plannable> out;
  if (!r.ok) {
    if (why != nullptr) *why = r.error;
    return out;
  }
  for (const Placement& p : r.placements) {
    if (!p.shuffled) continue;
    const int64_t id = kTtydApLocations[p.location].id;
    for (int i = 0; i < kLocationCount; i++) {
      if (kTtydRandoLocations[i].id == id) {
        out.push_back({id, placeName(id), kTtydRandoLocations[i].region, kTtydRandoLocations[i].vanilla});
        break;
      }
    }
  }
  return out;
}

std::vector<FindPlace> findPlaces() { return findPlacesImpl(); }
std::vector<int64_t> findItems(const Options& o) { return findList(o); }

Result generate(const Options& options) {
  // (the finds a logic can't have left out here, so no caller has to know: the TTYD AP mod's open world has none, and
  // the game's own story needs its Crystal Stars where they are)
  Options o = options;
  o.finds &= o.logic == kOpenWorld ? 0u : o.logic == kPaperCut ? unsigned(kFindAll) : unsigned(kFindAll) & ~unsigned(kFindStars);
  if (!(o.finds & kFindDesigns)) o.designs = 0;
  o.common = o.common && o.logic == kVanillaStory && (o.pools & kItems) != 0;
  if (o.finds & kFindPm64) o.extra &= ~unsigned(kExtraPm64); // (found as themselves, not with a place's item)
  // the plan: the options' own, else the one the seed names (missing: no game, never one without its plan)
  Plan plan = o.plan;
  if (plan.empty()) {
    const std::string id = planSeedId(o.seed);
    if (!id.empty() && (sPlanLookup == nullptr || !sPlanLookup(id, plan))) {
      Result r;
      r.hash = seedHash(o.seed);
      r.error = "this seed's plan (" + id + ") isn't on this device: paste its plan code";
      return r;
    }
  }
  if (o.logic == kPaperCut) {
    Result pc = generatePaperCut(o, plan);
    if (pc.ok) shuffleShops(o, pc);
    if (pc.ok) placeMoves(o, pc, nullptr); // (its logic placed every item where it can be reached)
    return pc;
  }
  Result r;
  r.hash = seedHash(o.seed);
  const bool open = o.logic == kOpenWorld;
  // The open world's logic has every key item and partner in the shuffle (the
  // apworld never keeps them where the game has them: there, they would lock
  // each other away); the vanilla story none.
  const unsigned pools = open ? o.pools | kKeyItems : o.pools & ~unsigned(kKeyItems);
  if (open && (pools & (kBadges | kItems | kStarPieces)) == 0) {
    // the key items' own places alone are too few early on for them all
    r.error = "the open world needs badges, items or Star Pieces shuffled too";
    return r;
  }

  // Which locations count in the logic, which get written, which take part
  std::vector<char> inLogic(kLocationCount, 0), written(kLocationCount, 0), part(kLocationCount, 0);
  std::vector<int> ap(kLocationCount, -1);
  for (int i = 0; i < kLocationCount; i++) {
    const TtydRandoLocation& l = kTtydRandoLocations[i];
    ap[i] = apLocation(l.id);
    if (ap[i] < 0) {
      r.error = "location " + std::to_string(l.id) + " is not in ttyd_ap_data.h (regenerate both from one apworld)";
      return r;
    }
    const TtydApLocation& loc = kTtydApLocations[ap[i]];
    const unsigned pool = poolOf(l.vanilla);
    if (open) {
      // As the apworld with its defaults and these off: shops, troubles,
      // cooking, the Pit's floors, Dazzle's rewards keep their items (the
      // game gives them; troubles aren't counted on); the rest is written.
      inLogic[i] = (l.tags & RANDO_TAG_TROUBLE) == 0;
      written[i] = inLogic[i] && loc.count > 0 && placedHere(loc) && !(loc.flags & (TTYD_AP_SHOP | TTYD_AP_TATTLE)) &&
                   !(l.tags & (RANDO_TAG_SHOP | RANDO_TAG_COOKING | RANDO_TAG_PIT_FLOOR | RANDO_TAG_DAZZLE));
      // (the first partner stays: the apworld's starting partner, Goombella)
      part[i] = written[i] && (pool & pools) != 0 && l.id != kStartingPartnerLocation;
    } else {
      inLogic[i] = 1;
      // (a place some disc can't write is a slot on every disc, as in 0.4.1:
      // the same draws, and the same placements, everywhere; only the disc
      // that can't write it keeps its own item there)
      part[i] = (pool & pools) != 0 && plainScriptLocation(loc, l, (o.extra & kExtraTroubles) != 0, true) &&
                (vanillaSafe(l.vanilla) || (o.common && !(l.tags & RANDO_TAG_TROUBLE) && commonPlace(l)));
      // (with the common blocks, a seed no older version made: not a slot on any disc, so JP loses nothing to it)
      if (o.common && !onEveryDisc(l.id)) part[i] = 0;
      part[i] = part[i] || ((o.finds & kFindShops) && findShelf(loc, l)) ||
                ((o.finds & kFindPit) && findPitOrDazzle(loc, l));
      written[i] = part[i] && placedHere(loc);
    }
    r.shuffled += part[i];
  }
  if (r.shuffled == 0) {
    r.error = "nothing to shuffle";
    return r;
  }

  // The items that take part, the ones the logic asks for first
  std::vector<int> slots;
  std::vector<int64_t> progression, rest;
  for (int i = 0; i < kLocationCount; i++) {
    if (!part[i]) continue;
    slots.push_back(i);
    const int64_t item = kTtydRandoLocations[i].vanilla;
    (open && o.logicLevel != kNoLogic && (logicItem(item) >= 0 || isStar(item)) ? progression : rest).push_back(item);
  }

  // With every one of them in hand, the goal must be reachable (the data's sanity)
  std::vector<int64_t> vanilla(kLocationCount);
  for (int i = 0; i < kLocationCount; i++) vanilla[i] = kTtydRandoLocations[i].vanilla;
  // the player's plan in its places first (the rest go round it), checked by the same sweep the fill uses
  std::vector<std::pair<int, int64_t>> placed;
  if (!takePlan(plan, slots, progression, rest, nullptr, placed, r.error)) {
    return r;
  }
  if (!placed.empty() && open && o.logicLevel != kNoLogic) {
    std::vector<int64_t> at0 = vanilla;
    for (int i : slots) at0[i] = 0;
    for (const auto& p : placed) at0[size_t(p.first)] = p.second;
    Sweep s;
    for (int64_t p : progression) s.collect(p);
    s.run(at0, inLogic);
    if (!s.region[RANDO_REGION_GOAL]) {
      r.error = "the plan can't be finished: a key item or partner it places is behind what it opens";
      return r;
    }
  }
  if (open && o.logicLevel != kNoLogic) {
    std::vector<int64_t> none = vanilla;
    for (int i : slots) none[i] = 0;
    Sweep s;
    for (int64_t p : progression) s.collect(p);
    s.run(none, inLogic);
    if (!s.region[RANDO_REGION_GOAL]) {
      r.error = "the logic can't reach the Shadow Queen even with every key item in hand";
      return r;
    }
  }

  Rng rng(r.hash ^ (uint64_t(pools) << 56) ^ (uint64_t(o.logic) << 62) ^ (open ? logicSalt(o) : 0));
  std::vector<int64_t> at;
  for (r.attempts = 1; r.attempts <= kMaxAttempts; r.attempts++) {
    at = vanilla;
    for (int i : slots) at[i] = 0;
    for (const auto& p : placed) at[size_t(p.first)] = p.second;
    std::vector<int64_t> prog = progression;
    rng.shuffle(prog);
    bool failed = false;
    // assumed fill: the last item first, with all the others in hand
    while (!prog.empty() && !failed) {
      const int64_t item = prog.back();
      prog.pop_back();
      Sweep s;
      for (int64_t p : prog) s.collect(p);
      s.run(at, inLogic);
      std::vector<int> open_;
      for (int i : slots) {
        if (at[i] == 0 && s.reached[i]) open_.push_back(i);
      }
      if (open_.empty()) {
        failed = true;
        break;
      }
      at[open_[rng.below(uint32_t(open_.size()))]] = item;
    }
    if (failed) continue;
    std::vector<int> empty;
    for (int i : slots) {
      if (at[i] == 0) empty.push_back(i);
    }
    std::vector<int64_t> items = rest;
    rng.shuffle(items);
    for (size_t k = 0; k < empty.size(); k++) at[empty[k]] = items[k];
    if (open && o.logicLevel != kNoLogic) {
      Sweep s;
      s.run(at, inLogic);
      if (!s.region[RANDO_REGION_GOAL]) continue;
    }
    break;
  }
  if (r.attempts > kMaxAttempts) {
    r.error = placed.empty() ? "no placement found in " + std::to_string(kMaxAttempts) + " tries"
                             : "no way to finish was found round the plan in " + std::to_string(kMaxAttempts) + " tries";
    return r;
  }

  if (o.finds != 0) {
    std::vector<FindSlot> places;
    for (int i : slots) {
      bool planned = !written[size_t(i)];
      for (const auto& p : placed) planned = planned || p.first == i;
      places.push_back({i, &at[size_t(i)], planned, false}); // (the game's own story leaves no place out for good)
    }
    moveCoins(places);
    placeFinds(o, r, places);
  }
  for (int i = 0; i < kLocationCount; i++) {
    if (!written[i]) continue;
    r.placements.push_back({ap[i], at[i], part[i] != 0});
    r.moved += part[i] && at[i] != vanilla[i];
  }

  // The spoiler log
  std::string& t = r.spoiler;
  t += "Paper Cut built-in randomizer\n";
  t += "Seed: " + o.seed + " (" + hex(r.hash) + ")\n";
  t += std::string("Logic: ") + (open ? "open world (the TTYD AP mod)" : "vanilla story") + "\n";
  if (open) t += logicLine(o);
  t += "Shuffled: " + poolsText(pools) + "\n";
  if (o.common) t += "Common blocks: the places with coins and common items take part\n";
  t += findsLine(o, r);
  if (!placed.empty()) t += "Planned by the player: " + std::to_string(placed.size()) + " places\n";
  t += std::to_string(r.shuffled) + " locations, " + std::to_string(r.moved) + " items moved\n";
  if (open) {
    t += "\nPlaythrough (what the logic expects, sphere by sphere; key items only):\n";
    Sweep s;
    for (int sphere = 1;; sphere++) {
      const std::vector<int> round = s.run(at, inLogic, true);
      if (round.empty()) break;
      std::string line;
      for (int i : round) {
        if (part[i] && (logicItem(at[i]) >= 0 || isStar(at[i])) && poolOf(at[i]) == kKeyItems) {
          line += "  " + locationName(i) + ": " + itemName(at[i]) + "\n";
        }
      }
      if (!line.empty()) t += "Sphere " + std::to_string(sphere) + "\n" + line;
    }
  }
  t += "\nLocations:\n";
  for (int region = 0; region < RANDO_REGION_COUNT; region++) {
    bool header = false;
    for (int i = 0; i < kLocationCount; i++) {
      // (a slot this disc can't write keeps the game's item: not listed)
      if (!part[i] || !written[i] || kTtydRandoLocations[i].region != region) continue;
      if (!header) {
        t += std::string("[") + kTtydRandoRegions[region] + "]\n";
        header = true;
      }
      t += "  " + locationName(i) + ": " + itemName(at[i]);
      if (at[i] == vanilla[i]) t += " (unchanged)";
      t += "\n";
    }
  }
  r.ok = true;
  shuffleShops(o, r);
  if ((o.extra & kExtraPm64) && open && o.logicLevel != kNoLogic) {
    // reached by the shuffled places' items alone, as the check tracker (track) sees the seed: the places that
    // keep their own item (the Crystal Stars at their bosses, Goombella) are never on it, so a partner behind a
    // Crystal Star's door (the Palace of Shadow, Riddle Tower) would wait where the tracker never shows a way in
    std::vector<int64_t> shuffledOnly(kLocationCount, 0);
    for (int i = 0; i < kLocationCount; i++) {
      if (part[i]) shuffledOnly[i] = at[i];
    }
    Sweep s;
    s.run(shuffledOnly, inLogic);
    std::vector<char> reachable(sizeof(kTtydApLocations) / sizeof(kTtydApLocations[0]), 0);
    for (int i = 0; i < kLocationCount; i++) {
      if (s.reached[i]) reachable[size_t(ap[i])] = 1;
    }
    placePm64Partners(o, r, &reachable);
  } else {
    placePm64Partners(o, r, nullptr);
  }
  if ((o.extra & kExtraMoves) && open && o.logicLevel != kNoLogic) {
    Sweep s;
    s.run(at, inLogic);
    std::vector<char> reachable(sizeof(kTtydApLocations) / sizeof(kTtydApLocations[0]), 0);
    for (int i = 0; i < kLocationCount; i++) {
      if (s.reached[i]) reachable[size_t(ap[i])] = 1;
    }
    placeMoves(o, r, &reachable);
  } else {
    placeMoves(o, r, nullptr);
  }
  return r;
}

} // namespace ttyd_rando
