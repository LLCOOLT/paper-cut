/* The moves that put an update in place (port/settings/features/update_install.cpp, docs/UPDATES.md), and the list that
 * lets the next start finish them, or take them back, after a power cut or a program ended in the middle. All of it is
 * in this header, plain C: the game does the moves with it, and Paper Cut.exe (port/windows/papercut_start.c) reads the
 * same list before it starts the game, whose own program or libraries may be the ones not in place yet.
 *
 *   <update>/new/<name>     the new version's entries
 *   <update>/old/<name>     what they replaced ("old (2)" and so on when an earlier one couldn't be cleared)
 *   <update>/moving         the list, on the disk before the first move:
 *                             papercut-update 1
 *                             <the new version>
 *                             <the version that made the list>
 *                             <the folder for what is replaced>
 *                             <1 the install has one of that name, 0 not> <the new entry's file number, a Mac's> <name>
 *                             ...
 *                             end
 *                           (later versions must go on reading it: the version that writes it is the one replaced)
 *   <update>/placed         the same list once every entry is in place, until the new version has started
 *   <update>/failed         the same list once all is taken back, until the game has said so; then the version alone
 *   <update>/lock           held by the program at it: one copy of the game at a time
 *
 * Where an entry is says how far its move got, so nothing more is written on the way: still in new/, not moved yet;
 * gone from there, in place. A name in the install is missing for a moment at most, on Linux and a Mac never. */
#ifndef PORT_UPDATE_MOVES_H
#define PORT_UPDATE_MOVES_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <wchar.h>
#else
#include <errno.h>
#include <fcntl.h>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#ifdef _WIN32
typedef wchar_t PumCh;
#define PUM_T(s) L##s
#else
typedef char PumCh;
#define PUM_T(s) s
#endif

/* tests: after each thing done on the disk (tests/port/update_install_test.cpp ends the program there) */
#ifndef PUM_STEP
#define PUM_STEP() ((void)0)
#endif

#define PUM_FORMAT "papercut-update 1"
#define PUM_PATH 4096
#define PUM_TEXT 65536
#define PUM_MAX 512

enum {
    PORT_MOVES_NONE,  /* no list, or one that can't be read now */
    PORT_MOVES_BAD,   /* not a whole one: nothing has moved by it (it is on the disk whole before the first move) */
    PORT_MOVES_DONE,  /* every entry is in place, and the list is <update>/placed */
    PORT_MOVES_BACK,  /* one couldn't be moved: the install is wholly the version it was, and the list is <update>/failed
                         (still <update>/moving when it can't be renamed: tried again at the next start) */
    PORT_MOVES_STUCK, /* nor could all be taken back: the list stays, the next start goes on */
    PORT_MOVES_OVER,  /* a newer version than the list's runs: the player unpacked it over the install by hand, and its
                         files stay. Nothing is moved; the list and new/ are the game's to clear */
};

typedef struct PumEntry {
    int had;
    unsigned long long id;
    const char* name;
} PumEntry;

typedef struct PumList {
    const PumCh* dir;  /* the update's folder */
    const PumCh* root; /* the install (a Mac's: the app itself, which the one entry replaces) */
    char text[PUM_TEXT];
    const char *version, *was, *aside;
    PumEntry entry[PUM_MAX];
    int count;
    PumCh from[PUM_PATH], to[PUM_PATH], old[PUM_PATH], other[PUM_PATH];
} PumList;

/* out = a + "/" + b (UTF-8) + "/" + c (UTF-8; b or c NULL: left out); 0 when it doesn't fit */
static inline int pumJoin(PumCh* out, const PumCh* a, const char* b, const char* c) {
    const char* part[2];
    size_t n = 0;
    int i;
    part[0] = b, part[1] = c;
    for (; a[n] != 0; n++) {
        if (n + 1 >= PUM_PATH) {
            return 0;
        }
        out[n] = a[n];
    }
    for (i = 0; i < 2; i++) {
        if (part[i] == NULL) {
            continue;
        }
        if (n + 2 >= PUM_PATH) {
            return 0;
        }
#ifdef _WIN32
        out[n++] = L'\\';
        {
            const int got = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, part[i], -1, out + n, (int)(PUM_PATH - n));
            if (got <= 1) {
                return 0;
            }
            n += (size_t)got - 1;
        }
#else
        out[n++] = '/';
        {
            const size_t len = strlen(part[i]);
            if (len == 0 || n + len >= PUM_PATH) {
                return 0;
            }
            memcpy(out + n, part[i], len);
            n += len;
        }
#endif
    }
    out[n] = 0;
    return 1;
}

