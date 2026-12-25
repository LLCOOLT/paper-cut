#ifndef PORT_REMAKE_PRINTS_MATH_H
#define PORT_REMAKE_PRINTS_MATH_H
/* The remake rooms' footprints in the snow as plain C (header only, no game calls; tests/port/remake_ground_test.inc):
 * when a walker leaves the next one and where, and the ring they live in. Every number here is ours, but one. Lengths are
 * remake units, times are the game's frames (60 a second). */
#include <math.h>

#define PRINTS_LIFE 255      /* frames one lasts, fading evenly: the GameCube's own print's (eff_kemuri7_n64.c) */
#define PRINTS_GAP 12        /* frames between two at the least */
#define PRINTS_EACH 22       /* a walker's prints alive: as many as LIFE holds of GAP, so none goes before its time */
#define PRINTS_STEP_WALK 1.2f
#define PRINTS_STEP_RUN 2.0f
#define PRINTS_SIDE 0.35f    /* a foot from the middle */
#define PRINTS_JUMP 6.0f     /* a move longer than this in one frame isn't a step (a warp) */

typedef struct Print {
    float pos[3]; /* the caller's units */
    float yaw;    /* radians about y that turn the picture, its toes toward -z, the way the walker went */
    int kind, side;
    unsigned at; /* the frame it was made */
    int used;
} Print;

typedef struct Walker {
    float x, z;  /* where it was last frame */
    float gone;  /* walked since its last print */
    unsigned at; /* the frame of its last print */
    int side;    /* the next one's foot */
    int known;
    Print ring[PRINTS_EACH];
    int next;
} Walker;

/* how strong a print still shows: 1 as made, 0 gone */
static inline float printShown(const Print* p, unsigned frame) {
    const unsigned age = frame - p->at;
    return !p->used || age >= PRINTS_LIFE ? 0.0f : 1.0f - (float)age / PRINTS_LIFE;
}

/* the walker stands at (x, y, z) this frame (`unit`: the caller's units a remake unit); walks: it goes on its own feet
 * on snow. 1: it left a print of this kind */
static inline int printWalk(Walker* w, int walks, int kind, float x, float y, float z, float unit, unsigned frame) {
    const float dx = x - w->x, dz = z - w->z;
    const float d = unit > 0.0f ? sqrtf(dx * dx + dz * dz) / unit : 0.0f;
    float run, len;
    Print* p;
    const int known = w->known;
    w->x = x;
    w->z = z;
    w->known = walks;
    if (!walks || !known || d > PRINTS_JUMP || unit <= 0.0f) {
        w->gone = 0.0f;
        return 0;
    }
    if (d < 0.02f) {
        return 0; /* (it stands) */
    }
    w->gone += d;
    /* (from a walk's step to a run's between 0.2 and 0.4 units a frame) */
    run = (d - 0.2f) / 0.2f;
    run = run < 0.0f ? 0.0f : run > 1.0f ? 1.0f : run;
    len = PRINTS_STEP_WALK + (PRINTS_STEP_RUN - PRINTS_STEP_WALK) * run;
    if (w->gone < len || frame - w->at < PRINTS_GAP) {
        return 0;
    }
    w->gone = 0.0f;
    w->at = frame;
    p = &w->ring[w->next];
    w->next = (w->next + 1) % PRINTS_EACH;
    {
        const float l = d * unit, fx = dx / l, fz = dz / l; /* the way it goes; its right hand is (-fz, fx) */
        const float s = (w->side ? PRINTS_SIDE : -PRINTS_SIDE) * unit;
        p->pos[0] = x - fz * s;
        p->pos[1] = y;
        p->pos[2] = z + fx * s;
        p->yaw = atan2f(-fx, -fz);
    }
    p->kind = kind;
    p->side = w->side;
    p->at = frame;
    p->used = 1;
    w->side = !w->side;
    return 1;
}
#endif
