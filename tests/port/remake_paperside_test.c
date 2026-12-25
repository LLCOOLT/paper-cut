/* Luigi's L on a paper form (port/include/port/paper_side_math.h), without the game: sheets folded as the forms are
 * (paper-thin, a plane, a tube, a boat), at every turn and in both facings (mirrored as the game mirrors him), are
 * measured as the game measures them, and against a picture of them drawn here pixel by pixel: taken for the side the
 * sum says, the L must read right wherever it is seen.
 *   clang -O1 -Wall -Iport/include tests/port/remake_paperside_test.c -o paperside_test && ./paperside_test */
#include "port/paper_side_math.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PI 3.14159265358979f
#define COLS 24
typedef struct Sheet {
    float pos[(COLS + 1) * 2][3];
    float st[(COLS + 1) * 2][2];
} Sheet;

/* a sheet of two rows of corners, its picture upright on it (t down), bent along its width */
static void sheet(Sheet* s, int form) {
    int i, r;
    for (i = 0; i <= COLS; i++) {
        const float u = (float)i / COLS, w = (u - 0.5f) * 30.0f;
        for (r = 0; r < 2; r++) {
            float* p = s->pos[i * 2 + r];
            const float y = r ? 0.0f : 30.0f;
            float x = w, z = 0.0f, dy = 0.0f;
            if (form == 1) { /* a plane: folded down its middle, the wings bent out */
                const float a = fabsf(w);
                x = a < 9.0f ? -a : -9.0f;
                z = w < 0.0f ? 0.6f + (a > 9.0f ? a - 9.0f : 0.0f) : -0.6f - (a > 9.0f ? a - 9.0f : 0.0f);
                dy = a > 9.0f ? 2.0f : 0.0f;
            } else if (form == 2) { /* a tube: once round and a little over */
                const float h = u * 2.1f * PI, rad = 5.0f + u * 0.4f;
                x = -rad * sinf(h);
                z = -rad * cosf(h);
            } else if (form == 3) { /* a boat: two sides leaning together at the ends */
                x = 12.0f * cosf(u * 2.0f * PI);
                z = -5.0f * sinf(u * 2.0f * PI);
                dy = 2.0f * cosf(u * 4.0f * PI);
            }
            p[0] = x;
            p[1] = y + dy;
            p[2] = z;
            s->st[i * 2 + r][0] = u;
            s->st[i * 2 + r][1] = r ? 1.0f : 0.0f;
        }
    }
}

