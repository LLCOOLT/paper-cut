/* The save checker's game: just enough of a game around the save code (the sequences, Mario, the memory card's
 * library, the frame's order) and the player's actions, each by the game's own functions. */
#include "port_hook.h"
#include "version.h"
#include "driver/mapdrv.h"
#include "driver/seqdrv.h"
#include "driver/swdrv.h"
#include "driver/npcdrv.h"
#include "event.h"
#include "evt/evt_badgeshop.h"
#include "evt/evt_johoya.h"
#include "evt/evt_story.h"
#include "evt/evt_yuugijou.h"
#include "manager/cardmgr.h"
#include "mario/mario.h"
#include "mario/mario_party.h"
#include "mario/mario_pouch.h"
#include "mario/mariost.h"
#include "party.h"
#include <dolphin/card.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <setjmp.h>
#include "port/cardsave_pc.h"
#include "port/qol.h"
#include "port/replay.h"
#include "port/settings.h"
#if __has_include("port/record_file.h") /* (0.6.0 has none) */
#include "port/record_file.h"
#else
#define PORT_HOLD_SAVES_REPLAY 0 /* (nor these holds) */
#endif
#include "port/shared_storage.h"
#include "port/file_backups.h"
#include "port/achievements.h"
#include "port/stats.h"
#include "port/levels.h"
#include "port/mode_lending.h"
#include "port/map_edits.h"
#ifndef SC_OLDER /* (an older release's sources: savecheck.py --old) */
#include "port/tlog_ledger.h"
#endif
#define SC_LIBRARY 1
#include "sc_host.h"
/* (told by the search: where, and by which order) */
#define abort() (*(volatile int*)16 = 1)

#define SLOT_IMAGE 0x4000
extern jmp_buf gScDead;
extern int gScLog;
long long sc_now(void);
void sc_set_clock(long long ms);
void sc_app_event(int type); /* (as SDL gives the system's: to its watchers) */
void sc_load_new(int slot);
void sc_load_continue(int slot);
int sc_library_put(int i, int file);
int sc_library_add(void);
int sc_backup_all(void);
int sc_restore_all(void);
int sc_day(int on);
void sc_day_restart(void);
int sc_console(int on);
int sc_new_rule(void);

/* --- the game's data --- */
static GlobalWork sGp;
GlobalWork* gp = &sGp;
static BadgeShopWork sShop;
BadgeShopWork* bdsw = &sShop;
static PiantaParlorWork sParlor;
PiantaParlorWork* yuwp = &sParlor;
InformantWork _jdt;
SequenceWork seqWork;
static FieldBattleData sField;
static MarioWork sMario;
static int sParty, sFollower;
void portCardLoadModesRoom(void);
void portCardLoadModesBefore(void);
void portCardLoadModesAfter(void);
void marioSetCharMode(s32 mode) { sMario.characterId = (s8)mode; }

FieldBattleData* fbatGetPointer(void) { return &sField; }
MarioWork* marioGetPtr(void) {
    sMario.hitobjStandOn = (HitEntry*)&sMario; /* (he stands: no snapshot is made in the air) */
    return &sMario;
}
BOOL marioChkKey(void) { return 1; }
BOOL marioChkCtrl(void) { return strcmp(gp->currentMapName, "sys_01") != 0; } /* (a title card holds him: sys.c) */
PartyId marioGetParty(void) { return (PartyId)sParty; }
s32 marioGetPartyId(void) { return -1; } /* (nobody entered: the save keeps prevPartyMemberId) */
s32 marioGetExtraPartyId(void) { return -1; }
PartyEntry* partyGetPtr(s32 i) { (void)i; return NULL; }
s32 marioPartyEntry(PartyId id) {
    if ((int)id > 0 && (int)id <= 7) {
        sParty = (int)id;
        sMario.prevPartyMemberId[0] = (s8)id;
    }
    return 0;
}
void marioPartyKill(void) { sParty = 0; }
void portPartySwapPartner(int id) { /* second_player_pc.c's */
    if (id > 0) {
        marioPartyEntry((PartyId)id);
    } else {
        marioPartyKill();
    }
}
u32 marioStGetSystemLevel(void) { return 0; }
BOOL partyChkJoin(PartyId id) { return (pouchGetPtr()->partyData[id].flags & 1) != 0; }
void partyJoin(PartyId id) { pouchGetPtr()->partyData[id].flags |= 1; }
void partyLeft(PartyId id) { pouchGetPtr()->partyData[id].flags &= ~1; }

/* (a new file's shops, parlour and rumours: something of its own to see kept) */
void badgeShop_init(void) {
    memset(&sShop, 0, sizeof(sShop));
    memset(sShop.special_table, 1, sizeof(sShop.special_table));
}
void yuugijou_init(void) {
    memset(&sParlor, 0, sizeof(sParlor));
    sParlor.recordOn[0][0] = 1;
}
void johoya_init(void) { memset(&_jdt, 0, sizeof(_jdt)); }
void stg0_00_init(void) { /* src/event.c's */
    pouchInit();
    pouchGetItem(ITEM_BOOTS);
    pouchGetItem(ITEM_MAGICAL_MAP);
    pouchGetItem(ITEM_HAMMER);
    pouchSetCoin(100);
    pouchReviseMarioParam();
    badgeShop_init();
    yuugijou_init();
    johoya_init();
    gp->retraceLocalTime = 0;
}

/* --- memory: the program's own, gone with it --- */
void* __memAlloc(s32 heap, u32 size) {
    (void)heap;
    return calloc(1, size);
}
void __memFree(s32 heap, void* p) {
    (void)heap;
    free(p);
}
void* portSnapMalloc(size_t n) { return malloc(n); }
void* portSnapCalloc(size_t n, size_t s) { return calloc(n, s); }
void* portSnapRealloc(void* p, size_t n) { return realloc(p, n); }
void portSnapFree(void* p) { free(p); }

/* --- the port's answers that aren't "no" --- */
const char* portTr(const char* s) { return s; }
const char* portTrGame(const char* s) { return s; }
const char* portTrLabel(const char* s) { return s; }
const char* portTrNoPlayAs(const char* s) { return s; }
const char* portTrGameNoPlayAs(const char* s) { return s; }
const char* const* portTrList(const char* const* list, int n) { (void)n; return list; }
const char* portTrf(const char* fmt, ...) {
    static char text[8][512];
    static int at;
    va_list ap;
    at = (at + 1) & 7;
    va_start(ap, fmt);
    vsnprintf(text[at], sizeof(text[at]), fmt, ap);
    va_end(ap);
    return text[at];
}
const char* msgSearch(const char* tag) { (void)tag; return "A name"; }
int portLabOn(const char* id) { (void)id; return 1; }
int portOpenStoryGet(int v) { return v; }
int portOpenStoryPeek(int v) { return v; }
int portOpenStorySet(int v) { (void)v; return 0; }
int portStoryReached(int v) { return swByteGet(0) >= v; }
int portOpenItemAlias(int id) { return id; }
int portAloneLoadPartner(int id) { return id; }
int portCoopBatonSaveId(int which, int id) { (void)which; return id; }
int portCoopFollowerSaveId(int id) { return id; }
int portCoinCap(void) { return 999; }
long long portLockstepClock(void) { /* (the GameCube's: since 2000) */
    return ((1767225600ll - 946684800ll) * 1000 + sc_now()) * (OS_TIMER_CLOCK / 1000);
}
long long portCalendarClock(void) { return portLockstepClock(); }
OSTime OSGetTime(void) { return (OSTime)portLockstepClock(); }
unsigned portLockstepDay(void) { return (unsigned)(20454 + sc_now() / 86400000); }
double portHostSeconds(void) { return (double)sc_now() / 1000.0; }
unsigned long long portRunClockMs(void) { return (unsigned long long)sc_now(); }
const char* portVersionString(void) { return "dev"; }
void OSPanic(const char* file, int line, const char* msg, ...) {
    fprintf(stderr, "savecheck: the game gave up at %s:%d: %s\n", file, line, msg);
    abort();
}
void portTestExit(int code) { (void)code; abort(); }

static char sBlank[4096]; /* (what is read through a pointer: all zeroes) */
void* battleGetUnitMonosiriPtr(s32 unit) { (void)unit; return sBlank; }
CameraEntry* camGetPtr(CameraId id) { (void)id; return (CameraEntry*)sBlank; }
CameraEntry* camGetCurPtr(void) { return (CameraEntry*)sBlank; }

/* (these say "none" with -1) */
int portPuzzleActive(int* daily, int* turn, int* most) { (void)daily; (void)turn; (void)most; return -1; }
int portScreeningActive(void) { return -1; }
int portAloneRecall(void) { return -1; }
int portTravelFirstWay(int room) { (void)room; return -1; }
int portCoopStoryFollowerId(void) { return -1; }
int portExhibitionTeamSetup(int team) { (void)team; return -1; }
int portPm64WheelChoice(int arg, int now) { (void)arg; (void)now; return -1; }
int portNotesTroubleSolved(int id) { (void)id; return -1; }

