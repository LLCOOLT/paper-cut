// The items' places as a plain list for the C side (port/include/port/online_share.h's portPlaceItems): each saved
// flag that says a place was emptied, and the item it holds in the file in play: the open-world file's seed's, else
// this run's classic randomizer's, else the game's own. Online, each in their own game, counts what two files hold
// together by it (statesync_own_pc.inc).
#include "open_world_file.h"
#include "port/online_share.h"
#include "port/open_world.h"
#include "rando_gen.h"
#include "ttyd_ap.h"
#include "ttyd_ap_data.h"
#include "ttyd_rando.h"

#include <cstdint>
#include <vector>

namespace {
constexpr int kLocs = int(sizeof(kTtydApLocations) / sizeof(kTtydApLocations[0]));
constexpr int kGameFlagLast = 5666; // (past it: the Archipelago mod's own checks, not set by the game)

// places the Archipelago mod checks by a flag of its own, and the game's own flag for them (the chest opened)
constexpr struct { uint16_t ap, game; } kChestFlags[] = {
    {6055, 1352}, // tik_19's black chest
    {6011, 1493}, // gon_06's
    {6043, 1931}, // usu_01's
    {6052, 2980}, // dou_07's
    {6025, 2854}, // mri_10's Super Boots chest
    {6064, 3728}, // eki_05's Ultra Boots chest
};

int gameFlag(int flag) {
  for (const auto& c : kChestFlags) {
    if (c.ap == flag) return c.game;
  }
  return flag;
}

std::vector<PortPlaceItem> sList;
unsigned sKey = 0;

void make(const std::vector<ttyd_rando::Placement>* placements) {
  std::vector<int> item(size_t(kLocs), 0);
  for (int i = 0; i < kLocs; i++) item[size_t(i)] = kTtydApLocations[i].vanilla;
  if (placements != nullptr) {
    for (const ttyd_rando::Placement& p : *placements) {
      if (p.location >= 0 && p.location < kLocs) item[size_t(p.location)] = ttyd_rando::gameItemOf(p.item);
    }
  }
  sList.clear();
  uint32_t h = 0x811C9DC5u;
  for (int i = 0; i < kLocs; i++) {
    const TtydApLocation& l = kTtydApLocations[i];
    const int flag = gameFlag(l.gswOffset);
    if (l.gswType != 1 || flag == 0 || flag > kGameFlagLast || (l.flags & TTYD_AP_SHOP) ||
        item[size_t(i)] <= 0) {
      continue;
    }
    sList.push_back({static_cast<unsigned short>(flag), static_cast<short>(item[size_t(i)])});
    for (const uint32_t v : {uint32_t(flag), uint32_t(item[size_t(i)])}) {
      h = (h ^ (v & 0xFF)) * 0x01000193u;
      h = (h ^ (v >> 8)) * 0x01000193u;
    }
  }
  sKey = h != 0 ? h : 1;
}
} // namespace

extern "C" int portPlaceItems(const PortPlaceItem** out, unsigned* key) {
  static int sFor = -1; // 0 the game's own, 1 this run's randomizer, 2 + the count of an open-world file's making
  int now = 0, made = 0;
  const std::vector<ttyd_rando::Placement>* placements = nullptr;
  static std::vector<ttyd_rando::Placement> sRun;
  if (portOpenOn()) {
    placements = portOpenFilePlacements(made);
    now = 2 + made;
    if (placements == nullptr) { // (a seed that can't be made: nothing is known of its places)
      *out = nullptr;
      *key = 0;
      return 0;
    }
  } else {
    ttyd_rando::Options o;
    if (sFor == 1 || portRandoRunSeed(o, sRun)) {
      placements = &sRun;
      now = 1;
    }
  }
  if (now != sFor) {
    make(placements);
    sFor = now;
  }
  *out = sList.data();
  *key = sKey;
  return int(sList.size());
}
