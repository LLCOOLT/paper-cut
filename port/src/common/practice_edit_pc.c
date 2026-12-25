/* The Practice tab's Crystal Star count and its badges and key items taken away again
 * (port/include/port/practice_edit.h). The page is C++ without the game's headers; it reaches the game
 * through these. Every change marks the run (portPracticeTaint): no achievements from it. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "battle/battle.h"
#include "battle/battle_unit.h"
#include "data/item_data.h"
#include "driver/seqdrv.h"
#include "mario/mario_pouch.h"
#include "port/battlex.h"
#include "port/discover.h"
#include "port/practice.h"
#include "port/practice_edit.h"
#include "port/pm64_media.h"
#include "port/ss_things.h"
#include "port/practice_more.h"
#include "port/practice_tools.h"

/* --- Crystal Stars ---------------------------------------------------------------- */

enum { STARS = ITEM_CRYSTAL_STAR - ITEM_DIAMOND_STAR + 1 }; /* 7 */

static int bitCount(unsigned v) {
    int n = 0;
    for (; v != 0; v &= v - 1) {
        n++;
    }
    return n;
}

static int keySlot(const PouchData* p, int id) {
    int i;
    for (i = 0; i < MAX_KEY_ITEMS; i++) {
        if (p->keyItems[i] == id) {
            return i;
        }
    }
    return -1;
}

/* the key item put in the list's first free slot, as pouchGetItem's own add does (straight: an open-world file's
 * pouchGetItem would take a star as its own check, port/open_world.h) */
static void keyAdd(PouchData* p, int id) {
    int i;
    for (i = 0; i < MAX_KEY_ITEMS; i++) {
        if (p->keyItems[i] == ITEM_NULL) {
            p->keyItems[i] = (s16)id;
            return;
        }
    }
}

/* every copy of the key item taken (the list closed up, as the game's own removal does) */
static void keyRemoveAll(PouchData* p, int id) {
    int slot;
    while ((slot = keySlot(p, id)) >= 0) {
        pouchRemoveItemIndex((ItemType)id, slot);
    }
}

/* max Star Power 100 a Special held, as pouchGetStarStone has it (100 * (star + 1)) for the story's order; Star
 * Power clamped to it */
static void reviseStarPower(PouchData* p) {
    int max = 100 * bitCount(p->starPowersObtained & 0xFFu);
    if (max > 800) {
        max = 800;
    }
    p->maximumSP = (s16)max;
    if (p->currentSP > p->maximumSP) {
        p->currentSP = p->maximumSP;
    }
}

/* star k (0 the Diamond Star ... 6 the Crystal Star) held or not: its key item and its Special (bit k + 1) */
static void starSet(PouchData* p, int k, int on) {
    const u16 bit = (u16)(1u << (k + 1));
    const int item = ITEM_DIAMOND_STAR + k;
    if (on) {
        if (p->starPowersObtained == 0) {
            p->audienceCount = 2.0f; /* (the first Special: the crowd the game starts with, pouchGetStarStone) */
        }
        p->starPowersObtained |= (u16)(bit | 1u); /* (a star without the Magical Map's Sweet Treat: never in a file) */
        if (keySlot(p, item) < 0) {
            keyAdd(p, item);
        }
    } else {
        p->starPowersObtained &= (u16)~bit;
        keyRemoveAll(p, item);
    }
}

static void logStars(const char* what) {
    const PouchData* p = pouchGetPtr();
    int k, keys = 0;
    for (k = 0; k < STARS; k++) {
        keys += keySlot(p, ITEM_DIAMOND_STAR + k) >= 0 ? 1 : 0;
    }
    printf("[practice] %s: star powers 0x%02X, max SP %d, SP %d, star key items %d\n", what,
           (unsigned)(p->starPowersObtained & 0xFFu), (int)p->maximumSP, (int)p->currentSP, keys);
    fflush(stdout);
}

int portPracticeCrystalStars(void) {
    return portPracticeInGame() ? bitCount((pouchGetPtr()->starPowersObtained >> 1) & 0x7Fu) : 0;
}