/* --- the hooks a feature sets by itself --- */
static struct Hook {
    int kind, slot;
    void* fn;
} sHooks[64];
static int sHookCount;
void portModHostAddHook(int kind, int slot, void* fn) {
    if (sHookCount < 64) {
        sHooks[sHookCount++] = (struct Hook){kind, slot, fn};
    }
}
static void (*sOverlays[16])(int);
static int sOverlayCount;
void portSettingsAddOverlay(void (*draw)(int), int (*event)(const void*)) {
    (void)event;
    if (draw != NULL && sOverlayCount < 16) {
        sOverlays[sOverlayCount++] = draw;
    }
}

/* --- a part of a room its own script shows in place of the rest, as he walks in: a cabin of the Excess Express (the
   corridor, "rouka", hidden) and Keelhaul Key's shop (the online play's look at doors knows it). The room starts with it
   hidden: a save made in there puts him in it all the same, unseen, or falling for ever --- */
#define UNSHOWN_AT 5000.0f
static MapObject sCorridor;
static int sInShop, sUnshown;
MapObject* mapGetMapObj(const char* name) {
    return strcmp(gp->currentAreaName, "rsh") == 0 && strcmp(name, "rouka") == 0 ? &sCorridor : NULL;
}
int portStateSyncDoorInside(void) { return sInShop; }
static void walkInside(void) {
    sMario.position.x = UNSHOWN_AT;
    if (strcmp(gp->currentAreaName, "rsh") == 0) {
        sCorridor.flags |= MAPOBJ_FLAG_HIDE;
    } else {
        sInShop = 1;
    }
}
static void roomStarts(int loaded) {
    sCorridor.flags &= ~MAPOBJ_FLAG_HIDE;
    sInShop = 0;
    sMario.position.x = loaded ? gp->savePlayerPos.x : 0.0f;
    sUnshown = sMario.position.x == UNSHOWN_AT;
}

/* --- the sequences --- */
static int sSeq = -1, sPrevSeq = -1, sNext = -1, sIn;
static char sNextMap[16];
SequenceType seqGetSeq(void) { return (SequenceType)sSeq; }
SequenceType seqGetPrevSeq(void) { return (SequenceType)sPrevSeq; }
BOOL seqCheckSeq(void) { return sNext >= 0; }
void seqSetSeq(SequenceType seq, const char* map, const char* bero) {
    sNext = (int)seq;
    snprintf(sNextMap, sizeof(sNextMap), "%s", map != NULL ? map : "");
    snprintf(gp->beroEnterName, sizeof(gp->beroEnterName), "%s", bero != NULL ? bero : "");
}
static void seqFrame(void) {
    if (sNext >= 0) {
        sPrevSeq = sSeq;
        sSeq = sNext;
        sNext = -1;
        sIn = 0;
        seqWork.state = 0;
    } else if (sSeq == SEQ_MAP_CHANGE && ++sIn >= 3) {
        char area[8];
        int loaded;
        snprintf(area, sizeof(area), "%.3s", sNextMap);
        if (strncmp(area, gp->currentMapName, 3) != 0) {
            swReInit(); /* (another area) */
        }
        snprintf(gp->currentMapName, sizeof(gp->currentMapName), "%s", sNextMap);
        snprintf(gp->currentAreaName, sizeof(gp->currentAreaName), "%s", area);
        /* (seq_mapchange.c: after a load who the player is; then the room's own script, which makes Bowser in his levels
           and Peach in her room, and only keeps her in the hall she comes to from there; then Mario's entry) */
        loaded = sPrevSeq != SEQ_GAME && sPrevSeq != SEQ_BATTLE;
        if (loaded) {
            portCardLoadModesRoom();
        }
        if (strncmp(gp->currentMapName, "kpa", 3) == 0) {
            sMario.characterId = 2;
        } else if (strcmp(gp->currentMapName, "aji_16") == 0 || (!loaded && strcmp(area, "aji") == 0)) {
            sMario.characterId = 1;
        } else if (strcmp(area, "aji") != 0 && !loaded) {
            sMario.characterId = 0;
        }
        if (loaded) {
            portCardLoadModesBefore();
            portCardLoadModesAfter();
        }
        roomStarts(loaded);
        if (sMario.characterId != (strcmp(area, "aji") == 0 ? 1 : strcmp(area, "kpa") == 0 ? 2 : 0)) {
            fprintf(stderr, "savecheck: the player is %d in %s\n", sMario.characterId, gp->currentMapName);
            abort();
        }
        sPrevSeq = sSeq;
        sSeq = SEQ_GAME;
    }
}

/* --- the memory card: one, in slot A, its save file a .gci (aurora's GCI folder card) --- */
#define CARD_BYTES 0x22000
#define GCI_BYTES (0x40 + CARD_BYTES)
static const char kCardFile[] = "U/USA/Card A/01-G8ME-mariost_save_file.gci";
static const char kRaceCard[] = "U/replays/play/USA/Card A/01-G8ME-mariost_save_file.gci";
static const char* sCardFile = kCardFile; /* (CARDSetBasePath: a race's or a playback's in a folder of its own) */
static unsigned char sCard[GCI_BYTES];
static int sCardThere, sCardResult;
int sc_disk_read(const char* path, unsigned char* out, size_t cap);
int sc_disk_write(const char* path, const void* data, size_t n);

static int cardFind(void) {
    sCardThere = sc_disk_read(sCardFile, sCard, sizeof(sCard)) == (int)sizeof(sCard);
    return sCardThere;
}
static int cardPut(void) { return sc_disk_write(sCardFile, sCard, sizeof(sCard)) ? 0 : CARD_RESULT_IOERROR; }
static s32 cardDone(s32 chan, s32 result, CARDCallback fn) {
    sCardResult = result;
    if (fn != NULL) {
        fn(chan, result);
    }
    return CARD_RESULT_READY;
}
void CARDInit(const char* game, const char* maker) { (void)game; (void)maker; }
BOOL CARDProbe(s32 chan) { return chan == 0; }
s32 CARDProbeEx(s32 chan, s32* size, s32* sector) {
    *size = 128;
    *sector = 0x2000;
    return chan == 0 ? CARD_RESULT_READY : CARD_RESULT_NOCARD;
}
BOOL CARDSetFastMode(BOOL on) { return on; }
s32 CARDMountAsync(s32 chan, void* work, CARDCallback detach, CARDCallback attach) {
    (void)work;
    (void)detach;
    cardFind();
    return cardDone(chan, CARD_RESULT_READY, attach);
}
s32 CARDUnmount(s32 chan) { (void)chan; return CARD_RESULT_READY; }
s32 CARDCheckAsync(s32 chan, CARDCallback fn) { return cardDone(chan, CARD_RESULT_READY, fn); }
s32 CARDFormatAsync(s32 chan, CARDCallback fn) { return cardDone(chan, CARD_RESULT_READY, fn); }
s32 CARDGetResultCode(s32 chan) { (void)chan; return sCardResult; }
s32 CARDCancel(CARDFileInfo* f) { (void)f; return CARD_RESULT_READY; }
s32 CARDClose(CARDFileInfo* f) { (void)f; return CARD_RESULT_READY; }
s32 CARDFreeBlocks(s32 chan, s32* bytes, s32* files) {
    (void)chan;
    *bytes = 0xE0000;
    *files = 126;
    return CARD_RESULT_READY;
}
s32 CARDGetSerialNo(s32 chan, u64* no) {
    (void)chan;
    *no = 0x5341564544454D4Full;
    return CARD_RESULT_READY;
}
/* (the .gci's directory entry, big-endian: aurora's) */
static u32 be32(const unsigned char* p) { return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3]; }
static void putBe32(unsigned char* p, u32 v) {
    p[0] = (unsigned char)(v >> 24);
    p[1] = (unsigned char)(v >> 16);
    p[2] = (unsigned char)(v >> 8);
    p[3] = (unsigned char)v;
}
s32 CARDGetStatus(s32 chan, s32 no, CARDStat* s) {
    (void)chan;
    if (no != 0 || !sCardThere) {
        return CARD_RESULT_NOFILE;
    }
    memset(s, 0, sizeof(*s));
    memcpy(s->fileName, sCard + 8, 32);
    s->length = CARD_BYTES;
    s->iconAddr = be32(sCard + 0x2C);
    s->commentAddr = be32(sCard + 0x3C);
    return CARD_RESULT_READY;
}
s32 CARDSetStatusAsync(s32 chan, s32 no, const CARDStat* s, CARDCallback fn) {
    (void)no;
    putBe32(sCard + 0x2C, s->iconAddr);
    putBe32(sCard + 0x3C, s->commentAddr);
    return cardDone(chan, cardPut(), fn);
}
s32 CARDOpen(s32 chan, const char* name, CARDFileInfo* f) {
    (void)name;
    f->chan = chan;
    f->fileNo = 0;
    f->length = CARD_BYTES;
    return sCardThere ? CARD_RESULT_READY : CARD_RESULT_NOFILE;
}
s32 CARDCreateAsync(s32 chan, const char* name, u32 size, CARDFileInfo* f, CARDCallback fn) {
    (void)size;
    memset(sCard, 0, sizeof(sCard));
    memcpy(sCard, "G8ME01", 6);
    snprintf((char*)sCard + 8, 32, "%s", name);
    memset(sCard + 0x2C, 0xFF, 4);
    memset(sCard + 0x3C, 0xFF, 4);
    sCard[0x34] = 4;                    /* (may be read, copied and moved) */
    sCard[0x37] = 5;                    /* (its first block, and how many: aurora refuses a file without them) */
    sCard[0x39] = CARD_BYTES / 0x2000;
    f->chan = chan;
    f->fileNo = 0;
    sCardThere = 1;
    return cardDone(chan, cardPut(), fn);
}
s32 CARDDelete(s32 chan, const char* name) { (void)chan; (void)name; return CARD_RESULT_READY; }
s32 CARDReadAsync(const CARDFileInfo* f, void* to, s32 n, s32 at, CARDCallback fn) {
    memcpy(to, sCard + 0x40 + at, (size_t)n);
    return cardDone(f->chan, CARD_RESULT_READY, fn);
}
s32 CARDWriteAsync(const CARDFileInfo* f, const void* from, s32 n, s32 at, CARDCallback fn) {
    memcpy(sCard + 0x40 + at, from, (size_t)n);
    return cardDone(f->chan, cardPut(), fn);
}

