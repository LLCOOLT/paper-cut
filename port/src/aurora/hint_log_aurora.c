/* The Journal's book of Merluvlee's hints (port/include/port/hint_log.h): Notes > "Merluvlee's hints", as the
 * remake's Log > Memo. Two pages of the Tattle Log's book: on the left, the hints she told on this file, Star Pieces
 * or Shine Sprites (two keys over the list), a row each with its place and "Found" once its piece is picked up; on
 * the right, the hint under the hand in her own words (the disc's text, the game's language) and whether it is
 * found. Up and down (the wheel, a hover, a click, a tap) move the hand, left and right (or a key's click or tap)
 * change the kind, L and R a page of the list, A (or a click or tap on the right page) her next words when they
 * don't fit at once, B back to Notes, Start closes the menu. Draw-only: it reads the game's flags, never changes
 * them, and keeps the game's random numbers as they were (the font takes two a letter). */
#include "port/hint_log.h"
#include "port/menu_tap.h"
#include "port/place_names.h"
#include "port/platform.h"
#include "port/text_scale.h"
#include "port/tr.h"
#include "port/ui_kit.h"
#include "data/item_data.h"
#include "driver/msgdrv.h"
#include "icon_ids.h"
#include "mario/mario_pouch.h"
#include "pmario_sound.h"
#include "version.h"
#include "win/win_main.h"
#include <demo/DEMOPad.h>
#include <dolphin/pad.h>
#include <stdio.h>
#include <string.h>

/* the book's top left, from the Journal's (x, y): where the Tattle Log's is (journal_notes_aurora.c's) */
#define BOOK_DX (-170.0f)
#define BOOK_DY 130.0f
static const float kPageX[2] = {20.0f, 250.0f};
#define PAGE_W 186.0f
#define PAGE_H 236.0f
#define INK 0x201810FFu
#define HEAD 0x902820FFu

/* the left page: the title, the two keys, then the rows (Large text: taller rows, fewer a page) */
#define KEY_TOP 26.0f
#define KEY_H 24.0f
#define KEY_W 90.0f
#define LIST_TOP 62.0f
static float sGrow = 1.0f;
#define ROW_H (22.0f * sGrow)
#define WORDS_TOP 60.0f /* the right page's words, under its heading and status */
#define WORDS_SCALE 0.5f

static const char* const kKindName[PORT_HINT_KINDS] = {"Star Pieces", "Shine Sprites"};
static const char* const kKindLog[PORT_HINT_KINDS] = {"star piece", "shine sprite"};
static const int kKindItem[PORT_HINT_KINDS] = {ITEM_STAR_PIECE, ITEM_SHINE_SPRITE};

static int sOpen;
static int sKind;              /* the list shown */
static int sCursor[PORT_HINT_KINDS]; /* the hand in each list */
static int sTop[PORT_HINT_KINDS];    /* each list's first row shown */
static int sWordsPage;         /* the right page's page of her words */
static int sWordsPages = 1;
static int sLoggedKind = -1, sLoggedRow = -1;
static float sBookX = BOOK_DX, sBookY = BOOK_DY; /* where the book was last drawn */
static char sHelp[400];

static int rowsShown(void) {
    const int n = (int)((PAGE_H - LIST_TOP - 6.0f) / ROW_H);
    return n < 3 ? 3 : n;
}

static int listCount(int kind) {
    const int n = portHintLogCount(kind);
    return n < 0 ? 0 : n;
}

/* the row's place: the area's name in the game's words (its Tattle Log's), the remake's where Paper Cut renames it */
static void placeName(const char* map, int kind, char* out, size_t size) {
    char tag[32];
    const char* name = NULL;
    size_t o = 0;
    if (map != NULL && map[0] != '\0') {
        char area[4];
        snprintf(area, sizeof(area), "%.3s", map);
        name = portPlaceNameRemakeGame(area);
        if (name == NULL) {
            snprintf(tag, sizeof(tag), "menu_monosiri_%s", area);
            name = portMsgHas(tag) ? msgSearch(tag) : NULL;
        }
    }
    if (name == NULL) {
        name = portTrGame(kind == PORT_HINT_STAR_PIECE ? "Star Piece" : "Shine Sprite");
    }
    /* (one line: a name's line breaks are spaces, its control tags out) */
    while (*name != '\0' && o + 1 < size) {
        if (*name == '<') {
            while (*name != '\0' && *name != '>') {
                name++;
            }
            name += *name == '>';
            continue;
        }
        out[o++] = *name == '\n' ? ' ' : *name;
        name++;
    }
    out[o] = '\0';
}

