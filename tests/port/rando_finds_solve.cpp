// rando_finds_solve: plays seeds made with the randomizer's more finds (docs/RANDOMIZER.md, "More finds") as a player
// would, on the host, without the game and without the generator's sweep: it takes the generator's placements
// (rando_gen.cpp's Result) and the world's data (ttyd_rando_logic.h, pc_world.h, pc_doors.h), and everything else is
// its own.
//
// A player here is a careless one with nothing to spare:
// - he goes to the places he can reach in an order drawn at random, and takes a one-way trip (the ship, the train's
//   first ride, the cannon) as soon as the game's own check (pcTripCanEnd) lets him, half the time before looking
//   anywhere else. If he can't get back from one, the seed is a softlock;
// - he never has a coin: a shelf's find is his only when it costs nothing, so a needed thing that costs coins makes the
//   seed one that can't be finished;
// - he has no linked game and no design: a find that is a partner or a badge gives him nothing, so a thing that needs
//   one makes the seed one that can't be finished;
// - he eats and sells what he can;
// - from the moon he comes back once and for all where the seed has more finds: nothing needed may wait there then. In a
//   plain seed it may, and the game lets him go back for it by the sewers' teleporter (portEvtOpenMoonAgain);
// - troubles, the Pit and Dazzle are not done until the story's end is reached: nothing before it may need them.
// With Crystal Stars found anywhere, chapters done (their star's scene played) and stars held are counted apart, as the
// game does: Rogueport's scenes go by the first, the Thousand-Year Door by the second.
//
// Each seed's checks: the Shadow Queen reached with the goal's stars (or Shine Sprites) by every such player; every
// partner, badge and star the seed says it placed there exactly once, the partners at places that aren't troubles, the
// Pit or Dazzle; the shelves the story buys from as they are; the same seed made twice the same; and the game's own
// story keeping every item it asks for.
//
//   rando_finds_solve [seeds] [--threads N] [--first N]   (each seed draws its own mix of the options)
//   both also take --plain: the same seeds with none of the finds (what the logic alone does)
//   and --moves: a found partner's field moves held by nothing (the game holds them until the partner whose place he
//   takes has joined): even then no seed is a softlock, so letting them come along at once can't be what breaks one
//   rando_finds_solve --seed N                            (one of them, with its settings and where a player stopped)
#include "rando_gen.h"
#include "rando_pool.h"
#include "ttyd_ap_data.h"
#include "ttyd_rando_logic.h"
#include "pc_world.h"
#include "pc_doors.h"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <mutex>
#include <random>
#include <set>
#include <string>
#include <thread>
#include <vector>

using namespace ttyd_rando;

