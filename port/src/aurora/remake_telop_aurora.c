/* Remake menus and windows: the area name banner as the remake's place name (port/include/port/remake_telop.h). The
 * places and motions are the player's own place banner layout's (1920 x 1080 units from the screen's middle, y up),
 * drawn at K = 480/1080 2D units a remake unit, kept as far in from the frame's right edge as on the Switch (the
 * frame's width: the widescreen setting's). The scroll is the set's "place_wdw" (remake_ui_table_w3b.inc). */
#include "port/remake_telop.h"
#include "port/remake_icons.h"
#include "port/remake_layout.h"
#include "port/widescreen.h"
#include "port/toggles.h" /* portDrawnCount: undrawn frames aren't a break */
#include "driver/camdrv.h"
#include "manager/fontmgr.h"
#include "mario/mariost.h"

#include <dolphin/gx.h>
#include <dolphin/mtx.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define L_PLACE "ui/cmn/#ha2253476d9702b51.bfres.zst"
#define K (480.0f / 1080.0f)
/* the scroll as the set makes it (900 x 300, at half size) */
#define WDW_W 452
#define WDW_H 152
/* the name's size: the game's letters (24 units a line at 1) grown to the remake's name box's height in
 * Paper Cut's pick of 0.6 of it (the remake's letters fill about that much of their box), shrunk to fit its width */
#define TXT_FILL 0.6f

static u8* sTex;
static void* sMem;
static GXTexObj sObj;
static int sState; /* 0 not looked for yet, 1 ready, -1 none */
static int sGeneration = -1;

/* the layout, read once */
typedef struct {
    f32 x, y;             /* the banner's root at rest */
    f32 wx, wy, ww, wh;   /* the scroll: its middle from the root, its size */
    f32 tx, ty, tw, th;   /* the name: its box's middle from the root, its size */
    int inFrames, outFrames, fadeIn, fadeOut;
} PlaceLayout;
static PlaceLayout sLay;
static int sLayState; /* 0 not read, 1 ready, -1 none */

/* each banner's own motion: the retrace it came in (or began to go) on, and whether it is going */
typedef struct {
    u32 start, last, lastDrawn;
    int going, lastAlpha, shown;
} PlaceShow;
static PlaceShow sShow[2];

static int gcLook(const char* env) {
    const char* e = getenv(env);
    return e != NULL && e[0] != 0 && !(e[0] == '0' && e[1] == 0);
}

static void toRgba8(const unsigned char* rgba, int w, int h, u8* out) {
    int px, py;
    for (py = 0; py < h; py++) {
        for (px = 0; px < w; px++) {
            const unsigned char* p = rgba + ((size_t)py * (size_t)w + (size_t)px) * 4;
            u8* tile = out + ((size_t)(py / 4) * (size_t)(w / 4) + (size_t)(px / 4)) * 64;
            const int at = ((py & 3) * 4 + (px & 3)) * 2;
            tile[at] = p[3];
            tile[at + 1] = p[0];
            tile[32 + at] = p[1];
            tile[32 + at + 1] = p[2];
        }
    }
}

static int wdwReady(void) {
    if (sGeneration != portRemakeUiGeneration()) {
        sGeneration = portRemakeUiGeneration();
        if (sState == 1) {
            GXInvalidateTexAll();
        }
        sState = 0;
    }
    if (sState == 0) {
        const size_t bytes = (size_t)WDW_W * (size_t)WDW_H * 4;
        unsigned char* rgba = (unsigned char*)malloc(bytes);
        sState = -1;
        if (sMem == NULL) {
            sMem = malloc(bytes + 32);
            sTex = sMem != NULL ? (u8*)(((size_t)sMem + 31) & ~(size_t)31) : NULL;
        }
        if (rgba != NULL && sTex != NULL && portRemakeUiOwn("place_wdw", WDW_W, WDW_H, rgba)) {
            toRgba8(rgba, WDW_W, WDW_H, sTex);
            GXInitTexObj(&sObj, sTex, WDW_W, WDW_H, GX_TF_RGBA8, GX_CLAMP, GX_CLAMP, GX_FALSE);
            GXInitTexObjLOD(&sObj, GX_LINEAR, GX_LINEAR, 0.0f, 0.0f, 0.0f, GX_FALSE, GX_FALSE, GX_ANISO_1);
            sState = 1;
        }
        free(rgba);
    }
    return sState == 1;
}

