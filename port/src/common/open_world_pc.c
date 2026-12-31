/* Paper Cut's own open world, the game side (port/include/port/open_world.h,
 * docs/RANDOMIZER.md "Paper Cut's open world").
 *
 * Each chapter's story on its own. The game keeps one story value (GSW 0)
 * and every map's scripts branch on it, so in the game a chapter can only
 * start once the one before it has ended. In an open-world file the value a
 * map's scripts read and write is its chapter's own (kept in the file's GSW
 * block, PORT_OPEN_TRACKS): Petal Meadows and Hooktail's Castle read chapter
 * 1's, Boggly Woods and the Great Tree chapter 2's, Glitzville chapter 3's,
 * Twilight Town and the steeple chapter 4's, Keelhaul Key and the grotto
 * chapter 5's, the train, Riverside and Poshley Heights chapter 6's, Fahr
 * Outpost, the moon and the X-Naut fortress chapter 7's, the palace chapter
 * 8's, whatever the others are at. The rooms that lead into a chapter read
 * that chapter's too: tik_02's pipe (1), tik_03's (2), tik_08's (4), tik_07's
 * (7), so the way in shows the chapter's title card the first time and goes
 * straight in after. The station gor_04 is two chapters' way in: the train's
 * (6) while Mario boards it or comes off it, the blimp's (3) otherwise. The
 * harbor gor_00 reads chapter 5's once Mario holds the Old Letter (Flavio
 * waits to sail, story 228) or chapter 5 has begun (the ship's return,
 * Cortez's ferry). The Thousand-Year Door's rooms (tik_00, where Frankly
 * waits, and tik_05) read chapter 8's once Mario has the goal's Crystal
 * Stars: the door opens with them. The title cards read the chapter last
 * played. Peach's and Bowser's intermissions, wherever they go, read the
 * chapter they follow while its story is in them (the window from the boss
 * to the chapter's last scene); after the Shadow Queen everything reads
 * chapter 8's (the ending, then the game's own world after it). Mayor Dour's
 * hunt for General White in chapter 7 (story 354) asks in other chapters'
 * rooms (Petalburg, Glitzville, the Great Tree, Twilight Town) and at
 * Goldbob's in Poshley Heights: those rooms read chapter 7's while it is in
 * the hunt. A chapter not begun reads as the value its first room waits for.
 *
 * Rogueport keeps the game's value, and moves it on by itself: once more
 * chapters are done than Rogueport has caught up with, entering a Rogueport
 * room while its story rests sets it to the start of its next stretch (the
 * scenes after a chapter: the Thousand-Year Door's star, Frankly's, Zess T.,
 * Don Pianta...). Stretch n follows the n-th chapter done, whichever chapter
 * it was, so their lines may name another chapter's star. Rogueport's story
 * never goes past the stretch's end: what follows it in the game is the next
 * chapter's way in, which is that chapter's own here.
 *
 * The items: a partner's item is one of the game's unused key items, named
 * and drawn as the partner; picking it up joins the partner. A partner's own
 * joining scene (all_party_lecture) gives what was placed there: another
 * partner (the scene as the game plays it, for that partner) or an item
 * (handed over as an NPC hands one). A script that sends the party away and
 * brings it back (Doopliss, the poisoned cake) brings back only who was
 * there. Keys the game numbers apart but the logic counts as one (the four
 * Castle Keys, the two Steeple Keys, the palace tower's eight, the palace's
 * three others) open any of
 * their locks. The Star Power maximum follows how many stars Mario has, not
 * which one came last. */
#include "port/open_world.h"
#include "port/rando_pool.h"
#include "port/ap_native.h"
#include "port/pm64.h"
#include "port/players.h"
#include "port/practice.h"
#include "port/cardsave_pc.h"
#include "port/replay.h"
#include "port/spm.h"
#include "port/statesync.h"
#include "port/tr.h"
#include "port/ui_kit.h"
#include <dolphin/vi.h>
#include "battle/battle.h"
#include "battle/battle_sub.h"
#include "battle/battle_unit.h"
#include "data/item_data.h"
#include "driver/animdrv.h"
#include "driver/itemdrv.h"
#include "driver/mobjdrv.h"
#include "driver/msgdrv.h"
#include "driver/seqdrv.h"
#include "driver/swdrv.h"
#include "evt/evt_cmd.h"
#include "evt/evt_item.h"
#include "evt/evt_mario.h"
#include "evt/evt_npc.h"
#include "evt/evt_story.h"
#include "icon_ids.h"
#include "manager/cardmgr.h"
#include "manager/evtmgr.h"
#include "manager/evtmgr_cmd.h"
#include "mario/mario.h"
#include "mario/mario_party.h"
#include "mario/mario_pouch.h"
#include "mario/mariost.h"
#include "party.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void portSaveStateNotice(const char* text); /* a notice over the picture (savestate_aurora.c) */

_Static_assert(PORT_OPEN_END - 1 == PORT_GSW_OPEN_LAST, "the open world's words: port/include/port/save_words.h");

static const unsigned char kMagic[4] = {'P', 'C', 'O', 'W'};

int portOpenOn(void) {
    return gp != NULL && memcmp(&gp->gsw[PORT_OPEN_MAGIC], kMagic, 4) == 0;
}

const char* portOpenFileSeed(void) {
    static char seed[PORT_OPEN_SEED_MAX];
    seed[0] = 0;
    if (portOpenOn()) {
        memcpy(seed, &gp->gsw[PORT_OPEN_SEED], PORT_OPEN_SEED_MAX - 1);
        seed[PORT_OPEN_SEED_MAX - 1] = 0;
    }
    return seed;
}

const char* portOpenSlotSeed(int slot) {
    static char seed[PORT_CARD_EXTRA_SIZE];
    const CardData* card = cardGetFilePtr();
    const char* run;
    const u8* gsw;
    seed[0] = '\0';
    if (card == NULL || slot < 0 || slot > 3) {
        return seed;
    }
    gsw = card->saves[slot].data.global.gsw;
    if (memcmp(&gsw[PORT_OPEN_MAGIC], kMagic, 4) == 0) {
        snprintf(seed, sizeof(seed), "%.*s", gsw[PORT_OPEN_FLAGS] & PORT_OPEN_FLAG_AP ? 0 : PORT_OPEN_SEED_MAX - 1,
                 (const char*)&gsw[PORT_OPEN_SEED]);
    } else if ((run = strstr(portCardSlotExtra(slot), "\nrun.rando=")) != NULL) {
        snprintf(seed, sizeof(seed), "%.*s", (int)strcspn(run + 11, "\r\n"), run + 11);
    }
    return seed;
}

int portOpenPlanAsks(int slot) {
    static int sAsked = -1;
    static unsigned sAt;
    static char sFor[PORT_CARD_EXTRA_SIZE];
    const unsigned now = VIGetRetraceCount();
    const char* seed = portOpenSlotSeed(slot);
    if (seed[0] == '\0' || portReplayActive()) {
        return 0;
    }
    portRandoPlanTake(portCardSlotExtra(slot));
    if (portRandoPlanHere(seed)) {
        return 0;
    }
    if (sAsked != slot || strcmp(sFor, seed) != 0) {
        sAsked = slot;
        sAt = now;
        snprintf(sFor, sizeof(sFor), "%s", seed);
        portSaveStateNotice(portTr("This file's plan isn't on this device: paste its plan code in Plan your own. Choose "
                                   "the file again to play without it."));
        printf("[open] file %d: its seed's plan isn't here: %s\n", slot + 1, seed);
        fflush(stdout);
        return 1;
    }
    return now - sAt < 60; /* (a press too many isn't the answer) */
}

int portOpenFileGoal(void) {
    return portOpenOn() && !(gp->gsw[PORT_OPEN_GOAL] & PORT_OPEN_GOAL_SHINES) ? gp->gsw[PORT_OPEN_GOAL] : 0;
}

int portOpenFileShineGoal(void) {
    return portOpenOn() && (gp->gsw[PORT_OPEN_GOAL] & PORT_OPEN_GOAL_SHINES) ? gp->gsw[PORT_OPEN_GOAL] & 0x7F : 0;
}

int portOpenShinesFound(void) {
    /* (asked by the door's rooms' story reads, many a frame: counted again twice a second) */
    static unsigned sAt;
    static int sCount, sMade;
    const unsigned now = VIGetRetraceCount();
    if (portOpenFileShineGoal() == 0) {
        return 0;
    }
    if (!sMade || now - sAt >= 30) {
        sCount = portOpenShinesCount();
        sAt = now;
        sMade = 1;
    }
    return sCount;
}

/* --- each chapter's own story --- */

/* the maps of a chapter (by name prefix), and the rooms of the hub that lead into one */
typedef struct OpenMap {
    const char* prefix;
    int chapter;
} OpenMap;
static const OpenMap kMaps[] = {
    {"hei_", 1}, {"nok_", 1}, {"gon_", 1}, {"tik_02", 1},
    {"win_", 2}, {"mri_", 2}, {"tik_03", 2},
    {"tou_", 3},
    {"usu_", 4}, {"gra_", 4}, {"jin_", 4}, {"tik_08", 4},
    {"muj_", 5}, {"dou_", 5},
    {"rsh_", 6}, {"hom_", 6}, {"eki_", 6}, {"pik_", 6},
    {"bom_", 7}, {"moo_", 7}, {"aji_", 7}, /* (Peach's rooms too: her intermissions read their own chapters') */
    {"las_", 8},
};
/* the story a chapter not begun reads: what its way in waits for */
static const int kChapterStart[10] = {0, STORY_STG0_19_BLOOPER_BATTLE, STORY_STG1_END_TO_STAGE_2,
                                      STORY_STG2_47_AFTER_GETTING_THE_TICKET, STORY_STG3_52_DARKLY,
                                      STORY_STG4_37_TO_THE_PORT, STORY_STG5_66_BELDAM_FINDS_OUT,
                                      STORY_STG6_END_ULTRA_HAMMER, STORY_STG7_26_THE_HIDEOUT_EXPLODES};
/* a chapter is done from its last scene in its own maps (Peach's mail, the
 * ship home); Rogueport's stretch after it starts there */
static const int kChapterDone[10] = {0, STORY_STG1_21_A_MAIL_FROM_PEACH, STORY_STG2_27_A_MAIL_FROM_PEACH,
                                     STORY_STG3_34_RETURN_TO_ROGUEPORT, STORY_STG4_16_LEAVING_TWILIGHT_TOWN,
                                     STORY_STG5_58_FAIR_WINDS, STORY_STG6_57_A_MAIL_FROM_PEACH,
                                     STORY_STG7_26_THE_HIDEOUT_EXPLODES, STORY_STG8_END_AFTER_THE_BATTLE};
/* the intermissions after a chapter's boss, from the value its own map
 * hands to Peach's (aji_10) to the one Mario takes up again: inside them
 * every map reads that chapter's story, as in the game (chapter 7's Bowser
 * goes from Lord Crump's end, chapter 8's is the ending and all after it) */
static const int kInterlude[10][2] = {
    {0, 0},
    {STORY_STG1_17_FATHER_AND_SON_REUNITED, STORY_STG1_20_KOOPS_LEAVES},
    {STORY_STG2_25_AFTER_THE_BOSS_BATTLE, STORY_STG2_26_PRAISE_FROM_THE_PUNI},
    {STORY_STG3_32_BOSS_BATTLE, STORY_STG3_34_RETURN_TO_ROGUEPORT},
    {STORY_STG4_15_04_SHADOW_SIRENS_AND_DOOPLISS, STORY_STG4_16_LEAVING_TWILIGHT_TOWN},
    {STORY_STG5_43_X_NAUTS_RETREAT, STORY_STG5_58_FAIR_WINDS},
    {STORY_STG6_54_WELCOME_BACK, STORY_STG6_56_ROGUEPORT_STATION},
    {STORY_STG7_19_THE_DOOR_TO_LORD_CRUMP, STORY_STG7_25_THE_LAST_MAIL},
    {STORY_STG8_16_SHADOW_QUEEN, STORY_STG9_END_ROGUEPORT + 1},
};
/* Rogueport's stretches: where each starts (stretch n after the n-th chapter
 * done) and where its story rests until the next */
static const int kStretchStart[] = {STORY_STG0_19_BLOOPER_BATTLE, STORY_STG1_21_A_MAIL_FROM_PEACH,
                                    STORY_STG2_27_A_MAIL_FROM_PEACH, STORY_STG3_34_RETURN_TO_ROGUEPORT,
                                    STORY_STG4_16_LEAVING_TWILIGHT_TOWN, STORY_STG5_59_01_A_MAIL_FROM_PEACH,
                                    STORY_STG6_57_A_MAIL_FROM_PEACH};
/* (the fifth stops at Don Pianta ill: Keelhaul's wedding ring and the Train
 * Ticket after it are chapter 6's way in here, the ticket placed elsewhere;
 * the sixth at Frankly's research, before the Ultra Hammer chest and chapter
 * 7's pipe; the seventh chapter done opens no stretch: what follows it is
 * the Thousand-Year Door, chapter 8's way in) */
static const int kStretchRest[] = {STORY_STG0_19_BLOOPER_BATTLE, STORY_STG1_END_TO_STAGE_2,
                                   STORY_STG2_47_AFTER_GETTING_THE_TICKET, STORY_STG3_52_DARKLY,
                                   STORY_STG4_31_FRANKLYS_HOUSE, STORY_STG5_62_AN_ILL_DON_PIANTA,
                                   STORY_STG6_72_THREE_MINUTES_LATER};
enum { STRETCH_COUNT = sizeof(kStretchStart) / sizeof(kStretchStart[0]) };

/* the chapters this build's stage opens. (The stamp's version is the stage
 * the file was started with; a file of an earlier stage takes this stage's
 * placements from its seed, so it plays this stage's chapters too: the ones
 * it never had are not begun.) */
static int chapterCount(void) {
    return 8;
}

static int bitCount(unsigned v) {
    int n = 0;
    for (; v != 0; v &= v - 1) {
        n++;
    }
    return n;
}

/* the Crystal Stars Mario has (bit 0 of the pouch's is the map's, Sweet Treat) */
static int starsHeld(void) {
    return bitCount(pouchGetPtr()->starPowersObtained & 0xFE);
}

/* the goal's Crystal Stars (0 in the stamp: all of the stage's; a Shine Sprite hunt's: all, they don't count) */
static int goalStars(void) {
    const int all = chapterCount() < 7 ? chapterCount() : 7;
    const int goal = portOpenFileGoal();
    return goal > 0 && goal < all ? goal : all;
}

/* the goal's door open: the hunt's Shine Sprites found, else the goal's Crystal Stars held */
static int goalHeld(void) {
    const int shines = portOpenFileShineGoal();
    return shines > 0 ? portOpenShinesFound() >= shines : starsHeld() >= goalStars();
}

static int trackValue(int chapter) {
    const u8* p = &gp->gsw[PORT_OPEN_TRACKS + chapter * 2];
    const int v = p[0] | (p[1] << 8);
    return v != 0 ? v : kChapterStart[chapter];
}

static void setTrackValue(int chapter, int value) {
    u8* p = &gp->gsw[PORT_OPEN_TRACKS + chapter * 2];
    p[0] = (u8)value;
    p[1] = (u8)(value >> 8);
}

/* tests (the full-seed playthrough's finale, port/include/port/rando_fullrun.h): a chapter's own story set, as
 * $TTYD_OPEN_TRACKS sets it at the stamp */
void portOpenTestTrack(int chapter, int story) {
    if (gp == NULL || !portOpenOn() || chapter < 1 || chapter > 8) {
        return;
    }
    setTrackValue(chapter, story);
    printf("[open] test: chapter %d's story %d\n", chapter, story);
    fflush(stdout);
}

static int chaptersDone(void) {
    int c, n = 0;
    for (c = 1; c <= chapterCount(); c++) {
        n += trackValue(c) >= kChapterDone[c];
    }
    return n;
}

/* a chapter just done: noted after the ones before it (PORT_OPEN_ORDER) */
static void noteDone(int chapter) {
    int i;
    for (i = 0; i < 8; i++) {
        const int c = gp->gsw[PORT_OPEN_ORDER + i];
        if (c == chapter) {
            return;
        }
        if (c == 0) {
            gp->gsw[PORT_OPEN_ORDER + i] = (u8)chapter;
            return;
        }
    }
}

/* the Rogueport stretch the hub's story is in */
static int stretchOf(int raw) {
    int k = 0;
    while (k + 1 < STRETCH_COUNT && k + 1 < chapterCount() && raw >= kStretchStart[k + 1]) {
        k++;
    }
    return k;
}

static int hubAtRest(void) {
    return gp->gsw0 == kStretchRest[stretchOf(gp->gsw0)];
}

int portOpenApFile(void) {
    return portOpenOn() && (gp->gsw[PORT_OPEN_FLAGS] & PORT_OPEN_FLAG_AP) != 0;
}

/* more chapters done than Rogueport's stretch k has caught up with (an Archipelago file's Rogueport
 * stays where the prologue left it: the apworld opens nothing by chapters done, and its places in
 * those scenes are the client's to check) */
static int catchUpDue(int k) {
    if (portOpenApFile()) {
        return 0;
    }
    return k + 1 < STRETCH_COUNT && k + 1 < chapterCount() && chaptersDone() > k;
}

/* Rogueport's story at rest with nothing to catch up on: a room it shares
 * with a chapter's way in can be that chapter's */
static int hubSettled(void) {
    return hubAtRest() && !catchUpDue(stretchOf(gp->gsw0));
}

static int isMap(const char* name) {
    return strncmp(gp->currentMapName, name, strlen(name)) == 0;
}

/* gor_00, the harbor: chapter 5's once it has begun or Mario holds the Old
 * Letter (and Rogueport has no scene of its own going there: Don Pianta's
 * daughter, story 122) */
static int harborIsChapter5(void) {
    if (chapterCount() < 5 || gp->gsw0 == STORY_STG2_44_FINDING_DON_PIANTA) {
        return 0;
    }
    if (trackValue(5) > STORY_STG4_37_TO_THE_PORT) {
        return 1;
    }
    return hubAtRest() && pouchCheckItem(ITEM_OLD_LETTER) > 0;
}

/* a chapter a room's script asked for, for the rest of the visit
 * (portEvtOpenRoomChapter: gor_04's train and blimp attendants) */
static int sRoomChapter;

static int enteredBy(const char* name) {
    return strncmp(gp->beroEnterName, name, sizeof(gp->beroEnterName)) == 0;
}

/* gor_04, the station: the train's (chapter 6) while Mario boards it or has
 * just come off it, the blimp's (chapter 3) otherwise */
static int stationChapter(void) {
    if (chapterCount() >= 6) {
        if (sRoomChapter != 0) {
            return sRoomChapter;
        }
        if (enteredBy("resha_return") || enteredBy("n_bero")) {
            return 6;
        }
    }
    return 3;
}

/* tik_00 and tik_05, the Thousand-Year Door's: chapter 8's once Mario has
 * the goal's Crystal Stars or it has begun, while Rogueport's own story has
 * no scene going there */
static int doorIsChapter8(void) {
    if (chapterCount() < 8 || !hubSettled()) {
        return 0;
    }
    return trackValue(8) > kChapterStart[8] || goalHeld();
}

/* General White's hunt (chapter 7's story 354): in the game it asks round four towns, a scene each, and their main rooms
 * followed chapter 7 for it. Here their own chapters' scenes can still be owed (Twilight Town's gate, the Glitz Pit's
 * egg and Super Hammer), and the round can't end without places those lead to. So White is found and awake as the hunt
 * starts, as an Archipelago file has him, and Goldbob's go-ahead at Poshley Heights is all that is left. Only his
 * family's talk reads chapter 7 there (portOpenStoryCaseNpc); a file in the middle of the hunt goes on the same way. */
static int trackOf(int write);
static int inHunt(void) {
    return chapterCount() >= 7 && trackValue(7) == STORY_STG7_02_MAYOR_BOB;
}

static void huntRoom(void) {
    if (!portOpenOn() || gp->gsw0 < STORY_STG0_19_BLOOPER_BATTLE || !inHunt()) {
        return;
    }
    if (!swGet(GSWF_STG7_WHITE_TWILIGHT_HINT) || !swGet(GSWF_BOM02_GENERAL_WHITE_WOKEN)) {
        swSet(GSWF_STG7_WHITE_TWILIGHT_HINT);
        swSet(GSWF_BOM02_GENERAL_WHITE_WOKEN);
        printf("[open] chapter 7: General White is found and awake: Goldbob's go-ahead is left\n");
        fflush(stdout);
    }
    if (swGet(GSWF_PIK00_GOLDBOB_CANNON_APPROVAL)) {
        printf("[open] chapter 7: story 354 -> 355 (Goldbob's go-ahead given, White awake)\n");
        fflush(stdout);
        setTrackValue(7, STORY_STG7_03_WHERES_WHITE);
    }
}

/* the story a CASE_LESS(step) of an NPC's own script compares: Goldbob, his wife and son at Poshley's station (pik_00) as
 * chapter 7's story has them during the hunt; the room itself, the train's arrival in it too, is chapter 6's */
int portOpenStoryCaseNpc(int story, int step) {
    return gp != NULL && portOpenOn() && inHunt() && isMap("pik_00") && trackOf(0) == 6 && story == trackValue(6) &&
                   (step == STORY_STG6_54_WELCOME_BACK || step == STORY_STG7_02_MAYOR_BOB)
               ? trackValue(7)
               : story;
}

/* the chapter last played, noted (title cards and intermissions read it) unless only peeking */
static void noteSticky(int write, int chapter) {
    if (write) {
        gp->gsw[PORT_OPEN_STICKY] = (u8)chapter;
    }
}

/* the chapter whose story the current map reads; write: note it as the chapter last played */
static int trackOf(int write) {
    const MarioWork* m;
    size_t i;
    int sticky;
    if (!portOpenOn() || gp->gsw0 < STORY_STG0_19_BLOOPER_BATTLE) {
        return 0; /* the prologue is the game's own */
    }
    sticky = gp->gsw[PORT_OPEN_STICKY];
    if (sticky >= 1 && sticky <= chapterCount()) {
        const int v = trackValue(sticky);
        /* the intermission after its boss: Peach's first room (aji_10, whose
         * init turns Mario into her) from the value the boss's map hands
         * over, everywhere from the next */
        if ((v > kInterlude[sticky][0] || (v == kInterlude[sticky][0] && isMap("aji_"))) &&
            v < kInterlude[sticky][1]) {
            return sticky;
        }
    }
    if (chapterCount() >= 8 && trackValue(8) == STORY_STG8_15_GRODUS &&
        (enteredBy("sekai_yami1") || enteredBy("sekai_yami2") || enteredBy("minnnanokoe"))) {
        /* the Shadow Queen's darkness over the world and everyone's voices (las_29 at 400): Rogueport,
         * Petalburg, the Great Tree, Glitzville, Twilight Town, Keelhaul, Poshley, Fahr... entered by those scenes'
         * own ways (sekai_yami1, sekai_yami2, minnnanokoe) read chapter 8's, as their
         * scenes ask (gor_01's init: story 400 and the way in) */
        return 8;
    }
    m = marioGetPtr();
    if (m != NULL && m->characterId != 0) {
        return sticky; /* Peach and Bowser: the chapter they follow */
    }
    if (isMap("gor_00")) {
        if (harborIsChapter5()) {
            noteSticky(write, 5);
            return 5;
        }
        return 0;
    }
    if (isMap("gor_04")) {
        const int c = stationChapter();
        noteSticky(write, (u8)c);
        return c;
    }
    if (isMap("tik_07")) {
        /* the pipe to Fahr Outpost; Rogueport's while its story has a scene
         * there (Peach's mail after the fourth chapter) or is due one */
        if (chapterCount() >= 7 && hubSettled()) {
            noteSticky(write, 7);
            return 7;
        }
        return 0;
    }
    if (isMap("tik_00") || isMap("tik_05")) {
        if (doorIsChapter8()) {
            noteSticky(write, 8);
            return 8;
        }
        return 0;
    }
    for (i = 0; i < sizeof(kMaps) / sizeof(kMaps[0]); i++) {
        if (isMap(kMaps[i].prefix)) {
            if (kMaps[i].chapter <= chapterCount()) {
                noteSticky(write, (u8)kMaps[i].chapter);
                return kMaps[i].chapter;
            }
            return 0;
        }
    }
    if (isMap("sys_")) {
        return sticky; /* a chapter's title card */
    }
    return 0;
}

int portOpenTrack(void) {
    return trackOf(1);
}

