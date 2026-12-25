/* Several Troubles at once and Troubles on the map (port/include/port/troubles_more.h). */
#include "port/troubles_more.h"
#include "port/area_maps.h"
#include "port/discover.h"
#include "port/fast_travel.h"
#include "port/save_words.h"
#include "port/qol.h"
#include "port/replay.h"
#include "port/rules.h"
#include "port/settings.h"
#include "port/statesync.h"
#include "port/tr.h"
#include "version.h"
#include "driver/seqdrv.h"
#include "driver/swdrv.h"
#include "manager/evtmgr.h"
#include "evt/evt_story.h"
#include "mario/mario_pouch.h"
#include "mario/mariost.h"
#include <stdio.h>
#include <string.h>

/* the save's words: [0] the Trouble whose working flags and bytes are the game's now (0 none), [1..3] the held */
enum {
    W_OWNER = PORT_GSW_TROUBLES_MORE_FIRST,
    W_HELD = PORT_GSW_TROUBLES_MORE_FIRST + 1,
};
/* each held one's flags and bytes put aside: its slot's 65 flags (17 working flags, then the 6 bytes' 48 bits) */
#define WORK_FLAGS (GSWF_TROUBLE_WORK_LAST - GSWF_TROUBLE_WORK_BASE + 1)
#define WORK_BYTES (GSW_TROUBLE_WORK_LAST - GSW_TROUBLE_WORK_FIRST + 1)
#define SLOT_FLAGS (WORK_FLAGS + 8 * WORK_BYTES)
#if defined(__cplusplus)
static_assert(W_HELD + PORT_TROUBLES_MAX - 1 <= PORT_GSW_TROUBLES_MORE_LAST, "held fit");
#else
_Static_assert(W_HELD + PORT_TROUBLES_MAX - 1 <= PORT_GSW_TROUBLES_MORE_LAST, "held fit");
_Static_assert(PORT_GSWF_TROUBLES_MORE_FIRST + PORT_TROUBLES_MAX * SLOT_FLAGS - 1 <= PORT_GSWF_TROUBLES_MORE_LAST,
               "slots fit");
#endif

static int game(void) {
    const s32 seq = (s32)seqGetSeq();
    return pouchGetPtr() != NULL && (seq == SEQ_GAME || seq == SEQ_BATTLE || seq == SEQ_MAP_CHANGE);
}

int portTroublesMoreOn(void) {
    static int* sOn;
    if (sOn == NULL) {
        sOn = portSettingsDeclare("troubles_more", 0, 0, 1);
    }
    return sOn != NULL && *sOn != 0;
}

int portTroubleNotesOn(void) {
    static int* sOn;
    if (sOn == NULL) {
        sOn = portSettingsDeclare("trouble_notes", 1, 0, 1);
    }
    return sOn != NULL && *sOn != 0;
}

static int held(int i) {
    const int id = swByteGet(W_HELD + i);
    return id >= 1 && id <= 30 ? id : 0;
}

static int slotOf(int id) {
    int i;
    for (i = 0; id != 0 && i < PORT_TROUBLES_MAX; i++) {
        if (held(i) == id) {
            return i;
        }
    }
    return -1;
}

static void stash(int slot) {
    const int base = PORT_GSWF_TROUBLES_MORE_FIRST + slot * SLOT_FLAGS;
    int i, b;
    for (i = 0; i < WORK_FLAGS; i++) {
        if (swGet(GSWF_TROUBLE_WORK_BASE + i)) {
            swSet(base + i);
        } else {
            swClear(base + i);
        }
    }
    for (i = 0; i < WORK_BYTES; i++) {
        const int v = swByteGet(GSW_TROUBLE_WORK_FIRST + i);
        for (b = 0; b < 8; b++) {
            if ((v >> b) & 1) {
                swSet(base + WORK_FLAGS + i * 8 + b);
            } else {
                swClear(base + WORK_FLAGS + i * 8 + b);
            }
        }
    }
}

static void unstash(int slot) {
    const int base = PORT_GSWF_TROUBLES_MORE_FIRST + slot * SLOT_FLAGS;
    int i, b;
    for (i = 0; i < WORK_FLAGS; i++) {
        if (swGet(base + i)) {
            swSet(GSWF_TROUBLE_WORK_BASE + i);
        } else {
            swClear(GSWF_TROUBLE_WORK_BASE + i);
        }
    }
    for (i = 0; i < WORK_BYTES; i++) {
        int v = 0;
        for (b = 0; b < 8; b++) {
            v |= (swGet(base + WORK_FLAGS + i * 8 + b) ? 1 : 0) << b;
        }
        swByteSet(GSW_TROUBLE_WORK_FIRST + i, v);
    }
}

/* the hint bought for id forgotten (a guest's own file keeps its notes while it plays in the host's world) */
static void hintForget(int id) {
    if (!portStateSyncCoopGuest()) {
        portTroubleHintKept(id, 1, 0);
    }
}

