/* "Sync what matters" (port/include/port/statesync.h), layer 2: a shared
 * room's enemies and objects.
 *
 * In a room both players are in, one game owns the room's NPCs (enemies and
 * townsfolk) and map objects: the player who was there first, the host when
 * both came at once (statesync_pc.c, roomFrame). The owner sends what its NPCs
 * and objects are doing; the other game follows it instead of running its own
 * AI for them (their regular events stopped and frozen, as the game itself
 * freezes NPCs while a battle starts, npcdrv.c; given back when this game owns
 * the room again). Shared both ways, whoever owns the room:
 * - an enemy defeated in either game is defeated in the other: the game's own
 *   npcGroupDead, which runs its dead event and records the defeat;
 * - the room's defeats (FieldBattleData.deadInfo's mask: who stays gone), for
 *   every map, so a room the other player enters later has them too;
 * - an item picked up is gone from the other's room (the pouch's own sync
 *   gives it once: statesync_pc.c), a map object deleted (a brick broken) is
 *   deleted in the other.
 * NPCs the owner's game made at run time (a minion thrown, a spawner's) that
 * this game hasn't are made here as stand-ins of the same model, following the
 * owner's like the rest, and let go when the owner's are gone. In the owner's
 * game an enemy chases whichever player is nearest: while its own checks and
 * events run, Mario stands where that player is (portStateSyncNpcTarget*).
 * The per-type field lists (as sm64coopdx's sync objects declare theirs) are
 * in docs/STATE_SYNC.md. */
#include "driver/animdrv.h"
#include "driver/itemdrv.h"
#include "driver/mobjdrv.h"
#include "driver/npcdrv.h"
#include "driver/seqdrv.h"
#include "evt/evt_cmd.h"
#include "manager/evtmgr.h"
#include "mario/mario.h"
#include "mario/mariost.h"
#include "port/bg_write.h"
#include "port/players.h"
#include "port/statesync.h"
#include "port/npc_smooth.h"
#include "port/online_switch.h"
#include "port/seen_past.h"
#include "port/seen_touch.h"
#include "port/online_wire.h"
#include "party.h"
#include <math.h>
#include <stddef.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

ItemWork* portItemGetWork(void);      /* itemdrv.c */
MapObjectWork* portMobjGetWork(void); /* mobjdrv.c */
/* evt_mobj.c: an object's look as the other game's */
s32 portMobjUsedState(const MapObjectEntry* mobj);
void portMobjShowUsed(MapObjectEntry* mobj);
s32 portMobjIsSwitch(const MapObjectEntry* mobj);
s32 portMobjPressBlueSwitch(MapObjectEntry* mobj);

#define MAX_NPCS 64
#define MAX_MOBJS 64
#define MAX_ITEMS 64
#define NPC_SLOTS 256
#define NPC_EVERY 3
#define MOBJ_EVERY 15
#define NPC_LATER 4 /* the owner's lists waiting to be played out (below, R.later) */

/* An NPC's synced fields: where, which way, its pose, alive and shown */
typedef struct NpcSync {
    char name[32];
    float x, y, z, dir;
    char anim[32];
    uint32_t status; /* 1 dead, 2 hidden */
    char model[32];  /* its model (a stand-in made from it where the follower hasn't the NPC) */
} NpcSync;

#define PUPPETS 16

/* A map object's: where, shown, its type's state */
typedef struct MobjSync {
    char name[16];
    float x, y, z;
    int32_t flags; /* MOBJ_FLAG_HIDDEN | MOBJ_FLAG_INVISIBLE */
    int32_t state;
} MobjSync;

typedef struct ListHead {
    char map[16];
    uint32_t count;
} ListHead;

/* an item as this game's room had it, to make it again just so (itemMakeAgain) */
typedef struct ItemKept {
    uint16_t have; /* 1: the rest is set */
    uint16_t type;  /* ItemEntryType */
    uint16_t flags; /* ItemFlags (its collect flag's kind, no touch) */
    int32_t collect; /* ItemEntry.collectFlag as kept there (the save flag's own number) */
    EvtWord evt;     /* its pickup script (the room's own: good while this room is) */
    float x, y, z;   /* where it was first seen in this room (a pickup lifts it over the player's head first) */
} ItemKept;

/* what this game had last frame, to see what went */
typedef struct Seen {
    char name[32];
    int alive;
    int32_t id;
    float x, y, z;
    ItemKept item; /* (an item's) */
} Seen;

typedef struct DeadMsg {
    char map[16];
    char name[32];
    int32_t mask; /* that map's deadInfo mask */
} DeadMsg;

typedef struct GoneMsg {
    char map[16];
    char name[32];
    int32_t id;
    float x, y, z;
} GoneMsg;

/* the room's digest (SS_MSG_ROOM, "the room's digest" below): the owner's room as it is now */
#define SUM_EVERY 150     /* frames between two of the owner's */
#define ITEM_BASE_FRAMES 30 /* field frames into a room: its set-up's named items placed (the room's own) */
#define SUM_KIND_MAX 64   /* entries of one kind at most (more: that kind isn't compared) */
#define SUM_MAX (3 * SUM_KIND_MAX)
#define SUM_IN_A_ROW 400  /* frames: two digests further apart than this aren't "in a row" */
#define CAND_MAX 64
#define GONE_REC 32
#define LOST_SAID 16

enum { SUM_NPC = 1, SUM_MOBJ, SUM_ITEM };

typedef struct SumEntry {
    uint32_t hash; /* its name's (an item's with its id) */
    uint8_t kind;  /* SUM_* */
    uint8_t state; /* a map object's: 1 used (a chest opened, a block emptied) */
    uint8_t pad[2];
} SumEntry;

typedef struct RoomSum {
    ListHead h;    /* the map; count: the entries after it */
    int32_t mask;  /* the map's defeats record (FieldBattleData.deadInfo) */
    uint16_t n[3]; /* the entries of each kind */
    uint16_t full; /* by bit (1 << (kind - 1)): a kind with more than SUM_KIND_MAX, not compared */
} RoomSum;

/* what differs, waiting for the next digest to say it again (then it's a drift) */
enum { D_ENEMY_DEAD = 1, D_OBJ_GONE, D_OBJ_USED, D_OBJ_TELL, D_OBJ_LOST, D_ITEM_GONE, D_ITEM_TELL,
       D_ITEM_LOST, D_ITEM_BACK };
typedef struct Cand {
    uint32_t hash;
    uint8_t kind, what;
} Cand;

/* an object or a named item that went in this game, in this room: its word, to tell again */
typedef struct GoneRec {
    uint8_t kind; /* SUM_MOBJ, SUM_ITEM; 0 free */
    uint8_t told; /* told again this many times */
    /* 1: gone by this game's own doing (its player took it, its own event); 0: on the other game's word (taken
       there, or healed away here as not in the owner's room). Only this game's own is ever told again: one gone
       on the owner's word and back in the owner's room was made again there (a scene putting it back, a room
       making it anew), and telling the owner to lose it again broke the owner's room (69d_crump, aji_06: Peach's
       four potion bottles, put back on the shelf by the host's scene, deleted from the host's game by the
       guest's "told again"; kpa_03's meat the same). The owner's room is the room: made again here instead */
    uint8_t own;
    uint32_t hash;
    GoneMsg m;
    ItemKept item; /* (an item's, when this game had it: to make it again here, D_ITEM_BACK) */
} GoneRec;

static struct {
    char map[16];
    int following; /* this game follows the owner's NPCs now */
    uint8_t frozen[NPC_SLOTS]; /* NPCs frozen to follow, by slot, and the flags to give back */
    int32_t savedFlags[NPC_SLOTS];
    Seen npcSeen[NPC_SLOTS];
    Seen mobjSeen[MAX_MOBJS];
    int mobjSeenN;
    Seen itemSeen[MAX_ITEMS];
    int itemSeenN;
    int32_t deadMask0;
    char deadMap0[16];
    /* the owner's latest */
    NpcSync npc[MAX_NPCS];
    int npcN;
    unsigned npcAt; /* our frame when it came */
    MobjSync mobj[MAX_MOBJS];
    int mobjN, mobjNew;
    unsigned frame, applied;
    char puppet[PUPPETS][32]; /* the stand-ins made here for the owner's NPCs made at run time */
    int owner;                /* this game owns the room, with another player in it (the chase) */
    /* the room's digest */
    uint32_t known[NPC_SLOTS]; /* the name's hash of the NPC in that slot followed as one of the owner's (0 none) */
    /* the room's own named items (sumCheck): here ITEM_BASE_FRAMES field frames into the room (or at the first
       digest, if one comes first), or the owner's */
    uint32_t itemBase[MAX_ITEMS];
    int itemBaseN, itemBaseSet, itemBaseFrames;
    int reload; /* a map change seen: the room is a new one even when its name is the same (ssRoomFrame) */
    RoomSum sum;               /* the owner's latest */
    SumEntry sumE[SUM_MAX];
    int sumNew;
    Cand prev[CAND_MAX]; /* what differed at the last one */
    int prevN, prevOk;
    int32_t prevTheirs, prevMine; /* the defeats recorded only there, only here */
    unsigned prevAt;
    GoneRec gone[GONE_REC];
    int goneNext;
    uint32_t lostSaid[LOST_SAID];
    int lostSaidN;
    unsigned drifts, healed, unhealed; /* (the session's: kept from room to room) */
    /* a co-op guest: the host's room as it was when this game came into it (stateAskFrame) */
    int stateHave;               /* taken (or no answer: the digests alone) */
    uint32_t stateId;            /* this asking's (0 not asked yet) */
    unsigned long long stateAt, stateSince; /* asked last, asked first */
    /* a room on the relay: the owner's lists that came together in one of its batches (it makes one every 3
       frames; a batch may hold two or more), played out one per NPC_EVERY frames as they were made, so the
       NPCs move as smoothly as in the owner's game (taken at once, only the newest showed: a step a batch) */
    NpcSync later[NPC_LATER][MAX_NPCS];
    int laterN[NPC_LATER];
    int laterHead, laterCount;
    uint32_t npcMs, laterMs[NPC_LATER]; /* when those lists were made, by the owner's clock (0 not known) */
    ListTail npcTail, mobjTail; /* the owner's word after its newest lists (parts 0: it said none) */
    int smooth;                 /* the owner's lists say when they were made: its NPCs drawn between them (N, below) */
    PortNpcPose held[NPC_SLOTS]; /* by slot: its pose stopped here (its walk, no list coming) */
    PortNpcKeep keep;            /* the owner's link down for a moment */
} R;

/* the owner's NPCs drawn between its lists (port/npc_smooth.h; the part PORT_ONL_NPC). Kept from room to room: what
   was sent before stays known as old. R.npc is still the newest whole list, for who is there and alive */
static struct {
    PortNpcSmooth s;
    int began;
    int owner;
    uint32_t session;
    uint32_t number;    /* the newest list's, counted on past the wire's 16 bits */
    uint32_t dropped;   /* (said in the log so far) */
    unsigned long long framedMs;
    /* a list in parts, put together */
    NpcSync list[MAX_NPCS];
    int n;
    uint32_t joining, got, taken;
    int hasTaken;
} N;
_Static_assert(sizeof(PortNpcPlace) == sizeof(NpcSync) && offsetof(PortNpcPlace, x) == offsetof(NpcSync, x) &&
                   offsetof(PortNpcPlace, anim) == offsetof(NpcSync, anim) &&
                   offsetof(PortNpcPlace, status) == offsetof(NpcSync, status) &&
                   offsetof(PortNpcPlace, model) == offsetof(NpcSync, model),
               "one entry, two names");

/* the owner's: the lists it sent last (a room on the relay: one the same as the last isn't sent again for a
   while; by address nothing is counted, every one goes) */
static struct {
    uint8_t npcs[sizeof(ListHead) + MAX_NPCS * sizeof(NpcSync)];
    size_t npcsLen;
    unsigned npcsAt;
    uint8_t mobjs[sizeof(ListHead) + MAX_MOBJS * sizeof(MobjSync)];
    size_t mobjsLen;
    unsigned mobjsAt;
} sSent;

/* a list the same as the one before, sent again after this many frames at most (the follower lets a list go
   after 60 frames; a player newly linked or newly here has one by then) */
#define NPC_SAME_EVERY 20
#define MOBJ_SAME_EVERY 120

static void npcsLater(void);
static unsigned long long sFrameMs; /* when the last ssRoomFrame was */

/* the owner's word after a list's last entry (port/online_wire.h ListTail): when it was made and its number. Only with
   the part on; "the same as the last" is judged without it. The list's length with it */
static size_t tailOut(uint8_t* buf, size_t len, uint16_t* number) {
    ListTail t;
    if (!(ssNetAbilOwn() & SS_ABIL_PARTS)) {
        return len;
    }
    memset(&t, 0, sizeof(t));
    t.ms = (uint32_t)ssNetMs();
    t.list = ++*number;
    t.parts = 1;
    memcpy(buf + len, &t, sizeof(t));
    return len + sizeof(t);
}

/* the NPC list in buf (n entries, room for a ListTail after them) out: to each player whole, or by the direct way, where
   a long one is several packets and one of them lost would lose it all, in parts of a packet each. A guest owns the
   room: the host passes its lists on to every game there, so in parts only when they all take them */
#define NPC_PART 9
static void npcsOut(uint8_t* buf, int n) {
    static uint8_t sPart[sizeof(ListHead) + NPC_PART * sizeof(NpcSync) + sizeof(ListTail)];
    static uint16_t sNumber;
    const unsigned long long now = ssNetMs();
    const uint8_t* e = buf + sizeof(ListHead);
    const size_t whole = sizeof(ListHead) + (size_t)n * sizeof(NpcSync);
    ListTail t;
    int p;
    memset(&t, 0, sizeof(t));
    /* (where the NPCs are is the last frame's end. A co-op host says where Mario is at each frame's end, so its lists
       are of then too; else Mario's place is taken where this is, by the clock now) */
    t.ms = (uint32_t)(portStateSyncCoopHost() && sFrameMs != 0 && now - sFrameMs < 100 ? sFrameMs : now);
    t.list = ++sNumber;
    t.parts = 1;
    memcpy(buf + whole, &t, sizeof(t));
    for (p = 1; p <= SS_PLAYERS; p++) {
        ListHead h;
        int k;
        if (p == ssNetMe() || (!ssNetIsHost() && p != 1)) {
            continue;
        }
        if (n <= NPC_PART || !ssNetDirect(p) || !((ssNetIsHost() ? ssNetAbil(p) : ssRoomAbil()) & SS_ABIL_PARTS)) {
            ssNetSendTo(p, SS_MSG_NPCS, buf, whole + sizeof(t));
            continue;
        }
        memcpy(&h, buf, sizeof(h));
        t.parts = (uint8_t)((n + NPC_PART - 1) / NPC_PART);
        for (k = 0; k < t.parts; k++) {
            const int c = n - k * NPC_PART < NPC_PART ? n - k * NPC_PART : NPC_PART;
            const size_t len = (size_t)c * sizeof(NpcSync);
            h.count = (uint32_t)c;
            t.part = (uint8_t)k;
            memcpy(sPart, &h, sizeof(h));
            memcpy(sPart + sizeof(h), e + (size_t)k * NPC_PART * sizeof(NpcSync), len);
            memcpy(sPart + sizeof(h) + len, &t, sizeof(t));
            ssNetSendTo(p, SS_MSG_NPCS, sPart, sizeof(h) + len + sizeof(t));
        }
    }
}

/* that word as it came after `at` bytes: 1 the list is a whole one (also with no word: an older game's), 0 one in
   parts (parts: an NPC list's are put together, npcsSmooth) or a word that makes no sense */
static int tailIn(ListTail* t, const uint8_t* p, size_t n, size_t at, int parts) {
    memset(t, 0, sizeof(*t));
    if (n < at + sizeof(*t)) {
        return 1;
    }
    memcpy(t, p + at, sizeof(*t));
    return parts ? t->parts >= 1 && t->parts <= SS_LIST_PARTS && t->part < t->parts : t->parts == 1 && t->part == 0;
}

/* the part on in this game (as the session began with it) */
static int smoothOn(void) {
    return (ssNetAbilOwn() & SS_ABIL_PARTS) != 0;
}

/* the owner's NPC list to send now, the part on: when it changed, once or twice more just after (it stopped here), and
   every NPC_SAME_EVERY frames */
static int npcsDue(const uint8_t* buf, size_t len) {
    static PortNpcSend sSend;
    const int changed = len != sSent.npcsLen || memcmp(sSent.npcs, buf, len) != 0;
    int p, loses = 0;
    for (p = 1; p <= SS_PLAYERS; p++) {
        loses |= p != ssNetMe() && ssNetDirect(p);
    }
    if (!portNpcSendDue(&sSend, changed, R.frame - sSent.npcsAt, NPC_SAME_EVERY, loses ? 2 : 1)) {
        return 0;
    }
    memcpy(sSent.npcs, buf, len);
    sSent.npcsLen = len;
    sSent.npcsAt = R.frame;
    return 1;
}

/* the list in buf (len bytes) to send now: 1, or 0 when it's the one sent last and that went lately */
static int listChanged(uint8_t* last, size_t* lastLen, unsigned* lastAt, const uint8_t* buf, size_t len,
                       unsigned every) {
    if (ssNetRoom() && len == *lastLen && R.frame - *lastAt < every && !memcmp(last, buf, len)) {
        return 0;
    }
    memcpy(last, buf, len);
    *lastLen = len;
    *lastAt = R.frame;
    return 1;
}
static void goneFrame(void);
static void laterFrame(void);
static void laterForget(void);
static int32_t sLaterMask;

/* an NPC's name for the logs: the game's are Shift-JIS, shown as hex */
static const char* safe(const char* name) {
    static char out[4][72];
    static int k;
    char* o = out[k = (k + 1) % 4];
    size_t n = 0;
    for (; *name && n + 3 < sizeof(out[0]); name++) {
        const unsigned char c = (unsigned char)*name;
        if (c >= 0x20 && c < 0x7F) {
            o[n++] = (char)c;
        } else {
            n += (size_t)snprintf(o + n, sizeof(out[0]) - n, "%02X", c);
        }
    }
    o[n] = 0;
    return o;
}

static int sameMap(const char* m) {
    return gp != NULL && !strncmp(m, gp->currentMapName, 16);
}

/* ... and its sender's floor this player's: the Pit's are all of a few maps (ssFloorApart) */
static int sameRoom(const char* m, int floor) {
    return sameMap(m) && !ssFloorApart(floor);
}

