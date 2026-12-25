// The randomizer's added finds (rando_gen.h's Options::finds): things the
// apworld has no item for, each an item of its own that a place can hold:
// Paper Cut's badges, the badge maker's designs, Paper Mario 64's badges and
// the partners of the linked games and of Luigi. Their placement ids are made
// here, past every Archipelago id, from the game item each one is
// (port/include/port/battlex.h's ids), so no AP item or seed changes meaning.
//
// No rule names any of them, so they never count in the logic: each takes the
// place of an item nothing needs, once everything the logic placed is placed.
#pragma once

#include "rando_gen.h"
#include "port/battlex.h"

#include <cstdint>
#include <vector>

namespace ttyd_rando {

// (outside kTtydRandoItemNames' and Paper Cut's own Archipelago ids)
constexpr int64_t kFindBase = 0x50430000;

inline int64_t findItem(int rom) { return kFindBase + rom; }
// the game item a find is, or 0 when the id isn't a find's
inline int findRom(int64_t item) {
  return item > kFindBase && item < kFindBase + PORT_ITEM_END ? int(item - kFindBase) : 0;
}

// a partner's: the kind (kFindPm64, kFindPixls, kFindLuigi, kFindKersti) and its number there (1..), or 0
unsigned findPartner(int64_t item, int* index);

// The finds these options add, partners first (they get their places first), then the badges
std::vector<int64_t> findList(const Options& o);

// its name for logs and the spoiler (setFindNames' answer, else a plain one)
const char* findName(int64_t item);

} // namespace ttyd_rando
