/* The album (port/include/port/album.h): every badge, item and key item on a tab of the Journal's Progress book,
 * the ones had drawn, the rest a "?" with a hint from the game's own place for it. Its record: the user folder's,
 * one file a save file. Draw and read only (but the hint's coins, paid as Hints for coins' are). */
#include "port/album.h"
#include "port/labs.h"
#include "port/discover.h"
#include "port/game_tables.h"
#include "port/costume.h" /* portStickerItemSeen */
#include "port/file_in_play.h"
#include "port/file_pc.h"
#include "port/file_write.h"
#include "port/hook_list.h"
#include "port/menu_tap.h"
#include "port/mod_host.h"
#include "port/mode_lending.h"
#include "port/open_world.h"
#include "port/practice.h"
#include "port/qol.h"
#include "port/record_file.h"
#include "port/replay.h"
#include "port/settings.h"
#include "port/special_places.h"
#include "port/statesync.h"
#include "port/tr.h"
#include "port/ui_kit.h"
#include "data/item_data.h"
#include "driver/msgdrv.h"
#include "driver/seqdrv.h"
#include "driver/swdrv.h"
#include "evt/evt_story.h"
#include "mario/mario_pouch.h"
#include "mario/mariost.h"
#include "win/win_main.h"
#include <demo/DEMOPad.h>
#include <dolphin/pad.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PORT_HOOK(index, name) static const int kSlot_##name = index;
PORT_HOOK_LIST
#undef PORT_HOOK

const char* portApRunSeed(void);   /* port/archipelago/ttyd_ap.h: the seed this start loaded ("" none) */
const char* portRandoActive(void); /* port/archipelago/ttyd_rando.h: this run's seed ("" none) */

#define INK 0x201810FFu
#define HEAD 0x902820FFu
#define PAGE_W 186.0f
static const float kPageX[2] = {20.0f, 250.0f};

#define COLS 5
#define ROWS 6
#define PER_PAGE (COLS * ROWS)
#define CELL_W (PAGE_W / COLS)
#define CELL_H 33.0f
#define GRID_TOP 40.0f /* from the book's top */
#define KEY_TOP 196.0f
#define KEY_H 30.0f

int portAlbumOn(void) {
    const int* v = portSettingsFind("album");
    /* (its Experimental tag too: $TTYD_LABS=none turns it off) */
    return portLabOn("album") && (v == NULL || *v != 0) && !portReplayActive() && !portReplayApart();
}

/* --- the entries: the badges, the items, the key items, the game's own that have a name --------------------- */

enum { S_BADGES, S_ITEMS, S_KEYS, SECTIONS };
static const char* const kSection[SECTIONS] = {"Badges", "Items", "Key items"};

#define MAX_ENTRIES 400
static short sEntry[MAX_ENTRIES];
static int sCount, sFrom[SECTIONS + 1];
static int sBuilt;

static int named(int item) {
    const char* tag = itemDataTable[item].name;
    const char* s;
    if (tag == NULL || tag[0] == '\0' || strcmp(tag, "in_unknown_item") == 0 || itemDataTable[item].icon_id == 0) {
        return 0;
    }
    if (item == ITEM_UNK_STAR_0x69) {
        return 0; /* (the Star Stone: named on the disc, but nothing in the game gives it) */
    }
    s = msgSearch(tag);
    return s != NULL && s[0] != '\0' && strcmp(s, tag) != 0;
}

/* (the coins, hearts, flowers, Star Pieces and Shine Sprites: counted elsewhere, never kept) */
static int kept(int item) {
    return item != ITEM_STAR_PIECE && item != ITEM_SHINE_SPRITE && (item < ITEM_MIN || item > ITEM_FLOWER) &&
           item != ITEM_PIANTA_TOKEN;
}

static void build(void) {
    static const int kRange[SECTIONS][2] = {{BADGE_MIN, BADGE_MAX}, {ITEM_MIN, ITEM_MAX}, {KEY_ITEM_MIN, KEY_ITEM_MAX}};
    int s, i;
    sCount = 0;
    for (s = 0; s < SECTIONS; s++) {
        sFrom[s] = sCount;
        for (i = kRange[s][0]; i < kRange[s][1] && sCount < MAX_ENTRIES; i++) {
            if (kept(i) && named(i)) {
                sEntry[sCount++] = (short)i;
            }
        }
    }
    sFrom[SECTIONS] = sCount;
    sBuilt = 1;
}

/* --- the record: had and hints bought, this file's ------------------------------------------------------------ */

#define BITS 512
#define POLL_FRAMES 60
static unsigned char sHad[BITS / 8], sHint[BITS / 8];
static char sPath[1024], sName[20];
static int sLoads = -1, sDirty, sSaveIn, sRetry, sNewSeen;

