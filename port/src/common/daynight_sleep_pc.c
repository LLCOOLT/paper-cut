/* Day and night's Cycle (port/include/port/daynight.h), the part every build has: the cycle's hour, and a night's
 * sleep moving it on eight hours.
 *
 * Cycle is a day every Day length of the computer's clock, so it goes on across starts. A rest the game treats as
 * a night's sleep (an inn's bed, evt_kinopio.c; the Glitz Pit's locker-room bench, tou_07; the Excess Express's
 * cabin bunk, rsh_02; Mario's top bunk, aaa_00) calls portEvtDayNightSleep in the dark: on Cycle the day moves on
 * eight of its hours, a night's sleep, whatever the Day length (the setting daynight_shift, minutes of the cycle's
 * day added to the clock's, kept in settings.txt): a rest at dusk wakes to the small hours, one late at night to
 * the morning. Real time is the computer's clock and nothing changes; Off, nothing either.
 * Freeze time (daynight_freeze, Cycle) holds the cycle's minute (daynight_frozen_at) until it is turned off, when
 * the day runs on from there; frozen is frozen: a night's sleep doesn't move it either. Set the time sets it. Only the picture's hour
 * moves: nothing the game reads changes. */
#include "port/daynight.h"
#include "port/settings.h"

#include "evt/evt_cmd.h"
#include "manager/evtmgr.h"

#include <math.h>
#include <stdio.h>
#include <time.h>

#define SLEEP_HOURS 8.0
#define SHIFT_STEPS 1440 /* daynight_shift's steps a day (minutes of the cycle's day) */

static int *sMode, *sLength, *sShift, *sFreeze, *sFrozenAt;
static int sWasFrozen = -1; /* Freeze time as last seen (-1: not yet: a frozen start keeps its saved minute) */

static void declare(void) {
    if (sShift != NULL) {
        return;
    }
    /* (declared alike in daynight_aurora.c and daynight.cpp: one value) */
    sMode = portSettingsDeclare("daynight", 0, 0, 2);
    sLength = portSettingsDeclare("daynight_length", 1, 0, 3);
    sShift = portSettingsDeclare("daynight_shift", 0, 0, SHIFT_STEPS - 1);
    /* Freeze time (Cycle): the cycle's minute held in daynight_frozen_at (kept in settings.txt, so a frozen day
       stays frozen across starts) */
    sFreeze = portSettingsDeclare("daynight_freeze", 0, 0, 1);
    sFrozenAt = portSettingsDeclare("daynight_frozen_at", 0, 0, SHIFT_STEPS - 1);
}

/* the cycle's day in seconds of the computer's clock */
static double daySeconds(void) {
    static const double kDaySeconds[4] = {12.0 * 60.0, 24.0 * 60.0, 48.0 * 60.0, 120.0 * 60.0};
    const int len = *sLength < 0 ? 0 : *sLength > 3 ? 3 : *sLength;
    return kDaySeconds[len];
}

/* the share of the cycle's day gone now as the clock runs it, 0..1 */
static double runningShare(void) {
    const double share = fmod((double)time(NULL), daySeconds()) / daySeconds() + (double)*sShift / SHIFT_STEPS;
    return share - floor(share);
}

/* daynight_shift made so the running cycle stands at share now (0..1); up, never a moment before it */
static void shiftTo(double share) {
    double want = share - fmod((double)time(NULL), daySeconds()) / daySeconds();
    want -= floor(want);
    *sShift = (int)ceil(want * SHIFT_STEPS) % SHIFT_STEPS;
}

/* Paused or a menu up (portDayNightCycleHold, each frame from daynight_aurora.c): Cycle's share is held where it was
 * and the day runs on from there when the game goes on; not saved, and Real time never holds. */
static int sHeld;
static double sHeldShare;
static time_t sHeldAt;

