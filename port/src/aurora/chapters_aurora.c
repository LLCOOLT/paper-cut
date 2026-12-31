/* Chapter select (port/include/port/playmodes.h): a finished file plays any
 * chapter's story again with its own Mario.
 *
 * The start: the file's story state is kept (the saved words and flags, the
 * area-local ones, and the parts of the pouch the story gives: key items,
 * partners, Star Powers and the Star Power gauge), the story (GSW 0) is set to
 * the end of the chapter before, the chapter's own areas' flags and words are
 * cleared, and Mario goes to the chapter's title card (sys_01, "stg_N"), as
 * the pipe to it does; the card takes him on to the chapter's first map.
 *
 * The end: when the story reaches the chapter's last step (STORY_STGn_END_*,
 * set on the way to the next chapter), the kept state is put back and Mario
 * goes back to the room the replay started in. Levels, items, badges and
 * coins won stay.
 *
 * The kept state is also written to <user>/chapter_replay_<slot>.bin, so a
 * save made during the replay and loaded later, however it is loaded (the
 * file select, Continue), goes on with it (the file's story would otherwise be
 * the chapter's from then on). The save says itself that a replay is on
 * (PORT_GSWF_CHAPTER_REPLAY: the chapter, and the file's own number, which the
 * kept state has too), so it is never another file's that is put back. The
 * kept state stays on disk after the replay's end: until the file is saved
 * again its last save is still in the chapter. A replay started over it
 * writes a newer one of the same file, under a number of its own (the file's
 * next: only its last bits are others, FILE_TURNS); while the save on the
 * card still needs the older one, both stay.
 *
 * Saves from before 0.7.1 have no such mark: whole() tells a finished file
 * that is in a chapter again from a new game of the same name by the story
 * flags it kept from its first time through. One played on past the chapter's
 * end (Continue didn't go on with the replay before 0.7.1) gets its finished
 * story back too; the card as it was is kept (<user>/Kept saves).
 *
 * Online it starts (and is left) from the Start menu's form only (lockstep:
 * every game of a session in the same frame; the settings page is one game's
 * alone), on the host's file; a game not the host's keeps the state in the
 * session's folder. A save loaded during a session doesn't go on with a
 * replay (the kept state is one computer's file).
 *
 * Recorded (port/replay.h): a save made in a chapter goes on with it, and the
 * recording ends as the chapter does: what comes back then is this file's own
 * kept story, which the replay's file doesn't have. Played back or raced, such
 * a save's chapter is on as it was there, with nothing to put back at its end.
 * A chapter board's run starts and ends its chapter itself, in the recording,
 * its playback and a race alike; the last two write nothing of the player's.
 *
 * Chapter select v2, "the Playbill" (the Lab chapters2; off, all of the
 * above is exactly as it was): a page per chapter in the Start menu with its
 * stamp card and records, two kits (this file's Mario, or the Stage kit: a
 * fixed kit per chapter from a real first playthrough, the whole pouch put
 * back at the end), a clock in game frames with splits at the chapter's
 * story beats, and the chapter's Star Pieces and Shine Sprites to find again
 * (found ones ink the card; the pouch's counts and the file's flags are put
 * back). Records: <user>/chapter_records.txt, this computer's. */
#include "port/boards.h"
#include "port/cardsave_pc.h"
#include "port/companion_menu.h"
#include "port/file_pc.h"
#include "port/practice_more.h"
#include "port/file_write.h"
#include "port/labs.h"
#include "port/lent_moves.h"
#include "port/menu_tap.h"
#include "port/pause_forms.h"
#include "port/pause_settings.h"
#include "port/file_backups.h"
#include "port/mode_lending.h"
#include "port/playbill.h"
#include "port/practice.h"
#include "port/playmodes.h"
#include "port/record_file.h"
#include "port/replay.h"
#include "port/results.h"
#include "port/modes.h"
#include "port/mods.h"
#include "port/save_files.h" /* portSaveCardImage */
#include "port/save_words.h"
#include "port/settings.h"
#include "port/shared_storage.h" /* portSharedStorageStays */
#include "port/shops_kept.h"
#include "port/statesync.h" /* portStateSyncCopyHeld */
#include "port/tr.h"
#include "port/ui_kit.h"
#include "port/walkers.h"
#include "data/item_data.h"
#include "driver/icondrv.h"
#include "driver/seqdrv.h"
#include "driver/swdrv.h"
#include "evt/evt_story.h"
#include "mario/mario_party.h"
#include "mario/mario_pouch.h"
#include "port/members.h"
#include "mario/mariost.h"
#include "pmario_sound.h"
#include "win/win_main.h"
#include <demo/DEMOPad.h>
#include <dolphin/pad.h>

#include "port/run_clock.h"
#include <SDL3/SDL_timer.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* The story's value at the end of each chapter (0: the prologue's): chapter
 * n is played from kEnd[n - 1] to kEnd[n]. */
static const s32 kEnd[PORT_CHAPTERS + 1] = {
    STORY_STG0_END_TO_STAGE_1,        STORY_STG1_END_TO_STAGE_2,     STORY_STG2_END_TO_GLITZVILLE,
    STORY_STG3_END_TO_STAGE_4,        STORY_STG4_END_OFF_TO_THE_KEYS, STORY_STG5_END_THE_TRAIN_LEAVES,
    STORY_STG6_END_ULTRA_HAMMER,      STORY_STG7_END_TO_THE_LAST_DUNGEON, STORY_STG8_END_AFTER_THE_BATTLE,
};

/* Each chapter's saved flags (GSWF), as [from, to) ranges (from the decomp's
 * GswfId names and the area sources that read and write them). The game's
 * flags come in blocks of 150 per area from 1175 (gor 1175, tik 1325, gon
 * 1475, nok 1625, hei 1775, usu 1925, gra 2075, jin 2225, tou 2375 and 2525,
 * win 2675, mri 2825, dou 2975, muj 3125, pik 3275, rsh 3425, eki 3575, hom
 * 3725, bom 3875, moo 4025, aji 4175, las 4325), but a few sit elsewhere:
 * 2374 (the Glitz Pit's arena intro) and 3874 (Goldbob's cannon approval,
 * chapter 7) are the last of the block before; Peach's interludes (chapters 1,
 * 2, 3 and 5) keep theirs in aji's block (4199-4210, 4220), Bowser's Great
 * Tree interlude (chapter 3) its planter in mri's (2883), his castle (chapter
 * 1) the Hammer Bros.' talk at 4775. 4474 is the Tattle Log's base. Rogueport's
 * (gor, tik), the Star Pieces and Shine Sprites (5530-5666) and the Trouble
 * Center's aren't cleared: the town's story is read from GSW 0, and what was
 * found stays found. */
typedef struct SwRange {
    s16 from, to;
} SwRange;
static const SwRange kFlags[PORT_CHAPTERS + 1][4] = {
    {{0, 0}},
    {{1475, 1925}, {4199, 4202}, {4220, 4221}, {4775, 4776}}, /* gon nok hei; Peach 1; Bowser's castle */
    {{2675, 2883}, {2884, 2975}, {4202, 4203}},               /* win mri; Peach 2 */
    {{2374, 2675}, {2883, 2884}, {4203, 4207}},               /* tou; Bowser at the tree; Peach 3 */
    {{1925, 2374}},                                           /* usu gra jin */
    {{2975, 3275}, {4207, 4211}},                             /* dou muj; Peach 5 */
    {{3275, 3874}},                                           /* pik rsh eki hom */
    {{3874, 4199}, {4211, 4220}, {4221, 4325}},               /* bom moo aji (not Peach's) */
    {{4325, 4474}},                                           /* las */
};
/* ... and the chapter's saved words (GSW): every word the chapter's areas
 * use (GswId in evt/evt_story.h). Chapter 4's areas keep none; the Trouble
 * Center's (1420-1474), Bowser's stages' (1221-1223, set up on entry) and
 * the Pit's stay. */
static const SwRange kWords[PORT_CHAPTERS + 1] = {
    {0, 0},
    {301, 302},   /* hei_13's can */
    {651, 669},   /* the Punies */
    {501, 581},   /* the Glitz Pit: match, rules, Yoshi egg time, ranking */
    {0, 0},       /* none */
    {721, 722},   /* Whacka */
    {821, 871},   /* the Excess Express' passengers (821-823) and leg (870) */
    {1071, 1072}, /* aji_01's locked door */
    {1121, 1125}, /* the Palace's corridor, keys, las_17's order, the Shadow Queen */
};

/* ... and the partners the story has at its start, by PartyId bit (each
 * joins in a chapter before): the chapter's scenes have no lines for the
 * others (Yoshi out at chapter 2's start: "No messages."), so those wait
 * until the replay ends. Ms. Mowz from chapter 7 (she can join earlier). */
#define PB(id) (1u << (id))
static const u8 kPartyAtStart[PORT_CHAPTERS + 1] = {
    0,
    PB(PARTNER_GOOMBELLA),
    PB(PARTNER_GOOMBELLA) | PB(PARTNER_KOOPS),
    PB(PARTNER_GOOMBELLA) | PB(PARTNER_KOOPS) | PB(PARTNER_FLURRIE),
    PB(PARTNER_GOOMBELLA) | PB(PARTNER_KOOPS) | PB(PARTNER_FLURRIE) | PB(PARTNER_YOSHI),
    PB(PARTNER_GOOMBELLA) | PB(PARTNER_KOOPS) | PB(PARTNER_FLURRIE) | PB(PARTNER_YOSHI) | PB(PARTNER_VIVIAN),
    PB(PARTNER_GOOMBELLA) | PB(PARTNER_KOOPS) | PB(PARTNER_FLURRIE) | PB(PARTNER_YOSHI) | PB(PARTNER_VIVIAN) |
        PB(PARTNER_BOBBERY),
    0xFE,
    0xFE,
};

#define SNAP_MAGIC 0x50434331u  /* "PCC1": before the Playbill (read up to v2) */
#define SNAP_MAGIC2 0x50434332u /* "PCC2" */
typedef struct Snapshot {
    u32 magic;
    s32 chapter;
    char returnMap[16];
    char playerName[20];
    s32 gsw0;
    u32 gswf[0x100];
    u8 gsw[0x800];
    u32 lswf[0x10];
    u8 lsw[0x400];
    s16 keyItems[MAX_KEY_ITEMS];
    u16 partyFlags[8];
    u16 starPowers;
    s16 maxSp;
    /* v2 (the Playbill): */
    s32 v2;          /* started with the Lab on */
    s32 kit;         /* PORT_CHAPTER_KIT_* */
    PouchData pouch; /* the whole pouch at the start (put back whole after the Stage kit) */
    /* 1.0: in the kept file after the SnapTail (an older release reads neither; a file of its has none) */
    u32 shopsMagic;
    PortShopsKept shops; /* the shops at the start (put back after the Stage kit, as the pouch) */
} Snapshot;
#define SNAP_V1_SIZE offsetof(Snapshot, v2)
#define SNAP_V2_SIZE offsetof(Snapshot, shopsMagic)
#define SNAP_SHOPS_SIZE (sizeof(Snapshot) - SNAP_V2_SIZE)
_Static_assert(offsetof(Snapshot, shopsMagic) == offsetof(Snapshot, pouch) + sizeof(PouchData) &&
                   _Alignof(PouchData) == 4,
               "the kept file's first part is as 0.7.1 wrote it");
#define SNAP_SHOPS_MAGIC 0x50434353u /* "PCCS" */

/* after the Snapshot in the kept file (0.7.1; an older release reads the Snapshot alone) */
#define SNAP_TAIL_MAGIC 0x50434354u /* "PCCT" */
typedef struct SnapTail {
    u32 magic;
    u32 file;     /* the file's own number (the save's mark has it) */
    u32 mended;   /* kept again for a save with no mark (0.7.0's): until it is saved, the card's still has none */
} SnapTail;

static Snapshot sSnap;
/* who was with Mario as it started (port/walkers.h); a save's replay went on: not known, and whoever follows him then is
   its story's (no replay starts with a follower) */
static PortWalkers sWalkers;
static const PortWalkers kNobodyKept = {-1, 0, 0, 0};
static u32 sFile; /* the number of the file whose kept state sSnap is */
static u32 sMended; /* (its SnapTail's) */
static int sStoryKept; /* sSnap has the finished story: not in the playback or a race of a save made in a chapter */
void portCoopNotice(const char* english); /* second_player_pc.c: a notice over the picture (keeps the pointer) */
static int sActive;              /* chapter being played, 0 none */
static Uint64 sStartedAt;
static int sResultCount, sResultChapter;
static unsigned long long sResultMs;
static int sStartAsked, sAbandonAsked; /* __atomic, from the page */
static int sStartFailed;               /* the last start taken: startNow couldn't keep the story */
static int sKitAsked;                  /* the kit of the start asked (v2), __atomic */

/* --- v2: the Playbill ---------------------------------------------------- */

#define SPLITS PORT_CHAPTER_SPLITS
static int sV2;           /* the replay running is a v2 one */
static int sResumed;      /* a save loaded during it: its clock isn't whole, no records */
static unsigned sFrames;  /* game frames into it */
static unsigned sSplitAt[SPLITS];
static int sSplitN;
static int sBattles, sGameOvers;
static unsigned sSplitSerial; /* each split reached */
static int sSplitDelta;       /* that split against the best run's, in frames (INT_MIN: no best yet) */
static int sSplitIndex;
static int sKit = PORT_CHAPTER_KIT_FILE; /* the next start's (the Playbill's Kit row) */
static PortChapterResult sResult2;

