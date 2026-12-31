/* The remake's map changes (port/include/port/remake_maps.h, docs/REMAKE_MAPS.md).
 *
 * Everything is placed from evt_bero_get_info, which every room's init script
 * calls with its entrance table in LW(0): the room's new things (a table
 * below, by map, each under its setting and the story's flags) are a built-in
 * set of map edits (port/include/port/map_edits.h), placed by their runtime as
 * a mod's are, and an exit or two is pointed elsewhere in the table itself.
 *
 * What a room gets:
 *   pipes        a green pipe (the disc's MOBJ_GreenPipe_ks, a field mobj
 *                with a solid block's collision) that Mario goes down by
 *                holding the stick down on it, as the rooms' own pipes, to an
 *                existing entrance of another room. One way. Its y is the
 *                floor; it stands 30 above it, as the rooms' own.
 *   Save Blocks  the game's own (evt_mobj_save_blk)
 *   Heart Blocks the game's own (evt_mobj_recovery_blk), a few coins a use
 * The sewers' warp pipe is the Director's Cut pipe rooms' last one (tik_14's
 * side pipe, which otherwise leads back to tik_06): going in asks where to,
 * the plaza and each chapter's hub once its Crystal Star is in.
 *
 * No state of our own but the room load things were last placed for: what's
 * placed is game state (mobjs, NPCs, case events), placed again as the room
 * loads. */
#include <stdio.h>
#include "port/port_text.h"
#include "port/open_world.h"
#include "port/rando_pool.h"
#include "port/bg_write.h" /* (portLogFlushSoon: the log's lines out at most every 50 ms) */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "port/remake_bridge.h"
#include "port/remake_elf.h"
#include "port/remake_maps.h"
#include "port/remake_places.h"
#include "port/fast_travel.h"
#include "port/gameplus.h"
#include "port/map_edits.h"
#include "port/mode_lending.h"
#include "port/pm64.h"
#include "port/rules.h"
#include "port/settings.h"
#include "port/statesync.h"
#include "port/tr.h"
#include "version.h"
#include "pmario_sound.h"
#include "system.h"
#include "driver/animdrv.h"
#include "driver/camdrv.h"
#include "driver/casedrv.h"
#include "driver/effdrv.h"
#include "driver/fadedrv.h"
#include "driver/hitdrv.h"
#include "driver/mapdrv.h"
#include "driver/mobjdrv.h"
#include "driver/msgdrv.h"
#include "driver/seqdrv.h"
#include "driver/swdrv.h"
#include "evt/evt_bero.h"
#include "evt/evt_cam.h"
#include "evt/evt_case.h"
#include "evt/evt_cmd.h"
#include "evt/evt_door.h"
#include "evt/evt_fade.h"
#include "evt/evt_hit.h"
#include "evt/evt_badgeshop.h"
#include "evt/evt_pouch.h"
#include "evt/evt_window.h"
#include "driver/npcdrv.h"
#include "evt/evt_mario.h"
#include "evt/evt_mobj.h"
#include "evt/evt_msg.h"
#include "evt/evt_npc.h"
#include "evt/evt_party.h"
#include "evt/evt_snd.h"
#include "evt/evt_story.h"
#include "manager/evtmgr.h"
#include "manager/evtmgr_cmd.h"
#include "mario/mario_party.h"
#include "mario/mario_pouch.h"
#include "party.h"
#include "mario/mariost.h"
#include "mario/mario.h"
#include "port/directors_cut.h"

/* --- the settings --- */

static const char* const kKeys[PORT_RM_COUNT] = {
    "remake_warp_pipes", "remake_shortcut_pipes", "remake_express_skip", "remake_chapter_shortcuts",
    "remake_keelhaul",   "remake_steeple_stairs", "remake_twilight",     "remake_blocks",
    "remake_ambushes",   "remake_merchants",      "remake_pipe_room",
};
static int* sOn[PORT_RM_COUNT];

int portRemakeMap(int which) {
    if (which < 0 || which >= PORT_RM_COUNT) {
        return 0;
    }
    if (sOn[which] == NULL) {
        int i;
        for (i = 0; i < PORT_RM_COUNT; i++) {
            sOn[i] = portSettingsDeclare(kKeys[i], 0, 0, i == PORT_RM_BLOCKS || i == PORT_RM_AMBUSHES ? 2 : 1);
        }
    }
    return *sOn[which];
}

const char* portRemakeMapKey(int which) {
    return which >= 0 && which < PORT_RM_COUNT ? kKeys[which] : "";
}

/* (tests: $TTYD_REMAKE_BLOCKS=0, say, leaves a row of 0.7.1's map changes out, as it was before) */
enum { ROW_BLOCKS, ROW_PALACE, ROW_STEEPLE, ROW_STAND, ROW_BUSH, ROW_GROTTO, ROW_SIDE, ROWS };
static int rowOn(int row) {
    static const char* const kRows[ROWS] = {"TTYD_REMAKE_BLOCKS", "TTYD_REMAKE_PALACE", "TTYD_REMAKE_STEEPLE",
                                             "TTYD_REMAKE_STAND",  "TTYD_REMAKE_BUSH",   "TTYD_REMAKE_GROTTO",
                                             "TTYD_REMAKE_SIDE"};
    static signed char sRow[ROWS]; /* 0 not asked yet, 1 on, -1 off */
    if (sRow[row] == 0) {
        const char* e = getenv(kRows[row]);
        sRow[row] = e != NULL && strcmp(e, "0") == 0 ? -1 : 1;
    }
    return sRow[row] > 0;
}

int portRemakeMapExtras(int which) {
    const int v = portRemakeMap(which);
    return v == 1 || (v != 0 && !portStateSyncRules071());
}

static int sBlocksLinked;     /* the linked remake's blocks can be read: 1, 0; -1 not asked in this room yet */
static int sBlocksRead;       /* and were, for the room now (blocksLive) */
static char sBlocksMap[16];
static int sAji13Asks;        /* aji_13's own Heart Block in the linked copy: its price (0: not read) */

static int blocksLinked(void) {
    if (sBlocksLinked < 0) {
        /* (a phone's trimmed copy may be without its rooms' tables) */
        sBlocksLinked = rowOn(ROW_BLOCKS) && rtRemakeVersion() == RT_REMAKE_SUPPORTED &&
                        rtRemakeFileExists("data/map/aji_13/data_Aobj.elf.zst");
    }
    return sBlocksLinked;
}

int portRemakeMapRule(int rule) {
    switch (rule) {
        case PORT_RM_RULE_BLOCKS: return portStateSyncRules071() && rowOn(ROW_BLOCKS);
        case PORT_RM_RULE_BLOCKS_ONLY: return portStateSyncRules071() && rowOn(ROW_BLOCKS) && !portRemakeMapExtras(PORT_RM_BLOCKS);
        /* (none of the remake's known: ours for either choice) */
        case PORT_RM_RULE_BLOCKS_MORE: return portRemakeMapExtras(PORT_RM_BLOCKS) || (portRemakeMap(PORT_RM_BLOCKS) && !blocksLinked());
        case PORT_RM_RULE_PALACE: return portStateSyncRules071() && rowOn(ROW_PALACE);
        case PORT_RM_RULE_STEEPLE: return portStateSyncRules071() && rowOn(ROW_STEEPLE);
        case PORT_RM_RULE_STEEPLE_070: return !(portStateSyncRules071() && rowOn(ROW_STEEPLE));
        case PORT_RM_RULE_STAND: return portStateSyncRules071() && rowOn(ROW_STAND);
        case PORT_RM_RULE_BUSH: return portStateSyncRules071() && rowOn(ROW_BUSH);
        case PORT_RM_RULE_GROTTO: return portStateSyncRules071() && rowOn(ROW_GROTTO);
        case PORT_RM_RULE_SIDE: return portStateSyncRules071() && rowOn(ROW_SIDE);
        case PORT_RM_RULE_HOOKTAIL: return !portRemakeSidePipes();
        default: return portRemakePipesRule(rule);
    }
}

/* --- the rooms' new things --- */

enum { KIND_PIPE, KIND_SAVE, KIND_HEART, KIND_JUMP, KIND_SWITCH, KIND_HIDDEN /* (a pipe a switch shows) */, KIND_EXIT,
       KIND_HIDDEN_JUMP /* (a jump stand one shows) */ };

typedef struct Thing {
    const char* map;
    signed char which; /* PORT_RM_* */
    signed char kind;  /* KIND_* */
    short x, y, z;
    short story;   /* GSW_STORY_PROGRESS at least (0: any) */
    short flag;    /* a GSWF that must be set (-1: none) */
    const char* to;     /* a pipe's room */
    const char* toBero; /* and the entrance there */
    short arg;          /* a Heart Block's price, a jump stand's power */
    /* a two-way shortcut's ends (port/remake_maps.h, PORT_RM_GSW_*; 0 none): the near end is there once this
     * save switch is on, and the far end, used, turns it on */
    short needs;
    short opens;
    short tint; /* a pipe's colour (PORT_MT_TINT_*: the pipe room's chapter pipes blue, as the remake's, GitHub #80) */
    short rule; /* PORT_RM_PIPES_*, PORT_RM_RULE_* */
    const char* bero; /* a pipe with an entrance of its own (remake_pipes_pc.c) */
    const char* shows; /* a switch's: the id it shows; KIND_HIDDEN's and KIND_HIDDEN_JUMP's own */
} Thing;

/* An entrance's name is kept in GlobalWork.beroEnterName, 15 letters and its end: a longer one runs into the map's name
 * behind it, matches no entrance, and Mario comes out at 0, 0, 0. So one letter past the prefix each. */
/* the Palace of Shadow's pair (0.7.1): a name of its own each */
#define PALACE_GATE PORT_RM_PIPE_PREFIX "g"
#define PALACE_HALL PORT_RM_PIPE_PREFIX "h"
/* the Creepy Steeple's basement and Twilight Town's east side */
#define STEEPLE_DOWN PORT_RM_PIPE_PREFIX "s"
#define STEEPLE_TOWN PORT_RM_PIPE_PREFIX "t"
/* The town's end is in a house, as the remake has it: usu_01's north-east one, which stands empty (its door as the room's
 * script names it), on its floor between the fireplace and the rug, clear of the bench and the way from the door. The
 * house stands turned by 45 degrees: its floor goes from the door's middle into the house and to both sides of it. A
 * linked remake's own spot is taken when it is on that floor too */
#define HOUSE_DOOR "S_usu01_ie3_door"
#define HOUSE_PIPE_AT 285, 0, -306
#define HOUSE_DOOR_X 257.0f
#define HOUSE_DOOR_Z -200.0f
#define HOUSE_LEFT -95.0f
#define HOUSE_RIGHT 75.0f
#define HOUSE_NEAR 25.0f
#define HOUSE_FAR 150.0f
#define ENTER_NAME_MAX sizeof(((GlobalWork*)0)->beroEnterName)
_Static_assert(sizeof(PALACE_GATE) <= ENTER_NAME_MAX && sizeof(PALACE_HALL) <= ENTER_NAME_MAX &&
                   sizeof(STEEPLE_DOWN) <= ENTER_NAME_MAX && sizeof(STEEPLE_TOWN) <= ENTER_NAME_MAX,
               "the shortcut pipes' names fit beroEnterName");

/* Keelhaul Key's jungle (muj_03): the stand below the ledge, and the switch's script (its fall from the sky) */
#define STAND_ID "rm_stand"
#define STAND_AT -405, 10, -30
#define STAND_POWER 195 /* (the ledge is 170 above it) */
static EvtWord rm_stand_scene[];

/* Places are from the rooms' own data: the disc's collision (its walkable
 * floors and walls) and the scripts' items, chests and blocks. */
