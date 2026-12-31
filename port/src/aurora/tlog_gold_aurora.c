/* Defeat counts on the Tattle Log's pages (port/include/port/tlog_ledger.h): the count beside a Tattle card's picture
 * and under a book page's lines, and the gold frame at PORT_TLOG_GOLD. The gold frame is the card's own picture
 * frame (w/<lang>/win.tpl's 0x37, the disc's), its border alone drawn again through a gold ramp: the texture's light
 * to gold, its dark lines to a deep bronze, as Paper Cut's other gold (map_edits.h's gold pipe) recolours the disc's
 * pictures. Nothing is drawn from scratch. Draw-only: the game's random numbers are put back after the font. */
#include "port/tlog_ledger.h"
#include "port/pm64_enemy.h"
#include "port/platform.h"
#include "port/tattle_view.h"
#include "port/text_fit.h"
#include "port/tr.h"
#include "battle/battle.h"
#include "battle/battle_unit.h"
#include "driver/camdrv.h"
#include "manager/filemgr.h"
#include "manager/fontmgr.h"
#include "mario/mariost.h"
#include "sdk/texPalette.h"
#include "win/win_main.h"
#include <dolphin/gx.h>
#include <stdio.h>
#include <string.h>

/* the frame's border in its own texels (as tattle_view_aurora.c's model viewer cuts it) */
static void border(f32* l, f32* t, f32* r, f32* b) {
    portTattleViewBorder(l, t, r, b);
}

/* the frame texture's border, its top-left at (x1, y1) (2D units, y up), qw x qh, insets l t r b, through the gold
   ramp at alpha */
static void goldBorder(TEXPalette* tpl, f32 x1, f32 y1, f32 qw, f32 qh, f32 l, f32 t, f32 r, f32 b, u8 alpha) {
    GXTexObj tex;
    f32 xs[4], ys[4], us[4], vs[4];
    s32 row, col;
    if (tpl == NULL || qw <= 0.0f || qh <= 0.0f) {
        return;
    }
    TEXGetGXTexObjFromPalette(tpl, &tex, 0x37);
    GXInitTexObjLOD(&tex, GX_LINEAR, GX_LINEAR, 0.0f, 0.0f, 0.0f, GX_FALSE, GX_FALSE, GX_ANISO_1);
    GXLoadTexObj(&tex, GX_TEXMAP0);
    GXSetNumTexGens(1);
    GXSetTexCoordGen2(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY, GX_FALSE, GX_PTIDENTITY);
    GXSetNumChans(0);
    GXSetNumIndStages(0);
    GXSetNumTevStages(1);
    GXSetTevDirect(GX_TEVSTAGE0);
    GXSetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR_NULL);
    GXSetTevSwapMode(GX_TEVSTAGE0, GX_TEV_SWAP0, GX_TEV_SWAP0);
    /* the ramp: bronze where the texture is dark, gold where it is light (each channel by its own lightness) */
    GXSetTevColor(GX_TEVREG0, (GXColor){0xFF, 0xD8, 0x5C, 0xFF});
    GXSetTevColor(GX_TEVREG1, (GXColor){0x6E, 0x44, 0x0C, alpha});
    GXSetTevColorIn(GX_TEVSTAGE0, GX_CC_C1, GX_CC_C0, GX_CC_TEXC, GX_CC_ZERO);
    GXSetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_TEXA, GX_CA_A1, GX_CA_ZERO);
    GXSetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
    GXSetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
    GXSetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
    GXSetAlphaCompare(GX_ALWAYS, 0, GX_AOP_AND, GX_ALWAYS, 0);
    GXSetZMode(GX_FALSE, GX_ALWAYS, GX_FALSE);
    GXSetFog(GX_FOG_NONE, 0.0f, 0.0f, 0.0f, 0.0f, (GXColor){0xFF, 0xFF, 0xFF, 0xFF});
    GXSetCullMode(GX_CULL_NONE);
    GXLoadPosMtxImm(camGetPtr(CAMERA_2D)->view, 0);
    GXSetCurrentMtx(0);
    GXClearVtxDesc();
    GXSetVtxDesc(GX_VA_POS, GX_DIRECT);
    GXSetVtxDesc(GX_VA_TEX0, GX_DIRECT);
    GXSetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
    GXSetVtxAttrFmt(GX_VTXFMT0, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);
    xs[0] = x1, xs[1] = x1 + l, xs[2] = x1 + qw - r, xs[3] = x1 + qw;
    ys[0] = y1, ys[1] = y1 - t, ys[2] = y1 - qh + b, ys[3] = y1 - qh;
    us[0] = 0.0f, us[1] = l / qw, us[2] = 1.0f - r / qw, us[3] = 1.0f;
    vs[0] = 0.0f, vs[1] = t / qh, vs[2] = 1.0f - b / qh, vs[3] = 1.0f;
    /* the eight pieces round the inside (the picture, or the page, stays as it is) */
    GXBegin(GX_QUADS, GX_VTXFMT0, 32);
    for (row = 0; row < 3; row++) {
        for (col = 0; col < 3; col++) {
            if (row == 1 && col == 1) {
                continue;
            }
            GXPosition3f32(xs[col], ys[row], 0.0f);
            GXTexCoord2f32(us[col], vs[row]);
            GXPosition3f32(xs[col], ys[row + 1], 0.0f);
            GXTexCoord2f32(us[col], vs[row + 1]);
            GXPosition3f32(xs[col + 1], ys[row + 1], 0.0f);
            GXTexCoord2f32(us[col + 1], vs[row + 1]);
            GXPosition3f32(xs[col + 1], ys[row], 0.0f);
            GXTexCoord2f32(us[col + 1], vs[row]);
        }
    }
    GXEnd();
}