static int bit(const unsigned char* b, int i) {
    return i > 0 && i < BITS && (b[i / 8] >> (i % 8) & 1);
}
static void setBit(unsigned char* b, int i) {
    if (i > 0 && i < BITS && !bit(b, i)) {
        b[i / 8] |= (unsigned char)(1 << (i % 8));
        sDirty = 1;
    }
}

static void save(void) {
    char dir[1024];
    FILE* f;
    int i;
    if (!sDirty || sPath[0] == '\0') {
        return;
    }
    snprintf(dir, sizeof(dir), "%s/Album", portPracticeUserDir());
    portMkdir(dir);
    snprintf(dir, sizeof(dir), "%s/Album/%s", portPracticeUserDir(), PORT_GAME_ID);
    portMkdir(dir);
    if ((f = portRecordWriteOpen(sPath)) == NULL) {
        portRecordOwed(save);
        return;
    }
    fprintf(f, "# Paper Cut's album: what this save file has had, and the hints bought\nname=%s\n", sName);
    for (i = 1; i < BITS; i++) {
        if (bit(sHad, i)) {
            fprintf(f, "had %d\n", i);
        }
        if (bit(sHint, i)) {
            fprintf(f, "hint %d\n", i);
        }
    }
    if (portRecordWriteClose(f, sPath, 1)) { /* (a full disk: the album stays as it was, written again later) */
        sDirty = 0;
    } else {
        portRecordOwed(save);
    }
}

/* the lines of the record at path added to what's known: 0 when it can't be opened */
static int readAdd(const char* path) {
    char line[64];
    int read;
    FILE* f = portKeptOpen(path, "r", &read);
    if (f == NULL) {
        return 0;
    }
    while (fgets(line, sizeof(line), f) != NULL) {
        int v;
        if (strchr(line, '\n') == NULL) {
            continue; /* (cut short there by a power cut: "had 25" of 250 is no other item had) */
        }
        if (sscanf(line, "had %d", &v) == 1) {
            setBit(sHad, v);
        } else if (sscanf(line, "hint %d", &v) == 1) {
            setBit(sHint, v);
        }
    }
    fclose(f);
    return 1;
}

static int counting(void) {
    return portFileInPlay() && !portReplayActive() && !portReplayApart() && !portStateSyncCopyHeld() &&
           (seqGetSeq() == SEQ_GAME || seqGetSeq() == SEQ_BATTLE);
}

/* The file in play changed (loaded, a new game): its record. What's there is only ever added to: a record that is
 * there but can't be opened now is tried again, never written over; a new game sets the old one aside. (0.7.0 and
 * the first 0.7.1 playtests wrote no name line and no backup, so portRecordOpen would take theirs for damaged:
 * read here, whatever is in them, the record and its backup together.) */
static void fileCheck(void) {
    const int loads = portPracticeFileLoads();
    char prev[1100];
    int whole;
    if (loads == sLoads || !counting() || (sRetry > 0 && --sRetry > 0)) {
        return;
    }
    save();
    memset(sHad, 0, sizeof(sHad));
    memset(sHint, 0, sizeof(sHint));
    sPath[0] = '\0';
    sDirty = 0;
    if (gp->lastSlot < 0 || gp->lastSlot > 3) {
        sLoads = loads;
        return;
    }
    snprintf(sName, sizeof(sName), "%.16s", (const char*)gp->playerName);
    snprintf(sPath, sizeof(sPath), "%s/Album/%s/file%d.txt", portPracticeUserDir(), PORT_GAME_ID, (int)gp->lastSlot + 1);
    if (portFileNewGameOnce(&sNewSeen)) { /* (its own record from nothing) */
        portRecordSetAside(sPath, "album");
        sLoads = loads;
        sDirty = 1;
        sSaveIn = 1;
        return;
    }
    portRecordBackupPath(sPath, prev, sizeof(prev));
    whole = readAdd(sPath);
    if (!whole && portPathKind(sPath) != 0) {
        printf("[album] file %d's record can't be opened now: tried again\n", (int)gp->lastSlot + 1);
        fflush(stdout);
        sPath[0] = '\0';
        sDirty = 0;
        sRetry = 120;
        return;
    }
    sLoads = loads;
    sDirty = 0;
    if (readAdd(prev)) {
        sDirty |= !whole; /* (and anything only the backup had) */
    } else {
        sDirty = whole; /* (no backup yet: made) */
    }
    sSaveIn = sDirty ? 1 : 0;
    printf("[album] file %d's record read\n", (int)gp->lastSlot + 1);
    fflush(stdout);
}

void portAlbumFlush(void) {
    save();
    sPath[0] = '\0';
    sLoads = -1;
    sDirty = 0;
    sSaveIn = 0;
}

static void itemGetPost(BOOL* result, ItemType type) {
    if (*result && counting()) {
        fileCheck();
        setBit(sHad, (int)type);
    }
}

/* what's in the bag, storage and the badge list now: had (looked at every second too: a trade, a cooked dish or a
 * scene can put a thing there without the pick-up). Not while a mode or a special place lends them. */