static const Thing kThings[] = {
    /* --- the remake's shortcut pipes --- */
    /* Hooktail Castle, Paper Cut's own: where Last Stand P was, at the top of the tall stair hall, once it's taken; down
     * to the castle's gate courtyard (gon_01, in from the entrance) */
    {"gon_05", PORT_RM_SHORTCUT_PIPES, KIND_PIPE, 215, 915, 150, 0, GSWF_GON05_LAST_STAND_P_TAKEN, "gon_01",
     "w_bero_1", 0, 0, 0, 0, PORT_RM_RULE_HOOKTAIL},
    /* the Creepy Steeple's basement (the parrot's room; front left, clear of the perch and the Star Piece
     * panel) to Twilight Town (its pipe from the sewers) */
    {"jin_08", PORT_RM_SHORTCUT_PIPES, KIND_PIPE, -60, 0, 115, 0, -1, "usu_00", "dokan_1", 0, 0, 0, 0,
     PORT_RM_RULE_STEEPLE_070},
    /* and back (0.7.1): once Mario has gone down it (PORT_GSWF_STEEPLE_PIPE_FIRST, so he has been at both ends), a
     * pipe in the empty house of the town's east side, as the remake has it. Not before he has his body and name back
     * (the walks to the Steeple without them are the story's), so from Doopliss's second defeat; from then on the
     * basement's comes out of it too, until then of the town's own (portRemakeShortcutTo) */
    {"jin_08", PORT_RM_SHORTCUT_PIPES, KIND_PIPE, -60, 0, 115, STORY_STG4_08_STEEPLE_DEMO_EXT, -1, "usu_00", "dokan_1",
     0, 0, 0, 0, PORT_RM_RULE_STEEPLE, STEEPLE_DOWN},
    {"usu_01", PORT_RM_SHORTCUT_PIPES, KIND_PIPE, HOUSE_PIPE_AT, STORY_STG4_15_02_BACK_TO_NORMAL,
     PORT_GSWF_STEEPLE_PIPE_FIRST, "jin_08", STEEPLE_DOWN, 0, 0, 0, 0, PORT_RM_RULE_STEEPLE, STEEPLE_TOWN},
    /* the Palace of Shadow: the hall before the throne rooms (by its Save Block) back to the gate; and the gate's
     * (the first room, las_00: on its floor (y 0) right of the entrance's dais, clear of the pillars at x +-125)
     * back up to that hall (in by its east door, by the pipe), there once Mario has come down the hall's
     * (PORT_RM_GSW_PALACE_PIPE), as the remake's shortcuts open from their far end (GitHub #76) */
    {"las_27", PORT_RM_SHORTCUT_PIPES, KIND_PIPE, 500, 0, 100, 0, -1, "las_00", "e_bero", 0, 0,
     PORT_RM_GSW_PALACE_PIPE},
    {"las_00", PORT_RM_SHORTCUT_PIPES, KIND_PIPE, -60, 0, -130, STORY_STG8_00_START, -1, "las_27", "e_bero", 0,
     PORT_RM_GSW_PALACE_PIPE, 0},

    /* the remake's (0.7.1): the gate and the hall before the last room (las_30), both ways, once the story is at the
     * last fights and Mario has been in that hall (PORT_GSWF_PALACE_HALL_REACHED, set as he comes in: palaceHall),
     * so there from his next visit. Each where the linked remake has it (portRemakeShortcutAt); these spots, on open
     * floor, are our own for when that can't be read (the gate's clear of Paper Mario 64's Bowser at -100, 0, 180) */
    {"las_00", PORT_RM_SHORTCUT_PIPES, KIND_PIPE, 0, 0, 230, STORY_STG8_15_GRODUS, PORT_GSWF_PALACE_HALL_REACHED,
     "las_30", PALACE_HALL, 0, 0, 0, 0, PORT_RM_RULE_PALACE, PALACE_GATE},
    {"las_30", PORT_RM_SHORTCUT_PIPES, KIND_PIPE, 1100, 0, 70, STORY_STG8_15_GRODUS, PORT_GSWF_PALACE_HALL_REACHED,
     "las_00", PALACE_GATE, 0, 0, 0, 0, PORT_RM_RULE_PALACE, PALACE_HALL},

    /* --- chapter shortcuts: the long walks each chapter makes more than once --- */
    /* chapter 4, Twilight Town and the Creepy Steeple (the whole Twilight Trail, every trip after Doopliss):
     * by the town's east gate, out to the Trail's end (in from gra_05), and back by its Save Block; once
     * the Steeple has been reached. Found from the Trail's end, as the remake's: the town's is there once
     * Mario has come down the Trail's (PORT_RM_GSW_TWILIGHT_PIPE) */
    {"usu_01", PORT_RM_CHAPTER_SHORTCUTS, KIND_PIPE, 330, 0, 130, STORY_STG4_08_STEEPLE_DEMO_EXT, -1, "gra_06",
     "sw_bero", 0, PORT_RM_GSW_TWILIGHT_PIPE, 0},
    {"gra_06", PORT_RM_CHAPTER_SHORTCUTS, KIND_PIPE, -220, 0, 160, STORY_STG4_08_STEEPLE_DEMO_EXT, -1, "usu_01",
     "e_bero", 0, 0, PORT_RM_GSW_TWILIGHT_PIPE},
    /* (chapter 5's is Keelhaul Key's jump stands, chapter 6's the Excess Express riding past Riverside) */
    /* chapter 8, the riddle tower's hub back to the palace's gate (the eight rooms' keys mean many trips
     * past the first halls) */
    {"las_10", PORT_RM_CHAPTER_SHORTCUTS, KIND_PIPE, -150, 0, 250, 0, -1, "las_00", "e_bero", 0, 0, 0},

    /* --- the remake's pipe room (remake_pipes_pc.c): the sewers' two warp pipe rooms (tik_16, tik_17: twins, the
     * second level's blue pipe rooms the remake made its one room of) already have the pipes to chapters 1, 2, 5 and
     * 6's towns (up on the back ledges); the rest of the remake's room is on their floors, each pipe there once its
     * chapter's Crystal Star has been to the Thousand-Year Door, and each leads into its town and back. On the floor
     * (y 0, z -52..37, from the rooms' collision), back against the ledges' wall, between the side doors (x +-300)
     * and the Super Switches (x +-125); Rogueport's in the room Mario comes into first (tik_16, from tik_15) --- */
    /* (the chapter pipes blue, as the remake's room's; Rogueport's stays green, as there: GitHub #80) */
    /* tik_16 east: Rogueport's plaza, opened by the blue switch before it, for good */
    {"tik_16", PORT_RM_PIPE_ROOM, KIND_PIPE, 200, 0, -30, 0, PORT_GSWF_PIPE_ROOM_ROGUEPORT, "gor_01",
     PORT_RM_PIPE_NAME(0), 0, 0, 0, 0, PORT_RM_PIPES_071, PORT_RM_PIPE_NAME(0)},
    {"tik_16", PORT_RM_PIPE_ROOM, KIND_HIDDEN, 200, 0, -30, 0, -1, "gor_01", PORT_RM_PIPE_NAME(0), 0, 0, 0, 0,
     PORT_RM_PIPES_071, PORT_RM_PIPE_NAME(0), "rm_pipe_0"},
    {"tik_16", PORT_RM_PIPE_ROOM, KIND_SWITCH, 200, 0, 20, 0, PORT_GSWF_PIPE_ROOM_ROGUEPORT, NULL, NULL, 0, 0, 0, 0,
     PORT_RM_PIPES_071, NULL, "rm_pipe_0"},
    {"gor_01", PORT_RM_PIPE_ROOM, KIND_PIPE, PORT_RM_PIPE_GOR, 0, PORT_GSWF_PIPE_ROOM_ROGUEPORT, "tik_16",
     PORT_RM_PIPE_NAME(0), 0, 0, 0, 0, PORT_RM_PIPES_071, PORT_RM_PIPE_NAME(0)},
    /* 3, tik_16 west: Glitzville's plaza */
    {"tik_16", PORT_RM_PIPE_ROOM, KIND_PIPE, -200, 0, -30, PORT_RM_PIPE_STORY_3, -1, "tou_01", PORT_RM_PIPE_NAME(3), 0,
     0, 0, PORT_MT_TINT_BLUE, PORT_RM_PIPES_071, PORT_RM_PIPE_NAME(3)},
    {"tou_01", PORT_RM_PIPE_ROOM, KIND_PIPE, PORT_RM_PIPE_TOU, PORT_RM_PIPE_STORY_3, -1, "tik_16",
     PORT_RM_PIPE_NAME(3), 0, 0, 0, PORT_MT_TINT_BLUE, PORT_RM_PIPES_071, PORT_RM_PIPE_NAME(3)},
    /* 4, tik_17 east: Twilight Town's east side */
    {"tik_17", PORT_RM_PIPE_ROOM, KIND_PIPE, 200, 0, -30, PORT_RM_PIPE_STORY_4, -1, "usu_01", PORT_RM_PIPE_NAME(4), 0, 0,
     0, PORT_MT_TINT_BLUE, PORT_RM_PIPES_071, PORT_RM_PIPE_NAME(4)},
    {"usu_01", PORT_RM_PIPE_ROOM, KIND_PIPE, PORT_RM_PIPE_USU, PORT_RM_PIPE_STORY_4, -1, "tik_17",
     PORT_RM_PIPE_NAME(4), 0, 0, 0, PORT_MT_TINT_BLUE, PORT_RM_PIPES_071, PORT_RM_PIPE_NAME(4)},
    /* 5: the ledge's comes out at the castaways' camp (the beach's own end stays for who raised it) */
    {"tik_17", PORT_RM_PIPE_ROOM, KIND_EXIT, 0, 0, 0, PORT_RM_PIPE_STORY_5, -1, "muj_01", PORT_RM_PIPE_NAME(5), 0, 0, 0,
     0, PORT_RM_PIPES_071_STORY, NULL, "dokan_2"},
    {"muj_01", PORT_RM_PIPE_ROOM, KIND_PIPE, PORT_RM_PIPE_MUJ, PORT_RM_PIPE_STORY_5, -1, "tik_17", "dokan_2", 0, 0, 0,
     PORT_MT_TINT_BLUE, PORT_RM_PIPES_071_STORY, PORT_RM_PIPE_NAME(5)},
    /* 7, tik_17 west: Fahr Outpost's houses */
    {"tik_17", PORT_RM_PIPE_ROOM, KIND_PIPE, -200, 0, -30, PORT_RM_PIPE_STORY_7, -1, "bom_02", PORT_RM_PIPE_NAME(7), 0,
     0, 0, PORT_MT_TINT_BLUE, PORT_RM_PIPES_071, PORT_RM_PIPE_NAME(7)},
    {"bom_02", PORT_RM_PIPE_ROOM, KIND_PIPE, PORT_RM_PIPE_BOM, PORT_RM_PIPE_STORY_7, -1, "tik_17",
     PORT_RM_PIPE_NAME(7), 0, 0, 0, PORT_MT_TINT_BLUE, PORT_RM_PIPES_071, PORT_RM_PIPE_NAME(7)},
    /* with a 0.7.0 friend online, 0.7.0's: one way, to where the sewers' warp pipe lands */
    {"tik_16", PORT_RM_PIPE_ROOM, KIND_PIPE, 200, 0, -30, STORY_STG1_31_FRANKLYS_HOUSE, -1, "gor_01", "s_bero", 0, 0,
     0, 0, PORT_RM_PIPES_070},
    {"tik_16", PORT_RM_PIPE_ROOM, KIND_PIPE, -200, 0, -30, STORY_STG3_51_FRANKLYS_HOUSE, -1, "tou_01",
     "a_door_mon", 0, 0, 0, PORT_MT_TINT_BLUE, PORT_RM_PIPES_070},
    {"tik_17", PORT_RM_PIPE_ROOM, KIND_PIPE, 200, 0, -30, STORY_STG4_31_FRANKLYS_HOUSE, -1, "usu_00", "dokan_1", 0,
     0, 0, PORT_MT_TINT_BLUE, PORT_RM_PIPES_070},
    {"tik_17", PORT_RM_PIPE_ROOM, KIND_PIPE, -200, 0, -30, STORY_STG7_END_TO_THE_LAST_DUNGEON, -1, "bom_00",
     "dokan", 0, 0, 0, PORT_MT_TINT_BLUE, PORT_RM_PIPES_070},

    /* --- Keelhaul Key: a jump stand each way between the castaways' camp and Skull Rock (jungle, path,
     * bridge; Flavio's favor and Marco's gem send Mario back and forth), once Bobbery has joined at the
     * rock: it throws Mario up and over to the other end. The camp's is switched on by the first jump from
     * Skull Rock's (the save's PORT_RM_GSW_KEELHAUL_STANDS): Mario opens the shortcut from its far end. The
     * camp's stands on the open sand west of the inn tent, not in front of its door (the tent's front wall is at
     * x 320..400, z -62: at x 320 the stand sat on the doorstep) --- */
    {"muj_01", PORT_RM_KEELHAUL, KIND_JUMP, 240, 0, -20, STORY_STG5_18_01_BOBBERY_JOINS, -1, "muj_05", "w_bero",
     130, PORT_RM_GSW_KEELHAUL_STANDS, 0},
    {"muj_05", PORT_RM_KEELHAUL, KIND_JUMP, 20, 0, -110, STORY_STG5_18_01_BOBBERY_JOINS, -1, "muj_01", "e_bero1",
     130, 0, PORT_RM_GSW_KEELHAUL_STANDS},
    /* as the remake's (0.7.1; the places, the lift and the scene's times our own): in the jungle (muj_03) a blue switch up on the west ledge, which Mario reaches from the
     * east; pressed, a blue jump stand drops at the ledge's foot, for good: up there from the west side too. No way
     * past anything: the ground and the ledge both run from the room's one side to the other */
    {"muj_03", PORT_RM_KEELHAUL, KIND_JUMP, STAND_AT, 0, PORT_GSWF_KEELHAUL_STAND_FIRST, NULL, NULL, STAND_POWER, 0, 0,
     0, PORT_RM_RULE_STAND},
    {"muj_03", PORT_RM_KEELHAUL, KIND_HIDDEN_JUMP, STAND_AT, 0, PORT_GSWF_KEELHAUL_STAND_FIRST, NULL, NULL, STAND_POWER,
     0, 0, 0, PORT_RM_RULE_STAND, NULL, STAND_ID},
    {"muj_03", PORT_RM_KEELHAUL, KIND_SWITCH, -260, 180, -75, 0, PORT_GSWF_KEELHAUL_STAND_FIRST, NULL, NULL, 0, 0, 0, 0,
     PORT_RM_RULE_STAND, NULL, STAND_ID},

    /* --- Save and Heart Blocks (60 above the floor, as the game's own) ---
     * Paper Cut's own: with "and more", and with no remake linked. The remake's are read from the player's copy
     * (linkedBlocks below) */
#define OURS(map, kind, x, y, z, price) \
    {map, PORT_RM_BLOCKS, kind, x, y, z, 0, -1, NULL, NULL, price, 0, 0, 0, PORT_RM_RULE_BLOCKS_MORE}
    /* the Pit of 100 Trials' entrance room (tik_06): both, on the floor behind the Pit's pipe, the Save Block to
     * its right and the Heart Block to its left (clear of the pipe, the Trouble Center's two NPCs at z -70 under
     * them, the Pit stagehand at (-175, -150) and the tall pipe's Spring Jump spot) */
    OURS("tik_06", KIND_SAVE, 95, 60, -105, 0),
    OURS("tik_06", KIND_HEART, -100, 60, -105, 10),
    /* Boggly Woods: a Heart Block by the Save Block at the sewer pipe */
    OURS("win_06", KIND_HEART, 205, 60, -50, 8),
    /* Twilight Trail: both, halfway along */
    OURS("gra_03", KIND_SAVE, -30, 60, -100, 0),
    OURS("gra_03", KIND_HEART, 40, 60, -100, 10),
    /* the Creepy Steeple: a Heart Block by the basement's Save Block */
    OURS("jin_11", KIND_HEART, -5, 60, -40, 10),
    /* the Pirate's Grotto: a Heart Block by the entrance's Save Block (in front of the cave pillar over the
     * shallow water floor so the heart and coin bubble stay clear) */
    OURS("dou_00", KIND_HEART, -45, 60, -15, 12),
    /* the Excess Express: a Heart Block by the engineer's cab's Save Block (each trip's copy of the car) */
    OURS("rsh_07_a", KIND_HEART, 140, 60, -145, 15),
    OURS("rsh_07_b", KIND_HEART, 140, 60, -145, 15),
    OURS("rsh_07_c", KIND_HEART, 140, 60, -145, 15),
    /* Riverside Station: both, in the hall with the stairs */
    OURS("eki_01", KIND_SAVE, -150, 60, 50, 0),
    OURS("eki_01", KIND_HEART, -80, 60, 50, 15),
    /* the X-Naut Fortress: both, before the door with the three locks */
    OURS("aji_18", KIND_SAVE, -80, 60, 40, 0),
    OURS("aji_18", KIND_HEART, 80, 60, 40, 20),
    /* the Palace of Shadow: a Heart Block by the fire-bar hall's Save Block, and both in the hall after the
     * riddle tower (on its floor at the foot of the stairs, right of the ? Block) */
    OURS("las_04", KIND_HEART, -950, 140, 100, 10),
    OURS("las_19", KIND_SAVE, 130, -480, 20, 0),
    OURS("las_19", KIND_HEART, 200, -480, 20, 10),
#undef OURS
};
#define THINGS ((int)(sizeof(kThings) / sizeof(kThings[0])))

