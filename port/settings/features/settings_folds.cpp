// Settings rows drawn inside their natural parent's panel, so no Settings page is taller than 8 rows' room at
// its fullest (settings_layout.cpp keeps each row where it was listed; portSettingsSetInside, the panel's own).
#include "port/settings.h"

namespace {

const bool sFolded = [] {
  portSettingsSetInside("Skip Peach's and Bowser's interludes", "Skip any scene");
  portSettingsSetInside("Ask your partner", "Partner hint");
  portSettingsSetInside("Storage at every Save Block", "Save Blocks save at once");
  portSettingsSetInside("Send it to storage", "Save Blocks save at once");
  portSettingsSetInside("Japanese screen flashes", "Japanese bad ending");
  portSettingsSetInside("Japanese recipes", "Japanese bad ending");
  portSettingsSetInside("Hide Toadsworth after the ending", "After-the-story touches");
  portSettingsSetInside("Controllers in the background", "Controllers");
  portSettingsSetInside("Timing notes in every battle", "Action command cue");
  portSettingsSetInside("Stylish cue", "Action command cue");
  portSettingsSetInside("Peach's dance speed", "Game speed");
  portSettingsSetInside("Bowser's stages speed", "Game speed");
  portSettingsSetInside("Battle maker", "Battle puzzles");
  return true;
}();

} // namespace
