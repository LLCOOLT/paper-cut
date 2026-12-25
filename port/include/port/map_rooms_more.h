#ifndef PORT_MAP_ROOMS_MORE_H
#define PORT_MAP_ROOMS_MORE_H

/* Rooms a map edit's link may go to that the area maps (port/include/port/area_maps.h) don't draw: the Pit of 100
 * Trials' rooms and Paper Cut's own rooms (Star Haven, tik_hv), each with the entrances Mario can arrive by
 * (port/src/common/map_rooms_more_pc.c). The map editor's Room and Entrance pickers list them after the area maps'. */

#ifdef __cplusplus
extern "C" {
#endif

/* room i's name ("jon_00"), NULL past the last; its entrance k (NULL past the last) */
const char* portMapRoomMore(int i);
const char* portMapRoomMoreEntrance(int i, int k);
/* the saved word a link into room i sets as it's used (a map edit's "uses": the Pit's floor, GSW_JON_FLOOR, to
 * the room's first): 1 and gsw, value; 0 none */
int portMapRoomMoreUses(int i, int* gsw, int* value);
/* room's index, -1 none */
int portMapRoomMoreFind(const char* room);

#ifdef __cplusplus
}
#endif

#endif