/* The table as a built-in set of map edits (port/include/port/map_edits.h):
 * each thing under its setting and the story's flags; the map edits' runtime
 * places them as any mod's. */
static void builtinSet(void) {
    static const char* const kFences[] = {"a_kaidan_saku01", "a_kaidan_saku02", "a_kaidan_saku03"};
    static const int kTypes[] = {PORT_MT_PIPE,   PORT_MT_SAVE_BLOCK, PORT_MT_HEART_BLOCK, PORT_MT_JUMP_STAND,
                                 PORT_MT_SWITCH, PORT_MT_PIPE,       PORT_MT_EXIT,        PORT_MT_JUMP_STAND};
    static int sDone;
    PortMapThing m;
    int i;
    if (sDone) {
        return;
    }
    sDone = 1;
    for (i = 0; i < THINGS; i++) {
        const Thing* t = &kThings[i];
        portMapThingInit(&m, kTypes[t->kind]);
        m.pos[0] = t->x;
        m.pos[1] = t->y;
        m.pos[2] = t->z;
        m.setting = t->which;
        m.story = t->story;
        m.gswf = t->flag;
        if (t->needs > 0) {
            m.gsw = t->needs; /* (its far end not come through yet: not there, so no "!" over Mario on it) */
            m.gswMin = 1;
        }
        snprintf(m.to, sizeof(m.to), "%s", t->to != NULL ? t->to : "");
        snprintf(m.entrance, sizeof(m.entrance), "%s", t->toBero != NULL ? t->toBero : "");
        m.arg = t->arg;
        m.tint = t->tint;
        m.rule = t->rule;
        snprintf(m.bero, sizeof(m.bero), "%s", t->bero != NULL ? t->bero : "");
        if (t->kind == KIND_SWITCH) {
            /* (pressed: gone for good, as the game's own switches) */
            m.gswf = -1;
            m.gswfOff = t->flag;
            m.flagKind = PORT_MT_FLAG_GSWF;
            m.flagId = t->flag;
            snprintf(m.shows[0], sizeof(m.shows[0]), "%s", t->shows);
            m.pressed = strcmp(t->shows, STAND_ID) == 0 ? rm_stand_scene : NULL;
        } else if (t->kind == KIND_HIDDEN_JUMP) {
            m.gswf = -1;
            m.gswfOff = t->flag;
            m.hidden = 1;
            snprintf(m.id, sizeof(m.id), "%s", t->shows);
        } else if (t->kind == KIND_HIDDEN) {
            m.gswfOff = PORT_GSWF_PIPE_ROOM_ROGUEPORT;
            m.hidden = 1;
            snprintf(m.id, sizeof(m.id), "%s", t->shows);
        } else if (t->kind == KIND_EXIT) {
            snprintf(m.target, sizeof(m.target), "%s", t->shows);
        }
        if (t->bero != NULL && strcmp(t->bero, STEEPLE_DOWN) == 0) {
            m.usesGswf = PORT_GSWF_STEEPLE_PIPE_FIRST; /* (placed after the room was in: its own case, no entrance) */
        }
        if (t->opens > 0) {
            m.usesGsw = t->opens; /* (gone through: its near end there from now) */
            m.usesValue = 1;
        }
        portMapEditsAddBuiltin("remake", t->map, &m);
    }
    /* the Creepy Steeple's stairs: jin_03's three stairs (one stands at a time, by the switches in jin_01
     * and jin_02) each have a fence of collision along both sides (as tall as the room): off, Mario can
     * jump down from them to the floor */
    for (i = 0; i < 3; i++) {
        portMapThingInit(&m, PORT_MT_HIDE_COLLISION);
        m.setting = PORT_RM_STEEPLE_STAIRS;
        snprintf(m.target, sizeof(m.target), "%s", kFences[i]);
        portMapEditsAddBuiltin("remake", "jin_03", &m);
    }
}

/* --- Keelhaul Key's jump stand ---
 * The switch pressed: the camera goes to the stand's place, it falls there and settles, and play goes on. With Skip
 * scenes on it only appears. */
#define STAND_DROP 200.0f     /* it appears this high over its place */
#define STAND_FALL_FRAMES 24
#define STAND_BOUNCE_FRAMES 12
#define STAND_BOUNCE 8.0f
#define STAND_CLEAR 50.0f     /* who stands nearer hops aside, */
#define STAND_ASIDE 70        /* this far west (open ground; east is the ledge's step) */

/* (out, camera from x y z, to x y z): 0: just show it */
static USER_FUNC(evt_rm_stand_view) {
    static const float kAt[3] = {STAND_AT};
    const CameraEntry* cam = camGetPtr(CAMERA_3D);
    const int on = !portGameplus("skip_scenes") && !gp->inBattle;
    (void)isFirstCall;
    evtSetValue(event, event->args[0], on);
    if (on) {
        /* (as the room's camera looks, moved over there) */
        const float look[3] = {kAt[0], kAt[1] + 60.0f, kAt[2]};
        evtSetValue(event, event->args[1], (s32)(cam->cameraPos.x - cam->cameraAt.x + look[0]));
        evtSetValue(event, event->args[2], (s32)(cam->cameraPos.y - cam->cameraAt.y + look[1]));
        evtSetValue(event, event->args[3], (s32)(cam->cameraPos.z - cam->cameraAt.z + look[2]));
        evtSetValue(event, event->args[4], (s32)look[0]);
        evtSetValue(event, event->args[5], (s32)look[1]);
        evtSetValue(event, event->args[6], (s32)look[2]);
    }
    printf("[remake] muj_03: the switch: the jump stand %s\n", on ? "falls" : "is there");
    portLogFlushSoon();
    return EVT_RETURN_DONE;
}

static int underStand(const Vec* p) {
    static const float kAt[3] = {STAND_AT};
    const float dx = p->x - kAt[0], dz = p->z - kAt[2];
    return dx * dx + dz * dz < STAND_CLEAR * STAND_CLEAR && p->y < kAt[1] + STAND_DROP;
}

/* (Mario's out, x, y, z, his partner's out, x, y, z): who stands under it, and where they hop to */
static USER_FUNC(evt_rm_stand_under) {
    const MarioWork* m = marioGetPtr();
    const PartyEntry* p = partyGetPtr(marioGetPartyId());
    const Vec* who[2];
    int i;
    (void)isFirstCall;
    who[0] = m != NULL ? &m->position : NULL;
    who[1] = p != NULL ? &p->position : NULL;
    for (i = 0; i < 2; i++) {
        const int under = who[i] != NULL && underStand(who[i]);
        evtSetValue(event, event->args[4 * i], under);
        if (under) {
            evtSetValue(event, event->args[4 * i + 1], (s32)who[i]->x - STAND_ASIDE);
            evtSetValue(event, event->args[4 * i + 2], (s32)who[i]->y);
            evtSetValue(event, event->args[4 * i + 3], (s32)who[i]->z);
        }
    }
    return EVT_RETURN_DONE;
}

