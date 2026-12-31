/* ap_items_test's game (the test: items_test.cpp): one save file in play, Mario free in the field, an area's items by
 * their words, picked up as the item driver does it (src/driver/itemdrv.c, itemGetPouch). The pouch, the save words and
 * the game's side of the client (ap_native_game_pc.c) are the game's own. */
#include "driver/itemdrv.h"
#include "driver/seqdrv.h"
#include "driver/swdrv.h"
#include "evt/evt_cmd.h"
#include "manager/evtmgr.h"
#include "memory.h"
#include "mario/mario.h"
#include "mario/mario_pouch.h"
#include "mario/mariost.h"
#include "port/ap_native.h"
#include "port/open_world.h"
#include "game.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static GlobalWork sWork;
GlobalWork* gp = &sWork;
static MarioWork sMario;
MarioWork* marioGetPtr(void) { return &sMario; }
BOOL marioChkCtrl(void) { return TRUE; }
static SequenceType sSeq = SEQ_GAME;
SequenceType seqGetSeq(void) { return sSeq; }
void gameSequence(int seq) { sSeq = (SequenceType)seq; }
BOOL seqCheckSeq(void) { return FALSE; }
void* __memAlloc(HEAP_TYPE heap, u32 size) {
    (void)heap;
    return calloc(1, size);
}
static const char* sLeave;
static int sLending;
const char* portModeLeaveLabel(void) { return sLeave; }
int portModeLending(void) { return sLending; } /* (PORT_MODE_HOLDS_TEST: the C files ask it as the Aurora build's do) */
void gameMode(const char* leave, int lending) {
    sLeave = leave;
    sLending = lending;
}
/* (an open world's own items: none here) */
static int sOpen, sTracks[9];
void gameOpen(int chapter, int story) {
    sOpen = 1;
    sTracks[chapter] = story;
}
int portOpenOn(void) { return sOpen; }
int portOpenApFile(void) { return sOpen; }
int portOpenChapterStory(int chapter) { return sTracks[chapter]; }
int portOpenStoryGet(int raw) { return raw; }
int portOpenStoryPeek(int raw) { return raw; }
unsigned portOpenItemAlias(unsigned item) { return item; }

void gameNew(void) {
    char seed[64];
    int stars;
    swInit();
    gp->gsw0 = 60; /* past the prologue */
    pouchInit();
    portApFileChanged(0);
    portApNativeOpenArm(seed, (int)sizeof(seed), &stars); /* (a new file is the connected slot's: portOpenNewFile) */
}

int gameSave(void* out) {
    if (out != NULL) {
        memcpy(out, &sWork, sizeof(sWork));
        memcpy((char*)out + sizeof(sWork), pouchGetPtr(), sizeof(PouchData));
    }
    return (int)(sizeof(sWork) + sizeof(PouchData));
}

void gamePut(const void* from) {
    memcpy(&sWork, from, sizeof(sWork));
    memcpy(pouchGetPtr(), (const char*)from + sizeof(sWork), sizeof(PouchData));
}

void gameLoad(const void* from) {
    if (pouchGetPtr() == NULL) {
        pouchInit();
    }
    gamePut(from);
    portApFileChanged(1);
}

void gameStory(int story) { gp->gsw0 = story; }

void gameMap(const char* map) { snprintf(gp->currentMapName, sizeof(gp->currentMapName), "%s", map); }

int gameHas(int item) { return pouchCheckItem((u32)item); }
int gameHp(void) { return pouchGetPtr()->currentHP; }
int gameStarPieces(void) { return pouchGetPtr()->starPieceCount; }

void gameFillBag(int item) {
    while (pouchGetEmptyHaveItemCnt() > 0) {
        pouchGetPtr()->heldItems[HELD_ITEM_COUNT_BASE - pouchGetEmptyHaveItemCnt()] = (s16)item;
    }
}
void gameDrop(int item) { pouchRemoveItem((ItemType)item); }

/* --- the items lying in the room --- */
static ItemEntry sItems[32];
static int sItemCount;

/* a new room: the ones before are gone */
void gameRoom(void) {
    memset(sItems, 0, sizeof(sItems));
    sItemCount = 0;
}

