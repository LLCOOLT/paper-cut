#ifndef PORT_REMAKE_3D_API_GRASS_H
#define PORT_REMAKE_3D_API_GRASS_H
/* grass.inc: who presses the remake room's grass down (port/src/common/remake_grass_pc.c tells it once a frame;
 * remake_3d_grass.inc bends the tufts) */
#ifdef __cplusplus
extern "C" {
#endif
/* 1 while the room has grass to bend */
int portRemakeGrassOn(void);
/* a disc round (x, y, z), GameCube units, reaching `reach` remake units, pressing for `steps` of the grass's steps (two
 * frames each). who >= 0: that one's only disc, moved there; -1: one more (rgrs::Discs::kMax at most, more are dropped) */
void portRemakeGrassDisc(int who, float x, float y, float z, float reach, int steps);
/* the reach of Mario (0) or a partner (1 to 7, the GameCube's order) in this room, remake units: the player's own
 * files', else ours */
float portRemakeGrassReach(int member);
/* the room has a record of its own in the player's files */
int portRemakeGrassOwn(void);
/* Flurrie blows: the grass stands up again at the room's other rate */
void portRemakeGrassBlown(int on);
#ifdef __cplusplus
}
#endif
#endif
