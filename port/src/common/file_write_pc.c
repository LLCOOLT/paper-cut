/* A player's file written whole or not at all: to <path>.tmp, then renamed over <path>
 * (port/include/port/file_write.h). The paths are UTF-8, as every user folder path is (port/file_pc.h: the
 * wide calls on Windows, where the C library's fopen read them in the ANSI code page and an account named
 * "José" never had a file written). The file is synced before the rename: a power cut just after can't
 * leave an empty one in its place. */
#include "port/file_write.h"
#include "port/bg_write.h"
#include "port/file_pc.h"
#include "port/game_wait.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <io.h>
#elif !defined(__EMSCRIPTEN__)
#include <unistd.h>
#endif

#define PATH_CAP 1100

static int tmpPath(const char* path, char* out, size_t cap) {
    const int n = snprintf(out, cap, "%s.tmp", path);
    return n > 0 && (size_t)n < cap;
}

/* (portRename replaces a file that is there, on Windows too) */
static int replaceFile(const char* from, const char* to) {
    return portRename(from, to) == 0;
}

static int syncFile(FILE* f) {
#ifdef _WIN32
    return _commit(_fileno(f)) == 0;
#elif defined(__EMSCRIPTEN__)
    (void)f;
    return 1;
#else
    return fsync(fileno(f)) == 0;
#endif
}

/* --- there, but not to be read now (portKeptOpen) --- */

#define HELD_MAX 256 /* (a whole folder may be one a cloud service hasn't brought yet) */
static struct {
    char* path; /* NULL a free place */
    time_t asked;
} sHeld[HELD_MAX];
static _Atomic int sHeldCount; /* (looked at without the lock too) */
static char sHeldLock; /* (a writer may be on another thread) */

static void heldLock(void) {
    while (__atomic_test_and_set(&sHeldLock, __ATOMIC_ACQUIRE)) {
    }
}

static void heldUnlock(void) {
    __atomic_clear(&sHeldLock, __ATOMIC_RELEASE);
}

/* (under the lock) */
static int heldFind(const char* path) {
    int i;
    for (i = 0; i < HELD_MAX && (sHeld[i].path == NULL || strcmp(sHeld[i].path, path) != 0); i++) {
    }
    return i;
}
static int heldFree(void) {
    int i;
    for (i = 0; i < HELD_MAX && sHeld[i].path != NULL; i++) {
    }
    return i;
}

void portKeptForget(const char* path) {
    int i;
    if (path == NULL || path[0] == '\0' || sHeldCount == 0) {
        return;
    }
    heldLock();
    if ((i = heldFind(path)) < HELD_MAX) {
        free(sHeld[i].path);
        sHeld[i].path = NULL;
        sHeldCount--;
    }
    heldUnlock();
}

int portKeptHeld(const char* path) {
    int i;
    if (path == NULL || path[0] == '\0' || sHeldCount == 0) {
        return 0;
    }
    heldLock();
    i = heldFind(path);
    heldUnlock();
    if (i == HELD_MAX) {
        return 0;
    }
    if (portPathKind(path) == 0) {
        portKeptForget(path); /* (gone since: nothing there to lose) */
        return 0;
    }
    return 1;
}

FILE* portKeptOpen(const char* path, const char* mode, int* read) {
    const time_t now = time(NULL);
    char part[4096];
    FILE* f;
    int i;
    *read = 1;
    if (path == NULL || path[0] == '\0') {
        return NULL;
    }
    if (sHeldCount != 0) {
        heldLock();
        i = heldFind(path);
        if (i < HELD_MAX && sHeld[i].asked == now) {
            *read = 0;
        }
        heldUnlock();
        if (!*read) {
            return NULL;
        }
    }
    f = portFopen(path, mode);
    if (f != NULL) {
        /* (a file opens and can't be read, too: read once to its end before it is taken for what it says) */
        while (fread(part, 1, sizeof(part), f) == sizeof(part)) {
        }
        if (!ferror(f)) {
            fseek(f, 0, SEEK_SET);
            portKeptForget(path);
            return f;
        }
        fclose(f);
    } else if (portPathKind(path) != 1) {
        portKeptForget(path);
        return NULL; /* (there is none) */
    }
    *read = 0;
    heldLock();
    if ((i = heldFind(path)) == HELD_MAX && (i = heldFree()) < HELD_MAX &&
        (sHeld[i].path = (char*)malloc(strlen(path) + 1)) != NULL) {
        strcpy(sHeld[i].path, path);
        sHeldCount++;
        printf("[file] %s is there but can't be read now: tried again, nothing written over it until then\n", path);
        fflush(stdout);
    }
    if (i < HELD_MAX) {
        sHeld[i].asked = now;
    }
    heldUnlock();
    return NULL;
}

