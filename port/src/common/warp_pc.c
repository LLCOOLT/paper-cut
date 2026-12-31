/* Save warps (the settings page, port/settings/settings_ui.cpp): continue the
 * game from a .gci save file, as the file select does, without going back to
 * the title. The file's first valid save is loaded into the card's file 4
 * (cardmgr's slot 3): a save made after the warp is written there, never to
 * files 1-3. Runs between frames (VIWaitForRetrace) on a field map or the
 * title, not in a battle or a map change.
 *
 * Whose save it is decides what goes with it, never the slot (the player's
 * own file 4 is slot 3 too): the player's own file (portWarpRequestResume:
 * Continue, a snapshot, a start made for it) or a copy (portWarpRequestSave:
 * a save warp, a practice state). Whether the card has a real file 4 is asked
 * once, as a copy loads: then it only borrows the slot (port/file_in_play.h),
 * and autosave leaves it alone until the player saves it there at a Save
 * Block. Continue of a copy's play is that again (its sidecar's line). */
#include "manager/cardmgr.h"
#include "port/file_in_play.h"
#include "port/file_pc.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "driver/seqdrv.h"
#include "mario/mariost.h"
#include "port/cardsave_pc.h"
#include "port/area_maps.h"
#include "port/brothers.h"
#include "port/online_end.h"
#include "port/play_mark.h"
#include "port/replay.h"
#include "port/resume.h"
#include "port/statesync.h"
#include "port/platform.h"
#include "port/practice.h"
#include "port/tr.h"
#include "port/save_files.h"
#include "port/title_menu.h"

BOOL portCardLoadSlotImage(s32 slot, const void* image); /* cardmgr.c */
void portContinueGame(s32 slot);                         /* seq_load.c */
void portCardSlotPlace(s32 slot, char* map, char* bero, int size); /* cardmgr.c */
extern char gPortLoadAtEntrance[16];                     /* seq_mapchange.c */
extern int gPortLoadLatest;                              /* seq_mapchange.c: Continue's own snapshot comes */
void portSaveStateNotice(const char* text);              /* a notice over the picture (savestate_aurora.c) */

#define GCI_HEADER 0x40
#define WARP_SLOT 3

/* the request: written by the settings page's or launcher's thread, taken by the game's, under sPendingLock
   (a path copied while it was being written was a torn one: "Cannot open") */
static char sPending[1024];
static s32 sPendingSlot = WARP_SLOT;
static int sPendingOwn;
static int sPendingLock; /* __atomic */
static char sStatus[160];
static s32 sSlot = WARP_SLOT; /* the card slot it loads as */
static int sOwn;              /* it is the player's own file in that slot, not a copy */
static const char* sLoading;  /* its path, while it is loaded */
static int sCopy;             /* PORT_FILE_COPY, PORT_FILE_BORROWS (port/file_in_play.h): of the copy loaded last */
static u32 sCopySum;          /* and that copy as it was put into the slot in memory (its checksum; 0 none) */
static char sFrom[1024];      /* portWarpFrom: the save the game played now was loaded from, "" none */
static int sFromSlot;         /* as which card file (0-3; -1 a copy) */
static int sFromLoads;        /* and which load it was (portPracticeFileLoads) */
static int sEnvRead;          /* $TTYD_LOAD_SAVE looked at */

static void pendingLock(void) {
    while (__atomic_test_and_set(&sPendingLock, __ATOMIC_ACQUIRE)) {
    }
}

static void pendingUnlock(void) {
    __atomic_clear(&sPendingLock, __ATOMIC_RELEASE);
}

/* sStatus (already in the menu language) said over the picture too: the settings page closes on a pick,
   so a warp that can't happen would otherwise say why only on its tab */
static void failed(void) {
    printf("[warp] %s\n", sStatus);
    fflush(stdout);
    portSaveStateNotice(sStatus);
}

static void request(const char* path, s32 slot, int own) {
    pendingLock();
    snprintf(sPending, sizeof(sPending), "%s", path);
    sPendingSlot = slot;
    sPendingOwn = own;
    pendingUnlock();
    snprintf(sStatus, sizeof(sStatus), "%s", portTr("Loading..."));
}

static int requestSave(const char* path, s32 slot, int own) {
    if (portReplayActive()) {
        /* a replay's start save is asked for before it begins (replay.cpp) */
        snprintf(sStatus, sizeof(sStatus), "%s", portTr("Not during a replay."));
        failed();
        return 0;
    }
    request(path, slot, own);
    return 1;
}

