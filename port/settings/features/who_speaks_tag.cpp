// Who's speaking's Name tag (port/include/port/who_speaks.h): the corner of the speech balloon its name tag sits on,
// drawn in Who's speaking's panel (settings_layout.cpp lists it after it). The game's side:
// port/src/common/who_speaks_pc.c (tagPlace).
#include "port/settings.h"

namespace {

const bool sAdded = [] {
  portSettingsDeclare("who_speaks_tag", 0, 0, 3);
  static const char* const kCorners[] = {"Top left", "Top right", "Bottom left", "Bottom right"};
  portSettingsAddChoice("Accessibility", "Name tag",
                        "Which corner of the speech balloon Who's speaking puts the name on. It steps aside from the "
                        "balloon's tail.",
                        0, "who_speaks_tag", kCorners, 4, "name tag corner place position speaker balloon who speaking");
  portSettingsSetInside("Name tag", "Who's speaking");
  return true;
}();

} // namespace
