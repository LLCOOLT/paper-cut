#ifndef PORT_FILE_IN_PLAY_H
#define PORT_FILE_IN_PLAY_H

/* Is a save file really being played (port/src/common/file_in_play_pc.c)? The game's own state can't say so: the
 * opening storybook (the map dmo_00: at each start that doesn't skip the intro, and after a wait at the title) runs
 * as ordinary field play, SEQ_GAME, with the story at 0 and the last slot 0 before any file is loaded, or with the
 * last file's words after one was. Taken for a new game in File 1, it wrote over that file's Album, Scrapbook and
 * seals at every start (a player's report, 0.7.1 playtest 2). So everything that keeps something for a file outside
 * its save, or counts play, asks here, never the sequence and the story alone. */

#include "port/cardsave_pc.h"
#include "port/shared_storage.h"

#ifdef __cplusplus
extern "C" {
#endif

/* 1 from a file's load (the file select's new game or continue, quick resume, a save warp) until the title, the
 * logos or the file select come up again. 0 in the opening, and on the title menu's file for the modes
 * (port/title_menu.h: no save file's). A test's boot into a map counts as a file in play, as it always has. */
int portFileInPlay(void);

/* 1 with a file loaded that may be saved into its slot without a word from the player: not a warp's borrowed file 4.
 * (With portFileInPlay, for the sequence.) Its records are the save's own either way (gPortSlotRecordsLoad). */
int portFileOwn(void);
/* A save warp's or practice state's save plays as the card's file 4 and hasn't been saved there: PORT_FILE_COPY with no
 * real file 4 on the card (its first autosave makes it one), PORT_FILE_BORROWS with one there, over which nothing
 * writes it by itself until the player saves it there at a Save Block. 0: any other file. */
#define PORT_FILE_COPY 1
#define PORT_FILE_BORROWS 2
int portFileCopy(void);
/* the same of the load under way (its settings are asked for before it counts) */
int portFileCopyLoading(void);

/* 1 while the opening plays: the field's sequences with neither a file, the title menu's modes nor an online
 * host's world. What counts for the whole device (the totals, notices, daily things) waits only for this. */
int portGameOpening(void);

/* The file loaded last is a new game: its story at 0, and not a file of that kind loaded once more. Its records start
 * from nothing, the slot's old ones set aside (port/record_file.h). */
int portFileNewGame(void);
/* the same, but once a load for each *seen (0 at first): for a record read again while the same game goes on */
int portFileNewGameOnce(int* seen);

/* the save loaded: its slot (0-3, -1 none), its story's step and its player's name (save_files.cpp's readers) */
int portFileSlot(void);
int portFileStory(void);
/* it is a game begun just now, no save loaded (asked as it starts, before its first room) */
int portFileBegun(void);
void portFilePlayer(char* out, int size);

/* The file being played, by number: the same each time it is loaded while the program runs, also after its first save,
 * and no other file's (port/play_mark.h portPlayFileOf; PORT_PLAY_FILE_NONE: none). */
unsigned portFilePlayNumber(void);
/* Its name (portPlayFileName), to be put beside what is made of its play: quick resume's save, a crash-safe snapshot, a
 * practice state. "" with no file played. */
const char* portFilePlayName(void);
/* the name the save about to be loaded has beside it ("" none), before it counts (portFileInPlayLoaded) */
void portFileInPlayNamed(const char* name);
/* cardmgr.c, as a save of the game played into slot begins, with that save's time and count */
void portFileInPlaySaved(int slot, long long saveSeconds, int saveCount);
/* A state of that file was put back (it went in because its number was the one played): the number stays, whatever
 * else of the file's was read again with it. */
void portFilePlayNumberKeep(unsigned number);

/* practice_pc.c: a file was loaded; each frame. trace_pc.c: a test's boot into a map. */
void portFileInPlayLoaded(void);
/* warp_pc.c, before its load: that load is a copy's (portFileCopy) */
void portFileInPlayCopy(int copy);
/* cardmgr.c, as a save of the game played into slot begins: a copy is that slot's file from here on */
void portFileInPlaySaving(int slot);
/* Whose play the game's memory holds, kept with a save state (savestate_aurora.c): the load it comes from, its slot,
 * that slot's Paper Cut block, and its part in the shared storage. Put back over another load's play (was: whose it was until then), that file is the
 * one loaded again, its records and all, and nothing saves by itself until a file is loaded (its slot may have another
 * save since). 1 when it was another's. */
typedef struct PortFilePlay {
    int loaded, loads, slot, copy; /* (loaded 0: the opening, no file's) */
    unsigned file;                 /* portFilePlayNumber */
    char block[PORT_CARD_EXTRA_SIZE];
    PortSharedStorageState storage;
} PortFilePlay;
void portFilePlayTake(PortFilePlay* p);
int portFilePlayPut(const PortFilePlay* p, const PortFilePlay* was);
void portFileInPlayFrame(void);
/* practice_pc.c: what the records hold in memory written, before a slot's files change hands */
void portFileRecordsFlush(void);
/* ... without the wait for the writer thread: the game closing, which waits for all of it (the stats are written every ten
 * seconds, the Tattle Log's counts as a battle ends) */
void portFileRecordsSave(void);

/* The records kept by the file's number (Achievements, Album, Scrapbook...: slotRecords, save_files.cpp) belong to
 * one save, known by its id (the card block's, cardsave_pc.h). Before a loaded file's records are read, the slot's
 * are made that save's: another save's there (a card imported or put back, a file erased or copied over) are kept
 * under that save's own id in the library, and come back with it. Returns 1 when the slot's records are this very
 * save's from before the story began, so a story still at 0 is no new game. NULL without the library (headless). */
extern int (*gPortSlotRecordsLoad)(int slot);
/* the file select's Copy, Erase and an adopted save: from -1, before the slot's block goes, keeps to's records under
 * their id and leaves the slot with none; then from 0-3, once to has the copy's block, copies from's */
extern void (*gPortSlotRecordsCopy)(int from, int to);

#ifdef __cplusplus
}
#endif

#endif