static void drop(int slot, const char* why) {
    const int id = held(slot);
    int i;
    hintForget(id);
    for (i = slot; i + 1 < PORT_TROUBLES_MAX; i++) {
        /* (the rest move up a place, their flags with them, so the list stays oldest first) */
        const int next = held(i + 1);
        swByteSet(W_HELD + i, next);
        if (next != 0) {
            const int from = PORT_GSWF_TROUBLES_MORE_FIRST + (i + 1) * SLOT_FLAGS;
            const int to = PORT_GSWF_TROUBLES_MORE_FIRST + i * SLOT_FLAGS;
            int k;
            for (k = 0; k < SLOT_FLAGS; k++) {
                if (swGet(from + k)) {
                    swSet(to + k);
                } else {
                    swClear(to + k);
                }
            }
        }
    }
    swByteSet(W_HELD + PORT_TROUBLES_MAX - 1, 0);
    if (swByteGet(W_OWNER) == id) {
        swByteSet(W_OWNER, 0);
    }
    printf("[troubles] #%d leaves the list: %s\n", id, why);
    /* the others' kept progress, as stashed (the tests' signal that a finished one leaves the rest as they were;
       the one taken now has its own live, its stash is old) */
    for (i = 0; i < PORT_TROUBLES_MAX && held(i) != 0; i++) {
        const int base = PORT_GSWF_TROUBLES_MORE_FIRST + i * SLOT_FLAGS;
        int k, b, mask = 0, v[WORK_BYTES];
        for (k = 0; k < WORK_FLAGS; k++) {
            mask |= (swGet(base + k) ? 1 : 0) << k;
        }
        for (k = 0; k < WORK_BYTES; k++) {
            v[k] = 0;
            for (b = 0; b < 8; b++) {
                v[k] |= (swGet(base + WORK_FLAGS + k * 8 + b) ? 1 : 0) << b;
            }
        }
        printf("[troubles] #%d kept%s: flags %05x, bytes %d %d %d %d %d %d\n", held(i),
               held(i) == swByteGet(W_OWNER) ? " (the one taken)" : "", mask, v[0], v[1], v[2], v[3], v[4], v[5]);
    }
    fflush(stdout);
}

/* the list kept true to the game: the finished and given-up ones out, and a file's Trouble taken before the list
 * (an older save, the setting's first use) in it */
static void tidy(void) {
    const int active = swByteGet(GSW_TROUBLE_ACTIVE);
    const int owner = swByteGet(W_OWNER);
    int i;
    for (i = PORT_TROUBLES_MAX - 1; i >= 0; i--) {
        const int id = held(i);
        if (id == 0 && swByteGet(W_HELD + i) != 0) {
            swByteSet(W_HELD + i, 0); /* (a byte out of range: none) */
        } else if (id != 0 && swGet(GSWF_TROUBLE_SOLVED_BASE + id)) {
            drop(i, "solved");
        }
    }
    if (owner != 0 && active == 0 && slotOf(owner) >= 0) {
        drop(slotOf(owner), "finished or given up"); /* (its script set the Trouble taken to 0) */
    }
    if (owner != 0 && slotOf(owner) < 0) {
        swByteSet(W_OWNER, 0);
    }
    if (active >= 1 && active <= 30 && slotOf(active) < 0 && !swGet(GSWF_TROUBLE_SOLVED_BASE + active)) {
        for (i = 0; i < PORT_TROUBLES_MAX; i++) {
            if (held(i) == 0) {
                swByteSet(W_HELD + i, active);
                swByteSet(W_OWNER, active);
                printf("[troubles] #%d held (taken before the list)\n", active);
                fflush(stdout);
                break;
            }
        }
    } else if (active >= 1 && active <= 30 && swByteGet(W_OWNER) == 0) {
        swByteSet(W_OWNER, active);
    }
}

int portTroublesHeld(int* ids) {
    int i, n = 0;
    if (!game()) {
        return 0;
    }
    tidy();
    for (i = 0; i < PORT_TROUBLES_MAX; i++) {
        if (held(i) != 0) {
            ids[n++] = held(i);
        }
    }
    return n;
}

int portTroubleHeld(int id) {
    if (!game() || id < 1 || id > 30) {
        return 0;
    }
    tidy();
    return slotOf(id) >= 0;
}

int portTroubleCanTake(int id) {
    int ids[PORT_TROUBLES_MAX];
    const int n = portTroublesHeld(ids);
    if (id < 1 || id > 30 || swGet(GSWF_TROUBLE_SOLVED_BASE + id) || slotOf(id) >= 0) {
        return 0;
    }
    return portTroublesMoreOn() ? n < PORT_TROUBLES_MAX : n == 0 && swByteGet(GSW_TROUBLE_ACTIVE) == 0;
}

void portTroubleTake(int id) {
    int owner, i;
    tidy();
    owner = swByteGet(W_OWNER);
    if (id < 1 || id > 30 || slotOf(id) >= 0) {
        return;
    }
    hintForget(id);
    if (owner != 0 && slotOf(owner) >= 0) {
        stash(slotOf(owner)); /* (the one taken until now: its flags aside) */
    }
    for (i = 0; i < PORT_TROUBLES_MAX; i++) {
        if (held(i) == 0) {
            swByteSet(W_HELD + i, id);
            break;
        }
    }
    swByteSet(W_OWNER, id);
    swByteSet(GSW_TROUBLE_ACTIVE, id); /* (the board's script sets it too: its start event sees it at once) */
    portDiscoverReady("troubles_more");
    portDiscoverReady("trouble_notes");
    if (i > 0 && i < PORT_TROUBLES_MAX) {
        portDiscoverUsed("troubles_more"); /* (a second one held) */
    }
    printf("[troubles] #%d taken (%s)\n", id, i < PORT_TROUBLES_MAX ? "held" : "the list full");
    fflush(stdout);
}

