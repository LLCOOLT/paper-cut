/* What save sync does with each save file (port/include/port/save_sync.h). */
#ifndef __ANDROID__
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
#include "port/file_write.h"
#include "port/offscreen.h"
#include "port/save_sync.h"
#include "port/tr.h"

#define STATE_MAX 32
#define KEPT_MAX 20 /* of a region: the oldest go */

typedef struct Entry {
    char key[160];              /* "<region>/<name>" */
    long long time;             /* the other side's when they last matched (0 not known) */
    unsigned long long hash;    /* both contents' then */
} Entry;
static Entry sState[STATE_MAX];
static int sStateCount;

int portSyncWhat(unsigned long long here, unsigned long long there, unsigned long long matched) {
    if (here == there) {
        return PORT_SYNC_SAME;
    }
    if (there == 0) {
        return PORT_SYNC_PUT;
    }
    if (here == 0) {
        return PORT_SYNC_BRING;
    }
    if (matched == 0 || (here != matched && there != matched)) {
        return PORT_SYNC_ASK;
    }
    return here == matched ? PORT_SYNC_BRING : PORT_SYNC_PUT;
}

/* --- what both had when they last matched --- */

static void statePath(char* out, size_t size, const char* userPath) {
    snprintf(out, size, "%s/sync_folder_state.txt", userPath);
}

/* (read each time: a disc of another release is another program, with the same list) */
static void stateRead(const char* userPath) {
    char file[1200];
    char *text, *line;
    sStateCount = 0;
    statePath(file, sizeof(file), userPath);
    text = (char*)SDL_LoadFile(file, NULL);
    for (line = text; line != NULL && *line != '\0' && sStateCount < STATE_MAX;) {
        char* end = strchr(line, '\n');
        Entry* s = &sState[sStateCount];
        if (end != NULL) {
            *end = '\0';
        }
        if (sscanf(line, "%159[^\t]\t%lld\t%llx", s->key, &s->time, &s->hash) == 3) {
            sStateCount++;
        }
        line = end != NULL ? end + 1 : NULL;
    }
    SDL_free(text);
}

static void stateWrite(const char* userPath) {
    char file[1200];
    char text[STATE_MAX * 200];
    size_t n = 0;
    int i;
    text[0] = '\0';
    for (i = 0; i < sStateCount; i++) {
        n += (size_t)snprintf(text + n, sizeof(text) - n, "%s\t%lld\t%llx\n", sState[i].key, sState[i].time,
                              sState[i].hash);
    }
    statePath(file, sizeof(file), userPath);
    portFileWriteAllSdl(file, text, n);
}

void portSyncForget(const char* userPath) {
    char file[1200];
    sStateCount = 0;
    statePath(file, sizeof(file), userPath);
    SDL_RemovePath(file);
}

static Entry* stateOf(const char* key) {
    int i;
    for (i = 0; i < sStateCount; i++) {
        if (strcmp(sState[i].key, key) == 0) {
            return &sState[i];
        }
    }
    return NULL;
}

/* (a full list: the file is asked about each time, never replaced unasked) */
static void matched(const char* key, long long when, unsigned long long hash) {
    Entry* s = stateOf(key);
    if (s == NULL) {
        if (sStateCount == STATE_MAX) {
            return;
        }
        s = &sState[sStateCount++];
        snprintf(s->key, sizeof(s->key), "%s", key);
    }
    s->time = when > 0 ? when : 0;
    s->hash = hash;
}

/* FNV-1a, as Android's; 0 for no file */
static unsigned long long hashOf(const void* data, size_t size) {
    const unsigned char* p = (const unsigned char*)data;
    unsigned long long h = 0xcbf29ce484222325ull;
    size_t i;
    if (data == NULL) {
        return 0;
    }
    for (i = 0; i < size; i++) {
        h = (h ^ p[i]) * 0x100000001b3ull;
    }
    return h != 0 ? h : 1;
}

/* --- this device's files --- */

static long long timeOf(const char* file) {
    SDL_PathInfo info;
    return SDL_GetPathInfo(file, &info) && info.type == SDL_PATHTYPE_FILE ? (long long)(info.modify_time / 1000000) : -1;
}

