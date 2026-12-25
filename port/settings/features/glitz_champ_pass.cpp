// Extras > After the story > Champion's pass (port/include/port/glitz_champ_pass.h,
// port/src/common/glitz_champ_pass_pc.c; a tester's idea): after chapter 3 the Glitz Pit's guards let the champion
// into every room but the ring. On by default (it adds a way in and changes no fight); off in Classic.
#include "port/settings.h"

namespace {

struct Register {
  Register() {
    portSettingsDeclare("glitz_champ_pass", 1, 0, 1);
    portSettingsAddToggle("Modes", "Champion's pass",
                          "After chapter 3, the Glitz Pit's guards let the champion into every room but the ring: "
                          "every locker room, the champion's room and the office. Off, as in the GameCube game.",
                          PORT_SETTING_CHANGES_PLAY, "glitz_champ_pass",
                          "glitz pit champion rooms locker office guards doors open after chapter 3 post game");
  }
} sRegister;

} // namespace