/* a received number fit to use: finite and within any map (a huge one would spin the game's angle loops) */
static int sane(float v) {
    return isfinite(v) && fabsf(v) < 1e6f;
}

/* a received model name fit to load: a file of a/ by its name alone (no path, not a texture's "name-") */
static int modelNameOk(const char* m) {
    const size_t n = strlen(m);
    return n > 0 && strpbrk(m, "/\\:") == NULL && strstr(m, "..") == NULL && m[n - 1] != '-';
}

static NpcWork* npcs(void) {
    return gp != NULL && !gp->inBattle ? npcGetWorkPtr() : NULL;
}

/* ---- following the owner's NPCs ---- */

static void freeze(int slot, NpcEntry* npc) {
    if (R.frozen[slot]) {
        return;
    }
    R.frozen[slot] = 1;
    R.savedFlags[slot] = npc->flags & (NPC_FLAG_MOVE_ANIM | NPC_FLAG_NO_FIND_EVENTS);
    npc->flags &= ~NPC_FLAG_MOVE_ANIM;
    npc->flags |= NPC_FLAG_NO_FIND_EVENTS;
    npc->jumpFlags |= NPC_STATUS_FROZEN;
    if (npc->regularEvtId) {
        evtStopID(npc->regularEvtId);
    }
}

/* its pose stopped where it is (it was on its way as the lists ended: never running in place), or going on */
static void poseHold(int slot, NpcEntry* npc, int hold) {
    float frame;
    if ((!hold && !R.held[slot].held) || npc->poseId < 0) {
        R.held[slot].held = 0;
        return;
    }
    frame = portNpcPoseFrame(&R.held[slot], hold, animPoseGetAnimPosePtr(npc->poseId)->rawFrame);
    if (frame >= 0.0f) {
        animPoseSetLocalTime(npc->poseId, frame);
    }
}

/* each field frame: the stopped ones stay so, lists or none */
static void posesHeld(void) {
    NpcWork* w = npcs();
    int i;
    for (i = 0; w != NULL && i < w->total && i < NPC_SLOTS; i++) {
        if (R.held[i].held && (w->entries[i].flags & NPC_FLAG_USED)) {
            poseHold(i, &w->entries[i], 1);
        }
    }
}

int portStateSyncNpcFollowed(const NpcEntry* npc) {
    NpcWork* w = npcs();
    int slot;
    if (w == NULL || npc == NULL || npc < w->entries || npc >= w->entries + w->total) {
        return 0;
    }
    slot = (int)(npc - w->entries);
    return slot < NPC_SLOTS && R.frozen[slot] && R.following;
}

static void thaw(int slot, NpcEntry* npc) {
    if (!R.frozen[slot]) {
        return;
    }
    R.frozen[slot] = 0;
    if (npc->flags & NPC_FLAG_USED) {
        poseHold(slot, npc, 0);
    }
    R.held[slot].held = 0;
    if ((npc->flags & NPC_FLAG_USED) && !(npc->jumpFlags & NPC_STATUS_DEAD)) {
        npc->flags = (npc->flags & ~(NPC_FLAG_MOVE_ANIM | NPC_FLAG_NO_FIND_EVENTS)) | R.savedFlags[slot];
        npc->jumpFlags &= ~NPC_STATUS_FROZEN;
        if (npc->regularEvtId) {
            evtStartID(npc->regularEvtId);
        }
    }
}

/* A slot's follow state belongs to the NPC that was in it. An NPC gone (defeated, deleted) leaves its slot free
   and npcEntry hands it to the next one made: a stand-in for the owner's same enemy come back. Its thaw (its
   defeat told by the other game) then gave it the gone NPC's walk-animation flag, and a stand-in has no tribe:
   npcMain read tribe->runStartSpeed through NULL (both guests crashed at once, the online soak's seed 303). */
static void forgetSlot(const NpcEntry* npc) {
    NpcWork* w = npcs();
    int slot;
    if (w == NULL || npc < w->entries || npc >= w->entries + w->total) {
        return;
    }
    slot = (int)(npc - w->entries);
    if (slot < NPC_SLOTS) {
        R.frozen[slot] = 0;
        R.held[slot].held = 0;
        R.savedFlags[slot] = 0;
    }
}

/* each field frame: the slots whose NPC is gone forget it (forgetSlot) */
static void forgetFreedSlots(void) {
    NpcWork* w = npcs();
    int i;
    for (i = 0; w != NULL && i < w->total && i < NPC_SLOTS; i++) {
        if (R.frozen[i] && !(w->entries[i].flags & NPC_FLAG_USED)) {
            R.frozen[i] = 0;
            R.held[i].held = 0;
            R.savedFlags[i] = 0;
        }
    }
}

/* ---- stand-ins for the owner's NPCs made at run time ---- */

static int isPuppet(const char* name) {
    int i;
    for (i = 0; i < PUPPETS; i++) {
        if (R.puppet[i][0] && !strcmp(R.puppet[i], name)) {
            return i;
        }
    }
    return -1;
}

static void puppetGone(int i) {
    NpcEntry* npc = npcNameToPtr_NoAssert(R.puppet[i]);
    if (npc != NULL) {
        npcDelete(npc);
    }
    ssLog("room: stand-in %s let go", safe(R.puppet[i]));
    R.puppet[i][0] = '\0';
}

static void puppetsAllGone(void) {
    int i;
    for (i = 0; i < PUPPETS; i++) {
        if (R.puppet[i][0]) {
            puppetGone(i);
        }
    }
}

/* the field's NPC slots not in use: npcEntry takes the first free one and has no check of its own (the
   game never fills them), so a stand-in is only made with PUPPET_SPARE of them left for the room's own */
#define PUPPET_SPARE 8
static int freeNpcSlots(void) {
    NpcWork* w = npcs();
    int i, n = 0;
    if (w == NULL) {
        return 0;
    }
    for (i = 0; i < w->total; i++) {
        n += !(w->entries[i].flags & NPC_FLAG_USED);
    }
    return n;
}

/* the owner's NPCs as they're to be here this frame: between its lists, or its newest one's (R.npc) */
typedef struct NpcNow {
    const char *name, *anim, *model;
    float x, y, z, dir;
    int shown; /* (one not there yet at the moment drawn: 0) */
    int hidden, paused;
} NpcNow;

static int npcsNow(void) {
    return R.smooth ? PORT_NPC_SLOTS : R.npcN;
}

/* the i-th (of npcsNow()): 0 none, or dead there (SS_R_NPC_DEAD does the defeat) */
static int npcNow(int i, NpcNow* o) {
    memset(o, 0, sizeof(*o));
    if (R.smooth) {
        const PortNpcDraw* d = &N.s.draw[i];
        if (d->state != PORT_NPC_SHOWN && d->state != PORT_NPC_WAIT) {
            return 0;
        }
        o->name = d->name, o->anim = d->anim, o->model = d->model;
        o->x = d->x, o->y = d->y, o->z = d->z, o->dir = d->dir;
        o->shown = d->state == PORT_NPC_SHOWN;
        o->hidden = d->hidden;
        o->paused = d->paused;
    } else {
        const NpcSync* s = &R.npc[i];
        if (s->status & 1) {
            return 0;
        }
        o->name = s->name, o->anim = s->anim, o->model = s->model;
        o->x = s->x, o->y = s->y, o->z = s->z, o->dir = s->dir;
        o->shown = 1;
        o->hidden = (s->status & 2) != 0;
    }
    return 1;
}

static int npcNowOf(const char* name, NpcNow* o) {
    int k;
    for (k = 0; k < npcsNow(); k++) {
        if (npcNow(k, o) && !strcmp(o->name, name)) {
            return 1;
        }
    }
    return 0;
}

/* the one an NPC here follows. By the newest list: the first of its name, dead there or not (as before 0.7.1) */
static int npcFollows(const char* name, NpcNow* o) {
    int k;
    for (k = 0; !R.smooth && k < R.npcN; k++) {
        if (!strcmp(R.npc[k].name, name)) {
            return npcNow(k, o);
        }
    }
    return R.smooth && npcNowOf(name, o);
}

static void puppets(void) {
    int i, k;
    /* the owner's no longer: let go */
    for (i = 0; i < PUPPETS; i++) {
        NpcNow o;
        if (R.puppet[i][0] && !npcNowOf(R.puppet[i], &o)) {
            puppetGone(i);
        }
    }
    /* the owner's not here: a stand-in (once its model has loaded) */
    for (k = 0; k < npcsNow(); k++) {
        NpcNow now;
        const NpcNow* s = &now;
        NpcEntry* npc;
        if (!npcNow(k, &now) || !s->shown || s->name[0] == '\0' || s->model[0] == '\0' || npcNameToPtr_NoAssert(s->name) != NULL) {
            continue;
        }
        for (i = 0; i < PUPPETS && R.puppet[i][0]; i++) {
        }
        if (i == PUPPETS || freeNpcSlots() < PUPPET_SPARE || !animGroupBaseAsync(s->model, 0, NULL)) {
            continue; /* (no room for more, or loading: the next frame) */
        }
        npcEntry(s->name, s->model);
        npc = npcNameToPtr_NoAssert(s->name);
        if (npc == NULL) {
            continue;
        }
        forgetSlot(npc); /* (a slot an NPC frozen to follow had: none of its state is this stand-in's) */
        npc->flags |= NPC_FLAG_INTANGIBLE | NPC_FLAG_NO_FIND_EVENTS;
        npc->position.x = s->x;
        npc->position.y = s->y;
        npc->position.z = s->z;
        snprintf(R.puppet[i], sizeof(R.puppet[i]), "%s", s->name);
        ssLog("room: the owner's %s (made there) stood in here as %s", safe(s->name), s->model);
    }
}

static void thawAll(void) {
    NpcWork* w = npcs();
    int i;
    puppetsAllGone();
    if (w != NULL) {
        for (i = 0; i < w->total && i < NPC_SLOTS; i++) {
            thaw(i, &w->entries[i]);
        }
    }
    memset(R.frozen, 0, sizeof(R.frozen));
    memset(R.held, 0, sizeof(R.held));
    if (R.following) {
        ssLog("room: this game runs %s's NPCs again", R.map);
    }
    R.following = 0;
}

static uint32_t nameHash(const char* s, int32_t extra); /* (the room's digest, below) */
static void npcsTake(const NpcSync* list, int n, uint32_t ms);

/* no pose stopped any more (an event of this player's own has the NPCs now) */
static void posesGoOn(void) {
    NpcWork* w = npcs();
    int i;
    for (i = 0; w != NULL && i < w->total && i < NPC_SLOTS; i++) {
        if (R.held[i].held && (w->entries[i].flags & NPC_FLAG_USED)) {
            poseHold(i, &w->entries[i], 0);
        }
    }
}

static int npcsOwnNow(void) {
    return !marioChkKey() && !ssScenePulled() && !portStateSyncCoopGuest();
}

static void follow(void) {
    NpcWork* w = npcs();
    int i, n = 0;
    if (w == NULL || npcsOwnNow()) {
        return; /* (this player in an event of its own, talking or a scene: the NPCs are its own meanwhile;
                   held for the other's scene, they're the other's. A co-op guest's Mario's keys are always off
                   (Mario is the host's) and its talks and scenes are the host's: it always follows, so the
                   enemies its own character walks to, touches and hammers are where the host's game has them) */
    }
    for (i = 0; i < w->total && i < NPC_SLOTS; i++) {
        NpcEntry* npc = &w->entries[i];
        NpcNow now;
        const NpcNow* s = &now;
        if (!(npc->flags & NPC_FLAG_USED) || !(npc->flags & NPC_FLAG_ACTIVE) || (npc->jumpFlags & NPC_STATUS_DEAD)) {
            continue; /* (dying: its own dead event) */
        }
        if (!npcFollows(npc->description, &now)) {
            continue; /* not the owner's (made here only), or dead there (SS_R_NPC_DEAD does it) */
        }
        freeze(i, npc);
        R.known[i] = nameHash(npc->description, 0); /* (one of the owner's: the room's digest) */
        if (npc->regularEvtId) {
            EventEntry* e = evtGetPtrID(npc->regularEvtId);
            if (e != NULL && !(e->flags & EVENT_STOPPED)) {
                evtStopID(npc->regularEvtId); /* (an interrupt's new event) */
            }
        }
        if (!s->shown) {
            npc->flags |= NPC_FLAG_HIDDEN; /* (come into the owner's room a moment after the one drawn) */
            continue;
        }
        poseHold(i, npc, s->paused);
        npc->prevPosition = npc->position;
        npc->position.x = s->x;
        npc->position.y = s->y;
        npc->position.z = s->z;
        npc->direction = s->dir;
        if (s->anim[0] && strcmp(npc->currentAnim, s->anim) != 0) {
            snprintf(npc->currentAnim, sizeof(npc->currentAnim), "%s", s->anim);
            if (npc->poseId >= 0) {
                animPoseSetAnim(npc->poseId, npc->currentAnim, 0);
                R.held[i].frame = 0.0f; /* (stopped already: the new one at its start) */
            }
        }
        if (s->hidden) {
            npc->flags |= NPC_FLAG_HIDDEN;
        } else {
            npc->flags &= ~NPC_FLAG_HIDDEN;
        }
        n++;
        R.applied++;
    }
    if (!R.following) {
        ssLog("room: following the other game's NPCs in %s (%d of theirs, %d here)", R.map, R.npcN, n);
    }
    R.following = 1;
}

/* ---- the owner's NPCs between its lists ---- */

/* port/npc_smooth.h PortNpcClear: the way from from[] to to[] in this game's room, and the floor at its end. A look at
   the walls as npcHitCheckSide's lowest, along the way itself (up a slope the slope is no wall) */
static int npcClear(void* user, const char* name, const float from[3], float to[3]) {
    const NpcEntry* npc = npcNameToPtr_NoAssert(name);
    const float dx = to[0] - from[0], dy = to[1] - from[1], dz = to[2] - from[2];
    const float len = sqrtf(dx * dx + dy * dy + dz * dz);
    f32 hx, hy, hz, dist, nx, ny, nz;
    float half, up;
    int ok = 1;
    (void)user;
    if (npc == NULL) {
        return 1; /* (its stand-in isn't made yet) */
    }
    half = 0.75f * npc->width;
    if (len > 0.01f && !(npc->flags & NPC_FLAG_NO_WALL_HIT)) {
        const float x = dx / len, y = dy / len, z = dz / len;
        HitEntry* hit;
        up = 0.4f * npc->height;
        up = up > 10.0f ? 10.0f : up;
        dist = len + half;
        hit = npc->flags & NPC_FLAG_SKIP_HIT_ATTR4
                  ? hitCheckAttr(4, &hx, &hy, &hz, &dist, &nx, &ny, &nz, from[0], from[1] + up, from[2], x, y, z)
                  : hitCheckFilter(NULL, &hx, &hy, &hz, &dist, &nx, &ny, &nz, from[0], from[1] + up, from[2], x, y, z);
        if (hit != NULL && fabsf(ny) < 0.5f) {
            const float part = dist > half ? (dist - half) / len : 0.0f; /* (its body stays out of the wall) */
            ok = dist >= len;
            if (part < 1.0f) {
                to[0] = from[0] + dx * part;
                to[1] = from[1] + dy * part;
                to[2] = from[2] + dz * part;
            }
        }
    }
    up = 0.8f * npc->height;
    dist = up + 1000.0f;
    if (hitCheckFilter(NULL, &hx, &hy, &hz, &dist, &nx, &ny, &nz, to[0], to[1] + up, to[2], 0.0f, -1.0f, 0.0f) != NULL) {
        to[1] = hy;
    }
    return ok;
}

/* who owns this room, among the others (as statesync_pc.c's roomOwner has it) */
static int ownerNow(void) {
    int p;
    for (p = 1; p <= SS_PLAYERS; p++) {
        if (p != ssNetMe() && ssPlayerHere(p) && ssPeerOf(p)->owns) {
            return p;
        }
    }
    return 0;
}

/* a list of the owner's, or a part of one, with its word when it was made (its values not looked at yet) */
static void npcsSmooth(const ListTail* t, NpcSync* e, int n) {
    PortNpcList l;
    const int owner = ownerNow();
    const uint64_t s = ssNetSessionOf(owner) ^ (ssNetSessionOf(1) << 1);
    int i;
    if (owner == 0) {
        return;
    }
    memset(&l, 0, sizeof(l));
    l.owner = owner;
    l.session = (uint32_t)(s ^ (s >> 32));
    if (!N.began || N.owner != l.owner || N.session != l.session) {
        N.began = 1;
        N.owner = l.owner;
        N.session = l.session;
        N.number = 0x10000u + t->list;
        N.hasTaken = 0;
        N.joining = N.got = 0;
    }
    l.clock = t->ms;
    l.number = N.number + (uint32_t)(int32_t)(int16_t)(uint16_t)(t->list - (uint16_t)N.number);
    l.part = t->part;
    l.parts = t->parts;
    l.n = (uint32_t)n;
    l.e = (const PortNpcPlace*)e;
    if (!portNpcSmoothTake(&N.s, (uint32_t)ssNetMs(), &l)) {
        const uint32_t bad = N.s.why[PORT_NPC_WHY_FORM] + N.s.why[PORT_NPC_WHY_VALUE] + N.s.why[PORT_NPC_WHY_CLOCK];
        if (bad != N.dropped && (N.dropped == 0 || bad >= 2 * N.dropped)) {
            N.dropped = bad;
            ssLog("room: the owner's NPC list left out (%u with a bad form, %u a bad value, %u a clock that isn't its)",
                  (unsigned)N.s.why[PORT_NPC_WHY_FORM], (unsigned)N.s.why[PORT_NPC_WHY_VALUE],
                  (unsigned)N.s.why[PORT_NPC_WHY_CLOCK]);
        }
        return;
    }
    if (!R.smooth) {
        R.smooth = 1;
        R.laterCount = 0;
        ssLog("room: %s's NPCs drawn between player %d's lists", gp->currentMapName, owner);
    }
    if ((int32_t)(l.number - N.number) > 0) {
        N.number = l.number;
    }
    /* the newest whole list, for who is there */
    if (N.got == 0 || l.number != N.joining) {
        if (N.got != 0 && (int32_t)(l.number - N.joining) < 0 && (int32_t)(N.joining - l.number) < 1000) {
            return;
        }
        N.joining = l.number;
        N.got = 0;
        N.n = 0;
    }
    N.got |= 1u << l.part;
    for (i = 0; i < n && N.n < MAX_NPCS; i++) {
        N.list[N.n++] = e[i];
    }
    if (N.got == (1u << l.parts) - 1u &&
        (!N.hasTaken || (int32_t)(l.number - N.taken) > 0 || (int32_t)(N.taken - l.number) > 1000)) {
        N.taken = l.number;
        N.hasTaken = 1;
        npcsTake(N.list, N.n, l.clock);
    }
}

