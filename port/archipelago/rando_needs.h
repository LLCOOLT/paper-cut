// What the way to a seed's end can ask for: the items named by a rule of a way or of a place on it, in the apworld's
// tables (ttyd_rando_logic.h) and in Paper Cut's own world (pc_world.h), the tricks' rules too. Not what only a
// trouble, a dish, a shop, the Pit or Dazzle asks for: nothing on the way counts on those (Jammin' Jelly, named by
// four of Zess T.'s dishes alone). For the checks, which ask where such an item may not wait: rando_fullrun.cpp in
// the game, tests/port/rando_solve.cpp without it. The generator has its own say (rando_gen.cpp) and doesn't use this.
#pragma once

#include "pc_world.h"
#include "rando_gen.h"
#include "ttyd_ap_data.h"
#include "ttyd_rando_logic.h"

#include <functional>
#include <set>
#include <string>

namespace ttyd_rando {

inline bool storyNeeds(int64_t item, int goalShines) {
  static const std::set<int64_t> named = [] {
    std::set<int64_t> out;
    std::set<int> places; // (reached by a rule: its own rule counts too, a side place's as well)
    std::function<void(int)> node, place;
    std::function<void(const PcRule&)> rule;
    node = [&](int n) {
      if (n < 0) return;
      const TtydRandoNode& x = kTtydRandoNodes[n];
      if (x.op == RANDO_HAS) {
        if (kTtydRandoItems[x.first].id != 0) out.insert(kTtydRandoItems[x.first].id);
      } else if (x.op == RANDO_REACH_LOCATION) {
        place(x.first);
      } else if (x.op != RANDO_REACH_REGION) {
        for (int k = 0; k < x.n; k++) node(kTtydRandoKids[x.first + k]);
      }
    };
    place = [&](int at) {
      if (places.insert(at).second) node(kTtydRandoLocations[at].rule);
    };
    rule = [&](const PcRule& r) {
      if (r.op == PcRule::kHas) {
        if (const int64_t id = itemByName(r.name.c_str())) out.insert(id);
      } else if (r.op == PcRule::kReach) {
        for (const TtydApLocation& l : kTtydApLocations) {
          if (r.name != l.name) continue;
          for (int i = 0; i < int(sizeof(kTtydRandoLocations) / sizeof(kTtydRandoLocations[0])); i++) {
            if (kTtydRandoLocations[i].id == l.id) place(i);
          }
        }
      }
      for (const PcRule& k : r.kids) rule(k);
    };
    for (int i = 0; i < int(sizeof(kTtydRandoLocations) / sizeof(kTtydRandoLocations[0])); i++) {
      if (!(kTtydRandoLocations[i].tags & (RANDO_TAG_TROUBLE | RANDO_TAG_SHOP | RANDO_TAG_DAZZLE | RANDO_TAG_PIT_FLOOR |
                                           RANDO_TAG_COOKING))) {
        place(i);
      }
    }
    for (const TtydRandoEdge& e : kTtydRandoEdges) node(e.rule);
    const PcWorld& w = pcWorld();
    for (const PcEdge& e : w.edges) rule(e.rule);
    for (const PcPlaceRule& p : w.places) rule(p.rule);
    for (const PcPlaceRule& p : w.hubScenes) rule(p.rule);
    for (const PcTrick& t : pcTricks()) {
      for (const PcEdge& e : t.edges) rule(e.rule);
      for (const PcPlaceRule& p : t.replace) rule(p.rule);
    }
    for (int64_t star : kTtydRandoStars) out.insert(star);
    return out;
  }();
  // (a partner always: none may wait at a trouble, the two no rule names either)
  if (item == 0) return false;
  if (partnerOf(item) != 0 || named.count(item) != 0) return true;
  static const int64_t shine = itemByName("Shine Sprite");
  return goalShines > 0 && item == shine;
}

} // namespace ttyd_rando
