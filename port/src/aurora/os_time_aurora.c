/* The game's clock on Aurora (aurora_overlay/dolphin/os.h routes OSGetTime
 * and OSGetTick here). Normally Aurora's real clock. With $TTYD_FAST, as in
 * the headless build (port/src/headless/sdk/os_pc.c): game time is virtual,
 * starting at the real time of the first read and advancing one 60 Hz frame
 * per retrace (portFastClockFrame, from vi_aurora.c), plus 1 us per read so
 * a busy-wait on the clock still ends. */
#include <dolphin/os.h>
#include <stdio.h>
#include <stdlib.h>
#include "port/platform.h"

#undef OSGetTime
#undef OSGetTick
/* Aurora's own clock: the overlay's renames above also renamed its
 * declarations, and undeclared these returned an int (time cut to 32 bits). */
OSTime OSGetTime(void);
OSTick OSGetTick(void);
OSTime OSGetSystemTime(void);

static int sFast = -1;
static BOOL sFastRun; /* $TTYD_FAST: the virtual clock for the whole run */
static OSTime sBase, sVirtual;
static BOOL sShared; /* the virtual clock is a shared battle's alone (portLockstepShare): no replay's, not $TTYD_FAST's */

/* $TTYD_CLOCK_DAYS=N (tests, docs/TECHNICAL.md): the real clock N days on (or
 * back, negative), for every read of it here: a run's dates (the daily seed,
 * the shop specials, the raid's week) as on another day, e.g. a replay played
 * back "tomorrow", which must still take its dates from the recording. */
/* $TTYD_CLOCK_DATE=YYYY-MM-DD (tests): the real clock starts at noon UTC that day (YYYY-MM-DDThh:mm:ss: at that time
 * of it) and runs on from there, so the daily content (seeds, puzzles, the week's boss, the bill) and the dates shown
 * are the same whatever day a test runs (its stills' goldens stay put). Seconds since 2000-01-01 at that moment; 0
 * when unset or unreadable. */
static long long clockDateSecs(void) {
    const char* date = getenv("TTYD_CLOCK_DATE");
    int y, m, d, yy, era, yoe, doy, doe, hh = 12, mm = 0, ss = 0;
    if (date == NULL || sscanf(date, "%d-%d-%dT%d:%d:%d", &y, &m, &d, &hh, &mm, &ss) < 3 || y < 2000 || m < 1 ||
        m > 12 || d < 1 || d > 31) {
        return 0;
    }
    yy = y - (m <= 2); /* (days from the civil date: H. Hinnant's days_from_civil) */
    era = yy / 400;
    yoe = yy - era * 400;
    doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return ((long long)era * 146097 + doe - 719468 - 10957) * 86400 + hh * 3600 + mm * 60 + ss;
}

static OSTime sShift;

static OSTime realNow(void) {
    static int sRead;
    if (!sRead) {
        const char* days = getenv("TTYD_CLOCK_DAYS");
        const long long date = clockDateSecs();
        sRead = 1;
        sShift = days != NULL ? (OSTime)atoi(days) * 86400 * (OSTime)OS_TIMER_CLOCK : 0;
        if (date > 0) {
            sShift += (OSTime)date * (OSTime)OS_TIMER_CLOCK - OSGetTime();
        }
    }
    return OSGetTime() + sShift;
}
/* The game clock runs at sSpeed percent of the real one (fast-forward and
 * faster battles, speed_aurora.c), and at sPercent % of that (slow speed):
 * sGame was the game time at real time sReal. portPause stops it, and the
 * real time spent paused is left out afterwards. */
static OSTime sGame, sReal;
static int sSpeed = 100, sPercent = 100; /* percent, both */
static BOOL sClockPaused, sClockStarted;

static BOOL fast(void) {
    if (sFast < 0) {
        sFast = sFastRun = getenv("TTYD_FAST") != NULL;
        sBase = realNow();
    }
    return sFast;
}

/* A replay, or a shared battle online (portLockstepShare): the
 * game clock virtual from here, as with $TTYD_FAST, from one start (base), so
 * every game reads the same times; the frames still keep to the wall clock
 * (vi_aurora.c paces them). */
void portLockstepBegin(s64 base) {
    fast(); /* ($TTYD_FAST read before it is overruled) */
    sFast = 1;
    sBase = base;
    sVirtual = 0;
}

/* A shared battle (port/include/port/statesync.h), base its player 1's clock: the game's alone. A run's clock and the
 * calendar stay this computer's own. On the virtual one a Pit in co-op or a climb was hours longer, or under nothing, in
 * its battles, by as much as the two computers' clocks differ, a run or a scene lost in one kept such a time, and once
 * player 1's game had been away the day went back to yesterday for everybody at each battle's start. */
void portLockstepShare(s64 base) {
    if (!fast()) {
        sShared = TRUE;
    }
    portLockstepBegin(base);
}