static int placeLayout(void) {
    if (sLayState == 0) {
        const int pending = portRemakeLayoutNamesPending(); /* (read again once the names are known) */
        const PortRemakeLayout* l = portRemakeLayout(L_PLACE);
        f32 wx = 0, wy = 0, tx = 0, ty = 0, a0 = 0, a1 = 0, b0 = 0, b1 = 0, c0 = 0, c1 = 0, d0 = 0, d1 = 0;
        sLayState = pending ? 0 : -1;
        if (l != NULL && portRemakeLayoutBone(l, "#ha2253476d9702b51", &sLay.x, &sLay.y) &&
            portRemakeLayoutBone(l, "#h8c0206ad7b34c39f", &wx, &wy) && portRemakeLayoutBox(l, "#h8c0206ad7b34c39f", &a0, &b0, &a1, &b1) &&
            portRemakeLayoutBone(l, "#h4d9be7cada9369c3", &tx, &ty) && portRemakeLayoutBox(l, "#h4d9be7cada9369c3", &c0, &d0, &c1, &d1)) {
            sLay.wx = wx + (a0 + a1) / 2.0f - sLay.x;
            sLay.wy = wy + (b0 + b1) / 2.0f - sLay.y;
            sLay.ww = a1 - a0;
            sLay.wh = b1 - b0;
            sLay.tx = tx + (c0 + c1) / 2.0f - sLay.x;
            sLay.ty = ty + (d0 + d1) / 2.0f - sLay.y;
            sLay.tw = c1 - c0;
            sLay.th = d1 - d0;
            sLay.inFrames = portRemakeLayoutAnimFrames(l, "#h13407dc30c5eb73e");
            sLay.outFrames = portRemakeLayoutAnimFrames(l, "#h03a4986dfad87a7f");
            sLay.fadeIn = portRemakeLayoutMatAnimFrames(l, "#h2b88ba03997a45b5");
            sLay.fadeOut = portRemakeLayoutMatAnimFrames(l, "#h821f391dd2326ffe");
            sLayState = sLay.ww > 0.0f && sLay.wh > 0.0f && sLay.tw > 0.0f ? 1 : -1;
        }
    }
    return sLayState == 1;
}

/* the banner root's place and scale in an animation at frame (its rest where the animation has none) */
static void placeAt(const char* anim, f32 frame, f32* x, f32* y, f32* sx, f32* sy) {
    const PortRemakeLayout* l = portRemakeLayout(L_PLACE);
    *x = sLay.x;
    *y = sLay.y;
    *sx = 1.0f;
    *sy = 1.0f;
    if (l != NULL) {
        portRemakeLayoutAnim(l, anim, "#ha2253476d9702b51", 7, frame, x);
        portRemakeLayoutAnim(l, anim, "#ha2253476d9702b51", 8, frame, y);
        portRemakeLayoutAnim(l, anim, "#ha2253476d9702b51", 0, frame, sx);
        portRemakeLayoutAnim(l, anim, "#ha2253476d9702b51", 1, frame, sy);
    }
}

/* the scroll's opacity in a material animation at frame (1 where it has none) */
static f32 placeOpacity(const char* anim, f32 frame) {
    const PortRemakeLayout* l = portRemakeLayout(L_PLACE);
    f32 o = 1.0f;
    if (l == NULL || !portRemakeLayoutMatAnim(l, anim, "#h9e76aa19e7234c53", "opacity", 0, frame, &o)) {
        o = 1.0f;
    }
    return o < 0.0f ? 0.0f : o > 1.0f ? 1.0f : o;
}