/* Freeze time turned on or off: on, the minute now is held; off, the cycle runs on from the held minute */
static void freezeFollow(void) {
    const int frozen = *sFreeze != 0;
    if (sWasFrozen < 0) {
        sWasFrozen = frozen;
        return;
    }
    if (frozen == sWasFrozen) {
        return;
    }
    if (frozen) {
        /* (in a menu: the minute the menu holds, not the clock's since) */
        *sFrozenAt = (int)floor((sHeld ? sHeldShare : runningShare()) * SHIFT_STEPS) % SHIFT_STEPS;
    } else {
        shiftTo((double)*sFrozenAt / SHIFT_STEPS);
    }
    sWasFrozen = frozen;
    portSettingsSaveSoon();
    printf("[daynight] time %s at %02d:%02d\n", frozen ? "frozen" : "running again", *sFrozenAt / 60,
           *sFrozenAt % 60);
    fflush(stdout);
}

void portDayNightCycleHold(int held) {
    declare();
    freezeFollow(); /* (first: Freeze time turned off in a menu, the hold is from the frozen minute) */
    held = held != 0 && *sMode == 2 && !*sFreeze;
    if (held == sHeld) {
        return;
    }
    if (held) {
        sHeldShare = runningShare();
        sHeldAt = time(NULL);
        printf("[daynight] held: a menu or pause is up, the cycle stands at %02d:%02d\n", (int)(sHeldShare * 24.0),
               (int)(fmod(sHeldShare * 24.0, 1.0) * 60.0));
    } else {
        double drift;
        shiftTo(sHeldShare);
        portSettingsSaveSoon();
        drift = fabs(runningShare() - sHeldShare) * 24.0 * 60.0; /* minutes */
        printf("[daynight] released after %d s: the cycle %s at %02d:%02d\n", (int)(time(NULL) - sHeldAt),
               drift <= 1.5 ? "kept" : "MOVED", (int)(runningShare() * 24.0),
               (int)(fmod(runningShare() * 24.0, 1.0) * 60.0));
    }
    fflush(stdout);
    sHeld = held;
}

/* the share of the cycle's day gone now, 0..1 (held while frozen or paused) */
static double dayShare(void) {
    freezeFollow();
    if (*sFreeze) {
        return (double)*sFrozenAt / SHIFT_STEPS;
    }
    if (sHeld) {
        return sHeldShare;
    }
    return runningShare();
}

float portDayNightCycleHour(void) {
    declare();
    return (float)(dayShare() * 24.0);
}

void portDayNightSlept(void) {
    declare();
    if (*sMode == 2 && *sFreeze) {
        const double at = dayShare() * 24.0;
        printf("[daynight] slept: time frozen, the cycle kept at %02d:%02d\n", (int)at, (int)((at - (int)at) * 60.0));
    } else if (*sMode == 2) {
        const double from = dayShare() * 24.0;
        const int steps = (*sShift + (int)lround(SLEEP_HOURS / 24.0 * SHIFT_STEPS)) % SHIFT_STEPS;
        *sShift = steps;
        portSettingsSaveSoon();
        const double to = dayShare() * 24.0;
        printf("[daynight] slept at %02d:%02d: the cycle %d hours on, %02d:%02d\n", (int)from,
               (int)((from - (int)from) * 60.0), (int)SLEEP_HOURS, (int)to, (int)((to - (int)to) * 60.0));
    } else {
        printf("[daynight] slept: %s\n", *sMode == 1 ? "real time, the clock's hour kept" : "off");
    }
    fflush(stdout);
}

/* Time of day's Set the time (port/settings/features/daynight.cpp): Cycle's hour now set to hour:00, by
 * daynight_shift as a night's sleep moves it (the clock's share of the cycle's day stays the clock's) */
void portDayNightSetCycleHour(int hour) {
    declare();
    hour = hour < 0 ? 0 : hour > 23 ? 23 : hour;
    freezeFollow();
    if (*sFreeze) {
        *sFrozenAt = hour * 60; /* (frozen: held at the hour picked) */
    } else {
        shiftTo((double)hour / 24.0); /* (up, not to the nearest: the row reads the hour picked) */
        if (sHeld) {
            sHeldShare = (double)hour / 24.0; /* (picked in the Start menu: held at it, and on from it after) */
        }
    }
    portSettingsSaveSoon();
    printf("[daynight] the cycle set to %02d:00%s\n", hour, *sFreeze ? " (frozen)" : "");
    fflush(stdout);
}

int portEvtDayNightSleep(struct EventEntry* event, int isFirstCall) {
    (void)event;
    (void)isFirstCall;
    portDayNightSlept();
    return EVT_RETURN_DONE;
}
