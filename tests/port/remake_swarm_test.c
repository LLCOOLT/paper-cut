/* Smorg's swarm (port/include/port/remake_swarm_math.h), the sums alone:
 *   clang -O1 -Wall -Iport/include tests/port/remake_swarm_test.c -o swarm_test && ./swarm_test */
#include "port/remake_swarm_math.h"
#include <stdio.h>

static int sBad;
static void check(int ok, const char* what) {
    if (!ok) {
        printf("FAIL %s\n", what);
        sBad++;
    }
}

int main(void) {
    /* the swarm's frames: a list of 20 pictures two apart is one loop of 40, spread over a clip of any length */
    check(rswFrame(0, 0, 38, 20, 60, 1) == 0.0f, "the loop's start");
    check(fabsf(rswFrame(20, 0, 38, 20, 60, 1) - 30.0f) < 0.001f, "its half");
    check(fabsf(rswFrame(38, 0, 38, 20, 40, 1) - 38.0f) < 0.001f, "its last, a clip as long");
    check(rswFrame(11, 3, 11, 2, 8, 1) == 3.0f && rswFrame(11, 3, 11, 2, 8, 0) == 8.0f, "a pair of pictures");
    check(rswFrame(5, 0, 38, 20, 0, 1) == 0.0f, "a clip of no length");
    { /* the stage's edge: whole over the floor or before its front, gone under it, cut across it */
        const float over[3][3] = {{0, 0, 5}, {0, 8, 5}, {8, 0, 5}}, under[3][3] = {{0, -9, 5}, {0, -1, 5}, {8, -9, 5}};
        const float one[3][3] = {{0, -4, 5}, {0, 4, 5}, {8, -4, 5}}, two[3][3] = {{0, 4, 5}, {8, 4, 5}, {0, -4, 5}};
        const float fore[3][3] = {{0, -9, 11}, {0, -1, 11}, {8, -9, 10}}, st[3][2] = {{0, 1}, {0, 0}, {1, 1}};
        float o[6][5];
        int i, n, low = 0;
        check(rswUnder(over, 0, 10) == 0 && rswUnder(under, 0, 10) == 1 && rswUnder(one, 0, 10) == 2 &&
                  rswUnder(two, 0, 10) == 2 && rswUnder(fore, 0, 10) == 0, "which are cut");
        check(rswOver(one, st, 0, o) == 1 && fabsf(o[0][1]) < 0.001f && fabsf(o[0][4] - 0.5f) < 0.001f, "a tip's half");
        n = rswOver(two, st, 0, o);
        for (i = 0; i < n * 3; i++) {
            low += o[i][1] < 0.0f;
        }
        check(n == 2 && low == 0, "two corners over: a square's two");
    }
    { /* a leg over the edge: in one piece from the floor down, in order from back to front, before the front and out of
         the audience's dark; the body stays under the stage */
        float y, z, last = 90.0f;
        for (y = 15.0f; y > -60.0f; y -= 1.0f) {
            const float at = rswDepth(90.0f, rswOut(y, 90.0f, 0.0f, 70.0f), 70.0f, 100.0f);
            check(at >= last && at - last < 1.5f, "comes out bit by bit");
            last = at;
        }
        for (z = 0.0f, last = -1.0f; z < 200.0f; z += 0.5f) {
            const float at = rswDepth(z, rswOut(-20.0f, z, 0.0f, 70.0f), 70.0f, 100.0f);
            check(at > last, "in order");
            check(z <= 70.0f ? at == z : z < 85.0f || (at > 102.5f && (at < 105.0f || at == z)), "where it is seen");
            last = at;
        }
        check(rswOut(13, 90, 0, 70) == 0.0f && rswOut(-20, 60, 0, 70) == 0.0f, "what stays");
    }
    printf(sBad ? "%d failed\n" : "remake_swarm_test ok\n", sBad);
    return sBad != 0;
}
