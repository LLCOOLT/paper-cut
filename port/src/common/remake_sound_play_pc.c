/* The remake's sound engine without the sound (remake_sound_play.h). In our own words, what the remake does:
 *
 * - A sound is a voice (one wave, or another sound by name) or a sequence of members, each a call of another sound with
 *   settings of its own. A value the caller's row sets stands in place of the named row's; what it leaves unset is the
 *   named row's.
 * - A sequence draws one member (random, shuffled, in order), starts them all together (each after its own delay), or
 *   one after another. Its own volume and envelope multiply its members', its pitch, delay, pan, filters and sends add
 *   to theirs; a start offset or filter kind it has set stands over theirs; the group is the member's own when it has
 *   one.
 * - Limits: a row refuses a second start too soon after its last, turns one down that follows close, and holds so many
 *   of itself; a group holds so many voices, the least important (then the oldest) making room.
 * - Events: a sound's triggers move the volume or the low-pass of whole groups while it plays or for a set time. Which
 *   groups is written with the groups: the action sets each one names. */
#include "remake_sound_play.h"
#include "port/file_pc.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- The tables ---- */

typedef struct Row {
    uint32_t name, sound; /* (in the names' pool) */
    int32_t block;        /* its values */
    int16_t group, trig;  /* -1 none */
} Row;

typedef struct Top {
    Row row;
    int32_t type, first, count;
} Top;

typedef struct Block {
    float f[RSF_COUNT];
} Block;

#define SETS 4
typedef struct Group {
    uint32_t name, parentName;
    uint32_t setName[SETS];
    int32_t parent, limit;
    float volume, muffle;
    int32_t set[SETS]; /* action sets, -1 none */
} Group;

typedef struct Trigger {
    uint32_t name, actionName;
    int32_t release, action;
    float ms;
} Trigger;

typedef struct Action {
    uint32_t name;
    int32_t on[2]; /* (volume, low-pass) */
    float v[2], ms[2];
} Action;

#define SET_MAX 10
typedef struct NameSet { /* a trigger set or an action set */
    uint32_t name;
    int32_t n;
    uint32_t member[SET_MAX];
    int32_t at[SET_MAX];
} NameSet;

typedef struct ZoneSet {
    uint32_t name;
    int32_t first, count;
} ZoneSet;

/* a growing table */
typedef struct Tab {
    void* p;
    int n, cap;
    size_t size;
} Tab;

enum { T_TOP, T_MEMBER, T_BLOCK, T_GROUP, T_TRIGGER, T_ACTION, T_TRIGSET, T_ACTSET, T_ZONESET, T_ZONE, T_PLACE,
       T_NAMES, T_COUNT };
static Tab sT[T_COUNT] = {{NULL, 0, 0, sizeof(Top)},     {NULL, 0, 0, sizeof(Row)},      {NULL, 0, 0, sizeof(Block)},
                          {NULL, 0, 0, sizeof(Group)},   {NULL, 0, 0, sizeof(Trigger)},  {NULL, 0, 0, sizeof(Action)},
                          {NULL, 0, 0, sizeof(NameSet)}, {NULL, 0, 0, sizeof(NameSet)},  {NULL, 0, 0, sizeof(ZoneSet)},
                          {NULL, 0, 0, sizeof(RspZone)}, {NULL, 0, 0, sizeof(RspPlace)}, {NULL, 0, 0, 1}};
#define TOP ((Top*)sT[T_TOP].p)
#define MEMBER ((Row*)sT[T_MEMBER].p)
#define BLOCK ((Block*)sT[T_BLOCK].p)
#define GROUP ((Group*)sT[T_GROUP].p)
#define TRIGGER ((Trigger*)sT[T_TRIGGER].p)
#define ACTION ((Action*)sT[T_ACTION].p)
#define TRIGSET ((NameSet*)sT[T_TRIGSET].p)
#define ACTSET ((NameSet*)sT[T_ACTSET].p)
#define NAMES ((char*)sT[T_NAMES].p)
#define COUNT(t) (sT[t].n)

static int sReady;

/* (while the tables are made) the names' and the value blocks' hashes, to their places */
typedef struct Hash {
    int32_t* slot; /* place + 1 */
    int cap, n;
} Hash;
static Hash sNameHash, sBlockHash;

/* each sequence's place and last member, in its rows' order (play time only) */
static int16_t* sPos;
static int16_t* sLast;
static uint8_t* sOrder; /* (by member) */
static float* sRun;     /* (a row's running volume while its plays follow close) */

static void* more(int t, int n) {
    Tab* a = &sT[t];
    void* at;
    if (a->n + n > a->cap) {
        const int cap = a->n + n < 256 ? 256 : (a->n + n) * 2;
        void* p = realloc(a->p, (size_t)cap * a->size);
        if (p == NULL) {
            return NULL;
        }
        a->p = p;
        a->cap = cap;
    }
    at = (char*)a->p + (size_t)a->n * a->size;
    memset(at, 0, (size_t)n * a->size);
    a->n += n;
    return at;
}

static uint32_t hashOf(const void* p, size_t n) {
    const unsigned char* b = (const unsigned char*)p;
    uint32_t h = 2166136261u;
    while (n-- > 0) {
        h = (h ^ *b++) * 16777619u;
    }
    return h ^ (h >> 15);
}

/* the slot of what key is (its place + 1), or the free one it goes to; grown at half full */
static int32_t* hashSlot(Hash* h, const void* key, size_t n, int (*same)(int32_t at, const void* key, size_t n),
                         uint32_t (*again)(int32_t at)) {
    uint32_t i;
    if ((h->n + 1) * 2 > h->cap) {
        const int cap = h->cap > 0 ? h->cap * 2 : 1024;
        int32_t* s = (int32_t*)calloc((size_t)cap, sizeof(int32_t));
        int k;
        if (s == NULL) {
            return NULL;
        }
        for (k = 0; k < h->cap; k++) {
            if (h->slot[k] != 0) {
                for (i = again(h->slot[k] - 1) & (uint32_t)(cap - 1); s[i] != 0; i = (i + 1) & (uint32_t)(cap - 1)) {
                }
                s[i] = h->slot[k];
            }
        }
        free(h->slot);
        h->slot = s;
        h->cap = cap;
    }
    for (i = hashOf(key, n) & (uint32_t)(h->cap - 1); h->slot[i] != 0; i = (i + 1) & (uint32_t)(h->cap - 1)) {
        if (same(h->slot[i] - 1, key, n)) {
            break;
        }
    }
    return &h->slot[i];
}

static int sameName(int32_t at, const void* key, size_t n) {
    return strncmp(NAMES + at, (const char*)key, n) == 0 && NAMES[(size_t)at + n] == '\0';
}
static uint32_t nameAgain(int32_t at) {
    return hashOf(NAMES + at, strlen(NAMES + at));
}
static int sameBlock(int32_t at, const void* key, size_t n) {
    return memcmp(&BLOCK[at], key, n) == 0;
}
static uint32_t blockAgain(int32_t at) {
    return hashOf(&BLOCK[at], sizeof(Block));
}

