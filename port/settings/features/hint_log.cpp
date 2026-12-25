// Merluvlee's hint log (port/include/port/hint_log.h): its one setting, the remake's rule that she never tells a
// Star Piece or Shine Sprite hint twice on a file. Off by default (the GameCube's way); a Remake rule (Remake rules >
// Items and coins: remake_rules.inc, remake_rules_merge.cpp; settings_layout.cpp folds the row there). The log itself
// (the Journal's Notes > Merluvlee's hints) is always there: it only shows what she told.
#include "port/settings.h"

namespace {

constexpr unsigned kPlay = PORT_SETTING_CHANGES_PLAY;

const bool sAdded = [] {
  portSettingsDeclare("rules_hints_once", 0, 0, 1);
  portSettingsAddToggle("Enhancements", "Remake: Merluvlee's hints",
                        "Merluvlee never sells the same Star Piece or Shine Sprite hint twice on a file, even after "
                        "you leave her room.",
                        kPlay, "rules_hints_once", "remake merluvlee hint star piece shine sprite repeat once fortune");
  return true;
}();

} // namespace