int portTroubleFocus(int id) {
    int owner, slot;
    if (!game()) {
        return 0;
    }
    tidy();
    slot = slotOf(id);
    if (slot < 0) {
        return 0;
    }
    owner = swByteGet(W_OWNER);
    if (owner != id) {
        if (owner != 0 && slotOf(owner) >= 0) {
            stash(slotOf(owner));
        }
        unstash(slot);
        swByteSet(W_OWNER, id);
        printf("[troubles] #%d is the one taken now (was #%d)\n", id, owner);
        fflush(stdout);
    }
    swByteSet(GSW_TROUBLE_ACTIVE, id);
    return 1;
}

/* --- a hint for a Trouble held ---------------------------------------------------------------------------------- */

int portTroubleWorkFlag(int id, int n) {
    const int slot = slotOf(id);
    if (slot < 0 || n < 0 || n >= WORK_FLAGS) {
        return 0;
    }
    return swGet(swByteGet(W_OWNER) == id ? GSWF_TROUBLE_WORK_BASE + n
                                          : PORT_GSWF_TROUBLES_MORE_FIRST + slot * SLOT_FLAGS + n) != 0;
}

int portTroubleWorkByte(int id, int n) {
    const int slot = slotOf(id);
    int b, v = 0;
    if (slot < 0 || n < 0 || n >= WORK_BYTES) {
        return 0;
    }
    if (swByteGet(W_OWNER) == id) {
        return swByteGet(GSW_TROUBLE_WORK_FIRST + n);
    }
    for (b = 0; b < 8; b++) {
        v |= (swGet(PORT_GSWF_TROUBLES_MORE_FIRST + slot * SLOT_FLAGS + WORK_FLAGS + n * 8 + b) ? 1 : 0) << b;
    }
    return v;
}

/* Every Trouble that can be taken has a hint for each of its steps, as the game's own working flags tell them apart.
 * The words are Paper Cut's own, English here (portTr keys; port/assets/lang/<code>/trouble-hints-071.txt), step 1
 * first; #22's is put together in portTroubleHintText. Before the client has been met and once only the client is
 * left, a line for all of them, with the client's name and place. */
#define HINT_LINES 7
#define HINT_FIRST 8
#define HINT_BACK 9

static const char* const kHints[31][HINT_LINES] = {
    [1] = {"The House Key lies up high, near the badge shop. The way up is through the inn."},
    [2] = {"Goomfrey stands near Professor Frankly's house. Give him the package."},
    [3] = {"See what the shop on Rogueport's plaza asks for a Fire Flower, a Sleepy Sheep and a Tasty Tonic, then "
           "tell Arfur."},
    [4] = {"He's hiding in the alleys on Rogueport's east side.", "He ran off to the harbor.",
           "He's behind the houses on the plaza now."},
    [5] = {"He stands on Rogueport's plaza. Keep hitting him with your hammer without a rest, or he forgets again."},
    [6] = {"Bring him anything that can be eaten."},
    [7] = {"Koopook hides in Hooktail Castle, high up by a green block that moves."},
    [8] = {"Visit Mayor Kroop in Petalburg and hear him out. That's all he wants."},
    [9] = {"The shop in Petalburg sells Courage Shells. He wants five in all."},
    [10] = {"She lives in the Great Tree. The shop on Rogueport's west side sells Life Shrooms."},
    [11] = {"Lahla works at the Pianta Parlor on Rogueport's west side. Go and talk to her."},
    [12] = {"He's in the Pit of 100 Trials. Its pipe is near the Thousand-Year Door, under Rogueport.",
            "Take him along to a way out of the Pit."},
    [13] = {"Pick up all the trunks in the Glitz Pit's storeroom, then tell Jolene.",
            "Goomfrey stands near Professor Frankly's house. The trunks are for him."},
    [14] = {"Toce T. lives in Petalburg's east half, in the house farthest to the right.",
            "In the first room of the sewers, slip sideways through the bars on the right. The pipe behind them leads "
            "to the back, to Merlee's house.",
            "The Pianta Parlor has Cake Mix among its prizes. Merlee needs one."},
    [15] = {"Hot Dogs are sold at Hoggle's stand in Glitzville. Bring two.",
            "He wants one more Hot Dog, from Hoggle's stand in Glitzville.",
            "Zess T. bakes a Mousse Cake from Cake Mix, a prize at the Pianta Parlor."},
    [16] = {"She waits on the roof of Zess T.'s house, beside the badge shop.",
            "It's in Hooktail's own room, behind something you can't see. Make some wind.",
            "Show her the badge, on the roof of Zess T.'s house."},
    [17] = {"It goes to the Puni Elder in the Great Tree.", "It goes to Petalburg's mayor, in the pink house.",
            "It goes back to Twilight Town's mayor."},
    [18] = {"There's a low gap in a wall on the ground floor of Creepy Steeple. Follow the wall."},
#if VERSION >= VERSION_US
    [19] = {"The ring lies on the ground at the far right of Rogueport's east side."},
#else /* (the first release has it on the crates by the middle wall: gor_02.c iri_19_init) */
    [19] = {"The ring is up on the big crates in the middle of Rogueport's east side."},
#endif
    [20] = {"Podley runs the bar on Rogueport's plaza. Ask him about Eve."},
    [21] = {"A Goomba waits in the storeroom of Pirate's Grotto: the upper door on the left, in the room with the sluice "
            "gate.",
            "You know a chatty Goomba girl already. Walk up with Goombella."},
    [22] = {NULL}, /* (what is still missing) */
    [23] = {"Ask Jolene for the magazine, in her office at the Glitz Pit.",
            "Bring the magazine to Toodles in Poshley Heights."},
    [24] = {"Four digits: count the chairs in Koops's house, Flurrie's house, Don Pianta's office and Toodles's "
            "house, in that order. The ones in Toodles's garden count too."},
    [25] = {"Ask the Bob-ombs in Fahr Outpost where General White went.",
            "Ask at Podley's place on the plaza in Rogueport.", "Ask at the juice bar in Glitzville.",
            "Ask Goldbob in Poshley Heights.", "General White sleeps in Fahr Outpost. Keep trying to wake him.",
            "General White is awake now, in Fahr Outpost. Give him the package."},
    [26] = {"He needs a Honey Candy. Zess T. makes it from Cake Mix, a prize at the Pianta Parlor, and Honey Syrup from "
            "the plaza's shop."},
    [27] = {"The L Emblem is far back and high up in Poshley Sanctum. Wear it when you see her."},
    [28] = {"Beat the three enemies in the part of the woods where he waits."},
    [29] = {"Zess T. bakes a Shroom Cake from Cake Mix and a mushroom.",
            "Keel Mangos grow on a tree by the pond on Keelhaul Key.", "The shop on Keelhaul Key sells Fright Masks.",
            "Give the present to Bub's mother in Poshley Heights."},
    [30] = {"The whole wall has to come down. It's in the Pit of 100 Trials, by the Thousand-Year Door."},
};