void portWarpRequestSave(const char* path) {
    requestSave(path, WARP_SLOT, 0);
}

/* A save loaded as card slot (0-3) at the next chance: the launcher's
 * Continue (quick resume's save, as the player's own file). */
void portWarpRequestResume(const char* path, int slot) {
    const int known = slot >= 0 && slot <= 3;
    requestSave(path, known ? slot : WARP_SLOT, known);
}

static char sAskPath[1024]; /* quick resume's save, asked about first (portWarpAsking); "" nothing */
static int sAskSlot;

/* path is this build's quick resume save, and the card's file it would go over is another save than it was made after; or
 * a crash-safe snapshot, and another device saved that file since */
static int cardChanged(const char* path) {
#ifdef TTYD_BACKEND_AURORA
    char mine[1024];
    const char *name = strrchr(path, '/'), *own;
    int of;
    portResumePath(mine, sizeof(mine), PORT_GAME_ID, 0);
    own = strrchr(mine, '/');
    if (name != NULL && strncmp(name, "/crashsafe_", 11) == 0) {
        return !portReplayActive() && portSnapshotCardChanged(PORT_GAME_ID, path, &of);
    }
    return name != NULL && own != NULL && strcmp(name, own) == 0 && !portReplayActive() &&
           portResumeCardChanged(PORT_GAME_ID, &of);
#else
    (void)path; /* (headless: no quick resume, and nobody to ask) */
    return 0;
#endif
}

static int askFirst(const char* path, int slot) {
    if (!cardChanged(path)) {
        return 0;
    }
    snprintf(sAskPath, sizeof(sAskPath), "%s", path);
    sAskSlot = slot;
    printf("[warp] quick resume's save (or a snapshot) not loaded by itself: file %d on the card is another save now, "
           "asked first\n",
           slot + 1);
    fflush(stdout);
    return 1;
}

void portWarpRequestContinue(const char* path, int slot) {
    if (!askFirst(path, slot)) {
        portWarpRequestResume(path, slot);
    }
}

int portWarpAsking(int* slot) {
    *slot = sAskSlot;
    return sAskPath[0] != '\0';
}

void portWarpAnswer(int go) {
    if (sAskPath[0] != '\0' && go) {
        portWarpRequestResume(sAskPath, sAskSlot);
    }
    sAskPath[0] = '\0';
}

static s32 sOwnSlot = -1; /* a card file to continue from as it is (port/online_end.h) */

void portWarpRequestSlot(int slot) {
    if (slot >= 0 && slot <= 3) {
        sOwnSlot = slot;
    }
}

const char* portWarpLoading(int* own) {
    *own = sOwn;
    return sLoading;
}

int portWarpPending(char* path, size_t size) {
    pendingLock();
    snprintf(path, size, "%s", sPending);
    pendingUnlock();
    return path[0] != '\0';
}

int portWarpFrom(char* path, size_t size, int* slot) {
    pendingLock();
    snprintf(path, size, "%s", sPending);
    *slot = sPendingOwn ? (int)sPendingSlot : -1;
    pendingUnlock();
    if (path[0] != '\0') {
        return 1; /* (asked for, not loaded yet) */
    }
    if (sAskPath[0] != '\0') { /* (the question about it still waits: asked again) */
        snprintf(path, size, "%s", sAskPath);
        *slot = sAskSlot;
        return 1;
    }
    if (!sEnvRead) { /* (this program was started for it: the game hasn't come to it) */
        const char* v = getenv("TTYD_LOAD_SAVE");
        const char* s = getenv("TTYD_LOAD_SAVE_SLOT");
        snprintf(path, size, "%s", v != NULL ? v : "");
        *slot = s != NULL && s[0] >= '0' && s[0] <= '3' ? s[0] - '0' : -1;
        return path[0] != '\0';
    }
    if (sFrom[0] == '\0' || portPracticeFileLoads() != sFromLoads || portFilePlayNumber() == PORT_PLAY_FILE_NONE) {
        return 0; /* (another file loaded since, or the title came up) */
    }
    snprintf(path, size, "%s", sFrom);
    *slot = sFromSlot;
    return 1;
}

void portWarpFromSaved(void) {
    sFrom[0] = '\0';
}

