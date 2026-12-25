/* The plane's and the boat's paper with the pick on it (port/include/port/paper_sheets_math.h), on a sheet drawn
 * here: the pieces of every picture lie side by side and show the page unstretched; Mario is found on the page, his
 * white gloves with him, and none of him is left on any folded picture, the paper's shading kept; the pick's picture
 * stays on the sheet; no step of the work is long, and the evening out ends when nothing moves. */
#include "port/paper_sheets_math.h"
#include <stdio.h>

#define N SHEET_PAGE

static int sBad;
#define CHECK(c, ...)                                                                                                 \
    do {                                                                                                              \
        if (!(c)) {                                                                                                   \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                                               \
            printf(__VA_ARGS__);                                                                                      \
            printf("\n");                                                                                             \
            sBad++;                                                                                                   \
        }                                                                                                             \
    } while (0)

static unsigned char sPage[N * N * 4], sOn[N * N], sPic[N * N * 4];

/* the page's front at u, v: a red body, a black line round it, a white glove as white as the paper inside the line */
static void front(float u, float v, unsigned char* p) {
    const float bx = u - 80.0f, by = v - 90.0f, gx = u - 125.0f, gy = v - 60.0f;
    const float body = sqrtf(bx * bx + by * by), glove = sqrtf(gx * gx + gy * gy);
    unsigned char c[3] = {232, 227, 231};
    if (body < 46.0f) {
        c[0] = 200, c[1] = 30, c[2] = 20;
    }
    if ((body >= 46.0f && body < 50.0f && glove >= 16.0f) || (glove >= 16.0f && glove < 20.0f)) {
        c[0] = c[1] = c[2] = 20;
    }
    memcpy(p, c, 3);
    p[3] = 255;
}

static void table(const char* name, const SheetTexture* t, int count) {
    int i, x, y, k;
    for (i = 0; i < count; i++) {
        int uncovered = 0, left = 0, dark = 0;
        if (t[i].w == 0) {
            continue;
        }
        for (k = 0; k < SHEET_PIECES && t[i].piece[k].points > 0; k++) {
            const SheetPiece* p = &t[i].piece[k];
            CHECK(fabsf(p->a * p->a + p->c * p->c - 1.0f) < 1e-3f && fabsf(p->b * p->b + p->d * p->d - 1.0f) < 1e-3f &&
                      fabsf(p->a * p->b + p->c * p->d) < 1e-3f,
                  "%s %d piece %d stretches the page", name, i, k);
            for (y = 0; y < p->points; y++) {
                float u, v;
                sheetPage(p, p->at[y][0], p->at[y][1], &u, &v);
                CHECK(u > -9.0f && v > -9.0f && u < N + 9.0f && v < N + 9.0f, "%s %d piece %d corner %d off the page: %g %g",
                      name, i, k, y, u, v);
            }
        }
        /* the picture as the disc has it: the page folded, the second piece in the shade; the boat's cut out */
        for (y = 0; y < t[i].h; y++) {
            for (x = 0; x < t[i].w; x++) {
                unsigned char* q = &sPic[(y * t[i].w + x) * 4];
                const int piece = sheetPieceAt(&t[i], x + 0.5f, y + 0.5f);
                memset(q, 0, 4);
                if (piece >= 0) {
                    float u, v;
                    sheetPage(&t[i].piece[piece], x + 0.5f, y + 0.5f, &u, &v);
                    front(u, v, q);
                    for (k = 0; k < 3 && piece == 1; k++) {
                        q[k] = (unsigned char)(q[k] * 9 / 10);
                    }
                } else {
                    uncovered++;
                }
            }
        }
        CHECK(uncovered < t[i].w * t[i].h * 8 / 10, "%s %d: %d texels in no piece", name, i, uncovered);
        {
            /* in steps, none longer than it says, and the same as at once */
            static unsigned char again[N * N * 4];
            SheetJob j;
            int r, steps = 0, passes = 0, longest = 0;
            memcpy(again, sPic, sizeof(again));
            CHECK(sheetJobBegin(&j, &t[i], again, sOn), "%s %d: no memory", name, i);
            while ((r = sheetJobStep(&j)) > 0) {
                longest = j.work > longest ? j.work : longest;
                steps++;
                passes = j.pass;
            }
            longest = j.work > longest ? j.work : longest;
            sheetJobEnd(&j);
            CHECK(r == 0, "%s %d: no paper made", name, i);
            CHECK(longest < SHEET_STEP * 3 / 2, "%s %d: a step of %d", name, i, longest);
            CHECK(steps > 3, "%s %d: all of it in %d steps", name, i, steps);
            CHECK(t[i].piece[1].points > 0 || passes < 20, "%s %d: %d passes on flat paper", name, i, passes);
            CHECK(sheetBlank(&t[i], sPic, sOn), "%s %d: no paper made at once", name, i);
            CHECK(memcmp(again, sPic, (size_t)t[i].w * t[i].h * 4) == 0, "%s %d: the steps' paper is another", name, i);
        }
        for (y = 0; y < t[i].h; y++) {
            for (x = 0; x < t[i].w; x++) {
                const unsigned char* q = &sPic[(y * t[i].w + x) * 4];
                if (q[3] == 0) {
                    continue;
                }
                left += abs(q[0] - q[1]) > 14 || q[0] < 180;
                dark += sheetPieceAt(&t[i], x + 0.5f, y + 0.5f) == 1 && q[0] < 220;
            }
        }
        CHECK(left == 0, "%s %d: %d texels of him left", name, i, left);
        CHECK(t[i].piece[1].points == 0 || dark > 0, "%s %d: the paper's shade is gone", name, i);
    }
}

