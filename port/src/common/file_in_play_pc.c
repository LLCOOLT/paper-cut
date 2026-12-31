/* Is a save file really being played (port/include/port/file_in_play.h). */
#include "port/file_in_play.h"
#include "port/cardsave_pc.h"
#include "port/play_mark.h"
#include "driver/seqdrv.h"
#include "driver/swdrv.h"
#include "mario/mariost.h"
#include "port/practice.h"
#include "port/replay.h"
#include "port/resume.h"
#include "port/statesync.h"
#ifdef TTYD_BACKEND_AURORA
#include "port/title_menu.h"
#endif
#include <stdio.h>
#include <string.h>

int (*gPortSlotRecordsLoad)(int slot);
void (*gPortSlotRecordsCopy)(int from, int to);

static SequenceType sPrevSeq = SEQ_UNDEFINED;
static int sLoaded, sSerial, sNewGame, sCopyNext, sCopy;
static unsigned sFile = PORT_PLAY_FILE_NONE; /* its number (port/play_mark.h) */
static int sFileSlot, sIdLook;                 /* its slot as it was loaded; saved since: has it an id now? */
static char sNameNext[PORT_PLAY_FILE_NAME];    /* portFileInPlayNamed */

static int noFile(SequenceType seq) {
    return seq == SEQ_LOGO || seq == SEQ_TITLE || seq == SEQ_LOAD;
}

/* the name a save with an id had before its first save here (its block's "was=" line, save_files.cpp) */
static void slotWas(int slot, char out[PORT_PLAY_FILE_NAME]) {
    const char* at = strstr(portCardSlotExtra(slot), "\nwas=");
    out[0] = '\0';
    if (at != NULL) {
        snprintf(out, PORT_PLAY_FILE_NAME, "%.*s", (int)strcspn(at + 5, "\r\n"), at + 5);
    }
}

void portFileInPlayLoaded(void) {
    int known = 0;
    sLoaded = 1;
    sSerial++;
    sPrevSeq = seqGetSeq(); /* (the title it was loaded at, not come up again after it) */
    sCopy = sCopyNext;
    sCopyNext = 0;
    /* (not an online host's world, nor a replay's playback: the slot's records aren't that save's. A borrowed file 4 too
       gets its own there: the real one's are kept under that one's id, and come back with it. Also the player's own
       file as he records or has an online room open: left out there, a warp's stayed in the slot, and the file's next
       save made them its own) */
    if (gPortSlotRecordsLoad != NULL && gp != NULL && gp->lastSlot >= 0 && gp->lastSlot <= 3 &&
        !portStateSyncCopyHeld() && !portReplayApart()) {
        known = gPortSlotRecordsLoad((int)gp->lastSlot);
    }
    sNewGame = gp != NULL && swStoryPeek() == 0 && !known;
    {
        /* which file, for the states (port/play_mark.h) */
        char id[80], stamp[PORT_PLAY_FILE_NAME] = "";
        portCardSlotId(portFileSlot(), id, sizeof(id));
        if (sNameNext[0] == '\0') {
            slotWas(portFileSlot(), sNameNext);
        }
        if (gp != NULL && (!sNewGame || (gp->flags & GLOBAL_FLAG_LOADED))) {
            /* (a game begun just now still has the last file's time) */
            portPlayFileStamp(stamp, (long long)OSTicksToSeconds(gp->saveTime), gp->saveCount);
        }
        sFile = portPlayFileOf(sCopy ? PORT_PLAY_PLACE_COPY : portFileSlot(), id, sNameNext, stamp);
        sNameNext[0] = '\0';
        sFileSlot = portFileSlot();
        sIdLook = 0;
    }
}

/* the file's id, once a save has given it one: a state made before it is the same file's after it. Asked after a save
   alone: at any other time the slot's block may be another save's already, about to be loaded */
static void fileIdLook(void) {
    char id[80];
    if (sIdLook && sLoaded && portCardSlotId(sFileSlot, id, sizeof(id)) > 0) {
        sIdLook = 0;
        portPlayFileLearn(sFile, id);
    }
}

unsigned portFilePlayNumber(void) {
    fileIdLook();
    return sLoaded ? sFile : PORT_PLAY_FILE_NONE;
}

const char* portFilePlayName(void) { /* (no look at the id: asked while a save gives it one) */
    return sLoaded ? portPlayFileName(sFile) : "";
}

void portFileInPlayNamed(const char* name) {
    snprintf(sNameNext, sizeof(sNameNext), "%s", name);
}

