/* The badge builder on Aurora (port/include/port/badge_builder.h): its page in the Start menu, the combined
 * badges' names, descriptions and icons, and the frame hook. The page, over the Badges page (its loadouts
 * page's last row) or the Settings tab (Enhancements), in the game's windows and font: a full badge list as the
 * game's Badges page has (the icons, names, how many, BP; the highlighted one's description in the help box), its
 * Combine tab picking the first badge and then the second, its Split back tab the combined badge to split, and a
 * card beside it with the picks, the badge they make, Pay with and the key that does it (the page's own comment,
 * below, has the controls). B takes back the last pick, then goes back. Online and on the second screen it says
 * why it's closed.
 *
 * A combined badge's icon is a recipe on the game's own icons, never a picture of its own: its first badge's
 * picture above the diagonal, its second's below, and a paper fold's light line between them, made when it is
 * first drawn (iconGetTexObj's textures, decoded as the HUD's faces are: portDecodeGameIcon). */
#define PORT_SECTION_MENU
#include "port/companion_section.h"
#include "port/badge_builder.h"
#include "port/battlex.h"
#include "port/settings.h"
#include "port/button_markup.h"
#include "port/companion_menu.h"
#include "port/hook_list.h"
#include "port/labs.h"
#include "port/luigi_challenge.h"
#include "port/menu_tap.h"
#include "port/mod_host.h"
#include "port/pause_forms.h"
#include "port/pause_settings.h"
#include "port/postgame_extra.h"
#include "port/statesync.h"
#include "port/text_fit.h"
#include "port/text_scale.h"
#include "port/tr.h"
#include "port/ui_kit.h"
#include "data/item_data.h"
#include "driver/icondrv.h"
#include "driver/msgdrv.h"
#include "icon_ids.h"
#include "manager/fontmgr.h"
#include "mario/mario_pouch.h"
#include "mario/mariost.h"
#include "pmario_sound.h"
#include "win/win_main.h"
#include <demo/DEMOPad.h>
#include <dolphin/gx.h>
#include <dolphin/pad.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

/* --- texts --- */

#define DESC_COLS 30 /* as the game's descriptions (battlex_aurora.c) */

/* English in the menu language, made from the game font's text (UTF-8, for portModsSetMessage): the Japanese
 * release's font has only its own letters (ja_game's), the others Latin-1 */
static const char* trUtf8(const char* english) {
    static char out[4][512];
    static int which;
    char* o = out[which = (which + 1) & 3];
    portTextFromGame(portTrGameNoPlayAs(english), o, sizeof(out[0]));
    return o;
}

/* a game message (an item's name) as UTF-8, its tags left out */
static void gameName(int item, char* out, size_t size) {
    const char* m = item > 0 && item < PORT_ITEM_TABLE_SIZE && itemDataTable[item].name != NULL
                        ? msgSearch(itemDataTable[item].name)
                        : NULL;
    char clean[128];
    size_t n = 0;
    for (; m != NULL && *m != '\0' && n + 1 < sizeof(clean); m++) {
        if (*m == '<') {
            while (*m != '\0' && *m != '>') {
                m++;
            }
            if (*m == '\0') {
                break;
            }
            continue;
        }
        if (*m != '\n') {
            clean[n++] = *m;
        }
    }
    clean[n] = '\0';
    portTextFromGame(clean, out, size);
}

static void setTexts(void) {
    int k;
    char buf[512], a[96], b[96];
    for (k = 0; k < PORT_BADGE_COMBO_COUNT; k++) {
        const int id = PORT_BADGE_COMBO_MIN + k;
        int x, y;
        if (portBadgeComboPair(k, &x, &y)) {
            gameName(x, a, sizeof(a));
            gameName(y, b, sizeof(b));
            snprintf(buf, sizeof(buf), "%s + %s", a, b);
            portModsSetMessage(itemDataTable[id].name, buf);
            snprintf(buf, sizeof(buf), trUtf8("%s and %s in one badge, both at work. Split it back in Fuse badges."),
                     a, b);
        } else {
            portModsSetMessage(itemDataTable[id].name, trUtf8("Combined badge"));
            snprintf(buf, sizeof(buf), "%s",
                     trUtf8("A combined badge whose two badges this save doesn't hold. It does nothing."));
        }
        portModsSetMessage(itemDataTable[id].description, portGameLayout(buf, DESC_COLS, 0));
    }
    snprintf(buf, sizeof(buf), trUtf8("At most %d combined badges can be worn at once."), PORT_BADGE_COMBO_WORN_MAX);
    portModsSetMessage("pc_combo_wear_cap", portGameLayout(buf, DESC_COLS, 0));
    portModsSetMessage("pc_combo_wear_rule",
                       portGameLayout(trUtf8("The No badges rule is on: no badge can be worn."), DESC_COLS, 0));
    portModsSetMessage("pc_combo_wear_twice",
                       portGameLayout(trUtf8("A combined badge worn already has this effect, and it works only once."),
                                      DESC_COLS, 0));
}

const char* portBadgeComboWearMsg(int selected) {
    const int why = portBadgeComboWearWhy(selected);
    return why == PORT_COMBO_WEAR_CAP     ? "pc_combo_wear_cap"
           : why == PORT_COMBO_WEAR_TWICE ? "pc_combo_wear_twice"
           : why == PORT_COMBO_WEAR_RULE  ? "pc_combo_wear_rule"
                                          : NULL;
}

/* the texts again when a pair or the language changed */
static void textsUpdate(void) {
    static int sLang = -1;
    static unsigned sChanges = ~0u;
    const int lang = portTrLanguage();
    const unsigned changes = portBadgeComboRefresh();
    if (lang != sLang || changes != sChanges) {
        sLang = lang;
        sChanges = changes;
        setTexts();
    }
}

/* --- the icons --- */

#define ICON_WH 64 /* the picture made (drawn at its first badge's frame's size, icondrv.c) */
#define SRC_MAX 128
static unsigned char sIcon[PORT_BADGE_COMBO_COUNT + 1][ICON_WH * ICON_WH * 4] __attribute__((aligned(32)));
static struct {
    int a, b;
    const void *texA, *texB;
    int ok; /* 1 made, -1 can't be (the first badge's own picture then) */
} sIconKey[PORT_BADGE_COMBO_COUNT + 1];

/* a badge's icon texture (the game's own) */
static const void* iconTex(int item, GXTexObj* t) {
    iconGetTexObj(t, itemDataTable[item].icon_id);
    return GXGetTexObjData(t);
}

/* that texture's picture as RGBA rows: 1 and its size, or 0 */
static int iconRgba(GXTexObj* t, unsigned char* out, int* w, int* h) {
    *w = GXGetTexObjWidth(t);
    *h = GXGetTexObjHeight(t);
    if (GXGetTexObjData(t) == NULL || *w <= 0 || *h <= 0 || *w > SRC_MAX || *h > SRC_MAX) {
        return 0;
    }
    return portDecodeGameIcon(GXGetTexObjData(t), (int)GXGetTexObjFmt(t), *w, *h, out);
}

