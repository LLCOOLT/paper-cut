/* Day and night's on-screen time (port/include/port/daynight.h; the rows Show the time and Clock under Graphics >
 * Time of day, port/settings/features/daynight.cpp): the hour the look takes (Cycle's, or Real time's clock) drawn
 * small under the status bar's right end, in the field only.
 *
 * In the game's look: its font with the edge, white (as the HUD's own lines over the picture), and the Sun Stone's
 * icon by day (6:00 to 18:59), the Moon Stone's by night (the game's own item icons: nothing drawn new). 12-hour
 * ("7:30 PM", the AM/PM forms per language in port/assets/lang/<code>/daynight-clock.txt) or 24-hour ("19:30").
 *
 * Where: at the top right, where the status bar's coins stand, and pushed down under the bar's rows while it is out
 * (port/hud.h portHudStatusRowsBottom: the coins', Star Points' and Star Power's, a partner's or Luigi's row under
 * them; the bar's slide moves it along), right-aligned with the bar's right group (its coins), which the widescreen
 * HUD moves to the frame's edge (portWideHudDx) and HUD scale sizes about the top: inside the frame, so inside the
 * safe area wherever the bar is (a notch, ultrawide, a phone: the touch controls are at the bottom). Under a mode's
 * boxes at the right too (port/mode_hud.h), never across them.
 *
 * When: in the field only (SEQ_GAME, no battle), never over the bar (it steps down under it), hidden with the HUD:
 * Mario's controls his (no scene or cutscene: !marioChkKey/!marioChkCtrl, as camdrv's letterbox), no Start menu or
 * other window (winCheck), no speech bubble or sign, no partner wheel, not in photo mode with the HUD hidden, not on
 * split screen, not while the room changes, not where the story holds the place's own time (Twilight Town, the
 * Moon...: daynight_aurora.c's kHeld). Day and night off, unsupported, or Show the time off: nothing.
 * Draw-only: the game's random numbers are kept (portRandState). */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "data/item_data.h"
#include "driver/dispdrv.h"
#include "driver/icondrv.h"
#include "driver/seqdrv.h"
#include "manager/fontmgr.h"
#include "mario/mario.h"
#include "mario/mario_pouch.h"
#include "mario/mariost.h"
#include "win/win_main.h"
#include "wide_x.h"
#include "port/daynight.h"
#include "port/gameplus.h"
#include "port/hook_list.h"
#include "port/hud.h"
#include "port/mod_host.h"
#include "port/mode_hud.h"
#include "port/platform.h"
#include "port/remake_telop.h"
#include "port/safe_graphics.h"
#include "port/settings.h"
#include "port/speech.h"
#include "port/split_screen.h"
#include "port/text_scale.h"
#include "port/tr.h"
#include "port/view.h"

/* the place, in the 2D camera's units (608 x 480 at 4:3, y up, 0 the middle) */
#define CLOCK_RIGHT 278.0f /* the status bar's right group's right end at 4:3 (its coins' banner) */
#define CLOCK_GAP 6.0f     /* under the rows */
#define CLOCK_TOP 30.0f    /* from the frame's top with no bar out (the coins' row's place) */
#define ICON_SCALE 0.7f    /* an item icon is 32 units: about the text's height */

static int *sMode, *sShow, *sForm, *sTestSet;

static struct {
    float alpha;    /* eased: the conditions' share (the bar's slide is apart) */
    int told;       /* for the log: 0 not yet, 1 hidden, 2 shown */
    int toldForm;   /* the form last told (12/24) */
    int toldHour;   /* the hour last told (the log: each new hour shown, a Set the time's jump too) */
    const char* why; /* for the log: why hidden */
    char text[32];  /* this frame's time, in the game's encoding */
    int day;        /* the Sun Stone (1) or the Moon Stone (0) */
    float top;      /* the text's top (y up) */
} S;

static void declare(void) {
    if (sMode != NULL) {
        return;
    }
    /* (declared alike in daynight.cpp: one value) */
    sMode = portSettingsDeclare("daynight", 0, 0, 2);
    sShow = portSettingsDeclare("daynight_clock", 1, 0, 1);
    sForm = portSettingsDeclare("daynight_clock_form", 0, 0, 1);
    /* tests: Set the time's pick (the row has no key of its own): the hour + 1, taken once and back to 0 */
    sTestSet = portSettingsDeclare("daynight_test_set", 0, 0, 24);
}

/* the time in the game's encoding: "7:30 PM" (12-hour, the menu language's form) or "19:30" */
static void timeText(float hour, char* out, size_t size) {
    int h, m;
    /* (in whole minutes, a hair up: a held 21:02 is 21.0333.. hours, which read back as 21:01) */
    int total = (int)floorf(hour * 60.0f + 0.01f);
    total %= 24 * 60;
    total = total < 0 ? total + 24 * 60 : total;
    h = total / 60;
    m = total % 60;
    if (*sForm == 1) {
        snprintf(out, size, "%d:%02d", h, m);
    } else {
        const int h12 = h % 12 == 0 ? 12 : h % 12;
        snprintf(out, size, portTrGame(h < 12 ? "%d:%02d AM" : "%d:%02d PM"), h12, m);
    }
}