const char* portWarpStatus(void) {
    return sStatus;
}

/* path's sidecar (its .txt) read into sSide; 0: none there */
static char sSide[512];
static int sidecarRead(const char* path) {
    char sidecar[1024];
    size_t n = strlen(path);
    FILE* f;
    sSide[0] = '\0';
    if (n < 4 || n >= sizeof(sidecar) || strcmp(path + n - 4, ".gci") != 0) {
        return 0;
    }
    memcpy(sidecar, path, n - 4);
    memcpy(sidecar + n - 4, ".txt", 5);
    if ((f = portFopenSoon(sidecar, "r")) == NULL) {
        return 0;
    }
    n = fread(sSide, 1, sizeof(sSide) - 1, f);
    fclose(f);
    sSide[n] = '\0';
    return 1;
}

/* Quick resume saves from before 0.4.1 could be made inside a house or shop
 * (resume_aurora.c's safe() lets none be made there since): loaded there, the
 * inside starts hidden with its floor off and Mario falls for ever. Their
 * sidecar (resume_<id>.txt) has no "v2" line. */
static int oldResume(void) {
    return strstr(sSide, "v2") == NULL;
}

/* Brothers mode: Luigi's HP and FP as the quick resume's snapshot had them (its sidecar's "luigi=HP FP"
 * line, resume_aurora.c), kept on Continue instead of full */
static void resumeLuigi(void) {
    const char* l;
    int hp, fp;
    if ((l = strstr(sSide, "\nluigi=")) != NULL && sscanf(l + 7, "%d %d", &hp, &fp) == 2 && hp > 0 && fp >= 0) {
        portBrothersResumeStats(sSlot, hp, fp);
    }
}

/* the field maps with a house or shop the game shows on walking in (evt_door.c's
 * door and house setups, snd_door_in) */
static const char* const kHouseMaps[] = {"aaa_00", "bom_01", "bom_02", "gor_01", "gor_02",
                                         "gor_03", "muj_01", "nok_00", "nok_01", "pik_00",
                                         "pik_04", "tik_00", "tou_01", "usu_00", "usu_01"};

/* On such a map, an old quick resume save puts Mario at the entrance he last
 * came in by (outside every house) instead of where it was made: the map's
 * progress is the same, only his place (seq_mapchange.c's _load). */
static void atEntranceIfHouseMap(void) {
    char map[32], bero[32];
    size_t i;
    portCardSlotPlace(sSlot, map, bero, (int)sizeof(map));
    for (i = 0; i < sizeof(kHouseMaps) / sizeof(kHouseMaps[0]); i++) {
        if (strcmp(map, kHouseMaps[i]) == 0) {
            /* "*": none named (a save loaded since clears it): the map's nearest entrance */
            snprintf(gPortLoadAtEntrance, sizeof(gPortLoadAtEntrance), "%s", bero[0] != '\0' ? bero : "*");
            printf("[warp] quick resume save from before 0.4.1 on %s: Mario at the entrance '%s'\n", map, bero);
            fflush(stdout);
            return;
        }
    }
}

/* the card's file in slot, as the card file itself has it, into image: 1 a save, 0 none, -1 one that can't be read. Never
   the slot in memory: empty until the file select has read the card (Continue, a warp from the title: a real file 4 was
   taken for none, and autosave put the warp's save over it at the next door), and the last copy's after one. */
static int cardSave(s32 slot, u8* image) {
#ifdef TTYD_BACKEND_AURORA
    return portSaveCardImage(slot, image);
#else
    /* (headless, the tests' build: no save files page to ask) */
    char path[1024];
    const char* region = PORT_GAME_ID[3] == 'E' ? "USA" : PORT_GAME_ID[3] == 'J' ? "JAP" : "EUR";
    PortSaveInfo info;
    FILE* f;
    size_t n;
    snprintf(path, sizeof(path), "%s/%s/Card A/01-%.4s-mariost_save_file.gci", portPracticeUserDir(), region, PORT_GAME_ID);
    if ((f = portFopen(path, "rb")) == NULL) {
        return 0;
    }
    n = fseek(f, GCI_HEADER + PORT_CARD_META_SIZE + slot * (long)PORT_CARD_SLOT_SIZE, SEEK_SET) == 0
            ? fread(image, 1, PORT_CARD_SLOT_SIZE, f) : 0;
    fclose(f);
    return n != PORT_CARD_SLOT_SIZE ? -1 : portSaveImageInfo(image, &info);
#endif
}