/* a point of an RGBA picture, its four neighbours mixed (alpha-weighted: no dark fringe); premultiplied out */
static void sample(const unsigned char* px, int w, int h, float u, float v, float out[4]) {
    const float sx = u * (float)w - 0.5f, sy = v * (float)h - 0.5f;
    const int ix = (int)(sx + 1.0f) - 1, iy = (int)(sy + 1.0f) - 1;
    const float fx = sx - (float)ix, fy = sy - (float)iy;
    int dx, dy, c;
    out[0] = out[1] = out[2] = out[3] = 0.0f;
    for (dy = 0; dy < 2; dy++) {
        for (dx = 0; dx < 2; dx++) {
            const int qx = ix + dx, qy = iy + dy;
            const float wgt = (dx ? fx : 1.0f - fx) * (dy ? fy : 1.0f - fy);
            const unsigned char* p;
            float a;
            if (qx < 0 || qy < 0 || qx >= w || qy >= h) {
                continue;
            }
            p = px + ((size_t)qy * w + qx) * 4;
            a = p[3] / 255.0f * wgt;
            for (c = 0; c < 3; c++) {
                out[c] += p[c] * a;
            }
            out[3] += a;
        }
    }
}

static int buildIcon(int s, int a, int b) {
    static unsigned char pa[SRC_MAX * SRC_MAX * 4], pb[SRC_MAX * SRC_MAX * 4];
    int wa, ha, wb, hb, x, y, tx, ty;
    GXTexObj oa, ob;
    const void* ta = iconTex(a, &oa);
    const void* tb = iconTex(b, &ob);
    unsigned char* o = sIcon[s];
    if (sIconKey[s].ok != 0 && sIconKey[s].a == a && sIconKey[s].b == b && sIconKey[s].texA == ta &&
        sIconKey[s].texB == tb) {
        return sIconKey[s].ok > 0; /* (made already, or can't be: not tried every frame) */
    }
    sIconKey[s].a = a;
    sIconKey[s].b = b;
    sIconKey[s].texA = ta;
    sIconKey[s].texB = tb;
    sIconKey[s].ok = -1;
    if (!iconRgba(&oa, pa, &wa, &ha) || !iconRgba(&ob, pb, &wb, &hb)) {
        return 0;
    }
    for (ty = 0; ty < ICON_WH; ty += 4) {
        for (tx = 0; tx < ICON_WH; tx += 4, o += 64) {
            for (y = 0; y < 4; y++) {
                for (x = 0; x < 4; x++) {
                    const int px = tx + x, py = ty + y, k = (y * 4 + x) * 2;
                    const float u = ((float)px + 0.5f) / ICON_WH, v = ((float)py + 0.5f) / ICON_WH;
                    /* the diagonal, in texels: above it the first badge, below the second */
                    const float d = ((float)(px + py + 1) - ICON_WH) * 0.7071f;
                    float c[4];
                    int i;
                    if (d < 0.0f) {
                        sample(pa, wa, ha, u, v, c);
                    } else {
                        sample(pb, wb, hb, u, v, c);
                    }
                    for (i = 0; i < 3; i++) {
                        c[i] = c[3] > 0.0f ? c[i] / c[3] : 0.0f;
                    }
                    if (d > -1.0f && d < 1.0f && c[3] > 0.1f) {
                        for (i = 0; i < 3; i++) {
                            c[i] = c[i] * 0.45f + 255.0f * 0.55f; /* (the fold: a light line) */
                        }
                    }
                    o[k] = (unsigned char)(c[3] * 255.0f + 0.5f);
                    o[k + 1] = (unsigned char)(c[0] + 0.5f);
                    o[32 + k] = (unsigned char)(c[1] + 0.5f);
                    o[32 + k + 1] = (unsigned char)(c[2] + 0.5f);
                }
            }
        }
    }
    sIconKey[s].ok = 1;
    return 1;
}

const void* portBadgeComboIcon(unsigned iconId, int* w, int* h) {
    const int s = portBadgeComboIconSlot(iconId);
    int a, b;
    if (s < 0 || !portBadgeComboIconPair(s, &a, &b) || !buildIcon(s, a, b)) {
        return NULL; /* (its first badge's own picture: icondrv.c gave it that frame) */
    }
    *w = ICON_WH;
    *h = ICON_WH;
    return sIcon[s];
}

/* --- the page --- */

/* Two tabs over one list, as the game's own Badges page has its lists: Combine (the bag's badges, each once with
 * how many there are; the first badge picked, then the second) and Split back (the combined badges in the bag; the
 * one to split picked). Beside the list a card in the game's inset holds the picks, the badge they make (its
 * icon, BP and fee), Pay with and the key that does it. The help box has the description of the badge under the
 * cursor, and why it can't be picked when it is drawn grey (one that isn't the game's own, two that undo each
 * other).
 *
 * The controller and the keys: up and down the list (L and R a page, as the game's), A picks (on a pick: takes it
 * back), left and right between the list and the card, Y the other tab, B takes the last pick back (none: back).
 * The mouse: the row under it chosen, a click on the chosen one its A, the wheel over the list scrolls it, a drag
 * on it too; the tabs are clicked, and a click on a pick in the card takes it back. Touch: the same, a finger's
 * drag on the list scrolls it (a tap on the chosen row picks it once the finger has stayed put a moment, so a
 * drag that starts there never picks). */

enum { TAB_COMBINE, TAB_SPLIT };
enum { FOCUS_LIST, FOCUS_CARD };
enum { ACT_PAY, ACT_GO }; /* the card's rows (Split back has ACT_GO alone) */
#define PANEL_X (-260.0f)
#define PANEL_TOP (PORT_PAGE_PANEL_TOP - 6.0f)
#define PANEL_W 520.0f
/* (Large text and a phone's floor, port/include/port/text_scale.h: bigger letters, taller rows, fewer of them in
   view; to 1.2. The card's steps grow to 1.1, and close up where the help box stands higher (Large text): its
   key always ends over the box, footY) */
#define GROW (portUiPageGrow() < 1.2f ? portUiPageGrow() : 1.2f)
static f32 cardK(void);
#define CARD_GROW cardK()
#define LIST_X0 (-258.0f)
#define LIST_X1 40.0f
#define LIST_TOP 104.0f           /* the first row's letters' top */
#define LIST_FOOT (-112.0f)       /* the list's foot (the panel ends at -126, its arrow under the last row), or over
                                     the help box where it stands higher (footY) */
#define LIST_STEP (23.0f * GROW)  /* (the game's list: 23 a row) */
#define CARD_X0 50.0f
#define CARD_X1 258.0f
#define CARD_TOP 108.0f
#define TAB_W 96.0f
#define TAB_H 22.0f
#define TAB_TOP 141.0f
#define LIST_MAX 200
#define TAP_WAIT 8 /* frames a finger's tap on the chosen row waits for a drag before it picks */

typedef struct {
    short id;    /* the badge */
    short count; /* how many in the bag */
} Entry;

static int sTab, sFocus, sCur, sTop, sAct, sFirst, sSecond, sPick, sPieces, sConfirm;
static int sAtStall; /* opened at the badge folder's stall (PORT_BADGE_BUILDER_AT_STALL) */
static Entry sList[LIST_MAX];
static int sCount;
static int sDragOn, sDragTop, sTapWait = -1;
static int sHoverAt = -1; /* what the mouse last hovered (a row 1000 +, a card's row 2000 +): a resting pointer
                             never takes the cursor back from where the keys or a pick moved it */