/* each frame that follows: where they are now, at the moment the owner's own Mario is drawn at */
static void npcsFrame(void) {
    const unsigned long long now = ssNetMs();
    const uint32_t jumps = N.s.jumps;
    uint32_t at;
    if (!ssDrawnMoment(N.owner, &at)) {
        at = N.s.clock + 0x20000000u; /* (nothing of theirs yet: by the lists' own clock) */
    }
    portNpcSmoothFrame(&N.s, (uint32_t)now, at, npcClear, NULL);
    if (now - N.framedMs > 500) {
        N.s.jumps = jumps; /* (nothing was drawn meanwhile: a battle, a load) */
    }
    N.framedMs = now;
}

static void sendNpcs(void) {
    NpcWork* w = npcs();
    static uint8_t buf[sizeof(ListHead) + MAX_NPCS * sizeof(NpcSync) + sizeof(ListTail)];
    ListHead* h = (ListHead*)buf;
    NpcSync* out = (NpcSync*)(buf + sizeof(ListHead));
    int i, n = 0;
    if (w == NULL) {
        return;
    }
    for (i = 0; i < w->total && n < MAX_NPCS; i++) {
        const NpcEntry* npc = &w->entries[i];
        if (!(npc->flags & NPC_FLAG_USED) || !(npc->flags & NPC_FLAG_ACTIVE)) {
            continue;
        }
        memset(&out[n], 0, sizeof(out[n]));
        snprintf(out[n].name, sizeof(out[n].name), "%s", npc->description);
        out[n].x = npc->position.x;
        out[n].y = npc->position.y;
        out[n].z = npc->position.z;
        out[n].dir = npc->direction;
        snprintf(out[n].anim, sizeof(out[n].anim), "%s", npc->currentAnim);
        out[n].status = ((npc->jumpFlags & NPC_STATUS_DEAD) ? 1u : 0u) | ((npc->flags & NPC_FLAG_HIDDEN) ? 2u : 0u);
        if (npc->poseId >= 0 && animPoseGetAnimBaseDataPtr(npc->poseId) != NULL) {
            snprintf(out[n].model, sizeof(out[n].model), "%s", animPoseGetAnimBaseDataPtr(npc->poseId)->fileName);
        }
        n++;
    }
    memset(h, 0, sizeof(*h));
    snprintf(h->map, sizeof(h->map), "%s", gp->currentMapName);
    h->count = (uint32_t)n;
    if (smoothOn()) {
        if (npcsDue(buf, sizeof(ListHead) + (size_t)n * sizeof(NpcSync))) {
            npcsOut(buf, n);
        }
    } else if (listChanged(sSent.npcs, &sSent.npcsLen, &sSent.npcsAt, buf, sizeof(ListHead) + (size_t)n * sizeof(NpcSync),
                    NPC_SAME_EVERY)) {
        ssNetSend(SS_MSG_NPCS, buf, sizeof(ListHead) + (size_t)n * sizeof(NpcSync));
    }
    {
        static char sListed[16];
        if (strncmp(sListed, gp->currentMapName, 16) != 0 || R.frame % 600 == 0) {
            snprintf(sListed, sizeof(sListed), "%s", gp->currentMapName);
            for (i = 0; i < n; i++) {
                const NpcEntry* npc = npcNameToPtr_NoAssert(out[i].name);
                ssLog("room: owner's NPC %s%s at (%.1f, %.1f, %.1f) %s", safe(out[i].name),
                      npc != NULL && (npc->flags & NPC_FLAG_ENEMY) ? " (enemy)" : "", out[i].x, out[i].y, out[i].z,
                      out[i].anim);
            }
        }
    }
}

static void sendMobjs(void) {
    MapObjectWork* w = portMobjGetWork();
    static uint8_t buf[sizeof(ListHead) + MAX_MOBJS * sizeof(MobjSync) + sizeof(ListTail)];
    static uint16_t sNumber;
    ListHead* h = (ListHead*)buf;
    MobjSync* out = (MobjSync*)(buf + sizeof(ListHead));
    int i, n = 0;
    if (w == NULL) {
        return;
    }
    for (i = 0; i < w->count && n < MAX_MOBJS; i++) {
        const MapObjectEntry* m = &w->entries[i];
        if (!(m->flags & MOBJ_FLAG_USED)) {
            continue;
        }
        memset(&out[n], 0, sizeof(out[n]));
        snprintf(out[n].name, sizeof(out[n].name), "%s", m->name);
        out[n].x = m->position.x;
        out[n].y = m->position.y;
        out[n].z = m->position.z;
        out[n].flags = m->flags & (MOBJ_FLAG_HIDDEN | MOBJ_FLAG_INVISIBLE);
        out[n].state = m->state;
        n++;
    }
    memset(h, 0, sizeof(*h));
    snprintf(h->map, sizeof(h->map), "%s", gp->currentMapName);
    h->count = (uint32_t)n;
    if (listChanged(sSent.mobjs, &sSent.mobjsLen, &sSent.mobjsAt, buf, sizeof(ListHead) + (size_t)n * sizeof(MobjSync),
                    MOBJ_SAME_EVERY)) {
        ssNetSend(SS_MSG_MOBJS, buf, tailOut(buf, sizeof(ListHead) + (size_t)n * sizeof(MobjSync), &sNumber));
    }
}

/* the switches shown pressed for the owner's (names, this room) */
static char sPressed[8][16];

static int pressedShown(const char* name) {
    int i;
    for (i = 0; i < 8; i++) {
        if (sPressed[i][0] && !strcmp(sPressed[i], name)) {
            return 1;
        }
    }
    return 0;
}

static void setPressedShown(const char* name, int on) {
    int i;
    for (i = 0; i < 8; i++) {
        if (on ? sPressed[i][0] == 0 : !strcmp(sPressed[i], name)) {
            if (on) {
                snprintf(sPressed[i], sizeof(sPressed[i]), "%s", name);
            } else {
                sPressed[i][0] = 0;
            }
            return;
        }
    }
}

/* the owner's objects: where they are and whether they're shown (falling blocks, hidden ones found),
   chests and blocks used, switches pressed */
static void followMobjs(void) {
    MapObjectWork* w = portMobjGetWork();
    int i, k;
    if (w == NULL || !R.mobjNew) {
        return;
    }
    R.mobjNew = 0;
    for (i = 0; i < w->count; i++) {
        MapObjectEntry* m = &w->entries[i];
        if (!(m->flags & MOBJ_FLAG_USED)) {
            continue;
        }
        for (k = 0; k < R.mobjN; k++) {
            const MobjSync* s = &R.mobj[k];
            if (!strcmp(s->name, m->name)) {
                const float dx = s->x - m->position.x, dy = s->y - m->position.y, dz = s->z - m->position.z;
                if (dx * dx + dy * dy + dz * dz > 4.0f) {
                    mobjSetPosition(m->name, s->x, s->y, s->z);
                }
                if ((m->flags & (MOBJ_FLAG_HIDDEN | MOBJ_FLAG_INVISIBLE)) != s->flags) {
                    ssLog("room: object %s shown as the owner's (%x -> %x)", m->name,
                          m->flags & (MOBJ_FLAG_HIDDEN | MOBJ_FLAG_INVISIBLE), s->flags);
                    m->flags = (m->flags & ~(MOBJ_FLAG_HIDDEN | MOBJ_FLAG_INVISIBLE)) | s->flags;
                }
                /* a chest opened, a ? or badge block emptied there: its used look here (the item and the
                   flag come as their progress) */
                {
                    const s32 used = portMobjUsedState(m);
                    if (used >= 0 && s->state == used && m->state != used && m->state == 0) {
                        portMobjShowUsed(m);
                        ssLog("room: object %s used by the other player: shown used here (%s)", m->name, m->animName);
                    }
                }
                /* a blue switch pressed there: pressed here too, its event and all (a door, a pipe) */
                if (s->state != 0 && s->state != 99 && portMobjPressBlueSwitch(m)) {
                    setPressedShown(m->name, 0);
                    ssLog("room: blue switch %s pressed by the other player: pressed here too", m->name);
                    break;
                }
                /* a switch pressed there: down here too while it is, up again after */
                if (portMobjIsSwitch(m) && m->state == 0 && m->poseId >= 0) {
                    const int down = s->state != 0 && s->state != 99;
                    if (down != pressedShown(m->name)) {
                        animPoseSetAnim(m->poseId, down ? "A_1" : "S_1", 1);
                        setPressedShown(m->name, down);
                        ssLog("room: switch %s %s as the other player's", m->name, down ? "pressed" : "up");
                    }
                }
                break;
            }
        }
    }
}

/* ---- the room's digest: its hashes, and what went here (to tell again) ---- */

static uint32_t nameHash(const char* s, int32_t extra) {
    uint32_t h = 0x811C9DC5u;
    for (; *s; s++) {
        h = (h ^ (uint8_t)*s) * 0x01000193u;
    }
    return (h ^ (uint32_t)extra) * 0x01000193u;
}

/* a name the port's own placed things carry, made in each game by its own count or its own player's things (map
   edits' "me<generation>_<n>", map_edits_pc.c; "pc_..."): not the room's to compare */
static int portMade(const char* name) {
    return !strncmp(name, "pc_", 3) || (name[0] == 'm' && name[1] == 'e' && name[2] >= '0' && name[2] <= '9');
}

/* a field item placed by name (one dropped at run time is named by each game's own counter, "_i<n>") */
static int namedItem(const ItemEntry* it) {
    return it->name[0] != '\0' && strncmp(it->name, "_i", 2) != 0 && !portMade(it->name);
}

/* a map object of the room's own (not the port's: portMade) */
static int roomMobj(const MapObjectEntry* m) {
    /* (0.7.0: nor a save block. A guest who joined from the title plays on a temporary file with save blocks off
       (title_menu_aurora.c's tempStart), so the host's were never in its room: each room with one came up "the
       owner's object isn't in this game's room", and the guest's game resent everything (an auto resync) at every
       door. The real path's test showed it on all of tik_01's visits) */
    return (m->flags & MOBJ_FLAG_USED) && !portMade(m->name) && strcmp(m->animName, "MOBJ_SaveBlock") != 0;
}

static uint32_t itemHash(const char* name, int32_t id) {
    return nameHash(name, id);
}

static void itemKeep(ItemKept* k, const ItemEntry* it) {
    memset(k, 0, sizeof(*k));
    if (it != NULL) {
        k->have = 1;
        k->type = it->type;
        k->flags = it->flags;
        k->collect = it->collectFlag;
        k->evt = it->evtCode;
        k->x = it->position.x;
        k->y = it->position.y;
        k->z = it->position.z;
    }
}

static void goneAdd(int kind, const GoneMsg* m, int own, const ItemKept* item) {
    const uint32_t h = kind == SUM_ITEM ? itemHash(m->name, m->id) : nameHash(m->name, 0);
    GoneRec* r = NULL;
    int i;
    for (i = 0; i < GONE_REC && r == NULL; i++) {
        if (R.gone[i].kind == kind && R.gone[i].hash == h) {
            r = &R.gone[i];
        }
    }
    if (r == NULL) {
        r = &R.gone[R.goneNext];
        R.goneNext = (R.goneNext + 1) % GONE_REC;
    }
    r->kind = (uint8_t)kind;
    r->told = 0;
    r->own = (uint8_t)(own != 0);
    r->hash = h;
    r->m = *m;
    if (item != NULL) {
        r->item = *item;
    } else {
        memset(&r->item, 0, sizeof(r->item));
    }
}

/* an item gone here made again as this game's room had it (the owner's room has it again: D_ITEM_BACK): 1 made
   (or here already), 0 not (never kept, or its save flag set: taken for good) */
static int itemMakeAgain(const GoneRec* r) {
    const ItemKept* k = &r->item;
    s32 collect = -1;
    ItemEntry* it;
    if (!k->have) {
        return 0;
    }
    {
        ItemWork* w = portItemGetWork();
        int i;
        for (i = 0; w != NULL && i < w->count; i++) {
            if ((w->entries[i].flags & ITEM_FLAG_USED) && !strcmp(w->entries[i].name, r->m.name)) {
                return 1;
            }
        }
    }
    /* (itemEntry takes the flag as the script gives it, GSWF(n)/LSWF(n), and keeps n: given back the same way) */
    if (k->flags & ITEM_FLAG_COLLECT_GSWF) {
        collect = k->collect - EVTDAT_GSWF_BASE;
    } else if (k->flags & ITEM_FLAG_COLLECT_LSWF) {
        collect = k->collect - EVTDAT_LSWF_BASE;
    }
    it = itemEntry(k->x, k->y, k->z, r->m.name, r->m.id, k->type, collect, (EvtWord*)k->evt);
    if (it == NULL) {
        return 0;
    }
    it->flags |= (uint16_t)(k->flags & (ITEM_FLAG_NO_TOUCH | ITEM_FLAG_NO_JINGLE | ITEM_FLAG_BADGE_RETURN));
    return 1;
}

static GoneRec* goneFind(int kind, uint32_t h) {
    int i;
    for (i = 0; i < GONE_REC; i++) {
        if (R.gone[i].kind == kind && R.gone[i].hash == h) {
            return &R.gone[i];
        }
    }
    return NULL;
}

/* (here again: made again by the room's events, so it didn't go for good) */
static void goneDrop(int kind, uint32_t h) {
    GoneRec* r = goneFind(kind, h);
    if (r != NULL) {
        r->kind = 0;
    }
}

/* ---- what went here: defeats, pickups, objects, told to the other game ---- */

static int copyOnly(void);

static void watchNpcs(void) {
    NpcWork* w = npcs();
    FieldBattleData* fb = fbatGetPointer();
    int i;
    if (w == NULL) {
        return;
    }
    for (i = 0; i < w->total && i < NPC_SLOTS; i++) {
        const NpcEntry* npc = &w->entries[i];
        const int alive = (npc->flags & NPC_FLAG_USED) && !(npc->jumpFlags & NPC_STATUS_DEAD);
        Seen* s = &R.npcSeen[i];
        if ((npc->flags & NPC_FLAG_USED) && !strcmp(s->name, npc->description) && s->alive && !alive && !copyOnly()) {
            DeadMsg m;
            memset(&m, 0, sizeof(m));
            snprintf(m.map, sizeof(m.map), "%s", gp->currentMapName);
            snprintf(m.name, sizeof(m.name), "%s", npc->description);
            m.mask = fb != NULL ? fb->deadInfo[0].mask : 0;
            ssNetSendRel(SS_R_NPC_DEAD, &m, sizeof(m));
            ssLog("room: %s defeated here in %s: sent", safe(m.name), m.map);
        }
        snprintf(s->name, sizeof(s->name), "%s", (npc->flags & NPC_FLAG_USED) ? npc->description : "");
        s->alive = alive;
    }
    /* this map's defeats record (deadInfo[0]), when it changes */
    if (fb != NULL) {
        if (!strncmp(fb->deadInfo[0].mapName, R.deadMap0, 16) && fb->deadInfo[0].mask != R.deadMask0 &&
            fb->deadInfo[0].mask != 0 && !copyOnly()) {
            DeadMsg m;
            memset(&m, 0, sizeof(m));
            snprintf(m.map, sizeof(m.map), "%s", fb->deadInfo[0].mapName);
            m.mask = fb->deadInfo[0].mask;
            ssNetSendRel(SS_R_NPC_DEAD, &m, sizeof(m));
        }
        R.deadMask0 = fb->deadInfo[0].mask;
        memcpy(R.deadMap0, fb->deadInfo[0].mapName, 16);
    }
}

/* A co-op guest's game is a copy of the host's: its own Mario has no keys for the session (seat 2's character
   acts in the host's game), so what goes from its room went by its own copies of the host's scripts, and the host's
   game does the same itself. Sent, it took the host's own: the Puni Orb item00 the guest's copy of mri_01's elder
   scene handed over first was deleted from the host's room before its own scene gave it, so the host never had it
   and mri_02's pedestal said "no item" for good (31_punies). Kept here as gone on the owner's word: made again if
   the host's room still has it (D_ITEM_BACK), the host's own word takes it from here otherwise */
static int copyOnly(void) {
    return portStateSyncCoopGuest();
}

static void watchItems(void) {
    ItemWork* w = portItemGetWork();
    Seen now[MAX_ITEMS];
    int n = 0, i, k;
    if (w == NULL) {
        return;
    }
    for (i = 0; i < w->count && n < MAX_ITEMS; i++) {
        const ItemEntry* it = &w->entries[i];
        if (!(it->flags & ITEM_FLAG_USED)) {
            continue;
        }
        memset(&now[n], 0, sizeof(now[n]));
        snprintf(now[n].name, sizeof(now[n].name), "%s", it->name);
        now[n].id = it->itemId;
        now[n].x = it->position.x;
        now[n].y = it->position.y;
        now[n].z = it->position.z;
        now[n].alive = 1;
        itemKeep(&now[n].item, it);
        for (k = 0; k < R.itemSeenN; k++) {
            /* (where it was first seen here: kept while it stays) */
            if (!strcmp(R.itemSeen[k].name, it->name) && R.itemSeen[k].id == it->itemId && R.itemSeen[k].item.have) {
                now[n].item.x = R.itemSeen[k].item.x;
                now[n].item.y = R.itemSeen[k].item.y;
                now[n].item.z = R.itemSeen[k].item.z;
                break;
            }
        }
        if (namedItem(it)) {
            goneDrop(SUM_ITEM, itemHash(it->name, it->itemId));
        }
        n++;
    }
    for (k = 0; k < R.itemSeenN; k++) {
        int still = 0;
        for (i = 0; i < n; i++) {
            if (!strcmp(now[i].name, R.itemSeen[k].name) && now[i].id == R.itemSeen[k].id) {
                still = 1;
                break;
            }
        }
        if (!still && R.itemSeen[k].name[0]) {
            GoneMsg m;
            memset(&m, 0, sizeof(m));
            snprintf(m.map, sizeof(m.map), "%s", gp->currentMapName);
            snprintf(m.name, sizeof(m.name), "%s", R.itemSeen[k].name);
            m.id = R.itemSeen[k].id;
            m.x = R.itemSeen[k].x;
            m.y = R.itemSeen[k].y;
            m.z = R.itemSeen[k].z;
            if (copyOnly()) {
                /* (a co-op guest's copy: kept here, never sent; made again if the host's room still has it) */
                goneAdd(SUM_ITEM, &m, 0, &R.itemSeen[k].item);
                ssLog("room: item %s (%d) gone here in %s: this guest's copy, not sent (the host's game takes it)",
                      m.name, m.id, m.map);
                continue;
            }
            ssNetSendRel(SS_R_ITEM_GONE, &m, sizeof(m));
            goneAdd(SUM_ITEM, &m, 1, &R.itemSeen[k].item);
            ssLog("room: item %s (%d) gone here in %s: sent", m.name, m.id, m.map);
        }
    }
    memcpy(R.itemSeen, now, (size_t)n * sizeof(Seen));
    R.itemSeenN = n;
}

