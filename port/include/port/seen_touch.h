#ifndef PORT_SEEN_TOUCH_H
#define PORT_SEEN_TOUCH_H
/* Online, the host: a guest's touch or strike is judged by the enemies where that guest saw them, for every seat alike
 * (statesync_room_pc.c; the rule and its limits: port/seen_past.h; docs/STATE_SYNC.md). The part TTYD_ONL_NPC decides, for
 * Mario's seat too (never TTYD_ONL_MARIO_GROUPS). Off, on a guest, in one player's game, and for a character the host's game
 * walks itself, nothing moves: the enemies are judged where they are.
 *
 *   was = portSeenTouchBegin(seat);   the enemies where seat's guest saw them, for this check alone
 *   ... the game's own check; portSeenTouchHit(npc) with the enemy it found
 *   portSeenTouchEnd(was);            everything back (was: another seat's check around this one goes on)
 *
 * What the host's game moves itself and every screen shows by the host's word is judged where things are: the partner's
 * shell, bomb and gust, and items, which lie still. */
struct NpcEntry;

#define PORT_SEEN_STRIKE 8 /* with the seat: an action of its guest's, which comes sooner than its character's place */

#ifdef __cplusplus
extern "C" {
#endif
int portSeenTouchBegin(int seat);
void portSeenTouchHit(struct NpcEntry* npc);
void portSeenTouchEnd(int was);
/* 1: nothing was heard of seat's guest for so long (a line that stands still) that no enemy's touch counts for it: its own
   screen shows none of it */
int portSeenTouchQuiet(int seat);
/* the touch starts a fight: the enemy stays where it was judged, so that on the host's screen too the two touch */
void portSeenTouchTaken(struct NpcEntry* npc);
#ifdef __cplusplus
}
#endif
#endif
