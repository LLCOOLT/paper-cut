/* The plane's and the boat's paper with the Play as pick on it (port/include/port/paper_sheets.h): each picture of
 * the fold made again in the offscreen pass, the disc's paper without Mario first, then the pick's own picture folded
 * onto it, and copied to a texture that animdrv.c draws in the disc's place. Made when the paper form comes up and
 * kept while it lasts (a painted picture doesn't breathe), again when his look changes.
 *
 * Taking Mario off the paper is a quarter of a second's work on a PC and seconds on a phone, so it is done on a thread
 * of its own, before it is needed (as soon as a pick stands in the field and the file has the plane or the boat:
 * portPaperSheetsAhead), once a session for each sheet. A form that comes up before its paper is there wears plain
 * paper until it is, never the disc's Mario. */
#include "port/paper_sheets.h"
#include "driver/animdrv.h"
#include "driver/camdrv.h"
#include "mario/mariost.h"
#include "port/cosmetics.h"
#include "port/gold_look.h"
#ifdef TTYD_BACKEND_AURORA
#include "port/mods.h"
#endif
#include "port/paper_sheets_math.h"
#include "port/pm64.h" /* portPm64DecodeTexture */
#include "port/remake_3d.h"
#include "port/sdl_thread_shim.h" /* (headless: no thread, a step of the work each frame) */
#include "mario/mario.h"
#include "mario/mario_pouch.h"
#include <dolphin/os.h>
#include <stdio.h>
#include <time.h>

/* the pictures' own size: this many offscreen pixels a texel, so he is as sharp on the paper as off it */
#define ZOOM 2
#define SLOTS 2       /* paper forms on at once */
#define FRESH_FRAMES 8 /* the first frames of a form: made each frame (a look loads and is recoloured in a few) */

#define LEAP_FRAME 24.0f /* how far into his leap he is on the paper: about where the fold takes him */

int gPortPaperSheetOwner PORT_HOST_DATA = -1;

/* One sheet file's pictures with Mario taken off (in gold, or not): kept for the session */
#define PAPERS 4
enum { PAPER_FREE, PAPER_WORK, PAPER_READY, PAPER_NONE /* not the pictures it knows */ };
typedef struct Paper {
    SDL_AtomicInt state; /* the thread's last word is its change from PAPER_WORK: all below is its own till then */
    char file[24];
    int boat, gold;
    unsigned used;
    void* source[SHEET_TEXTURES]; /* the disc's pictures it is made from */
    unsigned bytes[SHEET_TEXTURES];
    int format[SHEET_TEXTURES];
    int box[4]; /* where Mario was on the page */
    void* tile[SHEET_TEXTURES]; /* the paper alone (GX RGBA8) */
    /* the work as it stands */
    unsigned char* px;
    unsigned char* on;
    SheetJob job;
    int at; /* the picture it is at; -1: finding Mario on the page */
    int threaded;
    float ms, longest; /* how long it took, and its longest step */
} Paper;
static Paper sPaper[PAPERS] PORT_HOST_DATA;

typedef struct Sheet {
    int owner1; /* the pose + 1; 0: free */
    int boat;
    const void* texels; /* the disc's pictures this was made from */
    unsigned look;
    unsigned seen; /* gp->retraceCount of the last frame it was asked for */
    int fresh;
    int made; /* its pictures can be drawn (0: not yet; -1: the disc's stay) */
    int gold;
    int said;
    unsigned pack; /* a bit for each picture a texture pack has of its own */
    int packs;     /* and the packs as that was asked */
    Paper* paper;  /* the paper they are painted on, once it is there */
    void* out[SHEET_TEXTURES];
    void* pic[2]; /* him, facing left and right */
    unsigned picSize;
    GXTexObj blankObj[SHEET_TEXTURES];
    GXTexObj outObj[SHEET_TEXTURES];
} Sheet;
/* (the host's: buffers and pictures on the GPU, never a save state's) */
static Sheet sSheet[SLOTS] PORT_HOST_DATA;

/* plain paper, for a form that comes up before its own is there */
static unsigned char sPlain[64] PORT_HOST_DATA __attribute__((aligned(32)));
static GXTexObj sPlainObj PORT_HOST_DATA;