/* it appears in the air, falls and bounces once */
static USER_FUNC(evt_rm_stand_fall) {
    static const float kAt[3] = {STAND_AT};
    const char* name;
    MapObjectEntry* mobj;
    float y, t;
    int f;
    if (isFirstCall) {
        portMapEditsShow(STAND_ID);
        event->userdata[0] = 0;
        event->userdata[1] = 0;
    }
    name = portMapEditsMobj(STAND_ID);
    mobj = name != NULL ? mobjNameToPtrNoAssert(name) : NULL;
    if (mobj == NULL) {
        return ++event->userdata[1] < 300 ? EVT_RETURN_BLOCK : EVT_RETURN_DONE; /* (its model still loading) */
    }
    f = event->userdata[0]++;
    if (f < STAND_FALL_FRAMES) {
        t = (float)f / STAND_FALL_FRAMES;
        y = STAND_DROP * (1.0f - t * t);
    } else if (f < STAND_FALL_FRAMES + STAND_BOUNCE_FRAMES) {
        if (f == STAND_FALL_FRAMES) {
            mobj->position.y = kAt[1];
            psndSFXOn_3D("SFX_MOBJ_BLOCK_B_FLOAT_STOP1", &mobj->position);
        }
        t = (float)(f - STAND_FALL_FRAMES) / STAND_BOUNCE_FRAMES;
        y = 4.0f * STAND_BOUNCE * t * (1.0f - t);
    } else {
        y = 0.0f;
    }
    mobj->velocity.y = 0.0f; /* (its own fall, mobjdrv's, held off meanwhile) */
    mobj->position.y = kAt[1] + y;
    if (f < STAND_FALL_FRAMES + STAND_BOUNCE_FRAMES) {
        mobj->flags &= ~MOBJ_FLAG_FALL;
        mobjCalcMtx(mobj);
        return EVT_RETURN_BLOCK;
    }
    mobj->flags |= MOBJ_FLAG_FALL;
    mobjCalcMtx(mobj);
    return EVT_RETURN_DONE;
}

static EVT_BEGIN(rm_stand_scene)
    CALL(evt_rm_stand_view, LW(0), LW(1), LW(2), LW(3), LW(4), LW(5), LW(6))
    IF_INT_EQUAL(LW(0), 0)
        RETURN
    END_IF
    CALL(evt_mario_key_onoff, 0)
    CALL(evt_npc_stop_for_event)
    CALL(evt_cam3d_evt_set, LW(1), LW(2), LW(3), LW(4), LW(5), LW(6), 800, 11)
    CALL(evt_rm_stand_under, LW(0), LW(1), LW(2), LW(3), LW(4), LW(5), LW(6), LW(7))
    IF_INT_EQUAL(LW(4), 1)
        BEGIN_INLINE_EVENT
            CALL(evt_party_jump_pos, 0, LW(5), LW(6), LW(7), 400, 0, 20)
            CALL(evt_party_run, 0)
        END_INLINE_EVENT
    END_IF
    IF_INT_EQUAL(LW(0), 1)
        CALL(evt_mario_jump_pos, LW(1), LW(2), LW(3), 400, 0, 20)
        WAIT_MS(700)
    ELSE
        WAIT_MS(1100)
    END_IF
    CALL(evt_rm_stand_fall)
    WAIT_MS(600)
    CALL(evt_cam3d_evt_off, 500, 11)
    WAIT_MS(500)
    CALL(evt_npc_start_for_event)
    CALL(evt_mario_key_onoff, 1)
    RETURN
EVT_END()

/* --- the sewers' warp pipe --- */

static const struct {
    const char* area; /* the Journal's name for it: menu_monosiri_<area> */
    const char* map;
    const char* bero;
} kHubs[] = {
    {"gor", "gor_01", "s_bero"},     /* Rogueport's plaza, in from the harbor */
    {"nok", "nok_01", "dokan_1"},    /* Petalburg's pipe */
    {"win", "win_06", "dokan1"},     /* Boggly Woods' */
    {"tou", "tou_01", "a_door_mon"}, /* Glitzville: out of the Glitz Pit's door */
    {"usu", "usu_00", "dokan_1"},    /* Twilight Town's pipe */
    {"muj", "muj_02", "dokan_1"},    /* Keelhaul Key's */
    {"pik", "pik_01", "dokan_1"},    /* Poshley Heights' */
    {"bom", "bom_00", "dokan"},      /* Fahr Outpost's */
};
#define HUBS ((int)(sizeof(kHubs) / sizeof(kHubs[0])))

/* the plaza always; a chapter's hub once its Crystal Star is in, and while the story lets Mario arrive there as
 * fast travel does (port/include/port/fast_travel.h: the Sapphire Star is in hand from STG5_59, Keelhaul Key
 * open to sail to only from STG5_63; Poshley Heights while the train's chapter runs) */
static const char* hubBero(int i) {
    /* (Rogueport's: out of the plaza's own pipe, which stands there while Mario comes out of it) */
    return i == 0 && portRemakePipesRule(PORT_RM_PIPES_071) && portRemakeMap(PORT_RM_PIPE_ROOM) ? PORT_RM_PIPE_NAME(0)
                                                                                                : kHubs[i].bero;
}

/* (Keelhaul Key's: the pipe by the village once that is the one there) */
static const char* hubMap(int i, const char** bero) {
    if (portRemakePipeGone(kHubs[i].map, kHubs[i].bero)) {
        *bero = PORT_RM_PIPE_NAME(5);
        return "muj_01";
    }
    *bero = hubBero(i);
    return kHubs[i].map;
}

/* a chapter's Crystal Star is in: held, or its scene over in a file whose stars lie anywhere (there a star held says
 * nothing of its chapter; an Archipelago seed's may lie anywhere or not, so both count) */
static int starIn(int chapter) {
    const int held = !portRandoPoolStars() && pouchCheckItem((s16)(ITEM_DIAMOND_STAR + chapter - 1)) != 0;
    return held || (portOpenStarsAnywhere() && portOpenChapterStarDone(chapter));
}

static int hubLit(int i) {
    return i == 0 || (starIn(i) && portTravelStoryLets(kHubs[i].map));
}

/* the lit hubs, in order (the choice's rows), at most 7 and Stay here (a choice has 8 rows) */
static int litHubs(int* out) {
    int i, n = 0;
    for (i = 0; i < HUBS && n < 7; i++) {
        if (hubLit(i)) {
            out[n++] = i;
        }
    }
    return n;
}

/* The exit script of tik_14's side pipe: LW(0) 0 goes, with LW(13)/LW(14)
 * set, 1 stays (bero_case_init_check). */
static USER_FUNC(evt_rm_warp_pick) {
    int lit[HUBS];
    const int n = litHubs(lit);
    const int pick = (int)evtGetValue(event, event->args[0]);
    (void)isFirstCall;
    if (pick < 0 || pick >= n) {
        event->lwData[0] = 1;
        return EVT_RETURN_DONE;
    }
    {
        const char* bero;
        const char* map = hubMap(lit[pick], &bero);
        event->lwData[13] = (EvtWord)map;
        event->lwData[14] = (EvtWord)bero;
        printf("[remake] warp pipe: %s\n", map);
    }
    event->lwData[0] = 0;
    portLogFlushSoon();
    return EVT_RETURN_DONE;
}

static EVT_BEGIN(rm_warp_out)
    CALL(portEvtRemakeText, PORT_RM_TEXT_WARP_ASK, LW(12))
    CALL(evt_msg_print, MSG_PRINT_DIRECT, LW(12), 0, 0)
    CALL(portEvtRemakeText, PORT_RM_TEXT_WARP_SELECT, LW(12))
    CALL(evt_msg_select, MSG_PRINT_DIRECT, LW(12))
    CALL(evt_msg_continue)
    CALL(evt_rm_warp_pick, LW(0))
    RETURN
EVT_END()

/* tik_14's entrances: its side pipe (dokan_1, back to tik_06 otherwise)
 * asks where to while the setting is on */
static void warpPipe(BeroEntry* table) {
    BeroEntry* e;
    for (e = table; e != NULL && e->hitName != NULL; e++) {
        if (strcmp(e->hitName, "dokan_1") == 0) {
            e->exitEvent = portRemakeMap(PORT_RM_WARP_PIPES) ? rm_warp_out : NULL; /* (the REL's is NULL) */
        }
    }
}

/* --- Charlieton in Boggly Woods, a Toad at the end of the Pirate's Grotto --- */

/* Charlieton outside the Great Tree by its pipe from the sewers (mri_00), once
 * chapter 2 is over: his own stock, the one he sells from in Rogueport's
 * plaza (the badge shop's bargain slots, evt_win_other_select 14) */
#define CHARLIETON "rm_charlieton"
/* the Toad on the hidden dock past the Grotto (muj_10), once Mario has come
 * out there: supplies for Cortez (the badge shop's window over our list,
 * PORT_SELECT_REMAKE_TOAD) */
#define TOAD "rm_toad"

static const s32 kToadStock[] = {ITEM_SUPER_SHROOM, ITEM_MAPLE_SYRUP, ITEM_LIFE_SHROOM, ITEM_FIRE_FLOWER,
                                 ITEM_VOLT_SHROOM, ITEM_SLEEPY_SHEEP};

int portRemakeToadStock(int* out, int max) {
    int i, n = portMapEditsShopStock(out, max); /* (a map edit's shop NPC's window, the same one) */
    if (n >= 0) {
        return n;
    }
    n = 0;
    for (i = 0; i < (int)(sizeof(kToadStock) / sizeof(kToadStock[0])) && n < max; i++) {
        out[n++] = kToadStock[i];
    }
    return n;
}

/* (text, out): our line, printed by the talking NPC */
#define SAY(which)                                       \
    CALL(portEvtRemakeText, which, LW(10))               \
    CALL(evt_msg_print, MSG_PRINT_DIRECT, LW(10), 0, STRING("me"))

static EVT_BEGIN(rm_charlieton_talk)
#if VERSION >= VERSION_JP
    CALL(U_evt_badgeShop_get_special_zaiko, LW(0))
    IF_INT_EQUAL(LW(0), 0)
        SAY(PORT_RM_TEXT_CHARLIETON_SOLDOUT)
        RETURN
    END_IF
#endif
    CALL(evt_badgeShop_bottakuru_get_kind_cnt, LW(0))
    IF_INT_LESS_OR_EQUAL(LW(0), 0)
        SAY(PORT_RM_TEXT_CHARLIETON_SOLDOUT)
        RETURN
    END_IF
    SAY(PORT_RM_TEXT_CHARLIETON_HELLO)
    LABEL(0)
    CALL(evt_win_coin_on, 0, LW(12))
    CALL(evt_win_other_select, 14)
    IF_INT_EQUAL(LW(0), 0)
        CALL(evt_win_coin_off, LW(12))
        SAY(PORT_RM_TEXT_CHARLIETON_BYE)
        RETURN
    END_IF
    CALL(evt_pouch_get_coin, LW(0))
    IF_INT_LESS(LW(0), LW(3))
        CALL(evt_win_coin_off, LW(12))
        SAY(PORT_RM_TEXT_CHARLIETON_POOR)
        GOTO(0)
    END_IF
    CALL(evt_pouch_add_item, LW(1), LW(0))
    IF_INT_EQUAL(LW(0), -1)
        CALL(evt_win_coin_off, LW(12))
        SAY(PORT_RM_TEXT_CHARLIETON_FULL)
        RETURN
    END_IF
    CALL(evt_badgeShop_bottakuru_dec, LW(1))
    MULTIPLY(LW(3), -1)
    CALL(evt_pouch_add_coin, LW(3))
    CALL(evt_win_coin_wait, LW(12))
    CALL(evt_win_coin_off, LW(12))
    CALL(evt_badgeShop_bottakuru_get_kind_cnt, LW(0))
    IF_INT_LESS_OR_EQUAL(LW(0), 0)
        SAY(PORT_RM_TEXT_CHARLIETON_SOLDOUT)
        RETURN
    END_IF
    SAY(PORT_RM_TEXT_CHARLIETON_THANKS)
    GOTO(0)
    RETURN
EVT_END()

