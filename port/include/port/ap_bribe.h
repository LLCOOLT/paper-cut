#ifndef PORT_AP_BRIBE_H
#define PORT_AP_BRIBE_H

/* Archipelago: Grubba's bribe (port/src/common/ap_bribe_pc.c). The TTYD AP mod adds a deal to Grubba's office: pay
 * him coins and he moves Mario up or down the Glitz Pit's rankings, at the seed's options Grubba Bribe Direction (0
 * moving up costs, down is free; 1 moving down costs, up is free; 2 both cost) and Grubba Bribe Cost (coins a place,
 * 0 to 50). Only the seed file's options.json names them (the slot data doesn't): a server's seed plays the
 * apworld's defaults, both ways at 20, as the mod does (ttyd_ap.cpp's writeOptions). Nothing in the apworld's logic
 * asks for it: no place, item or rule changes.
 *
 * Played in an Archipelago session (the game's side built in) as the mod plays it: talked to in his office after
 * the first fight (the office is open then: ap_story_gates.h; he stands at his desk, where the game keeps him out of
 * sight between his own scenes), Grubba names Mario's place and the price; Mario picks
 * a place (from the minors' 11 to 20 until he has reached the major league, then 1 to 20; never the champion's seat),
 * sees the price (a place's cost times the places moved, 0 the free way), pays with the coin window up, and the
 * board moves him there: the fighters he passes going up count as beaten, the ones he passes going down as above
 * him, and his next match is the one just above (the mod's own: GSWF_TOU_LAST_RULE_MET set, the last opponent
 * forgotten). Up to the title match (STORY_STG3_21): from then on, and before the first fight or with no session's
 * options (an Archipelago file played offline), Grubba only waves Mario on (the game's own talk there is the
 * sign-up, which set the story back to it). After chapter 3, Jolene keeps the deal at the same desk, once Mario has
 * signed up with her again (the mod's Jolene bribe), in the minors until he's promoted again, then the whole board.
 * Not online (state sync) or in a replay. */

#include "evt/evt_cmd.h"

#ifdef __cplusplus
extern "C" {
#endif

/* tou_05's talks: args[0] who (0 Grubba, talk_gans; 1 Jolene, talk_kinoshikowa's own line); args[1] = the event to
 * run instead of the game's talk (CALL_CHILD), 0 the game's own */
USER_FUNC(portEvtApBribe);

/* tou.c (while its REL is linked): Mario moved to place target of the board (0 the champion's seat; < 0 left where
 * he is), the fighters shown counted, the hidden ones left as they are; returns his place after (-1 with no board),
 * *places the board's shown places, his own included */
typedef int (*PortTouRankSetFn)(int target, int* places);
void portTouRankSetRegister(PortTouRankSetFn fn);

/* the office's talks' hook (both backends' start: playmodes_aurora.c, main_headless.c) */
void portApBribeRegister(void);

#ifdef __cplusplus
}
#endif

#endif
