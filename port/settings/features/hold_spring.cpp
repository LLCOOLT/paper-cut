// Hold to Spring Jump (Controls): with the Ultra Boots, holding the jump button is the Spring Jump; a tap stays the
// plain jump. The work is port/src/common/hold_spring_pc.c (mot_stay.c asks it before the jump; mot_jabara.c asks it
// to charge the crouch). Off by default: with it on, a standing jump begins as the button comes up.
#include "port/settings.h"

namespace {

const bool sAdded = [] {
  portSettingsDeclare("hold_spring", 0, 0, 1);
  portSettingsAddToggle("Controls", "Hold to Spring Jump",
                        "With the Ultra Boots, holding jump while standing is the Spring Jump: keep holding to charge "
                        "it, let go to launch. A tap is still a plain jump, begun as you let go.",
                        PORT_SETTING_CHANGES_PLAY, "hold_spring",
                        "hold spring jump ultra boots jump button a hold charge stick spin accessibility one handed");
  return true;
}();

} // namespace