static f32 sDragY;
static const char* sSaid; /* the last answer (English), until the cursor moves */
static char sAnswer[192]; /* (or a formatted one, in the game's encoding) */
static char sHelp[640];

static const GXColor kInk = {0x00, 0x00, 0x00, 0xFF};
static const GXColor kGrey = {0xA0, 0xA0, 0xA0, 0xFF}; /* (the game's grey for what can't be chosen now) */
static const GXColor kDim = {0x70, 0x70, 0x70, 0xFF};
static const GXColor kBlue = {0x20, 0x50, 0xB0, 0xFF};
static const GXColor kWhite = {0xFF, 0xFF, 0xFF, 0xFF};

/* text at (x, y top) in the game's font, at most w across (narrowed, never smaller); align 0 left, 1 right, 2 the
   middle at x */
static void text(f32 x, f32 y, f32 w, f32 s, GXColor c, const char* t, int align) {
    s *= GROW; /* (Large text: every letter of the page, its rows taller with them) */
    const f32 textWas = portButtonsGameTextScale(s);
    const f32 full = (f32)FontGetMessageWidth(t);
    const f32 k = full > 0.0f && full * s > w ? w / full : s;
    portTextFit("badge-builder", t, full * s, w, 1);
    winFontInit();
    winFontSet((Vec){align == 1 ? x - full * k : align == 2 ? x - full * k / 2.0f : x, y, 0.0f},
               (Vec){k, portTextFitHeight(k, s), portTextFitHeight(k, s)}, c, "%s", t);
    portButtonsGameTextScale(textWas);
}

/* the Lab badge_stall's answer on Combine away from the stall */
static const char kAtStall[] = "Badges are folded at the badge folder's stall, by the fountain in Rogueport's plaza.";

static void answer(const char* english) {
    sSaid = english;
    sAnswer[0] = '\0';
}

/* a game message's text, its tags left out, in the game's encoding (a name drawn in the game's font); lines
   (a description's) joined with spaces */
static void msgText(const char* key, char* out, size_t size) {
    const char* m = key != NULL ? msgSearch(key) : NULL;
    size_t n = 0;
    for (; m != NULL && *m != '\0' && n + 1 < size; m++) {
        if (*m == '<') {
            while (*m != '\0' && *m != '>') {
                m++;
            }
            if (*m == '\0') {
                break;
            }
            continue;
        }
        if (*m == '\n') {
            if (n > 0 && out[n - 1] != ' ') {
                out[n++] = ' ';
            }
            continue;
        }
        out[n++] = *m;
    }
    out[n] = '\0';
}

static void nameOf(int item, char* out, size_t size) {
    msgText(item > 0 && item < PORT_ITEM_TABLE_SIZE ? itemDataTable[item].name : NULL, out, size);
}

/* --- the list --- */

int portPauseHelpTopPage(float* y); /* win_root.c: the help box's top in the pages' units */

/* the list's and the card's foot: LIST_FOOT, or over the help box (Large text raises it to y -75) */
static f32 footY(void) {
    f32 help;
    return portPauseHelpTopPage(&help) && help + 10.0f > LIST_FOOT ? help + 10.0f : LIST_FOOT;
}

static f32 cardK(void) {
    const f32 grow = GROW < 1.1f ? GROW : 1.1f;
    const f32 fit = (CARD_TOP - footY()) / 202.0f; /* (the card's 172 down to its key, the key 30) */
    return fit < grow ? fit : grow;
}

static int listRows(void) {
    const int n = (int)((LIST_TOP - footY()) / LIST_STEP);
    return n > 1 ? n : 1;
}

/* why a row can't be picked now (PORT_COMBO_*), or PORT_COMBO_OK */
static int whyNot(int id) {
    int a, b;
    if (sTab == TAB_SPLIT) {
        return portBadgeComboPair(portBadgeComboIs(id), &a, &b) ? PORT_COMBO_OK : PORT_COMBO_EMPTY;
    }
    if (!portBadgeComboUsable(id)) {
        return PORT_COMBO_NOT_ALLOWED;
    }
    if (sFirst != 0 && id != sFirst && portBadgeComboRule(sFirst, id) == PORT_COMBO_OPPOSITES) {
        return PORT_COMBO_OPPOSITES;
    }
    return PORT_COMBO_OK;
}

static int inBag(int id) {
    int i;
    for (i = 0; i < sCount; i++) {
        if (sList[i].id == id) {
            return 1;
        }
    }
    return 0;
}

static void keepInView(void) {
    const int v = listRows();
    if (sCur >= sCount) {
        sCur = sCount > 0 ? sCount - 1 : 0;
    }
    if (sCur < sTop) {
        sTop = sCur;
    } else if (sCur >= sTop + v) {
        sTop = sCur - v + 1;
    }
    if (sTop > sCount - v) {
        sTop = sCount > v ? sCount - v : 0;
    }
    if (sTop < 0) {
        sTop = 0;
    }
}

/* the cursor kept inside the rows in view (the view scrolled by the wheel or a drag) */
static void cursorInView(void) {
    const int v = listRows();
    if (sCur < sTop) {
        sCur = sTop;
    } else if (sCur >= sTop + v) {
        sCur = sTop + v - 1;
    }
    if (sCur >= sCount) {
        sCur = sCount > 0 ? sCount - 1 : 0;
    }
}

/* the tab's list from the bag (each badge once, in the bag's order; on Combine the game's own badges first, the
   rest after them in grey), and the picks kept to what is in it now (a badge combined away, split, sold) */
static void build(void) {
    const PouchData* p = pouchGetPtr();
    int pass, i, k;
    sCount = 0;
    for (pass = 0; pass < (sTab == TAB_SPLIT ? 1 : 2) && p != NULL; pass++) {
        for (i = 0; i < MAX_BADGES; i++) {
            const int id = p->badges[i];
            if (id == 0 || (sTab == TAB_SPLIT ? portBadgeComboIs(id) < 0 : portBadgeComboUsable(id) != (pass == 0))) {
                continue;
            }
            for (k = 0; k < sCount && sList[k].id != id; k++) {
            }
            if (k < sCount) {
                sList[k].count++;
            } else if (sCount < LIST_MAX) {
                sList[sCount].id = (short)id;
                sList[sCount].count = 1;
                sCount++;
            }
        }
    }
    if (sTab == TAB_COMBINE) {
        if (sSecond != 0 && !inBag(sSecond)) {
            sSecond = 0;
        }
        if (sFirst != 0 && !inBag(sFirst)) {
            sFirst = sSecond;
            sSecond = 0;
        }
        if (sSecond != 0 && whyNot(sSecond) != PORT_COMBO_OK) {
            sSecond = 0;
        }
    } else if (sPick != 0 && !inBag(sPick)) {
        sPick = 0;
    }
    if (sCur >= sCount) {
        sCur = sCount > 0 ? sCount - 1 : 0;
    }
    keepInView();
    portBadgeComboPreview(sFirst, sSecond);
}

