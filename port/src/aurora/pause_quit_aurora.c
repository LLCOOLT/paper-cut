/* The Start menu's Quit tab (port/include/port/pause_settings.h, PORT_PAUSE_QUIT_TAB): a small X at the end of
 * the tab row, after Settings ("a way to exit the game from the actual Start menu in game, just a
 * small tab that has an X"). A player who starts straight into the game (a launcher like RecompLauncher, Skip
 * the launcher) found only Alt+F4 to close it.
 *
 * Its page asks "Leave the game?", says what leaving costs (progress since the last save; quick resume's save
 * kept for the launcher's Continue; online play left first), and offers Back to file select, Back to the launcher,
 * Quit Paper Cut and Stay in the game: A on the tab, then A on a row (a click or a tap on each, the stick or the
 * arrow keys between them); B, or Stay, goes back to the tabs. Back to file select is port/include/port/
 * file_select_back.h's (the title, then the files, in this process: "quitting goes to the launcher, which is
 * slow"). Back to the launcher is port/include/port/launcher_back.h's (it opens the launcher even when the game
 * was started with the launcher skipped); Quit ends the game as its window's
 * close does (port/include/port/quit.h), once the memory card is idle. The cursor starts on Stay when there is
 * unsaved progress, else on Back to the launcher ("That's where it should be").
 *
 * On iOS (Apple's apps don't close themselves) the page has no Quit row (toLauncher below); Android has Quit, as
 * the handhelds (AYN Thor, Odin) have no other way out with a controller. Not on the web, nor on the second screen's
 * copy of the menu. In a replay's
 * playback the rows are there (the menu as recorded) but each says "Not during a replay."
 *
 * Tests: $TTYD_PAUSE_QUIT=1 presses Quit once the page is up (a row: the menu opened on the tab, its page shown,
 * the game closed cleanly); on a phone (or $TTYD_QUIT_TO_LAUNCHER=1) it presses Back to the launcher;
 * $TTYD_PAUSE_QUIT=files presses Back to file select. Flows aim at a row with "qrow:NAME" (portPauseQuitRowAt). */
#include "port/pause_settings.h"
#include "port/companion_menu.h"
#include "port/toggles.h" /* portDrawnLapsed: undrawn frames aren't a break */
#include "port/file_select_back.h"
#include "port/launcher_back.h"
#include "port/menu_buttons.h"
#include "port/menu_tap.h"
#include "port/quit.h"
#include "port/resume.h"
#include "port/statesync.h"
#include "port/text_scale.h"
#include "port/tr.h"
#include "manager/fontmgr.h"
#include "pmario_sound.h"
#include <demo/DEMOPad.h>
#include <dolphin/pad.h>
#include <dolphin/vi.h> /* (VIGetRetraceCount: when the page last ran and drew) */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef __APPLE__
#include <TargetConditionals.h>
#endif

#define PANEL_X (-270.0f)
#define PANEL_TOP 144.0f
#define PANEL_W 540.0f
#define PANEL_H 270.0f
#define NOTE_TOP 98.0f
#define NOTE_STEP 22.0f
#define NOTE_SCALE 0.62f
#define ROW_X (-190.0f)
#define ROW_TOP (-6.0f)     /* the first row's place at the highest (lower under long notes) */
#define ROW_STEP 28.0f
#define ROW_STEP_MIN 22.0f /* (the notes long, the text large: the rows closer, all inside the panel) */
#define ROWS_BOTTOM (-104.0f) /* the last row's place at the lowest: its letters inside the panel */
#define ROW_SCALE 0.8f

enum { ROW_FILES, ROW_LAUNCHER, ROW_QUIT, ROW_STAY, ROW_MAX };

static int sRow;         /* the cursor's row (ROW_*) while the page has it */
static int sAnswered;    /* 1: Quit chosen, 2: Back to the launcher, 3: Back to file select; said until it happens */
static const char* sWhy; /* why a row was refused (English), shown in the help box */
static int sHelpN;
static char sHelp[512];
static u32 sMainAt, sDrawnAt; /* the retrace the page last ran with the cursor in it, and last drew */
static unsigned sDrawnAtN; /* portDrawnCount() then (port/toggles.h) */

/* iOS: an app doesn't close itself, so the page has Back to the launcher and Stay only (Android has Quit: the
   activity finishes, android_pc.c's portAndroidFinish). $TTYD_QUIT_TO_LAUNCHER=1 does so on a desktop (tests:
   the phone's page in a touch build) */
