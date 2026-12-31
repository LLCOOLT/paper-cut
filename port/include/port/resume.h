#ifndef PORT_RESUME_H
#define PORT_RESUME_H

/* Quick resume (port/src/aurora/resume_aurora.c): the game kept as a save of
 * its own while playing, written when the app goes to the background or
 * quits, for the launcher's Continue. */

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Once a retrace (vi_aurora.c). */
void portResumeFrame(void);
/* Autosave at room changes (port/src/common/autosave_pc.c): once a
 * retrace, after portResumeFrame. gPortAutosaveAt: when the last one finished
 * writing (SDL ms, 0 none), gPortAutosaveFailed: it didn't. */
void portAutosaveFrame(void);
/* Gameplay > Autosave's default: "At a room change, every 5 minutes" since 0.6.0 (Off
 * before). A settings.txt from before keeps Off when it never set the row (portDefaultsCarryOver) */
#define PORT_AUTOSAVE_DEFAULT 3
/* Gameplay > Autosave is on (any choice but Off) */
int portAutosaveOn(void);
/* the "Saved" mark, now (ok 0: "Autosave failed"): a mode's own progress kept (its floor, its round) */
void portAutosaveMark(int ok);
extern unsigned long long gPortAutosaveAt;
/* A Glitz Pit match booked and not fought yet (GSWF_TOU_MATCH_RESERVED), Mario in Glitzville: no save then, autosave's
 * nor quick resume's. The guard's walk isn't saved, and a file loaded there had the match booked with no guard ever
 * coming: the console said it was booked, the story stuck (a player's report, 0.6.0 EU, Android). */
int portGlitzMatchPending(void);
/* A file just loaded with such a match in a locker room (its guard never coming): the booking dropped, so the
 * console books it again. Elsewhere (the title match's way to the ring, its guard come) it's kept */
void portGlitzMatchPendingDrop(void);
/* The match's guard is on his way, or waits in the locker room for Mario: his event ends with the room, the booking
 * doesn't, so no trip and no mode takes Mario away now (fast_travel_story.h portTravelGuardComing) */
int portGlitzGuardComing(void);
/* A room just loaded, its script not begun yet (seq_mapchange.c): a locker room come back to with the match still
 * booked and no guard (0.7.1's trips; the room loaded again) drops the booking, so the terminal books it again */
void portGlitzRoomIn(void);
extern int gPortAutosaveFailed;
/* Writes the latest resume save out now (the app going to the background or
 * quitting); nothing when there's none or it's written already. */
void portResumeFlush(void);
/* The program is about to end by its own decision (Aurora's fatal error, no memory left), the game itself well: the
 * latest resume save written, from any thread. */
void portResumeLastWords(void);
/* The same whatever the switches say, for a game the main thread of which stands still for good (gpu_lost.h: a graphics
 * driver that never comes back). 1: his place is written. */
int portResumeEndWords(void);
/* The graphics are gone (port/include/port/gpu_lost.h): where the player is, or was last, written whatever the
 * switches say; between two of the game's frames. 0: there is nothing to come back to. */
int portResumeKeepNow(void);
/* No snapshot was made in this run yet (Continue pressed, its room still coming in; a replay watched, a ghost raced: the
 * game isn't the player's own): the save on the disk that brings him back where he was, the one this run loaded or is
 * about to, or quick resume's from before the replay. Its path, and the card file it plays as (0-3; -1 a copy, a save
 * warp's). 0: none (a file picked from the file select, a new game, or a snapshot is there: portResumeWriteNow). */
int portResumeFrom(char* path, size_t size, int* slot);
/* quick resume's save is on the disk, this run's or an earlier one's (the launcher's Continue has it) */
int portResumeOnDisk(void);
/* Quick resume is on and has a save of this run (Restart now comes back to it). */
int portResumeHave(void);
/* The last clean save is on the disk too (after portResumeWriteNow: 0, it couldn't be written) */
int portResumeWritten(void);
/* Online co-op's recovery: the last clean save in memory (kept even
 * with the setting off), its card slot and size; NULL before the first. */
const void* portResumeImage(int* slot, size_t* size);
/* ...and written out now, with the setting off too; 0 when there's none yet, or it couldn't be written (a full disk) */
int portResumeWriteNow(void);
/* <user>/resume_<gameId>.gci, or with sidecar its .txt (the save file it
 * came from, 0-3). */
void portResumePath(char* out, size_t size, const char* gameId, int sidecar);
/* 1 when the memory card's file that gameId's quick resume save is of isn't the save it was made after: the save
 * played on elsewhere, or another put there by hand (slot: that file, 0-3). Continue asks then. */
int portResumeCardChanged(const char* gameId, int* slot);
/* The same for a crash-safe snapshot (its .gci's path): the card's file has a save this device made neither before nor
 * after it (another device's, brought by save sync). A save of the player's own made since asks nothing: he picked an
 * earlier point. Nor another save's file (it has an id of its own): the snapshot then plays as a copy (warp_pc.c) */
int portSnapshotCardChanged(const char* gameId, const char* gci, int* slot);
/* 1: the last of these two couldn't tell, as another program holds the card's file (its 0 is no answer): the start waits
 * for it at the title, and asks again there (warp_pc.c) */
int portResumeCardUnread(void);
/* The card's save file slot (0-3, -1 any) replaced from outside the game (a
 * backup restored, the save library's file put in place): gameId's quick resume
 * save of it dropped, so Continue never loads the old game over the new one. */
void portResumeForget(const char* gameId, int slot);
/* The save at path loaded as card slot (0-3) at the next chance, through the
 * save warps (port/src/common/warp_pc.c): the launcher's Continue. */
void portWarpRequestResume(const char* path, int slot);
/* The same for quick resume's own save, or a crash-safe snapshot, loaded with nobody having looked at the card first:
 * after Restart now, or picked on the crash notice over the title. The card may hold a newer save by then (save sync brings another device's as the
 * game starts), and the next save would go over it: with portResumeCardChanged the player is asked first, and nothing
 * loads until then. */
void portWarpRequestContinue(const char* path, int slot);
/* 1 while that question waits, with the save file it is about (0-3); settings_ui.cpp asks it */
int portWarpAsking(int* slot);
/* its answer: quick resume's save all the same (1), or not: the player loads a file as usual (0) */
void portWarpAnswer(int go);
void portWarpRequestSave(const char* path); /* (platform.h) */
/* the save file being loaded by a warp, while it is loaded (its records and settings are asked for then), else NULL;
 * *own: 1 the player's own file (Continue, a snapshot, a start made for it), 0 a copy (a save warp, a practice state) */
const char* portWarpLoading(int* own);
/* a load asked for and not made yet (the launcher's Continue, before the game starts): 1 with its path, else 0 */
int portWarpPending(char* path, size_t size);
/* The save the game played now was loaded from by a warp, or is about to be: its path and the card file it plays as (0-3;
 * -1 a copy). 0: none, or another file was loaded since, it was saved (portWarpFromSaved: the card's is newer), or the
 * title came up. */
int portWarpFrom(char* path, size_t size, int* slot);
void portWarpFromSaved(void);

#ifdef __cplusplus
}
#endif

#endif
