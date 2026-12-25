/* Luigi's challenge (port/include/port/luigi_challenge.h): every badge at 1 BP, a starting BP, no level-ups.
 *
 * The file's record is three save words (PORT_GSW_LUIGI_CHALLENGE_*):
 *   +0 the BP added
 *   +1 BP added earlier that couldn't be taken back (traded away at Chet Rippo's before the rule was turned off):
 *      the rule turned on again starts that much lower, so turning it on and off never makes BP
 *   +2 1 while the file is on the challenge; 2 while a guest's file, not on it, wears badges past its own BP under the
 *      host's rule (each in their own game): kept in the file, so they come off however the rule ended for it, the
 *      game closed in the room and the file loaded another day too
 * This file is in the save states' section (CMakeLists.txt), as the item table is: a state taken with the rule on and
 * loaded with it off brings back the costs held with the table they are held in.
 *
 * Tests: "[luigichal] ..." lines; $TTYD_LUIGICHAL_COSTS=1. */
#include "port/luigi_challenge.h"
#include "port/battlex.h"
#include "port/gameplus.h"
#include "port/mode_lending.h"
#include "port/replay.h"
#include "port/run_rules.h"
#include "port/save_words.h"
#include "port/settings.h"
#include "port/statesync.h"
#include "port/tr.h"
#include "data/item_data.h"
#include "driver/fadedrv.h"
#include "driver/seqdrv.h"
#include "driver/swdrv.h"
#include "evt/evt_story.h"
#include "mario/mario_pouch.h"
#include "mario/mariost.h"
#include "win/win_main.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

_Static_assert(PORT_GSW_LUIGI_CHALLENGE_LAST - PORT_GSW_LUIGI_CHALLENGE_FIRST + 1 == 3, "the challenge's save words");
#define W_ADDED (PORT_GSW_LUIGI_CHALLENGE_FIRST + 0)
#define W_SPENT (PORT_GSW_LUIGI_CHALLENGE_FIRST + 1)
#define W_ON (PORT_GSW_LUIGI_CHALLENGE_FIRST + 2)

static s8 sReal[PORT_ITEM_TABLE_SIZE]; /* each cost held at 1: its real one; 0 not held */
static int sHolding;                   /* the costs are held */
static s16 sOff[MAX_BADGES];           /* a file on the challenge, a guest where it's off: the badges that came off */
static int sOffCount;

int portLuigiChallengeStep(int step) {
    /* (16: the badges Paper Mario 64's Pro Mode and Master Quest let Mario wear in their Luigi's Challenge) */
    static const int kBp[] = {8, 12, 16, 24, 32};
    return step >= 0 && step < (int)(sizeof(kBp) / sizeof(kBp[0])) ? kBp[step] : 0;
}

static int chosen(void) {
    const int* step = portSettingsFind("challenge_luigi_bp");
    return portLuigiChallengeStep(step != NULL ? *step : 2);
}

int portLuigiChallengeStart(void) {
    return sHolding ? chosen() : 0;
}

/* a mode's lent pouch, a replay: nobody's file (as the run rules, run_rules_pc.c) */
static int notTheFile(void) {
#ifdef TTYD_BACKEND_AURORA
    if (portModeLending() & PORT_LEND_POUCH) {
        return 1;
    }
#endif
    return gp == NULL || portReplayActive();
}

/* the menus open or a battle running: the costs and the BP don't change under them */
static int busy(void) {
    const SequenceType seq = seqGetSeq();
    return seq == SEQ_BATTLE || seq == SEQ_MAP_CHANGE || (seq == SEQ_GAME && (winCheck() || !fadeIsFinish()));
}

/* --- the costs --- */

int portLuigiChallengeCosts(void) {
    return sHolding;
}

int portLuigiChallengeCost(int cost) {
    return sHolding && cost > 1 ? 1 : cost;
}

