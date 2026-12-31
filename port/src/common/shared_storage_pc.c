/* Shared storage (port/include/port/shared_storage.h): the item storage of every save file of this release,
 * one box. A file is attached to it as it is first played after a load (or as the setting is turned on in
 * play): it joins (its own stored items go into the box, the rest put aside), or, already in, takes the box's
 * items as its storage. With the setting off, a file that had joined is given back what it put aside and
 * leaves; what it brought stays in the box for the files still in it (and for it, should it join again).
 *
 * All of it happens in memory and reaches the box's file only when the file attached saves (cardmgr.c's
 * cardWrite), as its own storage would: a file reloaded without saving finds the box as it was, so an item
 * stored or taken out and not saved is neither made twice nor lost. A load drops what wasn't saved.
 *
 * A file in the box is known by its save's id (cardsave_pc.h's portCardSlotId), not by its slot: a file deleted,
 * copied over or put back from elsewhere in that slot is another file. A save with no id yet (a new game, a
 * save from elsewhere, headless) is known by its slot ("slot<N>") until its first save gives it one. The box's
 * file:
 *
 *   box=<id>,<id>,...          the shared storage (up to 32)
 *   mark=<box> <revision>      this box's own number and how many times it was written changed (0.7.1)
 *   older=1                    an older release wrote this box before it got that number: a save with another's may
 *                              be from this box's time before (0.7.0 drops the number and changes the files' ids)
 *   member=<key>               a save file in it (its save's id, or slot<N>)
 *   aside.<key>=<id>,<id>,...  that file's own items that didn't fit when it joined
 *
 *   kept.<key>=<id>,...        what a joining that isn't saved yet put aside (0.7.1)
 *   last.<key>=<revision> <box> <revision> <id>,...
 *                              the list that file's last save here has, and the revision it says; then the other
 *                              device's box whose changes it brought here last, and that box's revision (0.7.1)
 *   did=<revision> <key> <count>:<time>:<slot>:<joined> <id>,-<id>,...
 *                              what that file stored (and took out: -) with the save that made this revision, the
 *                              newest DID_MAX; that save's own count and time, its slot (-1: seen on the card, -2:
 *                              it never came there and is undone), and whether the file joined with it (1.0)
 *
 * (A file from before these keys has "joined=<mask>" and "aside<N>=" by slot: read as the files in those
 * slots now.) The save's own storage is the box as it was when the file last saved.
 *
 * The save says so itself (0.7.1, PORT_GSWF_SHARED_BOX): the number of the box its stored items are the list of,
 * and that box's revision. So, a file loaded whose save has this box's number:
 *  - with the box's newest revision: its list is that one with what this file changed since (Continue after a
 *    change that wasn't saved, a session online, play on a device without this box): the box takes it;
 *  - with an older one: another file changed the box since, and the box's list is taken. What this very file changed in
 *    it after that (did=...) is undone: it is an earlier state of the file (a backup, the crash screen's older
 *    snapshot, a save cut off after the box was written), whose bag has what it stored since and hasn't what it took;
 *  - with another box's number, the file in this box too: it was played on a device with a box of its own. What
 *    changed there since its last save here (last.<key>) is made on this box, once;
 *  - whether or not its id is a member: a copy of a file that shares, or one whose id changed (each autosave gave
 *    a file a new one before 0.7.1), never brings the box's own items in again.
 *
 * The box's file is written just before the card, and either may fail (a full disk, another program holding it, the
 * program ended in between). So the card is asked as the box is read (settle): a change whose save it hasn't is undone,
 * and a save that says a newer revision than the box has is the box. One that couldn't be written is owed: kept in
 * memory as it was saved, read from there, and written again until it is on the disk. */
#include "port/file_in_play.h"
#include "port/shared_storage.h"
#include "port/cardsave_pc.h"
#include "port/labs.h"
#include "port/file_pc.h"
#include "port/save_files.h"
#include "port/save_words.h"
#include "port/file_write.h"
#include "port/practice.h"
#include "port/record_file.h"
#include "port/replay.h"
#include "port/resume.h"
#include "port/settings.h"
#include "port/statesync.h"
#include "version.h"
#include "driver/seqdrv.h"
#include "driver/swdrv.h"
#include "mario/mario_pouch.h"
#include "mario/mariost.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define BOX_MAX MAX_STORED_ITEMS
#define ASIDE_MAX 64
#define MEMBERS_MAX 256 /* (32 before 0.7.1, whose autosaves filled them with a file's earlier ids) */
#define KEY_MAX 32
#define DID_MAX 128 /* the revisions whose changes are known */

typedef struct Member {
    char key[KEY_MAX];
    int joined; /* in the box (0: only its aside items kept, from a time it left with more than fit) */
    s16 aside[ASIDE_MAX];
    int asideCount;
    s16 kept[ASIDE_MAX]; /* what its joining, not saved yet, puts aside (written at once: a Continue then has it) */
    int keptCount;
    s16 last[BOX_MAX]; /* the list its last save here has (-1: not known) */
    int lastCount;
    unsigned lastRev;           /* the revision that save says */
    unsigned awayBox, awayRev; /* the other device's box it brought changes from last, and that box's revision */
} Member;

#define DID_SEEN (-1)   /* that save was seen on the card */
#define DID_UNDONE (-2) /* it wasn't: the change isn't in the box (it is again when that very save turns up) */

typedef struct Did { /* what the save that made a revision changed */
    unsigned rev;
    char key[KEY_MAX];
    int saves;    /* which save that is: its count (0: not known), */
    long long at; /* its time, */
    int slot;     /* and the card's file it went into; else DID_SEEN or DID_UNDONE */
    int joined;   /* the file joined with it: its own items are among these */
    s16 items[2 * BOX_MAX]; /* (below 0: taken out) */
    int count;
} Did;

typedef struct Box {
    int read;
    int dirty; /* changed since the box's file was written: written as the file attached saves */
    s16 box[BOX_MAX];
    int boxCount;
    Member members[MEMBERS_MAX];
    int memberCount;
    unsigned id;  /* this box's number (0: a file from before 0.7.1, or none yet) */
    unsigned rev; /* its revision: one more each time it is written changed */
    int older;    /* an older release wrote it before it got its number */
    int bumped;   /* rev counted for the save under way already */
    s16 was[BOX_MAX]; /* the list as last written (or owed) */
    int wasCount;
    Did did[DID_MAX]; /* one for each of the last revisions, up to rev (else none: an older release wrote the box) */
    int didCount;
} Box;

static Box sBox;
static Box sOwed; /* the box as its file should say it, */
static int sOwes; /* ... and couldn't be written yet: read instead of the file */

static int sAttached = -1;   /* the slot attached (-1: none since the last load) */
static int sAttachedOn;      /* whether the setting was on as it was attached */
static int sSharing;         /* the file attached uses the box as its storage */
static char sKey[KEY_MAX];   /* the file attached's key in the box */
static int sNewGame;         /* the file loaded is a new game */
static int sWarped;          /* ... a save warp or a practice state just made, not Continue of one */
static int sJoined;          /* the file attached joined since its last save */
static int sSeen;            /* a save was seen on the card (Did.slot) that the box's file doesn't say so of yet */
static s16 sSnap[BOX_MAX];   /* the storage as last put in the box */
static s16 sLoaded[BOX_MAX]; /* the storage as the file was loaded, while it isn't attached (online) */
static int sLoadedCount = -1; /* (-1: none) */

/* --- the save's own mark --- */

#define BOX_BITS 16
#define REV_BITS 22
#define REV_LEFT ((1u << REV_BITS) - 1) /* the file left that box: its stored items are its own */
_Static_assert(PORT_GSWF_SHARED_BOX_FIRST + BOX_BITS + REV_BITS - 1 == PORT_GSWF_SHARED_BOX_LAST, "the mark's flags");

