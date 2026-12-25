#ifndef PORT_SAC_SYNC_H
#define PORT_SAC_SYNC_H

/* The Crystal Star Special Moves' minigames in a shared online battle (src/battle/sac, port/src/common/
 * statesync_battle_sac_pc.inc). The player whose unit makes the move plays its minigame at once, on their own
 * screen. Every other game of the battle runs the same minigame from that player's own presses, a moment behind
 * (same start, same random numbers, a frame of theirs for each of its own), and what counts at the end is what the
 * player's game counted. With no shared battle every call is a no-op and the minigame is the game's own. */

/* a minigame begins (its script's start_game): the next portSacBegin is its first frame. word: something about its
   set-up every game must have alike (16 bits; 0 none), given back by portSacBegin */
void portSacStart(int word);
/* the top of the minigame's frame: 1 held (another player's presses for this frame aren't here yet: draw, don't move
   it), else 0 and portSacEnd at its bottom: between the two the first controller reads as the player's. *word (may be
   NULL) set once, on a copy, as its first frame runs */
int portSacBegin(int* word);
void portSacEnd(void);
/* the minigame's own frame number, for what it samples now and then (else: the value given) */
unsigned portSacFrame(unsigned other);
/* the last portSacBegin held this game's copy */
int portSacHeld(void);
/* a copy still running whose player has finished, with no more presses to come: bring its end on */
int portSacCut(void);
/* the minigame's outcome, asked each frame once it's over here: 1 v (n values, at most 11) is the player's, go on;
   0 not known yet, ask again. last: nothing more of this minigame is played after it */
int portSacResult(int last, int* v, int n);
/* over with no outcome of its own to tell */
void portSacOver(void);

#endif