void portPracticeSetCrystalStars(int count) {
    PouchData* p;
    int have, k;
    char what[48];
    if (!portPracticeCanEdit()) {
        return;
    }
    p = pouchGetPtr();
    count = count < 0 ? 0 : (count > STARS ? STARS : count);
    have = portPracticeCrystalStars();
    for (k = 0; k < STARS && have < count; k++) { /* up: the first ones missing, the story's order */
        if (!(p->starPowersObtained & (1u << (k + 1)))) {
            starSet(p, k, 1);
            have++;
        }
    }
    for (k = STARS - 1; k >= 0 && have > count; k--) { /* down: the last ones held */
        if (p->starPowersObtained & (1u << (k + 1))) {
            starSet(p, k, 0);
            have--;
        }
    }
    for (k = 0; k < STARS; k++) { /* each star's key item as its Special has it (a file edited by hand) */
        starSet(p, k, (p->starPowersObtained & (1u << (k + 1))) != 0);
    }
    reviseStarPower(p);
    portPracticeTaint();
    portDiscoverUsed("item_editor");
    snprintf(what, sizeof(what), "crystal stars %d", portPracticeCrystalStars());
    logStars(what);
}

int portPracticeGiveSpecial(int id) {
    PouchData* p;
    if (id < ITEM_DIAMOND_STAR || id > ITEM_CRYSTAL_STAR) {
        return -1;
    }
    /* (Give's checks made: practice_tools_pc.c) a star given is the star: its Special and a bar of Star Power, as
     * the story's gift does; never a second copy */
    p = pouchGetPtr();
    starSet(p, id - ITEM_DIAMOND_STAR, 1);
    reviseStarPower(p);
    logStars("crystal star given");
    return 1;
}

/* --- badges and key items taken away ---------------------------------------------- */

int portPracticeOwnedSlots(int kind) {
    return kind == 1 ? MAX_BADGES : kind == 2 ? MAX_KEY_ITEMS : 0;
}

int portPracticeOwned(int kind, int slot) {
    const PouchData* p;
    if (!portPracticeInGame() || slot < 0 || slot >= portPracticeOwnedSlots(kind)) {
        return 0;
    }
    p = pouchGetPtr();
    return kind == 1 ? p->badges[slot] : p->keyItems[slot];
}

int portPracticeBadgeWornAt(int slot) {
    return portPracticeInGame() && slot >= 0 && slot < MAX_BADGES && pouchGetPtr()->equippedBadges[slot] != 0;
}

int portPracticeItemBp(int id) {
    return (id >= BADGE_MIN && id < BADGE_MAX) || (id >= PORT_ITEM_MIN && id < PORT_ITEM_END) ? (int)itemDataTable[id].bp_cost : 0;
}

/* a battle counts what its units wear at its start: counted again (Mario's and the partner's HP and FP kept,
 * clamped to the new maxima), as practice_more_pc.c's badge given and worn does */
static void battleRecount(void) {
    BattleWork* wp = _battleWorkPointer;
    BattleUnit* mario;
    BattleUnit* party;
    if (seqGetSeq() != SEQ_BATTLE || wp == NULL) {
        return;
    }
    mario = BattleGetMarioPtr(wp);
    party = BattleGetPartyPtr(wp);
    if (mario != NULL) {
        const s16 hp = mario->currentHp, fp = mario->currentFp;
        BtlUnit_EquipItem(mario, EQUIP_MARIO | EQUIP_RESET, ITEM_NULL);
        mario->currentHp = hp > mario->maxHp ? mario->maxHp : hp;
        mario->currentFp = fp > mario->maxFp ? mario->maxFp : fp;
        BtlUnit_CheckPinchStatus(mario, TRUE);
    }
    if (party != NULL) {
        const s16 hp = party->currentHp;
        BtlUnit_EquipItem(party, EQUIP_PARTNER | EQUIP_RESET, ITEM_NULL);
        party->currentHp = hp > party->maxHp ? party->maxHp : hp;
    }
}

static int heldCount(const PouchData* p) {
    int i, n = 0;
    for (i = 0; i < MAX_HELD_ITEMS; i++) {
        n += p->heldItems[i] != ITEM_NULL ? 1 : 0;
    }
    return n;
}