static EVT_BEGIN(rm_toad_talk)
    SAY(PORT_RM_TEXT_TOAD_HELLO)
    LABEL(0)
    CALL(evt_win_coin_on, 0, LW(12))
    CALL(evt_win_other_select, PORT_SELECT_REMAKE_TOAD)
    IF_INT_EQUAL(LW(0), 0)
        CALL(evt_win_coin_off, LW(12))
        SAY(PORT_RM_TEXT_TOAD_BYE)
        RETURN
    END_IF
    CALL(evt_pouch_get_coin, LW(0))
    IF_INT_LESS(LW(0), LW(3))
        CALL(evt_win_coin_off, LW(12))
        SAY(PORT_RM_TEXT_TOAD_POOR)
        GOTO(0)
    END_IF
    CALL(evt_pouch_add_item, LW(1), LW(0))
    IF_INT_EQUAL(LW(0), -1)
        CALL(evt_win_coin_off, LW(12))
        SAY(PORT_RM_TEXT_TOAD_FULL)
        RETURN
    END_IF
    MULTIPLY(LW(3), -1)
    CALL(evt_pouch_add_coin, LW(3))
    CALL(evt_win_coin_wait, LW(12))
    CALL(evt_win_coin_off, LW(12))
    SAY(PORT_RM_TEXT_TOAD_THANKS)
    GOTO(0)
    RETURN
EVT_END()
#undef SAY

static NpcSetupInfo sCharlietonSetup[] = {
    {CHARLIETON, NPC_FLAG_SHADOW_NO_COLLISION | NPC_FLAG_MOVE_ANIM | NPC_FLAG_TALK_ANIM, 0, NULL, NULL,
     rm_charlieton_talk},
    {NULL},
};
static NpcSetupInfo sToadSetup[] = {
    {TOAD, NPC_FLAG_SHADOW_NO_COLLISION | NPC_FLAG_MOVE_ANIM | NPC_FLAG_TALK_ANIM, 0, NULL, NULL, rm_toad_talk},
    {NULL},
};

/* LW(0) name, LW(1) model, LW(2) tribe (Shift-JIS, as the game's), LW(3..5) where, LW(6) facing, LW(7) setup */
static EVT_BEGIN(rm_merchant_spawn)
    CALL(evt_npc_entry, LW(0), LW(1))
    CALL(evt_npc_set_tribe, LW(0), LW(2))
    CALL(evt_npc_set_position, LW(0), LW(3), LW(4), LW(5))
    CALL(evt_npc_set_ry, LW(0), LW(6))
    CALL(evt_npc_setup, LW(7))
    CALL(evt_npc_set_anim, LW(0), STRING("S_1"))
    RETURN
EVT_END()

static void merchant(const char* name, const char* model, const char* tribe, int x, int y, int z, int ry,
                     NpcSetupInfo* setup) {
    EventEntry* e;
    if (npcNameToPtr_NoAssert(name) != NULL) {
        return;
    }
    e = evtEntry(rm_merchant_spawn, 0, 0);
    e->lwData[0] = (EvtWord)name;
    e->lwData[1] = (EvtWord)model;
    e->lwData[2] = (EvtWord)tribe;
    e->lwData[3] = x;
    e->lwData[4] = y;
    e->lwData[5] = z;
    e->lwData[6] = ry;
    e->lwData[7] = (EvtWord)setup;
    printf("[remake] %s: %s\n", gp->currentMapName, name);
    portLogFlushSoon();
}

static void merchants(const char* map) {
    /* (tests, $TTYD_RULE_TRACE: the setting asked as a room loads) */
    portRuleTrace("remake_merchants", portRemakeMap(PORT_RM_MERCHANTS), "%s: the remake's merchants %s", map,
                  portRemakeMap(PORT_RM_MERCHANTS) ? "asked for" : "left out");
    if (!portRemakeMap(PORT_RM_MERCHANTS)) {
        return;
    }
    /* ボッタクール, キノピオ */
    if (strcmp(map, "mri_00") == 0 && swByteGet(GSW_STORY_PROGRESS) >= STORY_STG2_44_FINDING_DON_PIANTA) {
        merchant(CHARLIETON, "c_botta", "\x83\x7B\x83\x62\x83\x5E\x83\x4E\x81\x5B\x83\x8B", 330, 40, 330, 90, /* (y: the ground there) */
                 sCharlietonSetup);
    }
    if (strcmp(map, "muj_10") == 0 && swByteGet(GSW_STORY_PROGRESS) >= STORY_STG5_32_CORTEZS_WARNING) {
        merchant(TOAD, "c_kinopio", "\x83\x4C\x83\x6D\x83\x73\x83\x49", -430, 25, -20, 90, sToadSetup); /* (on the dock: y 25) */
    }
}

/* --- texts --- */

int portEvtRemakeOn(struct EventEntry* event, int isFirstCall) {
    const int which = (int)evtGetValue(event, event->args[0]);
    const int on = portRemakeMap(which);
    (void)isFirstCall;
    evtSetValue(event, event->args[1], on);
    /* (in the log, for the tests: the rooms whose own scripts ask, dou_11's second barrels, muj_02's Fuzzies) */
    if (which >= 0 && which < PORT_RM_COUNT) {
        portRuleTrace(portRemakeMapKey(which), on, "%s's own script asks: %s", gp->currentMapName, on ? "on" : "off");
        printf("[remake] %s asks %s: %s\n", gp->currentMapName, portRemakeMapKey(which), on ? "on" : "off");
    }
    return EVT_RETURN_DONE;
}

/* the merchants' lines, from PORT_RM_TEXT_CHARLIETON_HELLO on (English, the
 * key in port/assets/lang/<code>/remake-maps.txt; a line at most about 30
 * letters, as the game's own speech) */
static const char* const kSpeech[] = {
    "Well, well! Fancy meeting you\nout here in the woods, pal!\n<k>\n<p>\nI brought a few of my finest\nwares along. Take a look!<k>",
    "Come back anytime, pal!<k>",
    "Whoa there! You're a little\nshort on coins, buddy.<k>",
    "Your hands are full, pal!\nCome back when there's room.<k>",
    "Pleasure doing business!\nAnything else catch your eye?<k>",
    "Sorry, pal, I'm all sold out!\nCatch me in Rogueport later.<k>",
    "Phew, you made it through!\nI've got supplies for the\nrest of the trip.<k>",
    "Good luck out there!<k>",
    "Oh no, you don't have\nenough coins for that.<k>",
    "You can't carry any more!<k>",
    "Thanks! Anything else?<k>",
    "Look, a pipe! That wasn't\nthere before. I bet it goes\nback to the palace's gate.<k>",
};

/* the menu language's, in the game's encoding (port/assets/lang/<code>/remake-maps.txt) */
int portEvtRemakeText(struct EventEntry* event, int isFirstCall) {
    static char sText[PORT_RM_TEXT_COUNT][512];
    const int which = (int)evtGetValue(event, event->args[0]);
    char* out;
    size_t n = 0;
    int i;
    (void)isFirstCall;
    if (which < 0 || which >= PORT_RM_TEXT_COUNT) {
        return EVT_RETURN_DONE;
    }
    out = sText[which];
    out[0] = '\0';
    switch (which) {
        case PORT_RM_TEXT_WARP_ASK:
            snprintf(out, sizeof(sText[0]), "%s\n<o>", portTrGame("Where would you like to go?"));
            break;
        case PORT_RM_TEXT_WARP_SELECT: {
            int lit[HUBS];
            const int count = litHubs(lit);
            /* (its top at 140, as the game's own eight-row list in the Glitz Pit (tou_04): higher, eight rows
             * cover the question's line) */
            n = (size_t)snprintf(out, sizeof(sText[0]), "<select 0 -2 260 999>");
            for (i = 0; i < count && n < sizeof(sText[0]); i++) {
                char tag[24];
                const char* name;
                snprintf(tag, sizeof(tag), "menu_monosiri_%s", kHubs[lit[i]].area);
                name = msgSearch(tag);
                n += (size_t)snprintf(out + n, sizeof(sText[0]) - n, "\n%s", name != NULL ? name : kHubs[lit[i]].map);
            }
            if (n < sizeof(sText[0])) {
                snprintf(out + n, sizeof(sText[0]) - n, "\n%s", portTrGame("Stay here"));
            }
            break;
        }
        case PORT_RM_TEXT_EXPRESS_ASK:
            snprintf(out, sizeof(sText[0]), "%s\n<o>", portTrGame("Stop at Riverside Station\non the way?"));
            break;
        case PORT_RM_TEXT_EXPRESS_SELECT:
            snprintf(out, sizeof(sText[0]), "<select 0 0 260 999>\n%s\n%s", portTrGame("Stop at Riverside"),
                     portTrGame("Ride straight through"));
            break;
        default:
            if (which >= PORT_RM_TEXT_CHARLIETON_HELLO) {
                snprintf(out, sizeof(sText[0]), "%s", portTrGame(kSpeech[which - PORT_RM_TEXT_CHARLIETON_HELLO]));
            }
            break;
    }
    evtSetValue(event, event->args[1], (EvtWord)portTextOwn(out));
    return EVT_RETURN_DONE;
}

static s32 sMerchantsFor; /* the room load the merchants were placed for */

/* --- the room --- */

/* what the room's entrances and merchants were made with (a change in the room: portRemakeMapsLive) */
static int sRoomWarp, sRoomTik06, sRoomMerchants;

static int tik06Wanted(void) {
    return portDirectorsCut() || portRemakeMap(PORT_RM_WARP_PIPES);
}

/* --- Keelhaul Key's sea cave: the Black Skull's way out of the Grotto ---
 * The disc has it but never opens it: the hidden dock (muj_10, the Grotto's end, where the Black Skull lies
 * moored) has an exit at its east end, out over the water (e_bero, with no entry in its table), and the beach
 * (muj_00) one in the sea in the rock the ship breaks out of in chapter 5 (n_bero, into muj_10's e_bero). Once
 * chapter 5 is over (the setting on) the dock gets its way out to the beach's n_bero, and the ship's hidden
 * hull its collision off: both ends are open water, for Mario on Sushie's back (port/include/port/pm64.h).
 * The dock's end is drawn as the cove's wall (S_r_kabe, one plane down the room's whole east side), so its way is
 * taken in the open water before it (rm_cave_watch: Mario swimming east in the cove's mouth swims on a little as
 * the screen fades, never up to the rock), and he comes back in there (rm_cave_enter: set down on the water facing
 * west as the screen comes up); the e_bero plane itself, with no road of its own, is a wall behind it.
 * Without her neither end is reached. Shut (the setting off, or before then), the beach's n_bero is left out of
 * its table and made a wall: the game never lets Mario reach it, but Sushie would, and the dock has no entrance to
 * arrive by (Mario dropped from the sky in the middle of the cove). */
#define CAVE_ENTRIES 8
static BeroEntry sCave[CAVE_ENTRIES];

static int seaCaveOpen(void) {
    return portRemakeMap(PORT_RM_KEELHAUL) && swByteGet(GSW_STORY_PROGRESS) >= STORY_STG5_58_FAIR_WINDS;
}

/* the room's table (LW(0)) copied into ours, without the entrance named drop ("" none); its count, or -1 when it
 * isn't the table we know (too long, or it has e_bero already) */
static int caveCopy(const BeroEntry* own, const char* drop) {
    int i, n = 0;
    for (i = 0; own[i].hitName != NULL; i++) {
        if (i >= CAVE_ENTRIES - 2 || (drop[0] == '\0' && strcmp(own[i].hitName, "e_bero") == 0)) {
            return -1;
        }
        if (strcmp(own[i].hitName, drop) != 0) {
            sCave[n++] = own[i];
        }
    }
    memset(&sCave[n], 0, 2 * sizeof(BeroEntry));
    return n;
}

/* the cove's mouth: open water before the east wall, out of reach of the rock (its plane is x 500) */
#define CAVE_MOUTH_X 380.0f
#define CAVE_MOUTH_Z 90.0f
#define CAVE_IN_X 410

/* (out, x, z): Mario on Sushie's back in the cove's mouth, swimming east (on his way out, not just come in); where
 * he swims on to as the screen fades */
