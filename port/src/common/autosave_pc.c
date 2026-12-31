/* Autosave at room changes (Gameplay > Autosave, off by default;
 * port/settings/features/autosave.cpp): after Mario goes into another room,
 * once the player has the controls there, the game is saved into the file
 * being played, as a Save Block saves it, so a crash, a Game Over or a closed
 * window costs no more than the room.
 *
 * A room change is any map change the game makes (SEQ_MAP_CHANGE), the same
 * map again too: the Pit of 100 Trials' floors are a few maps over and over
 * (jon_00 for floor after floor), and by the map's name alone none of them
 * was ever a change, so the Pit never saved (#71). Its floor is the file's
 * (GSW_JON_FLOOR), so a save there loads on that floor.
 *
 * The save is quick resume's (resume_aurora.c, portCardSnapshot): made in
 * memory without touching the running game, then put in the card's slot
 * and written out by the game's own card manager as a Save Block's save of
 * the same file (portCardAutosave: its id, its settings as they are now; both
 * copies on the card, the other one first). It loads where Mario stood as he
 * came in.
 *
 * Not while the card is busy (a Save Block's own save), in a scene, a battle,
 * a menu or a partner's action (quick resume's "safe"), inside a house or
 * shop shown on walking in, in an exhibition's ring, while any mode lends
 * (port/include/port/mode_lending.h: the boss rush, the endless Glitz Pit,
 * refights, the raid, the dojo, puzzles, versus, the Paper Tower's floors:
 * the pouch or the map isn't the file's, and such a save would load on a map
 * with no way out), or after the practice tools changed the game. The choice
 * of how often: every room, or at a room change once 2, 5 or 10 minutes have
 * gone since the last save.
 *
 * The modes that keep progress of their own (Aurora) keep it at each floor or
 * round instead, whatever the minutes: the Paper Tower's and the Pit in
 * co-op's deepest floor (paper_tower.txt, pit_coop.txt), the endless Glitz
 * Pit's most rounds (modes.txt, port/settings/features/modes.cpp).
 *
 * Online, the host saves its own file as at home. Not a co-op guest's game
 * (its world is the host's: port/statesync.h), nor during a replay: the save
 * puts a slot into the game's card data and keeps the card manager busy for a
 * few frames on this game alone and on this machine's clock, which the
 * recording doesn't have. Nor the title menu's file for the modes (never
 * saved). Headless too (tests): the same, without the modes. */
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "port/file_in_play.h"
#include "driver/seqdrv.h"
#include "driver/swdrv.h"
#include "evt/evt_story.h"
#include "manager/cardmgr.h"
#include "mario/mario.h"
#include "mario/mariost.h"
#include "port/cardsave_pc.h"
#include "port/open_world.h"
#include "port/shared_storage.h"
#include "port/statesync.h"
#include "port/special_places.h"
#include "port/practice.h"
#include "port/replay.h"
#include "port/resume.h"
#include "port/settings.h"
#ifdef TTYD_BACKEND_AURORA
#include <SDL3/SDL_timer.h>
#include "port/mode_lending.h"
#include "port/title_menu.h"
#include "port/postgame.h"
#include "port/postgame_extra.h"
#include "port/playmodes.h"
#endif

BOOL portCardSnapshot(void* image);                     /* cardmgr.c */
const char* portCardSnapshotHeld(void);                 /* cardmgr.c: Mario in a state a save can't carry */
BOOL portCardAutosave(s32 slot, const void* image);      /* cardmgr.c */

static uint8_t sImage[PORT_CARD_SLOT_SIZE];
static char sRoom[sizeof(((GlobalWork*)0)->currentMapName)];
static int sPending, sWriting, sChanged;
static unsigned long long sLastSave;
static int* sMode;

/* when the last autosave finished writing (SDL ms, 0: none yet), and whether it failed */
unsigned long long gPortAutosaveAt;
int gPortAutosaveFailed;