static void wdwState(GXTexObj* tex, u8 alpha) {
    GXSetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
    GXSetZCompLoc(GX_TRUE);
    GXSetAlphaCompare(GX_ALWAYS, 0, GX_AOP_AND, GX_ALWAYS, 0);
    GXSetZMode(GX_FALSE, GX_ALWAYS, GX_FALSE);
    GXSetFog(GX_FOG_NONE, 0.0f, 0.0f, 0.0f, 0.0f, (GXColor){0xFF, 0xFF, 0xFF, 0xFF});
    GXSetNumChans(0);
    GXSetNumTexGens(1);
    GXSetTexCoordGen2(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY, GX_FALSE, GX_PTIDENTITY);
    GXLoadTexObj(tex, GX_TEXMAP0);
    GXSetNumTevStages(1);
    GXSetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR_NULL);
    GXSetTevKColor(GX_KCOLOR0, (GXColor){0xFF, 0xFF, 0xFF, alpha});
    GXSetTevKColorSel(GX_TEVSTAGE0, GX_TEV_KCSEL_K0);
    GXSetTevKAlphaSel(GX_TEVSTAGE0, GX_TEV_KASEL_K0_A);
    GXSetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_TEXC);
    GXSetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_TEXA, GX_CA_KONST, GX_CA_ZERO);
    GXSetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
    GXSetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
    GXSetTevSwapMode(GX_TEVSTAGE0, GX_TEV_SWAP0, GX_TEV_SWAP0);
    GXLoadPosMtxImm(camGetPtr(CAMERA_2D)->view, 0);
    GXSetCurrentMtx(0);
    GXSetCullMode(GX_CULL_NONE);
    GXClearVtxDesc();
    GXSetVtxDesc(GX_VA_POS, GX_DIRECT);
    GXSetVtxDesc(GX_VA_TEX0, GX_DIRECT);
    GXSetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
    GXSetVtxAttrFmt(GX_VTXFMT0, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);
}

