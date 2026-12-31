#ifndef PORT_DISC_ERROR_H
#define PORT_DISC_ERROR_H

/* A file of the game that can't be read: the disc image is on a card, a USB drive or a network folder that went away,
 * a block of it is damaged, or a mod's file is gone.
 *
 * The console said so on its screen and went on once the disc was back (mariost.c gcDvdCheckThread). Aurora's drive has
 * no such state: the DVD manager's entry stayed "reading" for good, and what waited for it (DVDMgrRead, a room's files,
 * filemgr.c) waited for ever over a frozen or black picture. Now:
 *  - the backend tries by itself first, the image or the mod's file opened again (Aurora's dvd.cpp, mods.cpp);
 *  - a read that still fails stops the disc manager (dvdmgr.c: portDiscReadFailed) with its entry kept as it was, and
 *    the game is held on the frame shown with a window that names the image and the file: Try again (the same read, from
 *    where it stopped) or Quit (vi_aurora.c's hold; before the game's font is in, a message box);
 *  - online the others are told after a moment that this player stepped away, and that they are back once it's answered;
 *  - headless there is nobody to ask: tried again a few times, then the program ends with status 3.
 *
 * Tests: $TTYD_DISC_FAIL=<part of a file's name>:<n>: its first n reads fail (0: every one); up to four, a comma between
 * two. $TTYD_DISC_ANSWER=again or quit: the window answered so once it has been up for a second (again:<seconds>: that
 * long; the message box at once, not shown). tests/port/dvdmgr_test.c, font_read_test.c. */

#ifdef __cplusplus
extern "C" {
#endif

/* dvdmgr.c: this file couldn't be read. No disc read is made until the answer. */
void portDiscReadFailed(const char* file);
int portDiscErrorUp(void);
/* its name, "" for none; how many asks this run */
const char* portDiscErrorFile(void);
int portDiscErrorAsks(void);
/* the answer Try again */
void portDiscErrorAgain(void);
/* The hold's loop, each redrawn frame (disc_error_aurora.c, headless/platform/disc_error_headless.c): 0 once answered. */
int portDiscErrorWait(void);
/* A phone's app comes back in front (android_pc.c, ios_app.m): 1, the question still stands and this player stays away
 * for the others until it is answered, which tells them then (disc_error_aurora.c) */
int portDiscErrorStaysAway(void);
/* The hold in the middle of a game frame (vi_aurora.c, disc_error_headless.c): comes back once answered. */
void portDiscErrorHold(void);
/* OSYieldThread on the main thread (os_thread_pc.c), whatever it waits for there: the window shown and answered first */
void portDiscErrorYield(void);
/* A read made outside the disc manager (sound.c's samples), on any of the game's threads: failing, the player is asked and
 * it is made again, `asks` times at most; its result then as it is, below 0 when it never came. */
struct DVDFileInfo;
int portDiscReadAsking(const char* file, struct DVDFileInfo* info, void* to, int size, int offset, int asks);
/* tests: this read is one that fails */
int portDiscFailTest(const char* file);

#ifdef __cplusplus
}
#endif

#endif
