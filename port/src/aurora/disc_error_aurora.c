/* A file of the game that can't be read (port/include/port/disc_error.h): the window over the held frame, and its
 * answer. {A} tries again, {Y} quits (the ways the window's close does); a click or a tap on either does the same. */
#include "port/disc_error.h"
#include "port/aurora_pc.h"
#include "port/menu_tap.h"
#include "port/mods.h" /* portModsFileFrom */
#include "port/offscreen.h"
#include "port/platform.h"
#include "port/quit.h"
#include "port/statesync.h"
#include "port/tr.h"
#include "port/ui_kit.h"
#include <SDL3/SDL.h>
#include <aurora/aurora.h>
#include <dolphin/pad.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define W 440.0f
#define TOP 86.0f
#define KEYS_Y (TOP - 108.0f) /* the answers' line */
#define ID "discerror"
#define QUIET 30 /* frames before a press counts: what was being pressed as it came up is no answer */
#define AWAY_MS 3000 /* online: the question up this long is said to the others */

const char* portAuroraDiscPath(void);

static int sFrames;
static Uint64 sUpAt; /* the question's first frame */
static int sAwaySaid;

/* a host whose room a guest can go on with */
static int passesOn(void) {
    return portStateSyncMe() == 1 && portStateSyncSuccessionCan(0);
}

/* Online, the question holds this game alone. The others waited for it 8 seconds and then lost it as a game gone silent:
 * they are told after a moment that this player stepped away, as when a phone's app is put away (a guest's battle units
 * play on at once, their place kept), and that they're back once it's answered. A host a guest can follow says nothing:
 * the room goes on with that guest, and "stepped away" would have kept them all waiting for the drive instead. */
static void awayWhileAsked(int asked) {
    if (!asked) {
        if (sAwaySaid) {
            sAwaySaid = 0;
            portStateSyncBackground(PORT_SYNC_APP_BACK);
        }
        return;
    }
    if (!sAwaySaid && portStateSyncLinked() && SDL_GetTicks() - sUpAt >= AWAY_MS && !passesOn()) {
        sAwaySaid = 1;
        portStateSyncBackground(PORT_SYNC_APP_AWAY);
    }
}

/* A phone's app is in front again (the card put back in another app, say) and would say so: with the question still up
 * this game plays on no more than before. "Back" would let the others drop it after their 8 seconds, so it waits for
 * the answer. */
int portDiscErrorStaysAway(void) {
    if (!portDiscErrorUp() || !portStateSyncOn() || passesOn()) {
        return 0;
    }
    sAwaySaid = 1; /* (said by the app as it was put away, or by the question) */
    return 1;
}

/* the image's file name (or the mod's name, for a file it has in the disc's place), and the game's own name of the file */
static void names(char* out, size_t size) {
    const char* path = portAuroraDiscPath();
    const char* s;
    const char* name = path;
    const char* mod = portModsFileFrom(portDiscErrorFile());
    for (s = path; *s != '\0'; s++) {
        if (*s == '/' || *s == '\\') {
            name = s + 1;
        }
    }
    snprintf(out, size, "%s: %s", mod != NULL ? mod : name[0] != '\0' ? name : "?", portDiscErrorFile());
}

/* English keys, translated */
static const char kTitle[] = "Can't read the game";
static const char kBody[] = "Is its card, drive or network folder still connected?";

static void post(void) {
    char line[256];
    if (!portDiscErrorUp()) {
        return;
    }
    portUiPostFlat(ID "-dim", -portUiHalfWidth() - 8.0f, 248.0f, 2.0f * portUiHalfWidth() + 16.0f, 496.0f, 0x000000A0u,
                   0.0f);
    portUiPostWindowKind(ID, PORT_UI_WIN_MENU, -W / 2.0f, TOP, W, 140.0f, PORT_UI_WHITE);
    portUiPostTitle(ID, 0.0f, TOP + 14.0f, 280.0f, portUiGameText(kTitle));
    names(line, sizeof(line));
    portUiPostText(ID, 0.0f, TOP - 28.0f, 0.6f, PORT_UI_INK, PORT_UI_CENTRE | PORT_UI_SQUEEZE, W - 40.0f,
                   portUiGameTextMade(line));
    portUiPostText(ID, 0.0f, TOP - 54.0f, 0.6f, PORT_UI_INK, PORT_UI_CENTRE, W - 40.0f, portUiGameText(kBody));
    snprintf(line, sizeof(line), "{A} %s", portTr("Try again"));
    portUiPostText(ID, -W / 4.0f, KEYS_Y, 0.7f, PORT_UI_INK, PORT_UI_CENTRE | PORT_UI_SQUEEZE, W / 2.0f - 24.0f,
                   portUiGameTextMade(line));
    snprintf(line, sizeof(line), "{Y} %s", portTr("Quit"));
    portUiPostText(ID, W / 4.0f, KEYS_Y, 0.7f, PORT_UI_INK, PORT_UI_CENTRE | PORT_UI_SQUEEZE, W / 2.0f - 24.0f,
                   portUiGameTextMade(line));
}

