#ifndef PORT_SAVE_SYNC_H
#define PORT_SAVE_SYNC_H

/* What save sync does with each save file (port/src/aurora/save_sync_aurora.c): one for the folder sync of Windows and
 * Linux (folder_sync_aurora.c) and iCloud Drive's (port/apple/cloud_apple.m), which bring the other side's files.
 * Android's folder (port/android/native/folder_sync_android.c) is one too.
 *
 * Which side has changed is told from the contents both had when they last matched, kept in
 * <user>/sync_folder_state.txt (a line a file: its name, the other side's time then, the contents' hash), never from
 * the two dates alone:
 *  - only this device's changed: it goes there;
 *  - only the other side's changed: it comes here as the game starts (never while it runs: the card is in memory), the
 *    save here kept first;
 *  - both changed, or they never matched (sync just turned on, another folder picked): nothing is written; the next
 *    start asks which to keep, and the other one is kept first;
 *  - one that isn't whole (port/gci_check.h: still arriving, or cut off) is never brought: with it in the card's folder no
 *    save on the card can be reached. Nor is it sent. One there that stays as it is for ten minutes is no longer
 *    arriving: this device's next save goes there in its place. A sync app's extra copy ("... (1).gci") stays where it is.
 * Kept: <user>/Backups/<region>/<name> (sync folder) <date>.gci, which Saves > Restore a backup lists. Without that copy
 * nothing is replaced. */
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* what the names of the saves sync kept have before their date (saves.cpp: never taken away with the usual backups) */
#define PORT_SYNC_KEPT " (sync folder)"

/* the other side */
typedef struct PortSyncSide {
    void* me;
    /* the i-th .gci there into name (one listed but not here yet too, a file iCloud still brings); 0 past the last */
    int (*name)(void* me, int i, char* name, size_t size);
    /* its time in ms (0 not known), -1 it isn't there, -2 it is and can't be read now */
    long long (*time)(void* me, const char* name);
    /* its bytes (SDL_malloc), NULL when it can't be read */
    void* (*read)(void* me, const char* name, size_t* size);
    /* written there whole, with that time when it is known: 1 done */
    int (*write)(void* me, const char* name, const void* data, size_t size, long long time);
    int asksNewer; /* 1: also asked before a newer one there takes the place of this device's (Android says so) */
} PortSyncSide;

typedef struct PortSyncDone {
    int copied;  /* files brought here (pull) or put there */
    int waiting; /* files both sides changed, or only the other: the next start asks, or brings them */
    int failed;  /* one couldn't be read, kept or written: left as it was */
    int partial; /* files there that aren't whole: left as they are */
} PortSyncDone;

/* the save files of card (<user>/<region>/Card A): pull as the game starts, before the card is mounted, else a push */
PortSyncDone portSyncRun(const PortSyncSide* side, const char* userPath, const char* region, int pull);
/* As the game starts, whatever the sync setting is (the player may have turned it off after losing a save to it): the
 * saves iCloud's sync kept before 0.7.1, <user>/Backups/<name>.gci (<date>), which no page listed, put into the
 * region's folder there and named as the ones kept now, so that Saves > Restore a backup lists them */
void portSyncOlderKept(const char* userPath);
/* another folder: what matched the one before says nothing about it */
void portSyncForget(const char* userPath);

enum { PORT_SYNC_SAME, PORT_SYNC_BRING, PORT_SYNC_PUT, PORT_SYNC_ASK };
/* here, there: the two contents' hashes (0: no file); matched: both contents' when they last matched (0: never) */
int portSyncWhat(unsigned long long here, unsigned long long there, unsigned long long matched);

#ifdef __cplusplus
}
#endif

#endif
