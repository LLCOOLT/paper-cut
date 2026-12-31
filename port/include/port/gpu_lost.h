#ifndef PORT_GPU_LOST_H
#define PORT_GPU_LOST_H

#include <stddef.h>
#include <stdio.h>

/* The graphics gone while the game runs (port/settings/features/gpu_lost.cpp; GitHub #145): the device lost (the
 * driver reset or updated, the graphics card changed or switched off), a GPU that made no progress for a minute, or an
 * error in every frame. Aurora asks the handler set here (aurora_set_device_lost_handler, port/patches/aurora/0095 and
 * 0138) instead of ending the game, and begins no frame any more. Then, from the loop that waits for a frame:
 *
 *   - a save under way on the memory card is finished, and quick resume's save written: where the player was half a
 *     second ago, not at the last write a minute ago;
 *   - on a computer the program starts itself again, the game where the player was (or the launcher), and says why.
 *     With no snapshot made in this run yet, the save it was loading is loaded again (portResumeFrom); with none of
 *     those and quick resume's save of an earlier run on the disk, it is the launcher, whose Continue has it: never the
 *     title, from where an older file's play went over that save;
 *   - a second time within ten minutes it asks first, in the system's own box: Safe graphics, start again, or close;
 *   - a phone's app can't start itself: its box says so, and the app closes; the next start's launcher says it once
 *     more and offers Safe graphics, with Continue on its page.
 *
 * While HD textures are being prepared the loss is that run's (hd_textures.cpp, its own question). Before the first
 * frame it stays a failed start (boot_fail.h). Online: the room isn't left, so the others wait as after a dropped
 * line, and the Online tab offers it again.
 *
 * A driver that never comes back from a call (a submit, a present) is no loss Aurora can tell: the main thread waits for
 * the render worker, or for a lock the driver holds, or is in the call itself (the window's surface set up again after a
 * change of its size), and the picture stands still for good. The freeze watch (port/platform.h) has every thread's stack
 * in the crash report's file after 30 s; a minute later, the render worker all that time in the same piece of work, or the
 * main thread in the same call (portGpuHangTick), this program ends with the player's place kept, and the next start says
 * why ("Last time the graphics card stopped...").
 *
 * Settings of its own (settings.txt): gpu_lost (how many in a row), gpu_lost_at (when, minutes since 1970),
 * gpu_lost_say (what the next start says). They are the next start's even when settings.txt is held as the graphics go (a
 * shared battle, a replay): a program started again gets them, and a pressed Safe graphics, in $TTYD_GPU_LOST_NEXT
 * (portGpuLostHand, portGpuLostTaken), and a run that ends writes them past the hold (portSettingsSaveThrough).
 *
 * Tests: $TTYD_GPU_LOSE_AT=<when>[,<when>...] lets the device go, in this program and those started after it: <frames> of
 * the field after the first snapshot, "battle" in the first fight after it, "save" as a save is being written, "load" as
 * a save's room comes in with no snapshot yet, "title" at the title;
 * $AURORA_TEST_GPU_STALL_AT, $AURORA_TEST_ERROR_AT, $AURORA_TEST_DRIVER_HANG_AT and $AURORA_TEST_SURFACE_HANG_AT (Aurora's)
 * stop the GPU, make errors or keep the driver from ever coming back; $TTYD_GPU_LOST_PRESS=safe|again|close answers the box.
 * "[gpu lost] ..." log lines. */

/* the losses in a row, this one too: one within this many minutes of the last goes on counting */
#define PORT_GPU_LOST_MINUTES 10

static inline int portGpuLostCount(int before, long long lastMinute, long long nowMinute) {
    const long long since = nowMinute - lastMinute;
    if (before <= 0 || since < 0 || since > PORT_GPU_LOST_MINUTES) {
        return 1;
    }
    return before < 9 ? before + 1 : 9;
}

enum { PORT_GPU_LOST_RESTART, PORT_GPU_LOST_ASK, PORT_GPU_LOST_CLOSE };

/* what to do about the nth loss in a row */
static inline int portGpuLostPlan(int canRestart, int losses) {
    return !canRestart ? PORT_GPU_LOST_CLOSE : losses >= 2 ? PORT_GPU_LOST_ASK : PORT_GPU_LOST_RESTART;
}

/* $TTYD_GPU_LOST_NEXT, for the program started after a loss: the losses in a row, when the last was, what to say and
 * whether Safe graphics was pressed. Read back: 0 for one that isn't whole */
static inline void portGpuLostHand(char* out, size_t size, int count, int minute, int say, int safe) {
    snprintf(out, size, "%d:%d:%d:%d", count, minute, say, safe != 0);
}
static inline int portGpuLostHanded(const char* text, int* count, int* minute, int* say, int* safe) {
    return text != NULL && sscanf(text, "%d:%d:%d:%d", count, minute, say, safe) == 4 && *count >= 0 && *count <= 9 &&
           *minute >= 0 && *say >= 0 && *say <= 2;
}

/* The watch for a driver that never comes back, once a second from the freeze watch's report on (so every second counted
 * is one this program ran: not a computer asleep, nor an app put away). busy: the render worker is in the middle of a
 * piece of work, or the main thread has the driver set the window's surface up (nothing else the main thread may be long
 * at, a disc read for one); done: how many they and the pipelines' threads have finished; making: a pipeline is being made, which may
 * take a slow driver minutes. 1: nothing was finished for twice the freeze watch's time (a minute), or ten times it
 * (five minutes) while a pipeline is being made */
typedef struct {
    unsigned done;
    int secs;
} PortGpuHang;
static inline int portGpuHangTick(PortGpuHang* h, int busy, unsigned done, int making, int watchSecs) {
    if (!busy || done != h->done) {
        h->done = done;
        h->secs = 0;
        return 0;
    }
    return ++h->secs >= watchSecs * (making ? 10 : 2);
}

#ifdef __cplusplus
extern "C" {
#endif

/* main_aurora.c, once Aurora is up */
void portGpuLostStart(void);
/* portSafeGraphicsStart, once settings.txt is read: what the run before handed over */
void portGpuLostTaken(void);
/* these settings for the next start, this run about to start it (hd_textures.cpp's question): into settings.txt past a hold;
 * where it couldn't be read or written, in $TTYD_GPU_LOST_KEEP with the program started again */
void portGpuLostKeep(const char* const* keys, int count);
/* vi_aurora.c's portAuroraBeginFrame, each time round once aurora_device_lost(); paused: the window hidden or the app
 * put away. Returns while something is still to finish */
void portGpuLostFrame(int paused);
/* the last run ended so (1: it started this one, 2: it had to close), not said yet; and said now */
int portGpuLostSay(void);
void portGpuLostSaid(void);

#ifdef __cplusplus
}
#endif

#endif
