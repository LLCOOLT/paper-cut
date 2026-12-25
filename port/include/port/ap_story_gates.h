#ifndef PORT_AP_STORY_GATES_H
#define PORT_AP_STORY_GATES_H

/* Archipelago: the game's own story gates that keep out a place the TTYD apworld's logic counts as open
 * (docs/ARCHIPELAGO.md; port/src/common/ap_story_gates_pc.c). Only in an Archipelago play (a session's game side
 * built in, or an Archipelago file's open world); the game's own story otherwise.
 *
 * Grubba's office (tou_05, the Promoter's Office: its Star Piece, Jolene's trouble): the apworld has it open with
 * Glitzville, and its own options say Grubba is found there after the first fight. The game shuts it from the sign-up
 * to Grubba's plans (tou_04's guard 4 at its door), so a seed's item there (a Storage Key the story needs, say) could
 * wait behind the chapter it opens. Between the first fight and the new champion's scenes the guard steps aside, as
 * he does once the chapter is over. */

#include "evt/evt_cmd.h"

#ifdef __cplusplus
extern "C" {
#endif

/* tou_04's talk_g_4: args[0] = 1 when the guard lets Mario into Grubba's office now for the Archipelago play */
USER_FUNC(portEvtApOfficeOpen);

#ifdef __cplusplus
}
#endif

#endif
