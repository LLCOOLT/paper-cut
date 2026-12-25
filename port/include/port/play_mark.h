#ifndef PORT_PLAY_MARK_H
#define PORT_PLAY_MARK_H

/* The rule that says whether a state of the whole game (a save state, a retry point, the practice library's, a time
 * trial's own two, rewind's) may be made, and whether one made earlier may be put back (port/src/common/play_mark_pc.c;
 * tests/port/play_mark_test.c).
 *
 * A state is the game's memory. What the modes keep of the file (its pouch, its story, that a run is on at all) is
 * mostly the port's own, outside it: a story state loaded in a boss rush left the rush running over the story, a state
 * from a level loaded after it put the level's story step into the file for good. So each state is marked with what it
 * was made in, and goes back only into the same: the same file, and the same run of the same mode or trial (or none,
 * as when it was made). What can hold the game, and what each one lets be made, is the one table of
 * port/src/aurora/mode_holds_aurora.c. */

#ifdef __cplusplus
extern "C" {
#endif

/* what a state is for */
enum {
    PORT_STATE_PLAYER, /* the player's: the slots, quick states, the practice library, rewind */
    PORT_STATE_RETRY,  /* the retry slot */
    PORT_STATE_OWN,    /* a trial's own two: before it, and its start */
    PORT_STATE_TURN,   /* a stylish turn's instant replay (the battle's own, a moment old) */
    PORT_STATE_KINDS
};
#define PORT_STATE_LET(kind) (1u << (kind))

/* what was running when a state was made */
typedef struct PortPlayMark {
    unsigned file;  /* the save file's number of this run of the program (portPlayFileOf); 0: no mark */
    int holder;     /* who held the game: its row in the table + 1; 0: nobody, the file's own play */
    unsigned run;   /* which run of that holder */
} PortPlayMark;

enum {
    PORT_MARK_FITS,
    PORT_MARK_NO_MARK, /* a state from nobody knows where: never loaded */
    PORT_MARK_FILE,    /* another file's */
    PORT_MARK_OVER,    /* made in a mode or a trial that is over, or before the one running now */
};

/* A state of this kind may be made, or put back, now: nobody holds the game, or the holder lets that kind (lets:
 * PORT_STATE_LET bits). A trial's own states are a trial's alone. */
int portPlayMarkMay(int kind, int holder, unsigned lets);
/* A state marked "made" goes into the game as it is "now": PORT_MARK_FITS, or why not. */
int portPlayMarkFits(const PortPlayMark* made, const PortPlayMark* now);

/* Runs counted: a holder seen on after it was seen off is another run. */
typedef struct PortPlayRun {
    int on;
    unsigned run;
} PortPlayRun;
void portPlayRunSee(PortPlayRun* r, int on);

/* A number for the save file being played, the same each time that file is loaded in this run of the program, by
 * whatever way, and no other file's. A file is known by where it plays and by who it is:
 * place: the card's slot whose own file it is (0-3), or PORT_PLAY_PLACE_COPY for a save warp's and a practice state's
 *   play, which is never the card's file, though it be a save of that very one;
 * id: the save's own (cardsave_pc.h's portCardSlotId), "" while it has none (from a GameCube, or from an older release
 *   and not saved here since);
 * name: what stands for the id of such a file: the stamp of its save on the card, which stays as it is until the first
 *   save here gives it an id. Carried beside what is made of its play since (quick resume's and the snapshots' text,
 *   a practice state's lines, the block of a save made here), as those are other saves of it; "" not known;
 * stamp: the loaded save's own (portPlayFileStamp), "" for a new game, which is a file of its own.
 * Two loads are the same file's when their ids are the same, or their names (a file saved again from a snapshot older
 * than its first save has another id), or, with an id missing, a stamp of theirs. */
#define PORT_PLAY_FILE_NONE 1u /* no file in play: the opening, the title menu's modes */
#define PORT_PLAY_FILE_NAME 48
#define PORT_PLAY_PLACE_COPY 4
unsigned portPlayFileOf(int place, const char* id, const char* name, const char* stamp);
/* The id file number has now, a save made: known by it from here on. */
void portPlayFileLearn(unsigned number, const char* id);
/* The play of file number is saved into the card's slot (its save's stamp). A copy's is that slot's own file from here
 * on, with the id that save gives it; the file there before is gone. */
void portPlayFileSaved(unsigned number, int slot, const char* stamp);
/* The file's name, as above (one made up for a game never saved): what is carried. "" for a number not known. */
const char* portPlayFileName(unsigned number);
/* a save's stamp, as save_files.h's portSaveStamp says it; "" for none ever saved */
void portPlayFileStamp(char out[PORT_PLAY_FILE_NAME], long long saveSeconds, int saveCount);

#ifdef __cplusplus
}
#endif

#endif
