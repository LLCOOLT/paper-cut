/* Quick resume (General > Quick resume, on by default): the game as it is,
 * kept as a save of its own that the launcher's Continue loads, so a phone
 * app closed in the background (iOS ends them as it likes) or a window shut
 * without saving loses nothing.
 *
 * Save states can't do this: they hold this run's memory, pointers and all
 * (savestate_aurora.c). This is a real save instead, made as a Save Block
 * makes one (portCardSnapshot, cardmgr.c) but never written to the card:
 * about every half second while the player has control in the field (not in
 * a scene, a battle, a menu or a partner's action, where a save would catch a
 * script halfway), it's made in memory; it's written out as
 * <user>/resume_<game ID>.gci when the app goes to the background or quits,
 * and once a minute meanwhile. Beside it, resume_<game ID>.txt names the
 * save file it came from, so that Continue loads it as that file and a later
 * Save Block save goes to the player's own file; then "v2", and where and when
 * the save was made ("time=<Unix seconds>", "map=gor_01", "area=<the area's
 * name, UTF-8>"), for the recovery screen after a crash (crash_report.cpp).
 * "file=" is that file's name, known by it while it has no id (port/play_mark.h).
 * "card=<save> <save>" (0.7.1) is the save the card's file holds and the one before it (portSaveStamp): when the
 * card has neither, the file was played on elsewhere or put there by hand, and Continue, whose next save would go
 * over it, asks first (portResumeCardChanged; a sidecar without the line never asks). Two, as quick resume's files
 * and the card's are written at the same time: a program ended between them has the card at the earlier one.
 * "copy=1" (0.7.1): a save warp's play, not saved as file 4 yet: warp_pc.c loads it as that again, never as the
 * player's own file 4, over which the next autosave would go. Nothing to ask then. */
#include "port/bg_write.h"
#include "port/file_in_play.h"
#include "port/record_file.h"
#include "port/play_mark.h"
#include "port/file_pc.h"
#include <stdio.h>
#include <string.h>
#include <time.h>
#include "port/area_maps.h"
#include "driver/seqdrv.h"
#include "mario/mario.h"
#include "mario/mariost.h"
#include "mario/mario_pouch.h"
#include "port/file_write.h"
#include "port/cardsave_pc.h"
#include "port/statesync.h"
#include "port/handheld.h"
#include "port/mode_lending.h"
#include "port/platform.h"
#include "port/playmodes.h"
#include "port/replay.h"
#include "port/resume.h"
#include "port/save_files.h"
#include "port/settings.h"
#include "port/title_menu.h"
#include "port/postgame_extra.h"
#include "port/practice.h"
#include "port/boards.h"
#include "port/brothers.h"
#include "port/party.h"
#include "port/soft_crash.h"
#include "port/special_places.h"

#include <SDL3/SDL.h>
#include <stdlib.h>

BOOL portCardSnapshot(void* image); /* cardmgr.c */

#define GCI_HEADER 0x40
#define SNAP_EVERY 30      /* frames between snapshots */
#define WRITE_EVERY 3600   /* frames between writes of a changed snapshot */

static uint8_t sImage[PORT_CARD_SLOT_SIZE];
static int sHave, sDirty, sSlot;
static int sSnapCopy; /* the snapshot is a save warp's play, not saved as file 4 yet (portFileCopy): Continue's too */
static int sWriteSoon; /* a write asked for while the last was under way: at the next look, not a minute later */
static long long sSnapTime; /* when the snapshot was made (the computer's clock, Unix seconds) */
static char sSnapMap[16];   /* and on which map */
static char sSnapFile[PORT_PLAY_FILE_NAME]; /* and of which file (its name: port/play_mark.h) */
static int sSnapLuigiHp = -1, sSnapLuigiFp = -1; /* Brothers mode: Luigi's then (-1: none), Continue keeps them */
static unsigned sFrame, sLastWrite;
/* held while the snapshot is made, changed or read for a write: portResumeLastWords comes from any thread */
static SDL_SpinLock sSnapLock;
static int sSnapNow; /* portResumeKeepNow: a snapshot whatever the frame and the switches say */
static int* sOn;
/* the save each of the card's files holds, and the one before it ("": not looked at yet) */
static char sCard[4][2][PORT_SAVE_STAMP_MAX];
static void crashSafeForget(const char* gameId, int slot);
static int crashSafeOn(void);

static int on(void) {
    if (sOn == NULL) {
        sOn = portSettingsDeclare("quick_resume", 1, 0, 1);
    }
    return *sOn != 0;
}

/* the card's file slot holds the save with this stamp now; 1 when that is news */
static int cardHolds(int slot, const char* stamp) {
    char(*card)[PORT_SAVE_STAMP_MAX] = sCard[slot];
    if (stamp[0] == '\0' || strcmp(card[0], stamp) == 0) {
        return 0; /* ("": no memory left to read the card with. No "card=" line then, and Continue doesn't ask) */
    }
    snprintf(card[1], sizeof(card[1]), "%s", card[0][0] != '\0' ? card[0] : stamp);
    snprintf(card[0], sizeof(card[0]), "%s", stamp);
    return 1;
}

static void cardLook(int slot) {
    if (sCard[slot][0][0] == '\0') {
        char stamp[PORT_SAVE_STAMP_MAX];
        portSaveCardStamp(PORT_GAME_ID, slot, stamp); /* (this file not saved yet in this run) */
        cardHolds(slot, stamp);
    }
}

void portResumePath(char* out, size_t size, const char* gameId, int sidecar) {
    snprintf(out, size, "%s/resume_%s.%s", portSettingsUserPath(), gameId, sidecar ? "txt" : "gci");
}

/* the player has the controls in the field: a save now is a clean one. Not
 * inside a house or shop the game shows on walking in (evt_door.c: the room
 * appears, its floor's collision goes on, snd_door_in): a save there loads
 * with the map as it starts, the inside hidden, and Mario fell through the
 * floor for ever (tou_01's bar); the snapshot from just outside stays. Nor in
 * a part of the room only its own script shows (portTripIndoors: the Excess
 * Express's cabins and its shop, Riverside's lower floor, Keelhaul's shop). */