int portRemakeTelopDisp(int slot, const char* msg, int alpha, float rect[4]) {
    PlaceShow* s;
    const char* anim;
    const char* fade;
    f32 frame, px, py, sx, sy, halfW, cx, cy, w, h, op, scale, tw;
    u32 now;
    u16 width;
    Mtx m, ms;
    u8 a;
    if (slot < 0 || slot > 1 || msg == NULL || gp == NULL || gcLook("TTYD_REMAKE_GC_TELOP") || !placeLayout() ||
        !wdwReady()) {
        return 0;
    }
    s = &sShow[slot];
    now = (u32)gp->retraceCount;
    /* a new banner: not drawn for a few frames (each starts coming in); going once the game's alpha falls */
    if (!s->shown || portDrawnLapsed(now, s->last, s->lastDrawn, 3u)) {
        s->start = now;
        s->going = 0;
        s->lastAlpha = alpha;
    } else if (!s->going && alpha < s->lastAlpha) {
        s->start = now;
        s->going = 1;
    }
    s->shown = 1;
    s->last = now;
    s->lastDrawn = portDrawnCount();
    s->lastAlpha = alpha;
    frame = (f32)(now - s->start);
    if (!s->going) {
        anim = "#h13407dc30c5eb73e";
        fade = "#h2b88ba03997a45b5";
        if (frame > (f32)sLay.inFrames) {
            frame = (f32)sLay.inFrames;
        }
        op = sLay.fadeIn > 0 ? placeOpacity(fade, frame < (f32)sLay.fadeIn ? frame : (f32)sLay.fadeIn) : 1.0f;
    } else {
        anim = "#h03a4986dfad87a7f";
        fade = "#h821f391dd2326ffe";
        if (frame > (f32)sLay.outFrames) {
            frame = (f32)sLay.outFrames;
        }
        op = sLay.fadeOut > 0 ? placeOpacity(fade, frame < (f32)sLay.fadeOut ? frame : (f32)sLay.fadeOut) : 1.0f;
    }
    placeAt(anim, frame, &px, &py, &sx, &sy);

    /* the frame's half width in 2D units: the game's 304, wider with the widescreen HUD on a wide frame */
    halfW = 304.0f;
    if (gPortWideHud && portWidescreenWide()) {
        halfW = 240.0f * portWidescreenAspect();
    }
    /* the banner's root as far in from the frame's right edge as from the Switch's (960) */
    cx = halfW - (960.0f - px) * K + sLay.wx * sx * K;
    cy = py * K + sLay.wy * sy * K;
    w = sLay.ww * sx * K;
    h = sLay.wh * sy * K;
    a = (u8)(op * 255.0f + 0.5f);

    wdwState(&sObj, a);
    GXBegin(GX_QUADS, GX_VTXFMT0, 4);
    GXPosition3f32(cx - w / 2.0f, cy + h / 2.0f, 0.0f);
    GXTexCoord2f32(0.0f, 0.0f);
    GXPosition3f32(cx - w / 2.0f, cy - h / 2.0f, 0.0f);
    GXTexCoord2f32(0.0f, 1.0f);
    GXPosition3f32(cx + w / 2.0f, cy - h / 2.0f, 0.0f);
    GXTexCoord2f32(1.0f, 1.0f);
    GXPosition3f32(cx + w / 2.0f, cy + h / 2.0f, 0.0f);
    GXTexCoord2f32(1.0f, 0.0f);
    GXEnd();
    if (rect != NULL) {
        rect[0] = cx - w / 2.0f;
        rect[1] = cy - h / 2.0f;
        rect[2] = cx + w / 2.0f;
        rect[3] = cy + h / 2.0f;
    }

    /* the name on its box (the game's letters, 24 a line at 1: their top is the line's top) */
    width = FontGetMessageWidth(msg);
    tw = sLay.tw * sx * K;
    scale = sLay.th * sy * K * TXT_FILL / 24.0f;
    if (width > 0 && scale * (f32)width > tw) {
        scale = tw / (f32)width;
    }
    cx = halfW - (960.0f - px) * K + sLay.tx * sx * K;
    cy = py * K + sLay.ty * sy * K;
    FontDrawStart();
    FontDrawEdge(); /* (white letters with the font's dark edge, read on the paper as the remake's are) */
    FontDrawColor((GXColor){0xFF, 0xFF, 0xFF, a});
    PSMTXTrans(m, cx - scale * (f32)width / 2.0f, cy + scale * 12.0f, 0.0f);
    PSMTXScale(ms, scale, scale, 1.0f);
    PSMTXConcat(m, ms, m);
    FontDrawStringMtx(m, msg);
    FontDrawEdgeOff();
    return 1;
}

/* ---- the small place sign (portRemakeSignDisp) ------------------------------------------------------------------ */

#define L_SIGN "ui/cmn/#h2f78571e3469f9f8.bfres.zst"
/* (the sheet's bone, at the layout's lower right: its picture is named apart, place_names.cpp) */
#define SIGN_ROOT "#hc1a4e2a7a8e20d58"
#define SIGN_TEXT "#h4d9be7cada9369c3"
#define SIGN_MATERIAL "#hc8c56ad8e65e840c"
#define SIGN_TEXT_MATERIAL "#h3cb7228af2d1d4bf"

static PlaceLayout sSignLay;
static f32 sSignTextAt; /* the text's bone from the sheet's, at rest (its slide goes by it) */
static int sSignLayState; /* 0 not read, 1 ready, -1 none */
static u8* sSignTex;
static GXTexObj sSignObj;
static int sSignTexState;

