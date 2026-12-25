#ifndef PORT_REMAKE_GRASS_H
#define PORT_REMAKE_GRASS_H
/* Who bends the remake rooms' grass (port/src/common/remake_grass_pc.c): Mario, his partners, Koops's shell, Flurrie's
 * gust, Bobbery's blast, enemies on the chase and the hammer. Read from outside, drawing only; nothing without the
 * linked copy's room, its grass or with $TTYD_REMAKE_GRASSWHO=0 */
#ifdef __cplusplus
extern "C" {
#endif
/* once a frame, after the game's effects ran */
void portRemakeGrassFrame(void);
/* the hammer came down here */
void portRemakeGrassHammer(float x, float y, float z);
#ifdef __cplusplus
}
#endif
#endif