namespace {

constexpr int kPlaces = int(sizeof(kTtydRandoLocations) / sizeof(kTtydRandoLocations[0]));
constexpr int kApPlaces = int(sizeof(kTtydApLocations) / sizeof(kTtydApLocations[0]));

// the apworld's regions, then the rooms behind a way that are a region of their own (pc_world.h's pcEntryRegions)
const int kRegions = RANDO_REGION_COUNT + int(pcEntryRegions().size());
int regionIndex(const std::string& name) {
  for (int i = 0; i < RANDO_REGION_COUNT; i++) {
    if (name == kTtydRandoRegions[i]) return i;
  }
  for (size_t i = 0; i < pcEntryRegions().size(); i++) {
    if (name == pcEntryRegions()[i].name) return RANDO_REGION_COUNT + int(i);
  }
  std::fprintf(stderr, "rando_finds_solve: no region \"%s\"\n", name.c_str());
  std::exit(2);
}

struct Data {
  std::map<int64_t, int> placeById, apById;
  std::map<std::string, int> placeByName;
  std::vector<int> ap = std::vector<int>(kPlaces, -1);
  std::map<int64_t, std::string> nameOf; // an item's logic name
  std::set<int64_t> stars;
  std::set<std::string> asked; // every item a rule of the story's places and ways names
  void node(int n) {
    if (n < 0) return;
    const TtydRandoNode& x = kTtydRandoNodes[n];
    if (x.op == RANDO_HAS) asked.insert(kTtydRandoItems[x.first].name);
    if (x.op == RANDO_ALL || x.op == RANDO_ANY) {
      for (int k = 0; k < x.n; k++) node(kTtydRandoKids[x.first + k]);
    }
  }
  Data() {
    for (int i = 0; i < kApPlaces; i++) apById[kTtydApLocations[i].id] = i;
    for (int i = 0; i < kPlaces; i++) {
      const TtydRandoLocation& l = kTtydRandoLocations[i];
      placeById[l.id] = i;
      ap[size_t(i)] = apById.at(l.id);
      placeByName[kTtydApLocations[ap[size_t(i)]].name] = i;
      if (!(l.tags & (RANDO_TAG_TROUBLE | RANDO_TAG_SHOP | RANDO_TAG_DAZZLE | RANDO_TAG_PIT_FLOOR | RANDO_TAG_COOKING)))
        node(l.rule);
    }
    for (const TtydRandoEdge& e : kTtydRandoEdges) node(e.rule);
    for (int64_t s : kTtydRandoStars) stars.insert(s);
  }
};
const Data& D() {
  static const Data d;
  return d;
}
const char* placeText(int i) { return kTtydApLocations[D().ap[size_t(i)]].name; }

// --- the world of a seed: its ways, with the gates, the areas' ways and the rides as the seed has them ---
struct Way {
  int from, to;
  PcRule rule;
};
struct World {
  std::vector<Way> ways;
  std::vector<char> on = std::vector<char>(size_t(kRegions), 0);
  std::vector<int> regionOf = std::vector<int>(kPlaces, 0); // where a place's room lies
  std::map<int, PcRule> more; // a place's own story rule
  std::vector<int> goal;
  explicit World(const Options& o) {
    const PcWorld& w = pcWorld();
    for (const char* r : w.regions) on[size_t(regionIndex(r))] = 1;
    // From logic 3 on the first rooms behind some ways are not the area's before them: where the way is mixed, only the
    // exit that leads there now takes him in, and what the way asks for stands at those rooms' far end.
    const bool rooms = o.pcLogic >= 3;
    auto behind = [&](const char* a, const char* b) -> const PcEntryRegion* {
      for (const PcEntryRegion& e : pcEntryRegions()) {
        if (rooms && std::string(e.from) == a && std::string(e.to) == b) return &e;
      }
      return nullptr;
    };
    for (int i = 0; i < kPlaces; i++) {
      regionOf[size_t(i)] = kTtydRandoLocations[i].region;
      const std::string script = kTtydApTargets[kTtydApLocations[D().ap[size_t(i)]].first].name;
      const std::string map = script.substr(0, script.find("::"));
      for (const PcEntryRegion& e : pcEntryRegions()) {
        if (!rooms || regionIndex(e.from) != kTtydRandoLocations[i].region) continue;
        for (const char* room : e.rooms) {
          if (map == room) regionOf[size_t(i)] = regionIndex(e.name);
        }
      }
    }
    auto ruleOf = [&](const char* a, const char* b) {
      for (const PcEdge& e : w.edges) {
        if (std::string(e.from) == a && std::string(e.to) == b) return e.rule;
      }
      std::fprintf(stderr, "rando_finds_solve: no way %s -> %s\n", a, b);
      std::exit(2);
    };
    std::set<std::pair<std::string, std::string>> gone;
    if (o.entrances & kEntranceMix) {
      const std::vector<int> t = doorTargets(o);
      const int first = int(pcRoomDoors().size()) * 2;
      for (size_t k = 0; k < pcWays().size(); k++) {
        const PcWay& a = pcWays()[k];
        const PcWay& b = pcWays()[size_t((t[size_t(first) + k * 2] - first) / 2)];
        gone.insert({a.from, a.to});
        const PcEntryRegion* in = behind(b.from, b.to);
        ways.push_back({regionIndex(a.from), regionIndex(in != nullptr ? in->name : b.to),
                        pcAll({behind(a.from, a.to) != nullptr ? pcTrue() : ruleOf(a.from, a.to),
                               in != nullptr ? pcTrue() : ruleOf(b.from, b.to)})});
      }
    }
    if (o.entrances & kEntranceTransports) {
      for (size_t k = 0; k < pcRides().size(); k++) {
        const PcRide& a = pcRides()[k];
        const PcRide& b = pcRides()[size_t(rideTarget(o, int(k)))];
        gone.insert({a.from, a.to});
        ways.push_back({regionIndex(a.from), regionIndex(b.to), pcAll({a.leave, b.arrive})});
      }
    }
    for (const PcEdge& e : w.edges) {
      if (const PcEntryRegion* in = behind(e.from, e.to)) {
        on[size_t(regionIndex(in->name))] = 1;
        ways.push_back({regionIndex(in->name), regionIndex(e.to), e.rule});
        if (!gone.count({e.from, e.to})) ways.push_back({regionIndex(e.from), regionIndex(in->name), pcTrue()});
        continue;
      }
      if (gone.count({e.from, e.to})) continue;
      std::string to = e.to;
      if (std::string(e.from).rfind("Rogueport Sewers", 0) == 0) {
        for (int g = 0; g < 4; g++) {
          if (to == pcGateRegions()[g]) {
            to = pcGateRegions()[gateTarget(o, g)];
            break;
          }
        }
      }
      ways.push_back({regionIndex(e.from), regionIndex(to), e.rule});
    }
    for (const auto* list : {&w.places, &w.hubScenes}) {
      for (const PcPlaceRule& p : *list) more[D().placeByName.at(p.location)] = p.rule;
    }
    for (int64_t id : w.goal) goal.push_back(D().placeById.at(id));
  }
};

// --- the player ---
bool lentMoves = false; // --moves
struct Player {
  const Options& o;
  const Result& r;
  const World& w;
  std::vector<int64_t> holds; // what each place gives
  std::vector<char> written;
  std::map<std::string, int> have; // by the logic's names
  std::vector<char> done = std::vector<char>(kPlaces, 0);
  std::vector<char> seen = std::vector<char>(size_t(kRegions), 0);
  std::vector<int> found; // kTtydApLocations indexes
  std::set<int> party;
  int starsHeld = 0, shines = 0;
  unsigned trips = 0;
  std::string stuck;

