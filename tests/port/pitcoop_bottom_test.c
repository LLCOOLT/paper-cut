/* Native test: a run of the Pit in co-op (pit_coop_aurora.c, the real code) over a small game. The bottom is reached once
 * floor 100's Bonetail is gone: the time, the Playbill's floor-100 goal and its Superstar are for that, a fall to him is a
 * loss on floor 100 (before, it counted as the Pit beaten and kept its time as the best). */
#include "port/modes.h"
#include "port/playmodes.h"
#include "port/playbill.h"
#include "port/results.h"
#include "driver/seqdrv.h"
#include "driver/swdrv.h"
#include "evt/evt_story.h"
#include "mario/mario.h"
#include "mario/mariost.h"

#include <stdio.h>
#include <string.h>

static GlobalWork sGame;
GlobalWork* gp = &sGame;
static SequenceType sSeq = SEQ_GAME;
static long long sClock;
static int sFailed, sHow, sRank, sFloor100;

#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            sFailed++;                                                                                                 \
            printf("FAILED %d: %s\n", __LINE__, #c);                                                                   \
        }                                                                                                              \
    } while (0)

s32 swGet(s32 id) { return (gp->gswf[id / 32] >> (id % 32)) & 1; }
s32 swByteGet(s32 id) { return gp->gsw[id]; }
void swByteSet(s32 id, s32 v) { gp->gsw[id] = (u8)v; }
SequenceType seqGetSeq(void) { return sSeq; }
BOOL seqCheckSeq(void) { return 0; }
void seqSetSeq(SequenceType seq, const char* map, const char* bero) { (void)seq, (void)bero; strcpy(gp->currentMapName, map); }
void marioStSystemLevel(s32 level) { (void)level; }
u32 marioStGetSystemLevel(void) { return 0; }
int portModeStartWaits(void) { return 0; }
const char* portModeStartRefusal(void) { return NULL; }
void portModeRunPitCoopFrame(void) {}
int portReplayActive(void) { return 0; }
int portStateSyncLinked(void) { return 0; }
const char* portRoomFirstWay(const char* map) { (void)map; return NULL; }
int* portSettingsFind(const char* key) { (void)key; return NULL; }
void portSettingsExtraSaveAs(const char* key, int on, int value) { (void)key, (void)on, (void)value; }
const char* portSettingsUserPath(void) { return "no_such_folder"; }
FILE* portKeptOpen(const char* path, const char* how, int* read) { (void)path, (void)how; *read = 1; return NULL; }
int portKeptHeld(const char* path) { (void)path; return 0; }
FILE* portFileWriteOpen(const char* path, const char* how) { (void)path, (void)how; return NULL; }
s64 portLockstepClock(void) { return sClock; }
void portRunStatsBegin(void) {}
int portModePlayed(const char* mode) { (void)mode; return 0; }
int portModeGoal(const char* mode, const char* goal) { (void)mode; sFloor100 |= strcmp(goal, "floor100") == 0; return 0; }
int portModeRank(const char* mode, int rank) { (void)mode; sRank = rank; return 0; }
void portResultsBegin(const char* key, const char* title, int how, int flags) { (void)key, (void)title, (void)flags; sHow = how; }
void portResultsSubtitleInts(const char* f, int a, int b) { (void)f, (void)a, (void)b; }
void portResultsTime(unsigned long long ms, unsigned long long best) { (void)ms, (void)best; }
void portResultsStatInt(const char* n, long long v, int better) { (void)n, (void)v, (void)better; }
void portResultsBattleStats(const PortRunStats* s) { (void)s; }
void portResultsActions(unsigned mask, int (*act)(unsigned)) { (void)mask, (void)act; }
void portResultsRetryLabel(const char* s) { (void)s; }
void portResultsShow(int when) { (void)when; }

/* a run down to this floor, Bonetail beaten there or not; 1: it ended as a Game Over */
static void run(int floor, int beaten, int gameOver) {
    const char* why = NULL;
    sSeq = SEQ_GAME;
    strcpy(gp->currentMapName, "gor_01");
    sHow = sRank = sFloor100 = -1;
    sFloor100 = 0;
    CHECK(portPitCoopStart(&why));
    portPitCoopFrame();
    CHECK(portPitCoopActive() && strcmp(gp->currentMapName, "jon_00") == 0);
    gp->gsw[GSW_JON_FLOOR] = (u8)(floor - 1);
    sClock += 40500000; /* (the time: a second) */
    portPitCoopFrame();
    if (beaten) {
        gp->gswf[GSWF_JON_BONETAIL_DEFEATED / 32] |= 1u << (GSWF_JON_BONETAIL_DEFEATED % 32);
        portPitCoopFrame();
    }
    if (gameOver) {
        sSeq = SEQ_GAME_OVER;
    } else {
        gp->gsw[GSW_JON_FLOOR] = 0;
        strcpy(gp->currentMapName, "tik_06");
    }
    portPitCoopFrame();
    CHECK(!portPitCoopActive());
}

int main(void) {
    int floor = 0;
    unsigned long long ms = 1;
    gp->gsw0 = 405;
    gp->gsw[GSW_JON_DEEPEST_FLOOR] = 100;
    run(100, 0, 1);
    portPitCoopBest(&floor, &ms);
    CHECK(floor == 100 && ms == 0 && sHow == PORT_RESULTS_LOST && !sFloor100 && sRank == 4);
    run(100, 0, 0); /* (left from the menu) */
    portPitCoopBest(&floor, &ms);
    CHECK(ms == 0 && sHow == PORT_RESULTS_LEFT && !sFloor100);
    run(60, 0, 1);
    CHECK(sHow == PORT_RESULTS_LOST && sRank == 2);
    run(100, 1, 0);
    portPitCoopBest(&floor, &ms);
    CHECK(ms != 0 && sHow == PORT_RESULTS_WON && sFloor100 && sRank == 5);
    run(60, 0, 0); /* (he is gone for good in this file: floor 60 is no bottom) */
    CHECK(sHow == PORT_RESULTS_LEFT && !sFloor100);
    run(100, 0, 0); /* (nobody on floor 100 any more: down there is the bottom) */
    CHECK(sHow == PORT_RESULTS_WON && sFloor100);
    printf("pitcoop_bottom_test: %s\n", sFailed ? "FAILED" : "ok");
    return sFailed != 0;
}