/* this machine's clock in ms (the mark's: SDL's on Aurora) */
static unsigned long long nowMs(void) {
#ifdef TTYD_BACKEND_AURORA
    return SDL_GetTicks();
#else
    struct timespec ts;
    timespec_get(&ts, TIME_UTC);
    return (unsigned long long)ts.tv_sec * 1000u + (unsigned long long)(ts.tv_nsec / 1000000);
#endif
}

int portAutosaveOn(void) {
    if (sMode == NULL) {
        sMode = portSettingsDeclare("autosave", PORT_AUTOSAVE_DEFAULT, 0, 4);
    }
    return *sMode != 0;
}

void portAutosaveMark(int ok) {
    const unsigned long long now = nowMs();
    gPortAutosaveFailed = !ok;
    gPortAutosaveAt = now != 0 ? now : 1;
}

/* as quick resume's (resume_aurora.c): not inside a house or shop shown on walking in (a save there loads
   with the floor gone and Mario falling for ever) or in a cabin of the Excess Express (portTripIndoors), nor in an
   exhibition's room (no way out but its fight).
   Not safe now keeps the save pending, for when it is */
static int safe(void) {
    return gp != NULL && seqGetSeq() == SEQ_GAME && !seqCheckSeq() && !gp->inBattle && marioChkKey() &&
           marioChkCtrl() && !portTripIndoors() &&
#ifdef TTYD_BACKEND_AURORA
           !portExhibitionRoom() &&
#endif
           !portGlitzMatchPending() && /* (a match booked, its guard on his way: port/resume.h) */
           gp->saveSlot >= 0 && gp->saveSlot < 4;
}

static int inGlitzville(void) {
    return gp != NULL && strncmp(gp->currentMapName, "tou_", 4) == 0;
}

int portGlitzMatchPending(void) {
    /* (in Glitzville alone: a booking a trip took along, as 0.7.1 let one, held every save in every room after) */
    return inGlitzville() && swGet(GSWF_TOU_MATCH_RESERVED);
}

/* The booking is one whose guard walks in to fetch Mario (evt_gardman, through the door): a locker room's, minor
   league tou_10, major league tou_08, the champion's tou_07. Not chapter 3's title match once its guard came: from
   tou_11 through the restroom and tou_04's toilet to tou_08's stall (story 157,
   STORY_STG3_21_1ST_MATCH_WITH_RAWK_HAWK) the flag waits for tou_03's ring, whose evt_match needs it (0 runs the
   spectators' evt_watch_match: no Rawk Hawk, the story stuck; the 48d_rawk_hawk row). Nor on the way there a step
   before: Mario comes up in tou_08's stall with the belt's scene seen and both flags set, and 157 follows as he walks
   out of it (tou_08.c evt_toile). That match alone: lost, Mario books Rawk Hawk again at 157 with the match's opening
   seen, and after chapter 3 with the belt's scene seen for good, and the guard fetches him both times */
static int glitzGuardRoom(void) {
    const char* map = gp->currentMapName;
    const int story = swStoryPeek();
    if (strcmp(map, "tou_10") != 0 && strcmp(map, "tou_08") != 0 && strcmp(map, "tou_07") != 0) {
        return 0;
    }
    if (story == STORY_STG3_21_1ST_MATCH_WITH_RAWK_HAWK) {
        return swGet(GSWF_TOU_CHAMP_OPENING_SEEN) != 0;
    }
    return story > STORY_STG3_21_1ST_MATCH_WITH_RAWK_HAWK ||
           !(swGet(GSWF_TOU_TITLE_MATCH_RESERVED) && swGet(GSWF_TOU03_CHAMPION_CROWNED_SEEN));
}

int portGlitzGuardComing(void) {
    return portGlitzMatchPending() && glitzGuardRoom();
}

/* The title match's own mark (GSWF_TOU_TITLE_MATCH_RESERVED: tou_04's guard takes Mario to the locked room, not to the
   ring) where it can only lead wrong, dropped */
static void titleMarkDrop(const char* why) {
    swClear(GSWF_TOU_TITLE_MATCH_RESERVED);
    printf("[autosave] the title match's mark dropped in %s, story %d: %s\n", gp->currentMapName, (int)swStoryPeek(), why);
    fflush(stdout);
}

