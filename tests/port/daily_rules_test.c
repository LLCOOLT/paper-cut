/* Native test: a daily seed's file (daily_aurora.c, the real code) whose rules the player changes while it is played stops
 * counting for the day, with a word: before, its time was still the day's and could be sent. He is told first, and has a
 * minute of play to put them back. A value tried in a menu or on the settings page, a mode's own rules, a shared battle's,
 * a room's copy and a file that is done already change nothing. (What a room's host has in place of his own in his own
 * file: daily_room_test.) A friend's room whose rules are easier than the day's: he is told before a battle there ends the
 * day for his file; a friend's own day, played along with them, is no time of his */
#include "port/open_world.h"
#include "port/party.h"
#include "port/playmodes.h"
#include "driver/seqdrv.h"
#include "mario/mario_pouch.h"
#include "mario/mariost.h"

#include <stdio.h>
#include <string.h>

#define DAY 20261224

static GlobalWork sGame;
GlobalWork* gp = &sGame;
static PouchData sPouch;
static SequenceType sSeq = SEQ_GAME;
static const char* sMoved;
static int sFailed, sSaid, sNotices, sLent, sCopy, sOnline, sApart, sBusy, sPage, sLoads;
static u32 sLevel;

#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            sFailed++;                                                                                                 \
            printf("FAILED %d: %s\n", __LINE__, #c);                                                                   \
        }                                                                                                              \
    } while (0)

PouchData* pouchGetPtr(void) { return &sPouch; }
SequenceType seqGetSeq(void) { return sSeq; }
u32 marioStGetSystemLevel(void) { return sLevel; }
int portOpenOn(void) { return 1; }
const char* portOpenFileSeed(void) { return "DAILY-20261224"; }
void portOpenStampRead(char* seed, int size, unsigned* pools, int* goal, int* logic) {
    snprintf(seed, (size_t)size, "DAILY-20261224");
    *pools = 0;
    *goal = 3;
    *logic = 3;
}
void portOpenRulesRead(PortOpenRules* rules) { memset(rules, 0, sizeof(*rules)); }
int portDailySeedDate(const char* seed) { return strcmp(seed, "DAILY-20261224") == 0 ? DAY : 0; }
int portDailyStampIs(int date, unsigned pools, int goal, const PortOpenRules* rules) {
    (void)date, (void)pools, (void)goal, (void)rules;
    return 1;
}
const char* portDailyRuleMoved(int date) { CHECK(date == DAY); return sMoved; }
const char* portDailyOtherText(void) { return "doesn't count"; }
const char* portDailyMovedText(void) { return "put them back"; }
static const char *sRoomHere, *sRoomShared; /* the host's easier rule in his own file, in a room's battle alone */
const char* portDailyRuleRoom(int date, int shared) {
    CHECK(date == DAY);
    return sRoomHere != NULL ? sRoomHere : shared ? sRoomShared : NULL;
}
const char* portDailyRoomText(void) { return "the host's are easier"; }
static int sRoomSaid;
void portCoopNotice(const char* english) {
    sRoomSaid += strcmp(english, "the host's are easier") == 0;
    sNotices += strcmp(english, "doesn't count") == 0;
    sSaid += strcmp(english, "put them back") == 0;
}
int portSettingsIsOpen(void) { return sPage; }
int portPracticeFileLoads(void) { return sLoads; }
int ssBattleBusy(void) { return sBusy; }
int portGameOpening(void) { return 0; }
int portReplayApart(void) { return sApart; }
int portStateSyncOn(void) { return sOnline; }
int portStateSyncCopyHeld(void) { return sCopy; }
int portPitCoopActive(void) { return 0; }
int portSpecialLending(void) { return sLent; }
const char* portSettingsUserPath(void) { return "no_such_folder"; }
FILE* portKeptOpen(const char* path, const char* how, int* read) { (void)path, (void)how; *read = 1; return NULL; }
void ssLog(const char* f, ...) { (void)f; }
FILE* portFileWriteOpen(const char* path, const char* how) { (void)path, (void)how; return NULL; }

static void seconds(int n) {
    int i;
    for (i = 0; i < n * 60; i++) {
        portDailyFrame();
    }
}

/* a battle of that many seconds */
static void fight(int n) {
    gp->inBattle = 1;
    seconds(n);
    gp->inBattle = 0;
    seconds(1);
}

/* the file is the day's, he walks into a friend's room with easier rules */
static void intoRoom(const char* here, const char* shared) {
    gp->gsw[PORT_OPEN_FLAGS] = 0;
    sOnline = 0, sRoomHere = sRoomShared = NULL;
    seconds(2);
    sOnline = 1, sRoomHere = here, sRoomShared = shared;
    sRoomSaid = sNotices = 0;
}

