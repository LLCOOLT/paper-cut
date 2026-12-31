/* The save checker: what the game library (sc_world.cpp, sc_game.c) and the search (explore.cpp) say to each other. */
#pragma once
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif

/* The disk is the search's: the library asks for every read and every change. A change may be refused (a full disk,
 * a file held by another program) or be the program's last (SC_DEAD: a crash, the power, the phone's system). */
enum { SC_FAIL = 0, SC_OK = 1, SC_DEAD = 2 };
typedef struct ScDisk {
    void* me;
    int (*read)(void* me, const char* path, const void** data, size_t* size, long long* when); /* 0 none */
    int (*write)(void* me, const char* path, const void* data, size_t size, int synced);
    int (*rename)(void* me, const char* from, const char* to);
    int (*remove)(void* me, const char* path);
    /* the i-th name in folder dir (no path), NULL past the last */
    const char* (*list)(void* me, const char* dir, int i);
    void (*log)(void* me, const char* text);
    int (*mkdir)(void* me, const char* path); /* SC_FAIL: a full disk has no room for a new folder */
    int (*open)(void* me, const char* path);  /* a file opened to be read: SC_FAIL, it is there and can't be now */
} ScDisk;

/* the story flags "play a little" sets, one each time (0 to 39), and the one that tells another device's save (A_BRANCH):
 * in runs that neither the game nor the port uses. savecheck.py stops when port/save_words.h has one of them */
#define SC_FLAGS_1 6457
#define SC_FLAGS_1_N 13
#define SC_FLAGS_2 8151
#define SC_FLAGS_2_N 9
#define SC_FLAGS_3 5895
#define SC_FLAGS_3_N 3
#define SC_FLAGS_5 7093
#define SC_FLAGS_5_N 7
#define SC_FLAGS_6 7294
#define SC_FLAGS_6_N 6
#define SC_FLAGS_7 5997
#define SC_FLAGS_7_N 2
#define SC_FLAG(i) \
    ((i) < 13 ? SC_FLAGS_1 + (i) - 0 : \
     (i) < 22 ? SC_FLAGS_2 + (i) - 13 : \
     (i) < 25 ? SC_FLAGS_3 + (i) - 22 : \
     (i) < 32 ? SC_FLAGS_5 + (i) - 25 : \
     (i) < 38 ? SC_FLAGS_6 + (i) - 32 : \
     SC_FLAGS_7 + (i) - 38)
#define SC_FLAGS_4 5899
#define SC_FLAGS_4_N 1