static void disp(CameraId camId, void* param) {
    const u32 seed = portRandState();
    const float a = S.alpha;
    const u8 alpha = (u8)(255.0f * (a < 0.0f ? 0.0f : a > 1.0f ? 1.0f : a));
    const float scale = portUiGameScale(0.6f, 0.8f); /* (Paper Cut's text size: port/include/port/text_scale.h) */
    const float k = portUiGameScaleK(0.6f, 0.8f);
    const float right = (CLOCK_RIGHT + portWideHudDx(572.0f)) * gPortHudStatusScale;
    const float w = (float)FontGetMessageWidth(S.text) * scale;
    const float iconW = 32.0f * ICON_SCALE * k;
    const float textH = 24.0f * scale;
    Vec at;
    (void)camId;
    (void)param;
    if (alpha < 4) {
        return;
    }
    /* the icon left of the text, its foot at the text's (an icon draws up from its y, centred on its x) */
    at.x = right - w - 4.0f - iconW * 0.5f;
    at.y = S.top - textH + 1.0f;
    at.z = 0.0f;
    iconDispGxAlpha(&at, ICON_DISP_2D, itemDataTable[S.day ? ITEM_SUN_STONE : ITEM_MOON_STONE].icon_id, alpha,
                    ICON_SCALE * k);
    FontDrawStart_alpha(alpha);
    FontDrawEdge();
    FontDrawColor((GXColor){0xFF, 0xFF, 0xFF, 0xFF});
    FontDrawScale(scale);
    FontDrawString(right - w, S.top, S.text);
    portRandSetState(seed);
}

/* why the time isn't shown in this frame, or NULL */
static const char* hiddenWhy(void) {
    const int seq = seqGetSeq();
    if (*sMode <= 0 || portSafeGraphicsAtStart() || !portDayNightAvailable()) {
        return "Day and night off";
    }
    if (!*sShow) {
        return "Show the time off";
    }
    if (gp == NULL || seq != SEQ_GAME || gp->inBattle || seqCheckSeq()) {
        return "not the field";
    }
    if (strncmp(gp->currentMapName, "sys_", 4) == 0) {
        return "a title card";
    }
    if (portDayNightHeldHere() != NULL) {
        return "a place with its own time";
    }
    if (winCheck()) {
        return "a menu";
    }
    if (!marioChkKey() || !marioChkCtrl()) {
        return "a scene";
    }
    if (portSpeechWindowUp()) {
        return "a speech bubble";
    }
    if (portPlaceSignUp()) {
        return "a place's sign"; /* (it comes in where the time stands) */
    }
    if (gPortPartnerWheelOpen) {
        return "the partner wheel";
    }
    if (portPhotoHideHud()) {
        return "the HUD hidden";
    }
    if (portSplitScreenShown()) {
        return "split screen";
    }
    return NULL;
}

/* after marioStMain, each game frame */
static void frameHook(void) {
    const char* why;
    float rows, open, boxes, right, w;
    declare();
    if (*sTestSet > 0) {
        portDayNightSetCycleHour(*sTestSet - 1);
        *sTestSet = 0;
    }
    why = hiddenWhy();
    rows = portHudStatusRowsBottom();
    open = portHudStatusRowsBottomOpen();
    (void)open;
    /* in over about a third of a second, out faster */
    S.alpha = why == NULL ? (S.alpha < 0.85f ? S.alpha + 0.15f : 1.0f) : (S.alpha > 0.25f ? S.alpha - 0.25f : 0.0f);
    {
        const int now = why == NULL ? 2 : 1;
        const int form = *sForm == 1 ? 24 : 12;
        const int hourNow = (int)portDayNightHour();
        if (now != S.told || (now == 2 && (form != S.toldForm || hourNow != S.toldHour)) ||
            (now == 1 && why != S.why && S.told != 0)) {
            if (now == 2) {
                char t[32];
                timeText(portDayNightHour(), t, sizeof(t));
                printf("[daynight] clock shown: %s (%d-hour, %s, the %s)\n", t, form,
                       *sMode == 1 ? "Real time" : "Cycle", portDayNightHour() >= 6.0f && portDayNightHour() < 19.0f
                                                               ? "sun" : "moon");
            } else if (S.told != 0 || why != NULL) {
                printf("[daynight] clock hidden: %s\n", why);
            }
            fflush(stdout);
            S.told = now;
            S.toldForm = form;
            S.toldHour = hourNow;
            S.why = why;
        }
    }
    if (S.alpha <= 0.0f || gp == NULL || seqGetSeq() != SEQ_GAME) {
        return;
    }
    {
        const float hour = portDayNightHour();
        timeText(hour, S.text, sizeof(S.text));
        S.day = hour >= 6.0f && hour < 19.0f;
    }
    /* at the top right where the coins stand; under the bar's rows as they stand while it is out (its slide
       pushes it down and lets it back up), and under a mode's boxes over its place */
    right = (CLOCK_RIGHT + portWideHudDx(572.0f)) * gPortHudStatusScale;
    w = (float)FontGetMessageWidth(S.text) * portUiGameScale(0.6f, 0.8f) + 40.0f;
    boxes = portModeHudBottomOver(right - w, right);
    rows = rows > boxes ? rows : boxes;
    S.top = 240.0f - CLOCK_TOP;
    if (rows > 0.0f && 240.0f - rows * 480.0f - CLOCK_GAP < S.top) {
        S.top = 240.0f - rows * 480.0f - CLOCK_GAP;
    }
    dispEntry(CAMERA_2D, 500.0f, 1, disp, NULL);
}

#define PORT_HOOK(index, name) static const int kSlot_##name = index;
PORT_HOOK_LIST
#undef PORT_HOOK

void portDayNightClockInit(void) {
    static int sDone;
    if (sDone) {
        return;
    }
    sDone = 1;
    declare();
    portModHostAddHook(1, kSlot_marioStMain, (void*)frameHook);
}
