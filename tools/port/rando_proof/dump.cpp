// The generator's own seeds and logic as JSON for the softlock checker (tools/port/rando_proof): rando_gen.cpp itself,
// included whole so its logic after the options (tricks, shuffled ways) can be written out as it is in force.
//   dump <first> <count> <pools> <goalStars> <goalShines> <level> <tricks> <extra> <entrances> [finds designs] [pcLogic]
//   dump --seed TEXT <pools> ... : one seed by its text
#include "../../../port/archipelago/rando_gen.cpp"

#include <cstdio>
#include <cstdlib>

using namespace ttyd_rando;

namespace {
void str(const std::string& s) {
  std::putchar('"');
  for (char c : s) {
    if (c == '"' || c == '\\') std::putchar('\\');
    std::putchar(c);
  }
  std::putchar('"');
}
// a place as its kTtydApLocations index
int ap(int logicIndex) { return apLocation(kTtydRandoLocations[logicIndex].id); }

void rule(int n) {
  if (n < 0) {
    std::printf("[\"yes\"]");
    return;
  }
  const TtydRandoNode& x = kTtydRandoNodes[n];
  if (x.op == RANDO_HAS) {
    std::printf("[\"has\",");
    str(x.first == kStarsItem ? "*star" : kTtydRandoItems[x.first].name); // (the apworld's: stars in hand, not chapters done)
    std::printf(",%d]", x.count);
  } else if (x.op == RANDO_REACH_LOCATION) {
    std::printf("[\"place\",%d]", ap(x.first));
  } else if (x.op == RANDO_REACH_REGION) {
    std::printf("[\"region\",%d]", x.first);
  } else {
    std::printf("[\"of\",%d", x.count);
    for (int k = 0; k < x.n; k++) {
      std::putchar(',');
      rule(kTtydRandoKids[x.first + k]);
    }
    std::putchar(']');
  }
}
void rule(const PcRule& r, const PcLogic& L) {
  switch (r.op) {
  case PcRule::kTrue: std::printf("[\"yes\"]"); return;
  case PcRule::kHas:
    std::printf("[\"has\",");
    str(r.name);
    std::printf(",%d]", r.count);
    return;
  case PcRule::kReach: std::printf("[\"place\",%d]", ap(L.locationIndex.at(r.name))); return;
  case PcRule::kRegion: std::printf("[\"region\",%d]", PcLogic::region(r.name.c_str())); return;
  case PcRule::kGoal: std::printf("[\"goal\"]"); return;
  case PcRule::kSince: // (a need only from that version on; without one, the version itself)
    if (r.kids.empty() ? tLogicVersion >= r.count : tLogicVersion < r.count) std::printf("[\"yes\"]");
    else if (r.kids.empty()) std::printf("[\"of\",1]");
    else rule(r.kids[0], L);
    return;
  default:
    std::printf("[\"of\",%d", r.op == PcRule::kAll ? int(r.kids.size()) : 1);
    for (const PcRule& k : r.kids) {
      std::putchar(',');
      rule(k, L);
    }
    std::putchar(']');
  }
}
void logic(const Options& o) {
  TricksScope scope(o);
  const PcLogic& L = pcLogic();
  std::printf("{\"edges\":[");
  bool first = true;
  for (const PcLogic::Edge& e : L.edges) {
    std::printf("%s[%d,%d,", first ? "" : ",", e.from, e.to);
    rule(*e.rule, L);
    std::putchar(']');
    first = false;
  }
  std::printf("],\"places\":{");
  first = true;
  for (int i = 0; i < kLocationCount; i++) {
    if (ap(i) < 0) continue;
    std::printf("%s\"%d\":[%d,[\"of\",2,", first ? "" : ",", ap(i), L.regionAt[i]);
    if (L.replaced[i] != nullptr) rule(*L.replaced[i], L);
    else rule(kTtydRandoLocations[i].rule);
    std::putchar(',');
    if (L.extra[i] != nullptr) rule(*L.extra[i], L);
    else std::printf("[\"yes\"]");
    std::printf("],%lld,%d]", static_cast<long long>(kTtydRandoLocations[i].vanilla), kTtydRandoLocations[i].tags);
    first = false;
  }
  std::printf("},\"trips\":[");
  first = true;
  for (const PcLogic::Trip& t : L.trips) {
    std::printf("%s{\"entry\":%d,\"exitPlace\":%d,\"exitRegion\":%d,\"revisit\":%d,\"inside\":[", first ? "" : ",", t.entry,
                t.exitPlace >= 0 ? ap(t.exitPlace) : -1, t.exitRegion, t.revisit ? 1 : 0);
    bool f2 = true;
    for (int r = 0; r < PcLogic::regionCount(); r++) {
      if (!t.inside[r]) continue;
      std::printf("%s%d", f2 ? "" : ",", r);
      f2 = false;
    }
    std::printf("]}");
    first = false;
  }
  std::printf("],\"goal\":[");
  first = true;
  for (int g : L.goal) {
    std::printf("%s%d", first ? "" : ",", ap(g));
    first = false;
  }
  std::printf("]}");
}
} // namespace