static void holdings(void) {
    const PouchData* p = pouchGetPtr();
    int i;
    if (p == NULL || sPath[0] == '\0' || portModeLending() || portSpecialLending() || portStateSyncCopyHeld()) {
        return;
    }
    for (i = 0; i < MAX_KEY_ITEMS; i++) {
        setBit(sHad, p->keyItems[i]);
    }
    for (i = 0; i < MAX_HELD_ITEMS; i++) {
        setBit(sHad, p->heldItems[i]);
    }
    for (i = 0; i < MAX_STORED_ITEMS; i++) {
        setBit(sHad, p->storedItems[i]);
    }
    for (i = 0; i < MAX_BADGES; i++) {
        setBit(sHad, p->badges[i]);
    }
}

/* The key items the story itself hands over, and the step it can't be past without them: most from the game's own
 * table of story steps, whose set-up of each step gives them (src/event.c), the rest from the scene named. For the
 * ones the game has no pick-up flag of their own for, or whose flag the table of places lists under another item
 * (the four castle keys are one there). The prizes, the shop goods and what a player can finish without stay "?". */
static const struct {
    short item, story;
} kStory[] = {
    {ITEM_BOOTS, STORY_STG0_01_PLAZA},
    {ITEM_HAMMER, STORY_STG0_01_PLAZA},
    {ITEM_MAGICAL_MAP, STORY_STG0_01_PLAZA},
    {ITEM_PLANE_CURSE, STORY_STG0_13_FIRST_FLIGHT},
    {ITEM_MOON_STONE, STORY_STG1_06_01_GOLD_FUZZY},
    {ITEM_SUN_STONE, STORY_STG1_06_01_GOLD_FUZZY},
    {ITEM_CASTLE_KEY_0x0D, STORY_STG1_12_02_LOCK},
    {ITEM_BLACK_KEY_0x22, STORY_STG1_13_01_50_SECONDS_TO_ESCAPE},
    {ITEM_PAPER_CURSE, STORY_STG1_13_02_KEY_2},
    {ITEM_CASTLE_KEY_0x0C, STORY_STG1_13_03_LOCK_2},
    {ITEM_CASTLE_KEY_0x0F, STORY_STG1_15_02_LOCK_3},
    {ITEM_CASTLE_KEY_0x0E, STORY_STG1_15_04_LOCK_4},
    {ITEM_DIAMOND_STAR, STORY_STG1_17_FATHER_AND_SON_REUNITED},
    {ITEM_NECKLACE, STORY_STG2_09_FLURRIE_JOINS},
    {ITEM_RED_KEY, STORY_STG2_14_PUNI_ELDER_FREED},
    {ITEM_PUNI_ORB, STORY_STG2_16_PUNI_ELDER_POWERS},
    {ITEM_BLUE_KEY, STORY_STG2_19_INSIDE_THE_BLUE_CELL},
    {ITEM_SUPER_BOOTS, STORY_STG2_21_04_ESCAPE},
    {ITEM_EMERALD_STAR, STORY_STG2_25_AFTER_THE_BOSS_BATTLE},
    {ITEM_BLIMP_TICKET, STORY_STG2_47_AFTER_GETTING_THE_TICKET},
    {ITEM_SUPER_HAMMER, STORY_STG3_20_02_BACK_TO_THE_MINORS},
    {ITEM_STORAGE_KEY_0x12, STORY_STG3_20_07_00_STORAGE_ROOM_UNLOCKED},
    {ITEM_STORAGE_KEY_0x13, STORY_STG3_20_15_UNLOCKING_THE_DOOR},
    {ITEM_CHAMPS_BELT, STORY_STG3_30_NEW_CHAMPION},
    {ITEM_GOLD_STAR, STORY_STG3_33_PEACH_THE_SECRET_WEAPON},
    {ITEM_SHOP_KEY, STORY_STG4_04_STORAGE_ROOM_UNLOCKED},
    {ITEM_TUBE_CURSE, STORY_STG4_05_STRAW_TEPEE},
    {ITEM_STEEPLE_KEY_0x16, STORY_STG4_09_05_LOCK},
    {ITEM_SUPERBOMBOMB, STORY_STG4_13_VIVIAN_JOINS},
    {ITEM_THE_LETTER_P, STORY_STG4_14_NAME_GUESSING},
    {ITEM_STEEPLE_KEY_0x17, STORY_STG4_14_NAME_GUESSING},
    {ITEM_RUBY_STAR, STORY_STG4_15_03_THE_RUBY_STAR},
    {ITEM_OLD_LETTER, STORY_STG4_36_BOBBERYS_DECISION},
    {ITEM_CHUCKOLA_COLA, STORY_STG5_18_BOBBERY_RESCUE_2},
    {ITEM_SKULL_GEM, STORY_STG5_19_SKULL_ROCK},
    {ITEM_BLACK_KEY_0x24, STORY_STG5_21_01_BOAT_MOD_OBTAINED},
    {ITEM_BOAT_CURSE, STORY_STG5_22_FLOODGATE},
    {ITEM_GATE_HANDLE, STORY_STG5_22_FLOODGATE},
    {ITEM_SAPPHIRE_STAR, STORY_STG5_43_X_NAUTS_RETREAT},
    {ITEM_RED_POTION, STORY_STG5_46_PEACH_DISK_SEARCH}, /* (aji_06: Peach's machine starts with all four in) */
    {ITEM_BLUE_POTION, STORY_STG5_46_PEACH_DISK_SEARCH},
    {ITEM_ORANGE_POTION, STORY_STG5_46_PEACH_DISK_SEARCH},
    {ITEM_GREEN_POTION, STORY_STG5_46_PEACH_DISK_SEARCH},
    {ITEM_WEDDING_RING, STORY_STG5_64_01_WEDDING_RING_DELIVERY},
    {ITEM_TRAIN_TICKET, STORY_STG5_66_BELDAM_FINDS_OUT},
    {ITEM_GALLEY_POT, STORY_STG6_06_PENNINGTONS_ASSISTANT},
    {ITEM_AUTOGRAPH, STORY_STG6_12_GIVE_AUTOGRAPH},
    {ITEM_RAGGED_DIARY, STORY_STG6_18_BLANKET_EXCHANGE},
    {ITEM_BLANKET, STORY_STG6_19_GIVE_BLANKET},
    {ITEM_VITAL_PAPER, STORY_STG6_24_A_VITAL_CLUE},
    {ITEM_BRIEFCASE, STORY_STG6_27_RIVERSIDE_STATION}, /* (rsh_02: laid out with the ring and the earrings) */
    {ITEM_GOLD_RING, STORY_STG6_27_RIVERSIDE_STATION},
    {ITEM_SHELL_EARRINGS, STORY_STG6_27_RIVERSIDE_STATION},
    {ITEM_STATION_KEY_0x18, STORY_STG6_29_STATION_DOOR_UNLOCKED},
    {ITEM_STATION_KEY_0x19, STORY_STG6_32_UNLOCKING_THE_DOOR},
    {ITEM_ULTRA_BOOTS, STORY_STG6_37_ELEVATOR_KEY},
    {ITEM_ELEVATOR_KEY_0x1A, STORY_STG6_38_RIDE_THE_ELEVATOR},
    {ITEM_GARNET_STAR, STORY_STG6_54_WELCOME_BACK},
    {ITEM_ULTRA_HAMMER, STORY_STG6_END_ULTRA_HAMMER},
    {ITEM_GOLDBOB_GUIDE, STORY_STG7_03_WHERES_WHITE},
    {ITEM_ELEVATOR_KEY_0x1B, STORY_STG7_10_ELEVATOR_ACTIVATED},
    {ITEM_ELEVATOR_KEY_0x1C, STORY_STG7_15_ROOM_KEYS},
    {ITEM_CARD_KEY_0x1D, STORY_STG7_15_ROOM_KEYS},
    {ITEM_CARD_KEY_0x1E, STORY_STG7_15_ROOM_KEYS},
    {ITEM_CARD_KEY_0x1F, STORY_STG7_16_FACTORY_DOOR},
    {ITEM_CARD_KEY_0x20, STORY_STG7_19_THE_DOOR_TO_LORD_CRUMP},
    {ITEM_CRYSTAL_STAR, STORY_STG7_25_00_BOWSER_POSHLEY_HEIGHTS},
    {ITEM_PALACE_KEY_0x2E, STORY_STG8_01_02_LOCK},
    {ITEM_STAR_KEY, STORY_STG8_05_STAR_KEY_SLOT},
    {ITEM_PALACE_KEY_0x26, STORY_STG8_07_BELDAM_CONFRONTATION}, /* (the Riddle Tower's eight: all its locks) */
    {ITEM_PALACE_KEY_0x27, STORY_STG8_07_BELDAM_CONFRONTATION},
    {ITEM_PALACE_KEY_0x28, STORY_STG8_07_BELDAM_CONFRONTATION},
    {ITEM_PALACE_KEY_0x29, STORY_STG8_07_BELDAM_CONFRONTATION},
    {ITEM_PALACE_KEY_0x2A, STORY_STG8_07_BELDAM_CONFRONTATION},
    {ITEM_PALACE_KEY_0x2B, STORY_STG8_07_BELDAM_CONFRONTATION},
    {ITEM_PALACE_KEY_0x2C, STORY_STG8_07_BELDAM_CONFRONTATION},
    {ITEM_PALACE_KEY_0x2D, STORY_STG8_07_BELDAM_CONFRONTATION},
    {ITEM_PALACE_KEY_0x2F, STORY_STG8_10_LOCK},
    {ITEM_PALACE_KEY_0x30, STORY_STG8_14_LOCK},
};