static void watchMobjs(void) {
    MapObjectWork* w = portMobjGetWork();
    Seen now[MAX_MOBJS];
    int n = 0, i, k;
    if (w == NULL) {
        return;
    }
    for (i = 0; i < w->count && n < MAX_MOBJS; i++) {
        const MapObjectEntry* m = &w->entries[i];
        if (!(m->flags & MOBJ_FLAG_USED)) {
            continue;
        }
        memset(&now[n], 0, sizeof(now[n]));
        snprintf(now[n].name, sizeof(now[n].name), "%s", m->name);
        now[n].alive = 1;
        goneDrop(SUM_MOBJ, nameHash(m->name, 0));
        n++;
    }
    for (k = 0; k < R.mobjSeenN; k++) {
        int still = 0;
        for (i = 0; i < n; i++) {
            if (!strcmp(now[i].name, R.mobjSeen[k].name)) {
                still = 1;
                break;
            }
        }
        if (!still && R.mobjSeen[k].name[0]) {
            GoneMsg m;
            memset(&m, 0, sizeof(m));
            snprintf(m.map, sizeof(m.map), "%s", gp->currentMapName);
            snprintf(m.name, sizeof(m.name), "%s", R.mobjSeen[k].name);
            if (copyOnly()) {
                goneAdd(SUM_MOBJ, &m, 0, NULL); /* (a co-op guest's copy: as for an item, watchItems) */
                ssLog("room: object %s gone here in %s: this guest's copy, not sent (the host's game does it)", m.name,
                      m.map);
                continue;
            }
            ssNetSendRel(SS_R_MOBJ_GONE, &m, sizeof(m));
            goneAdd(SUM_MOBJ, &m, 1, NULL);
            ssLog("room: object %s gone here in %s: sent", m.name, m.map);
        }
    }
    memcpy(R.mobjSeen, now, (size_t)n * sizeof(Seen));
    R.mobjSeenN = n;
}

/* ---- the room's digest: drift between the owner's room and this game's, found and healed ----
 * Each room's news crosses once, as it happens (a defeat, an item taken, an object gone: above), and the
 * NPCs' and objects' places and looks stream all the time. A word that never took (lost with a session, come
 * before its room was made here, or this game's own events gone another way) would leave the rooms apart
 * for good. So every SUM_EVERY frames the owner sends those in its room what its room holds now
 * (SS_MSG_ROOM, unreliable, the latest wins): the room's defeats record (deadInfo's mask for the map) and a
 * hash per enemy alive, per map object (and whether it is used: a chest opened, a block emptied) and per
 * field item placed by name (one dropped at run time is named by each game's own counter: not compared).
 * Each game following the room compares it with its own room. What differs at two digests in a row (a word
 * on its way comes within a round trip) is a drift: logged "DRIFT room" with what, and healed here at once,
 * the owner's room being the room:
 * - an enemy alive here the owner's room hasn't: one followed here as the owner's is defeated here (its
 *   defeat's word lost; one never in the owner's list is left: a port's own, of this player's alone);
 * - a defeat recorded there and not here: recorded here and its enemy defeated; one recorded here and not
 *   there: told again (SS_R_NPC_DEAD with the record), so the owner's game records it and defeats it too;
 * - an object or a named item here the owner's room hasn't: gone here too; one the owner's room has that
 *   went here (this game's word lost): told again; one that never was here can't be made (logged once);
 * - an object used there and not here: shown used. */

static int32_t recordDead(const char* map, int32_t mask);

static int enemyAlive(const NpcEntry* npc) {
    const int32_t want = NPC_FLAG_USED | NPC_FLAG_ACTIVE | NPC_FLAG_ENEMY;
    return (npc->flags & want) == want && !(npc->jumpFlags & NPC_STATUS_DEAD);
}

static int mobjUsed(const MapObjectEntry* m) {
    const s32 used = portMobjUsedState(m);
    return used >= 0 && m->state == used;
}

static int32_t maskOf(const char* map) {
    FieldBattleData* fb = fbatGetPointer();
    int i;
    for (i = 0; fb != NULL && i < 64; i++) {
        if (!strncmp(fb->deadInfo[i].mapName, map, 16)) {
            return fb->deadInfo[i].mask;
        }
    }
    return 0;
}

/* (deadInfo[0], the map this game is in: its record as this game now has it, never sent back as a change) */
static void deadMaskSeen(void) {
    FieldBattleData* fb = fbatGetPointer();
    if (fb != NULL && !strncmp(fb->deadInfo[0].mapName, R.deadMap0, 16)) {
        R.deadMask0 = fb->deadInfo[0].mask;
    }
}

static void sumAdd(RoomSum* s, SumEntry* e, int* k, int kind, uint32_t h, int state) {
    if (s->n[kind - 1] >= SUM_KIND_MAX) {
        s->full |= (uint16_t)(1u << (kind - 1));
        return;
    }
    memset(&e[*k], 0, sizeof(e[*k]));
    e[*k].hash = h;
    e[*k].kind = (uint8_t)kind;
    e[*k].state = (uint8_t)state;
    (*k)++;
    s->n[kind - 1]++;
}

/* this game's room now */
static int sumBuild(RoomSum* s, SumEntry* e) {
    NpcWork* w = npcs();
    MapObjectWork* mw = portMobjGetWork();
    ItemWork* iw = portItemGetWork();
    int i, k = 0;
    memset(s, 0, sizeof(*s));
    snprintf(s->h.map, sizeof(s->h.map), "%s", gp->currentMapName);
    s->mask = maskOf(gp->currentMapName);
    for (i = 0; w != NULL && i < w->total; i++) {
        const NpcEntry* npc = &w->entries[i];
        if (enemyAlive(npc) && isPuppet(npc->description) < 0) {
            sumAdd(s, e, &k, SUM_NPC, nameHash(npc->description, 0), 0);
        }
    }
    for (i = 0; mw != NULL && i < mw->count; i++) {
        const MapObjectEntry* m = &mw->entries[i];
        if (roomMobj(m)) {
            sumAdd(s, e, &k, SUM_MOBJ, nameHash(m->name, 0), mobjUsed(m));
        }
    }
    for (i = 0; iw != NULL && i < iw->count; i++) {
        const ItemEntry* it = &iw->entries[i];
        if ((it->flags & ITEM_FLAG_USED) && namedItem(it)) {
            sumAdd(s, e, &k, SUM_ITEM, itemHash(it->name, it->itemId), 0);
        }
    }
    s->h.count = (uint32_t)k;
    return k;
}

typedef struct SumBuf {
    RoomSum s;
    SumEntry e[SUM_MAX];
} SumBuf;

static void sendSum(void) {
    static SumBuf b;
    const int k = sumBuild(&b.s, b.e);
    ssNetSend(SS_MSG_ROOM, &b, sizeof(RoomSum) + (size_t)k * sizeof(SumEntry));
}

static int sumFind(const SumEntry* e, int n, int kind, uint32_t h) {
    int i;
    for (i = 0; i < n; i++) {
        if (e[i].kind == kind && e[i].hash == h) {
            return i;
        }
    }
    return -1;
}

/* the owner's latest NPC list has it, alive */
static int ownerListsAlive(const char* name) {
    int k;
    for (k = 0; k < R.npcN; k++) {
        if (!strcmp(R.npc[k].name, name)) {
            return !(R.npc[k].status & 1);
        }
    }
    return 0;
}

static int ownerListFresh(void) {
    return R.npcAt != 0 && R.frame - R.npcAt < 60;
}

/* the enemies here whose defeats the record has (by bit: their setup index) defeated here, but one the owner's
   game (followed here) still has alive; how many */
static int killByMask(int32_t bits, const char* why) {
    NpcWork* w = npcs();
    int i, n = 0;
    if (ssRoomOwnScene()) {
        sLaterMask |= bits; /* (laterFrame) */
        return 0;
    }
    for (i = 0; w != NULL && bits != 0 && i < w->total && i < NPC_SLOTS; i++) {
        NpcEntry* npc = &w->entries[i];
        if (!enemyAlive(npc) || !(npc->flags & NPC_FLAG_RECORD_DEFEAT) || npc->setupIndex >= 32 ||
            !((uint32_t)bits & (1u << npc->setupIndex))) {
            continue;
        }
        if (R.following && ownerListFresh() && ownerListsAlive(npc->description)) {
            continue; /* (alive in the owner's room: its list says so) */
        }
        thaw(i, npc);
        if (R.following) {
            R.npcSeen[i].alive = 0; /* (not sent back) */
        }
        /* (the room's owner, or alone in it: told as any defeat here is (watchNpcs), so a game following this
           room, which left the enemy to this game's list, defeats it at once by name, not at the room's
           digest) */
        npcGroupDead(npc, 0);
        n++;
        ssLog("room: %s defeated here too (%s)", safe(npc->description), why);
    }
    deadMaskSeen();
    return n;
}

static void addCand(Cand* c, int* n, uint32_t h, int kind, int what) {
    if (*n < CAND_MAX) {
        c[*n].hash = h;
        c[*n].kind = (uint8_t)kind;
        c[*n].what = (uint8_t)what;
        (*n)++;
    }
}

static int wasCand(const Cand* c) {
    int i;
    for (i = 0; i < R.prevN; i++) {
        if (R.prev[i].hash == c->hash && R.prev[i].kind == c->kind && R.prev[i].what == c->what) {
            return 1;
        }
    }
    return 0;
}

/* said already (once per room) */
static int lostSaid(uint32_t h) {
    int i;
    for (i = 0; i < R.lostSaidN; i++) {
        if (R.lostSaid[i] == h) {
            return 1;
        }
    }
    if (R.lostSaidN < LOST_SAID) {
        R.lostSaid[R.lostSaidN++] = h;
    }
    return 0;
}

/* told twice already: the owner's game won't take it (said once as can't be healed) */
static int toldOut(const Cand* c) {
    const GoneRec* r;
    if (c->what != D_OBJ_TELL && c->what != D_ITEM_TELL) {
        return 0;
    }
    r = goneFind(c->kind, c->hash);
    return r == NULL || r->told >= 2;
}

static void objGoneHere(MapObjectEntry* m, const char* why) {
    GoneMsg g;
    int k;
    memset(&g, 0, sizeof(g));
    snprintf(g.map, sizeof(g.map), "%s", gp->currentMapName);
    snprintf(g.name, sizeof(g.name), "%s", m->name);
    for (k = 0; k < R.mobjSeenN; k++) {
        if (!strcmp(R.mobjSeen[k].name, g.name)) {
            R.mobjSeen[k].name[0] = '\0'; /* (not sent back) */
        }
    }
    goneAdd(SUM_MOBJ, &g, 0, NULL);
    if (portMobjPressBlueSwitch(m)) {
        ssLog("room: blue switch %s pressed here too (%s)", g.name, why);
        return;
    }
    mobjDelete(g.name);
    ssLog("room: object %s gone here too (%s)", g.name, why);
}

static void itemGoneHere(ItemEntry* it, const char* why) {
    GoneMsg g;
    int k;
    memset(&g, 0, sizeof(g));
    snprintf(g.map, sizeof(g.map), "%s", gp->currentMapName);
    snprintf(g.name, sizeof(g.name), "%s", it->name);
    g.id = it->itemId;
    g.x = it->position.x;
    g.y = it->position.y;
    g.z = it->position.z;
    for (k = 0; k < R.itemSeenN; k++) {
        if (!strcmp(R.itemSeen[k].name, g.name)) {
            R.itemSeen[k].name[0] = '\0'; /* (not sent back) */
        }
    }
    {
        ItemKept kept;
        itemKeep(&kept, it);
        goneAdd(SUM_ITEM, &g, 0, &kept);
    }
    itemDelete(g.name);
    ssLog("room: item %s (%d) gone here too (%s)", g.name, (int)g.id, why);
}

/* a drift found at two digests in a row, healed here: 1 (0: it can't be) */
static int heal(const Cand* c) {
    NpcWork* w = npcs();
    MapObjectWork* mw = portMobjGetWork();
    ItemWork* iw = portItemGetWork();
    int i;
    switch (c->what) {
        case D_ENEMY_DEAD:
            for (i = 0; w != NULL && i < w->total && i < NPC_SLOTS; i++) {
                NpcEntry* npc = &w->entries[i];
                if (!enemyAlive(npc) || nameHash(npc->description, 0) != c->hash) {
                    continue;
                }
                thaw(i, npc);
                R.npcSeen[i].alive = 0; /* (not sent back: it's gone there already) */
                npcGroupDead(npc, 0);
                deadMaskSeen();
                ssLog("room: %s defeated here too (gone in the owner's room)", safe(npc->description));
                return 1;
            }
            return 1; /* (gone meanwhile) */
        case D_OBJ_GONE:
        case D_OBJ_USED:
            for (i = 0; mw != NULL && i < mw->count; i++) {
                MapObjectEntry* m = &mw->entries[i];
                if (!roomMobj(m) || nameHash(m->name, 0) != c->hash) {
                    continue;
                }
                if (c->what == D_OBJ_GONE) {
                    objGoneHere(m, "not in the owner's room");
                } else if (!mobjUsed(m) && m->state == 0) {
                    portMobjShowUsed(m);
                    ssLog("room: object %s shown used here too (used in the owner's room)", m->name);
                }
                return 1;
            }
            return 1;
        case D_ITEM_GONE:
            for (i = 0; iw != NULL && i < iw->count; i++) {
                ItemEntry* it = &iw->entries[i];
                if ((it->flags & ITEM_FLAG_USED) && namedItem(it) && itemHash(it->name, it->itemId) == c->hash) {
                    itemGoneHere(it, "not in the owner's room");
                    return 1;
                }
            }
            return 1;
        case D_ITEM_BACK: {
            GoneRec* r = goneFind(SUM_ITEM, c->hash);
            if (r == NULL) {
                return 0;
            }
            if (!itemMakeAgain(r)) {
                r->item.have = 0; /* (its save flag set, or no room for it: said once as can't be made, next) */
                ssLog("room: item %s (%d) is back in the owner's room but can't be made here", r->m.name,
                      (int)r->m.id);
                return 0;
            }
            ssLog("room: item %s (%d) made here again (back in the owner's room)", r->m.name, (int)r->m.id);
            return 1;
        }
        case D_OBJ_TELL:
        case D_ITEM_TELL: {
            GoneRec* r = goneFind(c->kind, c->hash);
            if (r == NULL) {
                return 0;
            }
            r->told++;
            ssNetSendRel(c->kind == SUM_MOBJ ? SS_R_MOBJ_GONE : SS_R_ITEM_GONE, &r->m, sizeof(r->m));
            ssLog("room: %s %s went here: told the owner's game again", c->kind == SUM_MOBJ ? "object" : "item",
                  r->m.name);
            return 1;
        }
        default:
            return 0;
    }
}

static const char* candWords(int what) {
    switch (what) {
        case D_ENEMY_DEAD:
            return "an enemy alive here is gone there";
        case D_OBJ_GONE:
            return "an object here is gone there";
        case D_OBJ_USED:
            return "an object used there isn't here";
        case D_OBJ_TELL:
            return "an object gone here is still there";
        case D_ITEM_GONE:
            return "an item here is gone there";
        case D_ITEM_TELL:
            return "an item gone here is still there";
        case D_ITEM_BACK:
            return "an item gone here is back in the owner's room";
        default:
            return "?";
    }
}

static int itemBaseHas(uint32_t h) {
    int i;
    for (i = 0; i < R.itemBaseN; i++) {
        if (R.itemBase[i] == h) {
            return 1;
        }
    }
    return 0;
}

static void itemBaseAdd(uint32_t h) {
    if (R.itemBaseN < MAX_ITEMS && !itemBaseHas(h)) {
        R.itemBase[R.itemBaseN++] = h;
    }
}

/* this map's load as this game had it, kept across ssRoomReset (a session's restart in the same room: a hand-off's,
   whose old host stays in the room it ran as the host): its field frames since, and whether this game owned it
   meanwhile */
static unsigned sLoadFrames;
static int sOwnedSinceLoad;

/* this game's own named items are the room's own (its set-up's): not when the room's record was started afresh
   well after the map's load in a room this game owned. The old host after a hand-off kept the props its scenes had
   made (gor_02's Magical Map, hidden at y -1000 once Frankly's scene is over), which a room loaded from the save
   never has: "an item here is gone there", DRIFT, online_story_swap_02_frankly. There the owner's digest alone
   says what the room's own items are */
static int ownItemsAreBase(void) {
    return !(sOwnedSinceLoad && sLoadFrames > (unsigned)R.itemBaseFrames + 2u * ITEM_BASE_FRAMES);
}

