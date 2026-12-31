/* Save sync through any folder (port/include/port/cloud.h; Windows and Linux:
 * Apple builds have iCloud Drive, port/apple/cloud_apple.m).
 *
 * The memory card is a folder of .gci files (Aurora's GCI folder card,
 * <user>/<region>/Card A). The same layout is kept in a folder the player
 * picks, one a sync service keeps the same across computers: OneDrive,
 * Dropbox, Google Drive, a Syncthing folder, or iCloud for Windows' iCloud
 * Drive (its TTYD folder: the Mac's and iPhone's saves). What is done with each
 * file, and when the player is asked, is port/include/port/save_sync.h's: a copy
 * goes from the folder when the game starts (before the card is mounted), to it
 * after the game writes one and when the app closes; a copy takes its source's
 * modification time (what releases before 0.7.1 go by); nothing is ever deleted.
 * The folder's path is kept in <user>/sync_folder.txt. */
#if !defined(__APPLE__) && !defined(__ANDROID__)
#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>
#include <sys/types.h>
#include <time.h>
#ifdef _WIN32
#include <sys/utime.h>
#else
#include <utime.h>
#endif
#include "port/cloud.h"
#include "port/file_write.h"
#include "port/offscreen.h"
#include "port/save_sync.h"
#include "port/settings.h"
#include "port/tr.h"

static char sFolder[1024]; /* the sync folder, "" none */
static int sRead;
static char sStatus[1024];
static int sRefused; /* the last pick couldn't be made: the status says why */

static void path(char* out, size_t size, const char* a, const char* b) {
    snprintf(out, size, "%s/%s", a, b);
}

/* the folder picked in the dialog: its callback runs on the dialog's own thread (Windows), so it only
   leaves the path here, and the next call from the game's or the page's side takes it (readFolder) */
static char sPicked[1024];
static int sPickedReady; /* __atomic: 1 sPicked written, 2 it holds the dialog's error instead */

static void saveFolder(void);

static void takePicked(void) {
    const int ready = __atomic_load_n(&sPickedReady, __ATOMIC_ACQUIRE);
    if (!ready) {
        return;
    }
    sRefused = ready == 2;
    if (ready == 2) { /* the dialog's error (portPickerError's text): the folder stays as it was */
        snprintf(sStatus, sizeof(sStatus), "%s", sPicked);
        __atomic_store_n(&sPickedReady, 0, __ATOMIC_RELEASE);
        return;
    }
    if (strcmp(sFolder, sPicked) != 0 && portSettingsUserPath() != NULL) {
        portSyncForget(portSettingsUserPath()); /* (another folder: whatever it holds is asked about, never replaced) */
    }
    snprintf(sFolder, sizeof(sFolder), "%s", sPicked);
    __atomic_store_n(&sPickedReady, 0, __ATOMIC_RELEASE);
    sRead = 1;
    saveFolder();
    snprintf(sStatus, sizeof(sStatus), "%s", portTr("The sync folder is set: saves go there as you play."));
    portSettingsCloudPush(0); /* what only this computer has, there now */
}

static void readFolder(void) {
    const char* user = portSettingsUserPath();
    char file[1200], text[sizeof(sFolder)];
    FILE* f;
    takePicked();
    if (sRead || user == NULL || user[0] == '\0') {
        return;
    }
    path(file, sizeof(file), user, "sync_folder.txt");
    f = portKeptOpen(file, "r", &sRead); /* (there and not to be read now: asked for again, not sync turned off) */
    if (f != NULL) {
        if (fgets(text, sizeof(text), f) != NULL) {
            snprintf(sFolder, sizeof(sFolder), "%.*s", (int)strcspn(text, "\r\n"), text);
        }
        fclose(f);
    }
}

static void saveFolder(void) {
    const char* user = portSettingsUserPath();
    char file[1200];
    if (user == NULL || user[0] == '\0') {
        return;
    }
    path(file, sizeof(file), user, "sync_folder.txt");
    portFileWriteAllSdl(file, sFolder, strlen(sFolder));
}

int portCloudAvailable(void) {
    SDL_PathInfo info;
    readFolder();
    return sFolder[0] != '\0' && SDL_GetPathInfo(sFolder, &info) && info.type == SDL_PATHTYPE_DIRECTORY;
}

const char* portCloudFolderName(void) {
    readFolder();
    return sFolder;
}

const char* portCloudStatus(void) {
    readFolder(); /* (a folder picked since: taken now, its status shown) */
    return sStatus;
}

/* the folder's <region>/Card A, for save_sync_aurora.c */
typedef struct Folder {
    char dir[1200];
    char** names;
    int count;
} Folder;

