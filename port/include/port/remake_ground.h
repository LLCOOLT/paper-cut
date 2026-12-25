#ifndef PORT_REMAKE_GROUND_H
#define PORT_REMAKE_GROUND_H
/* What the remake look shows where someone touches the ground in a remake room (port/src/common/remake_ground_pc.c):
 * the hammer's, the landing's and the steps' effects by the surface under them, and the rings round Mario while he
 * wades. The effects are the player's own remake files' (their table's names, read by key on the device); no linked
 * copy, a GameCube room or $TTYD_REMAKE_GROUND=0: everything as before. Drawing only: no game state is written and
 * the game's random numbers are never used */
#ifdef __cplusplus
extern "C" {
#endif

/* what happens (the first four once, then the going in and out of water, then the two loops) */
enum {
    PORT_GROUND_HAMMER,
    PORT_GROUND_WALL,
    PORT_GROUND_LAND,
    PORT_GROUND_WALK,
    PORT_GROUND_IN,
    PORT_GROUND_OUT,
    PORT_GROUND_MOVE,
    PORT_GROUND_STAND,
    PORT_GROUND_LEAVE /* (PORT_GROUND_NEXT only: a take-off splash, which PORT_GROUND_OUT stands for in known water) */
};
/* on what: our own numbers, the order is ours */
enum {
    PORT_GROUND_PLAIN,
    PORT_GROUND_GRASS,
    PORT_GROUND_SNOW,
    PORT_GROUND_FLOWERS,
    PORT_GROUND_WHEAT,
    PORT_GROUND_WATER,
    PORT_GROUND_DEEP,
    PORT_GROUND_PUDDLE,
    PORT_GROUND_SOAP
};
/* in what form */
enum { PORT_GROUND_UPRIGHT, PORT_GROUND_PAPER, PORT_GROUND_ROLL, PORT_GROUND_TURN_IN, PORT_GROUND_TURN_OUT };

/* how large the ring round the rolled-up Mario stands with the water `depth` over his feet, of a tube `tall`: whole
 * until it is up to his middle, then smaller, a third as he goes under, 0 once he has. Ours, by feel */
static inline float portRemakeGroundTube(float depth, float tall) {
    const float over = tall > 0.0f ? depth / tall * 2.0f - 1.0f : 1.0f;
    return over <= 0.0f ? 1.0f : over >= 1.0f ? 0.0f : 1.0f - over * (2.0f / 3.0f);
}

/* the GameCube effect made next is this action's: its remake effect is picked by the surface at its place, and only
 * if none starts do the effect's own table rows (then the GameCube's draws) stand, as before */
void portRemakeGroundNext(int act);
/* (remake_fx_pc.c, for the effect just made) 0: nothing asked for or nothing found, go on as before; 1: a remake
 * effect stands in for it; 2: one draws beside it; 3: it is hidden with none of its own */
int portRemakeGroundTake(float x, float y, float z, const void* effect);
/* once a frame, after the game's effects ran */
void portRemakeGroundFrame(void);

#ifdef __cplusplus
}
#endif
#endif
