#ifndef PORT_PAPER_SHEETS_MATH_H
#define PORT_PAPER_SHEETS_MATH_H

/* paper_sheets_pc.c's plain part: how the plane's and the boat's pictures are folded, and the paper without Mario.
 * No game or GX in here (tests/port/paper_sheets_test.c).
 *
 * Every picture is a flat sheet, 176 texels a side, folded: the "page". Its front has the character facing right, at
 * page coordinates u (across), v (down); its back is the same drawing seen through the paper, facing left. A picture is
 * cut along its folds into pieces, and in each piece a texel x, y shows the page at
 *     u = a x + b y + tu,  v = c x + d y + tv,
 * a turn (a d - b c = 1: the character as he faces right) or a turn and a mirror (-1: facing left). The numbers were
 * measured by matching the pictures to the flat sheet, piece by piece. */

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define SHEET_PAGE 176
#define SHEET_PIECES 4
#define SHEET_POINTS 4
#define SHEET_TEXTURES 9
#define SHEET_R 0.70710678f

typedef struct SheetPiece {
    int points; /* 0: no more pieces */
    float at[SHEET_POINTS][2]; /* its outline, in texels, in order */
    float a, b, tu;
    float c, d, tv;
} SheetPiece;

typedef struct SheetTexture {
    int w, h; /* 0: a picture with nobody on it, or one the game never shows */
    SheetPiece piece[SHEET_PIECES];
} SheetTexture;

#define SHEET_FRONT(w, h) \
    { 4, {{0, 0}, {w, 0}, {w, h}, {0, h}}, 1, 0, 0, 0, 1, 0 }
#define SHEET_BACK(w, h) \
    { 4, {{0, 0}, {w, 0}, {w, h}, {0, h}}, -1, 0, 176, 0, 1, 0 }

/* p_hikohki: the sheet's front and back (2, 3), the top edge folded (5, 4), the plane (0, 1) */
static const SheetTexture kSheetPlane[SHEET_TEXTURES] = {
    {172, 136, {SHEET_FRONT(172, 136)}},
    {176, 136, {SHEET_BACK(176, 45),
                {3, {{0, 45}, {85, 45}, {85, 134}}, 0, -1, 220.5f, 1, 0, 51.5f},
                {4, {{85, 45}, {90, 45}, {90, 134}, {85, 134}}, -1, 0, 176, 0, 1, 0},
                {3, {{90, 45}, {176, 45}, {90, 134}}, 0, 1, -46, -1, 0, 226}}},
    {176, 176, {SHEET_FRONT(176, 176)}},
    {176, 176, {SHEET_BACK(176, 176)}},
    {176, 136, {SHEET_BACK(176, 88),
                {4, {{0, 88}, {176, 88}, {176, 136}, {0, 136}}, -1, 0, 176, 0, -1, 268.7f}}},
    {176, 136, {SHEET_FRONT(176, 136)}},
};

/* p_hune: the sheet's back (3), its corners folded in (8), the boat's two sides (6, 7). 0 is the plain side of the
 * paper; 1, 2, 4 and 5 are in the file but on nothing the game draws. */
static const SheetTexture kSheetBoat[SHEET_TEXTURES] = {
    {0},
    {0},
    {0},
    {176, 176, {SHEET_BACK(176, 176)}},
    {0},
    {0},
    {176, 176, {{4, {{28, 34}, {91, 97}, {91, 159}, {28, 96}}, -SHEET_R, -SHEET_R, 221.5f, -SHEET_R, SHEET_R, -3.6f},
                {4, {{91, 97}, {153, 34}, {153, 96}, {91, 159}}, SHEET_R, SHEET_R, -131.6f, SHEET_R, -SHEET_R, 92}}},
    {176, 176, {{4, {{23, 34}, {85.5f, 97}, {85.5f, 159}, {23, 96}}, SHEET_R, SHEET_R, -41.2f, SHEET_R, -SHEET_R, 184},
                {4, {{85.5f, 97}, {148, 34}, {148, 96}, {116.5f, 128}}, -SHEET_R, -SHEET_R, 305.8f, -SHEET_R, SHEET_R, 72.6f},
                {3, {{85.5f, 97}, {116.5f, 128}, {85.5f, 159}}, -1, 0, 226.3f, 0, -1, 267.7f}}},
    {88, 88, {{3, {{0, 0}, {88, 0}, {44, 44}}, 1, 0, 45, 0, -1, 44},
              {3, {{0, 0}, {44, 44}, {0, 88}}, -1, 0, 44, 0, 1, 44},
              {3, {{88, 0}, {88, 88}, {44, 44}}, -1, 0, 220, 0, 1, 42},
              {3, {{0, 88}, {44, 44}, {88, 88}}, 1, 0, 44, 0, -1, 221}}},
};

