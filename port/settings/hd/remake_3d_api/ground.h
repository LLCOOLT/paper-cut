#ifndef PORT_REMAKE_3D_API_GROUND_H
#define PORT_REMAKE_3D_API_GROUND_H
/* ground.inc: the remake room's water surfaces (the room's own and its placed objects', at rest) and its patches of
 * water nobody wades in, for the ground effects (port/src/common/remake_ground_pc.c) */
#ifdef __cplusplus
extern "C" {
#endif
typedef struct PortGroundHit {
    int surface;        /* PORT_GROUND_... (port/remake_ground.h) */
    float y;            /* its height (GameCube units) */
    const char* object; /* the placed object's own name in the remake's files, "" for the room's */
} PortGroundHit;
/* once a frame: a new room's surfaces are read on a thread. 1 once this room's are there, 0 not yet or no remake room */
int portRemake3dGroundReady(void);
/* the lowest surface over (x, z) between y0 and y1; water 1: the ones he wades in, 0: the patches on the floor. 0: none */
int portRemake3dGroundAt(int water, float x, float z, float y0, float y1, PortGroundHit* out);
/* the room's scale: GameCube units a remake unit (0 with no remake room) */
float portRemake3dGroundUnit(void);
#ifdef __cplusplus
}
#endif
#endif