static const char* why(int r) {
    switch (r) {
        case PORT_COMBO_OFF:
            return "Fuse badges is off: turn it on in the Settings tab's Enhancements.";
        case PORT_COMBO_ONLINE:
            return "Not during online play: a combined badge is each game's own.";
        case PORT_COMBO_NOT_OWNED:
            return "Pick two badges in the bag.";
        case PORT_COMBO_SAME:
            return "Two of the same badge can't be combined.";
        case PORT_COMBO_NOT_ALLOWED:
            return "Only the game's own badges combine: not Paper Cut's, Paper Mario 64's or a combined one.";
        case PORT_COMBO_OPPOSITES:
            return "These two undo each other: they can't be combined.";
        case PORT_COMBO_BAG_FULL:
            return "No room in the badge list for both badges.";
        case PORT_COMBO_EMPTY:
            return "This combined badge's two badges aren't in the save: it can't be split.";
        default:
            return "No game is being played.";
    }
}

/* the answer for a refusal with a number in it, or why() */
static void refused(int r) {
    const int bp = portBadgeComboCost(sFirst, sSecond);
    psndSFXOn((const char*)0x20014);
    if (r == PORT_COMBO_NO_COINS || r == PORT_COMBO_NO_PIECES) {
        snprintf(sAnswer, sizeof(sAnswer),
                 portTrGame(r == PORT_COMBO_NO_COINS ? "Needs %d coins: more than Mario has."
                                                      : "Needs %d Star Pieces: more than Mario has."),
                 r == PORT_COMBO_NO_COINS ? portBadgeComboCoins(bp) : portBadgeComboPieces(bp));
        sSaid = NULL;
    } else if (r == PORT_COMBO_FULL) {
        snprintf(sAnswer, sizeof(sAnswer), portTrGame("All %d combined badges are made: split one first."),
                 PORT_BADGE_COMBO_COUNT);
        sSaid = NULL;
    } else {
        answer(why(r));
    }
}

static void moved(void) {
    sConfirm = 0;
    sTapWait = -1;
    answer(NULL);
    psndSFXOn((const char*)0x20005);
}

static void setTab(int tab) {
    if (tab == sTab) {
        return;
    }
    sTab = tab;
    sFocus = FOCUS_LIST;
    sCur = sTop = 0;
    sAct = ACT_GO;
    sConfirm = 0;
    sTapWait = -1;
    answer(NULL);
    psndSFXOn((const char*)0x20012);
    build();
    printf("[badgebuild] page: the %s tab, %d in its list\n", tab == TAB_SPLIT ? "Split back" : "Combine", sCount);
    fflush(stdout);
}

/* the page can change the game now (the second screen's copy of the menu and online play can't: it says why) */
static int canChange(void) {
    if (gPortCompanionMenu) {
        psndSFXOn((const char*)0x20013);
        answer("On the game's own screen only.");
        return 0;
    }
    if (portStateSyncOn()) {
        psndSFXOn((const char*)0x20013);
        answer(why(PORT_COMBO_ONLINE));
        return 0;
    }
    if (!portBadgeComboSettingOn()) {
        psndSFXOn((const char*)0x20013);
        answer(why(PORT_COMBO_OFF));
        return 0;
    }
    return 1;
}

/* A on the list's row: a pick (on a pick: taken back) */
static void pickRow(void) {
    const Entry* e = sCur < sCount ? &sList[sCur] : NULL;
    int r;
    sTapWait = -1;
    if (e == NULL || !canChange()) {
        return;
    }
    sConfirm = 0;
    answer(NULL);
    if (sTab == TAB_SPLIT) {
        if ((r = whyNot(e->id)) != PORT_COMBO_OK) {
            refused(r);
            return;
        }
        sPick = e->id;
        sFocus = FOCUS_CARD;
        sAct = ACT_GO;
        psndSFXOn((const char*)0x20012);
        printf("[badgebuild] page: picked 0x%x to split\n", (unsigned)sPick);
        fflush(stdout);
        return;
    }
    if (e->id == sFirst || e->id == sSecond) {
        if (e->id == sFirst) {
            sFirst = sSecond;
        }
        sSecond = 0;
        psndSFXOn((const char*)0x20013);
        printf("[badgebuild] page: took back 0x%x\n", (unsigned)e->id);
    } else if ((r = whyNot(e->id)) != PORT_COMBO_OK) {
        refused(r);
        return;
    } else if (sFirst == 0) {
        sFirst = e->id;
        psndSFXOn((const char*)0x20012);
        printf("[badgebuild] page: picked 0x%x as the first badge\n", (unsigned)sFirst);
    } else {
        sSecond = e->id;
        sFocus = FOCUS_CARD; /* (both picked: on to Combine) */
        sAct = ACT_GO;
        psndSFXOn((const char*)0x20012);
        printf("[badgebuild] page: picked 0x%x as the second badge\n", (unsigned)sSecond);
    }
    fflush(stdout);
    portBadgeComboPreview(sFirst, sSecond);
}

/* a pick in the card taken back (B, or a click on it): 1 when there was one */
static int takeBack(int which) {
    const int id = which == 2 ? sSecond : sFirst;
    if (sTab != TAB_COMBINE || id == 0) {
        return 0;
    }
    if (which == 2) {
        sSecond = 0;
    } else {
        sFirst = sSecond;
        sSecond = 0;
    }
    sConfirm = 0;
    sFocus = FOCUS_LIST;
    answer(NULL);
    psndSFXOn((const char*)0x20013);
    printf("[badgebuild] page: took back 0x%x\n", (unsigned)id);
    fflush(stdout);
    portBadgeComboPreview(sFirst, sSecond);
    return 1;
}

static void combine(void) {
    int r, made;
    char a[96], b[96], name[200];
    if (portBadgeStallLab() && !sAtStall) {
        /* (the Lab badge_stall: folding is the stall's; this page splits them back) */
        psndSFXOn((const char*)0x20014);
        answer(kAtStall);
        printf("[badges] stall: Combine away from the stall points there\n");
        return;
    }
    if (sFirst == 0 || sSecond == 0) {
        psndSFXOn((const char*)0x20014);
        answer(why(PORT_COMBO_NOT_OWNED));
        return;
    }
    if (!sConfirm) {
        const int bp = portBadgeComboCost(sFirst, sSecond);
        if ((r = portBadgeComboCheck(sFirst, sSecond, sPieces)) != PORT_COMBO_OK) {
            refused(r);
            return;
        }
        sConfirm = 1;
        psndSFXOn((const char*)0x20012);
        snprintf(sAnswer, sizeof(sAnswer),
                 portTrGame(sPieces ? "Press {A} again to combine them for %d Star Pieces."
                                    : "Press {A} again to combine them for %d coins."),
                 sPieces ? portBadgeComboPieces(bp) : portBadgeComboCoins(bp));
        sSaid = NULL;
        return;
    }
    sConfirm = 0;
    nameOf(sFirst, a, sizeof(a));
    nameOf(sSecond, b, sizeof(b));
    if ((r = portBadgeComboMake(sFirst, sSecond, sPieces, &made)) != PORT_COMBO_OK) {
        refused(r);
        return;
    }
    psndSFXOn((const char*)0x20038);
    textsUpdate();
    snprintf(name, sizeof(name), "%s + %s", a, b);
    snprintf(sAnswer, sizeof(sAnswer), portTrGame("Made %s. It's in the badge list, not worn yet."), name);
    sSaid = NULL;
    sFirst = sSecond = 0;
    sFocus = FOCUS_LIST;
    sPick = made;
    build();
}