static unsigned bitsGet(int at, int n) {
    unsigned v = 0;
    int i;
    for (i = 0; i < n; i++) {
        v |= (unsigned)(swGet(at + i) != 0) << i;
    }
    return v;
}

static void bitsSet(int at, int n, unsigned v) {
    int i;
    for (i = 0; i < n; i++) {
        if ((v >> i) & 1u) {
            swSet(at + i);
        } else {
            swClear(at + i);
        }
    }
}

static unsigned markBox(void) {
    return bitsGet(PORT_GSWF_SHARED_BOX_FIRST, BOX_BITS);
}

static unsigned markRev(void) {
    return bitsGet(PORT_GSWF_SHARED_BOX_FIRST + BOX_BITS, REV_BITS);
}

static void mark(unsigned box, unsigned rev) {
    if (markBox() != box || markRev() != rev) {
        bitsSet(PORT_GSWF_SHARED_BOX_FIRST, BOX_BITS, box);
        bitsSet(PORT_GSWF_SHARED_BOX_FIRST + BOX_BITS, REV_BITS, rev);
    }
}

int portSharedStorageStays(const uint32_t* now, const uint32_t* then) {
    int f, differs = 0;
    unsigned box = 0, rev = 0;
    for (f = PORT_GSWF_SHARED_BOX_FIRST; f <= PORT_GSWF_SHARED_BOX_LAST; f++) {
        const unsigned v = (now[f / 32] >> (f % 32)) & 1u;
        const int bit = f - PORT_GSWF_SHARED_BOX_FIRST;
        differs |= v != ((then[f / 32] >> (f % 32)) & 1u);
        if (bit < BOX_BITS) {
            box |= v << bit;
        } else {
            rev |= v << (bit - BOX_BITS);
        }
    }
    return box != 0 && (rev != REV_LEFT || differs);
}

static int* setting(void) {
    static int* sOn;
    if (sOn == NULL) {
        sOn = portSettingsDeclare("shared_storage", 0, 0, 1);
    }
    return sOn;
}

static void boxPath(char* out, size_t size) {
#if VERSION == VERSION_JP
    const char* v = "jp";
#elif VERSION == VERSION_EU
    const char* v = "eu";
#else
    const char* v = "us";
#endif
    snprintf(out, size, "%s/shared_storage_%s.txt", portPracticeUserDir(), v);
}

/* the id of the save in slot, or slot<N> while it has none */
static void idOf(int slot, char* out) {
    if (portCardSlotId(slot, out, KEY_MAX) == 0) {
        snprintf(out, KEY_MAX, "slot%d", (slot & 3) + 1);
    }
}

/* the file in slot's key: that, or "copy" for a save warp's or a practice state's play until it is saved: it has the id
   of the file it was made of, whose place in the box and whose items aside aren't its own */
static void keyOf(int slot, char* out) {
    idOf(slot, out);
    if (gp != NULL && slot == gp->saveSlot && portFileCopy() != 0) {
        snprintf(out, KEY_MAX, "copy");
    }
}

static Member* find(const char* key) {
    int i;
    for (i = 0; i < sBox.memberCount; i++) {
        if (strcmp(sBox.members[i].key, key) == 0) {
            return &sBox.members[i];
        }
    }
    return NULL;
}

/* (NULL: no room) */
static Member* add(const char* key) {
    Member* m;
    if (sBox.memberCount >= MEMBERS_MAX) {
        return NULL;
    }
    m = &sBox.members[sBox.memberCount++];
    memset(m, 0, sizeof(*m));
    snprintf(m->key, KEY_MAX, "%s", key);
    m->lastCount = -1;
    return m;
}

static void drop(Member* m) {
    const int i = (int)(m - sBox.members);
    memmove(m, m + 1, (size_t)(sBox.memberCount - i - 1) * sizeof(Member));
    sBox.memberCount--;
}

static int readIds(const char* v, s16* out, int max) {
    int n = 0;
    while (*v != '\0' && *v != '\n' && *v != '\r' && n < max) {
        char* end;
        const long id = strtol(v, &end, 10);
        if (end == v) {
            v++;
            continue;
        }
        v = end;
        if (id > 0 && id < 0x200) {
            out[n++] = (s16)id;
        }
        v += *v == ',';
    }
    return n;
}

static void boxWrite(void);
static void diskIs(int written);
static void boxOwed(void);
static void settle(void);

/* a box with no number yet (from before 0.7.1, or new) gets one, written at once: a save can only say which box it
   shares once the box itself says so. The old one is kept beside it */
static void boxNumber(void) {
    char path[512], old[540];
    FILE *in, *out;
    boxPath(path, sizeof(path));
    snprintf(old, sizeof(old), "%s.070", path);
    if ((in = portFopen(path, "r")) != NULL) {
        FILE* there = portFopen(old, "r");
        if (there != NULL) {
            fclose(there);
        } else if ((out = portFileWriteOpen(old, "w")) != NULL) {
            char line[1024];
            while (fgets(line, sizeof(line), in) != NULL) {
                fputs(line, out);
            }
            portFileWriteClose(out, old);
        }
        fclose(in);
        sBox.older = 1;
    }
    do {
        struct timespec ts;
#ifdef _WIN32
        timespec_get(&ts, TIME_UTC);
#else
        clock_gettime(CLOCK_REALTIME, &ts); /* Android before API 29 has no timespec_get */
#endif
        sBox.id = ((unsigned)ts.tv_sec * 2654435761u ^ (unsigned)ts.tv_nsec / 100u) >> 7 & ((1u << BOX_BITS) - 1);
    } while (sBox.id == 0);
    sBox.rev = 1;
    sBox.didCount = 0;
    boxWrite();
}

/* what the next revision's change is counted from */
static void wasNow(void) {
    memcpy(sBox.was, sBox.box, sizeof(sBox.was));
    sBox.wasCount = sBox.boxCount;
}