/* a name's place in the pool (0: "") */
static uint32_t intern(const char* s) {
    const size_t n = s != NULL ? strlen(s) : 0;
    int32_t* slot;
    char* at;
    if (COUNT(T_NAMES) == 0 && more(T_NAMES, 1) == NULL) {
        return 0;
    }
    if (n == 0 || (slot = hashSlot(&sNameHash, s, n, sameName, nameAgain)) == NULL) {
        return 0;
    }
    if (*slot == 0) {
        const int place = COUNT(T_NAMES);
        if ((at = (char*)more(T_NAMES, (int)n + 1)) == NULL) {
            return 0;
        }
        memcpy(at, s, n);
        *slot = place + 1;
        sNameHash.n++;
    }
    return (uint32_t)(*slot - 1);
}

static int blockOf(const float f[RSF_COUNT]) {
    Block b;
    int32_t* slot;
    int i;
    for (i = 0; i < RSF_COUNT; i++) {
        b.f[i] = f[i] == 0.f || !(f[i] == f[i]) ? 0.f : f[i]; /* (-0 and NaN: 0) */
    }
    if ((slot = hashSlot(&sBlockHash, &b, sizeof(b), sameBlock, blockAgain)) == NULL) {
        return -1;
    }
    if (*slot == 0) {
        Block* n = (Block*)more(T_BLOCK, 1);
        if (n == NULL) {
            return -1;
        }
        *n = b;
        *slot = COUNT(T_BLOCK);
        sBlockHash.n++;
    }
    return *slot - 1;
}

/* (group and triggers: their names' places until settled: kept beside, by row) */
typedef struct Pending {
    uint32_t group, trig;
} Pending;
static Pending *sTopP, *sMemberP;
static int sTopPCap, sMemberPCap;

static int pend(Pending** list, int* cap, int at, uint32_t group, uint32_t trig) {
    if (at >= *cap) {
        const int n = at < 256 ? 512 : at * 2;
        Pending* p = (Pending*)realloc(*list, (size_t)n * sizeof(Pending));
        if (p == NULL) {
            return 0;
        }
        *list = p;
        *cap = n;
    }
    (*list)[at].group = group;
    (*list)[at].trig = trig;
    return 1;
}

static void pendDone(void) {
    free(sTopP);
    free(sMemberP);
    sTopP = sMemberP = NULL;
    sTopPCap = sMemberPCap = 0;
}

static void hashDone(void) {
    free(sNameHash.slot);
    free(sBlockHash.slot);
    memset(&sNameHash, 0, sizeof(sNameHash));
    memset(&sBlockHash, 0, sizeof(sBlockHash));
}

void rspClear(void) {
    int i;
    sReady = 0;
    rspEventReset();
    for (i = 0; i < T_COUNT; i++) {
        free(sT[i].p);
        sT[i].p = NULL;
        sT[i].n = sT[i].cap = 0;
    }
    hashDone();
    pendDone();
    free(sPos);
    free(sLast);
    free(sOrder);
    free(sRun);
    sPos = sLast = NULL;
    sOrder = NULL;
    sRun = NULL;
}

void rspAddTop(int type, const char* name, const char* sound, const char* group, const char* triggers,
               const float f[RSF_COUNT]) {
    Top* t;
    const uint32_t nm = intern(name), sn = intern(sound), g = intern(group), tr = intern(triggers);
    const int b = blockOf(f);
    if (nm == 0 || b < 0 || !pend(&sTopP, &sTopPCap, COUNT(T_TOP), g, tr) || (t = (Top*)more(T_TOP, 1)) == NULL) {
        return;
    }
    t->row.name = nm;
    t->row.sound = sn;
    t->row.block = b;
    t->row.group = t->row.trig = -1;
    t->type = type;
    t->first = COUNT(T_MEMBER);
}

void rspAddMember(const char* sound, const char* group, const char* triggers, const float f[RSF_COUNT]) {
    Row* r;
    const uint32_t sn = intern(sound), g = intern(group), tr = intern(triggers);
    const int b = blockOf(f);
    if (COUNT(T_TOP) == 0 || TOP[COUNT(T_TOP) - 1].type == RSP_VOICE || sn == 0 || b < 0 ||
        !pend(&sMemberP, &sMemberPCap, COUNT(T_MEMBER), g, tr) || (r = (Row*)more(T_MEMBER, 1)) == NULL) {
        return;
    }
    r->name = r->sound = sn;
    r->block = b;
    r->group = r->trig = -1;
    TOP[COUNT(T_TOP) - 1].count++;
}

void rspAddGroup(const char* name, const char* parent, int limit, float volume, float muffle, const char* sets[4]) {
    Group g;
    Group* at;
    int i;
    memset(&g, 0, sizeof(g));
    g.name = intern(name);
    g.parentName = intern(parent);
    g.limit = limit;
    g.volume = volume;
    g.muffle = muffle;
    for (i = 0; i < SETS; i++) {
        g.setName[i] = intern(sets[i]);
        g.set[i] = -1;
    }
    if (g.name != 0 && (at = (Group*)more(T_GROUP, 1)) != NULL) {
        *at = g;
    }
}

void rspAddTrigger(const char* name, int release, float ms, const char* action) {
    const uint32_t nm = intern(name), ac = intern(action);
    Trigger* t = (Trigger*)more(T_TRIGGER, 1);
    if (t != NULL) {
        t->name = nm;
        t->actionName = ac;
        t->release = release;
        t->ms = ms;
        t->action = -1;
    }
}

void rspAddAction(const char* name, int setVolume, float volume, float volumeMs, int setLow, float low, float lowMs) {
    const uint32_t nm = intern(name);
    Action* a = (Action*)more(T_ACTION, 1);
    if (a != NULL) {
        a->name = nm;
        a->on[0] = setVolume;
        a->v[0] = volume;
        a->ms[0] = volumeMs;
        a->on[1] = setLow;
        a->v[1] = low;
        a->ms[1] = lowMs;
    }
}

static void addSet(int table, const char* name, const char* const* members, int n) {
    NameSet s;
    NameSet* at;
    int i;
    memset(&s, 0, sizeof(s));
    s.name = intern(name);
    for (i = 0; i < n && s.n < SET_MAX; i++) {
        const uint32_t m = intern(members[i]);
        if (m != 0) {
            s.at[s.n] = -1;
            s.member[s.n++] = m;
        }
    }
    if (s.name != 0 && (at = (NameSet*)more(table, 1)) != NULL) {
        *at = s;
    }
}