/* the hand kept on a row, and that row in view */
static void clampList(int kind) {
    const int n = listCount(kind), shown = rowsShown();
    if (sCursor[kind] >= n) {
        sCursor[kind] = n - 1;
    }
    if (sCursor[kind] < 0) {
        sCursor[kind] = 0;
    }
    if (sTop[kind] > sCursor[kind]) {
        sTop[kind] = sCursor[kind];
    }
    if (sCursor[kind] >= sTop[kind] + shown) {
        sTop[kind] = sCursor[kind] - shown + 1;
    }
    if (sTop[kind] > n - shown) {
        sTop[kind] = n - shown;
    }
    if (sTop[kind] < 0) {
        sTop[kind] = 0;
    }
}

/* --- her words, in pages that fit the right page --- */

static char sWords[1600];
static int sWordsKind = -1, sWordsIdx = -1;
/* each page's boxes: [start, end) in sWords */
#define MAX_PAGES 8
static int sPageStart[MAX_PAGES], sPageEnd[MAX_PAGES];

/* one box of her words at (x, y), its lines' count (draw 0: counted only). Japanese keeps her own line breaks
 * (portHintLogText's tabs): each of her lines one line of the book, narrowed to the page if wider, never broken
 * again (a lone letter on a line of its own, "こえ|え"); the others' words wrap to the page */
static int wordsBox(f32 x, f32 y, const char* box, int draw) {
    char line[400];
    int lines = 0;
    if (box[0] == '\0') {
        return 0;
    }
    if (strchr(box, '\t') == NULL) {
        return draw ? portUiText(x, y, WORDS_SCALE, INK, PORT_UI_LEFT, PAGE_W, box)
                    : portUiTextLines(WORDS_SCALE, PAGE_W, box);
    }
    while (*box != '\0') {
        const char* end = strchr(box, '\t');
        const int len = end != NULL ? (int)(end - box) : (int)strlen(box);
        snprintf(line, sizeof(line), "%.*s", len, box);
        if (draw && line[0] != '\0') {
            portUiText(x, y - (f32)lines * 24.0f * WORDS_SCALE, WORDS_SCALE, INK, PORT_UI_LEFT | PORT_UI_SQUEEZE,
                       PAGE_W, line);
        }
        lines++;
        box += len + (end != NULL);
    }
    return lines;
}

/* the hint's words (a box of hers a paragraph: portHintLogText), packed into pages of the right page */
static void wordsBuild(int kind, int idx) {
    int i, lines = 0, page = 0, start = 0;
    const int perPage = (int)((PAGE_H - WORDS_TOP - 8.0f) / (24.0f * WORDS_SCALE));
    if (kind == sWordsKind && idx == sWordsIdx) {
        return;
    }
    sWordsKind = kind;
    sWordsIdx = idx;
    sWordsPage = 0;
    portHintLogText(kind, idx, sWords, (int)sizeof(sWords));
    /* pack the paragraphs into pages: as many whole as fit */
    sPageStart[0] = 0;
    for (i = 0;; i++) {
        if (sWords[i] == '\n' || sWords[i] == '\0') {
            char para[800];
            const int len = i - start;
            int need;
            snprintf(para, sizeof(para), "%.*s", len, sWords + start);
            need = wordsBox(0.0f, 0.0f, para, 0);
            if (lines > 0 && lines + need > perPage && page + 1 < MAX_PAGES) {
                sPageEnd[page] = start;
                page++;
                sPageStart[page] = start;
                lines = 0;
            }
            lines += need;
            if (sWords[i] == '\0') {
                break;
            }
            start = i + 1;
        }
    }
    sPageEnd[page] = i;
    sWordsPages = page + 1;
}

/* --- the entry --- */

static void logRow(void) {
    int idx = -1, flag = -1, found = 0;
    const char* map = "";
    if (sLoggedKind == sKind && sLoggedRow == sCursor[sKind]) {
        return;
    }
    sLoggedKind = sKind;
    sLoggedRow = sCursor[sKind];
    if (portHintLogEntry(sKind, sCursor[sKind], &idx, &flag, &found, &map)) {
        printf("[hints] book: %s hint %d (row %d): %s, flag %d, %s\n", kKindLog[sKind], idx, sCursor[sKind] + 1,
               map[0] != '\0' ? map : "?", flag, found ? "found" : "not found yet");
    } else {
        printf("[hints] book: no %s hints told\n", kKindLog[sKind]);
    }
    fflush(stdout);
}