/* a buffer the offscreen buffer was copied to: its copy goes with it, or whatever is put at the same address later (the
 * paper of the next picture) would be drawn as that copy */
static void freeCopy(void* p) {
#ifdef TTYD_BACKEND_AURORA
    if (p != NULL) {
        GXDestroyCopyTex(p);
    }
#endif
    free(p);
}

static void letGo(Sheet* s) {
    int i;
    for (i = 0; i < SHEET_TEXTURES; i++) {
        freeCopy(s->out[i]);
    }
    freeCopy(s->pic[0]);
    freeCopy(s->pic[1]);
    memset(s, 0, sizeof(*s));
}

/* RGBA rows to GX's RGBA8: 4 x 4 blocks, their alpha and red, then their green and blue */
static void tileRgba8(const unsigned char* px, int w, int h, unsigned char* out) {
    int bx, by, i;
    for (by = 0; by < h; by += 4) {
        for (bx = 0; bx < w; bx += 4, out += 64) {
            for (i = 0; i < 16; i++) {
                const int x = bx + (i & 3), y = by + (i >> 2);
                const unsigned char* p = px + ((size_t)(y < h ? y : h - 1) * w + (x < w ? x : w - 1)) * 4;
                out[i * 2] = p[3];
                out[i * 2 + 1] = p[0];
                out[32 + i * 2] = p[1];
                out[32 + i * 2 + 1] = p[2];
            }
        }
    }
}

/* the real clock's milliseconds (the game's own may stand still in a frame) */
static double msNow(void) {
    struct timespec ts;
#ifdef _WIN32
    timespec_get(&ts, TIME_UTC);
#else
    clock_gettime(CLOCK_MONOTONIC, &ts); /* Android before API 29 has no timespec_get */
#endif
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1000000.0;
}

static void paperFree(Paper* p) {
    int i;
    for (i = 0; i < SLOTS; i++) {
        if (sSheet[i].paper == p) {
            sSheet[i].paper = NULL; /* (its pictures stay until it is there again) */
        }
    }
    for (i = 0; i < SHEET_TEXTURES; i++) {
        free(p->source[i]);
        free(p->tile[i]);
    }
    free(p->px);
    free(p->on);
    sheetJobEnd(&p->job);
    memset(p, 0, sizeof(*p));
}

/* The next step of a paper's work, a few hundred microseconds on a PC: Mario found on the page, then each picture
 * without him, as a texture. What the paper is after it (PAPER_WORK: there is more to do). Nothing of the game's in
 * here, nor GX: a thread runs it. */
static int paperStep(Paper* p) {
    const SheetTexture* const table = p->boat ? kSheetBoat : kSheetPlane;
    int r;
    if (p->at < 0) {
        const int page = p->boat ? 3 : 2; /* (the boat's file has the flat sheet's back alone) */
        p->at = 0;
        return portPm64DecodeTexture(p->source[page], p->format[page], SHEET_PAGE, SHEET_PAGE, p->px) &&
                       sheetFigure(p->px, p->boat, p->on, p->box)
                   ? PAPER_WORK
                   : PAPER_NONE;
    }
    while (p->at < SHEET_TEXTURES && table[p->at].w == 0) {
        p->at++;
    }
    if (p->at == SHEET_TEXTURES) {
        return PAPER_READY;
    }
    {
        const SheetTexture* t = &table[p->at];
        if (p->job.t == NULL) {
            return portPm64DecodeTexture(p->source[p->at], p->format[p->at], t->w, t->h, p->px) &&
                           sheetJobBegin(&p->job, t, p->px, p->on)
                       ? PAPER_WORK
                       : PAPER_NONE;
        }
        r = sheetJobStep(&p->job);
        if (r != 0) {
            return r > 0 ? PAPER_WORK : PAPER_NONE;
        }
        sheetJobEnd(&p->job);
#ifdef TTYD_BACKEND_AURORA
        if (p->gold) {
            (p->gold == 2 ? portShadowPaintRows : portGoldPaintRows)(p->px, t->w, t->h);
        }
#endif
        tileRgba8(p->px, t->w, t->h, (unsigned char*)p->tile[p->at]);
        p->at++;
    }
    return PAPER_WORK;
}