/* a randomizer seed or an Archipelago one, or an open-world file whatever this start's seed: its places and steps
 * hand over other things */
static int seeded(void) {
    const char* seed = portApRunSeed();
    const char* rando = portRandoActive();
    return portOpenOn() || (seed != NULL && seed[0] != '\0') || (rando != NULL && rando[0] != '\0');
}

/* the game's own pick-up of it done, or its story past the step that gives it (not with a seed) */
static int pickedUp(int item) {
    PortItemWhere w;
    int n;
    for (n = 0; n < (int)(sizeof(kStory) / sizeof(kStory[0])); n++) {
        if (kStory[n].item == item && portStoryReached(kStory[n].story)) {
            return 1;
        }
    }
    if ((item == ITEM_CONTACT_LENS && swGet(GSWF_GOR01_LENS_DELIVERED)) ||
        (item == ITEM_DATA_DISK && swGet(GSWF_AJI11_PEACH5_DATA_DISK_TAKEN))) {
        return 1;
    }
    if ((item >= ITEM_SUPER_LUIGI1 && item <= ITEM_SUPER_LUIGI5) || item == ITEM_UNK_PAPER_0x53 ||
        item == ITEM_UNK_PAPER_0x54 || (item >= ITEM_UNKNOWN_0x6F && item <= ITEM_UNKNOWN_0x71)) {
        return 0; /* (the table of places uses these ids for the partners joining and for coins) */
    }
    for (n = 0; portItemWhereAt(item, n, &w); n++) {
        if (w.flagKind == 1 ? swGet(w.flagIndex) != 0 : w.flagKind == 0 ? swByteGet(w.flagIndex) >= w.flagValue : 0) {
            return 1;
        }
    }
    return 0;
}