void portFileInPlaySaved(int slot, long long saveSeconds, int saveCount) {
    char stamp[PORT_PLAY_FILE_NAME];
    if (!sLoaded || gp == NULL || slot != gp->saveSlot || slot != sFileSlot || portStateSyncCopyHeld()) {
        return;
    }
    fileIdLook();
    portPlayFileStamp(stamp, saveSeconds, saveCount);
    portPlayFileSaved(sFile, slot, stamp);
    sIdLook = 1; /* (the save under way gives a file without one its id; a copy one of its own) */
}

void portFileInPlayCopy(int copy) {
    sCopyNext = copy;
}

int portFileOwn(void) {
    return gp != NULL && sLoaded && sCopy != PORT_FILE_BORROWS;
}

int portFileCopy(void) {
    return sLoaded ? sCopy : 0;
}

int portFileCopyLoading(void) {
    return sCopyNext;
}

void portFileInPlaySaving(int slot) {
    if (gp != NULL && slot == gp->saveSlot) {
        portWarpFromSaved(); /* (the card's is newer than what it was loaded from) */
    }
    if (portFileCopy() && gp != NULL && slot == gp->saveSlot) {
        sCopy = 0;
        printf("[file] saved over file %d: the slot is this save's now\n", slot + 1);
        fflush(stdout);
    }
}

void portFilePlayTake(PortFilePlay* p) {
    memset(p, 0, sizeof(*p));
    p->loaded = sLoaded;
    p->loads = portPracticeFileLoads();
    p->slot = portFileSlot();
    p->copy = portFileCopy();
    p->file = portFilePlayNumber();
    snprintf(p->block, sizeof(p->block), "%s", portCardSlotExtra(p->slot));
    portSharedStorageStateTake(&p->storage, p->file);
}

int portFilePlayPut(const PortFilePlay* p, const PortFilePlay* was) {
    char id[32], before[32];
    portCardBlockId(p->block, id, sizeof(id));
    portCardBlockId(was->block, before, sizeof(before));
    if (!p->loaded) {
        sLoaded = 0;
        return was->loaded;
    }
    if (p->slot < 0 ||
        (was->loaded && (p->loads == was->loads || p->file == was->file || /* (it may have had no id yet then) */
                         (p->slot == was->slot && p->copy == was->copy && strcmp(id, before) == 0)))) {
        portSharedStorageStatePut(&p->storage, p->file);
        return 0;
    }
    portCardSlotExtraSet(p->slot, p->block);
    portFileInPlayCopy(p->copy);
    portCardExtraKeepNext(p->slot);
    portCardExtraLoaded(p->slot); /* (which file the settings changed from here on are) */
    portPracticeFileLoaded();
    portSharedStorageStatePut(&p->storage, p->file); /* (after the load, which forgets what the box was) */
    portPracticeTaint();
    printf("[file] file %d's play again (a state's): nothing saves by itself until a file is loaded\n", p->slot + 1);
    fflush(stdout);
    return 1;
}

int portFileNewGame(void) {
    return sNewGame && swStoryPeek() == 0; /* (a test's boot sets its story after it) */
}

int portFileNewGameOnce(int* seen) {
    if (!portFileNewGame() || *seen == sSerial) {
        return 0;
    }
    *seen = sSerial;
    return 1;
}

/* Dropped as the title, the logos or the file select come up, not while they are up: a save warp loads a file at
 * the title, a frame before its map change begins */
void portFileInPlayFrame(void) {
    const SequenceType seq = seqGetSeq();
    fileIdLook();
    if (seq != sPrevSeq && noFile(seq)) {
        sLoaded = 0;
    }
    sPrevSeq = seq;
}

int portFileInPlay(void) {
    return gp != NULL && sLoaded && !noFile(seqGetSeq());
}

int portGameOpening(void) {
    const SequenceType seq = seqGetSeq();
    if (gp == NULL || sLoaded || (seq != SEQ_GAME && seq != SEQ_MAP_CHANGE && seq != SEQ_BATTLE)) {
        return 0;
    }
#ifdef TTYD_BACKEND_AURORA
    if (portTitleTempFile()) {
        return 0;
    }
#endif
    return !portStateSyncCopyHeld();
}

int portFileSlot(void) {
    return gp != NULL && gp->lastSlot >= 0 && gp->lastSlot <= 3 ? (int)gp->lastSlot : -1;
}

int portFileStory(void) {
    return gp != NULL ? (int)swStoryPeek() : 0;
}

int portFileBegun(void) {
    return gp != NULL && swStoryPeek() == 0 && !(gp->flags & GLOBAL_FLAG_LOADED);
}

void portFilePlayer(char* out, int size) {
    snprintf(out, (size_t)size, "%.16s", gp != NULL ? (const char*)gp->playerName : "");
}

void portFilePlayNumberKeep(unsigned number) {
    if (sLoaded && number > PORT_PLAY_FILE_NONE) {
        sFile = number;
    }
}