static int signLayout(void) {
    if (sSignLayState == 0) {
        const int pending = portRemakeLayoutNamesPending();
        const PortRemakeLayout* l = portRemakeLayout(L_SIGN);
        f32 wx = 0, wy = 0, tx = 0, ty = 0, a0 = 0, a1 = 0, b0 = 0, b1 = 0, c0 = 0, c1 = 0, d0 = 0, d1 = 0;
        sSignLayState = pending ? 0 : -1;
        if (l != NULL && portRemakeLayoutBone(l, SIGN_ROOT, &sSignLay.x, &sSignLay.y) &&
            portRemakeLayoutBone(l, SIGN_ROOT, &wx, &wy) && portRemakeLayoutBox(l, SIGN_ROOT, &a0, &b0, &a1, &b1) &&
            portRemakeLayoutBone(l, SIGN_TEXT, &tx, &ty) && portRemakeLayoutBox(l, SIGN_TEXT, &c0, &d0, &c1, &d1)) {
            sSignLay.wx = wx + (a0 + a1) / 2.0f - sSignLay.x;
            sSignLay.wy = wy + (b0 + b1) / 2.0f - sSignLay.y;
            sSignLay.ww = a1 - a0;
            sSignLay.wh = b1 - b0;
            sSignLay.tx = tx + (c0 + c1) / 2.0f - sSignLay.x;
            sSignLay.ty = ty + (d0 + d1) / 2.0f - sSignLay.y;
            sSignTextAt = tx - sSignLay.x;
            sSignLay.tw = c1 - c0;
            sSignLay.th = d1 - d0;
            sSignLay.inFrames = portRemakeLayoutAnimFrames(l, "#h225549b50989477e");
            sSignLay.outFrames = portRemakeLayoutAnimFrames(l, "#hce8be49f2a2c70bf");
            sSignLayState = sSignLay.ww > 0.0f && sSignLay.wh > 0.0f && sSignLay.tw > 0.0f ? 1 : -1;
            if (sSignLayState == 1) {
                printf("[place] sign layout: at %.0f %.0f, %.0f x %.0f, text %.0f x %.0f, in %d out %d\n", sSignLay.x,
                       sSignLay.y, sSignLay.ww, sSignLay.wh, sSignLay.tw, sSignLay.th, sSignLay.inFrames,
                       sSignLay.outFrames);
                fflush(stdout);
            }
        }
    }
    return sSignLayState == 1;
}

static int signTexture(void) {
    if (sSignTexState == 0) {
        int w = 0, h = 0, y;
        const unsigned char* rgba = portPlaceSignPicture(&w, &h);
        if (rgba != NULL && w > 0 && h > 0 && w <= 2048 && h <= 512) {
            const int tw = (w + 3) & ~3, th = (h + 3) & ~3;
            unsigned char* padded = (unsigned char*)calloc((size_t)tw * (size_t)th, 4);
            void* mem = malloc((size_t)tw * (size_t)th * 4 + 32);
            sSignTexState = -1;
            if (padded != NULL && mem != NULL) {
                for (y = 0; y < h; y++) {
                    memcpy(padded + (size_t)y * (size_t)tw * 4, rgba + (size_t)y * (size_t)w * 4, (size_t)w * 4);
                }
                sSignTex = (u8*)(((size_t)mem + 31) & ~(size_t)31); /* (kept for the run) */
                toRgba8(padded, tw, th, sSignTex);
                GXInitTexObj(&sSignObj, sSignTex, (u16)tw, (u16)th, GX_TF_RGBA8, GX_CLAMP, GX_CLAMP, GX_FALSE);
                GXInitTexObjLOD(&sSignObj, GX_LINEAR, GX_LINEAR, 0.0f, 0.0f, 0.0f, GX_FALSE, GX_FALSE, GX_ANISO_1);
                sSignTexState = 1;
            } else {
                free(mem);
            }
            free(padded);
        }
    }
    return sSignTexState == 1;
}

