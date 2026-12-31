/* Unit test for who walks with Mario over a mode (port/walkers.h): the real walkers_pc.c, and members_pc.c's lend and
 * return which every mode with a pouch goes by, over a small model of the game's two party places. A partner the mode
 * put out, or a follower its scenes did, is gone after it; player 3's companion and a chosen "alone" stay. A trade of
 * places with player 3 or 4 (the real coop_baton_pc.c) that stands as the mode starts or ends leaves nobody either. */
#include <stdio.h>
#include <string.h>

#include "driver/seqdrv.h"
#include "driver/swdrv.h"
#include "evt/evt_story.h"
#include "mario/mario.h"
#include "mario/mario_party.h"
#include "mario/mario_pouch.h"
#include "mario/mariost.h"
#include "party.h"
#include "port/coop_baton.h"
#include "port/members.h"
#include "port/players.h"
#include "port/pm64.h"
#include "port/spm.h"
#include "port/walkers.h"

static GlobalWork sGp;
GlobalWork* gp = &sGp;
static PouchData sPouch;
static MarioWork sMario;
static PartyEntry sSlot[3];
static int sOut[3]; /* the member in each place, 0 none (the third: player 4's companion) */
static int sSeq = SEQ_GAME, sHouse, sAlone, sCompanion, sLoads, sOpen, sGuest, sKeys = 1;
static int sEntries; /* partners put out */
static int sLook; /* the look player 3's or 4's companion is drawn in */

s32 seqGetSeq(void) { return sSeq; }
BOOL seqCheckSeq(void) { return 0; }
MarioWork* marioGetPtr(void) { return &sMario; }
PouchData* pouchGetPtr(void) { return &sPouch; }
BOOL marioBgmodeChk(void) { return sHouse; }
BOOL marioChkKey(void) { return sKeys; }
u32 marioStGetSystemLevel(void) { return 0; }
void swSet(s32 no) { sGp.gswf[no / 32] |= 1u << (no % 32); }
void swClear(s32 no) { sGp.gswf[no / 32] &= ~(1u << (no % 32)); }
BOOL swGet(s32 no) { return (sGp.gswf[no / 32] >> (no % 32)) & 1; }
int portStateSyncCoopGuest(void) { return sGuest; }
int portStateSyncOn(void) { return sGuest; }
int portPracticeFileLoads(void) { return sLoads; }
int portOpenOn(void) { return sOpen; }
int portApNativeOn(void) { return 0; }
int portApSessionOn(void) { return 0; }
int portReplayActive(void) { return 0; }
int swStoryPeek(void) { return sGp.gsw0; }
void portLookHpSync(int inBattle) { (void)inBattle; }
int portRandoPoolFree(int m) { (void)m; return 0; }

static void put(int slot, int member) {
    sOut[slot] = member;
    sSlot[slot].currentMemberId = member;
    if (slot < 2) {
        sMario.currPartySlotId[slot] = member != 0 ? slot : -1;
    }
}

PartyEntry* partyGetPtr(s32 id) { return id >= 0 && id < 3 && sOut[id] != 0 ? &sSlot[id] : NULL; }
s32 marioGetPartyId(void) { return sOut[0] != 0 ? 0 : -1; }
s32 marioGetExtraPartyId(void) { return sOut[1] != 0 ? 1 : -1; }
s32 marioGetParty(void) { return sOut[0]; }
s32 partyKill(s32 id) {
    sMario.prevPartyMemberId[id] = sOut[id];
    put(id, 0);
    return 0;
}
s32 partyKill2(s32 id) {
    sMario.prevPartyMemberId[id] = 0;
    put(id, 0);
    return 0;
}
void marioPartyKill(void) { partyKill(0), partyKill(1); }
void portAlonePartnerOut(int member) { sAlone = member >= 1 && member <= 7 ? 0 : sAlone; }
s32 marioPartyEntry(PartyId member) {
    const int slot = member < 8 ? 0 : 1;
    if (member < 1) {
        return -1;
    }
    put(slot, member);
    portAlonePartnerOut(member);
    sEntries++;
    return slot;
}
int portAloneOn(void) { return sAlone; }
void portAloneBegin(int last) {
    sMario.prevPartyMemberId[0] = last;
    sAlone = 1;
}
/* second_player_pc.c's three */
void portPartySwapPartner(int member) {
    if (member >= 1 && member <= 7) {
        marioPartyEntry(member);
    } else if (sOut[0] != 0) {
        partyKill(0);
    }
}
int portCoopStoryFollowerId(void) { return sOut[1] != 0 && sOut[1] != sCompanion ? 1 : -1; }
int portCoopFollowerSaveId(int member) { return member == sCompanion ? 0 : member; }
void marioSetCharMode(s32 mode) { sMario.characterId = mode; }