static void boxRead(void) {
    char path[512], line[1024], key[KEY_MAX];
    s16 oldAside[4][ASIDE_MAX];
    int oldCount[4] = {0, 0, 0, 0};
    unsigned oldJoined = 0;
    FILE* f;
    int k;
    if (sBox.read) {
        return;
    }
    if (sOwes) {
        boxOwed(); /* (once more; else it goes on being tried) */
        sBox = sOwed;
        settle();
        return;
    }
    memset(&sBox, 0, sizeof(sBox));
    sBox.read = 1;
    boxPath(path, sizeof(path));
    f = portKeptOpen(path, "r", &sBox.read);
    if (f == NULL) {
        return;
    }
    while (fgets(line, sizeof(line), f) != NULL) {
        Member* m;
        if (strncmp(line, "mark=", 5) == 0) {
            if (sscanf(line + 5, "%u %u", &sBox.id, &sBox.rev) != 2 || sBox.id >= 1u << BOX_BITS ||
                sBox.rev >= REV_LEFT) {
                sBox.id = sBox.rev = 0;
            }
        } else if (strncmp(line, "older=1", 7) == 0) {
            sBox.older = 1;
        } else if (strncmp(line, "box=", 4) == 0) {
            sBox.boxCount = readIds(line + 4, sBox.box, BOX_MAX);
        } else if (strncmp(line, "member=", 7) == 0 && sscanf(line + 7, "%31[0-9a-z]", key) == 1) {
            if ((m = find(key)) != NULL || (m = add(key)) != NULL) {
                m->joined = 1;
            }
        } else if (strncmp(line, "aside.", 6) == 0 && sscanf(line + 6, "%31[0-9a-z]", key) == 1 &&
                   line[6 + strlen(key)] == '=') {
            if ((m = find(key)) != NULL || (m = add(key)) != NULL) {
                m->asideCount = readIds(line + 7 + strlen(key), m->aside, ASIDE_MAX);
            }
        } else if (strncmp(line, "kept.", 5) == 0 && sscanf(line + 5, "%31[0-9a-z]", key) == 1 &&
                   line[5 + strlen(key)] == '=') {
            if ((m = find(key)) != NULL || (m = add(key)) != NULL) {
                m->keptCount = readIds(line + 6 + strlen(key), m->kept, ASIDE_MAX);
            }
        } else if (strncmp(line, "last.", 5) == 0 && sscanf(line + 5, "%31[0-9a-z]", key) == 1 &&
                   line[5 + strlen(key)] == '=') {
            int at = 0;
            if ((m = find(key)) != NULL || (m = add(key)) != NULL) {
                const char* v = line + 6 + strlen(key);
                if (sscanf(v, "%u %u %u%n", &m->lastRev, &m->awayBox, &m->awayRev, &at) == 3 && at > 0) {
                    m->lastCount = readIds(v + at, m->last, BOX_MAX);
                }
            }
        } else if (strncmp(line, "did=", 4) == 0 && sBox.didCount < DID_MAX) {
            Did* d = &sBox.did[sBox.didCount];
            int at = 0;
            memset(d, 0, sizeof(*d));
            if (sscanf(line + 4, "%u %31[0-9a-z] %d:%lld:%d:%d%n", &d->rev, d->key, &d->saves, &d->at, &d->slot,
                       &d->joined, &at) == 6 && at > 0) {
                const char* v = line + 4 + at;
                char* end;
                long id;
                while (d->count < 2 * BOX_MAX && (id = strtol(v, &end, 10), end != v)) {
                    if (id != 0 && id > -0x200 && id < 0x200) {
                        d->items[d->count++] = (s16)id;
                    }
                    v = end + (*end == ',');
                }
                sBox.didCount++;
            }
        } else if (strncmp(line, "joined=", 7) == 0) {
            oldJoined = (unsigned)strtoul(line + 7, NULL, 10) & 0xF;
        } else if (strncmp(line, "aside", 5) == 0 && line[5] >= '1' && line[5] <= '4' && line[6] == '=') {
            k = line[5] - '1';
            oldCount[k] = readIds(line + 7, oldAside[k], ASIDE_MAX);
        }
    }
    fclose(f);
    wasNow();
    for (k = 0; k < sBox.didCount && sBox.did[k].rev == sBox.rev - (unsigned)(sBox.didCount - 1 - k); k++) {
    }
    if (k < sBox.didCount) {
        sBox.didCount = 0; /* (not each of the last ones: not known what was changed since) */
    }
    for (k = 0; k < 4; k++) { /* (the slots' places from before the keys: the files in them now) */
        Member* m;
        if (!(oldJoined & (1u << k)) && oldCount[k] == 0) {
            continue;
        }
        idOf(k, key);
        if ((m = find(key)) == NULL && (m = add(key)) == NULL) {
            continue;
        }
        m->joined |= (oldJoined >> k) & 1;
        memcpy(m->aside, oldAside[k], (size_t)oldCount[k] * sizeof(s16));
        m->asideCount = oldCount[k];
    }
    diskIs(0);
    settle();
}

static void writeIds(FILE* f, const char* key, const s16* ids, int n) {
    int i;
    fprintf(f, "%s=", key);
    for (i = 0; i < n; i++) {
        fprintf(f, "%s%d", i ? "," : "", ids[i]);
    }
    fprintf(f, "\n");
}

/* b written as the box's file; 1 when it is on the disk */
static int boxPut(const Box* b) {
    char path[512], key[48];
    FILE* f;
    int i;
    boxPath(path, sizeof(path));
    f = portFileWriteOpen(path, "w");
    if (f == NULL) {
        return 0;
    }
    writeIds(f, "box", b->box, b->boxCount);
    if (b->id != 0) {
        fprintf(f, "mark=%u %u\n", b->id, b->rev);
        if (b->older) {
            fprintf(f, "older=1\n");
        }
    }
    for (i = 0; i < b->memberCount; i++) {
        if (b->members[i].joined) {
            fprintf(f, "member=%s\n", b->members[i].key);
        }
    }
    for (i = 0; i < b->memberCount; i++) {
        const Member* m = &b->members[i];
        int k;
        if (m->asideCount > 0) {
            snprintf(key, sizeof(key), "aside.%s", m->key);
            writeIds(f, key, m->aside, m->asideCount);
        }
        if (m->keptCount > 0) {
            snprintf(key, sizeof(key), "kept.%s", m->key);
            writeIds(f, key, m->kept, m->keptCount);
        }
        if (m->joined && m->lastCount >= 0) {
            fprintf(f, "last.%s=%u %u %u ", m->key, m->lastRev, m->awayBox, m->awayRev);
            for (k = 0; k < m->lastCount; k++) {
                fprintf(f, "%s%d", k ? "," : "", m->last[k]);
            }
            fprintf(f, "\n");
        }
    }
    for (i = 0; i < b->didCount && b->id != 0; i++) {
        const Did* d = &b->did[i];
        int k;
        fprintf(f, "did=%u %s %d:%lld:%d:%d ", d->rev, d->key, d->saves, d->at, d->slot, d->joined);
        for (k = 0; k < d->count; k++) {
            fprintf(f, "%s%d", k ? "," : "", d->items[k]);
        }
        fprintf(f, "\n");
    }
    return portFileWriteClose(f, path);
}

/* the box owed written once more; if it still can't be, again in a second (also as the program goes to the background
   or ends) */
static void boxOwed(void) {
    if (sOwes && boxPut(&sOwed)) {
        sOwes = 0;
    }
    if (sOwes) {
        portRecordOwedDevice(boxOwed);
    }
}

/* the box as it is now, on the disk or owed to it */
static void boxWrite(void) {
    wasNow();
    sOwed = sBox;
    sOwed.dirty = sOwed.bumped = 0;
    sOwes = 1;
    sSeen = 0;
    diskIs(1); /* (owed or on the disk: it is read back from here either way) */
    boxOwed();
}

/* the box's file is about to say its newest revision, made by the save of the file of that key: what that changes */
static void didNow(const char* key, int slot, long long at, int saves, int joined) {
    int left[0x200] = {0};
    int i;
    Did* d;
    if (sBox.id == 0 || (sBox.didCount > 0 && sBox.did[sBox.didCount - 1].rev == sBox.rev)) {
        return;
    }
    if (sBox.didCount > 0 && sBox.did[sBox.didCount - 1].rev + 1 != sBox.rev) {
        sBox.didCount = 0;
    }
    if (sBox.didCount == DID_MAX) {
        memmove(sBox.did, sBox.did + 1, (DID_MAX - 1) * sizeof(Did));
        sBox.didCount--;
    }
    d = &sBox.did[sBox.didCount++];
    memset(d, 0, sizeof(*d));
    d->rev = sBox.rev;
    snprintf(d->key, KEY_MAX, "%s", key);
    d->slot = slot;
    d->at = at;
    d->saves = saves;
    d->joined = joined;
    for (i = 0; i < sBox.boxCount; i++) {
        left[sBox.box[i] & 0x1FF]++;
    }
    for (i = 0; i < sBox.wasCount; i++) {
        left[sBox.was[i] & 0x1FF]--;
    }
    for (i = 1; i < 0x200; i++) {
        for (; left[i] != 0; left[i] += left[i] < 0 ? 1 : -1) {
            d->items[d->count++] = (s16)(left[i] < 0 ? -i : i);
        }
    }
}

