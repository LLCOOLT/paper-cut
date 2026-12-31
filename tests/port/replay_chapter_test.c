/* Native test: a chapter played again (chapters_aurora.c) in a recording, its playback and a race (replay_pc.c), and in a
 * chapter board's run (board_run_aurora.c), the real code of all three over a small game of words, flags and a pouch.
 *
 * - A save made in a chapter, recorded: the chapter is on, and the recording is over before the finished story comes back.
 *   Its playback has the chapter on too, to the same frame, looks for no kept story and writes nothing; a replay from
 *   before 1.0 has it off, as it was recorded; a race has it on by the save's own word.
 * - Recorded while another program holds the kept story: asked for each second, still one note for the load, so the
 *   playback has every later load right too. A wait isn't carried into a playback.
 * - A board's run: the chapter starts and ends in the recording, the playback and the race alike; only the recording
 *   writes the player's files. A run from a save in the middle of the chapter is none. With the disk full it is over at
 *   its start, the player told once.
 * - A board's run whose start is refused has the reason for the player: a chapter's is over with it, the Pit of 1000's
 *   and the daily run's wait and start once it is gone. */
#include "port/boards.h"
#include "port/lent_moves.h"
#include "port/modes.h"
#include "port/pit1000.h"
#include "port/playmodes.h"
#include "port/practice.h"
#include "port/replay.h"
#include "port/results.h"
#include "port/rogue.h"
#include "port/save_words.h"
#include "port/shops_kept.h"
#include "port/walkers.h"
#include "data/item_data.h"
#include "driver/seqdrv.h"
#include "driver/swdrv.h"
#include "evt/evt_story.h"
#include "mario/mario.h"
#include "mario/mario_party.h"
#include "mario/mario_pouch.h"
#include "mario/mariost.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static GlobalWork sGame;
GlobalWork* gp = &sGame;
static PouchData sPouch;
static BadgeShopWork sShops;
BadgeShopWork* bdsw = &sShops;
static PiantaParlorWork sParlor;
PiantaParlorWork* yuwp = &sParlor;
InformantWork _jdt;
ItemData itemDataTable[400];
int gPortCompanionMenu;

static SequenceType sSeq = SEQ_GAME;
static int sLoads, sWrites, sReads, sSaved, sFailed, sHeld, sFull, sNotices;
static unsigned sFrames, sSavedAt;
static s32 sSavedStory;
static const char* sNotice;
static char sTo[16];

#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            sFailed++;                                                                                                 \
            printf("FAILED %d: %s\n", __LINE__, #c);                                                                   \
        }                                                                                                              \
    } while (0)

/* --- the game --- */
PouchData* pouchGetPtr(void) { return &sPouch; }
s32 swGet(s32 id) { return (gp->gswf[id / 32] >> (id % 32)) & 1; }
void swSet(s32 id) { gp->gswf[id / 32] |= 1u << (id % 32); }
void swClear(s32 id) { gp->gswf[id / 32] &= ~(1u << (id % 32)); }
s32 swByteGet(s32 id) { return id == 0 ? gp->gsw0 : gp->gsw[id]; }
void swByteSet(s32 id, s32 v) {
    if (id == 0) {
        gp->gsw0 = v;
    } else {
        gp->gsw[id] = (u8)v;
    }
}
s32 swStoryPeek(void) { return gp->gsw0; }
SequenceType seqGetSeq(void) { return sSeq; }
BOOL seqCheckSeq(void) { return 0; }
void seqSetSeq(SequenceType seq, const char* map, const char* bero) {
    (void)seq, (void)bero;
    snprintf(sTo, sizeof(sTo), "%s", map);
}
void marioStSystemLevel(s32 level) { (void)level; }
u32 marioStGetSystemLevel(void) { return 0; }
s32 marioChkKey(void) { return 1; }
PartyId marioGetParty(void) { return PARTNER_GOOMBELLA; }
BOOL pouchGetItem(ItemType item) { (void)item; return 1; }
s32 pouchEquipBadgeID(s32 id) { (void)id; return 1; }
void pouchReviseMarioParam(void) {}
void pouchRevisePartyParam(void) {}