/* data kept where Saves > Restore a backup lists it: 1 there, whole */
static int keep(const void* data, size_t size, const char* name, const char* userPath, const char* region) {
    char dir[1200], file[1500], date[32], made[300];
    const size_t n = strlen(name);
    time_t when = time(NULL);
    int tries, count = 0;
    char** names;
    snprintf(dir, sizeof(dir), "%s/Backups/%s", userPath, region);
    SDL_CreateDirectory(dir);
    for (tries = 0; tries < 100; tries++, when++) { /* (never over one kept in the same second) */
        strftime(date, sizeof(date), "%Y-%m-%d %H.%M.%S", localtime(&when));
        snprintf(file, sizeof(file), "%s/%.*s" PORT_SYNC_KEPT " %s.gci", dir, (int)(n > 4 ? n - 4 : n), name, date);
        if (timeOf(file) == -1) {
            snprintf(made, sizeof(made), "%s", file + strlen(dir) + 1);
            break;
        }
    }
    if (tries == 100 || !portFileWriteAllSdl(file, data, size)) {
        printf("[sync] %s couldn't be kept (%s): nothing replaced\n", name, SDL_GetError());
        return 0;
    }
    {
        size_t back = 0;
        void* there = SDL_LoadFile(file, &back);
        const int whole = there != NULL && back == size && memcmp(there, data, size) == 0;
        SDL_free(there);
        if (!whole) {
            SDL_RemovePath(file);
            return 0;
        }
    }
    printf("[sync] kept: %s\n", file);
    {
        char pattern[300];
        snprintf(pattern, sizeof(pattern), "%.*s" PORT_SYNC_KEPT " *.gci", (int)(n > 4 ? n - 4 : n), name);
        names = SDL_GlobDirectory(dir, pattern, 0, &count);
    }
    while (names != NULL && count > KEPT_MAX) { /* (their names differ in the date only) */
        int i, oldest = -1, left = 0;
        for (i = 0; names[i] != NULL; i++) {
            if (names[i][0] != '\0') {
                left++;
            }
            if (names[i][0] != '\0' && strcmp(names[i], made) != 0) { /* (never this one: the clock may be wrong) */
                oldest = oldest < 0 || strcmp(names[i], names[oldest]) < 0 ? i : oldest;
            }
        }
        if (left <= KEPT_MAX || oldest < 0) {
            break;
        }
        snprintf(file, sizeof(file), "%s/%s", dir, names[oldest]);
        SDL_RemovePath(file);
        names[oldest][0] = '\0';
    }
    SDL_free(names);
    return 1;
}

/* the player's choice: 1 the other side's, 0 this device's, -1 it couldn't be asked */
static int ask(const char* region) {
    char text[700];
    int button = -1;
    const SDL_MessageBoxButtonData buttons[2] = {
        {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, portTr("Use the folder's")},
        {0, 0, portTr("Keep this device's")},
    };
    SDL_MessageBoxData box;
    snprintf(text, sizeof(text),
             portTr("Both this device and the sync folder changed your saves (%s) since they last matched. "
                    "Which copy should both keep? The other is kept in Backups first."),
             region);
    memset(&box, 0, sizeof(box));
    box.flags = SDL_MESSAGEBOX_INFORMATION;
    box.title = portTr("Sync folder");
    box.message = text;
    box.numbuttons = 2;
    box.buttons = buttons;
    if (!portShowMessageBox(&box, &button) || (button != 0 && button != 1)) { /* (closed with no answer: no choice) */
        printf("[sync] %s: which copy to keep wasn't answered: nothing changed\n", region);
        return -1;
    }
    printf("[sync] %s: %s\n", region, button == 1 ? "the folder's copy chosen" : "this device's copy chosen");
    return button;
}

void portSyncOlderKept(const char* userPath) {
    char dir[1200];
    int count = 0, i;
    char** names;
    snprintf(dir, sizeof(dir), "%s/Backups", userPath);
    names = SDL_GlobDirectory(dir, "*.gci (*)", 0, &count);
    for (i = 0; names != NULL && i < count; i++) {
        const char* name = names[i];
        const char* at = strstr(name, ".gci (");
        const char* region = strlen(name) < 7 || at == NULL || strlen(at) != 26 ? NULL
                             : name[6] == 'E'                             ? "USA"
                             : name[6] == 'J'                             ? "JAP"
                             : name[6] == 'P'                             ? "EUR"
                                                                          : NULL;
        if (region != NULL) {
            char from[1500], to[1700];
            snprintf(to, sizeof(to), "%s/%s", dir, region);
            SDL_CreateDirectory(to);
            snprintf(from, sizeof(from), "%s/%s", dir, name);
            snprintf(to, sizeof(to), "%s/%s/%.*s" PORT_SYNC_KEPT " %.19s.gci", dir, region, (int)(at - name), name,
                     at + 6);
            if (timeOf(to) == -1 && SDL_RenamePath(from, to)) {
                printf("[sync] kept earlier: %s\n", to);
            }
        }
    }
    SDL_free(names);
}