/* --- a frame, in the game's order (mariost.c, system.c, trace_pc.c, vi_aurora.c) --- */
void portStoryRecapFrame(void);
void portGameplusFrame(void);
void portPracticeFrame(void);
void portWarpFrame(void);
void portResumeFrame(void);
void portAutosaveFrame(void);
void portAlbumFrame(void);
void portSettingsAutoSaveTick(void);
static int sRunning; /* the game runs (past the launcher) */

static int sBetween;
SC_API void sc_between(int on) { sBetween = on; }

static void pictureDrawn(void) {
    int i;
    for (i = 0; i < sOverlayCount; i++) {
        sOverlays[i](0);
    }
}

static void frame(void) {
    int i;
    sc_set_clock(sc_now() + 17);
    portSettingsAutoSaveTick();
    if (sRunning) {
        seqFrame();
        gp->retraceCount++;
        cardMain();
        for (i = 0; i < sHookCount; i++) {
            if (sHooks[i].slot == 0 && sHooks[i].kind == 1) {
                ((void (*)(void))sHooks[i].fn)();
            }
        }
        portAlbumFrame();
        portStoryRecapFrame();
    }
    pictureDrawn();
    if (sRunning) {
        portGameplusFrame();
        portPracticeFrame();
        portWarpFrame();
        portResumeFrame();
        portAutosaveFrame();
        if (sBetween) {
            pictureDrawn(); /* (a faster display: the frames shown between this game frame and the next) */
        }
    }
}
static void frames(int n) {
    while (n-- > 0) {
        frame();
    }
}
static int until(int seq, int most) {
    while (most-- > 0) {
        if (sSeq == seq && sNext < 0) {
            return 1;
        }
        frame();
    }
    return 0;
}
static int cardWait(void) {
    int n = 0;
    while (cardIsExec()) {
        frame();
        if (++n > 600) {
            fprintf(stderr, "savecheck: the card is never done\n");
            abort();
        }
    }
    return cardGetCode() == CARD_RESULT_READY;
}

/* an item won by the game's own call, with its hooks */
static int give(int item) {
    int i;
    BOOL got = pouchGetItem((ItemType)item);
    for (i = 0; i < sHookCount; i++) {
        if (sHooks[i].slot == 11 && sHooks[i].kind == 1) {
            ((void (*)(BOOL*, ItemType))sHooks[i].fn)(&got, (ItemType)item);
        }
    }
    return got;
}

/* --- the player's actions --- */
void portSaveFilesRunBoot(void);
void portGameplusDeclare(void);
void portPlayModesInit(void);
void portRogueInit(void);
void portSealsInit(void);
void portScrapbookInit(void);
void portAlbumInit(void);
void portWarpRequestResume(const char* path, int slot);
void portWarpRequestContinue(const char* path, int slot);
int portWarpAsking(int* slot);
void portWarpAnswer(int go);
void portWarpRequestSave(const char* path);
void portCrashSafePath(char* out, size_t size, const char* gameId, int which, int sidecar);
int portAreaMapsVisited(int* total);
void portResumeFlush(void);
void portResumePath(char* out, size_t size, const char* gameId, int sidecar);
void portResumeForget(const char* gameId, int slot);
int portResumeCardChanged(const char* gameId, int* slot);
static int sAsked; /* the last Continue asked first: the card has another save than quick resume knows */
int portPathKind(const char* path);
int portChapterStart(int chapter, const char** why);
int portModeLeave(const char** why);
void portChapterSetKit(int kit);
int portChapterActive(void);
int portModeLending(void);
int portRogueStart(const char** why);
int portRogueActive(void);
void portRogueStop(void);
void portPit1000Init(void);
int portPit1000Start(const char** why);
int portPit1000Continue(const char** why);
int portPit1000Active(void);
void portPit1000Stop(void);
void portLevelsInit(void);
static const char kLevelRoom[] = "win_00";
int portPitCoopUnlocked(void) { return 1; } /* (the Pit is open: the run asks for it) */
/* the level's one room and its start (map_edits_pc.c) */
int portMapEditsLevelFind(int type, char room[16], PortMapThing* out) {
    memset(out, 0, sizeof(*out));
    snprintf(room, 16, "%s", kLevelRoom);
    return type == PORT_MT_START;
}
int portMapEditsLevelHas(const char* room) { return strcmp(room, kLevelRoom) == 0; }
/* a mode that plays on lent words and a lent pouch */
static int runOn(void) { return portRogueActive() || portPit1000Active() || portLevelHeld(); }
int portHardcoreActive(void);
BOOL portCardRestoreImage(s32 slot, const void* image);
int portSaveFilesPutImage(const unsigned char* src, int file, char* why, int cap);
int portCardLiveImage(u8* image);
BOOL portCardSnapshot(void* image);
int portFilePayMark(int kind); /* port/file_pay.h, 1.0 (the code of an older one is checked too) */
int portFilePayLook(int kind, int mark);
static int sPayMark; /* the last one-time reward's */

/* (file_in_play.h's, by their bytes: a commit before them has none) */
void portFilePlayTake(void* p);
int portFilePlayPut(const void* p, const void* was);
unsigned portFilePlayNumber(void);
void portFilePlayNumberKeep(unsigned number);
static struct {
    int made;
    GlobalWork gw;
    PouchData pouch;
    FieldBattleData field;
    BadgeShopWork shop;
    PiantaParlorWork parlor;
    InformantWork jdt;
    CardData card;
    unsigned char whose[4096];
    unsigned file; /* its number (port/play_mark.h); 0: a release without them, whose states load anywhere */
} sState;
/* A_OWN_RUN's computer: a file on the disk says so (the program's memory goes with each start) */
static const char kStartsAgain[] = "U/sc_starts_again";
static int sAgain;
int portRestartSupported(void) { return portPathKind(kStartsAgain) == 1; }
int sc_other_run(int slot); /* sc_files.cpp */
void portRestartRequest(int resume) {
    (void)resume;
    sAgain = 1;
}

static int sRoomOpen, sTold;
static int sFresh; /* the program just started: nothing done in this run */
static int sHz;    /* A_HZ, in this run */
static int sRacing; /* A_RACE: a race (what is apart from the player's own is replay_pc.c's to say) */
int portGhostRacing(void) { return sRacing; }
/* what restartNow (restart.cpp) gives the next program in its environment */
static const char kNextStart[] = "U/sc_next_start";
extern char gScLoadSave[600], gScLoadSlot[4];
extern int gScRecord; /* ... $TTYD_REPLAY_RECORD */
int portResumeHave(void);
int portResumeKeepNow(void);
int portResumeFrom(char* path, size_t size, int* slot);
int portWarpAsking(int* slot);
int portStateSyncOn(void) { return sRoomOpen; }
static int sTitleFile, sTitleAway; /* A_TITLE_AWAY: the title's own file for a mode is up, the title's pages are */
int portTitleTempFile(void) { return sTitleFile; }
int portTitleMenuAway(void) { return sTitleAway; }
void portSaveStateNotice(const char* text) {
    sTold = 1;
    printf("[savecheck] on the screen: %s\n", text);
}
int portFileCopy(void); /* (0 in a commit before it) */