#include "chapter_collect.inc"

/* Each chapter's splits: the story steps (GSW 0) that end its sections, in order (the chapter's end is the last
 * time, not a split). Names as the chapter's own beats are called. */
static const struct {
    s16 story;
    const char* name;
} kSplits[PORT_CHAPTERS + 1][SPLITS] = {
    {{0, NULL}},
    {{STORY_STG1_01A_PETALBURG_1ST_TIME, "Petalburg"},
     {STORY_STG1_07_KOOPS_JOINS, "Koops joins"},
     {STORY_STG1_09_HOOKTAIL_CASTLE, "Hooktail Castle"},
     {STORY_STG1_17_FATHER_AND_SON_REUNITED, "Hooktail beaten"},
     {STORY_STG1_30_ZESS_T, "The Thousand-Year Door"}},
    {{STORY_STG2_03_THE_GREAT_TREE, "The Great Tree"},
     {STORY_STG2_09_FLURRIE_JOINS, "Flurrie joins"},
     {STORY_STG2_19_INSIDE_THE_BLUE_CELL, "The blue cell"},
     {STORY_STG2_21_03_SUPER_BOOTS, "Super Boots"},
     {STORY_STG2_25_AFTER_THE_BOSS_BATTLE, "Magnus beaten"}},
    {{STORY_STG3_06_1ST_MATCH, "The first match"},
     {STORY_STG3_20_01_SUPER_HAMMER, "Super Hammer"},
     {STORY_STG3_30_NEW_CHAMPION, "Champion"},
     {STORY_STG3_33_PEACH_THE_SECRET_WEAPON, "Grubba beaten"},
     {STORY_STG3_34_RETURN_TO_ROGUEPORT, "Back in Rogueport"}},
    {{STORY_STG4_03_SHOP_KEY, "The Shop Key"},
     {STORY_STG4_08_STEEPLE_DEMO_EXT, "Creepy Steeple"},
     {STORY_STG4_13_VIVIAN_JOINS, "Vivian joins"},
     {STORY_STG4_15_03_THE_RUBY_STAR, "The Ruby Star"},
     {STORY_STG4_33_MEET_BOBBERY, "Bobbery"}},
    {{STORY_STG5_11_DESERTED_ISLAND, "Keelhaul Key"},
     {STORY_STG5_18_01_BOBBERY_JOINS, "Bobbery joins"},
     {STORY_STG5_19_01_ENTERING_THE_GROTTO, "Pirate's Grotto"},
     {STORY_STG5_33_CORTEZ_AND_THE_TREASURE, "Cortez"},
     {STORY_STG5_43_X_NAUTS_RETREAT, "Crump beaten"}},
    {{STORY_STG6_20_END_OF_DAY_1, "The first day"},
     {STORY_STG6_27_RIVERSIDE_STATION, "Riverside Station"},
     {STORY_STG6_44_END_OF_DAY_2, "The second day"},
     {STORY_STG6_49_POSHLEY_HEIGHTS, "Poshley Heights"},
     {STORY_STG6_53_THE_REAL_GARNET_STAR, "The Garnet Star"}},
    {{STORY_STG7_01_FAHR_OUTPOST_1ST_VISIT, "Fahr Outpost"},
     {STORY_STG7_06_TO_THE_MOON, "To the moon"},
     {STORY_STG7_08_ELITE_X_NAUTS, "The X-Naut Fortress"},
     {STORY_STG7_20_LORD_CRUMP_DEFEATED, "Crump beaten"},
     {STORY_STG7_52_THE_PEDESTAL, "The pedestal"}},
    {{STORY_STG8_04_GLOOMTAIL, "Gloomtail"},
     {STORY_STG8_08_THE_NEW_PATH, "The new path"},
     {STORY_STG8_14_01_QUEENS_CHAMBER, "The Queen's chamber"},
     {STORY_STG8_15_GRODUS, "Grodus"},
     {STORY_STG8_16_SHADOW_QUEEN, "The Shadow Queen"}},
};

/* The Stage kit: what a first playthrough has at each chapter's start (the full run's checkpoints: level, HP and
 * FP; the boots, hammer and curses the story has given by then; Star Powers one per Crystal Star). BP is what the
 * level-ups left after HP and FP. Partners at Normal rank through chapter 3, Super after. */
static const struct {
    s8 level, hp, fp, bp;
    s8 boots, hammer; /* 1 normal, 2 Super, 3 Ultra */
    u8 curses;        /* bit 0 Plane, 1 Paper, 2 Tube, 3 Boat */
    s8 rank;
    s16 coins;
    s16 items[6];
    s16 badges[3];
    s16 parMinutes; /* the encore stamp: under this on the Stage kit (the full run's own time for the chapter,
                       rounded up to 5 minutes; chapters 6-8, which the run's chain doesn't cover whole yet: guesses) */
} kKit[PORT_CHAPTERS + 1] = {
    {0},
    {1, 10, 5, 3, 1, 1, 0x1, 0, 100, {ITEM_MUSHROOM, ITEM_MUSHROOM, ITEM_FIRE_FLOWER}, {0}, 80},
    {6, 15, 10, 12, 1, 1, 0x3, 0, 100, {ITEM_MUSHROOM, ITEM_MUSHROOM, ITEM_HONEY_SYRUP, ITEM_FIRE_FLOWER},
     {ITEM_POWER_SMASH}, 130},
    {9, 20, 15, 15, 2, 1, 0x3, 0, 100,
     {ITEM_SUPER_SHROOM, ITEM_MUSHROOM, ITEM_MUSHROOM, ITEM_HONEY_SYRUP, ITEM_FIRE_FLOWER},
     {ITEM_POWER_SMASH, ITEM_MULTIBOUNCE}, 95},
    {10, 25, 20, 12, 2, 2, 0x3, 1, 100,
     {ITEM_SUPER_SHROOM, ITEM_SUPER_SHROOM, ITEM_MUSHROOM, ITEM_HONEY_SYRUP, ITEM_FIRE_FLOWER},
     {ITEM_POWER_SMASH, ITEM_MULTIBOUNCE}, 100},
    {12, 30, 25, 12, 2, 2, 0x7, 1, 100,
     {ITEM_SUPER_SHROOM, ITEM_SUPER_SHROOM, ITEM_MAPLE_SYRUP, ITEM_HONEY_SYRUP, ITEM_FIRE_FLOWER},
     {ITEM_POWER_SMASH, ITEM_MULTIBOUNCE, ITEM_POWER_JUMP}, 85},
    {14, 30, 25, 18, 2, 2, 0xF, 1, 100,
     {ITEM_SUPER_SHROOM, ITEM_SUPER_SHROOM, ITEM_MAPLE_SYRUP, ITEM_MAPLE_SYRUP, ITEM_FIRE_FLOWER},
     {ITEM_POWER_SMASH, ITEM_MULTIBOUNCE, ITEM_POWER_JUMP}, 90},
    {20, 35, 30, 30, 3, 3, 0xF, 1, 100,
     {ITEM_ULTRA_SHROOM, ITEM_SUPER_SHROOM, ITEM_SUPER_SHROOM, ITEM_MAPLE_SYRUP, ITEM_JAMMIN_JELLY},
     {ITEM_POWER_SMASH, ITEM_MULTIBOUNCE, ITEM_POWER_JUMP}, 75},
    {24, 50, 45, 24, 3, 3, 0xF, 1, 100,
     {ITEM_ULTRA_SHROOM, ITEM_ULTRA_SHROOM, ITEM_LIFE_SHROOM, ITEM_JAMMIN_JELLY, ITEM_MAPLE_SYRUP},
     {ITEM_POWER_SMASH, ITEM_MULTIBOUNCE, ITEM_POWER_JUMP}, 60},
};
static const s16 kCurseItems[4] = {ITEM_PLANE_CURSE, ITEM_PAPER_CURSE, ITEM_TUBE_CURSE, ITEM_BOAT_CURSE};

/* --- records (<user>/chapter_records.txt: this computer's) --- */
typedef struct Record {
    unsigned best;            /* frames, 0 none */
    unsigned splits[SPLITS];  /* the best run's */
    int pieces, shines;       /* the most found in one replay */
    int clears;
    int fewestBattles;        /* -1 none */
} Record;
static Record sRec[PORT_CHAPTERS + 1][PORT_CHAPTER_KITS];
static unsigned sStamps[PORT_CHAPTERS + 1];
static int sRecLoaded;

static void recPath(char* out, size_t size) {
    snprintf(out, size, "%s/chapter_records.txt", portSettingsUserPath());
}

/* the file's line of a chapter and kit, r, joined to what a run made here while the file couldn't be read */
static void recJoin(Record* to, const Record* r) {
    if (r->best != 0 && (to->best == 0 || r->best < to->best)) {
        to->best = r->best;
        memcpy(to->splits, r->splits, sizeof(to->splits));
    }
    to->pieces = r->pieces > to->pieces ? r->pieces : to->pieces;
    to->shines = r->shines > to->shines ? r->shines : to->shines;
    to->clears += r->clears;
    if (r->fewestBattles >= 0 && (to->fewestBattles < 0 || r->fewestBattles < to->fewestBattles)) {
        to->fewestBattles = r->fewestBattles;
    }
}

static void recLoad(void) {
    static int sBegun;
    char path[1024], line[256];
    FILE* f;
    int c, k;
    if (sRecLoaded) {
        return;
    }
    sRecLoaded = 1;
    for (c = 0; c <= PORT_CHAPTERS && !sBegun; c++) {
        for (k = 0; k < PORT_CHAPTER_KITS; k++) {
            sRec[c][k].fewestBattles = -1;
        }
    }
    sBegun = 1;
    recPath(path, sizeof(path));
    f = portKeptOpen(path, "r", &sRecLoaded);
    if (f == NULL) {
        return;
    }
    /* "record CHAPTER KIT BEST S1 S2 S3 S4 S5 PIECES SHINES CLEARS FEWEST" and "stamps CHAPTER MASK" */
    while (fgets(line, sizeof(line), f) != NULL) {
        Record r;
        unsigned mask;
        if (sscanf(line, "record %d %d %u %u %u %u %u %u %d %d %d %d", &c, &k, &r.best, &r.splits[0], &r.splits[1],
                   &r.splits[2], &r.splits[3], &r.splits[4], &r.pieces, &r.shines, &r.clears, &r.fewestBattles) == 12 &&
            c >= 1 && c <= PORT_CHAPTERS && k >= 0 && k < PORT_CHAPTER_KITS) {
            recJoin(&sRec[c][k], &r);
        } else if (sscanf(line, "stamps %d %u", &c, &mask) == 2 && c >= 1 && c <= PORT_CHAPTERS) {
            sStamps[c] |= mask & ((1u << PORT_CHAPTER_STAMPS) - 1);
        }
    }
    fclose(f);
}

static void recSave(void) {
    char path[1024];
    FILE* f;
    int c, k;
    if (portReplayApart()) {
        return; /* (watched or raced: a run of someone's, not this player's) */
    }
    recLoad();
    recPath(path, sizeof(path));
    f = sRecLoaded ? portFileWriteOpen(path, "w") : NULL; /* (never over records not read yet) */
    if (f == NULL) {
        portRecordOwedDevice(recSave);
        return;
    }
    fprintf(f, "# Chapter select's records (Paper Cut): best times in game frames (60 a second)\n");
    for (c = 1; c <= PORT_CHAPTERS; c++) {
        for (k = 0; k < PORT_CHAPTER_KITS; k++) {
            const Record* r = &sRec[c][k];
            if (r->clears > 0 || r->pieces > 0 || r->shines > 0) {
                fprintf(f, "record %d %d %u %u %u %u %u %u %d %d %d %d\n", c, k, r->best, r->splits[0], r->splits[1],
                        r->splits[2], r->splits[3], r->splits[4], r->pieces, r->shines, r->clears, r->fewestBattles);
            }
        }
        if (sStamps[c] != 0) {
            fprintf(f, "stamps %d %u\n", c, sStamps[c]);
        }
    }
    if (!portFileWriteClose(f, path)) {
        portRecordOwedDevice(recSave);
    }
}

static int countOf(const s16* list) {
    int n = 0;
    while (list[n] >= 0) {
        n++;
    }
    return n;
}

static int foundOf(const s16* list) {
    int n = 0, i;
    for (i = 0; list[i] >= 0; i++) {
        n += swGet(list[i]) != 0;
    }
    return n;
}

static void clearList(const s16* list) {
    int i;
    for (i = 0; list[i] >= 0; i++) {
        swClear(list[i]);
    }
}

void portChapterClock(unsigned frames, char* out, size_t size) {
    const unsigned cs = frames % 60u * 100u / 60u, s = frames / 60u;
    snprintf(out, size, "%u:%02u:%02u.%02u", s / 3600u, s / 60u % 60u, s % 60u, cs);
}

int portChapterV2(void) {
    return portLabOn("chapters2");
}

int portChapterKit(void) {
    return sActive && sV2 ? sSnap.kit : sKit;
}

void portChapterSetKit(int kit) {
    sKit = kit == PORT_CHAPTER_KIT_STAGE ? PORT_CHAPTER_KIT_STAGE : PORT_CHAPTER_KIT_FILE;
}

int portChapterV2Active(int* kit, unsigned* frames) {
    if (!sActive || !sV2) {
        return 0;
    }
    *kit = sSnap.kit;
    *frames = sFrames;
    return 1;
}