/* where each client is (NULL: the step's own line says it), one of portTroublePlace's names */
static const char* const kClientPlace[31] = {
    [1] = "Rogueport's east side", [2] = "Rogueport's plaza",     [4] = "Rogueport's plaza",
    [6] = "Rogueport's harbor",    [9] = "Rogueport's plaza",     [12] = "Rogueport Sewers",
    [13] = "Glitz Pit",            [15] = "Petalburg",            [17] = "Twilight Town",
    [18] = "Rogueport's plaza",    [19] = "Rogueport's west side", [20] = "Twilight Town",
    [22] = "The Excess Express",   [24] = "Glitzville",           [25] = "Poshley Heights",
    [27] = "Poshley Heights",      [28] = "Boggly Woods",         [29] = "Poshley Heights",
    [30] = "Fahr Outpost",
};

#define ZESS_T_BOOK "She needs her cookbook for two ingredients: that's her own Trouble."

int portTroubleHintStep(int id) {
#define WORK(n) portTroubleWorkFlag(id, n)
    if (!game() || !portTroubleHeld(id)) {
        return 0;
    }
    switch (id) {
    case 1: return pouchCheckItem(ITEM_HOUSE_KEY) > 0 ? HINT_BACK : WORK(1) ? 1 : HINT_FIRST;
    case 2: return WORK(1) ? HINT_BACK : WORK(0) ? 1 : HINT_FIRST;
    case 4: return WORK(3) ? HINT_BACK : WORK(2) ? 3 : WORK(1) ? 2 : WORK(0) ? 1 : HINT_FIRST;
    case 12: return WORK(2) ? HINT_BACK : WORK(1) ? 2 : 1;
    case 13: return WORK(1) ? (pouchCheckItem(ITEM_BATTLE_TRUNKS) > 0 ? 2 : HINT_BACK) : WORK(0) ? 1 : HINT_FIRST;
    case 14: return WORK(1) ? 3 : WORK(0) ? 2 : 1;
    case 15: return WORK(2) ? 3 : WORK(1) ? 2 : WORK(0) ? 1 : HINT_FIRST;
    case 16: return WORK(2) ? 3 : WORK(0) ? 2 : 1;
    case 17: return WORK(2) ? 3 : WORK(1) ? 2 : WORK(0) ? 1 : HINT_FIRST;
    case 18: return pouchCheckItem(ITEM_COOKBOOK) > 0 ? HINT_BACK : WORK(0) ? 1 : HINT_FIRST;
    case 19:
    case 20:
    case 30: return WORK(1) ? HINT_BACK : WORK(0) ? 1 : HINT_FIRST;
    case 21: return WORK(0) ? 2 : 1;
    case 22: return (portTroubleWorkByte(id, 0) & 7) == 7 ? HINT_BACK : 1;
    case 23: return pouchCheckItem(ITEM_WRESTLING_MAG) > 0 ? 2 : 1;
    case 25:
        return WORK(6)   ? HINT_BACK
               : WORK(5) ? 6
               : WORK(4) ? 5
               : WORK(3) ? 4
               : WORK(2) ? 3
               : WORK(1) ? 2
               : WORK(0) ? 1
                         : HINT_FIRST;
    case 29: {
        const int wish = portTroubleWorkByte(id, 0);
        return WORK(1)                               ? HINT_BACK
               : pouchCheckItem(ITEM_PRESENT) > 0    ? 4
               : !WORK(0)                            ? HINT_FIRST
               : wish == 0                           ? 1
               : wish == 1                           ? 2
                                                     : 3;
    }
    case 6:
    case 9:
    case 24:
    case 27:
    case 28: return WORK(0) ? 1 : HINT_FIRST;
    default: return 1; /* (3, 5, 7, 8, 10, 11, 26: one step) */
    }
#undef WORK
}