int portResumeWriteNow(void);
static int inField(void) { return sRunning && sSeq == SEQ_GAME && sNext < 0 && gp->saveSlot >= 0 && gp->saveSlot < 4; }

static int startFrames(int n) {
    if (sRunning) {
        return SC_NOT;
    }
    {
        unsigned char next[600];
        const int n = sc_disk_read(kNextStart, next, sizeof(next) - 1);
        if (n > 1) {
            next[n] = '\0';
            snprintf(gScLoadSlot, sizeof(gScLoadSlot), "%c", next[0]);
            snprintf(gScLoadSave, sizeof(gScLoadSave), "%s", (const char*)next + 1);
            remove(kNextStart);
        }
    }
    portSaveFilesRunBoot();
    if (gScRecord) {
        portReplayRecordBegin(); /* (replay.cpp's portReplayStartup) */
    }
    sRunning = 1;
    pouchInit();
    badgeShop_init();
    yuugijou_init();
    johoya_init();
    gp->rumbleEnabled = 1;
    swInit();
    cardInit();
    portPlayModesInit();
    portRogueInit();
    portPit1000Init();
    portLevelsInit();
    portSealsInit();
    portScrapbookInit();
    portAlbumInit();
    sSeq = SEQ_LOGO;
    sNext = SEQ_TITLE;
    frames(n);
    return SC_DONE;
}
static int start(void) { return startFrames(40); }

/* the file select opened: the card read (made if there is none) */
/* a save's checksums (cardmgr.c's check_sum) */
static void summed(CardSaveSlot* save) {
    const u8* byte = (const u8*)&save->data;
    u32 sum = 0;
    size_t i;
    for (i = 0; i < sizeof(save->data); i++) {
        sum += byte[i];
    }
    save->checksum1 = sum;
    save->checksum2 = ~sum;
}
static int fileSelect(int make) {
    if (!sRunning || sSeq != SEQ_TITLE) {
        return 0;
    }
    seqSetSeq(SEQ_LOAD, NULL, NULL);
    frames(3);
    cardBufReset();
    cardReadAll();
    if (!cardWait()) {
        if (!make) {
            return 0;
        }
        cardCreate();
        if (!cardWait()) {
            return 0;
        }
        cardReadAll();
        if (!cardWait()) {
            return 0;
        }
    }
    return 1;
}
static int slotFlags(int slot) { return cardGetFilePtr()->saves[slot].data.flags; }
static int hasSave(int slot) { return (slotFlags(slot) & 3) == 0; }
static void backToTitle(void) {
    seqSetSeq(SEQ_TITLE, NULL, NULL);
    frames(10);
}
static int playing(void) { /* (from a file chosen to its first room, settled) */
    if (!until(SEQ_GAME, 40)) {
        if (sSeq == SEQ_TITLE) {
            frames(10);
            return SC_DONE; /* (sent back: a fallen one-life file) */
        }
        fprintf(stderr, "savecheck: no room after a load\n");
        abort();
    }
    frames(70);
    return SC_DONE;
}