unsigned portChapterSplitSerial(int* index, int* delta) {
    *index = sSplitIndex;
    *delta = sSplitDelta;
    return sSplitSerial;
}

const char* portChapterSplitName(int chapter, int i) {
    return chapter >= 1 && chapter <= PORT_CHAPTERS && i >= 0 && i < SPLITS ? kSplits[chapter][i].name : NULL;
}

unsigned portChapterStamps(int chapter) {
    recLoad();
    return chapter >= 1 && chapter <= PORT_CHAPTERS ? sStamps[chapter] : 0;
}

unsigned portChapterBest(int chapter, int kit) {
    recLoad();
    return chapter >= 1 && chapter <= PORT_CHAPTERS && kit >= 0 && kit < PORT_CHAPTER_KITS ? sRec[chapter][kit].best
                                                                                           : 0;
}

const PortChapterResult* portChapterResult(void) {
    return &sResult2;
}

/* --- the Stage kit on the pouch --- */

static int hasKey(const PouchData* p, s16 item) {
    int i;
    for (i = 0; i < MAX_KEY_ITEMS; i++) {
        if (p->keyItems[i] == item) {
            return 1;
        }
    }
    return 0;
}

static void dropKey(PouchData* p, s16 item) {
    int i, j;
    for (i = 0; i < MAX_KEY_ITEMS; i++) {
        if (p->keyItems[i] == item) {
            for (j = i; j + 1 < MAX_KEY_ITEMS; j++) {
                p->keyItems[j] = p->keyItems[j + 1];
            }
            p->keyItems[MAX_KEY_ITEMS - 1] = 0;
            i--;
        }
    }
}

static void addKey(PouchData* p, s16 item) {
    int i;
    if (hasKey(p, item)) {
        return;
    }
    for (i = 0; i < MAX_KEY_ITEMS; i++) {
        if (p->keyItems[i] == 0) {
            p->keyItems[i] = item;
            return;
        }
    }
}

static void stageKit(int chapter) {
    PouchData* p = pouchGetPtr();
    int i;
    /* the boots, hammer and curses the story had given by then (the rest of the key items stay: the story's
       own come and go with the chapter's flags) */
    dropKey(p, ITEM_SUPER_BOOTS);
    dropKey(p, ITEM_ULTRA_BOOTS);
    dropKey(p, ITEM_SUPER_HAMMER);
    dropKey(p, ITEM_ULTRA_HAMMER);
    addKey(p, ITEM_BOOTS);
    addKey(p, ITEM_HAMMER);
    if (kKit[chapter].boots >= 2) {
        addKey(p, ITEM_SUPER_BOOTS);
    }
    if (kKit[chapter].boots >= 3) {
        addKey(p, ITEM_ULTRA_BOOTS);
    }
    if (kKit[chapter].hammer >= 2) {
        addKey(p, ITEM_SUPER_HAMMER);
    }
    if (kKit[chapter].hammer >= 3) {
        addKey(p, ITEM_ULTRA_HAMMER);
    }
    for (i = 0; i < 4; i++) {
        if (kKit[chapter].curses & (1u << i)) {
            addKey(p, kCurseItems[i]);
        } else {
            dropKey(p, kCurseItems[i]);
        }
    }
    p->jumpLevel = kKit[chapter].boots;
    p->hammerLevel = kKit[chapter].hammer;
    /* Mario: level, HP, FP, BP; Star Powers one per Crystal Star before the chapter */
    p->level = kKit[chapter].level;
    p->baseMaxHP = kKit[chapter].hp;
    p->baseMaxFP = kKit[chapter].fp;
    p->maximumBP = kKit[chapter].bp;
    p->starPoints = 0;
    p->coins = kKit[chapter].coins;
    p->starPowersObtained = (u16)((1u << chapter) - 1u);
    p->maximumSP = (s16)(chapter * 100);
    p->currentSP = 0;
    p->rank = 0;
    /* items and badges: the kit's alone */
    memset(p->heldItems, 0, sizeof(p->heldItems));
    memset(p->badges, 0, sizeof(p->badges));
    memset(p->equippedBadges, 0, sizeof(p->equippedBadges));
    for (i = 0; i < 6 && kKit[chapter].items[i] != 0; i++) {
        pouchGetItem((ItemType)kKit[chapter].items[i]);
    }
    for (i = 0; i < 3 && kKit[chapter].badges[i] != 0; i++) {
        pouchGetItem((ItemType)kKit[chapter].badges[i]);
        pouchEquipBadgeID(kKit[chapter].badges[i]);
    }
    pouchReviseMarioParam();
    p->currentHP = p->maximumHP;
    p->currentFP = p->maximumFP;
    /* partners: the kit's rank, full HP, none Legend (every word of it is the file's again at the end: putBack) */
    for (i = PARTNER_GOOMBELLA; i <= PARTNER_MSMOWZ; i++) {
        p->partyData[i].HPLevel = p->partyData[i].attackLevel = p->partyData[i].techLevel = kKit[chapter].rank;
    }
    portMembersAllAtRank(kKit[chapter].rank); /* (the linked games' and Luigi's friends too: their ranks are words) */
    pouchRevisePartyParam();
    for (i = PARTNER_GOOMBELLA; i <= PARTNER_MSMOWZ; i++) {
        p->partyData[i].currentHP = p->partyData[i].maximumHP;
    }
}

int portChapterStageKitFor(int chapter) {
    if (chapter < 1) {
        chapter = 1;
    }
    if (chapter > PORT_CHAPTERS) {
        chapter = PORT_CHAPTERS;
    }
    stageKit(chapter);
    return kKit[chapter].level;
}

/* --- v1's state kept and put back --- */

static void snapPath(char* out, size_t size, int slot) {
    snprintf(out, size, "%s/chapter_replay_%d.bin", portSettingsUserPath(), slot);
}

static int slotNow(void) {
    return gp != NULL && gp->lastSlot >= 0 && gp->lastSlot <= 3 ? (int)gp->lastSlot : 3;
}

/* (another file's kept state found in the slot's place: put aside here, one a slot) */
static void asidePath(char* out, size_t size, int slot) {
    snprintf(out, size, "%s/chapter_replay_%d.other.bin", portSettingsUserPath(), slot);
}

/* (the new one, whole, until the other file's is aside: read too, a crash between the two leaves it here) */
static void newPath(char* out, size_t size, int slot) {
    snprintf(out, size, "%s/chapter_replay_%d.new.bin", portSettingsUserPath(), slot);
}

/* where a slot's kept states can be, in the order they are looked for */
#define PLACES 3
static void placePath(char* out, size_t size, int slot, int k) {
    (k == 0 ? snapPath : k == 1 ? newPath : asidePath)(out, size, slot);
}

/* --- the save's own mark --- */

#define MARK_CHAPTER PORT_GSWF_CHAPTER_REPLAY_FIRST /* 4 bits */
#define MARK_STAGE (MARK_CHAPTER + 4)               /* on the Stage kit */
#define MARK_V2 (MARK_CHAPTER + 5)                  /* a Playbill replay */
#define MARK_FILE (MARK_CHAPTER + 6)                /* the file's own number, from its first replay on */
#define MARK_FILE_BITS 27
_Static_assert(MARK_FILE + MARK_FILE_BITS - 1 == PORT_GSWF_CHAPTER_REPLAY_LAST, "the mark fills its flags");

static u32 bitsGet(int at, int n) {
    u32 v = 0;
    int i;
    for (i = 0; i < n; i++) {
        v |= (u32)(swGet(at + i) != 0) << i;
    }
    return v;
}

static void bitsSet(int at, int n, u32 v) {
    int i;
    for (i = 0; i < n; i++) {
        if ((v >> i) & 1u) {
            swSet(at + i);
        } else {
            swClear(at + i);
        }
    }
}

/* chapter 0: no replay on; the file keeps its number */
static void mark(int chapter) {
    bitsSet(MARK_CHAPTER, 4, (u32)chapter);
    bitsSet(MARK_STAGE, 1, chapter != 0 && sSnap.kit == PORT_CHAPTER_KIT_STAGE);
    bitsSet(MARK_V2, 1, chapter != 0 && sV2);
    bitsSet(MARK_FILE, MARK_FILE_BITS, sFile);
}

static u32 newFileNumber(void) {
    const u32 v = (u32)((Uint64)time(NULL) * 2654435761u ^ SDL_GetPerformanceCounter()) & ((1u << MARK_FILE_BITS) - 1);
    return v != 0 ? v : 1;
}

static int sSnapsHeld; /* the kept states there that couldn't be read since it was last 0 */
/* the loaded file's may be there, and another program holds it: asked for again. The chapter its save is in, -1: 0.7.0's,
 * which doesn't say. Or it is there, 0.7.0's, and couldn't be kept again (sNotKept: a full disk) */
static int sSnapWaits;
static int sNotKept, sCardKept; /* (sCardKept: the card as it was is in Kept saves, for this load) */

/* a kept state read from path: 1 when it is one; *file its file's number (0: from before 0.7.1), *mended SnapTail's;
 * -1: there, and another program holds it */
static int readSnap(const char* path, Snapshot* s, u32* file, u32* mended) {
    SnapTail tail;
    size_t got;
    int read;
    FILE* f = portKeptOpen(path, "rb", &read);
    *file = *mended = 0;
    if (f == NULL) {
        sSnapsHeld += !read;
        return read ? 0 : -1;
    }
    memset(s, 0, sizeof(*s));
    got = fread(s, 1, SNAP_V2_SIZE, f);
    if (got == SNAP_V2_SIZE && fread(&tail, sizeof(tail), 1, f) == 1 && tail.magic == SNAP_TAIL_MAGIC) {
        *file = tail.file;
        *mended = tail.mended;
        if (fread(&s->shopsMagic, SNAP_SHOPS_SIZE, 1, f) != 1) {
            s->shopsMagic = 0; /* (0.7.1's: the shops weren't kept, and stay as they are) */
        }
    }
    fclose(f);
    if (!((s->magic == SNAP_MAGIC2 && got == SNAP_V2_SIZE) || (s->magic == SNAP_MAGIC && got >= SNAP_V1_SIZE)) ||
        s->chapter < 1 || s->chapter > PORT_CHAPTERS) {
        return 0;
    }
    if (s->magic == SNAP_MAGIC) {
        memset((char*)s + SNAP_V1_SIZE, 0, sizeof(*s) - SNAP_V1_SIZE); /* (a v1 file: no v2 part) */
    }
    s->returnMap[sizeof(s->returnMap) - 1] = '\0'; /* (a damaged file's map name ends here, not past it) */
    return 1;
}

/* bitsGet of a save's GameCube image (GlobalWork's gswf) */
static u32 imageBits(const u8* image, int at, int n) {
    u32 v = 0;
    int i;
    for (i = 0; i < n; i++) {
        const int f = at + i;
        v |= (u32)((image[8 + 0x178 + f / 32 * 4 + 3 - f % 32 / 8] >> (f % 8)) & 1) << i;
    }
    return v;
}

/* 1 while a save on the card was made in a replay of the file with this number: loaded, it goes on with the kept state
 * that has it, whatever was played since and never saved */
static int cardNeeds(u32 file) {
    static u8 image[PORT_CARD_SLOT_SIZE];
    int i;
    for (i = 0; i < 4; i++) {
        const int there = portSaveCardImage(i, image);
        if (there < 0 || (there > 0 && imageBits(image, MARK_CHAPTER, 4) != 0 &&
                          imageBits(image, MARK_FILE, MARK_FILE_BITS) == file)) {
            return 1; /* (a card that can't be read: maybe) */
        }
    }
    return 0;
}

/* the file's own number again, but for its last bits: the same file's, kept another time. A save whose very own kept
 * state is gone (an old backup put back) still finds the nearest later one. Another number at every start: the same file
 * on two devices has a kept state on each, and the other device's older one is not to be taken for this one (a few on,
 * not always one: a replay never saved there may have had the next) */
#define FILE_TURNS 127u
#define FILE_LATER (FILE_TURNS / 2 + 1) /* so many turns on at most is later: the others were kept before */

static u32 nextFileNumber(u32 file) {
    int i;
    for (i = 0; i < 8 && (i == 0 || file == 0 || cardNeeds(file)); i++) {
        file = (file & ~FILE_TURNS) | ((file + 1 + (i == 0 ? newFileNumber() >> 9 & 3 : 0)) & FILE_TURNS);
    }
    return file != 0 ? file : 1;
}

/* the state in the slot's place is this same file's, of a replay that no save on the card is in: a new one goes over it */
static int snapDone(void) {
    static Snapshot was;
    char path[1024];
    u32 file, mended;
    snapPath(path, sizeof(path), slotNow());
    return readSnap(path, &was, &file, &mended) > 0 && file != 0 && ((file ^ sFile) & ~FILE_TURNS) == 0 && !cardNeeds(file);
}

/* 1: written whole (else the replay doesn't start: a save made during it couldn't come back). own: the state in the
 * slot's place is known to be this file's (0.7.0's, which has no number to tell it by): written over */