/* a room entered since Rogueport last looked (any room: the way back from a
 * chapter goes through its own) */
static char sLastMap[sizeof(((GlobalWork*)0)->currentMapName)];
static int sRoomEntered;
/* a room entered and its story not yet read by apWays: an Archipelago file's way-in jumps (apTrack) are made on
 * that first read only, so every script of the room sees one value. Mid-room, a jump changed the story under a
 * scene already running: muj_01's crew split, waiting at 232 for Mario to walk in, played its Ember fight at 241
 * and wrote 233, the story dropping back (the jump then waits for the next room) */
static int sApRoomRead;
static void muteScene(EventEntry* entry); /* (a joining scene's lines, below) */
static void namelessRoom(void);
static void lockRoom(void);
static void flurrieRoom(void);
static void trainRoom(void);
static void stonesRoom(void);

static void noteRoom(void) {
    static int sLoads = -1;
    if (portPracticeFileLoads() != sLoads) {
        /* a save file loaded: its first room is an entry too, even if the file before was left in the same room */
        sLoads = portPracticeFileLoads();
        memset(sLastMap, 0, sizeof(sLastMap));
        sRoomEntered = 0;
        sApRoomRead = 0;
    }
    if (memcmp(sLastMap, gp->currentMapName, sizeof(sLastMap)) != 0) {
        memcpy(sLastMap, gp->currentMapName, sizeof(sLastMap));
        sRoomEntered = 1;
        sApRoomRead = 1;
        sRoomChapter = 0;
        muteScene(NULL);
        namelessRoom();
        huntRoom();
        lockRoom();
        flurrieRoom();
        trainRoom();
        stonesRoom();
    }
}

/* --- chapter 4 while Doopliss has Mario's name --- */

/* The game keeps Mario in Twilight Town, its trail and the steeple from Doopliss's first battle to his second
 * (stories 201 to 211), because the Superbombomb Vivian waits for lies in town. In the open world it can be anywhere
 * (and so can Vivian, whose Veil or the Ultra Boots the steeple's parrot room then takes): Mario would be shut in for
 * good. So here he may leave from 202 on, by the pipe (usu_00.c) or by fast travel, and outside he is himself: the
 * partners Doopliss took walk with him again, the shadow look is off. They stay noted in PORT_OPEN_AWAY, so back in
 * Twilight they are Doopliss's again and his second battle brings them back as ever (portOpenPartyJoin). */
static int inTwilight(const char* map) {
    return strncmp(map, "usu_", 4) == 0 || strncmp(map, "gra_", 4) == 0 || strncmp(map, "jin_", 4) == 0;
}

static int nameless(void) {
    return portOpenOn() && gp->gsw0 >= STORY_STG0_19_BLOOPER_BATTLE &&
           trackValue(4) >= STORY_STG4_10_02_TRADING_PLACES && trackValue(4) < STORY_STG4_15_02_BACK_TO_NORMAL;
}

int portOpenNamelessMayLeave(void) {
    return nameless() && trackValue(4) >= STORY_STG4_11_SUPERBOMBBOMB_LOST;
}

int portEvtOpenNamelessMayLeave(struct EventEntry* event, int isFirstCall) {
    (void)isFirstCall;
    evtSetValue(event, event->args[0], gp != NULL && portOpenNamelessMayLeave());
    return EVT_RETURN_DONE;
}

/* a map change (seqSetSeq) out of Twilight: the partners he took come along again, one of them out if none was */
void portOpenNamelessMapChange(const char* map) {
    MarioWork* m;
    PouchData* pouch;
    int p, first = 0;
    if (gp == NULL || map == NULL || !nameless() || inTwilight(map) || (m = marioGetPtr()) == NULL ||
        m->characterId != 0) {
        return;
    }
    pouch = pouchGetPtr();
    for (p = 1; p <= 7; p++) {
        if ((gp->gsw[PORT_OPEN_AWAY] & (1 << p)) && !(pouch->partyData[p].flags & POUCH_PARTY_FLAG_JOINED)) {
            pouch->partyData[p].flags |= POUCH_PARTY_FLAG_JOINED;
            first = first != 0 ? first : p;
            printf("[open] nameless: partner %d back outside Twilight Town (to '%s')\n", p, map);
        }
    }
    if (first != 0 && m->currPartySlotId[0] < 0 && m->prevPartyMemberId[0] == 0) {
        m->prevPartyMemberId[0] = (s8)first;
    }
    fflush(stdout);
}

/* a room entered: in Twilight they are Doopliss's again; anywhere else the shadow look goes */
static void namelessRoom(void) {
    MarioWork* m = marioGetPtr();
    PouchData* pouch = pouchGetPtr();
    int p, i;
    if (m == NULL || pouch == NULL || m->characterId != 0 || !nameless()) {
        return;
    }
    if (!inTwilight(gp->currentMapName)) {
        for (i = 0; i < 3; i++) {
            if (m->paperAnimGroupId[i] >= 0) {
                animPoseSetMaterialFlagOff(m->paperAnimGroupId[i], ANIM_MATERIAL_TEV_CALLBACK(10));
            }
        }
        m->flags &= ~MARIO_FLAG_IS_SHADOW_MARIO;
        return;
    }
    for (p = 1; p <= 7; p++) {
        if ((gp->gsw[PORT_OPEN_AWAY] & (1 << p)) && (pouch->partyData[p].flags & POUCH_PARTY_FLAG_JOINED)) {
            pouch->partyData[p].flags &= ~POUCH_PARTY_FLAG_JOINED;
            if (m->prevPartyMemberId[0] == p) {
                m->prevPartyMemberId[0] = 0;
            }
            printf("[open] nameless: partner %d is Doopliss's again (map '%.*s')\n", p,
                   (int)sizeof(gp->currentMapName), gp->currentMapName);
        }
    }
    fflush(stdout);
}

/* jin_04, before Doopliss's first battle: 0 if what frees Mario after it isn't in hand and isn't in Twilight either */
int portEvtOpenNamelessReady(struct EventEntry* event, int isFirstCall) {
    int ok = 1;
    (void)isFirstCall;
    if (gp != NULL && portOpenOn()) {
        ok = portOpenNamelessReady();
        printf("[open] Doopliss: %s\n", ok ? "can be finished" : "not yet: something for after the fight isn't in hand");
        fflush(stdout);
    }
    evtSetValue(event, event->args[0], ok);
    return EVT_RETURN_DONE;
}

/* the shadow rooms' party_kill: 1 if Mario's follower (the egg, Frankly, a Trouble's client) stays. The game has none
 * with him there; in the open world one can be, and was lost for good */
int portEvtOpenKeepFollower(struct EventEntry* event, int isFirstCall) {
    (void)isFirstCall;
    evtSetValue(event, event->args[0], gp != NULL && portOpenOn());
    return EVT_RETURN_DONE;
}

int portEvtOpenRoomChapter(struct EventEntry* event, int isFirstCall) {
    (void)isFirstCall;
    if (gp != NULL && portOpenOn()) {
        noteRoom(); /* (a room just entered: its own visit) */
        sRoomChapter = (int)evtGetValue(event, event->args[0]);
    }
    return EVT_RETURN_DONE;
}

int portEvtOpenWorld(struct EventEntry* event, int isFirstCall) {
    (void)isFirstCall;
    evtSetValue(event, event->args[0], portOpenOn());
    return EVT_RETURN_DONE;
}

/* --- the one-way trips --- */

int portOpenHeldCount(int item) {
    return pouchCheckItem((u32)item);
}

int portOpenPartnerIn(int partner) {
    return partyChkJoin((PartyId)partner) && !portPm64SlotStandIn(partner); /* (Watt alone in her slot: pm64.h) */
}

int portOpenStarsIn(void) {
    return starsHeld();
}

/* each chapter's story as its Crystal Star scene begins (gon_11, mri_01, tou_03, jin_04, muj_12, pik_03, aji_14) */
int portOpenChapterStarDone(int chapter) {
    static const int kStar[8] = {0,
                                 STORY_STG1_17_FATHER_AND_SON_REUNITED,
                                 STORY_STG2_25_AFTER_THE_BOSS_BATTLE,
                                 STORY_STG3_32_BOSS_BATTLE,
                                 STORY_STG4_15_03_THE_RUBY_STAR,
                                 STORY_STG5_33_CORTEZ_AND_THE_TREASURE,
                                 STORY_STG6_53_THE_REAL_GARNET_STAR,
                                 STORY_STG7_20_LORD_CRUMP_DEFEATED};
    if (gp == NULL || chapter < 1 || chapter > 7) {
        return 0;
    }
    return (portOpenOn() ? trackValue(chapter) : (int)gp->gsw0) >= kStar[chapter] ? 1 : 0;
}

int portOpenStarsAnywhere(void) {
    int no = 0;
    return portRandoPoolStars() || portOpenApFile() || (portApFileSlot(&no) != 0 && !no) ? 1 : 0;
}

int portOpenPlaceFound(int type, int offset, int value) {
    if (type == 0 && portRandoPoolStars()) {
        /* (the Crystal Stars' places, the apworld's own words for them: here the chapter's story says it, only with
           something else there; before, the star held did) */
        static const short kPlace[7] = {1711, 1713, 1703, 1715, 1717, 1706, 1707};
        static const unsigned char kValue[7] = {8, 11, 20, 8, 10, 42, 16};
        int c;
        for (c = 0; c < 7; c++) {
            if (offset == kPlace[c] && value == kValue[c]) {
                return portOpenChapterStarDone(c + 1);
            }
        }
    }
    if (type == 0 && offset == PORT_GSW_AP_LOCATIONS_FIRST + 26 && !portOpenApFile()) {
        return portRandoDazzleTaken(value - 1); /* (Dazzle's rewards: in any order, port/rando_pool.h) */
    }
    return type == 0 ? swByteGet(offset) >= value : swGet(offset) != 0;
}

void portOpenStampRead(char* seed, int seedMax, unsigned* pools, int* goal, int* logic) {
    snprintf(seed, (size_t)seedMax, "%s", portOpenFileSeed());
    *pools = portOpenOn() ? gp->gsw[PORT_OPEN_POOLS] : 0;
    /* (from logic version 3 on the byte itself, a hunt's count with its mark: before, a hunt's places were made as for
     * all the Crystal Stars, not as its spoiler log and "Check this seed" have them; those files keep theirs) */
    *goal = portOpenOn() && gp->gsw[PORT_OPEN_LOGIC] >= 3 ? gp->gsw[PORT_OPEN_GOAL] : portOpenFileGoal();
    *logic = portOpenOn() ? gp->gsw[PORT_OPEN_LOGIC] : 0;
}

static unsigned fileBits(int first, int n) {
    unsigned v = 0;
    int i;
    for (i = 0; i < n; i++) {
        v |= swGet(first + i) ? 1u << i : 0;
    }
    return v;
}

static void fileBitsSet(int first, int n, unsigned v) {
    int i;
    for (i = 0; i < n; i++) {
        if (v & (1u << i)) {
            swSet(first + i);
        } else {
            swClear(first + i);
        }
    }
}

void portOpenRulesRead(PortOpenRules* out) {
    const int on = portOpenOn();
    out->logic = on ? gp->gsw[PORT_OPEN_LOGIC] : 0;
    out->level = on ? gp->gsw[PORT_OPEN_RULES] : 0;
    out->tricks = on ? gp->gsw[PORT_OPEN_RULES + 1] : 0;
    out->extra = on ? gp->gsw[PORT_OPEN_RULES + 2] : 0;
    out->entrances = on ? gp->gsw[PORT_OPEN_RULES + 3] : 0;
    out->finds = on ? fileBits(PORT_GSWF_RANDO_FINDS_FIRST, 10) : 0;
    out->designs = on ? fileBits(PORT_GSWF_RANDO_FINDS_FIRST + 10, 8) : 0;
}

/* The chapter gates (pc_world.h's pcGateRegions, in its order): each sewer pipe room and its pipe, and the
 * chapter's first room and the pipe Mario comes out of there (the rooms' own BeroEntry tables) */
static const struct {
    const char* sewer;
    const char* sewerPipe;
    const char* room;
    const char* roomPipe;
} kGates[4] = {
    {"tik_02", "dokan", "hei_00", "dokan_2"},
    {"tik_03", "dokan", "win_06", "dokan1"},
    {"tik_08", "dokan", "usu_00", "dokan_1"},
    {"tik_07", "dokan__1", "bom_00", "dokan"},
};

/* each gate's chapter, and the title cards' entrances in sys_01 (sys.c's evt_start: a card, then the chapter's
 * first room) */
static const int kGateChapter[4] = {1, 2, 4, 7};
static const char* const kTitleCard[9] = {"prologue", "stg_1", "stg_2", "stg_3", "stg_4",
                                          "stg_5",    "stg_6", "stg_7", "stg_8"};

/* a chapter not begun yet: its way in shows its title card first */
static int notBegun(int chapter) {
    return trackValue(chapter) <= kChapterStart[chapter];
}

static int toCard(const char* map, const char* bero, int chapter) {
    return strcmp(map, "sys_01") == 0 && bero != NULL && strcmp(bero, kTitleCard[chapter]) == 0;
}

static int openGate(const char** map, const char** bero) {
    int g;
    for (g = 0; g < 4; g++) {
        /* into a chapter, from its gate's pipe room (or to its title card the first time): the chapter this gate
         * leads to, through that chapter's own title card while it hasn't begun */
        if (isMap(kGates[g].sewer) && (strcmp(*map, kGates[g].room) == 0 || toCard(*map, *bero, kGateChapter[g]))) {
            const int to = portOpenGateTarget(g);
            if (to >= 0 && to < 4 && to != g) {
                if (notBegun(kGateChapter[to])) {
                    *map = "sys_01";
                    *bero = kTitleCard[kGateChapter[to]];
                } else {
                    *map = kGates[to].room;
                    *bero = kGates[to].roomPipe;
                }
            }
            return 1;
        }
        /* back out of a chapter's first room: to the gate whose pipe leads there */
        if (isMap(kGates[g].room) && strcmp(*map, kGates[g].sewer) == 0) {
            int from;
            for (from = 0; from < 4; from++) {
                if (portOpenGateTarget(from) == g) {
                    break;
                }
            }
            if (from < 4 && from != g) {
                *map = kGates[from].sewer;
                *bero = kGates[from].sewerPipe;
                if (strcmp(*map, "tik_07") == 0 && !swGet(GSWF_TIK07_BIG_BLOCK_BROKEN)) {
                    /* its stone, broken from the other side only (the Ultra Hammer), would shut Mario in */
                    swSet(GSWF_TIK07_BIG_BLOCK_BROKEN);
                    printf("[open] tik_07: its stone is gone: Mario comes out behind it\n");
                    fflush(stdout);
                }
            }
            return 1;
        }
    }
    return 0;
}

/* The rides (pc_doors.h's pcRides, in its order: the blimp, Flavio's ship, the train): a departure is the ride's
 * own map change from its station, to its first stop or its title card */
static int rideLeaving(const char* map, const char* bero) {
    if (isMap("gor_04") && (strcmp(map, "tou_20") == 0 || strcmp(map, "tou_00") == 0)) {
        return 0;
    }
    if (isMap("gor_00") && (strcmp(map, "muj_20") == 0 || toCard(map, bero, 5))) {
        return 1;
    }
    if (isMap("gor_04") &&
        (toCard(map, bero, 6) || (strcmp(map, "rsh_02_a") == 0 && bero != NULL && strcmp(bero, "nidome_start") == 0))) {
        return 2;
    }
    return -1;
}

/* where ride `ride`'s departure goes, by its chapter's story now (its scripts' own choice, made for the ride it
 * stands in for): the first time through its chapter's title card */
static void rideArrival(int ride, const char** map, const char** bero) {
    /* the Excess Express's morning, afternoon and night cars, by chapter 6's story (as the game's event table) */
    static const struct {
        int from;
        const char* car;
    } kCars[] = {{STORY_STG6_45_DAY_3_STARTS, "rsh_02_a"},          {STORY_STG6_44_END_OF_DAY_2, "rsh_02_c"},
                 {STORY_STG6_26_ZIP_TOAD_CAUGHT, "rsh_02_b"},       {STORY_STG6_21_DAY_2, "rsh_02_a"},
                 {STORY_STG6_13_TALK_TO_THE_CONDUCTOR, "rsh_02_c"}, {STORY_STG6_07_SYLVIA, "rsh_02_b"},
                 {STORY_STG6_00_START, "rsh_02_a"}};
    int i;
    switch (ride) {
    case 0: /* gor_04's evt_hikousen */
        if (trackValue(3) < STORY_STG3_00_WELCOME_TO_GLITZVILLE) {
            *map = "tou_20";
            *bero = "start";
        } else {
            *map = "tou_00";
            *bero = NULL;
        }
        break;
    case 1: /* gor_00's departure: chapter 4's last scene hands over to the card (STG4_END), then the sailing */
        if (trackValue(5) < STORY_STG5_00_LOGBOOK) {
            setTrackValue(5, STORY_STG4_END_OFF_TO_THE_KEYS);
            *map = "sys_01";
            *bero = kTitleCard[5];
        } else {
            *map = "muj_20";
            *bero = "";
        }
        break;
    default: /* gor_04's evt_train: what the ride sets before it leaves */
        if (trackValue(6) >= STORY_STG6_56_ROGUEPORT_STATION) {
            swSet(GSWF_RSH_NEW_RIDE_PENDING);
        }
        swClear(GSWF_TRAIN_RETURN_TRIP);
        swSet(GSWF_TRAIN_DEPARTED);
        swByteSet(GSW_TRAIN_LEG, 0);
        swClear(GSWF_TRAIN_ARRIVED_ROGUEPORT);
#if VERSION >= VERSION_JP
        swClear(GSWF_TRAIN_ARRIVED_POSHLEY);
#endif
        swClear(GSWF_TRAIN_AT_ROGUEPORT);
#if VERSION >= VERSION_JP
        swClear(GSWF_TRAIN_AT_POSHLEY);
#endif
        if (trackValue(6) < STORY_STG6_00_START) {
            *map = "sys_01";
            *bero = kTitleCard[6];
        } else if (trackValue(6) < STORY_STG6_54_WELCOME_BACK) {
            /* back aboard in the middle of the first ride (Mario left it by a trip): the car the story is in, whose
             * doors lead on to where the train is; the attendant's own way in is for the rides after it */
            for (i = 0; trackValue(6) < kCars[i].from; i++) {
            }
            *map = kCars[i].car;
            *bero = "e_bero";
        } else {
            *map = "rsh_02_a";
            *bero = "nidome_start";
        }
        break;
    }
}

static int openRide(const char** map, const char** bero) {
    const int ride = rideLeaving(*map, *bero);
    int to;
    if (ride < 0) {
        return 0;
    }
    to = portOpenRideTarget(ride);
    if (to >= 0 && to <= 2 && to != ride) {
        rideArrival(to, map, bero);
        printf("[open] ride %d leads to ride %d's destination: %s\n", ride, to, *map);
        fflush(stdout);
    }
    return 1;
}

/* chapter 6's train by the ways the game never offers before its end. Poshley Heights is open early here (tik_17's pipe),
 * and pik_00's door leads straight into a car, past the title card and the attendant's question: from there the ride
 * begins as from Rogueport (portEvtOpenStationDoor asked first), or goes on where it is. So does the attendant in
 * Rogueport with a ride left half way. */
static int trainWay(const char** map, const char** bero) {
    const int t = trackValue(6);
    if (isMap("pik_00") ? t >= STORY_STG6_48_01_ARRIVING_AT_POSHLEY || strcmp(*map, "rsh_01_a") != 0 || *bero == NULL ||
                              strcmp(*bero, "s_bero") != 0
                        : rideLeaving(*map, *bero) != 2 || t < STORY_STG6_00_START || t >= STORY_STG6_54_WELCOME_BACK) {
        return 0;
    }
    rideArrival(2, map, bero);
    printf("[open] aboard the train from %s: story %d, to %s\n", gp->currentMapName, t, *map);
    fflush(stdout);
    return 1;
}

static int wayMoved(const char* room, const char* map, const char* bero);

/* Chapter 4's story goes through the trail's first room (gra_00) twice: Doopliss stops Mario there once he has his name
 * (202 to 203: Vivian's scenes in town begin), and asks for the name there (209 to 210: the Ruby Star's battle). Town's
 * east gate leads to that room in the game; by a mixed way it lies behind another door, and what opens that one can wait
 * at Vivian or at the star. So at those two steps the gate leads to it as in the game. Neither asks for anything but the
 * battle or the name, so whatever the gate leads to on this file is only a moment away again. */
static int dooplissWaits(void) {
    const int t = trackValue(4);
    return (t == STORY_STG4_11_SUPERBOMBBOMB_LOST || t == STORY_STG4_13_04_THE_LETTER_P) &&
           wayMoved("usu_01", "gra_00", "w_bero");
}

static int dooplissGate(const char* map, const char* bero) {
    if (map == NULL || bero == NULL) {
        return 0;
    }
    if (isMap("usu_01") && strcmp(map, "gra_00") == 0 && strcmp(bero, "w_bero") == 0 && dooplissWaits()) {
        printf("[open] Twilight Town's gate leads to the trail: Doopliss waits (story %d)\n", trackValue(4));
        fflush(stdout);
        return 1;
    }
    /* and back to town while he has the name (a lost guess throws Mario out there), as in the game: town has its own
     * pipe, the door this one leads to on the file may be one he hasn't opened yet */
    if (isMap("gra_00") && strcmp(map, "usu_01") == 0 && strcmp(bero, "e_bero") == 0 &&
        trackValue(4) >= STORY_STG4_11_SUPERBOMBBOMB_LOST && trackValue(4) <= STORY_STG4_14_NAME_GUESSING &&
        wayMoved("usu_01", "gra_00", "w_bero")) {
        printf("[open] the trail's way out leads to Twilight Town (story %d)\n", trackValue(4));
        fflush(stdout);
        return 1;
    }
    return 0;
}

/* seqSetSeq's map change, through the file's entrance shuffle: the chapter gates, the rides, the room doors and
 * the ways between areas. Not in the prologue (the game's own) nor for Peach or Bowser. */
void portOpenGate(const char** map, const char** bero) {
    const MarioWork* m;
    unsigned entrances;
    if (gp == NULL || *map == NULL || !portOpenOn() || gp->gsw0 < STORY_STG0_19_BLOOPER_BATTLE) {
        return;
    }
    m = marioGetPtr();
    if (m != NULL && m->characterId != 0) {
        return;
    }
    entrances = gp->gsw[PORT_OPEN_RULES + 3];
    if ((isMap("pik_00") || !(entrances & PORT_OPEN_ENTRANCE_TRANSPORTS)) && trainWay(map, bero)) {
        return;
    }
    if (entrances == 0) {
        return;
    }
    if ((entrances & PORT_OPEN_ENTRANCE_GATES) && openGate(map, bero)) {
        return;
    }
    if ((entrances & PORT_OPEN_ENTRANCE_TRANSPORTS) && openRide(map, bero)) {
        return;
    }
    if ((entrances & PORT_OPEN_ENTRANCE_MIX) && isMap("mri_00") && strcmp(*map, "win_03") == 0) {
        /* the tree's sealed door found, the way out goes straight to Flurrie's scenes (bero_lostitem). By a mixed way
         * Mario goes back as he came: they wait in Boggly Woods for his own visit */
        portOpenDoorLead(gp->currentMapName, "win_01", "n_bero", map, bero);
        return;
    }
    if ((entrances & PORT_OPEN_ENTRANCE_MIX) && isMap("usu_00") && strcmp(*map, "gra_06") == 0) {
        /* Doopliss has Mario's name, and the witches' scene puts Mario back before the steeple (usu00_3witch_event). He
         * may have come into it by another area's door, without what the trail asks for: back to the door he came by */
        portOpenDoorLead("jin_00", "gra_06", "n_bero", map, bero);
        return;
    }
    if ((entrances & PORT_OPEN_ENTRANCE_MIX) && dooplissGate(*map, *bero)) {
        return;
    }
    if (entrances & (PORT_OPEN_ENTRANCE_ROOMS | PORT_OPEN_ENTRANCE_MIX)) {
        portOpenDoorLead(gp->currentMapName, *map, *bero, map, bero);
    }
}

