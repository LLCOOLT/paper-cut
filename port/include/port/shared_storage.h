#ifndef PORT_SHARED_STORAGE_H
#define PORT_SHARED_STORAGE_H

/* Shared storage ("shared_storage", Enhancements, off by default; port/src/common/shared_storage_pc.c): one
 * item storage for every save file of this release. While it is on, the storage a file finds at a shop
 * counter or a Save Block is the shared one, kept beside the saves (<user>/practice/shared_storage_<us|jp|eu>
 * .txt), and what one file stores another can take out.
 *
 *  - A file played with it on for the first time brings its own stored items in (as many as fit: 32; the rest
 *    are put aside for that file).
 *  - Turned off, a file that shared gets back what it had put aside, and its storage is its own again; the
 *    shared items wait in the shared storage until it is turned on again.
 *
 * The box follows the saves: what a file stores or takes out, its joining and its leaving, reach the box's file
 * only when that file saves (as its own storage would), so a file reloaded without saving finds the box as it
 * was. A file's place in the box is its save file's (the save's id, cardsave_pc.h's portCardSlotId), not its
 * slot's: a file deleted, copied over or put back from elsewhere in that slot is another file.
 *
 * The save says which box its stored items are the list of, and as of which revision (PORT_GSWF_SHARED_BOX): one that
 * went on from the box's newest (Continue after an unsaved change, a session online, another device without the
 * box) has the newer list, and the box takes it.
 *
 * Changes play: Console-accurate mode locks it. No file joins or leaves the box online, and a co-op guest's game
 * never touches it; replays neither. */

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Every game frame (gameplus_pc.c's portGameplusFrame). */
void portSharedStorageFrame(void);
/* practice_pc.c, a file loaded: the box as last saved (what wasn't saved is dropped), attached again. */
void portSharedStorageFileLoaded(void);
/* cardmgr.c's cardWrite and autosave's snapshot, before the game's words are copied: the box's revision this save
 * has goes into them. */
void portSharedStorageCardSaving(int slot);
/* ...and the file in slot saved (after its id is set; that save's time and count): the box's file written with it. */
void portSharedStorageCardWrite(int slot, long long saveSeconds, int saveCount);
/* The card's files are about to be changed by something other than a save (erased, copied, one put back or put in from
 * Save files or a backup): the box's last change is held against the card's saves while they are still there. */
void portSharedStorageCardChanging(void);
/* Whether the storage as it is now stays when the file's saved flags (GSWF, 32 a word) go from now's back to then's
 * (chapters_aurora.c, the Stage kit's end): it is the shared one, or the file joined or left the box between them. */
int portSharedStorageStays(const uint32_t* now, const uint32_t* then);

/* A save state (portFilePlayTake and Put: they keep this with it). The game's memory has the storage as it was as the
 * state was made; the box and the file's place in it are none of the game's. Put back, what the file played has done
 * to the box since is undone with the rest of its play, and what other files have done meanwhile stays: their items
 * went out of their bags as they saved, and nowhere else are they kept. */
typedef struct PortSharedStorageState {
    int16_t box[32];        /* the shared items as this file had them */
    int16_t aside[64];      /* its own beside them */
    int16_t loaded[32];     /* the storage it was loaded with (loadedCount -1: attached since) */
    int16_t others[0x200];  /* what other files had done to the box by then: each item's count, in this run */
    int boxCount, asideCount, loadedCount;
    signed char known, sharing, joined, newGame;
} PortSharedStorageState;
/* file: the number of the file whose play it is (portFilePlayNumber) */
void portSharedStorageStateTake(PortSharedStorageState* s, unsigned file);
void portSharedStorageStatePut(const PortSharedStorageState* s, unsigned file);

#ifdef __cplusplus
}
#endif

#endif