/* Nor while a mode lends anything (port/include/port/mode_lending.h: a boss rush's or a raid's loadout, a mode's
 * map, versus's words, the Pit's scaling), from its start's frame (the map change asked, the lent pouch in a
 * room of the file's) to Mario back in his spot: a snapshot then was the lent pouch in a normal room, or a
 * mode's map with no way out and no mode running, which Continue loaded. Nor with a map change asked. */
static int safe(void) {
    return portFileInPlay() && seqGetSeq() == SEQ_GAME && !seqCheckSeq() && !gp->inBattle && marioChkKey() &&
           marioChkCtrl() &&
           !portTripIndoors() && /* (inside: a map change clears it) */
           gp->saveSlot >= 0 && gp->saveSlot < 4 &&
           !portStateSyncCopyHeld() && /* (online: the host's world, never the guest's own) */
           !portModeLending() &&       /* (a mode's: see above) */
           !portTitleTempFile() && /* (the title menu's file for the modes: never saved, title_menu.h) */
           !portExhibitionRoom() && /* (an exhibition's room: no way out but its fight, postgame_extra.h) */
           !portGlitzMatchPending() && /* (a Glitz Pit match booked, its guard on his way: port/resume.h) */
           !portSpecialSceneRoom(gp->currentMapName); /* (a visit to a special place lends, above; in the story's own
                                                         Excess Express, Peach's rooms and Bowser's stages none was made
                                                         either: Continue went back to before them) */
}

/* One write of quick resume's two files, asked for by the game's thread: the periodic one is made on a thread of its
 * own (as the crash-safe snapshots' below), so that every one is on the disk before it takes the last one's place and
 * a slow microSD card still doesn't hitch the frame. It was written on the game's thread and not synced: a battery run
 * out just after could leave an empty file where the last good one was. */
typedef struct ResumeJob {
    uint8_t image[PORT_CARD_SLOT_SIZE];
    char gci[1024], txt[1024];
    char side[320]; /* the sidecar's text */
    char map[16];
    int slot, copy;
} ResumeJob;
static ResumeJob sJob;          /* (one at a time: sBusy) */
static SDL_AtomicInt sBusy;     /* a write under way */
static SDL_AtomicInt sFailed;   /* the last one off the game's thread failed: the next writes again */

static int resumeFiles(const ResumeJob* job, int quick) {
    FILE* f;
    static const uint8_t meta[PORT_CARD_META_SIZE];
    uint8_t header[GCI_HEADER];
    int of = -1, version = 0, copy = 0, ok;
    /* a GCI as the save warps read one (warp_pc.c): the game ID first, then
     * the card's file header (unused there), then the slot */
    memset(header, 0, sizeof(header));
    memcpy(header, PORT_GAME_ID, 6);
    /* Two files, each written whole: for another save file than the last, the old save goes first and the
     * sidecar is written before the new save, so a crash between them leaves no quick resume, never one of
     * this file's loaded as another's */
    if ((f = portFopenSoon(job->txt, "r")) != NULL) {
        if (fscanf(f, "%d v%d", &of, &version) != 2 || version != 2) {
            of = -1; /* (none, or an older one's: written again) */
        }
        for (char line[256]; fgets(line, sizeof(line), f) != NULL;) {
            copy |= strncmp(line, "copy=1", 6) == 0; /* (a save warp's play is another file than file 4's) */
        }
        fclose(f);
    }
    if (of != job->slot || copy != job->copy) {
        if (portRemove(job->gci) != 0 && portPathKind(job->gci) != 0) {
            return 0; /* (another program holds it: never the other file's save under this one's sidecar) */
        }
        if ((f = portFileWriteOpen(job->txt, "w")) == NULL) {
            return 0;
        }
        fprintf(f, "%d\nv2\n%s", job->slot, job->copy ? "copy=1\n" : ""); /* v2: never made inside a house (0.4.1, safe(); warp_pc.c checks) */
        if (!portFileWriteClose(f, job->txt)) {
            return 0;
        }
    }
    f = portFileWriteOpen(job->gci, "wb");
    if (f == NULL) {
        return 0;
    }
    ok = fwrite(header, 1, sizeof(header), f) == sizeof(header);
    ok = fwrite(meta, 1, sizeof(meta), f) == sizeof(meta) && ok;
    ok = fwrite(job->image, 1, sizeof(job->image), f) == sizeof(job->image) && ok;
    if (!portFileWriteClose(f, job->gci) || !ok) {
        return 0; /* (the last one stays; tried again at the next write) */
    }
    /* the sidecar again, now with where and when (the same file's: a crash before this leaves the last
       place and time, never another file's) */
    f = portFileWriteOpen(job->txt, "w");
    if (f != NULL) {
        fputs(job->side, f);
        portFileWriteClose(f, job->txt);
    }
    printf("[resume] written: %s, file %d%s\n", job->map, job->slot + 1, quick ? "" : " (synced)");
    fflush(stdout);
    return 1;
}

static int resumeThread(void* arg) {
    const int ok = resumeFiles((const ResumeJob*)arg, 1);
    if (!ok) {
        printf("[resume] the quick resume save couldn't be written in the user folder\n");
        fflush(stdout);
        SDL_SetAtomicInt(&sFailed, 1);
    }
    SDL_SetAtomicInt(&sBusy, 0);
    return ok;
}

/* the write under way done (tens of ms at most, on a slow card): before the files are written, read or dropped here */
static void resumeWait(void) {
    while (SDL_GetAtomicInt(&sBusy)) {
        SDL_Delay(1);
    }
    if (SDL_SetAtomicInt(&sFailed, 0) && sHave) {
        sDirty = 1;
    }
}