int portEvtOpenStationDoor(struct EventEntry* event, int isFirstCall) {
    const char* say = NULL;
    (void)isFirstCall;
    if (gp != NULL && portOpenOn() && gp->gsw0 >= STORY_STG0_19_BLOOPER_BATTLE && trackValue(6) < STORY_STG6_00_START) {
        if (pouchCheckItem(ITEM_TRAIN_TICKET) == 0) {
            say = "train_05"; /* (the attendant's own words) */
        } else if (!portOpenTripCanEnd(1)) {
            say = "pc_open_trip_train";
        }
        printf("[open] the train at Poshley's station, chapter 6 not begun: %s\n", say != NULL ? say : "aboard");
        fflush(stdout);
    }
    evtSetValue(event, event->args[0], say != NULL ? (EvtWord)say : 0);
    return EVT_RETURN_DONE;
}

/* Boarded and nothing done yet (282), Mario is off the train again: he left by a trip, having come aboard without what
 * the ride needs (0.7.0 let him in at Poshley's station). The chapter waits for its start as before, with its title card
 * and first scene, and the attendant asks again. */
static void trainRoom(void) {
    if (portReplayActive() || trackValue(6) != STORY_STG6_00_START || isMap("rsh_") || isMap("sys_")) {
        return;
    }
    printf("[open] chapter 6: story %d -> %d (off the train before the ride began)\n", STORY_STG6_00_START,
           kChapterStart[6]);
    fflush(stdout);
    setTrackValue(6, kChapterStart[6]);
}

int portOpenWayHome(void) {
    return gp != NULL && portOpenOn();
}

int portOpenMixed(void) {
    return gp != NULL && portOpenOn() && gp->gsw[PORT_OPEN_RULES + 3] != 0;
}

/* a way between areas was moved: the door bero of map, as the game's room `room` leads to it */
static int wayMoved(const char* room, const char* map, const char* bero) {
    const char *toMap = NULL, *toBero = NULL;
    return portOpenMixed() && (gp->gsw[PORT_OPEN_RULES + 3] & PORT_OPEN_ENTRANCE_MIX) &&
           portOpenDoorLead(room, map, bero, &toMap, &toBero);
}

int portEvtOpenPoshleyPipe(struct EventEntry* event, int isFirstCall) {
    const int moved = gp != NULL && wayMoved("pik_01", "tik_17", "dokan_1");
    (void)isFirstCall;
    if (moved && !swGet(GSWF_TIK17_PIPE_PIK_OPEN)) {
        printf("[open] pik_01: the pipe is there (a mixed way leads out of it)\n");
        fflush(stdout);
    }
    evtSetValue(event, event->args[0], moved || swGet(GSWF_TIK17_PIPE_PIK_OPEN));
    return EVT_RETURN_DONE;
}

/* Flurrie's scenes in Boggly Woods wait for the Great Tree's sealed door to be found (story 76), the room next to them in
 * the game. By a mixed way it can lie anywhere, past what asks for Flurrie herself too: they begin without it. */
static void flurrieRoom(void) {
    if (isMap("win_03") && trackOf(0) == 2 && trackValue(2) >= STORY_STG2_00_BOGGLY_WOODS &&
        trackValue(2) < STORY_STG2_03_02_SEALED_ENTRANCE_2 && wayMoved("win_01", "mri_00", "w_bero")) {
        printf("[open] chapter 2: story %d -> %d (the Great Tree's way leads elsewhere)\n", trackValue(2),
               STORY_STG2_03_02_SEALED_ENTRANCE_2);
        fflush(stdout);
        setTrackValue(2, STORY_STG2_03_02_SEALED_ENTRANCE_2);
    }
}

int portOpenMystery(void) {
    if (gp == NULL) {
        return 0;
    }
    if (portOpenOn()) {
        return (gp->gsw[PORT_OPEN_RULES + 2] & PORT_OPEN_X_MYSTERY) != 0;
    }
    return portRandoRunMystery();
}

void portOpenStampRules(const PortOpenRules* rules) {
    if (gp == NULL || !portOpenOn()) {
        return;
    }
    gp->gsw[PORT_OPEN_RULES] = (u8)rules->level;
    gp->gsw[PORT_OPEN_RULES + 1] = (u8)rules->tricks;
    gp->gsw[PORT_OPEN_RULES + 2] = (u8)rules->extra;
    gp->gsw[PORT_OPEN_RULES + 3] = (u8)rules->entrances;
    fileBitsSet(PORT_GSWF_RANDO_FINDS_FIRST, 10, rules->finds);
    fileBitsSet(PORT_GSWF_RANDO_FINDS_FIRST + 10, 8, rules->designs);
    printf("[open] file's rules: level %u, tricks %u, extra %u, entrances %u, finds %u, designs %u\n", rules->level,
           rules->tricks, rules->extra, rules->entrances, rules->finds, rules->designs);
    fflush(stdout);
}

/* Flavio's ship (gor_00, at story 228), the train attendant (gor_04) and the
 * Fahr Outpost mayor's cannon (bom_01) ask before the trip. Flavio's and the
 * mayor's scenes come only before their trip; the attendant's every ride,
 * and only the first (chapter 6 not begun yet) has no way back. */
int portEvtOpenTripReady(struct EventEntry* event, int isFirstCall) {
    int trip = (int)evtGetValue(event, event->args[0]);
    int ok = 1;
    (void)isFirstCall;
    /* the rides shuffled (pcRides: 0 the blimp, 1 the ship, 2 the train; the blimp's attendant asks as trip 3):
     * the trip is where the ride leads now */
    if (portOpenOn() && trip != 2 && (gp->gsw[PORT_OPEN_RULES + 3] & PORT_OPEN_ENTRANCE_TRANSPORTS)) {
        static const int kRideOfTrip[4] = {1, 2, -1, 0}, kTripOfRide[3] = {-1, 0, 1};
        const int ride = trip >= 0 && trip <= 3 ? kRideOfTrip[trip] : -1;
        const int to = ride >= 0 ? portOpenRideTarget(ride) : -1;
        trip = to >= 0 && to <= 2 ? kTripOfRide[to] : trip;
    }
    if (portOpenOn() && trip >= 0 && trip <= 2 && (trip != 1 || trackValue(6) == kChapterStart[6])) {
        ok = portOpenTripCanEnd(trip);
        printf("[open] trip %d (%s): %s\n", trip, trip == 0 ? "the ship" : trip == 1 ? "the train" : "the moon",
               ok ? "can be finished" : "not yet: something on the way isn't in hand");
        fflush(stdout);
    }
    evtSetValue(event, event->args[1], ok);
    return EVT_RETURN_DONE;
}

/* Rogueport's own story: on entering one of its rooms while it rests, the
 * next stretch if a chapter more is done (once per room: the room's scripts
 * all see one value) */
static void hubCatchUp(void) {
    int k;
    if (!sRoomEntered) {
        return;
    }
    sRoomEntered = 0;
    k = stretchOf(gp->gsw0);
    if (gp->gsw0 == kStretchRest[k] && catchUpDue(k)) {
        printf("[open] Rogueport: %d chapters done, stretch %d (story %d -> %d, map '%.*s')\n", chaptersDone(), k + 1,
               gp->gsw0, kStretchStart[k + 1], (int)sizeof(gp->currentMapName), gp->currentMapName);
        fflush(stdout);
        gp->gsw0 = kStretchStart[k + 1];
    }
}

/* What a chapter's way in needs that the game sets in a scene the open world never plays: Rogueport's stretch
 * stops where the next chapter's way in starts, and the chapter's own story starts after the scenes there
 * (kChapterStart), so neither plays them. Each is set as its room reads its chapter's story, before the room's
 * scripts look at it (old files too). (Chapter 8's door in tik_00 is its script's own: tik_00.c's
 * evt_door_stg7_open.) */
static const struct {
    const char* map;
    int chapter;
    int flag;
} kWayInFlags[] = {
    /* tik_03's secret passage to the Boggly Woods pipe: Punio's switch opens it in his scene (story 67 to 68);
     * chapter 2 starts at 70, the pipe at the passage's far end (#65) */
    {"tik_03", 2, GSWF_TIK03_SECRET_DOOR_OPEN},
};

static void wayInFlags(int chapter) {
    size_t i;
    for (i = 0; i < sizeof(kWayInFlags) / sizeof(kWayInFlags[0]); i++) {
        if (kWayInFlags[i].chapter == chapter && isMap(kWayInFlags[i].map) && !swGet(kWayInFlags[i].flag)) {
            swSet(kWayInFlags[i].flag);
            printf("[open] chapter %d's way in: flag %d set (%s)\n", chapter, kWayInFlags[i].flag, kWayInFlags[i].map);
            fflush(stdout);
        }
    }
}

/* --- Archipelago's open world: each way in as the TTYD apworld's logic has it (open_world.h) --- */

static void apFlag(int flag, int when, const char* what) {
    if (when && !swGet(flag)) {
        swSet(flag);
        printf("[open] archipelago: %s (flag %d)\n", what, flag);
        fflush(stdout);
    }
}

static void apTrack(int chapter, int value, const char* what) {
    printf("[open] archipelago: chapter %d: story %d -> %d (%s)\n", chapter, trackValue(chapter), value, what);
    fflush(stdout);
    setTrackValue(chapter, value);
}

/* As a room reads the story: what the apworld counts as a way in, where the game would wait for a scene
 * its items came instead of. (The apworld's rules: Regions.py and StateLogic.py; the checker of the two:
 * tools/port/ap_open_check.py.) */
static void apWays(void) {
    int t, entry;
    if (!portOpenApFile() || gp->gsw0 < STORY_STG0_19_BLOOPER_BATTLE) {
        return;
    }
    entry = sApRoomRead; /* (the room's first read: the story jumps below only then) */
    sApRoomRead = 0;
    /* the west side (StateLogic.westside): the Contact Lens in hand is Zess T.'s, delivered (gor_01.c's
     * nancy_init: she stands aside from the gate once it is) */
    apFlag(GSWF_GOR01_LENS_DELIVERED, pouchCheckItem(ITEM_CONTACT_LENS) > 0, "the Contact Lens: Zess T. stands aside");
    /* Hooktail's Castle (hooktails_castle: the two stones): hei_00 shows a stone's socket only once the stone
     * was taken where the game has it (GSWF_HEI_*_STONE_TAKEN, hei_01's Koops waits for both too) */
    apFlag(GSWF_HEI_SUN_STONE_TAKEN, pouchCheckItem(ITEM_SUN_STONE) > 0, "the Sun Stone in hand: its socket shows");
    apFlag(GSWF_HEI_MOON_STONE_TAKEN, pouchCheckItem(ITEM_MOON_STONE) > 0, "the Moon Stone in hand: its socket shows");
    /* chapter 5, the way from the sewers (the blue pipe, tik_17 to muj_02): the island as the ship leaves Mario
     * on it (story 232), not a chapter waiting for Flavio's ship */
    t = trackValue(5);
    if (entry && t < STORY_STG5_11_DESERTED_ISLAND && isMap("muj_02") && enteredBy("dokan_1")) {
        apTrack(5, STORY_STG5_11_DESERTED_ISLAND, "landed by the sewers' pipe");
        t = STORY_STG5_11_DESERTED_ISLAND;
    }
    /* Pirate's Grotto (pirates_grotto: Yoshi, Bobbery, the Skull Gem, the boots): with Bobbery in the party and
     * the Skull Gem in hand, the island's story is at Skull Rock (muj_05's marco_talk, story 241: the gem goes
     * in) instead of before Bobbery's rescue and Flavio's lending it */
    if (entry && t >= STORY_STG5_11_DESERTED_ISLAND && t < STORY_STG5_18_03_MARCOS_JEWEL &&
        portOpenPartnerIn(PARTNER_BOBBERY) && pouchCheckItem(ITEM_SKULL_GEM) > 0) {
        apTrack(5, STORY_STG5_18_03_MARCOS_JEWEL, "Bobbery and the Skull Gem: Skull Rock");
    }
    /* the moon (moon: Bobbery and the Goldbob Guide): Mayor Dour's hunt for General White (story 354) asks
     * around four other chapters' towns before White sleeps in Fahr Outpost. Here White is awake when the
     * hunt starts (huntRoom), so Goldbob's go-ahead (pik_00) is all it waits for, and the Goldbob Guide in hand is that
     * go-ahead (pik_00 and bom_02 move the story to 355 once both are in) */
    if (trackValue(7) == STORY_STG7_02_MAYOR_BOB && entry && pouchCheckItem(ITEM_GOLDBOB_GUIDE) > 0) {
        apFlag(GSWF_PIK00_GOLDBOB_CANNON_APPROVAL, 1, "the Goldbob Guide: Goldbob's go-ahead for the cannon");
        apTrack(7, STORY_STG7_03_WHERES_WHITE, "the cannon's go-ahead");
    }
}

int portOpenChapterStory(int chapter) {
    return portOpenOn() && chapter >= 1 && chapter <= 8 ? trackValue(chapter) : 0;
}

int portOpenChapterBegun(int chapter) {
    return portOpenOn() && chapter >= 1 && chapter <= 8 && trackValue(chapter) > kChapterStart[chapter];
}

int portStoryMomentReached(int story) {
    return gp != NULL && portOpenOn() && story <= STORY_STG0_END_TO_STAGE_1 ? gp->gsw0 >= story : portStoryReached(story);
}

/* tests (the full-seed playthrough, rando_fullrun_pc.c): which story a value is of here (0 Rogueport's, the game's
 * own word; else a chapter's track), with the room it happens in (a chapter's own room is that chapter's, Peach's
 * aji_ rooms the chapter whose range the value is in); the story now of that track */
int portOpenMapChapter(const char* map) {
    size_t i;
    for (i = 0; map != NULL && i < sizeof(kMaps) / sizeof(kMaps[0]); i++) {
        if (strncmp(map, kMaps[i].prefix, strlen(kMaps[i].prefix)) == 0) {
            return kMaps[i].chapter;
        }
    }
    return 0;
}

int portOpenStoryTrackOf(int value, const char* map) {
    int c, range = 0, k;
    for (c = 1; c <= 8; c++) {
        if (value >= kChapterStart[c] && (c == 8 || value < kChapterStart[c + 1])) range = c;
    }
    c = portOpenMapChapter(map);
    if (c != 0 && strncmp(map, "aji_", 4) != 0) {
        return c;
    }
    if (c != 0) {
        return range != 0 ? range : c; /* (Peach's rooms: the chapter she follows) */
    }
    for (k = 0; k < STRETCH_COUNT; k++) {
        if (value >= kStretchStart[k] && value <= kStretchRest[k]) return 0;
    }
    return range; /* (a Rogueport room past its stretch: the chapter whose story it is, the harbour's ship chapter 5's) */
}

void portOpenSetChapterStory(int chapter, int value) {
    if (portOpenOn() && chapter >= 1 && chapter <= 8) setTrackValue(chapter, value);
}

int portOpenStoryTaken(int chapter, int value) {
    if (gp == NULL || !portOpenOn() || chapter < 1 || chapter > 8 || value <= trackValue(chapter) ||
        value > (chapter < 8 ? kChapterStart[chapter + 1] : STORY_STG9_END_ROGUEPORT)) {
        return 0;
    }
    if (value >= kInterlude[chapter][0] && value < kInterlude[chapter][1]) {
        return 0; /* (inside Peach's and Bowser's turn every room reads it: their own to play, taken once it's over) */
    }
    printf("[open] chapter %d: story %d -> %d (another player's file is further)\n", chapter, trackValue(chapter), value);
    fflush(stdout);
    if (trackValue(chapter) < kChapterDone[chapter] && value >= kChapterDone[chapter]) {
        noteDone(chapter);
    }
    setTrackValue(chapter, value);
    return 1;
}

int portOpenInInterlude(void) {
    int c;
    if (!portOpenOn()) return 0;
    for (c = 1; c <= 7; c++) {
        if (c <= chapterCount() && trackValue(c) >= kInterlude[c][0] && trackValue(c) < kInterlude[c][1]) return c;
    }
    return 0;
}

int portOpenInterludeEnd(int chapter) {
    return chapter >= 1 && chapter <= 8 ? kInterlude[chapter][1] : 0;
}

int portOpenStoryNow(int track) {
    if (gp == NULL || !portOpenOn()) return 0;
    return track >= 1 && track <= 8 ? trackValue(track) : gp->gsw0;
}

/* Chests whose room marks them opened once the chapter's story is past their own step (the game's order: no one
 * comes back to them later). Here the story can pass the step first: Paper Mode takes Mario through gon_03's bars
 * to its Castle Key (story 46) before gon_07's Black Key chest (43) or gon_06's black chest (45); gon_05's key (53)
 * can come before gon_12's (51). While such a chest is shut its room reads the story as just before its step, so
 * the room keeps it shut and its own scene gives what it holds; the step its scene then writes keeps the story
 * where it is (portOpenStorySet). */
static const struct {
    const char* map;
    int chapter, step, flag;
} kChestSteps[] = {
    {"gon_06", 1, STORY_STG1_13_01_01_PAPER_MAGE_2, GSWF_GON06_BLACK_CHEST_OPENED},
    {"gon_07", 1, STORY_STG1_13_A_SUSPICIOUS_ROOM, GSWF_GON07_BLACK_KEY_CHEST_OPENED},
    {"gon_12", 1, STORY_STG1_15_01_KEY_3, GSWF_GON12_CASTLE_KEY_CHEST_OPENED},
};

/* the chest step of this room still shut with the chapter's story past it, or -1 */
static int chestStepHere(int chapter) {
    size_t i;
    for (i = 0; i < sizeof(kChestSteps) / sizeof(kChestSteps[0]); i++) {
        if (kChestSteps[i].chapter == chapter && isMap(kChestSteps[i].map) && !swGet(kChestSteps[i].flag) &&
            trackValue(chapter) >= kChestSteps[i].step) {
            return (int)i;
        }
    }
    return -1;
}

/* --- a key's place the story passed, and a used lock the story fell below --- */

/* Rooms that make a key only while the chapter's story is below a step (or at one). In the open world another key, or
 * another way round, passes that step first and the place was gone for good. So while the place isn't taken, that one
 * compare reads the story just before its step (or at it); every other compare of the room, its lock's too, reads the
 * story as it is. Taking it writes `written`, which must not take the story back (portOpenStorySet). */
enum { KEY_IF_LESS, KEY_IF_EQUAL, KEY_CASE_LESS, KEY_CASE_EQUAL };
enum { PAPER_TAKEN = 6036, /* (the Dubious Paper's place) */
       YOSHI_PLACE = 6079 }; /* (the Glitz Pit's egg) */
static const struct {
    const char* map;
    int chapter, kind, step, written, flag;
} kKeyPlaces[] = {
    {"gon_04", 1, KEY_IF_LESS, STORY_STG1_12_01_KEY, STORY_STG1_12_01_KEY, 6006},
    {"gon_03", 1, KEY_IF_LESS, STORY_STG1_13_02_KEY_2, STORY_STG1_13_02_KEY_2, 6002},
    {"gon_05", 1, KEY_IF_LESS, STORY_STG1_15_03_KEY_4, STORY_STG1_15_03_KEY_4, 6009},
    {"tou_01", 3, KEY_CASE_EQUAL, STORY_STG3_20_00_MAJORS_8TH_PLACE, STORY_STG3_20_01_SUPER_HAMMER, 6026},
    {"tou_10", 3, KEY_IF_LESS, STORY_STG3_20_04_CONFISCATED, STORY_STG3_20_04_CONFISCATED, PAPER_TAKEN},
    {"tou_01", 3, KEY_IF_EQUAL, STORY_STG3_20_06_RAWK_HAWKS_WARNING, STORY_STG3_20_07_STORAGE_KEY, 6027},
    {"tou_02", 3, KEY_IF_EQUAL, STORY_STG3_20_13_MAJORS_1ST_PL, STORY_STG3_20_14_LOBBY_POSTER, 6028},
    {"gra_02", 4, KEY_IF_LESS, STORY_STG4_03_SHOP_KEY, STORY_STG4_03_SHOP_KEY, 6041},
    {"jin_00", 4, KEY_IF_LESS, STORY_STG4_09_04_KEY, STORY_STG4_09_04_KEY, 6046},
    {"hom_00", 6, KEY_CASE_LESS, STORY_STG6_28_STATION_KEY_OBTAINED, STORY_STG6_28_STATION_KEY_OBTAINED, 6118},
    {"eki_02", 6, KEY_IF_LESS, STORY_STG6_31_KEY, STORY_STG6_31_KEY, 6059},
    {"eki_05", 6, KEY_IF_LESS, STORY_STG6_36_SPRING_JUMP, STORY_STG6_36_SPRING_JUMP, GSWF_EKI05_ULTRA_BOOTS_CHEST_OPENED},
    {"eki_05", 6, KEY_IF_LESS, STORY_STG6_37_ELEVATOR_KEY, STORY_STG6_37_ELEVATOR_KEY, 6065},
    /* (a shelf on the train: from the return on it holds nothing, and the room itself marks its place taken) */
    {"rsh_02", 6, KEY_IF_LESS, STORY_STG6_56_ROGUEPORT_STATION, -1, GSWF_RSH02_SHELF_DRIED_SHROOM},
    {"aji_02", 7, KEY_IF_LESS, STORY_STG7_09_ELEVATOR_KEY_A_LIT_FLOOR, STORY_STG7_09_ELEVATOR_KEY_A_LIT_FLOOR,
     GSWF_AJI02_ELEVATOR_KEY_CHEST_OPENED},
    {"aji_04", 7, KEY_IF_EQUAL, STORY_STG7_13_QUIZ_CLEARED, STORY_STG7_14_ELEVATOR_KEY_B, 6069},
    {"las_05", 8, KEY_IF_EQUAL, STORY_STG8_01_1000_DRY_BONES, STORY_STG8_01_01_KEY, 6071},
    {"las_22", 8, KEY_IF_LESS, STORY_STG8_09_KEY, STORY_STG8_09_KEY, 6073},
};
#define KEY_PLACES (sizeof(kKeyPlaces) / sizeof(kKeyPlaces[0]))

static int keyPlaceStory(int story, int step, int kind) {
    static int told;
    size_t i;
    if (gp == NULL || !portOpenOn() || story < step) {
        return story;
    }
    for (i = 0; i < KEY_PLACES; i++) {
        if (kKeyPlaces[i].step != step || kKeyPlaces[i].kind != kind || !isMap(kKeyPlaces[i].map)) {
            continue;
        }
        if (swGet(kKeyPlaces[i].flag) || trackOf(0) != kKeyPlaces[i].chapter ||
            story != trackValue(kKeyPlaces[i].chapter)) {
            return story;
        }
        if (kKeyPlaces[i].flag == PAPER_TAKEN && portOpenPlaceOwn(PAPER_TAKEN)) {
            return story; /* (his own paper, taken before its place had a flag; nothing asks for it later) */
        }
        if (kind == KEY_CASE_EQUAL && pouchCheckItem(ITEM_SUPER_HAMMER) + pouchCheckItem(ITEM_ULTRA_HAMMER) > 0 &&
            portOpenPlaceOwn(kKeyPlaces[i].flag)) {
            return story; /* (his own Super Hammer, handed over before its place had a flag) */
        }
        if (kind == KEY_IF_EQUAL || kind == KEY_CASE_EQUAL) {
            if (story == step) {
                return story;
            }
            story = step;
        } else {
            story = step - 1;
        }
        if (told != (int)i + 1) { /* (a room's script can ask every frame) */
            told = (int)i + 1;
            printf("[open] chapter %d: story %d past an untaken place (flag %d, step %d): there still (map '%s')\n",
                   kKeyPlaces[i].chapter, trackValue(kKeyPlaces[i].chapter), kKeyPlaces[i].flag, step, kKeyPlaces[i].map);
            fflush(stdout);
        }
        return story;
    }
    return story;
}

/* the Pirate's Grotto's floodgate is up: noted as its step comes (7292), as the game keeps no flag of it; in files from
 * before that, the Gate Handle found and gone says so, as nothing else takes it */
enum { FLOODGATE_UP = 7292 };
static int floodgateUp(void) {
    return swGet(FLOODGATE_UP) || (pouchCheckItem(ITEM_GATE_HANDLE) == 0 && portOpenItemPlaceFound(ITEM_GATE_HANDLE));
}