static int toLauncher(void) {
#if defined(TARGET_OS_IPHONE) && TARGET_OS_IPHONE
    return 1;
#else
    static int sEnv = -1;
    if (sEnv < 0) {
        const char* e = getenv("TTYD_QUIT_TO_LAUNCHER");
        sEnv = e != NULL && e[0] == '1';
    }
    return sEnv;
#endif
}

/* the page's rows, top to bottom (no Quit on a phone) */
static int rowList(int* out) {
    int n = 0;
    out[n++] = ROW_FILES;
    out[n++] = ROW_LAUNCHER;
    if (!toLauncher()) {
        out[n++] = ROW_QUIT;
    }
    out[n++] = ROW_STAY;
    return n;
}

static int rowSlot(int row) {
    int list[ROW_MAX];
    const int n = rowList(list);
    int i;
    for (i = 0; i < n; i++) {
        if (list[i] == row) {
            return i;
        }
    }
    return 0;
}

static const char* rowName(int row) {
    return row == ROW_FILES      ? "Back to file select"
           : row == ROW_LAUNCHER ? "Back to the launcher"
           : row == ROW_QUIT     ? "Quit Paper Cut"
                                 : "Stay in the game";
}

int portPauseQuitShown(void) {
#if defined(__EMSCRIPTEN__)
    return 0;
#else
    return !gPortCompanionMenu;
#endif
}

/* what leaving costs, as the Back to the launcher question says it (English, translated where shown) */
static int notes(const char** out) {
    int n = 0;
    if (portLauncherBackUnsaved()) {
        out[n++] = "Progress since your last save will be lost.";
        if (portResumeHave()) {
            out[n++] = "The launcher's Continue can bring back quick resume's save.";
        }
    } else {
        out[n++] = "Everything is saved.";
    }
    if (portStateSyncOn()) {
        out[n++] = "You leave the online room first.";
    }
    return n;
}

/* where the rows go: under the notes, as they wrap now (the language, the text size), the four of them inside
   the panel; the first row's place and the step between them */
static f32 sRowTop = ROW_TOP, sRowStep = ROW_STEP;

static void layout(void) {
    const char* say[4];
    const int count = notes(say);
    char lines[3][PORT_PAUSE_WRAP_LINE];
    int list[ROW_MAX];
    const int rows = rowList(list);
    f32 ny = NOTE_TOP;
    int k;
    for (k = 0; k < count; k++) {
        ny -= NOTE_STEP * (f32)portPauseWrapLines(portTrGame(say[k]), PANEL_W - 60.0f,
                                                  NOTE_SCALE * portUiGameScaleK(0.75f, 0.75f * 1.5f), lines, 3);
        ny -= 6.0f;
    }
    sRowTop = ny - 8.0f < ROW_TOP ? ny - 8.0f : ROW_TOP;
    sRowStep = rows > 1 ? (sRowTop - ROWS_BOTTOM) / (f32)(rows - 1) : ROW_STEP;
    sRowStep = sRowStep > ROW_STEP ? ROW_STEP : sRowStep < ROW_STEP_MIN ? ROW_STEP_MIN : sRowStep;
}

static const char* rowHelp(void) {
    if (sWhy != NULL) {
        return sWhy;
    }
    if (sAnswered) {
        return sAnswered == 3   ? "On its way to the file select..."
               : sAnswered == 2 ? "On its way to the launcher..."
                                : "Closing Paper Cut...";
    }
    if (sRow == ROW_FILES) {
        return "The file select, without the launcher.";
    }
    if (sRow == ROW_LAUNCHER) {
        return "The launcher's screen, without closing Paper Cut (even if you skip the launcher at start).";
    }
    return sRow == ROW_QUIT ? "Closes Paper Cut, as closing its window does." : "Back to the game.";
}

/* the help box: the selected row's note (a tag of its own each change, so the box takes it again) */
static void help(WindowWork* wp) {
    static const char* sShown;
    const char* text = rowHelp();
    if (text == sShown) {
        return;
    }
    sShown = text;
    sHelpN++;
    portPauseWrap(portTrGame(text), sHelp, sizeof(sHelp));
    winMsgEntry(wp, 0, (sHelpN & 1) ? "pc_menu_quit_a" : "pc_menu_quit_b", 0);
}

/* the hand at the cursor's row (the page's own units: win_root.c adds the page's slide) */
static void pointAt(WindowWork* wp) {
    wp->helpTgtX = ROW_X - 30.0f;
    wp->helpTgtY = sRowTop - (f32)rowSlot(sRow) * sRowStep - 10.0f;
    help(wp);
}