/* each frame: at story 157 Mario is out of the locked room. Booked again then (the first booking lost), the mark took
   him there for ever, as only the way out before 157 takes it back (an open-world file: open_world_pc.c titleFrame) */
static void titleMarkFrame(void) {
    if (inGlitzville() && swGet(GSWF_TOU_TITLE_MATCH_RESERVED) &&
        swStoryPeek() == STORY_STG3_21_1ST_MATCH_WITH_RAWK_HAWK && !portOpenOn() && !portStateSyncCopyHeld()) {
        titleMarkDrop("the way is to the ring now");
    }
}

static void bookingDrop(const char* where) {
    swClear(GSWF_TOU_MATCH_RESERVED);
    swClear(GSWF_TOU_TITLE_MATCH_RESERVED); /* (the title match's: set again as it's booked again) */
    printf("[autosave] %s with a Glitz Pit match booked and no guard coming: the booking dropped\n", where);
    fflush(stdout);
}

void portGlitzMatchPendingDrop(void) {
    if (!portGlitzMatchPending()) {
        return;
    }
    if (!glitzGuardRoom()) {
        printf("[autosave] a file loaded with a Glitz Pit match booked in %s, story %d: its guard came already, the "
               "booking kept\n",
               gp->currentMapName, (int)swStoryPeek());
        fflush(stdout);
        return;
    }
    bookingDrop("a file loaded");
}

static int sLoading = 1; /* a file's first frame in the field is still ahead (portAutosaveFrame) */

void portGlitzRoomIn(void) {
    if (!inGlitzville() || portStateSyncCopyHeld()) { /* (a guest online: the host's booking, and the host's guard) */
        return;
    }
    if (swGet(GSWF_TOU_TITLE_MATCH_RESERVED) && swStoryPeek() >= STORY_STG3_34_RETURN_TO_ROGUEPORT &&
        strcmp(gp->currentMapName, "tou_03") != 0) {
        /* (after chapter 3 the guard takes Mario from tou_08 straight to the ring, tou.c talk_gardman, and the match
           takes the mark back: in any other room he was left behind, and tou_04 would lead to chapter 3's locked room) */
        if (swGet(GSWF_TOU_MATCH_RESERVED)) {
            bookingDrop(sLoading ? "a file loaded" : "a room entered");
        } else {
            titleMarkDrop("no match booked");
        }
        return;
    }
    if (swGet(GSWF_TOU_TITLE_MATCH_RESERVED) && !swGet(GSWF_TOU_MATCH_RESERVED) &&
        !swGet(GSWF_TOU03_CHAMPION_CROWNED_SEEN) && strcmp(gp->currentMapName, "tou_03") != 0) {
        /* (0.7.1 dropped a loaded file's booking and left the mark: tou_03's belt scene waits for a Rawk Hawk who is
           there with a match booked only) */
        titleMarkDrop("no match booked");
    }
    if (!portGlitzGuardComing()) {
        return;
    }
    if (strcmp(gp->currentMapName, "tou_07") == 0 && strcmp(gp->beroEnterName, "e_bero") == 0) {
        return; /* (out of the air duct: the room's own script sends the guard again, tou_07.c) */
    }
    bookingDrop(sLoading ? "a file loaded" : "a locker room entered");
}

/* the modes' own progress, kept as it is made (Aurora: their files; each writes only a new deepest floor, by
   its own rules: not a helped climb) */
static void modesFrame(void) {
#ifdef TTYD_BACKEND_AURORA
    if (portReplayActive() || portReplayApart()) {
        return;
    }
    if (portTowerAutosave() | portPitCoopAutosave()) {
        portAutosaveMark(1);
    }
#endif
}

