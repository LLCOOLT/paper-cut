// Multiplayer > Online recording (port/include/port/net_feel.h, port/src/common/net_feel_pc.c): each online game's
// delay, stalls, corrections and jumps written to a small file on this device. On in playtest builds, off in a release
// until the player turns it on. Nothing sends it: Report a problem's zip has the newest one (report_problem.cpp), and
// Online diagnostics opens the folder (online_status.cpp).
#include "port/net_feel.h"
#include "port/settings.h"

namespace {

const bool sAdded = [] {
  portSettingsDeclare("onl_see", portNetFeelDefault(), 0, 1); // (port/online_switch.h's part SEE)
  portSettingsAddToggle("Multiplayer", "Online recording",
                        "Writes down how each online game feels: delay, stalls and jumps. Numbers only: no names, codes "
                        "or addresses. It stays on this device: you send it yourself, with Report a problem or from its "
                        "folder.",
                        0, "onl_see", "online recording lag delay jumps stalls record report file playtest");
  return true;
}();

} // namespace