static int writeSnap(int own) {
    static Snapshot was;
    char path[1024], aside[1024], fresh[1024];
    const SnapTail tail = {SNAP_TAIL_MAGIC, sFile, sMended};
    FILE* f;
    u32 file, mended;
    int ok, other, had;
    snapPath(path, sizeof(path), slotNow());
    newPath(fresh, sizeof(fresh), slotNow());
    asidePath(aside, sizeof(aside), slotNow());
    /* another file's (a save warp plays as file 4 whatever file 4 is): its own save may still need it */
    had = own ? 0 : readSnap(path, &was, &file, &mended);
    other = had > 0 && file != sFile;
    if (other && file != 0 && !cardNeeds(file)) {
        had = readSnap(aside, &was, &file, &mended);
        if (had > 0 && cardNeeds(file)) {
            other = 0; /* (one of a replay never saved, and the one aside is a save's: that one stays) */
        }
    }
    if (had < 0) {
        return 0; /* (there, and another program holds it: whose it is can't be told) */
    }
    f = portFileWriteOpen(other ? fresh : path, "wb");
    if (f == NULL) {
        return 0;
    }
    ok = fwrite(&sSnap, SNAP_V2_SIZE, 1, f) == 1 && fwrite(&tail, sizeof(tail), 1, f) == 1 &&
         fwrite(&sSnap.shopsMagic, SNAP_SHOPS_SIZE, 1, f) == 1;
    ok = portFileWriteClose(f, other ? fresh : path) && ok;
    if (!ok || !other) {
        return ok; /* (not written: what was in the slot's place is there still) */
    }
    /* only now, with the new one on the disk, the other's put aside */
    if (portRename(path, aside) != 0) {
        portRemove(fresh);
        return 0;
    }
    if (portRename(fresh, path) != 0) {
        portRename(aside, path);
        portRemove(fresh);
        return 0;
    }
    return 1;
}

typedef struct Sought {
    Snapshot* s;
    u32 file, turns; /* (turns: how much later the nearest was kept) */
    char nearest[1024];
} Sought;

static int soughtIs(void* me, const char* path) {
    Sought* k = me;
    u32 of, mended;
    if (readSnap(path, k->s, &of, &mended) <= 0) {
        return 0;
    }
    if (of != 0 && ((of ^ k->file) & ~FILE_TURNS) == 0 && ((of - k->file) & FILE_TURNS) < k->turns) {
        k->turns = (of - k->file) & FILE_TURNS;
        snprintf(k->nearest, sizeof(k->nearest), "%s", path);
    }
    return of == k->file;
}

/* the kept state of the file with this number: its slot's first, then the others' (the same save loaded as another
   file, a save warp's), then those in Save files (2: an older release, gone back to, put a save in a slot and left its
   kept state there). Without it, the same file's kept the soonest after: its story is whole in each. Never one kept
   before: what was played between the two would be gone (another device's, where the file was replayed before) */
static int findSnap(u32 file, Snapshot* s) {
    Sought k = {s, file, FILE_LATER, ""};
    u32 of, mended;
    int i, n;
    for (i = 0; i < 4; i++) {
        for (n = 0; n < PLACES; n++) {
            char path[1024];
            placePath(path, sizeof(path), (slotNow() + i) & 3, n);
            if (soughtIs(&k, path)) {
                return 1;
            }
        }
    }
    if (portSaveKeptRecords("chapter_replay.bin", soughtIs, &k) ||
        portSaveKeptRecords("chapter_replay.other.bin", soughtIs, &k)) {
        return 2;
    }
    if (k.turns < FILE_LATER && readSnap(k.nearest, s, &of, &mended) > 0) {
        printf("[chapters] the story kept for this very save isn't here: the same file's, kept later\n");
        return 2;
    }
    return 0;
}

int portChapterSelectUnlocked(void) {
    return gp != NULL && swStoryPeek() >= STORY_STG9_02_RETURN_TO_ROGUEPORT;
}

int portChapterActive(void) {
    /* (one whose kept story can't be read yet is a replay all the same: no mode starts, nothing is paid into the file) */
    const int on = __atomic_load_n(&sActive, __ATOMIC_SEQ_CST), waits = __atomic_load_n(&sSnapWaits, __ATOMIC_SEQ_CST);
    return on != 0 || waits < 0 ? on : waits;
}

unsigned long long portChapterElapsed(void) {
    if (sActive && sV2) {
        return (unsigned long long)sFrames * 1000ull / 60ull; /* (v2: game frames, as the records count) */
    }
    return sActive ? portRunClockMs() - sStartedAt : 0;
}

int portChapterLastResult(int* chapter, unsigned long long* ms) {
    *chapter = sResultChapter;
    *ms = sResultMs;
    return sResultCount;
}

/* a leaderboard run of this chapter (board_run_aurora.c): recorded, or in the run's playback or race */
static int boardsOwn(int chapter) {
    const int state = portBoardRunState();
    return (state == PORT_BOARD_RUN_ARMED || state == PORT_BOARD_RUN_RUNNING) &&
           portBoardChapter(portBoardRunBoard()) == chapter;
}

int portChapterStartFailed(void) {
    return __atomic_load_n(&sStartFailed, __ATOMIC_SEQ_CST);
}

int portChapterStart(int chapter, const char** why) {
    if (chapter < 1 || chapter > PORT_CHAPTERS) {
        *why = "No such chapter.";
        return 0;
    }
    if ((portReplayActive() || portReplayApart()) && !boardsOwn(chapter)) {
        /* a start is no input: a playback would never go (online the Start menu's form starts it in every
         * game in the same frame; the settings page doesn't offer it then). A board's run starts it itself, on the
         * same frame in each */
        *why = "Not during a replay.";
        return 0;
    }
    if (seqGetSeq() != SEQ_GAME || gp == NULL || gp->inBattle) {
        *why = "Start it in the field, with a file loaded.";
        return 0;
    }
    if (portStateSyncOn()) {
        /* (in a room where each plays their own game the start's cleared flags, partners and items went out as changes,
           and were taken out of a friend's finished file) */
        *why = "Not during online play.";
        return 0;
    }
    if (portChapterActive()) {
        *why = "A chapter is being played again already.";
        return 0;
    }
    if (!portChapterSelectUnlocked()) {
        *why = "Chapter select opens once this file has finished the game.";
        return 0;
    }
    if (portPitCoopActive() || (portModeStatus()->mode != PORT_MODE_NONE && !portModeStatus()->finished)) {
        *why = "Not while another mode runs.";
        return 0;
    }
    {
        /* every mode start's own check: a roguelike's floor, a level, a visit lend a Mario, a pouch or a map that
           isn't the file's, and what the start keeps is what the file gets back at the end */
        const char* refusal = portModeStartRefusal();
        if (refusal != NULL) {
            *why = refusal;
            return 0;
        }
    }
    __atomic_store_n(&sKitAsked, sKit, __ATOMIC_SEQ_CST);
    __atomic_store_n(&sStartFailed, 0, __ATOMIC_SEQ_CST);
    __atomic_store_n(&sStartAsked, chapter, __ATOMIC_SEQ_CST);
    return 1;
}

void portChapterAbandon(void) {
    __atomic_store_n(&sAbandonAsked, 1, __ATOMIC_SEQ_CST);
}

static void keep(int chapter) {
    const PouchData* p = pouchGetPtr();
    int i;
    memset(&sSnap, 0, sizeof(sSnap));
    sSnap.magic = SNAP_MAGIC2;
    sSnap.chapter = chapter;
    snprintf(sSnap.returnMap, sizeof(sSnap.returnMap), "%s", gp->currentMapName);
    memcpy(sSnap.playerName, gp->playerName, sizeof(sSnap.playerName) < sizeof(gp->playerName)
                                                  ? sizeof(sSnap.playerName)
                                                  : sizeof(gp->playerName));
    sSnap.gsw0 = gp->gsw0;
    memcpy(sSnap.gswf, gp->gswf, sizeof(sSnap.gswf));
    memcpy(sSnap.gsw, gp->gsw, sizeof(sSnap.gsw));
    memcpy(sSnap.lswf, gp->lswf, sizeof(sSnap.lswf));
    memcpy(sSnap.lsw, gp->lsw, sizeof(sSnap.lsw));
    memcpy(sSnap.keyItems, p->keyItems, sizeof(sSnap.keyItems));
    for (i = 0; i < 8; i++) {
        sSnap.partyFlags[i] = p->partyData[i].flags;
    }
    sSnap.starPowers = p->starPowersObtained;
    sSnap.maxSp = p->maximumSP;
    sSnap.pouch = *p;
    sSnap.shopsMagic = SNAP_SHOPS_MAGIC;
    portShopsKeep(&sSnap.shops);
}

/* Star Pieces (GSWF 5567-5666) and Shine Sprites (5525-5566) found since the start: the flags
   set now that weren't then (the start cleared the chapter's own in a Playbill replay) */
static int foundSince(int from, int to, const s16* cleared) {
    int f, i, n = 0;
    for (f = from; f <= to; f++) {
        int then = (sSnap.gswf[f / 32] >> (f % 32)) & 1;
        for (i = 0; sV2 && cleared[i] >= 0; i++) {
            then &= cleared[i] != f;
        }
        n += swGet(f) != 0 && !then;
    }
    return n;
}

static s16 countAfter(int now, int found, int kept) {
    const int n = now - found;
    return (s16)(n < 0 ? 0 : n > kept ? kept : n);
}

/* --- what stays with Mario when a chapter was played again as himself --- */

/* The saved words and flags that say something of what he keeps (his bag, his partners' ranks and HP, what he paid for
 * or was given once): as they are now, not as the replay found them, or the thing stays and the word for it goes: a
 * Legend rank paid with Shine Sprites that stay spent, a combined badge that is made of nothing, a prize given twice.
 * Not here, so put back with the story: the areas' own (KEELHAUL, TWILIGHT_PIPE, PALACE_PIPE, PIT_KEPT,
 * EXPRESS_MYSTERY's ride), what goes with words, key items or partners that are put back too (TROUBLES_MORE, RUN_RULES,
 * OPEN), the Archipelago slot's (AP_*, PCAP*: a key item received in the replay goes, so it must be sent again) and the
 * file's own marks (HARDCORE, LOAD_MODES, CHAPTER_REPLAY). A new range in save_words.h for a thing he keeps: here too. */
#define STAY(kind, name) {PORT_##kind##_##name##_FIRST, PORT_##kind##_##name##_LAST}
static const SwRange kWordsStay[] = {
    {32, 33}, {35, 36}, /* (the game's: the Power Bounce record's two bytes; from, to) */
};
static const struct {
    s16 first, last;
} kPortWordsStay[] = {
    STAY(GSW, PLAYER_TROUBLE), STAY(GSW, WRAPPED),       STAY(GSW, LUIGI_CHALLENGE), STAY(GSW, LOOK_HP),
    STAY(GSW, LOOK_HP_POUCH),  STAY(GSW, LOOK_HP_MAX),   STAY(GSW, SIDE_JOBS),       STAY(GSW, BADGE_BUILDER),
    STAY(GSW, PM64),           STAY(GSW, MEMBERS),       STAY(GSW, ALONE),           STAY(GSW, PM64_BOSSES),
    STAY(GSW, PM64_HAVEN),     STAY(GSW, PM64_GIFT),     STAY(GSW, B2_ADVENTURE),    STAY(GSW, PM64_DOJO),
    STAY(GSW, LUIGI_PARTNERS), STAY(GSW, SPM_BOSSES),    STAY(GSW, SS_BOSSES),
    STAY(GSW, FILE_PAY),
}, kPortFlagsStay[] = {
    STAY(GSWF, CLUE_NOTEBOOK),  STAY(GSWF, SHARED_BOX),      STAY(GSWF, B2_ADVENTURE),  STAY(GSWF, MEMBER_JOINED),
    STAY(GSWF, PIXL_JOIN_SEEN), STAY(GSWF, MEMBER_RANK),     STAY(GSWF, SUPER_BLOCKS),  STAY(GSWF, ULTRA_STONE),
    STAY(GSWF, RANK_MEND),      STAY(GSWF, MOVE_ITEMS),      STAY(GSWF, FLIP_SECRETS),  STAY(GSWF, LUIGI_PARTNERS),
    STAY(GSWF, SIDE_JOBS),      STAY(GSWF, WHO_NAMES_MORE),  STAY(GSWF, PLACE_BANNERS), STAY(GSWF, FIELD_TRIALS),
    STAY(GSWF, LOOK_HP_LUIGI),  STAY(GSWF, PIXL_GATES),      STAY(GSWF, WHO_NAMES),     STAY(GSWF, POSTGAME),
    STAY(GSWF, PLAYER_TROUBLE), STAY(GSWF, LEGEND),          STAY(GSWF, EXPRESS_MYSTERY), STAY(GSWF, SPM_REMATCH),
    STAY(GSWF, SS_THINGS),      STAY(GSWF, THESIS_GIVEN),    STAY(GSWF, RAID_WEEK),       STAY(GSWF, PLAYBILL_GIFTS),
};
#undef STAY
/* the game's own logs: the Recipes and Badges pages (64 on, GSWF_RECIPE_LOG_UNLOCKED to the badges' last) and the
 * Tattle Log. Known then or now: known */
static const SwRange kFlagsLearned[] = {{64, 233}, {4474, 4775}};

/* Ms. Mowz's place held by another (members_pc.c's GSW_STANDIN and what the place wears): with her joined flag, which
 * is put back (she waits outside the chapters before the seventh, and another took her place meanwhile) */
#define STANDIN_WORD (PORT_GSW_PM64_FIRST + 8)
#define STANDIN_BIT 0x80
#define MOWZ_WORN (PORT_GSW_PM64_FIRST + 1 + PARTNER_MSMOWZ - 1)

static void flagTo(int f, int on) {
    if (on) {
        swSet(f);
    } else {
        swClear(f);
    }
}