static int paperStepTimed(Paper* p) {
    const double from = msNow();
    const int state = paperStep(p);
    const float ms = (float)(msNow() - from);
    p->ms += ms;
    p->longest = ms > p->longest ? ms : p->longest;
    if (state != PAPER_WORK) {
        free(p->px);
        free(p->on);
        p->px = p->on = NULL;
        sheetJobEnd(&p->job);
    }
    return state;
}

static int SDLCALL paperThread(void* data) {
    Paper* p = (Paper*)data;
    int state;
    while ((state = paperStepTimed(p)) == PAPER_WORK) {
    }
    SDL_SetAtomicInt(&p->state, state);
    return 0;
}

/* each frame a paper is asked for or worked at: with no thread to be had, one step of it here */
static void paperRun(Paper* p) {
    if (!p->threaded && SDL_GetAtomicInt(&p->state) == PAPER_WORK) {
        const int state = paperStepTimed(p);
        if (state != PAPER_WORK) {
            SDL_SetAtomicInt(&p->state, state);
        }
    }
}

static Paper* paperOf(const char* file, int gold) {
    int i;
    for (i = 0; i < PAPERS; i++) {
        if (SDL_GetAtomicInt(&sPaper[i].state) != PAPER_FREE && sPaper[i].gold == gold &&
            strcmp(sPaper[i].file, file) == 0) {
            return &sPaper[i];
        }
    }
    return NULL;
}

/* the paper begun, its pictures copied first (the game's may go); NULL: no room now (all are at work or in use) */
static Paper* paperBegin(const char* file, int boat, int gold, const PortTexInfo* tex, int count) {
    const SheetTexture* const table = boat ? kSheetBoat : kSheetPlane;
    Paper* p = NULL;
    SDL_Thread* thread;
    int i, k, ok = 1;
    for (i = 0; i < PAPERS; i++) {
        Paper* q = &sPaper[i];
        const int state = SDL_GetAtomicInt(&q->state);
        int used = state == PAPER_WORK;
        for (k = 0; k < SLOTS; k++) {
            used |= sSheet[k].paper == q;
        }
        if (!used && (p == NULL || state == PAPER_FREE ||
                      (SDL_GetAtomicInt(&p->state) != PAPER_FREE && (int)(q->used - p->used) < 0))) {
            p = q;
        }
    }
    if (p == NULL) {
        return NULL;
    }
    paperFree(p);
    snprintf(p->file, sizeof(p->file), "%s", file);
    p->boat = boat;
    p->gold = gold;
    p->used = gp->retraceCount;
    p->at = -1;
    p->px = (unsigned char*)malloc(SHEET_PAGE * SHEET_PAGE * 4);
    p->on = (unsigned char*)malloc(SHEET_PAGE * SHEET_PAGE);
    ok = p->px != NULL && p->on != NULL;
    for (i = 0; i < SHEET_TEXTURES && ok; i++) {
        const SheetTexture* t = &table[i];
        if (t->w == 0) {
            continue;
        }
        if (i >= count || tex[i].width != t->w || tex[i].height != t->h) {
            ok = 0;
            break;
        }
        p->format[i] = tex[i].format;
        p->bytes[i] = GXGetTexBufferSize((u16)t->w, (u16)t->h, (GXTexFmt)tex[i].format, GX_FALSE, 0);
        p->source[i] = malloc(p->bytes[i]);
        p->tile[i] = malloc(GXGetTexBufferSize((u16)t->w, (u16)t->h, GX_TF_RGBA8, GX_FALSE, 0));
        ok = p->source[i] != NULL && p->tile[i] != NULL;
        if (ok) {
            memcpy(p->source[i], tex[i].data, p->bytes[i]);
        }
    }
    SDL_SetAtomicInt(&p->state, ok ? PAPER_WORK : PAPER_NONE);
    if (ok) {
        p->threaded = 1; /* (before it starts: it is the thread's from then on) */
        thread = SDL_CreateThread(paperThread, "paper sheets", p);
        if (thread != NULL) {
            SDL_DetachThread(thread);
        } else {
            p->threaded = 0;
        }
    }
    return p;
}

