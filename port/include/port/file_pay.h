#ifndef PORT_FILE_PAY_H
#define PORT_FILE_PAY_H

/* One-time rewards that this device counts, not the save file (the Paper Tower's Star Pieces and Shine Sprite, the
 * Glitz Pit career's savings and prizes: port/src/aurora/file_pay_aurora.c).
 *
 * The device's record is written at once and the reward is in the game's memory until the file is saved: a Game Over, a
 * quit or an older save took the reward and left it marked as given, for good. So a payment puts a mark into the file's
 * words too (PORT_GSW_FILE_PAY), and the record keeps that mark until a save of the file has it: while it is open, a
 * file played without the mark never got the reward, and the record takes it back (offered again).
 *
 * A reward that belongs to one save file needs none of this: its own flag goes into the file (port/save_words.h), as the
 * raid's Star Piece of the week and the Playbill's gifts. */

#ifdef __cplusplus
extern "C" {
#endif

enum { PORT_PAY_CAREER, PORT_PAY_TOWER, PORT_PAY_KINDS };
enum { PORT_PAY_SAVED, PORT_PAY_OPEN, PORT_PAY_LOST };

/* 1 while a reward goes to somebody: a player's file is played, or the adventure of a room taken over, which this game
 * keeps as a co-op copy. 0 on the title menu's file for the modes, which goes at the title, and in another player's
 * adventure online: a guest's pouch is the host's, so a reward there was gone at once, and this device had it down as
 * given for good (the guests climb the Paper Tower with the host). Nothing one-time is given there. */
int portFilePayable(void);
/* A reward of that kind was just put into the pouch: the mark to keep in the record with it (each payment has a new one,
 * which stands for those before it still open). 0: nothing to wait for (a room's adventure kept here, whose words are no
 * file's of this player): the marks before it, their own file's, stay as they are. */
int portFilePayMark(int kind);
/* What became of the payment with that mark. SAVED: in a save, forget the mark. LOST: the file played never got it, take
 * the payment back and forget the mark. OPEN: not known yet. */
int portFilePayLook(int kind, int mark);

/* cardmgr.c: a save of the game as it is now begins, and it is on the card whole */
void portFilePaySaving(void);
void portFilePaySaved(void);

#ifdef __cplusplus
}
#endif

#endif
