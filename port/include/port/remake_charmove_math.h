#ifndef PORT_REMAKE_CHARMOVE_MATH_H
#define PORT_REMAKE_CHARMOVE_MATH_H
/* The sums of how the remake look's paper characters turn and move (port/remake_charmove.h). The figures here are ours,
 * chosen by eye for the port, not the remake's: nothing it ships says them where a linked copy could be read. Nothing of the game's or the
 * renderer's in here, so tests/port/remake_charmove_test.c checks them on their own. Angles in degrees, time in the
 * game's frames (60 a second; a fraction between two of them on a high refresh rate).
 *
 * The turn runs on a circle of 720 degrees: 90 the front seen facing right, 270 the front facing left, 450 the back
 * facing left, 630 the back facing right; the edges (0, 180, 360, 540) are where the sheet stands edge-on, and the
 * quarter the angle is in is the picture shown. A character with no back stays in the first half of it. */
#include <math.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

/* the sides asked for, which are also the pictures shown */
enum { RCM_FR, RCM_FL, RCM_BL, RCM_BR };

/* (all ours) */
#define RCM_KEEP_PAPER 0.825f /* of the angle left, a frame: a half turn is as good as done in a quarter of a second */
#define RCM_KEEP_SOLID 0.7f   /* a solid figure: in half of that */
#define RCM_ENDED 10.0f       /* a turn has ended within this (the GameCube's own test, animPoseGetPeraEnd) */
#define RCM_BACK 75.0f        /* a back within this much of straight away from the camera */
#define RCM_HOLD 2.0f         /* and a side stays this much further on, so that nobody flickers on the line */
#define RCM_LEAN 18.0f        /* walking up or down the screen, out of flat */
#define RCM_LEAN_STICK 40.0f  /* with the stick within this much of straight up or down */
#define RCM_LEAN_PAST 25.0f   /* and the facing this much past the side shown */

/* an angle into -180 (not itself) .. 180 */
static inline float rcmWrap180(float a) {
    a = fmodf(a, 360.0f);
    return a > 180.0f ? a - 360.0f : a <= -180.0f ? a + 360.0f : a;
}
/* into 0 .. n (not itself) */
static inline float rcmWrap(float a, float n) {
    a = fmodf(a, n);
    if (a < 0.0f) {
        a += n;
    }
    return a >= n ? 0.0f : a;
}
static inline float rcmClamp(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }

static inline int rcmIsBack(int side) { return side >= RCM_BL; }
static inline int rcmIsRight(int side) { return side == RCM_FR || side == RCM_BR; }
static inline int rcmSideOf(int back, int right) { return back ? (right ? RCM_BR : RCM_BL) : right ? RCM_FR : RCM_FL; }
static inline float rcmSideAngle(int side) { return 90.0f + 180.0f * (float)side; }

/* the side for a character facing `rel`, a compass angle from straight away from the camera (90 right, 180 toward it):
 * front to back and left to right hold on a little further, the ways back don't */
static inline int rcmFacingBack(int wasBack, float rel) {
    return fabsf(rcmWrap180(rel)) <= (wasBack ? RCM_BACK : RCM_BACK - RCM_HOLD);
}
static inline int rcmFacingRight(int wasRight, float rel) {
    const float w = rcmWrap180(rel);
    return wasRight ? w > 0.0f && w < 180.0f : w > RCM_HOLD && w < 180.0f - RCM_HOLD;
}

/* the picture an angle shows, the sheet's turn for it (0 as the model is made, facing left; +-180 facing right) and
 * whether it is drawn mirrored */
static inline int rcmPicture(float d) {
    const int q = (int)(rcmWrap(d, 720.0f) / 180.0f);
    return q > 3 ? 3 : q;
}
static inline float rcmSheet(float d) {
    d = rcmWrap(d, 720.0f);
    return d < 360.0f ? 270.0f - d : 450.0f - d;
}
static inline int rcmMirror(float d) { return rcmIsRight(rcmPicture(d)); }
/* the angle of a sheet turned `sheet` degrees by the game itself (a scripted spin, a paper form) */
static inline float rcmFromSheet(float sheet, int back) {
    return back ? 360.0f + rcmWrap(90.0f - sheet, 360.0f) : rcmWrap(270.0f - sheet, 360.0f);
}

typedef struct RcmTurn {
    float d;    /* the angle drawn, 0..720 between turns */
    float goal; /* where it is going, a whole circle away when that is the way round */
    int side;   /* the side last asked for */
} RcmTurn;

static inline float rcmLeft(const RcmTurn* t) { return t->goal - t->d; }
static inline int rcmEnded(const RcmTurn* t) { return fabsf(rcmLeft(t)) < RCM_ENDED; }

