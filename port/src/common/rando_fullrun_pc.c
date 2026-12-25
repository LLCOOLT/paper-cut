/* The full-seed playthrough's game side (port/include/port/rando_fullrun.h): the input script's `fullrun` step.
 * Each place the planner offers: a warp to its room (its first way in), then its item taken as the game gives it,
 * one way after another until the place is checked:
 *   1. a field item with the place's flag lying in the room: Mario put on it (itemdrv's own pickup);
 *   2. a map object with the place's flag (a block, a hidden block, a chest, a panel): hit as from below or by the
 *      hammer (its kind's own main function), then its event (a chest's open) if it has one;
 *   3. the place's script (a bush's, a tree's, a box's) run as its hit runs it; an item it makes is then taken as in 1;
 *   4. an NPC whose talk is the place's script (or runs it): Mario beside him, facing him, A pressed (the talk's
 *      messages and choices go as $TTYD_AUTO_TEXT plays them);
 *   5. a shop's shelf: the shop's own buy (buy_evt, as A at the shelf starts it), its "yes" (the coins paid);
 *   6. none of those: GIVEN, the place's flag set and its item given (the walk goes on; never counted a pass).
 * Then what came (the pouch before and after) is checked against what the seed put there. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "countdown.h"
#include "port/rando_fullrun.h"
#include "port/rando_walk.h"
#include "port/story_test.h"
#include "port/open_world.h"
#include "port/practice_more.h" /* portRoomWarpEntrances */
#include "port/ap_native.h"     /* portApNativePlaceGive */
#include <dolphin/pad.h>
#include "driver/casedrv.h"
#include "driver/hitdrv.h"
#include "driver/itemdrv.h"
#include "driver/mobjdrv.h"
#include "driver/npcdrv.h"
#include "data_tables.h" /* KinopioData: an inn's breakfast */
#include "driver/seqdrv.h"
#include "driver/swdrv.h"
#include "evt/evt_cmd.h"
#include "evt/evt_shop.h"
#include "port/battlex.h"
#include "port/rando_pool.h"
#include "evt/evt_story.h"
#include "manager/evtmgr.h"
#include "mario/mario.h"
#include "mario/mario_party.h"
#include "mario/mario_pouch.h"
#include "mario/mariost.h"

ItemWork* portItemGetWork(void);        /* itemdrv.c */
MapObjectWork* portMobjGetWork(void);   /* mobjdrv.c */
void* portFullrunAddress(const char* name); /* rando_fullrun.cpp: a game symbol's address (game_names) */

enum { S_START, S_PICK, S_WARP, S_ARRIVE, S_TRY, S_WAIT, S_SETTLE, S_GOAL, S_DONE, S_SEG_ARRIVE, S_SEG_BACK,
       S_TRAVEL, S_APPROACH, S_ACT };
enum { M_ITEM, M_MOBJ_HIT, M_MOBJ_EVENT, M_SCRIPT, M_TALK, M_ITEM_AGAIN, M_NPC_HIT, M_CASE, M_TALK_ALL, M_SHOP, M_GIVE, M_END };

static int sState = S_START, sLoc = -1, sMethod, sWait, sFrames, sNum, sPass, sFail, sGiven, sStalls, sWarpTries;
/* the real playthrough ($TTYD_RWALK=1, port/rando_walk.h): Mario walks to each place, nothing is ever given; what
 * can't be taken is MISSED, and the walk ends (STUCK, with a report) when nothing left can be reached */
const PortRandoWalk* gPortRandoWalk;
static int walking(void) { return gPortRandoWalk != NULL && gPortRandoWalk->on(); }
static int sPlaceLeg = -1; /* the place whose written steps were played */
static int sOutTries, sOutStory = -1;
static char sOutRoom[32];
static int sTravelNext, sTravelPlace, sMissed, sMissedNeeded, sHandHits, sHandSteps, sApproached = -1, sActFor, sGoalTries;
static char sMissedText[1024];

/* one line of the walk's record for a program (rando_walk.c's "[rstep]"), with the place's number and what it holds */
static void stepNote(const char* ev, const char* how) {
    char what[160];
    if (gPortRandoWalk == NULL || !walking()) return;
    snprintf(what, sizeof(what), "%lld %s 0x%X", portFullrunLocationId(sLoc), portFullrunName(sLoc),
             (unsigned)portFullrunGameItem(sLoc));
    gPortRandoWalk->note(ev, what, how);
}
int portFullrunWalking(void) { return walking() && (sState == S_SEG_BACK || sState == S_TRAVEL); }
/* a hand-written segment's step that gives or sets something (input_pc.c): 1 left out (an item is never given) */
int portFullrunHandStep(const char* what, int gives) {
    if (!portFullrunWalking()) return 0;
    sHandSteps++;
    printf("[rwalk] HAND: the segment's '%s' %s\n", what, gives ? "left out: nothing is given" : "played: not a player's");
    fflush(stdout);
    return gives;
}


static int sRealWays[M_END];
static char sMap[32], sHow[64];
static int sGswf; /* the place's flag as a GSWF (-1: a GSW) */
static int sSphere, sUnreach; /* the place's sphere; the logic can't reach it from what the file holds */
static int sHitKind; /* M_MOBJ_HIT: the kind of hit tried */
static int sStuck; /* frames S_PICK waited for Mario's control */
static unsigned char sItemsBefore[256]; /* the field items in use before the place's script ran */
static NpcEntry* sNpc; /* M_TALK: the NPC talked to */
static int sShelf = -1; /* M_SHOP: the shelf bought from */
/* the story chain's segment played (portFullrunSegment): its path, track, the story it began at, its room */
static const char* sSegPath;
static int sSegTrack, sSegFrom, sSegPlayed, sSegMoved, sSegTries, sSegPlace = -1, sSegPartner;
static char sSegMap[32], sSegBero[32];
static s16 sSegGot[PORT_ITEM_END]; /* the items the story's segments gave (pouchGetItem: portFullrunGotItem), not yet a place's */
static u16 sSegParty;      /* and the partners who joined in them */
static u16 sSegPartyFrom;
static int sLeftBehind; /* places of a one-way trip the walk came to too late */
static int sImpossible; /* places an open-world file has no check for (the TTYD AP mod's own low-memory tables) */
static int sTalkIdx; /* (M_TALK_ALL: the room's NPC asked next) */
static int sTalked;  /* (a talk method: the talk begun) */
static int sSegFromStory = -1; /* (the segment taken up at its step for this story, -1: from its start) */
static int sShopReentry = -1; /* (M_SHOP: the place whose room was come into again) */
static int sHitWait; /* (M_NPC_HIT: frames by a hidden NPC's spot) */
static unsigned sPadButtons;

void portFullrunGotItem(int item) {
    if (sState == S_SEG_BACK && item > 0 && item < PORT_ITEM_END) sSegGot[item]++;
}

/* a story place's item come in a segment played (taken from what they gave) */
static int storyItemCame(int expected) {
    if (expected < 0) {
        if (sSegParty & (1u << -expected)) {
            sSegParty &= (u16)~(1u << -expected);
            return 1;
        }
        if (sSegGot[portOpenPartnerToken(-expected) & 0x1FF] > 0) {
            sSegGot[portOpenPartnerToken(-expected) & 0x1FF]--;
            return 1;
        }
        return 0;
    }
    if (expected > 0 && expected < PORT_ITEM_END && sSegGot[expected] > 0) {
        sSegGot[expected]--;
        return 1;
    }
    return expected == 0; /* (another world's: nothing comes) */
} /* the walk's own presses this frame (portFullrunPad) */
static signed char sPadX, sPadY;

unsigned portFullrunPad(signed char* stickX, signed char* stickY) {
    *stickX = sPadX;
    *stickY = sPadY;
    return sPadButtons;
}

/* --- what Mario holds, before and after --- */
typedef struct Held {
    s16 coins, starPieces, shines;
    s8 boots, hammer;
    u16 party;
    unsigned finds; /* partners found as items (port/rando_pool.h) */
    s16 counts[0x200];
} Held;
static Held sBefore;

static void heldNow(Held* h) {
    PouchData* p = pouchGetPtr();
    int i;
    memset(h, 0, sizeof(*h));
    h->coins = p->coins;
    h->starPieces = p->starPieceCount;
    h->shines = p->shineSpriteCount;
    h->boots = p->jumpLevel;
    h->hammer = p->hammerLevel;
    h->finds = portRandoPoolHeld();
    for (i = 1; i < 8; i++) {
        if (p->partyData[i].flags & 1) {
            h->party |= (u16)(1u << i);
        }
    }
#define COUNT(arr, n)                                          \
    for (i = 0; i < (n); i++) {                                \
        if (arr[i] > 0 && arr[i] < 0x200) h->counts[arr[i]]++; \
    }
    COUNT(p->keyItems, MAX_KEY_ITEMS)
    COUNT(p->heldItems, MAX_HELD_ITEMS)
    COUNT(p->storedItems, MAX_STORED_ITEMS)
    COUNT(p->badges, MAX_BADGES)
#undef COUNT
}

/* the place's start of watch: now, or, for a place already checked as the walk comes to it (its item came while the
 * walk was on another place: Glitzville storage room's panel flipped by the Shine Sprite block's spin jump, its flag
 * set as the walk picked the next; an Archipelago file's scene place, checked as Mario came in), the last place's
 * start, so what came on the way still counts */
static Held sLastBefore;
static void beforeNow(void) {
    const int expected = portFullrunGameItem(sLoc);
    if (portFullrunDone(sLoc)) {
        sBefore = sLastBefore;
        return;
    }
    heldNow(&sBefore);
    if (expected < 0 && (sBefore.party & (1u << -expected)) && !(sLastBefore.party & (1u << -expected))) {
        /* (a partner the place holds, joined as Mario came in, its flag not yet set: Bobbery by Twilight Town's
           door, Koops at Hooktail Castle's; a partner joins once, so it is the place's) */
        sBefore = sLastBefore;
        return;
    }
    sLastBefore = sBefore;
}

