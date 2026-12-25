// Star Finder (port/include/port/star_finder.h; port/src/common/star_finder_pc.c): Dazzle's badge that chimes near
// a Star Piece or Shine Sprite not found yet. Its one switch, on by default (Extras > New badges and dishes).
#include "port/settings.h"

namespace {

const bool sAdded = [] {
  portSettingsDeclare("star_finder", 1, 0, 1);
  portSettingsAddToggle("Extras", "Star Finder",
                        "Dazzle in Rogueport's underground gives you the Star Finder badge (1 BP). Worn, it chimes "
                        "near a Star Piece or Shine Sprite of the room not found yet, faster the closer you get.",
                        0, "star_finder",
                        "star finder badge dazzle star piece shine sprite radar detector chime beep ping near hidden");
  return true;
}();

} // namespace
