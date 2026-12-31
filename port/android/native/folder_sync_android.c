/* Save sync through a folder on Android (port/include/port/cloud.h; Windows and Linux: port/src/aurora/
 * folder_sync_aurora.c, Apple: iCloud Drive). Experimental.
 *
 * The player picks a folder with Android's own folder picker (one a sync app keeps the same across devices: Google
 * Drive, Dropbox, OneDrive, a Syncthing folder), its read and write access kept across restarts
 * (TtydActivity.pickSyncTree). The memory card's files are kept the same as in it, laid out as on a computer
 * (<folder>/<region>/Card A/<name>.gci), so a PC syncing the same folder plays the same saves.
 *
 * What is done with each file is port/include/port/save_sync.h's, as everywhere; here a newer save from another device is
 * asked about too before it takes the place of this one's (Android's own dialog, which the controller, the keys, touch
 * and the mouse all answer). Android's folders are documents, not files: this file only lists, reads and writes them
 * (through a file beside the user folder's own), and a copy can't keep its source's time.
 * The folder's address is kept in <user>/sync_folder.txt. */
#ifdef __ANDROID__
#include <SDL3/SDL.h>
#include <jni.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "port/cloud.h"
#include "port/file_write.h"
#include "port/save_sync.h"
#include "port/settings.h"
#include "port/tr.h"

#define LIST_MAX 32

static char sTree[1024]; /* the tree URI, "" none */
static char sName[256];  /* its name as shown */
static int sRead;
static char sStatus[1024];
static int sRefused; /* the last folder picked couldn't be kept: the status says so */

typedef struct Remote {
    char name[128];
    char uri[1024];
    long long ms;
} Remote;

/* --- TtydActivity's static methods --- */

static JNIEnv* env(jclass* cls) {
    JNIEnv* e = (JNIEnv*)SDL_GetAndroidJNIEnv();
    jobject activity = (jobject)SDL_GetAndroidActivity();
    if (e == NULL || activity == NULL) {
        return NULL;
    }
    *cls = (*e)->GetObjectClass(e, activity);
    (*e)->DeleteLocalRef(e, activity);
    return e;
}

/* a String result as a malloc'd copy (NULL none) */
static char* takeString(JNIEnv* e, jstring s) {
    char* copy = NULL;
    if (s != NULL) {
        const char* utf = (*e)->GetStringUTFChars(e, s, NULL);
        if (utf != NULL) {
            copy = strdup(utf);
            (*e)->ReleaseStringUTFChars(e, s, utf);
        }
        (*e)->DeleteLocalRef(e, s);
    }
    return copy;
}

/* method(a, b, c, d) with up to four String arguments (NULL: fewer); kind 'S' a String back, 'I' an int, 'J' a long */
static long long call(const char* name, const char* sig, char kind, const char* const* args, int n, char** text) {
    jclass cls = NULL;
    JNIEnv* e = env(&cls);
    jmethodID m;
    jstring a[4] = {NULL, NULL, NULL, NULL};
    long long r = -1;
    int i;
    if (text != NULL) {
        *text = NULL;
    }
    if (e == NULL) {
        return -1;
    }
    m = (*e)->GetStaticMethodID(e, cls, name, sig);
    if (m != NULL && !(*e)->ExceptionCheck(e)) {
        int ok = 1;
        for (i = 0; i < n; i++) {
            a[i] = (*e)->NewStringUTF(e, args[i]);
            if (a[i] == NULL || (*e)->ExceptionCheck(e)) {
                ok = 0;
                break;
            }
        }
        if (ok) {
            if (kind == 'S') {
                jstring s = (jstring)(n == 0 ? (*e)->CallStaticObjectMethod(e, cls, m)
                                      : n == 1 ? (*e)->CallStaticObjectMethod(e, cls, m, a[0])
                                               : (*e)->CallStaticObjectMethod(e, cls, m, a[0], a[1]));
                if (!(*e)->ExceptionCheck(e) && text != NULL) {
                    *text = takeString(e, s);
                    r = *text != NULL ? 0 : -1;
                }
            } else if (kind == 'I') {
                r = n == 0 ? (*e)->CallStaticIntMethod(e, cls, m) : (*e)->CallStaticIntMethod(e, cls, m, a[0], a[1]);
            } else {
                r = (*e)->CallStaticLongMethod(e, cls, m, a[0], a[1], a[2], a[3]);
            }
        }
        for (i = 0; i < n; i++) {
            if (a[i] != NULL) {
                (*e)->DeleteLocalRef(e, a[i]);
            }
        }
    }
    if ((*e)->ExceptionCheck(e)) {
        (*e)->ExceptionClear(e);
        r = -1;
    }
    (*e)->DeleteLocalRef(e, cls);
    return r;
}