/* what came between before and now, as text; 1 if the expected item is among it */
static int gotText(const Held* b, const Held* a, int expected, char* out, int max) {
    int n = 0, i, has = 0;
    out[0] = '\0';
#define GOT_ADD(...) n += snprintf(out + n, n < max ? (size_t)(max - n) : 0, __VA_ARGS__)
    if (a->coins > b->coins) GOT_ADD("%s%d coins", n ? ", " : "", a->coins - b->coins);
    if (a->starPieces > b->starPieces) GOT_ADD("%sStar Piece", n ? ", " : "");
    if (a->shines > b->shines) GOT_ADD("%sShine Sprite", n ? ", " : "");
    if (a->boots > b->boots) GOT_ADD("%sboots %d", n ? ", " : "", a->boots);
    if (a->hammer > b->hammer) GOT_ADD("%shammer %d", n ? ", " : "", a->hammer);
    for (i = 1; i < 8; i++) {
        if ((a->party & (1u << i)) && !(b->party & (1u << i))) GOT_ADD("%spartner %d", n ? ", " : "", i);
    }
    for (i = 1; i < 0x200; i++) {
        if (a->counts[i] > b->counts[i]) GOT_ADD("%s0x%X", n ? ", " : "", i);
    }
    for (i = 0; i < PORT_FIND_PARTNERS; i++) {
        if (a->finds & ~b->finds & (1u << i)) GOT_ADD("%s0x%X", n ? ", " : "", PORT_FIND_PARTNER_MIN + i);
    }
    if (n == 0) GOT_ADD("nothing");
#undef GOT_ADD
    if (expected >= PORT_FIND_PARTNER_MIN && expected < PORT_FIND_PARTNER_END) {
        has = (a->finds & ~b->finds & (1u << (expected - PORT_FIND_PARTNER_MIN))) != 0;
    } else if (expected < 0) {
        has = (a->party & (1u << -expected)) && !(b->party & (1u << -expected));
    } else if (expected == ITEM_COIN || expected == 0x53) {
        has = a->coins > b->coins;
    } else if (expected == ITEM_STAR_PIECE) {
        has = a->starPieces > b->starPieces || a->counts[expected] > b->counts[expected];
    } else if (expected == ITEM_SHINE_SPRITE) {
        has = a->shines > b->shines || a->counts[expected] > b->counts[expected];
    } else if (expected == 0x07 || expected == 0x08) {
        has = a->boots > b->boots || a->counts[expected] > b->counts[expected];
    } else if (expected == 0x0A || expected == 0x0B) {
        has = a->hammer > b->hammer || a->counts[expected] > b->counts[expected];
    } else if (expected > 0 && expected < 0x200) {
        has = a->counts[expected] > b->counts[expected];
        /* (a held item with the bag full went to storage or was thrown out: counted where it went) */
    } else {
        has = 1; /* another world's: nothing comes here */
    }
    return has;
}

/* the bag kept from filling up (20 items): what a long walk picks up would be thrown away */
static void roomInBag(void) {
    PouchData* p = pouchGetPtr();
    int i, n = 0;
    for (i = 0; i < MAX_HELD_ITEMS; i++) n += p->heldItems[i] != 0;
    if (walking() && n >= 8) {
        /* (the walk throws away only what no rule of the logic names, the oldest first, as a player with a full bag) */
        for (i = 0; i < MAX_HELD_ITEMS && n >= 8; i++) {
            if (p->heldItems[i] != 0 && !portRandoWalkNeeds(p->heldItems[i])) {
                p->heldItems[i] = 0;
                n--;
            }
        }
        for (i = 0, n = 0; i < MAX_HELD_ITEMS; i++) {
            if (p->heldItems[i] != 0) p->heldItems[n++] = p->heldItems[i];
        }
        for (; n < MAX_HELD_ITEMS; n++) p->heldItems[n] = 0;
    } else if (!walking() && n >= 6) { /* (the bag holds 10 without the Strange Sack: a find into a full one is thrown away) */
        memset(p->heldItems, 0, sizeof(p->heldItems));
        printf("[fullrun] (the bag emptied: %d items)\n", n);
    }
    if (p->coins < 300) p->coins = 500; /* (shops and Charlieton; under the 999 cap, so a find of coins shows) */
}

/* --- the place's things in the room --- */
static ItemEntry* itemOfPlace(void) {
    ItemWork* wp = portItemGetWork();
    int i;
    for (i = 0; wp != NULL && i < wp->count; i++) {
        ItemEntry* it = &wp->entries[i];
        if ((it->flags & ITEM_FLAG_USED) && sGswf >= 0 && (it->flags & ITEM_FLAG_COLLECT_GSWF) &&
            it->collectFlag == sGswf) {
            return it;
        }
    }
    return NULL;
}

/* a field item the place's script made (in use now, not before it ran) */
static ItemEntry* itemMadeByScript(void) {
    ItemWork* wp = portItemGetWork();
    int i;
    for (i = 0; wp != NULL && i < wp->count && i < 256; i++) {
        ItemEntry* it = &wp->entries[i];
        if ((it->flags & ITEM_FLAG_USED) && !sItemsBefore[i] && !(it->flags & ITEM_FLAG_NO_TOUCH)) {
            return it;
        }
    }
    return NULL;
}

static void itemsBefore(void) {
    ItemWork* wp = portItemGetWork();
    int i;
    memset(sItemsBefore, 0, sizeof(sItemsBefore));
    for (i = 0; wp != NULL && i < wp->count && i < 256; i++) {
        sItemsBefore[i] = (wp->entries[i].flags & ITEM_FLAG_USED) != 0;
    }
}

static MapObjectEntry* mobjOfPlace(void) {
    MapObjectWork* wp = portMobjGetWork();
    int i;
    for (i = 0; wp != NULL && i < wp->count; i++) {
        MapObjectEntry* m = &wp->entries[i];
        if ((m->flags & MOBJ_FLAG_USED) && sGswf >= 0 && m->flagVar == GSWF(sGswf)) {
            return m;
        }
    }
    return NULL;
}

/* the scripts this harness started (each deleted before Mario leaves the room: a script of an area's left
 * running past its REL's unlink reads freed code) */
static s32 sRan[8];
static int sRanCount;

static void stopScripts(void) {
    int i;
    for (i = 0; i < sRanCount; i++) {
        if (evtCheckID(sRan[i])) evtDeleteID(sRan[i]);
    }
    sRanCount = 0;
}

/* the kinds of script run alone as their hit runs them (a bush's, a tree's, a box's, a hidden item's): what they
 * do is make the item. An NPC's talk, a scene's or a battle's end needs its owner and its story around it: never
 * run out of place (GIVEN instead) */
static int scriptRunsAlone(const char* name) {
    static const char* const kKinds[] = {"kusa", "ueki", "ki_data", "_ki_", "box", "item_", "tree", "yashi"
                                         };
    size_t i;
    for (i = 0; i < sizeof(kKinds) / sizeof(kKinds[0]); i++) {
        if (strstr(name, kKinds[i]) != NULL) return 1;
    }
    return 0;
}

/* the place's scripts that a hit or a talk runs (not the room's init, which made its things already) */
static int runScripts(void) {
    int i, n = portFullrunTargetCount(sLoc), ran = 0;
    for (i = 0; i < n; i++) {
        int low = 0;
        const char* name = portFullrunTarget(sLoc, i, &low);
        const char* sep = name != NULL ? strstr(name, "::") : NULL;
        void* code;
        if (low || sep == NULL || strstr(name, "_init_evt") != NULL || strstr(name, "goods_list") != NULL ||
            !scriptRunsAlone(sep + 2)) {
            continue;
        }
        if (strncmp(name, sMap, (size_t)(sep - name)) != 0) {
            continue; /* (another room's) */
        }
        code = portFullrunAddress(name);
        if (code == NULL) {
            continue;
        }
        if (ran == 0) itemsBefore();
        {
            EventEntry* e = evtEntry(code, 0x0B, 0);
            if (e != NULL && sRanCount < 8) sRan[sRanCount++] = e->eventId;
        }
        printf("[fullrun] ran %s\n", name);
        ran++;
    }
    return ran;
}

/* a script word list holds the address (one of its commands' arguments: CALL_CHILD, RUN_EVT...) or the address
 * is inside it (the place's item word in the talk itself), its commands walked to its end */
static int scriptHas(const EvtWord* code, const void* addr) {
    int i = 0, guard;
    if (code == NULL) return 0;
    for (guard = 0; guard < 4000 && i < 8000; guard++) {
        const EvtWord w = code[i];
        const int op = (int)(w & 0xFF), count = (int)((w >> 16) & 0xFFFF);
        int k;
        if ((const void*)&code[i] == addr) return 1;
        if (count > 64) return 0; /* (not a command: not a script) */
        for (k = 1; k <= count; k++) {
            if ((const void*)&code[i + k] == addr || (const void*)(uintptr_t)code[i + k] == addr) return 1;
        }
        if (op == OPCODE_END_SCRIPT) return 0;
        i += 1 + count;
    }
    return 0;
}

/* the NPC whose talk is (or runs) one of the place's scripts in this room */
static NpcEntry* npcOfPlace(void) {
    NpcWork* nw = npcGetWorkPtr();
    int t, i, n = portFullrunTargetCount(sLoc);
    for (t = 0; t < n && nw != NULL; t++) {
        int low = 0;
        const char* name = portFullrunTarget(sLoc, t, &low);
        const char* sep = name != NULL ? strstr(name, "::") : NULL;
        void* code;
        if (low || sep == NULL || strstr(name, "_init_evt") != NULL || strncmp(name, sMap, (size_t)(sep - name)) != 0) {
            continue;
        }
        code = portFullrunAddress(name);
        if (code == NULL) continue;
        if (strstr(sep + 2, "kino_dt") != NULL && ((const KinopioData*)code)->npcName != NULL) {
            /* an inn's breakfast: its innkeeper (a night's stay, the dish set out in the morning) */
            NpcEntry* keeper = npcNameToPtr_NoAssert(((const KinopioData*)code)->npcName);
            if (keeper != NULL && keeper->talkEvt != NULL) return keeper;
        }
        for (i = 0; i < nw->total; i++) {
            NpcEntry* npc = &nw->entries[i];
            if ((npc->flags & (NPC_FLAG_USED | NPC_FLAG_ACTIVE)) != (NPC_FLAG_USED | NPC_FLAG_ACTIVE) ||
                (npc->flags & NPC_FLAG_ENEMY) || npc->talkEvt == NULL) {
                continue;
            }
            if ((void*)npc->talkEvt == code || scriptHas(npc->talkEvt, code)) return npc;
        }
    }
    return NULL;
}