void portHintLogBookOpen(struct WindowWork* wp) {
    int told[PORT_HINT_KINDS], found[PORT_HINT_KINDS], k;
    (void)wp;
    sOpen = 1;
    sGrow = portUiPageGrow();
    sWordsKind = sWordsIdx = -1;
    for (k = 0; k < PORT_HINT_KINDS; k++) {
        portHintLogTotals(k, &told[k], &found[k]);
        clampList(k);
    }
    if (told[sKind] == 0 && told[!sKind] > 0) {
        sKind = !sKind; /* (the kind she told of) */
    }
    sLoggedKind = sLoggedRow = -1;
    printf("[hints] book: %d star piece hints (%d found), %d shine sprite hints (%d found)\n", told[0], found[0],
           told[1], found[1]);
    fflush(stdout);
    logRow();
}

static void kindTo(int kind) {
    if (kind == sKind) {
        return;
    }
    sKind = kind;
    clampList(sKind);
    psndSFXOn(SFX_NAME_WORD(0x20035)); /* (a page turned) */
    printf("[hints] book: %s\n", kKindLog[sKind]);
    fflush(stdout);
}

static void move(int to) {
    const int n = listCount(sKind);
    if (n == 0) {
        return;
    }
    to = to < 0 ? 0 : to >= n ? n - 1 : to;
    if (to != sCursor[sKind]) {
        sCursor[sKind] = to;
        clampList(sKind);
        psndSFXOn(SFX_NAME_WORD(PORT_UI_SFX_MOVE));
    }
}

static void wordsNext(void) {
    if (sWordsPages > 1) {
        sWordsPage = (sWordsPage + 1) % sWordsPages;
        psndSFXOn(SFX_NAME_WORD(0x20035));
        printf("[hints] book: her words, page %d of %d\n", sWordsPage + 1, sWordsPages);
        fflush(stdout);
    }
}

static f32 rowY(int shownRow) {
    return LIST_TOP + ROW_H * (f32)shownRow;
}

/* the pointer: the kind keys, the list's rows, the right page */
static void pointer(void) {
    const f32 lx = sBookX + kPageX[0], rx = sBookX + kPageX[1];
    const int n = listCount(sKind), shown = rowsShown();
    f32 gx, gy;
    const int pt = portMenuPoint(&gx, &gy);
    int k;
    if (pt == 1) {
        for (k = 0; k < PORT_HINT_KINDS; k++) {
            const f32 kx = lx + (f32)k * (KEY_W + 6.0f), top = sBookY - KEY_TOP;
            if (gx >= kx - 2.0f && gx <= kx + KEY_W + 2.0f && gy <= top + 6.0f && gy >= top - KEY_H - 6.0f) {
                kindTo(k);
                return;
            }
        }
        if (gx >= rx - 10.0f && gx <= rx + PAGE_W + 10.0f && gy <= sBookY + 8.0f && gy >= sBookY - PAGE_H) {
            wordsNext(); /* (a click or tap on the right page: as A) */
            return;
        }
    }
    if (n > 0) {
        f32 ys[32];
        int count = 0, confirm = 0, picked;
        for (k = sTop[sKind]; k < n && count < shown && count < 32; k++, count++) {
            ys[count] = sBookY - rowY(count) - 7.0f;
        }
        picked = portMenuPickRow(count, ys, lx - 10.0f, lx + PAGE_W + 6.0f, ys[count - 1] - ROW_H / 2.0f,
                                 ys[0] + ROW_H / 2.0f, sCursor[sKind] - sTop[sKind], &confirm, "hints");
        if (picked >= 0 && picked < count) {
            move(sTop[sKind] + picked);
        }
    }
}