/* at rest on `side`, `lean` degrees out of flat */
static inline void rcmSnap(RcmTurn* t, int side, float lean) {
    t->side = side;
    t->d = t->goal = rcmSideAngle(side) + lean;
}

/* `side` asked for. The way round goes by the side asked for before and the one asked for now, never by the angle */
static inline void rcmAsk(RcmTurn* t, int side, float lean) {
    static const signed char kWay[4][4] = {
        {0, 1, -1, -1},  /* front right to front left up; to the backs down, through 0 */
        {-1, 0, 1, 1},
        {-1, -1, 0, 1},
        {1, 1, -1, 0},
    };
    const float want = rcmSideAngle(side) + lean;
    if (side != t->side) {
        const int way = kWay[t->side & 3][side & 3];
        t->d = rcmWrap(t->d, 720.0f);
        t->goal = want;
        if (way > 0 && t->goal < t->d) {
            t->goal += 720.0f;
        } else if (way < 0 && t->goal > t->d) {
            t->goal -= 720.0f;
        }
        t->side = side;
    } else {
        /* (the same side: only the lean can have changed; on the way it was going) */
        t->goal += want - rcmWrap(t->goal, 720.0f);
    }
}

/* dt frames on, `keep` of the angle left kept each. Right after an edge with half a turn or more still to go the
 * angle jumps half a turn on, so that nobody turns more than half round. 1 while it moved */
static inline int rcmStep(RcmTurn* t, float keep, float dt) {
    float left = rcmLeft(t);
    int was;
    if (left == 0.0f || dt <= 0.0f) {
        return 0;
    }
    was = rcmPicture(t->d);
    t->d += rcmClamp(left, -180.0f, 180.0f) * (1.0f - powf(keep, dt));
    left = rcmLeft(t);
    if (rcmPicture(t->d) != was && fabsf(left) >= 180.0f) {
        t->d += left > 0.0f ? 180.0f : -180.0f;
        left = rcmLeft(t);
    }
    if (fabsf(left) < 0.001f) {
        t->d = t->goal = rcmWrap(t->goal, 720.0f);
    }
    return 1;
}

/* the game's sheet in m turned `by` degrees more, to `d` of the circle, about its own middle (ofs, in the model) */
static inline void rcmTurnSheet(float (*m)[4], float by, float d, const float ofs[3]) {
    const float c = cosf(by * 0.017453292f), s = sinf(by * 0.017453292f);
    const float det = m[0][0] * (m[1][1] * m[2][2] - m[1][2] * m[2][1]) -
                      m[0][1] * (m[1][0] * m[2][2] - m[1][2] * m[2][0]) +
                      m[0][2] * (m[1][0] * m[2][1] - m[1][1] * m[2][0]);
    const float o[3] = {ofs[0], ofs[1], det < 0.0f ? -ofs[2] : ofs[2]};
    float px = m[0][3], pz = m[2][3];
    int k;
    for (k = 0; k < 3; k++) {
        const float l = sqrtf(m[0][k] * m[0][k] + m[1][k] * m[1][k] + m[2][k] * m[2][k]);
        if (l > 1e-6f) {
            px += m[0][k] / l * o[k];
            pz += m[2][k] / l * o[k];
        }
    }
    for (k = 0; k < 4; k++) {
        const float x = m[0][k] - (k == 3 ? px : 0.0f), z = m[2][k] - (k == 3 ? pz : 0.0f);
        m[0][k] = c * x + s * z + (k == 3 ? px : 0.0f);
        m[2][k] = c * z - s * x + (k == 3 ? pz : 0.0f);
    }
    if ((det < 0.0f) != (rcmMirror(d) != 0)) {
        for (k = 0; k < 3; k++) {
            m[k][2] = -m[k][2];
        }
    }
}

/* out = the matrix that flat (a paper shadow's: x and z moved by the height, the height pressed near to nothing) was
 * laid over: m = flat x out. out may be m */
static inline void rcmUnflat(const float (*flat)[4], const float (*m)[4], float (*out)[4]) {
    int k;
    for (k = 0; k < 4; k++) {
        const double one = k == 3 ? 1.0 : 0.0;
        const double y = ((double)m[1][k] - flat[1][3] * one) / flat[1][1];
        const double x = ((double)m[0][k] - flat[0][3] * one - flat[0][1] * y) / flat[0][0];
        const double z = ((double)m[2][k] - flat[2][3] * one - flat[2][1] * y) / flat[2][2];
        out[0][k] = (float)x;
        out[1][k] = (float)y;
        out[2][k] = (float)z;
    }
}

/* ---- the joints that rock after a stop, a landing or a turn: the angle t frames in (the first frame drawn is 1), a
 * swing of `power` degrees dying away over `frames`, `speed` degrees of its wave a frame. The figures are ours: */
