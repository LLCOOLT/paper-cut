/* The rule for states and what is running: port/include/port/play_mark.h. Nothing of the game in here, so the native
 * test has all of it. */
#include "port/play_mark.h"
#include <stdio.h>
#include <string.h>
#include <time.h>

int portPlayMarkMay(int kind, int holder, unsigned lets) {
    if (kind < 0 || kind >= PORT_STATE_KINDS) {
        return 0;
    }
    if (holder == 0) {
        return kind != PORT_STATE_OWN; /* (no trial runs: whatever its slots hold is an earlier one's) */
    }
    return (lets & PORT_STATE_LET(kind)) != 0;
}

int portPlayMarkFits(const PortPlayMark* made, const PortPlayMark* now) {
    if (made->file == 0 || now->file == 0) {
        return PORT_MARK_NO_MARK;
    }
    if (made->file != now->file) {
        return PORT_MARK_FILE;
    }
    if (made->holder != now->holder || (made->holder != 0 && made->run != now->run)) {
        return PORT_MARK_OVER;
    }
    return PORT_MARK_FITS;
}

void portPlayRunSee(PortPlayRun* r, int on) {
    if (on && !r->on) {
        r->run++;
    }
    r->on = on != 0;
}

/* files played in one run of the program; past it the one not loaded for longest is forgotten (its states refused) */
#define FILES 64
static struct {
    unsigned number; /* 0: free */
    unsigned used;   /* when it was loaded last */
    int place;       /* -1: its file was saved over */
    char id[80];
    char name[PORT_PLAY_FILE_NAME];
    char stamp[PORT_PLAY_FILE_NAME]; /* the save loaded or made last */
} sFiles[FILES];
static unsigned sLast = PORT_PLAY_FILE_NONE, sUsed;

static int same(const char* a, const char* b) {
    return a[0] != '\0' && strcmp(a, b) == 0;
}

static int find(unsigned number) {
    int i;
    for (i = 0; i < FILES; i++) {
        if (number > PORT_PLAY_FILE_NONE && sFiles[i].number == number) {
            return i;
        }
    }
    return -1;
}

unsigned portPlayFileOf(int place, const char* id, const char* name, const char* stamp) {
    int i, at = -1;
    for (i = 0; i < FILES && at < 0; i++) {
        if (sFiles[i].number != 0 && sFiles[i].place == place && same(id, sFiles[i].id)) {
            at = i;
        }
    }
    for (i = 0; i < FILES && at < 0; i++) {
        if (sFiles[i].number != 0 && sFiles[i].place == place &&
            (same(name, sFiles[i].name) ||
             ((id[0] == '\0' || sFiles[i].id[0] == '\0') &&
              (same(name, sFiles[i].stamp) || same(stamp, sFiles[i].name) || same(stamp, sFiles[i].stamp))))) {
            at = i;
        }
    }
    if (at < 0) {
        for (i = 0, at = 0; i < FILES; i++) {
            if (sFiles[i].used < sFiles[at].used) {
                at = i; /* (a free one first) */
            }
        }
        memset(&sFiles[at], 0, sizeof(sFiles[at]));
        sFiles[at].number = ++sLast;
        sFiles[at].place = place;
        if (name[0] != '\0' || id[0] != '\0' || stamp[0] != '\0') {
            /* (a stamp never names a file with an id: a copy of its save has the same) */
            snprintf(sFiles[at].name, sizeof(sFiles[at].name), "%s",
                     name[0] != '\0' ? name : id[0] != '\0' ? id : stamp);
        } else {
            snprintf(sFiles[at].name, sizeof(sFiles[at].name), "n%llx.%x", (unsigned long long)time(NULL), sLast);
        }
    }
    sFiles[at].used = ++sUsed;
    if (id[0] != '\0') {
        snprintf(sFiles[at].id, sizeof(sFiles[at].id), "%s", id);
    }
    if (stamp[0] != '\0') {
        snprintf(sFiles[at].stamp, sizeof(sFiles[at].stamp), "%s", stamp);
    }
    return sFiles[at].number;
}

void portPlayFileLearn(unsigned number, const char* id) {
    const int at = find(number);
    if (at >= 0) {
        snprintf(sFiles[at].id, sizeof(sFiles[at].id), "%s", id);
    }
}

void portPlayFileSaved(unsigned number, int slot, const char* stamp) {
    const int at = find(number);
    int i;
    if (at < 0) {
        return;
    }
    if (sFiles[at].place != slot) {
        for (i = 0; i < FILES; i++) {
            if (sFiles[i].place == slot) {
                sFiles[i].place = -1; /* (its file is this one's now, also under the same id: a backup's play) */
            }
        }
        sFiles[at].place = slot;
        sFiles[at].id[0] = '\0';
        snprintf(sFiles[at].name, sizeof(sFiles[at].name), "%s", stamp);
    }
    snprintf(sFiles[at].stamp, sizeof(sFiles[at].stamp), "%s", stamp);
}

const char* portPlayFileName(unsigned number) {
    const int at = find(number);
    return at >= 0 ? sFiles[at].name : "";
}

void portPlayFileStamp(char out[PORT_PLAY_FILE_NAME], long long saveSeconds, int saveCount) {
    out[0] = '\0';
    if (saveSeconds != 0 || saveCount != 0) {
        snprintf(out, PORT_PLAY_FILE_NAME, "%lld:%d", saveSeconds, saveCount);
    }
}