/* once a retrace (vi_aurora.c, the headless vi_pc.c), after quick resume's */
void portAutosaveFrame(void) {
    static const unsigned long long kGap[] = {0, 0, 2 * 60000, 5 * 60000, 10 * 60000};
    const unsigned long long now = nowMs();
    const int on = portAutosaveOn();
    /* a file's first frame in the field after the title, the file select or a Game Over: a save made with a Glitz
       Pit match booked (by 0.6.0's autosave or quick resume) loads with no guard coming; the booking dropped */
    if (gp != NULL && seqGetSeq() == SEQ_GAME && !seqCheckSeq()) {
        if (sLoading) {
            sLoading = 0;
            portGlitzMatchPendingDrop();
        }
    } else if (gp == NULL || (seqGetSeq() != SEQ_MAP_CHANGE && seqGetSeq() != SEQ_BATTLE && seqGetSeq() != SEQ_GAME)) {
        sLoading = 1;
    }
    titleMarkFrame();
    if (sWriting) {
        /* the game's card manager writes it over the next frames */
        if (!cardIsExec()) {
            sWriting = 0;
            portAutosaveMark(cardGetCode() == CARD_RESULT_READY);
        }
        return;
    }
    if (on && gp != NULL) {
        modesFrame();
    }
    if (!on || gp == NULL || seqGetSeq() != SEQ_GAME || !portFileInPlay() || !portFileOwn()) {
        /* the title, a file loading, a Game Over: the first room after isn't a change (a room
         * change itself goes through SEQ_MAP_CHANGE, and a battle returns to its room) */
        if (!on || gp == NULL || (seqGetSeq() != SEQ_MAP_CHANGE && seqGetSeq() != SEQ_BATTLE)) {
            sRoom[0] = '\0';
            sPending = 0;
            sChanged = 0;
        } else if (seqGetSeq() == SEQ_MAP_CHANGE && sRoom[0] != '\0') {
            sChanged = 1; /* (from a room played: the same map again counts too, a Pit floor) */
        }
        return;
    }
    if (sChanged || strncmp(sRoom, gp->currentMapName, sizeof(sRoom)) != 0) {
        if (sRoom[0] != '\0') {
            sPending = 1;
        }
        sChanged = 0;
        memcpy(sRoom, gp->currentMapName, sizeof(sRoom));
        sRoom[sizeof(sRoom) - 1] = '\0';
    }
    if (!sPending || !safe() || cardIsExec() ||
        portCardSnapshotHeld() != NULL) { /* (a plane, a pipe, a jump ...: saved once he lands, cardmgr.c) */
        return;
    }
    if (
#ifdef TTYD_BACKEND_AURORA
        portModeLending() || /* (a mode lends: a loadout, its map, versus's words; port/include/port/mode_lending.h) */
        portTitleTempFile() || /* (nor the title menu's file for the modes, never saved: title_menu.h) */
#endif
        portPracticeTainted() ||
        portSpecialLending() || /* (a special place's visit, every build: port/special_places.h) */
        portStateSyncCopyHeld() || /* (nor online the host's world, a co-op guest's: port/statesync.h) */
        portReplayActive() || portReplayApart()) { /* (this game alone: see the top) */
        sPending = 0;
        return;
    }
    if (strncmp(sRoom, "jon_", 4) != 0 && sLastSave != 0 && now - sLastSave < kGap[*sMode]) {
        sPending = 0; /* too soon: the next room change tries again */
        return;
    }
    sPending = 0;
    portSharedStorageCardSaving(gp->saveSlot); /* (the shared box's revision, in the save's words) */
    if (portCardSnapshot(sImage) && portCardAutosave(gp->saveSlot, sImage)) {
        sWriting = 1;
        sLastSave = now != 0 ? now : 1;
        if (strncmp(sRoom, "jon_", 4) == 0) {
            printf("[autosave] file %d saved in %s, Pit floor %d\n", gp->saveSlot + 1, sRoom,
                   (int)swByteGet(GSW_JON_FLOOR) + 1);
        } else {
            printf("[autosave] file %d saved in %s\n", gp->saveSlot + 1, sRoom);
        }
    } else {
        printf("[autosave] file %d: no snapshot in %s\n", gp->saveSlot + 1, sRoom);
    }
    fflush(stdout);
}
