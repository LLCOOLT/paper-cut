/* Shut eyes for the sleepers whose art has none (port/include/port/sleep_anims.h): Jerry's and Hayzee's faces are
 * painted open on their bodies, Bombette's TTYD-look eyes are open ovals on cards of their own, and Kersti's only
 * shut eyes are her glad face's arcs. While one of them sleeps, the draw of the texture its eyes are on takes a
 * copy of that texture made once from its own texels (our numbers only, kept in memory): each eye painted over
 * from the colours around it, and a lid's line, the lower half of an ellipse, drawn where it was (the colour of the
 * eye itself where the eye is dark, else the texture's darkest, its outline's); Kersti's arcs turned over. */
#include "port/sleep_anims.h"

#include <dolphin/gx.h>
#include <math.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "port/paper_box.h"
#include "port/pm64.h"
#include "port/unit_grey.h"

/* --- who sleeps with which face, this frame */

#define ARMS 8
static struct {
    const void* pose;
    int face;
    unsigned at;
} sArm[ARMS];
static unsigned sTick = 1;
static unsigned sPm64At[PM64_PARTNER_COUNT];

void portSleepFacesTick(void) {
    sTick++;
}

void portSleepFaceArm(const void* pose, int face) {
    int i, slot = -1;
    if (pose == NULL) {
        return;
    }
    for (i = 0; i < ARMS; i++) {
        if (sArm[i].pose == pose) {
            break;
        }
        if (slot < 0 && sArm[i].at + 1 < sTick) {
            slot = i;
        }
    }
    if (i == ARMS) {
        if (slot < 0) {
            return;
        }
        i = slot;
    }
    sArm[i].pose = pose;
    sArm[i].face = face;
    sArm[i].at = sTick;
}

void portSleepArmPm64(int p) {
    if (p > 0 && p < PM64_PARTNER_COUNT) {
        sPm64At[p] = sTick;
    }
}

int portSleepPm64Face(int p) {
    if (p == PM64_PARTNER_BOMBETTE && sPm64At[p] + 1 >= sTick) {
        return PORT_SLEEP_FACE_BOMBETTE;
    }
    return -1;
}

/* --- the faces */

typedef struct {
    int w, h;          /* the texture they are on */
    int white;         /* the eyes: 1 light (luma over 200, greyish), 0 dark (luma under 90) */
    int areaMin, areaMax; /* an eye's texels */
    int alone;         /* 1: the texture is the eye alone (cleared, then its lid) */
    float width, thick; /* the lid: its width over the eye's, its line's thickness in texels (0: a third of it) */
    int lidDarkest;    /* 1: the lid in the texture's darkest colour, else the eye's own */
} Face;

static const Face kFaces[] = {
    {0},
    {88, 96, 1, 12, 400, 0, 1.1f, 2.2f, 1},   /* Jerry */
    {104, 120, 0, 6, 200, 0, 1.7f, 1.6f, 0},  /* Hayzee */
    {24, 32, 0, 6, 2000, 1, 1.25f, 0.0f, 0},  /* Bombette */
    {256, 256, 0, 0, 0, 0, 0.0f, 0.0f, 0},    /* Kersti (her arcs turned over) */
};

static int luma(const uint8_t* c) {
    return (c[0] * 77 + c[1] * 150 + c[2] * 29) >> 8;
}

static int isEye(const Face* f, const uint8_t* c) {
    if (c[3] <= 128) {
        return 0;
    }
    if (f->white) {
        const int hi = c[0] > c[1] ? (c[0] > c[2] ? c[0] : c[2]) : (c[1] > c[2] ? c[1] : c[2]);
        const int lo = c[0] < c[1] ? (c[0] < c[2] ? c[0] : c[2]) : (c[1] < c[2] ? c[1] : c[2]);
        return luma(c) > 200 && hi - lo < 60;
    }
    return luma(c) < 90;
}