/* the pouch's storage, packed (its count) */
static int stored(s16* out) {
    const PouchData* pouch = pouchGetPtr();
    int i, n = 0;
    for (i = 0; i < BOX_MAX; i++) {
        if (pouch->storedItems[i] > 0) {
            out[n++] = pouch->storedItems[i];
        }
    }
    return n;
}

static void putStored(const s16* ids, int n) {
    PouchData* pouch = pouchGetPtr();
    int i;
    for (i = 0; i < BOX_MAX; i++) {
        pouch->storedItems[i] = i < n ? ids[i] : 0;
    }
    memcpy(sSnap, pouch->storedItems, sizeof(sSnap));
}

/* the keys of the card's four files (slot<N> with no id); 0 when the card can't be read. After the launcher's Continue
   only the file played is known to the game: the others' from the card file itself */
static int cardKeys(char ids[4][KEY_MAX]) {
    int k, known = 1;
    for (k = 0; k < 4; k++) {
#ifdef TTYD_BACKEND_AURORA
        static uint8_t image[PORT_CARD_SLOT_SIZE];
        if (portCardSlotId(k, ids[k], KEY_MAX) == 0) {
            const int there = portSaveCardImage(k, image);
            known = known && there >= 0;
            if (there == 1) {
                portCardBlockId(portCardImageExtra(image), ids[k], KEY_MAX);
            }
        }
#else
        portCardSlotId(k, ids[k], KEY_MAX);
#endif
        if (ids[k][0] == '\0') {
            snprintf(ids[k], KEY_MAX, "slot%d", k + 1);
        }
    }
    return known;
}

static int onCard(char ids[4][KEY_MAX], const char* key) {
    int k;
    for (k = 0; k < 4 && strcmp(ids[k], key) != 0; k++) {
    }
    return k < 4;
}

/* the items file key's last save on this device has, by Save files (-1: none was made here, -2: not known) */
static int savedHere(const char* key, s16* out) {
#ifdef TTYD_BACKEND_AURORA
    return portSaveKeptStored(key, out, BOX_MAX);
#else
    (void)key;
    (void)out;
    return -2;
#endif
}

/* The place in the box of a file whose id a 0.7.0 autosave changed: a file with an id but no mark and no place of its
   own, whose stored items as last saved here are the box's, one for one (as they are now, where Save files can't
   say). One that was never saved here is from another device: the same few items in both are two sets of them. The
   place under an id that no file on the card has now is its own, with what that id put aside. With more than one (a
   file kept in Save files has one too) it can't be told which: it gets a new one, and they all stay. */
static Member* earlierId(const s16* own, int n, const char* key) {
    Member* m = NULL;
    char ids[4][KEY_MAX];
    s16 last[BOX_MAX];
    int i, places, here = strncmp(key, "slot", 4) == 0 ? -1 : savedHere(key, last);
    if (here >= 0) {
        own = last;
        n = here;
    }
    if (here == -1 || n == 0 || n != sBox.boxCount || memcmp(own, sBox.box, (size_t)n * sizeof(s16)) != 0) {
        return NULL;
    }
    places = !cardKeys(ids); /* (not known whose the places are: none is taken) */
    for (i = 0; i < sBox.memberCount; i++) {
        if (sBox.members[i].joined && !onCard(ids, sBox.members[i].key)) {
            m = &sBox.members[i];
            places++;
        }
    }
    if (m == NULL) {
        return NULL;
    }
    if (places > 1 && (m = add(key)) == NULL) {
        return NULL;
    }
    snprintf(m->key, KEY_MAX, "%s", key);
    m->joined = 1;
    sBox.dirty = 1;
    printf("[sharedstorage] this file shared under an earlier id: its place again, nothing brought in twice\n");
    return m;
}

/* the list m's save has as it is saved here, and the revision that save says; 1 when that is news */
static int lastKeep(Member* m, const s16* ids, int n, unsigned rev) {
    if (m->lastCount == n && m->lastRev == rev && memcmp(m->last, ids, (size_t)n * sizeof(s16)) == 0) {
        return 0;
    }
    memcpy(m->last, ids, (size_t)n * sizeof(s16));
    m->lastCount = n;
    m->lastRev = rev;
    return 1;
}

/* how many of each item to put in the box (below 0: to take out); more than fit are put aside for m */
static void leftToBox(int* left, Member* m) {
    int i, k, in = 0, out = 0;
    for (i = 1; i < 0x200; i++) {
        for (; left[i] < 0; left[i]++) {
            for (k = 0; k < sBox.boxCount && sBox.box[k] != i; k++) {
            }
            if (k < sBox.boxCount) {
                memmove(&sBox.box[k], &sBox.box[k + 1], (size_t)(sBox.boxCount - k - 1) * sizeof(s16));
                sBox.boxCount--;
                out++;
            }
        }
    }
    for (i = 1; i < 0x200; i++) {
        for (; left[i] > 0 && sBox.boxCount < BOX_MAX; left[i]--) {
            sBox.box[sBox.boxCount++] = (s16)i;
            in++;
        }
        for (; left[i] > 0 && m != NULL && m->asideCount < ASIDE_MAX; left[i]--) {
            m->aside[m->asideCount++] = (s16)i;
            in++;
        }
    }
    if (in + out > 0) {
        sBox.dirty = 1;
        printf("[sharedstorage] changed while not attached: %d in, %d out; %d shared\n", in, out, sBox.boxCount);
    }
}

/* what the file changed since from (count of them, -1: not known), made on the box: put in, taken out */
static void changesToBox(Member* m, const s16* own, int n, const s16* from, int count) {
    int left[0x200] = {0};
    int i;
    if (count < 0) {
        return;
    }
    for (i = 0; i < n; i++) {
        left[own[i] & 0x1FF]++;
    }
    for (i = 0; i < count; i++) {
        left[from[i] & 0x1FF]--;
    }
    leftToBox(left, m);
}

/* m's save shares the box, and its place there is gone or never came to the box's file */
static void rejoin(Member* m) {
    int i;
    for (i = 0; !m->joined && i < m->keptCount && m->asideCount < ASIDE_MAX; i++) {
        m->aside[m->asideCount++] = m->kept[i]; /* (its joining, never saved: Continue) */
    }
    m->joined = 1;
}

#ifdef TTYD_BACKEND_AURORA
typedef struct OnCard { /* a file's save as the card (or Save files) has it */
    int there;
    char key[KEY_MAX];
    unsigned box, rev;
    int saves;
    long long at;
    s16 ids[BOX_MAX];
    int count;
} OnCard;

/* the save of the card's file slot, or (slot -1) the one kept in Save files under that id */
static void cardRead(int slot, const char* id, OnCard* c) {
    static uint8_t image[PORT_CARD_SLOT_SIZE];
    static PortSaveInfo info;
    static uint32_t flags[PORT_GSWF_SHARED_BOX_LAST / 32 + 1];
    int f;
    memset(c, 0, sizeof(*c));
    if ((slot >= 0 ? portSaveCardImage(slot, image) : portSaveKeptImage(id, image)) != 1 ||
        !portSaveImageInfo(image, &info) ||
        !portSaveImageFlags(image, flags, PORT_GSWF_SHARED_BOX_LAST / 32 + 1) ||
        (c->count = portSaveImageStored(image, c->ids, BOX_MAX)) < 0) {
        return;
    }
    c->there = 1;
    c->saves = info.saveCount;
    c->at = info.saveTime;
    for (f = PORT_GSWF_SHARED_BOX_FIRST; f <= PORT_GSWF_SHARED_BOX_LAST; f++) {
        const unsigned v = (flags[f / 32] >> (f % 32)) & 1u;
        const int bit = f - PORT_GSWF_SHARED_BOX_FIRST;
        *(bit < BOX_BITS ? &c->box : &c->rev) |= v << (bit < BOX_BITS ? bit : bit - BOX_BITS);
    }
    if (portCardBlockId(portCardImageExtra(image), c->key, KEY_MAX) == 0) {
        snprintf(c->key, KEY_MAX, "slot%d", slot + 1);
    }
}