/* Is the stickers' record this game's? Up to 0.7.0 a new game took over the one of the game before it in its slot.
 * One that has a key item the story hands over well past where this file is (30 steps, about a chapter) is that
 * game's: nothing in it proves anything here. (With a seed the story says nothing of it.) */
static int stickersOwn(void) {
    int n;
    for (n = 0; n < (int)(sizeof(kStory) / sizeof(kStory[0])) && !seeded(); n++) {
        if (kStory[n].story > swStoryPeek() + 30 && portStickerItemSeen(kStory[n].item)) {
            return 0;
        }
    }
    return 1;
}

/* had, by what the game and Paper Cut's other records keep of it, whatever the album's own record missed: the
 * badge's "found" flag, the dish's in the recipe log, the stickers' record; without a seed, its place and story */
static int proven(int item, int stickers) {
    if (item >= BADGE_MIN && item < BADGE_MAX) {
        return swGet(GSWF_BADGE_FOUND_BASE + item - BADGE_MIN) != 0; /* (every badge got sets its flag) */
    }
    if (item >= WIN_RECIPE_MIN && item < ITEM_MAX && swGet(WIN_RECIPE_COOKED_SW(item - WIN_RECIPE_MIN))) {
        return 1;
    }
    return (stickers && portStickerItemSeen(item)) || (!seeded() && pickedUp(item));
}

static int had(int item) {
    return bit(sHad, item);
}

/* --- the book's tab ----------------------------------------------------------------------------------------- */

static int sPick, sSection;
static char sSaid[400];
static int sNoCoins;

static int sectionOf(int at) {
    int s;
    for (s = SECTIONS - 1; s > 0 && at < sFrom[s]; s--) {
    }
    return s;
}
/* the page of entry at, across the sections (each starts its own) */
static int pageOf(int at, int* first, int* n) {
    int s, page = 0;
    for (s = 0; s < SECTIONS; s++) {
        const int c = sFrom[s + 1] - sFrom[s];
        if (at < sFrom[s + 1]) {
            const int k = (at - sFrom[s]) / PER_PAGE;
            if (first != NULL) {
                *first = sFrom[s] + k * PER_PAGE;
            }
            if (n != NULL) {
                *n = c - k * PER_PAGE < PER_PAGE ? c - k * PER_PAGE : PER_PAGE;
            }
            return page + k;
        }
        page += (c + PER_PAGE - 1) / PER_PAGE;
    }
    return 0;
}
static int pages(void) {
    int s, n = 0;
    for (s = 0; s < SECTIONS; s++) {
        n += (sFrom[s + 1] - sFrom[s] + PER_PAGE - 1) / PER_PAGE;
    }
    return n;
}
/* the first entry of page p */
static int pageFirst(int p) {
    int s;
    for (s = 0; s < SECTIONS; s++) {
        const int c = (sFrom[s + 1] - sFrom[s] + PER_PAGE - 1) / PER_PAGE;
        if (p < c) {
            return sFrom[s] + p * PER_PAGE;
        }
        p -= c;
    }
    return 0;
}