/* made from these pictures (a mod's own may have come or gone since) */
static int paperMatches(const Paper* p, const PortTexInfo* tex, int count) {
    const SheetTexture* const table = p->boat ? kSheetBoat : kSheetPlane;
    int i;
    for (i = 0; i < SHEET_TEXTURES; i++) {
        if (table[i].w != 0 && (p->source[i] == NULL || i >= count || tex[i].format != p->format[i] ||
                                tex[i].width != table[i].w || tex[i].height != table[i].h ||
                                memcmp(tex[i].data, p->source[i], p->bytes[i]) != 0)) {
            return 0;
        }
    }
    return 1;
}

static int goldNow(void) {
#ifdef TTYD_BACKEND_AURORA
    return portShadowLookOn() ? 2 : portGoldLookOn() != 0;
#else
    return 0;
#endif
}

/* a texture file's pictures as it lies on the disc (a TPL) */
static int discTextures(const unsigned char* d, int size, PortTexInfo* out, int max) {
#define BE32(o) ((unsigned)d[o] << 24 | (unsigned)d[(o) + 1] << 16 | (unsigned)d[(o) + 2] << 8 | (unsigned)d[(o) + 3])
    unsigned n, table, i;
    if (size < 12 || BE32(0) != 0x0020AF30u) {
        return 0;
    }
    n = BE32(4), table = BE32(8);
    for (i = 0; i < n && i < (unsigned)max; i++) {
        unsigned at, texels, bytes;
        if (table > (unsigned)size - 8u || (unsigned)size - 8u - table < i * 8) {
            return 0;
        }
        at = BE32(table + i * 8);
        if (at > (unsigned)size - 12u) {
            return 0;
        }
        memset(&out[i], 0, sizeof(out[i]));
        out[i].height = d[at] << 8 | d[at + 1];
        out[i].width = d[at + 2] << 8 | d[at + 3];
        out[i].format = (int)BE32(at + 4);
        texels = BE32(at + 8);
        bytes = GXGetTexBufferSize((u16)out[i].width, (u16)out[i].height, (GXTexFmt)out[i].format, GX_FALSE, 0);
        if (texels > (unsigned)size || (unsigned)size - texels < bytes) {
            return 0;
        }
        out[i].data = d + texels;
    }
    return (int)i;
#undef BE32
}

/* (ap_game_pc.c: a whole file of the disc, the caller's to free) */
extern void* portApReadDiscFile(const char* path, int* size);

void portPaperSheetsAhead(void) {
    /* (mot_plane.c's and mot_ship.c's, by marioGetColor: Luigi's are the L Emblem's, the others' his own) */
    static const char* const kFile[2][4] = {{"p_hikohki", "p_hikohki_g", "p_hikohki_y", "p_hikohki_v"},
                                            {"p_hune", "p_hune_g", "p_hune_y", "p_hune_v"}};
    static unsigned asked PORT_HOST_DATA;
    const int gold = goldNow(), color = marioGetColor();
    int i, boat;
    for (i = 0; i < PAPERS; i++) {
        if (SDL_GetAtomicInt(&sPaper[i].state) == PAPER_WORK) {
            paperRun(&sPaper[i]);
            return; /* (one at a time) */
        }
    }
    if (color < 0 || color > 3 || gp->retraceCount - asked < 20u) {
        return;
    }
    asked = gp->retraceCount;
    for (boat = 0; boat < 2; boat++) {
        const char* file = kFile[boat][color];
        PortTexInfo tex[SHEET_TEXTURES];
        char path[40];
        int size = 0;
        void* data;
        if (!portPaperSheetKind(file) || !pouchCheckItem(boat ? ITEM_BOAT_CURSE : ITEM_PLANE_CURSE) ||
            paperOf(file, gold) != NULL) {
            continue;
        }
        snprintf(path, sizeof(path), "/a/%s-", file);
        data = portApReadDiscFile(path, &size);
        paperBegin(file, boat, gold, tex,
                   data != NULL ? discTextures((const unsigned char*)data, size, tex, SHEET_TEXTURES) : 0);
        free(data);
        return;
    }
}

/* what he looks like now, for pictures made before to be made again: his colours, Gold, the remake look */
static unsigned lookNow(int drawn) {
    unsigned h = 2166136261u;
    const char* file = animPoseGetAnimBaseDataPtr(drawn)->fileName;
#define MIX(v) h = (h ^ (unsigned)(v)) * 16777619u
    for (; *file != '\0'; file++) {
        MIX(*file);
    }
    MIX(portRemakeModelsOn());
#ifdef TTYD_BACKEND_AURORA
    {
        int i;
        for (i = 0; i < portCosmeticsSlotCount(); i++) {
            MIX(portCosmeticsSlotRgb(i));
        }
        MIX(goldNow());
    }
#endif
#undef MIX
    return h;
}

