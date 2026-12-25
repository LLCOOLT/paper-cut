// Play as from Super Paper Mario's sprites (port/include/port/spm_playas.h): one switch, off by default, inside Play
// as's panel (Adventure > Style and hero), shown while Super Paper Mario is linked. The game's side:
// port/src/common/spm_playas_pc.c and luigi_pc.c's stand-in.
#include "port/settings.h"
#include "port/spm.h"

namespace {

const bool sAdded = [] {
  portSettingsDeclare("spm_playas", 0, 0, 1);
  portSettingsAddToggle("Enhancements", "Super Paper Mario sprites",
                        "With your Super Paper Mario linked, Luigi, Peach and Bowser are drawn from its sprites: "
                        "their hurt, thinking, sitting, stylish and more poses are that game's. Wardrobe colours, "
                        "costumes and character packs keep the usual sprites.",
                        0, "spm_playas",
                        "super paper mario spm sprites poses animations play as luigi peach bowser look");
  portSettingsSetInside("Super Paper Mario sprites", "Play as");
  portSettingsSetShown("spm_playas", [] { return portSpmLinked() ? 1 : 0; });
  return true;
}();

} // namespace