void rspAddTriggerSet(const char* name, const char* const* triggers, int n) {
    addSet(T_TRIGSET, name, triggers, n);
}

void rspAddActionSet(const char* name, const char* const* actions, int n) {
    addSet(T_ACTSET, name, actions, n);
}

void rspAddZoneSet(const char* set) {
    const uint32_t nm = intern(set);
    ZoneSet* z = (ZoneSet*)more(T_ZONESET, 1);
    if (z != NULL) {
        z->name = nm;
        z->first = COUNT(T_ZONE);
    }
}

void rspAddZone(const char* name, int kind, float fade, float level, unsigned mask0, unsigned mask1,
                const RspPlace* places, int n) {
    const uint32_t nm = intern(name);
    RspZone* z;
    int i;
    if (COUNT(T_ZONESET) == 0 || (z = (RspZone*)more(T_ZONE, 1)) == NULL) {
        return;
    }
    z->name = nm;
    z->kind = kind;
    z->fade = fade;
    z->level = level;
    z->mask[0] = mask0;
    z->mask[1] = mask1;
    z->firstPlace = COUNT(T_PLACE);
    for (i = 0; i < n; i++) {
        RspPlace* p = (RspPlace*)more(T_PLACE, 1);
        if (p != NULL) {
            *p = places[i];
            z->places++;
        }
    }
    ((ZoneSet*)sT[T_ZONESET].p)[COUNT(T_ZONESET) - 1].count++;
}

const RspZone* rspZoneSet(const char* set, int* count) {
    int i;
    *count = 0;
    for (i = 0; sReady && set != NULL && i < COUNT(T_ZONESET); i++) {
        const ZoneSet* z = &((const ZoneSet*)sT[T_ZONESET].p)[i];
        if (strcmp(NAMES + z->name, set) == 0) {
            *count = z->count;
            return z->count > 0 ? &((const RspZone*)sT[T_ZONE].p)[z->first] : NULL;
        }
    }
    return NULL;
}

const RspPlace* rspZonePlaces(const RspZone* z) {
    return z->places > 0 ? &((const RspPlace*)sT[T_PLACE].p)[z->firstPlace] : NULL;
}

const char* rspZoneName(const RspZone* z) {
    return NAMES + z->name;
}

static int topCmp(const void* a, const void* b) {
    const Top *x = (const Top*)a, *y = (const Top*)b;
    const int c = strcmp(NAMES + x->row.name, NAMES + y->row.name);
    return c != 0 ? c : (y->type > 0) - (x->type > 0); /* (a sequence before a voice of its name) */
}

static int findIn(int table, uint32_t name) {
    int i;
    if (name == 0) {
        return -1;
    }
    for (i = COUNT(table) - 1; i >= 0; i--) { /* (the later one wins) */
        const uint32_t n = table == T_GROUP     ? GROUP[i].name
                           : table == T_TRIGGER ? TRIGGER[i].name
                           : table == T_ACTION  ? ACTION[i].name
                           : table == T_TRIGSET ? TRIGSET[i].name
                                                : ACTSET[i].name;
        if (n == name) {
            return i;
        }
    }
    return -1;
}

/* a set by its name, else the single trigger or action of that name as a set of its own */
static int setOf(int table, int single, uint32_t name) {
    int i = findIn(table, name);
    NameSet* s;
    if (i >= 0 || findIn(single, name) < 0 || (s = (NameSet*)more(table, 1)) == NULL) {
        return i;
    }
    s->name = name;
    s->n = 1;
    s->member[0] = name;
    return COUNT(table) - 1;
}

/* (play time's own state, for the tables as they are) */
static int playState(void) {
    const size_t n = (size_t)COUNT(T_TOP) + 1, m = (size_t)COUNT(T_MEMBER) + 1;
    size_t i;
    sPos = (int16_t*)malloc(n * sizeof(int16_t));
    sLast = (int16_t*)malloc(n * sizeof(int16_t));
    sOrder = (uint8_t*)calloc(m, 1);
    sRun = (float*)malloc(n * sizeof(float));
    if (sPos == NULL || sLast == NULL || sOrder == NULL || sRun == NULL) {
        return 0;
    }
    for (i = 0; i < n; i++) {
        sPos[i] = sLast[i] = -1;
        sRun[i] = 1.f;
    }
    return 1;
}

int rspSettle(void) {
    int i, j, n;
    if (COUNT(T_TOP) == 0) {
        return 0;
    }
    for (i = 0; i < COUNT(T_TOP); i++) {
        TOP[i].row.group = (int16_t)findIn(T_GROUP, sTopP[i].group);
        TOP[i].row.trig = (int16_t)setOf(T_TRIGSET, T_TRIGGER, sTopP[i].trig);
    }
    for (i = 0; i < COUNT(T_MEMBER); i++) {
        MEMBER[i].group = (int16_t)findIn(T_GROUP, sMemberP[i].group);
        MEMBER[i].trig = (int16_t)setOf(T_TRIGSET, T_TRIGGER, sMemberP[i].trig);
    }
    pendDone();
    for (i = 0; i < COUNT(T_GROUP); i++) {
        GROUP[i].parent = findIn(T_GROUP, GROUP[i].parentName);
        for (j = 0; j < SETS; j++) {
            GROUP[i].set[j] = setOf(T_ACTSET, T_ACTION, GROUP[i].setName[j]);
        }
    }
    for (i = 0; i < COUNT(T_TRIGGER); i++) {
        TRIGGER[i].action = findIn(T_ACTION, TRIGGER[i].actionName);
    }
    for (i = 0; i < COUNT(T_TRIGSET); i++) {
        for (j = 0; j < TRIGSET[i].n; j++) {
            TRIGSET[i].at[j] = findIn(T_TRIGGER, TRIGSET[i].member[j]);
        }
    }
    for (i = 0; i < COUNT(T_ACTSET); i++) {
        for (j = 0; j < ACTSET[i].n; j++) {
            ACTSET[i].at[j] = findIn(T_ACTION, ACTSET[i].member[j]);
        }
    }
    qsort(TOP, (size_t)COUNT(T_TOP), sizeof(Top), topCmp);
    for (i = n = 0; i < COUNT(T_TOP); i++) { /* (one a name) */
        if (n == 0 || TOP[n - 1].row.name != TOP[i].row.name) {
            TOP[n++] = TOP[i];
        }
    }
    COUNT(T_TOP) = n;
    hashDone();
    sReady = playState();
    return sReady;
}

int rspReady(void) {
    return sReady;
}

int rspTopCount(void) {
    return sReady ? COUNT(T_TOP) : 0;
}

/* ---- The file ---- */

#define FILE_MARK "PCRSP1"