/* --- the port around it --- */
const char* portSettingsUserPath(void) { return "replay_chapter_files"; }
int portPracticeFileLoads(void) { return sLoads; }
int portStateSyncOn(void) { return 0; }
int portStateSyncCopyHeld(void) { return 0; }
int portLabOn(const char* key) { (void)key; return 1; }
int portPitCoopActive(void) { return 0; }
int portModeStartWaits(void) { return 0; }
static const char* sRefusal;
const char* portModeStartRefusal(void) { return sRefusal; }
static int sRunOn; /* a run of the Pit of 1000's, or the daily one */
int portPit1000Active(void) { return sRunOn; }
int portPit1000StartBoard(const char** why) { return (*why = sRefusal) == NULL; }
int portPit1000Result(int* result, int* floor, unsigned long long* ms) { (void)result, (void)floor, (void)ms; return 0; }
int portRogueActive(void) { return sRunOn; }
int portRogueStartDaily(const char** why) { return (*why = sRefusal) == NULL; }
int portRogueResult(int* result, int* floor, unsigned long long* ms) { (void)result, (void)floor, (void)ms; return 0; }
void portRogueDailyCode(unsigned day, char* out, int size) { (void)day; snprintf(out, (size_t)size, "ABC-DEF"); }
const PortModeStatus* portModeStatus(void) { static PortModeStatus none; return &none; }
void portWalkersKeep(PortWalkers* w) { memset(w, 0, sizeof(*w)); }
void portWalkersPut(const PortWalkers* w, const char* who) { (void)w, (void)who; }
void portMovesLend(int lender, unsigned moves) { (void)lender, (void)moves; }
void portMembersAllAtRank(int rank) { (void)rank; }
s64 portLockstepClock(void) { return sFrames; }
unsigned portLockstepDay(void) { return 0; }
void portRunStatsBegin(void) {}
int portSharedStorageStays(const u32* now, const u32* then) { (void)now, (void)then; return 0; }
int portModsIsHostMap(const char* map) { (void)map; return 0; }
const char* portRoomFirstWay(const char* map) { (void)map; return NULL; }
void portCoopNotice(const char* english) { sNotice = english; sNotices++; }
int portModePlayed(const char* mode) { (void)mode; return ++sWrites; }
int portModeGoal(const char* mode, const char* goal) { (void)mode, (void)goal; return ++sWrites; }
int portModeRank(const char* mode, int rank) { (void)mode, (void)rank; return ++sWrites; }
void portRecordOwed(void (*again)(void)) { (void)again; }
void portRecordOwedDevice(void (*again)(void)) { (void)again; }
int portSaveCardImage(int file, unsigned char* image) { (void)file, (void)image; return 0; }
int portSaveKeptRecords(const char* name, int (*is)(void*, const char*), void* me) { (void)name, (void)is, (void)me; return 0; }
FILE* portKeptOpen(const char* path, const char* how, int* read) {
    FILE* f = sHeld ? NULL : fopen(path, how); /* (held: there, and another program has it) */
    sReads++;
    *read = !sHeld;
    return f;
}
FILE* portFileWriteOpen(const char* path, const char* how) { sWrites++; return sFull ? NULL : fopen(path, how); }
int portFileWriteClose(FILE* f, const char* path) { (void)path; return fclose(f) == 0; }
int portRename(const char* from, const char* to) { remove(to); return rename(from, to); }
int portRemove(const char* path) { return remove(path); }

/* the results screen: whether its numbers may become records */
static int sResults;
void portResultsBegin(const char* key, const char* title, int how, int flags) { (void)key, (void)title, (void)how; sResults = flags; }
void portResultsSubtitle(const char* s) { (void)s; }
void portResultsTime(unsigned long long ms, unsigned long long best) { (void)ms, (void)best; }
void portResultsSplit(const char* n, unsigned long long ms, int done) { (void)n, (void)ms, (void)done; }
void portResultsStat(const char* n, const char* v) { (void)n, (void)v; }
void portResultsStatInt(const char* n, long long v, int better) { (void)n, (void)v, (void)better; }
void portResultsBattleStats(const PortRunStats* s) { (void)s; }
void portResultsReward(int icon, const char* text) { (void)icon, (void)text; }
void portResultsActions(unsigned actions, int (*act)(unsigned)) { (void)actions, (void)act; }
void portResultsRetryLabel(const char* s) { (void)s; }
void portResultsNextLabel(const char* s) { (void)s; }
void portResultsShow(int where) { (void)where; }

