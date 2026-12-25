// Who's speaking's Own names (port/include/port/who_speaks.h): whether the story's people with names of their own show
// them only once the game has said them (Once met, the default: nothing spoiled) or from their first line (From the
// start), drawn in Who's speaking's panel (settings_layout.cpp lists it after Name tag). The game's side:
// port/src/common/who_speaks_pc.c (namesFromStart).
#include "port/settings.h"

namespace {

const bool sAdded = [] {
  portSettingsDeclare("who_speaks_names", 0, 0, 1);
  static const char* const kWhen[] = {"Once met", "From the start"};
  portSettingsAddChoice("Accessibility", "Own names",
                        "When the story's people get their own names on their tags. Once met: after the game says "
                        "the name (no spoilers), their kind until then. From the start: right away.",
                        0, "who_speaks_names", kWhen, 2,
                        "own names real name spoiler from the start once met speaker who speaking tag");
  portSettingsSetInside("Own names", "Who's speaking");
  return true;
}();

} // namespace