/* after the file's words and flags are put back: those that stay, from now's (words, flags) */
static void staysWithMario(const u8* words, const u32* flags) {
    size_t i;
    int k;
    for (i = 0; i < SDL_arraysize(kWordsStay); i++) {
        for (k = kWordsStay[i].from; k < kWordsStay[i].to; k++) {
            gp->gsw[k] = words[k];
        }
    }
    for (i = 0; i < SDL_arraysize(kPortWordsStay); i++) {
        for (k = kPortWordsStay[i].first; k <= kPortWordsStay[i].last; k++) {
            gp->gsw[k] = words[k];
        }
    }
    if ((words[STANDIN_WORD] ^ sSnap.gsw[STANDIN_WORD]) & STANDIN_BIT) {
        gp->gsw[STANDIN_WORD] ^= STANDIN_BIT;
        gp->gsw[MOWZ_WORN] = sSnap.gsw[MOWZ_WORN];
    }
    for (i = 0; i < SDL_arraysize(kPortFlagsStay); i++) {
        for (k = kPortFlagsStay[i].first; k <= kPortFlagsStay[i].last; k++) {
            flagTo(k, (flags[k / 32] >> (k % 32)) & 1);
        }
    }
    for (i = 0; i < SDL_arraysize(kFlagsLearned); i++) {
        for (k = kFlagsLearned[i].from; k < kFlagsLearned[i].to; k++) {
            if ((flags[k / 32] >> (k % 32)) & 1) {
                swSet(k);
            }
        }
    }
}

static void putBack(void) {
    static u8 words[sizeof(gp->gsw)];
    static u32 flags[SDL_arraysize(gp->gswf)];
    PouchData* p = pouchGetPtr();
    const int pieces = foundSince(5567, 5666, kChapterPieces[sSnap.chapter]);
    const int shines = foundSince(5525, 5566, kChapterShines[sSnap.chapter]);
    int i;
    memcpy(words, gp->gsw, sizeof(words));
    memcpy(flags, gp->gswf, sizeof(flags));
    gp->gsw0 = sSnap.gsw0;
    memcpy(gp->gswf, sSnap.gswf, sizeof(sSnap.gswf));
    memcpy(gp->gsw, sSnap.gsw, sizeof(sSnap.gsw));
    memcpy(gp->lswf, sSnap.lswf, sizeof(sSnap.lswf));
    memcpy(gp->lsw, sSnap.lsw, sizeof(sSnap.lsw));
    if (sV2 && sSnap.kit == PORT_CHAPTER_KIT_STAGE) {
        /* the Stage kit: nothing won on it stays. But a storage shared with other files is theirs too, as it is now:
           the list from the replay's start would undo what they stored and took out since */
        s16 stored[MAX_STORED_ITEMS];
        const int shared = portSharedStorageStays(flags, sSnap.gswf);
        s16 bag[SDL_arraysize(p->heldItems)];
        memcpy(stored, p->storedItems, sizeof(stored));
        memcpy(bag, p->heldItems, sizeof(bag));
        *p = sSnap.pouch;
        if (sSnap.shopsMagic == SNAP_SHOPS_MAGIC) {
            portShopsPut(&sSnap.shops); /* (a badge the kit's coins bought goes back to its shop) */
        }
        if (shared) {
            /* (one he took out since goes back while he still has it: the bag it is in isn't his to keep) */
            for (i = 0; i < MAX_STORED_ITEMS; i++) {
                const s16 item = sSnap.pouch.storedItems[i];
                int k, free = -1, then = 0, left = 0;
                for (k = 0; k < MAX_STORED_ITEMS; k++) {
                    then += k <= i && sSnap.pouch.storedItems[k] == item;
                    left += stored[k] == item;
                    free = free < 0 && stored[k] == 0 ? k : free;
                }
                for (k = 0; item != 0 && then > left && free >= 0 && k < (int)SDL_arraysize(bag); k++) {
                    if (bag[k] == item) {
                        bag[k] = 0;
                        stored[free] = item;
                        break;
                    }
                }
            }
            memcpy(p->storedItems, stored, sizeof(stored));
            for (i = PORT_GSWF_SHARED_BOX_FIRST; i <= PORT_GSWF_SHARED_BOX_LAST; i++) {
                flagTo(i, (flags[i / 32] >> (i % 32)) & 1);
            }
        }
        return;
    }
    staysWithMario(words, flags);
    memcpy(p->keyItems, sSnap.keyItems, sizeof(sSnap.keyItems));
    for (i = 0; i < 8; i++) {
        p->partyData[i].flags = sSnap.partyFlags[i];
    }
    p->starPowersObtained = sSnap.starPowers;
    p->maximumSP = sSnap.maxSp;
    if (p->currentSP > p->maximumSP) {
        p->currentSP = p->maximumSP;
    }
    if (sSnap.magic == SNAP_MAGIC2) {
        /* the Star Pieces and Shine Sprites found in the replay go (their flags are the file's again, so they are
           found once): what is left is what the file had less what was spent: a partner's new rank and a badge
           traded for stay, so what they cost stays spent */
        p->starPieceCount = countAfter(p->starPieceCount, pieces, sSnap.pouch.starPieceCount);
        p->shineSpriteCount = countAfter(p->shineSpriteCount, shines, sSnap.pouch.shineSpriteCount);
    }
}

static void startNow(int chapter, int kit) {
    static char bero[8]; /* seqSetSeq keeps the pointer */
    int i, b;
    portWalkersKeep(&sWalkers); /* (first: a trade of places ends in it, and its look is in the words) */
    keep(chapter);
    sV2 = portChapterV2();
    sSnap.v2 = sV2;
    sSnap.kit = sV2 ? kit : PORT_CHAPTER_KIT_FILE;
    sFile = bitsGet(MARK_FILE, MARK_FILE_BITS);
    sFile = sFile == 0 ? newFileNumber() : nextFileNumber(sFile);
    sMended = 0;
    sStoryKept = 1;
    if (!portReplayApart() && !writeSnap(snapDone())) { /* (watched or raced: kept in memory alone) */
        printf("[chapters] chapter %d not started: the story couldn't be kept in the user folder\n", chapter);
        fflush(stdout);
        portCoopNotice("The chapter can't start: your story couldn't be kept on this device.");
        sV2 = 0;
        __atomic_store_n(&sStartFailed, 1, __ATOMIC_SEQ_CST);
        return;
    }
    mark(chapter);
    /* the chapter's story from its start */
    swByteSet(GSW_STORY_PROGRESS, kEnd[chapter - 1]);
    for (i = 0; i < 4; i++) {
        for (b = kFlags[chapter][i].from; b < kFlags[chapter][i].to; b++) {
            swClear(b);
        }
    }
    for (i = kWords[chapter].from; i < kWords[chapter].to; i++) {
        swByteSet(i, 0);
    }
    memset(gp->lswf, 0, sizeof(gp->lswf));
    memset(gp->lsw, 0, sizeof(gp->lsw));
    /* the party as the story has it (put back at the end with the rest) */
    for (i = PARTNER_GOOMBELLA; i <= PARTNER_MSMOWZ; i++) {
        if (!(kPartyAtStart[chapter] & PB(i))) {
            pouchGetPtr()->partyData[i].flags &= (u16)~POUCH_PARTY_FLAG_JOINED;
        }
    }
    if (marioGetParty() > 0 && !(kPartyAtStart[chapter] & PB(marioGetParty()))) {
        marioPartyEntry(PARTNER_GOOMBELLA);
    }
    if (sV2) {
        /* the chapter's Star Pieces and Shine Sprites to find again (the file's put back at the end) */
        clearList(kChapterPieces[chapter]);
        clearList(kChapterShines[chapter]);
        if (sSnap.kit == PORT_CHAPTER_KIT_STAGE) {
            stageKit(chapter);
        }
        sFrames = 0;
        sSplitN = 0;
        sBattles = sGameOvers = 0;
        sResumed = 0;
        sSplitDelta = INT_MIN;
        recLoad();
        portRunStatsBegin(); /* (the results screen's Battles page: this replay's fights) */
    }
    sActive = chapter;
    sStartedAt = portRunClockMs();
    snprintf(bero, sizeof(bero), "stg_%d", chapter);
    printf("[chapters] chapter %d again from %s (story %d)%s\n", chapter, sSnap.returnMap, (int)kEnd[chapter - 1],
           !sV2 ? "" : sSnap.kit == PORT_CHAPTER_KIT_STAGE ? " (Playbill, Stage kit)" : " (Playbill, this file's Mario)");
    fflush(stdout);
    marioStSystemLevel(0); /* (a port warp: no raised system level carried into the next room) */
    seqSetSeq(SEQ_MAP_CHANGE, "sys_01", bero);
}

static void showResults(const PortChapterResult* o);

/* The Playbill's tickets (port/include/port/playbill.h; nothing while its Lab is off): a replay finished or left,
 * the goals (a chapter played again, one under par on the Stage kit: its encore, every chapter again) and the
 * mastery rank (chapters played again: 1, 3, 5, 8 -> 1-4; all eight under par -> 5). Tickets only: nothing
 * goes into the file the replay runs on. */
static void playbillPay(int done, int underPar) {
    int c, k, cleared = 0, encores = 0, rank;
    portModePlayed(PB_CHAPTERS);
    if (!done) {
        return;
    }
    portModeGoal(PB_CHAPTERS, "played");
    if (underPar) {
        portModeGoal(PB_CHAPTERS, "par");
    }
    for (c = 1; c <= PORT_CHAPTERS; c++) {
        int any = 0;
        for (k = 0; k < PORT_CHAPTER_KITS; k++) {
            any |= sRec[c][k].clears > 0;
        }
        cleared += any;
        encores += (sStamps[c] >> 5) & 1u;
    }
    if (cleared >= PORT_CHAPTERS) {
        portModeGoal(PB_CHAPTERS, "all");
    }
    rank = encores >= PORT_CHAPTERS ? 5 : cleared >= 8 ? 4 : cleared >= 5 ? 3 : cleared >= 3 ? 2 : cleared >= 1 ? 1 : 0;
    if (rank > 0) {
        portModeRank(PB_CHAPTERS, rank);
    }
}

/* v2's end: the records, the stamps and the result (before the state is put back: the flags found are read) */
static void endV2(int chapter, int done) {
    const int kit = sSnap.kit;
    Record* r = &sRec[chapter][kit];
    PortChapterResult* o = &sResult2;
    unsigned stamps = 0;
    int i;
    recLoad();
    memset(o, 0, sizeof(*o));
    o->chapter = chapter;
    o->kit = kit;
    o->done = done;
    o->frames = sFrames;
    o->best = r->best;
    o->splitN = sSplitN;
    for (i = 0; i < SPLITS; i++) {
        o->splits[i] = sSplitAt[i];
    }
    o->pieces = foundOf(kChapterPieces[chapter]);
    o->piecesTotal = countOf(kChapterPieces[chapter]);
    o->shines = foundOf(kChapterShines[chapter]);
    o->shinesTotal = countOf(kChapterShines[chapter]);
    o->battles = sBattles;
    o->gameOvers = sGameOvers;
    o->resumed = sResumed;
    if (!sResumed && !portReplayApart()) {
        /* what was found counts left or not; the rest only for a chapter played to its end */
        if (o->pieces > r->pieces) {
            r->pieces = o->pieces;
        }
        if (o->shines > r->shines) {
            r->shines = o->shines;
        }
        if (o->piecesTotal > 0 && o->pieces >= o->piecesTotal) {
            stamps |= 1u << 1;
        }
        if (o->shinesTotal > 0 && o->shines >= o->shinesTotal) {
            stamps |= 1u << 2;
        }
        if (done) {
            r->clears++;
            stamps |= 1u << 0;
            if (o->piecesTotal == 0) {
                stamps |= 1u << 1; /* (none to find: inked with the curtain call) */
            }
            if (o->shinesTotal == 0) {
                stamps |= 1u << 2;
            }
            if (sGameOvers == 0) {
                stamps |= 1u << 3;
            }
            if (kit == PORT_CHAPTER_KIT_STAGE) {
                stamps |= 1u << 4;
                if (sFrames < (unsigned)kKit[chapter].parMinutes * 3600u) {
                    stamps |= 1u << 5;
                }
            }
            if (r->fewestBattles < 0 || sBattles < r->fewestBattles) {
                r->fewestBattles = sBattles;
            }
            if (r->best == 0 || sFrames < r->best) {
                o->newBest = 1;
                r->best = sFrames;
                for (i = 0; i < SPLITS; i++) {
                    r->splits[i] = i < sSplitN ? sSplitAt[i] : 0;
                }
            }
        }
        o->newStamps = stamps & ~sStamps[chapter];
        sStamps[chapter] |= stamps;
        recSave();
        playbillPay(done, (stamps >> 5) & 1u);
    }
    o->stamps = sStamps[chapter];
    {
        char clock[32];
        portChapterClock(sFrames, clock, sizeof(clock));
        printf("[chapters] Playbill: chapter %d %s in %s (%u frames), kit %s, Star Pieces %d/%d, Shine Sprites %d/%d, "
               "battles %d, Game Overs %d, splits %d%s%s, stamps %u (new %u)\n",
               chapter, done ? "played" : "left", clock, sFrames, kit == PORT_CHAPTER_KIT_STAGE ? "stage" : "file",
               o->pieces, o->piecesTotal, o->shines, o->shinesTotal, sBattles, sGameOvers, sSplitN,
               o->newBest ? ", a new best" : "", sResumed ? ", resumed (no records)" : "", o->stamps, o->newStamps);
        fflush(stdout);
    }
    {
        static unsigned sCount;
        o->count = ++sCount;
    }
    showResults(o);
}

