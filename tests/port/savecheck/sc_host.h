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
} ScDisk;

/* the story flags "play a little" sets, one each time: none that the game or the port uses (6457-6599) */
#define SC_FLAG_FIRST 6460

/* What a player can do (sc_do). Each returns SC_DONE, SC_NOT (it can't be done now: nothing happened) or SC_DIED */
enum { SC_DONE = 1, SC_NOT = 0, SC_DIED = 2 };
enum ScAction {
    A_BOOT,          /* the program starts: to the launcher (nothing of the game runs yet) */
    A_START,         /* ... Play: to the title */
    A_CONTINUE,      /* ... Continue: quick resume's save (arg 1: as a recording's start, stopped once it has loaded) */
    A_NEW,           /* arg: a new game in that file, named and saved as the file select does (over a save: erased first) */
    A_LOAD,          /* arg: that file loaded from the file select (+ 4: as a replay is recorded; + 8: with an online room open) */
    A_TITLE,         /* back to the title */
    A_OPENING,       /* the title left alone: its opening scene, and back */
    A_PLAY,          /* play a little: arg a number of its own; something won, something spent */
    A_SAVE,          /* a Save Block */
    A_ROOM,          /* through a door, minutes later: autosave (arg 3 Peach's room, 1 the hall by it, 2 Bowser's stage) */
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
    A_WAIT,          /* a minute of play, nothing done (quick resume's own write) */
    A_STORY,         /* the story played on into chapter 1 */
    A_WARP,          /* arg: a save warp (Practice) of the save that file has now; plays as File 4 */
    A_SNAPSHOT,      /* arg 0/1: the crash screen's crash-safe snapshot loaded, instead of Continue */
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
    A_RESTART = 42   /* Restart now: quick resume's save written and named to the next start, and the game closed. That
                        start (A_START) loads it by itself */
};

#define SC_LEGACY_LINK "SAVECHECK"

/* What the library says about the game as it is */
typedef struct ScState {
    int seq;       /* seqdrv.h's: 1 the title, 2 the field; -1 the launcher */
    int saveSlot, lastSlot;
    int chapter;   /* the chapter being played again, 0 none */
    int lending;   /* a mode lends (portModeLending) */
    int story;
    int hardcore;
    int setting;   /* the per-file setting the checker changes */
    int again;     /* it asked to be started again (A_OWN_RUN on a computer) */
    int asked;     /* Continue asked first (another save on the card than quick resume knows), the launcher's or the title's */
    int borrows;   /* what is played isn't saved by itself (portFileCopy) */
    int told;      /* the last action put a notice on the screen */
    int rooms;     /* how many rooms the file's area maps have as seen */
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
