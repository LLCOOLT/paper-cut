/* The golden Whacka Bump (port/include/port/gold_bump.h): its words and its picture, both made on the device: the linked
 * remake's own, or for the trophy without one the disc's Whacka Bump in gold. */
#include "port/gold_bump.h"
#include "port/badge_builder.h" /* portDecodeGameIcon */
#include "port/mod_host.h"      /* portModsSetMessage */
#include "port/postgame_extra.h"
#include "port/practice.h"  /* portPracticeUserDir */
#include "port/remake_elf.h"
#include "port/remake_names.h"
#include "port/remake_text.h"
#include "port/remake_vivian.h" /* portRemakeVivianLinked: the linked folder has its texts (looked at once a second) */
#include "mario/mariost.h"

#include <stdio.h>
#include <string.h>

/* the remake's two texts, by their files' names and their labels' keys */
#define NAME_FILE "global"
#define NAME_KEY "#h8aeba33db63073b8"
#define DESC_FILE "item"
#define DESC_KEY "#h9259a0cab5987534"
#define DESC_COLS 30 /* an item's description, as the game's */
#define NAME_TAG "pc_in_16e" /* (portItemsInit's tags for this id) */
#define DESC_TAG "pc_msg_16e"

/* the text of the file's label that answers key, in lang, on one line where the language has spaces; 0 none */
static int remakeText(int lang, const char* file, const char* key, char* out, size_t size) {
    PortRemakeMsbt* m = portRemakeMsbtLoad(lang, file);
    const int keepLines = lang == PORT_REMAKE_LANG_JA;
    const int count = m != NULL ? portRemakeMsbtCount(m) : 0;
    char label[128];
    int i, n = -1;
    char* p;
    for (i = 0; i < count; i++) {
        if (portRemakeMsbtLabelOf(m, i, label, sizeof(label)) > 0 && rtNameEq(key, label)) {
            n = portRemakeMsbtText(m, i, PORT_REMAKE_TAGS_DROP, out, size);
            break;
        }
    }
    portRemakeMsbtFree(m);
    if (n <= 0 || n >= (int)size) {
        return 0;
    }
    for (p = out; *p != '\0' && !keepLines; p++) {
        if (*p == '\n') {
            *p = ' ';
        }
    }
    return 1;
}

static int readTexts(int lang) {
    char name[96], desc[400];
    if (!remakeText(lang, NAME_FILE, NAME_KEY, name, sizeof(name)) ||
        !remakeText(lang, DESC_FILE, DESC_KEY, desc, sizeof(desc))) {
        return 0;
    }
    portModsSetMessage(NAME_TAG, name);
    portModsSetMessage(DESC_TAG, lang == PORT_REMAKE_LANG_JA ? desc : portGameLayout(desc, DESC_COLS, 0));
    return 1;
}

static int sPicture;  /* the remake's picture is read */
static int sPictures; /* counts the pictures' changes (portGoldBumpIcon makes its texture again) */