void portPauseQuitInit2(WindowWork* wp) {
    wp->flags |= WIN_FLAG_SUBMENU;
    sAnswered = 0;
    sWhy = NULL;
    sRow = portLauncherBackUnsaved() ? ROW_STAY : ROW_LAUNCHER;
    layout();
    printf("[quit] the Start menu's question (%s)\n", portLauncherBackUnsaved() ? "progress since the last save" : "saved");
    fflush(stdout);
    pointAt(wp);
}

static s32 choose(WindowWork* wp) {
    if (sRow == ROW_STAY) {
        psndSFXOn((const char*)0x20013);
        printf("[quit] the Start menu's question: stay\n");
        fflush(stdout);
        return -1;
    }
    psndSFXOn((const char*)0x20012);
    if (sRow == ROW_FILES) {
        if (!portFileSelectBackRequest(&sWhy)) {
            printf("[quit] the Start menu's question: refused (%s)\n", sWhy != NULL ? sWhy : "?");
            fflush(stdout);
            pointAt(wp);
            return 0;
        }
        printf("[quit] confirmed (the Start menu): back to file select\n");
        fflush(stdout);
        sAnswered = 3;
        pointAt(wp);
        return 0; /* (the page stays, saying so, until the game goes back to its title: file_select_back_aurora.c) */
    }
    if (sRow == ROW_LAUNCHER) {
        if (!portLauncherBackRequest(&sWhy)) {
            printf("[quit] the Start menu's question: refused (%s)\n", sWhy != NULL ? sWhy : "?");
            fflush(stdout);
            pointAt(wp);
            return 0;
        }
        printf("[quit] confirmed (the Start menu): back to the launcher\n");
        fflush(stdout);
        sAnswered = 2;
        pointAt(wp);
        return 0; /* (the page stays, saying so, until the game goes back to its title: launcher_back_aurora.c) */
    }
    if (!portQuitRequest(&sWhy)) {
        printf("[quit] the Start menu's question: refused (%s)\n", sWhy != NULL ? sWhy : "?");
        fflush(stdout);
        pointAt(wp);
        return 0;
    }
    printf("[quit] confirmed (the Start menu)\n");
    fflush(stdout);
    sAnswered = 1;
    pointAt(wp);
    return 0; /* (the page stays, saying so, until the window's close comes: a save under way finishes first) */
}

s32 portPauseQuitMain(WindowWork* wp) {
    static int sFrames;
    float rowY[ROW_MAX];
    int list[ROW_MAX];
    const int count = rowList(list);
    int confirm = 0, picked, i;
    sMainAt = VIGetRetraceCount();
    layout();
    if (sAnswered) {
        return 0; /* (the game closes, or goes to the launcher, once the card is idle) */
    }
    if (wp->buttonTrg & PAD_BUTTON_B) {
        psndSFXOn((const char*)0x20013);
        return -1;
    }
    for (i = 0; i < count; i++) {
        rowY[i] = sRowTop - (f32)i * sRowStep - 12.0f;
    }
    /* the mouse and a finger: the row under the pointer, a click or tap on the chosen one is A */
    picked = portMenuPickRow(count, rowY, ROW_X - 40.0f, ROW_X + 360.0f, sRowTop - count * sRowStep, sRowTop + 10.0f,
                             rowSlot(sRow), &confirm, "quit");
    if (picked >= 0 && picked < count && list[picked] != sRow) {
        sRow = list[picked];
        sWhy = NULL;
        psndSFXOn((const char*)0x20005);
        pointAt(wp);
    }
    if (wp->dirRep & (DEMO_STICK_UP | DEMO_STICK_DOWN)) {
        const int at = rowSlot(sRow);
        sRow = list[(wp->dirRep & DEMO_STICK_UP) ? (at + count - 1) % count : (at + 1) % count];
        sWhy = NULL;
        psndSFXOn((const char*)0x20005);
        pointAt(wp);
    }
    {
        /* tests: Quit pressed once the page has been up a moment ($TTYD_PAUSE_QUIT) */
        static const char* sTest = (const char*)1;
        if (sTest == (const char*)1) {
            sTest = getenv("TTYD_PAUSE_QUIT");
        }
        if (sTest != NULL && ++sFrames == 30) {
            const int files = strcmp(sTest, "files") == 0;
            printf("[quit] test: %s pressed ($TTYD_PAUSE_QUIT)\n", files ? "Back to file select" : "Quit");
            fflush(stdout);
            sRow = files ? ROW_FILES : toLauncher() ? ROW_LAUNCHER : ROW_QUIT;
            confirm = 1;
        }
    }
    if ((wp->buttonTrg & PAD_BUTTON_A) || confirm) {
        return choose(wp);
    }
    help(wp);
    return 0;
}