static u8 sCard[PORT_CARD_SLOT_SIZE]; /* cardSave's */

/* the card's file in slot has an id, and image another (none: or only one of the two has any) */
static int otherId(s32 slot, const u8* image, int none) {
    char id[32], has[32];
    portCardBlockId(portCardImageExtra(image), id, sizeof(id));
    if ((id[0] == '\0' && !none) || cardSave(slot, sCard) != 1) {
        return 0;
    }
    portCardBlockId(portCardImageExtra(sCard), has, sizeof(has));
    return (has[0] != '\0' || none) && strcmp(id, has) != 0;
}

/* is the card's save (sCard, its id not image's) of the crash-safe snapshot image's file all the same? An older release's
   autosaves gave a file another id each time (0.7.0), so for its snapshots (no "copy=" line) the id alone says
   nothing: the same player's file, played on since, is this one. Never for file 4: there it may as well be a save
   warp's play, of any save with that name, and the file's own autosave would go over the real one. */
static int samePlayerSince(const u8* image) {
    PortSaveInfo then, now;
    return portSaveImageInfo(image, &then) && portSaveImageInfo(sCard, &now) && strcmp(then.name, now.name) == 0 &&
           now.seconds >= then.seconds && now.saveCount >= then.saveCount;
}

static int playedOn(const u8* image) {
    return sSlot != WARP_SLOT && strstr(sSide, "\ncopy=") == NULL && samePlayerSince(image);
}

/* key's line of text (its name of a file: port/play_mark.h) */
static void nameLine(const char* text, const char* key, char out[PORT_PLAY_FILE_NAME]) {
    const char* at = strstr(text, key);
    out[0] = '\0';
    if (at != NULL) {
        at += strlen(key);
        snprintf(out, PORT_PLAY_FILE_NAME, "%.*s", (int)strcspn(at, "\r\n"), at);
    }
}

/* image is a snapshot of today's from before its file had an id, and the card's file there (in sCard) has one: 1 it is that
 * file, 0 another. A file's first save here keeps the name the snapshot has beside it ("was=", save_files.cpp). Known by the
 * player's name alone, it went over the file another device had put there, with nothing asked. -1: no such snapshot */
static int sameNamed(const u8* image) {
    char id[32], name[PORT_PLAY_FILE_NAME], was[PORT_PLAY_FILE_NAME];
    if (strstr(sSide, "\ncopy=") == NULL || portCardBlockId(portCardImageExtra(image), id, sizeof(id)) != 0 ||
        cardSave(sSlot, sCard) != 1 || portCardBlockId(portCardImageExtra(sCard), id, sizeof(id)) == 0) {
        return -1;
    }
    nameLine(sSide, "\nfile=", name);
    nameLine(portCardImageExtra(sCard), "\nwas=", was);
    return name[0] == '\0' ? -1 : strcmp(name, was) == 0;
}

/* is image (of quick resume's save or a snapshot, at path) the card's file with its Paper Cut block left out, as releases
   before 0.7.0 wrote them? Its block is the card's then (in sCard): without it the file went on under a new id, and its
   own settings were gone. Not file 4's (playedOn) unless its name says so, nor a play that isn't that file's. A snapshot of
   today's has no id when it is from before the file's first save here, which gave it one: played under another it was
   another file from there on */
static int blockLeftOut(const u8* image, const char* path, int snapshot) {
    char id[32];
    if ((sSlot == WARP_SLOT && !(snapshot && sameNamed(image) == 1)) ||
        portCardBlockId(portCardImageExtra(image), id, sizeof(id)) != 0 ||
        cardSave(sSlot, sCard) != 1 || portCardBlockId(portCardImageExtra(sCard), id, sizeof(id)) == 0) {
        return 0;
    }
#ifdef TTYD_BACKEND_AURORA
    return snapshot ? samePlayerSince(image) : portSaveCardBefore(PORT_GAME_ID, (int)sSlot, path);
#else
    (void)path;
    return snapshot ? samePlayerSince(image) : 0;
#endif
}

/* The name of the file a save is of (port/play_mark.h), as what made it put it beside it: a practice state's lines, the
   text of quick resume's save and the crash-safe snapshots (sSide). One from before that has none: own (it is the
   player's own file in sSlot), it is of the file the card has there, or had when quick resume's was made ("card="). */
