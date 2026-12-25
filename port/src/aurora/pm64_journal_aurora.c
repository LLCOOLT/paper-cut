/* The Journal's Paper Mario 64 Tattle Log (port/include/port/pm64_media.h): with a ROM linked, an entry after
 * Records with a book as the Tattle log's, a spread an enemy: on the left its sprite from the ROM, playing its
 * idle, its name, number, HP and the enemy it fights as; on the right its Tattle from the ROM. Enemies not met
 * yet in battle (port/pm64_enemy.h: portPm64EnemySeen) are "?" and say so. L and R (or the stick) turn the
 * pages, B goes back.
 *
 * Draw-only, keeps the game's random numbers as they were (the font takes two a letter). Not in a replay
 * (the Journal's entries are the same on both sides, as Records'). Also the 2D draws of ROM pictures the
 * other PM64 pages use (portPm64Quad2D, portPm64AnimDraw2D). */
#include "port/ui_kit.h"
#include "port/calm.h"
#include "port/text_fit.h"
#include "port/text_scale.h"
#include "port/pause_settings.h"
#include "port/platform.h"
#include "port/party.h"
#include "port/pm64.h"
#include "port/pm64_enemy.h"
#include "port/pm64_foes.h"
#include "port/pm64_media.h"
#include "port/replay.h"
#include "port/tlog_ledger.h" /* Defeat counts */
#include "port/tr.h"
#include "system.h"
#include "driver/camdrv.h"
#include "icon_ids.h"
#include "manager/fontmgr.h"
#include "mario/mariost.h"
#include "pmario_sound.h"
#include "win/win_main.h"
#include <demo/DEMOPad.h>
#include <dolphin/gx.h>
#include <dolphin/mtx.h>
#include <dolphin/pad.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BOOK_DX (-170.0f)
#define BOOK_DY 130.0f
static const float kPageX[2] = {20.0f, 250.0f};
#define PAGE_W 186.0f
#define LINES 11
/* (Large text and a phone's floor, port/include/port/text_scale.h: the Tattle and the name grow (a long Tattle
   still shrinks to fit its page); the short lines under the sprite and the count box to 1.3, where they end
   on the page) */
#define GROW portUiPageGrow()
#define SHORT_GROW (GROW < 1.3f ? GROW : 1.3f)

static int sOpen, sAt;
static int sPart, sParts, sPartOf = -1; /* the Tattle's part on the page (C-stick), how many, of which page */

/* the pages: the enemies, the newcomers with no enemy page (port/pm64_enemy.h: portPm64Newcomer*: Groove Guy,
   Clubba, Duplighost...), then each PM64 boss its own (port/pm64_foes.h: portPm64BossEntry*) */
static int pages(void) {
    return portPm64EnemyCount() + portPm64NewcomerCount() + portPm64BossEntryCount();
}
/* the page's picture: its idle row, under it a boss's vine's segments, over it a boss's other rows (its face and arms) */
#define PICTURE_ROWS 28
static Pm64Anim sAnim[PICTURE_ROWS];
static float sLift[PICTURE_ROWS]; /* each row's feet over the picture's, sprite pixels */
static int sRows;
static float sPicX, sPicY, sPicScale; /* fitted into its room: sprite pixels added, then the scale */
static float sPicBox[4]; /* its box in the room: x about the middle, y over FEET */
static int sAnimOf = -1;
static unsigned sAnimGen, sAnimFrame;

/* the picture's room on the left page: its feet at FEET under the book's top, no taller than ROOM_H, no wider than
   ROOM_W (the name above it, the short lines below: as tattle_sisters_aurora.c's); PIC_SCALE where it fits */
#define FEET 150.0f
#define ROOM_H 104.0f
#define ROOM_W 166.0f
#define PIC_SCALE 1.5f

/* --- 2D draws ------------------------------------------------------------------- */

