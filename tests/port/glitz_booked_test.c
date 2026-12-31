/* A Glitz Pit match booked and its guard (port/include/port/resume.h portGlitz*, port/fast_travel_story.h): no trip
 * leaves the guard behind, a locker room come back to without him books again, and the booking holds saves in
 * Glitzville alone. The game's flags and rooms are kept here; autosave_pc.c and fast_travel_story_pc.c are the port's. */
#include "driver/seqdrv.h"
#include "driver/swdrv.h"
#include "evt/evt_story.h"
#include "manager/cardmgr.h"
#include "mario/mariost.h"
#include "port/area_maps.h"
#include "port/fast_travel.h"
#include "port/fast_travel_story.h"
#include "port/resume.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static GlobalWork sWork;
GlobalWork* gp = &sWork;
static SequenceType sSeq = SEQ_GAME;
static unsigned char sFlag[8192];
static int sStory, sSaves, sGuest, sOpen;

SequenceType seqGetSeq(void) { return sSeq; }
BOOL seqCheckSeq(void) { return 0; }
void swSet(s32 i) { sFlag[i] = 1; }
void swClear(s32 i) { sFlag[i] = 0; }
BOOL swGet(s32 i) { return sFlag[i]; }
s32 swByteGet(s32 i) { return i == GSW_STORY_PROGRESS ? sStory : 0; }
s32 swStoryPeek(void) { return sStory; }

/* --- what the two files ask besides --- */
BOOL marioChkKey(void) { return 1; }
BOOL marioChkCtrl(void) { return 1; }
u32 psndGetFlag(void) { return 0; }
static int sAutosave = 1; /* at every room change */
int* portSettingsDeclare(const char* key, int def, int lo, int hi) { (void)key; (void)def; (void)lo; (void)hi; return &sAutosave; }
BOOL cardIsExec(void) { return 0; }
s32 cardGetCode(void) { return 0; }
int portTripIndoors(void) { /* (nowhere in a house) */
    return 0;
}
int portFileInPlay(void) { return 1; }
int portFileOwn(void) { return 1; }
const char* portCardSnapshotHeld(void) { return NULL; }
BOOL portCardSnapshot(void* image) { (void)image; return 1; }
BOOL portCardAutosave(s32 slot, const void* image) { (void)slot; (void)image; sSaves++; return 1; }
int portPracticeTainted(void) { return 0; }
int portSpecialLending(void) { return 0; }
int portSpecialVisiting(void) { return -1; }
int portStateSyncCopyHeld(void) { return sGuest; }
int portReplayActive(void) { return 0; }
int portReplayApart(void) { return 0; } /* (a race or a replay whose records stay apart) */
void portSharedStorageCardSaving(int slot) { (void)slot; }
int portOpenOn(void) { return sOpen; }
int portAreaRoomFind(const char* map) { (void)map; return -1; }
const PortAreaRoom portAreaRooms[1];
const int portAreaRoomCount = 0;
const PortAreaExit portAreaExits[1];
const int portAreaExitCount = 0;
int portTravelWayKnown(int exit) { (void)exit; return 0; }
int portTravelFirstWay(int room) { (void)room; return -1; }
const char* portTravelRequest(int exit) { (void)exit; return NULL; }

static int sBad, sDone;
static void ok(int good, const char* what) {
    sDone++;
    if (!good) {
        sBad++;
        printf("FAILED: %s (map %s, story %d, booked %d, title %d)\n", what, gp->currentMapName, sStory,
               sFlag[GSWF_TOU_MATCH_RESERVED], sFlag[GSWF_TOU_TITLE_MATCH_RESERVED]);
    }
}

/* the file as it is: the story's step, the match booked, the title match's mark, the belt's scene seen */
static void file(int story, int booked, int title, int crowned) {
    sStory = story;
    sFlag[GSWF_TOU_MATCH_RESERVED] = booked;
    sFlag[GSWF_TOU_TITLE_MATCH_RESERVED] = title;
    sFlag[GSWF_TOU03_CHAMPION_CROWNED_SEEN] = crowned;
}

static void in(const char* map, const char* way) {
    strcpy(gp->currentMapName, map);
    strcpy(gp->beroEnterName, way);
}

/* Mario goes into map by way, and is there for a while */
static void enter(const char* map, const char* way) {
    sSeq = SEQ_MAP_CHANGE;
    portAutosaveFrame();
    in(map, way);
    portGlitzRoomIn();
    sSeq = SEQ_GAME;
    portAutosaveFrame();
    portAutosaveFrame();
    portAutosaveFrame();
}