static void split(void) {
    int r, x, y;
    char a[96], b[96];
    if (sPick == 0) {
        psndSFXOn((const char*)0x20013);
        answer(sCount == 0 ? "No combined badges yet." : "Pick one from the list.");
        return;
    }
    if (!sConfirm) {
        sConfirm = 1;
        psndSFXOn((const char*)0x20012);
        answer("Press {A} again to split it back into its two badges.");
        return;
    }
    sConfirm = 0;
    portBadgeComboPair(portBadgeComboIs(sPick), &x, &y);
    nameOf(x, a, sizeof(a));
    nameOf(y, b, sizeof(b));
    if ((r = portBadgeComboSplit(sPick)) != PORT_COMBO_OK) {
        refused(r);
        return;
    }
    psndSFXOn((const char*)0x20039);
    textsUpdate();
    snprintf(sAnswer, sizeof(sAnswer), portTrGame("Split back into %s and %s."), a, b);
    sSaid = NULL;
    sPick = 0;
    sFocus = FOCUS_LIST;
    build();
}

/* A on the card's row */
static void actCard(void) {
    if (!canChange()) {
        return;
    }
    if (sTab == TAB_COMBINE && sAct == ACT_PAY) {
        sPieces = !sPieces;
        sConfirm = 0;
        answer(NULL);
        psndSFXOn((const char*)0x20005);
        return;
    }
    if (sTab == TAB_COMBINE) {
        combine();
    } else {
        split();
    }
}

static void open(int arg) {
    sAtStall = arg == PORT_BADGE_BUILDER_AT_STALL;
    sTab = TAB_COMBINE;
    sFocus = FOCUS_LIST;
    sCur = sTop = 0;
    sAct = ACT_GO;
    sFirst = sSecond = sPick = 0;
    sConfirm = 0;
    sDragOn = 0;
    sTapWait = -1;
    sHoverAt = -1;
    answer(NULL);
    textsUpdate();
    build();
    printf("[badgebuild] page: open%s, %d badges in the list, %d in view\n", sAtStall ? " (the stall's)" : "", sCount,
           listRows());
    fflush(stdout);
}

/* --- where things are (page units; the page's own x, y added when drawn) --- */

static f32 rowTop(int i) {
    return LIST_TOP - LIST_STEP * (f32)(i - sTop);
}

static f32 cardY(f32 at) {
    return CARD_TOP - at * CARD_GROW;
}

/* the card's rows' tops: Pay with and the key (Combine), the key alone (Split back) */
static f32 actTop(int act) {
    return sTab == TAB_COMBINE && act == ACT_PAY ? cardY(132.0f) : cardY(172.0f);
}

static int actCount(void) {
    return sTab == TAB_COMBINE ? 2 : 1;
}

/* the tabs' keys: their left (the right one ends at the panel's edge) */
static f32 tabX(int tab) {
    return PANEL_X + PANEL_W - 4.0f - (f32)(2 - tab) * (TAB_W * GROW + 4.0f);
}

/* the mouse and touch: the row under the pointer chosen; a click on the chosen one is A (1); a finger's tap there
   waits a moment for a drag (sTapWait); a drag on the list scrolls it */
static int pointer(void) {
    f32 gx, gy;
    const int kind = portMenuPoint(&gx, &gy);
    const int mouse = portMenuPointMouse();
    int i;
    if (kind == 0) {
        return 0;
    }
    if (kind == 3 && sDragOn) {
        const int v = listRows();
        int to = sDragTop + (int)floorf((gy - sDragY) / LIST_STEP + 0.5f);
        if (fabsf(gy - sDragY) > 6.0f) {
            sTapWait = -1; /* (a drag: the tap that began it picks nothing) */
            portMenuDragTake();
        }
        to = to > sCount - v ? sCount - v : to;
        to = to < 0 ? 0 : to;
        if (to != sTop) {
            sTop = to;
            cursorInView();
            psndSFXOn((const char*)0x20005);
            printf("[badgebuild] page: the list dragged to row %d\n", sTop + 1);
            fflush(stdout);
        }
        return 0;
    }
    if (kind == 1) {
        sDragOn = 0;
    }
    /* the tabs */
    for (i = 0; i < 2; i++) {
        if (kind == 1 && gx >= tabX(i) && gx <= tabX(i) + TAB_W * GROW && gy <= TAB_TOP && gy >= TAB_TOP - TAB_H * GROW) {
            setTab(i);
            return 0;
        }
    }
    /* the list */
    if (gx >= LIST_X0 && gx <= LIST_X1 && gy <= LIST_TOP + 4.0f && gy > footY()) {
        const int row = sTop + (int)((LIST_TOP + 4.0f - gy) / LIST_STEP);
        if (kind == 1) {
            sDragOn = 1;
            sDragY = gy;
            sDragTop = sTop;
        }
        if (kind == 3 || row >= sCount || row >= sTop + listRows()) {
            return 0;
        }
        if (kind == 2 && sHoverAt == 1000 + row) {
            return 0;
        }
        sHoverAt = 1000 + row;
        if (sFocus == FOCUS_LIST && row == sCur) {
            if (kind == 1) {
                if (mouse) {
                    return 1;
                }
                sTapWait = TAP_WAIT;
            }
            return 0;
        }
        sFocus = FOCUS_LIST;
        sCur = row;
        moved();
        return 0;
    }
    if (kind == 3) {
        return 0;
    }
    /* the card: a pick clicked is taken back; its rows chosen, a click on the chosen one its A */
    if (gx >= CARD_X0 && gx <= CARD_X1) {
        if (kind == 1 && sTab == TAB_COMBINE) {
            for (i = 1; i <= 2; i++) {
                const f32 top = cardY(i == 1 ? 0.0f : 44.0f);
                if (gy <= top + 2.0f && gy > top - 44.0f * CARD_GROW && takeBack(i)) {
                    return 0;
                }
            }
        }
        for (i = 0; i < actCount(); i++) {
            const int act = sTab == TAB_COMBINE ? i : ACT_GO;
            const f32 top = actTop(act);
            if (gy <= top + 4.0f && gy > top - 30.0f * CARD_GROW) {
                if (kind == 2 && sHoverAt == 2000 + act) {
                    return 0;
                }
                sHoverAt = 2000 + act;
                if (sFocus == FOCUS_CARD && sAct == act) {
                    return kind == 1;
                }
                sFocus = FOCUS_CARD;
                sAct = act;
                moved();
                return 0;
            }
        }
    }
    if (kind == 2) {
        sHoverAt = -1; /* (over nothing: back over a row, that row is chosen again) */
    }
    return 0;
}

