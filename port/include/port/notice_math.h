#ifndef PORT_NOTICE_MATH_H
#define PORT_NOTICE_MATH_H

/* When a field enemy sees Mario under "Enemies must see you" (port/src/common/field_remake_pc.c): the plain arithmetic,
 * with nothing of the game in it; tests/port/notice_test.c checks it on its own. */
#include <math.h>

/* Paper Cut's own numbers (nothing in the linked remake is read for them): how long an enemy goes on after Mario is out
 * of its sight and area, in game frames; where its eyes and what they look for on him sit, as parts of their heights */
#define PNM_LOSE_FRAMES 72
#define PNM_EYE 0.8f
#define PNM_AIM 0.6f
/* a line to him is looked along at most every so many frames an enemy (a phone's processor) */
#define PNM_RAY_EVERY 2

typedef struct PnmSight {
    float view;  /* the whole angle, degrees */
    float range; /* across the floor and up */
    float high;  /* how far above it he may be */
    float low;   /* and how far below: a depth when gc, else a height (0 or less) */
    int gc;      /* the GameCube's height test: 0 is a limit too. Else both 0: no limit */
} PnmSight;

/* where it chases: a circle (hx its radius) or a box, on the floor; none: nowhere in particular */
enum { PNM_AREA_NONE, PNM_AREA_CIRCLE, PNM_AREA_BOX };
typedef struct PnmArea {
    int kind;
    float x, z, hx, hz;
    float y, hy; /* (hy 0: any height) */
} PnmArea;

static inline int pnmHeight(const PnmSight* s, float dy) {
    if (s->gc) {
        return !(dy > s->high) && !(-dy > s->low);
    }
    return (s->high == 0.0f && s->low == 0.0f) || (dy > s->low && dy < s->high);
}

/* he is d from it, off degrees from where it faces (0 to 180); cut: units let off his distance (Bowser's size) */
static inline int pnmSees(const PnmSight* s, float dx, float dy, float dz, float off, float cut) {
    float dist = sqrtf(dx * dx + dy * dy + dz * dz) - cut;
    return off <= 0.5f * s->view && (dist < 0.0f ? 0.0f : dist) <= s->range && pnmHeight(s, dy);
}

static inline int pnmInside(const PnmArea* a, float x, float y, float z) {
    const float dx = x - a->x, dz = z - a->z;
    if (a->kind == PNM_AREA_NONE || (a->hy > 0.0f && fabsf(y - a->y) > a->hy)) {
        return 0;
    }
    return a->kind == PNM_AREA_CIRCLE ? dx * dx + dz * dz <= a->hx * a->hx : fabsf(dx) <= a->hx && fabsf(dz) <= a->hz;
}

/* a chase's frame: *left counts down while he is neither seen nor in the area; 1 when it gives up */
static inline int pnmLose(int* left, int seen) {
    if (seen) {
        *left = PNM_LOSE_FRAMES;
        return 0;
    }
    return --*left <= 0;
}

/* the GameCube's own look (npcdrv.c npcMain), for the log of what the rule changed: off from 90 or 270 */
static inline int pnmGcSees(const PnmSight* s, float dist, float dy, float off) {
    return (dist <= 0.25f * s->range || (dist <= s->range && off <= 0.5f * s->view)) && pnmHeight(s, dy);
}

#endif
