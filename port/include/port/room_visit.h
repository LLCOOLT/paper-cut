/* room_visit.h: a visit to a room, for what is set once in each. The room's name alone doesn't tell: a save loaded in
 * the room one stands in, or a trip to that same room, loads its people and items anew. */
#ifndef PORT_ROOM_VISIT_H
#define PORT_ROOM_VISIT_H

#include "mario/mariost.h"

#include <stddef.h>
#include <stdio.h>
#include <string.h>

/* counted up as a room is loaded (seq_mapchange.c's _load). Not in a save state: one loaded in the room it was made in
 * is no new visit to those that keep what they know outside of it too */
extern unsigned int gPortRoomVisit; /* world_npc_clear_pc.c */

/* 1 once as a visit begins. map (n bytes) and visit: the asker's own, the room and the visit it knows */
static inline int portRoomVisitNew(char* map, size_t n, unsigned int* visit) {
    if (*visit == gPortRoomVisit && strncmp(map, gp->currentMapName, n) == 0) {
        return 0;
    }
    snprintf(map, n, "%s", gp->currentMapName);
    *visit = gPortRoomVisit;
    return 1;
}

#endif