  Player(const Options& o_, const Result& r_, const World& w_) : o(o_), r(r_), w(w_) {
    holds.resize(kPlaces);
    written.assign(kPlaces, 0);
    for (int i = 0; i < kPlaces; i++) holds[size_t(i)] = kTtydRandoLocations[i].vanilla;
    for (const Placement& p : r.placements) {
      const int i = D().placeById.at(kTtydApLocations[p.location].id);
      holds[size_t(i)] = p.item;
      written[size_t(i)] = 1;
    }
    seen[RANDO_REGION_MENU] = 1;
  }
  int chapters() const {
    int n = 0;
    for (int g : w.goal) n += done[size_t(g)];
    return n;
  }
  int needStars() const { return o.goalStars > 0 && o.goalStars < 7 ? o.goalStars : 7; }
  bool door() const { return o.goalShines > 0 ? shines >= o.goalShines : starsHeld >= needStars(); }
  int count(const std::string& name) const {
    const auto it = have.find(name);
    return it == have.end() ? 0 : it->second;
  }
  bool node(int n) const {
    if (n < 0) return true;
    const TtydRandoNode& x = kTtydRandoNodes[n];
    switch (x.op) {
    case RANDO_HAS: return (x.first == 0 ? starsHeld : count(kTtydRandoItems[x.first].name)) >= x.count;
    case RANDO_REACH_LOCATION: return done[x.first] != 0;
    case RANDO_REACH_REGION: return seen[x.first] != 0;
    default: {
      int ok = 0;
      for (int k = 0; k < x.n; k++) ok += node(kTtydRandoKids[x.first + k]);
      return ok >= x.count;
    }
    }
  }
  bool rule(const PcRule& p) const {
    switch (p.op) {
    case PcRule::kTrue: return true;
    case PcRule::kHas:
      // (Rogueport's own scenes wait for chapters done; the star's scene and the star are one only while the stars lie
      // where the game has them)
      if (p.name == "stars") return chapters() >= p.count;
      return count(p.name) >= p.count;
    case PcRule::kGoal: return door();
    case PcRule::kReach: return done[size_t(D().placeByName.at(p.name))] != 0;
    case PcRule::kRegion: return seen[size_t(regionIndex(p.name))] != 0;
    case PcRule::kSince: // (a need the logic has from that version on)
      return p.kids.empty() ? o.pcLogic >= p.count : o.pcLogic < p.count || rule(p.kids[0]);
    case PcRule::kAll: return std::all_of(p.kids.begin(), p.kids.end(), [&](const PcRule& k) { return rule(k); });
    case PcRule::kAny: return std::any_of(p.kids.begin(), p.kids.end(), [&](const PcRule& k) { return rule(k); });
    }
    return false;
  }
  static bool side(const TtydRandoLocation& l) {
    return (l.tags & (RANDO_TAG_TROUBLE | RANDO_TAG_PIT_FLOOR | RANDO_TAG_DAZZLE | RANDO_TAG_COOKING)) != 0;
  }
  // what the player would pay there: the game's price of a shelf's find, or nothing (a shelf's own stock is never his)
  bool affords(int i) const {
    if (!(kTtydRandoLocations[i].tags & RANDO_TAG_SHOP)) return true;
    return written[size_t(i)] && (o.finds & kFindShops) && freeOnShelf(holds[size_t(i)]);
  }
  bool open(int i) const {
    const TtydRandoLocation& l = kTtydRandoLocations[i];
    if (done[size_t(i)] || !w.on[w.regionOf[size_t(i)]] || !seen[w.regionOf[size_t(i)]] || side(l) || !node(l.rule)) return false;
    const auto it = w.more.find(i);
    return it == w.more.end() || rule(it->second);
  }
  void take(int i) {
    done[size_t(i)] = 1;
    if (!affords(i)) return; // (seen on its shelf; nothing in hand)
    found.push_back(D().ap[size_t(i)]);
    const int64_t item = holds[size_t(i)];
    if (findGameItem(item) != 0) {
      // (no linked game, no design: nothing. --moves: the partner whose place a found one takes, his field moves with it)
      static const char* const kHosts[8] = {"", "Goombella", "Koops", "Bobbery", "Yoshi", "Flurrie", "Vivian", "Ms. Mowz"};
      static const int kPm64[9] = {0, 1, 2, 3, 4, 7, 6, 5, 6};
      static const int kPixl[14] = {0, 1, 2, 3, 6, 3, 4, 5, 6, 7, 2, 4, 5, 1};
      static const int kLuigi[7] = {0, 1, 3, 2, 5, 6, 4};
      int n = 0;
      const unsigned kind = findPartnerKind(item, &n);
      if (lentMoves && kind == kFindPm64) have[kHosts[kPm64[n]]]++;
      if (lentMoves && kind == kFindPixls) have[kHosts[kPixl[n]]]++;
      if (lentMoves && kind == kFindLuigi) have[kHosts[kLuigi[n]]]++;
      return;
    }
    if (D().stars.count(item)) {
      starsHeld++;
      return;
    }
    const std::string name = itemName(item);
    have[name]++;
    if (name == "Shine Sprite") shines++;
    if (const int p = partnerOf(item)) party.insert(p);
  }
  // the game's own question before a one-way trip, on the worst pouch: all he could eat or sell is gone
  bool gameLets(int trip) const {
    FileView f;
    f.pouch = [](int) { return 0; };
    f.partner = [this](int p) { return party.count(p) != 0; };
    f.stars = starsHeld;
    f.found = found;
    return pcTripCanEnd(o, r.placements, trip, heldOf(o, r.placements, f), found);
  }
  static int tripTo(int region) {
    const std::vector<PcTrip>& t = pcWorld().trips;
    for (size_t k = 0; k < t.size(); k++) {
      if (regionIndex(t[k].entry) == region) return int(k);
    }
    return -1;
  }
  // The trip played: only its own regions, until its end. False: he can't come back.
  bool ride(int k) {
    const PcTrip& t = pcWorld().trips[size_t(k)];
    std::vector<char> inside(size_t(kRegions), 0);
    for (const char* n : t.inside) inside[size_t(regionIndex(n))] = 1;
    const std::vector<char> outside = seen;
    const int end = t.exitPlace != nullptr ? D().placeByName.at(t.exitPlace) : -1;
    const int out = t.exitRegion != nullptr ? regionIndex(t.exitRegion) : -1;
    // (what he knew of the places outside still counts for a rule that asks for one; he can't go there)
    seen[size_t(regionIndex(t.entry))] = 1;
    bool ended = false;
    for (bool more = true; more;) {
      more = false;
      for (const Way& e : w.ways) {
        if (!seen[size_t(e.from)] || !inside[size_t(e.from)] || !rule(e.rule)) continue;
        if (e.to == out) ended = true;
        if (inside[size_t(e.to)] && !seen[size_t(e.to)]) seen[size_t(e.to)] = 1, more = true;
      }
      for (int i = 0; i < kPlaces; i++) {
        if (inside[w.regionOf[size_t(i)]] && open(i)) take(i), more = true;
      }
    }
    ended = ended || (end >= 0 && done[size_t(end)]);
    trips |= 1u << k;
    if (!ended) {
      stuck = std::string("took the trip to ") + t.entry + ", which the game let him, and can't come back";
      return false;
    }
    for (int g = 0; g < kRegions; g++) {
      if (inside[size_t(g)] && !t.revisit && o.finds != 0) seen[size_t(g)] = outside[size_t(g)];
    }
    if (out >= 0) seen[size_t(out)] = 1;
    return true;
  }
  // Plays to the end in an order of rng's; true: the Shadow Queen reached with what the goal asks for
  bool play(std::mt19937_64& rng) {
    const bool eager = rng() & 1; // (trips as soon as they're offered)
    for (;;) {
      std::vector<int> offers;
      bool moved = false;
      for (const Way& e : w.ways) {
        if (!seen[size_t(e.from)] || seen[size_t(e.to)] || !rule(e.rule)) continue;
        const int k = tripTo(e.to);
        if (k < 0) {
          seen[size_t(e.to)] = 1;
          moved = true;
        } else if (!(trips & 1u << k) && std::find(offers.begin(), offers.end(), k) == offers.end()) {
          offers.push_back(k);
        }
      }
      std::vector<int> places;
      for (int i = 0; i < kPlaces; i++) {
        if (open(i)) places.push_back(i);
      }
      if (!offers.empty() && (eager || (places.empty() && !moved))) {
        const int k = offers[size_t(rng() % offers.size())];
        if (gameLets(k)) {
          if (!ride(k)) return false;
          continue;
        }
      }
      if (!places.empty()) {
        // (a few at a time, so the orders differ where it matters)
        for (size_t n = 1 + rng() % 4; n > 0 && !places.empty(); n--) {
          const size_t at = size_t(rng() % places.size());
          take(places[at]);
          places.erase(places.begin() + long(at));
        }
        continue;
      }
      if (moved) continue;
      bool went = false;
      for (int k : offers) {
        if (gameLets(k)) {
          if (!ride(k)) return false;
          went = true;
          break;
        }
      }
      if (!went) break;
    }
    if (!door()) stuck = "the Thousand-Year Door stays shut";
    else if (!seen[size_t(regionIndex("Shadow Queen"))]) stuck = "the Shadow Queen is never reached";
    return stuck.empty();
  }
};

bool plainSeeds = false; // --plain: the same seeds with none of the finds, to see what the logic alone does

Options drawn(uint64_t n) {
  std::mt19937_64 rng(n * 0x9E3779B97F4A7C15ull + 71);
  auto one = [&](unsigned of) { return unsigned(rng() % of); };
  Options o;
  o.seed = "FINDS" + std::to_string(n);
  o.logic = one(5) == 0 ? kVanillaStory : kPaperCut;
  o.pools = kItems | (one(4) ? kBadges : 0u) | (one(4) ? kStarPieces : 0u) | (one(4) ? kShineSprites : 0u);
  // each option alone, all together, and any mix
  const unsigned kind = one(8);
  o.finds = kind == 0 ? unsigned(kFindAll) : kind == 1 ? 1u << one(10) : unsigned(rng()) & kFindAll;
  if (kind == 2) o.finds |= kFindStars | kFindShops;
  o.designs = unsigned(rng()) & 0xFFu;
  if (o.logic == kPaperCut) {
    o.goalStars = one(2) ? 0 : int(one(8));
    o.goalShines = one(5) == 0 ? int(5 * (1 + one(7))) : 0;
    o.entrances = (one(4) == 0 ? unsigned(kEntranceGates) : 0u) | (one(5) == 0 ? unsigned(kEntranceMix) : 0u) |
                  (one(5) == 0 ? unsigned(kEntranceTransports) : 0u);
  }
  o.extra = unsigned(rng()) & (kExtraShops | kExtraTroubles | kExtraMystery | kExtraPm64 | kExtraMoves);
  if (plainSeeds) o.finds = 0;
  return o;
}

std::string settingsText(const Options& o) {
  char t[200];
  std::snprintf(t, sizeof(t), "%s logic %d pools %u finds %u designs %u goal %d/%d extra %u entrances %u", o.seed.c_str(),
                o.logic, o.pools, o.finds, o.designs, o.goalStars, o.goalShines, o.extra, o.entrances);
  return t;
}

struct Tally {
  int made = 0, notMade = 0, pc = 0, plays = 0, neededOnShelf = 0, starsMoved = 0, partners = 0, badges = 0, left = 0;
  int onShelf = 0, inPit = 0, early = 0;
  std::map<std::string, int> why; // what couldn't be made
};

// One seed; the problems found
std::vector<std::string> check(const Options& o, Tally& t, bool detail) {
  std::vector<std::string> bad;
  const Result r = generate(o);
  if (!r.ok) {
    t.notMade++;
    t.why[r.error]++;
    return bad;
  }
  t.made++;
  const Result again = generate(o);
  if (again.spoiler != r.spoiler || again.placements.size() != r.placements.size()) bad.push_back("made twice, not the same");
  // what the seed holds
  std::map<int64_t, int> finds, stars;
  std::set<int> used;
  for (const Placement& p : r.placements) {
    const TtydApLocation& loc = kTtydApLocations[p.location];
    const TtydRandoLocation& l = kTtydRandoLocations[D().placeById.at(loc.id)];
    if (!used.insert(p.location).second) bad.push_back(std::string("two things at ") + loc.name);
    if (D().stars.count(p.item)) stars[p.item]++;
    const int rom = gameItemOf(p.item);
    const bool offWorld = (l.tags & (RANDO_TAG_SHOP | RANDO_TAG_PIT_FLOOR | RANDO_TAG_DAZZLE | RANDO_TAG_STAR)) != 0;
    if (offWorld && (rom == 0x79 || (rom == 0x53 && !findGameItem(p.item))) && !(l.tags & RANDO_TAG_STAR && p.item == l.vanilla))
      bad.push_back(std::string("coins at ") + loc.name);
    if (findGameItem(p.item) != 0) {
      finds[p.item]++;
      const bool partner = findPartnerKind(p.item, nullptr) != 0;
      (partner ? t.partners : t.badges)++;
      t.onShelf += (l.tags & RANDO_TAG_SHOP) != 0;
      t.inPit += (l.tags & (RANDO_TAG_PIT_FLOOR | RANDO_TAG_DAZZLE)) != 0;
      if (partner && (l.tags & (RANDO_TAG_TROUBLE | RANDO_TAG_PIT_FLOOR | RANDO_TAG_DAZZLE)))
        bad.push_back(std::string("a partner at ") + loc.name);
    }
    if ((l.tags & RANDO_TAG_SHOP) && storyShelf(loc.id)) bad.push_back(std::string("a shelf the story buys from: ") + loc.name);
    if ((l.tags & (RANDO_TAG_TROUBLE | RANDO_TAG_PIT_FLOOR | RANDO_TAG_DAZZLE)) && p.item != l.vanilla &&
        (partnerOf(p.item) || D().stars.count(p.item) || paperCutPoolOf(p.item) == kKeyItems))
      bad.push_back(std::string("a needed thing at ") + loc.name + ": " + itemName(p.item));
    if (o.logic == kVanillaStory && p.item != l.vanilla) {
      if (paperCutPoolOf(p.item) == kKeyItems || D().stars.count(p.item) || D().asked.count(itemName(p.item)))
        bad.push_back(std::string("the story's own ") + itemName(p.item) + " moved to " + loc.name);
      // (a shelf sells its own stock again once its find is sold, so what the story asks for is still there)
      if (!(l.tags & RANDO_TAG_SHOP) && D().asked.count(itemName(l.vanilla)))
        bad.push_back(std::string("the story's own ") + itemName(l.vanilla) + " left " + loc.name);
    }
  }
  for (const auto& [item, n] : finds) {
    if (n != 1) bad.push_back(std::string(itemName(item)) + " placed " + std::to_string(n) + " times");
  }
  const int asked = int(findList(o.logic == kVanillaStory ? [&] {
                      Options c = o;
                      c.finds &= ~unsigned(kFindStars);
                      return c;
                    }() : o).size());
  if (int(finds.size()) != r.finds || r.finds + r.findsLeft != asked) bad.push_back("the count of the finds is wrong");
  t.left += r.findsLeft;
  if (o.logic == kVanillaStory) {
    if (!stars.empty()) bad.push_back("a Crystal Star moved in the game's own story");
    return bad;
  }
  t.pc++;
  if ((o.finds & kFindStars) && stars.size() != 7) bad.push_back("not every Crystal Star is placed");
  t.starsMoved += (o.finds & kFindStars) != 0;
  const World w(o);
  std::mt19937_64 rng(seedHash(o.seed));
  for (int play = 0; play < 6; play++) {
    Player p(o, r, w);
    t.plays++;
    const bool ok = p.play(rng);
    if (ok && play == 0) {
      // everything placed can be found by him in the end: partners and stars above all
      for (const Placement& q : r.placements) {
        const int i = D().placeById.at(kTtydApLocations[q.location].id);
        const bool shelf = (kTtydRandoLocations[i].tags & RANDO_TAG_SHOP) != 0;
        if (shelf && (partnerOf(q.item) || paperCutPoolOf(q.item) == kKeyItems || D().stars.count(q.item))) t.neededOnShelf++;
        if ((findPartnerKind(q.item, nullptr) || D().stars.count(q.item)) && !p.done[size_t(i)])
          bad.push_back(std::string(itemName(q.item)) + " can't be found at " + placeText(i));
      }
      if ((o.finds & kFindStars) && p.starsHeld != 7) bad.push_back("a Crystal Star is out of a coinless player's reach");
    }
    if (ok) continue;
    bad.push_back("play " + std::to_string(play) + ": " + p.stuck);
    if (detail) {
      std::printf("  stars held %d, chapters done %d, Shine Sprites %d; not found:\n", p.starsHeld, p.chapters(), p.shines);
      for (int i = 0; i < kPlaces; i++) {
        const int64_t item = p.holds[size_t(i)];
        if (!p.done[size_t(i)] && w.on[w.regionOf[size_t(i)]] &&
            (partnerOf(item) || D().stars.count(item) || paperCutPoolOf(item) == kKeyItems))
          std::printf("    %s at %s\n", itemName(item), placeText(i));
      }
    }
    break;
  }
  return bad;
}

// --tables: what each option adds, for a checker of another's (tab-separated, a row's kind first)
int tables() {
  static const std::pair<unsigned, const char*> kOptions[] = {
      {kFindStars, "crystal_stars"}, {kFindBadges, "paper_cut_badges"}, {kFindDesigns, "your_badges"},
      {kFindPm64Badges, "pm64_badges"}, {kFindShops, "shop_finds"}, {kFindPit, "pit_and_dazzle"},
      {kFindPm64, "pm64_partners"}, {kFindPixls, "pixls"}, {kFindLuigi, "luigis_partners"}, {kFindKersti, "kersti"}};
  std::printf("#option\tbit\tname\n#item\toption\titem_id\tgame_item\tname\tneeded_by_a_rule\tshelf_price\n"
              "#place\toption\tlocation_id\tname\tmay_hold_needed\tfound_by(0 GSW >= value, 1 GSWF)\toffset\tvalue\n"
              "#kept\tlocation_id\tname\twhy\n#rule\ttext\n");
  for (const auto& [bit, name] : kOptions) std::printf("option\t%u\t%s\n", bit, name);
  for (const auto& [bit, name] : kOptions) {
    Options o;
    o.logic = kPaperCut;
    o.finds = bit;
    o.designs = 0xFF;
    for (int64_t item : findItems(o))
      std::printf("item\t%u\t%lld\t%d\t%s\t0\t%s\n", bit, (long long)item, findGameItem(item), itemName(item),
                  freeOnShelf(item) ? "0" : "the item's own");
  }
  for (int64_t star : D().stars) std::printf("item\t%u\t%lld\t%d\t%s\t1\t0\n", unsigned(kFindStars), (long long)star, gameItemOf(star), itemName(star));
  for (const FindPlace& p : findPlaces()) {
    for (const TtydApLocation& l : kTtydApLocations) {
      if (l.id == p.location)
        std::printf("place\t%u\t%lld\t%s\t%d\t%d\t%d\t%d\n", p.option, (long long)l.id, l.name, int(p.needed), l.gswType, l.gswOffset, l.gswValue);
    }
  }
  for (const TtydApLocation& l : kTtydApLocations) {
    if (storyShelf(l.id)) std::printf("kept\t%lld\t%s\tthe story buys from this shelf\n", (long long)l.id, l.name);
    if (std::strstr(l.name, "Pit of 100 Trials Floor 50") != nullptr) std::printf("kept\t%lld\t%s\tthe Strange Sack\n", (long long)l.id, l.name);
  }
  std::printf("rule\tan added item or partner is never named by a rule: a player who can use none of them must still finish\n"
              "rule\twith crystal_stars, a star held is not its chapter done: a chapter is done when its star's place is reached\n"
              "rule\tthe Thousand-Year Door counts stars held, Rogueport's chapter rules count chapters done\n"
              "rule\ta needed thing or a partner on a shelf costs 0; a shelf sells its find once, then its own stock\n"
              "rule\tnothing needed and no added partner at a trouble, in the Pit, at Dazzle's, inside the moon trip (its ending star aside)"
              " or at a key's place the story can pass\n"
              "rule\tan added PM64 partner or Pixl whose place's own TTYD partner hasn't joined comes along but does no field move\n");
  return 0;
}

// --list A B: seeds A to B - 1 as placements
int list(long long a, long long b) {
  std::printf("#seed\tnumber\tsettings\n#placed\tlocation_id\titem_id\tgame_item\tfree_on_a_shelf\n#stock\tlocation_id\titem_id(after its find)\n");
  for (long long n = a; n < b; n++) {
    const Options o = drawn(uint64_t(n));
    const Result r = generate(o);
    std::printf("seed\t%lld\t%s%s\n", n, settingsText(o).c_str(), r.ok ? "" : "\tNOT MADE");
    for (const Placement& p : r.placements)
      std::printf("placed\t%lld\t%lld\t%d\t%d\n", (long long)kTtydApLocations[p.location].id, (long long)p.item, gameItemOf(p.item), int(freeOnShelf(p.item)));
    for (const auto& [at, item] : r.stock) std::printf("stock\t%lld\t%lld\n", (long long)kTtydApLocations[at].id, (long long)item);
  }
  return 0;
}

} // namespace