static inline void sheetPage(const SheetPiece* p, float x, float y, float* u, float* v) {
    *u = p->a * x + p->b * y + p->tu;
    *v = p->c * x + p->d * y + p->tv;
}

/* the piece shows the page's back: the character facing left */
static inline int sheetMirrored(const SheetPiece* p) {
    return p->a * p->d - p->b * p->c < 0.0f;
}

/* the piece of t the texel's middle is in, or -1 */
static inline int sheetPieceAt(const SheetTexture* t, float x, float y) {
    int i, k;
    for (i = 0; i < SHEET_PIECES && t->piece[i].points > 0; i++) {
        const SheetPiece* p = &t->piece[i];
        int in = 0;
        int j = p->points - 1;
        for (k = 0; k < p->points; j = k++) {
            const float yk = p->at[k][1], yj = p->at[j][1];
            if ((yk > y) != (yj > y) && x < (p->at[j][0] - p->at[k][0]) * (y - yk) / (yj - yk) + p->at[k][0]) {
                in = !in;
            }
        }
        if (in) {
            return i;
        }
    }
    return -1;
}

/* Where Mario is on the page: page is the flat sheet's front, or (back) its back, RGBA rows; on gets 1 for each texel
 * of the front he covers, a little round him with it, and box his own edges (left, top, right, bottom). The paper is
 * what can be reached from the sheet's edge over its own colour (his white gloves are inside his line). 0: nobody
 * found on it. */
static inline int sheetFigure(const unsigned char* page, int back, unsigned char* on, int box[4]) {
    enum { N = SHEET_PAGE, ROUND = 4 };
    int* queue = (int*)malloc(sizeof(int) * N * N);
    unsigned char* free_ = (unsigned char*)calloc(N * N, 1);
    const unsigned char* paper = page + (2 * N + 2) * 4;
    int n = 0, i, x, y, found = 0;
    if (queue == NULL || free_ == NULL) {
        free(queue);
        free(free_);
        return 0;
    }
#define SHEET_VISIT(px, py)                                                                                      \
    do {                                                                                                         \
        const int at_ = (py) * N + (px);                                                                         \
        const unsigned char* q_ = page + at_ * 4;                                                                \
        if (!free_[at_] && abs(q_[0] - paper[0]) + abs(q_[1] - paper[1]) + abs(q_[2] - paper[2]) < 36) {         \
            free_[at_] = 1;                                                                                      \
            queue[n++] = at_;                                                                                    \
        }                                                                                                        \
    } while (0)
    for (i = 0; i < N; i++) {
        SHEET_VISIT(i, 0);
        SHEET_VISIT(i, N - 1);
        SHEET_VISIT(0, i);
        SHEET_VISIT(N - 1, i);
    }
    for (i = 0; i < n; i++) {
        x = queue[i] % N, y = queue[i] / N;
        if (x > 0) {
            SHEET_VISIT(x - 1, y);
        }
        if (x < N - 1) {
            SHEET_VISIT(x + 1, y);
        }
        if (y > 0) {
            SHEET_VISIT(x, y - 1);
        }
        if (y < N - 1) {
            SHEET_VISIT(x, y + 1);
        }
    }
#undef SHEET_VISIT
    memset(on, 0, N * N);
    box[0] = box[1] = N;
    box[2] = box[3] = 0;
    for (y = 1; y < N - 1; y++) {
        for (x = 1; x < N - 1; x++) {
            const int fx = back ? N - 1 - x : x;
            int dx, dy;
            if (free_[y * N + x]) {
                continue;
            }
            found++;
            /* (his edges by texels with the next one over his too: never a speck of the paper's) */
            if (!free_[y * N + x - 1] && !free_[y * N + x + 1] && !free_[(y - 1) * N + x] && !free_[(y + 1) * N + x]) {
                box[0] = fx < box[0] ? fx : box[0];
                box[1] = y < box[1] ? y : box[1];
                box[2] = fx + 1 > box[2] ? fx + 1 : box[2];
                box[3] = y + 1 > box[3] ? y + 1 : box[3];
            }
            /* (deep inside him the texel alone: what is round it is round his edge too) */
            on[y * N + fx] = 1;
            if (x > 1 && x < N - 2 && y > 1 && y < N - 2 && !free_[y * N + x - 1] && !free_[y * N + x + 1] &&
                !free_[(y - 1) * N + x] && !free_[(y + 1) * N + x]) {
                continue;
            }
            for (dy = -ROUND; dy <= ROUND; dy++) {
                for (dx = -ROUND; dx <= ROUND; dx++) {
                    if (fx + dx >= 0 && fx + dx < N && y + dy >= 0 && y + dy < N) {
                        on[(y + dy) * N + fx + dx] = 1;
                    }
                }
            }
        }
    }
    free(queue);
    free(free_);
    return found > 64 && box[2] > box[0] && box[3] > box[1];
}