/* --- one file --- */

static void one(const PortSyncSide* side, const char* userPath, const char* region, const char* name, int pull,
                PortSyncDone* done) {
    char mine[1500], key[160];
    void *here = NULL, *there = NULL;
    size_t hereSize = 0, thereSize = 0;
    unsigned long long hereHash, thereHash, was;
    const long long thereTime = side->time(side->me, name);
    long long hereTime;
    const Entry* s;
    int what, put = 0;
    snprintf(mine, sizeof(mine), "%s/%s/Card A/%s", userPath, region, name);
    snprintf(key, sizeof(key), "%s/%s", region, name);
    s = stateOf(key);
    was = s != NULL ? s->hash : 0;
    hereTime = timeOf(mine);
    if (hereTime != -1 && (here = SDL_LoadFile(mine, &hereSize)) == NULL) {
        done->failed++;
        return; /* (there, and it can't be read: not the same as none) */
    }
    hereHash = hashOf(here, hereSize);
    if (thereTime == -2) {
        /* (iCloud hasn't brought it yet: it isn't missing) */
        done->waiting += hereHash != was || was == 0;
        SDL_free(here);
        return;
    }
    if (thereTime > 0 && s != NULL && s->time == thereTime) {
        thereHash = was; /* (as it was: not read again) */
    } else if (thereTime == -1) {
        thereHash = 0;
    } else {
        there = side->read(side->me, name, &thereSize);
        thereHash = hashOf(there, thereSize);
        if (there == NULL || thereSize == 0) { /* (a sync service still writing it) */
            done->failed++;
            SDL_free(there);
            SDL_free(here);
            return;
        }
    }
    what = portSyncWhat(hereHash, thereHash, was);
    if (what == PORT_SYNC_ASK && pull) {
        const int answer = ask(region);
        what = answer == 1 ? PORT_SYNC_BRING : answer == 0 ? PORT_SYNC_PUT : PORT_SYNC_ASK;
        put = answer == 0;
    }
    if (what != PORT_SYNC_SAME && what != PORT_SYNC_PUT && there == NULL && pull) {
        there = side->read(side->me, name, &thereSize);
        if (there == NULL || hashOf(there, thereSize) != thereHash) {
            done->failed++;
            what = -1;
        }
    }
    if (what == PORT_SYNC_SAME) {
        if (hereHash != 0) {
            matched(key, thereTime, hereHash);
        }
    } else if (what == PORT_SYNC_ASK || (what == PORT_SYNC_BRING && !pull)) {
        done->waiting++;
    } else if (what == PORT_SYNC_BRING) {
        if ((here == NULL || keep(here, hereSize, name, userPath, region)) && portFileWriteAllSdl(mine, there, thereSize)) {
            if (thereTime > 0) {
                struct utimbuf t;
                t.actime = t.modtime = (time_t)(thereTime / 1000);
                utime(mine, &t);
            }
            matched(key, thereTime, thereHash);
            done->copied++;
        } else {
            done->failed++;
        }
    } else if (what == PORT_SYNC_PUT && (put || !pull)) {
        /* (what is there now is what this device had when they matched, or the player's answer: that one is kept) */
        if ((put && (there == NULL || !keep(there, thereSize, name, userPath, region))) ||
            !side->write(side->me, name, here, hereSize, hereTime)) {
            done->failed++;
        } else {
            matched(key, side->time(side->me, name), hereHash);
            done->copied += !pull;
        }
    }
    SDL_free(there);
    SDL_free(here);
}

PortSyncDone portSyncRun(const PortSyncSide* side, const char* userPath, const char* region, int pull) {
    PortSyncDone done = {0, 0, 0};
    int i;
    stateRead(userPath);
    if (pull) {
        char name[128];
        for (i = 0; side->name(side->me, i, name, sizeof(name)); i++) {
            one(side, userPath, region, name, 1, &done);
        }
    } else {
        char card[1200];
        int count = 0;
        char** names;
        snprintf(card, sizeof(card), "%s/%s/Card A", userPath, region);
        names = SDL_GlobDirectory(card, "*.gci", 0, &count);
        for (i = 0; names != NULL && i < count; i++) {
            one(side, userPath, region, names[i], 0, &done);
        }
        SDL_free(names);
    }
    stateWrite(userPath);
    printf("[sync] %s %s: %d copied, %d waiting, %d failed\n", region, pull ? "from the folder" : "to the folder",
           done.copied, done.waiting, done.failed);
    fflush(stdout);
    return done;
}
#endif