/* the save c is from before the one that d is of */
static int isBefore(const OnCard* c, const Did* d) {
    return c->saves < d->saves || (c->saves == d->saves && c->at < d->at);
}

/* A change whose save the card hasn't, undone: that file's bag is as it was before it. As it was last saved here it is
   the save c now; one that joined with that save hasn't, and joins again as it is played. Or made again: c is that
   very save (written to Save files before the card, whose own write failed). A revision of its own; box 0: the box's
   list knows of it already */
static void didAgain(Did* d, const OnCard* c, int again, int box) {
    int left[0x200] = {0};
    Member* m = find(d->key);
    int i;
    for (i = 0; box && i < d->count; i++) {
        left[abs(d->items[i]) & 0x1FF] += (d->items[i] < 0) == !again ? 1 : -1;
    }
    if (again && (m != NULL || (m = add(d->key)) != NULL)) {
        rejoin(m);
    } else if (d->joined && m != NULL) {
        memcpy(m->kept, m->aside, sizeof(m->kept));
        m->keptCount = m->asideCount;
        m->asideCount = 0;
        m->joined = 0;
        m->lastCount = -1;
        if (m->keptCount == 0) {
            drop(m);
        }
        m = NULL;
    }
    leftToBox(left, m);
    if (m != NULL && c->box == sBox.id) {
        lastKeep(m, c->ids, c->count, c->rev);
    }
    if (m != NULL) {
        snprintf(m->key, KEY_MAX, "%s", c->key); /* (that save was the one that gave it its id) */
    }
    d->slot = again ? DID_SEEN : DID_UNDONE;
    if (box) {
        char key[KEY_MAX];
        printf("[sharedstorage] %s's save %d %s: what it changed in the shared storage %s\n", d->key, d->saves,
               again ? "is there after all" : "never came to the card", again ? "is made again" : "is undone");
        snprintf(key, sizeof(key), "%s", d->key);
        sBox.rev++;
        didNow(key, DID_SEEN, 0, 0, 0);
        wasNow();
    }
}
#endif

/* The box's file, just read, against the card: the two are written one after the other, and either may have failed */
static void settle(void) {
#ifdef TTYD_BACKEND_AURORA
    static OnCard kept; /* (a file that isn't on the card any more: as Save files has it) */
    OnCard card[4];
    int known[4] = {0}; /* (that file's newest change that came to the card was seen: those before it did too) */
    const OnCard* newest = NULL;
    int i, k, changed = 0;
    if (sBox.id == 0) {
        return;
    }
    for (k = 0; k < 4; k++) {
        cardRead(k, "", &card[k]);
        if (card[k].there && card[k].box == sBox.id && card[k].rev != REV_LEFT &&
            card[k].rev > (newest != NULL ? newest->rev : sBox.rev)) {
            newest = &card[k];
        }
    }
    if (newest != NULL) {
        /* (it went on from the box's newest, and that never came to the box's file: as if it had. What was undone before
           it was, isn't in its list) */
        Member* m = find(newest->key);
        printf("[sharedstorage] file %d's save has revision %u, the shared storage's file %u: its %d items are it\n",
               (int)(newest - card) + 1, newest->rev, sBox.rev, newest->count);
        wasNow();
        memcpy(sBox.box, newest->ids, sizeof(sBox.box));
        sBox.boxCount = newest->count;
        sBox.rev = newest->rev;
        if ((m != NULL || (m = add(newest->key)) != NULL)) {
            rejoin(m);
            m->keptCount = 0;
            lastKeep(m, newest->ids, newest->count, newest->rev);
        }
        didNow(newest->key, (int)(newest - card), newest->at, newest->saves, 0);
        changed = 1;
    }
    for (i = sBox.didCount - 1; i >= 0; i--) {
        Did* d = &sBox.did[i];
        const int full = sBox.didCount == DID_MAX;
        const OnCard* c;
        int of = -1;
        for (k = 0; k < 4; k++) {
            if (card[k].there && strcmp(card[k].key, d->key) == 0 && (of < 0 || card[k].saves > card[of].saves)) {
                of = k;
            }
        }
        if (of < 0 && d->slot >= 0 && d->slot < 4 && card[d->slot].there && card[d->slot].saves == d->saves - 1 &&
            strncmp(card[d->slot].key, "slot", 4) == 0) {
            of = d->slot; /* (its first save here, which gave it an id) */
        }
        if (d->saves == 0 || d->slot == DID_SEEN) {
            if (of >= 0 && d->slot == DID_SEEN) {
                known[of] = 1; /* (an earlier state of the file put back later is that: wentBack) */
            }
            continue;
        }
        c = &card[of < 0 ? 0 : of];
        if (of < 0) {
            c = &kept;
            cardRead(-1, d->key, &kept);
            if (!kept.there) {
                continue;
            }
        }
        if (d->slot == DID_UNDONE) {
            if (c->saves == d->saves && c->at == d->at) {
                didAgain(d, c, 1, 1);
                i -= full; /* (its own revision took the oldest's place) */
                changed = 1;
            }
        } else if ((of >= 0 && known[of]) || !isBefore(c, d)) {
            if (of >= 0) {
                known[of] = 1;
            }
            d->slot = DID_SEEN;
            sSeen = 1;
        } else {
            didAgain(d, c, 0, newest == NULL);
            i -= full && newest == NULL;
            changed = 1;
        }
    }
    if (changed) {
        fflush(stdout);
        diskIs(0); /* (not the doing of the file played now) */
        boxWrite();
        sBox.dirty = 0;
    }
#endif
}

void portSharedStorageCardChanging(void) {
    if (sAttached >= 0 || portReplayActive() || portReplayApart()) {
        return;
    }
    sBox.read = 0;
    boxRead();
    if (sSeen) {
        boxWrite();
    }
    sBox.read = 0;
}

/* The save loaded is an earlier state of the file: what the file changed in the box after its revision undone, and what
   that state had changed since then itself made. 0: not known (an older release wrote the box since, too long ago), or
   a play that isn't the slot's own file (a save warp's: the file itself has those things) */
static int wentBack(Member* m, const s16* own, int n) {
    const unsigned rev = markRev();
    int left[0x200] = {0};
    int i, k;
    if (markBox() != sBox.id || rev >= sBox.rev || !portFileOwn() || sBox.didCount == 0 || sBox.did[0].rev > rev + 1) {
        return 0;
    }
    for (i = 0; i < n; i++) {
        left[own[i] & 0x1FF]++;
    }
    for (i = 0; i < sBox.boxCount; i++) {
        left[sBox.box[i] & 0x1FF]--;
    }
    for (i = 0; i < sBox.didCount; i++) { /* (the box as it was at that revision: now, without what all did since) */
        const Did* d = &sBox.did[i];
        const int others = strcmp(d->key, sKey) != 0;
        for (k = 0; d->rev > rev && others && k < d->count; k++) {
            left[abs(d->items[k]) & 0x1FF] += d->items[k] > 0 ? 1 : -1;
        }
    }
    leftToBox(left, m);
    return 1;
}

/* A file whose list isn't the box's newest: what it changed, made on the box. Its save here is what it is compared
   with when the save it was loaded from came after that one: the same mark (changed where nothing is shared), or
   another device's box, whose changes are taken once (an older save put back from Save files has them in the box
   already, and would take out what was stored since). Else, what changed since it was loaded */