int main(int argc, char** argv) {
  int seeds = 400, threads = 4;
  long long first = 0, one = -1;
  for (int i = 1; i < argc; i++) {
    if (std::strcmp(argv[i], "--threads") == 0 && i + 1 < argc) threads = std::max(1, std::atoi(argv[++i]));
    else if (std::strcmp(argv[i], "--first") == 0 && i + 1 < argc) first = std::atoll(argv[++i]);
    else if (std::strcmp(argv[i], "--seed") == 0 && i + 1 < argc) one = std::atoll(argv[++i]);
    else if (std::strcmp(argv[i], "--plain") == 0) plainSeeds = true;
    else if (std::strcmp(argv[i], "--moves") == 0) lentMoves = true;
    else if (std::strcmp(argv[i], "--tables") == 0) return tables();
    else if (std::strcmp(argv[i], "--list") == 0 && i + 2 < argc) return list(std::atoll(argv[i + 1]), std::atoll(argv[i + 2]));
    else seeds = std::atoi(argv[i]);
  }
  if (one >= 0) {
    Tally t;
    const Options o = drawn(uint64_t(one));
    std::printf("%s\n", settingsText(o).c_str());
    const std::vector<std::string> bad = check(o, t, true);
    for (const auto& [why, n] : t.why) std::printf("  not made: %s\n", why.c_str());
    for (const std::string& b : bad) std::printf("  %s\n", b.c_str());
    if (t.made) std::printf("%s", generate(o).spoiler.c_str());
    return bad.empty() ? 0 : 1;
  }
  (void)D();
  (void)pcWorld();
  std::atomic<int> next{0};
  std::mutex lock;
  Tally sum;
  int failed = 0;
  std::vector<std::thread> pool;
  for (int k = 0; k < threads; k++) {
    pool.emplace_back([&] {
      Tally mine;
      for (int n; (n = next++) < seeds;) {
        const Options o = drawn(uint64_t(first + n));
        const std::vector<std::string> bad = check(o, mine, false);
        if (bad.empty()) continue;
        std::lock_guard<std::mutex> hold(lock);
        if (failed++ < 20) std::printf("FAIL %lld (%s): %s\n", first + n, settingsText(o).c_str(), bad[0].c_str());
      }
      std::lock_guard<std::mutex> hold(lock);
      sum.made += mine.made, sum.notMade += mine.notMade, sum.pc += mine.pc, sum.plays += mine.plays;
      sum.neededOnShelf += mine.neededOnShelf, sum.starsMoved += mine.starsMoved, sum.partners += mine.partners;
      sum.badges += mine.badges, sum.left += mine.left, sum.onShelf += mine.onShelf, sum.inPit += mine.inPit;
      for (const auto& [why, c] : mine.why) sum.why[why] += c;
    });
  }
  for (std::thread& t : pool) t.join();
  std::printf("%d seeds: %d made (%d open world, %d plays, %d with the Crystal Stars anywhere), %d not made\n", seeds, sum.made,
              sum.pc, sum.plays, sum.starsMoved, sum.notMade);
  std::printf("finds: %d partners, %d badges, %d of them on a shelf, %d in the Pit or at Dazzle's; %d with no place left; "
              "%d needed things on a shelf for nothing\n",
              sum.partners, sum.badges, sum.onShelf, sum.inPit, sum.left, sum.neededOnShelf);
  for (const auto& [why, c] : sum.why) std::printf("  not made, %d: %s\n", c, why.c_str());
  // (a seed that can't be made is told to the player before a file is started; more than a few in a hundred would be a
  // fault of the options, not of a seed)
  const bool fewLost = sum.notMade * 20 <= seeds;
  std::printf("%s: %d failed\n", failed == 0 && fewLost ? "PASS" : "FAIL", failed);
  return failed == 0 && fewLost ? 0 : 1;
}