int main(int argc, char** argv) {
  int a = 1;
  std::string text;
  long firstSeed = 0, count = 1;
  auto next = [&](long d) { return a < argc ? std::strtol(argv[a++], nullptr, 0) : d; };
  if (argc > 2 && std::string(argv[1]) == "--seed") {
    text = argv[2];
    a = 3;
  } else {
    firstSeed = next(0);
    count = next(1);
  }
  Options o;
  const char* w = std::getenv("RANDO_LOGIC"); // (0: the classic randomizer, the game's own story)
  o.logic = w != nullptr ? std::atoi(w) : int(kPaperCut);
  o.pools = unsigned(next(0x0F));
  o.goalStars = int(next(0));
  o.goalShines = int(next(0));
  o.logicLevel = int(next(0));
  o.tricks = unsigned(next(0));
  o.extra = unsigned(next(0));
  o.entrances = unsigned(next(0));
  o.finds = unsigned(next(0));
  o.designs = unsigned(next(0));
  o.pcLogic = int(next(Options::kPcLogicVersion));
  std::printf("{\"options\":[%u,%d,%d,%d,%u,%u,%u,%d],\"regions\":[", o.pools, o.goalStars, o.goalShines, o.logicLevel, o.tricks,
              o.extra, o.entrances, o.pcLogic);
  for (int r = 0; r < PcLogic::regionCount(); r++) { // (the rooms behind a mixed way are regions of their own at the end)
    std::printf("%s", r ? "," : "");
    str(r < RANDO_REGION_COUNT ? kTtydRandoRegions[r] : pcEntryRegions()[size_t(r - RANDO_REGION_COUNT)].name);
  }
  std::printf("],\n\"items\":{");
  bool first = true;
  for (const auto& n : kTtydRandoItemNames) {
    std::printf("%s\"%lld\":[", first ? "" : ",", static_cast<long long>(n.id));
    str(n.name);
    std::printf(",%d,%d,%d]", gameItemOf(n.id), partnerOf(n.id), isStar(n.id) ? 1 : 0);
    first = false;
  }
  std::printf("},\n\"names\":[");
  for (int i = 0; i < kItemCount; i++) {
    std::printf("%s[", i ? "," : "");
    str(kTtydRandoItems[i].name);
    std::printf(",%lld]", static_cast<long long>(kTtydRandoItems[i].id));
  }
  std::printf("],\n\"seeds\":[\n");
  for (long s = 0; s < count; s++) {
    o.seed = text.empty() ? seedText(uint64_t(firstSeed + s) * 104729u + 17u) : text;
    const Result r = generate(o);
    std::printf("%s{\"seed\":", s ? ",\n" : "");
    str(o.seed);
    std::printf(",\"ok\":%d,\"error\":", r.ok ? 1 : 0);
    str(r.error);
    if (o.logic == kPaperCut && (s == 0 || o.entrances != 0)) {
      std::printf(",\"logic\":");
      logic(o);
    }
    std::printf(",\"gates\":[%d,%d,%d,%d],\"rides\":[%d,%d,%d],\"at\":[", gateTarget(o, 0), gateTarget(o, 1), gateTarget(o, 2),
                gateTarget(o, 3), rideTarget(o, 0), rideTarget(o, 1), rideTarget(o, 2));
    first = true;
    for (const Placement& p : r.placements) {
      std::printf("%s[%d,%lld,%d]", first ? "" : ",", p.location, static_cast<long long>(p.item), p.shuffled ? 1 : 0);
      first = false;
    }
    std::printf("]");
    if (o.entrances & (kEntranceRooms | kEntranceMix)) {
      std::printf(",\"doors\":[");
      const std::vector<int> d = doorTargets(o);
      for (size_t i = 0; i < d.size(); i++) std::printf("%s[\"%s\",\"%s\",%d]", i ? "," : "", doorHalves()[i].map, doorHalves()[i].bero, d[i]);
      std::printf("]");
    }
    std::printf(",\"order\":[");
    const auto spheres = o.logic == kPaperCut && std::getenv("RANDO_NO_ORDER") == nullptr ? playthrough(o, r.placements) : decltype(playthrough(o, r.placements)){};
    for (size_t k = 0; k < spheres.size(); k++) {
      std::printf("%s[", k ? "," : "");
      for (size_t i = 0; i < spheres[k].size(); i++) std::printf("%s%d", i ? "," : "", spheres[k][i]);
      std::printf("]");
    }
    std::printf("]}");
  }
  std::printf("\n]}\n");
  return 0;
}
