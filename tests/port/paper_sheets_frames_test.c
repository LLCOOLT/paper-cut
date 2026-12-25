/* The plane's and the boat's paper with the pick on it, frame by frame (port/src/common/paper_sheets_pc.c with the game
 * and GX left out): the papers are made ready before a fold, a step of the work each frame where there is no thread;
 * a fold then has nothing to work out, nor has the next one after another paper form; and a fold that comes first is
 * on plain paper until its own is there, never on the disc's Mario. */
#include <dolphin/gx.h>
#include <dolphin/mtx.h>
/* (nothing is drawn) */
#undef GXSetTexCopySrc
#define GXSetTexCopySrc(...) ((void)0)
#undef GXSetTexCopyDst
#define GXSetTexCopyDst(...) ((void)0)
#undef GXCopyTex
#define GXCopyTex(...) ((void)0)
#undef GXPixModeSync
#define GXPixModeSync(...) ((void)0)
#undef GXSetAlphaUpdate
#define GXSetAlphaUpdate(...) ((void)0)
#undef GXLoadPosMtxImm
#define GXLoadPosMtxImm(...) ((void)0)
#undef GXSetCurrentMtx
#define GXSetCurrentMtx(...) ((void)0)
#undef GXSetNumChans
#define GXSetNumChans(...) ((void)0)
#undef GXSetNumTexGens
#define GXSetNumTexGens(...) ((void)0)
#undef GXSetTexCoordGen2
#define GXSetTexCoordGen2(...) ((void)0)
#undef GXSetNumTevStages
#define GXSetNumTevStages(...) ((void)0)
#undef GXSetNumIndStages
#define GXSetNumIndStages(...) ((void)0)
#undef GXSetTevDirect
#define GXSetTevDirect(...) ((void)0)
#undef GXSetTevSwapMode
#define GXSetTevSwapMode(...) ((void)0)
#undef GXSetTevOrder
#define GXSetTevOrder(...) ((void)0)
#undef GXSetTevOp
#define GXSetTevOp(...) ((void)0)
#undef GXSetFog
#define GXSetFog(...) ((void)0)
#undef GXSetCullMode
#define GXSetCullMode(...) ((void)0)
#undef GXSetZMode
#define GXSetZMode(...) ((void)0)
#undef GXSetColorUpdate
#define GXSetColorUpdate(...) ((void)0)
#undef GXClearVtxDesc
#define GXClearVtxDesc(...) ((void)0)
#undef GXSetVtxDesc
#define GXSetVtxDesc(...) ((void)0)
#undef GXSetVtxAttrFmt
#define GXSetVtxAttrFmt(...) ((void)0)
#undef GXSetAlphaCompare
#define GXSetAlphaCompare(...) ((void)0)
#undef GXSetBlendMode
#define GXSetBlendMode(...) ((void)0)
#undef GXLoadTexObj
#define GXLoadTexObj(...) ((void)0)
#undef GXBegin
#define GXBegin(...) ((void)0)
#undef GXEnd
#define GXEnd(...) ((void)0)
#undef GXPosition3f32
#define GXPosition3f32(...) ((void)0)
#undef GXTexCoord2f32
#define GXTexCoord2f32(...) ((void)0)
#undef PSMTXCopy
#define PSMTXCopy(...) ((void)0)
#include "../../port/src/common/paper_sheets_pc.c"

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

/* --- what it asks of the game --- */
static GlobalWork sGlobal;
GlobalWork* gp = &sGlobal;
static CameraEntry sCam;
static AnimationPoseData sPick;
static int sColor, sHas, sDecoded, sReads;
static unsigned char* sFile[2]; /* the plane's and the boat's texture files, their pictures as plain RGBA rows */
static int sFileSize[2];
static const char* sLoaded = "";
static double sLongest, sBegin;