/* tests: each page's count said once as it shows ("[tlog] page <key>: <n>[ gold]"). The last few pages are
   remembered, not only the last: a screen that draws two pages each frame (the card games' Tattle pictures)
   said them by turns every frame */
static void said(const char* key, int n) {
    enum { kKept = 8 };
    static char sKey[kKept][80];
    static int sN[kKept] = {-1, -1, -1, -1, -1, -1, -1, -1};
    static int sNext;
    int i;
    for (i = 0; i < kKept; i++) {
        if (sN[i] == n && strcmp(sKey[i], key) == 0) {
            return;
        }
    }
    snprintf(sKey[sNext], sizeof(sKey[sNext]), "%s", key);
    sN[sNext] = n;
    sNext = (sNext + 1) % kKept;
    printf("[tlog] page %s: %d%s\n", key, n, n >= PORT_TLOG_GOLD ? " gold" : "");
    fflush(stdout);
}

/* the battle unit a Tattle card of kind is of: the move's target first, as the PM64 card's picture picks it */
static const BattleUnit* cardUnit(int kind) {
    BattleWork* wp = _battleWorkPointer;
    int i;
    if (wp == NULL || gp == NULL || !gp->inBattle) {
        return NULL;
    }
    if (wp->weaponTargets.numTargets > 0 && wp->weaponTargets.currentTarget >= 0 &&
        wp->weaponTargets.currentTarget < wp->weaponTargets.numTargets) {
        const int t = wp->weaponTargets.targetIndices[(int)wp->weaponTargets.currentTarget];
        const BattleUnit* u;
        if (t >= 0 && t < (int)(sizeof(wp->weaponTargets.targets) / sizeof(wp->weaponTargets.targets[0])) &&
            (u = BattleGetUnitPtr(wp, wp->weaponTargets.targets[t].unitIdx)) != NULL && (int)u->currentKind == kind) {
            return u;
        }
    }
    for (i = 0; i < BATTLE_UNIT_MAX; i++) {
        const BattleUnit* u = BattleGetUnitPtr(wp, i);
        if (u != NULL && (int)u->currentKind == kind) {
            return u;
        }
    }
    return NULL;
}

/* the word over a card's count: the Tattle Log page's "Defeated: %d" up to its number, a count of foes in every language
   (the results card's "Defeated" is a lost fight) */
static const char* countWord(char* out, size_t size) {
    char* end;
    snprintf(out, size, "%s", portTrGame("Defeated: %d"));
    if ((end = strstr(out, "%d")) == NULL) {
        end = out + strlen(out);
    }
    for (;;) {
        if (end > out + 1 && (u8)end[-2] == 0x81 && ((u8)end[-1] == 0x40 || (u8)end[-1] == 0x46)) {
            end -= 2; /* (the game's wide space and colon) */
        } else if (end > out && (end[-1] == ' ' || end[-1] == ':')) {
            end--;
        } else {
            break;
        }
    }
    *end = '\0';
    return out;
}

