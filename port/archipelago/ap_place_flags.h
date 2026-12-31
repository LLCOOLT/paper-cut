// A location's find kept in the save, with no TTYD AP mod (port/archipelago/ttyd_ap.cpp's locationDone and
// keepFound; tests/port/ap_place_flags_test.cpp).
//
// The apworld marks a place by a flag of the mod's (a GSWF), or by a counter of the mod's that reached a step (a GSW: a
// chapter's story as the mod counts it). A flag is set in the save as the mod sets it, and so is a counter only one
// place reads. A counter several places read can't be: its later place's step would say that the earlier ones were
// found too. Such a place has a flag of its own here (port/include/port/save_words.h's AP_PLACES), so a find made while
// the link is down is still there after the game is closed or a file is loaded, and its check goes out then: it was
// kept for the session alone, and lost with it.
#pragma once

#include "ttyd_ap.h"
#include "port/save_words.h"

#include <cstddef>
#include <cstdint>

namespace ttyd_ap {

// The places on a counter they share, each one's flag by its place in this list: only ever added to at its end
constexpr int64_t kCounterPlaces[] = {
    78780295, 78780287,                               // 1703: Champ's Belt, the Gold Star
    78780519, 78780512, 78780516, 78780532, 78780514, // 1706: Galley Pot, Autograph, Blanket, Mushroom, Vital Paper
    78780517, 78780520, 78780521, 78780554,           //       Briefcase, Gold Ring, Shell Earrings, the Garnet Star
    78780069, 78780070,                               // 1709: Blimp Ticket, Train Ticket
    78780234, 78780232,                               // 1713: Puni Orb, the Emerald Star
};
// each chapter's Crystal Star place (its scene gives the chapter's own star by itself, whatever the seed has there)
constexpr const char* kStarPlaces[7] = {
    "Hooktail's Castle Hooktail's Room: Diamond Star", "Great Tree Entrance: Emerald Star",
    "Glitzville Arena: Gold Star",                     "Creepy Steeple Upper Room: Ruby Star",
    "Pirate's Grotto Cortez' Hoard: Sapphire Star",    "Poshley Heights Sanctum Altar: Garnet Star",
    "X-Naut Fortress Boss Room: Crystal Star",
};
constexpr int kCounterPlaceCount = int(sizeof(kCounterPlaces) / sizeof(kCounterPlaces[0]));
static_assert(PORT_GSWF_AP_PLACES_FIRST + kCounterPlaceCount - 1 <= PORT_GSWF_AP_PLACES_LAST, "save_words.h: AP_PLACES");

// the place's own flag (a GSWF), or -1: it needs none
constexpr int counterPlaceFlag(int64_t id) {
  for (int i = 0; i < kCounterPlaceCount; i++) {
    if (kCounterPlaces[i] == id) return PORT_GSWF_AP_PLACES_FIRST + i;
  }
  return -1;
}

// how many of the locations read this one's counter (1: its own)
template <size_t N> int counterSharers(const TtydApLocation (&all)[N], const TtydApLocation& loc) {
  int n = 0;
  for (const TtydApLocation& l : all) n += l.gswType == 0 && l.gswOffset == loc.gswOffset;
  return n;
}

// the save's words, as the caller reads and writes them
struct PlaceSave {
  int (*flag)(int gswf);
  void (*setFlag)(int gswf);
  int (*word)(int gsw);
  void (*setWord)(int gsw, int value);
};

// a place found: written to the save
template <size_t N> void keepFound(const TtydApLocation (&all)[N], const TtydApLocation& loc, const PlaceSave& save) {
  const int own = counterPlaceFlag(loc.id);
  if (own >= 0) {
    save.setFlag(own);
  } else if (loc.gswOffset == 0) {
    return;
  } else if (loc.gswType == 1) {
    save.setFlag(loc.gswOffset);
  } else if (counterSharers(all, loc) == 1 && save.word(loc.gswOffset) < loc.gswValue) {
    save.setWord(loc.gswOffset, loc.gswValue);
  }
}

// what the save says: the place's own flag, else the apworld's flag or counter (a tattle's is its unit's: the caller's)
inline bool keptFound(const TtydApLocation& loc, const PlaceSave& save) {
  const int own = counterPlaceFlag(loc.id);
  if (own >= 0 && save.flag(own) != 0) return true;
  if (loc.gswOffset == 0) return false;
  return loc.gswType == 0 ? save.word(loc.gswOffset) >= loc.gswValue : save.flag(loc.gswOffset) != 0;
}

} // namespace ttyd_ap