/* something of that name is there: a link whose target is gone too */
static inline int pumThere(const PumCh* path) {
#ifdef _WIN32
    return GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES;
#else
    struct stat st;
    return lstat(path, &st) == 0;
#endif
}

/* renamed, to a name nothing has */
static inline int pumMove(const PumCh* from, const PumCh* to) {
#ifdef _WIN32
    int tries;
    for (tries = 0;; tries++) {
        DWORD why;
        if (MoveFileExW(from, to, MOVEFILE_WRITE_THROUGH)) {
            break;
        }
        why = GetLastError();
        /* (a virus scanner reading a new program holds it for a moment) */
        if (tries == 10 || (why != ERROR_SHARING_VIOLATION && why != ERROR_ACCESS_DENIED)) {
            return 0;
        }
        Sleep(50);
    }
#else
    if (rename(from, to) != 0) {
        return 0;
    }
#endif
    PUM_STEP();
    return 1;
}

#ifndef _WIN32
static inline int pumStat(const char* path, struct stat* st) {
    return lstat(path, st) == 0;
}
#endif

/* two names of one file */
static inline int pumSame(const PumCh* a, const PumCh* b) {
#ifdef _WIN32
    (void)a, (void)b;
    return 0; /* (none is made here) */
#else
    struct stat x, y;
    return pumStat(a, &x) && pumStat(b, &y) && x.st_dev == y.st_dev && x.st_ino == y.st_ino;
#endif
}

/* in put at at, and what is there at out (a name nothing has). As it was on 0. */
static inline int pumExchange(const PumCh* in, const PumCh* at, const PumCh* out) {
#ifndef _WIN32
    struct stat x, y;
    if (pumStat(in, &x) && pumStat(at, &y) && S_ISREG(x.st_mode) && S_ISREG(y.st_mode) && link(at, out) == 0) {
        /* (a second name for the old file, then its first name taken over in one step: the program that starts the
           game is never missing) */
        PUM_STEP();
        if (rename(in, at) == 0) {
            PUM_STEP();
            return 1;
        }
        unlink(out);
        return 0;
    }
#if defined(__APPLE__) && defined(RENAME_SWAP)
    /* (the app is a folder: changed for the new one in one step too, then the old one put aside) */
    if (renamex_np(in, at, RENAME_SWAP) == 0) {
        PUM_STEP();
        if (pumMove(in, out)) {
            return 1;
        }
        renamex_np(in, at, RENAME_SWAP);
        return 0;
    }
#endif
#endif
    if (!pumMove(at, out)) {
        return 0;
    }
    if (pumMove(in, at)) {
        return 1;
    }
    pumMove(out, at);
    return 0;
}

/* a Mac's app changed for the new one, whose folder's number is id, though something still stands in new/: the old app */
static inline int pumSwapped(const PumCh* at, unsigned long long id) {
#ifdef __APPLE__
    struct stat st;
    return id != 0 && pumStat(at, &st) && (unsigned long long)st.st_ino == id;
#else
    (void)at, (void)id;
    return 0;
#endif
}

/* the file number of the new entry at path, for the list (0 but on a Mac: elsewhere where it is says enough) */
static inline unsigned long long pumId(const PumCh* path) {
#ifdef __APPLE__
    struct stat st;
    return pumStat(path, &st) ? (unsigned long long)st.st_ino : 0;
#else
    (void)path;
    return 0;
#endif
}

static inline int pumRead(const PumCh* path, char* out, size_t size) {
    size_t n;
#ifdef _WIN32
    DWORD got = 0;
    const HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL,
                                 OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (f == INVALID_HANDLE_VALUE) {
        return 0;
    }
    n = ReadFile(f, out, (DWORD)(size - 1), &got, NULL) ? got : 0;
    CloseHandle(f);
#else
    FILE* f = fopen(path, "rb");
    if (f == NULL) {
        return 0;
    }
    n = fread(out, 1, size - 1, f);
    fclose(f);
#endif
    out[n] = '\0';
    return n > 0 && n < size - 1;
}

