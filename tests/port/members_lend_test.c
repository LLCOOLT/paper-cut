/* Unit test for the partners lent with a mode's pouch (port/members.h portMembersLend), members_pc.c and look_hp_pc.c
 * as the game links them: a run's partner at the lowest rank whatever the finished file made of him, a rank up one step
 * at a time, every word of the file's partners back after it, a run kept and continued (from an older build's file
 * too), and the other player's battle of a mode online. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "battle/battle.h"
#include "driver/seqdrv.h"
#include "driver/swdrv.h"
#include "mario/mario.h"
#include "mario/mario_party.h"
#include "mario/mario_pouch.h"
#include "mario/mariost.h"
#include "party.h"
#include "port/file_pc.h"
#include "port/file_write.h"
#include "port/look_hp.h"
#include "port/members.h"
#include "port/pm64.h"
#include "port/save_words.h"
#include "port/superluigi.h"
#include "port/walkers.h"

static GlobalWork sGp;
GlobalWork* gp = &sGp;
static PouchData sPouch;
s16 _party_max_hp_table[9][4] = {
    {0, 0, 0, 0},    {10, 20, 30, 200}, {10, 15, 25, 200}, {10, 20, 30, 200}, {10, 20, 30, 200},
    {10, 20, 30, 200}, {10, 15, 25, 200}, {10, 15, 25, 200}, {0, 0, 0, 0},
};
static int sGuest;
static int sField; /* the game is in the field (portMemberFrame does its work) */
static int sWattTime; /* Watt's time in this file's story */

void swSet(s32 no) { sGp.gswf[no / 32] |= 1u << (no % 32); }
void swClear(s32 no) { sGp.gswf[no / 32] &= ~(1u << (no % 32)); }
BOOL swGet(s32 no) { return (sGp.gswf[no / 32] >> (no % 32)) & 1; }
void swByteSet(s32 no, s32 v) { sGp.gsw[no] = (u8)v; }
s32 swByteGet(s32 no) { return sGp.gsw[no]; }

PouchData* pouchGetPtr(void) { return &sPouch; }
/* mario_pouch.c's: each place's max HP from its rank, a linked game's friend worn there his own */
void pouchRevisePartyParam(void) {
    int i, base;
    for (i = 1; i <= 7; i++) {
        PouchPartyData* d = &sPouch.partyData[i];
        base = _party_max_hp_table[i][d->HPLevel];
        portMemberHookMaxHp(i, &base);
        d->baseMaxHP = d->maximumHP = (s16)base;
        if (d->currentHP > d->maximumHP) {
            d->currentHP = d->maximumHP;
        }
    }
}
s32 pouchEquipCheckBadge(s32 id) { (void)id; return 0; }
void pouchSetPartyHP(s32 id, s32 hp) { sPouch.partyData[id].currentHP = hp; }
s32 pouchGetPartyHP(PartyId id) { return sPouch.partyData[id].currentHP; }
char* pouchGetYoshiName(void) { static char n[] = "Yoshi"; return n; }
s32 marioChkCtrl(void) { return 1; }
s32 marioGetPartyId(void) { return -1; }
PartyId marioGetParty(void) { return 0; }
void marioPartyKill(void) {}
s32 swStoryPeek(void) { return 0; }
PartyEntry* partyGetPtr(s32 id) { (void)id; return NULL; }
u32 marioStGetSystemLevel(void) { return 0; }
BOOL marioCheckMenuDisable(void) { return 1; }
MarioWork* marioGetPtr(void) { static MarioWork m; return &m; }
BOOL marioBgmodeChk(void) { return 0; }
s32 seqGetSeq(void) { return sField ? SEQ_GAME : SEQ_TITLE; }
const char* msgSearch(const char* key) { return key; }
void portWalkersKeep(PortWalkers* w) { (void)w; } /* (their own test: walkers_test.c) */
void portWalkersPut(const PortWalkers* w, const char* who) { (void)w, (void)who; }
int portPartySwapPartner(int id) { (void)id; return 0; }