static int pageMain(struct WindowWork* wp) {
    int notches;
    build();
    /* the wheel over the list scrolls it (the pointer's last place: menu_tap.h's zone) */
    portMenuWheelZone(LIST_X0, footY(), LIST_X1, LIST_TOP + 4.0f);
    if ((notches = portMenuWheelZoneTake()) != 0) {
        const int v = listRows(), was = sTop;
        sTop -= notches;
        sTop = sTop > sCount - v ? sCount - v : sTop;
        sTop = sTop < 0 ? 0 : sTop;
        if (sTop != was) {
            cursorInView();
            psndSFXOn((const char*)0x20005);
            printf("[badgebuild] page: the wheel scrolled the list to row %d\n", sTop + 1);
            fflush(stdout);
        }
    }
    if (wp->buttonTrg & PAD_BUTTON_B) {
        sTapWait = -1;
        if (sConfirm) {
            sConfirm = 0; /* (the second A not pressed: asked no more) */
            answer(NULL);
            psndSFXOn((const char*)0x20013);
            return 0;
        }
        if (takeBack(sSecond != 0 ? 2 : 1)) {
            return 0;
        }
        psndSFXOn((const char*)0x20013);
        portBadgeComboPreview(0, 0);
        return -1;
    }
    if (pointer() || (wp->buttonTrg & PAD_BUTTON_A)) {
        if (sFocus == FOCUS_LIST) {
            pickRow();
        } else {
            actCard();
        }
    } else if (sTapWait > 0 && --sTapWait == 0) {
        sTapWait = -1;
        if (sFocus == FOCUS_LIST) {
            pickRow(); /* (a finger's tap on the chosen row, no drag after it) */
        }
    } else if (wp->buttonTrg & PAD_BUTTON_Y) {
        setTab(sTab == TAB_COMBINE ? TAB_SPLIT : TAB_COMBINE);
    } else if (wp->dirRep & (DEMO_STICK_UP | DEMO_STICK_DOWN)) {
        const int up = (wp->dirRep & DEMO_STICK_UP) != 0;
        if (sFocus == FOCUS_LIST) {
            if (sCount > 0) {
                sCur = (sCur + (up ? sCount - 1 : 1)) % sCount;
                keepInView();
                moved();
            }
        } else if (actCount() > 1) {
            sAct = sAct == ACT_PAY ? ACT_GO : ACT_PAY;
            moved();
        }
    } else if (wp->dirRep & (DEMO_STICK_LEFT | DEMO_STICK_RIGHT)) {
        const int to = (wp->dirRep & DEMO_STICK_RIGHT) ? FOCUS_CARD : FOCUS_LIST;
        if (to != sFocus) {
            sFocus = to;
            if (to == FOCUS_CARD) {
                sAct = ACT_GO;
            }
            moved();
        }
    } else if ((wp->buttonRep & (PAD_TRIGGER_L | PAD_TRIGGER_R)) && sFocus == FOCUS_LIST && sCount > 0) {
        /* L and R: a page of the list, as the game's */
        const int v = listRows();
        int to = sCur + ((wp->buttonRep & PAD_TRIGGER_L) ? -v : v);
        to = to < 0 ? 0 : to >= sCount ? sCount - 1 : to;
        if (to != sCur) {
            sCur = to;
            sTop += (wp->buttonRep & PAD_TRIGGER_L) ? -v : v;
            keepInView();
            sConfirm = 0;
            answer(NULL);
            psndSFXOn((const char*)0x20035);
            printf("[badgebuild] page: a page of the list, row %d\n", sTop + 1);
            fflush(stdout);
        }
    }
    /* the hand at the cursor (it stayed up at the tab) */
    if (sFocus == FOCUS_LIST) {
        wp->helpTgtX = LIST_X0 + 2.0f;
        wp->helpTgtY = rowTop(sCur) - 10.0f * GROW;
    } else {
        wp->helpTgtX = sAct == ACT_PAY && sTab == TAB_COMBINE ? CARD_X0 + 20.0f : CARD_X0 + 2.0f;
        wp->helpTgtY = actTop(sAct) - (sAct == ACT_PAY && sTab == TAB_COMBINE ? 28.0f : 12.0f) * CARD_GROW;
    }
    return 0;
}

/* tests (flows_pc.c's "prow:NAME"): a place of the page by its English name, its middle in game units as
   pointer() reads it: "Combine" and "Split back" (the card's key; with "tab " before them the tab), "Pay with",
   "First badge" and "Second badge" (the picks in the card), "listN" (the Nth row in view, from 1) */
int portBadgeBuilderRowAt(const char* want, float* gx, float* gy) {
    int n;
    if (sscanf(want, "list%d", &n) == 1) {
        n--;
        if (n < 0 || n >= listRows() || sTop + n >= sCount) {
            return 0;
        }
        *gx = LIST_X0 + 100.0f;
        *gy = rowTop(sTop + n) - 9.0f * GROW;
        return 1;
    }
    if (strncmp(want, "tab ", 4) == 0) {
        const int tab = strcmp(want + 4, "Split back") == 0 ? TAB_SPLIT : TAB_COMBINE;
        *gx = tabX(tab) + TAB_W * GROW / 2.0f;
        *gy = TAB_TOP - TAB_H * GROW / 2.0f;
        return 1;
    }
    if (strcmp(want, "First badge") == 0 || strcmp(want, "Second badge") == 0) {
        if (sTab != TAB_COMBINE) {
            return 0;
        }
        *gx = CARD_X0 + 100.0f;
        *gy = cardY(want[0] == 'F' ? 0.0f : 44.0f) - 20.0f * CARD_GROW;
        return 1;
    }
    if (strcmp(want, "Pay with") == 0 || strcmp(want, "Combine") == 0 || strcmp(want, "Split back") == 0) {
        const int act = want[0] == 'P' ? ACT_PAY : ACT_GO;
        if ((sTab == TAB_COMBINE) != (want[0] != 'S')) {
            return 0;
        }
        *gx = CARD_X0 + 100.0f;
        *gy = actTop(act) - 13.0f * CARD_GROW;
        return 1;
    }
    return 0;
}

/* --- drawing --- */

static void icon(int iconId, f32 x, f32 y, f32 s, int grey) {
    if (grey) {
        winIconGrayInit();
    } else {
        winIconInit();
    }
    winIconSet(iconId, (Vec){x, y, 0.0f}, (Vec){s, s, s}, kWhite);
}

/* a pick in the card: its label over it, then its icon, name and BP (or how to pick one) */
static void cardBadge(f32 x, f32 y, f32 top, const char* label, int id) {
    char name[128], bp[32];
    const f32 left = x + CARD_X0 + 8.0f, right = x + CARD_X1 - 8.0f;
    text(left, y + top, CARD_X1 - CARD_X0 - 16.0f - (id != 0 ? 56.0f : 0.0f), 0.55f, kDim, portTrGame(label), 0);
    if (id == 0) {
        text(left + 4.0f, y + top - 20.0f * CARD_GROW, CARD_X1 - CARD_X0 - 20.0f, 0.6f, kGrey,
             portTrGame("Pick one from the list."), 0);
        return;
    }
    icon(itemDataTable[id].icon_id, left + 12.0f, y + top - 31.0f * CARD_GROW, 0.5f, 0);
    nameOf(id, name, sizeof(name));
    snprintf(bp, sizeof(bp), portTrGame("%d BP"), itemDataTable[id].bp_cost);
    text(right, y + top, 50.0f, 0.55f, kInk, bp, 1); /* (on the label's line: the name has the card's width) */
    text(left + 28.0f, y + top - 20.0f * CARD_GROW, right - left - 28.0f, 0.62f, kInk, name, 0);
}

