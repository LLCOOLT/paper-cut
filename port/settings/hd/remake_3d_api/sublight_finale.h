#ifndef PORT_REMAKE_3D_API_SUBLIGHT_FINALE_H
#define PORT_REMAKE_3D_API_SUBLIGHT_FINALE_H
/* The finale's light in the remake look (port/settings/hd/remake_finale.inc): what the GameCube scenes tell it. Each
 * call only makes a note: with the remake rooms off, no linked copy, or any other scene, it does nothing, and none
 * waits. The headless build's stand-ins: port/src/headless/platform/remake_3d_stubs/finale.c. */
#ifdef __cplusplus
extern "C" {
#endif
enum {
    PORT_FINALE_DARK = 1,  /* the darkness comes over the room: its counter starts */
    PORT_FINALE_LATE = 2,  /* the voices scene's last camera cut: its second set */
    PORT_FINALE_STARS = 3, /* the stars begin to rise: the lamps come up with them */
};
void portRemake3dFinaleMark(int what);
/* a room is loading (every note ends) */
void portRemake3dFinaleLoad(void);
/* one game frame */
void portRemake3dFinaleTick(void);
/* 1 while the remake's own dark set lights the room's figures too, so the GameCube's darkness over them isn't wanted */
int portRemake3dFinaleFigures(void);
#ifdef __cplusplus
}
#endif
#endif