int portOpenStoryIf(int story, int step, int less) {
    if (less && step == STORY_STG5_22_FLOODGATE && story < step && gp != NULL && portOpenOn() &&
        (isMap("dou_03") || isMap("dou_09")) && trackOf(0) == 5 && floodgateUp()) {
        return step; /* (open once it is, whatever the island's story) */
    }
    if (!less && step == STORY_STG5_21_GROTTO_KEY && story != step && gp != NULL && portOpenOn() && isMap("dou_07") &&
        trackOf(0) == 5 && swGet(GSWF_DOU07_EMBER_APPEARED) && !swGet(GSWF_DOU07_BLACK_CHEST_OPENED)) {
        return step; /* (the black chest takes its key once its Ember has appeared: the step it wrote may be kept) */
    }
    if (less && step == STORY_STG3_20_07_00_STORAGE_ROOM_UNLOCKED && story < step && gp != NULL && portOpenOn() &&
        isMap("tou_04") && trackOf(0) == 3 && swGet(GSWF_TOU04_STORAGE_LOCK_OPEN)) {
        return step; /* (the storage room's door: open once its lock is, whatever the ranks' story) */
    }
    return keyPlaceStory(story, step, less ? KEY_IF_LESS : KEY_IF_EQUAL);
}

int portOpenStoryCase(int story, int step, int less) {
    return keyPlaceStory(story, step, less ? KEY_CASE_LESS : KEY_CASE_EQUAL);
}

/* eki_00's lift works from the step eki_05's own Elevator Key writes; the key can come from anywhere here, and Riverside
 * has no other way on or back. With the key in the pouch the lift's own compare reads that step. */
int portOpenStoryIfReached(int story, int step) {
    if (gp != NULL && step == STORY_STG6_37_ELEVATOR_KEY && story < step && portOpenOn() && isMap("eki_00") &&
        trackOf(0) == 6 && pouchCheckItem(ITEM_ELEVATOR_KEY_0x1A) > 0) {
        printf("[open] chapter 6: story %d: the Elevator Key is in hand, the lift takes it\n", story);
        fflush(stdout);
        return step;
    }
    if (gp != NULL && step == STORY_STG4_04_01_PAPER_MAGE_TUBE_MOD && story >= step && portOpenOn() && isMap("usu_01") &&
        trackOf(0) == 4 && !swGet(GSWF_USU01_BLACK_CHEST_OPENED)) {
        /* Twilight Town's black chest: the room marks it opened from its step on, and Flurrie at the straw tepee (188)
         * passes that with the chest still shut. Only this compare: the townsfolk keep the story as it is */
        printf("[open] chapter 4: story %d past Twilight Town's black chest: shut still\n", story);
        fflush(stdout);
        return step - 1;
    }
    return story;
}

/* A chapter's story never goes down: a chest, a switch, a key or a scene taken late writes its own step, and what the
 * chapter needs to come back from there may be used up (a lock's key, the Gate Handle). These writes must go down: */
static const struct {
    const char* prefix;
    int chapter, value, below;
} kMayGoDown[] = {
    /* the Great Tree: each scene waits for exactly the step before it (the elders' cells 94 and 101, the Blue Key's and
       the Super Boots' chests 98 and 105, the floor 106); with a cell's key from elsewhere the story runs ahead of them,
       and what hangs on them comes by playing on from there. Not once the chapter is done. */
    {"mri_", 2, STORY_STG2_14_PUNI_ELDER_FREED, STORY_STG2_27_A_MAIL_FROM_PEACH},
    {"mri_", 2, STORY_STG2_18_JABBLE, STORY_STG2_27_A_MAIL_FROM_PEACH},
    {"mri_", 2, STORY_STG2_20_PUNIO_AND_PETUNI, STORY_STG2_27_A_MAIL_FROM_PEACH},
    {"mri_", 2, STORY_STG2_21_03_SUPER_BOOTS, STORY_STG2_27_A_MAIL_FROM_PEACH},
    {"mri_", 2, STORY_STG2_21_04_ESCAPE, STORY_STG2_27_A_MAIL_FROM_PEACH},
    /* the Glitz Pit's ranks: the promotion and Mr. X's mails come with the rank, once each. A block or a Storage Key from
       elsewhere had taken files up to 0.7.0 past them */
    {"tou_", 3, STORY_STG3_20_MAJORS_10TH, STORY_STG3_30_NEW_CHAMPION},
    {"tou_", 3, STORY_STG3_20_00_MAJORS_8TH_PLACE, STORY_STG3_30_NEW_CHAMPION},
    {"tou_", 3, STORY_STG3_20_05_MAJORS_4TH_PL, STORY_STG3_30_NEW_CHAMPION},
    {"tou_", 3, STORY_STG3_20_13_MAJORS_1ST_PL, STORY_STG3_30_NEW_CHAMPION},
    /* Bobbery freed from his tree: Flavio's cola, Bobbery himself and the Skull Gem hang on the steps after it. In files
       of older logics and Archipelago's the rock can open before; the way back up is lockRoom's */
    {"muj_05", 5, STORY_STG5_15_RUNAWAY_SAILORS, 999},
};

static int sFromScript;
void portOpenStoryScript(int on) {
    sFromScript = on;
}

static int mayGoDown(int chapter, int value) {
    size_t i;
    if (!sFromScript || portReplayActive()) {
        return 1; /* (a scene seen again sets its own story, and puts back the file's) */
    }
    for (i = 0; i < sizeof(kMayGoDown) / sizeof(kMayGoDown[0]); i++) {
        if (kMayGoDown[i].chapter == chapter && kMayGoDown[i].value == value && trackValue(chapter) < kMayGoDown[i].below &&
            strncmp(gp->currentMapName, kMayGoDown[i].prefix, strlen(kMayGoDown[i].prefix)) == 0) {
            return 1;
        }
    }
    return 0;
}

/* was this chapter ever done? (PORT_OPEN_ORDER keeps it, whatever its story says now) */
static int everDone(int chapter) {
    int i;
    for (i = 0; i < 8; i++) {
        if (gp->gsw[PORT_OPEN_ORDER + i] == chapter) {
            return 1;
        }
    }
    return 0;
}

/* a story step written: 1 if the chapter is past it already and keeps its story */
static int keyPlaceSet(int chapter, int value) {
    size_t i;
    for (i = 0; i < KEY_PLACES; i++) {
        if (kKeyPlaces[i].written == value && kKeyPlaces[i].chapter == chapter && isMap(kKeyPlaces[i].map)) {
            swSet(kKeyPlaces[i].flag); /* (taken: also where the seed left the game's own item, whose place has no flag) */
        }
    }
    if (chapter == 5 && (value == STORY_STG5_22_FLOODGATE || trackValue(5) >= STORY_STG5_22_FLOODGATE)) {
        swSet(FLOODGATE_UP); /* (before a step that takes the story back down, too) */
    }
    if (trackValue(chapter) <= value || mayGoDown(chapter, value)) {
        return 0;
    }
    printf("[open] chapter %d: story %d kept (not %d: a step taken late, map '%.*s')\n", chapter, trackValue(chapter),
           value, (int)sizeof(gp->currentMapName), gp->currentMapName);
    fflush(stdout);
    return 1;
}

/* A used lock is never placed again, while its door reads the story: below the lock's step the door is shut for good.
 * Files from before the rules above can be like that; on entering a room their story goes back up to the lock's. */
static const struct {
    const char* prefix;
    int chapter, step, flag;
} kLocks[] = {
    {"gon_", 1, STORY_STG1_12_02_LOCK, GSWF_GON04_DOOR_UNLOCKED},
    {"gon_", 1, STORY_STG1_13_03_LOCK_2, GSWF_GON05_DOOR_A_UNLOCKED},
    {"gon_", 1, STORY_STG1_15_02_LOCK_3, GSWF_GON08_DOOR_UNLOCKED},
    {"gon_", 1, STORY_STG1_15_04_LOCK_4, GSWF_GON05_DOOR_B_UNLOCKED},
    {"usu_", 4, STORY_STG4_04_STORAGE_ROOM_UNLOCKED, GSWF_USU01_STOREROOM_UNLOCKED},
    {"jin_", 4, STORY_STG4_09_05_LOCK, GSWF_JIN00_NORTH_DOOR_UNLOCKED},
    {"hom_", 6, STORY_STG6_29_STATION_DOOR_UNLOCKED, GSWF_HOM00_STATION_DOOR_UNLOCKED},
    {"eki_", 6, STORY_STG6_32_UNLOCKING_THE_DOOR, GSWF_EKI01_DOOR_UNLOCKED},
    {"las_", 8, STORY_STG8_10_LOCK, GSWF_LAS22_DOOR_UNLOCKED},
    {"las_", 8, STORY_STG8_14_LOCK, GSWF_LAS25_DOOR_UNLOCKED},
};

static void lockStory(int chapter, int step) {
    printf("[open] chapter %d: story %d -> %d (its lock is open already, map '%.*s')\n", chapter, trackValue(chapter),
           step, (int)sizeof(gp->currentMapName), gp->currentMapName);
    fflush(stdout);
    setTrackValue(chapter, step);
}

/* The Glitz Pit's storage room (tou_06) and the duct from its attic (tou_05), steps 147 to 152: with Storage Key 1 from
 * elsewhere they come while the ranks are far below. The room then has its own steps, kept beside the story
 * (PORT_OPEN_FLAG_STORAGE), so its places can be had at once, as the logic has it, and the ranks' own scenes (the egg, the
 * Super Hammer, the yellow block) still come; at Rawk Hawk's warning (145) the story takes over from there (lockRoom). */
static int storageStep(void) {
    int s = STORY_STG3_20_07_00_STORAGE_ROOM_UNLOCKED - 1 +
            ((gp->gsw[PORT_OPEN_FLAGS] & PORT_OPEN_FLAG_STORAGE) >> PORT_OPEN_FLAG_STORAGE_SHIFT);
    if (s < STORY_STG3_20_07_00_STORAGE_ROOM_UNLOCKED) {
        s = STORY_STG3_20_07_00_STORAGE_ROOM_UNLOCKED;
    }
    if (s < STORY_STG3_20_10_HIDDEN_STAIRWAY && swGet(GSWF_TOU06_STAIR_SWITCH_HIT)) {
        s = STORY_STG3_20_10_HIDDEN_STAIRWAY;
    }
    if (s < STORY_STG3_20_11_HOLE_IN_THE_FLOOR && swGet(GSWF_TOU06_BIG_BLOCK_BROKEN)) {
        s = STORY_STG3_20_11_HOLE_IN_THE_FLOOR;
    }
    return s;
}

static void storageNote(int step) {
    const int n = step - (STORY_STG3_20_07_00_STORAGE_ROOM_UNLOCKED - 1);
    if (step > storageStep() && step <= STORY_STG3_20_12_JOLENES_SECRET) {
        gp->gsw[PORT_OPEN_FLAGS] = (u8)((gp->gsw[PORT_OPEN_FLAGS] & ~PORT_OPEN_FLAG_STORAGE) |
                                        (n << PORT_OPEN_FLAG_STORAGE_SHIFT));
    }
}

/* Mario in the storage room, or in the duct from its attic, ahead of the chapter's story */
static int storageEarly(void) {
    return trackValue(3) < STORY_STG3_20_07_00_STORAGE_ROOM_UNLOCKED && swGet(GSWF_TOU04_STORAGE_LOCK_OPEN) &&
           (isMap("tou_06") || (isMap("tou_05") && enteredBy("fall")));
}

/* chapter 3's story written: 1 if it was the storage room's own step, the story as it was */
static int storageSet(int value) {
    if (value < STORY_STG3_20_07_00_STORAGE_ROOM_UNLOCKED || value > STORY_STG3_20_12_JOLENES_SECRET ||
        !(storageEarly() || (isMap("tou_04") && value == STORY_STG3_20_07_00_STORAGE_ROOM_UNLOCKED &&
                             trackValue(3) < STORY_STG3_20_06_RAWK_HAWKS_WARNING))) {
        return 0;
    }
    printf("[open] chapter 3: story %d kept (the storage room's own step: %d)\n", trackValue(3), value);
    fflush(stdout);
    storageNote(value);
    return 1;
}

/* The Dubious Paper behind the yellow block (tou_10) writes 143, whenever it is taken: before the block's step (142) the
 * story stays. And with it gone the block's step is all there is to do there, so 142 goes on to 143. */
static int paperSet(int* value) {
    if (!isMap("tou_10")) {
        return 0;
    }
    if (*value == STORY_STG3_20_04_CONFISCATED && trackValue(3) < STORY_STG3_20_03_THE_YELLOW_BLOCK) {
        swSet(PAPER_TAKEN);
        printf("[open] chapter 3: story %d kept (the paper taken before its step)\n", trackValue(3));
        fflush(stdout);
        return 1;
    }
    if (*value == STORY_STG3_20_03_THE_YELLOW_BLOCK && swGet(PAPER_TAKEN)) {
        *value = STORY_STG3_20_04_CONFISCATED;
    }
    return 0;
}

/* Black chests a room marked opened once the story was past them, in files up to 0.7.0: only the chest takes its Black
 * Key, so with the key in the pouch it was never opened and is shut again. */
static const struct {
    const char* map;
    int key, flag;
} kBlackChests[] = {
    {"gon_06", ITEM_BLACK_KEY_0x22, GSWF_GON06_BLACK_CHEST_OPENED},
    {"usu_01", ITEM_BLACK_KEY_0x23, GSWF_USU01_BLACK_CHEST_OPENED},
};

static void lockRoom(void) {
    size_t i;
    int s;
    if (!portOpenOn() || gp->gsw0 < STORY_STG0_19_BLOOPER_BATTLE || portReplayActive()) {
        return; /* (a scene seen again has its own story) */
    }
    for (i = 0; i < sizeof(kLocks) / sizeof(kLocks[0]); i++) {
        if (strncmp(gp->currentMapName, kLocks[i].prefix, strlen(kLocks[i].prefix)) == 0 && swGet(kLocks[i].flag) &&
            trackOf(0) == kLocks[i].chapter && trackValue(kLocks[i].chapter) < kLocks[i].step) {
            lockStory(kLocks[i].chapter, kLocks[i].step);
        }
    }
    /* A chapter done whose story a late step took back (the Great Tree's chests, the Pirate's Grotto's).
     * (Bobbery's steps, 235 to 241, are played on first, whatever comes after them) */
    s = trackOf(0);
    if ((s == 2 || s == 5) && trackValue(s) < kChapterDone[s] && everDone(s) &&
        !(s == 5 && trackValue(5) >= STORY_STG5_15_RUNAWAY_SAILORS && trackValue(5) < STORY_STG5_19_SKULL_ROCK)) {
        printf("[open] chapter %d: story %d -> %d (done before, map '%.*s')\n", s, trackValue(s), kChapterDone[s],
               (int)sizeof(gp->currentMapName), gp->currentMapName);
        fflush(stdout);
        setTrackValue(s, kChapterDone[s]);
    }
    if (s == 5 && trackValue(5) >= STORY_STG5_19_SKULL_ROCK && trackValue(5) < STORY_STG5_22_FLOODGATE &&
        strncmp(gp->currentMapName, "dou_", 4) == 0 && floodgateUp()) {
        lockStory(5, STORY_STG5_22_FLOODGATE);
    }
    for (i = 0; i < sizeof(kBlackChests) / sizeof(kBlackChests[0]); i++) {
        if (isMap(kBlackChests[i].map) && swGet(kBlackChests[i].flag) && pouchCheckItem(kBlackChests[i].key) > 0) {
            printf("[open] map '%s': its black chest was marked opened with its key unused: shut again\n",
                   kBlackChests[i].map);
            fflush(stdout);
            swClear(kBlackChests[i].flag);
        }
    }
    if (strncmp(gp->currentMapName, "tou_", 4) != 0 || trackOf(0) != 3) {
        return;
    }
    /* (files up to 0.7.0 noted chapter 3 done at Bowser's match) */
    if (trackValue(3) < kChapterDone[3] && everDone(3)) {
        for (i = 0; i < 8 && gp->gsw[PORT_OPEN_ORDER + i] != 3; i++) {
        }
        for (; i < 8; i++) {
            gp->gsw[PORT_OPEN_ORDER + i] = i < 7 ? gp->gsw[PORT_OPEN_ORDER + i + 1] : 0;
        }
        printf("[open] chapter 3: story %d: not done yet, taken out of the chapters done\n", trackValue(3));
        fflush(stdout);
    }
    /* The Glitz Pit: the storage room opened before its step: the story goes on from what was done there */
    s = trackValue(3);
    if (swGet(GSWF_TOU04_STORAGE_LOCK_OPEN) &&
        (s == STORY_STG3_20_06_RAWK_HAWKS_WARNING || s == STORY_STG3_20_07_STORAGE_KEY)) {
        lockStory(3, storageStep());
        s = trackValue(3);
    }
    if (swGet(GSWF_TOU04_STORAGE_LOCK_OPEN) && s >= STORY_STG3_20_07_00_STORAGE_ROOM_UNLOCKED) {
        storageNote(s < STORY_STG3_20_12_JOLENES_SECRET ? s : STORY_STG3_20_12_JOLENES_SECRET);
    }
    if (s == STORY_STG3_20_03_THE_YELLOW_BLOCK && swGet(PAPER_TAKEN)) {
        lockStory(3, STORY_STG3_20_04_CONFISCATED);
        s = trackValue(3);
    }
    /* (only the yellow block writes 142: broken below that, it was too early, and the step needs it there again) */
    if (s < STORY_STG3_20_03_THE_YELLOW_BLOCK && swGet(GSWF_TOU10_BIG_BLOCK_BROKEN)) {
        printf("[open] chapter 3: story %d: the yellow block is there again\n", s);
        fflush(stdout);
        swClear(GSWF_TOU10_BIG_BLOCK_BROKEN);
    }
    if (swGet(GSWF_TOU06_LOCK_OPEN) && (s == STORY_STG3_20_13_MAJORS_1ST_PL || s == STORY_STG3_20_14_LOBBY_POSTER)) {
        lockStory(3, swGet(GSWF_TOU12_BIG_BLOCK_BROKEN) ? STORY_STG3_20_16_FLATTENED
                                                        : STORY_STG3_20_15_UNLOCKING_THE_DOOR);
    }
}

int portEvtOpenStorageKeyEarly(struct EventEntry* event, int isFirstCall) {
    const int early =
        gp != NULL && portOpenOn() && trackOf(0) == 3 && trackValue(3) < STORY_STG3_20_13_MAJORS_1ST_PL;
    (void)isFirstCall;
    if (early) {
        printf("[open] chapter 3: story %d: too early for Storage Key 2\n", trackValue(3));
        fflush(stdout);
    }
    evtSetValue(event, event->args[0], early);
    return EVT_RETURN_DONE;
}

/* The terminals refuse matches at 139 to 142, 144 to 150 and 153 to 155, steps the ranks reach from rank 8 up. A block or
 * a Storage Key from elsewhere took files there from the minor league, or from rank 10 or 9 before the first e-mail: they
 * book here. Nothing is written: the promotion's scene (138) and the first e-mail (139) set the story as ever. */
int portEvtOpenRanksBook(struct EventEntry* event, int isFirstCall) {
    const int major = evtGetValue(event, event->args[0]);
    int rank, book = 0;
    (void)isFirstCall;
    if (gp != NULL && portOpenOn() && trackOf(0) == 3 && trackValue(3) < STORY_STG3_30_NEW_CHAMPION) {
        rank = swByteGet(GSW_TOU_PLAYER_RANK);
        book = major ? (rank == 9 || rank == 10) && !swGet(GSWF_TOU_MAIL1_RECEIVED) : rank >= 11;
        if (book) {
            printf("[open] chapter 3: story %d at rank %d: the terminal books\n", trackValue(3), rank);
            fflush(stdout);
        }
    }
    evtSetValue(event, event->args[1], book);
    return EVT_RETURN_DONE;
}

/* Is Yoshi still to be found in this open-world file? The Glitz Pit counts on him from his egg on, and a seed can put him
 * past it (logic 2 and older, and Archipelago's, gave the Super Hammer's and both Storage Keys' places without him) */
static int yoshiMissing(void) {
    return gp != NULL && portOpenOn() && !portOpenPartnerIn(PARTNER_YOSHI);
}

/* (all five kinds of attack reach them; their Defense is 0 in the game too) */
static BattleUnitDefenseAttr sCleftsAttr = {{0, 0, 0, 0, 0}};

int portEvtOpenIronClefts(struct EventEntry* event, int isFirstCall) {
    BattleUnitPart* part;
    (void)isFirstCall;
    if (yoshiMissing()) {
        part = BtlUnit_GetPartsPtr(BattleGetUnitPtr(_battleWorkPointer, BattleTransID(event, evtGetValue(event, event->args[0]))), 1);
        if (part != NULL) {
            part->defenseAttr = &sCleftsAttr;
            printf("[open] an Iron Cleft without Yoshi in the party: it can be hurt\n");
            fflush(stdout);
        }
    }
    return EVT_RETURN_DONE;
}

int portEvtOpenYellowBlockEarly(struct EventEntry* event, int isFirstCall) {
    int early;
    (void)isFirstCall;
    early = gp != NULL && portOpenOn() && trackOf(0) == 3 && trackValue(3) < STORY_STG3_20_02_BACK_TO_THE_MINORS;
    if (early) {
        printf("[open] chapter 3: story %d: too early for the yellow block\n", trackValue(3));
        fflush(stdout);
    }
    evtSetValue(event, event->args[0], early);
    return EVT_RETURN_DONE;
}

/* tik_00's teleporter: off from the last mail to the epilogue in the game; here what is still on the moon may be needed */
int portEvtOpenMoonAgain(struct EventEntry* event, int isFirstCall) {
    (void)isFirstCall;
    evtSetValue(event, event->args[0],
                gp != NULL && portOpenOn() && trackValue(7) >= STORY_STG7_26_THE_HIDEOUT_EXPLODES);
    return EVT_RETURN_DONE;
}

int portOpenStoryGet(int raw) {
    int t;
    if (gp != NULL) {
        noteRoom();
        apWays();
    }
    t = portOpenTrack();
    if (t == 3 && storageEarly()) {
        return storageStep();
    }
    if (t != 0) {
        const int c = chestStepHere(t);
        wayInFlags(t);
        return c >= 0 ? kChestSteps[c].step - 1 : trackValue(t);
    }
    if (portOpenOn() && raw >= STORY_STG0_19_BLOOPER_BATTLE) {
        hubCatchUp();
        if (isMap("gor_00") && gp->gsw0 >= STORY_STG5_58_FAIR_WINDS) {
            /* the harbor while chapter 5 is not begun: as before Flavio's
             * search, whatever Rogueport's stretch (from chapter 5's end the
             * game puts Cortez's ferry there) */
            return kStretchRest[4];
        }
        return gp->gsw0;
    }
    return raw;
}

int portOpenStoryPeek(int raw) {
    int t;
    if (gp == NULL) {
        return raw;
    }
    t = trackOf(0);
    if (t != 0) {
        return trackValue(t);
    }
    if (portOpenOn() && raw >= STORY_STG0_19_BLOOPER_BATTLE) {
        if (isMap("gor_00") && gp->gsw0 >= STORY_STG5_58_FAIR_WINDS) {
            return kStretchRest[4];
        }
        return gp->gsw0; /* (before a catch-up the next room may make) */
    }
    return raw;
}

/* the last value of each chapter's part of the story (Rogueport's scenes after it, the way to the next) */
static const int kLast[8] = {STORY_STG0_END_TO_STAGE_1,   STORY_STG1_END_TO_STAGE_2,
                             STORY_STG2_END_TO_GLITZVILLE, STORY_STG3_END_TO_STAGE_4,
                             STORY_STG4_END_OFF_TO_THE_KEYS, STORY_STG5_END_THE_TRAIN_LEAVES,
                             STORY_STG6_END_ULTRA_HAMMER, STORY_STG7_END_TO_THE_LAST_DUNGEON};

int portStoryReached(int story) {
    int c = 1;
    if (gp == NULL) {
        return 0;
    }
    if (!portOpenOn() || gp->gsw0 < STORY_STG0_19_BLOOPER_BATTLE) {
        return portOpenStoryPeek(gp->gsw0) >= story;
    }
    if (story != STORY_STG0_END_TO_STAGE_1 && story <= STORY_STG1_00_PETAL_MEADOWS) {
        /* the prologue is over and every chapter is there to begin (the value "the prologue is over" is asked by is
         * Petal Meadows'), in every room: by the room's story it was so in a chapter's rooms and not in Rogueport */
        return 1;
    }
    while (c < 8 && story > kLast[c]) {
        c++;
    }
    return trackValue(c) >= (c < 8 && story > kChapterDone[c] ? kChapterDone[c] : story);
}

int portStoryPast(int story) {
    int c;
    for (c = 1; c < 8 && portOpenOn(); c++) {
        if (story == kLast[c] + 1) {
            return portStoryReached(kLast[c]);
        }
    }
    return portStoryReached(story);
}