/* the 4-connected blob of texels like (x, y) not yet labelled: its label in lab[], its count and bounds */
static int flood(const Face* f, const uint8_t* px, int w, int h, int* lab, int x, int y, int id, int* stack,
                 int box[4], int (*like)(const Face*, const uint8_t*)) {
    int n = 0, top = 0;
    box[0] = box[2] = x;
    box[1] = box[3] = y;
    lab[y * w + x] = id;
    stack[top++] = y * w + x;
    while (top > 0) {
        const int i = stack[--top], cx = i % w, cy = i / w;
        static const int d[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
        int k;
        n++;
        box[0] = cx < box[0] ? cx : box[0];
        box[1] = cy < box[1] ? cy : box[1];
        box[2] = cx > box[2] ? cx : box[2];
        box[3] = cy > box[3] ? cy : box[3];
        for (k = 0; k < 4; k++) {
            const int u = cx + d[k][0], v = cy + d[k][1];
            if (u >= 0 && u < w && v >= 0 && v < h && lab[v * w + u] == 0 && like(f, px + ((size_t)v * w + u) * 4)) {
                lab[v * w + u] = id;
                stack[top++] = v * w + u;
            }
        }
    }
    return n;
}

/* the lower half of an ellipse's ring (centre cx cy, half-axes a b, thickness t): a shut eye's lid */
static void lid(uint8_t* px, int w, int h, float cx, float cy, float a, float b, float t, const uint8_t col[4]) {
    const float in = 1.0f - t / b;
    int x, y;
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            const float dx = ((float)x + 0.5f - cx) / a, dy = ((float)y + 0.5f - cy) / b;
            const float r = sqrtf(dx * dx + dy * dy);
            if ((float)y + 0.5f >= cy && r >= in && r <= 1.0f) {
                memcpy(px + ((size_t)y * w + x) * 4, col, 4);
            }
        }
    }
}

/* each eye painted over and its lid drawn: how many */
static int shutEyes(const Face* f, uint8_t* px, int w, int h) {
    int* lab = (int*)calloc((size_t)w * h, sizeof(int));
    int* stack = (int*)malloc((size_t)w * h * sizeof(int));
    uint8_t* paint = (uint8_t*)calloc((size_t)w * h, 1);
    uint8_t darkest[4] = {0, 0, 0, 255};
    int i, x, y, id = 0, done = 0, best = 256;
    struct {
        int box[4];
        uint8_t own[4];
    } eye[8];
    int eyes = 0;
    if (lab == NULL || stack == NULL || paint == NULL) {
        free(lab), free(stack), free(paint);
        return 0;
    }
    for (i = 0; i < w * h; i++) {
        if (px[i * 4 + 3] > 200 && luma(px + i * 4) < best) {
            best = luma(px + i * 4);
            memcpy(darkest, px + i * 4, 4);
        }
    }
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            int box[4], n;
            if (lab[y * w + x] != 0 || !isEye(f, px + ((size_t)y * w + x) * 4)) {
                continue;
            }
            n = flood(f, px, w, h, lab, x, y, ++id, stack, box, isEye);
            if (n < f->areaMin || n > f->areaMax || eyes == 8) {
                continue;
            }
            /* (its own colour: a texel at its middle row, the middle of its run there) */
            memcpy(eye[eyes].box, box, sizeof(box));
            {
                int sx = box[0], c = 0, cy = (box[1] + box[3]) / 2, k;
                for (k = box[0]; k <= box[2]; k++) {
                    if (lab[cy * w + k] == id) {
                        sx = c == 0 ? k : sx;
                        c++;
                    }
                }
                memcpy(eye[eyes].own, px + ((size_t)cy * w + sx + c / 2) * 4, 4);
            }
            /* to paint over: the eye and two texels round it (its soft edge) */
            for (i = 0; i < w * h; i++) {
                if (lab[i] == id) {
                    const int ex = i % w, ey = i / w;
                    int dx, dy;
                    for (dy = -2; dy <= 2; dy++) {
                        for (dx = -2; dx <= 2; dx++) {
                            if (ex + dx >= 0 && ex + dx < w && ey + dy >= 0 && ey + dy < h) {
                                paint[(ey + dy) * w + ex + dx] = 1;
                            }
                        }
                    }
                }
            }
            eyes++;
        }
    }
    if (eyes > 0) {
        if (f->alone) {
            memset(px, 0, (size_t)w * h * 4);
        } else {
            /* painted over from outside in: each texel the mean of its painted or untouched neighbours */
            int left = 1;
            while (left) {
                int any = 0;
                left = 0;
                for (i = 0; i < w * h; i++) {
                    if (paint[i] == 1) {
                        const int ex = i % w, ey = i / w;
                        int acc[4] = {0, 0, 0, 0}, n = 0, dx, dy, k;
                        for (dy = -1; dy <= 1; dy++) {
                            for (dx = -1; dx <= 1; dx++) {
                                const int u = ex + dx, v = ey + dy;
                                if ((dx || dy) && u >= 0 && u < w && v >= 0 && v < h && paint[v * w + u] != 1) {
                                    for (k = 0; k < 4; k++) {
                                        acc[k] += px[((size_t)v * w + u) * 4 + k];
                                    }
                                    n++;
                                }
                            }
                        }
                        if (n >= 2) {
                            for (k = 0; k < 4; k++) {
                                px[(size_t)i * 4 + k] = (uint8_t)(acc[k] / n);
                            }
                            paint[i] = 2; /* (this pass's: its neighbours read it next pass) */
                            any = 1;
                        } else {
                            left = 1;
                        }
                    }
                }
                for (i = 0; i < w * h; i++) {
                    paint[i] = paint[i] == 2 ? 3 : paint[i];
                }
                if (!any) {
                    break;
                }
            }
        }
        for (i = 0; i < eyes; i++) {
            const int* b = eye[i].box;
            const float bw = (float)(b[2] - b[0] + 1), bh = (float)(b[3] - b[1] + 1);
            const float a = bw * 0.5f * f->width > 2.0f ? bw * 0.5f * f->width : 2.0f, e = a * 0.7f;
            const float cx = (float)(b[0] + b[2] + 1) * 0.5f, cy = (float)(b[1] + b[3] + 1) * 0.5f + bh * 0.05f;
            const float t = f->thick > 0.0f ? f->thick : (a * 0.35f > 1.2f ? a * 0.35f : 1.2f);
            lid(px, w, h, cx, cy - e * 0.4f, a, e, t, f->lidDarkest ? darkest : eye[i].own);
            done++;
        }
    }
    free(lab), free(stack), free(paint);
    return done;
}