int rspWrite(const char* path, const char* key) {
    char head[96];
    FILE* f = portFopen(path, "wb");
    int i, ok;
    if (f == NULL) {
        return 0;
    }
    memset(head, 0, sizeof(head));
    snprintf(head, sizeof(head), "%s %s", FILE_MARK, key);
    ok = fwrite(head, sizeof(head), 1, f) == 1;
    for (i = 0; ok && i < T_COUNT; i++) {
        const int32_t n[2] = {sT[i].n, (int32_t)sT[i].size};
        ok = fwrite(n, sizeof(n), 1, f) == 1 &&
             (n[0] == 0 || fwrite(sT[i].p, sT[i].size, (size_t)n[0], f) == (size_t)n[0]);
    }
    if (fclose(f) != 0) {
        ok = 0;
    }
    if (!ok) {
        portRemove(path);
    }
    return ok;
}

static int rowsSound(const Row* r, int n, int stride) {
    const uint32_t names = (uint32_t)COUNT(T_NAMES);
    for (; n-- > 0; r = (const Row*)((const char*)r + stride)) {
        if (r->name >= names || r->sound >= names || r->block < 0 || r->block >= COUNT(T_BLOCK) || r->group < -1 ||
            r->group >= COUNT(T_GROUP) || r->trig < -1 || r->trig >= COUNT(T_TRIGSET)) {
            return 0;
        }
    }
    return 1;
}

static int setsSound(const NameSet* s, int n, int into) {
    int j;
    for (; n-- > 0; s++) {
        if (s->n < 0 || s->n > SET_MAX) {
            return 0;
        }
        for (j = 0; j < s->n; j++) {
            if (s->at[j] < -1 || s->at[j] >= COUNT(into)) {
                return 0;
            }
        }
    }
    return 1;
}

/* every place the read tables name is inside them (the file is the player's own, but may be cut or old) */
static int sound(void) {
    int i, j;
    const uint32_t names = (uint32_t)COUNT(T_NAMES);
    if (names == 0 || NAMES[names - 1] != '\0' || COUNT(T_TOP) == 0 || !rowsSound(&TOP[0].row, COUNT(T_TOP), sizeof(Top)) ||
        !rowsSound(MEMBER, COUNT(T_MEMBER), sizeof(Row)) || !setsSound(TRIGSET, COUNT(T_TRIGSET), T_TRIGGER) ||
        !setsSound(ACTSET, COUNT(T_ACTSET), T_ACTION)) {
        return 0;
    }
    for (i = 0; i < COUNT(T_TOP); i++) {
        if (TOP[i].first < 0 || TOP[i].count < 0 || TOP[i].count > COUNT(T_MEMBER) - TOP[i].first) {
            return 0;
        }
    }
    for (i = 0; i < COUNT(T_GROUP); i++) {
        if (GROUP[i].name >= names || GROUP[i].parent < -1 || GROUP[i].parent >= COUNT(T_GROUP)) {
            return 0;
        }
        for (j = 0; j < SETS; j++) {
            if (GROUP[i].set[j] < -1 || GROUP[i].set[j] >= COUNT(T_ACTSET)) {
                return 0;
            }
        }
    }
    for (i = 0; i < COUNT(T_TRIGGER); i++) {
        if (TRIGGER[i].action < -1 || TRIGGER[i].action >= COUNT(T_ACTION)) {
            return 0;
        }
    }
    for (i = 0; i < COUNT(T_ZONESET); i++) {
        const ZoneSet* z = &((const ZoneSet*)sT[T_ZONESET].p)[i];
        if (z->name >= names || z->first < 0 || z->count < 0 || z->count > COUNT(T_ZONE) - z->first) {
            return 0;
        }
    }
    for (i = 0; i < COUNT(T_ZONE); i++) {
        const RspZone* z = &((const RspZone*)sT[T_ZONE].p)[i];
        if (z->name >= names || z->firstPlace < 0 || z->places < 0 || z->places > COUNT(T_PLACE) - z->firstPlace) {
            return 0;
        }
    }
    return 1;
}

int rspRead(const char* path, const char* key) {
    char head[96], want[96];
    FILE* f;
    int i, ok;
    rspClear();
    if ((f = portFopen(path, "rb")) == NULL) {
        return 0;
    }
    memset(want, 0, sizeof(want));
    snprintf(want, sizeof(want), "%s %s", FILE_MARK, key);
    ok = fread(head, sizeof(head), 1, f) == 1 && memcmp(head, want, sizeof(head)) == 0;
    for (i = 0; ok && i < T_COUNT; i++) {
        int32_t n[2];
        ok = fread(n, sizeof(n), 1, f) == 1 && n[1] == (int32_t)sT[i].size && n[0] >= 0 && n[0] < (16 << 20);
        if (ok && n[0] > 0) {
            sT[i].p = malloc((size_t)n[0] * sT[i].size);
            ok = sT[i].p != NULL && fread(sT[i].p, sT[i].size, (size_t)n[0], f) == (size_t)n[0];
            sT[i].n = sT[i].cap = ok ? n[0] : 0;
        }
    }
    fclose(f);
    if (!ok || !sound() || !playState()) {
        rspClear();
        return 0;
    }
    sReady = 1;
    return 1;
}

/* ---- What a sound plays ---- */

static int topKeyCmp(const void* key, const void* row) {
    return strcmp((const char*)key, NAMES + ((const Top*)row)->row.name);
}

int rspFind(const char* name) {
    const Top* t;
    if (!sReady || name == NULL || name[0] == '\0') {
        return -1;
    }
    t = (const Top*)bsearch(name, TOP, (size_t)COUNT(T_TOP), sizeof(Top), topKeyCmp);
    return t != NULL ? (int)(t - TOP) : -1;
}

const char* rspName(int top) {
    return top >= 0 && top < rspTopCount() ? NAMES + TOP[top].row.name : "";
}

int rspType(int top) {
    return top >= 0 && top < rspTopCount() ? TOP[top].type : -1;
}

static int varied(int type) {
    return type == RSP_RANDOM || type == RSP_SHUFFLE || type == RSP_CYCLE;
}

int rspVariedOf(const char* name) {
    char stem[200];
    size_t n = name != NULL ? strlen(name) : 0;
    int cut, i;
    if (!sReady || n == 0 || n >= sizeof(stem) || name[n - 1] < '0' || name[n - 1] > '9') {
        return -1;
    }
    memcpy(stem, name, n + 1);
    while (n > 0 && stem[n - 1] >= '0' && stem[n - 1] <= '9') {
        stem[--n] = '\0';
    }
    for (cut = 0; cut < 2; cut++) { /* (X2, then X_2) */
        const int t = rspFind(stem);
        for (i = 0; t >= 0 && varied(TOP[t].type) && i < TOP[t].count; i++) {
            if (strcmp(NAMES + MEMBER[TOP[t].first + i].sound, name) == 0) {
                return t;
            }
        }
        if (n == 0 || stem[n - 1] != '_') {
            break;
        }
        stem[--n] = '\0';
    }
    return -1;
}