int portStoryRogueport(void) {
    if (gp == NULL) {
        return 0;
    }
    /* (after the Shadow Queen every map reads chapter 8's story, Rogueport's too, and gsw0 stays at its last stretch's
       end: trackOf's first test. The other chapters' intermissions are no visit to Rogueport: its own stands) */
    if (portOpenOn() && gp->gsw[PORT_OPEN_STICKY] == 8 && trackValue(8) > kInterlude[8][0] &&
        trackValue(8) < kInterlude[8][1]) {
        return trackValue(8);
    }
    return portOpenOn() ? gp->gsw0 : portOpenStoryPeek(gp->gsw0);
}

/* Poshley Heights is open before chapter 6 (tik_17's pipe), and the notice board at the sanctum's gate (pik_01) takes the
 * story from any step to 335: the train's first ride, whose scenes give nine places, never comes. The logic counts the
 * Garnet Star behind that board without the train, so the board stays, and the ride's places wait on the later rides
 * (latePlacesFrame), but for those the story had reached: they were given. */
enum { TRAIN_SKIPPED = 6578, RAGGED_DIARY_PLACE = 6116 };
static const struct {
    int step, flag; /* the step the place is given with; its own flag, or one of ours (6579..6585) */
} kRidePlaces[] = {
    {STORY_STG6_05_GALLEY_KETTLE_DISCOVERED, 6579}, {STORY_STG6_12_GIVE_AUTOGRAPH, GSWF_RSH04_SHINE_SPRITE_AUTOGRAPH},
    {STORY_STG6_17_GHOST_DIARY, RAGGED_DIARY_PLACE}, {STORY_STG6_18_BLANKET_EXCHANGE, 6580},
    {STORY_STG6_19_GIVE_BLANKET, 6581},             {STORY_STG6_23_VITAL_PAPER, 6582},
    {STORY_STG6_26_ZIP_TOAD_CAUGHT, 6583},          {STORY_STG6_26_ZIP_TOAD_CAUGHT, 6584},
    {STORY_STG6_26_ZIP_TOAD_CAUGHT, 6585},
};

static void rideSkipped(void) {
    size_t i;
    swSet(TRAIN_SKIPPED);
    for (i = 0; i < sizeof(kRidePlaces) / sizeof(kRidePlaces[0]); i++) {
        if (trackValue(6) >= kRidePlaces[i].step) {
            swSet(kRidePlaces[i].flag);
        }
    }
    printf("[open] chapter 6: story %d, the train's first ride passed by: its places wait on the train\n", trackValue(6));
    fflush(stdout);
}

int portOpenStorySet(int value) {
    int t = portOpenTrack();
    if (t == 6 && value == STORY_STG6_50_THE_SANCTUM_MANAGER && isMap("pik_01") &&
        trackValue(6) < STORY_STG6_48_01_ARRIVING_AT_POSHLEY) {
        rideSkipped();
    }
    if (value == STORY_STG7_03_WHERES_WHITE && isMap("pik_00") && portOpenOn() && inHunt()) {
        t = 7; /* (Goldbob's go-ahead, in a room of chapter 6's) */
    }
    if (t == 3 && sFromScript && value == STORY_STG4_00_WELCOME_TO_STAGE_4 && isMap("tou_03")) {
        /* Bowser's match: its music is faded with the story at 178 for that one call, then put back (evt_random_battle2).
         * It isn't chapter 3's end */
        return 1;
    }
    if (t == 0) {
        int k;
        if (!portOpenOn() || gp->gsw0 < STORY_STG0_19_BLOOPER_BATTLE) {
            return 0;
        }
        /* tik_03's Puni scenes (66 to 69) are chapter 2's way in: Rogueport's
         * first stretch ends where they would start */
        if (value >= STORY_STG1_32_PUNI_ENCOUNTER_2 && value < STORY_STG1_END_TO_STAGE_2) {
            gp->gsw0 = STORY_STG1_END_TO_STAGE_2;
            return 1;
        }
        if (isMap("gor_00") && gp->gsw0 >= STORY_STG5_58_FAIR_WINDS) {
            return 1; /* (the harbor reads as before Flavio's search: nothing it writes is Rogueport's) */
        }
        k = stretchOf(gp->gsw0);
        if (value > kStretchRest[k] && value > gp->gsw0) {
            printf("[open] Rogueport: story %d kept (not %d: past stretch %d's end)\n", gp->gsw0, value, k);
            fflush(stdout);
            return 1;
        }
        return 0;
    }
    if (t == 4 && trackValue(4) < STORY_STG4_13_VIVIAN_JOINS &&
        (value == STORY_STG4_13_03_BREAKING_THE_FLOOR || value == STORY_STG4_13_04_THE_LETTER_P)) {
        /* jin_11's floor (208) and jin_08's Letter "p" chest (209) are the
         * game's after Vivian's scene (206); here another chapter's Vivian
         * opens the gate to them (jin_10) before it. The story stays: what
         * comes between (Doopliss's first battle, the Superbombomb, Vivian
         * joining) and its places' items still come, and the floor's hole
         * stays open. (The chest itself waits: jin_08's evt_open_wait.) */
        printf("[open] chapter 4: story %d kept (not %d: before Vivian's scene)\n", trackValue(4), value);
        fflush(stdout);
        return 1;
    }
    {
        size_t i;
        for (i = 0; i < sizeof(kChestSteps) / sizeof(kChestSteps[0]); i++) {
            if (kChestSteps[i].chapter == t && isMap(kChestSteps[i].map) && value == kChestSteps[i].step &&
                trackValue(t) > value) {
                printf("[open] chapter %d: story %d kept (not %d: %s's chest opened after its step)\n", t,
                       trackValue(t), value, kChestSteps[i].map);
                fflush(stdout);
                return 1;
            }
        }
    }
    if (t == 3 && (storageSet(value) || paperSet(&value))) {
        return 1;
    }
    if (keyPlaceSet(t, value)) {
        return 1;
    }
    if (trackValue(t) != value) {
        printf("[open] chapter %d: story %d -> %d (map '%.*s')\n", t, trackValue(t), value,
               (int)sizeof(gp->currentMapName), gp->currentMapName);
        fflush(stdout);
    }
    if (trackValue(t) < kChapterDone[t] && value >= kChapterDone[t]) {
        noteDone(t);
    }
    setTrackValue(t, value);
    return 1;
}

/* the n-th chapter done (1-based), 0 if fewer are: in the order noted, then
 * (a file from before the order was kept) the others done, by number */
static int nthDone(int n) {
    int order[8], count = 0, c, i;
    for (i = 0; i < 8; i++) {
        c = gp->gsw[PORT_OPEN_ORDER + i];
        if (c >= 1 && c <= chapterCount() && trackValue(c) >= kChapterDone[c]) {
            order[count++] = c;
        }
    }
    for (c = 1; c <= chapterCount() && count < 8; c++) {
        for (i = 0; i < count && order[i] != c; i++) {
        }
        if (i == count && trackValue(c) >= kChapterDone[c]) {
            order[count++] = c;
        }
    }
    return n >= 1 && n <= count ? order[n - 1] : 0;
}

int portEvtOpenStretchStar(struct EventEntry* event, int isFirstCall) {
    const int index = (int)evtGetValue(event, event->args[0]);
    int chapter;
    (void)isFirstCall;
    if (gp == NULL || !portOpenOn()) {
        return EVT_RETURN_DONE;
    }
    chapter = nthDone(index + 1);
    if (chapter >= 1 && chapter <= 7) { /* (chapter 8 has no Crystal Star) */
        printf("[open] the pedestal: the star of chapter %d, the %d. done\n", chapter, index + 1);
        fflush(stdout);
        evtSetValue(event, event->args[0], chapter - 1);
    }
    return EVT_RETURN_DONE;
}

/* --- the items --- */

/* each partner's item: the game's unused key items 0x53, 0x54, 0x6F, 0x70,
 * 0x71 (Ms. Mowz has none: her place is a trouble, never shuffled) */
static const struct {
    int party, item;
    const char* name;
    int icon;
} kTokens[] = {
    {2, 0x6F, "name_party1", ICON_156}, /* Koops */
    {5, 0x70, "name_party4", ICON_15F}, /* Flurrie */
    {3, 0x53, "name_party2", ICON_157}, /* Bobbery */
    {4, 0x54, "name_party3", ICON_158}, /* Yoshi */
    {6, 0x71, "name_party5", ICON_160}, /* Vivian */
};

int portOpenPartnerToken(int partner) {
    size_t i;
    for (i = 0; i < sizeof(kTokens) / sizeof(kTokens[0]); i++) {
        if (kTokens[i].party == partner) {
            return kTokens[i].item;
        }
    }
    return 0;
}

static int tokenPartner(int item) {
    size_t i;
    for (i = 0; i < sizeof(kTokens) / sizeof(kTokens[0]); i++) {
        if (kTokens[i].item == item) {
            return kTokens[i].party;
        }
    }
    return 0;
}

/* the TTYD apworld's own things on the game's items (ap_native_game_pc.c's special: its rom ids), which the
 * game leaves unnamed ("Invalid Item") or names as something else (0x37 to 0x3B: the Super Luigi books) */
static const struct {
    int item;
    const char* name;
    const char* description;
    int icon; /* -1: the icon of the game's item `like` */
    int like;
} kApOwn[] = {
    {0x37, "name_party0", "pc_open_partner_item", ICON_155, 0}, /* Goombella */
    {0x38, "name_party1", "pc_open_partner_item", ICON_156, 0}, /* Koops */
    {0x39, "name_party4", "pc_open_partner_item", ICON_15F, 0}, /* Flurrie */
    {0x3A, "name_party3", "pc_open_partner_item", ICON_158, 0}, /* Yoshi */
    {0x3B, "name_party5", "pc_open_partner_item", ICON_160, 0}, /* Vivian */
    {0x6F, "name_party2", "pc_open_partner_item", ICON_157, 0}, /* Bobbery */
    {0x70, "name_party6", "pc_open_partner_item", ICON_161, 0}, /* Ms. Mowz */
    {PORT_AP_ROM_TEN_COINS, "pc_ap_ten_coins", "pc_ap_ten_coins_help", -1, ITEM_COIN},
    {PORT_AP_ROM_BRIEFCASE, NULL, NULL, -1, ITEM_BRIEFCASE}, /* (NULL: the game's item's own text) */
    /* Troublesanity's packs (ap_native_game_pc.c's portApTroublePack); the Battle Trunk Pack as held here */
    {PORT_AP_ROM_COURAGE_PACK, "pc_ap_courage_pack", "pc_ap_courage_pack_help", -1, ITEM_COURAGE_SHELL},
    {PORT_AP_TRUNK_PACK_HELD, "pc_ap_trunk_pack", "pc_ap_trunk_pack_help", -1, ITEM_BATTLE_TRUNKS},
};

/* every item named here, as the game has it */
static const int kNamed[] = {0x37, 0x38, 0x39, 0x3A, 0x3B, 0x53, 0x54, 0x5A, 0x6F, 0x70, 0x71, PORT_AP_ROM_BRIEFCASE};

/* the partners' items named and drawn as the partners (the entries are unused by the game), in a file of
 * Paper Cut's open world only: the TTYD apworld numbers its own things with unused items too (0x53 its
 * 10 coins, 0x6F Bobbery, 0x70 Ms. Mowz, 0x71 another world's item: ap_native.h), and its partners with
 * the Super Luigi books, so an Archipelago file, or any file while the game's side of a TTYD slot is on,
 * has those named and drawn as the apworld's (a shop's shelf, a field item, a get box); any other file
 * has them as they were. */
static void prepareTokens(void) {
    static struct {
        const char* name;
        const char* description;
        const char* menuDescription;
        u16 icon;
    } sOwn[sizeof(kNamed) / sizeof(kNamed[0])];
    static int sSaved;
    const int ours = portOpenOn() && !portOpenApFile();
    const int ap = !ours && (portOpenApFile() || portApNativeOn());
    size_t i, k;
    if (!sSaved) {
        for (i = 0; i < sizeof(kNamed) / sizeof(kNamed[0]); i++) {
            const ItemData* d = &itemDataTable[kNamed[i]];
            sOwn[i].name = d->name;
            sOwn[i].description = d->description;
            sOwn[i].menuDescription = d->menu_description;
            sOwn[i].icon = d->icon_id;
        }
        sSaved = 1;
    }
    for (i = 0; i < sizeof(kNamed) / sizeof(kNamed[0]); i++) {
        ItemData* d = &itemDataTable[kNamed[i]];
        d->name = sOwn[i].name;
        d->description = sOwn[i].description;
        d->menu_description = sOwn[i].menuDescription;
        d->icon_id = sOwn[i].icon;
    }
    for (i = 0; ours && i < sizeof(kTokens) / sizeof(kTokens[0]); i++) {
        ItemData* d = &itemDataTable[kTokens[i].item];
        d->name = kTokens[i].name;
        d->description = "pc_open_partner_item";
        d->menu_description = "pc_open_partner_item";
        d->icon_id = (u16)kTokens[i].icon;
    }
    for (k = 0; ap && k < sizeof(kApOwn) / sizeof(kApOwn[0]); k++) {
        ItemData* d = &itemDataTable[kApOwn[k].item];
        const ItemData* like = kApOwn[k].like != 0 ? &itemDataTable[kApOwn[k].like] : NULL;
        d->name = kApOwn[k].name != NULL ? kApOwn[k].name : like->name;
        d->description = kApOwn[k].description != NULL ? kApOwn[k].description : like->description;
        d->menu_description = kApOwn[k].description != NULL ? kApOwn[k].description : like->menu_description;
        d->icon_id = (u16)(kApOwn[k].icon >= 0 ? kApOwn[k].icon : like->icon_id);
    }
    if (ap) {
        /* another world's item: the AP item's picture, given each time as the rest are (given once by the client, it was
         * lost for good to Vivian's icon as a file opened: a player saw the game's unused item instead) */
        itemDataTable[PORT_AP_ROM_REMOTE].icon_id = PORT_ICON_AP;
    }
    /* the four curses (items 2 to 5), which the game only gives in its black chests' scenes: named for a
     * place's pickup ("You got Paper Mode!", not its unused "Invalid Item"), the Mario tab's help as their
     * description */
    for (i = 0; i < 4; i++) {
        static const char* const kName[4] = {"pc_open_curse_paper", "pc_open_curse_tube", "pc_open_curse_plane",
                                             "pc_open_curse_boat"};
        static const char* const kHelp[4] = {"msg_slit", "msg_roll", "msg_plane", "msg_ship"};
        ItemData* d = &itemDataTable[ITEM_PAPER_CURSE + i];
        d->name = kName[i];
        d->description = kHelp[i];
        d->menu_description = kHelp[i];
    }
    {
        static int sWasAp = -1;
        if (ap != sWasAp) {
            if (ap || sWasAp == 1) {
                printf("[ap] the apworld's own items %s (10 Coins, the partners, the Briefcase, the packs)\n",
                       ap ? "named as its" : "as the game has them");
                fflush(stdout);
            }
            sWasAp = ap;
        }
    }
}

void portOpenPrepareItems(void) {
    prepareTokens();
}

/* --- keys of one kind, and the lock that needs them first --- */

/* The steeple's two keys are one kind here, and it has two locks. The hall's north door (jin_00) leads to Doopliss, and
 * with him to the Superbombomb, Vivian and the Ruby Star: the logic counts one key for it. The parrot room's (jin_08)
 * only opens a shorter way back, and asks for no step of the story: Mario can stand before it first, by way of the
 * cellar. One key spent there left the north door shut for good when the other lay behind it, and with two in hand that
 * lock took both (mobj_lock takes one, the room's own script another: in the game, whose keys are two kinds, it finds
 * none). So until the north door is open the parrot room's lock opens but leaves Mario the key.
 * The other keys of one kind need no such rule: each of the castle's and the palace's locks is only placed while the
 * chapter's story is below its own step, so a later one opened first leaves the ones before it open. */
static int steepleKeyWaits(void) {
    return gp != NULL && portOpenOn() && isMap("jin_08") && trackOf(0) == 4 && trackValue(4) < STORY_STG4_09_05_LOCK;
}

int portOpenLockKeepsKey(int item) {
    if ((item != ITEM_STEEPLE_KEY_0x16 && item != ITEM_STEEPLE_KEY_0x17) || !steepleKeyWaits()) {
        return 0;
    }
    printf("[open] chapter 4: story %d: the parrot room's lock leaves the Steeple Key (%d held)\n", trackValue(4),
           (int)pouchCheckItem(ITEM_STEEPLE_KEY_0x16));
    fflush(stdout);
    return 1;
}

int portEvtOpenSteepleKeyKept(struct EventEntry* event, int isFirstCall) {
    const int kept = gp == NULL || !portOpenOn() ? 0 : steepleKeyWaits() ? 1 : 2;
    (void)isFirstCall;
    if (kept != 0) {
        printf("[open] the parrot room's door open, %d Steeple Key(s) in hand\n", (int)pouchCheckItem(ITEM_STEEPLE_KEY_0x16));
        fflush(stdout);
    }
    evtSetValue(event, event->args[0], kept);
    return EVT_RETURN_DONE;
}

static int itemLies(const char* name); /* (below) */

/* Files in which a key went into the wrong lock before that was so get it back:
 * - the parrot room's lock is open, the north door is not and no Steeple Key is in hand: one falls beside Mario in the
 *   hall. (Another found later is one too many, and does no harm.)
 * - the Great Tree's blue cell took the first of its two keys in hand, the red one, though the Blue Key was picked: the
 *   Blue Key is still in the pouch then, which nothing else leaves there, and the red cell shut. They change places. */
static void wrongLockFrame(void) {
    static int sFree;
    static char sName[] = "pc_open_key";
    const MarioWork* mario;
    PouchData* pouch;
    const int steeple = gp != NULL && isMap("jin_00"), tree = gp != NULL && !steeple && isMap("mri_03");
    int i, blue = -1;
    if (!(steeple || tree) || !portOpenOn() || seqGetSeq() != SEQ_GAME || seqCheckSeq() || gp->inBattle ||
        portReplayActive() || portStateSyncCoopGuest() || (mario = marioGetPtr()) == NULL || marioKeyOffChk() ||
        marioCtrlOffChk() || (pouch = pouchGetPtr()) == NULL ||
        (steeple && (!swGet(GSWF_JIN08_DOOR_UNLOCKED) || swGet(GSWF_JIN00_NORTH_DOOR_UNLOCKED) || trackOf(0) != 4 ||
                     trackValue(4) >= STORY_STG4_09_05_LOCK || pouchCheckItem(ITEM_STEEPLE_KEY_0x16) > 0)) ||
        (tree && (!swGet(GSWF_MRI03_BLUE_CELL_UNLOCKED) || swGet(GSWF_MRI03_RED_CELL_UNLOCKED) ||
                  pouchCheckItem(ITEM_BLUE_KEY) == 0 || pouchCheckItem(ITEM_RED_KEY) > 0))) {
        sFree = 0;
        return;
    }
    if (++sFree < 30) {
        return;
    }
    sFree = 0;
    if (steeple) {
        if (itemLies(sName) ||
            itemEntry(mario->position.x, mario->position.y + 80.0f, mario->position.z, sName, ITEM_STEEPLE_KEY_0x16,
                      ITEM_ENTRY_FALL, -1, NULL) == NULL) {
            return;
        }
    } else {
        for (i = 0; i < (int)(sizeof(pouch->keyItems) / sizeof(pouch->keyItems[0])); i++) {
            if (pouch->keyItems[i] == ITEM_BLUE_KEY) {
                blue = i;
                break;
            }
        }
        if (blue < 0) {
            return;
        }
        pouch->keyItems[blue] = ITEM_RED_KEY;
    }
    portSaveStateNotice(portOpenText("A key had gone into the wrong lock. Here it is again."));
    printf("[open] a key spent in the wrong lock given back: %s (map '%s')\n", steeple ? "the Steeple Key" : "the Red Key",
           gp->currentMapName);
    fflush(stdout);
}

unsigned portOpenItemAlias(unsigned item) {
    if (item >= ITEM_CASTLE_KEY_0x0C + 1 && item <= ITEM_CASTLE_KEY_0x0C + 3 && portOpenOn()) {
        return ITEM_CASTLE_KEY_0x0C; /* the four Castle Keys */
    }
    if (item == ITEM_STEEPLE_KEY_0x17 && portOpenOn()) {
        return ITEM_STEEPLE_KEY_0x16; /* the steeple's two */
    }
    if (item >= ITEM_PALACE_KEY_0x26 + 1 && item <= ITEM_PALACE_KEY_0x26 + 7 && portOpenOn()) {
        return ITEM_PALACE_KEY_0x26; /* the palace tower's eight */
    }
    if ((item == ITEM_PALACE_KEY_0x2F || item == ITEM_PALACE_KEY_0x30) && portOpenOn()) {
        return ITEM_PALACE_KEY_0x2E; /* the palace's other three */
    }
    return item;
}

int portOpenGetItem(int item) {
    int partner;
    unsigned alias;
    if (!portOpenOn()) {
        return 0;
    }
    /* (an Archipelago file's partners are the apworld's own items: ap_native_game_pc.c) */
    partner = portOpenApFile() ? 0 : tokenPartner(item);
    if (partner != 0) {
        /* the partner's name in the game's own text (name_party0 Goombella ... name_party6 Ms. Mowz) */
        static const char* const kNames[] = {"", "Goombella", "Koops", "Bobbery", "Yoshi", "Flurrie", "Vivian", "Ms. Mowz"};
        char text[96], tag[16], utf8[48];
        const char* name;
        snprintf(tag, sizeof(tag), "name_party%d", partner - 1);
        name = msgSearch(tag);
        if (name == NULL || name[0] == '\0') {
            name = kNames[partner];
        } else {
            /* (the game's name is in its encoding; the notice over the picture is UTF-8) */
            portTextFromGame(name, utf8, sizeof(utf8));
            name = utf8;
        }
        portSpmPixlPlaceGiven(partner);
        partyJoin(partner);
        snprintf(text, sizeof(text), portOpenText("%s joins the party!"), name);
        portSaveStateNotice(text);
        printf("[open] partner %d joins\n", partner);
        fflush(stdout);
        return 1;
    }
    if (item >= ITEM_DIAMOND_STAR && item <= ITEM_CRYSTAL_STAR && portRandoPoolStars()) {
        /* a Crystal Star found by itself: its Star Power and a full gauge with it; then the key item, as any */
        const int star = item - ITEM_DIAMOND_STAR + 1;
        PouchData* pouch = pouchGetPtr();
        if (!(pouch->starPowersObtained & (1 << star))) {
            pouchGetStarStone((u32)star);
            pouch->currentSP = pouch->maximumSP;
            printf("[randopool] Crystal Star %d found: %d held, Star Power %d\n", star, starsHeld(),
                   (int)pouch->maximumSP);
            fflush(stdout);
        }
        return 0;
    }
    alias = portOpenItemAlias((unsigned)item);
    if (alias != (unsigned)item) {
        return pouchGetItem((ItemType)alias); /* (a script's own key: the one key) */
    }
    /* the boots and hammers are progressive: a second Super Boots is the Ultra Boots */
    if (portOpenProgressiveItem(item) != item) {
        return pouchGetItem((ItemType)portOpenProgressiveItem(item));
    }
    return 0;
}

/* the item really given for a placed one: a second Super Boots / Hammer is the Ultra (the get-item box and
   notices show this one, GitHub #122) */
int portOpenProgressiveItem(int item) {
    if (!portOpenOn()) {
        return item;
    }
    if (item == ITEM_SUPER_BOOTS && pouchCheckItem(ITEM_SUPER_BOOTS)) {
        return ITEM_ULTRA_BOOTS;
    }
    if (item == ITEM_SUPER_HAMMER && pouchCheckItem(ITEM_SUPER_HAMMER)) {
        return ITEM_ULTRA_HAMMER;
    }
    return item;
}

/* --- the Crystal Stars --- */

/* the goal's notice: titled, with its item's icon, as the randomizer's other notices (about 6 s) */
static char sGoalText[240];
static int sGoalIcon, sGoalAge;

static void goalPoster(void) {
    if (sGoalText[0] == '\0') {
        return;
    }
    if (++sGoalAge > 360) {
        sGoalText[0] = '\0';
        return;
    }
    portUiPostNoticeIcon("open-goal", PORT_UI_AT_TOP, PORT_UI_TITLED | (sGoalAge == 1 ? PORT_UI_SOUND : 0), sGoalIcon,
                         sGoalText);
}