/* quick: off the game's thread; one asked for while the last is under way waits for the next look (sWriteSoon).
 * Every other write (portResumeFlush: the app going to the background, quitting, a restart, sleep) is there when this
 * returns. */
static void resumeWrite(int quick) {
    const char* area;
    int n;
    if (quick && SDL_GetAtomicInt(&sBusy)) {
        sWriteSoon = 1;
        return;
    }
    resumeWait();
    if (!sHave || !sDirty || portReplayApart()) {
        return; /* (a replay's playback: someone else's game, not the player's to come back to) */
    }
    memcpy(sJob.image, sImage, sizeof(sJob.image));
    sJob.slot = sSlot;
    sJob.copy = sSnapCopy;
    portResumePath(sJob.gci, sizeof(sJob.gci), PORT_GAME_ID, 0);
    portResumePath(sJob.txt, sizeof(sJob.txt), PORT_GAME_ID, 1);
    area = portAreaName(sSnapMap);
    cardLook(sSlot);
    n = snprintf(sJob.side, sizeof(sJob.side), "%d\nv2\n", sSlot);
    if (sCard[sSlot][0][0] != '\0') {
        n += snprintf(sJob.side + n, sizeof(sJob.side) - (size_t)n, "card=%s %s\n", sCard[sSlot][0], sCard[sSlot][1]);
    }
    snprintf(sJob.side + n, sizeof(sJob.side) - (size_t)n, "file=%s\ntime=%lld\nmap=%s\narea=%.80s\n", sSnapFile, sSnapTime,
             sSnapMap, area != NULL ? area : "");
    n = (int)strlen(sJob.side);
    if (sSnapLuigiHp >= 0 && n > 0 && n < (int)sizeof(sJob.side)) {
        /* (warp_pc.c: Continue keeps them) */
        snprintf(sJob.side + n, sizeof(sJob.side) - (size_t)n, "luigi=%d %d\n", sSnapLuigiHp, sSnapLuigiFp);
    }
    n = (int)strlen(sJob.side);
    snprintf(sJob.side + n, sizeof(sJob.side) - (size_t)n, "%s", sSnapCopy ? "copy=1\n" : "");
    memcpy(sJob.map, sSnapMap, sizeof(sJob.map));
    sDirty = 0;
    sWriteSoon = 0;
    sLastWrite = sFrame;
    if (quick) {
        SDL_Thread* t;
        SDL_SetAtomicInt(&sBusy, 1);
        t = SDL_CreateThread(resumeThread, "quick resume", &sJob);
        if (t != NULL) {
            SDL_DetachThread(t);
        } else {
            resumeThread(&sJob); /* (no threads there: the browser) */
        }
    } else if (!resumeFiles(&sJob, 0)) {
        printf("[resume] the quick resume save couldn't be written in the user folder\n");
        fflush(stdout);
        sDirty = 1;
    }
}

void portResumeFlush(void) {
    if (portFileInPlay()) {
        portRecordOwedNow(); /* (the program may be ended from here on: the records that couldn't be written before) */
    }
    SDL_LockSpinlock(&sSnapLock);
    resumeWrite(0);
    SDL_UnlockSpinlock(&sSnapLock);
}

/* The program is about to end by a decision of its own (Aurora's fatal error, no memory left), on any thread, the game
 * itself well: its snapshot, half a second old, written now, so Continue doesn't come back to the minute before. (Not
 * the end after all, an allocation that whoever asked for it does without: nothing is changed by it.) */
static int lastWords(int always) {
    int i, ok;
    if (sOn == NULL || (!always && !on()) || !sHave) {
        return 0; /* (sOn NULL: no game has run yet) */
    }
    for (i = 0; !SDL_TryLockSpinlock(&sSnapLock); i++) {
        if (i == 300) {
            return 0; /* (this very thread holds it, or one that is stuck: the last write stays) */
        }
        SDL_Delay(1);
    }
    sDirty |= always; /* (written while the switches were on, maybe: once more does no harm) */
    resumeWrite(0);
    ok = !sDirty;
    SDL_UnlockSpinlock(&sSnapLock);
    return ok;
}

void portResumeLastWords(void) {
    lastWords(0);
}

int portResumeEndWords(void) {
    return lastWords(1);
}

/* The run is about to end though the game is well (the graphics gone: port/include/port/gpu_lost.h), between two of its
 * frames: a snapshot of this moment where one can be made, else the last one, written whatever the switches say (with
 * both off there was none: the player's place since the last save was lost). 0: there is none. */
int portResumeKeepNow(void) {
    if (gp != NULL) { /* (the launcher: no game yet) */
        sSnapNow = 1;
        portResumeFrame();
        sSnapNow = 0;
    }
    return portResumeWriteNow();
}

static int fileThere(const char* path) {
    FILE* f = portFopen(path, "rb");
    if (f != NULL) {
        fclose(f);
    }
    return f != NULL;
}

int portResumeOnDisk(void) {
    char path[1024];
    portResumePath(path, sizeof(path), PORT_GAME_ID, 0);
    return fileThere(path);
}

int portResumeFrom(char* path, size_t size, int* slot) {
    if (portReplayApart()) {
        FILE* f;
        *slot = 3;
        portResumePath(path, size, PORT_GAME_ID, 1);
        if ((f = portFopen(path, "r")) != NULL) {
            if (fscanf(f, "%d", slot) != 1 || *slot < 0 || *slot > 3) {
                *slot = 3;
            }
            fclose(f);
        }
        portResumePath(path, size, PORT_GAME_ID, 0);
    } else if (sHave || !portWarpFrom(path, size, slot)) {
        return 0;
    }
    return fileThere(path);
}