const char* portPracticeRemoveOwned(int kind, int slot) {
    PouchData* p;
    int id;
    if (portPracticeEditRefusal() != NULL) {
        return portPracticeEditRefusal();
    }
    if (!portPracticeCanEdit()) {
        return "Load a file first.";
    }
    p = pouchGetPtr();
    id = portPracticeOwned(kind, slot);
    if (id == ITEM_NULL) {
        return "Nothing there.";
    }
    if (kind == 1) {
        const int worn = p->equippedBadges[slot] != 0;
        if (worn) {
            pouchUnEquipBadgeIndex(slot); /* off first: its BP back */
        }
        pouchRemoveItemIndex((ItemType)id, slot);
        pouchReviseMarioParam(); /* BP left, max HP and FP without it */
        pouchRevisePartyParam(); /* (the partners' HP Plus P) */
        battleRecount();
        printf("[practice] badge 0x%X removed (worn %d): BP %d of %d, max HP %d, max FP %d, HP %d, FP %d\n", id, worn,
               (int)p->availableBP, (int)p->maximumBP, (int)p->maximumHP, (int)p->maximumFP, (int)p->currentHP,
               (int)p->currentFP);
    } else {
        if (id == ITEM_STRANGE_SACK && heldCount(p) > HELD_ITEM_COUNT_BASE) {
            return "Drop held items down to 10 first.";
        }
        if (id >= ITEM_DIAMOND_STAR && id <= ITEM_CRYSTAL_STAR) {
            starSet(p, id - ITEM_DIAMOND_STAR, 0); /* the star: its Special and its Star Power with it */
            reviseStarPower(p);
        } else {
            pouchRemoveItemIndex((ItemType)id, slot);
        }
        pouchGetJumpLv(); /* (the boots and hammers left: Mario's levels, as the game works them out) */
        pouchGetHammerLv();
        printf("[practice] key item 0x%X removed: jump %d, hammer %d, star powers 0x%02X, max SP %d\n", id,
               (int)p->jumpLevel, (int)p->hammerLevel, (unsigned)(p->starPowersObtained & 0xFFu), (int)p->maximumSP);
    }
    fflush(stdout);
    portPracticeTaint();
    portDiscoverUsed("item_editor");
    return NULL;
}

/* --- the test scripts ------------------------------------------------------------- */

int portPracticeEditScript(const char* what, const char* arg) {
    const int id = arg != NULL ? (int)strtol(arg, NULL, 0) : 0;
    int kind, slot;
    if (strcmp(what, "give") == 0) {
        const int ok = portPracticeGiveItem(id);
        int held = 0, i;
        if (ok && portPracticeInGame()) { /* (the bag, as the page's lists show it) */
            const PouchData* pp = pouchGetPtr();
            for (i = 0; i < MAX_HELD_ITEMS; i++) {
                held += pp->heldItems[i] == id;
            }
            for (i = 0; i < MAX_BADGES; i++) {
                held += pp->badges[i] == id;
            }
        }
        printf("[practice] give 0x%X: %s, in the bag %d\n", id, ok ? "given" : "refused", held);
        fflush(stdout);
        return ok;
    }
    if (strcmp(what, "wear") == 0) { /* the page's Give and wear */
        const int ok = portPracticeGiveBadgeWorn(id);
        printf("[practice] wear 0x%X: %s\n", id, ok ? "worn" : "refused");
        fflush(stdout);
        return ok;
    }
    if (strcmp(what, "cooked") == 0 && portPracticeInGame()) { /* tests: the dish marked cooked, as Zess T.'s cooking does */
        portPm64FoodMarkCooked(id);
        printf("[practice] cooked 0x%X: %d\n", id, portPm64FoodCooked(id));
        fflush(stdout);
        return portPm64FoodCooked(id);
    }
    if (strcmp(what, "things") == 0 && portPracticeInGame()) { /* the Things held, any of them */
        const PouchData* pp = pouchGetPtr();
        int n = 0;
        for (slot = 0; slot < MAX_HELD_ITEMS; slot++) {
            n += portSsThingIs(pp->heldItems[slot]);
        }
        printf("[practice] things: %d\n", n);
        fflush(stdout);
        return n > 0;
    }
    if (strcmp(what, "has") == 0 && portPracticeInGame()) { /* where the file holds it now */
        const PouchData* pp = pouchGetPtr();
        int held = 0, badges = 0, worn = 0;
        for (slot = 0; slot < MAX_HELD_ITEMS; slot++) {
            held += pp->heldItems[slot] == id;
        }
        for (slot = 0; slot < MAX_BADGES; slot++) {
            badges += pp->badges[slot] == id;
            worn += pp->badges[slot] == id && pp->equippedBadges[slot] != 0;
        }
        printf("[practice] has 0x%X: held %d, badges %d, worn %d\n", id, held, badges, worn);
        fflush(stdout);
        return held + badges > 0;
    }
    if (strcmp(what, "remove") != 0 || !portPracticeInGame()) {
        return 0;
    }
    for (kind = 1; kind <= 2; kind++) {
        for (slot = 0; slot < portPracticeOwnedSlots(kind); slot++) {
            if (portPracticeOwned(kind, slot) == id) {
                const char* why = portPracticeRemoveOwned(kind, slot);
                if (why != NULL) {
                    printf("[practice] remove 0x%X: %s\n", id, why);
                    fflush(stdout);
                }
                return why == NULL;
            }
        }
    }
    printf("[practice] remove 0x%X: not held\n", id);
    fflush(stdout);
    return 0;
}