static const char kStoryElsewhere[] =
    "This save is in a replayed chapter, but its finished story isn't on this device.";

/* done 1: the chapter's end reached; 0: left */
static void endNow(int done) {
    const int chapter = sActive;
    if (portReplayRecording() && !boardsOwn(chapter)) {
        const int saved = portReplaySaveIfRecording();
        printf("[chapters] the recording ends with the chapter: %s\n", saved ? "saved" : "not saved");
        portCoopNotice(saved ? "The recording ends with the chapter. The replay is saved." : "The replay couldn't be saved.");
    }
    if (!sStoryKept) {
        /* (its recording ended here; a race goes on, in a game that is kept nowhere) */
        if (done) {
            sActive = 0;
            sV2 = 0;
        } else if (!portReplayPlaying()) {
            portCoopNotice(kStoryElsewhere);
        }
        printf("[chapters] chapter %d %s: no finished story here to go back to\n", chapter,
               done ? "played to its end" : "not left");
        fflush(stdout);
        return;
    }
    if (sV2) {
        endV2(chapter, done);
    }
    putBack();
    mark(0); /* (the kept state stays on disk: the file's last save is still in the chapter until the next) */
    sActive = 0;
    sV2 = 0;
    if (done) {
        sResultChapter = chapter;
        sResultMs = portRunClockMs() - sStartedAt;
    } else {
        sResultChapter = 0;
        sResultMs = 0;
    }
    sResultCount++;
    printf("[chapters] chapter %d %s\n", chapter, done ? "played to its end" : "left");
    fflush(stdout);
    /* (chapter 1 ends with Punio behind Mario, a chapter left in the middle with whoever its story had there: none of
       them the finished file's; and one left in Peach's part or Bowser's went home as them) */
    portWalkersPut(&sWalkers, "the chapter");
    marioStSystemLevel(0); /* (a port warp: no raised system level carried into the next room) */
    /* (a replay started inside a mode, before 0.7.1: that mode's map has no way out now) */
    {
        const char* back = sSnap.returnMap[0] != '\0' && !portModsIsHostMap(sSnap.returnMap) ? sSnap.returnMap : "gor_01";
        seqSetSeq(SEQ_MAP_CHANGE, back, portRoomFirstWay(back));
    }
}

/* A save from before 0.7.1 (no mark) in the middle of the story, and a kept state with no number: is it that finished
 * file, in the chapter again (or played on past its end)? Its name, and what a new game of the same name in the slot
 * can't have: every saved flag of the story, the chapter's own aside, that the finished file had set. */
static int whole(const Snapshot* s) {
    const s32 story = swStoryPeek();
    int f, i, had = 0, has = 0;
    if (s->gsw0 < STORY_STG9_02_RETURN_TO_ROGUEPORT || story >= STORY_STG9_02_RETURN_TO_ROGUEPORT ||
        story < kEnd[s->chapter - 1] ||
        memcmp(s->playerName, gp->playerName, sizeof(s->playerName) < sizeof(gp->playerName)
                                                  ? sizeof(s->playerName)
                                                  : sizeof(gp->playerName)) != 0) {
        return 0;
    }
    for (f = 1175; f <= PORT_GAME_GSWF_LAST; f++) {
        int own = 0;
        for (i = 0; i < 4; i++) {
            own |= f >= kFlags[s->chapter][i].from && f < kFlags[s->chapter][i].to;
        }
        for (i = 0; kChapterPieces[s->chapter][i] >= 0; i++) {
            own |= kChapterPieces[s->chapter][i] == f;
        }
        for (i = 0; kChapterShines[s->chapter][i] >= 0; i++) {
            own |= kChapterShines[s->chapter][i] == f;
        }
        if (!own && ((s->gswf[f / 32] >> (f % 32)) & 1)) {
            had++;
            has += swGet(f) != 0;
        }
    }
    printf("[chapters] a save from before 0.7.1 at story %d, chapter %d's kept state: %d of its %d other flags\n",
           (int)story, s->chapter, has, had);
    fflush(stdout);
    if (had < 50 || has * 100 < had * 97) {
        return 0;
    }
    /* (chapter 8 again: a new game that got as far has most of those flags too. The finished file's Mario is no
       lower than he was; the Stage kit's is its own) */
    return s->kit == PORT_CHAPTER_KIT_STAGE || pouchGetPtr()->level >= s->pouch.level || s->magic == SNAP_MAGIC;
}

/* a chapter goes on from a save made in it */
static void goesOn(void) {
    sWalkers = kNobodyKept;
    sResumed = 1; /* (its clock isn't whole: it counts on, but sets no records) */
    sFrames = 0;
    sSplitN = 0;
    sSplitDelta = INT_MIN;
    recLoad();
    sStartedAt = portRunClockMs();
    printf("[chapters] a save made during chapter %d's replay: it goes on\n", sActive);
    fflush(stdout);
}

/* the same in a playback, where the recording says whether it went on there, or a race, by the save's own word. The kept
 * story is that of whoever recorded it: looked for nowhere, and nothing is written */
static void loadedApart(void) {
    const int word = !portReplayPlaying() ? (int)bitsGet(MARK_CHAPTER, 6) : portReplayChapterNext();
    if ((word & 15) < 1 || (word & 15) > PORT_CHAPTERS) {
        return;
    }
    memset(&sSnap, 0, sizeof(sSnap));
    sSnap.chapter = word & 15;
    sSnap.kit = word & 16 ? PORT_CHAPTER_KIT_STAGE : PORT_CHAPTER_KIT_FILE;
    sSnap.v2 = word >> 5 & 1;
    sStoryKept = 0;
    sActive = sSnap.chapter;
    sV2 = sSnap.v2;
    goesOn();
}

static void loadedHere(void) {
    static Snapshot s;
    char path[1024];
    u32 file = 0, mended = 0;
    int k = 0, found = 0;
    const int chapter = (int)bitsGet(MARK_CHAPTER, 4);
    if (chapter != 0) {
        file = bitsGet(MARK_FILE, MARK_FILE_BITS);
        found = chapter > PORT_CHAPTERS ? 0 : findSnap(file, &s);
        if (found != 1 && sSnapsHeld > 0) {
            sSnapWaits = chapter <= PORT_CHAPTERS ? chapter : -1; /* (its very own may be the one that is held) */
            return;
        }
        if (found == 0) {
            printf("[chapters] a save made during chapter %d's replay, but its kept story isn't here\n", chapter);
            fflush(stdout);
            portCoopNotice(kStoryElsewhere);
            return;
        }
        /* (the save says which chapter, on which kit: a replay left without saving may have been followed by
           another, whose kept state is the file's all the same) */
        s.chapter = chapter;
        s.kit = bitsGet(MARK_STAGE, 1) ? PORT_CHAPTER_KIT_STAGE : PORT_CHAPTER_KIT_FILE;
        s.v2 = (s32)bitsGet(MARK_V2, 1);
    } else {
        /* 0.7.0's kept state, or the same kept again by an earlier load with no save made since */
        for (k = 0; k < PLACES; k++) {
            placePath(path, sizeof(path), slotNow(), k);
            if (readSnap(path, &s, &file, &mended) > 0 && (file == 0 || mended) && whole(&s)) {
                break;
            }
        }
        if (k == PLACES && sSnapsHeld > 0) {
            sSnapWaits = -1;
            return;
        }
        if (k == PLACES) {
            return; /* no replay on: any kept state here is of an older save of it, or another file's */
        }
        if (!sCardKept && !portSavesKeepCopy("before its story came back")) {
            printf("[chapters] the card couldn't be copied first: the file left as it is until it can\n");
            fflush(stdout);
            sSnapWaits = s.chapter;
            sNotKept = 1;
            return;
        }
        sCardKept = 1;
        file = file != 0 ? file : newFileNumber();
        mended = 1;
    }
    sSnap = s;
    sFile = file;
    sMended = mended;
    sStoryKept = 1;
    sActive = s.chapter;
    sV2 = s.v2 != 0;
    if (chapter == 0) {
        if (!writeSnap(k == 0)) {
            /* (left at that, the chapter's end gave nothing back, and a mode or another chapter could begin on its story) */
            sSnapWaits = sActive;
            sNotKept = 1;
            sActive = 0;
            sV2 = 0;
            return;
        }
        mark(sActive);
    } else if (found == 2) {
        writeSnap(0); /* (with its save again; not written: found the same way at the next load) */
    }
    goesOn();
}

/* the chapter that is on, as loadedApart takes it */
static int wordNow(void) {
    return sActive == 0 ? 0 : sActive | (sSnap.kit == PORT_CHAPTER_KIT_STAGE) << 4 | sV2 << 5;
}

/* a save file just loaded, by the file select or straight into the field: one saved during a replay goes on with it */
static void fileLoaded(void) {
    sActive = 0;
    sV2 = 0;
    sSnapWaits = 0;
    sSnapsHeld = 0;
    sNotKept = 0;
    sCardKept = 0;
    if (portStateSyncCopyHeld()) {
        return; /* the kept state is this player's file, which the others don't have */
    }
    if (portReplayApart()) {
        loadedApart();
        return;
    }
    loadedHere();
    /* (one waited for: the save's own word until it is known. One note a load: a playback asks for them in turn) */
    portReplayChapterNote(sSnapWaits > 0 ? (int)bitsGet(MARK_CHAPTER, 6) : wordNow());
}

/* ... whose kept story another program held: the replay goes on from here, or it is said that its story isn't on this
 * device */
static void askedAgain(void) {
    sSnapWaits = 0;
    sSnapsHeld = 0;
    sNotKept = 0;
    loadedHere();
    if (!sSnapWaits) {
        portReplayChapterNoteIs(wordNow());
    }
}

/* v2's clock and its counts, every game frame of a replay (battles, scenes and menus too: game time) */
static void countFrame(void) {
    static int sWasBattle, sWasOver;
    const SequenceType seq = seqGetSeq();
    const int battle = seq == SEQ_BATTLE || (gp != NULL && gp->inBattle);
    const int over = seq == SEQ_GAME_OVER;
    if (!sActive || !sV2) {
        sWasBattle = battle;
        sWasOver = over;
        return;
    }
    sFrames++;
    if (battle && !sWasBattle) {
        sBattles++;
    }
    if (over && !sWasOver) {
        sGameOvers++;
    }
    sWasBattle = battle;
    sWasOver = over;
    /* a split: the story at the next one's step */
    while (sSplitN < SPLITS && kSplits[sActive][sSplitN].name != NULL && swStoryPeek() >= kSplits[sActive][sSplitN].story) {
        const unsigned best = sRec[sActive][sSnap.kit].splits[sSplitN];
        sSplitAt[sSplitN] = sFrames;
        sSplitIndex = sSplitN;
        sSplitDelta = best > 0 && !sResumed ? (int)sFrames - (int)best : INT_MIN;
        sSplitSerial++;
        printf("[chapters] split %d (%s) at %u frames\n", sSplitN + 1, kSplits[sActive][sSplitN].name, sFrames);
        fflush(stdout);
        sSplitN++;
    }
}

/* each frame, from the play modes' marioStMain hook */
void portChaptersFrame(void) {
    static int sLoads;
    const SequenceType seq = seqGetSeq();
    /* (every load counts there: the file select's, and Continue, the save library and the save warps, which go
       straight to the field; before 0.7.1 only the first was seen, and Continue played on in the chapter's story
       with nothing to put the file's back) */
    if (sLoads != portPracticeFileLoads() && gp != NULL) {
        sLoads = portPracticeFileLoads();
        __atomic_store_n(&sAbandonAsked, 0, __ATOMIC_SEQ_CST); /* (asked of what was played before it) */
        fileLoaded();
    } else if (sSnapWaits && seq == SEQ_GAME && gp != NULL && !gp->inBattle && portModeLending() == 0 &&
               !portReplayApart() && !portStateSyncCopyHeld()) {
        static time_t sAsked;
        const time_t now = time(NULL);
        if (now - sAsked >= (sNotKept ? 10 : 1) || now < sAsked) { /* (a full disk isn't written to each second) */
            sAsked = now;
            askedAgain();
        }
    }
    if (seq == SEQ_TITLE || seq == SEQ_LOGO) {
        sActive = 0; /* the state kept stays on disk for a save made during it */
        sV2 = 0;
        sSnapWaits = 0;
    }
    countFrame();
    /* (the curses the story had given by this chapter, for a file without them: its rooms need them) */
    portMovesLend(PORT_LENDER_CHAPTER, sActive >= 1 && sActive <= PORT_CHAPTERS ? kKit[sActive].curses : 0);
    if (seq != SEQ_GAME || gp == NULL || gp->inBattle) {
        return;
    }
    {
        /* tests ($TTYD_CHAPTER_TEST=N, docs/TECHNICAL.md): chapter N again once a game runs (with
         * TTYD_MAP and TTYD_STORY=405; online in the same frame of every game); $TTYD_CHAPTER_KIT=stage: the
         * Stage kit (the Playbill's) */
        static int sTestAsked;
        const char* test = getenv("TTYD_CHAPTER_TEST");
        const char* kit = getenv("TTYD_CHAPTER_KIT");
        if (!sTestAsked && kit != NULL) {
            portChapterSetKit(strcmp(kit, "stage") == 0 ? PORT_CHAPTER_KIT_STAGE : PORT_CHAPTER_KIT_FILE);
        }
        if (!sTestAsked && test != NULL) {
            const char* why = "";
            sTestAsked = 1;
            if (!portChapterStart(atoi(test), &why)) {
                printf("[chapters] test start refused: %s\n", why);
            }
        }
    }
    /* a scene or a menu (the Start menu's form, online the way in every game alike): after it */
    const int calm = !seqCheckSeq() && marioStGetSystemLevel() == 0;
    if (sActive != 0) {
        /* (a leave asked comes first, once out of any battle: a leave in a boss's battle lets the battle play
           out, and the story that then reaches the chapter's end must not count the replay as cleared) */
        const int asked = __atomic_load_n(&sAbandonAsked, __ATOMIC_SEQ_CST);
        if (asked && calm && seqGetSeq() == SEQ_GAME && gp != NULL && !gp->inBattle &&
            __atomic_exchange_n(&sAbandonAsked, 0, __ATOMIC_SEQ_CST)) {
            endNow(0);
        } else if (!asked && calm && swStoryPeek() >= kEnd[sActive]) {
            /* (calm, as a leave waits: the story reaching the chapter's end is often the stage change's own
               script, its map change pending or its scene still up; endNow's map change once raced it) */
            endNow(1);
        }
        return;
    }
    if (!sSnapWaits) { /* (a leave asked while the kept story is waited for: once it is there) */
        __atomic_store_n(&sAbandonAsked, 0, __ATOMIC_SEQ_CST);
    }
    if (calm && !portModeStartWaits()) {
        const int chapter = __atomic_exchange_n(&sStartAsked, 0, __ATOMIC_SEQ_CST);
        if (chapter >= 1 && chapter <= PORT_CHAPTERS && portModeLending() == 0) { /* (nothing begun since) */
            startNow(chapter, __atomic_load_n(&sKitAsked, __ATOMIC_SEQ_CST));
        }
    }
}