int portHintLogBookMain(struct WindowWork* wp) {
    const int n = listCount(sKind);
    int idx = -1;
    if (!sOpen) {
        portHintLogBookOpen(wp); /* (a save state loaded in here) */
    }
    if (wp->buttonTrg & PAD_BUTTON_START) {
        sOpen = 0;
        return -2;
    }
    if (wp->buttonTrg & PAD_BUTTON_B) {
        psndSFXOn(SFX_NAME_WORD(PORT_UI_SFX_BACK));
        sOpen = 0;
        printf("[hints] book: back to Notes\n");
        fflush(stdout);
        return -1;
    }
    pointer();
    if (wp->dirRep & DEMO_STICK_DOWN) {
        move(sCursor[sKind] + 1);
    } else if (wp->dirRep & DEMO_STICK_UP) {
        move(sCursor[sKind] - 1);
    } else if (wp->dirRep & (DEMO_STICK_LEFT | DEMO_STICK_RIGHT)) {
        kindTo((wp->dirRep & DEMO_STICK_LEFT) ? PORT_HINT_STAR_PIECE : PORT_HINT_SHINE_SPRITE);
    } else if ((wp->buttonTrg | wp->buttonRep) & PAD_TRIGGER_R) {
        move(sCursor[sKind] + rowsShown());
    } else if ((wp->buttonTrg | wp->buttonRep) & PAD_TRIGGER_L) {
        move(sCursor[sKind] - rowsShown());
    } else if (wp->buttonTrg & PAD_BUTTON_A) {
        if (sWordsPages > 1) {
            wordsNext();
        } else {
            psndSFXOn(SFX_NAME_WORD(PORT_UI_SFX_CANT));
        }
    }
    clampList(sKind);
    logRow();
    if (portHintLogEntry(sKind, sCursor[sKind], &idx, NULL, NULL, NULL)) {
        wordsBuild(sKind, idx);
    } else {
        sWordsPages = 1;
        sWordsKind = sWordsIdx = -1;
    }
    /* the help box beside the hand's row */
    wp->helpTgtX = BOOK_DX + kPageX[0] - 16.0f;
    wp->helpTgtY = BOOK_DY - rowY(n > 0 ? sCursor[sKind] - sTop[sKind] : 0) - 4.0f;
    snprintf(sHelp, sizeof(sHelp), "%s",
             portTrGame(sWordsPages > 1 ? "Up and down: a hint. Left and right: Star Pieces or Shine Sprites. "
                                          "{A}: her next words. {B}: back."
                                        : "Up and down: a hint. Left and right: Star Pieces or Shine Sprites. "
                                          "{B}: back."));
    return 0;
}

const char* portHintLogBookHelp(void) {
    return sHelp;
}

void portHintLogBookClose(void) {
    sOpen = 0;
}

/* --- drawing --- */

static void rightDisp(f32 rx, f32 by) {
    int idx = -1, flag = -1, found = 0;
    const char* map = "";
    char place[96], page[800];
    if (!portHintLogEntry(sKind, sCursor[sKind], &idx, &flag, &found, &map)) {
        portUiText(rx, by - 42.0f, 0.52f, INK, PORT_UI_LEFT, PAGE_W,
                   portTrGame("Merluvlee hasn't told you any yet. She reads the cards in the Rogueport Sewers."));
        return;
    }
    placeName(map, sKind, place, sizeof(place));
    winIconInit();
    winIconSet((s32)itemDataTable[kKindItem[sKind]].icon_id, (Vec){rx + 12.0f, by - 20.0f, 0.0f},
               (Vec){0.55f, 0.55f, 1.0f}, (GXColor){0xFF, 0xFF, 0xFF, 0xFF});
    portUiText(rx + 30.0f, by - 10.0f, 0.62f, HEAD, PORT_UI_SQUEEZE, PAGE_W - 30.0f, place);
    portUiText(rx + 30.0f, by - 32.0f, 0.52f, found ? PORT_UI_GOOD : PORT_UI_GOLD, PORT_UI_SQUEEZE, PAGE_W - 70.0f,
               portTrGame(found ? "Found" : "Not found yet"));
    if (sWordsPages > 1) {
        char at[16];
        snprintf(at, sizeof(at), "%d/%d", sWordsPage + 1, sWordsPages);
        portUiText(rx + PAGE_W, by - 32.0f, 0.52f, PORT_UI_DIM, PORT_UI_RIGHT, 40.0f, at);
    }
    wordsBuild(sKind, idx);
    if (sWordsPage >= sWordsPages) {
        sWordsPage = 0;
    }
    {
        /* the page's paragraphs, one under another */
        int at = sPageStart[sWordsPage];
        f32 y = by - WORDS_TOP;
        while (at < sPageEnd[sWordsPage] && sWords[at] != '\0') {
            int end = at;
            int lines;
            while (end < sPageEnd[sWordsPage] && sWords[end] != '\n' && sWords[end] != '\0') {
                end++;
            }
            snprintf(page, sizeof(page), "%.*s", end - at, sWords + at);
            lines = wordsBox(rx, y, page, 1);
            y -= (f32)lines * 24.0f * WORDS_SCALE + 4.0f;
            at = end + 1;
        }
    }
}

