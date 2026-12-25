#ifndef PORT_REMAKE_MUSIC_ZONES_H
#define PORT_REMAKE_MUSIC_ZONES_H
/* The remake's music by where Mario stands: a room's zones (read from the player's own copy: rspZoneSet) and his place to
 * each track's level, plain maths with nothing of the game in it (port/src/common/remake_music_zones_pc.c).
 *
 * A mark sets the level of the tracks it names over its fade, once Mario is within a unit of it, until another mark takes
 * over; walking away changes nothing. A circle's tracks grow louder toward its middle. A placed voice is a sound of its
 * own, heard by how far off its nearest place is. */
#ifdef __cplusplus
extern "C" {
#endif

struct RspZone;
struct RspPlace;

#define RMZ_TRACKS 8 /* (a piece's parts, the first one bit 0 of a zone's masks) */

typedef struct RmZones {
    const struct RspZone* zones;
    int count;
    int first;    /* (the next step is the first in the room) */
    int current;  /* the mark that holds now, -1 none */
    int far;      /* (no zone was near at all on the first step: a room joined wrongly) */
    float level[RMZ_TRACKS], step[RMZ_TRACKS], target[RMZ_TRACKS]; /* (step: a ms) */
} RmZones;

/* every level 1, no zones */
void rmzReset(RmZones* z);
/* the zones of the room now. entry 1: as Mario comes in (the nearest mark holds at once); 0: he is in it already (every
   level stays until he reaches a mark) */
void rmzSet(RmZones* z, const struct RspZone* zones, int count, int entry);
/* another piece of music: its tracks at 1; entry 1: it began as Mario came in, so what the way in set holds for it */
void rmzNewMusic(RmZones* z, int entry);
/* Mario at pos (the remake's units), ms on. 1 when another mark took over */
int rmzStep(RmZones* z, const float pos[3], float ms);
/* from pos to a place: 0 in it; seen from above (its height left out) with flat */
float rmzDistance(const struct RspPlace* place, const float pos[3], int flat);
/* how loud a placed voice is at pos, 0 to 1 */
float rmzVoice(const struct RspZone* zone, const float pos[3]);

#ifdef __cplusplus
}
#endif
#endif
