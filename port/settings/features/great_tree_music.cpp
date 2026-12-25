// The Great Tree's music after chapter 2, as the remake plays it (port/include/port/great_tree_music.h): a switch,
// off by default (Classic), folded into Remake rules' Maps and places (remake_rules_merge.cpp, remake_rules.inc).
#include "port/great_tree_music.h"
#include "port/settings.h"

namespace {

const bool sAdded = [] {
  portGreatTreeMusic(); // declares the setting
  portSettingsAddToggle("Enhancements", "Great Tree music",
                        "After chapter 2, the Great Tree plays its own music again instead of the Punis' theme, as "
                        "in the remake. The Palace of Shadow's music plays on through ordinary fights.",
                        PORT_SETTING_CHANGES_PLAY, portGreatTreeMusicKey(),
                        "remake great tree puni punies music theme bgm chapter 2 boggly woods palace of shadow battle fight");
  return true;
}();

} // namespace