/* title: English (a portTr key); body: already in the menu language (portOpenText's, filled in) */
static void goalNotice(const char* title, const char* body, int item) {
    static int sPosting;
    if (!sPosting) {
        portUiAddPoster(goalPoster);
        sPosting = 1;
    }
    snprintf(sGoalText, sizeof(sGoalText), "%s\n%s", portUiGameText(title), portUiGameTextMade(body));
    sGoalIcon = item > 0 && item < ITEM_TYPE_MAX ? (int)itemDataTable[item].icon_id : -1;
    sGoalAge = 0;
}

void portOpenStarStone(void) {
    PouchData* pouch;
    int stars, goal;
    if (!portOpenOn()) {
        return;
    }
    pouch = pouchGetPtr();
    /* 100 per star Mario has (the game: 100 per the last one's number) */
    pouch->maximumSP = (s16)(100 * bitCount(pouch->starPowersObtained));
    if (pouch->maximumSP > 800) {
        pouch->maximumSP = 800;
    }
    stars = starsHeld();
    goal = goalStars();
    /* (an Archipelago file's goal is the slot's, which the client reports: ttyd_ap.cpp; a Shine Sprite hunt's is
       the Shine Sprites': portOpenShineGoalCheck) */
    if (!portOpenApFile() && portOpenFileShineGoal() == 0 && stars >= goal &&
        !(gp->gsw[PORT_OPEN_FLAGS] & PORT_OPEN_FLAG_GOAL)) {
        char text[160];
        gp->gsw[PORT_OPEN_FLAGS] |= PORT_OPEN_FLAG_GOAL;
        if (stars == 1) {
            snprintf(text, sizeof(text), "%s", portOpenText("The randomizer's goal is reached: 1 Crystal Star!"));
        } else {
            snprintf(text, sizeof(text), portOpenText("The randomizer's goal is reached: %d Crystal Stars!"), stars);
        }
        goalNotice("Randomizer", text, ITEM_CRYSTAL_STAR);
        printf("[open] goal: %d Crystal Stars\n", stars);
        fflush(stdout);
    }
}

/* the Shine Sprite hunt's goal reached: its notice, once (rando_seeds.cpp's frame asks, on Aurora) */
int portOpenShineGoalCheck(void) {
    const int goal = portOpenFileShineGoal();
    int found;
    if (goal == 0 || portOpenApFile() || (gp->gsw[PORT_OPEN_FLAGS] & PORT_OPEN_FLAG_GOAL)) {
        return 0;
    }
    found = portOpenShinesFound();
    if (found < goal) {
        return 0;
    }
    {
        char text[200];
        gp->gsw[PORT_OPEN_FLAGS] |= PORT_OPEN_FLAG_GOAL;
        if (found == 1) {
            snprintf(text, sizeof(text), "%s",
                     portOpenText("The Shine Sprite hunt is done: 1 Shine Sprite! The Thousand-Year Door opens."));
        } else {
            snprintf(text, sizeof(text),
                     portOpenText("The Shine Sprite hunt is done: %d Shine Sprites! The Thousand-Year Door opens."),
                     found);
        }
        goalNotice("Shine Sprite hunt", text, ITEM_SHINE_SPRITE);
        printf("[open] goal: %d Shine Sprites\n", found);
        fflush(stdout);
    }
    return 1;
}

int portOpenStarShown(int star) {
    if (!portOpenOn() || star < 1 || star > 7) {
        return 1;
    }
    return (pouchGetPtr()->starPowersObtained & (1 << star)) != 0;
}

/* --- a partner's own joining scene --- */

static void* sLecture;     /* the linked area's all_party_lecture */
static int sLectureParty;  /* the partner its scene is joining */

void portOpenSetLecture(void* script) {
    sLecture = script;
    prepareTokens();
}

/* An item instead of the partner: the partner's NPC steps away, as in the
 * scene, and Mario is handed the item (LW(10)). */
static EVT_BEGIN(open_lecture_item)
    CALL(evt_mario_normalize)
    CALL(evt_npc_set_position, LW(8), 0, -1000, 0)
    CALL(evt_mario_get_pos, 0, LW(0), LW(1), LW(2))
    CALL(evt_item_entry, STRING("pc_open_item"), LW(10), LW(0), LW(1), LW(2), ITEM_ENTRY_FIXED, -1, 0)
    CALL(evt_item_flag_on, STRING("pc_open_item"), ITEM_FLAG_NO_TOUCH)
    CALL(evt_item_get_item, STRING("pc_open_item"))
    RETURN
EVT_END()

/* The scene whose joining lecture gave something other than its partner:
 * the event that ran it and the ones above it (each by its pointer and id,
 * so a later event in the same slot isn't taken for it). Their lines spoken
 * by the party are left out: they are the joining partner's words. */
enum { MUTE_DEPTH = 8 };
static struct {
    EventEntry* entry;
    s32 id;
} sMuted[MUTE_DEPTH];

static void muteScene(EventEntry* entry) {
    int i;
    memset(sMuted, 0, sizeof(sMuted));
    for (i = 0; i < MUTE_DEPTH && entry != NULL; i++, entry = entry->waitingEvent) {
        sMuted[i].entry = entry;
        sMuted[i].id = entry->eventId;
    }
}

int portOpenMuteLine(struct EventEntry* event, const char* speaker) {
    int i;
    if (event == NULL || sMuted[0].entry == NULL || !portOpenOn()) {
        return 0;
    }
    for (i = 0; i < MUTE_DEPTH; i++) {
        if (sMuted[i].entry == event && sMuted[i].id == event->eventId) {
            if (speaker == NULL || strcmp(speaker, "party") != 0) {
                return 0;
            }
            printf("[open] a line of the joining scene left out (the partner out would say it)\n");
            fflush(stdout);
            return 1;
        }
    }
    return 0;
}

/* An Archipelago seed's item other than a partner (given already, portApNativePlaceGive): the
 * partner's NPC steps away, as in the scene */
static EVT_BEGIN(open_lecture_away)
    CALL(evt_mario_normalize)
    CALL(evt_npc_set_position, LW(8), 0, -1000, 0)
    RETURN
EVT_END()

/* An Archipelago session's seed at a partner's joining place (the apworld's "Petal Meadows Bridge
 * Room: Koops" and the rest: port/include/port/ap_native.h's PORT_AP_PLACE_PARTNER): its own
 * partner, another one, or an item (another world's too). -1: not a seed's place here */
static int apPartnerReward(int partner) {
    const long long place = portApNativePlaceOf(PORT_AP_PLACE_PARTNER, partner);
    int rom, other;
    if (place < 0) {
        return -1;
    }
    if (portApNativePlaceDone(place)) {
        return 0x2000; /* (given already by the apworld's rule, ttyd_ap.cpp's kScenePlaces: nothing again) */
    }
    rom = portApNativePlaceItem(place);
    other = portApPartnerOfRom(rom);
    if (other != 0) {
        portApNativePlaceFound(place);
        return other == partner ? 0 : 0x1000 + other;
    }
    portApNativePlaceGive(place);
    return 0x2000;
}

void* portOpenChildScript(struct EventEntry* entry, void* script) {
    int partner, reward;
    if (script == NULL || script != sLecture || !portOpenOn()) {
        return script;
    }
    partner = (int)evtGetValue(entry, LW(9));
    reward = apPartnerReward(partner);
    if (reward == 0x2000) {
        printf("[open] partner %d's scene: the seed's item there, given\n", partner);
        fflush(stdout);
        sLectureParty = 0;
        muteScene(entry);
        return open_lecture_away;
    }
    if (reward < 0) {
        reward = portOpenPartnerReward(partner);
    }
    printf("[open] partner %d's scene: %s %d\n", partner, reward >= 0x1000 ? "partner" : "item",
           reward >= 0x1000 ? reward - 0x1000 : reward);
    fflush(stdout);
    if (partner == PARTNER_YOSHI) {
        swSet(YOSHI_PLACE); /* (the scene gives it: eggFrame gives it no second time) */
    }
    if (reward == 0) {
        sLectureParty = partner;
        muteScene(NULL);
        return script;
    }
    if (reward >= 0x1000) {
        sLectureParty = reward - 0x1000;
        evtSetValue(entry, LW(9), reward - 0x1000); /* (that partner's own lecture, as the game plays it) */
        if (reward - 0x1000 != partner) {
            muteScene(entry);
        }
        return script;
    }
    sLectureParty = 0;
    evtSetValue(entry, LW(10), reward);
    muteScene(entry);
    return open_lecture_item;
}

/* --- the black chests --- */

int portEvtOpenChest(struct EventEntry* event, int isFirstCall) {
    const int curse = (int)evtGetValue(event, event->args[0]);
    int reward = 0;
    const long long place = gp != NULL ? portApNativePlaceOf(PORT_AP_PLACE_CHEST, curse) : -1;
    (void)isFirstCall;
    if (place >= 0) {
        /* an Archipelago session's seed there (port/include/port/ap_native.h's PORT_AP_PLACE_CHEST):
         * its own curse is the scene as the game has it; another item the chest gives (the place's,
         * so the pickup isn't taken for another place's) */
        const int rom = portApNativePlaceDone(place) ? curse : portApNativePlaceItem(place);
        reward = rom == curse ? 0 : rom;
        if (reward == 0) {
            portApNativePlaceFound(place);
        } else {
            portApEvtTaintPlace(event, place);
        }
        printf("[ap] black chest of curse %d: %s %d\n", curse, reward != 0 ? "gives the seed's item" : "its own curse",
               reward);
        fflush(stdout);
    } else if (gp != NULL && portOpenOn()) {
        reward = portOpenChestReward(curse);
        printf("[open] black chest of curse %d: %s %d\n", curse, reward != 0 ? "gives item" : "its own curse", reward);
        fflush(stdout);
    }
    evtSetValue(event, event->args[1], reward);
    return EVT_RETURN_DONE;
}

/* --- the party sent away and brought back --- */

/* the TTYD partner herself joined (Ms. Mowz's slot held by Paper Mario 64's Watt alone isn't her: pm64.h) */
static int partnerJoined(int partner) {
    return partyChkJoin((PartyId)partner) && !portPm64SlotStandIn(partner);
}

int portOpenPartyLeft(int partner) {
    if (!portOpenOn() || gp->gsw0 < STORY_STG0_19_BLOOPER_BATTLE || partner < 1 || partner > 7) {
        return 0;
    }
    if (partnerJoined(partner)) {
        gp->gsw[PORT_OPEN_AWAY] |= (u8)(1 << partner);
    }
    return 0;
}

int portOpenPartyBack(int partner) {
    /* (another file keeps no note of whom a scene sent away, but by then its story is past their joining; Ms. Mowz is
       never sent away) */
    static const short kJoins[8] = {0, STORY_STG0_07_GOOMBELLA_JOINS, STORY_STG1_07_KOOPS_JOINS,
                                    STORY_STG5_18_01_BOBBERY_JOINS, STORY_STG3_12_MINI_YOSHI_EGG,
                                    STORY_STG2_09_FLURRIE_JOINS, STORY_STG4_13_VIVIAN_JOINS, 0x7FFF};
    if (gp == NULL || partner < 1 || partner > 7) {
        return 0;
    }
    return portOpenOn() ? (gp->gsw[PORT_OPEN_AWAY] >> partner) & 1 : gp->gsw0 > kJoins[partner];
}

int portOpenPartyJoin(int partner) {
    u8* away;
    if (!portOpenOn() || gp->gsw0 < STORY_STG0_19_BLOOPER_BATTLE || partner < 1 || partner > 7) {
        return 0;
    }
    if (partner == sLectureParty) {
        sLectureParty = 0; /* the joining scene's own */
        return 0;
    }
    away = &gp->gsw[PORT_OPEN_AWAY];
    if (*away & (1 << partner)) {
        *away &= (u8) ~(1 << partner);
        return 0; /* back from where a scene sent them */
    }
    if (partnerJoined(partner)) {
        return 0;
    }
    printf("[open] partner %d not brought back: not found yet\n", partner);
    fflush(stdout);
    return 1;
}

/* --- stamping a file --- */

/* $TTYD_OPEN_SEED, a scripted run's seed: never online or in a replay, where
 * the randomizer's settings are the session's (the host's or the recording's) */
const char* portOpenTestSeed(void) {
    const char* v = getenv("TTYD_OPEN_SEED");
    if (v == NULL || v[0] == '\0' || portReplayActive()) {
        return NULL;
    }
    return v;
}

void portOpenStamp(const char* seed, unsigned pools, int goal) {
    size_t n = strlen(seed);
    if (gp == NULL) {
        return;
    }
    memset(&gp->gsw[PORT_OPEN_GSW], 0, PORT_OPEN_END - PORT_OPEN_GSW); /* only the open world's own bytes: the rest of 1920..2047 is other features' (PM64 2011..2019, Keelhaul switch 2030, hardcore 2040..2042) */
    fileBitsSet(PORT_GSWF_RANDO_FINDS_FIRST, 18, 0);
    memcpy(&gp->gsw[PORT_OPEN_MAGIC], kMagic, 4);
    gp->gsw[PORT_OPEN_VERSION] = PORT_OPEN_STAGE;
    gp->gsw[PORT_OPEN_LOGIC] = PORT_OPEN_LOGIC_VERSION;
    gp->gsw[PORT_OPEN_POOLS] = (u8)pools;
    gp->gsw[PORT_OPEN_GOAL] = (u8)goal;
    if (n > PORT_OPEN_SEED_MAX - 1) {
        n = PORT_OPEN_SEED_MAX - 1;
    }
    memcpy(&gp->gsw[PORT_OPEN_SEED], seed, n);
    prepareTokens();
    if (portOpenTestSeed() != NULL) {
        /* a scripted run's start: chapters' stories ($TTYD_OPEN_TRACKS,
         * "chapter:story,...") and items in hand ($TTYD_OPEN_ITEMS, item ids) */
        const char* v = getenv("TTYD_OPEN_TRACKS");
        while (v != NULL && *v != '\0') {
            char* end;
            long chapter, story;
            chapter = strtol(v, &end, 0);
            if (*end != ':') {
                break;
            }
            story = strtol(end + 1, &end, 0);
            if (chapter >= 1 && chapter <= 8) {
                setTrackValue((int)chapter, (int)story);
                if (story >= kChapterDone[chapter]) {
                    noteDone((int)chapter);
                }
                printf("[open] test: chapter %ld's story %ld\n", chapter, story);
            }
            v = *end == ',' ? end + 1 : NULL;
        }
        v = getenv("TTYD_OPEN_ITEMS");
        while (v != NULL && *v != '\0') {
            char* end;
            const long item = strtol(v, &end, 0);
            if (end == v) {
                break;
            }
            pouchGetItem((ItemType)item);
            printf("[open] test: item 0x%lX in hand\n", item);
            v = *end == ',' ? end + 1 : NULL;
        }
        /* flags set ($TTYD_OPEN_FLAGS, GSWF numbers) */
        v = getenv("TTYD_OPEN_FLAGS");
        while (v != NULL && *v != '\0') {
            char* end;
            const long flag = strtol(v, &end, 0);
            if (end == v) {
                break;
            }
            swSet((s32)flag);
            v = *end == ',' ? end + 1 : NULL;
        }
        /* the goal ($TTYD_OPEN_GOAL) and Crystal Stars had ($TTYD_OPEN_STARS, 1 to 7) */
        if ((v = getenv("TTYD_OPEN_GOAL")) != NULL) {
            gp->gsw[PORT_OPEN_GOAL] = (u8)atoi(v);
        }
        /* ... or a Shine Sprite hunt of that many ($TTYD_OPEN_SHINES) */
        if ((v = getenv("TTYD_OPEN_SHINES")) != NULL && atoi(v) > 0 && atoi(v) < 0x80) {
            gp->gsw[PORT_OPEN_GOAL] = (u8)(PORT_OPEN_GOAL_SHINES | atoi(v));
        }
        /* a file as an earlier version stamped it: its pools ($TTYD_OPEN_POOLS, the stamp's bits: 31 with the
         * key items' bit, as 0.4.x's) and its logic's version ($TTYD_OPEN_LOGIC), so its placements are as then */
        if ((v = getenv("TTYD_OPEN_POOLS")) != NULL) {
            gp->gsw[PORT_OPEN_POOLS] = (u8)strtol(v, NULL, 0);
        }
        if ((v = getenv("TTYD_OPEN_LOGIC")) != NULL) {
            gp->gsw[PORT_OPEN_LOGIC] = (u8)atoi(v);
        }
        /* the rules beside the seed ($TTYD_OPEN_RULES "level,tricks,extra,entrances,finds,designs": PortOpenRules', the
         * Randomizer page's logic level, tricks, PORT_OPEN_X_* and PORT_OPEN_ENTRANCE_* bits) */
        if ((v = getenv("TTYD_OPEN_RULES")) != NULL) {
            PortOpenRules rules = {0, 0, 0, 0, 0, 0, 0};
            sscanf(v, "%u,%u,%u,%u,%u,%u", &rules.level, &rules.tricks, &rules.extra, &rules.entrances, &rules.finds,
                   &rules.designs);
            portOpenStampRules(&rules);
            printf("[open] test: rules level %u, tricks %u, extra %u, entrances %u\n", rules.level, rules.tricks,
                   rules.extra, rules.entrances);
        }
        v = getenv("TTYD_OPEN_STARS");
        while (v != NULL && *v != '\0') {
            char* end;
            const long star = strtol(v, &end, 0);
            if (end == v) {
                break;
            }
            if (star >= 1 && star <= 7) {
                pouchGetStarStone((u32)star);
            }
            v = *end == ',' ? end + 1 : NULL;
        }
    }
    /* (the stamp as written, after a scripted run's $TTYD_OPEN_GOAL, _POOLS and _LOGIC: logged before them, a
       test's goal read 0 here while the file's was 3) */
    printf("[open] file stamped: seed '%s', pools %u, goal %d, logic %d\n", seed, (unsigned)gp->gsw[PORT_OPEN_POOLS],
           (int)gp->gsw[PORT_OPEN_GOAL], (int)gp->gsw[PORT_OPEN_LOGIC]);
    fflush(stdout);
}

void portOpenApStamp(const char* seed, int doorStars) {
    if (gp == NULL) {
        return;
    }
    portOpenStamp(seed, 0, doorStars);
    gp->gsw[PORT_OPEN_FLAGS] |= PORT_OPEN_FLAG_AP;
    prepareTokens(); /* (the partners' items as the apworld has them) */
    printf("[open] archipelago file: seed '%s', the Thousand-Year Door with %d Crystal Stars\n", seed,
           (int)gp->gsw[PORT_OPEN_GOAL]);
    fflush(stdout);
}

void portOpenNewFile(void) {
    char seed[PORT_OPEN_SEED_MAX];
    unsigned pools = 0;
    int goal = 0, armed;
    const char* test = portOpenTestSeed();
    portApFileChanged(0); /* (the Archipelago client: another file from here; port/include/port/ap_native.h) */
    if (test != NULL) { /* a scripted run ($TTYD_OPEN_AP: an Archipelago file's, its door's stars $TTYD_OPEN_GOAL) */
        const char* ap = getenv("TTYD_OPEN_AP");
        if (ap != NULL && ap[0] == '1') {
            portOpenApStamp(test, 0);
        } else {
            portOpenStamp(test, 0x0F, 0);
        }
        return;
    }
    /* the built-in Archipelago client playing a server's seed: this file is its open world (open_world.h) */
    {
        int doorStars = 7;
        if (portApNativeOpenArm(seed, (int)sizeof(seed), &doorStars) > 0) {
            portOpenApStamp(seed, doorStars);
            return;
        }
    }
    /* (online and in replays the randomizer's settings are the session's: the
     * host's, sent with the setup, or the recording's, kept in the replay; a
     * replay from before that stamps nothing: ttyd_rando.cpp) */
    armed = portOpenArmNewFile(seed, sizeof(seed), &pools, &goal);
    if (armed <= 0) {
        portRandoPoolNewFile(); /* (a classic run's finds are this file's: port/rando_pool.h) */
    }
    if (armed > 0) {
        PortOpenRules rules = {0, 0, 0, 0, 0, 0, 0};
        portOpenStamp(seed, pools, goal);
        portOpenArmRules(&rules);
        portOpenStampRules(&rules);
        gp->gsw[PORT_OPEN_LOGIC] = (u8)rules.logic; /* (an older permalink's seed: its places as then) */
        printf("[open] the seed's logic: %u\n", rules.logic);
        fflush(stdout);
        if (portOpenArmOtherDay()) {
            gp->gsw[PORT_OPEN_FLAGS] |= PORT_OPEN_FLAG_OTHER_DAY;
        }
    } else if (armed < 0) {
        /* (the reason is in the log and the Randomizer tab's "This run") */
        portSaveStateNotice(portOpenText("The open world's seed can't be made: this file is the game's own story."));
        printf("[open] the seed can't be made: a file of the game's own\n");
        fflush(stdout);
    }
}

/* the best of three tiers held (Boots, Super, Ultra; Hammer, Super, Ultra): 0 none */
static int heldTier(int first) {
    return pouchCheckItem((u32)(first + 2)) ? 3 : pouchCheckItem((u32)(first + 1)) ? 2 : pouchCheckItem((u32)first) ? 1 : 0;
}

/* The pouch keeps the boots' and hammer's levels beside the key items (jumpLevel, hammerLevel: the battle menu's
 * Jump and Hammer moves, their icons and power read them), set by each give to that item's tier. A randomizer gives
 * them in any order, so a file could keep a level the boots held don't have (a player's report, 0.7.0:
 * "the game thinks I have ultra boots when I have super boots"); pouchGetItem and pouchRemoveItem now keep them to
 * the best held, and a file saved before that is put right here, in the field. Not online (a guest's levels are the
 * host's) nor in a replay (as recorded). force: the self-test's, wherever it runs */
static void gearFrame(int force) {
    PouchData* p;
    int jump, hammer;
    if (!force && (gp == NULL || seqGetSeq() != SEQ_GAME || seqCheckSeq() || gp->inBattle ||
                   !(portOpenOn() || portApNativeOn()) || portStateSyncOn() || portReplayActive())) {
        return;
    }
    p = pouchGetPtr();
    if (p == NULL) {
        return;
    }
    jump = heldTier(ITEM_BOOTS);
    hammer = heldTier(ITEM_HAMMER);
    if (jump > 0 && p->jumpLevel != jump) {
        printf("[open] the boots' level %d put right: %d, as the boots held\n", (int)p->jumpLevel, jump);
        fflush(stdout);
        p->jumpLevel = (s8)jump;
    }
    if (hammer > 0 && p->hammerLevel != hammer) {
        printf("[open] the hammer's level %d put right: %d, as the hammers held\n", (int)p->hammerLevel, hammer);
        fflush(stdout);
        p->hammerLevel = (s8)hammer;
    }
}

/* Lies an item of this name in the room? itemNameToPtr also finds one Mario has taken: its place in the list keeps the
 * name until the room is left, and what waited for it to be gone waited for the next visit. */
ItemWork* portItemGetWork(void); /* itemdrv.c (PC port) */
static int itemLies(const char* name) {
    const ItemWork* wp = portItemGetWork();
    int i;
    for (i = 0; wp->entries != NULL && i < wp->count; i++) {
        if ((wp->entries[i].flags & ITEM_FLAG_USED) && strcmp(wp->entries[i].name, name) == 0) {
            return 1;
        }
    }
    return 0;
}

/* The Glitz Pit's egg hatches after a lost match against the Iron Clefts, and only while Yoshi isn't in the party: with
 * him found elsewhere, or the Clefts beaten at once, the scene never played and what the seed put at his place was gone.
 * So once they were fought and Mario is free in a locker room (the minors', the majors', the champion's), it drops there
 * and the egg goes. Its flag says it was given. A file from before the flag that lost to them may have had the scene:
 * there it only drops when the seed needs it and Mario hasn't got it. */