static void nameOf(const u8* data, long size, int own, char* out, int cap) {
    static const char kFile[] = "\nfile=", kCard[] = "\ncard=";
    const long lines = GCI_HEADER + (long)PORT_CARD_META_SIZE + (long)PORT_CARD_SLOT_SIZE;
    char text[1024] = "";
    const char* at;
    out[0] = '\0';
    if (memcmp(data + 0x30, "PCSTATE", 7) == 0 && size > lines) { /* (practice_states_aurora.c's writeFile) */
        const size_t n = (size_t)(size - lines) < sizeof(text) - 1 ? (size_t)(size - lines) : sizeof(text) - 1;
        memcpy(text, data + lines, n);
        text[n] = '\0';
    } else {
        snprintf(text, sizeof(text), "%s", sSide);
    }
    if ((at = strstr(text, kFile)) != NULL || (own && (at = strstr(text, kCard)) != NULL)) {
        at += sizeof(kFile) - 1; /* (as long as kCard) */
        snprintf(out, (size_t)cap, "%.*s", (int)strcspn(at, " \r\n"), at);
    }
#ifdef TTYD_BACKEND_AURORA
    if (out[0] == '\0' && own) {
        char stamp[PORT_SAVE_STAMP_MAX];
        portSaveCardStamp(PORT_GAME_ID, (int)sSlot, stamp);
        snprintf(out, (size_t)cap, "%s", stamp);
    }
#endif
    if (strcmp(out, "0:0") == 0 || strcmp(out, "-") == 0) {
        out[0] = '\0'; /* (no save there) */
    }
}