void portResumeForget(const char* gameId, int slot) {
    char path[1024];
    FILE* f;
    int of = 3; /* (Continue's slot when the sidecar is gone) */
    resumeWait(); /* (one under way would put them back) */
    crashSafeForget(gameId, slot); /* (the crash-safe snapshots of that file alike: never the old game over the new) */
    if (strcmp(gameId, PORT_GAME_ID) == 0) {
        int i;
        for (i = 0; i < 4; i++) {
            if (slot < 0 || i == slot) {
                sCard[i][0][0] = '\0'; /* (the card's file is another save now: looked at again. With the old one's stamps
                                          in the next quick resume save, Continue asked about a change that had come
                                          before it) */
            }
        }
    }
    portResumePath(path, sizeof(path), gameId, 1);
    if ((f = portFopenSoon(path, "r")) != NULL) {
        if (fscanf(f, "%d", &of) != 1) {
            of = 3;
        }
        fclose(f);
    }
    if (strcmp(gameId, PORT_GAME_ID) == 0 && sHave && (slot < 0 || sSlot == slot)) {
        sHave = sDirty = sWriteSoon = 0; /* this run's, not written out again */
    }
    if (slot >= 0 && of != slot) {
        return;
    }
    /* (the save first: one left with no sidecar is taken for file 4's) */
    portResumePath(path, sizeof(path), gameId, 0);
    if (portRemove(path) == 0) {
        printf("[resume] %s's quick resume save of file %d dropped: the file was replaced\n", gameId, of + 1);
    } else if (portPathKind(path) != 0) {
        /* another program holds it (Windows): the sidecar stays, so it is never taken for file 4's, and says that
           the card's file is another now, so Continue asks */
        portResumePath(path, sizeof(path), gameId, 1);
        if ((f = portFileWriteOpen(path, "w")) != NULL) {
            fprintf(f, "%d\nv2\ncard=- -\n", of);
            portFileWriteClose(f, path);
        }
        printf("[resume] %s's quick resume save of file %d can't be removed: Continue asks\n", gameId, of + 1);
        fflush(stdout);
        return;
    }
    portResumePath(path, sizeof(path), gameId, 1);
    portRemove(path);
}

static int sCardUnread; /* the card's file was held by another program as the two below last asked for its save */

int portResumeCardUnread(void) {
    return sCardUnread;
}

int portResumeCardChanged(const char* gameId, int* slot) {
    char path[1024], line[256], now[PORT_SAVE_STAMP_MAX], was[2][PORT_SAVE_STAMP_MAX];
    FILE* f;
    int of = -1, known = 0, copy = 0;
    sCardUnread = 0;
    resumeWait();
    portResumePath(path, sizeof(path), gameId, 1);
    if ((f = portFopenSoon(path, "r")) == NULL) {
        return 0;
    }
    if (fscanf(f, "%d", &of) != 1) {
        of = -1;
    }
    while (fgets(line, sizeof(line), f) != NULL) {
        known |= sscanf(line, "card=%39s %39s", was[0], was[1]) == 2;
        copy |= strncmp(line, "copy=1", 6) == 0;
    }
    fclose(f);
    if (copy || of < 0 || of > 3) {
        return 0;
    }
    portSaveCardStamp(gameId, of, now);
    *slot = of;
    sCardUnread = now[0] == '\0';
    if (sCardUnread) {
        return 0; /* (no telling: the start waits for it at the title and asks then, warp_pc.c) */
    }
    portResumePath(path, sizeof(path), gameId, 0);
    if (!known) { /* (0.7.0 and older didn't say which save it was made after: the two saves tell) */
        if (portSaveCardBefore(gameId, of, path)) {
            return 0;
        }
        printf("[resume] %s's file %d on the card (%s) isn't the save an older release's quick resume was made after\n",
               gameId, of + 1, now);
        fflush(stdout);
        return 1;
    }
    if ((strcmp(now, was[0]) == 0 || strcmp(now, was[1]) == 0) && portSaveCardSameFile(gameId, of, path)) {
        return 0; /* (a copy has the time and count of the save it was made from, and an id of its own) */
    }
    printf("[resume] %s's file %d on the card is another save (%s) than quick resume's was made after (%s)\n", gameId,
           of + 1, now, was[0]);
    fflush(stdout);
    return 1;
}

/* a sidecar's lines (quick resume's, a snapshot's): the file it is of, and the saves its card had */
typedef struct Side {
    int of, copy;
    char was[2][PORT_SAVE_STAMP_MAX]; /* ("" no such line: 0.7.1's snapshots) */
} Side;

static int sideRead(const char* path, Side* s) {
    char line[256];
    FILE* f = portFopenSoon(path, "r");
    memset(s, 0, sizeof(*s));
    s->of = -1;
    if (f == NULL) {
        return 0;
    }
    if (fscanf(f, "%d", &s->of) != 1 || s->of < 0 || s->of > 3) {
        s->of = -1;
    }
    while (fgets(line, sizeof(line), f) != NULL) {
        s->copy |= strncmp(line, "copy=1", 6) == 0;
        if (sscanf(line, "card=%39s %39s", s->was[0], s->was[1]) != 2 && strncmp(line, "card=", 5) == 0) {
            s->was[0][0] = '\0';
        }
    }
    fclose(f);
    return s->of >= 0;
}

/* crashsafe_<id>_card.txt: this device's own last saves of each of the card's files, a line each ("card<slot>=" as the
 * snapshots' "card="). Quick resume's sidecar knows those of one file only, and of none with quick resume off: a snapshot
 * from before one of them would be asked about as if another device had made it (portSnapshotCardChanged) */
static void cardNotePath(char* out, size_t size, const char* gameId) {
    snprintf(out, size, "%s/crashsafe_%s_card.txt", portSettingsUserPath(), gameId);
}