int portRemakeSignDisp(const char* msg, int going, float age, float maxTop) {
    const PortRemakeLayout* l;
    const char* anim = going ? "#hce8be49f2a2c70bf" : "#h225549b50989477e";
    f32 px, py, op = 1.0f, textOp = 1.0f, textX, side, anchor, halfW, cx, cy, w, h, scale, tw, lift, frames, top;
    f32 diffuse[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    u16 width;
    Mtx m, ms;
    u8 a;
    if (msg == NULL || gp == NULL || gcLook("TTYD_REMAKE_GC_TELOP") || !signLayout() || !signTexture()) {
        return 0;
    }
    l = portRemakeLayout(L_SIGN);
    frames = (f32)(going ? sSignLay.outFrames : sSignLay.inFrames);
    if (age > frames) {
        age = frames > 0.0f ? frames : 0.0f;
    }
    /* the sheet and the name fade by their materials; the name slides in along the sheet */
    px = sSignLay.x;
    py = sSignLay.y;
    textX = sSignTextAt;
    portRemakeLayoutAnim(l, anim, SIGN_TEXT, 7, age, &textX);
    if (!portRemakeLayoutMatAnim(l, anim, SIGN_MATERIAL, "opacity", 0, age, &op)) {
        op = 1.0f;
    }
    if (!portRemakeLayoutMatAnim(l, anim, SIGN_TEXT_MATERIAL, "opacity", 0, age, &textOp)) {
        textOp = op;
    }
    op = op < 0.0f ? 0.0f : op > 1.0f ? 1.0f : op;
    textOp = textOp < 0.0f ? 0.0f : textOp > 1.0f ? 1.0f : textOp;
    (void)portRemakeLayoutParam(l, SIGN_MATERIAL, "diffuse", diffuse, 3);
    halfW = 304.0f;
    if (gPortWideHud && portWidescreenWide()) {
        halfW = 240.0f * portWidescreenAspect();
    }
    /* as far in from the frame's edge it rests nearest as from the Switch's (960) */
    side = sSignLay.x + sSignLay.wx >= 0.0f ? 1.0f : -1.0f;
    anchor = side * (halfW - 960.0f * K);
    cx = anchor + (px + sSignLay.wx) * K;
    cy = (py + sSignLay.wy) * K;
    w = sSignLay.ww * K;
    h = sSignLay.wh * K;
    /* under the HUD's rows (the bar may be out with it) */
    top = (sSignLay.y + sSignLay.wy) * K + sSignLay.wh * K / 2.0f;
    lift = top > maxTop ? maxTop - top : 0.0f;
    cy += lift;
    a = (u8)(op * 255.0f + 0.5f);

    wdwState(&sSignObj, a);
    GXSetTevKColor(GX_KCOLOR0, (GXColor){(u8)(diffuse[0] * 255.0f), (u8)(diffuse[1] * 255.0f),
                                          (u8)(diffuse[2] * 255.0f), a});
    GXSetTevKColorSel(GX_TEVSTAGE0, GX_TEV_KCSEL_K0);
    GXSetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_TEXC, GX_CC_KONST, GX_CC_ZERO);
    GXBegin(GX_QUADS, GX_VTXFMT0, 4);
    GXPosition3f32(cx - w / 2.0f, cy + h / 2.0f, 0.0f);
    GXTexCoord2f32(0.0f, 0.0f);
    GXPosition3f32(cx - w / 2.0f, cy - h / 2.0f, 0.0f);
    GXTexCoord2f32(0.0f, 1.0f);
    GXPosition3f32(cx + w / 2.0f, cy - h / 2.0f, 0.0f);
    GXTexCoord2f32(1.0f, 1.0f);
    GXPosition3f32(cx + w / 2.0f, cy + h / 2.0f, 0.0f);
    GXTexCoord2f32(1.0f, 0.0f);
    GXEnd();

    width = FontGetMessageWidth(msg);
    tw = sSignLay.tw * K;
    scale = sSignLay.th * K * TXT_FILL / 24.0f;
    if (width > 0 && scale * (f32)width > tw) {
        scale = tw / (f32)width;
    }
    cx = anchor + (px + sSignLay.tx + textX - sSignTextAt) * K;
    cy = (py + sSignLay.ty) * K + lift;
    FontDrawStart();
    FontDrawEdge();
    FontDrawColor((GXColor){0xFF, 0xFF, 0xFF, (u8)(textOp * 255.0f + 0.5f)});
    PSMTXTrans(m, cx - scale * (f32)width / 2.0f, cy + scale * 12.0f, 0.0f);
    PSMTXScale(ms, scale, scale, 1.0f);
    PSMTXConcat(m, ms, m);
    FontDrawStringMtx(m, msg);
    FontDrawEdgeOff();
    return 1;
}
