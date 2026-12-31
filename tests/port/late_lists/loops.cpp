// late_lists_test: the loops found for the player's own music (loops.txt, in the music folder)
#include "../../../port/settings/features/loop_finder.cpp"
#include "late_lists.h"

void lateLoops() {
  SDL_CreateDirectory(folder().c_str());
  const std::string at = folder().substr(std::string(portSettingsUserPath()).size() + 1) + "/loops.txt";
  const std::string now = late(at.c_str(), "a.ogg\t10\t20\nb.ogg\t30\t40\n", [] {
    readLoops();
    sLoops["b.ogg"] = {31, 41};
    sLoops["c.ogg"] = {50, 60};
    writeLoops();
  }, readLoops);
  CHECK(lines(now, "a.ogg\t10\t20") && lines(now, "b.ogg\t31\t41") && lines(now, "c.ogg\t50\t60"));
}