/* the card's key: the game's small window with its words, grey when it can't be pressed yet */
static void cardKey(f32 x, f32 y, f32 top, const char* label, int chosen, int off) {
    char line[96];
    const f32 iconWas = portButtonsGameIconScale(PORT_UI_KEY_ICON);
    const f32 left = x + CARD_X0 + 26.0f, w = CARD_X1 - CARD_X0 - 32.0f;
    portUiKey(left, y + top + 2.0f, w, 26.0f * CARD_GROW, chosen, 0xFF);
    snprintf(line, sizeof(line), "{A} %s", portTrGame(label));
    text(left + w / 2.0f, y + top - 2.0f * CARD_GROW, w - 12.0f, 0.62f, off ? kGrey : kInk, line, 2);
    portButtonsGameIconScale(iconWas);
}

static void pageDisp(struct WindowWork* wp, float x, float y) {
    const PouchData* p = pouchGetPtr();
    const int v = listRows();
    char line[200], a[96], b[96];
    int i;
    /* the Start menu's own inset panel (as the Journal's and the Notes page's), and the card in the game's inner
       inset (the Badges page's BP box) */
    winKirinukiGX(wp, 0, x - 270.0f, y + PORT_PAGE_PANEL_TOP, 540.0f, PORT_PAGE_PANEL_H);
    portUiFlat(x + CARD_X0 - 6.0f, y + CARD_TOP + 4.0f, 2.0f, CARD_TOP + 4.0f - (footY() - 10.0f), 0x00000030u,
               1.0f); /* (the list's edge: the card beside it) */
    text(x + PANEL_X + 10.0f, y + PANEL_TOP - 6.0f, tabX(0) - PANEL_X - 50.0f, 0.8f, kBlue,
         portTrGame(sAtStall ? "The badge folder's stall" : "Fuse badges"), 0);
    /* the tabs: two keys, the one shown chosen, {Y} beside them */
    {
        const f32 iconWas = portButtonsGameIconScale(PORT_UI_KEY_ICON);
        for (i = 0; i < 2; i++) {
            portUiKey(x + tabX(i), y + TAB_TOP, TAB_W * GROW, TAB_H * GROW, i == sTab, 0xFF);
            text(x + tabX(i) + TAB_W * GROW / 2.0f, y + TAB_TOP - 3.0f * GROW, TAB_W * GROW - 10.0f, 0.55f,
                 i == sTab ? kInk : kDim, portTrGame(i == TAB_COMBINE ? "Combine" : "Split back"), 2);
        }
        text(x + tabX(0) - 6.0f, y + TAB_TOP - 3.0f * GROW, 30.0f, 0.55f, kInk, "{Y}", 1);
        portButtonsGameIconScale(iconWas);
    }
    /* the list, as the game's: the icon, the name, how many, the BP; a pick on the chosen cream with its number */
    if (sCount == 0) {
        text(x + LIST_X0 + 30.0f, y + LIST_TOP, LIST_X1 - LIST_X0 - 40.0f, 0.65f, kDim,
             portTrGame(sTab == TAB_COMBINE ? "No badges in the bag." : "No combined badges yet."), 0);
    }
    for (i = sTop; i < sCount && i < sTop + v; i++) {
        const Entry* e = &sList[i];
        const f32 ry = y + rowTop(i);
        const int grey = whyNot(e->id) != PORT_COMBO_OK;
        const int mark = sTab == TAB_COMBINE ? (e->id == sFirst ? 1 : e->id == sSecond ? 2 : 0) : e->id == sPick;
        const GXColor c = grey ? kGrey : kInk;
        f32 nameRight = x + LIST_X1 - 50.0f;
        if (mark) {
            portUiFlat(x + LIST_X0 + 22.0f, ry + 3.0f, LIST_X1 - LIST_X0 - 22.0f, LIST_STEP - 2.0f, PORT_UI_CHOSEN,
                       6.0f);
        }
        icon(itemDataTable[e->id].icon_id, x + LIST_X0 + 40.0f, ry - 11.0f * GROW, 0.5f, grey);
        if (sTab == TAB_COMBINE && mark) {
            snprintf(line, sizeof(line), "%d", mark);
            text(x + LIST_X0 + 52.0f, ry + 4.0f, 14.0f, 0.5f, kBlue, line, 0); /* (first or second) */
        }
        snprintf(line, sizeof(line), portTrGame("%d BP"), itemDataTable[e->id].bp_cost);
        text(x + LIST_X1 - 2.0f, ry, 40.0f, 0.62f, c, line, 1);
        if (e->count > 1) {
            snprintf(line, sizeof(line), "x%d", e->count);
            text(nameRight, ry + 1.0f, 28.0f, 0.55f, c, line, 1);
            nameRight -= 30.0f;
        }
        nameOf(e->id, a, sizeof(a));
        text(x + LIST_X0 + 58.0f, ry, nameRight - (x + LIST_X0 + 58.0f) - 4.0f, 0.68f, c, a, 0);
    }
    /* more above or below: the game's list arrows (win_badge.c's: the red arrow and the L or R button it pages
       with), on the list's edge beside the card */
    if (sTop > 0 || sTop + v < sCount) {
        const f32 ax = x + CARD_X0 - 5.0f;
        winTexInit(*wp->res->data);
        if (sTop > 0) {
            winTexSet(0x17, (Vec){ax, y + LIST_TOP + 2.0f, 0.0f}, (Vec){-0.8f, -0.8f, -0.8f}, kWhite);
        }
        if (sTop + v < sCount) {
            winTexSet(0x17, (Vec){ax, y + footY() - 2.0f, 0.0f}, (Vec){0.8f, 0.8f, 0.8f}, kWhite);
        }
        if (sTop > 0) {
            icon(ICON_07E, ax, y + LIST_TOP - 14.0f, 0.45f, 0); /* (under the tabs' {Y}) */
        }
        if (sTop + v < sCount) {
            icon(ICON_080, ax, y + footY() + 14.0f, 0.45f, 0);
        }
        winFontInit();
    }
    /* the card */
    if (sTab == TAB_COMBINE) {
        const int ok = sFirst != 0 && sSecond != 0 && portBadgeComboRule(sFirst, sSecond) == PORT_COMBO_OK;
        const int bp = ok ? portBadgeComboCost(sFirst, sSecond) : 0;
        const f32 left = x + CARD_X0 + 8.0f, right = x + CARD_X1 - 8.0f;
        cardBadge(x, y, cardY(0.0f), "First badge", sFirst);
        cardBadge(x, y, cardY(44.0f), "Second badge", sSecond);
        text(left, y + cardY(88.0f), right - left, 0.55f, kDim, portTrGame("Combined badge"), 0);
        if (ok) {
            icon(PORT_ICON_BADGE_COMBO_PREVIEW, left + 12.0f, y + cardY(88.0f) - 31.0f * CARD_GROW, 0.5f, 0);
            snprintf(line, sizeof(line), portTrGame(sPieces ? "%d BP for %d Star Pieces" : "%d BP for %d coins"),
                     portLuigiChallengeCost(bp),
                     sPieces ? portBadgeComboPieces(bp) : portBadgeComboCoins(bp));
            text(left + 28.0f, y + cardY(88.0f) - 20.0f * CARD_GROW, right - left - 28.0f, 0.62f, kInk, line, 0);
        } else {
            text(left + 4.0f, y + cardY(88.0f) - 20.0f * CARD_GROW, right - left - 4.0f, 0.6f, kGrey,
                 portTrGame("(can't combine these)"), 0);
        }
        /* Pay with: its label as the others', the choice under it (the hand at it), the coin or the Star Piece
           before it */
        text(left, y + actTop(ACT_PAY), right - left, 0.55f, kDim, portTrGame("Pay with"), 0);
        icon(itemDataTable[sPieces ? ITEM_STAR_PIECE : ITEM_COIN].icon_id, left + 40.0f,
             y + actTop(ACT_PAY) - 29.0f * CARD_GROW, 0.4f, 0);
        snprintf(line, sizeof(line), portTrGame(sPieces ? "Star Pieces (%d held)" : "Coins (%d held)"),
                 p == NULL ? 0 : sPieces ? p->starPieceCount : p->coins);
        text(left + 54.0f, y + actTop(ACT_PAY) - 18.0f * CARD_GROW, right - left - 54.0f, 0.6f, kInk, line, 0);
        cardKey(x, y, actTop(ACT_GO), "Combine", sFocus == FOCUS_CARD && sAct == ACT_GO, !ok);
    } else {
        const f32 left = x + CARD_X0 + 8.0f, right = x + CARD_X1 - 8.0f;
        int pa = 0, pb = 0;
        text(left, y + cardY(0.0f), right - left - (sPick != 0 ? 56.0f : 0.0f), 0.55f, kDim,
             portTrGame("Combined badge"), 0);
        if (sPick == 0) {
            text(left + 4.0f, y + cardY(0.0f) - 20.0f * CARD_GROW, right - left - 4.0f, 0.6f, kGrey,
                 portTrGame("Pick one from the list."), 0);
        } else {
            icon(itemDataTable[sPick].icon_id, left + 12.0f, y + cardY(0.0f) - 31.0f * CARD_GROW, 0.5f, 0);
            snprintf(line, sizeof(line), portTrGame("%d BP"), itemDataTable[sPick].bp_cost);
            text(right, y + cardY(0.0f), 50.0f, 0.55f, kInk, line, 1);
            nameOf(sPick, a, sizeof(a));
            text(left + 28.0f, y + cardY(0.0f) - 20.0f * CARD_GROW, right - left - 28.0f, 0.62f, kInk, a, 0);
        }
        if (sPick != 0 && portBadgeComboPair(portBadgeComboIs(sPick), &pa, &pb)) {
            snprintf(line, sizeof(line), portTrGame("%d BP back to the two"), itemDataTable[sPick].bp_cost);
            text(left, y + cardY(52.0f), right - left, 0.55f, kDim, line, 0);
            for (i = 0; i < 2; i++) {
                const int id = i == 0 ? pa : pb;
                const f32 ty = y + cardY(72.0f + 24.0f * (f32)i);
                icon(itemDataTable[id].icon_id, left + 12.0f, ty - 11.0f * GROW, 0.5f, 0);
                nameOf(id, b, sizeof(b));
                text(left + 28.0f, ty, right - left - 28.0f, 0.62f, kInk, b, 0);
            }
        }
        cardKey(x, y, actTop(ACT_GO), "Split back", sFocus == FOCUS_CARD, sPick == 0);
    }
}