static int moves(int m, int rank, struct BattleWeapon** out, const char** names, int max) {
    const int n = rank >= 2 ? 4 : rank >= 1 ? 3 : 2; /* (pm64_partner_pc.c portPm64MemberMoves) */
    (void)m, (void)out, (void)names, (void)max;
    return n;
}
void portPm64UnitsInit(void) {
    portMemberRegisterMoves(PORT_MEMBER_PM64_FIRST, PORT_MEMBER_PIXL_FIRST - 1, moves);
}
void portPixlUnitsInit(void) {}
const char* portPm64PartnerName(int p) { (void)p; return "PM64"; }
const char* portPm64PartnerNameGame(int p) { (void)p; return "PM64"; }
int portPm64JoinHeld(void) { return 0; }
int portPm64PartnersActive(void) { return 1; }
int portPm64JoinByBoss(void) { return 0; }
int portPm64BossBeaten(int f) { (void)f; return 0; }
int portPm64BossOf(int p) { (void)p; return -1; }
int portPm64WattTime(void) { return sWattTime; }
void portPm64SlotLook(int slot, int p) { (void)slot, (void)p; }
int portSpmPixlPartyOn(void) { return 1; }
const char* portSpmPixlName(int i) { (void)i; return "Pixl"; }
const char* portSpmPixlMenuNameByIndex(int i) { (void)i; return "Pixl"; }
int portSpmPixlJoinByBoss(void) { return 0; }
int portSpmPixlBoss(int i) { (void)i; return 0; }
int portSpmBossBeaten(int b) { (void)b; return 0; }
int portSpmPixlNthOn(int h, int k) { (void)h, (void)k; return 0; }
void portSpmPixlStandInJoin(int i) { (void)i; }
void portSpmPixlSlotLook(int s, int w) { (void)s, (void)w; }
void portLuigiSlotLook(int s, int f) { (void)s, (void)f; }
int portLuigiPartnersSetting(void) { return 1; }
int portLuigiEngineCarried(int e) {
    const int v = sGp.gsw[PORT_GSW_PM64_FIRST + e];
    return v >= PORT_SL_WORN_CODE(1) && portMemberAvailable(portMemberOfLuigi(v - PORT_SL_WORN_CODE(0)));
}
int portRandoPoolFree(int m) { (void)m; return 0; }
int portRandoPoolCarried(int e) { (void)e; return 0; }
int portPcApLocked(int k, int i) { (void)k, (void)i; return 0; }
int portReplayActive(void) { return 0; }
int portLegendRank(int p) { (void)p; return 0; }
int portMsgHas(const char* t) { (void)t; return 0; }
void portModsSetMessage(const char* t, const char* x) { (void)t, (void)x; }
void portSlSetMessage(const char* t, const char* x) { (void)t, (void)x; }
const char* portTrGameNoPlayAs(const char* s) { return s; }
int portStateSyncOn(void) { return 0; }
int portStateSyncCoopHost(void) { return 0; }
int portStateSyncCoopGuest(void) { return sGuest; }
int portStateSyncHostWorld(void) { return sGuest; }
int portStateSyncCoopHostWorn(int p, int* w) { (void)p, (void)w; return 0; }
int portSettingsExtraRaw(const char* k, int* v) { (void)k, (void)v; return 0; }
int portSettingsExtraWasSet(const char* k) { (void)k; return 0; }
static int sSharedHp; /* Shared partner HP */
int portGameplus(const char* k) { return sSharedHp && !strcmp(k, "shared_partner_hp"); }
int portStoryReached(int s) { (void)s; return sWattTime; }
void portMemberMendFrame(void) {}
FILE* portFopen(const char* path, const char* mode) { return fopen(path, mode); }
FILE* portKeptOpen(const char* path, const char* mode, int* read) { /* (all of the test's files can be read) */
    *read = 1;
    return portFopen(path, mode);
}
int portFileWriteAll(const char* path, const void* data, size_t size) {
    FILE* f = fopen(path, "wb");
    const int ok = f != NULL && fwrite(data, 1, size, f) == size;
    return f != NULL && fclose(f) == 0 && ok;
}