static void corner(float x, float y, float s, float t) {
    const float hw = 0.5f * (float)gp->fbWidth, hh = 0.5f * (float)gp->efbHeight;
    GXPosition3f32(x * ZOOM - hw, hh - y * ZOOM, 0.0f);
    GXTexCoord2f32(s, t);
}

static void begin(void) {
    Mtx m;
    PSMTXCopy(camGetCurPtr()->view, m);
    GXLoadPosMtxImm(m, GX_PNMTX0);
    GXSetCurrentMtx(GX_PNMTX0);
    GXSetNumChans(0);
    GXSetNumTexGens(1);
    GXSetTexCoordGen2(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY, GX_FALSE, GX_PTIDENTITY);
    GXSetNumTevStages(1);
    GXSetNumIndStages(0);
    GXSetTevDirect(GX_TEVSTAGE0);
    GXSetTevSwapMode(GX_TEVSTAGE0, GX_TEV_SWAP0, GX_TEV_SWAP0);
    GXSetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR_NULL);
    GXSetTevOp(GX_TEVSTAGE0, GX_REPLACE);
    GXSetFog(GX_FOG_NONE, 0.0f, 0.0f, 0.0f, 0.0f, (GXColor){0, 0, 0, 0});
    GXSetCullMode(GX_CULL_NONE);
    GXSetZMode(GX_FALSE, GX_ALWAYS, GX_FALSE);
    GXSetColorUpdate(GX_TRUE);
    GXClearVtxDesc();
    GXSetVtxDesc(GX_VA_POS, GX_DIRECT);
    GXSetVtxDesc(GX_VA_TEX0, GX_DIRECT);
    GXSetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
    GXSetVtxAttrFmt(GX_VTXFMT0, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);
}

/* the pictures: the paper, then him on each piece of it, from his pictures facing left and right (w x h); at: where he
 * is in the one facing left (left, top, right, bottom) */
static void makePictures(Sheet* s, GXTexObj* pic, float w, float h, const int at[4]) {
    const SheetTexture* const table = s->boat ? kSheetBoat : kSheetPlane;
    const SheetFit fit = sheetFit(s->paper->box, (float)(at[2] - at[0]), (float)(at[3] - at[1]));
    int i, k, n;
    for (i = 0; i < SHEET_TEXTURES; i++) {
        const SheetTexture* t = &table[i];
        const float tw = (float)t->w, th = (float)t->h;
        const u16 zw = (u16)(t->w * ZOOM), zh = (u16)(t->h * ZOOM);
        if (t->w == 0) {
            continue;
        }
        begin();
        GXSetAlphaCompare(GX_ALWAYS, 0, GX_AOP_OR, GX_ALWAYS, 0);
        GXSetBlendMode(GX_BM_NONE, GX_BL_ONE, GX_BL_ZERO, GX_LO_CLEAR);
        GXSetAlphaUpdate(GX_TRUE);
        GXLoadTexObj(&s->blankObj[i], GX_TEXMAP0);
        GXBegin(GX_TRIANGLEFAN, GX_VTXFMT0, 4);
        corner(0.0f, 0.0f, 0.0f, 0.0f);
        corner(tw, 0.0f, 1.0f, 0.0f);
        corner(tw, th, 1.0f, 1.0f);
        corner(0.0f, th, 0.0f, 1.0f);
        GXEnd();
        /* (over the paper, whose own alpha stays: the sheet is cut where the disc's is) */
        GXSetAlphaUpdate(GX_FALSE);
        GXSetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
        for (k = 0; k < SHEET_PIECES && t->piece[k].points > 0; k++) {
            const SheetPiece* p = &t->piece[k];
            const int back = sheetMirrored(p);
            GXLoadTexObj(&pic[!back], GX_TEXMAP0);
            GXBegin(GX_TRIANGLEFAN, GX_VTXFMT0, (u16)p->points);
            for (n = 0; n < p->points; n++) {
                float u, v, x, y;
                sheetPage(p, p->at[n][0], p->at[n][1], &u, &v);
                /* (from his left edge on the page; in the picture facing left that is his right one) */
                x = (u - fit.u0) / fit.k;
                y = (float)at[1] + (v - fit.v0) / fit.k;
                corner(p->at[n][0], p->at[n][1], (back ? (float)at[2] - x : w - (float)at[2] + x) / w, y / h);
            }
            GXEnd();
        }
        GXSetAlphaUpdate(GX_TRUE);
        GXSetTexCopySrc(0, 0, zw, zh);
        GXSetTexCopyDst(zw, zh, GX_TF_RGB5A3, GX_FALSE);
        GXCopyTex(s->out[i], GX_TRUE);
        GXPixModeSync();
        GXInitTexObj(&s->outObj[i], s->out[i], zw, zh, GX_TF_RGB5A3, GX_CLAMP, GX_CLAMP, GX_FALSE);
        GXInitTexObjLOD(&s->outObj[i], GX_LINEAR, GX_LINEAR, 0.0f, 0.0f, 0.0f, GX_FALSE, GX_FALSE, GX_ANISO_1);
    }
}

