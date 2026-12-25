/* The remake's camera move (port/include/port/remake_cam_arc.h) against the behaviour spec, without the game:
 * clang -O1 -I port/include tools/port/remake_cam_arc_test.c -o arctest && ./arctest */
#include "port/remake_cam_arc.h"

#include <stdio.h>
#include <stdlib.h>

static int bad;

static float apart(const float* a, const float* b) {
    return sqrtf((a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]) + (a[2] - b[2]) * (a[2] - b[2]));
}

static void check(const char* what, int ok, float v) {
    if (!ok) {
        printf("FAIL %s (%.4f)\n", what, v);
        bad++;
    }
}

static float rnd(float r) {
    return ((float)rand() / (float)RAND_MAX * 2.0f - 1.0f) * r;
}

int main(void) {
    int n, i;
    for (n = 0; n < 20000; n++) {
        const float nA[3] = {rnd(400), rnd(100), rnd(400)}, oA[3] = {rnd(400), rnd(100), rnd(400)};
        const float nE[3] = {nA[0] + rnd(500), nA[1] + 20 + rnd(80), nA[2] + rnd(500)};
        const float oE[3] = {oA[0] + rnd(500), oA[1] + 20 + rnd(80), oA[2] + rnd(500)};
        float t = ARC_NO_TURN, e[3], a[3], was[3], step = 0.0f;
        if (!arcBlend(nE, nA, oE, oA, 1.0f, &t, e, a)) {
            continue;
        }
        check("starts on the old eye", apart(e, oE) < 0.05f, apart(e, oE));
        check("starts on the old look-at", apart(a, oA) < 0.05f, apart(a, oA));
        for (i = 199; i >= 0; i--) {
            was[0] = e[0], was[1] = e[1], was[2] = e[2];
            arcBlend(nE, nA, oE, oA, (float)i / 200.0f, &t, e, a);
            step = fmaxf(step, apart(e, was));
        }
        check("ends on the new eye", apart(e, nE) < 0.05f, apart(e, nE));
        check("ends on the new look-at", apart(a, nA) < 0.05f, apart(a, nA));
        check("no jump on the way", step < 40.0f, step);
    }
    { /* a quarter turn at one distance about one point keeps the distance; the straight line loses 29 % of it */
        const float at[3] = {10, 40, -20}, n1[3] = {10, 140, 480}, o1[3] = {510, 140, -20};
        float t = ARC_NO_TURN, e[3], a[3];
        for (i = 0; i <= 100; i++) {
            arcBlend(n1, at, o1, at, (float)i / 100.0f, &t, e, a);
            check("distance kept", fabsf(apart(e, at) / apart(n1, at) - 1.0f) < 0.001f, apart(e, at));
            check("look-at kept", apart(a, at) < 0.01f, apart(a, at));
        }
    }
    { /* the same turn at both ends: the straight lines */
        const float nA[3] = {0, 40, 0}, nE[3] = {0, 90, 500}, oA[3] = {200, 60, -50}, oE[3] = {200, 110, 450};
        float t = ARC_NO_TURN, e[3], a[3], s[3];
        for (i = 0; i <= 100; i++) {
            const float w = (float)i / 100.0f;
            int k;
            for (k = 0; k < 3; k++) {
                s[k] = nE[k] + (oE[k] - nE[k]) * w;
            }
            arcBlend(nE, nA, oE, oA, w, &t, e, a);
            check("straight", apart(e, s) < 0.05f, apart(e, s));
        }
    }
    { /* half a turn, a hair either side: the same way round */
        const float at[3] = {0, 0, 0}, nE[3] = {0, 50, 500};
        float t, e[3], a[3], x;
        for (x = -0.2f; x <= 0.2f; x += 0.1f) {
            const float oE[3] = {x, 50, -500};
            t = ARC_NO_TURN;
            arcBlend(nE, at, oE, at, 0.5f, &t, e, a);
            check("half a turn, one side", e[0] < -400.0f, e[0]);
        }
        /* and an end that moves past half a turn on the way never swaps sides */
        t = ARC_NO_TURN;
        for (x = -20.0f; x <= 20.0f; x += 1.0f) {
            const float oE[3] = {x, 50, -500};
            arcBlend(nE, at, oE, at, 0.5f, &t, e, a);
            check("no swap", e[0] < -400.0f || (x < -15.0f && t > 0.0f) || t > 0.0f, e[0]);
            if (x > -20.0f) {
                static float last;
                check("no swap, step", x < -18.5f || fabsf(e[0] - last) < 10.0f, e[0] - last);
                last = e[0];
            }
        }
    }
    { /* straight up, or no distance: the straight lines are left to it */
        const float at[3] = {0, 0, 0}, up[3] = {0, 500, 0}, nE[3] = {0, 50, 500};
        float t = ARC_NO_TURN, e[3], a[3];
        check("up", !arcBlend(up, at, nE, at, 0.5f, &t, e, a), 0);
        check("none", !arcBlend(nE, at, at, at, 0.5f, &t, e, a), 0);
    }
    printf(bad ? "arc: %d wrong\n" : "arc: ok\n", bad);
    return bad != 0;
}