static void changesSince(Member* m, const s16* own, int n) {
    const unsigned box = markBox(), rev = markRev();
    s16 last[BOX_MAX];
    int n0;
    if (m != NULL && m->lastCount >= 0 && box == sBox.id && rev == m->lastRev) {
        changesToBox(m, own, n, m->last, m->lastCount);
    } else if (wentBack(m, own, n)) {
        /* (done) */
    } else if (m != NULL && m->lastCount >= 0 && box != 0 && box != sBox.id) {
        if (box != m->awayBox || (rev != m->awayRev && (m->awayRev == REV_LEFT || rev > m->awayRev))) {
            changesToBox(m, own, n, m->last, m->lastCount);
            m->awayBox = box;
            m->awayRev = rev;
            sBox.dirty = 1;
        }
    } else if (m != NULL && m->lastCount < 0 && box != sBox.id &&
               (box != 0 || n != sBox.boxCount || memcmp(own, sBox.box, (size_t)n * sizeof(s16)) != 0) &&
               (n0 = savedHere(m->key, last)) >= 0) {
        /* (an older release wrote the box since, and left last.<key> out. No mark and the box's very list: saved here,
           not kept in Save files) */
        changesToBox(m, own, n, last, n0);
    } else {
        changesToBox(m, own, n, sLoaded, sLoadedCount);
    }
}

/* the box's list is this one from now on; 1 when it wasn't */
static int boxFrom(const s16* ids, int n) {
    if (n == sBox.boxCount && memcmp(ids, sBox.box, (size_t)n * sizeof(s16)) == 0) {
        return 0;
    }
    memcpy(sBox.box, ids, (size_t)n * sizeof(s16));
    sBox.boxCount = n;
    sBox.dirty = 1;
    return 1;
}

/* a file with no place in the box under its id may have one under an earlier id (earlierId) */
static int maybeEarlier(void) {
    return markBox() == 0 || (sBox.older && markBox() != sBox.id && markRev() != REV_LEFT);
}

/* the copy loaded into slot (keyOf) gets a place of its own: in the box or not as its file is, that one's list as last
   saved, nothing aside */
static void copyPlace(int slot, const s16* own, int n) {
    char of[KEY_MAX];
    const Member* file;
    Member* m;
    idOf(slot, of);
    file = strncmp(of, "slot", 4) == 0 ? NULL : find(of); /* (with no id it says nothing of whose it is) */
    if (file == NULL && !sNewGame && strncmp(of, "slot", 4) != 0 && maybeEarlier()) {
        file = earlierId(own, n, of);
    }
    if ((m = find(sKey)) == NULL && (file == NULL || (m = add(sKey)) == NULL)) {
        return;
    }
    m->joined = 0; /* (what its joining puts aside stays: Continue of such a play) */
    m->asideCount = 0;
    if (sWarped) {
        sWarped = 0;
        m->keptCount = 0; /* (an earlier copy's, never saved. Once: from here on it is this one's) */
    }
    m->lastCount = -1;
    if (file != NULL) {
        m->joined = file->joined;
        memcpy(m->last, file->last, sizeof(m->last));
        m->lastCount = file->lastCount;
        m->lastRev = file->lastRev;
        m->awayBox = file->awayBox;
        m->awayRev = file->awayRev;
    }
}

/* the file in slot attached: joining or taking the box (sharing), or leaving it (not) */
static void attach(int slot, int on) {
    s16 own[BOX_MAX];
    const int n = stored(own);
    unsigned rev;
    int ours, left;
    Member* m;
    boxRead();
    if (sBox.id == 0) {
        boxNumber();
    }
    keyOf(slot, sKey);
    if (strcmp(sKey, "copy") == 0 && sAttached != slot) {
        copyPlace(slot, own, n);
    }
    m = find(sKey);
    if (sNewGame && m != NULL && m->joined && markBox() == sBox.id && strncmp(sKey, "slot", 4) != 0) {
        sNewGame = 0; /* (saved before its story began, and in this box by its own id: it shares already) */
    }
    rev = markRev();
    left = markBox() == sBox.id && rev == REV_LEFT;
    ours = markBox() == sBox.id && !left && !sNewGame;
    if (m != NULL && sNewGame) {
        /* a new game in a slot whose file had no id: that place was the earlier file's, gone with it */
        printf("[sharedstorage] file %d is a new game: the place of the slot's file before (%d items aside) dropped\n",
               slot + 1, m->asideCount);
        drop(m);
        m = NULL;
        sBox.dirty = 1;
    }
    if (left && m != NULL && m->joined) {
        /* it left the box and wasn't saved to the card since (Continue): what it was given back it has */
        const int back = m->asideCount < BOX_MAX ? m->asideCount : BOX_MAX;
        memmove(m->aside, m->aside + back, (size_t)(m->asideCount - back) * sizeof(s16));
        m->asideCount -= back;
        m->joined = 0;
        sBox.dirty = 1;
        if (m->asideCount == 0) {
            drop(m);
            m = NULL;
        }
    }
    if (m == NULL && !sNewGame && maybeEarlier()) {
        m = earlierId(own, n, sKey);
    }
    sNewGame = 0;
    sAttached = slot;
    sAttachedOn = on;
    sSharing = 0;
    sJoined = 0;
    if (on) {
        if (ours) {
            if (m == NULL) {
                m = add(sKey); /* (no room: it shares all the same, its mark says so) */
            }
            if (m != NULL && !m->joined) {
                rejoin(m);
                sBox.dirty = 1;
            }
            if (rev >= sBox.rev) {
                if (boxFrom(own, n)) {
                    printf("[sharedstorage] file %d went on from the newest: its %d items are the shared storage\n",
                           slot + 1, n);
                }
            } else {
                changesSince(m, own, n);
            }
            printf("[sharedstorage] file %d takes the shared storage: %d items\n", slot + 1, sBox.boxCount);
        } else if (m == NULL || !m->joined) {
            int i, in = 0, aside = 0;
            if (m == NULL && (m = add(sKey)) == NULL) {
                printf("[sharedstorage] file %d can't join: %d save files share already\n", slot + 1, MEMBERS_MAX);
                fflush(stdout);
                return; /* (its own storage, as with the setting off) */
            }
            if (sBox.boxCount + n > BOX_MAX) {
                m->keptCount = sBox.boxCount + n - BOX_MAX;
                memcpy(m->kept, &own[n - m->keptCount], (size_t)m->keptCount * sizeof(s16));
                boxWrite(); /* (the box otherwise as it was read) */
            }
            for (i = 0; i < n; i++) {
                if (sBox.boxCount < BOX_MAX) {
                    sBox.box[sBox.boxCount++] = own[i];
                    in++;
                } else if (m->asideCount < ASIDE_MAX) {
                    m->aside[m->asideCount++] = own[i];
                    aside++;
                }
            }
            m->joined = 1;
            sJoined = 1;
            sBox.dirty = 1;
            printf("[sharedstorage] file %d joined: %d items in, %d put aside; %d shared (saved with the file)\n",
                   slot + 1, in, aside, sBox.boxCount);
        } else {
            changesSince(m, own, n);
            printf("[sharedstorage] file %d takes the shared storage: %d items\n", slot + 1, sBox.boxCount);
        }
        putStored(sBox.box, sBox.boxCount);
        mark(sBox.id, sBox.rev);
        sSharing = 1;
    } else if (ours || (m != NULL && m->joined)) {
        static const Member none; /* (a copy of a file that shares, or one whose id changed: nothing aside) */
        const int back = m == NULL ? 0 : m->asideCount < BOX_MAX ? m->asideCount : BOX_MAX;
        if (ours && rev >= sBox.rev) {
            boxFrom(own, n); /* (what it stored since stays shared with the rest) */
        } else {
            changesSince(m, own, n);
        }
        putStored(m != NULL ? m->aside : none.aside, back);
        if (m != NULL) {
            memmove(m->aside, m->aside + back, (size_t)(m->asideCount - back) * sizeof(s16));
            m->asideCount -= back;
            m->joined = 0;
            m->lastCount = -1;
            if (m->asideCount == 0) {
                drop(m);
            }
        }
        sBox.dirty = 1;
        mark(sBox.id, REV_LEFT);
        printf("[sharedstorage] file %d leaves the shared storage: %d of its own items back, %d stay shared "
               "(saved with the file)\n",
               slot + 1, back, sBox.boxCount);
    }
    sLoadedCount = -1;
    fflush(stdout);
}