void portPm64Quad2D(const void* tex, int texW, int texH, float u, float v, float x, float y, float w, float h,
                    unsigned rgba) {
    GXTexObj obj;
    Mtx m;
    const GXColor c = {(u8)(rgba >> 24), (u8)(rgba >> 16), (u8)(rgba >> 8), (u8)rgba};
    if (tex == NULL || texW <= 0 || texH <= 0) {
        return;
    }
    GXInitTexObj(&obj, (void*)tex, (u16)texW, (u16)texH, GX_TF_RGBA8, GX_CLAMP, GX_CLAMP, GX_FALSE);
    GXInitTexObjLOD(&obj, GX_NEAR, GX_NEAR, 0.0f, 0.0f, 0.0f, GX_FALSE, GX_FALSE, GX_ANISO_1);
    GXSetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_INVSRCALPHA, GX_LO_CLEAR);
    GXSetZCompLoc(GX_TRUE);
    GXSetAlphaCompare(GX_GREATER, 8, GX_AOP_AND, GX_ALWAYS, 0);
    GXSetZMode(GX_FALSE, GX_ALWAYS, GX_FALSE);
    GXSetFog(GX_FOG_NONE, 0.0f, 0.0f, 0.0f, 0.0f, (GXColor){0xFF, 0xFF, 0xFF, 0xFF});
    GXSetNumChans(0);
    GXSetNumIndStages(0);
    GXSetNumTevStages(1);
    GXSetTevDirect(GX_TEVSTAGE0);
    GXSetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR_NULL);
    GXSetTevColor(GX_TEVREG0, c);
    GXSetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
    GXSetTevAlphaOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
    GXSetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_TEXC, GX_CC_C0, GX_CC_ZERO);
    GXSetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_TEXA, GX_CA_A0, GX_CA_ZERO);
    GXSetTevSwapMode(GX_TEVSTAGE0, GX_TEV_SWAP0, GX_TEV_SWAP0);
    PSMTXTrans(m, x, y, 0.0f);
    PSMTXConcat(camGetPtr(CAMERA_2D)->view, m, m);
    GXLoadPosMtxImm(m, 0);
    GXSetCurrentMtx(0);
    GXSetCullMode(GX_CULL_NONE);
    GXClearVtxDesc();
    GXSetVtxDesc(GX_VA_POS, GX_DIRECT);
    GXSetVtxDesc(GX_VA_TEX0, GX_DIRECT);
    GXSetVtxAttrFmt(GX_VTXFMT0, GX_VA_POS, GX_POS_XYZ, GX_F32, 0);
    GXSetVtxAttrFmt(GX_VTXFMT0, GX_VA_TEX0, GX_TEX_ST, GX_F32, 0);
    GXLoadTexObj(&obj, GX_TEXMAP0);
    GXSetNumTexGens(1);
    GXSetTexCoordGen2(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY, GX_FALSE, GX_PTIDENTITY);
    GXBegin(GX_QUADS, GX_VTXFMT0, 4);
    GXPosition3f32(-w / 2, h / 2, 0.0f);
    GXTexCoord2f32(0.0f, 0.0f);
    GXPosition3f32(-w / 2, -h / 2, 0.0f);
    GXTexCoord2f32(0.0f, v);
    GXPosition3f32(w / 2, -h / 2, 0.0f);
    GXTexCoord2f32(u, v);
    GXPosition3f32(w / 2, h / 2, 0.0f);
    GXTexCoord2f32(u, 0.0f);
    GXEnd();
}

void portPm64AnimDraw2D(const Pm64Anim* a, int palette, float x, float y, float scale, unsigned rgba) {
    int i;
    if (a == NULL || a->sprite == NULL) {
        return;
    }
    for (i = 0; i < a->count; i++) {
        const Pm64Part* p = &a->part[i];
        const int pal = p->palette >= 0 ? p->palette : palette;
        const void* tex;
        int w, h, tw, th;
        if (p->raster < 0 || !portPm64SpriteRaster(a->sprite, p->raster, &w, &h, NULL) ||
            (tex = portPm64RasterTexture(a->sprite, p->raster, pal, &tw, &th)) == NULL) {
            continue;
        }
        /* (the part's place is from the feet, y up; the 2D camera's y is up too) */
        portPm64Quad2D(tex, tw, th, (float)w / (float)tw, (float)h / (float)th, x + p->x * scale,
                       y + (p->y + (float)h * p->sy / 2.0f) * scale, (float)w * p->sx * scale,
                       (float)h * p->sy * scale, rgba);
    }
}

/* a row's box as portPm64AnimDraw2D draws it (x0, y0, x1, y1: sprite pixels), joined to box (any: box holds one);
   1 when box holds one now */
