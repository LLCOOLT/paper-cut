/* The remake characters' turn, rocking joints and tails (port/include/port/remake_charmove_math.h), the sums alone:
 *   clang -O1 -Wall -Iport/include tests/port/remake_charmove_test.c -o remake_charmove_test && ./remake_charmove_test */
#include "port/remake_charmove_math.h"
#include <stdio.h>

static int sBad;
static void check(int ok, const char* what) {
    if (!ok) {
        printf("FAIL %s\n", what);
        sBad++;
    }
}
static int near_(float a, float b, float by) { return fabsf(a - b) <= by; }

static void mul(const float (*a)[4], const float (*b)[4], float (*out)[4]) {
    float r[3][4];
    int i, j;
    for (i = 0; i < 3; i++) {
        for (j = 0; j < 4; j++) {
            r[i][j] = a[i][0] * b[0][j] + a[i][1] * b[1][j] + a[i][2] * b[2][j] + (j == 3 ? a[i][3] : 0.0f);
        }
    }
    memcpy(out, r, sizeof(r));
}
/* a paper shadow is the sheet as it is drawn that frame, laid flat: a head's and a hand's shadow lie where the light
 * through the turned head and hand meets the ground, in every frame of every turn, far from the room's middle too */
static void shadows(void) {
    static const float kAt[3][3] = {{0.0f, 0.0f, 0.0f}, {850.0f, 310.0f, -420.0f}, {-1500.0f, -90.0f, 700.0f}};
    static const float kPoint[2][4] = {{2.0f, 32.0f, 0.0f, 1.0f}, {-9.0f, 14.0f, 0.4f, 1.0f}};
    static const float kOfs[3] = {0.0f, 0.0f, 0.0f};
    const float ax = 0.9f, az = -1.3f, keep = 0.002f; /* (as paper_pc.c shadowMtx) */
    float worst = 0.0f, late = 0.0f;
    int at, a, b, f, k, r;
    for (at = 0; at < 3; at++) {
        const float g = kAt[at][1];
        const float flat[3][4] = {{1.0f, -ax, 0.0f, ax * g}, {0.0f, keep, 0.0f, g * (1.0f - keep)}, {0.0f, -az, 1.0f, az * g}};
        for (a = 0; a < 4; a++) {
            for (b = 0; b < 4; b++) {
                RcmTurn t;
                rcmSnap(&t, a, 0.0f);
                rcmAsk(&t, b, 0.0f);
                for (f = 0; f < 40; f++) {
                    /* the game's own sheet, somewhere else in its turn, mirrored or not */
                    const float own = 9.0f * (float)f, co = cosf(own * 0.017453292f), si = sinf(own * 0.017453292f);
                    const float mir = (f & 1) ? -1.0f : 1.0f;
                    const float game[3][4] = {{co, 0.0f, si * mir, kAt[at][0]}, {0.0f, 1.0f, 0.0f, g}, {-si, 0.0f, co * mir, kAt[at][2]}};
                    float drawn[3][4], shade[3][4], want[3][4];
                    rcmStep(&t, RCM_KEEP_PAPER, 1.0f);
                    memcpy(drawn, game, sizeof(drawn));
                    rcmTurnSheet(drawn, rcmSheet(t.d) - own, t.d, kOfs);
                    mul(flat, (const float(*)[4])drawn, want);
                    mul(flat, game, shade);
                    rcmUnflat(flat, (const float(*)[4])shade, shade);
                    rcmTurnSheet(shade, rcmSheet(t.d) - own, t.d, kOfs);
                    mul(flat, (const float(*)[4])shade, shade);
                    for (k = 0; k < 2; k++) {
                        for (r = 0; r < 3; r++) {
                            float d = 0.0f;
                            int c;
                            for (c = 0; c < 4; c++) {
                                d += (shade[r][c] - want[r][c]) * kPoint[k][c];
                            }
                            worst = fmaxf(worst, fabsf(d));
                        }
                    }
                    /* (what turning the flattened sheet gave) */
                    mul(flat, game, shade);
                    rcmTurnSheet(shade, rcmSheet(t.d) - own, t.d, kOfs);
                    late = fmaxf(late, fabsf((shade[0][1] - want[0][1]) * 32.0f));
                }
            }
        }
    }
    printf("shadow against the turned sheet: %.3f units off at most (turned once flat: %.1f)\n", worst, late);
    check(worst < 0.1f, "the shadow turns with its owner");
    check(late > 5.0f, "the check tells the two apart");
}