/* the storage changed (stored, taken out): the box is the storage as it is now */
static void follow(void) {
    const PouchData* pouch = pouchGetPtr();
    if (sSharing) {
        mark(sBox.id, sBox.rev); /* (a chapter replay's end puts the file's flags back as they were) */
    }
    if (sSharing && pouch != NULL && memcmp(sSnap, pouch->storedItems, sizeof(sSnap)) != 0) {
        memcpy(sSnap, pouch->storedItems, sizeof(sSnap));
        sBox.boxCount = stored(sBox.box);
        sBox.dirty = 1;
        printf("[sharedstorage] %d items shared (saved with the file)\n", sBox.boxCount);
        fflush(stdout);
    }
}

/* what wasn't saved dropped: the box read again from its file, the next file played attached again */
static void forget(void) {
    sAttached = -1;
    sSharing = 0;
    sBox.read = 0;
    sBox.dirty = 0;
    sBox.bumped = 0;
    sLoadedCount = -1;
}

void portSharedStorageFileLoaded(void) {
    int own = 1;
    forget();
    sWarped = portWarpLoading(&own) != NULL && !own;
    sNewGame = gp != NULL && swStoryPeek() == 0;
    if (gp != NULL && pouchGetPtr() != NULL) {
        sLoadedCount = stored(sLoaded);
    }
}

void portSharedStorageFrame(void) {
    const s32 seq = seqGetSeq();
    char key[KEY_MAX];
    const Member* m;
    int on;
    if (gp == NULL || (seq != SEQ_GAME && seq != SEQ_BATTLE && seq != SEQ_MAP_CHANGE) || !portFileInPlay()) {
        forget(); /* (the title, the file select, a Game Over: nothing more of this file's is saved) */
        return;
    }
    if (seq != SEQ_GAME || pouchGetPtr() == NULL) {
        return;
    }
    if (portReplayActive() || portReplayApart() || portStateSyncCopyHeld()) {
        return; /* (replays, and a co-op guest in the host's world: not this player's storage) */
    }
    if (portStateSyncOn()) {
        /* online, the player's own file: what it already shares goes on being shared (it was the save's alone, and the
           next load took the box from before the session over it). No file joins, takes the box or leaves it
           meanwhile: its storage changing all at once would be the others' too */
        if (sAttached == gp->saveSlot) {
            follow();
        }
        return;
    }
    on = *setting() != 0 && portLabOn("shared_storage");
    if (sAttached != gp->saveSlot || sAttachedOn != on) {
        boxRead();
        if (!sBox.read) {
            return; /* (the box is there and can't be read now: attached once it can be) */
        }
        idOf(gp->saveSlot, key);
        m = find(key);
        if (!on && (m == NULL || !m->joined) &&
            (sBox.id == 0 || markBox() != sBox.id || markRev() == REV_LEFT)) {
            sAttached = gp->saveSlot; /* (not sharing, never shared: nothing to do) */
            sAttachedOn = 0;
            sSharing = 0;
            sNewGame = 0;
            keyOf(gp->saveSlot, sKey);
            return;
        }
        attach(gp->saveSlot, on);
        return;
    }
    follow();
}

/* Online, the file loaded there and not attached: its changes made on the box as it saves. Its save keeps the older
   revision it has, so the next load offline takes the box, which has them */
static void unattachedSave(int slot, int write, long long at, int saves) {
    s16 own[BOX_MAX];
    char key[KEY_MAX];
    int n;
    Member* m;
    if (!portStateSyncOn() || slot != gp->saveSlot || sLoadedCount < 0 || !*setting() || !portLabOn("shared_storage")) {
        return;
    }
    boxRead();
    if (!sBox.read) {
        return;
    }
    keyOf(slot, key);
    m = find(key);
    if (sBox.id == 0 || markBox() != sBox.id || markRev() == REV_LEFT || m == NULL || !m->joined) {
        return;
    }
    if (!write) {
        if (markRev() >= sBox.rev) {
            mark(sBox.id, sBox.rev > 0 ? sBox.rev - 1 : 0);
        }
        return;
    }
    n = stored(own);
    changesToBox(m, own, n, sLoaded, sLoadedCount);
    memcpy(sLoaded, own, sizeof(sLoaded));
    sLoadedCount = n;
    n = lastKeep(m, own, n, markRev()); /* (its changes are in the box: not to be made again at its next load) */
    if (sBox.dirty || n) {
        if (sBox.dirty) {
            sBox.rev++;
            didNow(key, slot, at, saves, 0);
        }
        boxWrite();
        sBox.dirty = 0;
    }
}

void portSharedStorageCardSaving(int slot) {
    if (gp == NULL || pouchGetPtr() == NULL || portReplayActive() || portReplayApart() || portStateSyncCopyHeld()) {
        return;
    }
    if (sAttached != slot) {
        unattachedSave(slot, 0, 0, 0);
        return;
    }
    if (!sBox.read) {
        return;
    }
    follow(); /* (a change this very frame) */
    if (sBox.dirty && !sBox.bumped && sBox.id != 0) {
        sBox.rev++;
        sBox.bumped = 1;
        if (sSharing) {
            mark(sBox.id, sBox.rev);
        }
    }
}

void portSharedStorageCardWrite(int slot, long long saveSeconds, int saveCount) {
    char key[KEY_MAX];
    Member* m;
    if (gp == NULL || portReplayActive() || portReplayApart() || portStateSyncCopyHeld()) {
        return;
    }
    if (sAttached != slot) {
        unattachedSave(slot, 1, saveSeconds, saveCount);
        return;
    }
    if (!sBox.read) {
        return;
    }
    keyOf(slot, key);
    if (strcmp(key, sKey) != 0) {
        /* a first save gave the file its id (a copy: one of its own): its place in the box goes with it */
        if ((m = find(sKey)) != NULL && find(key) == NULL) {
            snprintf(m->key, KEY_MAX, "%s", key);
            sBox.dirty = 1;
        }
        for (int i = 0; i < sBox.didCount; i++) {
            if (strcmp(sBox.did[i].key, sKey) == 0) {
                snprintf(sBox.did[i].key, KEY_MAX, "%s", key);
            }
        }
        snprintf(sKey, KEY_MAX, "%s", key);
    }
    m = sSharing ? find(sKey) : NULL;
    if (m != NULL && lastKeep(m, sBox.box, sBox.boxCount, markRev()) && !sBox.dirty) {
        boxWrite(); /* (the shared list as it was: no new revision) */
    }
    if (sBox.dirty) {
        if (m != NULL) {
            m->keptCount = 0; /* (saved now) */
        }
        if (!sBox.bumped && sBox.id != 0) {
            sBox.rev++;
        }
        didNow(sKey, slot, saveSeconds, saveCount, sJoined);
        boxWrite();
        sBox.dirty = 0;
        sBox.bumped = 0;
        sJoined = 0;
        printf("[sharedstorage] file %d saved: the shared storage written, %d items\n", slot + 1, sBox.boxCount);
        fflush(stdout);
    }
}