/* 0: it is there, and another program holds it (a moment is waited for it) */
static int cardNoteRead(const char* gameId, char note[4][2][PORT_SAVE_STAMP_MAX]) {
    char path[1024], line[128];
    FILE* f;
    int read;
    memset(note, 0, sizeof(sCard));
    cardNotePath(path, sizeof(path), gameId);
    if ((f = portFopenSoon(path, "r")) != NULL) {
        fclose(f);
    }
    if ((f = portKeptOpen(path, "r", &read)) == NULL) {
        return read;
    }
    while (fgets(line, sizeof(line), f) != NULL) {
        char a[PORT_SAVE_STAMP_MAX], b[PORT_SAVE_STAMP_MAX];
        int slot;
        if (sscanf(line, "card%1d=%39s %39s", &slot, a, b) == 3 && slot >= 0 && slot < 4) {
            memcpy(note[slot][0], a, sizeof(a));
            memcpy(note[slot][1], b, sizeof(b));
        }
    }
    fclose(f);
    return 1;
}

static void cardNote(int slot) {
    static char sNote[4][2][PORT_SAVE_STAMP_MAX];
    static int sNoteRead;
    char path[1024], text[512];
    int i, n = 0;
    if (!sNoteRead) {
        char there[4][2][PORT_SAVE_STAMP_MAX];
        sNoteRead = cardNoteRead(PORT_GAME_ID, there);
        for (i = 0; i < 4; i++) {
            if (sNote[i][0][0] == '\0') { /* (what came while it was held stays) */
                memcpy(sNote[i], there[i], sizeof(sNote[i]));
            }
        }
    }
    memcpy(sNote[slot], sCard[slot], sizeof(sNote[slot]));
    for (i = 0; i < 4; i++) {
        if (sNote[i][0][0] != '\0') {
            n += snprintf(text + n, sizeof(text) - (size_t)n, "card%d=%s %s\n", i, sNote[i][0], sNote[i][1]);
        }
    }
    cardNotePath(path, sizeof(path), PORT_GAME_ID);
    portBgReplace(path, text, (size_t)n);
}

static int cardKnown(char was[2][PORT_SAVE_STAMP_MAX], const char* stamp) {
    return was[0][0] != '\0' && (strcmp(stamp, was[0]) == 0 || strcmp(stamp, was[1]) == 0);
}

int portSnapshotCardChanged(const char* gameId, const char* gci, int* slot) {
    char path[1024], now[PORT_SAVE_STAMP_MAX], own[4][2][PORT_SAVE_STAMP_MAX];
    Side snap, latest;
    const size_t n = strlen(gci);
    sCardUnread = 0;
    if (n < 4 || n >= sizeof(path)) {
        return 0;
    }
    snprintf(path, sizeof(path), "%.*s.txt", (int)(n - 4), gci);
    if (!sideRead(path, &snap) || snap.copy) {
        return 0;
    }
    /* (quick resume's knows this device's last saves of the file, made after the snapshot too: slotSaved) */
    resumeWait();
    portResumePath(path, sizeof(path), gameId, 1);
    if (!sideRead(path, &latest) || latest.of != snap.of || latest.copy) {
        latest.was[0][0] = '\0';
    }
    cardNoteRead(gameId, own); /* (another file played since, or quick resume off) */
    if (snap.was[0][0] == '\0' && latest.was[0][0] == '\0' && own[snap.of][0][0] == '\0') {
        return 0; /* (none can tell) */
    }
    portSaveCardStamp(gameId, snap.of, now);
    sCardUnread = now[0] == '\0';
    if (sCardUnread || cardKnown(snap.was, now) || cardKnown(latest.was, now) || cardKnown(own[snap.of], now) ||
        !portSaveCardSameFile(gameId, snap.of, gci)) {
        return 0;
    }
    *slot = snap.of;
    printf("[resume] %s's file %d on the card is a save (%s) this device didn't make: asked before the snapshot\n", gameId,
           snap.of + 1, now);
    fflush(stdout);
    return 1;
}

int portResumeHave(void) {
    return on() && sHave && !portReplayApart();
}

/* replays (replay.cpp): the last clean save written out now,
 * with the setting off too (a recording starts from it); 0 when none */
int portResumeWriteNow(void) {
    int ok;
    if (!sHave) {
        return 0;
    }
    SDL_LockSpinlock(&sSnapLock);
    sDirty = 1;
    resumeWrite(0);
    ok = !sDirty; /* (a full disk: said there, and nothing to load was left) */
    SDL_UnlockSpinlock(&sSnapLock);
    return ok;
}

/* tests (input_pc.c's resume_continue): the last snapshot written out and loaded as the launcher's Continue
 * loads it (its own file slot, the sidecar's lines read: warp_pc.c) */
void portResumeContinueTest(void) {
    char path[1024];
    if (!portResumeWriteNow()) {
        printf("[resume] continue: no snapshot yet\n");
        fflush(stdout);
        return;
    }
    portResumePath(path, sizeof(path), PORT_GAME_ID, 0);
    printf("[resume] continue: file %d\n", sSlot + 1);
    fflush(stdout);
    portWarpRequestResume(path, sSlot);
}

/* replays (replay.cpp): the last clean save in memory, its
 * card slot, or NULL */
const void* portResumeImage(int* slot, size_t* size) {
    if (!sHave) {
        return NULL;
    }
    *slot = sSlot;
    *size = sizeof(sImage);
    return sImage;
}

int portResumeWritten(void) {
    return sHave && !sDirty;
}

/* --- Crash-safe snapshots (port/include/port/soft_crash.h) ---
 * The clean save above, also written every few minutes of play and at room changes to two files in turn, on a
 * thread of their own (a phone's flash can take tens of ms for a synced write: never on the game's frame). */

#define CS_EVERY (3 * 60 * 60)  /* frames: 3 minutes */
#define CS_ROOM_GAP (60 * 60)   /* frames: a room change's at most once a minute */
#define CS_FILE_SIZE (GCI_HEADER + PORT_CARD_META_SIZE + PORT_CARD_SLOT_SIZE)

static int* sCsOn;
static unsigned sCsLastFrame;       /* the frame of the last one asked for */
static long long sCsLastTime;       /* its snapshot's time (only a newer one is written) */
static char sCsRoom[16];            /* its map */
static int sCsNext = -1;            /* which file the next one replaces (-1: not looked at yet) */
static const char* sCsPaused;       /* why none are written now (NULL: they are) */
static SDL_AtomicInt sCsBusy;       /* a write in flight: the next waits for its turn */
static SDL_AtomicInt sCsForgotten;  /* bumped by portResumeForget: a write begun before it is dropped */

