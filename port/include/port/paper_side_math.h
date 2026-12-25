#ifndef PORT_PAPER_SIDE_MATH_H
#define PORT_PAPER_SIDE_MATH_H
/* Which way round a paper form shows the picture on it (port/paper_side.h), without the game:
 * tests/port/remake_paperside_test.c. Its triangles as the eye sees them, laid over a small grid, the nearest one of
 * each cell counted: a folded or rolled sheet has both ways round, one layer over the other */
#include <math.h>
#include <string.h>

#define PAPER_SIDE_TRIS 512
#define PAPER_SIDE_GRID 40

typedef struct PaperSide {
    int n;
    struct {
        float x[3], y[3], d[3], s[3], t[3];
    } tri[PAPER_SIDE_TRIS];
} PaperSide;

/* one triangle of the sheet: its corners before the eye (x right, y up, -z away), the picture's coordinates there
 * (0..1, s right, t down in it); cull 0 both its faces drawn, 1 the front (clockwise) alone, 2 the back alone */
static inline void paperSideTri(PaperSide* p, const float eye[3][3], const float st[3][2], int cull) {
    float x[3], y[3], a;
    int k;
    if (p->n >= PAPER_SIDE_TRIS) {
        return;
    }
    for (k = 0; k < 3; k++) {
        const float d = -eye[k][2];
        if (d < 1.0f) {
            return;
        }
        x[k] = eye[k][0] / d;
        y[k] = eye[k][1] / d;
    }
    a = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
    if (a == 0.0f || (cull == 1 && a > 0.0f) || (cull == 2 && a < 0.0f)) {
        return;
    }
    for (k = 0; k < 3; k++) {
        p->tri[p->n].x[k] = x[k];
        p->tri[p->n].y[k] = y[k];
        p->tri[p->n].d[k] = -eye[k][2];
        p->tri[p->n].s[k] = st[k][0];
        p->tri[p->n].t[k] = st[k][1];
    }
    p->n++;
}

/* the picture's upper middle: where a standing character's cap is */
static inline int paperSideCap(float s, float t) { return s > 0.33f && s < 0.67f && t >= 0.0f && t < 0.36f; }

/* 0 as taken, 1 mirrored: what shows of the cap's part of the picture, else of all of it; last where it can't be told
 * (edge-on, as much of both) */
static inline int paperSideOf(const PaperSide* p, int last) {
    static float near[PAPER_SIDE_GRID][PAPER_SIDE_GRID]; /* (one thread draws) */
    static signed char cell[PAPER_SIDE_GRID][PAPER_SIDE_GRID];
    float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f, size;
    int n[2][2] = {{0}}, i, j, k, q, cap, sum;
    for (k = 0; k < p->n; k++) {
        for (i = 0; i < 3; i++) {
            x0 = fminf(x0, p->tri[k].x[i]);
            x1 = fmaxf(x1, p->tri[k].x[i]);
            y0 = fminf(y0, p->tri[k].y[i]);
            y1 = fmaxf(y1, p->tri[k].y[i]);
        }
    }
    size = fmaxf(x1 - x0, y1 - y0) / PAPER_SIDE_GRID;
    if (p->n == 0 || !(size > 0.0f)) {
        return last;
    }
    for (j = 0; j < PAPER_SIDE_GRID; j++) {
        for (i = 0; i < PAPER_SIDE_GRID; i++) {
            near[j][i] = 1e9f;
            cell[j][i] = -1;
        }
    }
    for (k = 0; k < p->n; k++) {
        const float *x = p->tri[k].x, *y = p->tri[k].y, *d = p->tri[k].d, *s = p->tri[k].s, *t = p->tri[k].t;
        const float a = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0]);
        const float uv = (s[1] - s[0]) * (t[2] - t[0]) - (s[2] - s[0]) * (t[1] - t[0]);
        const int mir = (a > 0.0f) == (uv > 0.0f); /* (t runs down, y up: as taken, the two turn opposite ways) */
        const int i0 = (int)((fminf(x[0], fminf(x[1], x[2])) - x0) / size), i1 = (int)((fmaxf(x[0], fmaxf(x[1], x[2])) - x0) / size);
        const int j0 = (int)((fminf(y[0], fminf(y[1], y[2])) - y0) / size), j1 = (int)((fmaxf(y[0], fmaxf(y[1], y[2])) - y0) / size);
        for (j = j0; j <= j1 && j < PAPER_SIDE_GRID; j++) {
            for (i = i0; i <= i1 && i < PAPER_SIDE_GRID; i++) {
                const float px = x0 + ((float)i + 0.5f) * size, py = y0 + ((float)j + 0.5f) * size;
                const float b1 = ((px - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (py - y[0])) / a;
                const float b2 = ((x[1] - x[0]) * (py - y[0]) - (px - x[0]) * (y[1] - y[0])) / a;
                const float z = d[0] + b1 * (d[1] - d[0]) + b2 * (d[2] - d[0]);
                const float u = s[0] + b1 * (s[1] - s[0]) + b2 * (s[2] - s[0]);
                const float v = t[0] + b1 * (t[1] - t[0]) + b2 * (t[2] - t[0]);
                if (b1 < 0.0f || b2 < 0.0f || b1 + b2 > 1.0f || z >= near[j][i]) {
                    continue;
                }
                near[j][i] = z; /* (a layer hides what is behind it, whatever is on it) */
                cell[j][i] = (signed char)(uv == 0.0f || u < 0.0f || u > 1.0f || v < 0.0f || v > 1.0f
                                               ? -1
                                               : mir + 2 * paperSideCap(u, v));
            }
        }
    }
    for (j = 0; j < PAPER_SIDE_GRID; j++) {
        for (i = 0; i < PAPER_SIDE_GRID; i++) {
            if (cell[j][i] >= 0) {
                n[cell[j][i] >> 1][cell[j][i] & 1]++;
            }
        }
    }
    cap = n[1][0] + n[1][1];
    q = cap >= 6;
    sum = q ? cap : cap + n[0][0] + n[0][1];
    k = q ? n[1][1] : n[0][1] + n[1][1];
    if (sum < 6 || (k * 100 > sum * 47 && k * 100 < sum * 53)) {
        return last;
    }
    return k * 2 > sum;
}
#endif