void portFileWriteDrop(FILE* f, const char* path) {
    char tmp[PATH_CAP];
    if (f != NULL) {
        fclose(f);
    }
    if (path != NULL && tmpPath(path, tmp, sizeof(tmp))) {
        portRemove(tmp);
    }
}

FILE* portFileWriteOpen(const char* path, const char* mode) {
    char tmp[PATH_CAP];
    if (path == NULL || path[0] == '\0' || !tmpPath(path, tmp, sizeof(tmp))) {
        return NULL;
    }
    return portFopen(tmp, mode);
}

static int closeAndPlace(FILE* f, const char* path, int sync) {
    char tmp[PATH_CAP];
    int ok;
    if (f == NULL) {
        return 0;
    }
    if (portKeptHeld(path)) {
        portFileWriteDrop(f, path);
        return 0;
    }
    ok = fflush(f) == 0 && ferror(f) == 0;
    if (ok && sync) {
        const int fresh = path != NULL && portFileSize(path) < 0;
        const unsigned long long begun = portGameWaitBegin();
        ok = syncFile(f);
        portGameWaitEnd(begun, fresh ? PORT_WAIT_FLUSH_NEW : PORT_WAIT_FLUSH, path);
    }
    ok = fclose(f) == 0 && ok;
    if (path == NULL || !tmpPath(path, tmp, sizeof(tmp))) {
        return 0;
    }
    if (ok && (sync ? replaceFile(tmp, path) : portRenameQuick(tmp, path) == 0)) {
        return 1;
    }
    portRemove(tmp);
    return 0;
}

int portFileWriteClose(FILE* f, const char* path) {
    return closeAndPlace(f, path, 1);
}

int portFileWriteCloseQuick(FILE* f, const char* path) {
    return closeAndPlace(f, path, 0);
}

int portFileWriteCloseLater(FILE* f, const char* path) {
    char tmp[PATH_CAP];
    char* data = NULL;
    long n = -1;
    int ok;
    if (f == NULL) {
        return 0;
    }
    if (portKeptHeld(path)) {
        portFileWriteDrop(f, path);
        return 0;
    }
    ok = fflush(f) == 0 && ferror(f) == 0;
    ok = fclose(f) == 0 && ok;
    if (path == NULL || !tmpPath(path, tmp, sizeof(tmp))) {
        return 0;
    }
    if (ok && (f = portFopen(tmp, "rb")) != NULL) {
        fseek(f, 0, SEEK_END);
        n = ftell(f);
        fseek(f, 0, SEEK_SET);
        data = n >= 0 ? (char*)malloc((size_t)n + 1) : NULL;
        ok = data != NULL && fread(data, 1, (size_t)n, f) == (size_t)n;
        fclose(f);
    } else {
        ok = 0;
    }
    portRemove(tmp);
    if (ok) {
        portBgReplaceSynced(path, data, (size_t)n);
    }
    free(data);
    return ok;
}

int portFileWriteAll(const char* path, const void* data, size_t size) {
    FILE* f = portFileWriteOpen(path, "wb");
    if (f == NULL) {
        return 0;
    }
    if (size > 0 && fwrite(data, 1, size, f) != size) {
        char tmp[PATH_CAP];
        fclose(f);
        if (tmpPath(path, tmp, sizeof(tmp))) {
            portRemove(tmp);
        }
        return 0;
    }
    return portFileWriteClose(f, path);
}
