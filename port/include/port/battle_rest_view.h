#ifndef PORT_BATTLE_REST_VIEW_H
#define PORT_BATTLE_REST_VIEW_H
/* The battle camera's view over the whole stage at rest (src/battle/battle_camera.c): the GameCube's, or with the
 * remake's theatre shown a little nearer and aimed deeper into the set (how much is the port's own choice). size: 0 the
 * rest view; 1 to 3 the larger theatres' opening and audience view (Mario's rank). $TTYD_REMAKE_BATTLECAM=0: the
 * GameCube's always. */
#ifdef __cplusplus
extern "C" {
#endif

void portBattleRestView(int size, float eye[3], float at[3]);
/* remake_3d_stage.h: a battle is on and the remake's theatre is what is drawn */
int portRemake3dStageShown(void);

#ifdef __cplusplus
}
#endif

#define REST_EYE_Z 730.0f /* (port: our own choice; the GameCube's is 750) */
#define REST_AT_Z -25.0f  /* (port: our own choice; the GameCube's is 0) */

/* on a frame `stretch` times as wide as the game's own 4:3: one too narrow for the nearer view (4:3 itself) stands back
 * along the same line until it shows the GameCube's width of the stage again, so nobody at the sides is lost (stretch
 * below 1 counts as 1) */
static inline void remakeRestView(float stretch, float eye[3], float at[3]) {
    float d = 750.0f / (stretch > 1.0f ? stretch : 1.0f);
    d = d < REST_EYE_Z ? REST_EYE_Z : d;
    at[0] = 0.0f, at[1] = 60.0f, at[2] = REST_AT_Z;
    eye[0] = 0.0f, eye[1] = 60.0f + 50.0f * (d - REST_AT_Z) / (REST_EYE_Z - REST_AT_Z), eye[2] = d;
}
#endif