/* --- the folder --- */

static void path(char* out, size_t size, const char* a, const char* b) {
    snprintf(out, size, "%s/%s", a, b);
}

/* the folder's name as the picker showed it: the tree URI's last part, decoded ("primary:Sync/TTYD") */
static void nameOf(const char* tree) {
    const char* at = strstr(tree, "/tree/");
    size_t n = 0;
    at = at != NULL ? at + 6 : tree;
    while (*at != '\0' && *at != '/' && n + 1 < sizeof(sName)) {
        if (at[0] == '%' && at[1] != '\0' && at[2] != '\0') {
            char hex[3] = {at[1], at[2], 0};
            sName[n++] = (char)strtol(hex, NULL, 16);
            at += 3;
        } else {
            sName[n++] = *at++;
        }
    }
    sName[n] = '\0';
}

static void saveFolder(void) {
    const char* user = portSettingsUserPath();
    char file[1200];
    if (user == NULL || user[0] == '\0') {
        return;
    }
    path(file, sizeof(file), user, "sync_folder.txt");
    portFileWriteAllSdl(file, sTree, strlen(sTree));
}

static void readFolder(void) {
    const char* user = portSettingsUserPath();
    char file[1200];
    char* picked = NULL;
    size_t size = 0;
    char* text;
    if (sRead) {
        /* a pick answered since: taken (once) */
        call("pickedSyncTree", "()Ljava/lang/String;", 'S', NULL, 0, &picked);
        if (picked != NULL) {
            if (strcmp(picked, "-") == 0) {
                /* (it would work now and never after the next start: not set, the folder there was stays) */
                sRefused = 1;
                snprintf(sStatus, sizeof(sStatus), "%s",
                         portTr("Android won't let Paper Cut keep using that folder: choose another one."));
            } else if (picked[0] != '\0') {
                sRefused = 0;
                if (strcmp(sTree, picked) != 0 && user != NULL) {
                    portSyncForget(user); /* (another folder: whatever it holds is asked about, never replaced) */
                }
                snprintf(sTree, sizeof(sTree), "%s", picked);
                nameOf(sTree);
                saveFolder();
                snprintf(sStatus, sizeof(sStatus), "%s", portTr("The sync folder is set: saves go there as you play."));
                free(picked);
                portSettingsCloudPush(0); /* what only this device has, there now */
                return;
            }
            free(picked);
        }
        return;
    }
    if (user == NULL || user[0] == '\0') {
        return;
    }
    sRead = 1;
    path(file, sizeof(file), user, "sync_folder.txt");
    text = SDL_LoadFile(file, &size);
    if (text != NULL) {
        const size_t n = strcspn(text, "\r\n");
        snprintf(sTree, sizeof(sTree), "%.*s", (int)(n < sizeof(sTree) ? n : sizeof(sTree) - 1), text);
        SDL_free(text);
        nameOf(sTree);
    }
}

int portCloudAvailable(void) {
    readFolder();
    return strncmp(sTree, "content://", 10) == 0;
}

const char* portCloudFolderName(void) {
    readFolder();
    return sTree[0] != '\0' ? sName : "";
}

const char* portCloudStatus(void) {
    readFolder();
    return sStatus;
}

int portCloudPickRefused(void) {
    readFolder();
    return sRefused;
}

int portCloudPickFolder(void) {
    readFolder();
    return call("pickSyncTree", "()I", 'I', NULL, 0, NULL) == 1;
}

void portCloudForget(void) {
    sTree[0] = '\0';
    sName[0] = '\0';
    saveFolder();
    sStatus[0] = '\0';
    sRefused = 0;
}

void portCloudFlush(void) {
    /* (each copy is made at once) */
}

/* --- copies --- */

static int listFolder(const char* region, Remote* out, int max) {
    char dir[64], *text = NULL, *line;
    const char* args[2];
    int n = 0;
    snprintf(dir, sizeof(dir), "%s/Card A", region);
    args[0] = sTree;
    args[1] = dir;
    if (call("syncList", "(Ljava/lang/String;Ljava/lang/String;)Ljava/lang/String;", 'S', args, 2, &text) != 0 ||
        text == NULL) {
        return -1;
    }
    for (line = text; *line != '\0' && n < max;) {
        char* end = strchr(line, '\n');
        long long size = 0;
        if (end != NULL) {
            *end = '\0';
        }
        if (sscanf(line, "%127[^\t]\t%1023[^\t]\t%lld\t%lld", out[n].name, out[n].uri, &out[n].ms, &size) == 4) {
            const size_t len = strlen(out[n].name);
            if (len > 4 && SDL_strcasecmp(out[n].name + len - 4, ".gci") == 0) {
                n++;
            }
        }
        if (end == NULL) {
            break;
        }
        line = end + 1;
    }
    free(text);
    return n;
}