/* the room's NPC whose being hit (its dead event: a Whacka's bump) is the place's target, parked ones too */
static NpcEntry* npcHitOfPlace(void) {
    NpcWork* nw = npcGetWorkPtr();
    int t, i, n = portFullrunTargetCount(sLoc);
    for (t = 0; t < n && nw != NULL; t++) {
        int low = 0;
        const char* name = portFullrunTarget(sLoc, t, &low);
        const char* sep = name != NULL ? strstr(name, "::") : NULL;
        void* code;
        if (low || sep == NULL || strncmp(name, sMap, (size_t)(sep - name)) != 0) continue;
        code = portFullrunAddress(name);
        if (code == NULL) continue;
        for (i = 0; i < nw->total; i++) {
            NpcEntry* npc = &nw->entries[i];
            if (!(npc->flags & NPC_FLAG_USED) || npc->deadEvent == NULL) continue;
            if ((void*)npc->deadEvent == code || scriptHas(npc->deadEvent, code)) return npc;
        }
    }
    return NULL;
}

/* every target of the place is the TTYD AP mod's low-memory table (nothing of the game's own) */
static int placeAllLow(void) {
    int t, n = portFullrunTargetCount(sLoc), low = 0, all = n > 0;
    for (t = 0; t < n; t++) {
        low = 0;
        portFullrunTarget(sLoc, t, &low);
        if (!low) all = 0;
    }
    return all;
}

int portCaseCount(void); /* casedrv.c: the case table's slots */

/* the room's case (an A at a hit object: a stall's sale, a bush's Superbombomb, the lottery board) whose event is
 * or calls the place's target */
static CaseEntry* caseOfPlace(void) {
    int t, i, n = portFullrunTargetCount(sLoc), cases = portCaseCount();
    for (t = 0; t < n; t++) {
        int low = 0;
        const char* name = portFullrunTarget(sLoc, t, &low);
        const char* sep = name != NULL ? strstr(name, "::") : NULL;
        void* code;
        if (low || sep == NULL || strncmp(name, sMap, (size_t)(sep - name)) != 0) continue;
        code = portFullrunAddress(name);
        if (code == NULL) continue;
        for (i = 0; i < cases; i++) {
            CaseEntry* c = caseIdToPtr(i);
            if (c == NULL || c->evtCode == NULL) continue;
            if ((void*)c->evtCode == code || scriptHas(c->evtCode, code)) return c;
        }
    }
    return NULL;
}

/* the room's next NPC to talk to from index `from` (one with a talk, not a foe, not parked under the floor) */
static NpcEntry* npcToTalk(int* from) {
    NpcWork* nw = npcGetWorkPtr();
    for (; nw != NULL && *from < nw->total; (*from)++) {
        NpcEntry* npc = &nw->entries[*from];
        if ((npc->flags & (NPC_FLAG_USED | NPC_FLAG_ACTIVE)) != (NPC_FLAG_USED | NPC_FLAG_ACTIVE) ||
            (npc->flags & NPC_FLAG_ENEMY) || npc->talkEvt == NULL || npc->position.y < -500.0f) {
            continue;
        }
        return npc;
    }
    return NULL;
}

/* the shelf of this room's shop holding the place: by its item word's place, else by the item it shows */
static int shelfOfPlace(void) {
    ShopWork* wp = portShopWorkHere();
    const long long id = portFullrunLocationId(sLoc);
    const int item = portFullrunGameItem(sLoc);
    int i;
    if (wp == NULL || wp->items == NULL || wp->objs == NULL) return -1;
    for (i = 0; i < wp->count && i < 6; i++) {
        if (portApWordPlace(&wp->items[i].id) == id && !(wp->itemFlags[i] & SHOP_ITEM_FLAG_SOLD_OUT)) return i;
    }
    for (i = 0; i < wp->count && i < 6; i++) {
        if (item > 0 && wp->items[i].id == item && !(wp->itemFlags[i] & SHOP_ITEM_FLAG_SOLD_OUT)) return i;
    }
    return -1;
}

/* the place's room: its first target's ("gor_01::..."); "" for one only the story's memory words know */
static int sPitFloor; /* the place's Pit floor (roomOf), 0 for any other room */

static void roomOf(int loc, char* out, int max) {
    int i, n = portFullrunTargetCount(loc);
    out[0] = '\0';
    for (i = 0; i < n; i++) {
        int low = 0;
        const char* name = portFullrunTarget(loc, i, &low);
        const char* sep = name != NULL ? strstr(name, "::") : NULL;
        if (!low && sep != NULL && sep - name < max) {
            snprintf(out, (size_t)max, "%.*s", (int)(sep - name), name);
            break;
        }
    }
    sPitFloor = 0;
    if (strcmp(out, "jon") == 0) {
        /* the Pit of 100 Trials: its rest room's chest (floors 10 to 90 every ten, 100 Bonetail's): the map of that
         * floor (jon.c's pipe table: jon_03 for 10-40, jon_04 50-70, jon_05 80 and 90, jon_06 100), its floor in
         * GSW_JON_FLOOR (0-based) as the mover's ride down sets it */
        const char* f = strstr(portFullrunName(loc), "Floor ");
        const int floor = f != NULL ? atoi(f + 6) : 0;
        if (floor >= 10 && floor <= 100 && floor % 10 == 0) {
            sPitFloor = floor;
            snprintf(out, (size_t)max, "%s", floor <= 40 ? "jon_03" : floor <= 70 ? "jon_04" : floor <= 90 ? "jon_05" : "jon_06");
        }
    }
}

/* Mario is in the place's room: its map, or its variant ("rsh_00" loads "rsh_00_a" or "_b" on the train) */
static int inRoom(const char* map) {
    const size_t n = strlen(map);
    return gp != NULL && strncmp(gp->currentMapName, map, n) == 0 &&
           (gp->currentMapName[n] == '\0' || (gp->currentMapName[n] == '_' && gp->currentMapName[n + 1] != '\0' &&
                                               gp->currentMapName[n + 2] == '\0'));
}

static int fieldFree(void) {
    return seqGetSeq() == SEQ_GAME && gp != NULL && !gp->inBattle && marioChkKey() && marioChkCtrl();
}

static void giveExpected(void) {
    int type, offset, value;
    const int expected = portFullrunGameItem(sLoc);
    portFullrunFlag(sLoc, &type, &offset, &value);
    if (type == 1) {
        swSet(offset);
    } else if (swByteGet(offset) < value) {
        swByteSet(offset, value);
    }
    if (portFullrunIsAp()) {
        /* (the client gives a place's own item itself, as for a scene this world never plays) */
        portApNativePlaceGive(portFullrunLocationId(sLoc));
    } else {
        if (expected < 0) {
            pouchGetItem((ItemType)portOpenPartnerToken(-expected));
        } else if (expected > 0) {
            pouchGetItem((ItemType)expected);
        }
        if (expected >= ITEM_DIAMOND_STAR && expected <= ITEM_DIAMOND_STAR + 6) {
            /* (a Crystal Star as its boss's scene gives it: its Star Power too, which is what the door and the
               logic count; a pouch item alone left the palace out of logic) */
            PouchData* p = pouchGetPtr();
            p->starPowersObtained |= (u16)(1u << (expected - ITEM_DIAMOND_STAR + 1));
            if (p->maximumSP < 100 * (expected - ITEM_DIAMOND_STAR + 1)) p->maximumSP = p->currentSP = 700;
        }
    }
}

/* the walk's place not taken: never given, said, and kept for the report */
static void missed(const char* why) {
    const int expected = portFullrunGameItem(sLoc);
    const int needed = portRandoWalkNeeds(expected);
    const size_t n = strlen(sMissedText);
    printf("[rwalk] MISSED %s (%s, %lld, sphere %d): %s (0x%X)%s: %s\n", portFullrunName(sLoc), sMap[0] ? sMap : "-",
           portFullrunLocationId(sLoc), sSphere, portFullrunItemName(portFullrunItem(sLoc)), expected,
           needed ? " NEEDED" : "", why);
    stepNote(needed ? "missed_needed" : "missed", why);
    fflush(stdout);
    sMissed++;
    if (needed) {
        sMissedNeeded++;
        snprintf(sMissedText + n, sizeof(sMissedText) - n, "%s%s at %s", n ? "; " : "",
                 portFullrunItemName(portFullrunItem(sLoc)), portFullrunName(sLoc));
    }
    portFullrunSkip(sLoc);
}

/* the walk starts for a room (place: for the place picked, else for a story segment) */
static void travel(const char* map, int next, int place) {
    gPortRandoWalk->toRoom(map);
    sTravelNext = next;
    sTravelPlace = place;
    sState = S_TRAVEL;
}

static void finish(const char* verdict, const char* why, const Held* after) {
    char got[256];
    const int expected = portFullrunGameItem(sLoc);
    const int done = portFullrunDone(sLoc);
    /* (coins bought from a shelf are paid for: the place checked is the item come) */
    const int has = gotText(&sBefore, after, expected, got, (int)sizeof(got)) ||
                    (sMethod == M_SHOP && done && (expected == 0x79 || expected == ITEM_COIN));
    if (verdict == NULL) {
        verdict = done && has ? "PASS" : "FAIL";
        why = !done ? "not checked" : !has ? "the item didn't come" : sHow;
    }
    if (verdict[0] == 'P') {
        sPass++;
    } else if (verdict[0] == 'F') {
        sFail++;
    } else {
        sGiven++;
    }
    printf("[fullrun] check %d %s (%s, %lld, sphere %d): expected %s (0x%X), got %s: %s (%s)%s\n", ++sNum,
           portFullrunName(sLoc), sMap[0] ? sMap : "-", portFullrunLocationId(sLoc), sSphere,
           portFullrunItemName(portFullrunItem(sLoc)), expected, got, verdict, why,
           sUnreach ? " [FAIL: out of logic: the logic can't reach it from what the file holds]" : "");
    stepNote(verdict[0] == 'P' ? "place" : "place_failed", why);
    fflush(stdout);
}