static void loadSave(const char* path) {
    const char* name = strrchr(path, '/');
    const char* bs = strrchr(path, '\\');
    FILE* f = portFopenSoon(path, "rb");
    u8* data;
    long size;
    int i, copy, latest, resume, snapshot, unknown, renamed = 0, turned = 0;
    const int asked = sOwn ? (int)sSlot : -1;
    char known[PORT_PLAY_FILE_NAME];
    name = bs != NULL && (name == NULL || bs > name) ? bs + 1 : name != NULL ? name + 1 : path;
    if (f == NULL) {
        snprintf(sStatus, sizeof(sStatus), portTr("Cannot open %s"), name);
        failed();
        return;
    }
    fseek(f, 0, SEEK_END);
    size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size <= 0 || size > (16L << 20)) {
        fclose(f);
        snprintf(sStatus, sizeof(sStatus), portTr("Cannot read %s"), name);
        failed();
        return;
    }
    data = malloc((size_t)size);
    if (data == NULL || fread(data, 1, (size_t)size, f) != (size_t)size) {
        fclose(f);
        free(data);
        snprintf(sStatus, sizeof(sStatus), portTr("Cannot read %s"), name);
        failed();
        return;
    }
    fclose(f);
    /* a GCI: the card directory entry (game code first), then the file */
    if (size < GCI_HEADER + (long)PORT_CARD_META_SIZE + (long)PORT_CARD_SLOT_SIZE ||
        memcmp(data, PORT_GAME_ID, 4) != 0) {
        snprintf(sStatus, sizeof(sStatus), portTr("%s: not a %.4s save file (.gci)"), name, PORT_GAME_ID);
        free(data);
        failed();
        return;
    }
    /* (Continue, of quick resume's own file or a crash-safe snapshot of it, only: never a replay's start, which must
       load exactly as the recording did) */
    resume = sOwn && strncmp(name, "resume_", 7) == 0 && !portReplayActive();
    snapshot = sOwn && strncmp(name, "crashsafe_", 10) == 0 && !portReplayActive();
    if (!sidecarRead(path) && resume && sSlot == WARP_SLOT) {
        /* (quick resume's save with its sidecar gone is asked for as file 4 without a word of whose it is) */
        sOwn = resume = 0;
    }
    if (resume) {
        int of;
        if (sscanf(sSide, "%d", &of) == 1 && of >= 0 && of <= 3 && of != sSlot) {
            /* (asked for as another file than it is of: a start that took over an older one's words. As that one, its
               next save went over it) */
            printf("[warp] %s is file %d's, not file %d's: played as file %d\n", name, of + 1, (int)sSlot + 1, of + 1);
            fflush(stdout);
            sSlot = of;
        }
    }
    /* (a save warp's play: resume_aurora.c. A recording's start too: once it is stopped, the play goes on as that) */
    copy = sOwn && (strncmp(name, "resume_", 7) == 0 || strncmp(name, "crashsafe_", 10) == 0) &&
           strstr(sSide, "\ncopy=1") != NULL;
    /* (file 4's play without a word on whose it is: an older release's or playtest's may be a save warp's. Quick resume's
       of the player's own file 4 has the id the card's has) */
    unknown = (resume || snapshot) && sSlot == WARP_SLOT && strstr(sSide, "\ncopy=") == NULL;
    if ((snapshot || unknown) && !copy &&
        (otherId(sSlot, data + GCI_HEADER + PORT_CARD_META_SIZE, unknown) ||
         (snapshot && sameNamed(data + GCI_HEADER + PORT_CARD_META_SIZE) == 0))) {
        renamed = playedOn(data + GCI_HEADER + PORT_CARD_META_SIZE);
        if (!renamed) {
            /* (nothing asked, where Continue asks (portResumeCardChanged): never over the save there now) */
            printf("[warp] %s: file %d is another save now, this one plays as a copy\n", name, (int)sSlot + 1);
            fflush(stdout);
            turned = 1;
            sOwn = snapshot = 0; /* (Continue's stays the newest there is: its rooms, Luigi's HP) */
            sSlot = WARP_SLOT;
        }
    }
    latest = resume || snapshot;
    if (latest && !copy && !renamed) {
        renamed = blockLeftOut(data + GCI_HEADER + PORT_CARD_META_SIZE, path, snapshot);
    }
    if (copy || !sOwn) {
        copy = cardSave(sSlot, sCard) != 0 ? PORT_FILE_BORROWS : PORT_FILE_COPY;
    } else if (portReplayActive() && otherId(sSlot, data + GCI_HEADER + PORT_CARD_META_SIZE, 0)) {
        copy = PORT_FILE_BORROWS; /* (a recording's start: played on after it, it isn't the file there) */
    }
    nameOf(data, size, !copy && latest, known, sizeof(known));
    for (i = 0; i < 4; i++) {
        long at = GCI_HEADER + (long)PORT_CARD_META_SIZE + (long)PORT_CARD_SLOT_SIZE * i;
        if (at + (long)PORT_CARD_SLOT_SIZE <= size && portCardLoadSlotImage(sSlot, data + at)) {
            break;
        }
    }
    free(data);
    if (i == 4) {
        snprintf(sStatus, sizeof(sStatus), portTr("%s: no valid save in it"), name);
        failed();
        return;
    }
    if (renamed) {
        /* (the file goes on under the id it has now; a snapshot of today's has the settings of its own) */
        char id[32], block[PORT_CARD_EXTRA_SIZE];
        const char* mine = portCardSlotExtra(sSlot);
        if (strstr(sSide, "\ncopy=") != NULL && strncmp(mine, "pcx1\n", 5) == 0 && portCardBlockId(mine, id, sizeof(id)) == 0 &&
            portCardBlockId(portCardImageExtra(sCard), id, sizeof(id)) != 0) {
            snprintf(block, sizeof(block), "pcx1\nid=%s\n%s", id, mine + 5);
            portCardSlotExtraSet(sSlot, block);
        } else {
            portCardSlotExtraSet(sSlot, portCardImageExtra(sCard));
        }
    }
    if (latest) {
        portCardExtraContinueNext(sSlot); /* (the settings may be another file's, played since) */
    }
    sCopy = copy;
    sCopySum = copy ? cardGetFilePtr()->saves[sSlot].checksum1 : 0;
    /* (file slot: the image's place inside the GCI; "as file": the card slot it plays and saves as) */
    printf("[warp] save %s (file slot %d), as file %d%s\n", name, i + 1, (int)sSlot + 1,
           copy == PORT_FILE_BORROWS ? " (a real one is there: nothing saves by itself)" : "");
    fflush(stdout);
    if (resume) {
        if (oldResume()) {
            atEntranceIfHouseMap();
        }
        resumeLuigi();
    }
    sLoading = path;
    portFileInPlayCopy(copy);
    portFileInPlayNamed(known);
    gPortLoadLatest = latest;
    portContinueGame(sSlot);
    if (latest) {
        portAreaMapsLatestNext(); /* (the snapshot is newer than the card's save: area_maps.h) */
    }
    portPracticeFileLoaded();
    snprintf(sFrom, sizeof(sFrom), "%s", path);
    sFromSlot = asked;
    sFromLoads = portPracticeFileLoads();
    sLoading = NULL;
    if (turned && copy == PORT_FILE_BORROWS) {
        /* (he asked for no warp. It may be his own file 4 all the same: an older release's autosave changed its id) */
        portSaveStateNotice(portTr("File 4 holds another save, so autosave is off here. A Save Block saves this game over it."));
    }
    snprintf(sStatus, sizeof(sStatus), portTr("Loaded %s"), name);
}

