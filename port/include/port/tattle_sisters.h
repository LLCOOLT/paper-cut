#ifndef PORT_TATTLE_SISTERS_H
#define PORT_TATTLE_SISTERS_H

/* The Tattle Log's Super Paper Mario and Sticker Star logs (port/src/aurora/tattle_sisters_aurora.c), Aurora builds.
 *
 * Two more keys on the Tattle Log's strip of other logs (port/include/port/journal_notes.h), each there only while
 * its game is linked (Super Paper Mario: portSpmLinked; Sticker Star: portSsOn, so never with PORT_STICKER_STAR 0)
 * and not in a replay. Each is a book as the Paper Mario 64 log's (pm64_journal_aurora.c): a spread an entry, on the
 * left its model from the linked game playing its stand, its name, number and Max HP; on the right its Tattle.
 *
 *   Super Paper Mario: its enemies that join the modes' fights (port/include/port/spm_foes.h, one entry a name: the
 *     Magikoopa's clone is the Magikoopa's), met once fought (portSpmFoeSeen), with Tippi's Tattle from the linked
 *     disc's text and the numbers they fight with here, or, where the disc has none in the game's language, a line of
 *     Paper Cut's own; then its Star Haven bosses (port/include/port/spm_bosses.h) and Mr. L's rematch, Brobot L-type.
 *   Sticker Star: its Star Haven bosses (port/include/port/ss_bosses.h). Sticker Star has no Tattles of its own.
 *   A boss is met once beaten on this file or tattled; its Tattle (Goombella's in its fight, Paper Cut's own words in
 *   every language) shows once tattled, kept on this PC as the other Paper Cut foes' (tattles_plus.h's
 *   pc_tattles.txt). Not met: a dark silhouette and where to meet it.
 * L and R (the stick, a swipe) turn the pages, B goes back to the Tattle Log, Start closes the menu.
 * Each page shown prints "[tattle-sisters] <log> page n/N: <English name> met m tattled t". */

#ifdef __cplusplus
extern "C" {
#endif

struct WindowWork;

/* the logs: Super Paper Mario's, Sticker Star's */
enum { PORT_TATTLE_SISTER_SPM, PORT_TATTLE_SISTER_SS, PORT_TATTLE_SISTER_LOGS };

/* log is there now (its game linked, not in a replay) */
int portTattleSisterShown(int log);
/* the book (win_log.c: state 26): opened on log, once a frame (0 stay, -1 back to the Tattle Log, -2 the menu
 * closed), drawn at the Journal's (x, y); closed (its model let go) when another log or the menu takes its place */
void portTattleSisterOpen(struct WindowWork* wp, int log);
int portTattleSisterMain(struct WindowWork* wp);
void portTattleSisterDisp(struct WindowWork* wp, float x, float y);
void portTattleSisterClose(void);
/* the log open now (PORT_TATTLE_SISTER_*) */
int portTattleSisterCurrent(void);
/* tests (flows_pc.c's "book:left|right"): the open book's left or right page's middle (a tap there turns that way) */
int portTattleSisterPageAt(int side, float* gx, float* gy);
/* a name too long for its key or box on two lines: first and second (each size bytes), broken where the longer is
 * shortest (at a space, or between letters of a language written without spaces); 0 nowhere to break */
int portTattleSisterSplit(const char* text, char* first, char* second, int size);
/* msgSearch: "pc_menu_tsister..." (its help), else NULL */
const char* portTattleSisterMsg(const char* tag);

/* --- what the logs read from their games' features --- */

#define PORT_SISTER_SHOW 4
/* a Star Haven boss as its log shows it */
typedef struct PortSisterBoss {
    const char* english; /* its name (English: portTrGame) */
    const char* key;     /* its entry's key in pc_tattles.txt (tattles_plus.h) */
    const char* tattle;  /* Paper Cut's Tattle of it (English, the game's <p> and <k> marks) */
    int hp;              /* Max HP */
    int story;           /* the story point (GSW 0) from which it waits */
    int due;             /* 1: it waits in Star Haven now (a rematch: once its first fight is won) */
    int beaten;          /* won on this file */
    const char* model;   /* its model's name for animPoseEntry, "" none (not made, or not asked to make it) */
    const char* anim;    /* its stand */
    float bb[6];         /* its model's box as drawn at 1 (min x y z, max x y z) */
    /* where its stand alone doesn't show what it is (the Megasparkle Goomba: one big Goomba until its sixteen flip
       round), its own clips the page plays in turn instead, from the first again after the last: each name (NULL
       ends the list early) and how long it plays (frames; 0 once through) */
    const char* show[PORT_SISTER_SHOW];
    short showFrames[PORT_SISTER_SHOW];
} PortSisterBoss;

/* spm_bosses_aurora.c: the eight bosses then Brobot L-type; ss_bosses_aurora.c: its eight. make: its model made if
 * it isn't yet (main thread, never while drawing). 0 past the end. */
int portSpmBossLogCount(void);
int portSpmBossLogInfo(int i, int make, PortSisterBoss* out);
int portSsBossLogCount(void);
int portSsBossLogInfo(int i, int make, PortSisterBoss* out);

#ifdef __cplusplus
}
#endif

#endif