static void counts(int s, int* got, int* all) {
    int i;
    *got = 0;
    *all = sFrom[s + 1] - sFrom[s];
    for (i = sFrom[s]; i < sFrom[s + 1]; i++) {
        *got += had(sEntry[i]);
    }
}

void portAlbumOpen(void) {
    int i, stickers;
    if (!sBuilt) {
        build();
    }
    fileCheck();
    holdings();
    stickers = stickersOwn();
    for (i = 0; i < sCount && sPath[0] != '\0'; i++) {
        if (!had(sEntry[i]) && proven(sEntry[i], stickers)) {
            setBit(sHad, sEntry[i]);
        }
    }
    save();
    portDiscoverUsed("album");
    if (sPick >= sCount) {
        sPick = 0;
    }
    sNoCoins = 0;
    {
        int s, got, all;
        for (s = 0; s < SECTIONS; s++) {
            counts(s, &got, &all);
            printf("[album] %s: %d of %d\n", kSection[s], got, all);
        }
        printf("[album] key items still \"?\":");
        for (i = sFrom[S_KEYS]; i < sFrom[S_KEYS + 1]; i++) {
            if (!had(sEntry[i])) {
                printf(" 0x%02x", sEntry[i]);
            }
        }
        printf("\n");
    }
    fflush(stdout);
}

void portAlbumPage(int* at, int* of) {
    *at = sCount > 0 ? pageOf(sPick, NULL, NULL) + 1 : 0;
    *of = sCount > 0 ? pages() : 0;
}

/* the message's text, its tags out, one line (game encoding) */
static void plain(const char* tag, char* out, size_t size) {
    const char* s = tag != NULL ? msgSearch(tag) : NULL;
    size_t n = 0;
    out[0] = '\0';
    if (s == NULL || strcmp(s, tag) == 0) {
        return;
    }
    while (*s != '\0' && n + 1 < size) {
        if (*s == '<') {
            const char* e = strchr(s, '>');
            if (e != NULL) {
                s = e + 1;
                continue;
            }
        }
        out[n++] = *s == '\n' ? ' ' : *s;
        s++;
    }
    out[n] = '\0';
}

/* the area's name in the game's words (its Tattle log's), or the chapter's place */
static void areaName(const char* area, char* out, size_t size) {
    char tag[32];
    snprintf(tag, sizeof(tag), "menu_monosiri_%.3s", area);
    plain(area[0] != '\0' ? tag : NULL, out, size);
    if (out[0] == '\0') {
        snprintf(out, size, "%s", portTrGame("somewhere on the way"));
    }
}

/* the hint: vague (the kind and the area) or exact (and the room), in the game's encoding */
static void hint(int item, int exact, char* out, size_t size) {
    static const char* const kKind[] = {"Found in %s.", "Sold in a shop in %s.", "In a treasure chest in %s.",
                                        "Hidden in a plant in %s.", "Someone in %s gives it away."};
    PortItemWhere w;
    char place[96];
    if (!portItemWhereAt(item, 0, &w)) {
        snprintf(out, size, "%s",
                 portTrGame(item >= ITEM_MIN && item < ITEM_MAX
                                ? "Nobody leaves this one lying around. Try cooking, a trade or a prize."
                                : "Nobody leaves this one lying around. Look for a trade or a prize."));
        return;
    }
    areaName(w.area, place, sizeof(place));
    snprintf(out, size, portTrGame(kKind[w.kind >= 0 && w.kind <= PORT_WHERE_GIFT ? w.kind : 0]), place);
    if (exact) {
        const size_t n = strlen(out);
        /* (the room as the randomizer's list names it: the one name for every room the game has) */
        snprintf(out + n, size - n, " %s", portUiGameFormat("The room: %s.", w.region));
    }
}

static void buy(void) {
    const int item = sEntry[sPick], price = portCoinHintPrice();
    if (had(item) || bit(sHint, item)) {
        return;
    }
    if (pouchGetCoin() < price) {
        sNoCoins = 1;
        portUiSfx(PORT_UI_SFX_CANT);
        printf("[album] hint for %d: not enough coins\n", item);
        fflush(stdout);
        return;
    }
    pouchAddCoin(-price);
    setBit(sHint, item);
    save();
    portUiSfx(PORT_UI_SFX_OK);
    printf("[album] hint for %d bought (%d coins)\n", item, price);
    fflush(stdout);
}

/* the icon under (gx, gy) on the left page, -1 none */
static int iconUnder(float bookX, float bookY, float gx, float gy) {
    const float lx = bookX + kPageX[0], top = bookY - GRID_TOP + 4.0f;
    int first, n, c, r;
    if (gx < lx || gx >= lx + PAGE_W || gy > top || gy <= top - ROWS * CELL_H) {
        return -1;
    }
    pageOf(sPick, &first, &n);
    c = (int)((gx - lx) / CELL_W);
    r = (int)((top - gy) / CELL_H);
    return r * COLS + c < n ? first + r * COLS + c : -1;
}

