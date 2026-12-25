/* The full-seed playthrough (tests/port/rando_fullrun.py, docs/TESTING.md): an input script's `fullrun [MAX]` step
 * walks every place of the file's seed in an order its logic allows, from what the file holds at each step (Paper
 * Cut's open world: its own logic over the file's seed; an Archipelago file: the apworld's over the server's
 * placements). Each place: a warp to its room, its item taken as the game gives it (the field item walked into, the
 * block hit, the chest opened, the bush or NPC's script run), then what came checked against what the seed put there
 * and the place's check (the file's flag; an Archipelago file's: sent to the server). One line per place:
 *   [fullrun] check N/M <location>: expected <item>, got <items>: PASS|FAIL (<why>)|GIVEN (<why>)
 * GIVEN: a place the harness can't take the game's way yet (a story scene, a boss, a shop's shelf): its flag set and
 * its item given, so the walk goes on, never counted as a pass. The game's side: port/src/common/rando_fullrun_pc.c;
 * the planner: port/archipelago/rando_fullrun.cpp. */
#ifndef PORT_RANDO_FULLRUN_H
#define PORT_RANDO_FULLRUN_H
#ifdef __cplusplus
extern "C" {
#endif
/* --- the planner (C++) --- */
int portFullrunPlan(void); /* 1 once the file's seed is made */
int portFullrunOnly(void); /* only the places of $TTYD_FULLRUN_ONLY are walked, with no goal after them */
/* the next place (kTtydApLocations index) in the playthrough's order (ttyd_rando::playthrough: the earliest sphere
 * with a place left, the room Mario is in first): -1 every place walked, -3 no seed; sphere: its sphere, left: the
 * places left */
int portFullrunNext(const char* room, int* sphere, int* left);
/* the place just offered: the logic reaches it from what the file holds now (1), not (0: an item that should have
 * come before it didn't), -1 unknown */
int portFullrunReachable(void);
void portFullrunSkip(int location); /* not offered again (taken by the harness's fallback) */
const char* portFullrunName(int location);
int portFullrunFlag(int location, int* type, int* offset, int* value);
int portFullrunIsShop(int location);
int portFullrunTargetCount(int location);
const char* portFullrunTarget(int location, int i, int* lowmem);
long long portFullrunItem(int location); /* the Archipelago item placed (0 another world's, -1 the place's own) */
const char* portFullrunItemName(long long item);
int portFullrunGameItem(int location); /* the game's item it gives (-N: partner N joins; 0: none of this world's) */
int portFullrunDone(int location);     /* checked (the file's flag; an Archipelago file's: sent) */
int portFullrunIsAp(void);
long long portFullrunLocationId(int location);
/* --- the game's side (C): the step, each frame; 1 once the walk is over --- */
int portFullrunStep(int frame);
int portFullrunFailures(void); /* FAIL lines and stalls so far */
/* the walk's own presses this frame, while its step runs (input_pc.c's pad): A for a talk or a shelf's buy */
unsigned portFullrunPad(signed char* stickX, signed char* stickY);
/* the story chain's segment ($TTYD_FULLRUN_SEGMENTS: tests/port/full_run) that plays a story track on from `now`:
 * its path, first room, way in, first partner, end story (NULL: none; exact: only one starting at `now`); one that moved nothing is left out after */
const char* portFullrunSegment(int track, int now, char* map, int mapMax, char* bero, int beroMax, int* partner,
                               int* end, int exact, int* from);
void portFullrunSegmentFailed(const char* path);
/* mario_pouch.c's pouchGetItem: an item given (counted while a story segment plays) */
void portFullrunGotItem(int item);
/* the place is checked by the TTYD AP mod's own word (nothing sets it here: the walk does, once its item came) */
int portFullrunModFlag(int location);
/* input_pc.c: a segment's steps run next, then the walk's step again (1 if put in) */
int portInputSplice(const char* path);
/* the same from its step waiting for story `from` on (-1: all) */
int portInputSpliceFrom(const char* path, int from);
#ifdef __cplusplus
}
#endif
#endif
