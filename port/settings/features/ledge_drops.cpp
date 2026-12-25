// Ledge drops, as the remake has them (port/include/port/ledge_drops.h): a switch, off by default (Classic), folded
// into Remake rules' Maps and places (remake_rules_merge.cpp, remake_rules.inc).
#include "port/ledge_drops.h"
#include "port/settings.h"

namespace {

const bool sAdded = [] {
  portLedgeDrops(); // declares the setting
  portSettingsAddToggle("Enhancements", "Ledge drops",
                        "Where the remake lets Mario jump over a railing on a balcony or stairs and drop to the floor "
                        "below, the walls over the railing are gone. Walking still stops at the railing.",
                        PORT_SETTING_CHANGES_PLAY, portLedgeDropsKey(),
                        "remake ledge drop jump down balcony stairs staircase tower railing fence invisible wall creepy steeple doopliss");
  return true;
}();

} // namespace