#define RCM_ROCK_SPEED 20.0f      /* there and back in 18 frames */
#define RCM_ROCK_FRAMES 24.0f     /* after a stop */
#define RCM_ROCK_LONG 36.0f       /* after a landing or a turn */
#define RCM_ROCK_WALK 2.0f        /* degrees: from a walk */
#define RCM_ROCK_RUN 3.0f         /* from a run, a landing, and the big ones' turn */
#define RCM_ROCK_TURN_Y 10.0f     /* a turn, about an upright joint's axis */
#define RCM_ROCK_TURN_Z 7.0f      /* and in the sheet */
#define RCM_ROCK_AGAIN 12.0f      /* another only this long after the last began */
static inline float rcmSwing(float power, float speed, float frames, float t) {
    const float s = 1.0f - t / frames;
    return t < 0.0f || s <= 0.0f ? 0.0f : power * s * cosf(speed * t * 0.017453292f);
}

/* ---- the tails down to the floor (Vivian and her sisters): n joints from the top, room units (a tenth of the
 * game's), world axes */
#define RCM_TAIL_MAX 8
/* (ours) */
#define RCM_TAIL_SWAY 0.12f       /* room units each way, standing still */
#define RCM_TAIL_SWAY_RATE 0.0524 /* radians a frame: once in two seconds */
#define RCM_TAIL_TRAIL 0.8f       /* of the way sideways a picture of two frames, less by as much for each joint down */
#define RCM_TAIL_TILT 0.7f        /* of the floor's slope still to take, a frame */
typedef struct RcmTailIn {
    float ground[3]; /* the floor point under her */
    float top;       /* the top of the view where she stands */
    float right[3];  /* the camera's sideways axis, level */
    float fwd[2];    /* its level forward direction, x and z, length 1 */
    float speed;     /* hers, units a frame */
    double now;      /* frames (the sway's clock) */
} RcmTailIn;

/* where each joint wants to be: clip = where the clip puts it */
static inline void rcmTailWant(const RcmTailIn* in, int n, const float (*clip)[3], float (*want)[3]) {
    const int last = n - 1;
    const float sway =
        RCM_TAIL_SWAY * (float)sin(fmod(RCM_TAIL_SWAY_RATE * in->now, 6.283185307179586)) * (1.0f - rcmClamp(2.0f * in->speed, 0.0f, 1.0f));
    float first[3];
    int k, a;
    memcpy(first, clip[0], sizeof(first));
    if (first[1] > in->top) {
        first[1] = in->top;
    }
    for (k = 0; k < n; k++) {
        memcpy(want[k], clip[k], sizeof(want[k]));
    }
    for (a = 0; a < 3; a++) {
        want[last][a] = in->ground[a];
        want[last - 1][a] = in->ground[a] + clip[last - 1][a] - clip[last][a];
        for (k = 1; k <= 2 && last - 1 - k >= 0; k++) {
            want[last - 1 - k][a] = want[last - 1][a] + (first[a] - want[last - 1][a]) * (float)k / 3.0f;
        }
    }
    for (k = 0; k < n; k++) {
        const float s = sway * sinf(3.14159265f * (float)k / (float)last);
        for (a = 0; a < 3; a++) {
            want[k][a] += in->right[a] * s;
        }
    }
}

/* pos follows want over dt frames: the height at once, sideways slower toward the tip, along the camera's view at once */
static inline void rcmTailFollow(const RcmTailIn* in, int n, const float (*want)[3], float (*pos)[3], float dt) {
    int k, a;
    for (k = 0; k < n; k++) {
        const float slow = powf(RCM_TAIL_TRAIL, (float)(k + 1));
        for (a = 0; a < 3; a += 2) {
            const float d = rcmClamp(fabsf(in->fwd[a / 2]), 0.0f, 1.0f);
            const float keep = 1.0f - (d + slow * (1.0f - d)); /* (of what is left, a picture: two frames) */
            pos[k][a] += (want[k][a] - pos[k][a]) * (1.0f - (keep <= 0.0f ? 0.0f : powf(keep, 0.5f * dt)));
        }
        pos[k][1] = want[k][1];
    }
}

/* the rotation that takes straight up to n (length 1), rows */
static inline void rcmTilt(const float n[3], float r[3][3]) {
    const float c = n[1], k = 1.0f / (1.0f + (c > -0.99f ? c : -0.99f));
    r[0][0] = 1.0f - n[0] * n[0] * k, r[0][1] = n[0], r[0][2] = -n[0] * n[2] * k;
    r[1][0] = -n[0], r[1][1] = c, r[1][2] = -n[2];
    r[2][0] = -n[0] * n[2] * k, r[2][1] = n[2], r[2][2] = 1.0f - n[2] * n[2] * k;
}

#ifdef __cplusplus
}
#endif
#endif
