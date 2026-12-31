/* Unit test for the one rule every mode's start asks (port/modes.h portModeStartRefusal), by the real modes_aurora.c and
 * mode_leave_aurora.c, and for the curtain call, which asked less than the modes did: in the Pit in co-op the trip to its
 * stage ended the run, inside a house Mario came back without the floor under him, and as the paper boat he came back on
 * his feet in the water. Every other part of the game is a stub (tests/port/stub_undefined.py) or an answer below. */
#include <stdio.h>
#include <string.h>

#include "driver/seqdrv.h"
#include "driver/swdrv.h"
#include "evt/evt_story.h"
#include "mario/mario.h"
#include "mario/mario_pouch.h"
#include "mario/mariost.h"
#include "pmario_sound.h"
#include "port/modes.h"
#include "port/playmodes.h"

int portCurtainReplay(const char** why);

static GlobalWork sGp;
GlobalWork* gp = &sGp;
static PouchData sPouch;
static MarioWork sMario;
static int sPitCoop, sFollower, sIndoors;

/* the field, a finished file, Mario free */
s32 seqGetSeq(void) { return SEQ_GAME; }
BOOL seqCheckSeq(void) { return 0; }
MarioWork* marioGetPtr(void) { return &sMario; }
PouchData* pouchGetPtr(void) { return &sPouch; }
s32 marioKeyOffChk(void) { return 0; }
s32 marioCtrlOffChk(void) { return 0; }
int swStoryPeek(void) { return STORY_STG9_02_RETURN_TO_ROGUEPORT; }
int portStateSyncOn(void) { return 0; }
int portStateSyncCoopGuest(void) { return 0; }
int portStateSyncWatcher(void) { return 0; }
int portReplayActive(void) { return 0; }
int portEvtInUserFunc(void) { return 0; }
/* which mode is on (mode_leave_aurora.c's table); none here lends (mode_lending.h: a build without the modes has its own no) */
#ifdef TTYD_BACKEND_AURORA
int portModeLending(void) { return 0; }
#endif
int portPitCoopActive(void) { return sPitCoop; }
int portDojoActive(void) { return 0; }
int portPuzzleActive(const char** name, int* tries, int* won) { (void)name, (void)tries, (void)won; return -1; }
int portTowerActive(void) { return 0; }
int portChapterActive(void) { return 0; }
int portVersusBusy(void) { return 0; }
int portRogueActive(void) { return 0; }
int portPit1000Active(void) { return 0; }
int portLevelPlaying(void) { return 0; }
/* where he stands: a house's inside is shown with its door's sound off (portTripIndoors reads it, and more); the
   story's own rule (fast_travel_pc.c) */
s32 psndGetFlag(void) { return sIndoors ? PSND_FLAG_MUTE_DOOR_SFX : 0; }
int portTripIndoors(void) { return sIndoors; }
const char* portTravelStoryKeeps(void) { return sFollower ? "Not while someone is following Mario." : NULL; }

static int sBad;

static void want(const char* where, const char* text) {
    const char* rule = portModeStartRefusal();
    const char* why = NULL;
    const int began = portCurtainReplay(&why);
    if ((rule == NULL) != (text == NULL) || (text != NULL && strcmp(rule, text) != 0)) {
        printf("FAILED: a mode's start %s: \"%s\", not \"%s\"\n", where, rule != NULL ? rule : "let", text != NULL ? text : "let");
        sBad++;
    }
    if (began != (text == NULL) || (text != NULL && (why == NULL || strcmp(why, text) != 0))) {
        printf("FAILED: the curtain call %s: \"%s\", not \"%s\"\n", where, began ? "let" : why, text != NULL ? text : "let");
        sBad++;
    }
}

int main(void) {
    want("in the open", NULL);
    sPitCoop = 1;
    want("in the Pit in co-op", "Another mode is running: finish it first.");
    sPitCoop = 0;
    sIndoors = 1;
    want("inside a house", "Not indoors: step outside first.");
    sIndoors = 0;
    sMario.currMotionId = MARIO_MOTION_SHIP;
    want("as the paper boat", "Not as the boat: go ashore first.");
    sMario.currMotionId = MARIO_MOTION_STAY;
    sFollower = 1;
    want("with a follower", "Not while someone is following Mario.");
    sFollower = 0;
    sMario.characterId = 1;
    want("in Peach's part", "Not now: the story keeps Mario here.");
    sMario.characterId = 0;
    want("in the open again", NULL);
    printf("mode_start_test: %s\n", sBad == 0 ? "ok" : "FAILED");
    return sBad != 0;
}