/* the segment's own answers (its "#env ... TTYD_AUTO_CHOICE=..." line: the central Boo's yes, the quizzes') */
static void segmentChoices(const char* path) {
    char line[1024];
    FILE* f = fopen(path, "r");
    portStoryTestSegmentChoices(NULL);
    while (f != NULL && fgets(line, sizeof(line), f) != NULL) {
        const char* at;
        if (strncmp(line, "#env", 4) != 0) {
            if (line[0] != '#') break;
            continue;
        }
        at = strstr(line, "TTYD_AUTO_CHOICE=");
        if (at != NULL) {
            char list[1024];
            size_t n;
            at += 17;
            n = strcspn(at, " \t\r\n");
            if (n >= sizeof(list)) n = sizeof(list) - 1;
            memcpy(list, at, n);
            list[n] = 0;
            portStoryTestSegmentChoices(list);
            printf("[fullrun] the segment's own answers: %s\n", list);
            break;
        }
    }
    if (f != NULL) fclose(f);
}

/* a story track played on by the story chain's next segment: Mario taken to its first room (its first partner
 * out if he has him), then its steps put in after this one (S_SEG_ARRIVE); 0 if the chain has none from here */
static int playSegment(int track, const char* why) {
    char map[32], bero[32];
    int partner = 0, end = 0;
    const int now = portOpenStoryNow(track);
    /* (Peach or Bowser: only a segment from where the turn is; one further on starts as Mario) */
    const int exact = marioGetPtr()->characterId != 0 || portOpenInInterlude() != 0;
    int from = -1;
    const char* path =
        portFullrunSegment(track, now, map, (int)sizeof(map), bero, (int)sizeof(bero), &partner, &end, exact, &from);
    if (path == NULL || sSegTries >= 40) return 0;
    sSegTries++;
    sSegPath = path;
    sSegTrack = track;
    sSegFrom = now;
    snprintf(sSegMap, sizeof(sSegMap), "%s", map);
    snprintf(sSegBero, sizeof(sSegBero), "%s", bero);
    printf("[fullrun] story: %s: track %d at %d, segment %s (%s to %d)\n", why, track, now, path, map, end);
    if (walking()) gPortRandoWalk->note("segment", path, why);
    fflush(stdout);
    sSegPartner = partner;
    sSegFromStory = from;
    stopScripts();
    sWait = 0;
    if (inRoom(sSegMap) && (!bero[0] || walking())) {
        sState = S_SEG_ARRIVE;
        return 1;
    }
    if (walking()) {
        travel(sSegMap, S_SEG_ARRIVE, 0);
        return 1;
    }
    {
        const char* ways[1];
        const char* way = bero[0] ? sSegBero : portRoomWarpEntrances(sSegMap, ways, 1) > 0 ? ways[0] : NULL;
        marioStSystemLevel(0);
        seqSetSeq(SEQ_MAP_CHANGE, sSegMap, way);
    }
    sState = S_SEG_ARRIVE;
    return 1;
}

/* --- one way at a time ($TTYD_RWALK_WAYS=<file>): the walk's own small tests. Each line: a room, the door he comes in
 * by, the room he has to get to by one door, and what he has (story=N boots=N hammer=N party=N item=0xN): warped in,
 * then walked as the walk does it (the same doors, legs and jumps). PASS only on his own feet: a hop fails it. --- */
static FILE* sWaysFile;
static char sWaysRoom[32], sWaysBy[32], sWaysTo[32];
static int sWaysAt, sWaysWait, sWaysOk, sWaysBad;

static int waysNext(void) {
    char line[256];
    while (fgets(line, sizeof(line), sWaysFile) != NULL) {
        char* w;
        PouchData* p = pouchGetPtr();
        if (line[0] == '#' || sscanf(line, "%31s %31s %31s", sWaysRoom, sWaysBy, sWaysTo) != 3) continue;
        for (w = strtok(line, " \r\n"); w != NULL && w[0] != '#'; w = strtok(NULL, " \r\n")) {
            if (strncmp(w, "story=", 6) == 0) swByteSet(0, atoi(w + 6));
            if (strncmp(w, "boots=", 6) == 0) p->jumpLevel = (s8)atoi(w + 6);
            if (strncmp(w, "hammer=", 7) == 0) p->hammerLevel = (s8)atoi(w + 7);
            if (strncmp(w, "party=", 6) == 0) partyJoin((PartyId)atoi(w + 6));
            if (strncmp(w, "item=", 5) == 0 && !pouchCheckItem((ItemType)strtol(w + 5, NULL, 0))) {
                pouchGetItem((ItemType)strtol(w + 5, NULL, 0));
            }
        }
        return 1;
    }
    return 0;
}

static void waysSay(int ok, const char* why) {
    printf("[rways] %s %s by %s to %s%s%s\n", ok ? "PASS" : "FAIL", sWaysRoom, sWaysBy, sWaysTo, why[0] ? ": " : "", why);
    fflush(stdout);
    if (ok) sWaysOk++; else sWaysBad++;
    sWaysAt = 0;
}

static int waysStep(void) {
    int r;
    sPadButtons = 0, sPadX = sPadY = 0;
    if (sWaysAt == 0) {
        if (seqGetSeq() != SEQ_GAME || seqCheckSeq()) return 0;
        if (!waysNext()) {
            printf("[rways] over: %d passed, %d failed\n", sWaysOk, sWaysBad);
            fflush(stdout);
            return 1;
        }
        marioStSystemLevel(0);
        seqSetSeq(SEQ_MAP_CHANGE, sWaysRoom, sWaysBy);
        sWaysAt = 1, sWaysWait = 0;
        return 0;
    }
    sWaysWait++;
    if (sWaysAt == 1) {
        if (sWaysWait < 60) return 0;
        if (!inRoom(sWaysRoom) || !fieldFree()) {
            if (sWaysWait > 6000) waysSay(0, "no control on the way in");
            return 0;
        }
        gPortRandoWalk->toRoom(sWaysTo);
        sWaysAt = 2, sWaysWait = 0;
        return 0;
    }
    if (!inRoom(sWaysRoom) && !inRoom(sWaysTo)) {
        char why[64];
        if (seqGetSeq() != SEQ_GAME) return 0;
        snprintf(why, sizeof(why), "came to %s", gp->currentMapName);
        waysSay(0, why);
        return 0;
    }
    r = gPortRandoWalk->frame();
    sPadButtons = gPortRandoWalk->pad(&sPadX, &sPadY);
    if (r == PORT_RWALK_LEG) {
        sPadButtons = 0, sPadX = sPadY = 0;
        return portInputSplice(portRandoWalkReadable(gPortRandoWalk->leg())) ? 1 : 0;
    }
    if (r == PORT_RWALK_THERE) waysSay(1, "");
    else if (r != PORT_RWALK_GOING) waysSay(0, gPortRandoWalk->why());
    else if (sWaysWait > 20000) waysSay(0, "no end after 20000 frames");
    return 0;
}