static unsigned sSeed = 0x2545F491u; /* (a sequence of our own, never the game's random numbers) */

void rspSeed(unsigned seed) {
    sSeed = seed != 0 ? seed : 1;
}

static unsigned draw(void) {
    sSeed ^= sSeed << 13;
    sSeed ^= sSeed >> 17;
    sSeed ^= sSeed << 5;
    return sSeed;
}

static int drawOf(int n) {
    return n > 1 ? (int)((draw() >> 4) % (unsigned)n) : 0;
}

enum { M_PLAY, M_MIDDLE, M_EVERY };

/* a row with what it leaves unset filled in from the rows its sound names */
typedef struct Full {
    float f[RSF_COUNT];
    int group, trig;
    int seq; /* the sequence it plays, -1: the wave */
    const char* wave;
    int path[RSP_PATH], paths;
} Full;

/* what the rows above add to a layer */
typedef struct Over {
    float volume, mode[2], pitch, pitchRandom, delay, pan, muffle, amount, sendA, sendB, start;
    float longest; /* (ms from the play's start) 0 none */
    float release; /* a sequence's own, < 0 none of its own */
    float swing[8];
    RspEnvelope env[RSP_ENVELOPES]; /* (age: the delay at which it starts, till the layer is made) */
    int envs, sendASet, sendBSet, startSet, kind, group, stage;
    int path[RSP_PATH], paths;
} Over;

typedef struct Walk {
    int mode;
    int open[10], opens; /* (the names it is inside) */
    int stages, n;
    RspPlay* out;
    void (*each)(const RspLayer*, void*);
    void* user;
    RspLayer all[48];
} Walk;

static float or0(float v) {
    return v == RSP_UNSET ? 0.f : v;
}
static float or1(float v) {
    return v == RSP_UNSET ? 1.f : v;
}
static float atLeast0(float v) {
    return v > 0.f ? v : 0.f;
}

static int isOpen(const Walk* w, int top) {
    int i;
    for (i = 0; i < w->opens; i++) {
        if (w->open[i] == top) {
            return 1;
        }
    }
    return 0;
}

/* (names it goes through are opened: the caller closes them) */
static void fill(Walk* w, const Row* r, int self, Full* out) {
    int i, t;
    memcpy(out->f, BLOCK[r->block].f, sizeof(out->f));
    out->group = r->group;
    out->trig = r->trig;
    out->seq = -1;
    out->paths = 0;
    out->wave = NAMES + r->sound;
    if (self >= 0) {
        out->path[out->paths++] = self;
        if (TOP[self].type != RSP_VOICE) {
            out->seq = self;
            return;
        }
    }
    while (BLOCK[r->block].f[RSF_LOOKUP] > 0.f && (t = rspFind(NAMES + r->sound)) >= 0) {
        if (isOpen(w, t) || w->opens >= 8) { /* (a name inside itself, or too deep: its wave) */
            if (w->out != NULL) {
                w->out->deep = 1;
            }
            return;
        }
        for (i = 0; i < RSF_COUNT; i++) {
            if (out->f[i] == RSP_UNSET) {
                out->f[i] = BLOCK[TOP[t].row.block].f[i];
            }
        }
        out->group = out->group >= 0 ? out->group : TOP[t].row.group;
        out->trig = out->trig >= 0 ? out->trig : TOP[t].row.trig;
        if (out->paths < RSP_PATH) {
            out->path[out->paths++] = t;
        }
        w->open[w->opens++] = t;
        if (TOP[t].type != RSP_VOICE) {
            out->seq = t;
            return;
        }
        r = &TOP[t].row;
        out->wave = NAMES + r->sound;
    }
}

static float ranged(const Walk* w, float lo, float hi) {
    lo = or0(lo);
    hi = or0(hi);
    if (lo > hi) {
        return 0.f;
    }
    return w->mode == M_PLAY && lo != hi ? lo + (hi - lo) * ((float)((draw() >> 8) & 0xFFFFu) / 65535.f)
                                         : (lo + hi) * 0.5f;
}

/* the row under what is above it */
static void under(const Walk* w, const Over* o, const Full* r, Over* out) {
    const float* f = r->f;
    int i, own;
    *out = *o;
    out->volume *= atLeast0(or1(f[RSF_VOLUME])) * atLeast0(or1(f[RSF_SCALE])) *
                   atLeast0(1.f + ranged(w, f[RSF_RVOL_LO], f[RSF_RVOL_HI]));
    out->mode[0] *= atLeast0(or1(f[RSF_FIELD]));
    out->mode[1] *= atLeast0(or1(f[RSF_BATTLE]));
    out->pitch += or0(f[RSF_PITCH]);
    out->pitchRandom += ranged(w, f[RSF_RPITCH_LO], f[RSF_RPITCH_HI]);
    out->pan += or0(f[RSF_PAN]) + ranged(w, f[RSF_RPAN_LO], f[RSF_RPAN_HI]);
    out->delay += or0(f[RSF_DELAY]) + ranged(w, f[RSF_RDELAY_LO], f[RSF_RDELAY_HI]);
    out->muffle += atLeast0(or0(f[RSF_LOWPASS]));
    out->amount += atLeast0(or0(f[RSF_FILTER_AMOUNT]));
    if (out->kind < 0 && f[RSF_FILTER] != RSP_UNSET) {
        out->kind = (int)f[RSF_FILTER];
    }
    if (f[RSF_SEND_A] != RSP_UNSET) {
        out->sendA += f[RSF_SEND_A];
        out->sendASet = 1;
    }
    if (f[RSF_SEND_B] != RSP_UNSET) {
        out->sendB += f[RSF_SEND_B];
        out->sendBSet = 1;
    }
    if (!out->startSet && (f[RSF_START] != RSP_UNSET || f[RSF_RSTART] != RSP_UNSET)) {
        const float some = or0(f[RSF_RSTART]);
        out->start = atLeast0(or0(f[RSF_START]) + (some > 0.f ? ranged(w, 0.f, some) : 0.f));
        out->startSet = 1;
    }
    if (or0(f[RSF_LONGEST]) > 0.f) {
        const float until = out->delay + f[RSF_LONGEST];
        out->longest = out->longest > 0.f && out->longest < until ? out->longest : until;
    }
    for (own = 0, i = 0; i < 8; i++) {
        own |= or0(f[RSF_SWVOL + i]) != 0.f;
    }
    for (i = 0; own && i < 8; i++) {
        out->swing[i] = or0(f[RSF_SWVOL + i]);
    }
    if ((or0(f[RSF_ATTACK]) > 0.f || or1(f[RSF_SUSTAIN]) != 1.f) && out->envs < RSP_ENVELOPES) {
        RspEnvelope* e = &out->env[out->envs++]; /* (one that does something) */
        e->attack = atLeast0(or0(f[RSF_ATTACK]));
        e->hold = atLeast0(or0(f[RSF_HOLD]));
        e->decay = atLeast0(or0(f[RSF_DECAY]));
        e->sustain = atLeast0(or1(f[RSF_SUSTAIN]));
        e->age = out->delay;
    }
    if (out->release < 0.f && f[RSF_RELEASE] != RSP_UNSET) { /* (the outermost that has one) */
        out->release = atLeast0(f[RSF_RELEASE]);
    }
    out->group = r->group >= 0 ? r->group : o->group;
    for (i = 0; i < r->paths && out->paths < RSP_PATH; i++) {
        out->path[out->paths++] = r->path[i];
    }
}

