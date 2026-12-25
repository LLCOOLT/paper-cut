// Defeat counts and Where it's sold (port/include/port/tlog_ledger.h): their rows on Journal > Notes, each its own
// setting, on by default; and Where it's sold's way to the shops' tables on the disc (its "Every shop"). The game's
// side: port/src/common/tlog_counts_pc.c, shop_ledger_pc.c, port/src/aurora/tlog_gold_aurora.c.
#include "port/settings.h"
#include "port/rel_pc.h"
#include "port/tlog_ledger.h"
#include "../../archipelago/game_names.h"
#include "../../archipelago/ttyd_ap.h"

#include <string>

namespace {

// a REL's table by the game's name, as the disc has it (the REL's data as linked fresh, not as a visit left it)
const void* tableOf(const char* name) {
  void* p = nullptr;
  std::string why;
  if (name == nullptr || !portGameName(name, p, why) || p == nullptr) {
    return nullptr;
  }
  return portRelSnapshotAt(p, 6 * 8); // (six shelves: an item and a price each)
}

// no Archipelago seed this start: its placements write the shops' tables as each area links
int discStock() {
  const char* seed = portApRunSeed();
  return seed == nullptr || seed[0] == '\0';
}

const bool sAdded = [] {
  gPortShopLedgerTable = tableOf;
  gPortShopLedgerDiscStock = discStock;
  portSettingsDeclare("tattle_counts", 1, 0, 1);
  portSettingsAddToggle("Journal", "Defeat counts",
                        "Each Tattle Log page says how many of that foe this file has defeated. At 100 its "
                        "picture gets a gold frame. The Paper Mario 64, Super Paper Mario and Sticker Star pages "
                        "too.",
                        0, "tattle_counts",
                        "defeat count defeated kills beaten tattle log journal gold frame enemies hunt 100");
  portSettingsDeclare("shop_ledger", 1, 0, 2);
  static const char* const kWhere[] = {"Off", "Shops visited", "Every shop"};
  portSettingsAddChoice("Journal", "Where sold",
                        "An item's or badge's description ends with the shops that sell it and their prices, "
                        "as each shop last had it on this file. Every shop adds the shops not visited yet, "
                        "except on a randomizer or Archipelago file.",
                        0, "shop_ledger", kWhere, 3,
                        "where sold shop shops price prices buy ledger item badge description coins star pieces "
                        "piantas dazzle charlieton");
  return true;
}();

} // namespace