/* what a trade of places asks (coop_baton_pc.c): Mario stands in the field, both players play, no move runs */
s32 seqGetNextSeq(void) { return sSeq; }
BOOL marioChkCtrl(void) { return sKeys; }
s32 yoshiGetStatus(void) { return 0; }
int portPm64Carried(void) { return 0; }
int portPm64Swimming(void) { return 0; }
int pixlFieldRunning(void) { return 0; }
int portCoopAbilityRunning(void) { return 0; }
int portCoopPlayerHere(int player) { return player == 2 || player == 3; }
int portStateSyncCoopSeatTaken(int seat) { (void)seat; return 0; }
int portCoopPartnerHelper(void) { return 0; }
BOOL partyChkJoin(PartyId member) { (void)member; return 1; }
int portCoopLookOf(int port) { (void)port; return sLook; }
void pouchRevisePartyParam(void) {}
int portPartnerLookNow(int host) {
    unsigned char worn[8];
    portMemberWornGet(worn);
    return worn[host - 1];
}
void portPartnerLookWear(int host, int look) {
    unsigned char worn[8];
    portMemberWornGet(worn);
    worn[host - 1] = (unsigned char)look;
    portMemberWornSet(worn);
}
s32 portPartyEntryExtra(s32 member, f32 x, f32 y, f32 z) {
    (void)x, (void)y, (void)z;
    put(PORT_PARTY_SLOT_COMPANION, member);
    return PORT_PARTY_SLOT_COMPANION;
}
void portPartyKillExtra(void) { put(PORT_PARTY_SLOT_COMPANION, 0); }