void portTlogCardDisp(int kind, float x, float y, int alpha, void* tpl) {
    const u32 seed = portRandState();
    const BattleUnit* u;
    char key[80], num[16], word[64];
    const char* label;
    f32 l, t, r, b, w, sx;
    int n;
    if (!portTlogCountsOn()) {
        return;
    }
    /* the page: in battle, the foe tattled (a Paper Mario 64 enemy, a Star Haven boss: its own page's); in the
       Journal, the Thousand-Year Door's log's kind */
    if ((u = cardUnit(kind)) == NULL || portTlogUnitKey(u, key, (int)sizeof(key)) != 1) {
        snprintf(key, sizeof(key), "t%d", kind);
    }
    n = portTlogCount(key);
    said(key, n);
    if (n >= PORT_TLOG_GOLD) {
        border(&l, &t, &r, &b);
        goldBorder((TEXPalette*)tpl, 32.0f + x, y - 8.0f, 216.0f, 160.0f, l, t, r, b,
                   (u8)(alpha < 0 ? 0 : alpha > 255 ? 255 : alpha));
    }
    /* right of the picture, on the card's margin (x + 252 .. x + 322): "Defeated" over the count */
    label = countWord(word, sizeof(word));
    w = 0.5f * (f32)FontGetMessageWidth(label);
    sx = w > 64.0f ? 0.5f * 64.0f / w : 0.5f;
    winFontInit();
    winFontSet((Vec){x + 288.0f - (f32)FontGetMessageWidth(label) * sx / 2.0f, y - 112.0f, 0.0f},
               (Vec){sx, portTextFitHeight(sx, 0.5f), portTextFitHeight(sx, 0.5f)}, (GXColor){0x40, 0x34, 0x2C, 0xFF},
               "%s", label);
    snprintf(num, sizeof(num), "%d", n);
    w = 0.9f * (f32)FontGetMessageWidth(num);
    winFontSet((Vec){x + 288.0f - w / 2.0f, y - 128.0f, 0.0f}, (Vec){0.9f, 0.9f, 0.9f},
               n >= PORT_TLOG_GOLD ? (GXColor){0x9A, 0x66, 0x00, 0xFF} : (GXColor){0x00, 0x00, 0x00, 0xFF}, "%s",
               num);
    portRandSetState(seed);
}

void portTlogPageFrame(struct WindowWork* wp, const char* key, float x, float top, float w, float h) {
    f32 l, t, r, b;
    int n;
    if (!portTlogCountsOn() || key == NULL || wp == NULL || wp->res == NULL) {
        return;
    }
    n = portTlogCount(key);
    said(key, n);
    if (n < PORT_TLOG_GOLD) {
        return;
    }
    /* (the border as thick on the page as on the card: its texels at the card's scale) */
    border(&l, &t, &r, &b);
    goldBorder(*(TEXPalette**)wp->res->data, x, top, w, h, l, t, r, b, 0xFF);
}

const char* portTlogPageLine(const char* key, char* out, int size) {
    if (!portTlogCountsOn() || key == NULL || out == NULL || size <= 0) {
        return NULL;
    }
    snprintf(out, (size_t)size, portTrGame("Defeated: %d"), portTlogCount(key));
    return out;
}

const char* portTlogPm64PageKey(int page, char* out, int size) {
    const int enemies = portPm64EnemyCount(), newcomers = portPm64NewcomerCount();
    if (out == NULL || size <= 0 || page < 0) {
        return NULL;
    }
    if (page < enemies) {
        const Pm64EnemyInfo* e = portPm64EnemyInfo(page);
        if (e == NULL) {
            return NULL;
        }
        snprintf(out, (size_t)size, "p:%s", e->english);
        return out;
    }
    if (page < enemies + newcomers) {
        snprintf(out, (size_t)size, "p:%s", portPm64NewcomerEnglish(page - enemies));
        return out;
    }
    return portPm64BossEntryKey(page - enemies - newcomers, out, size);
}