static void trigger(Walk* w, int trig) {
    int i;
    if (w->out == NULL || trig < 0) {
        return;
    }
    for (i = 0; i < w->out->triggerCount; i++) {
        if (w->out->triggers[i] == trig) {
            return;
        }
    }
    if (w->out->triggerCount < RSP_LAYERS) {
        w->out->triggers[w->out->triggerCount++] = trig;
    }
}

static int rumble(const char* name) {
    return strncmp(name, "VIB_", 4) == 0 || strncmp(name, "FF_", 3) == 0;
}

static void layer(Walk* w, const Over* o, const Full* r) {
    RspLayer l;
    int i;
    memset(&l, 0, sizeof(l));
    l.wave = r->wave;
    l.delay = atLeast0(o->delay);
    l.volume = o->volume;
    l.mode[0] = o->mode[0];
    l.mode[1] = o->mode[1];
    l.pitch = o->pitch;
    l.pitchRandom = o->pitchRandom;
    l.pan = o->pan < -1.f ? -1.f : o->pan > 1.f ? 1.f : o->pan;
    l.muffle = fminf(1.f, o->muffle);
    l.highPass = o->kind == 2 ? fminf(1.f, o->amount) : 0.f;
    l.bandPass = o->kind == 3 ? fminf(1.f, o->amount) : 0.f;
    l.sendA = o->sendASet ? atLeast0(o->sendA) : -1.f;
    l.sendB = o->sendBSet ? atLeast0(o->sendB) : -1.f;
    l.start = o->start;
    l.longest = o->longest > 0.f ? fmaxf(1.f, o->longest - o->delay) : 0.f;
    l.envelopes = o->envs;
    for (i = 0; i < o->envs; i++) {
        l.envelope[i] = o->env[i];
        l.envelope[i].age = atLeast0(o->delay - o->env[i].age);
    }
    l.release = atLeast0(o->release);
    memcpy(l.swingVolume, o->swing, sizeof(l.swingVolume));
    memcpy(l.swingPitch, o->swing + 4, sizeof(l.swingPitch));
    l.loop = or0(r->f[RSF_LOOP]) > 0.f;
    l.repeat = or0(r->f[RSF_REPEAT]) > 0.f;
    l.option = or0(r->f[RSF_ENV_OPTION]) > 0.f;
    l.stage = o->stage;
    l.group = o->group;
    l.priority = r->f[RSF_PRIORITY] == RSP_UNSET ? 64 : (int)r->f[RSF_PRIORITY];
    for (i = 0; i < RSP_PATH; i++) {
        l.path[i] = i < o->paths ? o->path[i] : -1;
    }
    if (w->mode == M_EVERY) {
        w->each(&l, w->user);
    } else if (w->n < (int)(sizeof(w->all) / sizeof(w->all[0]))) {
        w->all[w->n++] = l;
    } else {
        w->out->dropped++;
    }
}

/* the member a varied sequence plays now */
static int pick(const Walk* w, int seq) {
    const Top* t = &TOP[seq];
    uint8_t* order = &sOrder[t->first];
    int i, at;
    if (w->mode != M_PLAY || t->count <= 1) {
        return 0;
    }
    if (t->type == RSP_CYCLE) {
        at = sPos[seq] < 0 ? 0 : sPos[seq];
        sPos[seq] = (int16_t)((at + 1) % t->count);
    } else if (t->type == RSP_RANDOM) {
        at = drawOf(t->count);
        if (t->count > 2 && at == sLast[seq]) {
            at = (at + 1) % t->count;
        }
    } else {
        const int n = t->count < 256 ? t->count : 256;
        if (sPos[seq] < 0 || sPos[seq] >= n) {
            for (i = 0; i < n; i++) {
                order[i] = (uint8_t)i;
            }
            for (i = n - 1; i > 0; i--) {
                const int k = drawOf(i + 1);
                const uint8_t o = order[i];
                order[i] = order[k];
                order[k] = o;
            }
            if (order[0] == sLast[seq]) {
                order[0] = order[1];
                order[1] = (uint8_t)sLast[seq];
            }
            sPos[seq] = 0;
        }
        at = order[sPos[seq]++];
    }
    sLast[seq] = (int16_t)at;
    return at;
}

static void walk(Walk* w, const Over* above, const Full* r) {
    Over o;
    int i, only = -1;
    const Top* t;
    if (or0(r->f[RSF_SILENT]) > 0.f || (r->seq < 0 && rumble(r->wave))) {
        return;
    }
    under(w, above, r, &o);
    trigger(w, r->trig);
    if (r->seq < 0) {
        layer(w, &o, r);
        return;
    }
    t = &TOP[r->seq];
    if (!varied(t->type) && t->type != RSP_PARALLEL && t->type != RSP_AFTER) {
        return; /* (no such sequences in the remake's data) */
    }
    if (varied(t->type) && w->mode != M_EVERY) {
        only = pick(w, r->seq);
    }
    for (i = 0; i < t->count; i++) {
        const int opens = w->opens;
        Full m;
        if (only >= 0 && i != only) {
            continue;
        }
        fill(w, &MEMBER[t->first + i], -1, &m);
        if (t->type == RSP_AFTER) {
            o.stage = w->stages++;
        }
        walk(w, &o, &m);
        w->opens = opens;
    }
}

static void walkTop(Walk* w, int top) {
    Over o;
    Full r;
    memset(&o, 0, sizeof(o));
    o.volume = o.mode[0] = o.mode[1] = 1.f;
    o.release = -1.f;
    o.kind = -1;
    o.group = -1;
    w->open[w->opens++] = top;
    fill(w, &TOP[top].row, top, &r);
    walk(w, &o, &r);
}

void rspPlay(int top, int reference, RspPlay* out) {
    Walk w;
    int i, k;
    memset(out, 0, sizeof(*out));
    out->top = top;
    if (top < 0 || top >= rspTopCount()) {
        return;
    }
    memset(&w, 0, offsetof(Walk, all));
    w.mode = reference ? M_MIDDLE : M_PLAY;
    w.out = out;
    walkTop(&w, top);
    while (w.n > RSP_LAYERS) { /* (the loudest stay, in their order) */
        for (i = 1, k = 0; i < w.n; i++) {
            k = w.all[i].volume < w.all[k].volume ? i : k;
        }
        memmove(&w.all[k], &w.all[k + 1], (size_t)(w.n - k - 1) * sizeof(w.all[0]));
        w.n--;
        out->dropped++;
    }
    memcpy(out->layer, w.all, (size_t)w.n * sizeof(w.all[0]));
    out->layers = w.n;
}

