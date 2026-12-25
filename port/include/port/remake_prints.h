#ifndef PORT_REMAKE_PRINTS_H
#define PORT_REMAKE_PRINTS_H
/* Footprints in the snow of a remake room (port/src/common/remake_prints_pc.c): Mario's, Yoshi's under him and the
 * partners' that walk on feet, drawn with the player's own remake models (port/settings/hd/remake_3d_prints.inc).
 * Drawing only; nothing without those models or with $TTYD_REMAKE_PRINTS=0 */
#include "port/remake_prints_math.h"
#ifdef __cplusplus
extern "C" {
#endif
enum { PRINTS_MARIO, PRINTS_PARTNER, PRINTS_WALKERS };
/* once a frame, after the game's effects ran */
void portRemakePrintsFrame(void);
/* 1 while they draw here, so the GameCube's own prints don't */
int portRemakePrintsHere(void);
/* every print there is, `count` of them, and the frame it is now */
const Print* portRemakePrintsList(int walker, int* count, unsigned* frame);
#ifdef __cplusplus
}
#endif
#endif
