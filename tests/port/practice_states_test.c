/* The practice state library's loads (port/src/aurora/practice_states_aurora.c), with the save states a stand-in here: a
 * state made in a battle has no save of its own, only its exact copy, held in the run that made it. It loads there; when
 * another file is played by then (a save warp, another practice state), the player is told that, never that this isn't
 * the run that made it. */
#include "port/practice_states.h"
#include "driver/seqdrv.h"
#include "mario/mariost.h"
#include "port/savestate.h"
#include <stdio.h>
#include <string.h>

static GlobalWork sWork;
GlobalWork* gp = &sWork;
static const char* sFit;  /* why no state goes in now (portSaveStateFits); NULL: they all do */
static int sHeld[PORT_SAVE_STATE_ALL], sAskSlot = -1, sAskLoad, sWarps, sFails;
static char sSaid[256];
static size_t sFileLen; /* the library's one file */
static const char kTemp[] = "practice_states_test.tmp";

SequenceType seqGetSeq(void) { return SEQ_BATTLE; }
BOOL seqCheckSeq(void) { return FALSE; }
s32 swStoryPeek(void) { return 100; }
BOOL marioChkKey(void) { return TRUE; }
BOOL marioChkCtrl(void) { return TRUE; }
s32 psndGetFlag(void) { return 0; }
const char* portTr(const char* text) { return text; }
int portLabOn(const char* id) { (void)id; return 1; }
int portTripIndoors(void) { /* (nowhere in a house) */
    return 0;
}
int portReplayActive(void) { return 0; }
int portStateSyncOn(void) { return 0; }
int portStateSyncHostWorld(void) { return 0; }
int portStateSyncSharedBattle(void) { return 0; }
int portStateSyncCopyHeld(void) { return 0; }
int portHardcoreActive(void) { return 0; }
int portModeLending(void) { return 0; }
int portModeHeld(void) { return 0; }
int portModeHoldsMay(int kind, const char** why) { (void)kind; (void)why; return 1; }
int portTitleTempFile(void) { return 0; }
int portExhibitionRoom(void) { return 0; }
const char* portAreaName(const char* area) { (void)area; return ""; }
void portPracticeGameDir(const char* sub) { (void)sub; }
const char* portPracticeUserDir(void) { return "."; }
int portPracticeFileLoads(void) { return 0; }
void portPracticeTaint(void) {}
const char* portFilePlayName(void) { return "9:1"; }
BOOL portCardSnapshot(void* image) { (void)image; return FALSE; }
void portWarpRequestSave(const char* path) { (void)path; sWarps++; }
int portMkdir(const char* path) { (void)path; return 0; }
long long portFileSize(const char* path) { (void)path; return sFileLen != 0 ? (long long)sFileLen : -1; }
FILE* portFileWriteOpen(const char* path, const char* mode) { (void)path; return fopen(kTemp, mode); }
int portFileWriteClose(FILE* f, const char* path) {
    (void)path;
    sFileLen = (size_t)ftell(f);
    return fclose(f) == 0;
}
FILE* portFopen(const char* path, const char* mode) { (void)path; return fopen(kTemp, mode); }

/* the save states */
int portSaveStateSupported(void) { return 1; }
int portSaveStateHas(int slot) { return sHeld[slot]; }
int portSaveStateFits(int slot, const char** why) {
    if (why != NULL) {
        *why = sHeld[slot] ? sFit : "That slot is empty";
    }
    return sHeld[slot] && sFit == NULL;
}
void portSaveStateRequest(int slot, int load) {
    sAskSlot = slot;
    sAskLoad = load;
}
void portSaveStateNoticeMade(const char* shown, const char* english) {
    (void)english;
    snprintf(sSaid, sizeof(sSaid), "%s", shown);
}

static void check(const char* what, int ok) {
    if (!ok) {
        printf("practice_states_test: FAILED: %s (said: \"%s\")\n", what, sSaid);
        sFails++;
    }
}
/* one asked for, and the save states' answer: 1 when a slot was used */
static int run(int load) {
    const char* why = NULL;
    int slot;
    sSaid[0] = '\0';
    sAskSlot = -1;
    if (load) {
        portPracticeStateLoad("Jumps", "A", &why);
    } else {
        portPracticeStateSave("Jumps", "A", &why);
    }
    portPracticeStatesFrame();
    if (sAskSlot < 0 || sAskLoad != load) {
        return 0;
    }
    slot = sAskSlot;
    sHeld[slot] = 1;
    portPracticeStateDone(slot - PORT_SAVE_STATE_LIBRARY, load, 1);
    return 1;
}

int main(void) {
    static const char kFile[] = "That state is from another file.";
    int i;
    sWork.inBattle = 1;
    check("a battle's state saved", run(0) && strstr(sSaid, "for this run only") != NULL);
    check("it loads in the run that made it", run(1) && strstr(sSaid, "loaded") != NULL);
    sFit = kFile;
    check("not while another file is played", !run(1) && sWarps == 0);
    check("  and that is what the player is told", strcmp(sSaid, kFile) == 0);
    sFit = NULL;
    check("its own file loaded again: it loads", run(1) && strstr(sSaid, "loaded") != NULL);
    for (i = 0; i < PORT_SAVE_STATE_ALL; i++) {
        sHeld[i] = 0; /* (another run of the program holds none) */
    }
    check("another run's", !run(1) && strstr(sSaid, "only in the run that made it") != NULL);
    remove(kTemp);
    if (sFails) {
        printf("practice_states_test: %d FAILED\n", sFails);
        return 1;
    }
    printf("practice_states_test: ok\n");
    return 0;
}