static int readRemote(const Remote* r, const char* to) {
    const char* args[2] = {r->uri, to};
    return call("syncRead", "(Ljava/lang/String;Ljava/lang/String;)I", 'I', args, 2, NULL) == 1;
}

/* the local file written to the folder: its new modified time (0 unknown), -1 failed */
static long long writeRemote(const char* region, const char* name, const char* from) {
    char dir[64];
    const char* args[4];
    snprintf(dir, sizeof(dir), "%s/Card A", region);
    args[0] = sTree;
    args[1] = dir;
    args[2] = name;
    args[3] = from;
    return call("syncWrite", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;)J", 'J', args,
                4, NULL);
}

/* the folder's <region>/Card A, for save_sync_aurora.c */
typedef struct Folder {
    const char* region;
    char temp[1200]; /* a file read or to be written, in the user folder */
    Remote files[LIST_MAX];
    int count;
} Folder;

static Remote* fileOf(Folder* f, const char* name) {
    int i;
    for (i = 0; i < f->count; i++) {
        if (strcmp(f->files[i].name, name) == 0) {
            return &f->files[i];
        }
    }
    return NULL;
}

static int folderName(void* me, int i, char* name, size_t size) {
    const Folder* f = (const Folder*)me;
    if (i >= f->count) {
        return 0;
    }
    snprintf(name, size, "%s", f->files[i].name);
    return 1;
}

static long long folderTime(void* me, const char* name) {
    const Remote* r = fileOf((Folder*)me, name);
    return r != NULL ? (r->ms > 0 ? r->ms : 0) : -1; /* (0: its provider has none) */
}

static void* folderRead(void* me, const char* name, size_t* size) {
    Folder* f = (Folder*)me;
    const Remote* r = fileOf(f, name);
    void* data = NULL;
    *size = 0;
    if (r != NULL && readRemote(r, f->temp)) {
        data = SDL_LoadFile(f->temp, size);
    }
    SDL_RemovePath(f->temp);
    return data;
}

static int folderWrite(void* me, const char* name, const void* data, size_t size, long long when) {
    Folder* f = (Folder*)me;
    Remote* r;
    long long ms = -1;
    (void)when; /* (a document's time is its provider's) */
    if (portFileWriteAllSdl(f->temp, data, size)) {
        ms = writeRemote(f->region, name, f->temp);
    }
    SDL_RemovePath(f->temp);
    r = fileOf(f, name);
    if (r == NULL || ms < 0) {
        /* (new there, or not all of it was written: as the folder has it now) */
        f->count = listFolder(f->region, f->files, LIST_MAX);
        f->count = f->count > 0 ? f->count : 0;
        r = fileOf(f, name);
    }
    if (ms < 0) {
        return 0;
    }
    if (r != NULL) {
        r->ms = ms;
    }
    return 1;
}

int portCloudSync(const char* userPath, const char* region, int pull) {
    static Folder f;
    const PortSyncSide side = {&f, folderName, folderTime, folderRead, folderWrite, 1};
    PortSyncDone done;
    char local[1200];
    if (!portCloudAvailable()) {
        return 0;
    }
    snprintf(local, sizeof(local), "%s/%s/Card A", userPath, region);
    SDL_CreateDirectory(local);
    f.region = region;
    snprintf(f.temp, sizeof(f.temp), "%s/sync_folder_copy.tmp", userPath);
    f.count = listFolder(region, f.files, LIST_MAX);
    if (f.count < 0) {
        snprintf(sStatus, sizeof(sStatus), "%s",
                 portTr("The sync folder can't be reached: choose it again (Settings, Saves)."));
        return 0;
    }
    done = portSyncRun(&side, userPath, region, pull);
    if (done.waiting) {
        snprintf(sStatus, sizeof(sStatus), "%s",
                 portTr("The sync folder has a newer save from another device: this one waits. Start the game "
                        "again to choose which to keep."));
    } else if (done.partial) {
        snprintf(sStatus, sizeof(sStatus), "%s",
                 portTr("A save in the sync folder isn't all there yet (still syncing?): it's left until the "
                        "next start."));
    } else if (done.failed) {
        snprintf(sStatus, sizeof(sStatus), portTr("Could not copy %s: %s"), region, SDL_GetError());
    } else if (pull && done.copied) {
        snprintf(sStatus, sizeof(sStatus), portTr("%d save file(s) brought from the sync folder"), done.copied);
    } else if (pull) {
        snprintf(sStatus, sizeof(sStatus), "%s", portTr("Saves are the same as in the sync folder"));
    } else if (done.copied) {
        snprintf(sStatus, sizeof(sStatus), portTr("%d save file(s) copied to the sync folder"), done.copied);
    }
    return done.copied;
}
#endif