static int act(int action, int arg) {
    static unsigned char image[SLOT_IMAGE];
    sTold = 0;
    const char* why = "";
    char path[1024];
    const int fresh = sFresh;
    sFresh = action == A_START;
    switch (action) {
        case A_BOOT:
            portGameplusDeclare(); /* (the settings page's rows declare them, before settings.txt is read) */
            (void)portSettingsPeek("U", "fullscreen", 0); /* (main_aurora.c: the window's, before it) */
            portSettingsLoad("U");
            frames(2);
            return SC_DONE;
        case A_START:
        case A_AGAIN:
            if (start() != SC_DONE) {
                return SC_NOT;
            }
            return sSeq != SEQ_TITLE || sNext >= 0 ? playing() : SC_DONE; /* (a start made for a file loads it) */
        case A_OWN_RUN: {
            static unsigned char card[GCI_BYTES];
            static const char kFile[] = "U/Save files/USA/randomizer_files.txt";
            const char* at;
            char text[128];
            if (sRunning || sc_disk_read(kCardFile, card, sizeof(card)) != (int)sizeof(card)) {
                return SC_NOT;
            }
            at = (const char*)card + 0x40 + PORT_CARD_META_SIZE + arg % 4 * SLOT_IMAGE + PORT_CARD_EXTRA_AT;
            if (arg & 8) {
                memset((char*)at, 0, PORT_CARD_EXTRA_SIZE);
                memset((char*)at + 4 * SLOT_IMAGE, 0, PORT_CARD_EXTRA_SIZE);
                if (!sc_disk_write("U/sc_switch", "1", 1)) {
                    return SC_NOT;
                }
            } else { /* (its block has the run it was made in, none: the file's own from now, both copies) */
                static const char kNone[] = "\nrun.rando=-", kOwn[] = "\nrun.rando=C";
                char* a = strstr(at, kNone);
                char* b = strstr(at + 4 * SLOT_IMAGE, kNone);
                if (a == NULL || b == NULL) {
                    return SC_NOT;
                }
                memcpy(a, kOwn, sizeof(kOwn) - 1);
                memcpy(b, kOwn, sizeof(kOwn) - 1);
                { /* (and quick resume's save of it, from that same life) */
                    static unsigned char resume[GCI_BYTES + 1];
                    char side[4] = "";
                    const int n = sc_disk_read("U/resume_G8ME01.gci", resume, sizeof(resume) - 1);
                    if (sc_disk_read("U/resume_G8ME01.txt", side, 1) > 0 && side[0] == '0' + arg % 4 && n > 0 &&
                        (a = strstr((char*)resume + 0x40 + PORT_CARD_META_SIZE + PORT_CARD_EXTRA_AT, kNone)) != NULL) {
                        memcpy(a, kOwn, sizeof(kOwn) - 1);
                        sc_disk_write("U/resume_G8ME01.gci", resume, (size_t)n);
                    }
                }
            }
            snprintf(text, sizeof(text), "asked\n");
            return sc_disk_write(kCardFile, card, sizeof(card)) && sc_disk_write(kFile, text, strlen(text)) &&
                           (!(arg & 4) || sc_disk_write(kStartsAgain, "1", 1))
                       ? SC_DONE
                       : SC_NOT;
        }
        case A_CONTINUE: {
            int slot = 3;
            FILE* f;
            portResumePath(path, sizeof(path), PORT_GAME_ID, 0);
            if (sRunning || portPathKind(path) != 1) {
                return SC_NOT;
            }
            portResumePath(path, sizeof(path), PORT_GAME_ID, 1);
            if ((f = fopen(path, "r")) != NULL) { /* launcher_ui.cpp's continueGame */
                const int c = fgetc(f);
                slot = c >= '0' && c <= '3' ? c - '0' : 3;
                fclose(f);
            }
            {
                int of = 0, asks = portResumeCardChanged(PORT_GAME_ID, &of);
                {
                    void portSaveCardStamp(const char* gameId, int slot, char* out);
                    char now[64] = "";
                    portSaveCardStamp(PORT_GAME_ID, of, now);
                    printf("[savecheck] Continue asks: %d (file %d, the card's save %s)\n", asks, of + 1, now);
                }
                if (asks) {
                    sAsked = 1; /* (the launcher asks; the answer it offers first: the save as usual) */
                    start();
                    return SC_DONE;
                }
            }
            portResumePath(path, sizeof(path), PORT_GAME_ID, 0);
            if (arg >= 2) {
                slot = arg - 2; /* (the words of an older Continue, taken over by a later start) */
            }
            if (arg == 1) { /* (replay.cpp's restart, "Record from where you are": the save by the environment) */
                snprintf(gScLoadSlot, sizeof(gScLoadSlot), "%d", slot);
                snprintf(gScLoadSave, sizeof(gScLoadSave), "%s", path);
                gScRecord = 1;
            } else {
                portWarpRequestResume(path, slot);
            }
            start();
            slot = sSeq == SEQ_GAME || until(SEQ_GAME, 60) ? playing() : SC_DONE;
            if (portReplayRecording() && sSeq == SEQ_GAME) {
                portReplayRecordEnd();
                frames(2); /* (the recording stopped, he plays on) */
            }
            portReplayRecordEnd();
            return slot; /* (refused: at the title) */
        }
        case A_SNAPSHOT: {
            FILE* f;
            int slot;
            portCrashSafePath(path, sizeof(path), PORT_GAME_ID, arg & 1, 1);
            if (sRunning || (f = fopen(path, "r")) == NULL) {
                return SC_NOT;
            }
            slot = fgetc(f) - '0'; /* (soft_crash.cpp) */
            fclose(f);
            portCrashSafePath(path, sizeof(path), PORT_GAME_ID, arg & 1, 0);
            if (slot < 0 || slot > 3 || portPathKind(path) != 1) {
                return SC_NOT;
            }
            start();
            portWarpRequestContinue(path, slot);
            if (arg & 2) { /* (... or Continue all the same) */
                if (!portWarpAsking(&slot)) {
                    return SC_NOT;
                }
                portWarpAnswer(1);
            }
            if (portWarpAsking(&slot)) { /* (as Continue's question: the save as usual) */
                sAsked = 1;
                portWarpAnswer(0);
                return SC_DONE;
            }
            return until(SEQ_GAME, 60) ? playing() : SC_DONE;
        }
        case A_WARP: {
            static unsigned char card[GCI_BYTES], gci[GCI_BYTES];
            if (!sRunning || (sSeq != SEQ_TITLE && (!inField() || portModeLending() != 0)) ||
                sc_disk_read(kCardFile, card, sizeof(card)) != (int)sizeof(card)) {
                return SC_NOT;
            }
            memset(gci, 0, sizeof(gci));
            memcpy(gci, PORT_GAME_ID, 6);
            {
                /* (the card's other copy behind it: a write cut off leaves one of them good, and a warp takes the first that
                 * is. Both good: the file is the one saved more often, as the game reads its card. The count: +0x11F8) */
                const unsigned char *a = card + 0x40 + PORT_CARD_META_SIZE + arg * SLOT_IMAGE, *b = a + 4 * SLOT_IMAGE;
                const int second = memcmp(b + 0x11F8, a + 0x11F8, 4) > 0;
                memcpy(gci + 0x40 + PORT_CARD_META_SIZE, second ? b : a, SLOT_IMAGE);
                memcpy(gci + 0x40 + PORT_CARD_META_SIZE + SLOT_IMAGE, second ? a : b, SLOT_IMAGE);
            }
            if (!sc_disk_write("U/warp.gci", gci, sizeof(gci))) {
                return SC_NOT;
            }
            portWarpRequestSave("U/warp.gci");
            frames(4);
            return playing();
        }
        case A_STATE:
        case A_STATE_LOAD:
            /* savestate_aurora.c: the game's memory (what cardCopy2Main sets, and the loaded card), and whose it is */
            if (!inField() || portModeLending() != 0 || portChapterActive() || cardIsExec() ||
                (action == A_STATE_LOAD && !sState.made)) {
                return SC_NOT;
            }
            /* "That state is from another file.": the game refuses it (portSaveStateFits) */
            if (action == A_STATE_LOAD && sState.file != 0 && sState.file != portFilePlayNumber()) {
                return SC_NOT;
            }
            if (action == A_STATE) {
                sState.gw = *gp;
                sState.pouch = *pouchGetPtr();
                sState.field = sField;
                sState.shop = sShop;
                sState.parlor = sParlor;
                sState.jdt = _jdt;
                sState.card = *cardGetFilePtr();
                portFilePlayTake(sState.whose);
                sState.file = portFilePlayNumber();
                sState.made = 1;
            } else {
                static unsigned char now[sizeof(sState.whose)];
                portFilePlayTake(now);
                *gp = sState.gw;
                *pouchGetPtr() = sState.pouch;
                sField = sState.field;
                sShop = sState.shop;
                sParlor = sState.parlor;
                _jdt = sState.jdt;
                *cardGetFilePtr() = sState.card;
                portFilePlayPut(sState.whose, now);
                portFilePlayNumberKeep(sState.file);
            }
            frames(70);
            return SC_DONE;
        case A_LEGACY: {
            static unsigned char card[GCI_BYTES];
            static const char kFile[] = "U/Save files/USA/randomizer_files.txt";
            char id[32], text[128];
            int k;
            if (sRunning || sc_disk_read(kCardFile, card, sizeof(card)) != (int)sizeof(card)) {
                return SC_NOT;
            }
            for (k = 0; k < 2; k++) {
                char* block = (char*)card + 0x40 + PORT_CARD_META_SIZE + (arg + k * 4) * SLOT_IMAGE + PORT_CARD_EXTRA_AT;
                const char* at = strstr(block, "\nid=");
                char* run;
                if (at == NULL) {
                    return SC_NOT;
                }
                snprintf(id, sizeof(id), "%.*s", (int)strcspn(at + 4, "\n"), at + 4);
                while ((run = strstr(block, "\nrun.")) != NULL) {
                    char* end = strchr(run + 1, '\n');
                    memmove(run, end != NULL ? end : run + strlen(run), end != NULL ? strlen(end) + 1 : 1);
                }
            }
            snprintf(text, sizeof(text), "asked\nfile=%s " SC_LEGACY_LINK "\n", id);
            return sc_disk_write(kCardFile, card, sizeof(card)) && sc_disk_write(kFile, text, strlen(text)) ? SC_DONE : SC_NOT;
        }
        case A_OLDER: {
            static const char* const kLater[] = {"\nfrom=", "\ns.saved_071", "\ns.luigi_partners", "\ns.stat_caps", "\ns.remix2_",
                                                 "\ns.shared_partner_hp", "\ns.remake_rules", "\nrun."};
            static const char kSeen[] = "U/Save files/USA/saved_071.txt";
            static unsigned char card[GCI_BYTES], resume[0x40 + PORT_CARD_META_SIZE + SLOT_IMAGE];
            static CardSaveSlot save;
            char side[1024] = "", kept[1024] = "", *line, *next;
            const int old = arg & 4;
            int k, n, saves = 0;
            if (sRunning || sc_disk_read(kCardFile, card, sizeof(card)) != (int)sizeof(card) ||
                sc_disk_read("U/resume_G8ME01.gci", resume, sizeof(resume)) != (int)sizeof(resume) ||
                sc_disk_read("U/resume_G8ME01.txt", (unsigned char*)side, sizeof(side) - 1) <= 0 || side[0] != '0' + (arg & 3)) {
                return SC_NOT;
            }
            for (k = 0; k < 2; k++) { /* (its block without what came later) */
                unsigned char* at = card + 0x40 + PORT_CARD_META_SIZE + ((arg & 3) + k * 4) * SLOT_IMAGE;
                char block[PORT_CARD_EXTRA_SIZE];
                memcpy(block, at + PORT_CARD_EXTRA_AT, sizeof(block));
                for (n = 0; n < (old ? 8 : 3); n++) {
                    while ((line = strstr(block, kLater[n])) != NULL) {
                        next = strchr(line + 1, '\n');
                        memmove(line, next, strlen(next) + 1);
                    }
                }
                if (old) {
                    if (!portCardSlotFromImage(at, &save)) {
                        return SC_NOT;
                    }
                    saves = save.data.global.saveCount;
                    save.data.global.saveTime += (OSTime)OS_TIMER_CLOCK * 3600;
                    summed(&save);
                    portCardSlotToImage(&save, at);
                }
                memset(at + PORT_CARD_EXTRA_AT, 0, PORT_CARD_EXTRA_SIZE);
                snprintf((char*)at + PORT_CARD_EXTRA_AT, PORT_CARD_EXTRA_SIZE, "%s", block);
                if ((line = strstr(block, "\nid=")) != NULL) { /* (and Save files has that very save) */
                    char lib[128];
                    snprintf(lib, sizeof(lib), "U/Save files/USA/%.*s/save.bin", (int)strcspn(line + 4, "\n"), line + 4);
                    if (sc_disk_read(lib, image, sizeof(image)) == SLOT_IMAGE && !sc_disk_write(lib, at, SLOT_IMAGE)) {
                        return SC_NOT;
                    }
                }
            }
            if (old) { /* (its play had the count of the save it was made after, an autosave's too) */
                if (!portCardSlotFromImage(resume + 0x40 + PORT_CARD_META_SIZE, &save)) {
                    return SC_NOT;
                }
                save.data.global.saveCount = saves;
                summed(&save);
                portCardSlotToImage(&save, resume + 0x40 + PORT_CARD_META_SIZE);
            }
            memset(resume + 0x40 + PORT_CARD_META_SIZE + PORT_CARD_EXTRA_AT, 0, PORT_CARD_EXTRA_SIZE);
            for (line = side; *line != '\0'; line = next) { /* (nor which save it was made after) */
                next = strchr(line, '\n');
                next = next != NULL ? next + 1 : line + strlen(line);
                if (strncmp(line, "card=", 5) != 0 && strncmp(line, "file=", 5) != 0 && strncmp(line, "copy=", 5) != 0) {
                    strncat(kept, line, (size_t)(next - line));
                }
            }
            return sc_disk_write(kCardFile, card, sizeof(card)) && sc_disk_write("U/resume_G8ME01.gci", resume, sizeof(resume)) &&
                           sc_disk_write("U/resume_G8ME01.txt", kept, strlen(kept)) && sc_disk_write(kSeen, "", 0)
                       ? SC_DONE
                       : SC_NOT;
        }
        case A_BRANCH: {
            static unsigned char card[GCI_BYTES];
            int k;
            if (sRunning || sc_disk_read(kCardFile, card, sizeof(card)) != (int)sizeof(card)) {
                return SC_NOT;
            }
            for (k = 0; k < 2; k++) {
                enum { FLAG = SC_FLAGS_4, SUM = 0x3FF8 };
                unsigned char* save = card + 0x40 + PORT_CARD_META_SIZE + (arg + k * 4) * SLOT_IMAGE;
                unsigned char* flags = save + 8 + 0x178 + FLAG / 32 * 4 + 3 - FLAG % 32 / 8;
                unsigned char* count = save + 8 + 0x11F0;
                unsigned sum = (unsigned)save[SUM] << 24 | save[SUM + 1] << 16 | save[SUM + 2] << 8 | save[SUM + 3];
                char* block = (char*)save + PORT_CARD_EXTRA_AT;
                int i;
                if (sum == 0 || *flags & 1 << FLAG % 8) { /* (no save there) */
                    return SC_NOT;
                }
                for (i = 0; i + 6 < (int)PORT_CARD_EXTRA_SIZE; i++) {
                    if (memcmp(block + i, "\nfrom=", 6) == 0) {
                        block[i + 1] = 'x'; /* (what it went on from is another line of saves) */
                    }
                }
                *flags |= 1 << FLAG % 8;
                sum += 1u << FLAG % 8;
                for (i = 0; i < 4; i++) {
                    sum -= count[i];
                    count[i] = 0;
                }
                for (i = 0; i < 4; i++) {
                    save[SUM + i] = (unsigned char)(sum >> (24 - i * 8));
                    save[SUM + 4 + i] = (unsigned char)(~sum >> (24 - i * 8));
                }
            }
            return sc_disk_write(kCardFile, card, sizeof(card)) ? SC_DONE : SC_NOT;
        }
        case A_UNNAMED: {
            static unsigned char card[GCI_BYTES];
            static const char kOwners[] = "U/Save files/USA/record_owners.txt";
            char line[16], *at;
            if (sRunning || sc_disk_read(kCardFile, card, sizeof(card)) != (int)sizeof(card)) {
                return SC_NOT;
            }
            memset(card + 0x40 + PORT_CARD_META_SIZE + arg * SLOT_IMAGE + PORT_CARD_EXTRA_AT, 0, PORT_CARD_EXTRA_SIZE);
            memset(card + 0x40 + PORT_CARD_META_SIZE + (arg + 4) * SLOT_IMAGE + PORT_CARD_EXTRA_AT, 0, PORT_CARD_EXTRA_SIZE);
            memset(image, 0, sizeof(image));
            snprintf(line, sizeof(line), "file%d=", arg + 1);
            if (sc_disk_read(kOwners, image, sizeof(image) - 1) > 0 && (at = strstr((char*)image, line)) != NULL) {
                at += strlen(line);
                memmove(at, at + strcspn(at, "\n"), strlen(at + strcspn(at, "\n")) + 1);
                sc_disk_write(kOwners, image, strlen((char*)image));
            }
            return sc_disk_write(kCardFile, card, sizeof(card)) ? SC_DONE : SC_NOT;
        }
        case A_NEW:
            if (!fileSelect(1)) {
                return SC_NOT;
            }
            if (!(slotFlags(arg) & CARD_SAVE_FLAG_EMPTY)) {
                cardErase(arg);
                cardWait();
            }
            sc_load_new(arg);
            /* (loaded again, that save starts with the prologue: its kind 23. Never in the last file's room) */
            snprintf(gp->currentMapName, sizeof(gp->currentMapName), "aaa_00");
            cardWrite(gp->saveSlot);
            cardWait();
            seqSetSeq(SEQ_MAP_CHANGE, "aaa_00", "prologue");
            return playing();
        case A_LOAD:
            if (!fileSelect(0) || !hasSave(arg & 3)) {
                return SC_NOT;
            }
            if (arg / 4 == 1) {
                portReplayRecordBegin();
            }
            sRoomOpen = arg / 4 == 2;
            sc_load_continue(arg & 3);
            arg = playing();
            if (portReplayRecording()) {
                portReplayRecordEnd();
                frames(2);
            }
            sRoomOpen = 0;
            return arg;
        case A_TITLE:
            if (!sRunning || sSeq != SEQ_GAME) {
                return SC_NOT;
            }
            backToTitle();
            return SC_DONE;
        case A_OPENING:
            if (!sRunning || sSeq != SEQ_TITLE) {
                return SC_NOT;
            }
            seqSetSeq(SEQ_MAP_CHANGE, "dmo_00", NULL);
            playing();
            frames(120);
            backToTitle();
            return SC_DONE;
        case A_PLAY: {
            PouchData* p;
            if (!inField()) {
                return SC_NOT;
            }
            p = pouchGetPtr();
            if (portModeLending() != 0) {
                p->coins += 5; /* (the run's own) */
                if (portModeLending() & PORT_LEND_WORDS) {
                    swSet(SC_FLAG(39)); /* (the last of the marks: play's own go 0, 1, 2 ...) */
                }
                frames(35);
                return SC_DONE;
            }
            swSet(SC_FLAG(arg));
            give(BADGE_MIN + arg);
            pouchAddCoin(3);
            if (!portChapterActive()) { /* (no mode starts in a chapter played again) */
                sPayMark = portFilePayMark(0); /* (a one-time reward that the device counts: port/file_pay.h) */
            }
            if (p->starPieceCount > 0) {
                p->starPieceCount--;
            }
            portAchievementCounterBit("savecheck", arg);
            portStatsEnemyDefeated(1 + arg); /* (written with the next ten seconds' stats) */
#ifndef SC_OLDER
            {
                char mark[16];
                snprintf(mark, sizeof(mark), "mark%d", arg);
                portTlogCountKey("sb:", mark);
            }
#endif
            portInnChatHeard(arg, 1); /* (the file's own list: gameplus2_pc.c) */
            sShop.special_table[arg % sizeof(sShop.special_table)] += 1;
            snprintf(sField.deadInfo[0].mapName, sizeof(sField.deadInfo[0].mapName), "gor_01");
            sField.deadInfo[0].mask |= 1 << (arg % 31);
            frames(150);
            return SC_DONE;
        }
        case A_SCENE: {
#ifdef SC_OLDER
            return SC_NOT;
#else
            char mark[16];
            if (!inField() || portModeLending() != 0) {
                return SC_NOT;
            }
            snprintf(mark, sizeof(mark), "mark%d", arg);
            portSceneSeen(arg, 1); /* (the file's and the device's: gameplus2_pc.c, as the other two) */
            portTattleHeard(mark, 1);
            portFortuneRecord(mark);
            frames(150);
            return SC_DONE;
#endif
        }
        case A_SAVE:
            if (!inField()) {
                return SC_NOT;
            }
            cardWrite(gp->saveSlot);
            cardWait();
            frames(35);
            return SC_DONE;
        case A_ROOM: {
            static const char* const kRooms[] = {"gor_01", "gor_02"};
            if (!inField() || portModeLending() != 0) {
                return SC_NOT;
            }
            sc_set_clock(sc_now() + 6 * 60000);
            seqSetSeq(SEQ_MAP_CHANGE,
                      arg == 1 ? "aji_01" : arg == 2 ? "kpa_02" : arg == 3 ? "aji_16" : arg == 4 ? "rsh_02_a" : arg == 5 ? "muj_01" : kRooms[strcmp(gp->currentMapName, "gor_01") == 0], NULL);
            playing();
            if (arg == 4 || arg == 5) {
                walkInside();
                sc_set_clock(sc_now() + 6 * 60000);
                frames(3700);
            }
            cardWait();
            frames(35);
            return SC_DONE;
        }
        case A_WAIT:
            if (!inField()) {
                return SC_NOT;
            }
            if (arg == 1) {
                int* on = portSettingsFind("quick_resume");
                if (on == NULL || *on == 0) {
                    return SC_NOT;
                }
                *on = 0;
                portSettingsSave();
                portPracticeTaint();
                frames(35);
                return SC_DONE;
            }
            frames(3700);
            return SC_DONE;
        case A_QUIT: /* quit_aurora.c */
            portResumeFlush();
            portRecordOwedNow();
            portSettingsSaveIfChanged();
            return SC_DONE;
        case A_RESTART: { /* restart.cpp's keepPlay and restartNow, with quick resume's save (with its setting off too) */
            char next[1100];
            FILE* f;
            int slot = 3;
            if (!inField() || (!portResumeHave() && !portResumeWriteNow())) {
                return SC_NOT;
            }
            portResumeFlush();
            portResumePath(path, sizeof(path), PORT_GAME_ID, 1);
            if ((f = fopen(path, "r")) != NULL) {
                const int c = fgetc(f);
                slot = c >= '0' && c <= '3' ? c - '0' : 3;
                fclose(f);
            }
            portResumePath(path, sizeof(path), PORT_GAME_ID, 0);
            snprintf(next, sizeof(next), "%d%s", slot, path);
            portSettingsSave();
            return sc_disk_write(kNextStart, next, strlen(next)) ? SC_DONE : SC_NOT;
        }
        case A_LOST: { /* gpu_lost.cpp's act and restart.cpp's portRestartAfterLoss */
            char next[1100];
            int slot = 3, i;
            if (arg != 0) {
                FILE* f;
                if (arg == 1) {
                    portResumePath(path, sizeof(path), PORT_GAME_ID, 1);
                } else {
                    portCrashSafePath(path, sizeof(path), PORT_GAME_ID, 0, 1);
                }
                if (sRunning || (f = fopen(path, "r")) == NULL) {
                    return SC_NOT;
                }
                slot = fgetc(f) - '0';
                fclose(f);
                if (arg == 1) {
                    portResumePath(path, sizeof(path), PORT_GAME_ID, 0);
                } else {
                    portCrashSafePath(path, sizeof(path), PORT_GAME_ID, 0, 0);
                }
                if (slot < 0 || slot > 3 || portPathKind(path) != 1 || (arg == 1 && portResumeCardChanged(PORT_GAME_ID, &i))) {
                    return SC_NOT;
                }
                portWarpRequestResume(path, slot);
                startFrames(1);
                for (i = 0; i < 60 && sSeq != SEQ_MAP_CHANGE; i++) { /* (he hasn't the controls yet) */
                    frame();
                }
                if (sSeq != SEQ_MAP_CHANGE) {
                    return SC_NOT;
                }
            } else if (!inField()) {
                return SC_NOT;
            }
            next[0] = '\0';
            if (portResumeKeepNow()) {
                FILE* f;
                portResumePath(path, sizeof(path), PORT_GAME_ID, 1);
                if ((f = fopen(path, "r")) != NULL) {
                    const int c = fgetc(f);
                    slot = c >= '0' && c <= '3' ? c - '0' : 3;
                    fclose(f);
                }
                portResumePath(path, sizeof(path), PORT_GAME_ID, 0);
                snprintf(next, sizeof(next), "%d%s", slot, path);
            } else if (portResumeFrom(path, sizeof(path), &slot)) {
                snprintf(next, sizeof(next), "%c%s", slot >= 0 ? '0' + slot : '-', path);
            } /* (else the launcher) */
            portSettingsSave();
            return next[0] == '\0' || sc_disk_write(kNextStart, next, strlen(next)) ? SC_DONE : SC_NOT;
        }
        case A_PRACTICE:
            if (!inField()) {
                return SC_NOT;
            }
            if (arg == 1) {
                int* on = portSettingsFind("quick_resume");
                if (on == NULL || *on == 0) {
                    return SC_NOT;
                }
                *on = 0;
                portSettingsSave();
            } else {
                portPracticeTaint();
            }
            frames(35);
            return SC_DONE;
        case A_RESTART_KEEP: /* (restart.cpp ends the program once the card is idle, quick resume's save as it is) */
            if (!sRunning) {
                return SC_NOT;
            }
            sAgain = 0;
            sc_day_restart();
            if (!sAgain) {
                return SC_NOT;
            }
            sAgain = 0;
            portSettingsSave();
            return SC_DONE;
        case A_BACKGROUND: /* (settings_aurora.c's lifecycleWatch) */
            sc_app_event(0x103); /* SDL_EVENT_WILL_ENTER_BACKGROUND */
            sc_app_event(0x104); /* SDL_EVENT_DID_ENTER_BACKGROUND: then the phone ends it, without another word */
            return SC_DONE;
        case A_CHAPTER:
            if (!inField()) {
                return SC_NOT;
            }
            portChapterSetKit(arg);
            if (!portChapterStart(1, &why)) {
                return SC_NOT;
            }
            frames(5);
            if (!portChapterActive()) {
                return SC_NOT;
            }
            playing(); /* (its title card's room; the card goes on to the chapter's first) */
            seqSetSeq(SEQ_MAP_CHANGE, "hei_00", NULL);
            return playing();
        case A_CHAPTER_END:
        case A_CHAPTER_LEAVE:
            if (!inField() || !portChapterActive()) {
                return SC_NOT;
            }
            if (action == A_CHAPTER_END) {
                swByteSet(0, STORY_STG1_END_TO_STAGE_2);
            } else if (portModeLending() != 0 || !portModeLeave(&why)) {
                return SC_NOT; /* (the Start menu's row leaves what was begun last) */
            }
            frames(5);
            return playing();
        case A_COPY:
            if (!fileSelect(0) || !hasSave(arg / 4) || arg / 4 == arg % 4) {
                return SC_NOT;
            }
            cardCopy(arg / 4, arg % 4);
            cardWait();
            backToTitle();
            return SC_DONE;
        case A_ERASE:
            if (!fileSelect(0) || (slotFlags(arg) & CARD_SAVE_FLAG_EMPTY)) {
                return SC_NOT;
            }
            cardErase(arg);
            cardWait();
            backToTitle();
            return SC_DONE;
        case A_RESTORE: {
            static char names[4][96];
            if (!fileSelect(0) || portSavesBackupNames(names, 4) == 0 || !portSavesBackupSlot(names[0], arg, image) ||
                !portSavesBackUpNow() || !portCardRestoreImage(arg, image)) {
                return SC_NOT;
            }
            portResumeForget(PORT_GAME_ID, arg);
            cardWait();
            backToTitle();
            return SC_DONE;
        }
        case A_ADD:
            if (sRunning) {
                return SC_NOT;
            }
            sc_library_add();
            return SC_DONE;
        case A_PUT:
            return !sRunning && sc_library_put(arg / 4, arg % 4) ? SC_DONE : SC_NOT;
        case A_FILL: {
            int i;
            if (!inField() || portModeLending() != 0 || pouchGetEmptyKeepItemCnt() < arg) {
                return SC_NOT;
            }
            for (i = 0; i < arg; i++) {
                pouchAddKeepItem(0x90);
            }
            frames(35);
            return SC_DONE;
        }
        case A_SHARE: {
            int* on = portSettingsFind("shared_storage");
            if (on == NULL || *on == arg) {
                return SC_NOT;
            }
            *on = arg;
            portSettingsSave();
            if (sRunning) {
                frames(35);
            }
            return SC_DONE;
        }
        case A_LET_GO:
            if (!sRunning || sSeq != SEQ_TITLE) {
                return SC_NOT;
            }
            frames(60);
            return sSeq == SEQ_GAME || until(SEQ_GAME, 60) ? playing() : SC_DONE;
        case A_TITLE_AWAY: /* (title_menu_aurora.c: modesOpen, tempStart, tempEnd) */
            if (!sRunning || sSeq != SEQ_TITLE || arg > 1) {
                return SC_NOT;
            }
            if (arg == 1) {
                sTitleAway = 1;
                frames(120);
                sTitleAway = 0;
                return SC_DONE;
            }
            sTitleFile = 1;
            gp->flags |= GLOBAL_FLAG_SAVE_BLOCKS_OFF;
            seqSetSeq(SEQ_MAP_CHANGE, "gor_00", NULL);
            until(SEQ_GAME, 40);
            frames(120);
            sTitleFile = 0;
            if (strcmp(gp->currentMapName, "gor_00") != 0 || portFileInPlay()) {
                return SC_DONE; /* (his own save came in over it) */
            }
            backToTitle();
            gp->flags &= ~GLOBAL_FLAG_SAVE_BLOCKS_OFF;
            return SC_DONE;
        case A_BACKUP_ALL:
            return !sRunning && sc_backup_all() ? SC_DONE : SC_NOT;
        case A_RESTORE_ALL:
            return !sRunning && sc_restore_all() ? SC_DONE : SC_NOT;
        case A_COOP: {
            char said[256];
            static unsigned char card[GCI_BYTES];
            const int from = arg == 0 ? 1 : 0;
            if (sRunning || sc_disk_read(kCardFile, card, sizeof(card)) != (int)sizeof(card)) {
                return SC_NOT;
            }
            return portSaveFilesPutImage(card + 0x40 + PORT_CARD_META_SIZE + from * SLOT_IMAGE, arg, said,
                                         (int)sizeof(said))
                       ? SC_DONE
                       : SC_NOT;
        }
        case A_ROGUE:
            if (!inField() || portModeLending()) {
                return SC_NOT;
            }
            if (arg == 3) { /* (the map editor's Play: the hold at the level's own step of the story) */
                PortLevelRules rules = {"A level", "sc_level", 120, 0, 0, 0};
                if (portLevelRefusal() != NULL) {
                    return SC_NOT;
                }
                portLevelPlayBegin(&rules);
            } else if (!(arg == 0 ? portRogueStart(&why) : arg == 1 ? portPit1000Start(&why) : portPit1000Continue(&why))) {
                return SC_NOT;
            }
            frames(5);
            return portModeLending() ? playing() : SC_NOT;
        case A_ROGUE_LEAVE:
            if (!inField() || !runOn()) {
                return SC_NOT;
            }
            if (portRogueActive()) {
                portRogueStop();
            } else if (portPit1000Active()) {
                portPit1000Stop();
            } else {
                portLevelLeave();
            }
            frames(5);
            return playing();
        case A_ROGUE_LOSE:
            if (!inField() || !runOn()) {
                return SC_NOT;
            }
            seqSetSeq(SEQ_GAME_OVER, NULL, NULL);
            frames(30);
            backToTitle();
            return SC_DONE;
        case A_SET: {
            int* v = portSettingsFind("difficulty");
            if (v == NULL || *v == arg || sSeq == SEQ_LOAD) {
                return SC_NOT;
            }
            *v = arg;
            portSettingsSave();
            frames(2);
            return SC_DONE;
        }
        case A_DAY:
        case A_CONSOLE: {
            const int set = sSeq == SEQ_LOAD ? 0 : action == A_DAY ? sc_day(arg) : sc_console(arg);
            if (set == 0) {
                return SC_NOT;
            }
            frames(2);
            return set > 0 ? SC_DONE : SC_NOT; /* (refused, for a full disk or a file held) */
        }
        case A_PER_FILE: {
            int* v = portSettingsFind("settings_per_file");
            if (v == NULL || *v == arg || sSeq == SEQ_LOAD) {
                return SC_NOT;
            }
            *v = arg;
            portSettingsSave();
            frames(2);
            return SC_DONE;
        }
        case A_RACE: {
            static const int kThen[][2] = {{A_PLAY, 0}, {A_SAVE, 0}, {A_ROOM, 0}, {A_SET, 2}, {A_SAVE, 0}, {A_TITLE, 0}};
            static unsigned char card[GCI_BYTES], start[GCI_BYTES];
            const int slot = arg & 3;
            int i;
            /* (a race and a playback begin as the program starts: nothing played in this run before) */
            if (!sRunning || sSeq != SEQ_TITLE || !fresh ||
                sc_disk_read(kCardFile, card, sizeof(card)) != (int)sizeof(card)) {
                return SC_NOT;
            }
            memcpy(start, card, 0x40 + PORT_CARD_META_SIZE);
            memset(start + 0x40 + PORT_CARD_META_SIZE, 0, sizeof(start) - 0x40 - PORT_CARD_META_SIZE);
            memcpy(start + 0x40 + PORT_CARD_META_SIZE, card + 0x40 + PORT_CARD_META_SIZE + slot * SLOT_IMAGE, SLOT_IMAGE);
            if (!sc_disk_write(kRaceCard, card, sizeof(card)) || !sc_disk_write("U/replays/play/start.gci", start, sizeof(start))) {
                return SC_NOT;
            }
            portSettingsHoldSavesFor(PORT_HOLD_SAVES_REPLAY, 1);
            sCardFile = kRaceCard;
            portWarpRequestResume("U/replays/play/start.gci", slot);
            portReplayApartBegin(); /* (replay.cpp's beginPlayback) */
            sRacing = !(arg & 4);
            if (!sRacing) {
                portReplayPlayBegin(NULL, 0, NULL, 0);
            }
            frames(4);
            playing();
            for (i = 0; i < (int)(sizeof(kThen) / sizeof(kThen[0])); i++) {
                act(kThen[i][0], kThen[i][1]);
            }
            act(A_COPY, slot * 4 + (slot ^ 1));
            act(A_ERASE, slot);
            act(A_NEW, slot);
            act(A_SAVE, 0);
            return act(A_QUIT, 0);
        }
        case A_HZ:
            if (!inField()) {
                return SC_NOT;
            }
            gp->framerate = 50;
            sHz = 1;
            return SC_DONE;
        case A_GIVE:
            if (!inField() || portModeLending() != 0) {
                return SC_NOT;
            }
            give(arg);
            frames(2);
            return SC_DONE;
        case A_STORE:
            if (!inField() || portModeLending() != 0 || !pouchCheckItem((ItemType)arg) ||
                pouchGetEmptyKeepItemCnt() <= 0) {
                return SC_NOT;
            }
            pouchRemoveItem((ItemType)arg);
            pouchAddKeepItem((s16)arg);
            frames(35);
            return SC_DONE;
        case A_TAKE: {
            int i;
            if (!inField() || portModeLending() != 0 || pouchGetEmptyHaveItemCnt() <= 0) {
                return SC_NOT;
            }
            for (i = 0; i < MAX_STORED_ITEMS && pouchGetPtr()->storedItems[i] != arg; i++) {
            }
            if (i == MAX_STORED_ITEMS) {
                return SC_NOT;
            }
            pouchRemoveKeepItem(arg, i);
            give(arg);
            frames(35);
            return SC_DONE;
        }
        case A_FROM_TITLE: /* (title_menu_aurora.c tempStart; nothing online clears it) */
            if (!inField()) {
                return SC_NOT;
            }
            gp->flags |= GLOBAL_FLAG_SAVE_BLOCKS_OFF;
            return SC_DONE;
        case A_STORY:
            if (!inField() || gp->gsw0 != 0 || portChapterActive() || portModeLending() != 0) {
                return SC_NOT;
            }
            swByteSet(0, STORY_STG1_01_THE_FLIP_BRIDGE);
            seqSetSeq(SEQ_MAP_CHANGE, "hei_00", NULL);
            return playing();
        case A_FINISH:
            if (!inField() || gp->gsw0 >= STORY_STG9_02_RETURN_TO_ROGUEPORT || portChapterActive() ||
                portModeLending() != 0) {
                return SC_NOT;
            }
            swByteSet(0, STORY_STG9_02_RETURN_TO_ROGUEPORT);
            pouchGetPtr()->starPieceCount = 9;
            for (arg = 2975; arg < 3275; arg++) {
                swSet(arg); /* (chapter 5's flags: a finished file has the story's) */
            }
            if (gp->saveSlot == 0) {
                swByteSet(1856, 3); /* (a combined badge's two: badge_builder's words) */
                swByteSet(1857, 7);
            }
            give(ITEM_THUNDER_BOLT + gp->saveSlot);
            seqSetSeq(SEQ_MAP_CHANGE, "gor_01", NULL); /* (out of Mario's house, a special place) */
            return playing();
    }
    return SC_NOT;
}

