/* What another player's game put wrong in this file, put right as it is played, online or not
 * (port/include/port/online_share.h; found by reading the online code against the rooms' scripts, 0.7.1):
 *
 * - The Riddle Tower's keys (las_10): each of the eight stands has its flag and a word counts them; the door opens as
 *   the count reaches 8, asked only when a key goes in. Two files made one by 0.7.0 had both players' stands and one
 *   player's count: all eight full and the door shut for good. The count is the flags'. With all eight full and
 *   nobody having seen the door open (each player put a last key in at the same moment), the room's own way in for
 *   that scene ("tenkyugi_evt") is taken.
 * - Play-time stamps (the contact lens ordered, Frankly reading): on the clock of the file that made them. From a file
 *   played for longer they lie in this one's future, and what waits for them waited for hours. Never past now. */
#include "port/online_share.h"
#include "port/bedecode.h"
#include "port/open_world.h"
#include "port/replay.h"
#include "port/statesync.h"
#include "driver/fadedrv.h"
#include "driver/seqdrv.h"
#include "driver/swdrv.h"
#include "evt/evt_story.h"
#include "mario/mario.h"
#include "mario/mariost.h"
#include "win/win_main.h"
#include <stdio.h>
#include <string.h>

#define TOWER_CALM_FRAMES 60

static int flagsSet(void) {
    int i, n = 0;
    for (i = 0; i < SHARE_TOWER_FLAGS; i++) {
        n += swGet(SHARE_TOWER_FLAG + i) != 0;
    }
    return n;
}

static void towerFrame(void) {
    static int sCalm;
    const int n = flagsSet();
    if (gp->gsw[SHARE_TOWER_COUNT] != n) {
        printf("[share] the Riddle Tower: %d keys counted, %d stands full: the count put right\n",
               gp->gsw[SHARE_TOWER_COUNT], n);
        fflush(stdout);
        gp->gsw[SHARE_TOWER_COUNT] = (u8)n;
    }
    if (n < SHARE_TOWER_FLAGS || strncmp(gp->currentMapName, "las_10", 7) != 0 ||
        portOpenStoryPeek(gp->gsw0) != STORY_STG8_05_STAR_KEY_SLOT || !marioChkCtrl() || marioKeyOffChk() ||
        winCheck() || !fadeIsFinish()) {
        /* (the last key's own script, and the scene as it plays, hold Mario's keys and not his controls: on the
           controls alone the room was entered again every second, and the scene never came to its end) */
        sCalm = 0;
        return;
    }
    if (++sCalm == TOWER_CALM_FRAMES) {
        printf("[share] the Riddle Tower: every stand full and the door shut: opened now\n");
        fflush(stdout);
        seqSetSeq(SEQ_MAP_CHANGE, "las_10", "tenkyugi_evt");
    }
}

#define SHARE_CLOCKS(first, last, chapter, rule, what) \
    if (SHARE_##rule == SHARE_CLOCK) {                 \
        clockCheck(first);                             \
    }
#define SHARE_CLOCKS_(...) SHARE_CLOCKS(__VA_ARGS__)

static void clockCheck(int first) {
    s64 at;
    if (gp->gsw[first] == 0 && !memcmp(&gp->gsw[first], &gp->gsw[first + 1], 7)) {
        return; /* (none) */
    }
    memcpy(&at, &gp->gsw[first], 8);
    portSwap64Run(&at, 1); /* (kept high byte first: evt_sub_save_playtime) */
    if (at > gp->retraceLocalTime || at < 0) {
        const s64 now = gp->retraceLocalTime;
        s64 raw = now;
        portSwap64Run(&raw, 1);
        memcpy(&gp->gsw[first], &raw, 8);
        portStateSyncWordsHere(first, 8); /* (this file's clock alone: said to nobody) */
        printf("[share] GSW %d: a time %lld s ahead of this file's clock: now\n", first,
               (long long)((at - now) / OS_TIMER_CLOCK));
        fflush(stdout);
    }
}

void portShareCureFrame(void) {
    if (gp == NULL || seqGetSeq() != SEQ_GAME || gp->inBattle || portReplayActive() || portStateSyncCoopGuest()) {
        return; /* (a co-op guest's file is the host's) */
    }
    towerFrame();
    if (gp->retraceLocalTime > 0) {
        PORT_SHARE_GSW(SHARE_CLOCKS_)
    }
}