static void hintAdd(char* out, int size, const char* english) {
    const int n = (int)strlen(out);
    if (n < size) {
        /* (Japanese and Chinese put no space between sentences: the wrap breaks there all the same) */
        snprintf(out + n, (size_t)(size - n), "%s%s", n > 0 ? " " : "", portTrGame(english));
    }
}

int portTroubleHintText(int id, int step, char* out, int size) {
    if (size <= 0) {
        return 0;
    }
    out[0] = '\0';
    if (id < 1 || id > 30 || step < 1 || step > HINT_BACK) {
        return 0;
    }
    if (step == HINT_FIRST || step == HINT_BACK) {
        char client[96], contents[512];
        if (kClientPlace[id] != NULL) {
            portNotesTroubleText(id, client, sizeof(client), contents, sizeof(contents));
            snprintf(out, (size_t)size,
                     portTrGame(step == HINT_FIRST ? "First talk to %s (%s)." : "That's done. Go back to %s (%s)."), client,
                     portTrGame(kClientPlace[id]));
        }
    } else if (id == 22) {
        const int got = portTroubleWorkByte(id, 0);
        if (!(got & 1)) {
            hintAdd(out, size, "Golden Leaf: the golden tree at Creepy Steeple, through the hole in the fence.");
        }
        if (!(got & 2)) {
            hintAdd(out, size, "Mystic Egg: ask Petuni in the Great Tree.");
        }
        if (!(got & 4)) {
            hintAdd(out, size, "Keel Mango: the tree by the pond on Keelhaul Key.");
        }
    } else if (kHints[id][step - 1] != NULL) {
        hintAdd(out, size, kHints[id][step - 1]);
        if (!swGet(GSWF_TROUBLE_18_SOLVED) && (id == 26 || (id == 29 && step == 1))) {
            hintAdd(out, size, ZESS_T_BOOK);
            if (id == 29) {
                hintAdd(out, size, "Or give this Trouble up, take it again and choose another gift with Bub.");
            }
        }
    }
    return (int)strlen(out);
}

/* tests ($TTYD_TROUBLE_HINT_TEST=<coins>): that many coins once, and every hint there is in the log */
static void hintTest(void) {
    static int sDone;
    const char* v = sDone ? NULL : getenv("TTYD_TROUBLE_HINT_TEST");
    int id, step;
    char text[640];
    if (v == NULL) {
        return;
    }
    sDone = 1;
    pouchAddCoin(atoi(v) - pouchGetCoin());
    for (id = 1; id <= 30; id++) {
        for (step = 1; step <= HINT_BACK; step++) {
            if (portTroubleHintText(id, step, text, sizeof(text)) > 0) {
                printf("[troubles] hint #%d step %d: %s\n", id, step, text);
            }
        }
    }
    fflush(stdout);
}

int portTroubleHintSale(int id) {
    int step;
    hintTest();
    step = portQol("coin_hints") && !portStateSyncOn() && !portReplayActive() ? portTroubleHintStep(id) : 0;
    return step != 0 && step != portTroubleHintKept(id, 0, 0);
}

int portTroubleHintBuy(int id) {
    int step;
    if (!game() || seqGetSeq() != SEQ_GAME) {
        return -2;
    }
    if (!portTroubleHintSale(id)) {
        return -1;
    }
    if (pouchGetCoin() < PORT_TROUBLE_HINT_PRICE) {
        return 0;
    }
    step = portTroubleHintStep(id);
    if (portTroubleHintKept(id, 1, step) != step) {
        return -2; /* (no file to keep it in: no coins for words that would be gone) */
    }
    pouchAddCoin(-PORT_TROUBLE_HINT_PRICE);
    printf("[troubles] a hint for #%d bought: step %d, %d coins left\n", id, step, (int)pouchGetCoin());
    fflush(stdout);
    return 1;
}

/* --- whose working flags an event sees ---------------------------------------------------------------------------
 * A comparison doesn't make a Trouble the one taken for good: it makes it the event's own (that event, its
 * CALL_CHILD parents and the brothers it starts), and each time the event runs (evtmgr.c, a slice of commands) its
 * own Trouble's flags and bytes are the game's, the one taken before put back after. So two held Troubles whose
 * people stand in one room (bom_02 #26 and #30, gor_01 #4 #5 #9 #16 #18) each read and write their own working
 * flags, whichever spoke last. */

#define CTX_MAX 64
static struct {
    const EventEntry* entry;
    s32 id;      /* its eventId (a slot reused by another event: not this one) */
    int trouble; /* 1-30 */
} sCtx[CTX_MAX];

static const EventEntry* sSlice; /* the event running now (NULL outside evtmgrMain's slices) */
static int sSliceDepth;
static int sSwapped, sPrevOwner; /* the slice made another the one taken: who was before */

static int ctxLive(int i) {
    return sCtx[i].entry != NULL && (sCtx[i].entry->flags & EVENT_ACTIVE) && sCtx[i].entry->eventId == sCtx[i].id;
}

static int ctxOwn(const EventEntry* e) {
    int i;
    for (i = 0; e != NULL && i < CTX_MAX; i++) {
        if (sCtx[i].entry == e && ctxLive(i)) {
            return sCtx[i].trouble;
        }
    }
    return 0;
}