static int boxJoin(const Pm64Anim* a, float lift, float box[4], int any) {
    int i;
    for (i = 0; a->sprite != NULL && i < a->count; i++) {
        const Pm64Part* p = &a->part[i];
        float hw, h2, mid, b[4];
        int w, h;
        if (p->raster < 0 || !portPm64SpriteRaster(a->sprite, p->raster, &w, &h, NULL) || w <= 0 || h <= 0) {
            continue;
        }
        hw = fabsf((float)w * p->sx) / 2.0f;
        h2 = fabsf((float)h * p->sy) / 2.0f;
        mid = p->y + (float)h * p->sy / 2.0f + lift;
        b[0] = p->x - hw, b[1] = mid - h2, b[2] = p->x + hw, b[3] = mid + h2;
        box[0] = any && box[0] < b[0] ? box[0] : b[0];
        box[1] = any && box[1] < b[1] ? box[1] : b[1];
        box[2] = any && box[2] > b[2] ? box[2] : b[2];
        box[3] = any && box[3] > b[3] ? box[3] : b[3];
        any = 1;
    }
    return any;
}

/* a new page's picture: its rows started, and its size and place so that it stays in its room as it plays (a Pokey
   covered its name, Tubba Blubba's heart's box ran off the page) */
static void pictureStart(const Pm64Sprite* sprite, int idle, int boss) {
    static Pm64Anim sTry;
    int over[2] = {-1, -1}, vineA = -1, vineB = -1, i, t, any = 0;
    float vine = 0.0f, at = 0.0f, box[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    sRows = 0;
    if (boss >= 0) {
        portPm64BossEntryRows(boss, over, &vineA, &vineB, &vine);
    }
    for (i = 0; vineA >= 0 && at < vine && sRows < PICTURE_ROWS - 3; i++) {
        float b[4];
        portPm64AnimStart(&sAnim[sRows], sprite, (i & 1) ? vineB : vineA);
        if (!boxJoin(&sAnim[sRows], 0.0f, b, 0) || b[3] - b[1] < 1.0f) {
            break;
        }
        sLift[sRows++] = at - b[1];
        at += (b[3] - b[1]) * 0.55f; /* (a segment fills about half its frame: a frame apart, the vine hung in bits) */
    }
    portPm64AnimStart(&sAnim[sRows], sprite, idle);
    sLift[sRows++] = vine;
    for (i = 0; i < 2; i++) {
        if (over[i] >= 0) {
            portPm64AnimStart(&sAnim[sRows], sprite, over[i]);
            sLift[sRows++] = vine;
        }
    }
    for (i = 0; i < sRows; i++) {
        sTry = sAnim[i];
        for (t = 0; t < 240; t += 2) { /* (four seconds of it) */
            any = boxJoin(&sTry, sLift[i], box, any);
            portPm64AnimStep(&sTry, 2.0f);
        }
    }
    sPicScale = PIC_SCALE;
    sPicX = sPicY = 0.0f;
    if (any) {
        const float w = box[2] - box[0];
        /* (one that floats keeps its height over the ground; one drawn below its own feet is set down on it) */
        const float h = box[1] < 0.0f ? box[3] - box[1] : box[3];
        if (w * sPicScale > ROOM_W) {
            sPicScale = ROOM_W / w;
        }
        if (h * sPicScale > ROOM_H) {
            sPicScale = ROOM_H / h;
        }
        sPicY = box[1] < 0.0f ? -box[1] : 0.0f;
        if (box[0] * sPicScale < -ROOM_W / 2.0f || box[2] * sPicScale > ROOM_W / 2.0f || w * PIC_SCALE > ROOM_W / 2.0f) {
            sPicX = -(box[0] + box[2]) / 2.0f; /* (a big one in the middle of its room; a small one stands on its feet) */
        }
    }
    for (i = 0; i < 4; i++) {
        sPicBox[i] = (box[i] + ((i & 1) ? sPicY : sPicX)) * sPicScale;
    }
}

/* --- the entry ------------------------------------------------------------------ */

int portPm64JournalEntry(void) {
    return portPm64Linked() != PM64_NONE && !portReplayActive();
}

void portPm64JournalOpen(struct WindowWork* wp) {
    (void)wp;
    sOpen = 1;
    if (sAt >= pages()) {
        sAt = 0;
    }
}

static void help(WindowWork* wp) {
    static char sTag[48];
    snprintf(sTag, sizeof(sTag), "pc_menu_pm64_page_%d", sAt);
    winMsgEntry(wp, 0, sTag, NULL);
}

int portPm64JournalMain(struct WindowWork* wp) {
    const int n = pages();
    if (!sOpen) {
        portPm64JournalOpen(wp);
    }
    if (wp->buttonTrg & PAD_BUTTON_START) {
        sOpen = 0;
        return -2;
    }
    if (wp->buttonTrg & PAD_BUTTON_B) {
        psndSFXOn(SFX_NAME_WORD(0x20013));
        sOpen = 0;
        return -1;
    }
    if ((wp->buttonRep & PAD_TRIGGER_R) || (wp->dirRep & (DEMO_STICK_RIGHT | DEMO_STICK_DOWN))) {
        if (sAt + 1 < n) {
            sAt++;
            psndSFXOn(SFX_NAME_WORD(0x20035));
        }
    } else if ((wp->buttonRep & PAD_TRIGGER_L) || (wp->dirRep & (DEMO_STICK_LEFT | DEMO_STICK_UP))) {
        if (sAt > 0) {
            sAt--;
            psndSFXOn(SFX_NAME_WORD(0x20035));
        }
    }
    if (sParts > 1 && sPartOf == sAt) { /* (a long Tattle's parts: the C-stick, as the help box) */
        const u32 dir = keyGetDirTrg(0);
        const int to = (dir & DEMO_SUBSTICK_DOWN) ? sPart + 1 : (dir & DEMO_SUBSTICK_UP) ? sPart - 1 : sPart;
        if (to != sPart && to >= 0 && to < sParts) {
            sPart = to;
            psndSFXOn(SFX_NAME_WORD(0x20035));
        }
    }
    wp->helpTgtX = BOOK_DX - 112.0f; /* (on the picture at 4:3: at - 128 it hung half off the left edge) */
    wp->helpTgtY = BOOK_DY - 208.0f; /* (at the box's short count row: at the name its finger hid the first letter, u13_d) */
    help(wp);
    return 0;
}

/* --- drawing -------------------------------------------------------------------- */

static void textAt(f32 x, f32 y, f32 scale, f32 room, GXColor c, const char* text) {
    const f32 full = (f32)FontGetMessageWidth(text);
    const f32 sx = full * scale > room ? room / full : scale;
    winFontInit();
    winFontSet((Vec){x, y, 0.0f}, (Vec){sx, portTextFitHeight(sx, scale), portTextFitHeight(sx, scale)}, c, "%s", text);
}

static void centredText(f32 cx, f32 y, f32 scale, f32 room, GXColor c, const char* text) {
    const f32 full = (f32)FontGetMessageWidth(text);
    const f32 sx = full * scale > room ? room / full : scale;
    textAt(cx - full * sx / 2.0f, y, scale, room, c, text);
}

/* a sentence's first letter: a capital, an accented one too (the game's Latin-1), or Spanish's marks before one */
static int startsSentence(const char* s) {
    const unsigned char c = (unsigned char)*s;
    return (c >= 'A' && c <= 'Z') || (PORT_GAME_ID[3] != 'J' && ((c >= 0xC0 && c <= 0xDE) || c == 0xA1 || c == 0xBF));
}

/* a two-byte letter of the Japanese release's font starts here */
static int jpLetter(const char* s) {
    const unsigned char c = (unsigned char)*s;
    return PORT_GAME_ID[3] == 'J' && s[1] != '\0' && ((c >= 0x81 && c <= 0x9F) || (c >= 0xE0 && c <= 0xFC));
}

/* ... that no line starts with: closing marks and the long dash */
static int jpCloser(const char* s) {
    const unsigned v = (unsigned)(unsigned char)s[0] << 8 | (unsigned char)s[1];
    return v == 0x8141 || v == 0x8142 || v == 0x8144 || v == 0x8148 || v == 0x8149 || v == 0x815B || v == 0x816A ||
           v == 0x8176 || v == 0x8178;
}

static int sFrom, sTo; /* layout's rows drawn */
/* the text broken between words (Japanese: between any two letters) to fit width at scale, a line a row of 19 units at
 * 0.62 (rowH); its rows sFrom to sTo drawn when draw is set; all the rows it takes */
static int layout(f32 x, f32 y, f32 scale, f32 width, GXColor c, const char* text, int draw, int stats_rule) {
    char line[128], word[64];
    int n = 0, rows = 0, jp = 0, wasJp = 0;
    const char* s = text;
    const f32 rowH = 19.0f * scale / 0.62f;
    line[0] = '\0';
    while (*s != '\0') {
        int w = 0, stats = 0, space = 0;
        const char* sep;
        while (*s == ' ' || *s == '\n') {
            space |= *s == ' ';
            s++;
        }
        jp = jpLetter(s);
        if (jp) {
            do {
                word[w++] = *s++;
                word[w++] = *s++;
            } while (w + 3 < (int)sizeof(word) && jpLetter(s) && jpCloser(s));
            if (w == 2 && (unsigned char)word[0] == 0x81 && (unsigned char)word[1] == 0x40 && n == 0) {
                continue; /* (a full-width space starts no line) */
            }
        }
        while (!jp && *s != '\0' && *s != ' ' && *s != '\n' && !jpLetter(s) && w + 1 < (int)sizeof(word)) {
            word[w++] = *s++;
        }
        word[w] = '\0';
        if (w == 0) {
            break;
        }
        sep = n > 0 && (space || (!jp && !wasJp)) ? " " : "";
        wasJp = jp;
        /* the Tattle's stats box ends on a number ("Defense Power: 0") with no stop, its next box on a new
           line in the ROM: a stop and a line break there, not "Power: 0 The problem..." */
        /* (whatever lies between, two breaks or a space: Fuzzy's has no single newline there, u13_d) */
        const char* next = s;
        while (*next == ' ' || *next == '\n') {
            next++;
        }
        if (stats_rule && next != s && word[w - 1] >= '0' && word[w - 1] <= '9' && startsSentence(next) &&
            w + 2 < (int)sizeof(word)) {
            word[w++] = '.';
            word[w] = '\0';
            stats = 1;
        }
        if (stats) {
            char test[192];
            snprintf(test, sizeof(test), "%s%s%s", line, sep, word);
            if (n > 0 && (f32)FontGetMessageWidth(test) * scale > width) {
                if (draw && rows >= sFrom && rows < sTo) {
                    textAt(x, y - rowH * (f32)(rows - sFrom), scale, width, c, line);
                }
                rows++;
                snprintf(test, sizeof(test), "%s", word);
            }
            if (draw && rows >= sFrom && rows < sTo) {
                textAt(x, y - rowH * (f32)(rows - sFrom), scale, width, c, test);
            }
            rows++;
            line[0] = '\0';
            n = 0;
            continue;
        }
        {
            char test[192];
            snprintf(test, sizeof(test), "%s%s%s", line, sep, word);
            if (n > 0 && (f32)FontGetMessageWidth(test) * scale > width) {
                if (draw && rows >= sFrom && rows < sTo) {
                    textAt(x, y - rowH * (f32)(rows - sFrom), scale, width, c, line);
                }
                rows++;
                snprintf(line, sizeof(line), "%s", word);
            } else {
                snprintf(line, sizeof(line), "%s", test);
            }
            n = (int)strlen(line);
        }
    }
    if (n > 0) {
        if (draw && rows >= sFrom && rows < sTo) {
            textAt(x, y - rowH * (f32)(rows - sFrom), scale, width, c, line);
        }
        rows++;
    }
    return rows;
}

/* The text on a page: at scale, or smaller until it all fits the page's height (LINES rows at scale: a long
 * Tattle, the ROM's are several boxes long, whole rather than cut off); one too long even so (a German, French or
 * Spanish one, a boss's) in parts turned with the C-stick, as the help box's lines are. rom: a Tattle from the ROM,
 * whose stats box ends on a number (layout's stop and break there); our own lines keep "the Pit of 100 Trials" whole
 * (it broke as "Pit of 100." and "Trials" on a line of its own, the 12-18 report's picture) */
#define SMALLEST 0.42f
#define PARTS_AT 0.5f
static void wrappedAs(f32 x, f32 y, f32 scale, f32 width, GXColor c, const char* text, int rom) {
    const f32 height = 19.0f * (f32)LINES;
    f32 s = scale;
    int rows, fit;
    while ((rows = layout(x, y, s, width, c, text, 0, rom)) > 0 && (f32)rows * 19.0f * s / 0.62f > height &&
           s > SMALLEST) {
        s -= 0.02f;
    }
    if ((f32)rows * 19.0f * s / 0.62f > height) {
        s = scale < PARTS_AT ? scale : PARTS_AT;
        rows = layout(x, y, s, width, c, text, 0, rom);
    }
    fit = (int)(height / (19.0f * s / 0.62f));
    sParts = rows > fit ? (rows + fit - 1) / fit : 1;
    if (sPartOf != sAt || sPart >= sParts) {
        sPartOf = sAt;
        sPart = 0;
    }
    sFrom = sPart * fit;
    sTo = sParts > 1 ? sFrom + fit : rows;
    layout(x, y, s, width, c, text, 1, rom);
    if (sParts > 1) {
        /* the help box's marks (winmgr.c winMgrHelpDraw): the C-stick, and an arrow each way there is more, blinking;
           under the text's middle (the page's corner is the page button's) */
        const GXColor white = {0xFF, 0xFF, 0xFF, 0xFF};
        const f32 mx = x + width / 2.0f, my = y - height - 5.0f;
        winIconInit();
        winIconSet(ICON_070, (Vec){mx, my, 0.0f}, (Vec){0.45f, 0.45f, 0.45f}, white);
        if (portCalm() || (gp->retraceCount & 31) < 20) {
            if (sPart > 0) {
                winIconSet(ICON_1B5, (Vec){mx - 16.0f, my, 0.0f}, (Vec){0.45f, 0.45f, 0.45f}, white);
            }
            if (sPart + 1 < sParts) {
                winIconSet(ICON_1B6, (Vec){mx + 16.0f, my, 0.0f}, (Vec){0.45f, 0.45f, 0.45f}, white);
            }
        }
    }
}

static void wrapped(f32 x, f32 y, f32 scale, f32 width, GXColor c, const char* text) {
    wrappedAs(x, y, scale, width, c, text, 0);
}

/* tests ($TTYD_PM64_LOG): each page as it is first shown, its enemy and whether met, or the line saying where */
static void pageLog(const char* english, int seen, const char* text) {
    static int sLogged = -1;
    const char* log;
    if (sLogged == sAt || (log = getenv("TTYD_PM64_LOG")) == NULL || log[0] == '\0' || log[0] == '0') {
        return;
    }
    sLogged = sAt;
    printf("[pm64] journal page %d: %s, %s\n", sAt + 1, english, seen ? "met" : text);
    printf("[pm64] journal picture %d: %d rows, x %.0f to %.0f, y %.0f to %.0f at %.2f%s\n", sAt + 1, sRows, sPicBox[0],
           sPicBox[2], sPicBox[1], sPicBox[3], sPicScale,
           sPicBox[0] < -ROOM_W / 2.0f - 1.0f || sPicBox[2] > ROOM_W / 2.0f + 1.0f || sPicBox[1] < -1.0f ||
                   sPicBox[3] > ROOM_H + 1.0f
               ? " OUTSIDE its room"
               : "");
    fflush(stdout);
}

void portPm64JournalDisp(struct WindowWork* wp, float x, float y) {
    const GXColor black = {0x00, 0x00, 0x00, 0xFF};
    const GXColor white = {0xFF, 0xFF, 0xFF, 0xFF};
    const GXColor ink = {0x20, 0x18, 0x10, 0xFF};
    const GXColor head = {0x90, 0x28, 0x20, 0xFF};
    const f32 bx = x + BOOK_DX, by = y + BOOK_DY;
    const int enemies = portPm64EnemyCount(), newcomers = portPm64NewcomerCount(), n = pages();
    const u32 seed = portRandState();
    /* the page's enemy, or (past the enemies) a newcomer, or (past those) the boss with its own entry */
    const int fresh = sAt >= enemies && sAt < enemies + newcomers ? sAt - enemies : -1;
    const int boss = sAt >= enemies + newcomers ? sAt - enemies - newcomers : -1;
    const Pm64EnemyInfo* e = sAt < enemies ? portPm64EnemyInfo(sAt) : NULL;
    const int seen = e != NULL ? portPm64EnemySeen(sAt)
                     : fresh >= 0 ? portPm64NewcomerSeen(fresh)
                                  : portPm64BossEntryTattled(boss);
    int sprite = 0, palette = -1, idle = 0, hp = 0, shown = 0;
    char buf[PORT_PM64_TATTLE_MAX], name[64], key[96], line[64];
    int i, met = 0;
    winBookGX(wp, 1, bx, by);
    for (i = 0; i < enemies; i++) {
        met += portPm64EnemySeen(i);
    }
    for (i = 0; i < newcomers; i++) {
        met += portPm64NewcomerSeen(i);
    }
    for (i = 0; i < n - enemies - newcomers; i++) {
        met += portPm64BossEntryTattled(i);
    }
    if (e != NULL) {
        sprite = e->sprite;
        palette = e->palette;
        idle = e->idle;
        hp = e->hp;
        shown = 1;
    } else if (fresh >= 0 && portPm64StoryFoeLook(portPm64NewcomerEnglish(fresh), &sprite, &palette, &idle, &hp)) {
        shown = 1;
    } else if (boss >= 0 && portPm64BossEntryLook(boss, &sprite, &palette, &idle)) {
        hp = portPm64BossEntryHp(boss);
        shown = 1;
    }
    winKirinukiGX(wp, 0, bx - 110.0f, by - 160.0f, 100.0f, 70.0f * SHORT_GROW);
    centredText(bx - 60.0f, by - 166.0f, 0.7f * SHORT_GROW, 88.0f, black, portTrGame("Paper Mario"));
    snprintf(buf, sizeof(buf), portTrGame("%d met"), met);
    centredText(bx - 60.0f, by - 166.0f - 18.0f * SHORT_GROW, 0.6f * SHORT_GROW, 88.0f, black, buf);
    snprintf(buf, sizeof(buf), "%d/%d", sAt + 1, n);
    centredText(bx - 60.0f, by - 166.0f - 36.0f * SHORT_GROW, 0.65f * SHORT_GROW, 88.0f, black, buf);
    if (shown) {
        const f32 lx = bx + kPageX[0], rx = bx + kPageX[1];
        if (seen && boss >= 0) {
            portPm64BossEntryName(boss, name, (int)sizeof(name));
        } else if (seen && fresh >= 0) {
            portPm64NewcomerName(fresh, name, (int)sizeof(name));
        } else if (seen) {
            portPm64EnemyName(sAt, name, (int)sizeof(name));
        } else {
            snprintf(name, sizeof(name), "?");
        }
        {
            char drawn[sizeof(name)];
            portTextForGame(name, drawn, sizeof(drawn)); /* (a European ROM's UTF-8 in the game's letters) */
            centredText(lx + PAGE_W / 2.0f, by - 16.0f, 0.8f * GROW, PAGE_W, head, drawn);
        }
        /* the sprite, playing its idle (drawn dark when not met, as a silhouette) */
        if (sAnimOf != sAt || sAnimGen != portPm64Generation()) {
            sAnimOf = sAt;
            sAnimGen = portPm64Generation();
            sAnimFrame = gp->retraceCount;
            pictureStart(portPm64NpcSprite(sprite), idle, boss);
        } else if (sAnimFrame != gp->retraceCount) {
            const unsigned d = gp->retraceCount - sAnimFrame;
            for (i = 0; i < sRows; i++) {
                portPm64AnimStep(&sAnim[i], (float)(d > 4 ? 4 : d));
            }
            sAnimFrame = gp->retraceCount;
        }
        if (seen && portTlogPm64PageKey(sAt, key, (int)sizeof(key)) != NULL) {
            /* Defeat counts (port/include/port/tlog_ledger.h): at 100, the sprite's room in a gold frame */
            portTlogPageFrame(wp, key, lx + 6.0f, by - 26.0f, PAGE_W - 12.0f, 138.0f);
        }
        for (i = 0; i < sRows; i++) {
            portPm64AnimDraw2D(&sAnim[i], palette, lx + PAGE_W / 2.0f + sPicX * sPicScale,
                               by - FEET + (sPicY + sLift[i]) * sPicScale, sPicScale, seen ? 0xFFFFFFFFu : 0x302820FFu);
        }
        snprintf(buf, sizeof(buf), portTrGame("No. %d"), sAt + 1);
        textAt(lx, by - 166.0f, 0.62f * SHORT_GROW, PAGE_W, ink, buf);
        if (seen) {
            snprintf(buf, sizeof(buf), portTrGame("Max HP %d"), hp);
            textAt(lx, by - 166.0f - 19.0f * SHORT_GROW, 0.62f * SHORT_GROW, PAGE_W, ink, buf);
            if (portTlogPm64PageKey(sAt, key, (int)sizeof(key)) != NULL &&
                portTlogPageLine(key, line, (int)sizeof(line)) != NULL) {
                textAt(lx, by - 166.0f - 57.0f * SHORT_GROW, 0.62f * SHORT_GROW, PAGE_W, ink, line); /* (Defeat counts) */
            }
            if (boss >= 0) {
                textAt(lx, by - 166.0f - 38.0f * SHORT_GROW, 0.62f * SHORT_GROW, PAGE_W, ink, portTrGame("A Paper Mario boss"));
                if (portPm64BossEntryOwnTattle(boss, 1, buf, (int)sizeof(buf)) == NULL) { /* (Paper Cut's own) */
                    portPm64BossEntryTattle(boss, buf, (int)sizeof(buf));
                }
            } else if (fresh >= 0) {
                /* (no TTYD cousin: Paper Cut's own Tattle, in Goombella's words) */
                textAt(lx, by - 166.0f - 38.0f * SHORT_GROW, 0.62f * SHORT_GROW, PAGE_W, ink,
                       portTrGame("Fights with its own moves"));
                portPm64NewcomerTattle(fresh, 1, buf, (int)sizeof(buf));
            } else {
                snprintf(buf, sizeof(buf), portTrGame("Fights as: %s"), portPartyEnemyName(e->host));
                textAt(lx, by - 166.0f - 38.0f * SHORT_GROW, 0.62f * SHORT_GROW, PAGE_W, ink, buf);
                portPm64EnemyTattle(sAt, buf, (int)sizeof(buf));
            }
            {
                char drawn[sizeof(buf)];
                portTextForGame(buf, drawn, sizeof(drawn));
                wrappedAs(rx + 4.0f, by - 22.0f, 0.62f * GROW, PAGE_W - 14.0f, ink,
                          drawn[0] != '\0' ? drawn : portTrGame("(No Tattle in this ROM's text.)"), fresh < 0);
            }
        } else if (boss >= 0) {
            snprintf(buf, sizeof(buf), "%s",
                     portTrGame("Not tattled yet. Have Goombella tattle this Paper Mario boss in its fight."));
            wrapped(rx + 4.0f, by - 22.0f, 0.62f * GROW, PAGE_W - 14.0f, ink, buf);
        } else if (fresh >= 0) {
            /* (where it joins: pm64_newcomers_pc.c) */
            portPm64NewcomerWhere(fresh, buf, (int)sizeof(buf));
            wrapped(rx + 4.0f, by - 22.0f, 0.62f * GROW, PAGE_W - 14.0f, ink, buf);
        } else {
            /* (where this one turns up: pm64_tattle_where_pc.c) */
            portPm64EnemyWhere(sAt, buf, (int)sizeof(buf));
            wrapped(rx + 4.0f, by - 22.0f, 0.62f * GROW, PAGE_W - 14.0f, ink, buf);
        }
        pageLog(e != NULL ? e->english : fresh >= 0 ? portPm64NewcomerEnglish(fresh) : portPm64BossEntryEnglish(boss),
                seen, buf);
    }
    if (sAt > 0) {
        winTexInit(*wp->res->data);
        /* (where the Tattle log has them, win_log.c: on the book's corner as there, and as Records' and Photos') */
        winTexSet(0x17, (Vec){portUiBookArrowsX(bx, by), 18.0f + by, 0.0f}, (Vec){-1.0f, -1.0f, -1.0f}, white);
        winIconInit();
        winIconSet(ICON_07E, (Vec){portUiBookArrowsX(bx, by), by, 0.0f}, (Vec){0.6f, 0.6f, 0.6f}, white);
    }
    if (sAt < n - 1) {
        winTexInit(*wp->res->data);
        winTexSet(0x17, (Vec){portUiBookArrowsX(bx, by), (by - 15.0f) - 240.0f, 0.0f}, (Vec){1.0f, 1.0f, 1.0f}, white);
        winIconInit();
        winIconSet(ICON_080, (Vec){portUiBookArrowsX(bx, by), by - 240.0f, 0.0f}, (Vec){0.6f, 0.6f, 0.6f}, white);
    }
    portRandSetState(seed);
}

const char* portPm64JournalMsg(const char* tag) {
    static char sHelp[320];
    if (strncmp(tag, "pc_menu_pm64", 12) != 0) {
        return NULL;
    }
    if (strcmp(tag, "pc_menu_pm64") == 0) {
        portPauseWrap(portTrGame("Paper Mario's enemies you've met, with Goombario's Tattles."), sHelp, sizeof(sHelp));
        return sHelp;
    }
    portPauseWrap(portTrGame("{L}{R}: turn the page."), sHelp, sizeof(sHelp));
    return sHelp;
}
