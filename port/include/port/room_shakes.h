#ifndef PORT_ROOM_SHAKES_H
#define PORT_ROOM_SHAKES_H
/* The trees and bushes of the game's rooms that a mode reads as host maps (port/src/aurora/room_shakes_aurora.c):
 * a blow or a look shakes them as in the story, with the game's own sway, leaves and sound, and nothing falls out. */
#ifdef __cplusplus
extern "C" {
#endif

/* The script that sets them up in the room the mode has just made, or NULL when the room has none (run with
 * CALL_CHILD once its map is there). room: the game's room ("muj_05"), not the mode's host map. */
const void* portRoomShakes(const char* room);

#ifdef __cplusplus
}
#endif
#endif
