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
 *
 * (A file from before these keys has "joined=<mask>" and "aside<N>=" by slot: read as the files in those
 * slots now.) The save's own storage is the box as it was when the file last saved.
 *
 * The save says so itself (0.7.1, PORT_GSWF_SHARED_BOX): the number of the box its stored items are the list of,
 * and that box's revision. So, a file loaded whose save has this box's number:
 *  - with the box's newest revision: its list is that one with what this file changed since (Continue after a
 *    change that wasn't saved, a session online, play on a device without this box): the box takes it;
 *  - with an older one: another file changed the box since, and the box's list is taken;
 *  - with another box's number, the file in this box too: it was played on a device with a box of its own. What
 *    changed there since its last save here (last.<key>) is made on this box, once;
 *  - whether or not its id is a member: a copy of a file that shares, or one whose id changed (each autosave gave
 *    a file a new one before 0.7.1), never brings the box's own items in again. */
#include "port/file_in_play.h"
#include "port/shared_storage.h"
#include "port/cardsave_pc.h"
#include "port/labs.h"
#include "port/file_pc.h"
#include "port/save_files.h"
#include "port/save_words.h"
#include "port/file_write.h"
#include "port/practice.h"
#include "port/replay.h"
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

static struct {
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
} sBox;

static int sAttached = -1;   /* the slot attached (-1: none since the last load) */
static int sAttachedOn;      /* whether the setting was on as it was attached */
static int sSharing;         /* the file attached uses the box as its storage */
static char sKey[KEY_MAX];   /* the file attached's key in the box */
static int sNewGame;         /* the file loaded is a new game */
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

/* the file in slot's key: its save's id, or slot<N> while it has none */
static void keyOf(int slot, char* out) {
    if (portCardSlotId(slot, out, KEY_MAX) == 0) {
        snprintf(out, KEY_MAX, "slot%d", (slot & 3) + 1);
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
    boxWrite();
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
    memset(&sBox, 0, sizeof(sBox));
    sBox.read = 1;
    boxPath(path, sizeof(path));
    f = portFopen(path, "r");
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
        } else if (strncmp(line, "joined=", 7) == 0) {
            oldJoined = (unsigned)strtoul(line + 7, NULL, 10) & 0xF;
        } else if (strncmp(line, "aside", 5) == 0 && line[5] >= '1' && line[5] <= '4' && line[6] == '=') {
            k = line[5] - '1';
            oldCount[k] = readIds(line + 7, oldAside[k], ASIDE_MAX);
        }
    }
    fclose(f);
    for (k = 0; k < 4; k++) { /* (the slots' places from before the keys: the files in them now) */
        Member* m;
        if (!(oldJoined & (1u << k)) && oldCount[k] == 0) {
            continue;
        }
        keyOf(k, key);
        if ((m = find(key)) == NULL && (m = add(key)) == NULL) {
            continue;
        }
        m->joined |= (oldJoined >> k) & 1;
        memcpy(m->aside, oldAside[k], (size_t)oldCount[k] * sizeof(s16));
        m->asideCount = oldCount[k];
    }
}

static void writeIds(FILE* f, const char* key, const s16* ids, int n) {
    int i;
    fprintf(f, "%s=", key);
    for (i = 0; i < n; i++) {
        fprintf(f, "%s%d", i ? "," : "", ids[i]);
    }
    fprintf(f, "\n");
}