static void textAt(f32 x, f32 y, f32 w, f32 s, GXColor c, const char* t) {
    const f32 full = (f32)FontGetMessageWidth(t);
    s *= portUiGameScaleK(0.75f, 0.75f * 1.5f);
    {
        const f32 k = full > 0.0f && full * s > w ? w / full : s;
        winFontInit();
        winFontSet((Vec){x, y, 0.0f}, (Vec){k, s, s}, c, "%s", t);
    }
}

void portPauseQuitDisp(s32 camId, WindowWork* wp, s32 idx) {
    const f32 x = wp->menu[idx].x;
    const f32 y = wp->menu[idx].y;
    const int inside = wp->active == PORT_PAUSE_QUIT_TAB + 11;
    const GXColor black = {0x00, 0x00, 0x00, 0xFF}, heading = {0x5A, 0x10, 0x10, 0xFF},
                  warn = {0xA0, 0x18, 0x20, 0xFF}, grey = {0x60, 0x60, 0x60, 0xFF};
    const char* say[4];
    const int count = notes(say);
    int list[ROW_MAX];
    const int rows = rowList(list);
    char lines[3][PORT_PAUSE_WRAP_LINE];
    f32 ny = y + NOTE_TOP;
    int k, i;
    (void)camId;
    sDrawnAt = VIGetRetraceCount();
    sDrawnAtN = portDrawnCount();
    layout();
    winBgGX(wp, PORT_PAUSE_QUIT_TAB, x, y);
    winKirinukiGX(wp, 0, x + PANEL_X, y + PANEL_TOP, PANEL_W, PANEL_H);
    textAt(x + PANEL_X + 24.0f, y + PANEL_TOP - 14.0f, PANEL_W - 48.0f, 0.8f, heading,
           portTrGame("Leave the game?"));
    for (k = 0; k < count; k++) {
        const int n = portPauseWrapLines(portTrGame(say[k]), PANEL_W - 60.0f,
                                         NOTE_SCALE * portUiGameScaleK(0.75f, 0.75f * 1.5f), lines, 3);
        for (i = 0; i < n; i++) {
            textAt(x + PANEL_X + 30.0f, ny, PANEL_W - 60.0f, NOTE_SCALE, k == 0 && portLauncherBackUnsaved() ? warn : black,
                   lines[i]);
            ny -= NOTE_STEP;
        }
        ny -= 6.0f;
    }
    for (i = 0; i < rows; i++) {
        const int on = inside && list[i] == sRow;
        textAt(x + ROW_X, y + sRowTop - (f32)i * sRowStep, 360.0f, ROW_SCALE,
               sAnswered && list[i] != sRow ? grey : on || !inside ? black : grey, portTrGame(rowName(list[i])));
    }
}

const char* portPauseQuitMsg(const char* tag) {
    if (strcmp(tag, "pc_menu_quit") == 0) {
        static char sTab[256];
        portPauseWrap(portTrGame(toLauncher() ? "Back to file select or the launcher. It asks first, and says if there is "
                                                "progress since your last save."
                                              : "Back to file select or the launcher, or quit Paper Cut. It asks first, and "
                                                "says if there is progress since your last save."),
                      sTab, sizeof(sTab));
        return sTab;
    }
    if (strncmp(tag, "pc_menu_quit_", 13) == 0) {
        return sHelp; /* the selected row's */
    }
    return NULL;
}

/* flows' "qrow:NAME" (port/src/common/flows_pc.c): the row's middle in the page's units, while the page has the
 * cursor and is drawn; NAME as rowName's English, or its place from 0 */
int portPauseQuitRowAt(const char* want, float* gx, float* gy) {
    int list[ROW_MAX];
    const int n = rowList(list);
    int i;
    if (sAnswered || VIGetRetraceCount() - sMainAt > 2u || portDrawnLapsed((unsigned)VIGetRetraceCount(), sDrawnAt, sDrawnAtN, 2u)) {
        return 0;
    }
    for (i = 0; i < n; i++) {
        if (strcmp(want, rowName(list[i])) == 0 || (want[0] >= '0' && want[0] <= '9' && atoi(want) == i)) {
            portFlowsRowCursor(list[i] == sRow); /* (the first press on another row selects it, the next is A) */
            *gx = ROW_X + 120.0f;
            *gy = sRowTop - (f32)i * sRowStep - 12.0f;
            return 1;
        }
    }
    return 0;
}
