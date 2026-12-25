#ifndef PORT_GLITZ_CHAMP_PASS_H
#define PORT_GLITZ_CHAMP_PASS_H

/* The champion's pass (setting "glitz_champ_pass", on by default; port/src/common/glitz_champ_pass_pc.c,
 * port/settings/features/glitz_champ_pass.cpp; a tester's idea): once chapter 3 is over (Grubba beaten, Mario the
 * champion: the story's leaving Glitzville, STORY_STG3_34, and on), the Glitz Pit's guards let him into every room
 * off the corridor (tou_04) but the ring: the minor- and major-league locker rooms (tou_10, tou_08), the champion's
 * room (tou_07), the two side locker rooms (tou_09, tou_11, whose own doors no longer stick shut) and the office
 * (tou_05), and the restroom door in the major-league locker room (tou_08: "OCCUPIED!" otherwise; its stall's pipe
 * leads on to tou_09's). Each guard steps aside as Mario comes, with his own line when talked to (the game's: "You're the Great
 * Gonzales, right? Head on in.", "This is the champion's room. Go right in, sir.", "Ms. Jolene is just inside.").
 * A locker room's match terminal still books only Mario's own league's matches: in another league's room it says
 * so. The storage room and its back rooms were open already.
 *
 * Not while a match is booked or a guard's or Jolene's escort is under way (the title match's shut-in scenes in
 * tou_11 and tou_09 run as the game has them), not at the ending's scene in the major-league room (STORY_STG8_END),
 * not in the Glitz Pit career's or a mode's run, not online (state sync) or in a replay. The doors to the ring stay
 * as the game has them. */

#include "evt/evt_cmd.h"

#ifdef __cplusplus
extern "C" {
#endif

/* args[0] = 1 when the pass is in force now (the setting, the story, nothing under way), else 0 */
USER_FUNC(portEvtGlitzPass);
/* args[0]: a string, the room's part opened (logged once per map, "[glitzpass] <map>: <what>") */
USER_FUNC(portEvtGlitzPassLog);
/* A locker room's match terminal with the pass in force: args[0] Mario's rank (evt_tou_get_ranking), args[1] the
 * room (0 tou_10, 1 tou_08, 2 tou_07); args[2] = 0 book as the game does, 1 the game's own "use a major-league
 * terminal" (tou_10), 2 not this league's room ("pc_gcp_term_league"), 3 not signed up again with Jolene yet
 * ("pc_gcp_term_signup") */
USER_FUNC(portEvtGlitzPassTerminal);

/* msgdrv.c: the pass's own texts ("pc_gcp_*"), or NULL */
const char* portGlitzPassMsg(const char* tag);

#ifdef __cplusplus
}
#endif

#endif