static int dark(const Face* f, const uint8_t* c) {
    (void)f;
    return c[3] > 128 && luma(c) < 140;
}

/* Kersti: each arc of her sheet (her glad face's shut eyes, ∩) turned over in its own bounds (∪, a sleeper's) */
static int turnArcs(uint8_t* px, int w, int h) {
    int* lab = (int*)calloc((size_t)w * h, sizeof(int));
    int* stack = (int*)malloc((size_t)w * h * sizeof(int));
    int x, y, id = 0, done = 0;
    if (lab == NULL || stack == NULL) {
        free(lab), free(stack);
        return 0;
    }
    for (y = 0; y < h; y++) {
        for (x = 0; x < w; x++) {
            int box[4], n, bw, bh, mid, k, j, topc = 0, botc = 0, bl = 0, br = 0, tl = 0, tr = 0;
            if (lab[y * w + x] != 0 || !dark(NULL, px + ((size_t)y * w + x) * 4)) {
                continue;
            }
            n = flood(NULL, px, w, h, lab, x, y, ++id, stack, box, dark);
            bw = box[2] - box[0] + 1;
            bh = box[3] - box[1] + 1;
            if (n < 8 || bw < 6 || bh < 4 || bw > 60 || bh > 60) {
                continue;
            }
            mid = (box[0] + box[2]) / 2;
            for (j = box[1]; j <= box[3]; j++) {
                for (k = box[0]; k <= box[2]; k++) {
                    const int in = lab[j * w + k] == id, top = j < box[1] + bh / 4 + 1, bot = j > box[3] - bh / 4 - 1;
                    const int left = k < box[0] + bw / 4 + 1, right = k > box[2] - bw / 4 - 1;
                    const int centre = k >= mid - 1 && k <= mid + 1;
                    topc |= in && top && centre;
                    botc |= in && bot && centre;
                    bl |= in && bot && left;
                    br |= in && bot && right;
                    tl |= in && top && left;
                    tr |= in && top && right;
                }
            }
            if ((topc && !botc && bl && br) || (botc && !topc && tl && tr)) {
                /* an arc: its bounds' rows swapped top for bottom (the texels about it go with it: its soft edge) */
                const int x0 = box[0] > 1 ? box[0] - 2 : 0, x1 = box[2] + 2 < w ? box[2] + 2 : w - 1;
                const int y0 = box[1] > 1 ? box[1] - 2 : 0, y1 = box[3] + 2 < h ? box[3] + 2 : h - 1;
                for (j = 0; j < (y1 - y0 + 1) / 2; j++) {
                    for (k = x0; k <= x1; k++) {
                        uint8_t t[4];
                        uint8_t* a = px + ((size_t)(y0 + j) * w + k) * 4;
                        uint8_t* b = px + ((size_t)(y1 - j) * w + k) * 4;
                        memcpy(t, a, 4), memcpy(a, b, 4), memcpy(b, t, 4);
                    }
                }
                done++;
            }
        }
    }
    free(lab), free(stack);
    return done;
}

/* --- the copies, made once a texture and face, and drawn */

