/* A save file's own record, never lost (port/include/port/record_file.h). */
#include "port/record_file.h"
#include "port/file_pc.h"
#include "port/file_write.h"
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define RECORD_CAP (1L << 20) /* (the records are a few KB) */

enum { R_NONE, R_WHOLE, R_DAMAGED, R_HELD }; /* (held: there, and it can't be read now) */

static long fileSize(const char* path) {
    FILE* f = portFopen(path, "rb");
    long n;
    if (f == NULL) {
        return -1;
    }
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fclose(f);
    return n;
}

/* the record at path: none, whole (its name into name), damaged (empty, cut short, no name line), or held */
static int check(const char* path, char* name, size_t cap) {
    FILE* f = portFopen(path, "rb");
    char* data;
    long n;
    int named = 0, state;
    if (name != NULL && cap > 0) {
        name[0] = '\0';
    }
    if (f == NULL) {
        return portPathKind(path) == 1 ? R_HELD : R_NONE;
    }
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n < 0) {
        fclose(f);
        return R_HELD;
    }
    if (n == 0 || n > RECORD_CAP || (data = malloc((size_t)n + 1)) == NULL) {
        fclose(f);
        return R_DAMAGED;
    }
    if (fread(data, 1, (size_t)n, f) != (size_t)n) {
        fclose(f);
        free(data);
        return R_HELD; /* (it opens, and what is in it doesn't come: not damaged, not here) */
    }
    fclose(f);
    data[n] = '\0';
    {
        const char* line = data;
        while (line != NULL && *line != '\0') {
            const char* end = strchr(line, '\n');
            if (strncmp(line, "name=", 5) == 0) {
                size_t len = end != NULL ? (size_t)(end - line - 5) : strlen(line + 5);
                if (len > 0 && line[5 + len - 1] == '\r') {
                    len--;
                }
                named = 1;
                if (name != NULL && cap > 0) {
                    if (len >= cap) {
                        len = cap - 1;
                    }
                    memcpy(name, line + 5, len);
                    name[len] = '\0';
                }
                break;
            }
            line = end != NULL ? end + 1 : NULL;
        }
    }
    state = named && data[n - 1] == '\n' ? R_WHOLE : R_DAMAGED; /* (every line is written with its end) */
    free(data);
    return state;
}

void portRecordBackupPath(const char* path, char* out, size_t cap) {
    snprintf(out, cap, "%s.prev", path);
}

/* the records asked for and there, but not to be read yet: one for each again */
#define WAITING 16
static struct {
    char path[1100];
    char what[24];
    PortRecordAgain again; /* NULL a free place */
} sWaiting[WAITING];
static int sWaitingCount;

static void waitingDrop(const char* path, PortRecordAgain again) {
    int i;
    for (i = 0; i < WAITING && sWaitingCount > 0; i++) {
        if (sWaiting[i].again != NULL && (sWaiting[i].again == again || (path != NULL && strcmp(sWaiting[i].path, path) == 0))) {
            sWaiting[i].again = NULL;
            sWaitingCount--;
        }
    }
}

/* 1 when the file at path (the record or its backup) can't be read now: noted, nothing goes over it */
static int held(const char* path) {
    int read;
    FILE* f = portKeptOpen(path, "rb", &read);
    if (f != NULL) {
        fclose(f);
    }
    return !read;
}

static int waitFor(const char* path) {
    int k;
    for (k = 0; k < 10 && check(path, NULL, 0) == R_HELD; k++) {
        portFileWait(20);
    }
    return held(path);
}

int portRecordHeld(const char* path) {
    char prev[1100];
    portRecordBackupPath(path, prev, sizeof(prev));
    return portKeptHeld(path) || portKeptHeld(prev);
}

int portRecordBusy(const char* path, const char* what, PortRecordAgain again) {
    char prev[1100];
    int i;
    waitingDrop(path, again);
    portRecordBackupPath(path, prev, sizeof(prev));
    /* (the backup too, where it is what there is to read) */
    if (portRecordHeld(path)) { /* (known: no more waiting for it, it may be asked for each frame) */
        if (!held(path) && !(check(path, NULL, 0) != R_WHOLE && held(prev))) {
            return 0;
        }
    } else {
        const int state = check(path, NULL, 0);
        if (!(state == R_HELD && waitFor(path)) &&
            !(state != R_WHOLE && check(prev, NULL, 0) == R_HELD && waitFor(prev))) {
            return 0;
        }
        printf("[record] %s %s can't be read now: tried again, nothing written over it until then\n", what, path);
        fflush(stdout);
    }
    for (i = 0; i < WAITING && sWaiting[i].again != NULL; i++) {
    }
    if (i < WAITING && again != NULL) {
        snprintf(sWaiting[i].path, sizeof(sWaiting[i].path), "%s", path);
        snprintf(sWaiting[i].what, sizeof(sWaiting[i].what), "%s", what);
        sWaiting[i].again = again;
        sWaitingCount++;
    }
    return 1;
}

