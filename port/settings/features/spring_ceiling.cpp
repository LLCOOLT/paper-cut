// Spring Jump ceilings, as the remake has them (port/include/port/spring_ceiling.h): a switch, off by default
// (Classic), folded into Remake rules' Field (remake_rules_merge.cpp, remake_rules.inc).
#include "port/settings.h"
#include "port/spring_ceiling.h"

namespace {

const bool sAdded = [] {
  portSpringCeiling(); // declares the setting
  portSettingsAddToggle("Enhancements", "Spring Jump ceilings",
                        "Indoors, a Spring Jump bonks the ceiling and Mario floats back down where a roof is in reach, "
                        "instead of flying off the top of the screen.",
                        PORT_SETTING_CHANGES_PLAY, portSpringCeilingKey(),
                        "remake spring jump ceiling roof bonk ultra boots rogueport underground sewers indoors room");
  return true;
}();

} // namespace
