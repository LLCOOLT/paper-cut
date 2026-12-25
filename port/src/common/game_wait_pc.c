/* What holds the game's thread still while it plays (port/include/port/game_wait.h). */
#include "port/game_wait.h"
#include "driver/seqdrv.h"
#include "port/platform.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define LONG_MS 100.0 /* logged whatever the settings: a freeze the player sees */

static int sFlushes, sNew, sStates;
static double sFlushMs, sStateMax;
static int sSeq = -1;
static _Thread_local int sGameThread; /* set on the thread that runs the frames (portThreadIsMain says yes on the
                                          port's own threads too: it tells the game's threads apart) */

static int envInt(const char* name) {
    const char* e = getenv(name);
    return e != NULL ? atoi(e) : 0;
}

static int logging(void) {
    static int on = -1;
    if (on < 0) {
        on = envInt("TTYD_WAIT_LOG") != 0;
    }
    return on;
}

static unsigned long long nowNs(void) {
    struct timespec ts;
#if defined(_WIN32)
    timespec_get(&ts, TIME_UTC);
#else
    clock_gettime(CLOCK_MONOTONIC, &ts);
#endif
    return (unsigned long long)ts.tv_sec * 1000000000u + (unsigned long long)ts.tv_nsec;
}

unsigned long long portGameWaitBegin(void) {
    return nowNs();
}

void portGameWaitEnd(unsigned long long begun, int kind, const char* what) {
    const char* name;
    unsigned long long now;
    double ms;
    if (kind == PORT_WAIT_FLUSH || kind == PORT_WAIT_FLUSH_NEW) {
        /* (only while the game plays: a first start's hundred pictures would take the watchdog's minute) */
        const int slow = sSeq == SEQ_GAME || sSeq == SEQ_BATTLE ? envInt("TTYD_SLOW_FLUSH") : 0;
        const unsigned long long until = nowNs() + (unsigned long long)(slow > 0 ? slow : 0) * 1000000u;
        while (slow > 0 && nowNs() < until) {
        }
    }
    if (!sGameThread) {
        return;
    }
    now = nowNs();
    ms = now > begun ? (double)(now - begun) / 1e6 : 0.0; /* (the clock set back meanwhile: none) */
    if (kind == PORT_WAIT_FLUSH) {
        sFlushes++;
        sFlushMs += ms;
    } else if (kind == PORT_WAIT_FLUSH_NEW) {
        sNew++;
        sFlushMs += ms;
    } else {
        sStates += kind == PORT_WAIT_STATE_SAVE;
        sStateMax = ms > sStateMax ? ms : sStateMax;
    }
    if (!logging() && ms < LONG_MS) {
        return;
    }
    name = what != NULL ? strrchr(what, '/') : NULL; /* (the file's name only: a user folder's path has their name) */
    printf("[wait] the game's thread: %s %s, %.1f ms (sequence %d)\n", kind == PORT_WAIT_FLUSH       ? "synced"
                                                                    : kind == PORT_WAIT_FLUSH_NEW ? "synced, a new file,"
                                                                                                  : "held for",
           name != NULL ? name + 1 : what != NULL ? what : "?", ms, (int)seqGetSeq());
}

void portGameWaitFrame(void) {
    const int seq = (int)seqGetSeq();
    sGameThread = 1;
    if (seq == sSeq) {
        return;
    }
    if (logging()) {
        printf("[wait] sequence %d -> %d: %d flushes and %d of new files (%.0f ms), %d states held (longest %.0f ms)\n", sSeq, seq,
               sFlushes, sNew, sFlushMs, sStates, sStateMax);
        fflush(stdout);
    }
    sSeq = seq;
    sFlushes = sNew = sStates = 0;
    sFlushMs = sStateMax = 0.0;
}