static int folderName(void* me, int i, char* name, size_t size) {
    const Folder* f = (const Folder*)me;
    if (i >= f->count) {
        return 0;
    }
    snprintf(name, size, "%s", f->names[i]);
    return 1;
}

static long long folderTime(void* me, const char* name) {
    char file[1500];
    SDL_PathInfo info;
    path(file, sizeof(file), ((const Folder*)me)->dir, name);
    if (SDL_GetPathInfo(file, &info) && info.type == SDL_PATHTYPE_FILE) {
        return info.modify_time / 1000000;
    }
    /* (the folder itself gone, a drive or a network taken away: not a file that is missing) */
    return SDL_GetPathInfo(((const Folder*)me)->dir, &info) && info.type == SDL_PATHTYPE_DIRECTORY ? -1 : -2;
}

static void* folderRead(void* me, const char* name, size_t* size) {
    char file[1500];
    path(file, sizeof(file), ((const Folder*)me)->dir, name);
    return SDL_LoadFile(file, size);
}

static int folderWrite(void* me, const char* name, const void* data, size_t size, long long when) {
    char file[1500];
    struct utimbuf t;
    path(file, sizeof(file), ((const Folder*)me)->dir, name);
    if (!portFileWriteAllSdl(file, data, size)) {
        return 0;
    }
    if (when > 0) {
        t.actime = t.modtime = (time_t)(when / 1000);
        utime(file, &t);
    }
    return 1;
}

int portCloudSync(const char* userPath, const char* region, int pull) {
    char local[1200];
    Folder f;
    const PortSyncSide side = {&f, folderName, folderTime, folderRead, folderWrite};
    PortSyncDone done;
    memset(&f, 0, sizeof(f));
    if (!portCloudAvailable()) {
        return 0;
    }
    snprintf(local, sizeof(local), "%s/%s/Card A", userPath, region);
    snprintf(f.dir, sizeof(f.dir), "%s/%s/Card A", sFolder, region);
    SDL_CreateDirectory(local);
    SDL_CreateDirectory(f.dir);
    f.names = SDL_GlobDirectory(f.dir, "*.gci", 0, &f.count);
    done = portSyncRun(&side, userPath, region, pull);
    SDL_free(f.names);
    if (done.waiting) {
        snprintf(sStatus, sizeof(sStatus), "%s",
                 portTr("The sync folder has a newer save from another device: this one waits. Start the game "
                        "again to choose which to keep."));
    } else if (done.partial) {
        snprintf(sStatus, sizeof(sStatus), "%s",
                 portTr("A save in the sync folder isn't all there yet (still syncing?): it's left until the "
                        "next start."));
    } else if (done.failed) {
        snprintf(sStatus, sizeof(sStatus), portTr("Could not copy %s: %s"), pull ? local : f.dir, SDL_GetError());
    } else if (pull && done.copied) {
        snprintf(sStatus, sizeof(sStatus), portTr("%d save file(s) brought from the sync folder"), done.copied);
    } else if (pull) {
        snprintf(sStatus, sizeof(sStatus), "%s", portTr("Saves are the same as in the sync folder"));
    } else if (done.copied) {
        snprintf(sStatus, sizeof(sStatus), portTr("%d save file(s) copied to the sync folder"), done.copied);
    }
    return done.copied;
}

void portCloudFlush(void) {
    /* the copies are made at once: nothing waits */
}

static void SDLCALL picked(void* userdata, const char* const* files, int filter) {
    (void)userdata;
    (void)filter;
    if (__atomic_load_n(&sPickedReady, __ATOMIC_ACQUIRE)) {
        return; /* (the last answer not taken yet) */
    }
    if (files == NULL) { /* the dialog couldn't show: why, in the status line (not a cancel) */
        portPickerError(sPicked, sizeof(sPicked), NULL);
        __atomic_store_n(&sPickedReady, 2, __ATOMIC_RELEASE);
    } else if (files[0] != NULL) {
        snprintf(sPicked, sizeof(sPicked), "%s", files[0]);
        __atomic_store_n(&sPickedReady, 1, __ATOMIC_RELEASE); /* (taken by takePicked: readFolder) */
    }
}

int portCloudPickRefused(void) {
    readFolder();
    return sRefused;
}

int portCloudPickFolder(void) {
    readFolder();
    portShowOpenFolderDialog(picked, NULL, NULL, sFolder[0] != '\0' ? sFolder : NULL, false);
    return 1;
}

void portCloudForget(void) {
    sFolder[0] = '\0';
    saveFolder();
    sStatus[0] = '\0';
    sRefused = 0;
}
#endif