/* replay.cpp's: the recording over and in its file */
static unsigned char sFile[64];
static size_t sFileCount;
int portReplaySaveIfRecording(void) {
    const unsigned char* list;
    if (!portReplayRecording()) {
        return 0;
    }
    list = portReplayChapters(&sFileCount);
    memcpy(sFile, list, sFileCount);
    portReplayRecordEnd();
    sSaved++;
    sSavedAt = sFrames;
    sSavedStory = gp->gsw0;
    return 1;
}

/* --- the runs --- */
static void frame(int n) {
    while (n-- > 0) {
        sFrames++;
        portChaptersFrame();
        portBoardRunFrame();
    }
}
static void finishedFile(void) {
    memset(&sGame, 0, sizeof(sGame));
    memset(&sPouch, 0, sizeof(sPouch));
    gp->gsw0 = STORY_STG9_02_RETURN_TO_ROGUEPORT;
    strcpy(gp->currentMapName, "gor_01");
    strcpy(gp->playerName, "Mario");
}
static GlobalWork sSave; /* a save made in chapter 1 played again */
static void title(void) {
    sSeq = SEQ_TITLE;
    frame(1);
    sSeq = SEQ_GAME;
}
static void load(const GlobalWork* save) {
    sGame = *save;
    sLoads++;
    sNotice = NULL;
    sWrites = sReads = sSaved = 0;
    sTo[0] = '\0';
    sFrames = 0;
}
/* from the save on: the frame the chapter was over on (0: it never was) */
static unsigned toTheEnd(void) {
    frame(20);
    if (portChapterActive() == 0) {
        return 0;
    }
    gp->gsw0 = STORY_STG1_END_TO_STAGE_2;
    frame(1);
    return portChapterActive() == 0 ? sFrames : 0;
}
/* until another second has begun: a kept story that is held is asked for once in each */
static void nextSecond(void) {
    const time_t t = time(NULL);
    while (time(NULL) == t) {
    }
    frame(1);
}
static unsigned sHow; /* the board's run: its time */
static int boardRun(int state) {
    const char* why = NULL;
    portBoardRunArm(PORT_BOARD_CHAPTER_1);
    frame(2);
    if (portChapterActive() != 1 || portBoardRunState() != PORT_BOARD_RUN_RUNNING) {
        printf("no run: chapter %d, state %d\n", portChapterActive(), portBoardRunState());
        return 0;
    }
    CHECK(!portChapterStart(2, &why));
    frame(100);
    gp->gsw0 = STORY_STG1_END_TO_STAGE_2;
    frame(2);
    sHow = portBoardRunFrames();
    CHECK(gp->gsw0 == STORY_STG9_02_RETURN_TO_ROGUEPORT);
    return portBoardRunState() == state;
}