int portBadgeRealCost(int id) {
    if (id <= 0 || id >= PORT_ITEM_TABLE_SIZE) {
        return 0;
    }
    /* (a cost written since, 0 or above 1, is the real one now) */
    return sReal[id] != 0 && itemDataTable[id].bp_cost == 1 ? sReal[id] : itemDataTable[id].bp_cost;
}

void portLuigiChallengeSetCost(int id, int cost) {
    if (id > 0 && id < PORT_ITEM_TABLE_SIZE) {
        sReal[id] = (s8)(sHolding && cost > 1 ? cost : 0);
        itemDataTable[id].bp_cost = (s8)portLuigiChallengeCost(cost);
    }
}

void portLuigiChallengeLiftCosts(void) {
    int i;
    for (i = 0; i < PORT_ITEM_TABLE_SIZE; i++) {
        if (sReal[i] != 0) {
            itemDataTable[i].bp_cost = (s8)portBadgeRealCost(i);
            sReal[i] = 0;
        }
    }
    sHolding = 0;
}

/* the BP left and the maxima counted again */
static void revise(void) {
    pouchReviseMarioParam();
    pouchRevisePartyParam();
}

/* (tests, $TTYD_LUIGICHAL_COSTS=1: the item table's costs, each time they change) */
static int sTest = -1;
static void costsTest(void) {
    static unsigned sLast;
    unsigned sum = 0, over = 0, hash = 2166136261u;
    int i;
    for (i = 0; i < PORT_ITEM_TABLE_SIZE; i++) {
        const int c = itemDataTable[i].bp_cost;
        sum += c > 0 ? (unsigned)c : 0;
        over += c > 1;
        hash = (hash ^ (unsigned)(u8)c) * 16777619u;
    }
    if (hash != sLast) {
        sLast = hash;
        printf("[luigichal] table: %u BP in all, %u over 1, hash %08x\n", sum, over, hash);
        fflush(stdout);
    }
    if (gp != NULL && pouchGetPtr() != NULL) { /* (Mario's BP and the file's record, each change) */
        static int sWas[5] = {-1, -1, -1, -1, -1};
        const PouchData* p = pouchGetPtr();
        const int now[5] = {p->level, p->maximumBP, swByteGet(W_ADDED), swByteGet(W_SPENT), swByteGet(W_ON)};
        if (memcmp(sWas, now, sizeof(now)) != 0) {
            memcpy(sWas, now, sizeof(now));
            printf("[luigichal] pouch: level %d, BP %d, record %d %d %d\n", now[0], now[1], now[2], now[3], now[4]);
            fflush(stdout);
        }
    }
}

void portLuigiChallengeCostsFrame(void) {
    const int was = sHolding;
    int i, held = 0;
    int on = portChallenge("challenge_luigi") != 0; /* (online the host's: online_local.h) */
    if (seqGetSeq() == SEQ_TITLE || seqGetSeq() == SEQ_LOAD || portStateSyncCopyHeld()) {
        sOffCount = 0; /* (another file: they stay in this one's bag) */
    }
    if (notTheFile()) {
        on = 0;
    } else if (on != was && busy()) {
        on = was; /* (turned on or off in the Start menu or a battle: once Mario is back in the field) */
    }
    if (!on) {
        if (was) {
            portLuigiChallengeLiftCosts();
        }
    } else {
        /* (every frame: an entry filled since, a combined or a linked game's badge, joins them) */
        sHolding = 1;
        for (i = 0; i < PORT_ITEM_TABLE_SIZE; i++) {
            if (itemDataTable[i].bp_cost > 1) {
                sReal[i] = itemDataTable[i].bp_cost;
                itemDataTable[i].bp_cost = 1;
                held++;
            } else if (sReal[i] != 0 && itemDataTable[i].bp_cost != 1) {
                sReal[i] = 0; /* (free now) */
            }
        }
    }
    if (was != sHolding) {
        if (sHolding) {
            printf("[luigichal] costs: %d badges at 1 BP\n", held);
        } else {
            printf("[luigichal] costs: as they were\n");
        }
        fflush(stdout);
    }
    if (sTest < 0) {
        sTest = getenv("TTYD_LUIGICHAL_COSTS") != NULL;
    }
    if (sTest && seqGetSeq() == SEQ_GAME) {
        costsTest();
    }
    if ((was != sHolding || held > 0) && gp != NULL && seqGetSeq() == SEQ_GAME && pouchGetPtr() != NULL) {
        revise();
    }
}