/* path is there, and another program has it open (soon: looked at for a fifth of a second) */
static int heldFile(const char* path, int soon) {
    FILE* f = soon ? portFopenSoon(path, "rb") : portFopen(path, "rb");
    if (f != NULL) {
        fclose(f);
        return 0;
    }
    return portPathKind(path) == 1;
}

/* the title's pages are up, or its curtain closes for a mode (title_menu_aurora.c) */
static int titleAway(void) {
#ifdef TTYD_BACKEND_AURORA
    return seqGetSeq() == SEQ_TITLE && portTitleMenuAway();
#else
    return 0;
#endif
}

static char sFor[sizeof(sPending)]; /* waitsFor's save, "" nothing waited for */

/* another program holds the card's file: whether it is another save by now can't be told (portResumeCardChanged), nor whose
 * file the save is (not in a recording, whose playback has no such wait, nor in a playback or a race: a card of its own) */
static int cardHeld(int soon) {
#ifdef TTYD_BACKEND_AURORA
    return !portReplayActive() && !portReplayApart() && heldFile(portSaveCardPath(), soon);
#else
    (void)soon;
    return 0;
#endif
}

static int cardUnread(void) {
#ifdef TTYD_BACKEND_AURORA
    return portResumeCardUnread();
#else
    return 0;
#endif
}

/* He went on from the title without it: into a mode or a friend's room over the title's own file (no file is loaded for
 * those), or a replay. Loaded then, it went over what he plays, or took a guest out of the host's world. The title's demo is
 * SEQ_GAME too, and is waited through */
static int wentOn(void) {
    return portTitleTempFile() || portStateSyncHostWorld() || portReplayActive();
}

/* Continue's save at path, the words beside it, or the card's file, is held by another program (a backup, a cloud folder): it is waited
 * for at the title, and said once. Taken for none, the title stood there, and a file started from the card's older save went over it with its
 * next quick resume. 1 wait; 0 it can be loaded; -1 something else was loaded meanwhile */
static int waitsFor(const char* path, int own) {
    static int sLoads, sNext, sWords;
    char words[sizeof(sPending)];
    const size_t n = strlen(path);
    const int first = strcmp(sFor, path) != 0;
    int save;
    if (!own || n < 4 || strcmp(path + n - 4, ".gci") != 0 || (first && seqGetSeq() != SEQ_TITLE)) {
        sFor[0] = '\0';
        return 0;
    }
    if (!first && portPracticeFileLoads() != sLoads) {
        sFor[0] = '\0';
        return -1;
    }
    if (!first && (--sNext > 0 || titleAway())) {
        return 1; /* (nor over the title's pages: once they are closed) */
    }
    sNext = 30;
    snprintf(words, sizeof(words), "%.*s.txt", (int)n - 4, path);
    save = heldFile(path, first);
    if (heldFile(words, first) || cardHeld(first)) {
        sWords = 1;
    } else if (!save) {
        const int again = (first ? cardUnread() : sWords) && askFirst(path, (int)sPendingSlot); /* (nobody could tell before) */
        sFor[0] = '\0';
        sWords = 0;
        return again ? -1 : 0;
    }
    if (first) {
        snprintf(sFor, sizeof(sFor), "%s", path);
        sLoads = portPracticeFileLoads();
        snprintf(sStatus, sizeof(sStatus), "%s", portTr("Another program is using this save: it loads once it's free."));
        failed();
    }
    return 1;
}