SC_API int sc_do(int action, int arg) {
    if (setjmp(gScDead) != 0) {
        return SC_DIED;
    }
    return act(action, arg);
}

SC_API void sc_look(ScState* s) {
    int i;
    memset(s, 0, sizeof(*s));
    s->seq = sRunning ? sSeq : -1;
    if (!sRunning) {
        return;
    }
    s->saveSlot = gp->saveSlot;
    s->lastSlot = gp->lastSlot;
    s->chapter = portChapterActive();
    s->asked = sAsked || portWarpAsking(&i);
    s->again = sAgain;
    s->otherRun = inField() && sc_other_run(gp->saveSlot);
    s->borrows = portFileCopy() == 2;
    s->told = sTold;
    s->lending = portModeLending();
    {
        static unsigned char image[SLOT_IMAGE];
        s->lentImage = inField() && s->lending != 0 && (portCardLiveImage(image) || portCardSnapshot(image));
    }
    s->noBlocks = (gp->flags & GLOBAL_FLAG_SAVE_BLOCKS_OFF) != 0;
    s->pay = sPayMark != 0 ? portFilePayLook(0, sPayMark) : 0;
    sPayMark = s->pay == 1 ? sPayMark : 0; /* (as the record forgets it: in a save, or given back) */
    s->story = gp->gsw0;
    s->rooms = portAreaMapsVisited(&i);
    s->unshown = sUnshown;
    s->hardcore = portHardcoreActive();
    s->setting = portSettingsFind("difficulty") != NULL ? *portSettingsFind("difficulty") : -1;
    s->locked = portConsoleAccurate();
    s->rule = (sc_new_rule() != 0) | (gp->framerate == 50 && !sHz ? 2 : 0);
    snprintf(s->map, sizeof(s->map), "%s", gp->currentMapName);
    for (i = 0; i < 4; i++) {
        portCardSlotId(i, s->id[i], (int)sizeof(s->id[i]));
        s->card[i] = cardGetFilePtr() == NULL ? 0 : (slotFlags(i) & 2) ? 2 : (slotFlags(i) & 1) ? 0 : 1;
    }
}

/* the running game as a save would have it, with nothing changed by looking */
SC_API int sc_live(unsigned char* image) {
    if (!inField()) {
        return 0;
    }
    return portCardLiveImage(image);
}