static int onKey(float bookX, float bookY, float gx, float gy) {
    const float rx = bookX + kPageX[1];
    return gx >= rx && gx < rx + PAGE_W && gy <= bookY - KEY_TOP && gy > bookY - KEY_TOP - KEY_H;
}

/* the book's place as the tab last ran (portAlbumCellAt) */
static float sBookX, sBookY;

int portProgressAlbumShown(void); /* progress_hub_aurora.c */

int portAlbumCellAt(int k, float* gx, float* gy) {
    int first, n;
    if (!portProgressAlbumShown() || sCount == 0) {
        return 0;
    }
    if (k < 0) {
        *gx = sBookX + kPageX[1] + PAGE_W * 0.5f;
        *gy = sBookY - KEY_TOP - KEY_H * 0.5f;
        return 1;
    }
    pageOf(sPick, &first, &n);
    if (k >= n) {
        return 0;
    }
    *gx = sBookX + kPageX[0] + ((float)(k % COLS) + 0.5f) * CELL_W;
    *gy = sBookY - GRID_TOP + 4.0f - ((float)(k / COLS) + 0.5f) * CELL_H;
    return 1;
}

int portAlbumMain(WindowWork* wp, float bookX, float bookY, const char** said, const char** keys) {
    const int was = sPick;
    int first, n, at;
    float gx, gy;
    const int pt = portMenuPoint(&gx, &gy);
    sBookX = bookX;
    sBookY = bookY;
    if (sCount == 0) {
        *said = portTrGame("Nothing to show yet.");
        *keys = "{X}{Y}: change the tab. {B}: back.";
        return 0;
    }
    if (pt == 1 || pt == 2) {
        if (gx > portUiBookArrowsX(bookX, bookY) - 15.0f) {
            if (pt == 1) {
                wp->buttonRep |= gy > bookY - 120.0f ? PAD_TRIGGER_L : PAD_TRIGGER_R;
            }
        } else if ((at = iconUnder(bookX, bookY, gx, gy)) >= 0) {
            if (pt == 1 && at == sPick) {
                buy();
            }
            sPick = at;
        } else if (pt == 1 && onKey(bookX, bookY, gx, gy)) {
            buy();
        }
    }
    pageOf(sPick, &first, &n);
    at = sPick - first;
    if (wp->buttonRep & (PAD_TRIGGER_L | PAD_TRIGGER_R)) {
        const int p = pageOf(sPick, NULL, NULL), all = pages();
        sPick = pageFirst((wp->buttonRep & PAD_TRIGGER_L) ? (p + all - 1) % all : (p + 1) % all);
    } else if (wp->dirRep & DEMO_STICK_LEFT) {
        sPick = first + (at + n - 1) % n;
    } else if (wp->dirRep & DEMO_STICK_RIGHT) {
        sPick = first + (at + 1) % n;
    } else if (wp->dirRep & DEMO_STICK_UP) {
        sPick = at >= COLS ? sPick - COLS : sPick;
    } else if (wp->dirRep & DEMO_STICK_DOWN) {
        sPick = at + COLS < n ? sPick + COLS : sPick;
    }
    if (wp->buttonTrg & PAD_BUTTON_A) {
        buy();
    }
    if (sPick != was) {
        portUiSfx(PORT_UI_SFX_MOVE);
        sNoCoins = 0;
        printf("[album] %s: item %d (%s)\n", kSection[sectionOf(sPick)], sEntry[sPick],
               had(sEntry[sPick]) ? "had" : bit(sHint, sEntry[sPick]) ? "hint bought" : "not yet");
        fflush(stdout);
    }
    sSection = sectionOf(sPick);
    {
        const int item = sEntry[sPick];
        if (had(item)) {
            snprintf(sSaid, sizeof(sSaid), "%s", portTrGame("Got this one! Here's what it does."));
            *keys = "{L}{R}: turn the page. {X}{Y}: change the tab. {B}: back.";
        } else if (bit(sHint, item)) {
            snprintf(sSaid, sizeof(sSaid), "%s", portTrGame("That's exactly where it is. Let's go get it!"));
            *keys = "{L}{R}: turn the page. {X}{Y}: change the tab. {B}: back.";
        } else if (sNoCoins) {
            snprintf(sSaid, sizeof(sSaid), "%s", portUiGameFormat("Ugh, we need %d coins for that hint.", portCoinHintPrice()));
            *keys = "{L}{R}: turn the page. {B}: back.";
        } else {
            snprintf(sSaid, sizeof(sSaid), "%s", portTrGame("Still out there somewhere. Want a better hint?"));
            *keys = "{L}{R}: turn the page. {A}: the exact hint. {B}: back.";
        }
    }
    *said = sSaid;
    return 0;
}