static void leftDisp(f32 lx, f32 by) {
    const int n = listCount(sKind), shown = rowsShown();
    int k, r;
    portUiText(lx, by - 6.0f, 0.62f, HEAD, PORT_UI_SQUEEZE, PAGE_W, portTrGame("Merluvlee's hints"));
    for (k = 0; k < PORT_HINT_KINDS; k++) {
        const f32 kx = lx + (f32)k * (KEY_W + 6.0f), top = by - KEY_TOP;
        int told, found;
        char label[64];
        portHintLogTotals(k, &told, &found);
        portUiKey(kx, top, KEY_W, KEY_H, k == sKind, 0xFF);
        snprintf(label, sizeof(label), "%s %d/%d", portTrGame(kKindName[k]), found, told);
        portUiText(kx + KEY_W / 2.0f, top - 5.0f, 0.46f, k == sKind ? INK : PORT_UI_HEAD,
                   PORT_UI_CENTRE | PORT_UI_SQUEEZE, KEY_W - 8.0f, label);
    }
    if (n == 0) {
        return;
    }
    {
        /* the chosen row's band over the spine into the right page, as the Notes book's */
        const u32 paint = 0xF0B84C00u;
        const f32 rx = sBookX + kPageX[1];
        portUiFlat(lx + 8.0f, by - rowY(sCursor[sKind] - sTop[sKind]) + 5.0f, rx - lx - 18.0f, ROW_H, paint | 0xE6u,
                   8.0f);
    }
    for (r = 0; r < shown && sTop[sKind] + r < n; r++) {
        const int row = sTop[sKind] + r;
        const f32 y = by - rowY(r);
        int idx, flag, found;
        const char* map = "";
        char place[96];
        if (!portHintLogEntry(sKind, row, &idx, &flag, &found, &map)) {
            break;
        }
        placeName(map, sKind, place, sizeof(place));
        winIconInit();
        winIconSet((s32)itemDataTable[kKindItem[sKind]].icon_id, (Vec){lx + 16.0f, y - 9.0f, 0.0f},
                   (Vec){0.36f * sGrow, 0.36f * sGrow, 1.0f},
                   found ? (GXColor){0x90, 0x90, 0x90, 0xFF} : (GXColor){0xFF, 0xFF, 0xFF, 0xFF});
        portUiText(lx + 30.0f, y, 0.54f * sGrow, row == sCursor[sKind] ? PORT_UI_BLUE : found ? PORT_UI_DIM : INK,
                   PORT_UI_SQUEEZE, PAGE_W - 30.0f - 56.0f, place);
        if (found) {
            portUiText(lx + PAGE_W, y - 1.0f, 0.5f * sGrow, PORT_UI_GOOD, PORT_UI_RIGHT | PORT_UI_SQUEEZE, 54.0f,
                       portTrGame("Found"));
        }
        if (row == sCursor[sKind]) {
            portUiCursor(lx - 4.0f, y - 7.0f);
        }
    }
    /* more above or below: the book's arrows on the list's edge */
    if (sTop[sKind] > 0) {
        winIconInit();
        winIconSet(ICON_07E, (Vec){lx + PAGE_W / 2.0f, by - LIST_TOP + 12.0f, 0.0f}, (Vec){0.4f, 0.4f, 0.4f},
                   (GXColor){0xFF, 0xFF, 0xFF, 0xFF});
    }
    if (sTop[sKind] + shown < n) {
        winIconInit();
        winIconSet(ICON_080, (Vec){lx + PAGE_W / 2.0f, by - rowY(shown) + 4.0f, 0.0f}, (Vec){0.4f, 0.4f, 0.4f},
                   (GXColor){0xFF, 0xFF, 0xFF, 0xFF});
    }
}

void portHintLogBookDisp(struct WindowWork* wp, float x, float y) {
    const f32 bx = x + BOOK_DX, by = y + BOOK_DY;
    const u32 seed = portRandState(); /* (the font's random numbers: as they were) */
    int told, found;
    char count[32];
    sBookX = bx;
    sBookY = by;
    winBookGX(wp, 1, bx, by);
    leftDisp(bx + kPageX[0], by);
    rightDisp(bx + kPageX[1], by);
    /* the label beside the book, as the Tattle Log's count's: the kind's found of told */
    portHintLogTotals(sKind, &told, &found);
    winKirinukiGX(wp, 0, bx - 110.0f, by - 160.0f, 106.0f, 60.0f);
    portUiText(bx - 57.0f, by - 168.0f, 0.55f, 0x000000FFu, PORT_UI_CENTRE | PORT_UI_SQUEEZE, 92.0f,
               portTrGame(kKindName[sKind]));
    snprintf(count, sizeof(count), "%d/%d", found, told);
    portUiText(bx - 57.0f, by - 190.0f, 0.62f, 0x000000FFu, PORT_UI_CENTRE, 92.0f, count);
    portRandSetState(seed);
}
