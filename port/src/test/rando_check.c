/* The randomizer's own check inside the game (docs/TESTING.md): test builds only, on in a real playthrough
 * ($TTYD_RWALK=1) and wherever $TTYD_RANDO_CHECK=1 is set. While an open-world file is played it holds two counts side
 * by side for every item the seed may need: the places marked found that hold it, and the times it really came to
 * Mario. Once the game has been quiet a while they must be equal:
 *   [rcheck] FAIL lost     a place is marked found and its item never came (it won't come again)
 *   [rcheck] FAIL twice    it came more often than places were found
 *   [rcheck] FAIL partner  a partner's place is found and the partner isn't in the party
 *   [rcheck] FAIL star     the same for a Crystal Star
 *   [rcheck] FAIL used up  a needed thing sold, eaten or thrown away (a key item gone in a battle or a menu, a needed
 *                          item from the bag gone at all, with no other of it left to find)
 * A mismatch is said once for each item and count. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "driver/seqdrv.h"
#include "driver/swdrv.h"
#include "evt/evt_story.h"
#include "mario/mario.h"
#include "mario/mario_pouch.h"
#include "mario/mariost.h"
#include "port/menu_buttons.h"
#include "port/open_world.h"
#include "port/rando_walk.h"

#define ITEMS 0x200
#define QUIET 300 /* frames with Mario free and nothing coming or going */

static short sBase[ITEMS], sFound[ITEMS], sCame[ITEMS], sSaid[ITEMS];
static short sBasePartner[8], sSaidPartner[8];
static s16 sKeyWas[MAX_KEY_ITEMS], sHeldWas[MAX_HELD_ITEMS];
static int sOn = -1, sBegun, sQuiet, sFails, sChecks;
static char sSeed[64];

static int countOf(const s16* list, int n, int item) {
    int i, k = 0;
    for (i = 0; i < n; i++) k += list[i] == item;
    return k;
}

/* the item whose count an item goes under: the boots' and hammers' upgrades come in the game's order */
static int groupOf(int item) {
    if (item == ITEM_SUPER_BOOTS || item == ITEM_ULTRA_BOOTS) return ITEM_SUPER_BOOTS;
    if (item == ITEM_SUPER_HAMMER || item == ITEM_ULTRA_HAMMER) return ITEM_SUPER_HAMMER;
    return item;
}

static int counted(int item) {
    if (item == ITEM_SHINE_SPRITE || item == ITEM_STAR_PIECE) return 0; /* (counters, not the bag) */
    if (item >= ITEM_DIAMOND_STAR && item <= ITEM_CRYSTAL_STAR) return 0; /* (a bit each, below) */
    /* (the partners' own item numbers: open_world_pc.c's kNamed) */
    return !((item >= 0x37 && item <= 0x3B) || item == 0x53 || item == 0x54 || item == 0x5A ||
             (item >= 0x6F && item <= 0x71));
}

static void fail(const char* kind, const char* text) {
    sFails++;
    printf("[rcheck] FAIL %s: %s, in %s, story %d, seed %s\n", kind, text, gp->currentMapName, (int)swByteGet(0),
           portOpenFileSeed());
    if (gPortRandoWalk != NULL) gPortRandoWalk->note("check_failed", kind, text);
    fflush(stdout);
}

static void moves(const s16* was, const s16* now, int n, int bag) {
    int i, k;
    for (i = 0; i < 2 * n; i++) {
        const int item = i < n ? was[i] : now[i - n];
        int a, b;
        if (item <= 0 || item >= ITEMS || !counted(item) || !portRandoWalkNeeds(item)) continue;
        for (k = 0; k < i && (k < n ? was[k] : now[k - n]) != item; k++) {
        }
        if (k < i) continue;
        a = countOf(was, n, item);
        b = countOf(now, n, item);
        if (b > a) {
            sCame[groupOf(item)] += (short)(b - a);
        } else if (a > b && (bag || gp->inBattle || portMenuUpAny())) {
            char t[96];
            snprintf(t, sizeof(t), "item 0x%X %s", item,
                     gp->inBattle ? "in a battle" : portMenuUpAny() ? "in a menu" : "from the bag in the field");
            if (bag && !gp->inBattle && !portMenuUpAny()) {
                /* (a field scene may take it as its price: said, not failed) */
                printf("[rcheck] note: %s, %s, story %d\n", t, gp->currentMapName, (int)swByteGet(0));
            } else {
                fail("used up", t);
            }
        }
    }
}