static int answer(int again, const char* how) {
    printf("[disc] %s (%s)\n", again ? "Try again" : "Quit", how);
    fflush(stdout);
    sFrames = 0;
    if (!again) {
        portQuitNow("a file of the disc image can't be read"); /* (never comes back) */
    }
    awayWhileAsked(0);
    portDiscErrorAgain();
    return 0;
}

/* before what the game's window is drawn with is in (its font's own file can be the one that fails): a box of the
 * system's. test: $TTYD_DISC_ANSWER's answer in its place, where none can be shown */
static int box(const char* test) {
    SDL_MessageBoxButtonData buttons[2] = {{SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, NULL},
                                           {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, NULL}};
    SDL_MessageBoxData data;
    char line[256], text[1024];
    int button = 0;
    names(line, sizeof(line));
    snprintf(text, sizeof(text), "%s\n\n%s", line, portTr(kBody));
    buttons[0].text = portTr("Quit");
    buttons[1].text = portTr("Try again");
    memset(&data, 0, sizeof(data));
    data.flags = SDL_MESSAGEBOX_ERROR;
    data.window = aurora_get_window();
    data.title = portTr(kTitle);
    data.message = text;
    data.buttons = buttons;
    data.numbuttons = 2;
    if (test != NULL && !portOffscreen()) {
        return strcmp(test, "quit") != 0;
    }
    if (!portShowMessageBox(&data, &button)) {
        return test != NULL && strcmp(test, "quit") != 0;
    }
    return button == 1;
}

int portDiscErrorWait(void) {
    static int sPoster;
    static u16 sHeld[PAD_MAX_CONTROLLERS];
    static int sSaid;    /* the ask its log line is of */
    static int sAgainBy; /* 1 + the controller whose {A} answered, until it is let go: it is no press of the game's */
    const char* test = getenv("TTYD_DISC_ANSWER");
    PADStatus st[PAD_MAX_CONTROLLERS];
    float gx, gy;
    int p, a, y = 0;
    if (!portDiscErrorUp()) {
        return 0;
    }
    if (sSaid != portDiscErrorAsks()) {
        char line[256];
        sSaid = portDiscErrorAsks();
        names(line, sizeof(line));
        printf("[disc] asked about %s\n", line);
        fflush(stdout);
    }
    if (!portUiLoaded()) {
        return answer(box(test), "the system's box");
    }
    if (!sPoster) {
        sPoster = 1;
        portUiAddHeldPoster(post);
    }
    if (sFrames++ == 0) {
        memset(sHeld, 0xFF, sizeof(sHeld));
        sAgainBy = 0;
        sUpAt = SDL_GetTicks();
    }
    awayWhileAsked(1);
    if (test != NULL) {
        const char* s = strchr(test, ':');
        if (sFrames == 30) {
            portShotRequest("disc_error");
        }
        return sFrames >= 60 && SDL_GetTicks() - sUpAt >= (s != NULL ? (Uint64)atoi(s + 1) * 1000 : 0)
                   ? answer(strncmp(test, "quit", 4) != 0, "test")
                   : 1;
    }
    PADRead(st);
    portInputApplyPresses(st);
    for (p = 0; p < PAD_MAX_CONTROLLERS; p++) {
        const u16 now = st[p].err == PAD_ERR_NONE || p == 0 || portInputVirtualAt(p) ? st[p].button : 0;
        const u16 pressed = now & (u16)~sHeld[p];
        sHeld[p] = now;
        if ((pressed & PAD_BUTTON_A) && sFrames >= QUIET && sAgainBy == 0) {
            sAgainBy = p + 1;
        }
        y |= pressed & PAD_BUTTON_Y;
    }
    a = sAgainBy > 0 && !(sHeld[sAgainBy - 1] & PAD_BUTTON_A);
    if (portMenuTapPeek(&gx, &gy)) {
        portMenuTapTake();
        if (gy < KEYS_Y + 12.0f && gy > KEYS_Y - 32.0f && gx > -W / 2.0f && gx < W / 2.0f) {
            a |= gx < 0.0f;
            y |= gx >= 0.0f;
        }
    }
    if (sFrames < QUIET) {
        return 1;
    }
    return a ? answer(1, "A") : y ? answer(0, "Y") : 1;
}