/* what differs between the owner's room as last told (R.sum) and this game's: into now, this game's room in mine */
static SumBuf mine;
static int sumDiff(Cand* now) {
    int nowN = 0, i;
    const int theirN = (int)R.sum.h.count;
    NpcWork* w = npcs();
    MapObjectWork* mw = portMobjGetWork();
    ItemWork* iw = portItemGetWork();
    sumBuild(&mine.s, mine.e);
    /* enemies alive here the owner's room hasn't (its NPC list fresh: not alive there either) */
    if (!(R.sum.full & 1) && !(mine.s.full & 1) && ownerListFresh()) {
        for (i = 0; w != NULL && i < w->total && i < NPC_SLOTS; i++) {
            const NpcEntry* npc = &w->entries[i];
            uint32_t h;
            if (!enemyAlive(npc) || isPuppet(npc->description) >= 0) {
                continue;
            }
            h = nameHash(npc->description, 0);
            /* (only one followed here as the owner's: a port's own enemy of this player's alone is its own) */
            if (R.known[i] == h && sumFind(R.sumE, theirN, SUM_NPC, h) < 0 && !ownerListsAlive(npc->description)) {
                addCand(now, &nowN, h, SUM_NPC, D_ENEMY_DEAD);
            }
        }
    }
    /* the map objects, both ways */
    if (!(R.sum.full & 2) && !(mine.s.full & 2)) {
        for (i = 0; mw != NULL && i < mw->count; i++) {
            const MapObjectEntry* m = &mw->entries[i];
            uint32_t h;
            int at;
            if (!roomMobj(m)) {
                continue;
            }
            h = nameHash(m->name, 0);
            at = sumFind(R.sumE, theirN, SUM_MOBJ, h);
            if (at < 0) {
                addCand(now, &nowN, h, SUM_MOBJ, D_OBJ_GONE);
            } else if (R.sumE[at].state && !mobjUsed(m) && m->state == 0 && portMobjUsedState(m) >= 0) {
                addCand(now, &nowN, h, SUM_MOBJ, D_OBJ_USED);
            }
        }
        for (i = 0; i < theirN; i++) {
            if (R.sumE[i].kind == SUM_MOBJ && sumFind(mine.e, (int)mine.s.h.count, SUM_MOBJ, R.sumE[i].hash) < 0) {
                const GoneRec* r = goneFind(SUM_MOBJ, R.sumE[i].hash);
                /* (told again only when it went by this game's own doing: GoneRec.own) */
                addCand(now, &nowN, R.sumE[i].hash, SUM_MOBJ, r != NULL && r->own ? D_OBJ_TELL : D_OBJ_LOST);
            }
        }
    }
    /* the named items, both ways */
    if (!(R.sum.full & 4) && !(mine.s.full & 4)) {
        /* (the room's own items: those here at the first digest compared in it, and those the owner's room has
           had. One made later by this game's own event (a tree shaken here: its coins are named) was never the
           owner's room's to lose: this player's own, left) */
        const int first = !R.itemBaseSet;
        R.itemBaseSet = 1;
        for (i = 0; i < theirN; i++) {
            if (R.sumE[i].kind == SUM_ITEM) {
                itemBaseAdd(R.sumE[i].hash);
            }
        }
        for (i = 0; iw != NULL && i < iw->count; i++) {
            const ItemEntry* it = &iw->entries[i];
            uint32_t h;
            if (!(it->flags & ITEM_FLAG_USED) || !namedItem(it)) {
                continue;
            }
            h = itemHash(it->name, it->itemId);
            if (first && ownItemsAreBase()) {
                itemBaseAdd(h);
            }
            if (sumFind(R.sumE, theirN, SUM_ITEM, h) < 0 && itemBaseHas(h)) {
                addCand(now, &nowN, h, SUM_ITEM, D_ITEM_GONE);
            }
        }
        for (i = 0; i < theirN; i++) {
            if (R.sumE[i].kind == SUM_ITEM && sumFind(mine.e, (int)mine.s.h.count, SUM_ITEM, R.sumE[i].hash) < 0) {
                const GoneRec* r = goneFind(SUM_ITEM, R.sumE[i].hash);
                int what = D_ITEM_LOST;
                /* (gone here and still, or again, in the owner's room. This game's own taking, the host's: told
                   again (its word may have been lost). Otherwise the owner's room made it again, or kept it while
                   this game lost it: the owner's room is the room (a guest heals to it, "follow the host"), so
                   it's made again here as this game had it. Never kept: it can't be made, left as is) */
                if (r != NULL && r->own && !portStateSyncCoopGuest()) {
                    what = D_ITEM_TELL;
                } else if (r != NULL && r->item.have) {
                    what = D_ITEM_BACK;
                }
                addCand(now, &nowN, R.sumE[i].hash, SUM_ITEM, what);
            }
        }
    }
    return nowN;
}

/* the owner's digest against this game's room */
static void sumCheck(void) {
    Cand now[CAND_MAX];
    int nowN, i, acted = 0, healedNow = 0;
    int32_t theirs, ours;
    char line[240];
    size_t ln = 0;
    R.sumNew = 0;
    if (gp == NULL || ssBattleBusy() || ssRoomOwnScene() || (!marioChkKey() && !ssScenePulled() && !portStateSyncCoopGuest())) {
        R.prevOk = 0; /* (this player's own talk or scene: the room's NPCs its own meanwhile) */
        return;
    }
    if (ssNewsWaiting()) {
        /* (the owner's word on what went, reliable, waits in this game's own queue for a scene's end while the
           digests come: two compared in the frames around that end found "an item here is gone there" just before
           the queue was read, online_story_60_bobbery) */
        R.prevOk = 0;
        return;
    }
    nowN = sumDiff(now);
    /* the defeats record, both ways */
    theirs = R.sum.mask & ~mine.s.mask;
    ours = mine.s.mask & ~R.sum.mask;
    if (R.prevOk && R.frame - R.prevAt < SUM_IN_A_ROW) {
        const int32_t theirsNow = theirs & R.prevTheirs, oursNow = ours & R.prevMine;
        for (i = 0; i < nowN; i++) {
            const Cand* c = &now[i];
            if (!wasCand(c)) {
                continue;
            }
            if (c->what == D_OBJ_LOST || c->what == D_ITEM_LOST || toldOut(c)) {
                if (!lostSaid(c->hash)) {
                    R.unhealed++;
                    ssLog("room: the owner's %s %08x isn't in this game's room and can't be made here: left as is",
                          c->kind == SUM_MOBJ ? "object" : "item", c->hash);
                }
                continue;
            }
            if (c->what == D_ITEM_BACK) {
                /* (not a drift: the owner's room made an item again by its own events (a scene putting it back),
                   which a game following that scene doesn't run. Made here as the owner's other changes are
                   followed ("taken by the other player: gone here too"), logged by heal) */
                R.healed += (unsigned)heal(c);
                continue;
            }
            acted++;
            if (ln < sizeof(line) - 64) {
                ln += (size_t)snprintf(line + ln, sizeof(line) - ln, "%s%s (%08x)", ln ? "; " : "",
                                       candWords(c->what), c->hash);
            }
        }
        if (theirsNow != 0 && ln < sizeof(line) - 64) {
            ln += (size_t)snprintf(line + ln, sizeof(line) - ln, "%sdefeats recorded there, not here (%08x)",
                                   ln ? "; " : "", (unsigned)theirsNow);
        }
        if (oursNow != 0 && ln < sizeof(line) - 64) {
            ln += (size_t)snprintf(line + ln, sizeof(line) - ln, "%sdefeats recorded here, not there (%08x)",
                                   ln ? "; " : "", (unsigned)oursNow);
        }
        acted += (theirsNow != 0) + (oursNow != 0);
        if (acted > 0) {
            R.drifts += (unsigned)acted;
            ssLog("DRIFT room %s: %s (the owner's digest: %u enemies, %u objects, %u items; this game's: %u, %u, %u)",
                  gp->currentMapName, ln ? line : "?", (unsigned)R.sum.n[0], (unsigned)R.sum.n[1],
                  (unsigned)R.sum.n[2], (unsigned)mine.s.n[0], (unsigned)mine.s.n[1], (unsigned)mine.s.n[2]);
            for (i = 0; i < nowN; i++) {
                const Cand* c = &now[i];
                if (c->what != D_OBJ_LOST && c->what != D_ITEM_LOST && c->what != D_ITEM_BACK && wasCand(c) &&
                    !toldOut(c)) {
                    healedNow += heal(c);
                }
            }
            if (theirsNow != 0) {
                const int32_t added = recordDead(gp->currentMapName, theirsNow);
                killByMask(added != 0 ? added : theirsNow, "recorded in the owner's room");
                healedNow++;
            }
            if (oursNow != 0 && copyOnly()) {
                /* (a guest's copy with an enemy gone that the host's world still has: the room made again with it) */
                FieldBattleData* fb = fbatGetPointer();
                fb->deadInfo[0].mask &= ~oursNow;
                deadMaskSeen();
                ssCoopRoomAgain();
                healedNow++;
            } else if (oursNow != 0) {
                DeadMsg m;
                memset(&m, 0, sizeof(m));
                snprintf(m.map, sizeof(m.map), "%s", gp->currentMapName);
                m.mask = mine.s.mask;
                ssNetSendRel(SS_R_NPC_DEAD, &m, sizeof(m));
                ssLog("room: %s's defeats record %08x told the owner's game again", m.map, (unsigned)m.mask);
                healedNow++;
            }
            R.healed += (unsigned)healedNow;
            ssLog("room: drift in %s healed: %d of %d (this session: %u found, %u healed)", gp->currentMapName,
                  healedNow, acted, R.drifts, R.healed);
        }
    }
    memcpy(R.prev, now, (size_t)nowN * sizeof(Cand));
    R.prevN = nowN;
    R.prevTheirs = theirs;
    R.prevMine = ours;
    R.prevAt = R.frame;
    R.prevOk = 1;
}

/* ---- the host's room as this game comes into it ----
 * The news of what went (SS_R_NPC_DEAD, _ITEM_GONE, _MOBJ_GONE) is said once, as it happens, for the games in the
 * room then. A co-op guest coming into it later (behind the host, its room loaded again, back from a battle, a link
 * that dropped) makes the room by its own set-up, with all that already went in the host's: enemies up again, coins
 * and bricks back, till two digests in a row (5 s) healed them as a drift. So a guest asks the host as it comes in
 * and has its room as the host's from the answer: nothing drifted, the room was never told. It comes in the order of
 * the news itself, and until then the digests aren't compared. A host that doesn't answer (0.7.0): the digests
 * alone, as before */
#define STATE_ASK_MS 1000    /* asked again (the host loading, or in a battle: it answers when it's in the field) */
#define STATE_GIVE_UP_MS 10000

typedef struct AskMsg {
    char map[16];
    uint32_t id;
} AskMsg;

static void stateForget(void) {
    R.stateHave = 0;
    R.stateId = 0;
    R.sumNew = R.prevOk = 0;
}

static void stateAskFrame(void) {
    static uint32_t sId;
    const unsigned long long now = ssNetMs();
    AskMsg m;
    if (R.stateHave || !R.itemBaseSet || (!R.following && sLoadFrames < 4 * ITEM_BASE_FRAMES)) {
        return; /* (its set-up done first, and the owner's NPCs known: which enemies are the owner's) */
    }
    if (ssBattleBusy() || ssNewsWaiting() || ssRoomOwnScene()) {
        R.stateSince = now; /* (the answer would wait with the other news for the scene's end: asked then) */
        return;
    }
    if (R.stateId == 0) {
        R.stateId = ++sId;
        R.stateSince = now;
    } else if (now - R.stateSince > STATE_GIVE_UP_MS) {
        R.stateHave = 1;
        ssLog("room: no word from the host on %s as it is there: its digests alone", gp->currentMapName);
        return;
    } else if (now - R.stateAt < STATE_ASK_MS) {
        return;
    }
    R.stateAt = now;
    memset(&m, 0, sizeof(m));
    snprintf(m.map, sizeof(m.map), "%s", gp->currentMapName);
    m.id = R.stateId;
    ssNetSendRelTo(1, SS_R_ROOM_ASK, &m, sizeof(m));
}

/* the host: a guest's in this room, its own set up */
void ssRoomAskRel(int from, const uint8_t* p, size_t n) {
    static struct {
        uint32_t id;
        SumBuf b;
    } out;
    AskMsg m;
    int k;
    if (!ssNetIsHost() || n < sizeof(m)) {
        return;
    }
    memcpy(&m, p, sizeof(m));
    m.map[15] = '\0';
    if (!sameMap(m.map) || seqGetSeq() != SEQ_GAME || seqCheckSeq() || gp->inBattle ||
        sLoadFrames < ITEM_BASE_FRAMES) {
        return; /* (asked again) */
    }
    k = sumBuild(&out.b.s, out.b.e);
    out.id = m.id;
    ssNetSendRelTo(from, SS_R_ROOM_STATE, &out,
                   sizeof(out.id) + sizeof(RoomSum) + (size_t)k * sizeof(SumEntry));
    ssLog("room: %s as it is here to player %d: %u enemies, %u objects, %u items, defeats %08x", m.map, from,
          (unsigned)out.b.s.n[0], (unsigned)out.b.s.n[1], (unsigned)out.b.s.n[2], (unsigned)out.b.s.mask);
}

#ifndef TTYD_BACKEND_AURORA
/* the fuzzer's (statesync_fuzz_pc.inc): the answer this guest waits for, as the host would give it, to out (4 KB):
   its length, 0 none here */
size_t ssRoomStateNext(uint8_t* out) {
    static SumEntry e[SUM_MAX];
    RoomSum s;
    int k;
    if (ssNetIsHost() || gp == NULL || seqGetSeq() != SEQ_GAME || gp->inBattle) {
        return 0;
    }
    k = sumBuild(&s, e);
    if (sizeof(R.stateId) + sizeof(s) + (size_t)k * sizeof(SumEntry) > 4096) {
        return 0;
    }
    R.stateHave = 0; /* (as if it had just come in) */
    memcpy(out, &R.stateId, sizeof(R.stateId));
    memcpy(out + sizeof(R.stateId), &s, sizeof(s));
    memcpy(out + sizeof(R.stateId) + sizeof(s), e, (size_t)k * sizeof(SumEntry));
    return sizeof(R.stateId) + sizeof(s) + (size_t)k * sizeof(SumEntry);
}
#endif

void ssRoomStateRel(const uint8_t* p, size_t n) {
    uint32_t id;
    RoomSum s;
    Cand now[CAND_MAX];
    int nowN, i, healed = 0;
    int32_t theirs;
    if (n < sizeof(id) + sizeof(RoomSum) || gp == NULL || seqGetSeq() != SEQ_GAME || gp->inBattle) {
        return;
    }
    memcpy(&id, p, sizeof(id));
    memcpy(&s, p + sizeof(id), sizeof(s));
    s.h.map[15] = '\0';
    if (ssRoomOwnScene() || R.stateHave || R.reload || id != R.stateId || !sameMap(s.h.map)) {
        return; /* (an earlier stay's, or a second answer; or in a scene of this game's own: asked again after it) */
    }
    if (s.h.count > SUM_MAX || n < sizeof(id) + sizeof(RoomSum) + s.h.count * sizeof(SumEntry) ||
        (uint32_t)s.n[0] + s.n[1] + s.n[2] != s.h.count) {
        ssLog("room: the host's room dropped (its counts don't add up)");
        return;
    }
    R.sum = s;
    memcpy(R.sumE, p + sizeof(id) + sizeof(RoomSum), s.h.count * sizeof(SumEntry));
    R.stateHave = 1;
    R.sumNew = R.prevOk = 0;
    nowN = sumDiff(now);
    for (i = 0; i < nowN; i++) {
        /* (what went or was used there; one this game hasn't and can't make waits for the digests, which say so) */
        if (now[i].what == D_ENEMY_DEAD || now[i].what == D_OBJ_GONE || now[i].what == D_OBJ_USED ||
            now[i].what == D_ITEM_GONE) {
            healed += heal(&now[i]);
        }
    }
    theirs = R.sum.mask & ~mine.s.mask;
    if (theirs != 0) {
        const int32_t added = recordDead(gp->currentMapName, theirs);
        killByMask(added != 0 ? added : theirs, "recorded in the owner's room");
        healed++;
    }
    ssLog("room: %s as the host's room is now: %d that went or changed there before this game came in", s.h.map,
          healed);
}

void ssRoomDesyncCounts(unsigned* found, unsigned* healed, unsigned* unhealed) {
    *found = R.drifts;
    *healed = R.healed;
    *unhealed = R.unhealed;
}

/* ---- tests: this game's room put wrong on purpose ($TTYD_SYNC_CORRUPT, port/statesync.h) ---- */

#define CORRUPT_MAX 8
static struct {
    char kind[16];
    char arg[32];
    unsigned at;
    int done;
} sCorrupt[CORRUPT_MAX];
static int sCorruptN = -1;

int ssCorruptDue(const char* kind, unsigned when, char* arg, size_t cap) {
    int i;
    if (sCorruptN < 0) {
        const char* env = getenv("TTYD_SYNC_CORRUPT");
        sCorruptN = 0;
        while (env != NULL && *env && sCorruptN < CORRUPT_MAX) {
            const char* end = strchr(env, ',');
            const size_t len = end != NULL ? (size_t)(end - env) : strlen(env);
            char one[64];
            char *at, *colon;
            snprintf(one, sizeof(one), "%.*s", (int)(len < sizeof(one) - 1 ? len : sizeof(one) - 1), env);
            at = strchr(one, '@');
            if (at != NULL) {
                *at = '\0';
                colon = strchr(one, ':');
                if (colon != NULL) {
                    *colon = '\0';
                }
                snprintf(sCorrupt[sCorruptN].kind, sizeof(sCorrupt[0].kind), "%s", one);
                snprintf(sCorrupt[sCorruptN].arg, sizeof(sCorrupt[0].arg), "%s", colon != NULL ? colon + 1 : "");
                sCorrupt[sCorruptN].at = (unsigned)strtoul(at + 1, NULL, 10);
                sCorrupt[sCorruptN].done = 0;
                ssLog("test: corrupt: %s%s%s at %u", sCorrupt[sCorruptN].kind, colon != NULL ? ":" : "",
                      sCorrupt[sCorruptN].arg, sCorrupt[sCorruptN].at);
                sCorruptN++;
            }
            env = end != NULL ? end + 1 : NULL;
        }
    }
    for (i = 0; i < sCorruptN; i++) {
        if (!sCorrupt[i].done && !strcmp(sCorrupt[i].kind, kind) && when >= sCorrupt[i].at) {
            sCorrupt[i].done = 1;
            if (arg != NULL && cap > 0) {
                snprintf(arg, cap, "%s", sCorrupt[i].arg);
            }
            return 1;
        }
    }
    return 0;
}