void portRecordFrame(void) {
    static time_t sLooked;
    const time_t now = sWaitingCount > 0 ? time(NULL) : 0;
    int i;
    if (sWaitingCount == 0 || now == sLooked) {
        return;
    }
    sLooked = now;
    for (i = 0; i < WAITING; i++) {
        const PortRecordAgain again = sWaiting[i].again;
        char path[1100], prev[1100], what[24];
        FILE* f;
        if (again == NULL) {
            continue;
        }
        snprintf(path, sizeof(path), "%s", sWaiting[i].path);
        snprintf(what, sizeof(what), "%s", sWaiting[i].what);
        portRecordBackupPath(path, prev, sizeof(prev));
        if (held(path) || (check(path, NULL, 0) != R_WHOLE && held(prev))) {
            continue;
        }
        if ((f = portRecordOpen(path, NULL, what, NULL, 0, again)) != NULL) {
            printf("[record] %s %s can be read again: what was counted meanwhile added to it\n", what, path);
            fflush(stdout);
            again(f, path);
            fclose(f);
        }
    }
}

FILE* portRecordOpen(const char* path, const char* name, const char* what, char* otherName, size_t otherCap,
                     PortRecordAgain again) {
    char found[64], prev[1100];
    const char* use = path;
    int state;
    if (otherName != NULL && otherCap > 0) {
        otherName[0] = '\0';
    }
    if (path == NULL || path[0] == '\0' || portRecordBusy(path, what, again)) {
        return NULL;
    }
    state = check(path, found, sizeof(found));
    if (state != R_WHOLE) {
        portRecordBackupPath(path, prev, sizeof(prev));
        if (state == R_DAMAGED) {
            char aside[1100];
            snprintf(aside, sizeof(aside), "%s.damaged", path);
            portRename(path, aside);
            printf("[record] %s %s was damaged (empty, cut short or unnamed): kept as %s\n", what, path, aside);
        }
        if (check(prev, found, sizeof(found)) != R_WHOLE) {
            fflush(stdout);
            return NULL;
        }
        printf("[record] %s %s recovered from its backup\n", what, path);
        fflush(stdout);
        use = prev;
    }
    if (name != NULL && strcmp(found, name) != 0 && strcmp(found, "*") != 0) {
        /* (a new game begun in the slot sets the old record aside first: this is the file's, under another name
           (a save put in the slot, a renamed file): kept, never started over) */
        printf("[record] %s %s was \"%s\"'s: kept, now \"%s\"'s\n", what, path, found, name);
        fflush(stdout);
        if (otherName != NULL && otherCap > 0) {
            snprintf(otherName, otherCap, "%s", found);
        }
    }
    {
        FILE* f = portFopen(use, "r");
        if (f == NULL) {
            (void)portRecordBusy(path, what, again); /* (taken by another program this very moment) */
        }
        return f;
    }
}

/* The record before this write made its backup, for a write that isn't synced: a copy of what is written now would be
 * no more on the disk than the record itself, and a power cut in the next seconds left both empty. The one before is
 * there by then, but for one written in the last seconds (kept in mind here): the backup then stays the older one. */
#define QUICK_BACKUP_AGE 8
#define QUICK_KEPT 32 /* (more than the kinds of records a file has: port/file_in_play.h) */
static struct {
    char path[512];
    time_t at;
    int failed; /* (its last write: the next one is synced, as what it has to catch up on may be minutes old) */
} sWritten[QUICK_KEPT];

static int quickOf(const char* path) {
    static int sNext;
    int i;
    for (i = 0; i < QUICK_KEPT && strcmp(sWritten[i].path, path) != 0; i++) {
    }
    if (i == QUICK_KEPT) {
        i = sNext;
        sNext = (sNext + 1) % QUICK_KEPT;
        snprintf(sWritten[i].path, sizeof(sWritten[i].path), "%s", path);
        sWritten[i].at = 0;
        sWritten[i].failed = 0;
    }
    return i;
}

static void quickBackup(int i, const char* path, const char* prev) {
    const time_t now = time(NULL);
    if (now < sWritten[i].at || now - sWritten[i].at >= QUICK_BACKUP_AGE) {
        if (check(path, NULL, 0) == R_WHOLE) {
            portRenameQuick(path, prev);
        }
    }
    sWritten[i].at = now;
}