static void room(void) {
    unsigned at;
    /* told while he walks, twice at most; walking there costs him nothing, nor does a room left again */
    intoRoom("exp_multiplier", "exp_multiplier");
    seconds(12);
    CHECK(sRoomSaid == 1 && portDailyFileDate() == DAY);
    seconds(300);
    CHECK(sRoomSaid == 2 && portDailyFileDate() == DAY && sNotices == 0);
    sOnline = 0, sRoomHere = NULL;
    fight(20);
    CHECK(portDailyFileDate() == DAY && sNotices == 0);
    /* a battle on them once he has been told */
    intoRoom("exp_multiplier", "exp_multiplier");
    seconds(12);
    fight(5);
    CHECK(sRoomSaid == 1 && sNotices == 1 && portDailyFileDate() == 0 && portDailyFileOther() == DAY);
    /* one that began before he could know: not that one, the next */
    intoRoom("difficulty", "difficulty");
    seconds(2);
    fight(60);
    CHECK(sRoomSaid == 0 && portDailyFileDate() == DAY);
    seconds(4);
    CHECK(sRoomSaid == 1 && portDailyFileDate() == DAY);
    fight(30);
    CHECK(portDailyFileDate() == DAY); /* (the notice was only just up) */
    seconds(5);
    fight(5);
    CHECK(portDailyFileDate() == 0);
    /* easier in the room's battles alone, not in his file: one begun with the link just down is on his own rules (ssBattleBusy
       0) and the day's; any other there is shared, with others in it or not */
    intoRoom(NULL, "gameover_retry");
    seconds(12);
    fight(30);
    CHECK(sRoomSaid == 1 && portDailyFileDate() == DAY);
    sBusy = 1;
    fight(5);
    sBusy = 0;
    CHECK(portDailyFileDate() == 0 && sNotices == 1);
    /* a raid or a versus fight: nothing of it is the file's */
    intoRoom("difficulty", "difficulty");
    seconds(12);
    sLent = 1;
    fight(60);
    sLent = 0;
    CHECK(portDailyFileDate() == DAY && sNotices == 0);
    /* a room on the day's rules, or harder ones */
    intoRoom(NULL, NULL);
    seconds(12);
    fight(60);
    CHECK(portDailyFileDate() == DAY && sRoomSaid == 0);
    sOnline = 0;
    /* the friend's own day, in their adventure: not this file's day, its clock nor its end */
    gp->gsw[PORT_OPEN_FLAGS] = 0;
    seconds(1);
    at = portDailyFrames();
    sOnline = sCopy = 1;
    sPouch.keyItems[0] = ITEM_DIAMOND_STAR;
    sPouch.keyItems[1] = ITEM_EMERALD_STAR;
    sPouch.keyItems[2] = ITEM_GOLD_STAR;
    seconds(100);
    CHECK(portDailyFileDate() == 0 && portDailyFileOther() == 0 && portDailyDoneFrames() == 0);
    memset(&sPouch, 0, sizeof(sPouch));
    sOnline = sCopy = 0;
    CHECK(portDailyFrames() == at && portDailyDoneFrames() == 0);
    sNotices = 0;
}

int main(void) {
    unsigned at;
    gp->gsw[PORT_OPEN_LOGIC] = 3;
    seconds(20);
    CHECK(portDailyFileDate() == DAY && portDailyFrames() == 1200 && sNotices == 0);

    /* the difficulty passed over in a menu, and back */
    sMoved = "difficulty";
    sLevel = 1;
    seconds(90);
    sLevel = 0;
    /* ... or on the settings page, behind which the game goes on */
    sPage = 1;
    seconds(90);
    sPage = 0;
    sMoved = NULL;
    seconds(2);
    CHECK(portDailyFileDate() == DAY && sSaid == 0);
    /* a mode's rules, a room's game, an online battle's */
    sMoved = "difficulty";
    sLent = 1;
    seconds(90);
    sLent = 0, sCopy = 1;
    seconds(90);
    sCopy = 0, sOnline = 1, gp->inBattle = 1;
    seconds(90);
    gp->inBattle = 0, sBusy = 1; /* (its settings are the host's from the invitation on) */
    seconds(90);
    CHECK(portDailyFileDate() == DAY && sSaid == 0 && sNotices == 0);
    sMoved = NULL;
    sOnline = sBusy = 0;
    seconds(2);

    /* told, and put back in time; the next file is told for itself */
    sMoved = "run_speed";
    seconds(50);
    CHECK(portDailyFileDate() == DAY && sSaid == 1);
    sLoads++;
    seconds(4);
    CHECK(sSaid == 1);
    seconds(40);
    CHECK(portDailyFileDate() == DAY && sSaid == 2);
    sMoved = NULL;
    seconds(200);
    CHECK(portDailyFileDate() == DAY && sSaid == 2 && sNotices == 0);
    room();
    sSaid = 0;

    /* played on with it: the end of the day's time, said once */
    sMoved = "difficulty";
    seconds(3);
    CHECK(portDailyFileDate() == DAY && sSaid == 0);
    seconds(55);
    CHECK(portDailyFileDate() == DAY && sSaid == 1 && sNotices == 0);
    seconds(4);
    CHECK(portDailyFileDate() == 0 && portDailyFileOther() == DAY && portDailyFrames() == 0 && sNotices == 1);
    sMoved = NULL;
    seconds(20);
    CHECK(portDailyFileDate() == 0 && sNotices == 1);

    /* done on the day's rules, then his own */
    gp->gsw[PORT_OPEN_FLAGS] = 0;
    sPouch.keyItems[0] = ITEM_DIAMOND_STAR;
    sPouch.keyItems[1] = ITEM_EMERALD_STAR;
    sPouch.keyItems[2] = ITEM_GOLD_STAR;
    seconds(1);
    at = portDailyDoneFrames();
    sMoved = "difficulty";
    seconds(90);
    CHECK(at != 0 && portDailyDoneFrames() == at && sNotices == 1);
    printf("daily_rules_test: %s\n", sFailed ? "FAILED" : "ok");
    return sFailed != 0;
}