void portGoldBumpFrame(void) {
    static int sKey = -1, sPictureKey;
    static int sWas = -1, sNames;
#if VERSION <= VERSION_JP
    const int lang = PORT_REMAKE_LANG_JA;
#else
    const int lang = gp != NULL ? (int)gp->language : PORT_REMAKE_LANG_EN; /* (the game's numbers are the reader's) */
#endif
    /* read only for a file that needs it: the win made, or its floor */
    const int wanted = gp != NULL && (portPitWhackaBeaten() || strcmp(gp->currentMapName, "jon_06") == 0);
    int linked, key;
    if (!wanted) {
        return;
    }
    /* (the names: a first launch with the remake linked still makes them; the texts' folders are known by them) */
    linked = portRemakeVivianLinked() && rtRemakeVersion() == RT_REMAKE_SUPPORTED;
    if (linked && !rtNamesReady()) {
        if (!sNames) {
            sNames = 1; /* (with every remake setting off nothing else reads or makes them) */
            if (!rtNamesLoad(portPracticeUserDir())) {
                rtNamesBuildAsync(portPracticeUserDir());
            }
        }
        linked = rtNamesReady();
    }
    key = linked ? 1 + lang : 0;
    if (key != sKey) {
        sKey = key;
        if (linked) {
            /* (a language the folder hasn't: English) */
            linked = readTexts(lang) || readTexts(PORT_REMAKE_LANG_EN);
        }
        portGoldBumpSetLinked(linked ? NAME_TAG : NULL, linked ? DESC_TAG : NULL);
        if (linked != sPictureKey) {
            sPictureKey = linked;
            sPicture = linked && portGoldBumpReadPicture();
            sPictures++;
        }
        printf("[gold bump] remake %s (language %d), picture %s\n", linked ? "linked: its words read" : "not linked",
               lang, sPicture ? "the remake's" : "the disc's in gold");
        fflush(stdout);
        sWas = -1;
    }
    portGoldBumpKeep();
    if (portGoldBumpOwned() != sWas) {
        sWas = portGoldBumpOwned();
        printf("[gold bump] in the Important Things: %s\n", sWas ? "yes" : "no");
        fflush(stdout);
    }
}

/* --- its picture --- */

/* the disc's picture in polished gold, GOLD_UP times its size: its brightness, smoothed, says what's body, line and rim;
 * on that a round thing's light from the upper right (its lines are on the left): a white highlight, a rich yellow, an
 * amber shade, the lines and the rim a dark brown gold. src: RGBA rows, w x h; out: w x h x GOLD_UP squared */
#define GOLD_UP 4

static void goldRamp(int v, unsigned char* out) {
    static const short kRamp[6][4] = {{0, 84, 38, 0},     {60, 150, 84, 0},   {130, 222, 156, 0},
                                      {185, 255, 208, 12}, {225, 255, 238, 90}, {255, 255, 255, 236}};
    int k = 0, c;
    v = v < 0 ? 0 : v > 255 ? 255 : v;
    while (k < 4 && v > kRamp[k + 1][0]) {
        k++;
    }
    for (c = 0; c < 3; c++) {
        out[c] = (unsigned char)(kRamp[k][c + 1] + (kRamp[k + 1][c + 1] - kRamp[k][c + 1]) * (v - kRamp[k][0]) /
                                                       (kRamp[k + 1][0] - kRamp[k][0]));
    }
}

static int clampTo(int v, int lo, int hi) {
    return v < lo ? lo : v > hi ? hi : v;
}