/* Picture px (t's size, RGBA rows) with Mario taken off: where the folded page has him (on, sheetFigure's), the
 * paper's own colour is grown in from round him, inside the piece, so its shading runs on and its folds stay.
 *
 * A picture is much work (tens of thousands of texels), so it is a job in steps, none of them longer than
 * SHEET_STEP: a thread runs them on end, and where there is none each frame takes one. */
#define SHEET_STEP 24000     /* a step's most, in units of about one texel evened out once (10 ns on a PC) */
#define SHEET_LOOK 12        /* a texel looked at, for each place its piece is asked for */
#define SHEET_PASSES 200     /* evened out at most so often, */
#define SHEET_STILL 0.01f    /* or until no texel moves by more than this (of 255) */

typedef struct SheetJob {
    const SheetTexture* t;
    unsigned char* px;
    const unsigned char* on;
    signed char* piece;
    unsigned char* state; /* 0 to fill, 1 the paper's own, 2 filled, 3 outside */
    float* c;
    int* cell;  /* the texels to fill, in order */
    int* next;  /* the four beside each, in its piece and on the paper (-1: no more) */
    int cells, left, stage, at, grown, pass;
    float moved;
    float mean[3];
    int means;
    int work; /* the last step's, in SHEET_STEP's units */
} SheetJob;

static inline void sheetJobEnd(SheetJob* j) {
    free(j->piece);
    free(j->state);
    free(j->c);
    free(j->cell);
    free(j->next);
    memset(j, 0, sizeof(*j));
}

/* 0: no memory */
static inline int sheetJobBegin(SheetJob* j, const SheetTexture* t, unsigned char* px, const unsigned char* on) {
    const size_t n = (size_t)t->w * t->h;
    memset(j, 0, sizeof(*j));
    j->t = t;
    j->px = px;
    j->on = on;
    j->piece = (signed char*)malloc(n);
    j->state = (unsigned char*)malloc(n);
    j->c = (float*)malloc(sizeof(float) * 3 * n);
    j->cell = (int*)malloc(sizeof(int) * n);
    j->next = (int*)malloc(sizeof(int) * 4 * n);
    if (j->piece == NULL || j->state == NULL || j->c == NULL || j->cell == NULL || j->next == NULL) {
        sheetJobEnd(j);
        return 0;
    }
    return 1;
}