/* the offscreen buffer's w x h pixels from left, top copied out, and cleared for what is drawn next */
static void copyOut(void* to, int left, int top, int w, int h) {
    GXSetTexCopySrc((u16)left, (u16)top, (u16)w, (u16)h);
    GXSetTexCopyDst((u16)w, (u16)h, GX_TF_RGB5A3, GX_FALSE);
    GXCopyTex(to, GX_TRUE);
    GXPixModeSync();
}

/* him in the offscreen buffer, facing left, then right, each copied out; then the sheet's pictures */
static void takePictures(Sheet* s, int pick) {
    const char* leap = portLuigiPaperLeap(pick);
    const int fw = gp->fbWidth, fh = gp->efbHeight;
    const int remake = portRemakeModelsOn() != 0;
    /* clear pixels round him: the remake's model isn't line for line where the GameCube's is */
    const int round_ = remake ? 24 : 2;
    GXTexObj pic[2];
    unsigned size;
    int i, left, top, w, h, box[4], at[4];
    /* the GameCube's model first: where he is, to the pixel (the remake's stands in the same place, as big) */
    if (!portAnimCaptureDraw(pick, leap, LEAP_FRAME, 0, 0, box)) {
        return; /* (nobody there: not this frame) */
    }
    left = (box[0] < round_ ? 0 : box[0] - round_) & ~1;
    top = (box[1] < round_ ? 0 : box[1] - round_) & ~1;
    w = (((box[2] > fw - round_ ? fw : box[2] + round_) + 1) & ~1) - left;
    h = (((box[3] > fh - round_ ? fh : box[3] + round_) + 1) & ~1) - top;
    size = GXGetTexBufferSize((u16)w, (u16)h, GX_TF_RGB5A3, GX_FALSE, 0);
    if (size > s->picSize) {
        freeCopy(s->pic[0]);
        freeCopy(s->pic[1]);
        s->pic[0] = malloc(size);
        s->pic[1] = malloc(size);
        s->picSize = s->pic[0] != NULL && s->pic[1] != NULL ? size : 0;
    }
    if (s->picSize == 0) {
        return;
    }
    at[0] = box[0] - left, at[1] = box[1] - top, at[2] = box[2] - left, at[3] = box[3] - top;
    if (remake) {
        copyOut(s->pic[0], left, top, w, h); /* (only to clear it) */
    }
    for (i = 0; i < 2; i++) {
        if (remake || i == 1) {
            portAnimCaptureDraw(pick, leap, LEAP_FRAME, i, remake, box);
        }
        copyOut(s->pic[i], i == 0 ? left : fw - (left + w), top, w, h);
        GXInitTexObj(&pic[i], s->pic[i], (u16)w, (u16)h, GX_TF_RGB5A3, GX_CLAMP, GX_CLAMP, GX_FALSE);
        GXInitTexObjLOD(&pic[i], GX_LINEAR, GX_LINEAR, 0.0f, 0.0f, 0.0f, GX_FALSE, GX_FALSE, GX_ANISO_1);
    }
    makePictures(s, pic, (float)w, (float)h, at);
    s->made = 1;
}