void rspEach(int top, void (*fn)(const RspLayer* l, void* user), void* user) {
    Walk w;
    if (top < 0 || top >= rspTopCount()) {
        return;
    }
    memset(&w, 0, offsetof(Walk, all));
    w.mode = M_EVERY;
    w.each = fn;
    w.user = user;
    walkTop(&w, top);
}

/* ---- How many at once ---- */

/* a row's own field with what it leaves unset from the rows it names */
static float field(int top, int f) {
    int hops;
    for (hops = 0; hops < 8 && top >= 0; hops++) {
        const Top* t = &TOP[top];
        const float* b = BLOCK[t->row.block].f;
        int next;
        if (b[f] != RSP_UNSET) {
            return b[f];
        }
        if (t->type != RSP_VOICE || b[RSF_LOOKUP] <= 0.f || (next = rspFind(NAMES + t->row.sound)) == top) {
            break;
        }
        top = next;
    }
    return 0.f;
}

static int through(const int path[RSP_PATH], int row) {
    int i;
    for (i = 0; i < RSP_PATH; i++) {
        if (path[i] == row) {
            return 1;
        }
    }
    return 0;
}

int rspLimited(const RspPlay* p) {
    int i, k;
    for (i = 0; i < p->layers; i++) {
        if (p->layer[i].group >= 0 && GROUP[p->layer[i].group].limit > 0) {
            return 1;
        }
        for (k = 0; k < RSP_PATH; k++) {
            if (p->layer[i].path[k] >= 0 && field(p->layer[i].path[k], RSF_LIMIT) > 0.f) {
                return 1;
            }
        }
    }
    return 0;
}

static void end(RspLive* live, unsigned char* stop, int i, int how) {
    if (stop[i] == 0) {
        stop[i] = (unsigned char)how;
    }
    live[i].used = 2;
}

/* how far each play close after the last one goes towards its row's lowered volume (a number of our own choosing) */
#define CLOSER 0.3f

/* one row's own limits for a play of it starting now */
static int admitRow(int row, unsigned play, float now, RspLive* live, int n, unsigned char* stop, float* volume,
                    float* muffle) {
    const float thin = field(row, RSF_THIN_MS), range = field(row, RSF_THIN_RANGE);
    const int limit = (int)field(row, RSF_LIMIT);
    int i, newest = -1;
    for (i = 0; i < n; i++) {
        if (live[i].used == 1 && live[i].play != play && live[i].start <= now && through(live[i].path, row) &&
            (newest < 0 || live[i].start > live[newest].start)) {
            newest = i;
        }
    }
    if (newest >= 0 && thin > 0.f && now - live[newest].start < thin) {
        return RSP_TOO_SOON;
    }
    if (newest >= 0 && range > 0.f && now - live[newest].start < range) {
        sRun[row] += (field(row, RSF_THIN_VOLUME) - sRun[row]) * CLOSER;
        *volume *= sRun[row];
        *muffle += atLeast0(field(row, RSF_THIN_LOWPASS));
    } else {
        sRun[row] = 1.f;
    }
    while (limit > 0) {
        /* (its plays, however many voices each) */
        unsigned seen[64], oldest = 0;
        float when = 0.f;
        int k, plays = 0;
        for (i = 0; i < n; i++) {
            if (live[i].used != 1 || live[i].play == play || !through(live[i].path, row)) {
                continue;
            }
            for (k = 0; k < plays && seen[k] != live[i].play; k++) {
            }
            if (k == plays && plays < 64) {
                seen[plays++] = live[i].play;
            }
            if (plays == 1 || live[i].start < when) {
                when = live[i].start;
                oldest = live[i].play;
            }
        }
        if (plays + 1 <= limit) {
            break;
        }
        if (field(row, RSF_KEEP_OLDEST) > 0.f) {
            return RSP_ROW_FULL;
        }
        for (i = 0; i < n; i++) {
            if (live[i].used == 1 && live[i].play == oldest && through(live[i].path, row)) {
                end(live, stop, i, field(row, RSF_SOFT_END) > 0.f ? 2 : 1);
            }
        }
    }
    return RSP_OK;
}

int rspAdmit(RspPlay* p, unsigned play, float now, RspLive* live, int n, unsigned char* stop, float* volume,
             float* muffle) {
    int i, k, why = RSP_OK, kept = 0;
    int done[RSP_LAYERS * RSP_PATH], answer[RSP_LAYERS * RSP_PATH], dones = 0;
    *volume = 1.f;
    *muffle = 0.f;
    if (p->layers == 0) {
        return RSP_OK;
    }
    if (p->top >= 0 && (why = admitRow(p->top, play, now, live, n, stop, volume, muffle)) != RSP_OK) {
        p->layers = 0;
        return why;
    }
    for (i = 0; i < p->layers; i++) {
        RspLayer l = p->layer[i];
        int ok = RSP_OK;
        for (k = 0; k < RSP_PATH && ok == RSP_OK; k++) {
            int d;
            float v = 1.f, lp = 0.f;
            if (l.path[k] < 0 || l.path[k] == p->top) {
                continue;
            }
            for (d = 0; d < dones && done[d] != l.path[k]; d++) { /* (a row twice in one play: asked once) */
            }
            if (d == dones) {
                done[dones] = l.path[k];
                answer[dones++] = admitRow(l.path[k], play, now + l.delay, live, n, stop, &v, &lp);
                l.volume *= v;
                l.muffle = fminf(1.f, l.muffle + lp);
            }
            ok = answer[d];
        }
        if (ok == RSP_OK && l.group >= 0 && GROUP[l.group].limit > 0) {
            int count = 0, least = -1;
            for (k = 0; k < kept; k++) {
                count += p->layer[k].group == l.group;
            }
            for (k = 0; k < n; k++) {
                if (live[k].used == 1 && live[k].group == l.group) {
                    count++;
                    if (least < 0 || live[k].priority < live[least].priority ||
                        (live[k].priority == live[least].priority && live[k].start < live[least].start)) {
                        least = k;
                    }
                }
            }
            if (count >= GROUP[l.group].limit) {
                if (least < 0 || live[least].priority > l.priority) {
                    ok = RSP_GROUP_FULL;
                } else {
                    end(live, stop, least,
                        live[least].path[0] >= 0 && field(live[least].path[0], RSF_SOFT_END) > 0.f ? 2 : 1);
                }
            }
        }
        if (ok == RSP_OK) {
            p->layer[kept++] = l;
        } else {
            why = ok;
        }
    }
    p->layers = kept;
    return kept > 0 ? RSP_OK : why;
}