static void boxWrite(void) {
    char path[512], key[48];
    FILE* f;
    int i;
    boxPath(path, sizeof(path));
    f = portFileWriteOpen(path, "w");
    if (f == NULL) {
        return;
    }
    writeIds(f, "box", sBox.box, sBox.boxCount);
    if (sBox.id != 0) {
        fprintf(f, "mark=%u %u\n", sBox.id, sBox.rev);
        if (sBox.older) {
            fprintf(f, "older=1\n");
        }
    }
    for (i = 0; i < sBox.memberCount; i++) {
        if (sBox.members[i].joined) {
            fprintf(f, "member=%s\n", sBox.members[i].key);
        }
    }
    for (i = 0; i < sBox.memberCount; i++) {
        if (sBox.members[i].asideCount > 0) {
            snprintf(key, sizeof(key), "aside.%s", sBox.members[i].key);
            writeIds(f, key, sBox.members[i].aside, sBox.members[i].asideCount);
        }
        if (sBox.members[i].keptCount > 0) {
            snprintf(key, sizeof(key), "kept.%s", sBox.members[i].key);
            writeIds(f, key, sBox.members[i].kept, sBox.members[i].keptCount);
        }
        if (sBox.members[i].joined && sBox.members[i].lastCount >= 0) {
            const Member* m = &sBox.members[i];
            int k;
            fprintf(f, "last.%s=%u %u %u ", m->key, m->lastRev, m->awayBox, m->awayRev);
            for (k = 0; k < m->lastCount; k++) {
                fprintf(f, "%s%d", k ? "," : "", m->last[k]);
            }
            fprintf(f, "\n");
        }
    }
    portFileWriteClose(f, path);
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

/* The place in the box of a file whose id a 0.7.0 autosave changed: a file with an id but no mark and no place of its
   own, whose stored items are the box's, one for one (a file from elsewhere's never are). The place under an id that
   no file on the card has now is its own, with what that id put aside. With more than one (a file kept in Save files
   has one too) it can't be told which: it gets a new one, and they all stay. */
static Member* earlierId(const s16* own, int n, const char* key) {
    Member* m = NULL;
    char ids[4][KEY_MAX];
    int i, places;
    if (n == 0 || n != sBox.boxCount || memcmp(own, sBox.box, (size_t)n * sizeof(s16)) != 0 ||
        strncmp(key, "slot", 4) == 0) {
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

/* what the file changed since from (count of them, -1: not known), made on the box: put in, taken out */
static void changesToBox(const s16* own, int n, const s16* from, int count) {
    int left[0x200] = {0};
    int i, k, in = 0, out = 0;
    if (count < 0) {
        return;
    }
    for (i = 0; i < n; i++) {
        left[own[i] & 0x1FF]++;
    }
    for (i = 0; i < count; i++) {
        left[from[i] & 0x1FF]--;
    }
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
    }
    if (in + out > 0) {
        sBox.dirty = 1;
        printf("[sharedstorage] changed while not attached: %d in, %d out; %d shared\n", in, out, sBox.boxCount);
    }
}

/* A file whose list isn't the box's newest: what it changed, made on the box. Its save here is what it is compared
   with when the save it was loaded from came after that one: the same mark (changed where nothing is shared), or
   another device's box, whose changes are taken once (an older save put back from Save files has them in the box
   already, and would take out what was stored since). Else, what changed since it was loaded */
static void changesSince(Member* m, const s16* own, int n) {
    const unsigned box = markBox(), rev = markRev();
    if (m != NULL && m->lastCount >= 0 && box == sBox.id && rev == m->lastRev) {
        changesToBox(own, n, m->last, m->lastCount);
    } else if (m != NULL && m->lastCount >= 0 && box != 0 && box != sBox.id) {
        if (box != m->awayBox || (rev != m->awayRev && (m->awayRev == REV_LEFT || rev > m->awayRev))) {
            changesToBox(own, n, m->last, m->lastCount);
            m->awayBox = box;
            m->awayRev = rev;
            sBox.dirty = 1;
        }
    } else {
        changesToBox(own, n, sLoaded, sLoadedCount);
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
    if (m == NULL && !sNewGame && (markBox() == 0 || (sBox.older && markBox() != sBox.id && rev != REV_LEFT))) {
        m = earlierId(own, n, sKey);
    }
    sNewGame = 0;
    sAttached = slot;
    sAttachedOn = on;
    sSharing = 0;
    if (on) {
        if (ours) {
            if (m == NULL) {
                m = add(sKey); /* (no room: it shares all the same, its mark says so) */
            }
            if (m != NULL && !m->joined) {
                for (int i = 0; i < m->keptCount && m->asideCount < ASIDE_MAX; i++) {
                    m->aside[m->asideCount++] = m->kept[i]; /* (its joining, never saved: Continue) */
                }
                m->joined = 1;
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
    forget();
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
    if (portReplayActive() || portStateSyncCopyHeld()) {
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
        keyOf(gp->saveSlot, key);
        m = find(key);
        if (!on && (m == NULL || !m->joined) &&
            (sBox.id == 0 || markBox() != sBox.id || markRev() == REV_LEFT)) {
            sAttached = gp->saveSlot; /* (not sharing, never shared: nothing to do) */
            sAttachedOn = 0;
            sSharing = 0;
            sNewGame = 0;
            snprintf(sKey, KEY_MAX, "%s", key);
            return;
        }
        attach(gp->saveSlot, on);
        return;
    }
    follow();
}

/* Online, the file loaded there and not attached: its changes made on the box as it saves. Its save keeps the older
   revision it has, so the next load offline takes the box, which has them */
static void unattachedSave(int slot, int write) {
    s16 own[BOX_MAX];
    char key[KEY_MAX];
    int n;
    Member* m;
    if (!portStateSyncOn() || slot != gp->saveSlot || sLoadedCount < 0 || !*setting() || !portLabOn("shared_storage")) {
        return;
    }
    boxRead();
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
    changesToBox(own, n, sLoaded, sLoadedCount);
    memcpy(sLoaded, own, sizeof(sLoaded));
    sLoadedCount = n;
    n = lastKeep(m, own, n, markRev()); /* (its changes are in the box: not to be made again at its next load) */
    if (sBox.dirty || n) {
        sBox.rev += sBox.dirty != 0;
        boxWrite();
        sBox.dirty = 0;
    }
}

void portSharedStorageCardSaving(int slot) {
    if (gp == NULL || pouchGetPtr() == NULL || portReplayActive() || portStateSyncCopyHeld()) {
        return;
    }
    if (sAttached != slot) {
        unattachedSave(slot, 0);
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

void portSharedStorageCardWrite(int slot) {
    char key[KEY_MAX];
    Member* m;
    if (gp == NULL || portReplayActive() || portStateSyncCopyHeld()) {
        return;
    }
    if (sAttached != slot) {
        unattachedSave(slot, 1);
        return;
    }
    if (!sBox.read) {
        return;
    }
    keyOf(slot, key);
    if (strcmp(key, sKey) != 0) {
        /* a first save gave the file its id: its place in the box goes with it */
        if ((m = find(sKey)) != NULL && find(key) == NULL) {
            snprintf(m->key, KEY_MAX, "%s", key);
            sBox.dirty = 1;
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
        boxWrite();
        sBox.dirty = 0;
        sBox.bumped = 0;
        printf("[sharedstorage] file %d saved: the shared storage written, %d items\n", slot + 1, sBox.boxCount);
        fflush(stdout);
    }
}