/* the list at <dir>/<file> into list: 1; 0 when there is none that can be read, -1 when it isn't a whole one */
static inline int pumList(PumList* list, const PumCh* dir, const PumCh* root, const char* file) {
    char *at, *line[4];
    int i;
    list->dir = dir, list->root = root, list->count = 0;
    if (!pumJoin(list->other, dir, file, NULL) || !pumRead(list->other, list->text, sizeof(list->text))) {
        return 0;
    }
    at = list->text;
    for (i = 0; i < 4; i++) {
        char* end = strchr(at, '\n');
        if (end == NULL || end == at) {
            return -1;
        }
        *end = '\0';
        line[i] = at;
        at = end + 1;
    }
    if (strcmp(line[0], PUM_FORMAT) != 0) {
        return -1;
    }
    list->version = line[1], list->was = line[2], list->aside = line[3];
    for (;;) {
        char *end = strchr(at, '\n'), *name;
        PumEntry* e;
        if (end == NULL) {
            return -1;
        }
        *end = '\0';
        if (strcmp(at, "end") == 0) {
            return list->count > 0 ? 1 : -1;
        }
        if (list->count == PUM_MAX || (at[0] != '0' && at[0] != '1') || at[1] != ' ') {
            return -1;
        }
        e = &list->entry[list->count++];
        e->had = at[0] == '1';
        e->id = strtoull(at + 2, &name, 10);
        if (name == at + 2 || *name != ' ' || name[1] == '\0') {
            return -1;
        }
        e->name = name + 1;
        /* (one folder's own entries: never a way out of it) */
        if (strchr(e->name, '/') != NULL || strchr(e->name, '\\') != NULL || strcmp(e->name, "..") == 0 ||
            strcmp(e->name, ".") == 0) {
            return -1;
        }
        at = end + 1;
    }
}

/* version running (a release's numbers, "1.0.2" or "v1.0.2-..."; "dev" is newer than none) is newer than other */
static inline int pumNewer(const char* running, const char* other) {
    const char* p[2];
    int i;
    p[0] = running != NULL ? running : "", p[1] = other;
    for (i = 0; i < 2; i++) {
        p[i] += p[i][0] == 'v' || p[i][0] == 'V';
        if (p[i][0] < '0' || p[i][0] > '9') {
            return 0;
        }
    }
    for (i = 0; i < 3; i++) {
        char* end[2];
        const long a = strtol(p[0], &end[0], 10), b = strtol(p[1], &end[1], 10); /* (past the end: 0) */
        if (a != b) {
            return a > b;
        }
        p[0] = end[0][0] == '.' ? end[0] + 1 : "";
        p[1] = end[1][0] == '.' ? end[1] + 1 : "";
    }
    return 0;
}

static inline int pumPaths(PumList* list, const PumEntry* e) {
#ifdef __APPLE__
    const char* name = NULL; /* (the app: it may have another name here) */
#else
    const char* name = e->name;
#endif
    return pumJoin(list->from, list->dir, "new", e->name) && pumJoin(list->to, list->root, name, NULL) &&
           pumJoin(list->old, list->dir, list->aside, e->name);
}

/* list->old, a name nothing has, for something in the way: in another folder like the list's, cleared with it */
static inline int pumFresh(PumList* list, const PumEntry* e) {
    char folder[80];
    int n;
    for (n = 2; n < 100; n++) {
        snprintf(folder, sizeof(folder), "old (%d)", n);
        if (strcmp(folder, list->aside) == 0 || !pumJoin(list->other, list->dir, folder, NULL) ||
            !pumJoin(list->old, list->dir, folder, e->name)) {
            continue;
        }
#ifdef _WIN32
        CreateDirectoryW(list->other, NULL);
#else
        mkdir(list->other, 0755);
#endif
        if (!pumThere(list->old)) {
            return 1;
        }
    }
    return 0;
}

/* entry e in place (moved: one more when that took a move) */
static inline int pumPut(PumList* list, const PumEntry* e, int* moved) {
    if (!pumPaths(list, e)) {
        return 0;
    }
    if (!pumThere(list->from)) {
        /* in place already; or the new one is lost (a virus scanner took it): what stands there is the old one then */
        return pumThere(list->to) && (!e->had || pumThere(list->old));
    }
    *moved += 1;
    if (pumSwapped(list->to, e->id)) {
        return (!pumThere(list->old) || pumFresh(list, e)) && pumMove(list->from, list->old);
    }
    if (!pumThere(list->to)) {
        return pumMove(list->from, list->to);
    }
    if (pumThere(list->old)) {
#ifndef _WIN32
        if (pumSame(list->old, list->to)) { /* (cut off between the two steps of pumExchange) */
            if (rename(list->from, list->to) != 0) {
                return 0;
            }
            PUM_STEP();
            return 1;
        }
#endif
        /* (the install's own is aside, and something has its name again: the package unpacked over it by hand) */
        if (!pumFresh(list, e)) {
            return 0;
        }
    }
    return pumExchange(list->from, list->to, list->old);
}

