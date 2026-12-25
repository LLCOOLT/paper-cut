#ifndef PORT_REMAKE_SWARM_H
#define PORT_REMAKE_SWARM_H
/* Smorg's swarm as the remake's figures (a linked copy, Remake characters on). The game's own swarm runs on untouched
 * (extdrv.c: where each of its several hundred is, which of its list's pictures it shows); each one is then drawn as
 * the remake's character for that picture, all of them in a few draws. The whole swarm or none of it: with a model
 * missing, on a phone's Light tier, or $TTYD_REMAKE_SMORG=0, the GameCube's sprites. (=2: on a Light phone too) In battle
 * the legs that hang over the stage's front bend round its edge in one piece (the GameCube's edge hides a strip of them,
 * the remake's lip hid more and showed the rest cut off), and what is under the floor farther back isn't drawn;
 * $TTYD_REMAKE_SMORG_EDGE=0: each figure where the game has it */
#ifdef __cplusplus
extern "C" {
#endif

/* the game's side (port/src/common/remake_swarm_pc.c), for the four places that draw one: the figures read ahead, as
 * the swarm is set up; and all of it drawn in the camera now (offscreen: into a picture, its edges cut hard). 1: drawn,
 * skip the sprites */
void portRemakeSwarmLoad(void);
int portRemakeSwarmDraw(int offscreen);

typedef struct RemakeSwarmPic {
    const char* file; /* the GameCube character and animation, its frame in it */
    const char* anim;
    float frame;
} RemakeSwarmPic;
typedef struct RemakeSwarmOne {
    const float (*at)[4]; /* its matrix, model to world */
    int pic;              /* its line in the list */
} RemakeSwarmOne;
/* the models' side (port/settings/hd/remake_3d_smorg.inc). view NULL: read ahead, nothing drawn */
int portRemake3dSwarm(const RemakeSwarmPic* pics, int nPics, const RemakeSwarmOne* ones, int n, float (*view)[4],
                      int offscreen);

#ifdef __cplusplus
}
#endif
#endif