void portAlbumDisp(WindowWork* wp, float bx, float by) {
    const float lx = bx + kPageX[0], rx = bx + kPageX[1], top = by - GRID_TOP;
    const GXColor white = {0xFF, 0xFF, 0xFF, 0xFF};
    char n[32], text[600], name[96];
    int first, count, k, got, all;
    (void)wp;
    if (sCount == 0) {
        return;
    }
    pageOf(sPick, &first, &count);
    /* the left page: the section, its count, its icons */
    counts(sSection, &got, &all);
    portUiText(lx, by - 8.0f, 0.68f, HEAD, PORT_UI_SQUEEZE, PAGE_W - 64.0f, portTrGame(kSection[sSection]));
    snprintf(n, sizeof(n), "%d/%d", got, all);
    portUiText(lx + PAGE_W, by - 10.0f, 0.58f, got >= all ? PORT_UI_GOOD : INK, PORT_UI_RIGHT, 64.0f, n);
    for (k = 0; k < count; k++) {
        const int at = first + k, item = sEntry[at];
        const float cx = lx + ((float)(k % COLS) + 0.5f) * CELL_W, cy = top - ((float)(k / COLS) + 0.5f) * CELL_H;
        if (at == sPick) {
            portUiFlat(cx - CELL_W / 2.0f + 1.0f, cy + CELL_H / 2.0f - 1.0f, CELL_W - 2.0f, CELL_H - 2.0f, 0xF0B84C90u, 6.0f);
        }
        if (had(item)) {
            winIconInit();
            winIconSet(itemDataTable[item].icon_id, (Vec){cx, cy, 0.0f}, (Vec){0.5f, 0.5f, 1.0f}, white);
        } else {
            portUiText(cx, cy + 10.0f, 0.7f, bit(sHint, item) ? PORT_UI_GOLD : PORT_UI_DIM, PORT_UI_CENTRE, CELL_W, "?");
        }
    }
    portUiCursor(lx + ((float)((sPick - first) % COLS)) * CELL_W - 6.0f,
                 top - ((float)((sPick - first) / COLS) + 0.5f) * CELL_H);
    /* the right page: the picked one */
    {
        const int item = sEntry[sPick];
        if (had(item)) {
            const char* d = itemDataTable[item].menu_description != NULL ? itemDataTable[item].menu_description
                                                                        : itemDataTable[item].description;
            plain(itemDataTable[item].name, name, sizeof(name));
            portUiText(rx, by - 8.0f, 0.62f, HEAD, PORT_UI_SQUEEZE, PAGE_W, name);
            winIconInit();
            winIconSet(itemDataTable[item].icon_id, (Vec){rx + PAGE_W / 2.0f, by - 62.0f, 0.0f}, (Vec){1.0f, 1.0f, 1.0f},
                       white);
            plain(d, text, sizeof(text));
            portUiText(rx, by - 100.0f, 0.5f, INK, PORT_UI_LEFT, PAGE_W, text);
        } else {
            portUiText(rx, by - 8.0f, 0.62f, HEAD, PORT_UI_SQUEEZE, PAGE_W, portTrGame("Still to find"));
            portUiText(rx + PAGE_W / 2.0f, by - 44.0f, 1.2f, PORT_UI_DIM, PORT_UI_CENTRE, PAGE_W, "?");
            hint(item, bit(sHint, item), text, sizeof(text));
            portUiText(rx, by - 100.0f, 0.52f, INK, PORT_UI_LEFT, PAGE_W, text);
            if (!bit(sHint, item)) {
                portUiKey(rx, by - KEY_TOP, PAGE_W, KEY_H, 0, 0xFF);
                portUiText(rx + PAGE_W / 2.0f, by - KEY_TOP - 7.0f, 0.5f, pouchGetCoin() >= portCoinHintPrice() ? INK : PORT_UI_DIM,
                           PORT_UI_CENTRE | PORT_UI_SQUEEZE, PAGE_W - 10.0f,
                           portUiGameFormat("{A} The exact hint: %d coins", portCoinHintPrice()));
            }
        }
    }
}

/* --- the game side ------------------------------------------------------------------------------------------- */

void portAlbumInit(void) {
    portModHostAddHook(1, kSlot_pouchGetItem, (void*)itemGetPost);
}

void portAlbumFrame(void) {
    static int sTold, sPoll;
    if (!counting()) {
        if (!portFileInPlay()) {
            save(); /* (back at the title: nothing left to write) */
        }
        return;
    }
    if (!sTold && portAlbumOn() && seqGetSeq() == SEQ_GAME) {
        sTold = 1;
        portDiscoverReady("album");
    }
    fileCheck();
    if (++sPoll >= POLL_FRAMES) {
        sPoll = 0;
        holdings();
    }
    if (sDirty && sSaveIn <= 0) {
        sSaveIn = 120;
    }
    if (sSaveIn > 0 && --sSaveIn == 0) {
        save();
    }
}