static const char* pageHelp(void) {
    char buf[600], desc[400];
    const char* note = NULL;
    if (sAnswer[0] != '\0') {
        snprintf(buf, sizeof(buf), "%s", sAnswer);
    } else if (sSaid != NULL) {
        snprintf(buf, sizeof(buf), "%s", portTrGame(sSaid));
    } else if (gPortCompanionMenu || portStateSyncOn()) {
        snprintf(buf, sizeof(buf), "%s",
                 portTrGame(gPortCompanionMenu ? "On the game's own screen only." : why(PORT_COMBO_ONLINE)));
    } else if (sFocus == FOCUS_CARD) {
        note = sTab == TAB_SPLIT        ? "Gives back its two badges, free. {A} twice."
               : sAct == ACT_PAY        ? "Coins (10 a BP of the result) or Star Pieces (one for every two BP)."
               : portBadgeStallLab() && !sAtStall ? kAtStall
                                        : "One badge that does both: their BP together, a quarter off. {A} twice.";
        snprintf(buf, sizeof(buf), "%s", portTrGame(note));
    } else if (sCount == 0) {
        snprintf(buf, sizeof(buf), "%s",
                 portTrGame(sTab == TAB_COMBINE ? "No badges in the bag." : "No combined badges yet."));
    } else {
        /* the badge's own description, as the game's Badges page has it; a grey one's reason on a page after it */
        const int id = sList[sCur].id, r = whyNot(id);
        msgText(itemDataTable[id].description, desc, sizeof(desc));
        if (r != PORT_COMBO_OK) {
            snprintf(buf, sizeof(buf), "%s\f%s", desc, portTrGame(why(r)));
        } else {
            snprintf(buf, sizeof(buf), "%s", desc);
        }
    }
    portPauseWrap(buf, sHelp, sizeof(sHelp)); /* (the help box's wrap: shorter lines when the R page mark shows) */
    return sHelp;
}

const PortPausePage gPortBadgeBuilder = {open, pageMain, pageDisp, pageHelp};

/* --- the frame --- */

#define PORT_HOOK(index, name) static const int kSlot_##name = index;
PORT_HOOK_LIST
#undef PORT_HOOK

/* --- the badge folder's stall (Lab badge_stall): his "Fold two badges into one" opens the Start menu on the
 * Badges tab with this page, once his talk is over and Mario is free --- */

static int sStallWant; /* frames left for the request (the Start menu opens a few frames after the talk) */

int portBadgeStallLab(void) {
    /* (no switch since settings merge 12: its on/off is Badge presets' "The badge folder's stall" row) */
    const int* on = portSettingsFind("badge_stall_on");
    return portLabOn("badge_stall") && (on == NULL || *on != 0);
}

int portBadgeStallOn(void) {
    return portBadgeStallLab() && portBadgeComboActive();
}

void portBadgeStallRequest(void) {
    sStallWant = portBadgeStallOn() ? 300 : 0;
    printf("[badges] stall: fold asked (%s)\n", sStallWant > 0 ? "the Badges page next" : "closed");
}

int portBadgeStallPoll(void) {
    return sStallWant > 0 && !gPortCompanionMenu && portBadgeStallOn();
}

int portBadgeStallOpen(void) {
    if (!portBadgeStallPoll()) {
        return 0;
    }
    sStallWant = 0;
    portPauseOpenPage(&gPortBadgeBuilder, PORT_BADGE_BUILDER_AT_STALL);
    printf("[badges] stall: the builder opened at the stall\n");
    return 1;
}

static void frameHook(void) {
    portBadgeComboFrame(); /* (the setting off: all split back; the tests' steps) */
    textsUpdate();
    if (sStallWant > 0 && --sStallWant == 0) {
        printf("[badges] stall: the fold request lapsed\n"); /* (the menu never opened: it stays shut later) */
    }
}

void portBadgeBuilderInit(void) {
    static int sDone;
    if (sDone) {
        return;
    }
    sDone = 1;
    portModHostAddHook(1, kSlot_marioStMain, (void*)frameHook);
}