/* RGBA texels as GX RGBA8 (4x4 tiles: 16 alpha-red pairs, then 16 green-blue pairs) */
static void toRgba8(const uint8_t* px, int w, int h, uint8_t* out) {
    const int tw = (w + 3) / 4, th = (h + 3) / 4;
    int tx, ty, x, y;
    for (ty = 0; ty < th; ty++) {
        for (tx = 0; tx < tw; tx++) {
            uint8_t* t = out + ((size_t)ty * tw + tx) * 64;
            for (y = 0; y < 4; y++) {
                for (x = 0; x < 4; x++) {
                    const int sx = tx * 4 + x, sy = ty * 4 + y, k = y * 4 + x;
                    const uint8_t* c = sx < w && sy < h ? px + ((size_t)sy * w + sx) * 4 : NULL;
                    t[k * 2] = c != NULL ? c[3] : 0;
                    t[k * 2 + 1] = c != NULL ? c[0] : 0;
                    t[32 + k * 2] = c != NULL ? c[1] : 0;
                    t[32 + k * 2 + 1] = c != NULL ? c[2] : 0;
                }
            }
        }
    }
}

#define MADE 16
static struct {
    const void* src;
    int fmt, w, h, face;
    uint8_t* tex; /* NULL: none to make (no eyes found) */
} sMade[MADE];
static int sMadeN;

static const uint8_t* madeFor(const PortBoxTex* t, int face) {
    const Face* f = &kFaces[face];
    uint8_t* px;
    int i, n;
    for (i = 0; i < sMadeN; i++) {
        if (sMade[i].src == t->data && sMade[i].fmt == t->format && sMade[i].w == t->width &&
            sMade[i].h == t->height && sMade[i].face == face) {
            return sMade[i].tex;
        }
    }
    if (sMadeN >= MADE || t->tlut != NULL) {
        return NULL;
    }
    i = sMadeN++;
    sMade[i].src = t->data, sMade[i].fmt = t->format, sMade[i].w = t->width, sMade[i].h = t->height;
    sMade[i].face = face;
    sMade[i].tex = NULL;
    px = (uint8_t*)malloc((size_t)t->width * t->height * 4);
    if (px == NULL || !portPm64DecodeTexture(t->data, t->format, t->width, t->height, px)) {
        free(px);
        return NULL;
    }
    n = face == PORT_SLEEP_FACE_KERSTI ? turnArcs(px, t->width, t->height) : shutEyes(f, px, t->width, t->height);
    if (n > 0) {
        sMade[i].tex = (uint8_t*)calloc((size_t)((t->width + 3) / 4) * ((t->height + 3) / 4), 64);
        if (sMade[i].tex != NULL) {
            toRgba8(px, t->width, t->height, sMade[i].tex);
        }
    }
    portSleepSaid(face == PORT_SLEEP_FACE_JERRY      ? "Jerry's eyes"
                  : face == PORT_SLEEP_FACE_HAYZEE   ? "Hayzee's eyes"
                  : face == PORT_SLEEP_FACE_BOMBETTE ? "Bombette's eyes"
                                                     : "Kersti's eyes",
                  0, n > 0 ? "shut (made from their texture)" : "none found on the texture");
    free(px);
    return sMade[i].tex;
}

int portSleepShapeTex(const void* pose, int face, int texCount, const void* boxTex) {
    const PortBoxTex* t = (const PortBoxTex*)boxTex;
    const uint8_t* data;
    int i;
    if (pose == NULL || texCount != 1 || t == NULL || !t->hasTex) {
        return 0;
    }
    if (face < 0) {
        for (i = 0; i < ARMS && !(sArm[i].pose == pose && sArm[i].at + 1 >= sTick); i++) {
        }
        if (i == ARMS) {
            return 0;
        }
        face = sArm[i].face;
    }
    if (face <= PORT_SLEEP_FACE_NONE || face > PORT_SLEEP_FACE_KERSTI || t->width != kFaces[face].w ||
        t->height != kFaces[face].h || (data = madeFor(t, face)) == NULL) {
        return 0;
    }
    {
        GXTexObj obj;
        GXInitTexObj(&obj, (void*)data, (u16)t->width, (u16)t->height, GX_TF_RGBA8, (GXTexWrapMode)t->wrapS,
                     (GXTexWrapMode)t->wrapT, GX_FALSE);
        GXInitTexObjLOD(&obj, t->linear ? GX_LINEAR : GX_NEAR, t->linear ? GX_LINEAR : GX_NEAR, 0.0f, 0.0f, 0.0f,
                        GX_FALSE, GX_FALSE, GX_ANISO_1);
        GXLoadTexObj(portUnitGreyObj(&obj), GX_TEXMAP0);
    }
    return 1;
}
