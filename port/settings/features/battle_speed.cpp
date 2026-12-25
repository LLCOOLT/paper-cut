// Faster battles (Enhancements > Faster battles; port/include/port/battle_speed.h):
// a battle's animations at 1.5x or 2x, back to 1x whenever the player acts
// (an action command, a Stylish move, the command menu, a Star Special), and
// the guard and Superguard windows as long in time as at 1x. Real-time guards: enemies' attacks
// on Mario and his partner at 1x too.
#include "port/settings.h"

namespace {

const char* kChoices[] = {"Off", "1.5x", "2x"};

const bool sAdded = [] {
  portSettingsDeclare("battle_speed", 0, 0, 2);
  portSettingsAddChoice("Enhancements", "Faster battles",
                        "Battles play faster, but never while you act: action commands, Stylish moves, the menus and "
                        "Star Specials stay at normal speed, and guards and Superguards keep their timing. Not in "
                        "online co-op.",
                        PORT_SETTING_CHANGES_PLAY, "battle_speed", kChoices, 3,
                        "faster battles battle speed quick fast animations enemy turns");
  // Real-time guards (GitHub suggestion, 0.7.1): an enemy's attack on Mario or his partner at 1x, so its wind-up
  // and hits are seen as in the original (port/src/common/battle_speed_pc.c)
  portSettingsDeclare("battle_speed_guard", 1, 0, 1);
  portSettingsAddToggle("Enhancements", "Real-time guards",
                        "With Faster battles on, an enemy's attack on Mario or his partner plays at normal speed, "
                        "from its start until just after each guard, so you see it coming as in the original game.",
                        PORT_SETTING_CHANGES_PLAY, "battle_speed_guard",
                        "real time guards guard superguard normal speed faster battles enemy attacks dodge timing");
  portSettingsSetInside("Real-time guards", "Faster battles"); // (in its panel: Speed holds 8)
  return true;
}();

} // namespace