static void corruptFrame(void) {
    char arg[32];
    if (ssCorruptDue("mobj_gone", R.frame, arg, sizeof(arg))) {
        MapObjectEntry* m = mobjNameToPtrNoAssert(arg);
        if (m == NULL) {
            ssLog("test: corrupt: no object %s here", arg);
        } else {
            GoneMsg g;
            int k;
            for (k = 0; k < R.mobjSeenN; k++) {
                if (!strcmp(R.mobjSeen[k].name, arg)) {
                    R.mobjSeen[k].name[0] = '\0'; /* (its word never goes) */
                }
            }
            memset(&g, 0, sizeof(g));
            snprintf(g.map, sizeof(g.map), "%s", gp->currentMapName);
            snprintf(g.name, sizeof(g.name), "%s", arg);
            goneAdd(SUM_MOBJ, &g, 1, NULL); /* (gone here: as a word lost on the way) */
            mobjDelete(arg);
            ssLog("test: corrupt: object %s deleted here, unsaid", arg);
        }
    }
    if (ssCorruptDue("item_gone", R.frame, arg, sizeof(arg))) {
        ItemWork* iw = portItemGetWork();
        int i, done = 0;
        for (i = 0; iw != NULL && i < iw->count && !done; i++) {
            ItemEntry* it = &iw->entries[i];
            if ((it->flags & ITEM_FLAG_USED) && !strcmp(it->name, arg)) {
                GoneMsg g;
                int k;
                memset(&g, 0, sizeof(g));
                snprintf(g.map, sizeof(g.map), "%s", gp->currentMapName);
                snprintf(g.name, sizeof(g.name), "%s", it->name);
                g.id = it->itemId;
                g.x = it->position.x;
                g.y = it->position.y;
                g.z = it->position.z;
                for (k = 0; k < R.itemSeenN; k++) {
                    if (!strcmp(R.itemSeen[k].name, arg)) {
                        R.itemSeen[k].name[0] = '\0';
                    }
                }
                if (namedItem(it)) {
                    ItemKept kept;
                    itemKeep(&kept, it);
                    goneAdd(SUM_ITEM, &g, 1, &kept); /* (as this game's own, its word lost on the way) */
                }
                itemDelete(arg);
                done = 1;
            }
        }
        if (done) {
            ssLog("test: corrupt: item %s deleted here, unsaid", arg);
        } else {
            ssLog("test: corrupt: no item %s here", arg);
        }
    }
    if (ssCorruptDue("npc_dead", R.frame, arg, sizeof(arg))) {
        NpcWork* w = npcs();
        int i, done = 0;
        for (i = 0; w != NULL && i < w->total && i < NPC_SLOTS && !done; i++) {
            NpcEntry* npc = &w->entries[i];
            if (!(npc->flags & NPC_FLAG_USED) || (npc->jumpFlags & NPC_STATUS_DEAD)) {
                continue;
            }
            if (!strcmp(arg, "enemy") ? enemyAlive(npc) : !strcmp(npc->description, arg)) {
                thaw(i, npc);
                R.npcSeen[i].alive = 0; /* (its word never goes) */
                npcGroupDead(npc, 0);
                deadMaskSeen();
                ssLog("test: corrupt: %s defeated here, unsaid", safe(npc->description));
                done = 1;
            }
        }
        if (!done) {
            ssLog("test: corrupt: no NPC %s alive here", arg);
        }
    }
    if (ssCorruptDue("mask_clear", R.frame, arg, sizeof(arg))) {
        FieldBattleData* fb = fbatGetPointer();
        int i;
        for (i = 0; fb != NULL && i < 64; i++) {
            if (!strncmp(fb->deadInfo[i].mapName, gp->currentMapName, 16)) {
                ssLog("test: corrupt: %s's defeats record %08x forgotten here, unsaid", gp->currentMapName,
                      (unsigned)fb->deadInfo[i].mask);
                fb->deadInfo[i].mask = 0;
                break;
            }
        }
        deadMaskSeen();
    }
}

/* ---- the frame ---- */

void ssRoomReset(void) {
    if (R.following) {
        ssLog("room: left %s", R.map);
    }
    R.following = 0;
    R.owner = 0;
    memset(R.puppet, 0, sizeof(R.puppet)); /* (the room's NPCs are gone with it) */
    memset(R.frozen, 0, sizeof(R.frozen));
    memset(R.held, 0, sizeof(R.held));
    memset(sPressed, 0, sizeof(sPressed));
    memset(R.npcSeen, 0, sizeof(R.npcSeen));
    R.mobjSeenN = R.itemSeenN = 0;
    R.npcN = R.mobjN = 0;
    R.npcAt = 0;
    /* (the room's digest: the next room's own) */
    memset(R.known, 0, sizeof(R.known));
    R.itemBaseN = R.itemBaseSet = R.itemBaseFrames = 0;
    memset(R.gone, 0, sizeof(R.gone));
    R.goneNext = 0;
    R.sumNew = R.prevN = R.prevOk = R.lostSaidN = 0;
    stateForget();
    R.laterCount = 0;
    memset(&R.npcTail, 0, sizeof(R.npcTail));
    memset(&R.mobjTail, 0, sizeof(R.mobjTail));
    R.smooth = 0;
    portNpcSmoothRoom(&N.s);
    N.got = 0;
    if (gp != NULL) {
        snprintf(R.map, sizeof(R.map), "%s", gp->currentMapName);
    }
}

static void roomFrame(unsigned frame, int peerHere, int iOwn);

/* ---- a guest's touch judged by the enemies where it saw them (port/seen_touch.h) ---- */

int ssCoopSeatSeen(int seat, int newest, uint32_t* seen, uint32_t* epoch); /* statesync_coop_pc.inc: seats 2 to 4 */
int ssMarioSeatSeen(uint32_t* seen, uint32_t* epoch);                      /* statesync_mario_pc.inc: a guest's Mario */
int ssCoopSeatSilent(int seat, uint32_t* ms, int* still);                  /* how long nothing was heard of it */
int ssMarioSeatSilent(uint32_t* ms);

static struct {
    PortSeenPast past;
    PortSeenLag lag[5], strike[5]; /* by seat; an action's comes sooner than its character's place */
    struct {
        NpcEntry* npc;
        Vec at;
    } moved[PORT_SEEN_FOES];
    int n, now; /* how many are moved, for which seat (PORT_SEEN_STRIKE with it), 0 nobody's */
    NpcEntry* hit;
    Vec hitAt;
    unsigned hitFrame;
    unsigned judged, back; /* (the log's) touches, of these by a place in the past */
} T;

static void seenFoe(PortSeenFoe* f, const NpcEntry* npc, int slot) {
    f->id = nameHash(npc->description, slot + 1) | 1u;
    f->p[0] = npc->position.x, f->p[1] = npc->position.y, f->p[2] = npc->position.z;
    f->alive = !(npc->jumpFlags & NPC_STATUS_DEAD);
}

static int seenIsFoe(const NpcEntry* npc) {
    return (npc->flags & (NPC_FLAG_USED | NPC_FLAG_ACTIVE | NPC_FLAG_ENEMY)) ==
           (NPC_FLAG_USED | NPC_FLAG_ACTIVE | NPC_FLAG_ENEMY);
}

/* the host, each frame's end */
static void seenFrame(void) {
    static PortSeenFoe foe[PORT_SEEN_FOES];
    NpcWork* w = npcs();
    int i, n = 0;
    portSeenTouchEnd(0); /* (never left moved: every Begin has its End) */
    if (!ssNetIsHost() || !portOnl(PORT_ONL_NPC) || w == NULL || seqGetSeq() != SEQ_GAME) {
        return;
    }
    for (i = 0; i < w->total && n < PORT_SEEN_FOES; i++) {
        if (seenIsFoe(&w->entries[i])) {
            seenFoe(&foe[n++], &w->entries[i], i);
        }
    }
    portSeenPastRecord(&T.past, (uint32_t)ssNetMs(), nameHash(gp->currentMapName, 0), foe, n);
}

static void seenBack(void) {
    while (T.n > 0) {
        T.n--;
        T.moved[T.n].npc->position = T.moved[T.n].at;
    }
    T.now = 0;
}

int portSeenTouchBegin(int seat) {
    const int was = T.now, who = seat & 7, strike = (seat & PORT_SEEN_STRIKE) != 0;
    const uint32_t now = (uint32_t)ssNetMs();
    NpcWork* w;
    uint32_t seen, epoch;
    int i, lag;
    seenBack();
    if (who < 1 || who > 4 || !ssNetIsHost() || !portOnl(PORT_ONL_NPC) || (w = npcs()) == NULL) {
        return was;
    }
    if (!(who == 1 ? ssMarioSeatSeen(&seen, &epoch) : ssCoopSeatSeen(who, strike, &seen, &epoch))) {
        seen = epoch = 0;
    }
    lag = portSeenLag(strike ? &T.strike[who] : &T.lag[who], now, seen, epoch);
    T.now = seat;
    for (i = 0; lag > 0 && i < w->total && T.n < PORT_SEEN_FOES; i++) {
        NpcEntry* npc = &w->entries[i];
        PortSeenFoe f;
        float p[3];
        if (!seenIsFoe(npc)) {
            continue;
        }
        seenFoe(&f, npc, i);
        if (portSeenPlace(&T.past, now, lag, &f, p)) {
            T.moved[T.n].npc = npc;
            T.moved[T.n++].at = npc->position;
            npc->position.x = p[0], npc->position.y = p[1], npc->position.z = p[2];
        }
    }
    return was;
}

int portSeenTouchQuiet(int seat) {
    uint32_t ms = 0;
    int still = 0;
    if (!ssNetIsHost() || !portOnl(PORT_ONL_NPC) ||
        !(seat == 1 ? ssMarioSeatSilent(&ms) : ssCoopSeatSilent(seat, &ms, &still))) {
        return 0;
    }
    return portSeenQuiet(ms, still);
}

void portSeenTouchHit(NpcEntry* npc) {
    int i;
    T.hit = NULL;
    for (i = 0; npc != NULL && i < T.n; i++) {
        if (T.moved[i].npc == npc) {
            T.hit = npc;
            T.hitAt = npc->position;
            T.hitFrame = R.frame;
        }
    }
}

void portSeenTouchEnd(int was) {
    seenBack();
    if (was != 0) {
        portSeenTouchBegin(was);
    }
}

void portSeenTouchTaken(NpcEntry* npc) {
    if (!ssNetIsHost() || !portOnl(PORT_ONL_NPC) || npc == NULL) {
        return;
    }
    T.judged++;
    if (npc == T.hit && R.frame - T.hitFrame <= 1) {
        const float dx = T.hitAt.x - npc->position.x, dz = T.hitAt.z - npc->position.z;
        T.back++;
        ssLog("room: %s touched where its player saw it, %.0f units from here: the fight begins there (%u of %u so)",
              safe(npc->description), sqrtf(dx * dx + dz * dz), T.back, T.judged);
        npc->position = T.hitAt;
    }
    T.hit = NULL;
}

/* tests: $TTYD_NPC_TRACE_NOFIGHT=1: an enemy that touches a player, or is struck, starts no battle: the touch goes in the
   trace alone, so that a run by enemies goes on for its whole time. npcdrv.c fbatEncountCheck asks for every touch */
static struct {
    char name[32];
    uint32_t kind;
    int seat; /* another player's character's, not Mario's */
} sTouch;
NpcEntry* portNpcTraceTouch(NpcEntry* npc, const u32* kind);
NpcEntry* portNpcTraceTouch(NpcEntry* npc, const u32* kind) {
    static int sNo = -1;
    if (sNo < 0) {
        const char* v = getenv("TTYD_NPC_TRACE_NOFIGHT");
        sNo = v != NULL && *v == '1';
        if (sNo) {
            ssLog("room: test: enemies' touches start no battle");
        }
    }
    if (!sNo || npc == NULL) {
        return npc;
    }
    snprintf(sTouch.name, sizeof(sTouch.name), "%s", npc->description);
    sTouch.kind = kind != NULL ? *kind : 0;
    sTouch.seat = portCoopTouchedBy(npc);
    portCoopTouchForget();
    return NULL;
}

/* tests: $TTYD_NPC_TRACE=<file>: each field frame with another player here, where this game has the NPCs, Mario and
   the partner, by this computer's clock (two games on one computer: the one's against the other's,
   tools/port/npc_trace.py) */
static struct {
    char path[1024], text[65536];
    size_t n;
    int read, frames;
} sTrace;

static void traceOut(const char* fmt, ...) {
    va_list ap;
    int n;
    va_start(ap, fmt);
    n = vsnprintf(sTrace.text + sTrace.n, sizeof(sTrace.text) - sTrace.n, fmt, ap);
    va_end(ap);
    if (n > 0 && (size_t)n < sizeof(sTrace.text) - sTrace.n) {
        sTrace.n += (size_t)n;
    }
}

/* (handed to the writer thread twice a second: written here, the PC's busy disk held the frame for seconds) */
static void npcTrace(int own) {
    NpcWork* w = npcs();
    const MarioWork* mario = marioGetPtr();
    int i;
    if (!sTrace.read) {
        const char* path = getenv("TTYD_NPC_TRACE");
        sTrace.read = 1;
        if (path != NULL && *path != '\0') {
            snprintf(sTrace.path, sizeof(sTrace.path), "%s", path);
            portBgReplace(sTrace.path, "", 0);
        }
    }
    if (sTrace.path[0] == '\0' || w == NULL || mario == NULL || seqGetSeq() != SEQ_GAME) {
        return;
    }
    traceOut("F %llu %u %d %s\nM %.2f %.2f %.2f\n", ssNetMs(), R.frame, own, gp->currentMapName, mario->position.x,
            mario->position.y, mario->position.z);
    for (i = 0; i < 2; i++) {
        const PartyEntry* p = partyGetPtr(i);
        if (p != NULL) {
            traceOut("P %d %.2f %.2f %.2f %.1f %.1f\n", i, p->position.x, p->position.y, p->position.z,
                    p->width > 0.0f ? p->width : 24.0f, p->height > 0.0f ? p->height : 24.0f); /* (as portCoopFieldTouch) */
        }
    }
    for (i = 0; i < w->total; i++) {
        const NpcEntry* n = &w->entries[i];
        if ((n->flags & NPC_FLAG_USED) && (n->flags & NPC_FLAG_ACTIVE)) {
            const char* a = strrchr(n->currentAnim, '_');
            traceOut("N %s %.2f %.2f %.2f %d %s %.1f %.1f\n", safe(n->description), n->position.x, n->position.y,
                    n->position.z,
                    ((n->jumpFlags & NPC_STATUS_DEAD) ? 1 : 0) | ((n->flags & NPC_FLAG_HIDDEN) ? 2 : 0) |
                        ((n->flags & NPC_FLAG_ENEMY) ? 4 : 0),
                    a != NULL && a - n->currentAnim >= 1 ? a - 1 : "-", n->width, n->height);
        }
    }
    if (sTouch.name[0] != '\0') {
        traceOut("T %s %u %d\n", safe(sTouch.name), (unsigned)sTouch.kind, sTouch.seat);
        sTouch.name[0] = '\0';
    }
    if (++sTrace.frames >= 30 || sTrace.n > sizeof(sTrace.text) / 2) {
        portBgAppend(sTrace.path, sTrace.text, sTrace.n);
        sTrace.n = 0;
        sTrace.frames = 0;
    }
}

void ssRoomFrame(unsigned frame, int peerHere, int iOwn) {
    roomFrame(frame, peerHere, iOwn);
    seenFrame();
    if (peerHere) {
        npcTrace(iOwn);
    }
    sFrameMs = ssNetMs();
}

static void roomFrame(unsigned frame, int peerHere, int iOwn) {
    const int wasOwner = R.owner; /* (last frame's) */
    R.frame = frame;
    R.owner = 0;
    if (seqGetSeq() == SEQ_MAP_CHANGE) {
        R.reload = 1;
        sLoadFrames = 0;
        sOwnedSinceLoad = 0;
    }
    if (gp == NULL || seqGetSeq() != SEQ_GAME || gp->inBattle) {
        if (gp != NULL && (gp->inBattle || seqGetSeq() == SEQ_BATTLE)) {
            stateForget(); /* (what goes in the host's room meanwhile: asked for again back in the field) */
        }
        return;
    }
    if (sLoadFrames < 0x7FFFFFFFu) {
        sLoadFrames++;
    }
    if (iOwn) {
        sOwnedSinceLoad = 1;
    }
    if (strncmp(R.map, gp->currentMapName, 16) != 0 || R.reload) {
        /* (the same room entered again (a fall's way back in, a co-op guest's room as the host's file has it) is a
           new room too: what the last one had wasn't "gone here", sent to the others as taken: an open-world
           guest's room entered again sent its seed's item as gone, online_coop_guest_open_file) */
        R.reload = 0;
        laterForget(); /* (the room as it is now is asked for: stateAskFrame) */
        ssRoomReset();
    }
    laterFrame();
    goneFrame(); /* (what went in the other game's room as this game was coming into it) */
    forgetFreedSlots();
    if (!R.itemBaseSet && ++R.itemBaseFrames >= ITEM_BASE_FRAMES) {
        /* the room's own named items: those its set-up placed, whoever owns the room. Taken at the first
           digest compared, a room this game owned first and lost later (another player came in while this one
           fought: both claimed it, the lower number kept it) counted what this game's own events had made
           meanwhile as the room's: a block's POW Block, hit here, then "an item here is gone there", taken
           away (DRIFT, the online soak's seed 202) */
        ItemWork* iw = portItemGetWork();
        int i;
        R.itemBaseSet = 1;
        if (!ownItemsAreBase()) {
            ssLog("room: %s's record started afresh in a room this game ran: its own items aren't the room's (the "
                  "owner's digest says which are)", gp->currentMapName);
            iw = NULL;
        }
        for (i = 0; iw != NULL && i < iw->count; i++) {
            const ItemEntry* it = &iw->entries[i];
            if ((it->flags & ITEM_FLAG_USED) && namedItem(it)) {
                itemBaseAdd(itemHash(it->name, it->itemId));
            }
        }
    }
    if (ssNetConnected()) {
        /* what went here (in any room: the other game records it for when it comes) */
        watchNpcs();
        watchItems();
        watchMobjs();
        corruptFrame(); /* (tests: this game's room put wrong on purpose, $TTYD_SYNC_CORRUPT) */
    }
    posesHeld();
    if (portNpcKeep(&R.keep, (uint32_t)ssNetMs(), R.following && !peerHere, iOwn, !ssNetIsHost() && !ssNetLinked(1))) {
        /* (the link is down for a moment and this player's seat is kept (statesync_hold_pc.inc): the room stays the
           owner's. The NPCs end the way they were on, then stand; the owner's lists take them on from there) */
        static uint32_t sSaid;
        if (sSaid != R.keep.since) {
            sSaid = R.keep.since;
            ssLog("room: the link is down a moment: %s's NPCs stay the host's", R.map);
        }
        stateForget();
        if (R.smooth && R.npcN > 0 && frame - R.npcAt < 60) {
            npcsFrame();
            follow();
        }
        return;
    }
    if (!peerHere || iOwn) {
        if (R.following) {
            thawAll();
        }
        stateForget(); /* (not following: no owner's digest to compare; the owner's room asked for once it is) */
        if (peerHere && iOwn) {
            if (!wasOwner) {
                sSent.npcsLen = sSent.mobjsLen = 0; /* (owning it afresh: the lists go at once, never held back) */
            }
            R.owner = 1;
            if (frame % NPC_EVERY == 0) {
                sendNpcs();
            }
            if (frame % MOBJ_EVERY == 0) {
                sendMobjs();
            }
            if (frame % SUM_EVERY == 0) {
                sendSum();
            }
        }
        return;
    }
    /* the other game owns this room: its NPCs (a list not too old) and objects */
    npcsLater();
    if (R.smooth) {
        npcsFrame();
        if (npcsOwnNow()) {
            posesGoOn();
        }
    }
    if (R.npcN > 0 && frame - R.npcAt < 60) {
        puppets();
        follow();
    }
    followMobjs();
    if (portStateSyncCoopGuest() && !R.stateHave) {
        stateAskFrame();
        if (!R.stateHave) {
            R.sumNew = R.prevOk = 0;
        }
    }
    if (R.sumNew) {
        sumCheck(); /* (the owner's room's digest: what differs at two in a row healed here) */
    }
    if (R.following && frame % 120 == 0) {
        int i;
        ssLog("room: following %s: %d NPCs of theirs, %u updates", R.map, R.npcN, R.applied);
        if (R.smooth) {
            ssLog("room: %u lists taken, %u corrections, %u moves at once, drawn %d ms later than the owner's Mario",
                  (unsigned)N.s.taken, (unsigned)N.s.corrected, (unsigned)N.s.jumps, (int)N.s.later);
        }
        for (i = 0; i < R.npcN && i < 3; i++) {
            NpcEntry* npc = npcNameToPtr_NoAssert(R.npc[i].name);
            if (npc != NULL) {
                ssLog("room: NPC %s here at (%.1f, %.1f, %.1f) %s, theirs (%.1f, %.1f, %.1f)", safe(R.npc[i].name),
                      npc->position.x, npc->position.y, npc->position.z, npc->currentAnim, R.npc[i].x, R.npc[i].y,
                      R.npc[i].z);
            }
        }
    }
}