static USER_FUNC(evt_rm_cave_mouth) {
    const MarioWork* m = marioGetPtr();
    int out = 0;
    (void)isFirstCall;
    if (m != NULL && marioChkKey() && marioChkCtrl() && portPm64Swimming() && m->position.x >= CAVE_MOUTH_X &&
        m->position.z <= CAVE_MOUTH_Z && m->position.z >= -CAVE_MOUTH_Z && m->baseSpeed > 0.5f &&
        m->directionView >= 45.0f && m->directionView <= 135.0f) {
        out = 1;
        evtSetValue(event, event->args[1], (s32)(m->position.x + 30.0f < 450.0f ? m->position.x + 30.0f : 450.0f));
        evtSetValue(event, event->args[2], (s32)m->position.z);
        printf("[remake] muj_10: out through the sea cave from %.0f %.0f %.0f\n", m->position.x, m->position.y,
               m->position.z);
        portLogFlushSoon();
    }
    evtSetValue(event, event->args[0], out);
    return EVT_RETURN_DONE;
}

static EVT_BEGIN(rm_cave_watch)
    LABEL(0)
    WAIT_FRAMES(1)
    CALL(evt_rm_cave_mouth, LW(0), LW(1), LW(2))
    IF_INT_EQUAL(LW(0), 0)
        GOTO(0)
    END_IF
    CALL(evt_mario_key_onoff, 0)
    BEGIN_INLINE_EVENT
        CALL(evt_mario_mov_pos2, LW(1), LW(2), FLOAT(150.0f))
    END_INLINE_EVENT
    WAIT_MS(150)
    CALL(evt_bero_mapchange, STRING("muj_00"), STRING("n_bero"))
    RETURN
EVT_END()

/* (out): the cove's water is Mario's shore now (Sushie carries him on); 0 when she isn't out to, and he is set on
 * the east dock instead */
static USER_FUNC(evt_rm_cave_shore) {
    const int on = portPm64ShoreHere();
    (void)isFirstCall;
    evtSetValue(event, event->args[0], on);
    printf("[remake] muj_10: in from the sea cave%s\n", on ? ", on Sushie's back" : ", set on the dock (no Sushie)");
    portLogFlushSoon();
    return EVT_RETURN_DONE;
}

/* the way in (e_bero's enter script; LW(0) 1: no walk in): set down in the cove's mouth facing west, his partner
 * under him, as the screen comes up */
static EVT_BEGIN(rm_cave_enter)
    CALL(evt_mario_set_pos, CAVE_IN_X, 2, 0)
    CALL(evt_rm_cave_shore, LW(0))
    IF_INT_EQUAL(LW(0), 0)
        CALL(evt_mario_set_pos, 250, 25, -60)
    END_IF
    CALL(evt_mario_get_pos, 0, LW(1), LW(2), LW(3))
    CALL(evt_party_set_pos, 0, LW(1), LW(2), LW(3))
    CALL(evt_mario_set_dir, 270, 0, 0)
    CALL(evt_party_set_dir, 0, 270, 0)
    SET_VALUE(LW(0), 1)
    RETURN
EVT_END()

static s32 sCaveWatchFor; /* the room load the cove's watch was started for */

static void seaCave(struct EventEntry* event) {
    const BeroEntry* own = (const BeroEntry*)event->lwData[0];
    const int beach = strcmp(gp->currentMapName, "muj_00") == 0;
    int n;
    if ((!beach && strcmp(gp->currentMapName, "muj_10") != 0) || own == NULL || own == sCave) {
        return;
    }
    /* (tests, $TTYD_RULE_TRACE: the setting asked as the room loads) */
    portRuleTrace("remake_keelhaul", portRemakeMap(PORT_RM_KEELHAUL), "%s: the sea cave %s", gp->currentMapName,
                  seaCaveOpen() ? "open" : "shut");
    if (beach) {
        if (seaCaveOpen()) {
            printf("[remake] muj_00: the sea cave open%s\n",
                   strcmp(gp->beroEnterName, "n_bero") == 0 ? ", Mario in from it" : "");
        } else if (caveCopy(own, "n_bero") >= 0 && hitNameToPtr("n_bero") != NULL) {
            /* and its plane a wall, as the game closes a way (dou_11's bomb wall): past it is only the cave's
             * ledge and then nothing to stand on */
            event->lwData[0] = (EvtWord)sCave;
            hitObjAttrOff("n_bero", HIT_ATTR_PASS_THROUGH);
            printf("[remake] muj_00: the sea cave shut, its n_bero left out\n");
        }
        portLogFlushSoon();
        return;
    }
    if (!seaCaveOpen()) {
        /* (its plane a wall too, where the cove's wall is drawn: Sushie swam through it onto the strip of floor
         * past it and fell off its end) */
        if (hitNameToPtr("e_bero") != NULL) {
            hitObjAttrOff("e_bero", HIT_ATTR_PASS_THROUGH);
        }
        return;
    }
    if ((n = caveCopy(own, "")) < 0) {
        return;
    }
    /* the beach's n_bero's other end, to arrive by: a road, so Mario is first set on the floor past its plane (out
     * of the screen's black; never on the water before his partner is there to carry him), then on the water by
     * its enter script (rm_cave_enter, no walk in); its case standing on the plane, which never happens: the way
     * out is rm_cave_watch's */
    sCave[n].hitName = "e_bero";
    sCave[n].directionId = BERO_DIR_AUTO;
    sCave[n].centerPosition = BERO_POS_AUTO;
    sCave[n].length = -1;
    sCave[n].enterEvent = rm_cave_enter;
    sCave[n].caseType = 0; /* (CASE_COND_STAND_ON) */
    sCave[n].nextMapName = "muj_00";
    sCave[n].nextBeroName = "n_bero";
    event->lwData[0] = (EvtWord)sCave;
    hitObjAttrOff("e_bero", HIT_ATTR_PASS_THROUGH);
    if (gp->mapEventId == 0 || gp->mapEventId != sCaveWatchFor) {
        sCaveWatchFor = gp->mapEventId;
        evtEntry(rm_cave_watch, 0, 0);
    }
    /* the Black Skull gone (its model hidden from chapter 5's end, muj_10.c), its hull's collision with it: the
     * water where she lay open to swim, no invisible ship in it (the game leaves A_b on, out of reach but by
     * Sushie; its door to muj_11 with it) */
    if (hitNameToPtr("A_b") != NULL) {
        hitGrpFlagOn("A_b", HIT_FLAG_OFF);
    }
    printf("[remake] muj_10: the sea cave open, e_bero out to muj_00's n_bero\n");
    portLogFlushSoon();
}

/* --- the two-way shortcut pipes ---
 * Their things are kThings' (bero set); here is what the rooms' entrance tables need, so Mario comes out of them as
 * of any pipe of the game's. An end not open yet is only a line in the table: nothing stands there to go down. */
typedef struct End {
    const char* map;
    const char* bero; /* its collision's name, so its entrance's (PORT_RM_PIPE_PREFIX, one letter past it) */
    const char* to;
    const char* toBero;
    signed char which; /* PORT_RM_* */
    short rule;        /* PORT_RM_RULE_* */
    const EvtWord* enter; /* Mario coming out */
    const EvtWord* leave; /* Mario going in (NULL: nothing) */
} End;

/* Mario coming out: once it stands there (its model may still be loading) */
static USER_FUNC(evt_rm_end_wait) {
    static int sWaited;
    if (isFirstCall) {
        sWaited = 0;
    }
    if (hitNameToPtr(gp->beroEnterName) == NULL && ++sWaited < 300) {
        return EVT_RETURN_BLOCK;
    }
    return EVT_RETURN_DONE;
}

static EVT_BEGIN(rm_end_enter)
    CALL(evt_rm_end_wait)
    SET_VALUE(LW(0), 0)
    RETURN
EVT_END()

/* down the Steeple's: the town's end is there from now (LW(0) 0: he goes) */
static EVT_BEGIN(rm_steeple_leave)
    SET_VALUE(GSWF(PORT_GSWF_STEEPLE_PIPE_FIRST), 1)
    SET_VALUE(LW(0), 0)
    RETURN
EVT_END()

/* Out of the house's pipe: the house is opened round Mario by the game's own script for a room begun indoors
 * (evt_door_open_quick: the front away, the inside shown, the town dark, the people in there and Mario lit, the sound as
 * indoors), then he comes out as of any pipe. The door is the room's own, so it lets him out as ever */
/* (out, coming out: 1, going down: 0): the house's door, 0 none to be opened or shut by this game */
static USER_FUNC(evt_rm_house_door) {
    DoorParam* d = portDoorNamed(HOUSE_DOOR);
    const int out = (int)evtGetValue(event, event->args[1]);
    (void)isFirstCall;
    if (d != NULL && portStateSyncCoopGuest()) {
        /* (a co-op guest's game shows the host's houses as the host's does, port/statesync.h's portStateSyncDoor*: opened
           here too, it was shut again until the host's word came) */
        evtSetValue(event, event->args[0], 0);
        return EVT_RETURN_DONE;
    }
    evtSetValue(event, event->args[0], (EvtWord)d);
    printf("[remake] usu_01: %s the pipe in the house%s\n", out ? "out of" : "down", d != NULL ? "" : ": its door isn't known");
    portLogFlushSoon();
    return EVT_RETURN_DONE;
}

static EVT_BEGIN(rm_house_enter)
    CALL(evt_rm_house_door, LW(0), 1)
    IF_INT_NOT_EQUAL(LW(0), 0)
        CALL_CHILD(evt_door_open_quick)
    END_IF
    CALL(evt_rm_end_wait)
    SET_VALUE(LW(0), 0)
    RETURN
EVT_END()

/* down the house's: its door's own script for going out gives the music and the town's sounds back (the rest of the
 * house goes with the room) */
static EVT_BEGIN(rm_house_leave)
    CALL(evt_rm_house_door, LW(0), 0)
    IF_INT_NOT_EQUAL(LW(0), 0)
        CALL(evt_door_param, LW(0), 7, LW(1), LW(2))
        IF_INT_NOT_EQUAL(LW(2), 0)
            SPAWN_EVENT(LW(2))
        END_IF
    END_IF
    SET_VALUE(LW(0), 0)
    RETURN
EVT_END()

void portRemakeHousePipe(const char* name) {
    const u32 lit = ANIM_MATERIAL_FLAG_NO_BLEND | ANIM_MATERIAL_FLAG_NO_BLEND2;
    MapObjectEntry* mobj;
    if (gp == NULL || strcmp(gp->currentMapName, "usu_01") != 0 || strcmp(name, STEEPLE_TOWN + 5) != 0 ||
        (mobj = mobjNameToPtrNoAssert(name)) == NULL) {
        return;
    }
    if (portDoorShown(HOUSE_DOOR)) {
        animPoseSetMaterialFlagOn(mobj->poseId, lit);
        mobj->flags &= ~(MOBJ_FLAG_INVISIBLE | MOBJ_FLAG_NO_SHADOW);
    } else {
        animPoseSetMaterialFlagOff(mobj->poseId, lit);
        mobj->flags |= MOBJ_FLAG_INVISIBLE | MOBJ_FLAG_NO_SHADOW;
    }
}

/* A pipe's fade starts: he goes down inside an open house, or comes out of the house's pipe (it is opened just after) */
int portRemakeHouseFade(void) {
    return gp != NULL && ((psndGetFlag() & PSND_FLAG_MUTE_DOOR_SFX) != 0 ||
                          (strcmp(gp->currentMapName, "usu_01") == 0 && strcmp(gp->beroEnterName, STEEPLE_TOWN) == 0));
}

/* A trip that puts Mario back where he stood (a special place's, a screening's) comes back by the way he came in: not out
 * of the house's pipe once he has left the house, or it would be opened round nobody and he stood in the dark town */
int portRemakeHouseLeft(void) {
    return gp != NULL && strcmp(gp->currentMapName, "usu_01") == 0 && strcmp(gp->beroEnterName, STEEPLE_TOWN) == 0 &&
           !portDoorShown(HOUSE_DOOR);
}

void portRemakeHouseDoor(const char* mapobj) {
    if (mapobj != NULL && strcmp(mapobj, HOUSE_DOOR) == 0) {
        portRemakeHousePipe(STEEPLE_TOWN + 5); /* (past "MOBJ_") */
    }
}