static void eggFrame(void) {
    static int sFree;
    static char sName[] = "pc_open_egg";
    const MarioWork* mario;
    long long place;
    int item, had;
    s32 id;
    if (gp == NULL || !portOpenOn() || seqGetSeq() != SEQ_GAME || seqCheckSeq() || gp->inBattle ||
        !(isMap("tou_10") || isMap("tou_08") || isMap("tou_07")) || swGet(YOSHI_PLACE) ||
        !(swGet(GSWF_TOU_IRON_CLEFTS_BEATEN) || swByteGet(GSW_TOU_IRON_CLEFTS_LOSSES) > 0) ||
        portStateSyncCoopGuest() || (mario = marioGetPtr()) == NULL || marioKeyOffChk() || marioCtrlOffChk() ||
        swGet(GSWF_TOU_MATCH_RESULT_PENDING) || swGet(GSWF_TOU_PROMOTION_PENDING)) {
        sFree = 0;
        return;
    }
    if (++sFree < 30) {
        return;
    }
    sFree = 0;
    place = portApNativePlaceOf(PORT_AP_PLACE_PARTNER, PARTNER_YOSHI);
    if (portOpenApFile()) {
        if (place < 0 || portApNativePlaceDone(place) || !portApNativePlaceGive(place)) {
            return; /* (no session now, or the scene gave it, or no room: next time) */
        }
        item = -1;
        swSet(YOSHI_PLACE);
    } else {
        item = portOpenPlaceItem(YOSHI_PLACE, &had);
        if (item == 0) {
            return;
        }
        if (swByteGet(GSW_TOU_IRON_CLEFTS_LOSSES) > 0 && had) {
            swSet(YOSHI_PLACE);
            return;
        }
        if (itemLies(sName)) {
            return;
        }
        if (itemEntry(mario->position.x, mario->position.y + 80.0f, mario->position.z, sName, item, ITEM_ENTRY_FALL,
                      GSWF(YOSHI_PLACE), NULL) == NULL) {
            return;
        }
    }
    id = marioGetExtraPartyId();
    if (id >= 0 && partyGetPtr(id) != NULL && partyGetPtr(id)->currentMemberId == 8) {
        partyKill2(id);
    }
    printf("[open] the egg's place at the Glitz Pit, never given: item %d (map '%s')\n", item, gp->currentMapName);
    fflush(stdout);
}

/* --- what a scene takes and hands out itself --- */

/* Flavio's cola goes to Bobbery, the driver's Autograph to Bub, the rolling Superbombomb to Vivian, Flavio's gem into
 * Skull Rock. In the open world the item can come from elsewhere, and used at once it took the story past the one who
 * hands it out here, with what the seed left there. Until that place's own step the scene that takes the item doesn't
 * see it, and says what it says to a Mario without it. (The other scenes like these only open on that step.) */
enum { SKULL_GEM_PLACE = 6108, KOOPS_PLACE = 6077, FLURRIE_PLACE = 6078 };

int portOpenItemEarly(int item) {
    int early = 0;
    if (gp == NULL || !portOpenOn()) {
        return 0;
    }
    if (item == ITEM_CHUCKOLA_COLA) {
        early = isMap("muj_05") && trackOf(0) == 5 && trackValue(5) < STORY_STG5_17_WINE_OBTAINED;
    } else if (item == ITEM_AUTOGRAPH) {
        early = isMap("rsh_04") && trackOf(0) == 6 && trackValue(6) < STORY_STG6_11_OBTAIN_AUTOGRAPH;
    } else if (item == ITEM_SUPERBOMBOMB) {
        early = isMap("usu_00") && trackOf(0) == 4 && trackValue(4) < STORY_STG4_12_01_SUPERBOMBBOMB_FOUND;
    } else if (item == ITEM_SKULL_GEM) {
        /* (an Archipelago file's place there is given by its rule: ttyd_ap.cpp's kScenePlaces) */
        early = isMap("muj_05") && !portOpenApFile() && !swGet(SKULL_GEM_PLACE) && !portOpenPlaceOwn(SKULL_GEM_PLACE);
    }
    if (early && pouchCheckItem((u32)item) > 0) {
        printf("[open] item %d kept: its own place here comes first (map '%s')\n", item, gp->currentMapName);
        fflush(stdout);
        return 1;
    }
    return 0;
}

/* Places the story has passed all the same: what they held falls beside Mario in their room, once.
 * - Koops's and Flurrie's own and the Necklace's, in any file: with those partners from elsewhere Petal Meadows' two
 *   switches and the cloud on the Great Tree take the story past their scenes. Skull Rock's gem in files up to 0.7.0.
 *   `scene` is the flag the scene itself left (or the place's): without it nothing was given.
 * - places that left no such flag, in files of the logic versions before 3 (0.7.0): what the logic asks for and Mario
 *   doesn't hold (one he has used already then comes a second time, which does no harm).
 * - the train's first ride's, passed by from Poshley Heights (rideSkipped), in any file, one after another. Riverside's
 *   station door was never unlocked then; files from before that was noted are known by it.
 * An Archipelago file knows itself what was given. And Vivian, who joined with a Superbombomb from elsewhere before the
 * ball here took the story back a step: it goes on again. */
static int booItem(void);
static void latePlacesFrame(void) {
    static const struct {
        const char* map;
        int chapter, past, flag, scene;
        long long id; /* (its place: ttyd_ap_data.h) */
        const char* place;
    } kLate[] = {
        {"hei_01", 1, STORY_STG1_08_OPENING_THE_PATH, KOOPS_PLACE, GSWF_HEI01_KOOPS_ASKED_TO_JOIN, 78780185,
         "Petal Meadows Bridge Room: Koops"},
        {"hei_08", 1, STORY_STG1_08_OPENING_THE_PATH, 7191, 0, 78780169, "Petal Meadows Sewers West Key Room: Moon Stone"},
        {"hei_12", 1, STORY_STG1_08_OPENING_THE_PATH, 7207, 0, 78780171, "Petal Meadows Sewers East Key Room: Sun Stone"},
        {"win_00", 2, STORY_STG2_09_FLURRIE_JOINS, GSWF_WIN00_NECKLACE_TAKEN, GSWF_WIN00_NECKLACE_TAKEN, 78780215,
         "Boggly Woods Shadow Sirens Room: Necklace"},
        {"win_04", 2, STORY_STG2_10_SECRET_ENTRANCE_REVEALED, FLURRIE_PLACE, GSWF_WIN04_FLURRIE_JOINED, 78780227,
         "Boggly Woods Flurrie's House: Flurrie"},
        {"jin_00", 4, STORY_STG4_09_03_1000_BOOS, 7209, 0, 78780434, "Creepy Steeple Main Hall: Lucky Start"},
        {"jin_07", 4, STORY_STG4_09_02_BOO_BOX, 0, 0, 78780444, "Creepy Steeple Boo Chest Room: Ultra Shroom"},
        {"muj_01", 5, STORY_STG5_18_BOBBERY_RESCUE_2, 7189, 0, 78780461, "Keelhaul Key Town: Chuckola Cola"},
        {"muj_05", 5, STORY_STG5_19_SKULL_ROCK, SKULL_GEM_PLACE, SKULL_GEM_PLACE, 78780489,
         "Keelhaul Key Grotto Entrance: Skull Gem"},
        {"rsh_00", 6, STORY_STG6_12_GIVE_AUTOGRAPH, 7190, 0, 78780512, "Excess Express Locomotive: Autograph"},
        {"rsh_02", 6, STORY_STG6_56_ROGUEPORT_STATION, 7208, 0, 78780518,
         "Excess Express Middle Passenger Car: Dried Shroom"},
        /* the first ride's, all in the car every later ride begins in */
        {"rsh_02", 6, STORY_STG6_50_THE_SANCTUM_MANAGER, 6579, 0, 78780519,
         "Excess Express Middle Passenger Car: Galley Pot"},
        {"rsh_02", 6, STORY_STG6_50_THE_SANCTUM_MANAGER, GSWF_RSH04_SHINE_SPRITE_AUTOGRAPH, 0, 78780533,
         "Excess Express Back Passenger Car: Shine Sprite"},
        {"rsh_02", 6, STORY_STG6_50_THE_SANCTUM_MANAGER, RAGGED_DIARY_PLACE, 0, 78780535,
         "Excess Express Storage Car: Ragged Diary"},
        {"rsh_02", 6, STORY_STG6_50_THE_SANCTUM_MANAGER, 6580, 0, 78780516,
         "Excess Express Middle Passenger Car: Blanket"},
        {"rsh_02", 6, STORY_STG6_50_THE_SANCTUM_MANAGER, 6581, 0, 78780532,
         "Excess Express Back Passenger Car: Mushroom"},
        {"rsh_02", 6, STORY_STG6_50_THE_SANCTUM_MANAGER, 6582, 0, 78780514,
         "Excess Express Front Passenger Car: Vital Paper"},
        {"rsh_02", 6, STORY_STG6_50_THE_SANCTUM_MANAGER, 6583, 0, 78780517,
         "Excess Express Middle Passenger Car: Briefcase"},
        {"rsh_02", 6, STORY_STG6_50_THE_SANCTUM_MANAGER, 6584, 0, 78780520,
         "Excess Express Middle Passenger Car: Gold Ring"},
        {"rsh_02", 6, STORY_STG6_50_THE_SANCTUM_MANAGER, 6585, 0, 78780521,
         "Excess Express Middle Passenger Car: Shell Earrings"},
    }; /* (the Boos' box, which a Steeple Key from elsewhere passes, is a place in Archipelago files only: flag 0;
        * 7189 to 7191, 7207 to 7209: save_words.h's OPEN_LATE_PLACES) */
    enum { LATE = sizeof(kLate) / sizeof(kLate[0]) };
    static int sFree;
    static char sName[] = "pc_open_late";
    const MarioWork* mario;
    int i, item, had;
    if (gp == NULL || !portOpenOn() || gp->gsw0 < STORY_STG0_19_BLOOPER_BATTLE || seqGetSeq() != SEQ_GAME ||
        seqCheckSeq() || gp->inBattle || portStateSyncCoopGuest() || (mario = marioGetPtr()) == NULL ||
        marioKeyOffChk() || marioCtrlOffChk()) {
        sFree = 0;
        return;
    }
    if (++sFree < 30) {
        return;
    }
    sFree = 0;
    if (isMap("usu_00")) {
        if (trackOf(0) == 4 && trackValue(4) == STORY_STG4_12_01_SUPERBOMBBOMB_FOUND &&
            pouchCheckItem(ITEM_SUPERBOMBOMB) == 0 && portOpenItemPlaceFound(ITEM_SUPERBOMBOMB)) {
            printf("[open] chapter 4: story %d -> %d (the Superbombomb is Vivian's already)\n", trackValue(4),
                   STORY_STG4_13_VIVIAN_JOINS);
            fflush(stdout);
            setTrackValue(4, STORY_STG4_13_VIVIAN_JOINS);
        }
        return;
    }
    for (i = 0; i < LATE; i++) {
        const int ride = kLate[i].past == STORY_STG6_50_THE_SANCTUM_MANAGER;
        if (!isMap(kLate[i].map) || trackOf(0) != kLate[i].chapter || trackValue(kLate[i].chapter) < kLate[i].past ||
            (kLate[i].flag != 0 ? swGet(kLate[i].flag) : !portOpenApFile()) ||
            (kLate[i].scene != 0 && swGet(kLate[i].scene))) {
            continue;
        }
        if ((kLate[i].flag == 7209 && (!swGet(GSWF_JIN00_ATOMIC_BOO_DEFEATED) ||
                                       !swGet(GSWF_JIN00_ATOMIC_BOO_LUCKY_START_TAKEN) || booItem() == 0)) ||
            (kLate[i].flag == 7191 && !swGet(GSWF_HEI_MOON_STONE_TAKEN)) ||
            (kLate[i].flag == 7207 && !swGet(GSWF_HEI_SUN_STONE_TAKEN)) ||
            (kLate[i].flag == 7208 && !swGet(GSWF_RSH02_SHELF_DRIED_SHROOM))) {
            continue; /* (it lies in the room itself) */
        }
        if (ride && !swGet(TRAIN_SKIPPED)) {
            if (swGet(GSWF_HOM00_STATION_DOOR_UNLOCKED)) {
                continue; /* (the ride was played: all nine come before Riverside) */
            }
            if (!swGet(GSWF_RSH04_SHINE_SPRITE_AUTOGRAPH) && !swGet(RAGGED_DIARY_PLACE)) {
                swSet(TRAIN_SKIPPED); /* (a file from before it was noted; left half way, only what Mario lacks) */
            }
        }
        if (portOpenApFile()) {
            if (portApNativePlaceDone(kLate[i].id) || !portApNativePlaceGive(kLate[i].id)) {
                continue; /* (given, no session now, or no room: next time) */
            }
            if (kLate[i].flag != 0) {
                swSet(kLate[i].flag);
            }
            item = -1;
        } else {
            if (kLate[i].scene == 0 && !ride && gp->gsw[PORT_OPEN_LOGIC] >= 3) {
                continue;
            }
            if (kLate[i].flag == SKULL_GEM_PLACE && portOpenPlaceOwn(SKULL_GEM_PLACE)) {
                continue; /* (the game's own gem, in the rock) */
            }
            item = portOpenPlaceItemNamed(kLate[i].place, &had);
            if (item == 0 && ride) {
                /* (not one of the seed's places: the game's own, Bub's Shine Sprite in most seeds, was lost as well) */
                item = portOpenPlaceUnmoved(kLate[i].place);
                had = kLate[i].flag != GSWF_RSH04_SHINE_SPRITE_AUTOGRAPH && kLate[i].flag != RAGGED_DIARY_PLACE;
            }
            if (item == 0) {
                continue;
            }
            if (had && kLate[i].scene == 0 && !(ride && swGet(TRAIN_SKIPPED))) {
                swSet(kLate[i].flag);
                continue;
            }
            if (itemLies(sName) ||
                itemEntry(mario->position.x, mario->position.y + 80.0f, mario->position.z, sName, item, ITEM_ENTRY_FALL,
                          GSWF(kLate[i].flag), NULL) == NULL) {
                return; /* (one at a time) */
            }
        }
        printf("[open] %s, never given: item %d (map '%s')\n", kLate[i].place, item, gp->currentMapName);
        fflush(stdout);
        return;
    }
}

/* What an open-world file is told, once each: the way back to Rogueport; and, with mixed entrances, from a seed of an older logic that
 * counts on an item behind a way that leads elsewhere, that place's item, beside Mario once he has been to the area the
 * seed counted it to. Its place is taken with it. */
enum { HOME_TOLD = 7293 };
static void mixedFrame(void) {
    static int sFree;
    static char sName[] = "pc_open_lost";
    const MarioWork* mario;
    int item, flag = 0;
    if (!portOpenWayHome() || gp->gsw0 < STORY_STG0_19_BLOOPER_BATTLE || seqGetSeq() != SEQ_GAME || seqCheckSeq() ||
        gp->inBattle || portReplayActive() || portStateSyncCoopGuest() || (mario = marioGetPtr()) == NULL ||
        mario->characterId != 0 || marioKeyOffChk() || marioCtrlOffChk()) {
        sFree = 0;
        return;
    }
    if (++sFree < 60) {
        return;
    }
    sFree = 0;
    if (!swGet(HOME_TOLD)) {
        swSet(HOME_TOLD);
        portSaveStateNotice(portOpenText("Lost? The Journal's map always takes Mario back to Rogueport."));
        printf("[open] the way back to Rogueport told\n");
        fflush(stdout);
        return;
    }
    {
        /* where chapter 4 goes on, told in town at each of the two steps (dooplissWaits) */
        static int sTold;
        if ((isMap("usu_00") || isMap("usu_01")) && sTold != trackValue(4) && dooplissWaits()) {
            sTold = trackValue(4);
            portSaveStateNotice(portOpenText("Your name's thief waits past this town's east gate."));
            printf("[open] told: Doopliss waits beyond the gate (story %d)\n", trackValue(4));
            fflush(stdout);
            return;
        }
    }
    if (!portOpenMixed() || portOpenApFile() || gp->gsw[PORT_OPEN_LOGIC] >= 3 || itemLies(sName)) {
        return;
    }
    item = portOpenLostPlace(trackValue(2) > kChapterStart[2], trackValue(4) > kChapterStart[4], &flag);
    if (item == 0 || itemEntry(mario->position.x, mario->position.y + 80.0f, mario->position.z, sName, item,
                               ITEM_ENTRY_FALL, GSWF(flag), NULL) == NULL) {
        return;
    }
    portSaveStateNotice(portOpenText("This seed had put an item out of reach. Here it is."));
    printf("[open] out of reach on this seed: item %d, flag %d (map '%s')\n", item, flag, gp->currentMapName);
    fflush(stdout);
}

/* muj_02 below story 261 marks the Keel Mango's place taken as it is set up (its tree has none yet; from then on it is
 * set up again at every visit): not found yet, so a tracker or an Archipelago server isn't told so. */
static void mangoFrame(void) {
    if (gp != NULL && portOpenOn() && isMap("muj_02") && seqGetSeq() == SEQ_GAME && !seqCheckSeq() && trackOf(0) == 5 &&
        trackValue(5) < STORY_STG5_43_X_NAUTS_RETREAT && swGet(GSWF_MUJ02_KEEL_MANGO_TAKEN)) {
        swClear(GSWF_MUJ02_KEEL_MANGO_TAKEN);
    }
}

/* --- the Atomic Boo's drop --- */
#define BOO_DROP "item_99"
static const EvtWord* sBooScene;
static unsigned sBooWords;
static const void* sBooItemEntry;

void portBooSceneSet(const void* scene, unsigned words, const void* itemEntryFunc) {
    sBooScene = (const EvtWord*)scene;
    sBooWords = words;
    sBooItemEntry = itemEntryFunc;
}

/* what the scene throws out now (a randomizer writes its item into the script), 0 for a badge: that one goes to the
 * badge shop when it's left, as in the game */
static int booItem(void) {
    unsigned i;
    for (i = 0; sBooScene != NULL && i + 2 < sBooWords; i++) {
        if (sBooScene[i] == (EvtWord)sBooItemEntry) {
            const int item = (int)sBooScene[i + 2];
            return item >= BADGE_MIN && item < BADGE_MAX ? 0 : item;
        }
    }
    return 0;
}

int portOpenDropKept(int gswf) {
    if (gswf != GSWF_JIN00_ATOMIC_BOO_LUCKY_START_TAKEN || gp == NULL || !isMap("jin_00") || booItem() == 0) {
        return 0;
    }
    return itemLies(BOO_DROP);
}

/* left lying, it falls beside Mario on the next visit, until he has it */
static void booFrame(void) {
    static int sFree;
    const MarioWork* mario;
    int item;
    if (gp == NULL || !isMap("jin_00") || !swGet(GSWF_JIN00_ATOMIC_BOO_DEFEATED) ||
        swGet(GSWF_JIN00_ATOMIC_BOO_LUCKY_START_TAKEN) || seqGetSeq() != SEQ_GAME || seqCheckSeq() || gp->inBattle ||
        portStateSyncCoopGuest() || (mario = marioGetPtr()) == NULL || marioKeyOffChk() || marioCtrlOffChk() ||
        itemLies(BOO_DROP) || (item = booItem()) == 0) {
        sFree = 0;
        return;
    }
    if (++sFree < 30) {
        return;
    }
    sFree = 0;
    if (itemEntry(mario->position.x, mario->position.y + 80.0f, mario->position.z, BOO_DROP, item, ITEM_ENTRY_FALL,
                  GSWF(GSWF_JIN00_ATOMIC_BOO_LUCKY_START_TAKEN), NULL) != NULL) {
        printf("[open] the Atomic Boo's drop, left lying: item %d again\n", item);
        fflush(stdout);
    }
}

/* Rawk Hawk's match, once Mario is out of the locked room (story 157): a booking made anew marks it as the first one, which
 * leads to the locked room each time, and only its way out below 157 took that mark back. */
static void titleFrame(void) {
    if (gp != NULL && portOpenOn() && strncmp(gp->currentMapName, "tou_", 4) == 0 && swGet(GSWF_TOU_TITLE_MATCH_RESERVED) &&
        trackOf(0) == 3 && trackValue(3) == STORY_STG3_21_1ST_MATCH_WITH_RAWK_HAWK) {
        swClear(GSWF_TOU_TITLE_MATCH_RESERVED);
        printf("[open] chapter 3: story 157: the title match goes to the ring, not to the locked room again\n");
        fflush(stdout);
    }
}

/* hei_00 with the way to the castle open marks both stones taken as it is set up (the game had them by then). Here its
 * switches may have been hit without them, and their rooms would hold nothing any more: what wasn't taken as Mario came
 * in is untaken again. */
static int sStonesLeft; /* bit 0 the Moon Stone, bit 1 the Sun Stone */

static void stonesRoom(void) {
    sStonesLeft = isMap("hei_00") && !portOpenApFile()
                      ? !swGet(GSWF_HEI_MOON_STONE_TAKEN) | (!swGet(GSWF_HEI_SUN_STONE_TAKEN) << 1) : 0;
}

static void stonesFrame(void) {
    if (sStonesLeft == 0 || gp == NULL || !portOpenOn() || !isMap("hei_00") || seqGetSeq() != SEQ_GAME || seqCheckSeq()) {
        return;
    }
    if (((sStonesLeft & 1) && swGet(GSWF_HEI_MOON_STONE_TAKEN)) || ((sStonesLeft & 2) && swGet(GSWF_HEI_SUN_STONE_TAKEN))) {
        if (sStonesLeft & 1) swClear(GSWF_HEI_MOON_STONE_TAKEN);
        if (sStonesLeft & 2) swClear(GSWF_HEI_SUN_STONE_TAKEN);
        printf("[open] chapter 1: the way to the castle is open, the stones not taken stay in their rooms\n");
        fflush(stdout);
    }
}

/* The Glitz Pit's two gaps only Yoshi's flutter crosses: to the locker with the paper (tou_10) and to the storage
 * attic's big block (tou_06). While he is still to be found a floating block stands in the middle of each, its top level
 * with both sides, so a jump and another cross it. */
static s32 stepMain(MapObjectEntry* mobj) {
    (void)mobj;
    return 0;
}

static void stepFrame(void) {
    static const struct {
        const char* map;
        f32 x, top, z;
    } kSteps[] = {{"tou_10", -410.0f, 90.0f, -38.0f}, {"tou_06", -228.0f, 250.0f, -25.0f}};
    static const char kName[] = "pc_open_step", kModel[] = "MOBJ_green_FlowBlock";
    MapObjectEntry* mobj;
    AnimationPoseData* data;
    int i;
    if (gp == NULL || seqGetSeq() != SEQ_GAME || seqCheckSeq() || gp->inBattle || !yoshiMissing()) {
        return;
    }
    for (i = 0; !isMap(kSteps[i].map); i++) {
        if (i + 1 == (int)(sizeof(kSteps) / sizeof(kSteps[0]))) {
            return;
        }
    }
    if (mobjNameToPtrNoAssert(kName) != NULL || !animGroupBaseAsync(kModel, 0, NULL)) {
        return; /* (there, or its model still loading: next frame) */
    }
    mobjEntry(kName, kModel);
    if ((mobj = mobjNameToPtrNoAssert(kName)) == NULL) {
        return;
    }
    data = animPoseGetAnimBaseDataPtr(mobj->poseId);
    mobjSetPosition(kName, kSteps[i].x, kSteps[i].top - 10.0f * data->bboxMax.y, kSteps[i].z);
    mobj->mainFunc = stepMain;
    mobj->flags |= MOBJ_FLAG_CALC_MTX;
    mobjCalcMtx(mobj);
    animPoseSetAnim(mobj->poseId, "A_1", 1);
    printf("[open] %s without Yoshi: a block to step on at %.0f %.0f %.0f, %.0f wide, %.0f tall\n", kSteps[i].map,
           kSteps[i].x, kSteps[i].top, kSteps[i].z, 10.0f * (data->bboxMax.x - data->bboxMin.x), 10.0f * data->bboxMax.y);
    fflush(stdout);
}

void portOpenGearFrame(void) {
    gearFrame(0);
    eggFrame();
    stepFrame();
    latePlacesFrame();
    wrongLockFrame();
    mixedFrame();
    stonesFrame();
    mangoFrame();
    titleFrame();
    booFrame();
}

/* Professor Frankly follows Mario from gor_02 (story 9, kurihakase_lecture's end) to the Thousand-Year Door, and
 * gor_02's epigraphy_map takes him out of the follower slot (evt_mario_clear_party 1) when the pedestal's scene
 * (tik_05, story 15) sends Mario back to the house. In an open-world or Archipelago file the story can run past
 * that without the scene: before the prologue's end every chapter's room reads and writes GSW 0 itself (trackOf:
 * the prologue is the game's own), so a chapter reached by another way (the blimp, which checks no story) moved it
 * on with Frankly still behind Mario, who then never went home, and fast travel and Special places refused for him
 * (a 0.6.0 Archipelago report, chapter 3). The game never has him follow past story 15, so once Rogueport's story
 * (GSW 0 itself) is past it he goes, as the scene's own call does (partyKill2: the slot forgotten, not brought back
 * by the next door), at a load and as the story moves alike, wherever Mario is (his house too). Mario free in the
 * field only: no scene running with him. */