/* the owner's list (checked) as this game's to follow from this frame */
static void npcsTake(const NpcSync* list, int n, uint32_t ms) {
    memcpy(R.npc, list, (size_t)n * sizeof(NpcSync));
    R.npcN = n;
    R.npcAt = R.frame;
    R.npcMs = ms;
}

/* the moment (the owner's clock) the room's NPCs are drawn at on this screen now; 0 none followed */
int ssRoomDrawnMoment(uint32_t* ms) {
    if (!R.following || (R.smooth ? !N.s.framed : R.npcMs == 0)) {
        return 0;
    }
    *ms = R.smooth ? N.s.at : R.npcMs;
    return 1;
}

/* a room's lists that came together: the next one, NPC_EVERY frames after the last taken */
static void npcsLater(void) {
    if (R.laterCount > 0 && R.frame - R.npcAt >= NPC_EVERY) {
        npcsTake(R.later[R.laterHead], R.laterN[R.laterHead], R.laterMs[R.laterHead]);
        R.laterHead = (R.laterHead + 1) % NPC_LATER;
        R.laterCount--;
    }
}

void ssRoomMessage(int type, const uint8_t* p, size_t n) {
    ListHead h;
    if (n < sizeof(ListHead)) {
        return;
    }
    memcpy(&h, p, sizeof(h));
    h.map[15] = '\0';
    if (!sameMap(h.map)) {
        return;
    }
    if (type == SS_MSG_NPCS) {
        static NpcSync sIn[MAX_NPCS];
        const size_t c = h.count < MAX_NPCS ? h.count : MAX_NPCS;
        size_t i;
        ListTail tail;
        if (n < sizeof(ListHead) + c * sizeof(NpcSync) || 
            !tailIn(&tail, p, n, sizeof(ListHead) + c * sizeof(NpcSync), smoothOn())) {
            return;
        }
        R.npcTail = tail;
        memcpy(sIn, p + sizeof(ListHead), c * sizeof(NpcSync));
        if (smoothOn() && tail.parts >= 1) {
            for (i = 0; i < c; i++) {
                sIn[i].name[31] = sIn[i].anim[31] = sIn[i].model[31] = '\0';
                if (sIn[i].model[0] && !modelNameOk(sIn[i].model)) {
                    sIn[i].model[0] = '\0'; /* (no stand-in) */
                }
            }
            if (h.count <= MAX_NPCS) {
                npcsSmooth(&tail, sIn, (int)c);
            }
            return;
        }
        R.smooth = 0; /* (an older game's: its newest list, as it comes) */
        for (i = 0; i < c; i++) {
            NpcSync* s = &sIn[i];
            s->name[31] = s->anim[31] = s->model[31] = '\0';
            if (s->name[0] == '\0') {
                R.npcN = 0;
                R.laterCount = 0;
                ssLog("room: the owner's NPC list dropped (empty name)");
                return;
            }
            if (!sane(s->x) || !sane(s->y) || !sane(s->z) || !sane(s->dir)) {
                R.npcN = 0;
                R.laterCount = 0;
                ssLog("room: the owner's NPC list dropped (%s's place out of range)", safe(s->name));
                return;
            }
            if (s->model[0] && !modelNameOk(s->model)) {
                ssLog("room: the owner's %s has a model name not loaded here: no stand-in", safe(s->name));
                s->model[0] = '\0';
            }
        }
        if (ssNetRoom() && (R.laterCount > 0 || R.frame - R.npcAt < NPC_EVERY)) {
            /* (another of the owner's lists came in the same batch or just before: played out after it, as it
               was made; more than NPC_LATER behind, the oldest goes now, so they never lag far) */
            int k;
            if (R.laterCount == NPC_LATER) {
                npcsTake(R.later[R.laterHead], R.laterN[R.laterHead], R.laterMs[R.laterHead]);
                R.laterHead = (R.laterHead + 1) % NPC_LATER;
                R.laterCount--;
            }
            k = (R.laterHead + R.laterCount) % NPC_LATER;
            memcpy(R.later[k], sIn, c * sizeof(NpcSync));
            R.laterN[k] = (int)c;
            R.laterMs[k] = tail.parts != 0 ? tail.ms : ssRoomOwnerNewest();
            R.laterCount++;
            return;
        }
        npcsTake(sIn, (int)c, tail.parts != 0 ? tail.ms : ssRoomOwnerNewest());
    } else if (type == SS_MSG_MOBJS) {
        const size_t c = h.count < MAX_MOBJS ? h.count : MAX_MOBJS;
        size_t i;
        ListTail tail;
        if (n < sizeof(ListHead) + c * sizeof(MobjSync) || !tailIn(&tail, p, n, sizeof(ListHead) + c * sizeof(MobjSync), 0)) {
            return;
        }
        R.mobjTail = tail;
        memcpy(R.mobj, p + sizeof(ListHead), c * sizeof(MobjSync));
        for (i = 0; i < c; i++) {
            MobjSync* s = &R.mobj[i];
            s->name[15] = '\0';
            s->flags &= MOBJ_FLAG_HIDDEN | MOBJ_FLAG_INVISIBLE; /* (only these are the owner's to set) */
            if (!sane(s->x) || !sane(s->y) || !sane(s->z)) {
                R.mobjN = 0;
                ssLog("room: the owner's object list dropped (%s's place out of range)", safe(s->name));
                return;
            }
        }
        R.mobjN = (int)c;
        R.mobjNew = 1;
    } else if (type == SS_MSG_ROOM && n >= sizeof(RoomSum)) {
        RoomSum s;
        const size_t c = h.count;
        memcpy(&s, p, sizeof(s));
        if (c > SUM_MAX || n < sizeof(RoomSum) + c * sizeof(SumEntry) || (size_t)s.n[0] + s.n[1] + s.n[2] != c) {
            ssLog("room: the owner's digest dropped (its counts don't add up)");
            return;
        }
        s.h.map[15] = '\0';
        R.sum = s;
        memcpy(R.sumE, p + sizeof(RoomSum), c * sizeof(SumEntry));
        R.sumNew = 1;
    }
}

static void heldDead(int from, const char* map, int32_t mask);

/* the other game's defeats record for a map, joined with this game's: the defeats new here (by bit) */
static int32_t recordDead(const char* map, int32_t mask) {
    FieldBattleData* fb = fbatGetPointer();
    int i, empty = -1;
    if (fb == NULL || mask == 0 || !map[0]) {
        return 0;
    }
    for (i = 0; i < 64; i++) {
        if (!strncmp(fb->deadInfo[i].mapName, map, 16)) {
            const int32_t added = mask & ~fb->deadInfo[i].mask;
            if (added != 0) {
                fb->deadInfo[i].mask |= mask;
                ssLog("room: %s's defeats now %08x (the other game's)", map, fb->deadInfo[i].mask);
                if (i == 0) {
                    R.deadMask0 = fb->deadInfo[0].mask; /* (not sent back) */
                }
            }
            return added;
        }
        if (empty < 0 && i > 0 && fb->deadInfo[i].mapName[0] == '\0') {
            empty = i;
        }
    }
    if (empty > 0) {
        memset(&fb->deadInfo[empty], 0, sizeof(fb->deadInfo[empty]));
        snprintf(fb->deadInfo[empty].mapName, sizeof(fb->deadInfo[empty].mapName), "%s", map);
        fb->deadInfo[empty].mask = mask;
        ssLog("room: %s's defeats recorded %08x (the other game's)", map, mask);
        return mask;
    }
    return 0;
}

/* ---- when the enemies come back: one rule for every game ----
 * The game keeps a record per map of the enemies defeated there (deadInfo: who stays gone) and forgets records
 * as the player moves on (setupDataBase): every one when the area changes, and on the open field maps (hei,
 * gra, ...) all but the map's own and the one before it. A forgotten record's enemies are back the next time
 * the map loads. Each game forgetting by its own player's moves let the games disagree about a room both are
 * in: one game came back to a map its own rule had forgotten, its enemies back, while the game that owned the
 * room still had them gone; the room's digest found it and defeated them again, the next walk away forgot it
 * again, and so on for as long as they played (and one recorded only in the follower was told to the owner
 * and defeated there, its own rule having brought them back).
 * So online with others, no game forgets a record by its own rule alone. Each game keeps its own list of the
 * maps whose records its own rule still keeps (sKeep: the same steps as the game's on the table's names) and
 * tells the others when it changes (SS_R_DEAD_HELD, with its masks; again for a new session or a newcomer).
 * As a map loads, its record is kept if this game's own rule keeps it or another player's game keeps it by
 * theirs; else it's forgotten here, its enemies back, and the others forget it too (the same message names
 * it). So the enemies come back once every player has left them behind as the game would for one, and a room
 * two players share has the same record in both games. Records no player keeps are dropped from the table as
 * a map loads (the game's own forgetting, done once nobody keeps them). */
#define KEEP_MAX 64
typedef struct HeldEntry {
    char map[16];
    int32_t mask;
} HeldEntry;
typedef struct HeldHead {
    char back[16]; /* the map whose enemies this game just let come back ("" none) */
    uint32_t count;
} HeldHead;
static char sKeep[KEEP_MAX][16];                     /* this game's own rule's list, the newest first */
static char sHeldBy[SS_PLAYERS + 1][KEEP_MAX][16];   /* each other player's (theirs, as last told) */
static int sHeldN[SS_PLAYERS + 1];
static int32_t sHeldMask[SS_PLAYERS + 1][KEEP_MAX]; /* (each of those maps' defeats, as last told with the list) */

/* the defeats the other players' games keep for a map, joined (their lists, as last told: 0 none) */
static int32_t heldMaskOthers(const char* map) {
    int32_t m = 0;
    int p, i;
    for (p = 1; p <= SS_PLAYERS; p++) {
        if (!ssPlayerIn(p)) {
            continue;
        }
        for (i = 0; i < sHeldN[p]; i++) {
            if (!strncmp(sHeldBy[p][i], map, 16)) {
                m |= sHeldMask[p][i];
            }
        }
    }
    return m;
}

/* a defeat told since that player's list came: in the list too (it's taken whole by ssRoomDefeatsTaken) */
static void heldDead(int from, const char* map, int32_t mask) {
    int i;
    for (i = 0; from >= 1 && from <= SS_PLAYERS && i < sHeldN[from]; i++) {
        if (!strncmp(sHeldBy[from][i], map, 16)) {
            sHeldMask[from][i] |= mask;
        }
    }
}

static int keepHas(const char* map) {
    int i;
    for (i = 0; i < KEEP_MAX && sKeep[i][0]; i++) {
        if (!strncmp(sKeep[i], map, 16)) {
            return 1;
        }
    }
    return 0;
}

/* another player in the room keeps the map's record by their own game's rule: who (0 none) */
static int heldByOther(const char* map) {
    int p, i;
    for (p = 1; p <= SS_PLAYERS; p++) {
        if (!ssPlayerIn(p)) {
            continue;
        }
        for (i = 0; i < sHeldN[p]; i++) {
            if (!strncmp(sHeldBy[p][i], map, 16)) {
                return p;
            }
        }
    }
    return 0;
}

/* this game's list to the others: when the maps in it changed (its order alone isn't news), a map's enemies came
   back (back), or always (force: a new session, a newcomer) */
static void heldSend(const char* back, int force) {
    static char sSent[KEEP_MAX][16];
    FieldBattleData* fb = fbatGetPointer();
    uint8_t buf[sizeof(HeldHead) + KEEP_MAX * sizeof(HeldEntry)];
    HeldHead h;
    uint32_t n = 0;
    int i, k, same = 1;
    if (!ssNetConnected()) {
        return;
    }
    for (i = 0; i < KEEP_MAX && same; i++) {
        if (sKeep[i][0]) {
            for (k = 0; k < KEEP_MAX && strncmp(sSent[k], sKeep[i], 16) != 0; k++) {
            }
            same = k < KEEP_MAX;
        }
        if (sSent[i][0]) {
            same = same && keepHas(sSent[i]);
        }
    }
    if (same && !force && (back == NULL || !back[0])) {
        return;
    }
    memcpy(sSent, sKeep, sizeof(sSent));
    memset(&h, 0, sizeof(h));
    snprintf(h.back, sizeof(h.back), "%s", back != NULL ? back : "");
    for (i = 0; i < KEEP_MAX && sKeep[i][0]; i++) {
        HeldEntry e;
        memset(&e, 0, sizeof(e));
        memcpy(e.map, sKeep[i], 16);
        for (k = 0; fb != NULL && k < 64; k++) {
            if (!strncmp(fb->deadInfo[k].mapName, sKeep[i], 16)) {
                e.mask = fb->deadInfo[k].mask;
                break;
            }
        }
        memcpy(buf + sizeof(h) + n * sizeof(e), &e, sizeof(e));
        n++;
    }
    h.count = n;
    memcpy(buf, &h, sizeof(h));
    ssNetSendRel(SS_R_DEAD_HELD, buf, sizeof(h) + n * sizeof(HeldEntry));
}

void ssRoomHeldSend(void) {
    heldSend(NULL, 1);
}

void portDefeatsTableSet(void) {
    FieldBattleData* fb = fbatGetPointer();
    int i, n = 0;
    memset(sKeep, 0, sizeof(sKeep));
    for (i = 0; fb != NULL && i < 64; i++) {
        if (fb->deadInfo[i].mapName[0]) {
            memcpy(sKeep[n++], fb->deadInfo[i].mapName, 16);
            sKeep[n - 1][15] = '\0';
        }
    }
    heldSend(NULL, 0);
}

int portDefeatsMapLoad(const char* mapName, int recordMap, int rule) {
    FieldBattleData* fb = fbatGetPointer();
    int i, found, by;
    /* this game's own list, as the game's own steps take the table (setupDataBase): the map first, then forget */
    for (i = 0; i < KEEP_MAX; i++) {
        if (!sKeep[i][0] || !strncmp(sKeep[i], mapName, 16)) {
            break;
        }
    }
    found = i < KEEP_MAX && sKeep[i][0] != '\0';
    if (i == KEEP_MAX) {
        i = KEEP_MAX - 1; /* (all in use, none this map's: the oldest goes, as setupDataBase's) */
    }
    if (i > 0) {
        memmove(sKeep[1], sKeep[0], (size_t)i * sizeof(sKeep[0]));
    }
    memset(sKeep[0], 0, sizeof(sKeep[0]));
    snprintf(sKeep[0], sizeof(sKeep[0]), "%s", mapName);
    if (rule == 2) {
        memset(sKeep[1], 0, (KEEP_MAX - 1) * sizeof(sKeep[0]));
        found = 0; /* (the area changed: this map's own record forgotten too) */
    } else if (rule == 1) {
        memset(sKeep[2], 0, (KEEP_MAX - 2) * sizeof(sKeep[0]));
    }
    if (fb == NULL || !ssNetConnected() || !portStateSyncOn()) {
        return 0; /* (alone: the game's own rule on the table, which this list is) */
    }
    /* online with others: this map's record kept by this game's own rule or another player's */
    by = 0;
    if (recordMap && !found && (by = heldByOther(mapName)) == 0) {
        if (fb->deadInfo[0].mask != 0) {
            ssLog("room: %s's defeats forgotten (%08x): no player keeps them now, its enemies are back", mapName,
                  (unsigned)fb->deadInfo[0].mask);
        }
        fb->deadInfo[0].mask = 0;
    } else if (recordMap && !found && fb->deadInfo[0].mask != 0) {
        ssLog("room: %s's defeats kept (%08x): player %d's game keeps them", mapName, (unsigned)fb->deadInfo[0].mask,
              by);
    }
    if (recordMap) {
        /* the defeats the others' games keep for this map, joined with this game's before its
           enemies are set up: a defeat in any game stands (the records are a union, as recordDead's), so one coming
           (back) into a room never sets up an enemy the room's owner beat. A game that rejoined loaded its file
           after their lists came at the session's start, and the load's table had dropped them: its room set the
           Spiky Goomba the host beat up again, a room DRIFT till the digests healed it */
        const int32_t add = heldMaskOthers(mapName) & ~fb->deadInfo[0].mask;
        if (add != 0) {
            fb->deadInfo[0].mask |= add;
            ssLog("room: %s's defeats now %08x as it loads (the other games' records)", mapName,
                  (unsigned)fb->deadInfo[0].mask);
        }
    }
    /* the records no player keeps any more: gone from the table, as the game's own rule would have */
    for (i = 1; i < 64; i++) {
        const char* m = fb->deadInfo[i].mapName;
        if (m[0] && !keepHas(m) && !heldByOther(m)) {
            if (fb->deadInfo[i].mask != 0) {
                ssLog("room: %.16s's defeats forgotten (%08x): no player keeps them now", m,
                      (unsigned)fb->deadInfo[i].mask);
            }
            memset(&fb->deadInfo[i], 0, sizeof(fb->deadInfo[i]));
        }
    }
    heldSend(recordMap && !found && by == 0 ? mapName : NULL, 0);
    return 1;
}