/* --- the file's BP --- */

int portLuigiChallengeAdded(const unsigned char* gsw) {
    return gsw != NULL && gsw[W_ON] == 1 ? gsw[W_ADDED] : 0;
}

int portLuigiChallengeRealBp(int bp, const unsigned char* gsw) {
    const int real = bp - portLuigiChallengeAdded(gsw);
    return real > 0 ? real : 0;
}

void portLuigiChallengeTakeBp(int real) {
    PouchData* p = pouchGetPtr();
    int start = 0, added;
    if (swByteGet(W_ON) == 1) {
        /* (raised: the BP it has now, so no badge worn on it comes off. Not raised, its own was enough: the start
           value, as the file's frame would have it from the new one) */
        start = swByteGet(W_ADDED) > 0 ? p->maximumBP : chosen() - swByteGet(W_SPENT);
    }
    added = start > real ? start - real : 0;
    added = added > 255 ? 255 : added;
    p->maximumBP = (s16)(real + added);
    swByteSet(W_ADDED, added);
}

/* the BP added, off again as far as Mario still has it */
static void takeBack(PouchData* p) {
    const int added = swByteGet(W_ADDED);
    const int take = added < p->maximumBP ? added : p->maximumBP;
    const int spent = swByteGet(W_SPENT) + added - take;
    p->maximumBP = (s16)(p->maximumBP - take);
    swByteSet(W_ADDED, 0);
    swByteSet(W_SPENT, spent > 255 ? 255 : spent);
    swByteSet(W_ON, 0);
}

void portLuigiChallengeForget(void) {
    swByteSet(W_ADDED, 0);
    swByteSet(W_SPENT, 0);
    swByteSet(W_ON, 0);
}

void portLuigiChallengeLiftBp(void) {
    if (gp != NULL && pouchGetPtr() != NULL && swByteGet(W_ON) == 1) {
        takeBack(pouchGetPtr());
        revise();
    }
}

/* worn badges past Mario's BP come off: each in the list's order stays while it fits; how many came off */
static int takeOff(PouchData* p) {
    u8 out[MAX_BADGES] = {0};
    int left = p->maximumBP;
    int i, off = 0;
    if (p->availableBP >= 0) {
        return 0;
    }
    for (i = 0; i < MAX_BADGES; i++) {
        const int cost = p->equippedBadges[i] != 0 ? itemDataTable[p->equippedBadges[i]].bp_cost : 0;
        if (cost > 0 && cost > left) {
            out[i] = 1;
        } else {
            left -= cost;
        }
    }
    for (i = 0; i < MAX_BADGES; i++) {
        if (out[i]) {
            if (swByteGet(W_ON) == 1 && sOffCount < MAX_BADGES) {
                sOff[sOffCount++] = p->equippedBadges[i];
            }
            pouchUnEquipBadgeIndex(i);
            off++;
        }
    }
    revise();
    return off;
}

static void offNotice(void) {
    portRunRulesNotice(-1, portTrGame("Luigi's challenge"),
                       portTrGame("It's off: Mario's BP and the badges' costs are back. Badges that no "
                                  "longer fit were taken off."));
}

/* the worn badges' BP at their real costs */
static int wornReal(const PouchData* p) {
    int i, sum = 0;
    for (i = 0; i < MAX_BADGES; i++) {
        const int cost = portBadgeRealCost(p->equippedBadges[i]);
        sum += cost > 0 ? cost : 0;
    }
    return sum;
}

/* a file on the challenge, its player a guest where the host's rule is off (each in their own game): the costs are the
   real ones there, so the badges past its BP come off as they do after the rule, and are worn again once it's back */