static int sBad;
#define CHECK(x) \
    do { \
        if (!(x)) { \
            printf("FAILED line %d: %s (partner %d, follower %d, alone %d)\n", __LINE__, #x, sOut[0], sOut[1], sAlone); \
            sBad++; \
        } \
    } while (0)

enum { GOOMBELLA = 1, KOOPS, BOBBERY, YOSHI, FLURRIE, VIVIAN, MOWZ, EGG, FLAVIO, PUNIO, FRANKLY };

static void fresh(int partner, int follower) {
    memset(&sGp, 0, sizeof(sGp));
    memset(&sPouch, 0, sizeof(sPouch));
    memset(&sMario, 0, sizeof(sMario));
    sGp.gsw0 = 405;
    sSeq = SEQ_GAME;
    sHouse = sAlone = sCompanion = sOpen = sGuest = sEntries = sLook = 0;
    sKeys = 1;
    put(PORT_PARTY_SLOT_COMPANION, 0);
    put(0, partner);
    put(1, follower);
}

/* a mode by its lend alone, as every one of them is: the file's partner before, the loadout's in its battle, the last to
   fight out as it ends */
static void aMode(int before, int fought, int seqAtEnd, int inBattle, int after) {
    PouchData file;
    fresh(before, 0);
    portMembersLend("a mode", PORT_LEND_PLACES);
    file = sPouch;
    if (fought != 0) {
        marioPartyEntry(fought);
    } else {
        portPartySwapPartner(0);
    }
    sEntries = 0;
    sSeq = seqAtEnd;
    sGp.inBattle = inBattle;
    sPouch = file;
    portMembersReturn("a mode");
    CHECK(sOut[0] == after);
}

static void lends(void) {
    aMode(YOSHI, BOBBERY, SEQ_GAME, 0, YOSHI);
    aMode(YOSHI, 0, SEQ_GAME, 0, YOSHI);
    aMode(YOSHI, YOSHI, SEQ_GAME, 0, YOSHI);
    CHECK(sEntries == 0); /* (nobody moved who is there) */
    aMode(0, BOBBERY, SEQ_GAME, 0, 0);
    CHECK(sMario.prevPartyMemberId[0] == 0); /* (no door brings the lent one back) */
    aMode(YOSHI, BOBBERY, SEQ_TITLE, 0, BOBBERY); /* (the title, a battle: not the field's to change) */
    aMode(YOSHI, BOBBERY, SEQ_BATTLE, 1, BOBBERY);
    /* one lend on top of another: the first one's file is the one that is back */
    fresh(YOSHI, 0);
    portMembersLend("outer", PORT_LEND_PLACES);
    marioPartyEntry(KOOPS);
    portMembersLend("inner", PORT_LEND_OWN);
    marioPartyEntry(VIVIAN);
    portMembersReturn("outer");
    CHECK(sOut[0] == YOSHI && portMembersLent() == 0);
    /* a co-op guest's partner is the host's */
    fresh(YOSHI, 0);
    sGuest = 1;
    portMembersLend("the host's run", PORT_LEND_PLACES);
    marioPartyEntry(KOOPS);
    portMembersReturn("the host's run");
    CHECK(sOut[0] == KOOPS);
}

static void walkers(void) {
    PortWalkers w;
    /* a scene's own partner and follower (the pedestal: Goombella and Frankly) */
    fresh(MOWZ, 0);
    portWalkersKeep(&w);
    marioPartyEntry(GOOMBELLA);
    marioPartyEntry(FRANKLY);
    portWalkersPut(&w, "a scene");
    CHECK(sOut[0] == MOWZ && sOut[1] == 0 && sMario.prevPartyMemberId[1] == 0);
    /* a guest who waited at home */
    fresh(MOWZ, PUNIO);
    portWalkersKeep(&w);
    partyKill2(1);
    portWalkersPut(&w, "a visit");
    CHECK(sOut[0] == MOWZ && sOut[1] == PUNIO);
    sEntries = 0;
    portWalkersPut(&w, "again");
    CHECK(sEntries == 0);
    /* player 3's companion is nobody's follower: neither sent home nor made one */
    fresh(MOWZ, 14);
    sCompanion = 14;
    portWalkersKeep(&w);
    CHECK(w.follower == 0);
    marioPartyEntry(KOOPS);
    portWalkersPut(&w, "a mode");
    CHECK(sOut[0] == MOWZ && sOut[1] == 14);
    /* alone by choice before: alone after, the same one resting */
    fresh(0, 0);
    portAloneBegin(YOSHI);
    portWalkersKeep(&w);
    CHECK(w.partner == 0 && w.alone == YOSHI);
    marioPartyEntry(KOOPS);
    CHECK(!sAlone);
    portWalkersPut(&w, "a mode");
    CHECK(sOut[0] == 0 && sAlone && sMario.prevPartyMemberId[0] == YOSHI);
    /* a chapter left in Peach's part, the partner put away in it */
    fresh(FLURRIE, 0);
    portWalkersKeep(&w);
    partyKill(0);
    sMario.characterId = 1;
    portWalkersPut(&w, "the chapter");
    CHECK(sMario.characterId == 0 && sOut[0] == FLURRIE);
    /* a save's replay went on: the partner stays, the follower goes */
    {
        const PortWalkers none = {-1, 0, 0, 0};
        fresh(KOOPS, PUNIO);
        portWalkersPut(&none, "the chapter");
        CHECK(sOut[0] == KOOPS && sOut[1] == 0);
    }
    /* in a house nobody is out: who its door brings back */
    fresh(0, 0);
    sHouse = 1;
    sMario.prevPartyMemberId[0] = MOWZ;
    portWalkersKeep(&w);
    CHECK(w.partner == MOWZ);
    sMario.prevPartyMemberId[0] = KOOPS;
    sMario.prevPartyMemberId[1] = PUNIO;
    portWalkersPut(&w, "a mode");
    CHECK(sOut[0] == 0 && sMario.prevPartyMemberId[0] == MOWZ && sMario.prevPartyMemberId[1] == 0);
}

/* player 3's (h 1) or player 4's (h 2) X on their companion Yoshi, whose ride carries Mario: Yoshi comes out as Mario's
   partner, and his own partner stands in the companion's place */
enum { KOOPS_FORM = 14, YOSHI_FORM = 16 };
static void trade(int h) {
    const int partner = sOut[0];
    CHECK(portCoopBatonStart(h) == 1);
    CHECK(portCoopBatonOn() && sOut[0] == YOSHI && sOut[h] == partner + 12);
}

static void trades(void) {
    PortWalkers w;
    unsigned char worn[8];
    int h;
    /* standing as a visit starts: Koops is the partner to come home to, and the stand-in is nobody's follower */
    for (h = 1; h <= 2; h++) {
        fresh(KOOPS, h == 1 ? YOSHI_FORM : 0);
        sCompanion = h == 1 ? YOSHI_FORM : 0;
        put(PORT_PARTY_SLOT_COMPANION, h == 2 ? YOSHI_FORM : 0);
        trade(h);
        portWalkersKeep(&w);
        CHECK(w.partner == KOOPS && w.follower == 0);
        CHECK(!portCoopBatonOn() && sOut[0] == KOOPS && sOut[h] == YOSHI_FORM);
        portWalkersPut(&w, "a visit");
        CHECK(sOut[0] == KOOPS && sOut[h] == YOSHI_FORM && portCoopStoryFollowerId() < 0);
    }
    /* ... as a mode with a pouch starts, player 3's Yoshi drawn as Parakarry: the look the trade put on Mario's Yoshi
       isn't the file's */
    fresh(KOOPS, YOSHI_FORM);
    sCompanion = YOSHI_FORM;
    sLook = PM64_PARTNER_PARAKARRY;
    trade(1);
    CHECK(portPartnerLookNow(YOSHI) == PM64_PARTNER_PARAKARRY);
    portMembersLend("a mode", PORT_LEND_PLACES);
    marioPartyEntry(BOBBERY);
    portMembersReturn("a mode");
    CHECK(sOut[0] == KOOPS && sOut[1] == YOSHI_FORM && portCoopStoryFollowerId() < 0);
    CHECK(portPartnerLookNow(YOSHI) == 0);
    /* one made in the mode and standing as it is left: the file's partner and its looks, not the mode's */
    fresh(MOWZ, YOSHI_FORM);
    sCompanion = YOSHI_FORM;
    portPartnerLookWear(YOSHI, PM64_PARTNER_SUSHIE);
    portMembersLend("a mode", PORT_LEND_PLACES);
    memset(worn, 0, sizeof(worn));
    portMemberWornSet(worn);
    marioPartyEntry(KOOPS);
    sLook = PM64_PARTNER_PARAKARRY;
    trade(1);
    portMembersReturn("a mode");
    CHECK(!portCoopBatonOn() && sOut[0] == MOWZ && sOut[1] == YOSHI_FORM && portCoopStoryFollowerId() < 0);
    CHECK(portPartnerLookNow(YOSHI) == PM64_PARTNER_SUSHIE);
    sLook = 0;
}

/* a file with a follower in its save, loaded: gone if the story is past him, else he stays; once a load */
static void loaded(int follower, int story, int stays) {
    fresh(GOOMBELLA, follower);
    sGp.gsw0 = story;
    portWalkersMendFrame();
    CHECK(sOut[1] == follower); /* (no load: a test's, a scene's) */
    sLoads++;
    sKeys = 0;
    portWalkersMendFrame();
    CHECK(sOut[1] == follower); /* (a scene runs) */
    sKeys = 1;
    portWalkersMendFrame();
    CHECK((sOut[1] == follower) == stays && sOut[0] == GOOMBELLA);
}

static void mends(void) {
    loaded(PUNIO, 405, 0);
    loaded(PUNIO, STORY_STG1_35_PUNI_JOINS, 1);
    loaded(PUNIO, STORY_STG2_03_02_SEALED_ENTRANCE_2, 1);
    loaded(PUNIO, STORY_STG2_11_X_NAUT_BATTLE, 1);
    loaded(PUNIO, STORY_STG2_11_X_NAUT_BATTLE + 1, 0);
    loaded(FRANKLY, STORY_STG0_12_PUNI_ENCOUNTER, 1);
    loaded(FRANKLY, 405, 0);
    loaded(EGG, STORY_STG3_11_RUNAWAY_EGG, 1);
    loaded(EGG, 405, 0);
    loaded(FLAVIO, STORY_STG5_41_RETURN_TO_THE_GROTTO, 1);
    loaded(FLAVIO, 405, 0);
    loaded(PARTY_MEMBER_BOBBERY_FOLLOWER, STORY_STG4_36_BOBBERYS_DECISION, 1);
    loaded(PARTY_MEMBER_BOBBERY_FOLLOWER, 405, 0);
    /* an open world's chapters come in any order: not by this */
    fresh(GOOMBELLA, PUNIO);
    sOpen = 1;
    sLoads++;
    portWalkersMendFrame();
    CHECK(sOut[1] == PUNIO);
    /* a co-op guest's follower is the host's; player 3's companion is no follower */
    fresh(GOOMBELLA, PUNIO);
    sGuest = 1;
    sLoads++;
    portWalkersMendFrame();
    CHECK(sOut[1] == PUNIO);
    fresh(GOOMBELLA, PARTY_MEMBER_BOBBERY_FOLLOWER);
    sCompanion = PARTY_MEMBER_BOBBERY_FOLLOWER;
    sLoads++;
    portWalkersMendFrame();
    CHECK(sOut[1] == PARTY_MEMBER_BOBBERY_FOLLOWER);
}

int main(void) {
    lends();
    walkers();
    trades();
    mends();
    printf("walkers_test: %s\n", sBad == 0 ? "ok" : "FAILED");
    return sBad != 0;
}