/* --- the Playbill: a page of the Start menu per chapter (the game's own window, font and icons) ----------- */

/* (Race shows only with Chapter boards on; the Clock row, its own setting: it hides the clock over a replay, which
   keeps counting: the records and the results are the same. Rows are by position; rowId() says which is which.) */
enum { ROW_KIT, ROW_START, ROW_RACE, ROW_CLOCK, ROWS };
static int sPage = 1;  /* the chapter shown */
static int sRow = ROW_START;
static char sHelp[512];
static const char* sSaid; /* the last answer (English), for the help box */
static float sAtX, sAtY;  /* the page's origin as last drawn (the pointer's rows are found from it) */

/* the chapters' names as the game's title cards give them (translated as the Gallery's are) */
static const char* const kNames[PORT_CHAPTERS + 1] = {
    "",
    "Chapter 1: Castle and Dragon",
    "Chapter 2: The Great Boggly Tree",
    "Chapter 3: Of Glitz and Glory",
    "Chapter 4: For Pigs the Bell Tolls",
    "Chapter 5: The Key to Pirates",
    "Chapter 6: 3 Days of Excess",
    "Chapter 7: Mario Shoots the Moon",
    "Chapter 8: The Thousand-Year Door",
};
/* each chapter's Crystal Star (the last, the Star Key's door: the Magical Map's) as the page's emblem */
static const s16 kEmblem[PORT_CHAPTERS + 1] = {
    0, ITEM_DIAMOND_STAR, ITEM_EMERALD_STAR, ITEM_GOLD_STAR, ITEM_RUBY_STAR,
    ITEM_SAPPHIRE_STAR, ITEM_GARNET_STAR, ITEM_CRYSTAL_STAR, ITEM_STAR_KEY,
};
/* the stamps' pictures (the game's item icons) and names */
static const s16 kStampIcon[PORT_CHAPTER_STAMPS] = {
    0 /* the chapter's emblem */, ITEM_STAR_PIECE, ITEM_SHINE_SPRITE, ITEM_LIFE_SHROOM, ITEM_BOOTS, ITEM_STOPWATCH,
};
static const char* const kStampName[PORT_CHAPTER_STAMPS] = {
    "Curtain call", "Star Pieces", "Shine Sprites", "No Game Over", "Stage kit", "Encore",
};

/* the Playbill's third row, Race the best ghost: with Chapter boards on and ghost races
   (port/include/port/side_jobs.h) */
static int raceRow(void) {
    const int* v = portSettingsFind("chapter_boards");
    return (v == NULL || *v != 0) && portLabOn("ghost_races");
}
static int rowsNow(void) {
    return raceRow() ? ROWS : ROWS - 1;
}
/* the row at a position: without the race row the clock's takes its place */
static int rowId(int r) {
    return r >= ROW_RACE && !raceRow() ? ROW_CLOCK : r;
}
/* the Replay clock setting (settings_layout / side_jobs.cpp): shown unless it is 0 */
static int clockShown(void) {
    const int* v = portSettingsFind("chapter_clock");
    return v == NULL || *v != 0;
}

/* the replay clock shown over play (the Replay clock setting; it counts either way) */
int portChapterClockShown(void) {
    return clockShown();
}

/* the page's layout, from its origin (the panel's middle top is y + 144, its foot y - 126); three rows sit closer,
   inside the same foot */
#define PB_ROW_X (-250.0f)
#define PB_ROW_W 500.0f
#define PB_ROW_H (rowsNow() > ROW_RACE ? 16.0f : 20.0f)
#define PB_ROW_Y(r) (rowsNow() > ROW_RACE ? -58.0f - (r) * 17.0f : -62.0f - (r) * 22.0f) /* a row's top */
#define PB_ARROW_W 34.0f
#define PB_ARROW_Y 140.0f

static void rowBox(int r, float* x, float* y, float* w, float* h) {
    *x = sAtX + PB_ROW_X;
    *y = sAtY + PB_ROW_Y(r);
    *w = PB_ROW_W;
    *h = PB_ROW_H;
}

static void arrowBox(int right, float* x, float* y, float* w, float* h) {
    *x = sAtX + (right ? 270.0f - PB_ARROW_W - 4.0f : -270.0f + 4.0f);
    *y = sAtY + PB_ARROW_Y;
    *w = PB_ARROW_W;
    *h = 30.0f;
}

static void turn(int dir) {
    sPage = (sPage - 1 + dir + PORT_CHAPTERS) % PORT_CHAPTERS + 1;
    sSaid = NULL;
    psndSFXOn((const char*)PORT_UI_SFX_MOVE);
}

static void playbillOpen(int chapter) {
    recLoad();
    sPage = chapter >= 1 && chapter <= PORT_CHAPTERS ? chapter : 1;
    sRow = ROW_START;
    sSaid = NULL;
}

/* A on a row (or a click on the row chosen): the kit turns, the curtain rises (-2: the whole menu closes) */
static int act(int row, int dir) {
    row = rowId(row);
    if (row == ROW_CLOCK) {
        const int now = clockShown() ? 0 : 1;
        char value[4];
        snprintf(value, sizeof(value), "%d", now);
        portSettingsSetKey("chapter_clock", value);
        psndSFXOn((const char*)PORT_UI_SFX_MOVE);
        printf("[chapters] Playbill: replay clock %s\n", now ? "shown" : "hidden");
        fflush(stdout);
        (void)dir;
        return 0;
    }
    if (row == ROW_RACE) {
        const char* why = NULL;
        if (gPortCompanionMenu) {
            sSaid = "Race from the game's own Start menu.";
            psndSFXOn((const char*)PORT_UI_SFX_CANT);
            return 0;
        }
        if (!portBoardsRaceBest(PORT_BOARD_CHAPTER_1 + sPage - 1, &why)) {
            sSaid = why;
            psndSFXOn((const char*)PORT_UI_SFX_CANT);
            return 0;
        }
        sSaid = "Fetching the board's best run... The race starts as it arrives.";
        psndSFXOn((const char*)PORT_UI_SFX_OK);
        printf("[chapters] Playbill: chapter %d, racing the board's best ghost\n", sPage);
        fflush(stdout);
        (void)dir;
        return 0;
    }
    if (row == ROW_KIT) {
        portChapterSetKit(sKit == PORT_CHAPTER_KIT_FILE ? PORT_CHAPTER_KIT_STAGE : PORT_CHAPTER_KIT_FILE);
        psndSFXOn((const char*)PORT_UI_SFX_MOVE);
        (void)dir;
        return 0;
    }
    if (gPortCompanionMenu) {
        sSaid = "Raise the curtain from the game's own Start menu.";
        psndSFXOn((const char*)PORT_UI_SFX_CANT);
        return 0;
    }
    {
        const char* why = NULL;
        if (!portChapterStart(sPage, &why)) {
            sSaid = why;
            psndSFXOn((const char*)PORT_UI_SFX_CANT);
            return 0;
        }
    }
    psndSFXOn((const char*)PORT_UI_SFX_OK);
    printf("[chapters] Playbill: chapter %d, the curtain rises (%s)\n", sPage,
           sKit == PORT_CHAPTER_KIT_STAGE ? "Stage kit" : "this file's Mario");
    fflush(stdout);
    return -2;
}

/* the mouse and touch: a row under the pointer is chosen, a click on the chosen one acts; the arrows turn */
static int pointer(void) {
    float gx, gy, x, y, w, h;
    const int kind = portMenuPoint(&gx, &gy);
    int r, side;
    if (kind == 0) {
        return 0;
    }
    for (side = 0; side < 2; side++) {
        arrowBox(side, &x, &y, &w, &h);
        if (kind == 1 && gx >= x - 8.0f && gx < x + w + 8.0f && gy <= y + 8.0f && gy > y - h - 8.0f) {
            turn(side ? 1 : -1);
            return 0;
        }
    }
    for (r = 0; r < rowsNow(); r++) {
        rowBox(r, &x, &y, &w, &h);
        if (gx >= x && gx < x + w && gy <= y && gy > y - h) {
            if (r == sRow) {
                return kind == 1 ? act(r, 0) : 0;
            }
            sRow = r;
            psndSFXOn((const char*)PORT_UI_SFX_MOVE);
            return 0;
        }
    }
    return 0;
}

static int playbillMain(WindowWork* wp) {
    int ret;
    if (wp->buttonTrg & PAD_BUTTON_B) {
        psndSFXOn((const char*)PORT_UI_SFX_BACK);
        return -1;
    }
    if ((ret = pointer()) != 0) {
        return ret;
    }
    if (wp->buttonTrg & (PAD_TRIGGER_L | PAD_TRIGGER_R)) {
        turn((wp->buttonTrg & PAD_TRIGGER_L) ? -1 : 1);
    } else if (wp->dirRep & (DEMO_STICK_LEFT | DEMO_STICK_RIGHT)) {
        if (sRow == ROW_KIT || rowId(sRow) == ROW_CLOCK) {
            act(sRow, (wp->dirRep & DEMO_STICK_LEFT) ? -1 : 1);
        } else {
            turn((wp->dirRep & DEMO_STICK_LEFT) ? -1 : 1);
        }
    } else if (wp->dirRep & (DEMO_STICK_UP | DEMO_STICK_DOWN)) {
        sRow = (sRow + ((wp->dirRep & DEMO_STICK_UP) ? rowsNow() - 1 : 1)) % rowsNow();
        psndSFXOn((const char*)PORT_UI_SFX_MOVE);
    } else if (wp->buttonTrg & PAD_BUTTON_A) {
        if ((ret = act(sRow, 0)) != 0) {
            return ret;
        }
    }
    /* the hand at the row chosen */
    wp->helpTgtX = PB_ROW_X - 16.0f;
    wp->helpTgtY = PB_ROW_Y(sRow) - PB_ROW_H / 2.0f;
    portPauseHandScale(0.55f);
    return 0;
}

static void say(float x, float y, float scale, unsigned rgba, int flags, float width, const char* text) {
    portUiText(x, y, scale, rgba, flags | PORT_UI_SQUEEZE, width, text);
}

#define PB_TEXT 0.6f /* the bill's smallest text: the game's smallest menu text */

/* the game's own left or right arrow (the Journal map's), its middle at (x, y) */
static void sideArrow(WindowWork* wp, int right, float x, float y) {
    winTexInit(*wp->res->data);
    winTexSet(right ? 0xBC : 0xBB, (Vec){x, y, 0.0f}, (Vec){0.7f, 0.7f, 1.0f}, (GXColor){0xFF, 0xFF, 0xFF, 0xFF});
}

/* a record line in the bill's left column (x-250 to x-90): its value at the right, whole up to 100 wide, its name
   in what is left, a gap between. They had fixed halves that overlapped: "This file's Mario" ran into "none yet",
   de "Richtzeit 1:20:00" under "Gespielt: 0" (J1 #3, r70_pauserow chapters2_look_phone) */
static void recordPair(float x, float y, float scale, unsigned nameInk, const char* name, unsigned valueInk,
                       const char* value) {
    /* (to x-70, 10 short of the splits' names at x-60; when the two don't fit, both give the same share, not the
       name alone: fr/it/de names squeezed to ~40% beside a whole "pas encore", J1 #7 chapters2_look_*) */
    const float left = x - 250.0f, right = x - 70.0f, gap = 10.0f, room = right - left - gap;
    const float nw = portUiTextWidth(name, scale);
    float vw = portUiTextWidth(value, scale);
    if (nw + vw > room && nw + vw > 0.0f) {
        vw = room * vw / (nw + vw);
    }
    say(left, y, scale, nameInk, PORT_UI_LEFT, room - vw, name);
    say(right, y, scale, valueInk, PORT_UI_RIGHT, vw + 0.5f, value);
}