static int sBad;
#define CHECK(x) \
    do { \
        if (!(x)) { \
            printf("FAILED line %d: %s\n", __LINE__, #x); \
            sBad++; \
        } \
    } while (0)

enum { YOSHI = 4, GOOMBELLA = 1, MOWZ = 7 };

static int moveCount(int m) {
    return portMemberMoves(m, portMemberRank(m), NULL, NULL, 8);
}

/* a finished file: the seven at Ultra, Parakarry (if met) and Blooey at Ultra, Parakarry worn on Yoshi's place, 21 of
   30 HP, Yoshi put away at 7 */
static void finishedFile(int met) {
    int i;
    memset(&sGp, 0, sizeof(sGp));
    memset(&sPouch, 0, sizeof(sPouch));
    portMemberFileLoaded();
    for (i = 1; i <= 7; i++) {
        PouchPartyData* d = &sPouch.partyData[i];
        d->flags = POUCH_PARTY_FLAG_JOINED;
        d->HPLevel = d->attackLevel = d->techLevel = 2;
        d->currentHP = d->maximumHP = 25;
    }
    pouchRevisePartyParam();
    portLookHpSync(0);
    portMemberSetJoined(portMemberOfLuigi(PORT_SL_FRIEND_BLOOEY));
    portMemberSetRank(portMemberOfLuigi(PORT_SL_FRIEND_BLOOEY), 2);
    sPouch.partyData[YOSHI].currentHP = 7;
    if (met) {
        const int para = portMemberOfPm64(PM64_PARTNER_PARAKARRY);
        portMemberSetJoined(para);
        portMemberSetRank(para, 2);
        portMemberWear(para);
        sPouch.partyData[YOSHI].currentHP = 21;
        CHECK(portMemberRank(para) == 2 && moveCount(para) == 4);
    }
}

/* what the roguelike does: nobody in the pouch, then the partner drawn, his host's place at the lowest rank */
static void emptyPouch(void) {
    static const unsigned char kNone[8] = {0};
    int i;
    for (i = 1; i <= 7; i++) {
        PouchPartyData* d = &sPouch.partyData[i];
        d->flags = 0;
        d->HPLevel = d->attackLevel = d->techLevel = 0;
    }
    portMemberWornSet(kNone);
}

static void draw(int host, int m) {
    PouchPartyData* d = &sPouch.partyData[host];
    d->flags = POUCH_PARTY_FLAG_JOINED;
    d->HPLevel = d->attackLevel = d->techLevel = 0;
    portMemberLentJoin(m);
    portMemberWear(m);
    portLookHpSync(0);
    pouchRevisePartyParam();
    d->currentHP = d->maximumHP;
}

static void aRun(int met) {
    static GlobalWork was;
    static PouchData file;
    const int para = portMemberOfPm64(PM64_PARTNER_PARAKARRY);
    const int blooey = portMemberOfLuigi(PORT_SL_FRIEND_BLOOEY);
    PouchPartyData* d = &sPouch.partyData[YOSHI];
    int hp, max;
    finishedFile(met);
    was = sGp;
    portMembersLend("run", PORT_LEND_PLACES);
    file = sPouch;
    emptyPouch();
    CHECK(portMembersPlaceRanks());
    CHECK(!portMemberAvailable(blooey)); /* (Mario starts alone) */
    CHECK(!portMemberAvailable(para));
    /* the start */
    draw(YOSHI, para);
    CHECK(portMemberWorn(YOSHI) == para);
    CHECK(portMemberRank(para) == 0 && moveCount(para) == 2);
    CHECK(d->currentHP == 10 && d->maximumHP == 10);
    portMemberHp(para, &hp, &max);
    CHECK(hp == 10 && max == 10);
    portMemberRaiseRankFlags(para, 2); /* (nothing of the story raises him) */
    CHECK(portMemberRank(para) == 0);
    /* one rank up */
    CHECK(portMemberPlaceRankUp(YOSHI) == 1);
    CHECK(portMemberRank(para) == 1 && moveCount(para) == 3 && d->currentHP == 20 && d->maximumHP == 20);
    /* his place's own partner picked in the run, and he again: the same rank, the same HP */
    d->currentHP = 13;
    portMemberWear(YOSHI);
    CHECK(portMemberRank(YOSHI) == 1 && d->currentHP == 13 && d->techLevel == 1);
    portMemberWear(para);
    CHECK(portMemberRank(para) == 1 && d->currentHP == 13);
    swSet(128 + 5); /* (a badge of the run's: pouchGetItem) */
    /* the run kept, and continued later from another state of the file */
    {
        unsigned char worn[8];
        const PouchData run = sPouch;
        portMemberWornGet(worn);
        sPouch = file;
        portMembersReturn("run");
        CHECK(memcmp(&sGp, &was, sizeof(sGp)) == 0);
        portMembersLend("run", PORT_LEND_PLACES);
        sPouch = run;
        portMembersLentWear(worn, NULL); /* (an older build's run: no part of the lend's in its file) */
        CHECK(portMemberWorn(YOSHI) == para && portMemberRank(para) == 1 && moveCount(para) == 3);
        CHECK(d->currentHP == 13 && d->maximumHP == 20);
        portLookHpSync(0);
        CHECK(portMemberRank(para) == 1 && d->currentHP == 13);
    }
    /* at most Ultra */
    CHECK(portMemberPlaceRankUp(YOSHI) == 2 && moveCount(para) == 4 && d->maximumHP == 30);
    CHECK(portMemberPlaceRankUp(YOSHI) == 2);
    /* the end: the file as it was */
    sPouch = file;
    portMembersReturn("run");
    CHECK(portMembersLent() == 0);
    CHECK(memcmp(&sGp, &was, sizeof(sGp)) == 0);
    portLookHpSync(0);
    CHECK(memcmp(&sGp, &was, sizeof(sGp)) == 0 && memcmp(&sPouch, &file, sizeof(file)) == 0);
    CHECK(portMemberJoined(para) == met);
    CHECK(!met || (portMemberRank(para) == 2 && d->currentHP == 21));
    CHECK(portMemberRank(YOSHI) == 2 && portMemberAvailable(blooey));
}

/* a file at the lowest rank: a run's ranks don't go into it (they did: a look changed in the run kept them) */
static void nothingWon(void) {
    static GlobalWork was;
    static PouchData file;
    const int goombario = portMemberOfPm64(PM64_PARTNER_GOOMBARIO);
    finishedFile(0);
    memset(sGp.gswf, 0, sizeof(sGp.gswf));
    memset(sGp.gsw, 0, sizeof(sGp.gsw));
    sPouch.partyData[GOOMBELLA].HPLevel = sPouch.partyData[GOOMBELLA].attackLevel =
        sPouch.partyData[GOOMBELLA].techLevel = 0;
    portMemberSetJoined(goombario);
    portLookHpSync(0);
    was = sGp;
    portMembersLend("run", PORT_LEND_PLACES);
    file = sPouch;
    emptyPouch();
    draw(GOOMBELLA, goombario);
    portMemberWear(GOOMBELLA);
    portMemberPlaceRankUp(GOOMBELLA);
    portMemberPlaceRankUp(GOOMBELLA);
    portMemberWear(goombario);
    CHECK(portMemberRank(goombario) == 2);
    sPouch = file;
    portMembersReturn("run");
    CHECK(memcmp(&sGp, &was, sizeof(sGp)) == 0);
    CHECK(portMemberRank(GOOMBELLA) == 0 && portMemberRank(goombario) == 0);
}

/* the Pit of 1000 plays on a copy of the file: each member as on the file, a pick's rank the worn one's, all back */
static void aCopy(void) {
    static GlobalWork was;
    static PouchData file, run;
    unsigned char worn[8];
    const int goombario = portMemberOfPm64(PM64_PARTNER_GOOMBARIO);
    finishedFile(0);
    portMemberSetJoined(goombario); /* (joined, at the lowest rank; Goombella at Ultra) */
    was = sGp;
    portMembersLend("pit", PORT_LEND_OWN);
    file = sPouch;
    portMemberWear(goombario);
    CHECK(portMemberRank(goombario) == 0 && portMemberRank(GOOMBELLA) == 2);
    CHECK(portMemberPlaceRankUp(GOOMBELLA) == 1);
    CHECK(portMemberRank(goombario) == 1 && moveCount(goombario) == 3 && portMemberRank(GOOMBELLA) == 2);
    run = sPouch;
    portMemberWornGet(worn);
    sPouch = file;
    portMembersReturn("pit");
    CHECK(memcmp(&sGp, &was, sizeof(sGp)) == 0 && portMemberRank(goombario) == 0);
    portMembersLend("pit", PORT_LEND_OWN); /* (continued) */
    sPouch = run;
    portMembersLentWear(worn, NULL);
    CHECK(portMemberWorn(GOOMBELLA) == goombario && portMemberRank(goombario) == 1);
    portMemberWear(GOOMBELLA);
    CHECK(portMemberRank(GOOMBELLA) == 2 && sPouch.partyData[GOOMBELLA].techLevel == 2);
    sPouch = file;
    portMembersReturn("pit");
    CHECK(memcmp(&sGp, &was, sizeof(sGp)) == 0);
}

/* a co-op guest's words are the host's world's: read by place, never put back over what came meanwhile */
static void aGuest(void) {
    const int para = portMemberOfPm64(PM64_PARTNER_PARAKARRY);
    finishedFile(1);
    sGuest = 1;
    portMembersLend("the host's run", PORT_LEND_PLACES);
    portMembersLend("the host's run", PORT_LEND_PLACES);
    sPouch.partyData[YOSHI].techLevel = 0;
    CHECK(portMemberRank(para) == 0);
    sGp.gsw[PORT_GSW_PM64_FIRST + YOSHI] = 0;
    portMembersReturn("the host's run");
    CHECK(portMembersLent() == 0 && sGp.gsw[PORT_GSW_PM64_FIRST + YOSHI] == 0);
    sGuest = 0;
}

static const char kRunFile[] = "members_lend_test_run.bin";

/* the run left and its file written, then another state of the file and the run read and continued. old: the file an
   older build wrote, the record alone */
static void keepAndLeave(const PouchData* file, const char* who, unsigned char worn[8], int old) {
    PortLentKeep k;
    portMemberWornGet(worn);
    portMembersLentKeep(&k);
    CHECK(old ? portFileWriteAll(kRunFile, &sPouch, sizeof(sPouch))
              : portLentRunWrite(kRunFile, &sPouch, sizeof(sPouch), &k));
    sPouch = *file;
    portMembersReturn(who);
}

static void readAndGoOn(const char* who, int kind, const unsigned char worn[8], int old) {
    PortLentKeep k;
    PouchData run;
    CHECK(portLentRunRead(kRunFile, &run, sizeof(run), NULL));
    CHECK(portLentRunRead(kRunFile, &run, sizeof(run), &k));
    CHECK((k.magic == 0) == (old != 0));
    portMembersLend(who, kind);
    sPouch = run;
    portMembersLentWear(worn, &k);
    portLookHpSync(0);
}

/* a friend the file never met, drawn in a run and put away again when the run is kept: he is still with it */
static void drawnAndPutAway(void) {
    static GlobalWork was;
    static PouchData file;
    unsigned char worn[8];
    const int para = portMemberOfPm64(PM64_PARTNER_PARAKARRY);
    const int kooper = portMemberOfPm64(PM64_PARTNER_KOOPER);
    finishedFile(0);
    was = sGp;
    portMembersLend("run", PORT_LEND_PLACES);
    file = sPouch;
    emptyPouch();
    draw(YOSHI, para);
    CHECK(portMemberPlaceRankUp(YOSHI) == 1);
    portMemberWear(YOSHI);
    CHECK(portMemberAvailable(para));
    keepAndLeave(&file, "run", worn, 0);
    CHECK(!portMemberJoined(para) && memcmp(&sGp, &was, sizeof(sGp)) == 0);
    readAndGoOn("run", PORT_LEND_PLACES, worn, 0);
    CHECK(portMemberJoined(para) && portMemberAvailable(para) && !portMemberJoined(kooper));
    CHECK(portMemberWorn(YOSHI) == YOSHI && portMemberRank(YOSHI) == 1);
    portMemberWear(para);
    CHECK(portMemberWorn(YOSHI) == para && portMemberRank(para) == 1 && moveCount(para) == 3);
    sPouch = file;
    portMembersReturn("run");
    CHECK(memcmp(&sGp, &was, sizeof(sGp)) == 0 && !portMemberJoined(para));
    /* cut short: no run; its last part cut short: the run, as an older build's */
    {
        PortLentKeep k;
        PouchData run = file;
        FILE* f = fopen(kRunFile, "wb");
        fwrite(&run, 1, sizeof(run) - 1, f);
        fclose(f);
        CHECK(!portLentRunRead(kRunFile, &run, sizeof(run), &k) && k.magic == 0);
    }
}

/* the Pit of 1000 kept, then continued on a file further on: every friend as the run had him, not as this file has */
static void aCopyLater(int old) {
    static GlobalWork later;
    static PouchData file, laterPouch;
    unsigned char worn[8];
    const int goombario = portMemberOfPm64(PM64_PARTNER_GOOMBARIO);
    const int kooper = portMemberOfPm64(PM64_PARTNER_KOOPER);
    const int para = portMemberOfPm64(PM64_PARTNER_PARAKARRY);
    const int blooey = portMemberOfLuigi(PORT_SL_FRIEND_BLOOEY);
    int hp, max;
    finishedFile(0);
    portMemberSetJoined(goombario); /* (both at the lowest rank) */
    portMemberSetJoined(kooper);
    portMembersLend("pit", PORT_LEND_OWN);
    file = sPouch;
    /* Kooper a rank up, hurt, then put away; Goombario worn, at the lowest rank; Parakarry drawn, put away */
    portMemberWear(kooper);
    CHECK(portMemberPlaceRankUp(2) == 1);
    sPouch.partyData[2].currentHP = 4;
    portMemberWear(2);
    portMemberHp(kooper, &hp, &max);
    CHECK(portMemberRank(kooper) == 1 && hp == 4);
    portMemberLentJoin(para);
    portMemberWear(goombario);
    CHECK(portMemberRank(goombario) == 0 && sPouch.partyData[GOOMBELLA].techLevel == 0);
    keepAndLeave(&file, "pit", worn, old);
    CHECK(portMemberRank(kooper) == 0 && !portMemberJoined(para));
    /* the story goes on: Goombario and Kooper at Ultra, one more friend met */
    portMemberSetRank(goombario, 2);
    portMemberSetRank(kooper, 2);
    portMemberSetJoined(portMemberOfPm64(PM64_PARTNER_BOMBETTE));
    later = sGp;
    laterPouch = sPouch;
    readAndGoOn("pit", PORT_LEND_OWN, worn, old);
    CHECK(portMemberWorn(GOOMBELLA) == goombario);
    CHECK(portMemberRank(goombario) == 0 && moveCount(goombario) == 2 && sPouch.partyData[GOOMBELLA].techLevel == 0);
    if (!old) { /* (an older build kept only who was worn) */
        portMemberHp(kooper, &hp, &max);
        CHECK(portMemberRank(kooper) == 1 && moveCount(kooper) == 3 && hp == 4);
        CHECK(portMemberJoined(para) && portMemberJoined(blooey));
        CHECK(!portMemberJoined(portMemberOfPm64(PM64_PARTNER_BOMBETTE)));
        portMemberWear(kooper);
        CHECK(sPouch.partyData[2].techLevel == 1 && sPouch.partyData[2].currentHP == 4);
        portMemberWear(2);
        CHECK(portMemberRank(2) == 2 && sPouch.partyData[2].techLevel == 2);
    }
    portMemberWear(GOOMBELLA);
    CHECK(portMemberRank(GOOMBELLA) == 2 && sPouch.partyData[GOOMBELLA].techLevel == 2);
    swSet(128 + 5); /* (a badge picked in the run: not the file's Badges page's) */
    sPouch = laterPouch;
    portMembersReturn("pit");
    CHECK(memcmp(&sGp, &later, sizeof(sGp)) == 0);
    CHECK(portMemberRank(goombario) == 2 && portMemberRank(kooper) == 2 && !portMemberJoined(para));
}

/* a friend of Luigi's on a place whose own partner hasn't joined: kept and continued with his rank */
static void aCopyLuigi(int old) {
    static PouchData file;
    unsigned char worn[8];
    const int blooey = portMemberOfLuigi(PORT_SL_FRIEND_BLOOEY);
    finishedFile(0);
    portMemberSetRank(blooey, 0);
    sPouch.partyData[GOOMBELLA].flags = 0;
    portMembersLend("pit", PORT_LEND_OWN);
    file = sPouch;
    portMemberWear(blooey);
    CHECK(portMemberPlaceRankUp(GOOMBELLA) == 1 && portMemberRank(blooey) == 1);
    keepAndLeave(&file, "pit", worn, old);
    portMemberSetRank(blooey, 2);
    readAndGoOn("pit", PORT_LEND_OWN, worn, old);
    CHECK(portMemberWorn(GOOMBELLA) == blooey && portMemberRank(blooey) == 1);
    sPouch = file;
    portMembersReturn("pit");
    CHECK(portMemberRank(blooey) == 2);
}

/* online: the host's boss rush with a lent loadout, its battle in the guest's game (statesync_battle_pc.c takeInvite,
   endBattle): the same rank and moves for a friend worn there on both, whatever each file has, known there or not */
static void aGuestsBattle(int fileRank, int loadout, int known, int away) {
    static GlobalWork hostGp, guestGp;
    static PouchData hostPouch, guestPouch;
    unsigned char worn[8], recs[21], ownWorn[8], ownRecs[21];
    unsigned with;
    const int para = portMemberOfPm64(PM64_PARTNER_PARAKARRY);
    const int kooper = portMemberOfPm64(PM64_PARTNER_KOOPER);
    int i, lent, rank, n;
    /* the host */
    finishedFile(1);
    portMemberSetRank(para, fileRank);
    guestGp = sGp; /* (playing together: the guest has the host's world) */
    guestPouch = sPouch;
    portMembersLend("the boss modes", PORT_LEND_PLACES);
    for (i = 1; i <= 7; i++) {
        PouchPartyData* d = &sPouch.partyData[i];
        d->HPLevel = d->attackLevel = d->techLevel = (s16)loadout;
    }
    pouchRevisePartyParam();
    lent = portMembersLent();
    rank = portMemberRank(para);
    n = moveCount(para);
    CHECK(lent == PORT_LEND_PLACES && rank == loadout);
    if (away) { /* (with the host's mode, put away: in his Change Partner list all the same) */
        portMemberWear(YOSHI);
        CHECK(portMemberAvailable(para));
    }
    portMemberWornGet(worn);
    portMemberPackWornRecords(recs);
    with = portMembersLentWith();
    hostGp = sGp;
    hostPouch = sPouch;
    /* the guest: another game, nothing lent */
    portMemberFileLoaded();
    sGuest = 1;
    sGp = guestGp;
    if (!known) { /* (a friend only drawn in the host's mode) */
        swClear(PORT_GSWF_MEMBER_JOINED_FIRST + para - 1);
    }
    portMemberSetJoined(kooper); /* (one the host's mode hasn't: not in its lists, so not in these) */
    guestGp = sGp;
    sPouch = guestPouch;
    portMemberWornGet(ownWorn);
    portMemberPackWornRecords(ownRecs);
    portMembersLend("the other player's battle", lent);
    portMembersLentTake(worn, with);
    portMemberWornSet(worn);
    portMemberApplyWornRecords(recs);
    sPouch = hostPouch;
    CHECK(portMemberAvailable(para) && !portMemberAvailable(kooper));
    if (away) { /* (Change Partner, by the host or this player: he comes in both games) */
        CHECK(portMemberWorn(YOSHI) == YOSHI);
        portMemberWear(para);
    }
    CHECK(portMemberWorn(YOSHI) == para && portMemberRank(para) == rank && moveCount(para) == n);
    /* its end */
    sPouch = guestPouch;
    portMembersReturn("the other player's battle");
    portMemberWornSet(ownWorn);
    portMemberApplyWornRecords(ownRecs);
    CHECK(portMembersLent() == 0 && memcmp(&sGp, &guestGp, sizeof(sGp)) == 0);
    CHECK(!known || portMemberRank(para) == fileRank);
    CHECK(portMemberJoined(para) == known && portMemberJoined(kooper));
    sGuest = 0;
}

/* a co-op guest following the host's run (rogue_net_aurora.c mirrorFrame): who is with it by the host's word each frame,
   nobody of the run before it left, and an older host's, which tells only who is worn */
static void aGuestsRun(void) {
    static const unsigned char kNone[8] = {0};
    unsigned char worn[8] = {0};
    unsigned with;
    const int para = portMemberOfPm64(PM64_PARTNER_PARAKARRY);
    const int kooper = portMemberOfPm64(PM64_PARTNER_KOOPER);
    CHECK(portMembersLentWith() == 0);
    finishedFile(0);
    portMembersLend("run", PORT_LEND_PLACES);
    emptyPouch();
    draw(YOSHI, para);
    portMemberWear(YOSHI);
    with = portMembersLentWith();
    portMemberFileLoaded();
    sGuest = 1;
    portMembersLend("the host's run", PORT_LEND_PLACES);
    CHECK(!portMemberJoined(para));
    portMembersLentTake(kNone, with);
    CHECK(portMemberJoined(para) && portMemberAvailable(para) && !portMemberJoined(kooper));
    CHECK(portMembersLentWith() == with);
    portMembersLentTake(kNone, with & 0x80000000u); /* (another run, nobody with it) */
    CHECK(!portMemberJoined(para));
    portMembersReturn("the host's run");
    portMembersLend("the host's run", PORT_LEND_PLACES);
    worn[YOSHI - 1] = PM64_PARTNER_PARAKARRY;
    portMembersLentTake(worn, 0);
    portMembersLentTake(kNone, 0);
    CHECK(portMemberJoined(para));
    portMembersReturn("the host's run");
    CHECK(!portMemberJoined(para));
    sGuest = 0;
}

enum { PLACE_NOBODY, PLACE_HERS, PLACE_WATTS };

/* a file with Ms. Mowz's place empty, hers at Ultra, or Watt's, who stands in for her */
static void mowzFile(int whose) {
    const int watt = portMemberOfPm64(PM64_PARTNER_WATT);
    PouchPartyData* d = &sPouch.partyData[MOWZ];
    finishedFile(0);
    sGp.gsw[PORT_GSW_MEMBERS_FIRST] = 255; /* (a file of this build's: nothing to migrate) */
    if (whose == PLACE_HERS) {
        CHECK(portMemberJoined(MOWZ) && portMemberRank(MOWZ) == 2);
        return;
    }
    d->flags = 0;
    d->HPLevel = d->attackLevel = d->techLevel = 0;
    portMemberSetRank(MOWZ, 0);
    memset(&sGp.gsw[PORT_GSW_LOOK_HP_POUCH_FIRST], 0, 7);
    if (whose == PLACE_WATTS) {
        portMemberSetJoined(watt);
        sField = sWattTime = 1;
        portMemberFrame();
        sField = sWattTime = 0;
        CHECK(portMemberStandIn(MOWZ) && portMemberWorn(MOWZ) == watt && !portMemberJoined(MOWZ));
    }
    portLookHpSync(0);
    pouchRevisePartyParam();
}

static void mowzPlaceIs(int whose) {
    const int watt = portMemberOfPm64(PM64_PARTNER_WATT);
    CHECK(portMemberJoined(MOWZ) == (whose == PLACE_HERS) && portMemberAvailable(MOWZ) == (whose == PLACE_HERS));
    CHECK(((sPouch.partyData[MOWZ].flags & POUCH_PARTY_FLAG_JOINED) != 0) == (whose != PLACE_NOBODY));
    CHECK(portMemberStandIn(MOWZ) == (whose == PLACE_WATTS));
    if (whose == PLACE_HERS) {
        CHECK(portMemberWorn(MOWZ) == MOWZ && portMemberRank(MOWZ) == 2 && sPouch.partyData[MOWZ].techLevel == 2);
    } else if (whose == PLACE_WATTS) {
        CHECK(portMemberWorn(MOWZ) == watt && portMemberAvailable(watt));
    }
}

/* the Pit of 1000 kept with Ms. Mowz's place one way and continued on a file with it another: the run's, played on in
   the field at any point of that file's story, and the file's back after it */
static void mowzPlace(int run, int later, int time, int old) {
    static GlobalWork was;
    static PouchData file;
    unsigned char worn[8];
    int i;
    mowzFile(run);
    portMembersLend("pit", PORT_LEND_OWN);
    file = sPouch;
    keepAndLeave(&file, "pit", worn, old);
    mowzPlaceIs(run);
    mowzFile(later);
    was = sGp;
    file = sPouch;
    readAndGoOn("pit", PORT_LEND_OWN, worn, old);
    mowzPlaceIs(run);
    sWattTime = time;
    if (!old) { /* (an older build's run tells nothing of who stands in: the story decides, as in it) */
        sField = 1;
        for (i = 0; i < 3; i++) {
            portMemberFrame();
        }
        mowzPlaceIs(run);
    }
    sPouch = file;
    portMembersReturn("pit");
    sField = sWattTime = 0;
    CHECK(memcmp(&sGp, &was, sizeof(sGp)) == 0);
    mowzPlaceIs(later);
}

/* a chapter's lent kit: everyone at its rank, full */
static void aKit(void) {
    const int para = portMemberOfPm64(PM64_PARTNER_PARAKARRY);
    int i;
    finishedFile(1);
    for (i = 1; i <= 7; i++) {
        sPouch.partyData[i].HPLevel = sPouch.partyData[i].attackLevel = sPouch.partyData[i].techLevel = 1;
    }
    portMembersAllAtRank(1);
    pouchRevisePartyParam();
    for (i = 1; i <= 7; i++) {
        sPouch.partyData[i].currentHP = sPouch.partyData[i].maximumHP;
    }
    portLookHpSync(0);
    CHECK(portMemberRank(para) == 1 && moveCount(para) == 3 && sPouch.partyData[YOSHI].currentHP == 20);
    portMemberWear(YOSHI);
    CHECK(portMemberRank(YOSHI) == 1 && sPouch.partyData[YOSHI].currentHP == 20);
}

/* Shared partner HP: a list shows each friend of a place as he is once picked (it had the max HP of the one in the place:
   4/30 for a friend at the lowest rank who came in with 4/10) */
static void sharedHp(void) {
    const int para = portMemberOfPm64(PM64_PARTNER_PARAKARRY);
    PouchPartyData* const d = &sPouch.partyData[YOSHI];
    int i, hp, max;
    sSharedHp = 1;
    finishedFile(1);
    portMemberSetRank(para, 0);
    for (i = 0; i < 2; i++) {
        portMemberWear(YOSHI);
        d->currentHP = i == 0 ? 4 : 25;
        portMemberHp(YOSHI, &hp, &max);
        CHECK(hp == d->currentHP && max == 30);
        portMemberHp(para, &hp, &max);
        CHECK(hp == (i == 0 ? 4 : 10) && max == 10);
        portMemberWear(para);
        CHECK(d->currentHP == hp && d->maximumHP == max);
        portMemberHp(YOSHI, &hp, &max);
        CHECK(hp == d->currentHP && max == 30);
    }
    sSharedHp = 0;
}

int main(void) {
    sharedHp();
    aRun(1);
    aRun(0); /* (Parakarry not met on the file: the run has him all the same) */
    nothingWon();
    aCopy();
    drawnAndPutAway();
    aCopyLater(0);
    aCopyLater(1);
    aCopyLuigi(0);
    aCopyLuigi(1);
    remove(kRunFile);
    aGuest();
    aGuestsBattle(2, 1, 1, 0); /* (Ultra on the file, the middle loadout) */
    aGuestsBattle(0, 2, 1, 0); /* (the lowest on the file, the late one) */
    aGuestsBattle(2, 1, 0, 0);
    aGuestsBattle(2, 1, 1, 1);
    aGuestsBattle(2, 1, 0, 1);
    aGuestsRun();
    {
        int run, later, time;
        for (run = PLACE_NOBODY; run <= PLACE_WATTS; run++) {
            for (later = PLACE_NOBODY; later <= PLACE_WATTS; later++) {
                for (time = 0; time < 2; time++) {
                    mowzPlace(run, later, time, 0);
                }
            }
        }
    }
    mowzPlace(PLACE_HERS, PLACE_WATTS, 1, 1);
    remove(kRunFile);
    aKit();
    printf("members_lend_test: %s\n", sBad == 0 ? "ok" : "FAILED");
    return sBad != 0;
}
