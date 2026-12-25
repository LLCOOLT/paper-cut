#ifndef PORT_REMAKE_MUSIC_WALK_H
#define PORT_REMAKE_MUSIC_WALK_H
/* The remake's music by where Mario stands in a room (port/src/common/remake_music_walk_pc.c), once a game frame */
#ifdef __cplusplus
extern "C" {
#endif
void portRemakeMusicWalkFrame(void);
/* the room's other set, by the story (""  its own, NULL none at all). *again 1: a change to it starts as the way in does,
   0: he is in the room and nothing moves until he reaches a mark */
const char* portRemakeMusicStorySet(const char* map, int* again);
#ifdef __cplusplus
}
#endif
#endif