/* a place's item made by its script's word (evt_item.c's evt_item_entry): its handle, -1 when none lies there */
int gameLay(const void* word, int gswf, int own) {
    static EventEntry sEvent;
    ItemEntry* entry = &sItems[sItemCount];
    int flag = own ? GSWF(gswf) : -1, item;
    if (own && swGet(gswf)) {
        return -1; /* (the item driver makes none whose flag is set) */
    }
    sEvent.eventId++;
    portApEvtBegin(&sEvent);
    portApEvtCommand(&sEvent, word, 1);
    item = portApOnceItem(word, (int)*(const EvtWord*)word, 0, &flag);
    if (item != 0) {
        entry->flags = ITEM_FLAG_USED;
        entry->itemId = item;
        entry->collectFlag = -1;
        if (flag != -1) {
            entry->flags |= ITEM_FLAG_COLLECT_GSWF;
            entry->collectFlag = own ? gswf : flag + EVTDAT_GSWF_BASE;
        }
        portApItemMade(entry);
    }
    portApEvtEnd();
    return item != 0 ? sItemCount++ : -1;
}

/* a shelf's item bought (src/event/evt_shop.c): 1 in the pouch, 0 sold out or no room */
int gameBuy(const void* word) {
    static EventEntry sEvent;
    const int item = (int)*(const s32*)word;
    int got = 0;
    if (portApOnceSoldOut(word, item)) {
        return 0;
    }
    sEvent.eventId++;
    portApEvtBegin(&sEvent);
    portApEvtTaint(&sEvent, word);
    got = pouchGetItem((ItemType)item) != 0;
    portApEvtEnd();
    return got;
}

int gameGive(const void* word, int item) {
    static EventEntry sEvent;
    int got;
    sEvent.eventId++;
    portApEvtBegin(&sEvent);
    portApEvtCommand(&sEvent, word, 1);
    got = pouchGetItem((ItemType)item) != 0;
    portApEvtEnd();
    return got;
}

int gameCoins(const void* word) {
    static EventEntry sEvent;
    sEvent.eventId++;
    return portApCoinsGive(&sEvent, word);
}

int gameDazzle(int* price) {
    int item = 0;
    if (!portApDazzleSeeds()) {
        return -1; /* (src/manager/winmgr.c, src/event/evt_badgeshop.c) */
    }
    return portApDazzleNext(&item, price, NULL) ? item : 0;
}

/* rels/tik/src/tik_00.c's hand-over */
int gameDazzleBuy(void) {
    static EventEntry sEvent;
    int item, got;
    long long place;
    if (!portApDazzleNext(&item, NULL, &place)) {
        return 0;
    }
    sEvent.eventId++;
    portApEvtBegin(&sEvent);
    portApEvtTaintPlace(&sEvent, place);
    got = pouchGetItem((ItemType)item) != 0;
    portApEvtEnd();
    if (got) {
        portApDazzleTaken();
    }
    return got;
}

int portOpenHeldCount(int item) { return pouchCheckItem((u32)item); }

int gameItem(int handle) { return handle >= 0 ? sItems[handle].itemId : 0; }

/* Mario touches it: 1 taken, 0 no room (it lies there still) */
int gameTake(int handle) {
    ItemEntry* entry = &sItems[handle];
    int now;
    if (handle < 0) {
        return 0;
    }
    portApItemPickup(entry);
    now = portApProgressiveItem(entry->itemId);
    entry->itemId = now;
    if (!pouchGetItem((ItemType)entry->itemId)) {
        portApItemPickup(NULL);
        return 0;
    }
    portApItemPickup(NULL);
    if (entry->flags & ITEM_FLAG_COLLECT_GSWF) {
        swSet(entry->collectFlag);
    }
    entry->flags = 0;
    return 1;
}

/* the list's pick is the item just found (itemdrv.c, itemseq_GetItem) */
void gameLeave(int handle, int gone) {
    ItemEntry* entry = &sItems[handle];
    if (gone && (entry->flags & ITEM_FLAG_COLLECT_GSWF)) {
        swSet(entry->collectFlag);
    }
    portApItemLeft(entry, gone);
}