static Sheet* sheetOf(int owner) {
    int i;
    for (i = 0; i < SLOTS; i++) {
        if (sSheet[i].owner1 == owner + 1) {
            return &sSheet[i];
        }
    }
    return NULL;
}

int portPaperSheetKind(const char* paper) {
    static int on PORT_HOST_DATA = -1;
    if (on < 0) {
        const char* e = getenv("TTYD_PAPER_SHEETS"); /* (0: the disc's pictures, Mario's, as before) */
        on = e == NULL || e[0] != '0';
    }
    if (!on || paper == NULL) {
        return 0;
    }
    return strncmp(paper, "p_hikohki", 9) == 0 ? 1 : strncmp(paper, "p_hune", 6) == 0 ? 2 : 0;
}

/* the sheet's paper is there: its textures, and the pictures' own buffers; 0: no memory */
static int paperOn(Sheet* s, Paper* p) {
    const SheetTexture* const table = p->boat ? kSheetBoat : kSheetPlane;
    int i;
    for (i = 0; i < SHEET_TEXTURES; i++) {
        const SheetTexture* t = &table[i];
        if (t->w == 0) {
            continue;
        }
        if (s->out[i] == NULL) {
            s->out[i] = malloc(GXGetTexBufferSize((u16)(t->w * ZOOM), (u16)(t->h * ZOOM), GX_TF_RGB5A3, GX_FALSE, 0));
        }
        if (s->out[i] == NULL) {
            return 0;
        }
        GXInitTexObj(&s->blankObj[i], p->tile[i], (u16)t->w, (u16)t->h, GX_TF_RGBA8, GX_CLAMP, GX_CLAMP, GX_FALSE);
        GXInitTexObjLOD(&s->blankObj[i], GX_LINEAR, GX_LINEAR, 0.0f, 0.0f, 0.0f, GX_FALSE, GX_FALSE, GX_ANISO_1);
    }
    s->paper = p;
    return 1;
}

/* plain paper of the page's own colour, read off its corner */
static void plainPaper(const PortTexInfo* page) {
    unsigned char px[8 * 8 * 4], one[4 * 4 * 4];
    int i;
    if (!portPm64DecodeTexture(page->data, page->format, 8, 8, px)) {
        memset(px, 230, sizeof(px));
    }
    for (i = 0; i < 16; i++) {
        memcpy(&one[i * 4], &px[(2 * 8 + 2) * 4], 3);
        one[i * 4 + 3] = 255;
    }
#ifdef TTYD_BACKEND_AURORA
    if (goldNow()) {
        (goldNow() == 2 ? portShadowPaintRows : portGoldPaintRows)(one, 4, 4);
    }
#endif
    tileRgba8(one, 4, 4, sPlain);
    GXInitTexObj(&sPlainObj, sPlain, 4, 4, GX_TF_RGBA8, GX_CLAMP, GX_CLAMP, GX_FALSE);
    GXInitTexObjLOD(&sPlainObj, GX_NEAR, GX_NEAR, 0.0f, 0.0f, 0.0f, GX_FALSE, GX_FALSE, GX_ANISO_1);
}

/* the pictures of the sheet a texture pack has its own of: the L Emblem's sheets are Luigi's on the plane and the
 * boat, so a pack that paints him there keeps its picture. Another pick's never: it would show Luigi. */
static void packPictures(Sheet* s, int pick, const PortTexInfo* tex, int count) {
#ifdef TTYD_BACKEND_AURORA
    if (s->packs != portModsTexturesGeneration() + 1) {
        const SheetTexture* const table = s->boat ? kSheetBoat : kSheetPlane;
        const int luigi = strstr(animPoseGetAnimBaseDataPtr(pick)->fileName, "c_luigi") != NULL;
        int i;
        s->packs = portModsTexturesGeneration() + 1;
        s->pack = 0;
        for (i = 0; i < SHEET_TEXTURES && i < count && luigi; i++) {
            if (table[i].w != 0 && portModsPackHasTexture(tex[i].data, tex[i].width, tex[i].height, tex[i].format)) {
                s->pack |= 1u << i;
            }
        }
        if (s->pack != 0) {
            printf("[paper sheets] a texture pack's own pictures: %#x\n", s->pack);
            fflush(stdout);
        }
    }
#else
    (void)s, (void)pick, (void)tex, (void)count;
#endif
}