static int crashSafeOn(void) {
    if (sCsOn == NULL) {
        sCsOn = portSettingsDeclare("crash_safe_resume", 1, 0, 1);
    }
    return *sCsOn != 0;
}

void portCrashSafePath(char* out, size_t size, const char* gameId, int which, int sidecar) {
    snprintf(out, size, "%s/crashsafe_%s_%d.%s", portSettingsUserPath(), gameId, which + 1, sidecar ? "txt" : "gci");
}

void portCrashSafeStatusPath(char* out, size_t size, const char* gameId) {
    snprintf(out, size, "%s/crashsafe_%s.txt", portSettingsUserPath(), gameId);
}

/* why no snapshot may be written now, in a word the recovery screen explains (soft_crash.cpp); NULL: one may.
 * Online: the world is the host's (or shared), never this player's to come back to alone. The rest would
 * break a run's rules: a replay or ghost race plays from its own start, a leaderboard run is checked by its
 * replay, a daily seed and a bingo lockout room are races against others' clocks, a hardcore file has one
 * life (no save state loads either: savestate_aurora.c). */
static const char* crashSafeWhy(void) {
    if (portStateSyncOn() || portStateSyncHostWorld() || portStateSyncCopyHeld()) {
        return "online";
    }
    if (portReplayActive() || portReplayApart()) {
        return "replay";
    }
    if (portBoardRunState() != PORT_BOARD_RUN_NONE) {
        return "leaderboard";
    }
    if (portDailyFileDate() != 0) {
        return "daily";
    }
    if (portBingoLockout()) {
        return "bingo";
    }
    if (portHardcoreActive()) {
        return "hardcore";
    }
    return NULL;
}

typedef struct CsJob {
    char gci[1024], txt[1024], status[1024];
    char side[448];   /* the .txt's text ("" none: a status write only) */
    char note[160];   /* the status file's text ("" none) */
    uint8_t* data;    /* CS_FILE_SIZE bytes, or NULL */
    int forgotten;    /* sCsForgotten when it was asked for */
    char map[16];
    int slot;
} CsJob;

static int csWrite(void* arg) {
    CsJob* job = (CsJob*)arg;
    const Uint64 t0 = SDL_GetTicksNS();
    int ok = 1;
    if (job->note[0] != '\0') {
        portFileWriteAllSdl(job->status, job->note, strlen(job->note));
    }
    if (job->data != NULL && SDL_GetAtomicInt(&sCsForgotten) == job->forgotten) {
        /* the .txt out first, back last: a crash between leaves a .gci with no .txt, never offered */
        SDL_RemovePath(job->txt);
        ok = portFileWriteAllSdl(job->gci, job->data, CS_FILE_SIZE) &&
             SDL_GetAtomicInt(&sCsForgotten) == job->forgotten &&
             portFileWriteAllSdl(job->txt, job->side, strlen(job->side));
        {
            const char* name = strrchr(job->gci, '/');
            printf("[crashsafe] %s %s: %s, file %d, %u KB in %.1f ms (synced, off the game's thread)\n",
                   ok ? "written" : "not written", name != NULL ? name + 1 : job->gci, job->map, job->slot + 1,
                   (unsigned)(CS_FILE_SIZE >> 10), (double)(SDL_GetTicksNS() - t0) / 1e6);
            fflush(stdout);
        }
    }
    free(job->data);
    free(job);
    SDL_SetAtomicInt(&sCsBusy, 0);
    return ok;
}

/* the job on its own thread (inline where there are no threads: the browser) */
static void csStart(CsJob* job) {
    SDL_Thread* t;
    SDL_SetAtomicInt(&sCsBusy, 1);
    t = SDL_CreateThread(csWrite, "crash-safe snapshot", job);
    if (t != NULL) {
        SDL_DetachThread(t);
    } else {
        csWrite(job);
    }
}

/* which file is the older (or missing), from the .txt's time= line */
static int csOlder(void) {
    long long when[PORT_CRASH_SAFE_KEPT] = {0, 0};
    int i;
    for (i = 0; i < PORT_CRASH_SAFE_KEPT; i++) {
        char path[1024];
        char* text;
        portCrashSafePath(path, sizeof(path), PORT_GAME_ID, i, 1);
        if ((text = (char*)SDL_LoadFile(path, NULL)) != NULL) {
            const char* t = strstr(text, "time=");
            when[i] = t != NULL ? atoll(t + 5) : 0;
            SDL_free(text);
        }
    }
    return when[1] < when[0] ? 1 : 0;
}

static unsigned csEnv(const char* name, unsigned def) {
    const char* v = getenv(name);
    return v != NULL && v[0] != '\0' ? (unsigned)strtoul(v, NULL, 10) : def;
}