/* the event's Trouble: its own, else a CALL_CHILD parent's, else (a brother) the one that started it's */
static int ctxOf(const EventEntry* e) {
    int depth, t;
    for (depth = 0; e != NULL && depth < 16; depth++) {
        if ((t = ctxOwn(e)) != 0) {
            return t;
        }
        e = e->waitingEvent != NULL ? e->waitingEvent : e->brotherEvent;
    }
    return 0;
}

static void ctxPut(const EventEntry* e, int trouble) {
    int i, free = -1;
    for (i = 0; i < CTX_MAX; i++) {
        if (sCtx[i].entry == e && ctxLive(i)) {
            sCtx[i].trouble = trouble;
            return;
        }
        if (free < 0 && !ctxLive(i)) {
            free = i;
        }
    }
    if (free < 0) {
        free = 0; /* (all in use: the oldest slot goes) */
    }
    sCtx[free].entry = e;
    sCtx[free].id = e->eventId;
    sCtx[free].trouble = trouble;
}

/* the event and its CALL_CHILD parents: Trouble id's */
static void ctxSet(const EventEntry* e, int id) {
    int depth;
    for (depth = 0; e != NULL && depth < 16; depth++) {
        ctxPut(e, id);
        e = e->waitingEvent;
    }
}

/* Trouble id's flags and bytes made the game's for this slice (loud: a comparison's, logged) */
static void sliceEnter(int id, int loud) {
    int owner, slot;
    tidy();
    owner = swByteGet(W_OWNER);
    slot = slotOf(id);
    if (owner == id || slot < 0) {
        return;
    }
    if (!sSwapped) {
        sSwapped = 1;
        sPrevOwner = owner;
    }
    if (owner != 0 && slotOf(owner) >= 0) {
        stash(slotOf(owner));
    }
    unstash(slot);
    swByteSet(W_OWNER, id);
    swByteSet(GSW_TROUBLE_ACTIVE, id);
    if (loud) {
        printf("[troubles] #%d is the event's (the one taken: #%d)\n", id, sPrevOwner);
        fflush(stdout);
    }
}

/* several held at once: the setting on, or a file that holds several from when it was (they work until done) */
static int several(void) {
    return portTroublesMoreOn() || held(1) != 0;
}

static void roomFocus(void);

void portTroubleEvtBegin(const EventEntry* entry) {
    int t;
    if (sSliceDepth++ > 0) {
        return; /* (an event run inside another's slice: the outer one's) */
    }
    roomFocus();
    sSlice = entry;
    sSwapped = 0;
    if (!game() || !several() || (t = ctxOf(entry)) == 0) {
        return;
    }
    sliceEnter(t, 0);
}

void portTroubleEvtEnd(void) {
    int owner;
    if (sSliceDepth > 0 && --sSliceDepth > 0) {
        return;
    }
    sSlice = NULL;
    if (!sSwapped) {
        return;
    }
    sSwapped = 0;
    if (!game()) {
        return;
    }
    tidy(); /* (the event's Trouble finished or given up: it leaves the list first) */
    owner = swByteGet(W_OWNER);
    if (sPrevOwner != 0 && sPrevOwner != owner && slotOf(sPrevOwner) >= 0) {
        if (owner != 0 && slotOf(owner) >= 0) {
            stash(slotOf(owner));
        }
        unstash(slotOf(sPrevOwner));
        swByteSet(W_OWNER, sPrevOwner);
        swByteSet(GSW_TROUBLE_ACTIVE, sPrevOwner);
    }
}

int portTroubleCompare(int cur, int want) {
    int ids[PORT_TROUBLES_MAX];
    if (!game() || !several()) {
        return cur; /* (off and one held: as the game) */
    }
    if (want >= 1 && want <= 30) {
        if (!portTroubleHeld(want)) {
            return cur;
        }
        if (sSlice != NULL) {
            ctxSet(sSlice, want); /* (the event's own from now: each of its slices sees its flags) */
            sliceEnter(want, 1);
        } else if (cur != want) {
            portTroubleFocus(want); /* (no event running: as before, the one taken for good) */
        }
        return want;
    }
    if (want == 0 && portTroublesHeld(ids) > 0) {
        return cur != 0 ? cur : ids[0]; /* ("none taken?": not while one is held; nothing swapped) */
    }
    return cur;
}

static struct {
    const void* entry;
    int depth;
} sSwitch[8];

void portTroubleSwitchMark(const void* entry, int depth, int on) {
    int i, free = -1;
    for (i = 0; i < 8; i++) {
        if (sSwitch[i].entry == entry && sSwitch[i].depth == depth) {
            if (!on) {
                sSwitch[i].entry = NULL;
            }
            return;
        }
        if (sSwitch[i].entry == NULL && free < 0) {
            free = i;
        }
    }
    if (on) {
        if (free < 0) {
            free = 0;
        }
        sSwitch[free].entry = entry;
        sSwitch[free].depth = depth;
    }
}

int portTroubleSwitchMarked(const void* entry, int depth) {
    int i;
    for (i = 0; entry != NULL && i < 8; i++) {
        if (sSwitch[i].entry == entry && sSwitch[i].depth == depth) {
            return 1;
        }
    }
    return 0;
}

/* --- the places --- */

/* each Trouble's rooms (the rooms its scripts run in, the client's first; the Pit's floors are no room of the
 * map's), and the client's place in English */