int portFullrunStep(int frame) {
    (void)frame;
    if (sWaysFile != NULL) return waysStep();
    switch (sState) {
    case S_START:
        if (!fieldFree()) return 0;
        if (gPortRandoWalk != NULL && getenv("TTYD_RWALK_SURVEY") != NULL) return gPortRandoWalk->survey();
        if (gPortRandoWalk != NULL && getenv("TTYD_RWALK_WAYS") != NULL) {
            sWaysFile = fopen(getenv("TTYD_RWALK_WAYS"), "r");
            if (sWaysFile != NULL) return 0;
            printf("[rways] FAIL: no file %s\n", getenv("TTYD_RWALK_WAYS"));
            return 1;
        }
        portFullrunReachableOnly(walking());
        if (!portFullrunPlan()) {
            printf("[fullrun] FAIL: no seed in this file\n");
            fflush(stdout);
            sState = S_DONE;
            return 1;
        }
        printf("[fullrun] start: %s file\n", portFullrunIsAp() ? "an Archipelago" : "an open-world");
        fflush(stdout);
        sState = S_PICK;
        return 0;
    case S_PICK: {
        int reachable = 0, left = 0, type, offset, value;
        if (!fieldFree()) {
            /* (a room or story changed meanwhile: a scene going on, its count from there; a battle's frames not
               counted. Hooktail's end ran its scenes and Peach's room 2400 frames past the fight, the warp out
               broke the interlude) */
            static char sStuckMap[32];
            static int sStuckStory = -1;
            if (gp != NULL && (strcmp(sStuckMap, gp->currentMapName) != 0 || sStuckStory != swByteGet(0))) {
                snprintf(sStuckMap, sizeof(sStuckMap), "%s", gp->currentMapName);
                sStuckStory = swByteGet(0);
                sStuck = 0;
            }
            if (gp != NULL && (gp->inBattle || seqGetSeq() != SEQ_GAME)) return 0;
            if (++sStuck == 9000 && seqGetSeq() == SEQ_GAME && gp != NULL && !gp->inBattle) {
                /* a scene the last place's script started that never gives control back: a warp out of it */
                printf("[fullrun] FAIL: no control for %d frames after %s (%s): warped out\n", sStuck,
                       portFullrunName(sLoc), gp->currentMapName);
                fflush(stdout);
                sFail++;
                sStuck = 0;
                marioStSystemLevel(0);
                seqSetSeq(SEQ_MAP_CHANGE, "gor_01", NULL);
            }
            return 0;
        }
        sStuck = 0;
        sLoc = portFullrunNext(gp->currentMapName, &reachable, &left);
        sSphere = reachable;
        sUnreach = sLoc >= 0 && portFullrunReachable() == 0;
        if (sUnreach && portFullrunIsAp()) {
            /* (the last check's item may still be on its way from the server, which answers in its own time however
               fast the game runs: Dazzle's hammer, and win_00's tree picked a frame later as out of logic,
               rel071n_fd02) up to 20 seconds for it, then it counts */
            static time_t sSince;
            static int sFor = -1;
            if (sFor != sLoc) {
                sFor = sLoc;
                sSince = time(NULL);
            }
            if (time(NULL) - sSince < 20) return 0;
        }
        if (sUnreach) sStalls++;
        if (sLoc == -2) {
            /* places left, none the logic reaches from what the file holds */
            char wanted[1400];
            snprintf(wanted, sizeof(wanted), "%d places left, none in reach; needed and not taken: %s", left,
                     sMissedText[0] ? sMissedText : "nothing (the seed or the logic is at fault)");
            gPortRandoWalk->report(wanted);
            gPortRandoWalk->totals();
            printf("[rwalk] over: %d checks, %d pass, %d fail, %d missed (%d needed), %d hits and %d steps by hand: STUCK\n",
                   sNum, sPass, sFail, sMissed, sMissedNeeded, sHandHits, sHandSteps);
            fflush(stdout);
            sFail++;
            sState = S_DONE;
            return 1;
        }
        if (sLoc < 0) {
            if (walking()) {
                gPortRandoWalk->totals();
                printf("[rwalk] over: %d checks, %d pass, %d fail, %d missed (%d needed), %d hits and %d steps by hand: on to "
                       "the goal\n", sNum, sPass, sFail, sMissed, sMissedNeeded, sHandHits, sHandSteps);
            }
            printf("[fullrun] %d places left behind on the moon\n", sLeftBehind);
            printf("[fullrun] walk over: %d checks, %d pass, %d fail, %d given, %d impossible, %d out of logic; the items' "
                   "ways: item %d, block %d, event %d, script %d, talk %d, shop %d\n",
                   sNum, sPass, sFail, sGiven, sImpossible, sStalls, sRealWays[M_ITEM] + sRealWays[M_ITEM_AGAIN], sRealWays[M_MOBJ_HIT],
                   sRealWays[M_MOBJ_EVENT], sRealWays[M_SCRIPT], sRealWays[M_TALK] + sRealWays[M_TALK_ALL], sRealWays[M_SHOP]);
            fflush(stdout);
            sState = sLoc == -3 || portFullrunOnly() ? S_DONE : S_GOAL;
            sWait = 0;
            return sState == S_DONE;
        }
        portFullrunFlag(sLoc, &type, &offset, &value);
        sGswf = type == 1 ? offset : -1;
        roomOf(sLoc, sMap, (int)sizeof(sMap));
        roomInBag();
        sMethod = portFullrunIsShop(sLoc) ? M_SHOP : M_ITEM;
        sHitKind = 0;
        sWarpTries = 0;
        sNpc = NULL;
        sTalkIdx = 0;
        sShelf = -1;
        snprintf(sHow, sizeof(sHow), "%s", "");
        if (!portFullrunIsAp() && placeAllLow()) {
            /* (Dazzle's rewards: the TTYD AP mod counts them in its own low-memory table; an open-world file's
               Dazzle trades his badges as the game does, with no such place to check) */
            printf("[fullrun] check %d %s (-, %lld, sphere %d): IMPOSSIBLE (an open-world file has no such check: the "
                   "TTYD AP mod's own count)\n",
                   ++sNum, portFullrunName(sLoc), portFullrunLocationId(sLoc), sSphere);
            fflush(stdout);
            sImpossible++;
            portFullrunSkip(sLoc);
            return 0;
        }
        if (sLoc != sSegPlace) {
            sSegPlace = sLoc;
            sSegTries = 0;
            heldNow(&sBefore); /* (what its story's segments bring counts) */
        }
        const int turn = marioGetPtr()->characterId != 0 ? portOpenTrack() : portOpenInInterlude();
        if (turn != 0 && playSegment(turn, "Peach or Bowser")) {
            return 0; /* (an intermission begun: played to its end first) */
        }
        if (turn != 0 && marioGetPtr()->characterId != 0) {
            /* a turn no segment plays from here (one left out partway): handed back to Mario where the chapter's
               own goes back to him, so the walk goes on as Mario (a FAIL: the turn's rest not played) */
            const int c = turn, to = portOpenInterludeEnd(c);
            printf("[fullrun] FAIL: %s's turn in chapter %d not played on from story %d: Mario again at %d\n",
                   marioGetPtr()->characterId == 1 ? "Peach" : "Bowser", c, swByteGet(0), to);
            fflush(stdout);
            sFail++;
            if (to > portOpenStoryNow(c)) portOpenSetChapterStory(c, to);
            if (marioGetPtr()->characterId != 0) marioSetCharMode(0);
            if (walking()) sHandSteps++; /* (said above, a FAIL) */
            marioStSystemLevel(0);
            seqSetSeq(SEQ_MAP_CHANGE, "gor_01", NULL);
            return 0;
        }
        if (portFullrunModFlag(sLoc) && !portFullrunDone(sLoc)) {
            /* a place the TTYD AP mod's own word checks (nothing sets it here): its item come in a story segment
               played (that segment's scene its way) */
            const int expected = portFullrunGameItem(sLoc);
            if (!portFullrunIsAp() && storyItemCame(expected)) {
                Held now;
                heldNow(&now);
                if (type == 1) swSet(offset); else swByteSet(offset, value); /* (the walk marks it) */
                sRealWays[M_SCRIPT]++;
                sMethod = M_END;
                printf("[fullrun] check %d %s (%s, %lld, sphere %d): expected %s (0x%X), got it in its story: PASS "
                       "(its story played)%s\n",
                       ++sNum, portFullrunName(sLoc), sMap, portFullrunLocationId(sLoc), sSphere,
                       portFullrunItemName(portFullrunItem(sLoc)), expected,
                       sUnreach ? " [FAIL: out of logic: the logic can't reach it from what the file holds]" : "");
                stepNote("place", "its story");
                fflush(stdout);
                sPass++;
                portFullrunSkip(sLoc);
                sState = S_SETTLE;
                sWait = 0;
                return 0;
            }
        }
        if (sUnreach && sMap[0] && portOpenMapChapter(sMap) != 0 &&
            playSegment(portOpenMapChapter(sMap), "out of logic: its chapter played on")) {
            return 0;
        }
        if (type == 0 && portFullrunIsAp() && portFullrunDone(sLoc) && sMap[0]) {
            /* (an Archipelago file's scene place: checked as its story played) */
            Held now;
            heldNow(&now);
            sMethod = M_END;
            sRealWays[M_SCRIPT]++;
            finish("PASS", "its story played", &now);
            portFullrunSkip(sLoc);
            sState = S_SETTLE;
            sWait = 0;
            return 0;
        }
        if (walking() && sPitFloor > 0) {
            missed("the Pit isn't played by this walk");
            return 0;
        }
        if (sMap[0] == '\0' || (type == 0 && !portFullrunModFlag(sLoc))) {
            heldNow(&sBefore);
            sMethod = M_GIVE;
            sState = S_TRY;
            return 0;
        }
        if (sMap[0] && (strncmp(sMap, "moo_", 4) == 0 || strncmp(sMap, "aji_", 4) == 0) &&
            portOpenStoryNow(7) >= STORY_STG7_25_THE_LAST_MAIL) {
            /* the moon's places before the fortress blows up; after it no way leads back there (moo_04 warped to at
               377 never gave control back) */
            if (portOpenStoryNow(7) >= STORY_STG7_26_THE_HIDEOUT_EXPLODES) {
                const int needed = portRandoWalkNeeds(portFullrunGameItem(sLoc));
                printf("[fullrun] check %d %s (%s, %lld, sphere %d): %sLEFT BEHIND: the moon is gone, no way back (it holds "
                       "%s)\n", ++sNum, portFullrunName(sLoc), sMap, portFullrunLocationId(sLoc), sSphere,
                       needed ? "FAIL (needed) " : "", portFullrunItemName(portFullrunItem(sLoc)));
                fflush(stdout);
                sLeftBehind++;
                if (needed) sFail++;
                portFullrunSkip(sLoc);
                return 0;
            }
        } else if (sMap[0] && (portOpenMapChapter(sMap) != 0 || strncmp(sMap, "gor_", 4) == 0 || strncmp(sMap, "tik_", 4) == 0) &&
            playSegment(portOpenMapChapter(sMap), "its chapter's story first")) {
            /* (a chapter's story played on from where it is before its places are walked, as a player goes, and
               Rogueport's between them (track 0: the hub's own stretches, Bobbery's yes and the ship's way):
               Twilight Town's shop opens only at its story's Storage Room, the Glitz Pit's keys come fight by
               fight) */
            return 0;
        }
        if (inRoom(sMap)) {
            beforeNow();
            sState = S_TRY;
            sWait = 0;
            return 0;
        }
        sState = S_WARP;
        return 0;
    }
    case S_WARP: {
        const char* ways[1];
        stopScripts();
        if (walking() && !inRoom(sMap)) {
            sWarpTries++;
            sWait = 0;
            travel(sMap, S_ARRIVE, 1);
            return 0;
        }
        const char* bero = portRoomWarpEntrances(sMap, ways, 1) > 0 ? ways[0] : NULL;
        if (sPitFloor > 0) {
            swByteSet(GSW_JON_FLOOR, sPitFloor - 1); /* (the floor the mover takes him to) */
        }
        /* (Hooktail's spike room's timer, stopped only by its own doors: warped out of with it running, it ended the
           game in the Great Tree, whose bomb is the same timer: randofull_pc_heavy) */
        if (countDownGetStatus() >= 0) countDownEnd();
        marioStSystemLevel(0);
        seqSetSeq(SEQ_MAP_CHANGE, sMap, bero);
        sWarpTries++;
        sWait = 0;
        sState = S_ARRIVE;
        return 0;
    }
    case S_ARRIVE:
        sPadButtons = 0;
        if (gp != NULL && (gp->inBattle || seqGetSeq() != SEQ_GAME) && sWait > 0) {
            return 0; /* (a battle on the way, or the room's boss: its frames not counted) */
        }
        if (!inRoom(sMap) && sWait > 30 && (marioGetPtr()->characterId != 0 || portOpenInInterlude() != 0)) {
            /* the room's boss beaten and Peach's or Bowser's turn begun (Hooktail's room, then aji_10): the turn
               played first, the place picked again after it (its boss's Crystal Star given then if it never
               came; the palace waits on all seven) */
            sState = S_PICK;
            return 0;
        }
        if (++sWait > (inRoom(sMap) ? 14400 : 7200) && (fieldFree() || sWait > 30000)) {
            /* (not in a scene: its item given mid-scene held Riverside Station's arrival for good) */
            Held now;
            heldNow(&now);
            heldNow(&sBefore);
            finish("FAIL", "the room never came", &now);
            giveExpected();
            portFullrunSkip(sLoc);
            sState = S_PICK;
            return 0;
        }
        /* (the room's arrival scene held on a message past 15 s: read on, as a player would; hom_00 come to at
           story 299 waits on its first line) */
        sPadButtons = ((inRoom(sMap) && !fieldFree() && sWait > 900) ||
                       (strcmp(gp->currentMapName, "sys_01") == 0 && sWait > 120)) &&
                              sWait % 30 < 2
                          ? PAD_BUTTON_A
                          : 0; /* (and a chapter's card, sys_01, which waits on A as its first visit plays it) */
        if (!inRoom(sMap) || !fieldFree()) {
            if (seqGetSeq() == SEQ_GAME && !inRoom(sMap) && fieldFree() && sWait > 600 &&
                sWarpTries < 3) {
                sState = S_WARP; /* (a scene sent him on: again) */
            }
            return 0;
        }
        if (sWait < 30) return 0; /* (the room's own first frames: its things made) */
        beforeNow();
        sState = S_TRY;
        sWait = 0;
        return 0;
    case S_TRY: {
        MarioWork* m = marioGetPtr();
        sWait = 0;
        if (portFullrunDone(sLoc) && sMethod == M_ITEM) {
            /* checked as Mario came in (an Archipelago file's scene place: the client checks it in its room and
               the game gives its item): what came is still checked */
            snprintf(sHow, sizeof(sHow), "%s", "checked as Mario came in");
            sState = S_WAIT;
            return 0;
        }
        if (walking() && sPlaceLeg != sLoc) {
            /* a place only its scene gives (a black chest's talk, a switch far off): its steps written down,
               <legs>/<room>.place<id>.txt, played once each time it is gone to */
            const char* dir = getenv("TTYD_RWALK_LEGS");
            char path[512];
            FILE* f;
            sPlaceLeg = sLoc;
            snprintf(path, sizeof(path), "%s/%.6s.place%d.txt", dir != NULL ? dir : "", gp->currentMapName,
                     (int)portFullrunLocationId(sLoc));
            f = dir != NULL && dir[0] ? fopen(path, "rb") : NULL;
            if (f != NULL) {
                fclose(f);
                printf("[rwalk] LEG in %s for %s: %s\n", gp->currentMapName, portFullrunName(sLoc), path);
                gPortRandoWalk->note("leg", portFullrunName(sLoc), path);
                fflush(stdout);
                snprintf(sHow, sizeof(sHow), "%s", "its scene played");
                if (portInputSplice(portRandoWalkReadable(path))) return 1;
            }
        }
        for (; sMethod < M_END; sMethod++) {
            if (walking() && sApproached != sLoc * 16 + sMethod) {
                /* on foot to where this way of taking it starts, once */
                Vec at;
                float reach = 15.0f; /* (the walk takes the last step onto it) */
                char what[96];
                ItemEntry* it = sMethod == M_ITEM ? itemOfPlace() : sMethod == M_ITEM_AGAIN ? itemOfPlace() != NULL ? itemOfPlace() : itemMadeByScript() : NULL;
                MapObjectEntry* mo = sMethod == M_MOBJ_HIT ? mobjOfPlace() : NULL;
                NpcEntry* npc = sMethod == M_TALK ? npcOfPlace() : sMethod == M_NPC_HIT ? npcHitOfPlace()
                                : sMethod == M_TALK_ALL && portFullrunModFlag(sLoc) && !portFullrunIsShop(sLoc) ? npcToTalk(&sTalkIdx) : NULL;
                CaseEntry* c = sMethod == M_CASE ? caseOfPlace() : NULL;
                sApproached = sLoc * 16 + sMethod;
                if (it != NULL) {
                    at = it->position;
                } else if (mo != NULL) {
                    at = mo->position;
                    if (!(mo->flags & MOBJ_HIT_FROM_BELOW) && !(mo->flags & MOBJ_HIT_STAND_ON)) reach = 40.0f;
                    if (mo->position.y < m->position.y + 20.0f) reach = 40.0f; /* (on the floor: beside it) */
                } else if (npc != NULL && npc->position.y > -500.0f) {
                    at = npc->position;
                    reach = 45.0f;
                } else if (c != NULL && c->hitObjName != NULL && hitNameToPtr(c->hitObjName) != NULL) {
                    hitObjGetPos(c->hitObjName, &at);
                    reach = 45.0f;
                } else {
                    goto no_approach;
                }
                snprintf(what, sizeof(what), "%s", portFullrunName(sLoc));
                gPortRandoWalk->toPoint(at.x, at.y, at.z, reach, what);
                sState = S_APPROACH;
                return 0;
            }
        no_approach:
            if (sMethod == M_ITEM || sMethod == M_ITEM_AGAIN) {
                ItemEntry* it = itemOfPlace();
                if (it == NULL && sMethod == M_ITEM_AGAIN) it = itemMadeByScript();
                if (it != NULL) {
                    if (!walking()) m->position = it->position;
                    snprintf(sHow, sizeof(sHow), "field item '%s'", it->name);
                    break;
                }
            } else if (sMethod == M_MOBJ_HIT) {
                /* each kind of hit the object takes, in turn (a block's from below, a panel's spin jump on it, a
                 * hammer's), Mario where that hit comes from */
                static const s32 kKinds[] = {MOBJ_HIT_FROM_BELOW, MOBJ_HIT_SPIN_JUMP, MOBJ_HIT_HAMMER,
                                             MOBJ_HIT_FRONT_ACTION, MOBJ_HIT_STAND_ON, MOBJ_HIT_PARTY_ACTION};
                MapObjectEntry* mo = mobjOfPlace();
                while (mo != NULL && sHitKind < (int)(sizeof(kKinds) / sizeof(kKinds[0])) &&
                       !(mo->flags & kKinds[sHitKind]) && sHitKind > 0) {
                    sHitKind++;
                }
                if (mo != NULL && sHitKind < (int)(sizeof(kKinds) / sizeof(kKinds[0]))) {
                    const s32 kind = kKinds[sHitKind];
                    if (walking() && sActFor >= 0) {
                        /* (the player's own hit first: S_ACT; the game's hit called only when that did nothing) */
                        sActFor = 0;
                        sState = S_ACT;
                        return 0;
                    }
                    sActFor = 0;
                    if (walking()) {
                        sHandHits++;
                        printf("[rwalk] HAND: %s in %s hit by its own script (0x%X), not by Mario\n", mo->name, sMap,
                               (unsigned)kind);
                    }
                    if (kind == MOBJ_HIT_STAND_ON) {
                        m->position = mo->position;
                    } else if (kind == MOBJ_HIT_SPIN_JUMP) {
                        /* (a floor panel flips for a spin jump beside it, never on it: 45 off, on its floor) */
                        m->position = mo->position;
                        m->position.x += 45.0f;
                    }
                    mo->hitFlag = kind;
                    mo->flags |= MOBJ_FLAG_HIT;
                    snprintf(sHow, sizeof(sHow), "map object '%s' hit (0x%X)", mo->name, (unsigned)kind);
                    break;
                }
            } else if (sMethod == M_MOBJ_EVENT) {
                MapObjectEntry* mo = mobjOfPlace();
                /* (only a script's address: a Shine Sprite block keeps a seed's item id in that word) */
                if (mo != NULL && (unsigned long long)(uintptr_t)mo->event > 0x100000ull) {
                    mobjRunEvent(mo, (EvtWord*)mo->event);
                    snprintf(sHow, sizeof(sHow), "map object '%s' event", mo->name);
                    break;
                }
            } else if (sMethod == M_SCRIPT) {
                if (runScripts() > 0) {
                    snprintf(sHow, sizeof(sHow), "%s", "its script");
                    break;
                }
            } else if (sMethod == M_TALK) {
                sNpc = npcOfPlace();
                if (sNpc != NULL) {
                    /* beside him on his left, a step off, walking right into the talk's reach */
                    m->position = sNpc->position;
                    m->position.x -= 0.5f * (m->wPlayerCollisionBox.x + sNpc->width) + 14.0f;
                    itemsBefore();
                    sTalked = 0;
                    snprintf(sHow, sizeof(sHow), "talk to '%s'", sNpc->description);
                    break;
                }
            } else if (sMethod == M_NPC_HIT) {
                /* an NPC that gives as he is hit (a Whacka's bump: one a visit, then he hides): his hit's own
                   script, as a hammer's or a jump's starts it (npcdrv's talk mode 3), the room come into again
                   while he is away */
                NpcEntry* npc = npcHitOfPlace();
                if (npc != NULL && npc->position.y < -500.0f) {
                    /* (under his spot till Mario comes near: a Whacka pops up then; still under after a while, he
                       hid for this visit: the room again) */
                    if (++sHitWait < 300) {
                        m->position.x = npc->position.x - 60.0f;
                        m->position.z = npc->position.z;
                        return 0;
                    }
                    sHitWait = 0;
                    if (sWarpTries < 4) {
                        sState = S_WARP;
                        return 0;
                    }
                    continue;
                }
                sHitWait = 0;
                if (npc != NULL) {
                    EventEntry* e = evtEntry(npc->deadEvent, 0, 0);
                    if (e != NULL) {
                        e->wNpcEventType = 6;
                        e->ownerNPC = npc;
                        if (sRanCount < 8) sRan[sRanCount++] = e->eventId;
                    }
                    itemsBefore();
                    snprintf(sHow, sizeof(sHow), "'%s' hit", npc->description);
                    break;
                }
            } else if (sMethod == M_CASE) {
                /* the A press its hit object takes (the case's own trigger, as caseMain sets it) */
                CaseEntry* c = caseOfPlace();
                if (c != NULL) {
                    c->flags |= CASE_ENTRY_FLAG_TRIGGERED;
                    itemsBefore();
                    snprintf(sHow, sizeof(sHow), "A at '%s'", c->hitObjName);
                    break;
                }
            } else if (sMethod == M_TALK_ALL) {
                /* a gift the TTYD AP mod's own word checks (an NPC's trade, a cook's dish, a stall's): each of the
                   room's NPCs talked to in turn, as a player asks around, until it comes */
                if (!portFullrunModFlag(sLoc) || portFullrunIsShop(sLoc) || sTalkIdx >= 12) continue;
                sNpc = npcToTalk(&sTalkIdx);
                if (sNpc != NULL) {
                    m->position = sNpc->position;
                    m->position.x -= 0.5f * (m->wPlayerCollisionBox.x + sNpc->width) + 14.0f;
                    itemsBefore();
                    sTalked = 0;
                    snprintf(sHow, sizeof(sHow), "asked around: talk to '%s'", sNpc->description);
                    break;
                }
            } else if (sMethod == M_SHOP) {
                if (!portFullrunIsShop(sLoc)) continue;
                sShelf = shelfOfPlace();
                if (sShelf >= 0) {
                    /* (Mario stays where he came in: a shop's floor in front of its shelves is only there once he
                       walks in by its door; the buy is the shelf's own all the same) */
                    if (!swGet(GSWF_SHOP_FIRST_VISIT)) {
                        /* the first visit's lesson declined ("any questions?": no; the auto's first answer, yes,
                           asks again for ever) */
                        swSet(GSWF_SHOP_FIRST_VISIT);
                        printf("[fullrun] (the shops' lesson declined)\n");
                    }
                    portShopBuy(sShelf);
                    snprintf(sHow, sizeof(sHow), "bought from shelf %d", sShelf);
                    break;
                }
                {
                    ShopWork* wp = portShopWorkHere();
                    int k;
                    printf("[fullrun] (no shelf holds it: shop %s", wp != NULL ? "here" : "none");
                    for (k = 0; wp != NULL && wp->items != NULL && k < wp->count && k < 6; k++) {
                        printf(", 0x%X at %lld", (unsigned)wp->items[k].id, portApWordPlace(&wp->items[k].id));
                    }
                    printf(")\n");
                    fflush(stdout);
                    if (wp == NULL && sShopReentry != sLoc && sWarpTries < 4) {
                        /* no shop yet: the room come into again (its init sets the shop up only from the story
                           that opens it, Twilight Town's at the Storage Room's 185, played since Mario came in) */
                        sShopReentry = sLoc;
                        sState = S_WARP;
                        return 0;
                    }
                }
                sMethod = M_GIVE - 1; /* (no shelf of the shop holds it: given) */
            } else if (sMethod == M_GIVE && sMap[0] && portOpenMapChapter(sMap) != 0 &&
                       playSegment(portOpenMapChapter(sMap), portFullrunName(sLoc))) {
                /* no way in the room yet: its chapter's story played on (a segment), then the place again */
                return 0;
            } else if (sMethod == M_GIVE && walking()) {
                missed(portFullrunIsShop(sLoc) ? "a shop's shelf" : sGswf < 0 || !sMap[0] ? "a story scene's"
                                                                                       : "no way found in the room");
                sState = S_SETTLE;
                return 0;
            } else if (sMethod == M_GIVE) {
                Held now;
                giveExpected();
                heldNow(&now);
                finish("GIVEN", portFullrunIsShop(sLoc) ? "a shop's shelf" : sGswf < 0 || !sMap[0] ? "a story scene's"
                                                                                       : "no way found in the room",
                       &now);
                portFullrunSkip(sLoc);
                sState = S_SETTLE;
                return 0;
            }
        }
        sState = S_WAIT;
        return 0;
    }
    case S_WAIT:
        if (walking() && gp->inBattle) {
            sPadButtons = 0, sPadX = 0; /* (a fight on the way: its frames aren't the item's) */
            return 0;
        }
        sWait++;
        sPadButtons = 0;
        sPadX = 0;
        if ((sMethod == M_TALK || sMethod == M_TALK_ALL) && sNpc != NULL && !portFullrunDone(sLoc)) {
            NpcWork* nw = npcGetWorkPtr();
            ItemEntry* made = itemMadeByScript();
            if (!fieldFree()) {
                sTalked = 1;
            } else if (made != NULL) {
                marioGetPtr()->position = made->position; /* (what the talk set out: an inn's breakfast) */
            } else if (sTalked && sMethod == M_TALK_ALL && sWait > 60) {
                sWait = 100000; /* (asked once: the next NPC) */
            } else if (!sTalked || sMethod == M_TALK) {
                if (nw != NULL && nw->talkTarget == sNpc) {
                    if (sWait % 30 < 2) sPadButtons = PAD_BUTTON_A;
                } else if (sWait % 40 < 6) {
                    sPadX = 50; /* (a step right, toward him) */
                }
            }
        } else if (sMethod == M_SHOP && sShelf >= 0 && !portFullrunDone(sLoc) && fieldFree() && sWait % 60 == 0) {
            portShopBuy(sShelf); /* (again after a first visit's lesson, which buys nothing) */
        }
        if ((sMethod == M_NPC_HIT || sMethod == M_CASE) && fieldFree()) {
            ItemEntry* it = itemMadeByScript();
            if (it != NULL) marioGetPtr()->position = it->position;
        }
        if (sMethod == M_ITEM || sMethod == M_ITEM_AGAIN) {
            /* (on it every frame: a launched item is taken once it falls, where it falls) */
            ItemEntry* it = itemOfPlace();
            if (it == NULL && sMethod == M_ITEM_AGAIN) it = itemMadeByScript();
            if (it != NULL && fieldFree()) {
                const Vec* p = &marioGetPtr()->position;
                if (walking() && sWait < 120) {
                    /* (over his head: a jump up to it) */
                    if (it->position.y > p->y + 25.0f && sWait % 50 >= 10 && sWait % 50 < 34) sPadButtons = PAD_BUTTON_A;
                } else {
                    if (walking() && sWait == 120) {
                        sHandHits++;
                        printf("[rwalk] HAND: put on %s in %s (Mario at %.0f %.0f %.0f, it at %.0f %.0f %.0f)\n",
                               it->name, sMap, p->x, p->y, p->z, it->position.x, it->position.y, it->position.z);
                    }
                    marioGetPtr()->position = it->position;
                }
            }
        }
        if ((sMethod == M_SHOP || portFullrunModFlag(sLoc)) && !portFullrunIsAp() && !portFullrunDone(sLoc) &&
            fieldFree()) {
            /* an open-world file keeps no flag for a shelf (the shop sells it again and again, as the game's own
               shelves): bought is the item come from it, and the walk marks the place */
            char tmp[256];
            Held soFar;
            int type, offset, value;
            ShopWork* wp = portShopWorkHere();
            heldNow(&soFar);
            /* (the shelf's item bought, as the shop's buy names it: 10 Coins on a shelf are paid for, so the coins
               held needn't grow) */
            if (gotText(&sBefore, &soFar, portFullrunGameItem(sLoc), tmp, (int)sizeof(tmp)) ||
                (wp != NULL && sShelf >= 0 && wp->buyItem != 0 && wp->buyItem == wp->items[sShelf].id &&
                 !(wp->flags & SHOP_FLAG_BUYING))) {
                portFullrunFlag(sLoc, &type, &offset, &value);
                if (type == 1) swSet(offset); else if (swByteGet(offset) < value) swByteSet(offset, value);
            }
        }
        if (portFullrunDone(sLoc)) {
            /* the get's own sequence over (its message read, Mario's control back) */
            if (sWait < 20 || (!fieldFree() && sWait < 1200)) return 0;
            {
                /* (and the item in the pouch: an item get puts it there at its end, a while after the flag) */
                char tmp[256];
                Held soFar;
                heldNow(&soFar);
                if (!gotText(&sBefore, &soFar, portFullrunGameItem(sLoc), tmp, (int)sizeof(tmp)) && sWait < 900) {
                    return 0;
                }
            }
            {
                Held now;
                heldNow(&now);
                sRealWays[sMethod]++;
                finish(NULL, NULL, &now);
            }
            sState = S_SETTLE;
            sWait = 0;
            return 0;
        }
        if (sWait < (sMethod == M_SHOP ? 1800 : sMethod == M_TALK ? 1800 : sMethod == M_TALK_ALL ? 600
                     : sMethod == M_SCRIPT || sMethod == M_NPC_HIT ? 240 : sMethod == M_CASE ? 600 : 180) &&
            !(sWait > 30 && sMethod == M_ITEM && itemOfPlace() == NULL)) {
            return 0;
        }
        if (!fieldFree() && sWait < 2400) return 0; /* (a battle, a message: over first) */
        if (sMethod == M_MOBJ_HIT && sHitKind < 5) {
            sHitKind++; /* (the next kind of hit) */
        } else if (sMethod == M_SHOP) {
            sMethod = M_GIVE; /* (the shelf never sold it) */
        } else if (sMethod == M_TALK_ALL) {
            sTalkIdx++; /* (the next NPC) */
        } else {
            sMethod++;
        }
        sState = S_TRY;
        return 0;
    case S_TRAVEL: {
        const int r = gPortRandoWalk->frame();
        sPadButtons = gPortRandoWalk->pad(&sPadX, &sPadY);
        if (r == PORT_RWALK_GOING) {
            const int turn = marioGetPtr()->characterId != 0 ? portOpenTrack() : portOpenInInterlude();
            if (turn != 0) {
                sPadButtons = 0, sPadX = sPadY = 0;
                sState = S_PICK; /* (Peach's or Bowser's turn begun on the way) */
            }
            return 0;
        }
        sPadButtons = 0, sPadX = sPadY = 0;
        sWait = 0;
        if (r == PORT_RWALK_THERE) {
            sState = sTravelNext;
            return 0;
        }
        if (r == PORT_RWALK_LEG) {
            /* (its steps next, then this step again: S_TRAVEL goes on from the room they end in) */
            return portInputSplice(portRandoWalkReadable(gPortRandoWalk->leg())) ? 1 : 0;
        }
        /* no way there from here: the story here played on (a one-way trip's end), then the place picked again */
        if (portOpenMapChapter(gp->currentMapName) != 0 && sOutTries < 30 &&
            (sOutStory != swByteGet(0) || strcmp(sOutRoom, gp->currentMapName) != 0)) {
            sOutTries++;
            sOutStory = swByteGet(0); /* (once for each room and story: the segment's own room may be as far) */
            snprintf(sOutRoom, sizeof(sOutRoom), "%s", gp->currentMapName);
            if (playSegment(portOpenMapChapter(gp->currentMapName), "no way out yet: the story here first")) return 0;
        }
        gPortRandoWalk->report(sTravelPlace ? portFullrunName(sLoc) : sSegPath);
        sFail++;
        if (sTravelPlace) {
            missed(gPortRandoWalk->why());
        } else {
            portFullrunSegmentFailed(sSegPath);
        }
        sState = S_SETTLE;
        return 0;
    }
    case S_APPROACH: {
        const int r = gPortRandoWalk->frame();
        sPadButtons = gPortRandoWalk->pad(&sPadX, &sPadY);
        if (portFullrunDone(sLoc)) {
            sPadButtons = 0, sPadX = sPadY = 0;
            snprintf(sHow, sizeof(sHow), "%s", "taken on the way to it");
            sWait = 0;
            sState = S_WAIT;
            return 0;
        }
        if (r == PORT_RWALK_GOING) return 0;
        sPadButtons = 0, sPadX = sPadY = 0;
        if (r != PORT_RWALK_THERE) {
            printf("[rwalk] %s not walked to in %s: %s\n", portFullrunName(sLoc), sMap, gPortRandoWalk->why());
            fflush(stdout);
            if (!inRoom(sMap)) {
                sState = S_WARP;
                return 0;
            }
        }
        sState = S_TRY;
        return 0;
    }
    case S_ACT: {
        /* the block, panel or chest by the player's own buttons: under it a jump, beside it the hammer, before it A,
           on the floor beside a panel the Spin Jump */
        MapObjectEntry* mo = mobjOfPlace();
        const MarioWork* m = marioGetPtr();
        const int k = sActFor % 100, turn = sActFor / 100;
        sPadButtons = 0, sPadX = sPadY = 0;
        sActFor++;
        if (portFullrunDone(sLoc) || mo == NULL || itemOfPlace() != NULL || (mo->flags & MOBJ_FLAG_HIT)) {
            sActFor = 0;
            snprintf(sHow, sizeof(sHow), "'%s' by Mario's own hit", mo != NULL ? mo->name : "gone");
            sWait = 0;
            sState = S_WAIT;
            return 0;
        }
        if (turn >= 4) {
            sActFor = -1;
            sState = S_TRY;
            return 0;
        }
        if (!fieldFree()) return 0;
        {
            const float dx = mo->position.x - m->position.x, dz = mo->position.z - m->position.z;
            if ((mo->flags & MOBJ_HIT_FROM_BELOW) && mo->position.y > m->position.y + 30.0f && turn < 2) {
                if (k < 12) {
                    sPadX = (signed char)(dx > 3.0f ? 45 : dx < -3.0f ? -45 : 0);
                    sPadY = (signed char)(dz > 3.0f ? -45 : dz < -3.0f ? 45 : 0);
                } else if (k >= 16 && k < 40) {
                    sPadButtons = PAD_BUTTON_A;
                }
            } else if ((mo->flags & MOBJ_HIT_FRONT_ACTION) && turn < 3) {
                if (k < 14) {
                    sPadX = (signed char)(dx > 5.0f ? 60 : dx < -5.0f ? -60 : 0);
                } else if (k < 40) {
                    sPadY = 60;
                } else if (k == 44 || k == 45) {
                    sPadButtons = PAD_BUTTON_A;
                }
            } else if ((mo->flags & MOBJ_HIT_SPIN_JUMP) && pouchGetPtr()->jumpLevel >= 2) {
                if (k >= 10 && k < 14) sPadButtons = PAD_BUTTON_A;
                if (k >= 20 && k < 40) sPadButtons = PAD_BUTTON_A;
            } else {
                if (k < 8) {
                    sPadX = (signed char)(dx > 0.0f ? 40 : -40);
                } else if (k >= 16 && k < 18) {
                    sPadButtons = PAD_BUTTON_B;
                }
            }
        }
        return 0;
    }
    case S_SETTLE:
        sPadButtons = 0;
        sPadX = 0;
        if (++sWait < 10 || (!fieldFree() && sWait < 1800)) return 0;
        sState = S_PICK;
        return 0;
    case S_GOAL: {
        /* every place walked: the goal's Crystal Stars in hand, then the palace's end (the input script's next steps
         * play the Shadow Queen and the credits from las_28, as the story chain's segments 91 and 92 do) */
        const int goal = portOpenFileGoal();
        const int stars = portOpenStarsIn();
        if (walking()) {
            /* the palace by its own story, on foot, with the stars the walk found: never given */
            if (strcmp(gp->currentMapName, "end_00") == 0) {
                printf("[rwalk] THE END: seed %s, %d Crystal Stars found of %d asked\n", portOpenFileSeed(), stars,
                       goal ? goal : 7);
                gPortRandoWalk->note("end", "", "");
                fflush(stdout);
                sState = S_DONE;
                return 1;
            }
            if (!fieldFree() && ++sWait < 9000) return 0;
            if (++sGoalTries < 24 && playSegment(8, "the goal")) return 0;
            gPortRandoWalk->report("the ending");
            sFail++;
            sState = S_DONE;
            return 1;
        }
        if (sWait++ == 0) {
            /* the chapters' bosses aren't fought here: a Crystal Star its boss's scene gives (no place of the seed's
               holds it) comes as that scene would give it, said apart */
            PouchData* p = pouchGetPtr();
            int k, given = 0;
            for (k = 1; k <= 7; k++) {
                const int item = ITEM_DIAMOND_STAR + k - 1;
                if (p->starPowersObtained & (1u << k)) continue;
                if (portFullrunIsAp()) {
                    portApNativeGive(item);
                } else {
                    pouchGetItem((ItemType)item);
                }
                p->starPowersObtained |= (u16)(1u << k);
                given++;
            }
            p->maximumSP = p->currentSP = 700;
            printf("[fullrun] goal: %d Crystal Stars found on the walk, %d GIVEN as their bosses' scenes give them\n",
                   stars, given);
            {
                const int now = portOpenStarsIn();
                printf("[fullrun] goal: %d Crystal Stars in hand, %d asked%s\n", now, goal ? goal : 7,
                       now >= (goal ? goal : 7) ? ": the door opens" : ": FAIL (short)");
            }
            portOpenTestTrack(8, 400);
            marioStSystemLevel(0);
            seqSetSeq(SEQ_MAP_CHANGE, "las_28", NULL);
            return 0;
        }
        if (strcmp(gp->currentMapName, "las_28") != 0 || !fieldFree()) {
            return sWait > 3000; /* (never there: the script's next step says so) */
        }
        sState = S_DONE;
        return 1;
    }
    case S_SEG_ARRIVE:
        if (++sWait > 7200) {
            printf("[fullrun] story: segment %s: its room %s never came\n", sSegPath, sSegMap);
            fflush(stdout);
            portFullrunSegmentFailed(sSegPath);
            sState = S_PICK;
            return 0;
        }
        if (!inRoom(sSegMap) || !fieldFree() || sWait < 30) return 0;
        if (walking() && sSegBero[0] && hitNameToPtr(sSegBero) != NULL && strcmp(gp->beroEnterName, sSegBero) != 0) {
            /* (come in by another door: over to where the segment starts) */
            Vec at;
            hitObjGetPos(sSegBero, &at);
            sSegBero[0] = '\0';
            gPortRandoWalk->toPoint(at.x, at.y, at.z, 45.0f, "the segment's start");
            sTravelNext = S_SEG_ARRIVE;
            sTravelPlace = 0;
            sState = S_TRAVEL;
            return 0;
        }
        if (walking() && sSegPartner > 0 && sSegPartner < 8 && !(pouchGetPtr()->partyData[sSegPartner].flags & 1)) {
            printf("[rwalk] the segment %s starts with partner %d, not found yet\n", sSegPath, sSegPartner);
            fflush(stdout);
        }
        if (sSegPartner > 0 && sSegPartner < 8 && (pouchGetPtr()->partyData[sSegPartner].flags & 1) &&
            marioGetPartyId() != sSegPartner) {
            /* (the partner the segment starts with out, as its save had him) */
            marioPartyKill();
            marioPartyEntry((PartyId)sSegPartner);
        }
        {
            Held h;
            heldNow(&h);
            sSegPartyFrom = h.party;
        }
        portStoryTestFightAll(1); /* (the story's fights fought, as the chain does) */
        segmentChoices(sSegPath);
        if (!portInputSpliceFrom(sSegPath, sSegFromStory)) {
            portStoryTestFightAll(0);
            portStoryTestSegmentChoices(NULL);
            portFullrunSegmentFailed(sSegPath);
            sState = S_PICK;
            return 0;
        }
        sState = S_SEG_BACK;
        sWait = 0;
        return 1; /* (this step ends: the segment's steps run, then the walk again) */
    case S_SEG_BACK: {
        int to;
        if (!fieldFree() && ++sWait < 1200) return 0;
        portStoryTestFightAll(0);
        portStoryTestSegmentChoices(NULL);
        to = portOpenStoryNow(sSegTrack);
        {
            Held h;
            heldNow(&h);
            sSegParty |= (u16)(h.party & ~sSegPartyFrom);
        }
        printf("[fullrun] story: segment %s played: track %d %d -> %d\n", sSegPath, sSegTrack, sSegFrom, to);
        if (walking()) gPortRandoWalk->note(to != sSegFrom ? "segment_played" : "segment_failed", sSegPath, "");
        fflush(stdout);
        sSegPlayed++;
        if (to == sSegFrom) {
            portFullrunSegmentFailed(sSegPath); /* (it moved nothing: not again) */
        } else {
            sSegMoved++;
        }
        sState = S_PICK;
        sWait = 0;
        return 0;
    }
    case S_DONE:
    default:
        return 1;
    }
}

int portFullrunFailures(void) {
    return sFail + sStalls;
}