CameraEntry* camGetCurPtr(void) { return &sCam; }
s32 marioGetColor(void) { return sColor; }
s32 pouchCheckItem(u32 item) { return item == ITEM_PLANE_CURSE ? sHas & 1 : item == ITEM_BOAT_CURSE ? sHas >> 1 & 1 : 0; }
int portRemakeModelsOn(void) { return 0; }
const char* portLuigiPaperLeap(int pose) { return NULL; }
AnimationPoseData* animPoseGetAnimBaseDataPtr(s32 pose) { return &sPick; }
int portAnimCaptureDraw(int pose, const char* anim, float frame, int mirror, int remake, int box[4]) {
    box[0] = 100, box[1] = 100, box[2] = 200, box[3] = 300;
    return 1;
}
int portPm64DecodeTexture(const void* src, int fmt, int w, int h, unsigned char* out) {
    sDecoded += w > 8;
    memcpy(out, src, (size_t)w * h * 4);
    return 1;
}
void* portApReadDiscFile(const char* path, int* size) {
    const int boat = strstr(path, "p_hune") != NULL;
    void* p = malloc(sFileSize[boat]);
    CHECK(strncmp(path, "/a/p_", 5) == 0, "read %s", path);
    memcpy(p, sFile[boat], sFileSize[boat]);
    *size = sFileSize[boat];
    sReads++;
    return p;
}
int portAnimTextures(const char* file, PortTexInfo* out, int max) {
    const int boat = strstr(file, "p_hune") != NULL;
    return strncmp(file + 2, sLoaded, strlen(sLoaded)) == 0 && strcmp(file + 2 + strlen(sLoaded), "-") == 0
               ? discTextures(sFile[boat], sFileSize[boat], out, max) : 0;
}

/* --- and of GX --- */
u32 GXGetTexBufferSize(u16 w, u16 h, u32 f, GXBool m, u8 l) { return (u32)w * h * 4; }
void GXInitTexObj(GXTexObj* o, void* p, u16 w, u16 h, GXTexFmt f, GXTexWrapMode s, GXTexWrapMode t, GXBool m) {}
void GXInitTexObjLOD(GXTexObj* o, GXTexFilter a, GXTexFilter b, f32 c, f32 d, f32 e, GXBool f, GXBool g,
                     GXAnisotropy h) {}

/* the page's front at u, v: a red figure in a black line on grey paper */
static void front(float u, float v, unsigned char* p) {
    const float r = sqrtf((u - 80.0f) * (u - 80.0f) + (v - 90.0f) * (v - 90.0f));
    p[0] = r < 46.0f ? 200 : r < 50.0f ? 20 : 232;
    p[1] = r < 46.0f ? 30 : r < 50.0f ? 20 : 227;
    p[2] = r < 46.0f ? 20 : r < 50.0f ? 20 : 231;
    p[3] = 255;
}

static void put32(unsigned char* p, unsigned v) { p[0] = v >> 24, p[1] = v >> 16, p[2] = v >> 8, p[3] = v; }

static void makeFile(int boat) {
    const SheetTexture* const table = boat ? kSheetBoat : kSheetPlane;
    const int n = boat ? 9 : 6;
    int i, x, y, at = 12 + n * 8 + n * 36;
    unsigned char* f = (unsigned char*)calloc(1, at + n * SHEET_PAGE * SHEET_PAGE * 4);
    put32(f, 0x0020AF30u), put32(f + 4, n), put32(f + 8, 12);
    for (i = 0; i < n; i++) {
        const int w = table[i].w ? table[i].w : 8, h = table[i].w ? table[i].h : 8, head = 12 + n * 8 + i * 36;
        put32(f + 12 + i * 8, head);
        put32(f + head, (unsigned)h << 16 | (unsigned)w);
        put32(f + head + 4, GX_TF_CMPR);
        put32(f + head + 8, at);
        for (y = 0; y < h; y++) {
            for (x = 0; x < w && table[i].w; x++) {
                const int piece = sheetPieceAt(&table[i], x + 0.5f, y + 0.5f);
                float u, v;
                if (piece >= 0) {
                    sheetPage(&table[i].piece[piece], x + 0.5f, y + 0.5f, &u, &v);
                    front(u, v, f + at + (y * w + x) * 4);
                }
            }
        }
        at += w * h * 4;
    }
    sFile[boat] = f;
    sFileSize[boat] = at;
}