int main(void) {
    static const char* const kRooms[] = {"tou_10", "tou_08", "tou_07"};
    int i;
    gp->saveSlot = 0;
    enter("tou_02", "w_bero");

    /* booked in a locker room, the guard on his way or there: no trip, no special place, no mode */
    for (i = 0; i < 3; i++) {
        file(i == 0 ? 131 : 140, 0, 0, 0);
        enter(kRooms[i], "n_bero");
        ok(portTravelStoryHeld() == NULL && portTravelGuardComing() == NULL, "nothing booked: a trip may leave");
        swSet(GSWF_TOU_MATCH_RESERVED);
        ok(portTravelStoryHeld() != NULL && portTravelGuardComing() != NULL, "the guard is coming: no trip leaves");
        /* left all the same (0.7.1's trip) and come back to: nobody comes, so it can be booked again */
        enter("gor_01", "e_bero");
        enter(kRooms[i], "n_bero");
        ok(!swGet(GSWF_TOU_MATCH_RESERVED), "a locker room come back to without its guard books again");
        ok(portTravelStoryHeld() == NULL, "and a trip may leave");
    }
    file(156, 1, 1, 0);
    enter("tou_08", "n_bero");
    ok(!swGet(GSWF_TOU_MATCH_RESERVED) && !swGet(GSWF_TOU_TITLE_MATCH_RESERVED), "the title match goes with its mark");

    /* where the game brings its guard, or the ring waits for the booking, it stays */
    file(160, 1, 0, 1);
    enter("tou_07", "e_bero");
    ok(swGet(GSWF_TOU_MATCH_RESERVED), "out of the air duct the champion's room sends the guard again");
    file(156, 1, 1, 1);
    enter("tou_08", "dokan");
    ok(swGet(GSWF_TOU_MATCH_RESERVED) && swGet(GSWF_TOU_TITLE_MATCH_RESERVED), "up in the stall on the way to the ring: kept");
    ok(portTravelGuardComing() == NULL, "and no guard comes there");
    file(157, 1, 0, 1);
    enter("tou_08", "n_bero");
    ok(swGet(GSWF_TOU_MATCH_RESERVED) && portTravelGuardComing() == NULL, "story 157, the first match: the ring needs it");
    file(140, 1, 0, 0);
    sGuest = 1;
    enter("tou_10", "n_bero");
    ok(swGet(GSWF_TOU_MATCH_RESERVED), "a guest online leaves the host's booking alone");
    sGuest = 0;

    /* the first title match lost (tou_03.c evt_match: the opening seen, the booking fought, the story still 157), and
       Rawk Hawk booked again in tou_08: the guard fetches Mario as for any other match */
    file(157, 0, 0, 1);
    swSet(GSWF_TOU_CHAMP_OPENING_SEEN);
    enter("tou_08", "");
    ok(portTravelStoryHeld() == NULL, "157, lost: a trip may leave");
    swSet(GSWF_TOU_MATCH_RESERVED);
    portAutosaveFrame();
    ok(portTravelStoryHeld() != NULL && portTravelGuardComing() != NULL, "157, booked again: no trip leaves the guard");
    enter("gor_01", "e_bero");
    enter("tou_02", "s_bero");
    enter("tou_08", "n_bero");
    ok(!swGet(GSWF_TOU_MATCH_RESERVED), "157, come back to without him: it books again");
    file(157, 1, 0, 1);
    in("tou_08", "");
    portGlitzMatchPendingDrop();
    ok(!swGet(GSWF_TOU_MATCH_RESERVED), "157, a file loaded so: the same");
    file(157, 1, 0, 1);
    enter("tou_03", "");
    ok(swGet(GSWF_TOU_MATCH_RESERVED), "157, with the guard to the ring: kept");
    in("tou_05", "n_bero");
    portTravelStoryLeaving("gor_01");
    ok(!swGet(GSWF_TOU_MATCH_RESERVED), "157, taken along to the office by an old trip: called off there");
    swClear(GSWF_TOU_CHAMP_OPENING_SEEN);

    /* the title match of the league climbed again after chapter 3 (the opening not seen again, tou.c evt_rankingReset;
       the belt's scene seen for good): the terminal sets the mark, the guard takes Mario from tou_08 to the ring */
    for (i = 0; i < 2; i++) {
        const int story = i == 0 ? 172 : 180;
        file(story, 0, 0, 1);
        enter("tou_08", "n_bero");
        swSet(GSWF_TOU_TITLE_MATCH_RESERVED);
        swSet(GSWF_TOU_MATCH_RESERVED);
        portAutosaveFrame();
        ok(swGet(GSWF_TOU_TITLE_MATCH_RESERVED) && portTravelStoryHeld() != NULL && portTravelGuardComing() != NULL,
           "after chapter 3, the title match booked: no trip leaves the guard");
        enter("tou_03", "");
        ok(swGet(GSWF_TOU_MATCH_RESERVED) && swGet(GSWF_TOU_TITLE_MATCH_RESERVED), "and it goes to the ring with its mark");
        file(story, 1, 1, 1);
        enter("gor_01", "e_bero");
        enter("tou_08", "n_bero");
        ok(!swGet(GSWF_TOU_MATCH_RESERVED) && !swGet(GSWF_TOU_TITLE_MATCH_RESERVED), "come back to without him: books again");
        file(story, 1, 1, 1);
        in("tou_08", "");
        portGlitzMatchPendingDrop();
        ok(!swGet(GSWF_TOU_MATCH_RESERVED) && !swGet(GSWF_TOU_TITLE_MATCH_RESERVED), "a file loaded so: the same");
        file(story, 1, 1, 1); /* (on foot: tou_04's script takes who has the mark to the locked room) */
        enter("tou_04", "w_bero");
        ok(!swGet(GSWF_TOU_MATCH_RESERVED) && !swGet(GSWF_TOU_TITLE_MATCH_RESERVED), "the corridor is free of it");
        file(story, 0, 1, 1); /* (0.7.1's load dropped the booking and left the mark) */
        enter("tou_04", "w_bero");
        ok(!swGet(GSWF_TOU_TITLE_MATCH_RESERVED), "and of the mark alone");
    }
    file(160, 0, 0, 1);

    /* the title match's mark alone (what 0.7.1 left of a loaded file's booking), and at story 157 */
    file(156, 0, 1, 0);
    enter("tou_04", "n_bero");
    ok(!swGet(GSWF_TOU_TITLE_MATCH_RESERVED), "the mark with no match booked goes before the corridor's guard sees it");
    file(156, 0, 0, 0);
    enter("tou_08", "n_bero");
    swSet(GSWF_TOU_TITLE_MATCH_RESERVED); /* (the terminal: the mark, a few messages, then the booking) */
    portAutosaveFrame();
    ok(swGet(GSWF_TOU_TITLE_MATCH_RESERVED), "the terminal's own mark stays while it speaks");
    file(157, 0, 0, 1);
    enter("tou_08", "n_bero");
    swSet(GSWF_TOU_TITLE_MATCH_RESERVED);
    portAutosaveFrame();
    swSet(GSWF_TOU_MATCH_RESERVED);
    portAutosaveFrame();
    ok(!swGet(GSWF_TOU_TITLE_MATCH_RESERVED) && swGet(GSWF_TOU_MATCH_RESERVED), "booked again at 157: to the ring");

    /* a file loaded: the same, without its guard */
    file(140, 1, 0, 0);
    in("tou_10", "");
    portGlitzMatchPendingDrop();
    ok(!swGet(GSWF_TOU_MATCH_RESERVED), "a file loaded in a locker room books again");
    file(156, 1, 1, 0);
    in("tou_08", "");
    portGlitzMatchPendingDrop();
    ok(!swGet(GSWF_TOU_TITLE_MATCH_RESERVED), "and the title match's mark goes with it");
    file(157, 1, 0, 1);
    portGlitzMatchPendingDrop();
    ok(swGet(GSWF_TOU_MATCH_RESERVED), "a file loaded at 157 keeps the first match");

    /* saves: held in Glitzville while a match is booked, nowhere else */
    file(140, 0, 0, 0);
    enter("tou_02", "w_bero");
    sSaves = 0;
    enter("tou_04", "w_bero");
    ok(sSaves == 1, "nothing booked: a room change saves");
    swSet(GSWF_TOU_MATCH_RESERVED);
    enter("tou_02", "e_bero");
    ok(sSaves == 1 && portGlitzMatchPending(), "booked: no save in Glitzville");
    enter("gor_01", "e_bero");
    ok(sSaves == 2 && !portGlitzMatchPending(), "a booking taken along holds no save in Rogueport");

    /* the walk out of Grubba's office calls a match off: a trip out of it or its duct too, but not the ring's */
    file(160, 1, 0, 1);
    in("tou_13", "w_bero");
    portTravelStoryLeaving("tou_05");
    ok(swGet(GSWF_TOU_MATCH_RESERVED), "from the duct into the office: kept");
    portTravelStoryLeaving("gor_01");
    ok(!swGet(GSWF_TOU_MATCH_RESERVED), "a trip out of the duct calls it off");
    file(160, 1, 0, 1);
    in("tou_05", "n_bero");
    portTravelStoryLeaving("gor_01");
    ok(!swGet(GSWF_TOU_MATCH_RESERVED), "a trip out of the office calls it off");
    file(157, 1, 0, 1);
    portTravelStoryLeaving("gor_01");
    ok(swGet(GSWF_TOU_MATCH_RESERVED), "not at 157");
    file(156, 1, 1, 1);
    portTravelStoryLeaving("gor_01");
    ok(swGet(GSWF_TOU_MATCH_RESERVED), "nor the title match on its way");

    printf("glitz_booked_test: %d checks, %d failed\n", sDone, sBad);
    return sBad != 0;
}