static void playbillDisp(WindowWork* wp, float x, float y) {
    const int c = sPage, kit = sKit;
    const unsigned stamps = portChapterStamps(c);
    const Record* rf = &sRec[c][PORT_CHAPTER_KIT_FILE];
    const Record* rs = &sRec[c][PORT_CHAPTER_KIT_STAGE];
    const Record* rk = &sRec[c][kit];
    char line[160], clock[32];
    float bx, by, bw, bh;
    int i;
    sAtX = x;
    sAtY = y;
    winKirinukiGX(wp, 0, x - 270.0f, y + 144.0f, 540.0f, 270.0f);
    /* the bill's head: the arrows, the chapter's name as its title card has it, its Crystal Star */
    for (i = 0; i < 2; i++) {
        arrowBox(i, &bx, &by, &bw, &bh);
        portUiKey(bx, by, bw, bh, 0, 0xFF);
        sideArrow(wp, i, bx + bw / 2.0f, by - bh / 2.0f);
    }
    /* (short of the Crystal Star at x+196: long names ran under it, it/fr) */
    say(x, y + 136.0f, 0.72f, PORT_UI_HEAD, PORT_UI_CENTRE, 344.0f, portTrGame(kNames[c]));
    iconDispGx(&(Vec){x + 196.0f, y + 102.0f, 0.0f}, ICON_DISP_2D, itemDataTable[kEmblem[c]].icon_id, 0.6f);
    snprintf(line, sizeof(line), "%d / %d", c, PORT_CHAPTERS);
    say(x - 230.0f, y + 106.0f, 0.55f, PORT_UI_DIM, PORT_UI_LEFT, 80.0f, line);
    /* the stamp card: six rings, inked when earned */
    for (i = 0; i < PORT_CHAPTER_STAMPS; i++) {
        const float sx = x - 225.0f + i * 90.0f, sy = y + 84.0f;
        const int on = (stamps >> i) & 1;
        const s16 item = i == 0 ? kEmblem[c] : kStampIcon[i];
        portUiFlat(sx - 26.0f, sy, 52.0f, 52.0f, on ? PORT_UI_CHOSEN : 0xE8E4D8FFu, 26.0f);
        iconDispGx(&(Vec){sx, sy - 26.0f, 0.0f}, ICON_DISP_2D, itemDataTable[item].icon_id, on ? 0.62f : 0.5f);
        if (!on) {
            portUiFlat(sx - 26.0f, sy, 52.0f, 52.0f, 0xE8E4D8B0u, 26.0f); /* (unearned: the icon greyed under) */
        }
        if (i == 1 || i == 2) {
            const int total = countOf(i == 1 ? kChapterPieces[c] : kChapterShines[c]);
            const int best = i == 1 ? (rf->pieces > rs->pieces ? rf->pieces : rs->pieces)
                                    : (rf->shines > rs->shines ? rf->shines : rs->shines);
            if (total > 0) {
                snprintf(line, sizeof(line), "%d/%d", best, total);
            } else {
                snprintf(line, sizeof(line), "-");
            }
            say(sx, sy - 54.0f, PB_TEXT, on ? PORT_UI_GOOD : PORT_UI_DIM, PORT_UI_CENTRE, 84.0f, line);
        } else {
            say(sx, sy - 54.0f, PB_TEXT, on ? PORT_UI_GOOD : PORT_UI_DIM, PORT_UI_CENTRE, 76.0f,
                portTrGame(kStampName[i])); /* (76 of the 90 apart: neighbours' names touched, de/fr) */
        }
    }
    /* the records: best times on each kit (the left side), the kit chosen's best splits (the right), every line at
       the game's smallest menu text (at 0.5 they were ~8 px on a phone) */
    {
        const float ly = y + 12.0f;
        char none[48];
        snprintf(none, sizeof(none), "%s", portTrGame("none yet"));
        portChapterClock(rf->best, clock, sizeof(clock));
        snprintf(line, sizeof(line), "%s", portTrGame("This file's Mario"));
        recordPair(x, ly, PB_TEXT, PORT_UI_HEAD, line, PORT_UI_INK, rf->best ? clock : none);
        portChapterClock(rs->best, clock, sizeof(clock));
        recordPair(x, ly - 17.0f, PB_TEXT, PORT_UI_HEAD, portTrGame("Stage kit"), PORT_UI_INK,
                   rs->best ? clock : none);
        snprintf(line, sizeof(line), "%s",
                 portUiGameFormat("Par %d:%02d:00", kKit[c].parMinutes / 60, kKit[c].parMinutes % 60));
        {
            char played[64];
            snprintf(played, sizeof(played), "%s", portUiGameFormat("Played %d", rf->clears + rs->clears));
            recordPair(x, ly - 34.0f, PB_TEXT, PORT_UI_DIM, line, PORT_UI_DIM, played);
        }
        for (i = 0; i < SPLITS && kSplits[c][i].name != NULL; i++) {
            const float sy2 = ly - i * 15.0f;
            say(x - 60.0f, sy2, PB_TEXT, PORT_UI_INK, PORT_UI_LEFT, 205.0f, portTrGame(kSplits[c][i].name));
            if (rk->best && rk->splits[i]) {
                portChapterClock(rk->splits[i], clock, sizeof(clock));
            } else {
                snprintf(clock, sizeof(clock), "-");
            }
            say(x + 250.0f, sy2, PB_TEXT, PORT_UI_DIM, PORT_UI_RIGHT, 100.0f, clock);
        }
    }
    /* the rows: the kit, the start and the race */
    if (sRow >= rowsNow()) {
        sRow = ROW_START;
    }
    for (i = 0; i < rowsNow(); i++) {
        rowBox(i, &bx, &by, &bw, &bh);
        portUiKey(bx, by, bw, bh, i == sRow, 0xFF);
        if (i == ROW_KIT) {
            /* "Kit:", then the kit between the game's own left and right arrows (they were typed "<<  >>") */
            char name[96], head[48];
            float hx, nw;
            snprintf(head, sizeof(head), "%s:", portTrGame("Kit"));
            snprintf(name, sizeof(name), "%s",
                     portTrGame(kit == PORT_CHAPTER_KIT_STAGE ? "Stage kit" : "This file's Mario"));
            say(bx + 12.0f, by - 4.0f, 0.6f, PORT_UI_INK, PORT_UI_LEFT, 120.0f, head);
            hx = bx + 12.0f + portUiTextWidth(head, 0.6f) + 12.0f;
            nw = portUiTextWidth(name, 0.6f);
            if (nw > bw - (hx - bx) - 48.0f) {
                nw = bw - (hx - bx) - 48.0f;
            }
            sideArrow(wp, 0, hx + 6.0f, by - bh / 2.0f);
            say(hx + 18.0f, by - 4.0f, 0.6f, PORT_UI_INK, PORT_UI_LEFT, nw, name);
            sideArrow(wp, 1, hx + 18.0f + nw + 12.0f, by - bh / 2.0f);
            continue;
        } else if (rowId(i) == ROW_CLOCK) {
            snprintf(line, sizeof(line), "%s: %s", portTrGame("Replay clock"),
                     portTrGame(clockShown() ? "Shown" : "Hidden"));
        } else if (i == ROW_RACE) {
            snprintf(line, sizeof(line), "%s", portTrGame("Race the best ghost"));
        } else {
            snprintf(line, sizeof(line), "%s", portTrGame("Raise the curtain"));
        }
        say(bx + 12.0f, by - 4.0f, 0.6f, PORT_UI_INK, PORT_UI_LEFT, bw - 24.0f, line);
    }
}

static const char* playbillHelp(void) {
    const char* text =
        sSaid != NULL ? sSaid
        : rowId(sRow) == ROW_CLOCK
            ? "The clock and the split times over a replay, shown or hidden. It keeps counting: records and the results "
              "are the same."
        : sRow == ROW_RACE
            ? (portBoardsRaceSaid() != NULL ? portBoardsRaceSaid()
                                            : "Race the ghost of the best run on this chapter's leaderboard, on the "
                                              "Stage kit. The game starts again from that run's start.")
        : sRow == ROW_KIT
            ? (sKit == PORT_CHAPTER_KIT_STAGE
                   ? "The Stage kit: the level, boots, hammer, items and badges of a first playthrough at this "
                     "chapter's start, the same for everyone. Records on it compare; nothing won on it stays."
                   : "This file's Mario: his level, badges and items. Levels, items and coins won stay.")
            : "The chapter's story again from its title card. Star Pieces and Shine Sprites found ink the card. "
              "{L} {R}: another chapter. {B}: back.";
    portPauseWrap(portTrGame(text), sHelp, sizeof(sHelp));
    return sHelp;
}

static const PortPausePage kPlaybill = {playbillOpen, playbillMain, playbillDisp, playbillHelp};

void portChapterOpenPlaybill(int chapter) {
    portPauseOpenPage(&kPlaybill, chapter);
}

int portChapterPlaybillRowAt(const char* name, float* gx, float* gy) {
    float x, y, w, h;
    if (portPausePage() != &kPlaybill || name == NULL) {
        return 0;
    }
    if (strcmp(name, "Next") == 0 || strcmp(name, "Previous") == 0) {
        arrowBox(name[0] == 'N', &x, &y, &w, &h);
    } else if (strcmp(name, "Kit") == 0 || strcmp(name, "Start") == 0 || strcmp(name, "Race") == 0 ||
               strcmp(name, "Clock") == 0) {
        rowBox(name[0] == 'K' ? ROW_KIT : name[0] == 'R' ? ROW_RACE : name[0] == 'C' ? (raceRow() ? ROW_CLOCK : ROW_RACE) : ROW_START,
               &x, &y, &w, &h);
    } else {
        return 0;
    }
    *gx = x + w / 2.0f;
    *gy = y - h / 2.0f;
    return 1;
}

/* --- the end: the shared results screen (port/include/port/results.h) --- */

static int sResultsChapter, sResultsKit;

/* Retry: the same chapter on the same kit; Next: the next chapter (both from the room the replay left) */
static int resultsAct(unsigned action) {
    const char* why = NULL;
    int chapter;
    if (action != PORT_RESULTS_RETRY && action != PORT_RESULTS_NEXT) {
        return 0;
    }
    chapter = action == PORT_RESULTS_RETRY ? sResultsChapter : sResultsChapter % PORT_CHAPTERS + 1;
    portChapterSetKit(sResultsKit);
    if (!portChapterStart(chapter, &why)) {
        printf("[chapters] results: chapter %d not started: %s\n", chapter, why != NULL ? why : "");
        fflush(stdout);
    }
    return 1;
}

static void showResults(const PortChapterResult* o) {
    static const char* const kStampLine[PORT_CHAPTER_STAMPS] = {
        "Stamp: Curtain call", "Stamp: Star Pieces", "Stamp: Shine Sprites",
        "Stamp: No Game Over", "Stamp: Stage kit", "Stamp: Encore",
    };
    char key[32], value[32];
    unsigned prev = 0;
    int i;
    sResultsChapter = o->chapter;
    sResultsKit = o->kit;
    snprintf(key, sizeof(key), "chapter.%d.%s", o->chapter, o->kit == PORT_CHAPTER_KIT_STAGE ? "stage" : "file");
    portResultsBegin(key, "Chapter select", o->done ? PORT_RESULTS_WON : PORT_RESULTS_LEFT,
                     (!o->done || o->resumed || portReplayApart()) ? PORT_RESULTS_NO_RECORDS : 0);
    portResultsSubtitle(kNames[o->chapter]);
    portResultsTime((unsigned long long)o->frames * 1000ull / 60ull,
                    o->best ? (unsigned long long)o->best * 1000ull / 60ull : 0);
    for (i = 0; i < o->splitN; i++) {
        portResultsSplit(kSplits[o->chapter][i].name, (unsigned long long)(o->splits[i] - prev) * 1000ull / 60ull, 1);
        prev = o->splits[i];
    }
    if (o->done) {
        portResultsSplit("Curtain call", (unsigned long long)(o->frames - prev) * 1000ull / 60ull, 1);
    } else if (o->splitN < SPLITS && kSplits[o->chapter][o->splitN].name != NULL) {
        portResultsSplit(kSplits[o->chapter][o->splitN].name, 0, 0); /* (where it was left) */
    }
    portResultsStat("Kit", o->kit == PORT_CHAPTER_KIT_STAGE ? "Stage kit" : "This file's Mario");
    if (o->piecesTotal > 0) {
        snprintf(value, sizeof(value), "%d/%d", o->pieces, o->piecesTotal);
        portResultsStat("Star Pieces", value);
    }
    if (o->shinesTotal > 0) {
        snprintf(value, sizeof(value), "%d/%d", o->shines, o->shinesTotal);
        portResultsStat("Shine Sprites", value);
    }
    portResultsStatInt("Game Overs", o->gameOvers, PORT_RESULTS_LOWER);
    portResultsBattleStats(NULL);
    for (i = 0; i < PORT_CHAPTER_STAMPS; i++) {
        if (o->newStamps & (1u << i)) {
            const s16 item = i == 0 ? kEmblem[o->chapter] : kStampIcon[i];
            portResultsReward(itemDataTable[item].icon_id, kStampLine[i]);
        }
    }
    portResultsActions(PORT_RESULTS_RETRY | PORT_RESULTS_NEXT | PORT_RESULTS_MODES | PORT_RESULTS_LEAVE, resultsAct);
    portResultsRetryLabel("Play it again");
    portResultsNextLabel("Next chapter");
    portResultsShow(PORT_RESULTS_IN_FIELD);
}