void portPaperSheetsTake(int owner, int pick, const char* paper, const char* sheet) {
    const int kind = pick >= 0 ? portPaperSheetKind(paper) : 0;
    const int boat = kind == 2;
    const int gold = goldNow();
    Sheet* s = sheetOf(owner);
    PortTexInfo tex[SHEET_TEXTURES];
    char file[80];
    unsigned look;
    int count, i;
    if (kind == 0 || sheet == NULL) {
        if (s != NULL) {
            letGo(s);
        }
        return;
    }
    snprintf(file, sizeof(file), "a/%s-", sheet);
    count = portAnimTextures(file, tex, SHEET_TEXTURES);
    if (count <= (boat ? 3 : 2)) {
        if (s != NULL) {
            letGo(s);
        }
        return;
    }
    if (s == NULL) {
        s = &sSheet[0];
        for (i = 1; i < SLOTS; i++) {
            if (s->owner1 != 0 && (sSheet[i].owner1 == 0 || (int)(sSheet[i].seen - s->seen) < 0)) {
                s = &sSheet[i];
            }
        }
        letGo(s);
        s->owner1 = owner + 1;
    }
    look = lookNow(pick);
    if (s->texels != tex[0].data || s->boat != boat) {
        letGo(s);
        s->owner1 = owner + 1;
        s->boat = boat;
        s->texels = tex[0].data;
        plainPaper(&tex[boat ? 3 : 2]);
    }
    if (s->look != look || gp->retraceCount - s->seen > 2u) {
        s->look = look;
        s->packs = 0;
        s->fresh = FRESH_FRAMES;
    }
    s->seen = gp->retraceCount;
    if (s->made < 0) {
        return;
    }
    packPictures(s, pick, tex, count);
    if (s->paper == NULL || s->gold != gold) {
        Paper* p = paperOf(sheet, gold);
        int state;
        if (p != NULL && SDL_GetAtomicInt(&p->state) != PAPER_WORK && !paperMatches(p, tex, count)) {
            paperFree(p);
            p = NULL;
        }
        if (p == NULL) {
            p = paperBegin(sheet, boat, gold, tex, count);
        }
        if (p == NULL) {
            return;
        }
        paperRun(p);
        state = SDL_GetAtomicInt(&p->state);
        if (state == PAPER_WORK) {
            if (!s->said) {
                s->said = 1;
                printf("[paper sheets] %s: its paper isn't ready yet: plain till it is\n", sheet);
                fflush(stdout);
            }
            return; /* (in his old look till then, or on plain paper) */
        }
        if (state != PAPER_READY || !paperOn(s, p)) {
            s->made = -1;
        }
        s->gold = gold;
        s->fresh = FRESH_FRAMES;
        printf("[paper sheets] %s: %s's own picture on the %s%s\n", sheet, animPoseGetAnimBaseDataPtr(pick)->fileName,
               boat ? "boat" : "plane", s->made < 0 ? ": not made (the disc's pictures stay)" : "");
        printf("[paper sheets] %s: its paper took %.1f ms %s, its longest step %.2f ms\n", sheet, p->ms,
               p->threaded ? "beside the game" : "a step a frame", p->longest);
        fflush(stdout);
        if (s->made < 0) {
            return;
        }
    }
    s->paper->used = gp->retraceCount;
    if (s->fresh <= 0) {
        return;
    }
    s->fresh--;
    {
        const double from = msNow();
        takePictures(s, pick);
        if (s->fresh == FRESH_FRAMES - 1) {
            printf("[paper sheets] %s: this frame's part %.2f ms\n", sheet, msNow() - from);
            fflush(stdout);
        }
    }
}

GXTexObj* portPaperSheetTex(int owner, int index) {
    Sheet* s = owner >= 0 ? sheetOf(owner) : NULL;
    if (s == NULL || s->made < 0 || index < 0 || index >= SHEET_TEXTURES ||
        (s->boat ? kSheetBoat : kSheetPlane)[index].w == 0 ||
        ((s->pack >> index & 1) && !portRemakeModelsOn())) {
        return NULL;
    }
    return s->made == 0 ? &sPlainObj : &s->outObj[index];
}
