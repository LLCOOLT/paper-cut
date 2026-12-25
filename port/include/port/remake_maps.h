#ifndef PORT_REMAKE_MAPS_H
#define PORT_REMAKE_MAPS_H
#include <stddef.h>
#include "port/save_words.h"
/* The remake's map changes (Enhancements > The remake's map changes;
 * port/src/common/remake_maps_pc.c, docs/REMAKE_MAPS.md): new pipes, Save and
 * Heart Blocks, shortcuts and stops, each its own setting, off by default.
 * Only the disc's own models (the field's mobjs), placed by the room's story
 * flags; the settings are part of what online's host sends, and everything
 * follows from them and the game's own state. */
#ifdef __cplusplus
extern "C" {
#endif

enum {
    PORT_RM_WARP_PIPES,       /* "remake_warp_pipes": a warp pipe in the sewers' pipe rooms */
    PORT_RM_SHORTCUT_PIPES,   /* "remake_shortcut_pipes": Hooktail Castle, the Steeple, the Palace */
    PORT_RM_EXPRESS,          /* "remake_express_skip": the Excess Express rides past Riverside */
    PORT_RM_CHAPTER_SHORTCUTS,/* "remake_chapter_shortcuts": pipes for chapters 4 to 8's long walks */
    PORT_RM_KEELHAUL,         /* "remake_keelhaul": Keelhaul Key's jump stand, the Grotto's barrels, Fuzzies */
    PORT_RM_STEEPLE_STAIRS,   /* "remake_steeple_stairs": jump down the Steeple's stairs */
    PORT_RM_TWILIGHT,         /* "remake_twilight": the pumpkin patch, a shorter General White hunt */
    PORT_RM_BLOCKS,           /* "remake_blocks": the remake's new Save and Heart Blocks */
    PORT_RM_AMBUSHES,         /* "remake_ambushes": new ambush battles */
    PORT_RM_MERCHANTS,        /* "remake_merchants": Charlieton in Boggly Woods, a Toad in the Grotto */
    PORT_RM_PIPE_ROOM,        /* "remake_pipe_room": the sewers' warp pipe rooms get the remake's pipe room's pipes */
    PORT_RM_COUNT
};

/* The save's own switches for the map changes (port/include/port/save_words.h), the remake's way: a two-way
 * shortcut opens from its far side, so its near end is not there (no pipe, no "!" over Mario) until Mario has
 * come through from the far end once.
 *   KEELHAUL_STANDS (GSW 2030): Keelhaul Key's camp stand, once Skull Rock's has thrown Mario over
 *   TWILIGHT_PIPE (GSW 2031): Twilight Town's pipe, once Mario has come down the Trail's end's (gra_06)
 *   PALACE_PIPE (GSW 2032): the Palace of Shadow gate's pipe (las_00), once Mario has come down the last hall's (las_27) */
enum {
    PORT_RM_GSW_KEELHAUL_STANDS = PORT_GSW_KEELHAUL_FIRST,
    PORT_RM_GSW_TWILIGHT_PIPE = PORT_GSW_TWILIGHT_PIPE_FIRST,
    PORT_RM_GSW_PALACE_PIPE = PORT_GSW_PALACE_PIPE_FIRST,
};

/* the setting's value (0 off) and key. The blocks' and the ambushes' take a third (0.7.1): 1 the remake's and more
 * (Paper Cut's own beside them, as 0.7.0's on had only those), 2 the remake's alone */
int portRemakeMap(int which);
/* Paper Cut's own ones of a three-way setting are there now (with a 0.7.0 friend online: whenever it is on) */
int portRemakeMapExtras(int which);
/* PortMapThing.rule from 16 on: a map change by its version and its setting's third value (below 16: the pipe
 * room's, portRemakePipesRule). A row of its own each, so $TTYD_REMAKE_BLOCKS=0, say, leaves one out (tests) */
enum {
    PORT_RM_RULE_BLOCKS = 16,  /* the remake's Save and Heart Blocks (row BLOCKS) */
    PORT_RM_RULE_BLOCKS_ONLY,  /* one of them that Paper Cut's own has the place of with "and more" */
    PORT_RM_RULE_BLOCKS_MORE,  /* Paper Cut's own: "and more", or no remake's known */
    PORT_RM_RULE_PALACE,       /* the pipe between the Palace of Shadow's gate and its last hall (row PALACE) */
    PORT_RM_RULE_STEEPLE,      /* the Creepy Steeple's pipe, back from Twilight Town too (row STEEPLE) */
    PORT_RM_RULE_STEEPLE_070,  /* and as it was, one way */
    PORT_RM_RULE_STAND,        /* Keelhaul Key's jungle: the switch and its blue jump stand (row STAND) */
    PORT_RM_RULE_BUSH,         /* the ambushes (remake_ambush_pc.c): Petal Meadows' bush (row BUSH) */
    PORT_RM_RULE_GROTTO,       /* and the Grotto's Bulky Bob-omb (row GROTTO) */
    PORT_RM_RULE_SIDE,         /* Hooktail Castle's side pipes in the remake's room (row SIDE) */
    PORT_RM_RULE_HOOKTAIL,     /* Paper Cut's own pipe there: not while they are open */
};
int portRemakeMapRule(int rule);

/* --- the pipe room, both ways (port/src/common/remake_pipes_pc.c; 0.7.1, GitHub #104) --- */

/* a placed pipe's collision and entrance, by its number (0: Rogueport's) */
#define PORT_RM_PIPE_PREFIX "MOBJ_rm_pipe_"
#define PORT_RM_PIPE_NAME(n) PORT_RM_PIPE_PREFIX #n
/* the story from which each one is open: its chapter's Crystal Star shown at the Thousand-Year Door */
enum {
    PORT_RM_PIPE_STORY_1 = 64,  /* STORY_STG1_30_ZESS_T */
    PORT_RM_PIPE_STORY_2 = 120, /* STORY_STG2_40_THOUSAND_YEAR_DOOR */
    PORT_RM_PIPE_STORY_3 = 174, /* STORY_STG3_50_THOUSAND_YEAR_DOOR */
    PORT_RM_PIPE_STORY_4 = 221, /* STORY_STG4_30_THOUSAND_YEAR_DOOR */
    PORT_RM_PIPE_STORY_5 = 274, /* STORY_STG5_63_KEELHAUL_ANYTIME: only the ship brings the story there, not a pipe */
    PORT_RM_PIPE_STORY_6 = 347, /* STORY_STG6_70_THOUSAND_YEAR_DOOR */
    PORT_RM_PIPE_STORY_7 = 380, /* STORY_STG7_52_THE_PEDESTAL */
};
/* our own spots in the towns (no remake linked), on open floor clear of the rooms' people, doors and blocks */
#define PORT_RM_PIPE_GOR -350, 0, 300
#define PORT_RM_PIPE_TOU 500, 10, 480
#define PORT_RM_PIPE_USU -262, 0, 235
#define PORT_RM_PIPE_MUJ 250, 0, 150
#define PORT_RM_PIPE_BOM 367, 5, 229
/* PortMapThing.rule: which pipes a thing belongs to */
enum {
    PORT_RM_PIPES_ANY,       /* (no pipe room thing) */
    PORT_RM_PIPES_070,       /* 0.7.0's one-way ones: only while a 0.7.0 friend is online */
    PORT_RM_PIPES_071,       /* the pairs */
    PORT_RM_PIPES_071_STORY, /* the ledges' and Keelhaul Key's: not in a randomizer's file, whose logic has the game's */
};
int portRemakePipesRule(int rule);
struct EventEntry;

/* evt_bero_get_info: the room's entrance table (LW(0)) with its placed pipes' entrances */
void portRemakePipesRoom(struct EventEntry* event);
/* the room now: a placed pipe's floor spot by its collision's name; its top (evt_bero.c, before it stands there) */
int portRemakePipeAt(const char* bero, float at[3]);
int portRemakePipeTop(const char* bero, float at[3]);
/* the story a placed pipe's step is held against (story: the room's now) */
int portRemakePipeStory(const char* bero, int story);
/* the room's entrances registered now have it (its exit is theirs, not the map edits') */
int portRemakePipeEntrance(const char* bero);
/* evt_bero_get_entername: the way in as the room's script is told */
const char* portRemakePipeEnterName(const char* name);
/* swGet: the flag of a ledge's pipe reads as set from its story on, and those of the two rooms' big blocks once a pipe
   could bring Mario in without the hammer for them. 1 set, 0 as the save has it, -1 clear: the old pipe in Keelhaul Key's
   jungle (muj_02), once number 5 stands by the village */
int portRemakePipeOpen(int flag);
/* the Tracker's map: the room a pipe of the game's own leads to now (NULL: as the table says); the i-th placed
 * pipe's way (0: no more), as open on this file */
const char* portRemakePipeLeads(const char* map, const char* hit);
int portRemakePipeGone(const char* map, const char* hit); /* a pipe of the game's own that isn't there now: no way in or out */
int portRemakePipeLink(int i, const char** map, const char** to);
/* each field frame (portMapEditsLiveFrame): the numbers on the pipes */
void portRemakePipesFrame(void);
const char* portRemakeMapKey(int which);

/* --- the two-way shortcut pipes (remake_maps_pc.c's kEnds; 0.7.1): each stands in its room as the pipe room's do
 * (a PortMapThing with bero, its name PORT_RM_PIPE_PREFIX's), and its room's entrance table gets it, so Mario goes
 * in and comes out. remake_pipes_pc.c's portRemakePipeAt and portRemakePipeLink ask these after their own --- */
int portRemakeShortcutAt(const char* bero, float at[3]); /* the room now: its floor spot */
int portRemakeShortcutEntrance(const char* bero);        /* the room's entrances registered now have it */
int portRemakeShortcutLink(int i, const char** map, const char** to); /* the i-th way open on this file (0: no more) */
/* the room now: where it leads (a thing's own, or the Steeple's into the town's house once that one is open) */
void portRemakeShortcutTo(const char* bero, char* to, size_t toSize, char* entrance, size_t entranceSize);
/* the Steeple's pair's town end stands in a house of Twilight Town (usu_01): drawn, and lit against the town's dark,
 * while that house is shown from inside. A house door shown from inside or shut again (evt_door.c), and the pipe
 * just made (map_edits_pc.c) */
void portRemakeHouseDoor(const char* mapobj);
void portRemakeHousePipe(const char* name);
/* the paper of a pipe's fade is to be kept out of the room's blend (a pipe inside an open house) */
int portRemakeHouseFade(void);
/* Mario came into the room by the house's pipe and has left the house: no way for a trip back to where he stands */
int portRemakeHouseLeft(void);

/* --- Hooktail Castle's two side pipes (port/src/common/remake_sidepipes_pc.c; 0.7.1): in the remake's room only --- */
void portRemakeSidePipesRoom(void); /* a room placed */
int portRemakeSidePipes(void);      /* the pair is open in the room now */
/* the height the other players are told: Mario's own, but the GameCube's floor under the ledge that only the
 * remake's room has */
float portRemakeSideFloor(float x, float y, float z);

/* --- the remake's two ambushes (port/src/common/remake_ambush_pc.c; 0.7.1): once a file each --- */
/* a room placed (portRemakeMapsRoom): its ambush waits for Mario, if it has one left */
void portRemakeAmbushRoom(void);
/* an area's REL, from its _prolog: the ambush's battle (an NpcSetupBattleInfo) */
void portRemakeSceneFoe(const char* rel, void* battle);
/* Mario free for a small scene of ours: himself, on his feet on the floor, in control, no mode's run on; and this
 * game's own to start one (a co-op guest's plays with the host's) */
int portRemakeSceneFree(void);

struct EventEntry;
/* evt_bero_get_info (TARGET_PC), LW(0) the room's entrance table: its
 * changes (an exit pointed elsewhere) and its new things placed. Every call
 * from a room's scripts may come here; what's placed is placed once. */
void portRemakeMapsRoom(struct EventEntry* event);
struct BeroEntry;
/* Each field frame in a room already placed (portMapEditsLiveFrame, table: the
 * room's entrances): a setting changed since applies at once, the sewers' warp
 * pipes (tik_14's and tik_06's entrances, read as Mario goes in) and the
 * merchants (spawned, or taken away). */
void portRemakeMapsLive(struct BeroEntry* table);
/* Script commands for the RELs (TARGET_PC blocks):
 *   portEvtRemakeOn(which, out)      out = the setting (portRemakeMap)
 *   portEvtRemakeText(which, out)    out = a text of ours (PORT_RM_TEXT_*) in the game's encoding */
int portEvtRemakeOn(struct EventEntry* event, int isFirstCall);
int portEvtRemakeText(struct EventEntry* event, int isFirstCall);
enum {
    PORT_RM_TEXT_WARP_ASK,      /* the warp pipe: "Where to?" */
    PORT_RM_TEXT_WARP_SELECT,   /* its choice (the lit hubs, then Stay here) */
    PORT_RM_TEXT_EXPRESS_ASK,   /* the train's bed: stop at Riverside? */
    PORT_RM_TEXT_EXPRESS_SELECT,
    PORT_RM_TEXT_CHARLIETON_HELLO, /* Charlieton in Boggly Woods */
    PORT_RM_TEXT_CHARLIETON_BYE,
    PORT_RM_TEXT_CHARLIETON_POOR,
    PORT_RM_TEXT_CHARLIETON_FULL,
    PORT_RM_TEXT_CHARLIETON_THANKS,
    PORT_RM_TEXT_CHARLIETON_SOLDOUT,
    PORT_RM_TEXT_TOAD_HELLO, /* the Toad at the end of the Pirate's Grotto */
    PORT_RM_TEXT_TOAD_BYE,
    PORT_RM_TEXT_TOAD_POOR,
    PORT_RM_TEXT_TOAD_FULL,
    PORT_RM_TEXT_TOAD_THANKS,
    PORT_RM_TEXT_PALACE_PIPE, /* the partner, by the new pipe in the Palace of Shadow's last hall */
    PORT_RM_TEXT_COUNT
};

/* The Grotto's Toad's list (winmgr.c): evt_win_other_select's type for it,
 * shown in the badge shop's window (coins), and its items (count, up to max) */
#define PORT_SELECT_REMAKE_TOAD 0x7F02
int portRemakeToadStock(int* out, int max);

#ifdef __cplusplus
}
#endif

#endif
