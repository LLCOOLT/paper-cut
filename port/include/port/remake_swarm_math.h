#ifndef PORT_REMAKE_SWARM_MATH_H
#define PORT_REMAKE_SWARM_MATH_H
/* The sums behind Smorg's swarm (port/remake_swarm.h), without the game: tests/port/remake_swarm_test.c */
#include <math.h>

/* a swarm's picture at GameCube frame `frame` of a list of `count` evenly spaced ones ending at `last`, as the frame of
 * a remake clip `len` long: a loop's share of the way round (their lengths differ, and a loop cut short jumps); a pair
 * of chosen pictures or a clip that plays once by the frame itself */
static inline float rswFrame(float frame, float first, float last, int count, float len, int loop) {
    if (len <= 0.0f) {
        return 0.0f;
    }
    if (loop && count > 2 && last > first) {
        const float span = (last - first) * (float)count / (float)(count - 1);
        return fmodf((frame - first) / span, 1.0f) * len;
    }
    return loop ? fmodf(frame, len) : frame < len ? frame : len;
}

/* The battle stage hides what of the swarm is under its floor and behind its front: the GameCube's front is a flat
 * board flush with the floor's edge, the remake's planks stand back under a lip and would show it there, cut off from
 * the rest by the lip. 0: a triangle (x y z a corner) shows whole, 1: not at all, 2: only its part over the floor */
static inline int rswUnder(const float p[3][3], float floor, float front) {
    int k, under = 0;
    if (p[0][2] >= front && p[1][2] >= front && p[2][2] >= front) {
        return 0;
    }
    for (k = 0; k < 3; k++) {
        under += p[k][1] < floor;
    }
    return under == 0 ? 0 : under == 3 ? 1 : 2;
}

/* A leg that hangs over the stage's front. The game's bones take the leg down through the floor's edge, so the edge cut
 * it in two (on the GameCube a strip of it, under the remake's lip much more). Figures from `near` to the front, down from
 * RSW_BEND over the floor, come out before the front a little at a time: the leg bends round the edge in one piece. How
 * far one is out, 0 to 1, by where it stands; what is under the stage farther back (the body) stays there */
#define RSW_BEND 12.0f  /* over the floor: from here down */
#define RSW_REACH 15.0f /* from `near` on: all the way out */
static inline float rswOut(float y, float z, float floor, float near) {
    const float low = (floor + RSW_BEND - y) / RSW_BEND, at = (z - near) / RSW_REACH;
    return at <= 0.0f || low <= 0.0f ? 0.0f : (low < 1.0f ? low : 1.0f) * (at < 1.0f ? at : 1.0f);
}

/* and the depth of a corner of one that far out: the whole leg's depth goes into the narrow strip between the front and
 * the game's darkness over the audience (battle_stage.c: from 5 before the front on all is dark), in the same order from
 * back to front, so one behind another stays behind it, his eyes too */
#define RSW_CLEAR 2.5f
#define RSW_THIN 0.055f
static inline float rswDepth(float z, float out, float near, float front) {
    const float to = front + RSW_CLEAR + (z - near) * RSW_THIN;
    return to > z ? z + (to - z) * out : z;
}

/* that part, 1 or 2 triangles (how many returned), its corners x y z s t */
static inline int rswOver(const float p[3][3], const float st[3][2], float floor, float out[6][5]) {
    float c[4][5];
    int n = 0, i, k;
    for (i = 0; i < 3; i++) {
        const int j = (i + 1) % 3;
        if (p[i][1] >= floor) {
            for (k = 0; k < 3; k++) {
                c[n][k] = p[i][k];
            }
            c[n][3] = st[i][0];
            c[n][4] = st[i][1];
            n++;
        }
        if ((p[i][1] >= floor) != (p[j][1] >= floor)) {
            const float t = (floor - p[i][1]) / (p[j][1] - p[i][1]);
            for (k = 0; k < 3; k++) {
                c[n][k] = p[i][k] + t * (p[j][k] - p[i][k]);
            }
            c[n][3] = st[i][0] + t * (st[j][0] - st[i][0]);
            c[n][4] = st[i][1] + t * (st[j][1] - st[i][1]);
            n++;
        }
    }
    for (i = 0; i + 2 < n; i++) {
        for (k = 0; k < 5; k++) {
            out[i * 3][k] = c[0][k];
            out[i * 3 + 1][k] = c[i + 1][k];
            out[i * 3 + 2][k] = c[i + 2][k];
        }
    }
    return n < 3 ? 0 : n - 2;
}
#endif