/* the virtual clock, for what is timed and dated beside the game too */
static BOOL fastAll(void) {
    return fast() && !sShared;
}

/* The shared battle or the recording over: the game's own clock again, on from the virtual one's time without a jump.
 * It was never given back: from the first shared battle, or a recording saved, till the game was closed nothing that
 * steps aside for the virtual clock ran again (keep game speed, even frames, fast-forward, faster battles, slow speed,
 * Quicker moments, a skipped scene's speed). Not with $TTYD_FAST. */
void portLockstepEnd(void) {
    if (!fast() || sFastRun) {
        return;
    }
    sFast = 0;
    sShared = FALSE;
    sClockStarted = TRUE;
    sGame = sBase + sVirtual;
    sReal = realNow();
    printf("[clock] the game's own clock again\n");
    fflush(stdout);
}

/* the game runs the same from the same input: $TTYD_FAST, a shared battle, a replay */
int portLockstep(void) {
    return fast();
}

s64 portLockstepClock(void) {
    return fastAll() ? sBase + sVirtual : realNow();
}

/* The calendar: a save's date, the lottery's day, the day of all daily content. Aurora's clock (realNow) stands still
 * while the window is minimised, the app is put away or a Linux handheld sleeps, as the game does: after a night of
 * that the day was still yesterday's till the game was started again. So the system's own clock, with the tests' shift,
 * and never back within a run (its clock set by the network a little back would be the lottery's cheat). The virtual
 * clock where portLockstepClock is, which a run's times keep to: they stand still with the game. */
s64 portCalendarClock(void) {
    static OSTime sLatest;
    OSTime now;
    if (fastAll()) {
        return sBase + sVirtual;
    }
    realNow(); /* (the tests' shift read) */
    now = OSGetSystemTime() + sShift;
    if (now > sLatest) {
        sLatest = now;
    }
    return sLatest;
}

/* days since 1970-01-01 (UTC) by the calendar (OSTime counts from 2000-01-01, UTC: 10957 days on) */
unsigned portLockstepDayOverride; /* (online, a guest: the host's day; port/platform.h) */

unsigned portLockstepDay(void) {
    const OSTime t = (OSTime)portCalendarClock();
    if (portLockstepDayOverride != 0) {
        return portLockstepDayOverride;
    }
    return t > 0 ? (unsigned)(t / ((OSTime)OS_TIMER_CLOCK * 86400)) + 10957u : 10957u;
}

/* the real clock now (the host's start for a shared battle) */
s64 portRealTime(void) {
    return realNow();
}

void portFastClockFrame(void) {
    if (fast()) {
        sVirtual += OS_TIMER_CLOCK / portFieldRate();
    }
}

s64 portFastClockGet(void) {
    return sVirtual;
}

void portFastClockSet(s64 t) {
    sVirtual = t;
}

/* the game clock now, read without moving it (the virtual clock moves 1 us a read) */
static OSTime gameNow(void) {
    if (fast()) {
        return sBase + sVirtual;
    }
    if (!sClockStarted) {
        return realNow();
    }
    return sClockPaused ? sGame : sGame + (realNow() - sReal) * sSpeed * sPercent / 10000;
}

OSTime portOSGetTime(void) {
    if (fast()) {
        sVirtual += OSMicrosecondsToTicks(1);
        return sBase + sVirtual;
    }
    if (!sClockStarted) {
        sClockStarted = TRUE;
        sGame = sReal = realNow();
    }
    return gameNow();
}

s64 portGameClockPeek(void) {
    return gameNow();
}

/* The game time now becomes the base of what follows. Not with the virtual
 * clock ($TTYD_FAST, online, replays), which keeps no base and moves 1 us a
 * read: each caller here (pausing, a change of speed or of slow speed) can
 * run on one player's side only (a window hidden, the app in the background,
 * a speed changed), and a read there put two games out of step at once. */
static void rebase(void) {
    if (fast()) {
        return;
    }
    sGame = portOSGetTime();
    sReal = realNow();
}

void portClockPause(void) {
    rebase();
    sClockPaused = TRUE;
}

void portClockResume(void) {
    sReal = realNow();
    sClockPaused = FALSE;
}

void portClockSetGame(OSTime t) {
    sGame = t;
    if (!sClockPaused) {
        sReal = realNow();
    }
}

void portClockSetSpeedPct(int percent) {
    if (percent != sSpeed) {
        if (!sClockPaused) {
            rebase();
        }
        sSpeed = percent;
    }
}

int portClockSpeedPct(void) {
    return sSpeed;
}

int portClockSpeed(void) {
    return (sSpeed + 99) / 100;
}

void portClockSetPercent(int percent) {
    if (percent != sPercent) {
        if (!sClockPaused) {
            rebase();
        }
        sPercent = percent;
    }
}

OSTick portOSGetTick(void) {
    return fast() ? (OSTick)portOSGetTime() : OSGetTick();
}