static void fit(float w, float h) {
    static const int kBox[4] = {27, 6, 150, 170};
    const SheetFit f = sheetFit(kBox, w, h);
    CHECK(f.u0 >= 6.9f && f.u0 + w * f.k <= N - 6.9f && f.v0 >= 5.9f && f.v0 + h * f.k <= 170.1f,
          "%g x %g off the sheet: %g %g by %g", w, h, f.u0, f.v0, f.k);
}

int main(void) {
    int box[4], x, y;
    for (y = 0; y < N; y++) {
        for (x = 0; x < N; x++) {
            front(x + 0.5f, y + 0.5f, &sPage[(y * N + x) * 4]);
        }
    }
    CHECK(sheetFigure(sPage, 0, sOn, box), "nobody found");
    CHECK(abs(box[0] - 30) <= 2 && abs(box[1] - 40) <= 2 && abs(box[2] - 145) <= 2 && abs(box[3] - 140) <= 2,
          "his edges: %d %d %d %d", box[0], box[1], box[2], box[3]);
    CHECK(sOn[60 * N + 125], "his glove left on the paper");
    CHECK(!sOn[8 * N + 8], "the paper taken for him");
    {
        /* the same from the page's back */
        static unsigned char back[N * N * 4], on[N * N];
        int b[4];
        for (y = 0; y < N; y++) {
            for (x = 0; x < N; x++) {
                memcpy(&back[(y * N + x) * 4], &sPage[(y * N + N - 1 - x) * 4], 4);
            }
        }
        CHECK(sheetFigure(back, 1, on, b) && memcmp(on, sOn, sizeof(on)) == 0 && memcmp(b, box, sizeof(b)) == 0,
              "the back's isn't the front's");
        for (x = 0; x < N * N; x++) {
            memcpy(&back[x * 4], &sPage[0], 4);
        }
        CHECK(!sheetFigure(back, 0, on, b), "somebody found on plain paper");
    }
    table("plane", kSheetPlane, SHEET_TEXTURES);
    table("boat", kSheetBoat, SHEET_TEXTURES);
    fit(100, 206); /* tall */
    fit(320, 206); /* wide */
    fit(150, 150);
    printf("paper_sheets_test: %s\n", sBad ? "FAILED" : "ok");
    return sBad != 0;
}