#define OWED_MAX 40 /* (more than the kinds of records) */
static struct {
    void (*again)(void);
    int device; /* (no save file's: portRecordOwedDevice) */
} sOwed[OWED_MAX];
static int sOwedN;
static int sOwedTold; /* (said once, not each second of a full disk) */

static void owe(void (*again)(void), int device) {
    int i;
    for (i = 0; i < sOwedN && sOwed[i].again != again; i++) {
    }
    if (i == sOwedN && sOwedN < OWED_MAX) {
        sOwed[sOwedN].again = again;
        sOwed[sOwedN++].device = device;
        if (!sOwedTold) {
            sOwedTold = 1;
            printf("[record] one is still to be written: tried again until it is\n");
            fflush(stdout);
        }
    }
}

void portRecordOwed(void (*again)(void)) {
    owe(again, 0);
}

void portRecordOwedDevice(void (*again)(void)) {
    owe(again, 1);
}

/* the save file's owed left out, but where files are asked for: those stay as they are */
static void owedAsk(int files) {
    void (*owed[OWED_MAX])(void);
    int i, n = 0, left = 0;
    for (i = 0; i < sOwedN; i++) {
        if (files || sOwed[i].device) {
            owed[n++] = sOwed[i].again;
        } else {
            sOwed[left++] = sOwed[i];
        }
    }
    sOwedN = left;
    for (i = 0; i < n; i++) {
        owed[i]();
    }
    sOwedTold = sOwedTold && sOwedN > 0;
}

void portRecordOwedNow(void) {
    owedAsk(1);
}

void portRecordOwedFrame(int file) {
    static unsigned sTick;
    if (sOwedN > 0 && ++sTick % 60 == 0) {
        owedAsk(file);
    }
}

void portRecordOwedLast(void) {
    int i, left = 0;
    portRecordOwedNow();
    for (i = 0; i < sOwedN; i++) {
        if (sOwed[i].device) {
            sOwed[left++] = sOwed[i];
        }
    }
    sOwedN = left;
}

FILE* portRecordWriteOpen(const char* path) {
    FILE* f = portFileWriteOpen(path, "w");
    if (f == NULL) {
        sWritten[quickOf(path)].failed = 1;
    }
    return f;
}

int portRecordWriteClose(FILE* f, const char* path, int quick) {
    char prev[1100];
    FILE *in, *out;
    char buf[4096];
    size_t n;
    int ok;
    portRecordBackupPath(path, prev, sizeof(prev));
    if (portRecordHeld(path)) {
        portFileWriteDrop(f, path); /* (there, and not read yet: portRecordFrame) */
        return 0;
    }
    if (quick && portFileSize(prev) >= 0 && !sWritten[quickOf(path)].failed) {
        /* (no backup yet: both are made now, on the disk) */
        const int i = quickOf(path);
        if (fflush(f) == 0) {
            quickBackup(i, path, prev); /* (a full disk: the record stays as it was) */
        }
        sWritten[i].failed = !portFileWriteCloseQuick(f, path);
        return !sWritten[i].failed;
    }
    if (!portFileWriteClose(f, path)) {
        return 0; /* (the backup left as it was: the last whole record) */
    }
    if (quick) {
        sWritten[quickOf(path)].failed = 0;
    }
    if ((in = portFopen(path, "rb")) == NULL) {
        return 1;
    }
    if ((out = portFileWriteOpen(prev, "wb")) != NULL) {
        ok = 1;
        while ((n = fread(buf, 1, sizeof(buf), in)) > 0) {
            ok &= fwrite(buf, 1, n, out) == n;
        }
        if (ok) {
            portFileWriteClose(out, prev);
        } else {
            fclose(out);
        }
    }
    fclose(in);
    return 1;
}

void portRecordSetAside(const char* path, const char* what) {
    char old[1100], prev[1100];
    long size, oldSize;
    if (path == NULL || path[0] == '\0') {
        return;
    }
    portRecordBackupPath(path, prev, sizeof(prev));
    waitingDrop(path, NULL); /* (one that couldn't be read yet is never added to the new game's) */
    portKeptForget(path);
    portKeptForget(prev);
    size = fileSize(path);
    if (size < 0) {
        size = fileSize(prev); /* (the record gone: its backup is the one set aside) */
        if (size < 0) {
            return;
        }
        portRename(prev, path);
    }
    snprintf(old, sizeof(old), "%s.old", path);
    oldSize = fileSize(old);
    if (oldSize > size) {
        portRemove(path); /* (a bigger one set aside already: the old game's, kept over a new game's start) */
        printf("[record] %s %s: a new game; the one set aside before kept\n", what, path);
    } else {
        portRename(path, old);
        printf("[record] %s %s: a new game; the old one set aside as %s\n", what, path, old);
    }
    portRemove(prev);
    fflush(stdout);
}