int main(void) {
    static const char* const kName[4] = {"FR", "FL", "BL", "BR"};
    RcmTurn t;
    int a, b, i;
    /* left by the frame: never past the end, as good as done in a quarter of a second */
    rcmSnap(&t, RCM_FR, 0.0f);
    rcmAsk(&t, RCM_FL, 0.0f);
    check(rcmLeft(&t) == 180.0f, "front right to front left: 180 up");
    rcmStep(&t, RCM_KEEP_PAPER, 1.0f);
    check(near_(rcmLeft(&t), 180.0f * RCM_KEEP_PAPER, 0.01f), "a frame's share");
    for (i = 1; i < 200 && !rcmEnded(&t); i++) {
        rcmStep(&t, RCM_KEEP_PAPER, 1.0f);
        check(rcmLeft(&t) >= 0.0f, "no overshoot");
    }
    check(i >= 15 && i <= 16, "ended in a quarter of a second");
    /* all twelve turns: one swap of picture, straight from the old one to the new, near an edge; ended in time */
    for (a = 0; a < 4; a++) {
        for (b = 0; b < 4; b++) {
            const int jump = (a ^ b) == 2;
            int swaps = 0, swapAt = 0, endAt = 0, pic = a;
            float first;
            if (a == b) {
                continue;
            }
            rcmSnap(&t, a, 0.0f);
            rcmAsk(&t, b, 0.0f);
            check(near_(fabsf(rcmLeft(&t)), jump ? 360.0f : 180.0f, 0.01f), "the way round");
            first = rcmLeft(&t);
            for (i = 1; i <= 80; i++) {
                rcmStep(&t, RCM_KEEP_PAPER, 1.0f);
                if (rcmPicture(t.d) != pic) {
                    swaps++;
                    swapAt = i;
                    check(rcmPicture(t.d) == b, "straight to the new picture");
                    check(fabsf(cosf(rcmSheet(t.d) * 0.017453292f)) < 0.55f, "swapped near the edge");
                    pic = rcmPicture(t.d);
                }
                if (endAt == 0 && rcmEnded(&t)) {
                    endAt = i;
                }
            }
            check(swaps == 1, "one swap");
            check(t.d == rcmSideAngle(b), "ends on the side");
            check(rcmMirror(t.d) == rcmIsRight(b), "the mirror of the side");
            check(near_(fabsf(rcmWrap180(rcmSheet(t.d))), rcmIsRight(b) ? 180.0f : 0.0f, 0.01f), "flat");
            printf("%s to %s: %+.0f, swap in frame %d, ended in frame %d\n", kName[a], kName[b], first, swapAt, endAt);
        }
    }
    /* a new side in the middle of a turn, everywhere: it always comes to rest there, by no more than two whole turns */
    for (a = 0; a < 4; a++) {
        for (b = 0; b < 4; b++) {
            int c, at;
            for (c = 0; c < 4; c++) {
                for (at = 1; at < 30; at++) {
                    rcmSnap(&t, a, 0.0f);
                    rcmAsk(&t, b, 0.0f);
                    for (i = 0; i < at; i++) {
                        rcmStep(&t, RCM_KEEP_PAPER, 1.0f);
                    }
                    rcmAsk(&t, c, 0.0f);
                    for (i = 0; i < 200; i++) {
                        rcmStep(&t, RCM_KEEP_PAPER, 1.0f);
                    }
                    check(t.d == rcmSideAngle(c) && t.goal == t.d, "comes to rest after a change of mind");
                }
            }
        }
    }
    /* half frames add up to whole ones */
    {
        RcmTurn u;
        rcmSnap(&t, RCM_FL, 0.0f);
        rcmAsk(&t, RCM_FR, 0.0f);
        u = t;
        rcmStep(&t, RCM_KEEP_PAPER, 1.0f);
        rcmStep(&u, RCM_KEEP_PAPER, 0.5f);
        rcmStep(&u, RCM_KEEP_PAPER, 0.5f);
        check(near_(t.d, u.d, 0.01f), "two half frames are one");
    }
    /* the lean: out of flat and back, the picture kept */
    rcmSnap(&t, RCM_BR, 0.0f);
    rcmAsk(&t, RCM_BR, -RCM_LEAN);
    for (i = 0; i < 100; i++) {
        rcmStep(&t, RCM_KEEP_PAPER, 1.0f);
        check(rcmPicture(t.d) == RCM_BR, "a lean keeps the picture");
    }
    check(t.d == 630.0f - RCM_LEAN, "the back's lean");
    rcmAsk(&t, RCM_FR, RCM_LEAN);
    check(near_(rcmLeft(&t), 180.0f + 2.0f * RCM_LEAN, 0.01f), "leaning back right to leaning front right, up");
    /* the sides by the facing: each held a little past its line */
    check(!rcmFacingBack(0, RCM_BACK - 0.5f) && rcmFacingBack(1, RCM_BACK - 0.5f) && !rcmFacingBack(1, RCM_BACK + 0.5f) &&
              rcmFacingBack(0, 0.5f - RCM_BACK + RCM_HOLD),
          "the back's edge");
    check(!rcmFacingRight(0, 0.5f) && rcmFacingRight(0, RCM_HOLD + 0.5f) && rcmFacingRight(1, 0.5f) && !rcmFacingRight(1, -0.5f) &&
              !rcmFacingRight(0, 179.5f),
          "left and right");
    /* the sheets: left as made, right half round and mirrored; an angle of the game's there and back */
    check(rcmSheet(270.0f) == 0.0f && rcmSheet(90.0f) == 180.0f && rcmSheet(450.0f) == 0.0f && rcmSheet(630.0f) == -180.0f,
          "the sheets");
    for (i = -400; i < 400; i += 7) {
        check(near_(rcmWrap180(rcmSheet(rcmFromSheet((float)i, 0)) - (float)i), 0.0f, 0.01f), "front there and back");
        check(near_(rcmWrap180(rcmSheet(rcmFromSheet((float)i, 1)) - (float)i), 0.0f, 0.01f), "back there and back");
        check(rcmIsBack(rcmPicture(rcmFromSheet((float)i, 1))) && !rcmIsBack(rcmPicture(rcmFromSheet((float)i, 0))),
              "which half");
    }
    /* the rocking */
    check(near_(rcmSwing(2.0f, 20.0f, 24.0f, 1.0f), 1.8f, 0.05f) && rcmSwing(2.0f, 20.0f, 24.0f, 24.0f) == 0.0f, "a stop");
    check(near_(rcmSwing(2.0f, 20.0f, 24.0f, 9.0f), -1.25f, 0.05f), "a stop's other side");
    /* the tail */
    {
        static const float kClip[5][3] = {{0, 5, 0}, {0, 4, 0}, {0, 3, 0}, {0, 2, 0}, {0, 1, 0}};
        RcmTailIn in = {{0, 0, 0}, 100.0f, {1, 0, 0}, {0, -1}, 1.0f, 0.0};
        float want[5][3], pos[5][3], up[3] = {0, 1, 0}, r[3][3], n[3] = {0.6f, 0.8f, 0.0f};
        rcmTailWant(&in, 5, kClip, want);
        check(want[4][1] == 0.0f && want[3][1] == 1.0f && near_(want[2][1], 1.0f + 4.0f / 3.0f, 0.001f) &&
                  near_(want[1][1], 1.0f + 8.0f / 3.0f, 0.001f) && want[0][1] == 5.0f,
              "five joints");
        rcmTailWant(&in, 4, kClip, want);
        check(near_(want[1][1], 1.0f + 4.0f / 3.0f, 0.001f) && near_(want[0][1], 1.0f + 8.0f / 3.0f, 0.001f),
              "four joints: the first moves too");
        rcmTailWant(&in, 5, kClip, want);
        memset(pos, 0, sizeof(pos));
        for (i = 0; i < 5; i++) {
            want[i][0] = want[i][2] = 1.0f;
        }
        rcmTailFollow(&in, 5, (const float(*)[3])want, pos, 2.0f);
        check(near_(pos[0][0], RCM_TAIL_TRAIL, 0.001f) && near_(pos[4][0], powf(RCM_TAIL_TRAIL, 5.0f), 0.001f), "trails toward the tip");
        check(pos[4][2] == 1.0f && pos[4][1] == want[4][1], "never in depth or height");
        rcmTilt(up, r);
        check(r[0][0] == 1.0f && r[1][1] == 1.0f && r[2][2] == 1.0f && r[0][1] == 0.0f, "no tilt");
        rcmTilt(n, r);
        check(near_(r[0][1], 0.6f, 1e-5f) && near_(r[1][1], 0.8f, 1e-5f) &&
                  near_(r[0][0] * r[0][1] + r[1][0] * r[1][1] + r[2][0] * r[2][1], 0.0f, 1e-5f),
              "a tilt takes up to the slope");
    }
    shadows();
    printf("%s\n", sBad == 0 ? "remake_charmove: ok" : "remake_charmove: FAILED");
    return sBad != 0;
}