/* texel x, y looked at: the paper's own, his, or outside */
static inline void sheetJobLook(SheetJob* j, int x, int y, int places) {
    const SheetTexture* t = j->t;
    const int i = y * t->w + x;
    const unsigned char* p = j->px + (size_t)i * 4;
    const int hi = p[0] > p[1] ? (p[0] > p[2] ? p[0] : p[2]) : (p[1] > p[2] ? p[1] : p[2]);
    const int lo = p[0] < p[1] ? (p[0] < p[2] ? p[0] : p[2]) : (p[1] < p[2] ? p[1] : p[2]);
    int k;
    j->piece[i] = (signed char)sheetPieceAt(t, x + 0.5f, y + 0.5f);
    for (k = 0; k < 3; k++) {
        j->c[i * 3 + k] = p[k];
    }
    if (p[3] < 128) {
        j->state[i] = 3;
        return;
    }
    j->state[i] = 1;
    for (k = 0; k < places; k++) {
        /* (beside a fold, the piece over it too: its picture runs a texel past the line) */
        const int near_ = places == 1 ? j->piece[i]
                                      : sheetPieceAt(t, x + 0.5f + 1.5f * (k % 3 - 1), y + 0.5f + 1.5f * (k / 3 - 1));
        float u, v;
        int pu, pv;
        if (near_ < 0) {
            continue;
        }
        sheetPage(&t->piece[near_], x + 0.5f, y + 0.5f, &u, &v);
        pu = (int)floorf(u), pv = (int)floorf(v);
        if (pu >= 0 && pv >= 0 && pu < SHEET_PAGE && pv < SHEET_PAGE && j->on[pv * SHEET_PAGE + pu]) {
            j->state[i] = 0;
            break;
        }
    }
    /* (and any texel no paper is: his line's last ones beside a fold) */
    if (hi - lo > 26 || hi < 140) {
        j->state[i] = 0;
    }
    if (j->state[i] == 1) {
        for (k = 0; k < 3; k++) {
            j->mean[k] += p[k];
        }
        j->means++;
    } else {
        j->cell[j->cells++] = i;
    }
}

/* cell e's colour as those beside it have theirs now, from the paper and the filled ones; 0: none beside it is */
static inline int sheetJobMix(const SheetJob* j, int e, float s[3]) {
    const int* q = &j->next[e * 4];
    int m = 0, k;
    s[0] = s[1] = s[2] = 0.0f;
    for (k = 0; k < 4 && q[k] >= 0; k++) {
        const float* c = &j->c[q[k] * 3];
        if (j->state[q[k]] == 1 || j->state[q[k]] == 2) {
            s[0] += c[0], s[1] += c[1], s[2] += c[2];
            m++;
        }
    }
    if (m > 0) {
        s[0] /= (float)m, s[1] /= (float)m, s[2] /= (float)m;
    }
    return m;
}

