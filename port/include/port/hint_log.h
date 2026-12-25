#ifndef PORT_HINT_LOG_H
#define PORT_HINT_LOG_H

/* Merluvlee's hint log (GitHub Discussion #15; the Switch remake's Log > Memo): every Star Piece and Shine Sprite
 * hint Merluvlee has told on a file, kept in the file's own save and read again in the Journal's Notes book, the
 * ones found since checked off.
 *
 * - Recording: evt_uranaisi.c's uranaisi_starpiece_setreadflag / uranaisi_supercoin_setreadflag (the hint just
 *   told) call portHintLogTold with the hint's message number (un_starpiece_NNNN / un_supercoin_NNNN in the
 *   Rogueport Sewers' text, tik_00). Always on: the log only shows what was told.
 * - Kept: a "hints=" line in Paper Cut's block of the save slot (port/include/port/cardsave_pc.h), written with
 *   each save (save_files.cpp's extraForSave), read again as the file is loaded (extraApply / extraPlaying), carried
 *   by a copy. A new game starts empty (portNewGamePlus). A GameCube or Dolphin save has no block: no hints.
 * - Found: each hint's message names its Star Piece's or Shine Sprite's flag (its "<!story,GSWF_STARPIECE_NN>"
 *   tag); the log reads that flag, so a hint is checked off the moment its piece is picked up.
 * - The remake's rule "rules_hints_once" (Remake rules > Items and coins, off in Classic): Merluvlee never tells
 *   a hint again once told on this file. On the GameCube she forgets on leaving her room (uranaisi_table_clear)
 *   and may sell the same one twice; the remake keeps each one read (its message's read flag, in the save).
 * - The book (port/src/aurora/hint_log_aurora.c): Notes > "Merluvlee's hints" in the Journal. */

#ifdef __cplusplus
extern "C" {
#endif

#define PORT_HINT_STAR_PIECE 0
#define PORT_HINT_SHINE_SPRITE 1
#define PORT_HINT_KINDS 2
#define PORT_HINT_MAX 128 /* hint message numbers 0..127 of each kind (the disc has 100 and 42 or fewer) */

/* evt_uranaisi.c: hint idx of kind just told (the reading's setreadflag) */
void portHintLogTold(int kind, int idx);
/* 1 when hint idx of kind was told on this file */
int portHintLogKnown(int kind, int idx);
/* evt_uranaisi.c (the readings' checks and picks): 0 when the remake's rule keeps her from telling hint idx again,
 * else 1 */
int portHintLogMayTell(int kind, int idx);

/* the file's record: a new game (portNewGamePlus), a slot's block as its save is loaded (save_files.cpp), and the
 * block's lines for a save of the game being played (fileId: the block's id; whole lines, its length) */
void portHintLogNewFile(void);
void portHintLogFileLoaded(int slot, const char* block);
int portHintLogSaveLines(const char* fileId, char* out, int cap);
/* a copy of a slot (save_files.cpp's copy branch): the block line to keep, 1 for "hints=" */
int portHintLogBlockLine(const char* line);

/* --- the book's data (the game's thread) --- */
/* hints of kind told on this file, in their messages' order (the story's); -1 with no game */
int portHintLogCount(int kind);
/* the n-th of them: its message number, its collectible's flag (GSWF, -1 when its message names none), whether
 * that is found, and its room (the collectible's map, "" when unknown). 0 past the end */
int portHintLogEntry(int kind, int n, int* idx, int* flag, int* found, const char** map);
/* hint idx of kind in Merluvlee's words: the disc's text in the game's language and encoding, control tags out, a
 * page break a line break, in Japanese a line break inside her box a tab; its length, 0 when it isn't there */
int portHintLogText(int kind, int idx, char* out, int size);
/* how many hints of kind were told, and how many of those are found */
void portHintLogTotals(int kind, int* told, int* found);

/* --- the book (Aurora: port/src/aurora/hint_log_aurora.c), run and drawn by the Journal's Notes book --- */
struct WindowWork;
void portHintLogBookOpen(struct WindowWork* wp);
/* once a frame: 0 stay, -1 back to Notes, -2 the menu closed */
int portHintLogBookMain(struct WindowWork* wp);
void portHintLogBookDisp(struct WindowWork* wp, float x, float y);
/* the help box's line (the game's encoding, {A} tokens in) for this frame */
const char* portHintLogBookHelp(void);
void portHintLogBookClose(void);

/* gameplus2_pc.c: the room (map) of Star Piece or Shine Sprite flag (GSWF), 0 when it isn't one */
int portCollectibleMapOf(int flag, const char** map);

#ifdef __cplusplus
}
#endif
#endif
