// ap_place_flags_test: a place found in an Archipelago slot's game (port/archipelago/ap_place_flags.h) is still found
// after the game was closed or a file loaded, so a find made while the link was down is sent at the next connection;
// and finding it marks no other place. Every place of the apworld, each on a save of its own. Run by CTest.
#include "../../port/archipelago/ap_place_flags.h"
#include "../../port/archipelago/ttyd_ap_data.h"

#include <cstdio>
#include <cstring>
#include <set>

static unsigned char sWords[2048], sFlags[8192];
static int sBad;

static void check(bool ok, const char* what, const char* which) {
  if (!ok) {
    std::printf("FAIL: %s: %s\n", what, which);
    sBad++;
  }
}

int main() {
  const ttyd_ap::PlaceSave save = {[](int f) { return int(sFlags[f]); }, [](int f) { sFlags[f] = 1; },
                                   [](int w) { return int(sWords[w]); },
                                   [](int w, int v) { sWords[w] = static_cast<unsigned char>(v); }};
  // the counters kept another way: Goombella's and Power Smash's by the story (ttyd_ap.cpp's kStoryPlaces), Dazzle's
  // rewards by their count, which the game's side writes itself (portApDazzleTaken)
  const auto elsewhere = [](const TtydApLocation& l) { return l.gswType == 0 && (l.gswOffset == 1700 || l.gswOffset == 1726); };
  int places = 0, counters = 0;
  for (const TtydApLocation& l : kTtydApLocations) {
    if ((l.flags & TTYD_AP_TATTLE) || l.gswOffset == 0) continue; // (a tattle's is its unit's flag)
    std::memset(sWords, 0, sizeof(sWords));
    std::memset(sFlags, 0, sizeof(sFlags));
    check(!ttyd_ap::keptFound(l, save), "found before it was", l.name);
    ttyd_ap::keepFound(kTtydApLocations, l, save);
    places++;
    if (elsewhere(l)) continue;
    counters += l.gswType == 0;
    check(ttyd_ap::keptFound(l, save), "lost with the session", l.name); // (what is left after a restart: the save)
    for (const TtydApLocation& other : kTtydApLocations) {
      if (other.id == l.id || (other.flags & TTYD_AP_TATTLE) || other.gswOffset == 0) continue;
      if (other.gswType == 1 && l.gswType == 1 && other.gswOffset == l.gswOffset) continue; // (one flag of the mod's)
      check(!ttyd_ap::keptFound(other, save), "marked by another place's find", other.name);
    }
  }
  std::set<int64_t> once;
  for (const int64_t id : ttyd_ap::kCounterPlaces) {
    const TtydApLocation* at = nullptr;
    for (const TtydApLocation& l : kTtydApLocations) at = l.id == id ? &l : at;
    check(at != nullptr && at->gswType == 0 && ttyd_ap::counterSharers(kTtydApLocations, *at) > 1 && once.insert(id).second,
          "a flag of its own it needs, once", at != nullptr ? at->name : "no such place");
  }
  for (int i = 0; i < 7; i++) {
    const TtydApLocation* at = nullptr;
    for (const TtydApLocation& l : kTtydApLocations) at = std::strcmp(l.name, ttyd_ap::kStarPlaces[i]) == 0 ? &l : at;
    check(at != nullptr && at->vanilla == 114 + i, "chapter's Crystal Star place", ttyd_ap::kStarPlaces[i]);
  }
  std::printf("ap_place_flags_test: %d places, %d on counters, %d failed\n", places, counters, sBad);
  return sBad != 0;
}