/* What a player can do (sc_do). Each returns SC_DONE, SC_NOT (it can't be done now: nothing happened) or SC_DIED */
enum { SC_DONE = 1, SC_NOT = 0, SC_DIED = 2 };
enum ScAction {
    A_BOOT,          /* the program starts: to the launcher (nothing of the game runs yet) */
    A_START,         /* ... Play: to the title */
    A_CONTINUE,      /* ... Continue: quick resume's save (arg 1: as a recording's start, stopped once it has loaded;
                        orders only, 2 and up: the start names it file arg - 2's, whatever it is) */
    A_NEW,           /* arg: a new game in that file, named and saved as the file select does (over a save: erased first) */
    A_LOAD,          /* arg: that file loaded from the file select (+ 4: as a replay is recorded; + 8: with an online room open) */
    A_TITLE,         /* back to the title */
    A_OPENING,       /* the title left alone: its opening scene, and back */
    A_PLAY,          /* play a little: arg a number of its own; something won, something spent */
    A_SAVE,          /* a Save Block */
    A_ROOM,          /* through a door, minutes later: autosave (arg 3 Peach's room, 1 the hall by it, 2 Bowser's stage;
                        4 aboard the Excess Express and into a cabin, 5 Keelhaul Key's shop: minutes in there too) */
    A_QUIT,          /* the game closed (the program's own last words; then it is gone) */
    A_BACKGROUND,    /* a phone: sent to the background */
    A_CHAPTER,       /* arg 0/1: chapter select, the file's own Mario or the Stage kit */
    A_CHAPTER_END,   /* the chapter played to its end */
    A_CHAPTER_LEAVE, /* left from the menu */
    A_COPY,          /* arg: from * 4 + to */
    A_ERASE,         /* arg: the file */
    A_PUT,           /* arg: library entry * 4 + file (the launcher) */
    A_ROGUE,         /* the roguelike started from the field */
    A_ROGUE_LEAVE,
    A_ROGUE_LOSE,    /* its Game Over, and on to the title */
    A_SET,           /* arg: a setting that belongs to the file changed to that value */
    A_STORE,         /* arg: an item (its id) put in the storage */
    A_TAKE,          /* ... taken out again, into the bag */
    A_RESTORE,       /* arg: the newest backup of that file put back from the file select */
    A_COOP,          /* arg: a co-op copy (the host's save, here the other file's image) put into that file */
    A_FINISH,        /* the story to its end at once (the world's set-up) */
    A_WAIT,          /* a minute of play, nothing done (quick resume's own write); arg 1 (orders only): quick resume turned
                        off and a Practice tool used, no snapshot is made from there on */
    A_STORY,         /* the story played on into chapter 1 */
    A_WARP,          /* arg: a save warp (Practice) of the save that file has now; plays as File 4 */
    A_SNAPSHOT,      /* arg 0/1: the crash screen's crash-safe snapshot loaded, instead of Continue (+ 2: it asks first, and
                        "Continue" is answered) */
    A_STATE,         /* a save state made (savestate_aurora.c; worlds 6 and 7) */
    A_STATE_LOAD,    /* ... and put back */
    A_LEGACY,        /* arg (the launcher, orders only): that file's save as from before 0.6.0, named the randomizer file */
    A_UNNAMED,       /* arg (the launcher, orders only): that file's save as from a GameCube, with no id */
    A_COUNT,
    /* (orders only) */
    A_OWN_RUN = 40,  /* arg (the launcher): file arg % 4 has a randomizer of its own, the switch is off; + 4: a computer,
                        which starts the game again for it (else a phone: the player is asked to); + 8: the other way round,
                        a save from Dolphin, with nothing of Paper Cut's in it, and the switch on */
    A_AGAIN = 41,    /* the game started again by itself */
    A_RESTART = 42,  /* Restart now: quick resume's save written and named to the next start, and the game closed. That
                        start (A_START) loads it by itself */
    A_FROM_TITLE = 49, /* a guest who came from the title took this adventure over: the title's own file has no Save
                         Blocks */
    A_LOST = 50,     /* the graphics stop (gpu_lost.cpp): his place written, or the save being loaded, named to the next
                        start as above. arg 1 (the launcher): Continue first, and they stop as its room comes in; 2: the
                        crash screen's first snapshot likewise */
    A_PRACTICE = 51,  /* arg 0: a Practice change (none of the file's own things): no snapshot from here on; 1: Quick
                        resume turned off */
    A_BRANCH = 55,   /* arg (the launcher): that file's save on the card is another play of it than the one in Save files,
                        saved fewer times (an older card put back and played on, Keep every save file off) */
    A_DAY = 43,      /* arg 1: a daily seed's settings put in place (hard enemies); 0: the player's own put back */
    A_CONSOLE = 44,  /* arg 1: Console-accurate mode on (the setting back at the original's), 0: off */
    A_OLDER = 54,    /* arg (the launcher): file arg & 3 and quick resume's save of it as 0.6.0 left them, + 4: as 0.5.1
                        did, the file saved as fast-forward had the game's clock an hour ahead */
    A_RESTART_KEEP = 53, /* Restart now on the daily seed's page (daily.cpp's own; Adventure setup's does the same): the
                        next start loads nothing, and Continue has what was played */
    A_PER_FILE = 52, /* arg: Settings per save file on (1) or off (0) */
    A_ADD = 48,      /* the launcher: Saves > Add the card's saves to the library */
    A_HZ = 47,       /* the file played has the 50 Hz of a European save brought over (its next save says so) */
    A_GIVE = 46,     /* arg: one more of an item (its id) won, into the bag */
    A_FILL = 59,        /* arg: as many more of a third item put in the storage */
    A_SHARE = 60,       /* arg: Shared storage on (1) or off (0) */
    A_LET_GO = 58,      /* Continue waits at the title for a file another program holds: that one is done with it */
    A_TITLE_AWAY = 61,  /* ... it is done with it while he is elsewhere, and he comes back to the title: arg 0 a mode picked
                           on the title's Modes, 1 the title's pages (Continue still waits after those) */
    A_SCENE = 63,       /* a scene seen that can be skipped from then on, an area's Tattle heard and a fortune told */
    A_BACKUP_ALL = 56,  /* the launcher: Saves > Back up all saves now */
    A_RESTORE_ALL = 57, /* ... and the newest such backup put back */
    A_RACE = 45      /* arg: a race against the ghost of a replay begun in that file (replay.cpp's beginPlayback): the
                        recording's save, in a memory card folder of its own; played, saved, another file erased and
                        copied over there, then the game closed. + 4: that replay played back */
};

#define SC_LEGACY_LINK "SAVECHECK"

/* What the library says about the game as it is */
typedef struct ScState {
    int seq;       /* seqdrv.h's: 1 the title, 2 the field; -1 the launcher */
    int saveSlot, lastSlot;
    int chapter;   /* the chapter being played again, 0 none */
    int lending;   /* a mode lends (portModeLending) */
    int lentImage; /* ... and yet an image of the game was made for a save or a co-op copy */
    int pay;       /* the last one-time reward: 0 in a save (or none), 1 not known yet, 2 the file never got it */
    int noBlocks;  /* the rooms get no Save Blocks (GLOBAL_FLAG_SAVE_BLOCKS_OFF) */
    int story;
    int hardcore;
    int setting;   /* the per-file setting the checker changes */
    int again;     /* it asked to be started again (A_OWN_RUN on a computer) */
    int otherRun;  /* ... and the file in play has another run than this start */
    int rule;      /* 1: the newest of the Remake rules is on, which an older release's file is given at its first load;
                      2: the game runs at the file's rate, not at its own */
    int locked;    /* the setting is not the file's: a daily seed's settings in place, or Console-accurate mode on */
    int asked;     /* Continue asked first (another save on the card than quick resume knows), the launcher's or the title's */
    int borrows;   /* what is played isn't saved by itself (portFileCopy) */
    int told;      /* the last action put a notice on the screen */
    int rooms;     /* how many rooms the file's area maps have as seen */
    int unshown;   /* a load put him in a part of the room that is hidden as the room starts (a cabin, a shop) */
    char map[16];
    char id[4][32]; /* each file's id as the running game has it */
    int card[4];    /* 0 empty, 1 a save, 2 broken: as the running game has them */
} ScState;

#ifdef SC_LIBRARY
#define SC_API __attribute__((dllexport))
#else
#define SC_API
#endif
typedef void (*ScSetDisk)(const ScDisk* d);
typedef void (*ScSetClock)(long long ms); /* since 2026-01-01, the real clock */
typedef int (*ScDo)(int action, int arg);
typedef void (*ScLook)(ScState* out);
typedef int (*ScLive)(unsigned char* image);              /* the running game as a slot's card image (0x4000) */
typedef int (*ScHeap)(void** base, size_t* used, size_t* cap); /* the library's heap: part of its memory */

#ifdef __cplusplus
}
#endif