/* --- save states --- */

/* What each file has done to the box's file in this run of the program: a state put back undoes the play since, the
 * file's own part of it, never another file's. all: every change seen in it; did: those this file's saves made. */
#define IDS 0x200
#define WRITERS 64 /* (as many files as port/play_mark.h tells apart; a state of one more is refused there) */
typedef struct Writer {
    unsigned file, used; /* (file 0: free) */
    s16 did[IDS];
} Writer;
static struct {
    s16 list[BOX_MAX]; /* the list the box's file has */
    int count;
    int known;
    s16 all[IDS];
    unsigned writes;
    Writer by[WRITERS];
} sDisk;
_Static_assert(sizeof(((PortSharedStorageState*)0)->box) == BOX_MAX * sizeof(s16) &&
                   sizeof(((PortSharedStorageState*)0)->loaded) == BOX_MAX * sizeof(s16) &&
                   sizeof(((PortSharedStorageState*)0)->aside) == ASIDE_MAX * sizeof(s16) &&
                   sizeof(((PortSharedStorageState*)0)->others) == IDS * sizeof(s16),
               "a state's part of the shared storage");

static Writer* writer(unsigned file, int make) {
    Writer* oldest = &sDisk.by[0];
    int i;
    for (i = 0; i < WRITERS; i++) {
        if (sDisk.by[i].file == file) {
            return &sDisk.by[i];
        }
        if (sDisk.by[i].used < oldest->used) {
            oldest = &sDisk.by[i];
        }
    }
    if (!make) {
        return NULL;
    }
    memset(oldest, 0, sizeof(*oldest));
    oldest->file = file;
    return oldest;
}

/* the box's file has this list now (or is owed it: boxOwed): read, or written by the file played */
static void diskIs(int written) {
    s16 by[IDS] = {0};
    int i, differs = 0;
    for (i = 0; i < sBox.boxCount; i++) {
        by[sBox.box[i] & (IDS - 1)]++;
    }
    for (i = 0; i < sDisk.count; i++) {
        by[sDisk.list[i] & (IDS - 1)]--;
    }
    for (i = 0; i < IDS; i++) {
        differs |= by[i];
    }
    if (sDisk.known && differs) {
        Writer* w = written ? writer(portFilePlayNumber(), 1) : NULL;
        for (i = 0; i < IDS; i++) {
            sDisk.all[i] = (s16)(sDisk.all[i] + by[i]);
            if (w != NULL) {
                w->did[i] = (s16)(w->did[i] + by[i]);
            }
        }
        if (w != NULL) {
            w->used = ++sDisk.writes;
        }
    }
    memcpy(sDisk.list, sBox.box, sizeof(sDisk.list));
    sDisk.count = sBox.boxCount;
    sDisk.known = 1;
}

static void othersDid(unsigned file, s16* out) {
    const Writer* w = writer(file, 0);
    int i;
    for (i = 0; i < IDS; i++) {
        out[i] = (s16)(sDisk.all[i] - (w != NULL ? w->did[i] : 0));
    }
}

/* (the pouch in the game is that of the file played) */
static int stateOfFile(void) {
    return gp != NULL && pouchGetPtr() != NULL && portFileInPlay() && !portReplayActive() && !portStateSyncCopyHeld();
}

void portSharedStorageStateTake(PortSharedStorageState* s, unsigned file) {
    char key[KEY_MAX];
    const Member* m;
    memset(s, 0, sizeof(*s));
    if (!stateOfFile()) {
        return;
    }
    boxRead();
    if (!sBox.read) {
        return;
    }
    s->known = 1;
    s->sharing = (signed char)(sSharing && sAttached == gp->saveSlot);
    if (s->sharing) {
        s->boxCount = stored(s->box); /* (with a change of this very frame) */
        snprintf(key, sizeof(key), "%s", sKey);
    } else {
        memcpy(s->box, sBox.box, sizeof(s->box));
        s->boxCount = sBox.boxCount;
        keyOf(gp->saveSlot, key);
    }
    if ((m = find(key)) != NULL) {
        s->joined = (signed char)(m->joined != 0);
        memcpy(s->aside, m->aside, sizeof(s->aside));
        s->asideCount = m->asideCount;
    }
    memcpy(s->loaded, sLoaded, sizeof(s->loaded));
    s->loadedCount = sLoadedCount;
    s->newGame = (signed char)sNewGame;
    othersDid(file, s->others);
}

void portSharedStorageStatePut(const PortSharedStorageState* s, unsigned file) {
    s16 list[BOX_MAX], now[IDS], aside[ASIDE_MAX];
    int n, i, k, in = 0, out = 0, asideCount;
    char key[KEY_MAX];
    Member* m;
    if (!stateOfFile()) {
        return;
    }
    if (!s->known) {
        portSharedStorageFileLoaded(); /* (from before its box could be read: as a save of it is loaded) */
        return;
    }
    forget(); /* (what the file did and hasn't saved is undone too) */
    boxRead();
    if (!sBox.read) {
        return;
    }
    /* the state's list, with what the others did since. What there is no room for goes beside the file's own; an item
       they took out that this file stored after the state is in both their hands now, as a state can always bring back
       what was given away */
    if (s->sharing) {
        n = stored(list);
    } else {
        memcpy(list, s->box, sizeof(list));
        n = s->boxCount;
    }
    memcpy(aside, s->aside, sizeof(aside));
    asideCount = s->asideCount;
    othersDid(file, now);
    for (i = 1; i < IDS; i++) {
        for (k = now[i] - s->others[i]; k < 0; k++) {
            int at;
            for (at = 0; at < n && list[at] != i; at++) {
            }
            if (at < n) {
                memmove(&list[at], &list[at + 1], (size_t)(n - at - 1) * sizeof(s16));
                n--;
                out++;
            }
        }
    }
    for (i = 1; i < IDS; i++) {
        for (k = now[i] - s->others[i]; k > 0; k--) {
            if (n < BOX_MAX) {
                list[n++] = (s16)i;
            } else if (asideCount < ASIDE_MAX) {
                aside[asideCount++] = (s16)i;
            }
            in++;
        }
    }
    keyOf(gp->saveSlot, key);
    m = find(key);
    if (m == NULL && (s->joined || asideCount > 0)) {
        m = add(key); /* (no room: it shares all the same, its mark says so) */
        sBox.dirty = 1;
    }
    if (m != NULL) {
        if (m->joined != s->joined || m->asideCount != asideCount ||
            memcmp(m->aside, aside, (size_t)asideCount * sizeof(s16)) != 0) {
            m->joined = s->joined;
            memcpy(m->aside, aside, sizeof(aside));
            m->asideCount = asideCount;
            sBox.dirty = 1;
        }
        if (!m->joined && m->asideCount == 0) {
            drop(m);
            sBox.dirty = 1;
        }
    }
    boxFrom(list, n);
    if (s->sharing) {
        if (sBox.id == 0) {
            boxNumber(); /* (the box's file gone meanwhile) */
        }
        sAttached = gp->saveSlot;
        sAttachedOn = 1;
        sSharing = 1;
        snprintf(sKey, KEY_MAX, "%s", key);
        putStored(sBox.box, sBox.boxCount);
        mark(sBox.id, sBox.rev);
    } else { /* (attached as after a load, the next frame) */
        sNewGame = s->newGame;
        memcpy(sLoaded, s->loaded, sizeof(sLoaded));
        sLoadedCount = s->loadedCount;
    }
    if (in + out > 0) {
        printf("[sharedstorage] a state of file %d: what other files did since stays: %d in, %d out; %d shared\n",
               gp->saveSlot + 1, in, out, sBox.boxCount);
        fflush(stdout);
    }
}