/* Once per retrace: a requested warp, when the game can take it. */
void portWarpFrame(void) {
    s32 seq;
    if (!sEnvRead) {
        /* $TTYD_LOAD_SAVE=<file.gci>: a warp requested at start (tests) */
        const char* v = getenv("TTYD_LOAD_SAVE");
        sEnvRead = 1;
        if (v != NULL && v[0] != 0) {
            /* $TTYD_LOAD_SAVE_SLOT=0-3: as that save file (the launcher's
             * Continue: quick resume's save, as the player's own file) */
            const char* s = getenv("TTYD_LOAD_SAVE_SLOT");
            if (s != NULL && s[0] >= '0' && s[0] <= '3' && getenv("TTYD_LOAD_SAVE_ASKED") == NULL &&
                askFirst(v, s[0] - '0')) { /* (Restart now: the start brought another device's card) */
                return;
            }
            /* (a replay's recording starts from it too) */
            const int known = s != NULL && s[0] >= '0' && s[0] <= '3';
            request(v, known ? s[0] - '0' : WARP_SLOT, known);
        }
    }
    {
        /* $TTYD_LOAD_SAVE_AGAIN=<frames> (tests): the same save once more, that many frames in, over whatever runs */
        static int sAgainIn = -1;
        if (sAgainIn == -1) {
            const char* v = getenv("TTYD_LOAD_SAVE_AGAIN");
            sAgainIn = v != NULL && getenv("TTYD_LOAD_SAVE") != NULL ? atoi(v) : 0;
        }
        if (sAgainIn > 0 && --sAgainIn == 0) {
            request(getenv("TTYD_LOAD_SAVE"), WARP_SLOT, 0);
        }
    }
    if (sOwnSlot >= 0 && gp != NULL && !gp->inBattle &&
        (seqGetSeq() == SEQ_GAME || seqGetSeq() == SEQ_TITLE)) {
        /* (online: the player's own file again, as it is on the card: online_end_pc.c) */
        const s32 slot = sOwnSlot;
        sOwnSlot = -1;
        if (sCopySum != 0 && cardGetFilePtr() != NULL && cardGetFilePtr()->saves[slot].checksum1 == sCopySum) {
            portFileInPlayCopy(sCopy); /* (what that file is in memory is the save warp he went online from) */
        }
        if (portCoopOwnLoad(slot)) { /* (as it was when they joined, what they hadn't saved with it) */
            portAreaMapsLatestNext();
            portGlitzMatchPendingDrop();
            printf("[warp] the player's own game again (file %d), as they left it to join\n", (int)slot + 1);
        } else {
            printf("[warp] the player's own file %d again\n", (int)slot + 1);
            portContinueGame(slot);
        }
        fflush(stdout);
        portPracticeFileLoaded(); /* (its records, and the host's world gone from memory: statesync.h) */
        return;
    }
    if (__atomic_load_n(&sPending[0], __ATOMIC_ACQUIRE) == '\0' || gp == NULL) {
        return; /* (a first look without the lock: taken under it below) */
    }
    if (sFor[0] != '\0' && !titleAway() && wentOn()) {
        int over;
        pendingLock();
        over = strcmp(sPending, sFor) == 0; /* (else something else was asked for since) */
        if (over) {
            sPending[0] = '\0';
        }
        pendingUnlock();
        sFor[0] = '\0';
        if (over) {
            printf("[warp] no longer waited for: he went on from the title\n");
            fflush(stdout);
            return;
        }
    }
    seq = seqGetSeq();
    if (gp->inBattle) {
        if (strcmp(sStatus, portTr("Waiting for the battle to end...")) != 0) {
            snprintf(sStatus, sizeof(sStatus), "%s", portTr("Waiting for the battle to end..."));
            portSaveStateNotice(sStatus); /* (once: the page has closed) */
        }
        return;
    }
    if (seq != SEQ_GAME && seq != SEQ_TITLE) {
        return; /* a map change, the file select, ...: shortly */
    }
    {
        char path[sizeof(sPending)];
        int wait;
        pendingLock();
        memcpy(path, sPending, sizeof(path));
        sSlot = sPendingSlot;
        sOwn = sPendingOwn;
        pendingUnlock();
        if ((wait = waitsFor(path, sOwn)) > 0) {
            return;
        }
        pendingLock();
        if (strcmp(sPending, path) == 0) {
            sPending[0] = '\0';
        }
        pendingUnlock();
        if (path[0] != '\0' && wait == 0) {
            loadSave(path);
        }
    }
}