/* each retrace, after the snapshot (portResumeFrame) */
static void crashSafeFrame(void) {
    static unsigned sEvery, sGap;
    const char* why;
    int room, due;
    if (sEvery == 0) {
        sEvery = csEnv("TTYD_CRASH_SAFE_EVERY", CS_EVERY);
        sGap = csEnv("TTYD_CRASH_SAFE_ROOM_GAP", CS_ROOM_GAP);
        sEvery = sEvery > 0 ? sEvery : CS_EVERY;
    }
    if (!crashSafeOn() || gp == NULL || SDL_GetAtomicInt(&sCsBusy)) {
        return;
    }
    why = crashSafeWhy();
    if (why != sCsPaused) {
        /* the reason's start and end, for the recovery screen ("none while playing online") */
        CsJob* job = (CsJob*)calloc(1, sizeof(CsJob));
        const long long now = (long long)time(NULL);
        static long long sSince;
        if (job != NULL) {
            portCrashSafeStatusPath(job->status, sizeof(job->status), PORT_GAME_ID);
            if (why != NULL) {
                sSince = now;
                snprintf(job->note, sizeof(job->note), "paused=%s\nsince=%lld\nuntil=0\n", why, now);
            } else {
                snprintf(job->note, sizeof(job->note), "paused=%s\nsince=%lld\nuntil=%lld\n", sCsPaused, sSince, now);
            }
            printf("[crashsafe] %s%s\n", why != NULL ? "none while: " : "again after: ", why != NULL ? why : sCsPaused);
            fflush(stdout);
            sCsPaused = why;
            csStart(job);
        }
        return;
    }
    if (why != NULL || !sHave || sSnapTime <= sCsLastTime || sSlot < 0 || sSlot > 3) {
        return;
    }
    /* every few minutes of play, and when the room changes (not more than once a gap; nor in a run's first gap,
       so a run continued from one that crashes again soon leaves both in place) */
    room = strncmp(sSnapMap, sCsRoom, sizeof(sCsRoom)) != 0 && sFrame - sCsLastFrame >= sGap && sFrame >= sGap;
    due = sFrame - sCsLastFrame >= sEvery && sFrame >= sGap;
    if (!room && !due) {
        return;
    }
    {
        CsJob* job = (CsJob*)calloc(1, sizeof(CsJob));
        uint8_t* data = (uint8_t*)calloc(1, CS_FILE_SIZE);
        const char* area = portAreaName(sSnapMap);
        int n;
        if (job == NULL || data == NULL) {
            free(job);
            free(data);
            return;
        }
        if (sCsNext < 0) {
            sCsNext = csOlder();
        }
        /* a GCI as quick resume's (resumeWrite): the game ID, the card's file header (unused), the slot */
        memcpy(data, PORT_GAME_ID, 6);
        memcpy(data + GCI_HEADER + PORT_CARD_META_SIZE, sImage, sizeof(sImage));
        job->data = data;
        job->forgotten = SDL_GetAtomicInt(&sCsForgotten);
        job->slot = sSlot;
        snprintf(job->map, sizeof(job->map), "%s", sSnapMap);
        portCrashSafePath(job->gci, sizeof(job->gci), PORT_GAME_ID, sCsNext, 0);
        portCrashSafePath(job->txt, sizeof(job->txt), PORT_GAME_ID, sCsNext, 1);
        /* (copy=0 too: made by 0.7.1 or later. card=: as quick resume's, for portSnapshotCardChanged) */
        cardLook(sSlot);
        n = snprintf(job->side, sizeof(job->side), "%d\nv2\n", sSlot);
        if (sCard[sSlot][0][0] != '\0') {
            n += snprintf(job->side + n, sizeof(job->side) - (size_t)n, "card=%s %s\n", sCard[sSlot][0], sCard[sSlot][1]);
        }
        snprintf(job->side + n, sizeof(job->side) - (size_t)n, "file=%s\ntime=%lld\nmap=%s\narea=%.80s\ncopy=%d\n", sSnapFile,
                 sSnapTime, sSnapMap, area != NULL ? area : "", sSnapCopy);
        printf("[crashsafe] snapshot %d asked for (%s): %s\n", sCsNext + 1, room ? "room change" : "minutes of play",
               sSnapMap);
        fflush(stdout);
        sCsNext = (sCsNext + 1) % PORT_CRASH_SAFE_KEPT;
        sCsLastFrame = sFrame;
        sCsLastTime = sSnapTime;
        memcpy(sCsRoom, sSnapMap, sizeof(sCsRoom));
        csStart(job);
    }
}

/* the save file slot replaced from outside (portResumeForget): its snapshots go too */
static void crashSafeForget(const char* gameId, int slot) {
    int i;
    SDL_AddAtomicInt(&sCsForgotten, 1);
    for (i = 0; i < PORT_CRASH_SAFE_KEPT; i++) {
        char path[1024];
        char* text;
        int of = -1;
        portCrashSafePath(path, sizeof(path), gameId, i, 1);
        if ((text = (char*)SDL_LoadFile(path, NULL)) != NULL) {
            of = text[0] >= '0' && text[0] <= '3' ? text[0] - '0' : -1;
            SDL_free(text);
        }
        if (slot < 0 || of == slot || of < 0) {
            SDL_RemovePath(path);
            portCrashSafePath(path, sizeof(path), gameId, i, 0);
            if (SDL_RemovePath(path)) {
                printf("[crashsafe] %s's snapshot %d dropped: the file was replaced\n", gameId, i + 1);
                fflush(stdout);
            }
        }
    }
}

/* gPortCardSlotSaved (cardsave_pc.c): a real save (a Save Block's, autosave's) of the file being played is
 * Continue's newest point until a snapshot comes after it. Before, Continue loaded the last snapshot whatever
 * was saved since: a save where none is made (Practice's changes, inside a house, Mario held: safe(),
 * portCardSnapshotHeld) left Continue on the place before it, and with quick resume off, a resume save from
 * when it was on stayed Continue's for good, older than every save since (dropped here). Not a copy or a file
 * put in place (only the played file's slot, in the field), nor a mode's lent or online game (as safe()). A
 * slot written from the file select is another file from then on: its Continue goes (below). */