void portOpenFranklyFrame(void) {
    s32 id;
    const PartyEntry* party;
    /* (the field first: Mario's work isn't there before the game's first field frame) */
    if (gp == NULL || seqGetSeq() != SEQ_GAME || seqCheckSeq() || gp->inBattle || marioGetPtr() == NULL ||
        gp->gsw0 <= STORY_STG0_15_THE_PEDESTAL || !(portOpenOn() || portApNativeOn() || portApSessionOn())) {
        return;
    }
    id = marioGetExtraPartyId();
    party = id >= 0 ? partyGetPtr(id) : NULL;
    if (party == NULL || party->currentMemberId != PARTY_MEMBER_FRANKLY || marioStGetSystemLevel() != 0 ||
        !marioChkKey() || portStateSyncCoopGuest() || portCoopStoryFollowerId() != id) {
        return;
    }
    printf("[open] Professor Frankly goes home: story %d is past the prologue's walk back (map '%.*s')\n",
           (int)gp->gsw0, (int)sizeof(gp->currentMapName), gp->currentMapName);
    fflush(stdout);
    partyKill2(id);
}

/* $TTYD_OPEN_SELFTEST (with $TTYD_OPEN_SEED at a warp start): the items given
 * in an odd order and the chapters' stories, checked at once; PASS/FAIL lines */
static void selfCheck(int ok, const char* what) {
    printf("[open] selftest %s: %s\n", ok ? "PASS" : "FAIL", what);
    fflush(stdout);
}

void portOpenSelfTest(void) {
    char map[sizeof(gp->currentMapName)];
    u8 saved[0x800 - PORT_OPEN_GSW];
    const int raw = gp->gsw0;
    if (!portOpenOn()) {
        selfCheck(0, "the file is stamped");
        return;
    }
    memcpy(saved, &gp->gsw[PORT_OPEN_GSW], sizeof(saved));
    /* Flurrie before Koops, both from their items */
    pouchGetItem(0x70);
    selfCheck(partyChkJoin(PARTNER_FLURRIE), "Flurrie's item joins Flurrie");
    pouchGetItem(0x6F);
    selfCheck(partyChkJoin(PARTNER_KOOPS), "Koops's item joins Koops");
    selfCheck(pouchCheckItem(0x6F) == 0, "a partner's item is not kept");
    /* the third Castle Key first: it opens the first door's lock */
    pouchGetItem(ITEM_CASTLE_KEY_0x0E);
    selfCheck(pouchCheckItem(ITEM_CASTLE_KEY_0x0D) == 1 && pouchCheckItem(ITEM_CASTLE_KEY_0x0F) == 1,
              "any Castle Key is any Castle Key");
    pouchRemoveItem(ITEM_CASTLE_KEY_0x0D);
    selfCheck(pouchCheckItem(ITEM_CASTLE_KEY_0x0C) == 0, "a lock takes the one key");
    pouchGetItem(ITEM_STEEPLE_KEY_0x16);
    selfCheck(pouchCheckItem(ITEM_STEEPLE_KEY_0x17) == 1, "either Steeple Key opens the parrot's door");
    if (raw >= STORY_STG0_19_BLOOPER_BATTLE) {
        /* ... whose lock leaves it to Mario until the hall's north door is open */
        const int ch4 = trackValue(4);
        memcpy(map, gp->currentMapName, sizeof(map));
        strcpy(gp->currentMapName, "jin_08");
        setTrackValue(4, STORY_STG4_09_05_LOCK - 1);
        selfCheck(portOpenLockKeepsKey(ITEM_STEEPLE_KEY_0x17) == 1 && portOpenLockKeepsKey(ITEM_CASTLE_KEY_0x0C) == 0,
                  "the parrot's lock leaves the key while the north door is shut");
        setTrackValue(4, STORY_STG4_09_05_LOCK);
        selfCheck(portOpenLockKeepsKey(ITEM_STEEPLE_KEY_0x17) == 0, "and takes it once that is open");
        strcpy(gp->currentMapName, "jin_00");
        setTrackValue(4, STORY_STG4_09_05_LOCK - 1);
        selfCheck(portOpenLockKeepsKey(ITEM_STEEPLE_KEY_0x16) == 0, "the north door's lock takes its key");
        setTrackValue(4, ch4);
        memcpy(gp->currentMapName, map, sizeof(map));
    }
    pouchRemoveItem(ITEM_STEEPLE_KEY_0x17);
    /* the Super Boots twice: the Ultra Boots */
    pouchGetItem(ITEM_SUPER_BOOTS);
    pouchGetItem(ITEM_SUPER_BOOTS);
    selfCheck(pouchCheckItem(ITEM_ULTRA_BOOTS) == 1, "a second Super Boots is the Ultra Boots");
    selfCheck(pouchGetPtr()->jumpLevel == 3, "the Ultra Boots' level for the battle menu");
    /* the boots' level is the best held, whatever the order (a player's report: the battle menu's
       jumps read it): the Ultra Boots taken back leaves the Super Boots' level, not the Ultra's */
    pouchRemoveItem(ITEM_ULTRA_BOOTS);
    selfCheck(pouchGetPtr()->jumpLevel == 2 && pouchCheckItem(ITEM_SUPER_BOOTS) == 1,
              "the Super Boots' level once the Ultra Boots are gone");
    /* ... and a stale level (a 0.7.0 file's) is put right in the field, by the boots held */
    pouchGetPtr()->jumpLevel = 3;
    gearFrame(1);
    selfCheck(pouchGetPtr()->jumpLevel == 2, "a stale Ultra Boots level put back to the Super Boots'");
    /* the Ultra Boots alone (their place reached first, the boots not in the seed's pools), then the Super Boots */
    pouchGetItem(ITEM_ULTRA_BOOTS);
    pouchRemoveItem(ITEM_SUPER_BOOTS);
    pouchGetItem(ITEM_SUPER_BOOTS);
    selfCheck(pouchGetPtr()->jumpLevel == 3 && pouchCheckItem(ITEM_ULTRA_BOOTS) == 1 &&
                  pouchCheckItem(ITEM_SUPER_BOOTS) == 1,
              "a Super Boots after the Ultra Boots keeps the Ultra's level");
    /* a party sent away comes back as it was: Koops yes, Yoshi (not found) no */
    portOpenPartyLeft(PARTNER_KOOPS);
    portOpenPartyLeft(PARTNER_YOSHI);
    partyLeft(PARTNER_KOOPS);
    selfCheck(portOpenPartyBack(PARTNER_KOOPS) == 1 && portOpenPartyBack(PARTNER_YOSHI) == 0,
              "one sent away is no new partner, one not found yet is");
    partyJoin(PARTNER_KOOPS);
    selfCheck(portOpenPartyJoin(PARTNER_KOOPS) == 0 && portOpenPartyJoin(PARTNER_YOSHI) == 1,
              "a scene brings back only who was there");
    /* the stories: chapter 2 played first, chapter 1 untouched, Rogueport the game's */
    memcpy(map, gp->currentMapName, sizeof(map));
    strcpy(gp->currentMapName, "win_04");
    selfCheck(swByteGet(0) == STORY_STG1_END_TO_STAGE_2, "chapter 2 not begun reads as its start");
    swByteSet(0, STORY_STG2_09_FLURRIE_JOINS);
    selfCheck(swByteGet(0) == STORY_STG2_09_FLURRIE_JOINS && gp->gsw0 == raw, "chapter 2's story is its own");
    if (raw >= STORY_STG0_19_BLOOPER_BATTLE) {
        /* each way in's flags, set as its room reads its chapter (#65: tik_03's passage to Boggly Woods) */
        size_t i;
        for (i = 0; i < sizeof(kWayInFlags) / sizeof(kWayInFlags[0]); i++) {
            const int had = swGet(kWayInFlags[i].flag);
            swClear(kWayInFlags[i].flag);
            strcpy(gp->currentMapName, kWayInFlags[i].map);
            (void)swByteGet(0);
            selfCheck(swGet(kWayInFlags[i].flag) != 0, "a chapter's way in has what its skipped scene set");
            if (!had) {
                swClear(kWayInFlags[i].flag);
            }
        }
    }
    strcpy(gp->currentMapName, "hei_01");
    selfCheck(swByteGet(0) == (raw < STORY_STG0_19_BLOOPER_BATTLE ? raw : STORY_STG0_19_BLOOPER_BATTLE),
              "chapter 1 is where it starts");
    strcpy(gp->currentMapName, "sys_01");
    selfCheck(raw < STORY_STG0_19_BLOOPER_BATTLE || swByteGet(0) == STORY_STG0_19_BLOOPER_BATTLE,
              "a title card reads the chapter last played");
    strcpy(gp->currentMapName, "tou_01");
    selfCheck(raw < STORY_STG0_19_BLOOPER_BATTLE || swByteGet(0) == STORY_STG2_47_AFTER_GETTING_THE_TICKET,
              "chapter 3 not begun reads as the blimp's");
    strcpy(gp->currentMapName, "gor_00");
    selfCheck(raw < STORY_STG0_19_BLOOPER_BATTLE || pouchCheckItem(ITEM_OLD_LETTER) || swByteGet(0) == gp->gsw0,
              "the harbor is Rogueport's without the Old Letter");
    if (raw >= STORY_STG0_19_BLOOPER_BATTLE && gp->gsw0 == STORY_STG0_19_BLOOPER_BATTLE) {
        /* chapter 1 done: Rogueport's first stretch on the next room */
        setTrackValue(1, STORY_STG1_21_A_MAIL_FROM_PEACH);
        strcpy(gp->currentMapName, "gor_02");
        selfCheck(swByteGet(0) == STORY_STG1_21_A_MAIL_FROM_PEACH, "a chapter done moves Rogueport on");
        swByteSet(0, STORY_STG1_32_PUNI_ENCOUNTER_2);
        selfCheck(gp->gsw0 == STORY_STG1_END_TO_STAGE_2, "the Puni scenes are chapter 2's");
        swByteSet(0, STORY_STG2_00_BOGGLY_WOODS);
        selfCheck(gp->gsw0 == STORY_STG1_END_TO_STAGE_2, "Rogueport stops at its stretch's end");
        memcpy(&gp->gsw[PORT_OPEN_GSW], saved, sizeof(saved)); /* (chapter 1 not done again) */
        gp->gsw0 = raw;
    }
    if (raw >= STORY_STG0_19_BLOOPER_BATTLE) {
        /* the steeple: jin_11's floor and the Letter "p" don't move chapter 4 on before Vivian's scene */
        const int ch4 = trackValue(4);
        strcpy(gp->currentMapName, "jin_11");
        setTrackValue(4, STORY_STG4_09_02_BOO_BOX);
        swByteSet(0, STORY_STG4_13_03_BREAKING_THE_FLOOR);
        selfCheck(swByteGet(0) == STORY_STG4_09_02_BOO_BOX, "the steeple's floor waits for Vivian's scene");
        strcpy(gp->currentMapName, "jin_08");
        swByteSet(0, STORY_STG4_13_04_THE_LETTER_P);
        selfCheck(swByteGet(0) == STORY_STG4_09_02_BOO_BOX, "the Letter \"p\" waits for Vivian's scene");
        setTrackValue(4, STORY_STG4_13_VIVIAN_JOINS);
        swByteSet(0, STORY_STG4_13_04_THE_LETTER_P);
        selfCheck(swByteGet(0) == STORY_STG4_13_04_THE_LETTER_P, "and comes after it");
        setTrackValue(4, ch4);
    }
    if (raw >= STORY_STG0_19_BLOOPER_BATTLE) {
        /* a step taken late: a script's write doesn't take a chapter's story back, but where a scene waits for it */
        const int ch2 = trackValue(2), ch3 = trackValue(3);
        u8 order[8];
        memcpy(order, &gp->gsw[PORT_OPEN_ORDER], sizeof(order));
        portOpenStoryScript(1);
        strcpy(gp->currentMapName, "mri_10");
        setTrackValue(2, STORY_STG2_27_A_MAIL_FROM_PEACH);
        swByteSet(0, STORY_STG2_21_03_SUPER_BOOTS);
        selfCheck(trackValue(2) == STORY_STG2_27_A_MAIL_FROM_PEACH, "a chest after chapter 2's end leaves it done");
        strcpy(gp->currentMapName, "mri_03");
        setTrackValue(2, STORY_STG2_20_PUNIO_AND_PETUNI);
        swByteSet(0, STORY_STG2_14_PUNI_ELDER_FREED);
        selfCheck(trackValue(2) == STORY_STG2_14_PUNI_ELDER_FREED, "the Puni elder freed late still plays on from there");
        strcpy(gp->currentMapName, "tou_03");
        setTrackValue(3, STORY_STG3_20_12_JOLENES_SECRET);
        swByteSet(0, STORY_STG4_00_WELCOME_TO_STAGE_4);
        swByteSet(0, STORY_STG3_20_12_JOLENES_SECRET);
        selfCheck(trackValue(3) == STORY_STG3_20_12_JOLENES_SECRET && !everDone(3), "Bowser's match isn't chapter 3's end");
        portOpenStoryScript(0);
        setTrackValue(2, ch2);
        setTrackValue(3, ch3);
        memcpy(&gp->gsw[PORT_OPEN_ORDER], order, sizeof(order));
    }
    strcpy(gp->currentMapName, "gor_01");
    selfCheck(swByteGet(0) == gp->gsw0, "Rogueport reads the game's own");
    /* the palace's keys: any of the three regular ones opens any lock */
    pouchGetItem(ITEM_PALACE_KEY_0x30);
    selfCheck(pouchCheckItem(ITEM_PALACE_KEY_0x2F) == 1, "any Palace Key is any Palace Key");
    pouchRemoveItem(ITEM_PALACE_KEY_0x2E);
    if (raw >= STORY_STG0_19_BLOOPER_BATTLE && chapterCount() >= 8) {
        char enter[sizeof(gp->beroEnterName)];
        memcpy(enter, gp->beroEnterName, sizeof(enter));
        /* the station: the blimp's by default, the train's off the train or at its attendant */
        strcpy(gp->currentMapName, "gor_04");
        strcpy(gp->beroEnterName, "");
        selfCheck(swByteGet(0) == trackValue(3), "the station is the blimp's");
        strcpy(gp->beroEnterName, "resha_return");
        selfCheck(portOpenTrack() == 6 && swByteGet(0) == trackValue(6), "the station is the train's off the train");
        strcpy(gp->beroEnterName, "");
        sRoomChapter = 6;
        selfCheck(portOpenTrack() == 6, "the station is the train's at its attendant");
        sRoomChapter = 3;
        selfCheck(portOpenTrack() == 3, "and the blimp's at the blimp's");
        sRoomChapter = 0;
        /* the Shadow Queen's darkness: Rogueport by its scene's way reads chapter 8's at 400, by any other its own */
        {
            const int was8 = trackValue(8);
            setTrackValue(8, STORY_STG8_15_GRODUS);
            strcpy(gp->currentMapName, "gor_01");
            strcpy(gp->beroEnterName, "sekai_yami1");
            selfCheck(portOpenTrack() == 8 && swByteGet(0) == STORY_STG8_15_GRODUS, "the darkness reads chapter 8's");
            strcpy(gp->beroEnterName, "");
            selfCheck(portOpenTrack() == 0, "and Rogueport its own by its doors");
            setTrackValue(8, was8);
        }
        /* Hooktail Castle's chests past their steps: gon_07's shut chest reads as before it, its step kept */
        {
            const int was1 = trackValue(1), had = swGet(GSWF_GON07_BLACK_KEY_CHEST_OPENED);
            setTrackValue(1, STORY_STG1_13_02_KEY_2);
            swClear(GSWF_GON07_BLACK_KEY_CHEST_OPENED);
            strcpy(gp->currentMapName, "gon_07");
            selfCheck(swByteGet(0) == STORY_STG1_12_02_LOCK, "a shut chest past its step reads as before it");
            swByteSet(0, STORY_STG1_13_A_SUSPICIOUS_ROOM);
            selfCheck(trackValue(1) == STORY_STG1_13_02_KEY_2, "and its step keeps the story");
            swSet(GSWF_GON07_BLACK_KEY_CHEST_OPENED);
            selfCheck(swByteGet(0) == STORY_STG1_13_02_KEY_2, "and once opened the room reads the story");
            if (!had) swClear(GSWF_GON07_BLACK_KEY_CHEST_OPENED);
            setTrackValue(1, was1);
        }
        memcpy(gp->beroEnterName, enter, sizeof(enter));
        /* chapter 7's hunt: the towns stay their own chapters', only Goldbob's talk is the hunt's */
        setTrackValue(7, STORY_STG7_02_MAYOR_BOB);
        strcpy(gp->currentMapName, "nok_00");
        selfCheck(portOpenTrack() == 1, "Petalburg stays chapter 1's during General White's hunt");
        strcpy(gp->currentMapName, "pik_00");
        selfCheck(portOpenTrack() == 6 &&
                      portOpenStoryCaseNpc(trackValue(6), STORY_STG7_02_MAYOR_BOB) == STORY_STG7_02_MAYOR_BOB,
                  "Goldbob asks about the hunt in a room of chapter 6's");
        {
            /* and a town's own chapter's scene writes its own story (Twilight Town's 202) */
            const int was4 = trackValue(4);
            strcpy(gp->currentMapName, "usu_00");
            setTrackValue(4, STORY_STG4_10_02_TRADING_PLACES);
            portOpenStorySet(STORY_STG4_11_SUPERBOMBBOMB_LOST);
            selfCheck(trackValue(7) == STORY_STG7_02_MAYOR_BOB && trackValue(4) == STORY_STG4_11_SUPERBOMBBOMB_LOST,
                      "a town's own chapter's scene keeps the hunt's story");
            setTrackValue(4, was4);
            strcpy(gp->currentMapName, "nok_00");
        }
        setTrackValue(7, STORY_STG7_03_WHERES_WHITE);
        selfCheck(portOpenTrack() == 1, "after the hunt Petalburg is chapter 1's");
        /* the door: Rogueport's without the goal's stars */
        strcpy(gp->currentMapName, "tik_05");
        selfCheck(starsHeld() >= goalStars() || portOpenTrack() != 8, "the door stays shut without the goal's stars");
        /* the harbor in a later stretch, chapter 5 not begun: no ferry yet */
        if (trackValue(5) <= STORY_STG4_37_TO_THE_PORT && pouchCheckItem(ITEM_OLD_LETTER) == 0) {
            gp->gsw0 = STORY_STG5_62_AN_ILL_DON_PIANTA;
            strcpy(gp->currentMapName, "gor_00");
            selfCheck(swByteGet(0) == STORY_STG4_31_FRANKLYS_HOUSE, "the harbor has no Cortez before chapter 5");
            gp->gsw0 = raw;
        }
    }
    /* the door's stars: only the ones Mario has; the pedestal's: the chapters in the order done */
    selfCheck(portOpenStarShown(7) == ((pouchGetPtr()->starPowersObtained >> 7) & 1),
              "the door shows only the stars Mario has");
    if (!swGet(TRAIN_SKIPPED)) {
        /* Poshley's notice board before the train's first ride: what the ride had given is noted, the rest waits */
        const int was6 = trackValue(6);
        size_t k;
        int had[sizeof(kRidePlaces) / sizeof(kRidePlaces[0])];
        for (k = 0; k < sizeof(kRidePlaces) / sizeof(kRidePlaces[0]); k++) {
            had[k] = swGet(kRidePlaces[k].flag);
            swClear(kRidePlaces[k].flag);
        }
        strcpy(gp->currentMapName, "pik_01");
        setTrackValue(6, STORY_STG6_18_BLANKET_EXCHANGE);
        portOpenStorySet(STORY_STG6_50_THE_SANCTUM_MANAGER);
        selfCheck(swGet(TRAIN_SKIPPED) && swGet(kRidePlaces[0].flag) && swGet(kRidePlaces[3].flag) &&
                      !swGet(kRidePlaces[4].flag) && !swGet(kRidePlaces[8].flag),
                  "Poshley's board before the train: the ride's places wait");
        swClear(TRAIN_SKIPPED);
        for (k = 0; k < sizeof(kRidePlaces) / sizeof(kRidePlaces[0]); k++) {
            had[k] ? swSet(kRidePlaces[k].flag) : swClear(kRidePlaces[k].flag);
        }
        setTrackValue(6, was6);
    }
    setTrackValue(3, kChapterDone[3]);
    noteDone(3);
    setTrackValue(1, kChapterDone[1]);
    noteDone(1);
    selfCheck(nthDone(1) == 3 && nthDone(2) == 1, "the pedestal's stars go in the order the chapters were done");
    {
        /* the train by Poshley's station: the title card before chapter 6, then the car the story is in, and once the
         * train has arrived the game's own door */
        static const struct {
            int story;
            const char* map;
        } kBoard[] = {{STORY_STG5_66_BELDAM_FINDS_OUT, "sys_01"},     {STORY_STG6_00_START, "rsh_02_a"},
                      {STORY_STG6_10_THE_CONDUCTOR_ZIP_TOAD, "rsh_02_b"}, {STORY_STG6_20_END_OF_DAY_1, "rsh_02_c"},
                      {STORY_STG6_25_ZIP_TOAD_APPEARS, "rsh_02_a"},   {STORY_STG6_38_RIDE_THE_ELEVATOR, "rsh_02_b"},
                      {STORY_STG6_44_END_OF_DAY_2, "rsh_02_c"},       {STORY_STG6_50_THE_SANCTUM_MANAGER, "rsh_01_a"}};
        int i, ok = 1;
        for (i = 0; i < (int)(sizeof(kBoard) / sizeof(kBoard[0])); i++) {
            const char *to = "rsh_01_a", *by = "s_bero";
            strcpy(gp->currentMapName, "pik_00");
            setTrackValue(6, kBoard[i].story);
            portOpenGate(&to, &by);
            ok = ok && strcmp(to, kBoard[i].map) == 0;
        }
        selfCheck(ok, "the train is boarded at Poshley in the car the story is in");
        setTrackValue(6, STORY_STG6_00_START);
        strcpy(gp->currentMapName, "gor_01");
        trainRoom();
        selfCheck(trackValue(6) == kChapterStart[6], "off the train with nothing done, chapter 6 waits for its start");
    }
    /* mixed ways: Twilight Town's gate leads to Doopliss while his story waits on the trail, and where the file says
     * otherwise */
    gp->gsw[PORT_OPEN_RULES + 3] = PORT_OPEN_ENTRANCE_MIX;
    if (wayMoved("usu_01", "gra_00", "w_bero")) {
        static const struct {
            int story, waits, back; /* the gate leads to the trail; the trail's way out to town */
        } kGate[] = {{STORY_STG4_11_SUPERBOMBBOMB_LOST - 1, 0, 0}, {STORY_STG4_11_SUPERBOMBBOMB_LOST, 1, 1},
                     {STORY_STG4_11_SUPERBOMBBOMB_LOST + 1, 0, 1}, {STORY_STG4_13_04_THE_LETTER_P, 1, 1},
                     {STORY_STG4_14_NAME_GUESSING, 0, 1},          {STORY_STG4_14_NAME_GUESSING + 1, 0, 0}};
        int i, ok = 1;
        for (i = 0; i < (int)(sizeof(kGate) / sizeof(kGate[0])); i++) {
            const char *to = "gra_00", *by = "w_bero";
            setTrackValue(4, kGate[i].story);
            strcpy(gp->currentMapName, "usu_01");
            portOpenGate(&to, &by);
            ok = ok && (strcmp(to, "gra_00") == 0) == kGate[i].waits;
            to = "usu_01", by = "e_bero";
            strcpy(gp->currentMapName, "gra_00");
            portOpenGate(&to, &by);
            ok = ok && (strcmp(to, "usu_01") == 0 && strcmp(by, "e_bero") == 0) == kGate[i].back;
        }
        selfCheck(ok, "Twilight Town's gate leads to Doopliss while he waits there");
    } else {
        printf("[open] selftest: this seed leaves Twilight Town's gate alone\n");
    }
    memcpy(gp->currentMapName, map, sizeof(map));
    memcpy(&gp->gsw[PORT_OPEN_GSW], saved, sizeof(saved));
    pouchRemoveItem(ITEM_ULTRA_BOOTS);
    pouchRemoveItem(ITEM_SUPER_BOOTS);
}