static const struct {
    const char* rooms[6];
    const char* place;
} kPlaces[31] = {
    {{NULL}, NULL},
    {{"gor_02", "gor_01"}, "Rogueport's east side"},                  /* #1 */
    {{"gor_02", "gor_01"}, "Rogueport's east side"},                  /* #2 */
    {{"gor_02"}, "Rogueport's east side"},                            /* #3 */
    {{"gor_01", "gor_00", "gor_02"}, "Rogueport's plaza"},            /* #4 */
    {{"gor_01"}, "Rogueport's plaza"},                                /* #5 */
    {{"gor_00"}, "Rogueport's harbor"},                               /* #6 */
    {{"gon_08"}, "Hooktail Castle"},                                  /* #7 */
    {{"nok_01"}, "Petalburg"},                                        /* #8 */
    {{"gor_01"}, "Rogueport's plaza"},                                /* #9 */
    {{"mri_01"}, "The Great Tree"},                                   /* #10 */
    {{"gor_03"}, "Rogueport's west side"},                            /* #11 */
    {{"tik_06"}, "Rogueport Sewers"},                                 /* #12 */
    {{"tou_05", "tou_06", "gor_02"}, "Glitz Pit"},                /* #13 */
    {{"nok_01", "tik_12"}, "Petalburg"},                              /* #14 */
    {{"nok_00"}, "Petalburg"},                                        /* #15 */
    {{"gor_01", "gon_11"}, "Rogueport's plaza"},                      /* #16 */
    {{"usu_00", "mri_01", "nok_01"}, "Twilight Town"},                /* #17 */
    {{"gor_01"}, "Rogueport's plaza"},                                /* #18 */
    {{"gor_03", "gor_02"}, "Rogueport's west side"},                  /* #19 */
    {{"usu_01", "gor_01"}, "Twilight Town"},                          /* #20 */
    {{"dou_04"}, "Pirate's Grotto"},                                  /* #21 */
    {{"rsh_03"}, "The Excess Express"},                               /* #22 */
    {{"pik_00", "tou_05"}, "Poshley Heights"},                        /* #23 */
    {{"tou_01"}, "Glitzville"},                                       /* #24 */
    {{"bom_02", "bom_01", "pik_00", "gor_01", "tou_01"}, "Fahr Outpost"}, /* #25 */
    {{"bom_02"}, "Fahr Outpost"},                                     /* #26 */
    {{"pik_01"}, "Poshley Heights"},                                  /* #27 */
    {{"win_00"}, "Boggly Woods"},                                     /* #28 */
    {{"pik_01", "pik_00"}, "Poshley Heights"},                        /* #29 */
    {{"bom_02"}, "Fahr Outpost"},                                     /* #30 */
};

/* A room that is one held Trouble's place and no other's makes that Trouble the one taken for good as Mario comes
 * into it (walked or travelled, GitHub #149). Not everything a Trouble's room writes runs in an event a comparison
 * made the Trouble's own: gon_11's cloud for #16 ends in an event the cloud's own C code starts
 * (evt_iri_16_cloud_ent: GSWF_TROUBLE_WORK_1, the cloud gone), and its chest's flag (GSWF_TROUBLE_WORK_2, the
 * badge found: Ms. Mowz's check) is set by the chest's own code (evt_mobj.c), outside any event. Those land in the
 * one taken's flags: with another Trouble the one taken, #16's cloud came back and Ms. Mowz never saw the badge
 * until a second run happened to have #16 the one taken. Rooms several held Troubles share (Rogueport's plaza)
 * keep the one taken as it is: there each one's events see their own flags as before. */
static void roomFocus(void) {
    static char seen[16];
    int i, k, found = 0, n = 0;
    if (gp == NULL || seqGetSeq() != SEQ_GAME || strncmp(seen, gp->currentMapName, sizeof(seen) - 1) == 0) {
        return;
    }
    snprintf(seen, sizeof(seen), "%s", gp->currentMapName);
    if (!game() || !several()) {
        return;
    }
    tidy();
    for (i = 0; i < PORT_TROUBLES_MAX; i++) {
        const int id = held(i);
        for (k = 0; id != 0 && k < 6 && kPlaces[id].rooms[k] != NULL; k++) {
            if (strncmp(seen, kPlaces[id].rooms[k], strlen(kPlaces[id].rooms[k])) == 0) {
                found = id;
                n++;
                break;
            }
        }
    }
    if (n == 1 && swByteGet(W_OWNER) != found) {
        printf("[troubles] %s: #%d's place\n", seen, found);
        fflush(stdout);
        portTroubleFocus(found);
    }
}

int portTroubleRooms(int id, const char** maps, int max) {
    int n = 0;
    if (id < 1 || id > 30) {
        return 0;
    }
    while (n < max && n < 6 && kPlaces[id].rooms[n] != NULL) {
        maps[n] = kPlaces[id].rooms[n];
        n++;
    }
    return n;
}

const char* portTroublePlace(int id) {
    return id >= 1 && id <= 30 ? kPlaces[id].place : NULL;
}

int portTroubleReachable(int id) {
    int i;
    if (!game() || id < 1 || id > 30) {
        return 0;
    }
    for (i = 0; i < 6 && kPlaces[id].rooms[i] != NULL; i++) {
        const char* map = kPlaces[id].rooms[i];
        const int room = portAreaRoomFind(map);
        if (room >= 0 && portTravelRoomKnown(room) && portTravelStoryLets(map)) {
            return 1;
        }
    }
    return 0;
}