static void goldPicture(const unsigned char* src, int w, int h, unsigned char* out) {
    int x, y, k, x0 = w, x1 = 0, y0 = h, y1 = 0;
    for (y = 0; y < h; y++) { /* where the bump is in the picture */
        for (x = 0; x < w; x++) {
            if (src[(y * w + x) * 4 + 3] > 127) {
                x0 = x < x0 ? x : x0;
                x1 = x + 1 > x1 ? x + 1 : x1;
                y0 = y < y0 ? y : y0;
                y1 = y + 1 > y1 ? y + 1 : y1;
            }
        }
    }
    if (x1 <= x0 || y1 <= y0) {
        x0 = y0 = 0;
        x1 = w;
        y1 = h;
    }
    for (y = 0; y < h * GOLD_UP; y++) {
        for (x = 0; x < w * GOLD_UP; x++, out += 4) {
            /* (eighths of a source pixel) */
            const int fx = clampTo((2 * x + 1) * 8 / (2 * GOLD_UP) - 4, 0, (w - 1) * 8);
            const int fy = clampTo((2 * y + 1) * 8 / (2 * GOLD_UP) - 4, 0, (h - 1) * 8);
            /* (-256 to 256 across the bump) */
            const int nx = ((2 * x + 1) * 256 / GOLD_UP - (x0 + x1) * 256) / (x1 - x0);
            const int ny = ((2 * y + 1) * 256 / GOLD_UP - (y0 + y1) * 256) / (y1 - y0);
            const int far = ((nx - 70) * (nx - 70) + (ny + 60) * (ny + 60)) / 256; /* from the light */
            const int edge = (nx * nx + ny * ny) / 256;
            int light = 226 - far * 7 / 16, sum = 0, alpha = 0, body, v;
            for (k = 0; k < 4; k++) {
                const int px = clampTo((fx >> 3) + (k & 1), 0, w - 1), py = clampTo((fy >> 3) + (k >> 1), 0, h - 1);
                const int part = ((k & 1) ? fx & 7 : 8 - (fx & 7)) * ((k >> 1) ? fy & 7 : 8 - (fy & 7));
                const unsigned char* p = src + (py * w + px) * 4;
                alpha += p[3] * part;
                sum += ((p[0] * 77 + p[1] * 150 + p[2] * 29) >> 8) * p[3] * part;
            }
            if (alpha == 0) {
                memset(out, 0, 4);
                continue;
            }
            if (nx < ny && edge > 110) {
                light += (edge - 110) * 60 / 146; /* thrown back up on the far side */
            }
            body = (clampTo(sum / alpha, 48, 231) - 48) * 256 / (231 - 48);
            body = body < 200 ? body * body / 256 : body; /* (the lines darker) */
            body = clampTo(body * 9 / 8, 0, 256);
            v = light * body / 256;
            if (far < 26 && body > 170 && v < 268 - far * 2) {
                v = 268 - far * 2; /* the highlight */
            }
            goldRamp(v, out);
            out[3] = (unsigned char)(alpha / 64);
        }
    }
}

const void* portGoldBumpIcon(unsigned iconId, const void* gameTex, int gameFmt, int gameW, int gameH, int* w, int* h) {
    enum { GAME = 128, SIDE = 256 };
    static unsigned char sGame[GAME * GAME * 4], sRgba[SIDE * SIDE * 4], sTex[SIDE * SIDE * 4];
    static const void* sFrom;
    static int sFromPicture = -1, sW, sH, sOk;
    int x, y;
    if (iconId != PORT_ICON_GOLD_BUMP || gameTex == NULL || gameW <= 0 || gameH <= 0 || gameW > GAME || gameH > GAME) {
        return NULL;
    }
    if (sFrom != gameTex || sFromPicture != sPictures) {
        sFrom = gameTex;
        sFromPicture = sPictures;
        sOk = portDecodeGameIcon(gameTex, gameFmt, gameW, gameH, sGame);
        if (sOk && !(sPicture && portGoldBumpFitPicture(sGame, gameW, gameH, sRgba, (int)sizeof(sRgba), &sW, &sH))) {
            sW = gameW * GOLD_UP;
            sH = gameH * GOLD_UP;
            sOk = sW <= SIDE && sH <= SIDE;
            if (sOk) {
                goldPicture(sGame, gameW, gameH, sRgba);
            }
        }
        sOk = sOk && (sW & 3) == 0 && (sH & 3) == 0;
        for (y = 0; sOk && y < sH; y++) { /* GX RGBA8's 4x4 tiles: AR then GB */
            for (x = 0; x < sW; x++) {
                const unsigned char* p = sRgba + ((size_t)y * sW + x) * 4;
                const int t = (y & 3) * 4 + (x & 3);
                unsigned char* tile = sTex + ((size_t)(y >> 2) * (sW / 4) + (x >> 2)) * 64;
                tile[t * 2] = p[3];
                tile[t * 2 + 1] = p[0];
                tile[32 + t * 2] = p[1];
                tile[32 + t * 2 + 1] = p[2];
            }
        }
        printf("[gold bump] icon: %s (%d x %d)\n",
               !sOk ? "the disc's picture can't be read" : sPicture ? "the remake's picture" : "the disc's in gold",
               sW, sH);
        fflush(stdout);
    }
    if (!sOk) {
        return NULL;
    }
    *w = sW;
    *h = sH;
    return sTex;
}