/* ---- Sounds that turn others down ---- */

typedef struct Ramp {
    float at, to, step; /* (a ms) */
} Ramp;

#define GROUPS 96
static Ramp sRamp[GROUPS][SETS][2]; /* (volume, low-pass) */
static float sNow[GROUPS][2];

typedef struct Event {
    unsigned play; /* 0 free */
    int set, trigger;
    float left;    /* ms; < 0: until its sound ends */
} Event;
#define EVENTS 64
static Event sEvent[EVENTS];

void rspEventReset(void) {
    int g, s;
    memset(sEvent, 0, sizeof(sEvent));
    for (g = 0; g < GROUPS; g++) {
        for (s = 0; s < SETS; s++) {
            sRamp[g][s][0].at = sRamp[g][s][0].to = 1.f;
            sRamp[g][s][1].at = sRamp[g][s][1].to = 0.f;
            sRamp[g][s][0].step = sRamp[g][s][1].step = 0.f;
        }
        sNow[g][0] = 1.f;
        sNow[g][1] = 0.f;
    }
}

static void go(Ramp* r, float to, float ms) {
    r->to = to;
    r->step = ms > 0.f ? (to - r->at) / ms : 0.f;
    if (r->step == 0.f) {
        r->at = to;
    }
}

static int inSet(int set, int action) {
    int i;
    for (i = 0; set >= 0 && action >= 0 && i < ACTSET[set].n; i++) {
        if (ACTSET[set].at[i] == action) {
            return 1;
        }
    }
    return 0;
}

/* an action's values to every group with a set it is in (and with too, when given) */
static void act(int action, int with) {
    int g, s, k;
    const Action* a = &ACTION[action];
    for (g = 0; g < COUNT(T_GROUP) && g < GROUPS; g++) {
        for (s = 0; s < SETS; s++) {
            if (inSet(GROUP[g].set[s], action) && (with < 0 || inSet(GROUP[g].set[s], with))) {
                for (k = 0; k < 2; k++) {
                    if (a->on[k]) {
                        go(&sRamp[g][s][k], a->v[k], a->ms[k]);
                    }
                }
            }
        }
    }
}

void rspEventStart(const RspPlay* p, unsigned play) {
    int i, k, e;
    for (i = 0; sReady && i < p->triggerCount; i++) {
        const NameSet* set = &TRIGSET[p->triggers[i]];
        for (k = 0; k < set->n; k++) {
            const Trigger* t = set->at[k] >= 0 ? &TRIGGER[set->at[k]] : NULL;
            if (t == NULL || t->release || t->action < 0) {
                continue;
            }
            for (e = 0; e < EVENTS && sEvent[e].play != 0; e++) {
            }
            if (e == EVENTS) {
                return; /* (nothing goes down that couldn't come back) */
            }
            act(t->action, -1);
            sEvent[e].play = play;
            sEvent[e].set = p->triggers[i];
            sEvent[e].trigger = set->at[k];
            sEvent[e].left = t->ms > 0.f ? t->ms : -1.f;
        }
    }
}

/* (numbers of our own choosing) */
#define LET_GO_MS 400.f

/* its own way back where its trigger set has one, else to neutral over LET_GO_MS */
static void letGo(Event* ev) {
    const NameSet* set = &TRIGSET[ev->set];
    const int down = TRIGGER[ev->trigger].action;
    int g, s, k, i;
    for (g = 0; g < COUNT(T_GROUP) && g < GROUPS; g++) {
        for (s = 0; s < SETS; s++) {
            for (k = 0; k < 2 && inSet(GROUP[g].set[s], down); k++) {
                int back = 0;
                for (i = 0; i < set->n; i++) {
                    const Trigger* t = set->at[i] >= 0 ? &TRIGGER[set->at[i]] : NULL;
                    back |= t != NULL && t->release && t->action >= 0 && ACTION[t->action].on[k] &&
                            inSet(GROUP[g].set[s], t->action);
                }
                if (!back && ACTION[down].on[k]) {
                    go(&sRamp[g][s][k], k == 0 ? 1.f : 0.f, LET_GO_MS);
                }
            }
        }
    }
    for (i = 0; i < set->n; i++) {
        const Trigger* t = set->at[i] >= 0 ? &TRIGGER[set->at[i]] : NULL;
        if (t != NULL && t->release && t->action >= 0) {
            act(t->action, down);
        }
    }
    ev->play = 0;
}

void rspEventEnd(unsigned play) {
    int e;
    for (e = 0; sReady && play != 0 && e < EVENTS; e++) {
        if (sEvent[e].play == play && sEvent[e].left < 0.f) {
            letGo(&sEvent[e]);
        }
    }
}

void rspEventStep(float ms) {
    int e, g, s, k;
    if (!sReady) {
        return;
    }
    for (g = 0; g < COUNT(T_GROUP) && g < GROUPS; g++) {
        float now[2];
        now[0] = GROUP[g].volume;
        now[1] = GROUP[g].muffle;
        for (s = 0; s < SETS; s++) {
            for (k = 0; k < 2; k++) {
                Ramp* r = &sRamp[g][s][k];
                if (r->step != 0.f) {
                    r->at += r->step * ms;
                    if (r->step > 0.f ? r->at >= r->to : r->at <= r->to) {
                        r->at = r->to;
                        r->step = 0.f;
                    }
                }
            }
            now[0] *= sRamp[g][s][0].at;
            now[1] += sRamp[g][s][1].at;
        }
        sNow[g][0] = now[0];
        sNow[g][1] = now[1];
    }
    for (e = 0; e < EVENTS; e++) {
        if (sEvent[e].play != 0 && sEvent[e].left > 0.f && (sEvent[e].left -= ms) <= 0.f) {
            letGo(&sEvent[e]);
        }
    }
}

int rspGroupCount(void) {
    return sReady ? COUNT(T_GROUP) : 0;
}

const char* rspGroupName(int group) {
    return group >= 0 && group < rspGroupCount() ? NAMES + GROUP[group].name : "";
}

float rspGroupVolume(int group) {
    float v = 1.f;
    int hops;
    for (hops = 0; hops < 8 && group >= 0 && group < rspGroupCount() && group < GROUPS; hops++) {
        v *= sNow[group][0];
        group = GROUP[group].parent;
    }
    return v;
}

float rspGroupMuffle(int group) {
    float v = 0.f;
    int hops;
    for (hops = 0; hops < 8 && group >= 0 && group < rspGroupCount() && group < GROUPS; hops++) {
        v += sNow[group][1];
        group = GROUP[group].parent;
    }
    return v < 0.f ? 0.f : v > 1.f ? 1.f : v;
}