/* one step: 1 there is more to do, 0 done (px is the paper), -1 no paper to be made of it */
static inline int sheetJobStep(SheetJob* j) {
    static const int kStep[4][2] = {{-1, 0}, {1, 0}, {0, -1}, {0, 1}};
    const int w = j->t->w, h = j->t->h, n = w * h;
    int e, k, i;
    j->work = 0;
    while (j->work < SHEET_STEP) {
        switch (j->stage) {
            case 0: { /* each texel looked at (one piece: it is the one over every texel) */
                const int places = j->t->piece[1].points > 0 ? 9 : 1;
                for (; j->at < n && j->work < SHEET_STEP; j->at++, j->work += SHEET_LOOK * (places + 1) / 2) {
                    sheetJobLook(j, j->at % w, j->at / w, places);
                }
                if (j->at < n) {
                    return 1;
                }
                if (j->means < 16) {
                    return -1;
                }
                for (k = 0; k < 3; k++) {
                    j->mean[k] /= (float)j->means;
                }
                j->left = j->cells;
                break;
            }
            case 1: /* and those beside each */
                for (; j->at < j->cells && j->work < SHEET_STEP; j->at++, j->work += 3) {
                    int m = 0;
                    i = j->cell[j->at];
                    for (k = 0; k < 4; k++) {
                        const int nx = i % w + kStep[k][0], ny = i / w + kStep[k][1], q = ny * w + nx;
                        if (nx >= 0 && ny >= 0 && nx < w && ny < h && j->piece[q] == j->piece[i] && j->state[q] != 3) {
                            j->next[j->at * 4 + m++] = q;
                        }
                    }
                    for (; m < 4; m++) {
                        j->next[j->at * 4 + m] = -1;
                    }
                }
                if (j->at < j->cells) {
                    return 1;
                }
                break;
            case 2: /* grown in from the edges, a ring at a time */
                for (; j->at < j->cells && j->work < SHEET_STEP; j->at++, j->work++) {
                    float s[3];
                    i = j->cell[j->at];
                    if (j->state[i] == 0 && sheetJobMix(j, j->at, s)) {
                        memcpy(&j->c[i * 3], s, sizeof(s));
                        j->state[i] = 4; /* (counted from the next ring on) */
                        j->grown++;
                    }
                }
                if (j->at < j->cells) {
                    return 1;
                }
                for (e = 0; e < j->cells; e++) {
                    i = j->cell[e];
                    j->state[i] = j->state[i] == 4 ? 2 : j->state[i];
                }
                j->left -= j->grown;
                if (j->grown > 0 && j->left > 0) {
                    j->grown = 0;
                    j->at = 0;
                    continue; /* the next ring */
                }
                /* (a piece with no paper of its own left: the sheet's own colour) */
                for (e = 0; e < j->cells; e++) {
                    i = j->cell[e];
                    if (j->state[i] == 0) {
                        memcpy(&j->c[i * 3], j->mean, sizeof(j->mean));
                    }
                }
                break;
            case 3: /* and evened out, the paper round him held, until nothing moves any more */
                for (; j->at < j->cells && j->work < SHEET_STEP; j->at++, j->work++) {
                    float s[3];
                    i = j->cell[j->at];
                    if (j->state[i] == 2 && sheetJobMix(j, j->at, s)) {
                        for (k = 0; k < 3; k++) {
                            const float by = fabsf(s[k] - j->c[i * 3 + k]);
                            j->moved = by > j->moved ? by : j->moved;
                            j->c[i * 3 + k] = s[k];
                        }
                    }
                }
                if (j->at < j->cells) {
                    return 1;
                }
                if (j->moved > SHEET_STILL && ++j->pass < SHEET_PASSES) {
                    j->moved = 0.0f;
                    j->at = 0;
                    continue; /* once more */
                }
                break;
            default:
                for (i = 0; i < n; i++) {
                    for (k = 0; k < 3; k++) {
                        /* (outside the cut paper the picture is black and clear: the paper's colour there, so its edge,
                         * drawn between the two, isn't a dark line) */
                        const float v = j->state[i] == 3 ? j->mean[k] : j->c[i * 3 + k];
                        j->px[i * 4 + k] = (unsigned char)(v < 0.0f ? 0.0f : v > 255.0f ? 255.0f : v + 0.5f);
                    }
                }
                j->work += n / 4;
                return 0;
        }
        j->stage++;
        j->at = 0;
    }
    return 1;
}

/* the whole of it at once: 1 px is the paper, 0 not */
static inline int sheetBlank(const SheetTexture* t, unsigned char* px, const unsigned char* on) {
    SheetJob j;
    int r;
    if (!sheetJobBegin(&j, t, px, on)) {
        return 0;
    }
    while ((r = sheetJobStep(&j)) > 0) {
    }
    sheetJobEnd(&j);
    return r == 0;
}

/* How the character's picture lies on the page: he keeps his own shape and stands where Mario did, as tall, unless
 * that would make him wider than the sheet. box: Mario's on the page; w, h: the pick's picture. Page u = x k + u0,
 * v = y k + v0 for the picture's x, y (from its top left). */
typedef struct SheetFit {
    float k, u0, v0;
} SheetFit;

static inline SheetFit sheetFit(const int box[4], float w, float h) {
    const float wide = SHEET_PAGE - 14.0f;
    SheetFit f;
    f.k = (float)(box[3] - box[1]) / (h > 1.0f ? h : 1.0f);
    if (w * f.k > wide) {
        f.k = wide / w;
    }
    f.u0 = 0.5f * (box[0] + box[2]) - 0.5f * w * f.k;
    /* (never over the sheet's edge) */
    if (f.u0 < 7.0f) {
        f.u0 = 7.0f;
    }
    if (f.u0 + w * f.k > SHEET_PAGE - 7.0f) {
        f.u0 = SHEET_PAGE - 7.0f - w * f.k;
    }
    /* (a wide one, shorter than Mario then, in the sheet's middle) */
    f.v0 = 0.5f * (box[1] + box[3]) - 0.5f * h * f.k;
    return f;
}

#endif