#define W 96
static float sNear[W][W];
static signed char sMir[W][W]; /* 1 the picture mirrored there, 0 as taken, -1 nothing or not the L's place */
static void draw(const float e[3][3], const float st[3][2], int cull) {
    float x[3], y[3], d[3], a, uv;
    int k, i, j;
    for (k = 0; k < 3; k++) {
        d[k] = -e[k][2];
        x[k] = (e[k][0] / d[k] * 8.0f + 0.5f) * W;
        y[k] = (e[k][1] / d[k] * 8.0f + 0.5f) * W;
    }
    a = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
    uv = (st[1][0] - st[0][0]) * (st[2][1] - st[0][1]) - (st[2][0] - st[0][0]) * (st[1][1] - st[0][1]);
    if (fabsf(a) < 1e-6f || (cull == 1 && a > 0) || (cull == 2 && a < 0)) {
        return;
    }
    for (j = 0; j < W; j++) {
        for (i = 0; i < W; i++) {
            const float px = i + 0.5f, py = j + 0.5f;
            const float b1 = ((px - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (py - y[0])) / a;
            const float b2 = ((x[1] - x[0]) * (py - y[0]) - (px - x[0]) * (y[1] - y[0])) / a;
            const float z = d[0] + b1 * (d[1] - d[0]) + b2 * (d[2] - d[0]);
            if (b1 >= 0 && b2 >= 0 && b1 + b2 <= 1 && z < sNear[j][i]) {
                sNear[j][i] = z;
                {
                    const float u = st[0][0] + b1 * (st[1][0] - st[0][0]) + b2 * (st[2][0] - st[0][0]);
                    const float v = st[0][1] + b1 * (st[1][1] - st[0][1]) + b2 * (st[2][1] - st[0][1]);
                    /* (the L: a little to one side of the picture's middle, near its top) */
                    sMir[j][i] = u > 0.35f && u < 0.65f && v > 0.05f && v < 0.35f ? (a > 0) == (uv > 0) : -1;
                }
            }
        }
    }
}

int main(void) {
    static const char* const kNames[] = {"paper-thin", "plane", "tube", "boat"};
    int form, facing, deg, i, k, bad = 0, seen[4][2] = {{0}};
    for (form = 0; form < 4; form++) {
        int wrong = 0, shown = 0;
        Sheet s;
        sheet(&s, form);
        for (facing = 0; facing < 2; facing++) {
            int last = facing; /* (as he himself last showed) */
            for (deg = -80; deg <= 260; deg += 5) {
                const float c = cosf(deg * PI / 180.0f), n = sinf(deg * PI / 180.0f);
                static PaperSide sum;
                int as = 0, mir = 0, side, right;
                sum.n = 0;
                memset(sMir, -1, sizeof(sMir));
                for (i = 0; i < W * W; i++) {
                    sNear[i / W][i % W] = 1e9f;
                }
                for (i = 0; i < COLS * 2; i++) {
                    float e[3][3], st[3][2];
                    for (k = 0; k < 3; k++) {
                        const int v = i + k;
                        const float x = s.pos[v][0], z = s.pos[v][2] * (facing ? -1.0f : 1.0f);
                        /* (his z scale of -1, then half a turn: how the game faces him the other way) */
                        const float tx = facing ? -x : x, tz = facing ? -z : z;
                        e[k][0] = c * tx + n * tz;
                        e[k][1] = s.pos[v][1] - 15.0f;
                        e[k][2] = -n * tx + c * tz - 400.0f;
                        st[k][0] = s.st[v][0];
                        st[k][1] = s.st[v][1];
                    }
                    paperSideTri(&sum, (const float(*)[3])e, (const float(*)[2])st, 0);
                    draw((const float(*)[3])e, (const float(*)[2])st, 0);
                }
                for (i = 0; i < W * W; i++) {
                    as += sMir[i / W][i % W] == 0;
                    mir += sMir[i / W][i % W] == 1;
                }
                side = last = paperSideOf(&sum, last);
                right = side ? mir : as;
                if (as + mir < 24) {
                    continue; /* (edge-on, the L not seen or a sliver of it, a 400th of the view) */
                }
                shown++;
                seen[form][side]++;
                /* (a fold through the L shows it both ways: no better answer) */
                wrong += right * 2 < as + mir && abs(as - mir) * 5 > as + mir;
            }
        }
        printf("%s: %d views, %d as taken, %d mirrored, wrong %d\n", kNames[form], shown, seen[form][0], seen[form][1],
               wrong);
        bad += wrong;
    }
    /* a sheet facing the eye: as taken; its mirror image: mirrored; edge-on: what it was */
    {
        const float e[3][3] = {{0, 10, -100}, {0, 0, -100}, {10, 0, -100}}, m[3][3] = {{0, 10, -100}, {0, 0, -100}, {-10, 0, -100}};
        const float t[3][3] = {{0, 10, -100}, {0, 0, -100}, {0, 0, -110}}, st[3][2] = {{0, 0}, {0, 1}, {1, 1}};
        static PaperSide a, b, c, d;
        paperSideTri(&a, e, st, 0);
        paperSideTri(&b, m, st, 0);
        paperSideTri(&c, t, st, 0);
        paperSideTri(&d, e, st, 1); /* (counter-clockwise: a back) */
        if (paperSideOf(&a, 1) != 0 || paperSideOf(&b, 0) != 1 || paperSideOf(&c, 1) != 1 || paperSideOf(&d, -1) != -1) {
            printf("FAIL the plain cases\n");
            bad++;
        }
    }
    for (form = 0; form < 4; form++) {
        bad += seen[form][0] == 0 || seen[form][1] == 0; /* (both sides came up) */
    }
    printf(bad ? "remake_paperside: FAILED %d\n" : "remake_paperside: ok\n", bad);
    return bad != 0;
}