static const End kEnds[] = {
    {"las_00", PALACE_GATE, "las_30", PALACE_HALL, PORT_RM_SHORTCUT_PIPES, PORT_RM_RULE_PALACE, rm_end_enter, NULL},
    {"las_30", PALACE_HALL, "las_00", PALACE_GATE, PORT_RM_SHORTCUT_PIPES, PORT_RM_RULE_PALACE, rm_end_enter, NULL},
    {"jin_08", STEEPLE_DOWN, "usu_00", "dokan_1", PORT_RM_SHORTCUT_PIPES, PORT_RM_RULE_STEEPLE, rm_end_enter,
     rm_steeple_leave},
    {"usu_01", STEEPLE_TOWN, "jin_08", STEEPLE_DOWN, PORT_RM_SHORTCUT_PIPES, PORT_RM_RULE_STEEPLE, rm_house_enter,
     rm_house_leave},
    {NULL},
};

static int endOn(const End* e) {
    return portRemakeMap(e->which) && portRemakeMapRule(e->rule);
}

/* on the floor of the town's house */
static int inHouse(const float at[3]) {
    const float dx = (at[0] - HOUSE_DOOR_X) * 0.7071f, dz = (at[2] - HOUSE_DOOR_Z) * 0.7071f;
    const float side = dx + dz, in = dx - dz;
    return side > HOUSE_LEFT && side < HOUSE_RIGHT && in > HOUSE_NEAR && in < HOUSE_FAR && fabsf(at[1]) < 20.0f;
}

/* the basement's comes out of the house's pipe once that one is open (story: the file's now), so there and back are one way */
static int steepleToHouse(const char* bero) {
    return strcmp(bero, STEEPLE_DOWN) == 0 && portStoryReached(STORY_STG4_15_02_BACK_TO_NORMAL);
}

void portRemakeShortcutTo(const char* bero, char* to, size_t toSize, char* entrance, size_t entranceSize) {
    if (bero != NULL && steepleToHouse(bero)) {
        snprintf(to, toSize, "usu_01");
        snprintf(entrance, entranceSize, "%s", STEEPLE_TOWN);
    }
}

/* the pipe's thing in its room (kThings), NULL none */
static const Thing* endThing(const char* map, const char* bero) {
    int i;
    for (i = 0; map != NULL && bero != NULL && i < THINGS; i++) {
        if (kThings[i].bero != NULL && strcmp(kThings[i].map, map) == 0 && strcmp(kThings[i].bero, bero) == 0) {
            return &kThings[i];
        }
    }
    return NULL;
}

int portRemakeShortcutAt(const char* bero, float at[3]) {
    const End* e;
    for (e = kEnds; e->map != NULL && gp != NULL && bero != NULL; e++) {
        if (strcmp(e->map, gp->currentMapName) == 0 && strcmp(e->bero, bero) == 0) {
            const Thing* t = endThing(e->map, bero);
            if (t == NULL) {
                return 0;
            }
            at[0] = t->x;
            at[1] = t->y;
            at[2] = t->z;
            if (e->rule == PORT_RM_RULE_PALACE || strcmp(bero, STEEPLE_TOWN) == 0) { /* (the remake's own places, once a room load) */
                static char sMap[16];
                static s32 sLoad;
                static float sAt[3];
                static int sFound;
                if (strcmp(sMap, e->map) != 0 || (gp->mapEventId != 0 && gp->mapEventId != sLoad)) {
                    snprintf(sMap, sizeof(sMap), "%s", e->map);
                    sLoad = gp->mapEventId;
                    if (e->rule == PORT_RM_RULE_PALACE) {
                        sFound = portRemakePlacePipe(e->map, e->to, sAt);
                    } else {
                        /* (the remake's leads to the room beside the basement; not in this house: ours) */
                        sFound = portRemakePlacePipe(e->map, "jin_07", sAt);
                        printf("[remake] %s: the linked remake's pipe to the Steeple: %d at %.0f %.0f %.0f\n", e->map, sFound,
                               sFound ? sAt[0] : 0.0f, sFound ? sAt[1] : 0.0f, sFound ? sAt[2] : 0.0f);
                        sFound = sFound && inHouse(sAt);
                    }
                    printf("[remake] %s: the pipe's place is %s\n", sMap, sFound ? "the linked remake's" : "our own");
                    portLogFlushSoon();
                }
                if (sFound) {
                    memcpy(at, sAt, sizeof(sAt));
                }
            }
            return 1;
        }
    }
    return 0;
}

int portRemakeShortcutLink(int i, const char** map, const char** to) {
    const End* e;
    for (e = kEnds; e->map != NULL; e++) {
        const Thing* t = endThing(e->map, e->bero);
        if (t != NULL && endOn(e) && portStoryReached(t->story) && (t->flag < 0 || swGet(t->flag)) && i-- == 0) {
            *map = e->map;
            *to = steepleToHouse(e->bero) ? "usu_01" : e->to;
            return 1;
        }
    }
    return 0;
}

#define END_ENTRIES 20
static BeroEntry sEnds[END_ENTRIES];
static char sEndsMap[16]; /* the room it is now ("": none) */

/* the room's table (LW(0), the pipe room's changes in it) with its shortcut pipes' entrances */
static void endsRoom(struct EventEntry* event) {
    const BeroEntry* own = (const BeroEntry*)event->lwData[0];
    const End* e;
    int n = 0;
    sEndsMap[0] = '\0';
    if (own == NULL) {
        return;
    }
    while (own[n].hitName != NULL) {
        n++;
    }
    for (e = kEnds; e->map != NULL; e++) {
        BeroEntry* b;
        if (strcmp(e->map, gp->currentMapName) != 0 || !endOn(e)) {
            continue;
        }
        if (n + 2 > END_ENTRIES) {
            printf("[remake] %s: no room for its shortcut pipe's entrance\n", e->map);
            return;
        }
        if (sEndsMap[0] == '\0') {
            memset(sEnds, 0, sizeof(sEnds));
            memcpy(sEnds, own, (size_t)n * sizeof(BeroEntry));
            event->lwData[0] = (EvtWord)sEnds;
            snprintf(sEndsMap, sizeof(sEndsMap), "%s", gp->currentMapName);
        }
        b = &sEnds[n++];
        b->hitName = e->bero;
        b->type = BERO_TYPE_PIPE;
        b->directionId = BERO_DIR_DOWN;
        b->centerPosition = BERO_POS_AUTO;
        b->length = -1;
        b->enterEvent = (EvtWord*)e->enter;
        b->caseType = 6; /* (CASE_COND_STAND_ON_STICK_DOWN, as the rooms' own) */
        b->exitEvent = (EvtWord*)e->leave;
        b->nextMapName = e->to;
        b->nextBeroName = e->toBero;
        if (steepleToHouse(e->bero)) {
            b->nextMapName = "usu_01";
            b->nextBeroName = STEEPLE_TOWN;
        }
        b->enterAnimeType = 1;
        b->exitAnimeType = 1;
    }
}

int portRemakeShortcutEntrance(const char* bero) {
    int i;
    if (bero == NULL || gp == NULL || strcmp(sEndsMap, gp->currentMapName) != 0) {
        return 0;
    }
    for (i = 0; sEnds[i].hitName != NULL; i++) {
        if (strcmp(sEnds[i].hitName, bero) == 0) {
            return 1;
        }
    }
    return 0;
}

/* (the modes, and what they lend, are the Aurora build's: port/mode_lending.h) */
static int modeLends(void) {
#ifdef TTYD_BACKEND_AURORA
    return portModeLending() != 0;
#else
    return 0;
#endif
}

int portRemakeSceneFree(void) {
    const MarioWork* m = marioGetPtr();
    return m != NULL && !gp->inBattle && seqGetSeq() == SEQ_GAME && marioChkKey() && marioChkCtrl() &&
           m->characterId == 0 &&
           (m->currMotionId == MARIO_MOTION_STAY || m->currMotionId == MARIO_MOTION_WALK ||
            m->currMotionId == MARIO_MOTION_DASH) &&
           ((u32)m->flags & (MARIO_FLAG_IS_JUMPING | MARIO_FLAG_IS_FALLING | MARIO_FLAG_IS_CARRYING_BOBBERY |
                             MARIO_FLAG_PAPER_MODE | MARIO_FLAG_TUBE_MODE | MARIO_FLAG_BG_MODE |
                             (u32)MARIO_FLAG_IS_8_BIT)) == 0 &&
           !portPm64Swimming() && !modeLends() && !portStateSyncCoopGuest();
}

/* --- the Palace of Shadow's last hall ---
 * Its new pipe shows from the visit after the first; the first time Mario comes near it his partner points it out,
 * once a file. */
#define HALL_NEAR 320.0f

/* (out, partner's facing, Mario's): 0 not yet, 1 now, 2 never (seen, or nobody to say it) */
static USER_FUNC(evt_rm_hall_near) {
    const MarioWork* m = marioGetPtr();
    const PartyEntry* p;
    float at[3];
    int out = 0;
    (void)isFirstCall;
    if (swGet(PORT_GSWF_PALACE_HALL_SCENE)) {
        out = 2;
    } else if (portRemakeSceneFree() && hitNameToPtr(PALACE_HALL) != NULL && portRemakeShortcutAt(PALACE_HALL, at) &&
               m->position.y < at[1] + 60.0f && m->position.x > at[0] - HALL_NEAR && m->position.x < at[0] + HALL_NEAR) {
        p = partyGetPtr(marioGetPartyId());
        swSet(PORT_GSWF_PALACE_HALL_SCENE);
        out = p != NULL && marioGetParty() > 0 && !portGameplus("skip_scenes") ? 1 : 2;
        if (out == 1) {
            evtSetValue(event, event->args[1], p->position.x < at[0] ? 90 : 270);
            evtSetValue(event, event->args[2], m->position.x < at[0] ? 90 : 270);
        }
        printf("[remake] las_30: the new pipe%s\n", out == 1 ? " pointed out" : ", nothing said");
        portLogFlushSoon();
    }
    evtSetValue(event, event->args[0], out);
    return EVT_RETURN_DONE;
}

static EVT_BEGIN(rm_hall_scene)
    LABEL(0)
    WAIT_FRAMES(1)
    CALL(evt_rm_hall_near, LW(0), LW(1), LW(2))
    IF_INT_EQUAL(LW(0), 0)
        GOTO(0)
    END_IF
    IF_INT_EQUAL(LW(0), 2)
        RETURN
    END_IF
    CALL(evt_mario_key_onoff, 0)
    CALL(evt_party_stop, 0)
    CALL(evt_party_set_dir, 0, LW(1), 100)
    WAIT_MS(400)
    CALL(evt_mario_set_dir, LW(2), 100, 0)
    CALL(portEvtRemakeText, PORT_RM_TEXT_PALACE_PIPE, LW(3))
    CALL(evt_msg_print, MSG_PRINT_DIRECT, LW(3), 0, STRING("party"))
    CALL(evt_party_run, 0)
    CALL(evt_mario_key_onoff, 1)
    RETURN
EVT_END()

static s32 sHallFor; /* the room load it was asked for */

/* las_30's things are placed (before the flag, so the pipe waits for the next visit) */
static void palaceHall(void) {
    if (strcmp(gp->currentMapName, "las_30") != 0 || (gp->mapEventId != 0 && gp->mapEventId == sHallFor) ||
        !portRemakeMap(PORT_RM_SHORTCUT_PIPES) || !portRemakeMapRule(PORT_RM_RULE_PALACE) ||
        swByteGet(GSW_STORY_PROGRESS) < STORY_STG8_15_GRODUS) {
        return;
    }
    sHallFor = gp->mapEventId;
    if (!swGet(PORT_GSWF_PALACE_HALL_REACHED)) {
        swSet(PORT_GSWF_PALACE_HALL_REACHED);
        printf("[remake] las_30: reached: its pipe is open from now\n");
        portLogFlushSoon();
        return;
    }
    if (swGet(PORT_GSWF_PALACE_HALL_SCENE)) {
        return;
    }
    if (strcmp(gp->beroEnterName, PALACE_HALL) == 0) {
        swSet(PORT_GSWF_PALACE_HALL_SCENE); /* (he came out of it: nothing to point out) */
        return;
    }
    evtEntry(rm_hall_scene, 0, 0);
}