static void compare(void) {
    short found[ITEMS], partner[8];
    const PouchData* p = pouchGetPtr();
    char t[96];
    int i;
    if (!portRandoLedger(found, partner)) return;
    memset(sFound, 0, sizeof(sFound));
    for (i = 1; i < ITEMS; i++) sFound[groupOf(i)] += found[i];
    sChecks++;
    for (i = 1; i < ITEMS; i++) {
        const int want = sFound[i] - sBase[i];
        if (!counted(i) || want == sCame[i] || sSaid[i] == want - sCame[i]) continue;
        sSaid[i] = (short)(want - sCame[i]);
        snprintf(t, sizeof(t), "item 0x%X: %d places found, it came %d times", i, want, sCame[i]);
        fail(want > sCame[i] ? "lost" : "twice", t);
    }
    for (i = ITEM_DIAMOND_STAR; i <= ITEM_CRYSTAL_STAR; i++) {
        if (found[i] > 0 && !(p->starPowersObtained & (2u << (i - ITEM_DIAMOND_STAR))) && !sSaid[i]) {
            sSaid[i] = 1;
            snprintf(t, sizeof(t), "star %d's place is found, the star isn't held", i - ITEM_DIAMOND_STAR + 1);
            fail("star", t);
        }
    }
    if (portOpenStoryNow(4) >= STORY_STG4_10_DOOPLISS_BATTLE && portOpenStoryNow(4) < 212) return; /* (they're taken) */
    for (i = 1; i < 8; i++) {
        if (partner[i] > sBasePartner[i] && !(p->partyData[i].flags & 1) && !sSaidPartner[i]) {
            sSaidPartner[i] = 1;
            snprintf(t, sizeof(t), "partner %d's place is found, the partner isn't here", i);
            fail("partner", t);
        }
    }
}

void portRandoCheckFrame(void) {
    const PouchData* p = pouchGetPtr();
    if (sOn < 0) {
        const char* v = getenv("TTYD_RANDO_CHECK");
        sOn = (v != NULL && atoi(v) != 0) || (gPortRandoWalk != NULL && gPortRandoWalk->on());
    }
    if (!sOn || p == NULL || gp == NULL || !portOpenOn()) return;
    if (seqGetSeq() != SEQ_GAME || seqCheckSeq()) { /* (a room change, a load: nothing counted until it's over) */
        sQuiet = 0;
        if (seqGetSeq() != SEQ_MAP_CHANGE && seqGetSeq() != SEQ_GAME && seqGetSeq() != SEQ_BATTLE) sBegun = 0;
        if (!sBegun) return;
    }
    if (!sBegun || strcmp(sSeed, portOpenFileSeed()) != 0) {
        int i;
        short found[ITEMS];
        if (!portRandoLedger(found, sBasePartner)) return;
        memset(sBase, 0, sizeof(sBase));
        memset(sCame, 0, sizeof(sCame));
        memset(sSaid, 0, sizeof(sSaid));
        memset(sSaidPartner, 0, sizeof(sSaidPartner));
        for (i = 1; i < ITEMS; i++) sBase[groupOf(i)] += found[i];
        memcpy(sKeyWas, p->keyItems, sizeof(sKeyWas));
        memcpy(sHeldWas, p->heldItems, sizeof(sHeldWas));
        snprintf(sSeed, sizeof(sSeed), "%s", portOpenFileSeed());
        sBegun = 1;
        sQuiet = 0;
        printf("[rcheck] on: seed %s\n", sSeed);
        return;
    }
    if (memcmp(sKeyWas, p->keyItems, sizeof(sKeyWas)) != 0) {
        moves(sKeyWas, p->keyItems, MAX_KEY_ITEMS, 0);
        memcpy(sKeyWas, p->keyItems, sizeof(sKeyWas));
        sQuiet = 0;
    }
    if (memcmp(sHeldWas, p->heldItems, sizeof(sHeldWas)) != 0) {
        moves(sHeldWas, p->heldItems, MAX_HELD_ITEMS, 1);
        memcpy(sHeldWas, p->heldItems, sizeof(sHeldWas));
        sQuiet = 0;
    }
    if (gp->inBattle || !marioChkKey() || !marioChkCtrl()) {
        sQuiet = 0;
        return;
    }
    if (++sQuiet % QUIET == 0) compare();
}

void portRandoCheckTotals(void) {
    if (sOn > 0) printf("[rcheck] %d checks of the items against the places, %d failed\n", sChecks, sFails);
}