static void slotSaved(int slot, const uint8_t* image) {
    PortSaveInfo info;
    if (slot >= 0 && slot <= 3 && !portReplayApart()) {
        char stamp[PORT_SAVE_STAMP_MAX];
        cardLook(slot); /* (the one before this: the card isn't written yet) */
        portSaveStamp(image, stamp);
        if (cardHolds(slot, stamp)) {
            if (sHave && sSlot == slot && on()) {
                sDirty = sWriteSoon = 1; /* (a mode's own save, say: the snapshot stays Continue's, and says so) */
            }
            if (crashSafeOn()) {
                cardNote(slot);
            }
        }
    }
    if (gp != NULL && seqGetSeq() == SEQ_LOAD && slot >= 0 && slot <= 3 && !portReplayApart()) {
        /* written from the file select: an erase, a copy over it, a new game's first save, a backup put back. What
           Continue had of the file there before would come back over the one there now */
        portResumeForget(PORT_GAME_ID, slot);
        return;
    }
    if (gp == NULL || seqGetSeq() != SEQ_GAME || slot != gp->saveSlot || slot < 0 || slot > 3 ||
        portReplayActive() || portReplayApart() || portStateSyncCopyHeld() || portModeLending() ||
        portTitleTempFile() || !portSaveImageInfo(image, &info)) {
        return;
    }
    if (!on()) {
        char path[1024];
        resumeWait();
        portResumePath(path, sizeof(path), PORT_GAME_ID, 0);
        if (portRemove(path) == 0) {
            portResumePath(path, sizeof(path), PORT_GAME_ID, 1);
            portRemove(path);
            printf("[resume] quick resume is off: its old save dropped, file %d saved since\n", slot + 1);
            fflush(stdout);
        }
        if (!sHave) {
            return;
        }
        /* (the snapshot in memory, there for the crash-safe ones too, is this save from now on: where none is made
           after it, one from before it was written as the graphics were lost, and loaded over the newer save) */
    }
    SDL_LockSpinlock(&sSnapLock);
    memcpy(sImage, image, sizeof(sImage));
    sHave = 1;
    sDirty = on();
    sSlot = slot;
    sSnapCopy = portFileCopy() != 0;
    sSnapTime = (long long)time(NULL);
    snprintf(sSnapMap, sizeof(sSnapMap), "%.15s", gp->currentMapName);
    snprintf(sSnapFile, sizeof(sSnapFile), "%s", portFilePlayName());
    sSnapLuigiHp = sSnapLuigiFp = -1;
    if (portBrothersOn()) {
        portBrothersGetStats(&sSnapLuigiHp, &sSnapLuigiFp);
    }
    if (sDirty) {
        printf("[resume] file %d saved in %s: Continue's from here until a snapshot after it\n", slot + 1, sSnapMap);
        fflush(stdout);
        resumeWrite(1); /* (now: a crash right after the save still continues from it) */
    }
    SDL_UnlockSpinlock(&sSnapLock);
}

/* once a retrace (vi_aurora.c); in memory whatever the settings say: a restart, a replay watched and a recording from
 * where the player is come back to it (portResumeWriteNow) */
void portResumeFrame(void) {
    sFrame++;
    gPortCardSlotSaved = slotSaved;
    if (sFrame % SNAP_EVERY == 0) {
        crashSafeFrame(); /* (the last snapshot's: this frame's comes next time) */
    }
    if (!sSnapNow && sFrame % SNAP_EVERY != 0) {
        return; /* (with both settings off too: Restart now and Watch lost all since the last save) */
    }
    {
        static int sLentSaid;
        const int lent = gp != NULL ? portModeLending() : 0;
        if (lent != 0 && !sLentSaid) {
            printf("[resume] a mode lends (%d): no snapshot until it's over; the last one stays\n", lent);
            fflush(stdout);
        }
        sLentSaid = lent != 0;
    }
    {
        /* Practice's changes (a Jump to chapter, a warp, stats, flags: port/include/port/practice.h) are no
         * part of the player's file: no snapshot of them until a file is loaded, as autosave skips them; the
         * last clean one stays, so Continue comes back to the player's own game, never a jumped one */
        static int sPracticeSaid;
        const int practice = portPracticeTainted();
        if (practice && !sPracticeSaid) {
            printf("[resume] practice changes: no snapshot until a file is loaded; the last one stays\n");
            fflush(stdout);
        }
        sPracticeSaid = practice;
        if (practice) {
            goto write;
        }
    }
    {
        static int sGlitzSaid; /* (a Glitz Pit match booked, its guard on his way: port/resume.h) */
        const int glitz = portGlitzMatchPending();
        if (glitz && !sGlitzSaid) {
            printf("[resume] a Glitz Pit match booked: no snapshot until its guard comes; the last one stays\n");
            fflush(stdout);
        }
        sGlitzSaid = glitz;
    }
    SDL_LockSpinlock(&sSnapLock);
    if (safe() && portCardSnapshot(sImage)) {
        /* (its own name: once this was a second sSnapMap, which hid the file's, so every sidecar said "map="
           and the log "written: , file N") */
        static char sSaidMap[sizeof(gp->currentMapName)];
        if (strncmp(sSaidMap, gp->currentMapName, sizeof(sSaidMap)) != 0) {
            memcpy(sSaidMap, gp->currentMapName, sizeof(sSaidMap));
            sSaidMap[sizeof(sSaidMap) - 1] = '\0';
            printf("[resume] snapshot in %s (level %d)\n", sSaidMap, pouchGetPtr() != NULL ? pouchGetPtr()->level : 0);
            fflush(stdout);
        }
        sHave = 1;
        sDirty = on() && !portReplayApart();
        sSlot = gp->saveSlot;
        sSnapCopy = portFileCopy() != 0;
        sSnapTime = (long long)time(NULL);
        snprintf(sSnapMap, sizeof(sSnapMap), "%.15s", gp->currentMapName);
        snprintf(sSnapFile, sizeof(sSnapFile), "%s", portFilePlayName());
        sSnapLuigiHp = sSnapLuigiFp = -1;
        if (portBrothersOn()) {
            portBrothersGetStats(&sSnapLuigiHp, &sSnapLuigiFp);
        }
    }
    SDL_UnlockSpinlock(&sSnapLock);
write:
    /* (a handheld: every 10 seconds, as its firmware may end the game without a word) */
    if (sDirty && (sWriteSoon || sFrame - sLastWrite >= (portHandheld() ? WRITE_EVERY / 6 : WRITE_EVERY))) {
        SDL_LockSpinlock(&sSnapLock);
        resumeWrite(1);
        SDL_UnlockSpinlock(&sSnapLock);
    }
}