/* entry e as it was before */
static inline int pumTakeBack(PumList* list, const PumEntry* e) {
    int placed;
    if (!pumPaths(list, e)) {
        return 0;
    }
    if (pumSwapped(list->to, e->id) && pumThere(list->from)) {
        return pumExchange(list->from, list->to, list->old) && pumMove(list->old, list->from);
    }
    placed = !pumThere(list->from) && pumThere(list->to);
    if (pumThere(list->old)) {
        if (placed) {
            return pumExchange(list->old, list->to, list->from);
        }
        if (!pumThere(list->to)) {
            return pumMove(list->old, list->to);
        }
        if (!pumSame(list->old, list->to)) {
            /* (something else has its name: aside too, and the install's own back) */
            const int fresh = pumFresh(list, e) && pumMove(list->to, list->old);
            return fresh && pumPaths(list, e) && pumMove(list->old, list->to);
        }
        return 1;
    }
    return e->had || !placed || pumMove(list->to, list->from);
}

/* Goes on with the moves of <dir>/moving, from wherever they are; one that can't be made takes them all back.
 * running: the version of the program that asks. moved: how many entries weren't in place yet. Only with the lock
 * (portUpdateLock). */
static inline int portUpdateMoves(const PumCh* dir, const PumCh* root, const char* running, int* moved) {
    static PumList list;
    int i, ok = 1;
    const int read = pumList(&list, dir, root, "moving");
    *moved = 0;
    if (read <= 0) {
        return read < 0 ? PORT_MOVES_BAD : PORT_MOVES_NONE;
    }
    if (pumNewer(running, list.version)) {
        return PORT_MOVES_OVER;
    }
    for (i = 0; ok && i < list.count; i++) {
        ok = pumPut(&list, &list.entry[i], moved);
    }
    if (ok) {
        /* (should the list not take its new name: the next start finds nothing to move, and tries that again) */
        if (pumJoin(list.from, dir, "moving", NULL) && pumJoin(list.to, dir, "placed", NULL)) {
#ifdef _WIN32
            DeleteFileW(list.to); /* (an earlier update's) */
#endif
            pumMove(list.from, list.to);
        }
        return PORT_MOVES_DONE;
    }
    for (ok = 1, i = list.count; i-- > 0;) {
        ok = pumTakeBack(&list, &list.entry[i]) && ok;
    }
    if (!ok || !pumJoin(list.from, dir, "moving", NULL) || !pumJoin(list.to, dir, "failed", NULL)) {
        return PORT_MOVES_STUCK;
    }
#ifdef _WIN32
    DeleteFileW(list.to); /* (an earlier update's) */
#endif
    pumMove(list.from, list.to);
    return PORT_MOVES_BACK;
}

/* The lock: held until portUpdateUnlock or the program's end, however it ends. 1: held here; 0: another program holds it
 * for longer than its moves take; -1: the folder can't be written (told at once: a start isn't kept waiting for it). */
#ifdef _WIN32
typedef HANDLE PumLock;
#else
typedef int PumLock;
#endif

static inline int portUpdateLock(const PumCh* dir, PumLock* lock) {
    static PumCh path[PUM_PATH];
    int tries;
#ifdef _WIN32
    int denied = 0;
#endif
    if (!pumJoin(path, dir, "lock", NULL)) {
        return -1;
    }
    for (tries = 0; tries < 100; tries++) { /* 5 s */
#ifdef _WIN32
        *lock = CreateFileW(path, GENERIC_WRITE | DELETE, 0, NULL, OPEN_ALWAYS,
                            FILE_ATTRIBUTE_NORMAL | FILE_FLAG_DELETE_ON_CLOSE, NULL);
        if (*lock != INVALID_HANDLE_VALUE) {
            return 1;
        }
        if (GetLastError() != ERROR_SHARING_VIOLATION) {
            /* (denied for a moment too while the file of a lock just let go is on its way out. With no such file there,
               it is the folder) */
            if (GetLastError() != ERROR_ACCESS_DENIED || tries >= 20 ||
                (GetFileAttributesW(path) == INVALID_FILE_ATTRIBUTES && GetLastError() == ERROR_FILE_NOT_FOUND &&
                 ++denied == 3)) {
                return -1;
            }
        }
        Sleep(50);
#else
        *lock = open(path, O_RDWR | O_CREAT | O_CLOEXEC, 0644);
        if (*lock < 0) {
            return -1;
        }
        if (flock(*lock, LOCK_EX | LOCK_NB) == 0 || (errno != EWOULDBLOCK && errno != EINTR)) {
            return 1; /* (a file system without locks: as before there were any) */
        }
        close(*lock);
        usleep(50000);
#endif
    }
    return 0;
}

static inline void portUpdateUnlock(PumLock lock) {
#ifdef _WIN32
    CloseHandle(lock);
#else
    close(lock);
#endif
}

#endif