/* a frame: the pick in the field, and (form) him on that sheet's paper; -1: another paper form */
static void frame(const char* form) {
    const int reads = sReads;
    const double from = msNow();
    double ms;
    gp->retraceCount++;
    portPaperSheetsAhead();
    if (form != NULL) {
        const int boat = strncmp(form, "p_hune", 6) == 0;
        sLoaded = form;
        portPaperSheetsTake(3, form[0] == 'p' ? 5 : -1, form, form);
        if (form[0] == 'p') {
            CHECK(portPaperSheetTex(3, boat ? 7 : 1) != NULL, "%s: the disc's own picture shows", form);
        }
    }
    ms = msNow() - from;
    if (sReads != reads) { /* (a frame that reads a sheet and begins its work: all there is to it with a thread) */
        sBegin = ms > sBegin ? ms : sBegin;
    }
    sLongest = ms > sLongest ? ms : sLongest;
}

static int plain(int boat) { return portPaperSheetTex(3, boat ? 7 : 1) == &sPlainObj; }

static void forget(void) {
    int i;
    for (i = 0; i < SLOTS; i++) {
        letGo(&sSheet[i]);
    }
    for (i = 0; i < PAPERS; i++) {
        paperFree(&sPaper[i]);
    }
}

int main(void) {
    static const char* const kSuffix[4] = {"", "_g", "_y", "_v"};
    int i, c, n;
    char plane[24], boat[24];
    gp->fbWidth = 608, gp->efbHeight = 480;
    strcpy(sPick.fileName, "c_luigi");
    makeFile(0);
    makeFile(1);

    /* neither the plane nor the boat yet: nothing is read */
    sColor = 1;
    for (i = 0; i < 100; i++) {
        frame(NULL);
    }
    CHECK(sReads == 0, "read with no ability");

    /* every colour's two sheets, ready before the fold */
    for (c = 0; c < 4; c++) {
        forget();
        sColor = c;
        sHas = 3;
        sReads = 0;
        snprintf(plane, sizeof(plane), "p_hikohki%s", kSuffix[c]);
        snprintf(boat, sizeof(boat), "p_hune%s", kSuffix[c]);
        for (n = 0; n < 20000; n++) {
            Paper *p = paperOf(plane, 0), *q = paperOf(boat, 0);
            if (p != NULL && q != NULL && SDL_GetAtomicInt(&p->state) != PAPER_WORK &&
                SDL_GetAtomicInt(&q->state) != PAPER_WORK) {
                break;
            }
            frame(NULL);
        }
        CHECK(sReads == 2, "colour %d: %d reads", c, sReads);
        CHECK(n > 100 && n < 20000, "colour %d: ready after %d frames", c, n);
        sDecoded = 0;
        for (i = 0; i < 3; i++) {
            frame(plane);
            CHECK(!plain(0), "colour %d: plain paper though the plane's is ready", c);
            frame(boat);
            CHECK(!plain(1), "colour %d: plain paper though the boat's is ready", c);
            frame("another form");
        }
        CHECK(sDecoded == 0 && sReads == 2, "colour %d: worked out again: %d pictures, %d reads", c, sDecoded, sReads);
    }
    printf("ready after %d frames; the longest frame %.2f ms, the longest that begins a sheet %.2f ms\n", n, sLongest,
           sBegin);

    /* folded before anything was ready: plain paper, then his own */
    forget();
    sHas = 0;
    frame("p_hune_g");
    CHECK(plain(1), "no plain paper while the boat's isn't ready");
    for (n = 0; n < 20000 && plain(1); n++) {
        frame("p_hune_g");
    }
    CHECK(n > 10 && n < 20000, "the boat's paper after %d frames", n);

    /* another disc's or a mod's pictures under the same name: made again from those */
    frame("another form");
    sFile[1][sFileSize[1] - 100] ^= 0x40;
    sDecoded = 0;
    frame("p_hune_g");
    for (n = 0; n < 20000 && plain(1); n++) {
        frame("p_hune_g");
    }
    CHECK(sDecoded > 0 && !plain(1), "the old pictures' paper kept");
    printf("paper_sheets_frames_test: %s\n", sBad ? "FAILED" : "ok");
    return sBad != 0;
}