int main(void) {
    const char* why = NULL;
    GlobalWork finished;
    unsigned at, time;
#ifdef _WIN32
    system("if not exist replay_chapter_files mkdir replay_chapter_files");
#else
    system("mkdir -p replay_chapter_files");
#endif
    remove("replay_chapter_files/chapter_replay_0.bin");
    remove("replay_chapter_files/chapter_records.txt");

    /* the save: a finished file plays chapter 1 again and saves in it */
    finishedFile();
    finished = sGame;
    frame(1);
    CHECK(portChapterStart(1, &why));
    frame(1);
    CHECK(portChapterActive() == 1 && gp->gsw0 == STORY_STG0_END_TO_STAGE_1);
    gp->gsw0 = STORY_STG1_07_KOOPS_JOINS;
    sSave = sGame;
    title();

    /* recorded from it: over as the chapter is, before the finished story is back */
    portReplayRecordBegin();
    load(&sSave);
    at = toTheEnd();
    CHECK(at != 0 && sSaved == 1 && sSavedAt == at && sSavedStory == STORY_STG1_END_TO_STAGE_2);
    CHECK(!portReplayRecording() && sNotice != NULL);
    CHECK(gp->gsw0 == STORY_STG9_02_RETURN_TO_ROGUEPORT && strcmp(sTo, "gor_01") == 0);
    CHECK(sFileCount == 1);
    portReplayRecordEnd();
    title();

    /* recorded while its kept story is held, for two seconds of play; then a load of the finished file, and the save
       again: a note each */
    {
        const unsigned char* list;
        size_t n;
        portReplayRecordBegin();
        sHeld = 1;
        load(&sSave);
        frame(1);
        nextSecond();
        nextSecond();
        CHECK(portChapterActive() == 1 && portReplayRecording()); /* (waited for: a replay all the same) */
        list = portReplayChapters(&n);
        CHECK(n == 1 && list[0] == sFile[0]);
        sHeld = 0;
        nextSecond();
        CHECK(portChapterActive() == 1 && portReplayRecording());
        load(&finished);
        frame(1);
        CHECK(portChapterActive() == 0);
        load(&sSave);
        frame(1);
        list = portReplayChapters(&n);
        CHECK(n == 3 && list[0] == sFile[0] && list[1] == 0 && list[2] == sFile[0]);
        portReplayRecordEnd();
        title();

        /* held, and then it turns out that it isn't here: the chapter is off, in the playback too */
        rename("replay_chapter_files/chapter_replay_0.bin", "replay_chapter_files/away.bin");
        portReplayRecordBegin();
        sHeld = 1;
        load(&sSave);
        frame(1);
        sHeld = 0;
        nextSecond();
        CHECK(portChapterActive() == 0 && sNotice != NULL);
        portReplayChapters(&n);
        CHECK(n == 0);
        portReplayRecordEnd();
        rename("replay_chapter_files/away.bin", "replay_chapter_files/chapter_replay_0.bin");

        /* a wait isn't carried into a playback of something else */
        sHeld = 1;
        load(&sSave);
        frame(1);
        CHECK(portChapterActive() == 1);
        portReplayPlayBegin(NULL, 0, NULL, 0);
        load(&finished);
        frame(1);
        CHECK(portChapterActive() == 0);
        sHeld = 0;
        title();
    }

    /* more loads than a playback's first: each has its note */
    {
        int i;
        size_t n;
        portReplayRecordBegin();
        for (i = 0; i < 99; i++) {
            load(&finished);
            frame(1);
        }
        load(&sSave);
        frame(1);
        CHECK(portReplayChapters(&n)[99] == sFile[0] && n == 100);
        portReplayRecordEnd();
        title();
    }

    /* played back: the same frames, and nothing of this player's looked for or written */
    portReplayPlayBegin(NULL, 0, NULL, 0);
    portReplayChaptersSet(sFile, sFileCount);
    load(&sSave);
    remove("replay_chapter_files/chapter_replay_0.bin"); /* (someone else's: its kept story isn't here) */
    CHECK(toTheEnd() == at);
    CHECK(gp->gsw0 == STORY_STG1_END_TO_STAGE_2 && sTo[0] == '\0' && sWrites == 0);
    title();

    /* one of two loads was in a chapter; one from before 1.0, recorded with it off */
    portReplayPlayBegin(NULL, 0, NULL, 0);
    portReplayChaptersSet(sFile, sFileCount);
    load(&finished);
    sFile[1] = sFile[0], sFile[0] = 0;
    portReplayChaptersSet(sFile, 2);
    frame(1);
    CHECK(portChapterActive() == 0);
    load(&sSave);
    frame(1);
    CHECK(portChapterActive() == 1);
    title();
    portReplayPlayBegin(NULL, 0, NULL, 0);
    load(&sSave);
    CHECK(toTheEnd() == 0 && gp->gsw0 != STORY_STG9_02_RETURN_TO_ROGUEPORT);
    title();

    /* refused: the player has the reason. A chapter's is over; the Pit of 1000's and the daily run are asked for again */
    load(&finished);
    sRefusal = "Not indoors: step outside first.";
    portBoardRunArm(PORT_BOARD_CHAPTER_1);
    CHECK(portBoardRunWhy() == NULL);
    frame(3);
    CHECK(portBoardRunState() == PORT_BOARD_RUN_FAILED && portBoardRunWhy() == sRefusal);
    for (at = 0; at < 2; at++) {
        const int board = at == 0 ? PORT_BOARD_PIT1000 : PORT_BOARD_ROGUE;
        sRefusal = "Not indoors: step outside first.";
        portBoardRunArm(board);
        CHECK(portBoardRunWhy() == NULL);
        frame(3);
        CHECK(portBoardRunState() == PORT_BOARD_RUN_ARMED && portBoardRunWhy() == sRefusal);
        sRefusal = NULL;
        frame(1);
        CHECK(portBoardRunState() == PORT_BOARD_RUN_ARMED && portBoardRunWhy() == NULL);
        sRunOn = 1;
        frame(2);
        CHECK(portBoardRunState() == PORT_BOARD_RUN_RUNNING);
        sRunOn = 0;
        frame(1);
        CHECK(portBoardRunState() == PORT_BOARD_RUN_FAILED && portBoardRunWhy() == NULL);
    }
    title();

    /* a chapter's run for its board with no room for the finished story: over at once, and said once */
    portReplayRecordBegin();
    load(&finished);
    sFull = 1;
    sNotices = 0;
    portBoardRunArm(PORT_BOARD_CHAPTER_1);
    frame(300);
    CHECK(portBoardRunState() == PORT_BOARD_RUN_FAILED && sNotices == 1);
    CHECK(portChapterActive() == 0 && gp->gsw0 == STORY_STG9_02_RETURN_TO_ROGUEPORT && sTo[0] == '\0');
    sFull = 0;
    portReplayRecordEnd();
    title();

    /* a chapter's run for its board: recorded, ... */
    portReplayRecordBegin();
    load(&finished);
    CHECK(boardRun(PORT_BOARD_RUN_DONE));
    time = sHow;
    CHECK(time > 100 && portReplayRecording() && sWrites > 0 && sSaved == 0);
    CHECK((sResults & PORT_RESULTS_NO_RECORDS) == 0);
    portReplayChapters(&sFileCount);
    CHECK(sFileCount == 0); /* (no load in a chapter: the replay's file is as 0.7.1's) */
    portReplayRecordEnd();
    title();

    /* ... watched ... */
    portReplayPlayBegin(NULL, 0, NULL, 0);
    load(&finished);
    CHECK(boardRun(PORT_BOARD_RUN_DONE));
    CHECK(sHow == time && sWrites == 0);
    CHECK((sResults & PORT_RESULTS_NO_RECORDS) != 0);
    title();

    /* a run from a save in the middle of the chapter counts for no board */
    portReplayRecordBegin();
    finishedFile();
    frame(1);
    CHECK(!portChapterStart(1, &why)); /* (a recording's own rule) */
    portReplayRecordEnd();
    CHECK(portChapterStart(1, &why));
    frame(1);
    gp->gsw0 = STORY_STG1_30_ZESS_T;
    sSave = sGame;
    title();
    portReplayRecordBegin();
    load(&sSave);
    portBoardRunArm(PORT_BOARD_CHAPTER_1);
    frame(20);
    CHECK(portChapterActive() == 1 && portBoardRunState() == PORT_BOARD_RUN_FAILED);
    gp->gsw0 = STORY_STG1_END_TO_STAGE_2;
    frame(2);
    CHECK(portBoardRunState() == PORT_BOARD_RUN_FAILED && sSaved == 1);
    title();

    /* raced (apart until this program ends): the save's own word has the chapter on, a board's run goes too */
    portReplayApartBegin();
    load(&sSave);
    frame(1);
    CHECK(portChapterActive() == 1 && portReplayApart() && !portReplayActive());
    portChapterAbandon();
    frame(1);
    CHECK(portChapterActive() == 1 && sNotice != NULL); /* (no finished story to go back to) */
    CHECK(toTheEnd() != 0 && sWrites == 0 && sTo[0] == '\0');
    title();
    load(&finished);
    CHECK(boardRun(PORT_BOARD_RUN_DONE) && sHow == time && sWrites == 0);

    printf("replay_chapter_test: %s\n", sFailed ? "FAILED" : "ok");
    return sFailed != 0;
}