void ssRoomHeldRel(int from, const uint8_t* p, size_t n) {
    FieldBattleData* fb = fbatGetPointer();
    HeldHead h;
    size_t c;
    int i;
    if (from < 1 || from > SS_PLAYERS || from == ssNetMe() || n < sizeof(HeldHead)) {
        return;
    }
    if (ssNetIsHost() && ssCoopTogether()) {
        /* (playing together: a guest's list is their own file's or this world's copy; joining took this world's
           enemies out of the room for what the guest had beaten at home) */
        sHeldN[from] = 0;
        return;
    }
    memcpy(&h, p, sizeof(h));
    c = h.count;
    if (c > KEEP_MAX || n < sizeof(HeldHead) + c * sizeof(HeldEntry)) {
        ssLog("room: player %d's list of defeat records dropped (its count doesn't add up)", from);
        return;
    }
    h.back[15] = '\0';
    /* theirs: the maps whose records their own game's rule keeps */
    memset(sHeldBy[from], 0, sizeof(sHeldBy[from]));
    memset(sHeldMask[from], 0, sizeof(sHeldMask[from]));
    sHeldN[from] = 0;
    for (i = 0; i < (int)c; i++) {
        HeldEntry e;
        memcpy(&e, p + sizeof(HeldHead) + (size_t)i * sizeof(HeldEntry), sizeof(e));
        e.map[15] = '\0';
        if (!ssMapNameOk(e.map, sizeof(e.map))) {
            continue;
        }
        sHeldMask[from][sHeldN[from]] = e.mask; /* (joined in as the map loads here: portDefeatsMapLoad) */
        memcpy(sHeldBy[from][sHeldN[from]++], e.map, 16);
    }
    /* a map whose enemies their game just let come back (no player kept its record): forgotten here too */
    if (h.back[0] && fb != NULL && ssMapNameOk(h.back, sizeof(h.back))) {
        for (i = 0; i < 64; i++) {
            if (!strncmp(fb->deadInfo[i].mapName, h.back, 16)) {
                if (i == 0 && sameMap(h.back) && fb->deadInfo[0].mask != 0) {
                    /* (this game came into it meanwhile: its room has them gone, and its list says so next) */
                    ssLog("room: player %d let %s's enemies come back as this game came in: kept here", from, h.back);
                } else if (fb->deadInfo[i].mask != 0) {
                    ssLog("room: %s's defeats forgotten (%08x): player %d's game let its enemies come back", h.back,
                          (unsigned)fb->deadInfo[i].mask, from);
                    fb->deadInfo[i].mask = 0;
                }
                break;
            }
        }
    }
    /* their records of the maps they keep, joined with this game's (a defeat here and there: the same set) */
    for (i = 0; i < (int)c; i++) {
        HeldEntry e;
        int32_t added;
        memcpy(&e, p + sizeof(HeldHead) + (size_t)i * sizeof(HeldEntry), sizeof(e));
        e.map[15] = '\0';
        if (e.mask == 0 || !ssMapNameOk(e.map, sizeof(e.map))) {
            continue;
        }
        added = recordDead(e.map, e.mask);
        if (added != 0 && sameRoom(e.map, ssRelFloor()) && seqGetSeq() == SEQ_GAME && !gp->inBattle) {
            killByMask(added, "the other game's defeats record");
        }
    }
}

/* a co-op guest, as the host's world takes its own game's place: its own file's defeats go, the host's stay. 1: this
   room was made with one of them, so it's to be entered again */
int ssRoomDefeatsTaken(void) {
    FieldBattleData* fb = fbatGetPointer();
    const int32_t was = fb != NULL ? fb->deadInfo[0].mask : 0;
    int i;
    for (i = 0; fb != NULL && i < 64; i++) {
        fb->deadInfo[i].mask = 0;
    }
    for (i = 0; i < sHeldN[1]; i++) {
        (void)recordDead(sHeldBy[1][i], sHeldMask[1][i]);
    }
    deadMaskSeen();
    return fb != NULL && (was & ~fb->deadInfo[0].mask) != 0;
}

/* ---- an item taken, an object gone in the other game ---- */

/* what went in the other game's room while this game wasn't in it yet (loading into it, its entry
   script not yet making the item or object): kept a few seconds, tried again each field frame */
#define GONE_KEEP 64
#define GONE_KEEP_MS 5000
typedef struct GoneKept {
    int type;
    int floor; /* the floor it went on (ssRelFloor) */
    GoneMsg m;
    unsigned long long until;
} GoneKept;
static GoneKept sGone[GONE_KEEP];
static int sGoneN;

/* This game's own scene plays (a player back in a boss's room runs its closing scene behind the host's): Mario's
   keys taken by a script here, beside what the sync itself holds. Its script names the room's items, objects and
   NPCs on every frame, and the game reads them unchecked (tou_03's Crystal Star, taken away in the middle of it: a
   crash). So what the host's word takes away waits for its end, or for the room's */
int ssRoomOwnScene(void) {
    const MarioWork* mario = marioGetPtr();
    return gp != NULL && mario != NULL && seqGetSeq() == SEQ_GAME && !gp->inBattle &&
           mario->keyOffCount > (ssScenePulled() ? 1 : 0) + ssKeysHeld();
}

/* the defeats told meanwhile, by the record's bits and by name */
#define LATER_DEAD 16
static int32_t sLaterMask;
static char sLaterDead[LATER_DEAD][32];
static int sLaterDeadN;

static void laterForget(void) {
    sLaterMask = 0;
    sLaterDeadN = 0;
}

static void deadLater(const char* name) {
    int i;
    for (i = 0; i < sLaterDeadN; i++) {
        if (!strcmp(sLaterDead[i], name)) {
            return;
        }
    }
    if (sLaterDeadN < LATER_DEAD) {
        snprintf(sLaterDead[sLaterDeadN++], sizeof(sLaterDead[0]), "%s", name);
        ssLog("room: %s defeated by the other player: here once this game's own scene is over", safe(name));
    }
}

static void deadByName(const char* name) {
    NpcEntry* npc = npcNameToPtr_NoAssert(name);
    if (npc != NULL && !(npc->jumpFlags & NPC_STATUS_DEAD)) {
        NpcWork* w = npcs();
        const int slot = w != NULL ? (int)(npc - w->entries) : -1;
        if (slot >= 0 && slot < NPC_SLOTS) {
            thaw(slot, npc);
            R.npcSeen[slot].alive = 0; /* (not sent back) */
        }
        npcGroupDead(npc, 0);
        ssLog("room: %s defeated by the other player: gone here too", safe(name));
    }
}

/* each field frame: those of a scene that's over now */
static void laterFrame(void) {
    int i;
    if ((sLaterMask == 0 && sLaterDeadN == 0) || ssRoomOwnScene()) {
        return;
    }
    for (i = 0; i < sLaterDeadN; i++) {
        deadByName(sLaterDead[i]);
    }
    if (sLaterMask != 0) {
        const int32_t bits = sLaterMask;
        sLaterMask = 0;
        killByMask(bits, "told during this game's own scene");
    }
    laterForget();
}

/* 1: done (gone here now, or not this game's room to wait for); 0: the item or object isn't here yet, or a scene of
   this game's own may still use it */
static int goneApply(int type, const GoneMsg* m, int floor) {
    int k;
    if (!sameRoom(m->map, floor) || seqGetSeq() != SEQ_GAME || gp->inBattle || ssRoomOwnScene()) {
        return 0;
    }
    if (type == SS_R_ITEM_GONE) {
        ItemWork* w = portItemGetWork();
        int i;
        if (w == NULL) {
            return 0;
        }
        for (i = 0; i < w->count; i++) {
            ItemEntry* it = &w->entries[i];
            const float dx = it->position.x - m->x, dz = it->position.z - m->z;
            /* (a room's own named item is the one of its name wherever it is: a partner fetching it moves it first,
               Koops's shell bringing Key 4 in gon_05 took it 150 from where the other game still had it, s51-009) */
            if ((it->flags & ITEM_FLAG_USED) && !strcmp(it->name, m->name) && it->itemId == m->id &&
                (namedItem(it) || dx * dx + dz * dz < 60.0f * 60.0f)) {
                for (k = 0; k < R.itemSeenN; k++) {
                    if (!strcmp(R.itemSeen[k].name, m->name)) {
                        R.itemSeen[k].name[0] = '\0'; /* (not sent back) */
                    }
                }
                if (namedItem(it)) {
                    /* (gone here on the other game's word: never told back; made again here if the owner's
                       room has it again, GoneRec.own) */
                    ItemKept kept;
                    itemKeep(&kept, it);
                    goneAdd(SUM_ITEM, m, 0, &kept);
                }
                itemDelete(m->name);
                ssLog("room: item %s (%d) taken by the other player: gone here too", m->name, m->id);
                return 1;
            }
        }
        return 0;
    }
    if (mobjNameToPtrNoAssert(m->name) == NULL) {
        return 0;
    }
    for (k = 0; k < R.mobjSeenN; k++) {
        if (!strcmp(R.mobjSeen[k].name, m->name)) {
            R.mobjSeen[k].name[0] = '\0';
        }
    }
    if (portMobjPressBlueSwitch(mobjNameToPtrNoAssert(m->name))) {
        /* (a blue switch the other player pressed: its event here too; it goes by itself after) */
        ssLog("room: blue switch %s pressed by the other player: pressed here too", m->name);
        return 1;
    }
    mobjDelete(m->name);
    goneAdd(SUM_MOBJ, m, 0, NULL);
    ssLog("room: object %s gone by the other player: gone here too", m->name);
    return 1;
}

/* a room this game is in or may be going to: in its field, or not in the field (loading, a switch asked) */
static int goneMayCome(const GoneMsg* m, int floor) {
    return gp != NULL && (sameRoom(m->map, floor) || seqGetSeq() != SEQ_GAME || seqCheckSeq());
}

static void goneKeep(int type, const GoneMsg* m, int floor) {
    int i;
    if (!goneMayCome(m, floor)) {
        return; /* (another room's: an item dropped there is that game's alone; a room's own stay gone by its flags) */
    }
    for (i = 0; i < sGoneN; i++) {
        /* (the same word again: the room's digest told it again, sumCheck, while the first still waits here:
           one kept, its time from now, never two applied) */
        if (sGone[i].type == type && sGone[i].floor == floor && !strcmp(sGone[i].m.name, m->name) &&
            !strcmp(sGone[i].m.map, m->map) &&
            (type != SS_R_ITEM_GONE || sGone[i].m.id == m->id)) {
            sGone[i].until = ssNetMs() + GONE_KEEP_MS;
            return;
        }
    }
    if (sGoneN == GONE_KEEP) {
        memmove(&sGone[0], &sGone[1], (GONE_KEEP - 1) * sizeof(sGone[0])); /* (the oldest goes) */
        sGoneN--;
    }
    sGone[sGoneN].type = type;
    sGone[sGoneN].floor = floor;
    sGone[sGoneN].m = *m;
    sGone[sGoneN].until = ssNetMs() + GONE_KEEP_MS;
    sGoneN++;
    ssLog("room: %s %s gone in the other game's %s: %s", type == SS_R_ITEM_GONE ? "item" : "object", m->name, m->map,
          sameMap(m->map) && ssRoomOwnScene() ? "here once this game's own scene is over"
                                              : "not here yet, kept a few seconds");
}

/* each field frame: the kept ones tried again; dropped once done, too old, or this game in another room */
static void goneFrame(void) {
    const unsigned long long now = ssNetMs();
    const int scene = ssRoomOwnScene();
    int i, n = 0;
    for (i = 0; i < sGoneN; i++) {
        GoneKept* g = &sGone[i];
        if (scene && sameMap(g->m.map)) {
            g->until = now + GONE_KEEP_MS; /* (its few seconds count from the scene's end) */
        }
        if (goneApply(g->type, &g->m, g->floor) || now > g->until || !goneMayCome(&g->m, g->floor)) {
            continue;
        }
        sGone[n++] = *g;
    }
    sGoneN = n;
}

void ssRoomRel(int from, int type, const uint8_t* p, size_t n) {
    if (type == SS_R_NPC_DEAD && n >= sizeof(DeadMsg)) {
        DeadMsg m;
        memcpy(&m, p, sizeof(m));
        m.map[15] = '\0';
        heldDead(from, m.map, m.mask); /* (in a battle here too) */
    }
    if (gp == NULL || gp->inBattle) {
        return; /* (a battle here: what the room lost reaches it when the battle's over? no: see the doc) */
    }
    if (type == SS_R_NPC_DEAD && n >= sizeof(DeadMsg)) {
        DeadMsg m;
        if (ssNetIsHost() && ssCoopTogether()) {
            return; /* (playing together only this game's own battles beat its enemies) */
        }
        memcpy(&m, p, sizeof(m));
        m.map[15] = m.name[31] = '\0';
        {
            const int32_t added = recordDead(m.map, m.mask);
            if (added != 0 && sameRoom(m.map, ssRelFloor()) && seqGetSeq() == SEQ_GAME) {
                killByMask(added, "the other game's defeats record"); /* (a defeat whose own word was lost) */
            }
        }
        if (m.name[0] && sameRoom(m.map, ssRelFloor()) && seqGetSeq() == SEQ_GAME) {
            if (ssRoomOwnScene()) {
                deadLater(m.name);
            } else {
                deadByName(m.name);
            }
        }
    } else if ((type == SS_R_ITEM_GONE || type == SS_R_MOBJ_GONE) && n >= sizeof(GoneMsg)) {
        GoneMsg m;
        memcpy(&m, p, sizeof(m));
        m.map[15] = m.name[31] = '\0';
        if (type == SS_R_MOBJ_GONE) {
            m.name[15] = '\0';
        }
        if (!goneApply(type, &m, ssRelFloor())) {
            goneKeep(type, &m, ssRelFloor()); /* (not here yet: this game is loading into that room, or its entry
                                                 hasn't made it) */
        }
    }
}

/* left while in a battle: the field's NPCs (still frozen to follow the room) are given back once this game is
   in the field again, on the map they were frozen on; a game that went elsewhere meanwhile (a game over, the
   title, another map) has other NPCs in those slots: its room state is only forgotten, nothing thawed */
static int sPendingThaw;
static char sThawMap[32];

void ssRoomDeferredThaw(void) {
    if (!sPendingThaw || gp == NULL) {
        return;
    }
    if (gp->inBattle || seqGetSeq() == SEQ_BATTLE || seqCheckSeq()) {
        return; /* (still in it, or on the way back) */
    }
    sPendingThaw = 0;
    if (seqGetSeq() == SEQ_GAME && strncmp(sThawMap, gp->currentMapName, sizeof(sThawMap)) == 0) {
        thawAll();
    }
    ssRoomReset();
}

void ssRoomStop(void) {
    if (R.following) {
        if (gp != NULL && (gp->inBattle || seqGetSeq() == SEQ_BATTLE)) {
            sPendingThaw = 1;
            snprintf(sThawMap, sizeof(sThawMap), "%s", gp->currentMapName);
            sGoneN = 0;
            return;
        }
        thawAll();
    }
    sPendingThaw = 0;
    sGoneN = 0;
    ssRoomReset();
}

/* ---- the owner's enemies chase the nearest player ---- */

static Vec sMarioWas, sMarioAt;
static int sSwapped;

void portStateSyncNpcTargetBegin(NpcEntry* npc) {
    MarioWork* mario;
    float x, y, z;
    /* (only while this player is free: in a talk or a scene of its own, its events see its own Mario,
       as the game alone would; an enemy's events may move Mario there) */
    if (sSwapped || npc == NULL || !R.owner || (npc->flags & (NPC_FLAG_USED | NPC_FLAG_ENEMY)) !=
                                                     (NPC_FLAG_USED | NPC_FLAG_ENEMY) ||
        !portStateSyncLinked() || (mario = marioGetPtr()) == NULL || !marioChkKey()) {
        return;
    }
    if (ssNearestOther(npc->position.x, npc->position.y, npc->position.z, &x, &y, &z)) {
        sMarioWas = mario->position;
        mario->position.x = x;
        mario->position.y = y;
        mario->position.z = z;
        sMarioAt = mario->position;
        sSwapped = 1;
    }
}

void portStateSyncNpcTargetEnd(void) {
    if (sSwapped) {
        /* back where it was, with whatever the checks or events moved it by meanwhile (a push) */
        MarioWork* mario = marioGetPtr();
        mario->position.x = sMarioWas.x + (mario->position.x - sMarioAt.x);
        mario->position.y = sMarioWas.y + (mario->position.y - sMarioAt.y);
        mario->position.z = sMarioWas.z + (mario->position.z - sMarioAt.z);
        sSwapped = 0;
    }
}

int portStateSyncNpcTargetSwapped(void) {
    return sSwapped;
}

/* every message's size, the same in every build (port/statesync.h WIRE_SIZE) */
WIRE_SIZE(NpcSync, 116);
WIRE_SIZE(MobjSync, 36);
WIRE_SIZE(ListHead, 20);
WIRE_SIZE(DeadMsg, 52);
WIRE_SIZE(GoneMsg, 64);
WIRE_SIZE(SumEntry, 8);
WIRE_SIZE(AskMsg, 20);
WIRE_SIZE(RoomSum, 32);
WIRE_SIZE(HeldHead, 20);
WIRE_SIZE(HeldEntry, 20);
