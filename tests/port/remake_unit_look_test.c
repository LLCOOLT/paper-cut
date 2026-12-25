/* A fighter's looks (port/include/port/remake_unit_look_math.h), the sums alone:
 *   clang -O1 -Wall -Iport/include tests/port/remake_unit_look_test.c -o unit_look_test && ./unit_look_test */
#include "port/remake_unit_look_math.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int sBad;
static void check(int ok, const char* what) {
    if (!ok) {
        printf("FAIL %s\n", what);
        sBad++;
    }
}

int main(void) {
    int v = 255, n = 0, i;
    RulBurn b = {0, 0};
    float rgb[3], a[3], lo = 2.0f, hi = -1.0f;
    /* his turn over: the GameCube's goal in its own upward steps, never past it, and back the same way */
    while (v != RUL_DONE && n < 100) {
        v = rulLevel(v, RUL_DONE);
        check(v >= RUL_DONE, "not past the goal");
        n++;
    }
    check(n == (255 - RUL_DONE + RUL_STEP - 1) / RUL_STEP, "steps down");
    check(rulLevel(RUL_DONE, 255) == RUL_DONE + RUL_STEP && rulLevel(255, 255) == 255, "steps up, and rests");
    /* a burn: as long as asked from its first frame, though the flag goes; not again while it stays; again when anew */
    for (n = 0, i = 0; i < 200; i++) {
        n += rulBurn(&b, i < 5, 50);
    }
    check(n == 50, "a burn's length");
    b.left = b.flag = 0;
    for (n = 0, i = 0; i < 200; i++) {
        n += rulBurn(&b, 1, 50);
    }
    check(n == 50, "a flag that stays burns once");
    b.left = b.flag = 0;
    for (n = 0, i = 0; i < 200; i++) {
        n += rulBurn(&b, i < 10 || (i >= 20 && i < 25), 50);
    }
    check(n == 70, "burnt again on the way: the time from the new one");
    /* the shimmer: whole at its start, above the paper's cut, no jump from frame to frame or round to round */
    for (i = 0; i < 400; i++) {
        const float s = rulShimmer(i, 132.0), t = rulShimmer(i + 1, 132.0);
        lo = s < lo ? s : lo;
        hi = s > hi ? s : hi;
        check(fabsf(t - s) < 0.01f, "the shimmer is slow");
    }
    check(rulShimmer(0, 132.0) == 1.0f && lo > 0.6f && hi <= 1.0f, "the shimmer's range");
    /* grey: greys stay, white and black too; green is lighter than red, red than blue */
    for (i = 0; i < 256; i++) {
        const int g = rulGrey((unsigned char)i, (unsigned char)i, (unsigned char)i);
        check(g == i, "a grey stays as it is");
    }
    check(rulGrey(0, 255, 0) > rulGrey(255, 0, 0) && rulGrey(255, 0, 0) > rulGrey(0, 0, 255), "the colours' weights");
    /* the GameCube's layouts: every texel grey, its clearness kept, a CMPR block's kind kept */
    {
        unsigned seed = 1;
        int n4 = 0, n3 = 0, bad = 0, off = 0;
        for (i = 0; i < 200000; i++) {
            unsigned char q[8], o[8];
            unsigned c0, c1, d0, d1;
            int k, m;
            for (k = 0; k < 8; k++) {
                seed = seed * 1103515245u + 12345u;
                q[k] = (unsigned char)(seed >> 16);
            }
            if (i % 7 == 0) {
                q[2] = q[0]; /* (ends close together: one grey) */
                q[3] = q[1] ^ 1;
            }
            memcpy(o, q, 8);
            rulGreyCmpr(q, 8);
            c0 = o[0] << 8 | o[1], c1 = o[2] << 8 | o[3], d0 = q[0] << 8 | q[1], d1 = q[2] << 8 | q[3];
            c0 > c1 ? n4++ : n3++;
            bad += (c0 > c1) != (d0 > d1);
            for (m = 0; m < 16; m++) {
                int was[3], now[3], w0[3], w1[3], v0[3], v1[3];
                const unsigned a0 = o[4 + m / 4] >> (6 - m % 4 * 2) & 3, a1 = q[4 + m / 4] >> (6 - m % 4 * 2) & 3;
                if (c0 <= c1 && (a0 == 3 || a1 == 3)) {
                    bad += a0 != a1;
                    continue;
                }
                for (k = 0; k < 3; k++) {
                    const int sh = k == 0 ? 11 : k == 1 ? 5 : 0, mx = k == 1 ? 63 : 31;
                    w0[k] = (int)(c0 >> sh & (unsigned)mx) * 255 / mx, w1[k] = (int)(c1 >> sh & (unsigned)mx) * 255 / mx;
                    v0[k] = (int)(d0 >> sh & (unsigned)mx) * 255 / mx, v1[k] = (int)(d1 >> sh & (unsigned)mx) * 255 / mx;
                    was[k] = a0 == 0 ? w0[k] : a0 == 1 ? w1[k] : c0 <= c1 ? (w0[k] + w1[k]) / 2 : a0 == 2 ? (2 * w0[k] + w1[k]) / 3 : (w0[k] + 2 * w1[k]) / 3;
                    now[k] = a1 == 0 ? v0[k] : a1 == 1 ? v1[k] : c0 <= c1 ? (v0[k] + v1[k]) / 2 : a1 == 2 ? (2 * v0[k] + v1[k]) / 3 : (v0[k] + 2 * v1[k]) / 3;
                }
                bad += abs(now[0] - now[1]) > 9 || abs(now[0] - now[2]) > 9;
                if (a0 < 2) { /* (an end's own colour: its grey) */
                    off += abs(now[1] - (int)rulGrey((unsigned char)was[0], (unsigned char)was[1], (unsigned char)was[2])) > 10;
                }
            }
        }
        check(bad == 0 && off == 0 && n4 > 1000 && n3 > 1000, "CMPR blocks");
        for (i = 0; i < 65536; i++) {
            unsigned char t[2] = {(unsigned char)(i >> 8), (unsigned char)i};
            unsigned c;
            rulGrey16(t, 2, 1);
            c = (unsigned)t[0] << 8 | t[1];
            if (i & 0x8000) {
                bad += !(c & 0x8000) || (c >> 10 & 31) != (c & 31) || (c >> 5 & 31) != (c & 31);
            } else {
                bad += (c & 0xF000) != ((unsigned)i & 0xF000) || (c >> 8 & 15) != (c & 15) || (c >> 4 & 15) != (c & 15);
            }
        }
        check(bad == 0, "RGB5A3");
        {
            unsigned char t[64] = {0};
            t[2] = 7, t[3] = 255; /* the second texel: alpha 7, red */
            rulGreyTiles(t, 64);
            check(t[2] == 7 && t[3] == rulGrey(255, 0, 0) && t[34] == t[3] && t[35] == t[3] && t[1] == 0, "RGBA8 tiles");
        }
    }
    /* the shine: its ends meet dark, its middle bright */
    rulShine(0.0f, a);
    rulShine(1.0f, rgb);
    check(a[0] + a[1] + a[2] < 0.001f && rgb[0] + rgb[1] + rgb[2] < 0.001f, "the strip's ends");
    rulShine(0.5f, rgb);
    check(rgb[0] + rgb[1] + rgb[2] > 1.0f, "the strip's middle");
    printf(sBad ? "%d failed\n" : "remake_unit_look_test ok\n", sBad);
    return sBad != 0;
}
