// Multiplayer > About online: what the relay keeps and who sees an address, in short (its help line; the whole of it is
// docs/ONLINE_RELAY.md's Privacy, from port/relay/src/index.js and online_ice_pc.c). Only words: no setting, nothing sent.
#include "port/settings.h"

namespace {

void section(int inGame) {
  (void)inGame; // (the row is its help line)
}

const bool sAdded = [] {
  portSettingsAddSection("Multiplayer", "About online",
                         "Online play goes through Paper Cut's relay or a faster route, both on Cloudflare. A room's "
                         "play is sealed. Neither can read it, unless you list the room: then the relay knows its "
                         "code. Your internet address is kept only as a salted hash, for limits. Your name shows "
                         "with listed rooms, board times, bingo and hubs; board times can't be removed. Paper notes "
                         "have no time limit (you can take yours back), echoes show for 14 days, and letters go once "
                         "collected or after 7 days. In a room, other players see your internet address only if you "
                         "both allow Direct connection. Play by address always shows it. Nothing is sold or shared.",
                         0, section,
                         "privacy data about online relay cloudflare address hash stored kept delete remove names "
                         "boards notes echoes letters by address sealed");
  return true;
}();

} // namespace
