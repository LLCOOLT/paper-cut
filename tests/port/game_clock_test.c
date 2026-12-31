/* The game's clock (port/src/aurora/os_time_aurora.c itself) on two clocks of the test's: Aurora's, which stands still
 * while the window is away, and the system's. A shared battle's or a recording's virtual clock is given back without a
 * jump, also paused meanwhile and as the next battle begins; a run's time and the day are this computer's own in a
 * battle too; the calendar goes on while the game stands still, never back, and a run's time doesn't count that; with
 * $TTYD_FAST (argument "fast") nothing is given back.
 * tests/port/game_clock_check.py compiles and runs it (its dolphin headers are stand-ins it makes). */
#include "../../port/src/aurora/os_time_aurora.c"

static OSTime sAurora = 800000000ll * OS_TIMER_CLOCK, sSystem = 800000000ll * OS_TIMER_CLOCK + 5;
OSTime OSGetTime(void) { return sAurora; }
OSTick OSGetTick(void) { return (OSTick)sAurora; }
OSTime OSGetSystemTime(void) { return sSystem; }
int portFieldRate(void) { return 60; }

static int sBad;
static void check(int is, const char* what) {
    printf("%s: %s\n", is ? "ok" : "FAILED", what);
    sBad += !is;
}

#define SEC ((OSTime)OS_TIMER_CLOCK)
#define DAY (86400 * SEC)

/* t seconds of real time with the window there (away: Aurora's clock stands) */
static void pass(double t) { sAurora += (OSTime)(t * (double)SEC), sSystem += (OSTime)(t * (double)SEC); }
static void away(double t) { sSystem += (OSTime)(t * (double)SEC); }

static int near(OSTime a, OSTime b) { return a - b < SEC / 1000 && b - a < SEC / 1000; }

int main(int argc, char** argv) {
    const int fastRun = argc > 1 && argv[1][0] == 'f';
    OSTime t, run;
    unsigned day;
    int i;
    (void)argc;
    t = portOSGetTime();
    check(portLockstep() == fastRun, "the virtual clock from the start only with $TTYD_FAST");
    if (fastRun) {
        portLockstepBegin(portLockstepClock());
        portLockstepEnd();
        check(portLockstep() == 1, "$TTYD_FAST: never given back");
        portLockstepShare(t + 60 * SEC);
        check(near((OSTime)portLockstepClock(), t + 60 * SEC) && near((OSTime)portCalendarClock(), t + 60 * SEC),
              "$TTYD_FAST: a run's clock and the calendar on the virtual one in a battle too");
        portLockstepBegin(t);
        pass(10);
        check(near(portOSGetTime(), t), "$TTYD_FAST: real time doesn't move it");
        portFastClockFrame();
        check(near(portOSGetTime(), t + SEC / 60), "$TTYD_FAST: a field a frame");
        printf(sBad ? "game_clock_test fast: %d wrong\n" : "game_clock_test fast: all well\n", sBad);
        return sBad != 0;
    }

    pass(2);
    check(near(portOSGetTime(), t + 2 * SEC), "the game's clock is the real one");

    /* a shared battle on another computer's clock, a day behind */
    run = (OSTime)portLockstepClock();
    day = portLockstepDay();
    portLockstepShare(portRealTime() - 86400 * SEC);
    check(portLockstep() == 1, "a battle: the virtual clock");
    check(near((OSTime)portLockstepClock(), run), "a run's time as it begins: on without a jump");
    check(portLockstepDay() == day, "the day as it begins: this computer's");
    for (i = 0; i < 600; i++) { /* (a slow game: 10 s of its frames in 20 s) */
        portFastClockFrame();
        pass(1.0 / 30);
    }
    t = (OSTime)portGameClockPeek();
    check(near(t, run - 86400 * SEC + 10 * SEC), "its time is the frames'");
    check(near((OSTime)portLockstepClock(), run + 20 * SEC), "a run's time in it is the real time");
    portLockstepShare(t); /* (all games at its gate: the same clock on) */
    check(near((OSTime)portGameClockPeek(), t) && near((OSTime)portLockstepClock(), run + 20 * SEC),
          "at the gate: both go on");
    portLockstepEnd();
    check(portLockstep() == 0, "the battle over: the game's own clock");
    check(near((OSTime)portGameClockPeek(), t), "on from there without a jump");
    pass(3);
    check(near(portOSGetTime(), t + 3 * SEC), "at real time again");
    check(near((OSTime)portLockstepClock(), run + 23 * SEC), "a run's time over the battle is the real time");
    portClockSetSpeedPct(300);
    pass(1);
    check(near(portOSGetTime(), t + 6 * SEC), "fast-forward runs it three times as fast");
    portClockSetSpeedPct(100);

    /* a second one, over while the window is minimised */
    portLockstepShare(portRealTime());
    portFastClockFrame();
    portClockPause();
    t = (OSTime)portGameClockPeek();
    portLockstepEnd();
    pass(50);
    check(near((OSTime)portGameClockPeek(), t), "over while paused: the clock stands till it goes on");
    portClockResume();
    pass(1);
    check(near((OSTime)portGameClockPeek(), t + SEC), "and goes on from there");
    portLockstepEnd();
    check(near((OSTime)portGameClockPeek(), t + SEC), "given back twice: nothing more");

    /* put away for a night */
    day = portLockstepDay();
    run = (OSTime)portLockstepClock();
    t = (OSTime)portCalendarClock();
    away(86400);
    check(portLockstepDay() == day + 1, "after a night away it is the next day");
    check(near((OSTime)portCalendarClock(), t + DAY), "a save's date too");
    check(near((OSTime)portLockstepClock(), run), "a run's time stood still");
    sSystem -= 3600 * SEC;
    check((OSTime)portCalendarClock() >= t + DAY, "the system's clock set back: the date never goes back");
    day = portLockstepDay();
    portLockstepShare(run);
    check(portLockstepDay() == day, "player 1's battles after that night: the day doesn't go back");
    portLockstepEnd();
    portLockstepBegin(run - DAY);
    check(near((OSTime)portCalendarClock(), run - DAY) && near((OSTime)portLockstepClock(), run - DAY),
          "a replay's: the calendar and a run's clock are the virtual clock's");
    portLockstepShare(run - 2 * DAY);
    check(near((OSTime)portCalendarClock(), run - 2 * DAY), "and a shared battle's in a recording");
    portLockstepDayOverride = 7;
    check(portLockstepDay() == 7, "a guest's day is the host's");
    printf(sBad ? "game_clock_test: %d wrong\n" : "game_clock_test: all well\n", sBad);
    return sBad != 0;
}
