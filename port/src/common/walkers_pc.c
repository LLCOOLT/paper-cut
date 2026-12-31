/* Who walks with Mario, kept over a mode and put back after it (port/include/port/walkers.h). */
#include "port/walkers.h"
#include "port/alone.h"
#include "port/ap_native.h"
#include "port/coop_baton.h"
#include "port/open_world.h"
#include "port/players.h"
#include "port/practice.h"
#include "port/statesync.h"
#include "driver/seqdrv.h"
#include "evt/evt_story.h"
#include "mario/mario.h"
#include "mario/mario_party.h"
#include "mario/mariost.h"
#include "party.h"
#include <stdio.h>

int portCoopFollowerSaveId(int memberId); /* second_player_pc.c: 0 for player 3's companion */

static int isPartner(int member) {
    return member >= PARTY_MEMBER_GOOMBELLA && member <= PARTY_MEMBER_MS_MOWZ;
}

/* nobody in the follower's place, player 3's companion neither: what it remembers is the one put away */
static int placeEmpty(void) {
    return partyGetPtr(marioGetExtraPartyId()) == NULL;
}

/* the two places as they are (cardSaveSlot's own reading, for no trade of places standing) */
static void walkersNow(PortWalkers* w) {
    const MarioWork* mario = marioGetPtr();
    const PartyEntry* party;
    s32 id;
    w->partner = -1;
    w->alone = w->follower = w->player = 0;
    if (gp == NULL || mario == NULL) {
        return;
    }
    w->player = mario->characterId;
    w->partner = marioGetParty();
    if (!isPartner(w->partner)) {
        const int away = isPartner(mario->prevPartyMemberId[0]) ? mario->prevPartyMemberId[0] : 0;
        w->partner = portAloneOn() ? 0 : away;
        w->alone = portAloneOn() ? away : 0;
    }
    id = portCoopStoryFollowerId();
    party = id >= 0 ? partyGetPtr(id) : NULL;
    if (party != NULL) {
        w->follower = party->currentMemberId;
    } else if (placeEmpty()) {
        w->follower = portCoopFollowerSaveId(mario->prevPartyMemberId[1]);
    }
}

/* (a trade of places ends first, at once, as before a save: its stand-in in the follower's place is nobody's follower,
   and Mario's partner is the one from before it. port/coop_baton.h) */
void portWalkersKeep(PortWalkers* w) {
    portCoopBatonEnd("a mode", 1);
    walkersNow(w);
}

static void followerGoes(MarioWork* mario) {
    const s32 id = portCoopStoryFollowerId();
    if (id >= 0) {
        partyKill2(id); /* (forgotten, as the scenes' evt_mario_clear_party: no door brings him back) */
    } else if (placeEmpty()) {
        mario->prevPartyMemberId[1] = 0;
    }
}

void portWalkersPut(const PortWalkers* w, const char* who) {
    MarioWork* mario = marioGetPtr();
    PortWalkers now;
    if (gp == NULL || mario == NULL || seqGetSeq() != SEQ_GAME || gp->inBattle) {
        return;
    }
    portCoopBatonEnd("a mode's end", 2); /* (one made in the mode: the file's worn looks are back already) */
    walkersNow(&now);
    if (now.player != w->player) {
        printf("[walkers] %s over: %s played again\n", who, w->player == 0 ? "Mario" : "the other");
        marioSetCharMode(w->player);
    }
    if (marioBgmodeChk()) { /* (a house: nobody is out in it, its door brings back the ones put away) */
        mario->prevPartyMemberId[0] = (s8)(w->partner > 0 ? w->partner : w->partner == 0 ? w->alone : now.partner);
        mario->prevPartyMemberId[1] = (s8)w->follower;
        fflush(stdout);
        return;
    }
    if (now.follower != w->follower) {
        printf("[walkers] %s over: follower %d, %d before it\n", who, now.follower, w->follower);
        followerGoes(mario);
        if (w->follower > PARTY_MEMBER_MS_MOWZ) {
            marioPartyEntry((PartyId)w->follower);
        }
    }
    if (w->partner >= 0 && (marioGetParty() != w->partner || now.alone != w->alone)) {
        printf("[walkers] %s over: partner %d, %d before it\n", who, (int)marioGetParty(), w->partner);
        portPartySwapPartner(w->partner);
        if (w->partner == 0) {
            mario->prevPartyMemberId[0] = (s8)w->alone; /* (nor does a door bring the lent one back) */
            if (w->alone != 0) {
                portAloneBegin(w->alone);
            }
        }
    }
    fflush(stdout);
}

/* the story's step past which each is never out: he went home, or joined. (Craw-Daddy never comes) */
static const struct {
    int member, last;
    const char* name;
} kFollowers[] = {
    {PARTY_MEMBER_GOOMBELLA_FOLLOWER, STORY_STG0_07_GOOMBELLA_JOINS, "Goombella"},
    {PARTY_MEMBER_FRANKLY, STORY_STG0_15_THE_PEDESTAL, "Professor Frankly"},
    {PARTY_MEMBER_PUNIO, STORY_STG2_11_X_NAUT_BATTLE, "Punio"},
    {PARTY_MEMBER_EGG, STORY_STG3_20_03_THE_YELLOW_BLOCK, "the egg"},
    {PARTY_MEMBER_BOBBERY_FOLLOWER, STORY_STG5_18_02_FLAVIOS_FAVOR_2, "Bobbery"},
    {PARTY_MEMBER_FLAVIO, STORY_STG5_42_PIRATES_VS_X_NAUTS, "Flavio"},
};

void portWalkersMendFrame(void) {
    static int sLoads, sDue;
    const PartyEntry* party;
    s32 id;
    size_t i;
    if (sLoads != portPracticeFileLoads()) {
        sLoads = portPracticeFileLoads();
        sDue = 1;
    }
    if (!sDue || gp == NULL || seqGetSeq() != SEQ_GAME || seqCheckSeq() || gp->inBattle || marioGetPtr() == NULL ||
        marioStGetSystemLevel() != 0 || !marioChkKey()) {
        return;
    }
    sDue = 0; /* (once a load: nothing leaves one behind now) */
    if (portStateSyncCoopGuest() || portOpenOn() || portApNativeOn() || portApSessionOn()) {
        return; /* (the host's world; an open world's chapters have their own steps: portOpenFranklyFrame) */
    }
    id = portCoopStoryFollowerId();
    party = id >= 0 ? partyGetPtr(id) : NULL;
    for (i = 0; party != NULL && i < sizeof(kFollowers) / sizeof(kFollowers[0]); i++) {
        if (party->currentMemberId == kFollowers[i].member && gp->gsw0 > kFollowers[i].last) {
            printf("[walkers] %s goes home: the file's story (%d) is past him\n", kFollowers[i].name, (int)gp->gsw0);
            fflush(stdout);
            partyKill2(id);
            return;
        }
    }
}