void portRemakeMapsRoom(struct EventEntry* event) {
    BeroEntry* table;
    if (gp->inBattle) {
        return;
    }
    seaCave(event);
    if ((const BeroEntry*)event->lwData[0] != sEnds) { /* (asked again with our own copy: all in it already) */
        portRemakePipesRoom(event);
        endsRoom(event);
    }
    table = (BeroEntry*)event->lwData[0];
    builtinSet();
    if (gp->mapEventId != 0) { /* (a room load: its blocks are read again once it is made) */
        sBlocksRead = 0;
        sAji13Asks = 0;
        sBlocksLinked = -1;
    }
    if (strcmp(gp->currentMapName, "tik_14") == 0) {
        warpPipe(table);
    }
    sRoomWarp = portRemakeMap(PORT_RM_WARP_PIPES);
    sRoomTik06 = tik06Wanted(); /* (tik_06's own init script made its pipe so: portEvtDirectorsCutBero) */
    /* (the merchants once a room load, as the map edits' things) */
    if (gp->mapEventId == 0 || gp->mapEventId != sMerchantsFor) {
        sMerchantsFor = gp->mapEventId;
        sRoomMerchants = portRemakeMap(PORT_RM_MERCHANTS);
        merchants(gp->currentMapName);
    }
    portMapEditsRoom(table); /* the map edits: the table above's things, the mods' */
    palaceHall();
    portRemakeAmbushRoom();
    portRemakeSidePipesRoom();
}

/* the table's entrances as registered (their exit cases) made as the table says now */
static void caseRefresh(BeroEntry* table) {
    BeroEntry* e;
    for (e = table; e != NULL && e->hitName != NULL; e++) {
        portBeroCaseRefresh(e);
    }
}

static void merchantGone(const char* name) {
    NpcEntry* npc = npcNameToPtr_NoAssert(name);
    if (npc == NULL) {
        return;
    }
    npcDeleteGroup(npc);
    printf("[remake] %s: %s taken away\n", gp->currentMapName, name);
    portLogFlushSoon();
}

/* --- the remake's Save and Heart Blocks ---
 * Read from the linked copy once the room's own things are made (the first frame after its init script): each one the
 * room hasn't already, on our floor, as things of the room under the blocks' setting. */
#define BLOCKS_MAX 8
#define BLOCK_SAME 300.0f /* one of the same kind this near: the same block, a little moved */
#define BLOCK_ON 45.0f    /* any of the game's blocks this near: one would stand in the other */
#define BLOCK_OVER 60     /* over the floor, as the game's */
#define BLOCK_CLEAR 25.0f /* from a wall */

static int near(const float a[3], float x, float y, float z, float r) {
    const float dx = a[0] - x, dz = a[2] - z;
    return fabsf(a[1] - y) < 200.0f && dx * dx + dz * dz < r * r;
}

MapObjectWork* portMobjGetWork(void); /* mobjdrv.c */

/* the room's own one of the kind near there */
static int gameHas(const PortRemakeBlock* b) {
    MapObjectWork* wp = portMobjGetWork();
    int i;
    for (i = 0; i < wp->count; i++) {
        const MapObjectEntry* m = &wp->entries[i];
        const char* kind = m->animName;
        if (!(m->flags & MOBJ_FLAG_USED) || strncmp(m->name, "me", 2) == 0) { /* (me<gen>_<slot>: a placed thing) */
            continue;
        }
        if ((b->heart ? strcmp(kind, "MOBJ_RecoveryBlock") == 0 || strcmp(kind, "MOBJ_CoinTakenRecoveryBlock") == 0
                      : strcmp(kind, "MOBJ_SaveBlock") == 0) &&
            near(b->at, m->position.x, m->position.y, m->position.z, BLOCK_SAME)) {
            return 1;
        }
    }
    return 0;
}

/* any of the game's blocks (Save, Heart, ?, brick, badge...) standing at a spot: las_09's Save and Heart Block have
 * changed places in the remake, las_07's Save Block is where the game has a ? Block */
static int gameBlockAt(const float at[3]) {
    MapObjectWork* wp = portMobjGetWork();
    int i;
    for (i = 0; i < wp->count; i++) {
        const MapObjectEntry* m = &wp->entries[i];
        if ((m->flags & MOBJ_FLAG_USED) && strncmp(m->name, "me", 2) != 0 && strstr(m->animName, "Block") != NULL &&
            near(at, m->position.x, m->position.y, m->position.z, BLOCK_ON)) {
            return 1;
        }
    }
    return 0;
}

static int oursHas(const char* map, const PortRemakeBlock* b) {
    int i;
    for (i = 0; i < THINGS; i++) {
        const Thing* t = &kThings[i];
        if (t->which == PORT_RM_BLOCKS && t->kind == (b->heart ? KIND_HEART : KIND_SAVE) && strcmp(t->map, map) == 0 &&
            near(b->at, t->x, t->y, t->z, BLOCK_SAME)) {
            return 1;
        }
    }
    return 0;
}

/* a block can hang over p's floor (p put on it): level round it, and no wall by it */
static int openFloor(float p[3], float y) {
    static const float kDir[4][3] = {{1, 0, 0}, {-1, 0, 0}, {0, 0, 1}, {0, 0, -1}};
    int i;
    p[1] = y;
    if (!portMapEditsFloor(p) || fabsf(p[1] - y) > 40.0f) {
        return 0;
    }
    for (i = 0; i < 4; i++) {
        float q[3] = {p[0] + 15.0f * kDir[i][0], p[1], p[2] + 15.0f * kDir[i][2]}, hit[3];
        const float from[3] = {p[0], p[1] + 45.0f, p[2]};
        if (!portMapEditsFloor(q) || fabsf(q[1] - p[1]) > 5.0f || portMapEditsCast(from, kDir[i], BLOCK_CLEAR, hit)) {
            return 0;
        }
    }
    return 1;
}

/* the nearest open floor within a few steps of at */
static int openSpot(float at[3]) {
    const float y = at[1] - BLOCK_OVER;
    int ring, i;
    for (ring = 0; ring < 5; ring++) {
        for (i = 0; i < (ring == 0 ? 1 : 8); i++) {
            const float turn = (float)i * 0.7853982f;
            float p[3];
            p[0] = at[0] + 15.0f * (float)ring * cosf(turn);
            p[2] = at[2] + 15.0f * (float)ring * sinf(turn);
            if (openFloor(p, y)) {
                memcpy(at, p, sizeof(p));
                return 1;
            }
        }
    }
    return 0;
}

static void linkedBlocks(void) {
    PortRemakeBlock b[BLOCKS_MAX];
    PortMapThing t[BLOCKS_MAX];
    const char* map = gp->currentMapName;
    int i, n, kept = 0;
    n = portRemakePlaceBlocks(map, b, BLOCKS_MAX);
    for (i = 0; i < n; i++) {
        PortMapThing* m = &t[kept];
        if (b[i].heart && b[i].price > 0 && strcmp(map, "aji_13") == 0) {
            sAji13Asks = b[i].price;
        }
        if (gameHas(&b[i])) {
            continue;
        }
        if (gameBlockAt(b[i].at)) {
            printf("[remake] %s: one of the game's blocks is where the remake's %s Block goes: left out\n", map,
                   b[i].heart ? "Heart" : "Save");
            continue;
        }
        if (!openSpot(b[i].at) || gameBlockAt(b[i].at)) {
            printf("[remake] %s: no open floor for the remake's %s Block\n", map, b[i].heart ? "Heart" : "Save");
            continue;
        }
        portMapThingInit(m, b[i].heart ? PORT_MT_HEART_BLOCK : PORT_MT_SAVE_BLOCK);
        m->pos[0] = b[i].at[0];
        m->pos[1] = b[i].at[1] + BLOCK_OVER;
        m->pos[2] = b[i].at[2];
        m->setting = PORT_RM_BLOCKS;
        m->rule = oursHas(map, &b[i]) ? PORT_RM_RULE_BLOCKS_ONLY : PORT_RM_RULE_BLOCKS; /* (ours stays with "and more") */
        m->arg = b[i].price >= 0 ? b[i].price : 10;
        /* (the fortress's rooms: from Mario's own way in on the Moon, never in Princess Peach's walks there) */
        m->story = strncmp(map, "aji_", 4) == 0 ? STORY_STG7_07_01_INSIDE_THE_BUILDING : 0;
        printf("[remake] %s: a %s Block where the linked remake has it, %.0f %.0f %.0f\n", map,
               b[i].heart ? "Heart" : "Save", m->pos[0], m->pos[1], m->pos[2]);
        kept++;
    }
    portMapEditsRoomSet("remake", map, t, kept);
    portLogFlushSoon();
}

/* a frame of the room: its blocks read once it is all made (one flag asked a frame after that) */
static void blocksLive(void) {
    if (!portRemakeMap(PORT_RM_BLOCKS) || gp->mapEventId != 0 ||
        (sBlocksRead && strcmp(sBlocksMap, gp->currentMapName) == 0) || !blocksLinked() ||
        !portRemakeBridgeReady()) { /* (a first launch still makes the rooms' fits) */
        return;
    }
    sBlocksRead = 1;
    snprintf(sBlocksMap, sizeof(sBlocksMap), "%s", gp->currentMapName);
    linkedBlocks();
}

/* The X-Naut Fortress's own Heart Block (aji_13) asks what the linked remake's does while the remake's blocks are on
 * (either way), the game's own price otherwise: its price and the bubble over it, while nobody is at it. */
#define AJI13_PRICE 10
static void aji13Price(void) {
    static int sAsked = AJI13_PRICE;
    MapObjectEntry* mobj;
    int price;
    if (strcmp(gp->currentMapName, "aji_13") != 0 || (mobj = mobjNameToPtrNoAssert("mobj_recover")) == NULL) {
        return;
    }
    price = sAji13Asks > 0 && portRemakeMap(PORT_RM_BLOCKS) && portRemakeMapRule(PORT_RM_RULE_BLOCKS) ? sAji13Asks
                                                                                                       : AJI13_PRICE;
    if (mobj->typeData[1] == price || (mobj->typeData[1] != AJI13_PRICE && mobj->typeData[1] != sAsked) ||
        (mobj->state != 0 && mobj->state != -1) || (mobj->flags & MOBJ_FLAG_HIT)) {
        return;
    }
    sAsked = price;
    mobj->typeData[1] = price;
    if (mobj->effect != NULL) {
        effSoftDelete(mobj->effect);
        mobj->effect = NULL;
    }
    mobj->state = -1; /* (mobj_recovery_blk: its bubble made again) */
    printf("[remake] aji_13: the Heart Block asks %d coins\n", price);
    portLogFlushSoon();
}

void portRemakeMapsLive(struct BeroEntry* table) {
    const int warp = portRemakeMap(PORT_RM_WARP_PIPES);
    const int merchantsOn = portRemakeMap(PORT_RM_MERCHANTS);
    if (table != NULL && warp != sRoomWarp && strcmp(gp->currentMapName, "tik_14") == 0) {
        warpPipe(table);
        caseRefresh(table);
        printf("[remake] tik_14: the warp pipe %s\n", warp ? "on" : "off");
        portLogFlushSoon();
    }
    sRoomWarp = warp;
    if (table != NULL && tik06Wanted() != sRoomTik06 && strcmp(gp->currentMapName, "tik_06") == 0) {
        portDirectorsCutTik06(table);
        caseRefresh(table);
        printf("[remake] tik_06: the pipe down %s\n", tik06Wanted() ? "on" : "off");
        portLogFlushSoon();
    }
    sRoomTik06 = tik06Wanted();
    blocksLive();
    aji13Price();
    if (merchantsOn != sRoomMerchants) {
        /* (taken away only while Mario is free: not in the middle of buying from one) */
        if (merchantsOn) {
            merchants(gp->currentMapName);
        } else if (marioChkCtrl()) {
            merchantGone(CHARLIETON);
            merchantGone(TOAD);
        } else {
            return;
        }
        sRoomMerchants = merchantsOn;
    }
}