static void ownFrame(PouchData* p) {
    int i, slot, back = 0;
    if (!sHolding) {
        const int off = p->availableBP < 0 ? takeOff(p) : 0;
        if (off > 0) {
            printf("[luigichal] the host has no challenge: %d badges off (BP %d, %d left)\n", off, p->maximumBP,
                   p->availableBP);
            fflush(stdout);
            offNotice();
        }
        return;
    }
    for (i = 0; i < sOffCount; i++) {
        for (slot = 0; slot < MAX_BADGES; slot++) {
            if (p->badges[slot] == sOff[i] && p->equippedBadges[slot] == ITEM_NULL) {
                if (itemDataTable[sOff[i]].bp_cost <= p->availableBP && pouchEquipBadgeIndex(slot)) {
                    pouchReviseMarioParam();
                    back++;
                }
                break;
            }
        }
    }
    if (sOffCount > 0) {
        sOffCount = 0;
        revise();
        printf("[luigichal] the file's own rule is back: %d badges on again (%d left)\n", back, p->availableBP);
        fflush(stdout);
    }
}

/* a file not on the challenge under the host's rule (a guest's): its record says so while it wears more than its own
   BP pays for, and once the rule is over for it (the host's turned off, the room left or lost, the file loaded
   later) those that don't fit come off */
static void guestFrame(PouchData* p) {
    int off;
    if (sHolding) {
        swByteSet(W_ON, wornReal(p) > p->maximumBP ? 2 : 0);
        return;
    }
    if (swByteGet(W_ON) != 2) {
        return;
    }
    swByteSet(W_ON, 0);
    revise();
    off = takeOff(p);
    printf("[luigichal] the host's rule is over: %d badges off (BP %d, %d left)\n", off, p->maximumBP, p->availableBP);
    fflush(stdout);
    if (off > 0) {
        offNotice();
    }
}

void portLuigiChallengeFileFrame(void) {
    PouchData* p = pouchGetPtr();
    char body[240];
    if (p == NULL || notTheFile() || portStateSyncCopyHeld() || busy()) {
        return;
    }
    if (swByteGet(W_ON) != 1 && (!sHolding || (portStateSyncOn() && !ssNetIsHost()))) {
        guestFrame(p);
        return;
    }
    if (swByteGet(W_ON) == 1 && (sHolding || (portStateSyncOn() && !ssNetIsHost()))) {
        ownFrame(p);
        return; /* (a guest plays under the host's rule, but its own file's BP stays as it is) */
    }
    sOffCount = 0;
    if (sHolding && swByteGet(W_ON) != 1) {
        const int start = chosen() - swByteGet(W_SPENT);
        const int had = p->maximumBP;
        const int added = start > had ? start - had : 0;
        p->maximumBP = (s16)(had + added);
        swByteSet(W_ADDED, added);
        swByteSet(W_ON, 1);
        revise();
        printf("[luigichal] file on: BP %d -> %d (%d left), level %d\n", had, p->maximumBP, p->availableBP, p->level);
        fflush(stdout);
        if (swByteGet(GSW_STORY_PROGRESS) > 0) { /* (not over a new game's opening) */
            snprintf(body, sizeof(body), portTrGame("Mario has %d BP, and every badge costs 1. No more level-ups."),
                     (int)p->maximumBP);
            portRunRulesNotice(-1, portTrGame("Luigi's challenge"), body);
        }
    } else if (!sHolding && swByteGet(W_ON) == 1) {
        const int had = p->maximumBP;
        int off;
        takeBack(p);
        revise();
        off = takeOff(p);
        printf("[luigichal] file off: BP %d -> %d (%d left), %d badges off\n", had, p->maximumBP, p->availableBP, off);
        fflush(stdout);
        portRunRulesNotice(-1, portTrGame("Luigi's challenge"),
                           portTrGame(off > 0 ? "It's off: Mario's BP and the badges' costs are back. Badges that no "
                                                "longer fit were taken off."
                                              : "It's off: Mario's BP and the badges' costs are back."));
    }
}
