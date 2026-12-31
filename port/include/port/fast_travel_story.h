#ifndef PORT_FAST_TRAVEL_STORY_H
#define PORT_FAST_TRAVEL_STORY_H

/* Fast travel and the story's walk home (port/src/common/fast_travel_story_pc.c; GitHub #149).
 *
 * Some of the story's steps happen as Mario walks out of a place, not where he is going: a room's init plays a
 * scene once he comes into it at a story value (Peach's mails on the way back after each chapter, the Punies'
 * thanks in the Great Tree's front yard, TEC's farewell in the X-Naut Fortress), or a
 * door's exit script sets a flag as he goes through it (the Great Tree's pipe home after chapter 2, the Glitz
 * Pit office's door, the pipe out of mri_15). A trip goes straight to the room asked for, so those were skipped:
 * the Punies stayed outside the tree, and the Crystal Star could not be put on the pedestal by the Thousand-Year
 * Door until the mail on the way had been read.
 *
 * So, while the story waits on such a step:
 *   - a trip past it stops on the way in the step's room, through the way the walk comes in by (one where the
 *     scene's own spot is already reached), lets the game's own scene play there, then goes on to the room asked for
 *     (or to the next step's room first: chapter 7's end has two). The Journal's map says so on the room picked;
 *   - a trip leaving through where a door's exit script would have run sets what that script sets;
 *   - where no trip can stand in for the walk (the door Professor Frankly waits behind after chapter 7; a scene that
 *     starts only once Mario walks to its spot, from the room he is in: chapter 5's dock), the trip is refused with
 *     the reason, said on the Journal's map.
 * Not in the open world (its own gates), not with TTYD_TRAVEL_NO_RULES (the sweeps), not on a special place's
 * visit. Only the game's own scenes and the flags its own exit scripts set: online each game makes the same stops.
 *
 * Plain C, every build. */

#ifdef __cplusplus
extern "C" {
#endif

/* A trip from where Mario is to map (with the story as it is now) must first stop in the story's room: 1 and that
 * room's map and way in (hit "" for a scene map with no way), else 0. */
int portTravelStoryStop(const char* map, char* stopMap, int stopMapSize, char* stopHit, int stopHitSize);
/* Mario is in the room of the step a trip to room (portAreaRooms' index) would pass, and its scene hasn't played
 * (it waits for him to walk on to its spot: the chapter 5 dock's mail): "Not yet: a story scene waits in this room.
 * Walk on first." (English), else NULL. A stop whose scene doesn't start says the same and ends the trip there. */
const char* portTravelStoryArriveRefusal(int room);
const char* portTravelStoryWalkOn(void);
/* The story value the stop above waits on (its scene moves the story past it), or -1. */
int portTravelStoryStopWaits(void);
/* For the Journal's map: "Story scene on the way" (English, for portTrGame) when a trip to the room
 * stops on the way, else NULL. */
const char* portTravelStoryStopHint(int room);
/* Why no trip can leave now for the story's sake (English), or NULL: the door Frankly waits behind, a Glitz Pit
 * match's guard on his way. */
const char* portTravelStoryHeld(void);
/* The guard alone (the modes ask it too, by portTravelStoryKeeps). */
const char* portTravelGuardComing(void);
/* The trip leaves for map now: what the exit scripts of the way the walk would leave by set, set. */
void portTravelStoryLeaving(const char* map);
/* Tests, once per frame (portTravelFrame): $TTYD_TRAVEL_TO=<map> asks a trip there (its first way Mario knows) after
 * $TTYD_TRAVEL_TO_AFTER frames in the field (600), as the Journal's map would. */
void portTravelStoryTestFrame(void);

#ifdef __cplusplus
}
#endif

#endif
