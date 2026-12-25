// rando_stuck_min: the fewest things in hand that let a player into a room, by the open world's own logic
// (docs/TESTING.md, "Stuck on purpose"; tools/port/rando_stuck.py runs it). On the host, without the game.
//
//   rando_stuck_min [--tries N] [--seed TEXT] ROOM|"Place name"|@Region ...
//
// For each: from everything in hand, one thing after another is taken away in a random order (the seed's) while the
// logic still reaches it, over and over: every different smallest set is a line
//   <asked>|<stars>|<party ids>|<game item ids>|<names>
// A room (gon_05) is reached with any of its own places; with none of its own, "none".
#include "../../port/archipelago/pc_world.h"
#include "../../port/archipelago/rando_gen.h"
#include "../../port/archipelago/ttyd_ap_data.h"
#include "../../port/archipelago/ttyd_rando_logic.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <set>
#include <string>
#include <vector>

using namespace ttyd_rando;

namespace {
constexpr int kApLocs = int(sizeof(kTtydApLocations) / sizeof(kTtydApLocations[0]));
constexpr int kLocs = int(sizeof(kTtydRandoLocations) / sizeof(kTtydRandoLocations[0]));
constexpr int kItemCount = int(sizeof(kTtydRandoItems) / sizeof(kTtydRandoItems[0]));

// copies a rule may ask for of one item
int mostAsked(int item) {
  int n = 1;
  for (const TtydRandoNode& x : kTtydRandoNodes) {
    if (x.op == RANDO_HAS && x.first == item) n = std::max(n, int(x.count));
  }
  const std::string name = kTtydRandoItems[item].name;
  if (name.rfind("Progressive", 0) == 0) n = 2;
  if (name.rfind("Palace Key (", 0) == 0) n = 8;
  return n;
}
} // namespace

int main(int argc, char** argv) {
  int tries = 40;
  std::string seed = "STUCK";
  std::vector<std::string> asked;
  for (int i = 1; i < argc; i++) {
    if (!std::strcmp(argv[i], "--tries") && i + 1 < argc) tries = std::atoi(argv[++i]);
    else if (!std::strcmp(argv[i], "--seed") && i + 1 < argc) seed = argv[++i];
    else asked.push_back(argv[i]);
  }
  Options o;
  o.seed = "STUCK";
  o.logic = kPaperCut;
  o.pools = 31;
  // each place with nothing in it (what is found on the way must not count) and every one asked about
  std::vector<Placement> places;
  for (int i = 0; i < kApLocs; i++) places.push_back({i, 0, true});
  std::vector<int64_t> all;
  for (int i = 0; i < kItemCount; i++) {
    if (kTtydRandoItems[i].id == 0) continue;
    for (int n = mostAsked(i); n > 0; n--) all.push_back(kTtydRandoItems[i].id);
  }
  all.push_back(itemByName("Briefcase")); // (Paper Cut's own rule names it, the apworld's don't)
  for (int64_t s : kTtydRandoStars) all.push_back(s);
  std::mt19937_64 rng(seedHash(seed));
  for (const std::string& a : asked) {
    std::set<int> want;
    for (int i = 0; i < kApLocs; i++) {
      const TtydApLocation& l = kTtydApLocations[i];
      if (a == l.name) want.insert(i);
      for (int t = l.first; t < l.first + l.count; t++) {
        if (std::strncmp(kTtydApTargets[t].name, (a + "::").c_str(), a.size() + 2) == 0) want.insert(i);
      }
      if (a[0] != '@') continue;
      for (int k = 0; k < kLocs; k++) {
        if (kTtydRandoLocations[k].id == l.id && a.substr(1) == kTtydRandoRegions[kTtydRandoLocations[k].region]) want.insert(i);
      }
    }
    auto reaches = [&](const std::vector<int64_t>& held) {
      for (const Tracked& t : track(o, places, held, {})) {
        if (t.reachable && want.count(t.location)) return true;
      }
      return false;
    };
    if (want.empty() || !reaches(all)) {
      std::printf("%s|none\n", a.c_str());
      continue;
    }
    std::set<std::string> sets;
    for (int n = 0; n < tries; n++) {
      std::vector<int64_t> held = all;
      for (size_t i = held.size(); i > 1; i--) std::swap(held[i - 1], held[rng() % i]);
      for (size_t i = 0; i < held.size();) {
        std::vector<int64_t> less = held;
        less.erase(less.begin() + long(i));
        if (reaches(less)) held = less; else i++;
      }
      int stars = 0;
      std::string party, items, names;
      std::sort(held.begin(), held.end());
      for (int64_t h : held) {
        if (std::find(std::begin(kTtydRandoStars), std::end(kTtydRandoStars), h) != std::end(kTtydRandoStars)) {
          stars++;
          continue;
        }
        names += (names.empty() ? "" : ", ") + std::string(itemName(h));
        const int p = partnerOf(h);
        if (p != 0) party += (party.empty() ? "" : ",") + std::to_string(p);
        else items += (items.empty() ? "" : ",") + std::to_string(gameItemOf(h));
      }
      sets.insert(std::to_string(stars) + "|" + party + "|" + items + "|" + names);
    }
    for (const std::string& s : sets) std::printf("%s|%s\n", a.c_str(), s.c_str());
    std::fflush(stdout);
  }
  return 0;
}
