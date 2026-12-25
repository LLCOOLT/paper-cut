// Online play's direct connection (port/include/port/online_ice.h) as the player's choice
// (port/include/port/online_direct.h): Off, Friends' rooms or All rooms (0.5.1's
// switch, online_direct: an upgrader keeps it). A direct connection shows the other games this one's internet address,
// which the relay never does.
#include "port/online_direct.h"
#include "port/online_ice.h"
#include "port/settings.h"

namespace {

int shown() { return portIceAvailable(); }

struct DirectSettings {
  DirectSettings() {
    static const char* const kChoices[] = {"Off", "Friends' rooms", "All rooms"};
    portDirectMode(); // (declares them)
    portSettingsAddChoiceOf("Multiplayer", "Direct connection",
                            "Connect straight to the host's game when both networks allow it and both players want it: "
                            "quicker. The other players' games can see your internet address. Friends' rooms: only rooms "
                            "joined by their code, never listed ones. If it can't connect or drops, the room carries on "
                            "by itself.",
                            0, "online_direct_mode", portDirectMode, portDirectModeSet, kChoices, 3,
                            "direct connection udp p2p peer lag latency online relay nat friends");
    portSettingsSetShown("online_direct_mode", shown);
  }
} sDirect;

} // namespace