const char* portTroubleNoteArea(int id, int i) {
    static char sArea[8];
    const char* map;
    int k, n = 0;
    if (id < 1 || id > 30) {
        return NULL;
    }
    /* each area once (a Trouble in three of Rogueport's rooms has one note there) */
    for (k = 0; k < 6 && (map = kPlaces[id].rooms[k]) != NULL; k++) {
        int seen = 0, j;
        for (j = 0; j < k; j++) {
            seen |= strncmp(kPlaces[id].rooms[j], map, 3) == 0;
        }
        if (seen) {
            continue;
        }
        if (n++ == i) {
            /* (the train runs from Rogueport to Riverside Station: its note at the station's place) */
            snprintf(sArea, sizeof(sArea), "%.3s", strncmp(map, "rsh", 3) == 0 ? "eki" : map);
            return sArea;
        }
    }
    return NULL;
}

/* --- the Trouble Center's clerk: "which one?" with several held (gor_irai.c's gor_irai_tenshu_main) --- */

#ifdef PORT_MODS
#include "port/mod_host.h"
#include "evt/evt_cmd.h"
#include "evt/evt_msg.h"
#include "manager/evtmgr.h"
#include "manager/evtmgr_cmd.h"

static int sjis(void) {
    return PORT_GAME_ID[3] == 'J';
}

static const char* gt(const char* english) {
    if (portStateSyncOn() || portReplayActive()) {
        return english;
    }
    if (sjis()) {
        return portTrGameNoPlayAs(english);
    }
    if (portTrLanguage() == 5) { /* (the US and EU releases' font has no Japanese) */
        return english;
    }
    return portTrNoPlayAs(english);
}

static int sWhich[PORT_TROUBLES_MAX];
static int sWhichCount;

/* out: how many are held; the question and its rows set (the held ones by number and client, then Never mind) */
USER_FUNC(evt_trm_which_setup) {
    static char sRows[1024];
    char client[96], contents[512], row[160];
    int i, widest = 0, at;
    (void)isFirstCall;
    sWhichCount = portTroublesHeld(sWhich);
    if (sWhichCount > 1) {
        const char* never = gt("Never mind");
        for (i = 0; i < sWhichCount; i++) {
            int w;
            portNotesTroubleText(sWhich[i], client, sizeof(client), contents, sizeof(contents));
            if (sjis()) {
                snprintf(row, sizeof(row), "#%d %s", sWhich[i], client);
            } else {
                char utf[128];
                portTextFromGame(client, utf, sizeof(utf));
                snprintf(row, sizeof(row), "#%d %s", sWhich[i], utf);
            }
            w = (int)portModsMessageWidth(row);
            widest = w > widest ? w : widest;
        }
        widest = (int)portModsMessageWidth(never) > widest ? (int)portModsMessageWidth(never) : widest;
        at = snprintf(sRows, sizeof(sRows), "<select 0 %d %d %d>", sWhichCount, widest + 110 > 520 ? 520 : widest + 110,
                      999); /* (the top 999: placed clear of the question, msgdrv.c portSelectPlace) */
        for (i = 0; i < sWhichCount && at > 0 && at < (int)sizeof(sRows); i++) {
            portNotesTroubleText(sWhich[i], client, sizeof(client), contents, sizeof(contents));
            if (sjis()) {
                at += snprintf(sRows + at, sizeof(sRows) - (size_t)at, "\n#%d %s", sWhich[i], client);
            } else {
                char utf[128];
                portTextFromGame(client, utf, sizeof(utf));
                at += snprintf(sRows + at, sizeof(sRows) - (size_t)at, "\n#%d %s", sWhich[i], utf);
            }
        }
        if (at > 0 && at < (int)sizeof(sRows)) {
            snprintf(sRows + at, sizeof(sRows) - (size_t)at, "\n%s", never);
        }
        portModsSetMessage("pc_trm_rows", sRows);
        portModsSetMessage("pc_trm_which", gt("Which one of your Troubles?"));
    }
    evtSetValue(event, event->args[0], sWhichCount);
    return EVT_RETURN_DONE;
}

/* in: the row picked; out: 1 a Trouble picked (made the one taken), 0 Never mind */
USER_FUNC(evt_trm_which_pick) {
    const int row = evtGetValue(event, event->args[0]);
    int ok = 0;
    (void)isFirstCall;
    if (row >= 0 && row < sWhichCount) {
        ok = portTroubleFocus(sWhich[row]);
        printf("[troubles] the clerk: #%d picked\n", sWhich[row]);
    } else {
        printf("[troubles] the clerk: never mind\n");
    }
    fflush(stdout);
    evtSetValue(event, event->args[1], ok);
    return EVT_RETURN_DONE;
}

/* LW(15): 1 go on with the Trouble picked (or the one held), 0 Never mind */
EVT_BEGIN(portTroubleClerkWhich)
    CALL(evt_trm_which_setup, LW(14))
    SET_VALUE(LW(15), 1)
    IF_INT_GREATER(LW(14), 1)
        CALL(evt_msg_print_add, 0, STRING("pc_trm_which"))
        CALL(evt_msg_select, 0, STRING("pc_trm_rows"))
        CALL(evt_trm_which_pick, LW(0), LW(15))
    END_IF
    RETURN
EVT_END()
#else
/* (headless: no messages of Paper Cut's own; the clerk speaks of the one taken) */
#include "evt/evt_cmd.h"
EVT_BEGIN(portTroubleClerkWhich)
    SET_VALUE(LW(15), 1)
    RETURN
EVT_END()
#endif
