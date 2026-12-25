#ifndef PORT_STORY_LINE_H
#define PORT_STORY_LINE_H

/* The story's one-way stretches (port/src/common/story_line_pc.c): Keelhaul Key before the pirates sail home, the
 * Excess Express of chapter 6, the Moon. The game lets Mario out of them only by ways he can go back by (the sewers'
 * pipes, the X-Naut teleporter); Paper Cut's own (a mode's trip home, fast travel) can leave him outside with
 * none. This file keeps that from costing the story: which train the story is on, the way back in, and what a file
 * has lost already.
 *
 * None of it does anything in a file that never left such a stretch, in the open world or on a special place's visit. */

#ifdef __cplusplus
extern "C" {
#endif

struct EventEntry;

/* chapter 6's train while the story is on it: the cars' part the story value stands for ('a' morning, 'b' afternoon and
   Riverside Station, 'c' night), or 0 outside it (area_maps_pc.c roomPart) */
char portStoryLineCar(int story);
/* seqSetSeq, a door's or a script's own room change (byGame): boarding at Rogueport goes to the train the story is on,
   and at Riverside Station's steps the train's doors lead to its platform, never on to Poshley Heights */
void portStoryLineMapChange(const char** map, const char** bero, int byGame);
/* a room's init (evt_bero.c, with the room's exits): the Ultra Boots' chest set again in a file that went past it */
void portStoryLineRoom(void);
/* each game frame (fast_travel_pc.c): Mario out of such a stretch is asked back to it */
void portStoryLineFrame(void);
/* swByteSet(0, value): 1 while a chapter is played again and value would take it back (portStoryRuleReplayKeeps) */
int portStoryLineKeeps(int value);

#ifdef __cplusplus
}
#endif

#endif
