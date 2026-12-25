/* Rooms the area maps don't draw, for map edits' links (port/include/port/map_rooms_more.h). The Pit of 100 Trials:
 * every floor's room is entered from above by its pipe, dokan_2 (rels/jon/src/jon.c's BeroEntry tables; the floor is
 * GSW_JON_FLOOR, 0 for floor 1: a link into it sets that word as it's used, "uses"). Star Haven (tik_hv,
 * pm64_haven_aurora.c): its two walkways, e_bero (the east one, the plaza's way in) and w_bero. */
#include <stddef.h>
#include <string.h>
#include "port/map_rooms_more.h"

#define GSW_JON_FLOOR 1321 /* (evt/evt_story.h's) */

static const struct {
    const char* room;
    const char* entrances[3];
    int floor; /* GSW_JON_FLOOR as the room's first floor wants it (jon_init_evt's debug-warp values), -1 none */
} kRooms[] = {
    {"jon_00", {"dokan_2", NULL}, 0},  {"jon_01", {"dokan_2", NULL}, 50}, {"jon_02", {"dokan_2", NULL}, 80},
    {"jon_03", {"dokan_2", NULL}, 9},  {"jon_04", {"dokan_2", NULL}, 49}, {"jon_05", {"dokan_2", NULL}, 79},
    {"jon_06", {"dokan_2", NULL}, 99}, {"tik_hv", {"e_bero", "w_bero", NULL}, -1},
};
#define ROOMS (int)(sizeof(kRooms) / sizeof(kRooms[0]))

const char* portMapRoomMore(int i) {
    return i >= 0 && i < ROOMS ? kRooms[i].room : NULL;
}

const char* portMapRoomMoreEntrance(int i, int k) {
    return i >= 0 && i < ROOMS && k >= 0 && k < 3 ? kRooms[i].entrances[k] : NULL;
}

int portMapRoomMoreFind(const char* room) {
    int i;
    for (i = 0; room != NULL && i < ROOMS; i++) {
        if (strcmp(kRooms[i].room, room) == 0) {
            return i;
        }
    }
    return -1;
}

int portMapRoomMoreUses(int i, int* gsw, int* value) {
    if (i < 0 || i >= ROOMS || kRooms[i].floor < 0) {
        return 0;
    }
    *gsw = GSW_JON_FLOOR;
    *value = kRooms[i].floor;
    return 1;
}
