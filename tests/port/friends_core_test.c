/* Friends' core (port/include/port/friends_core.h) without the game: two or three devices with a file each, over a
 * made-up line (Good, Far and Stall as docs of the 0.7.1 online work name them), links cut after every message, wrong and
 * hostile messages and files, a disk that fails at every step, clocks that jump, and "Play with Kylie" against a
 * stand-in relay. Built and run by tools/port/friends_core_test.py; results go to stderr, stdout is the game's log,
 * searched at the end for anything secret.
 *   friends_core_test DIR [seed]      all of it
 *   friends_core_test save DIR        writes the list for ever (the script kills it)
 *   friends_core_test check DIR       0 when that list is whole, with all its entries */
#include "port/friends_core.h"
#include "port/file_pc.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int sFailures, sChecks;
#define CHECK(c)                                                                  \
    do {                                                                          \
        sChecks++;                                                                \
        if (!(c)) {                                                               \
            sFailures++;                                                          \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); \
        }                                                                         \
    } while (0)

/* ---- the disk: friends_core_pc.c and file_write_pc.c are built with these in place of file_pc.c's ---- */
enum { DISK_OK,
       DISK_NO_OPEN,
       DISK_FULL,
       DISK_NO_RENAME,
       DISK_NO_READ,
       DISK_DIES };
static int sDisk, sDiskAt = -1, sDiskOps, sSync, sDead, sWrites;

static int diskFails(int kind) {
    const int now = sDiskAt < 0 || sDiskOps == sDiskAt;
    sDiskOps++;
    if (sDisk == DISK_DIES && now) {
        sDead = 1;
    }
    return sDead || (sDisk == kind && now);
}

/* what file_write_pc.c asks of the game's own parts, not here */
unsigned long long portGameWaitBegin(void);
void portGameWaitEnd(unsigned long long begun, int kind, const char* what);
void portBgReplaceSynced(const char* path, const char* data, size_t n);
unsigned long long portGameWaitBegin(void) { return 0; }
void portGameWaitEnd(unsigned long long begun, int kind, const char* what) { (void)begun, (void)kind, (void)what; }
void portBgReplaceSynced(const char* path, const char* data, size_t n) { (void)path, (void)data, (void)n; }

FILE* tFopen(const char* path, const char* mode) {
    if (mode[0] == 'r') {
        return sDisk == DISK_NO_READ ? NULL : portFopen(path, mode);
    }
    sWrites++;
    if (diskFails(DISK_NO_OPEN)) {
        return NULL;
    }
    if (diskFails(DISK_FULL)) {
        FILE* f = portFopen(path, "wb"); /* (made, and nothing goes in) */
        if (f != NULL) {
            fclose(f);
        }
        return portFopen(path, "rb");
    }
    return portFopen(path, mode);
}
int tRename(const char* from, const char* to) {
    return diskFails(DISK_NO_RENAME) ? -1 : sSync ? portRename(from, to)
                                                  : portRenameQuick(from, to);
}
int tRenameQuick(const char* from, const char* to) {
    return tRename(from, to);
}
int tRemove(const char* path) {
    return sDead ? -1 : portRemove(path);
}
int tMkdir(const char* path) {
    return sDead ? -1 : portMkdir(path);
}
#ifdef _WIN32
int __cdecl _commit(int);
#define REAL_SYNC _commit
#else
int fsync(int);
#define REAL_SYNC fsync
#endif
int tSync(int fd) {
    return sSync ? REAL_SYNC(fd) : 0;
}

static void disk(int kind, int at) {
    sDisk = kind;
    sDiskAt = at;
    sDiskOps = 0;
    sDead = 0;
}

/* ---- odds ---- */
static uint64_t sRand = 88172645463325252ull;
static uint32_t rnd(void) {
    sRand ^= sRand << 13;
    sRand ^= sRand >> 7;
    sRand ^= sRand << 17;
    return (uint32_t)(sRand >> 16);
}
static int below(int n) {
    return (int)(rnd() % (uint32_t)n);
}

static char sDir[600];
static uint64_t sNow = 1000;

/* what must never be in the log */
static char sSecrets[60000][2 * FC_HALF + 1];
static int sSecretCount;
static void secret(const char* s) {
    if (sSecretCount < 60000 && strlen(s) < sizeof(sSecrets[0]) && s[0] != '\0') {
        strcpy(sSecrets[sSecretCount++], s);
    }
}
static void secretsOf(const FcCore* c) {
    int i, k;
    for (i = 0; i < c->rows; i++) {
        char hex[2 * FC_HALF + 1], code[FC_CODE + 1];
        for (k = 0; k < FC_HALF; k++) {
            snprintf(hex + 2 * k, 3, "%02x", c->row[i].mine[k]);
        }
        secret(hex);
        for (k = 0; k < FC_HALF; k++) {
            snprintf(hex + 2 * k, 3, "%02x", c->row[i].theirs[k]);
        }
        secret(hex);
        if (portFcRoomCode(c, c->row[i].id, 0, code)) {
            secret(code);
        }
    }
}

/* ---- a device ---- */
typedef struct {
    FcCore c;
    char dir[700], name[32];
} Dev;

static void devPath(Dev* d, const char* ext, char* out, size_t cap) {
    snprintf(out, cap, "%s/%s/friends.txt%s", d->dir, FC_DIR, ext);
}
static void devWipe(Dev* d, const char* name) {
    static const char* const kExt[] = {"", ".prev", ".tmp", ".prev.tmp", ".damaged", ".damaged.tmp"};
    char path[900];
    size_t i;
    memset(d, 0, sizeof(*d));
    snprintf(d->name, sizeof(d->name), "%s", name);
    snprintf(d->dir, sizeof(d->dir), "%s/%s", sDir, name);
    portMkdir(d->dir);
    for (i = 0; i < sizeof(kExt) / sizeof(kExt[0]); i++) {
        devPath(d, kExt[i], path, sizeof(path));
        portRemove(path);
    }
    portFcOpen(&d->c, d->dir);
}
static int devRestart(Dev* d) {
    secretsOf(&d->c);
    portFcClose(&d->c);
    return portFcOpen(&d->c, d->dir);
}
static int count(const Dev* d, int state) {
    int i, n = 0;
    for (i = 0; i < d->c.rows; i++) {
        n += d->c.row[i].state == state;
    }
    return n;
}
static uint32_t friendOf(const Dev* d) {
    const FcRow* r;
    int i;
    for (i = 0; (r = portFcAt(&d->c, i)) != NULL; i++) {
        if (r->state == FC_FRIEND) {
            return r->id;
        }
    }
    return 0;
}

/* ---- the line ---- */
typedef struct {
    const char* name;
    int rtt, jitter, loss, stallEvery, stall;
} Shape;
static const Shape kShapes[3] = {
    {"Good", 40, 4, 0, 0, 0}, {"Far", 150, 20, 5, 0, 0}, {"Stall", 150, 20, 5, 30000, 2000}};
typedef struct {
    FcMsg m;
    uint64_t at;
    int to, used;
} Flying;
typedef struct {
    Dev* d[2]; /* 0 the host */
    int link[2];
    const Shape* shape;
    int raw;      /* 1: messages really lost, twice or out of order; 0: as the game's link, late but whole */
    int cutAfter; /* so many messages arrive, then the link is gone (-1 never) */
    int arrived, sent, autoYes[2], yes[2];
    uint64_t start, last[2], phase;
    Flying fly[400];
    FcMsg tape[2][400];
    int taped[2];
} Line;

static uint8_t sBinding[FC_BINDING];
static const char* sRoom = "K7P2QX9M";
static void newBinding(uint8_t* b) {
    int i;
    for (i = 0; i < FC_BINDING; i++) {
        b[i] = (uint8_t)rnd();
    }
    b[0] |= 1;
}
static int openOne(Dev* d, int link, int host, const char* name, const uint8_t* binding, const char* room, uint32_t pair,
                   uint64_t session, int able) {
    FcLinkInfo i;
    memset(&i, 0, sizeof(i));
    i.host = host;
    i.able = able;
    i.session = session;
    i.room = room;
    i.binding = binding;
    i.pair = pair;
    i.name = name;
    return portFcLinkOpen(&d->c, link, &i);
}

static void lineOpen(Line* l, Dev* host, Dev* guest, const Shape* s, int raw) {
    memset(l, 0, sizeof(*l));
    l->d[0] = host;
    l->d[1] = guest;
    l->shape = s;
    l->raw = raw;
    l->cutAfter = -1;
    l->start = sNow;
    l->phase = s->stallEvery ? (uint64_t)below(s->stallEvery) : 0;
    l->autoYes[0] = l->autoYes[1] = 1;
    newBinding(sBinding);
    openOne(host, 0, 1, guest->name, sBinding, sRoom, 0, 1000 + rnd(), 1);
    openOne(guest, 0, 0, host->name, sBinding, sRoom, 0, 1000 + rnd(), 1);
}

static void put(Line* l, int to, const FcMsg* m) {
    const Shape* s = l->shape;
    uint64_t at = sNow + (uint64_t)(s->rtt / 2 + (s->jitter ? below(s->jitter) : 0));
    int i;
    if (s->stallEvery) {
        const uint64_t in = (at + l->phase) % (uint64_t)s->stallEvery;
        if (in < (uint64_t)s->stall) {
            if (l->raw) {
                return;
            }
            at += (uint64_t)s->stall - in;
        }
    }
    if (below(100) < s->loss) {
        if (l->raw) {
            return;
        }
        at += (uint64_t)s->rtt * 2; /* (sent again) */
    }
    if (!l->raw) { /* (in order) */
        at = at < l->last[to] ? l->last[to] : at;
        l->last[to] = at;
    } else if (below(100) < 20) {
        at += (uint64_t)below(200); /* (past the next ones) */
    }
    for (i = 0; i < 400; i++) {
        if (!l->fly[i].used) {
            l->fly[i].used = l->sent + 1;
            l->fly[i].m = *m;
            l->fly[i].at = at;
            l->fly[i].to = to;
            break;
        }
    }
    CHECK(i < 400);
}

/* a frame; 0 the link is cut */
static int lineFrame(Line* l) {
    int side, i;
    sNow += 16;
    for (side = 0; side < 2; side++) {
        FcMsg m;
        portFcTick(&l->d[side]->c, sNow);
        if (portFcNext(&l->d[side]->c, l->link[side], &m)) {
            if (l->taped[side] < 400) {
                l->tape[side][l->taped[side]++] = m;
            }
            l->sent++;
            put(l, !side, &m);
            if (l->raw && below(100) < 10) {
                put(l, !side, &m);
            }
        }
    }
    for (;;) {
        int best = -1;
        for (i = 0; i < 400; i++) {
            if (l->fly[i].used && l->fly[i].at <= sNow &&
                (best < 0 || l->fly[i].at < l->fly[best].at ||
                 (l->fly[i].at == l->fly[best].at && l->fly[i].used < l->fly[best].used))) {
                best = i;
            }
        }
        if (best < 0) {
            break;
        }
        if (l->cutAfter >= 0 && l->arrived >= l->cutAfter) {
            portFcLinkClose(&l->d[0]->c, l->link[0]);
            portFcLinkClose(&l->d[1]->c, l->link[1]);
            return 0;
        }
        l->fly[best].used = 0;
        l->arrived++;
        portFcHear(&l->d[l->fly[best].to]->c, l->link[l->fly[best].to], &l->fly[best].m);
    }
    for (side = 0; side < 2; side++) {
        if (l->autoYes[side] && portFcQuestion(&l->d[side]->c, l->link[side])) {
            l->yes[side] = portFcAnswer(&l->d[side]->c, l->link[side], 1, 0) == FC_OK;
        }
    }
    return 1;
}
static int lineRun(Line* l, int ms) {
    const uint64_t end = sNow + (uint64_t)ms;
    while (sNow < end) {
        if (!lineFrame(l)) {
            return 0;
        }
    }
    return 1;
}
static void lineClose(Line* l) {
    portFcLinkClose(&l->d[0]->c, l->link[0]);
    portFcLinkClose(&l->d[1]->c, l->link[1]);
}

/* both have the same one friend, with the same room */
static int agreeOn(Dev* a, Dev* b, int friends) {
    char ca[FC_CODE + 1], cb[FC_CODE + 1];
    if (count(a, FC_FRIEND) != friends || count(b, FC_FRIEND) != friends || count(a, FC_PENDING) || count(b, FC_PENDING)) {
        return 0;
    }
    return friends == 0 || (portFcRoomCode(&a->c, friendOf(a), 0, ca) && portFcRoomCode(&b->c, friendOf(b), 0, cb) &&
                            !strcmp(ca, cb));
}

static void makeFriends(Dev* a, Dev* b) {
    static Line l;
    lineOpen(&l, a, b, &kShapes[0], 0);
    CHECK(portFcAsk(&a->c, 0, 0) == FC_OK);
    lineRun(&l, 1500);
    lineClose(&l);
}

/* ---- the tests ---- */

static void testMaking(void) {
    static Dev a, b;
    static Line l;
    int s, raw, way, run;
    for (raw = 0; raw < 2; raw++) {
        for (s = 0; s < 3; s++) {
            int ok = 0, n = 0, worst = 0, sum = 0, msgs = 0, known = 0, worstKnown = 0;
            for (run = 0; run < 60; run++) {
                int at = -1;
                way = run % 3; /* the host asks, the guest asks, both at once */
                devWipe(&a, "ZqAnna");
                devWipe(&b, "ZqBela");
                lineOpen(&l, &a, &b, &kShapes[s], raw);
                if (way != 1) {
                    CHECK(portFcAsk(&a.c, 0, 0) == FC_OK);
                }
                if (way != 0) {
                    CHECK(portFcAsk(&b.c, 0, 0) == FC_OK);
                }
                while (sNow - l.start < 60000) {
                    lineFrame(&l);
                    if (at < 0 && agreeOn(&a, &b, 1)) {
                        at = (int)(sNow - l.start);
                    }
                    if (at >= 0 && sNow - l.start > (uint64_t)at + 3000) {
                        break;
                    }
                }
                n++;
                if (at >= 0 && agreeOn(&a, &b, 1) && portFcWho(&a.c, 0) == friendOf(&a) && a.c.rows == 1 && b.c.rows == 1) {
                    ok++;
                    sum += at;
                    worst = at > worst ? at : worst;
                }
                msgs = l.sent > msgs ? l.sent : msgs;
                lineClose(&l);
                /* the next evening, both started again */
                devRestart(&a);
                devRestart(&b);
                lineOpen(&l, &b, &a, &kShapes[s], raw);
                while (sNow - l.start < 30000 && !(portFcWho(&a.c, 0) && portFcWho(&b.c, 0))) {
                    lineFrame(&l);
                }
                if (portFcWho(&a.c, 0) == friendOf(&a) && portFcWho(&b.c, 0) == friendOf(&b)) {
                    known++;
                    worstKnown = (int)(sNow - l.start) > worstKnown ? (int)(sNow - l.start) : worstKnown;
                }
                lineClose(&l);
            }
            fprintf(stderr,
                    "friends made, %-5s %-22s %d of %d, mean %d ms, worst %d ms, at most %d messages; known again %d of %d, "
                    "worst %d ms\n",
                    kShapes[s].name, raw ? "(lost, twice, mixed):" : "(the game's link):", ok, n, ok ? sum / ok : 0, worst,
                    msgs, known, n, worstKnown);
            CHECK(ok == n && known == n);
        }
    }
}

/* the link cut after each message; both start again; they meet, nobody presses anything */
static void testCuts(void) {
    static Dev a, b;
    static Line l;
    int way, n, total = 0, good = 0, unfinished = 0, before = 0;
    for (way = 0; way < 3; way++) {
        for (n = 0; n < 60; n++) {
            int whole, said;
            devWipe(&a, "ZqAnna");
            devWipe(&b, "ZqBela");
            lineOpen(&l, &a, &b, &kShapes[1], 0);
            l.cutAfter = n;
            if (way != 1) {
                portFcAsk(&a.c, 0, 0);
            }
            if (way != 0) {
                portFcAsk(&b.c, 0, 0);
            }
            whole = lineRun(&l, 8000);
            lineClose(&l);
            devRestart(&a);
            devRestart(&b);
            said = count(&a, FC_PENDING) + count(&b, FC_PENDING) + count(&a, FC_FRIEND) + count(&b, FC_FRIEND);
            unfinished += count(&a, FC_PENDING) + count(&b, FC_PENDING) > 0;
            /* the other one hosts this time */
            lineOpen(&l, &b, &a, &kShapes[1], 0);
            lineRun(&l, 8000);
            lineClose(&l);
            total++;
            before += said == 0;
            good += agreeOn(&a, &b, said > 0);
            CHECK(agreeOn(&a, &b, said > 0));
            /* and when it hadn't got that far, the button again */
            if (said == 0) {
                lineOpen(&l, &a, &b, &kShapes[0], 0);
                portFcAsk(&a.c, 0, 0);
                lineRun(&l, 2000);
                lineClose(&l);
                CHECK(agreeOn(&a, &b, 1) && count(&a, FC_ASKED) <= 1);
            }
            if (whole) {
                break;
            }
        }
    }
    fprintf(stderr,
            "link cut after each message, both restarted, a second meeting: lists agree %d of %d (%d were unfinished, %d "
            "cut before the second yes)\n",
            good, total, unfinished, before);
}

static void testRefusals(void) {
    static Dev a, b, x;
    static Line l;
    int i;
    char code[FC_CODE + 1], again[FC_CODE + 1];
    uint32_t id;
    /* Not now */
    devWipe(&a, "ZqAnna");
    devWipe(&b, "ZqBela");
    lineOpen(&l, &a, &b, &kShapes[0], 0);
    l.autoYes[1] = 0;
    portFcAsk(&a.c, 0, 0);
    lineRun(&l, 1000);
    CHECK(portFcQuestion(&b.c, 0));
    portFcAnswer(&b.c, 0, 0, 0);
    lineRun(&l, 60000);
    CHECK(!portFcQuestion(&b.c, 0) && b.c.rows == 0 && count(&a, FC_ASKED) == 1 && count(&a, FC_FRIEND) == 0);
    CHECK(!portFcRoomCode(&a.c, a.c.row[0].id, 0, code));
    /* a second thought: the button is the yes */
    CHECK(portFcAsk(&b.c, 0, 0) == FC_OK);
    lineRun(&l, 2000);
    CHECK(agreeOn(&a, &b, 1));
    CHECK(portFcAsk(&a.c, 0, 0) == FC_E_ALREADY);
    lineClose(&l);
    /* one removes the other, still together, and they add each other again: one entry each, a new room */
    id = friendOf(&a);
    CHECK(portFcRoomCode(&a.c, id, 0, code) && portFcNeverList(&a.c, code) && !portFcNeverList(&a.c, "K7P2-QX9M"));
    lineOpen(&l, &a, &b, &kShapes[0], 0);
    lineRun(&l, 1000);
    CHECK(portFcWho(&a.c, 0) == id);
    CHECK(portFcRemove(&a.c, id) == FC_OK && portFcWho(&a.c, 0) == 0);
    CHECK(portFcAsk(&a.c, 0, 0) == FC_OK);
    lineRun(&l, 2000);
    CHECK(agreeOn(&a, &b, 1) && b.c.rows == 1 && a.c.rows == 1);
    CHECK(portFcRoomCode(&a.c, friendOf(&a), 0, again) && strcmp(code, again) != 0);
    lineClose(&l);
    /* removed while apart: the other finds out by nothing, and isn't let back by meeting */
    portFcRemove(&a.c, friendOf(&a));
    devRestart(&a);
    CHECK(a.c.rows == 0);
    lineOpen(&l, &a, &b, &kShapes[0], 0);
    lineRun(&l, 2000);
    CHECK(a.c.rows == 0 && portFcWho(&a.c, 0) == 0);
    /* added again, the player saying it's the same one */
    l.autoYes[1] = 0;
    portFcAsk(&a.c, 0, 0);
    lineRun(&l, 1000);
    CHECK(portFcSameName(&b.c, "ZqAnna", 0) == friendOf(&b));
    CHECK(portFcAnswer(&b.c, 0, 1, portFcSameName(&b.c, "ZqAnna", 0)) == FC_OK);
    lineRun(&l, 1000);
    CHECK(agreeOn(&a, &b, 1) && b.c.rows == 1);
    lineClose(&l);
    /* 0.7.0, and a session by address */
    devWipe(&x, "ZqOld");
    openOne(&x, 0, 1, "old", sBinding, sRoom, 0, 5, 0);
    CHECK(portFcAsk(&x.c, 0, 0) == FC_E_OLD);
    {
        uint8_t none[FC_BINDING] = {0};
        FcMsg m;
        openOne(&x, 0, 1, "addr", none, sRoom, 0, 5, 1);
        CHECK(portFcAsk(&x.c, 0, 0) == FC_E_LINK && !portFcNext(&x.c, 0, &m));
    }
    portFcLinkClose(&x.c, 0);
    /* the limit: 32, nobody dropped for a new one; unanswered asks make room */
    devWipe(&a, "ZqMany");
    for (i = 0; i < FC_MAX; i++) {
        char name[16];
        snprintf(name, sizeof(name), "ZqF%d", i);
        devWipe(&b, name);
        makeFriends(&a, &b);
    }
    CHECK(count(&a, FC_FRIEND) == FC_MAX);
    devWipe(&b, "ZqOneMore");
    lineOpen(&l, &a, &b, &kShapes[0], 0);
    lineRun(&l, 1000);
    CHECK(portFcAsk(&a.c, 0, 0) == FC_E_FULL);
    l.autoYes[0] = 0;
    portFcAsk(&b.c, 0, 0);
    lineRun(&l, 1000);
    CHECK(portFcQuestion(&a.c, 0) && portFcAnswer(&a.c, 0, 1, 0) == FC_E_FULL && count(&a, FC_FRIEND) == FC_MAX);
    lineClose(&l);
    CHECK(devRestart(&a) == FC_FILE_WHOLE && count(&a, FC_FRIEND) == FC_MAX);
    CHECK(portFcAt(&a.c, 0) != NULL && !strcmp(portFcAt(&a.c, 0)->name, "ZqF31") && portFcAt(&a.c, 31) != NULL &&
          portFcAt(&a.c, 32) == NULL);
    devWipe(&a, "ZqAsker");
    for (i = 0; i < 20; i++) {
        openOne(&a, 0, 1, i & 1 ? "ZqP" : "ZqQ", sBinding, sRoom, 0, 50 + (uint64_t)i, 1);
        CHECK(portFcAsk(&a.c, 0, 0) == FC_OK);
        portFcLinkClose(&a.c, 0);
    }
    CHECK(a.c.rows <= FC_ASKED_MAX);
    fprintf(stderr, "refusal, second thought, removed and added again, 0.7.0, by address, a full list: done\n");
}

/* a pair room: guest follows? ms until it's known */
static int pairRoom(Dev* host, Dev* guest, uint32_t pair, const Shape* s, int raw, int* ms) {
    static Line l;
    char code[FC_CODE + 1];
    int may;
    lineOpen(&l, host, guest, s, raw);
    CHECK(portFcRoomCode(&guest->c, pair, 0, code));
    portFcLinkClose(&host->c, 0);
    portFcLinkClose(&guest->c, 0);
    openOne(host, 0, 1, guest->name, sBinding, code, 0, 7, 1);
    openOne(guest, 0, 0, "ZqBela", sBinding, code, pair, 8, 1); /* (whoever hosts says it's Bela) */
    do {
        lineFrame(&l);
        may = portFcMayFollow(&guest->c, 0);
    } while (may == 0 && sNow - l.start < 60000);
    *ms = (int)(sNow - l.start);
    lineClose(&l);
    return may;
}

static void testProof(void) {
    static Dev a, b, x;
    static Line l;
    int s, raw, i, ms, k;
    devWipe(&a, "ZqAnna");
    devWipe(&b, "ZqBela");
    devWipe(&x, "ZqXeno");
    makeFriends(&a, &b);
    makeFriends(&a, &x); /* (a friend too, just not that one) */
    {
        uint32_t bela = portFcSameName(&a.c, "ZqBela", 0);
        for (raw = 0; raw < 2; raw++) {
            for (s = 0; s < 3; s++) {
                int yes = 0, no = 0, worst = 0, worstNo = 0;
                for (i = 0; i < 100; i++) {
                    yes += pairRoom(&b, &a, bela, &kShapes[s], raw, &ms) == 1;
                    worst = ms > worst ? ms : worst;
                    no += pairRoom(&x, &a, bela, &kShapes[s], raw, &ms) == -1;
                    worstNo = ms > worstNo ? ms : worstNo;
                }
                fprintf(stderr,
                        "pair room, %-5s %-22s the friend followed %d of 100, worst %d ms; another who knows the code never: "
                        "%d of 100, worst %d ms\n",
                        kShapes[s].name, raw ? "(lost, twice, mixed):" : "(the game's link):", yes, worst, no, worstNo);
                CHECK(yes == 100 && no == 100);
            }
        }
        /* a host that never says a word, and one that can't */
        {
            char code[FC_CODE + 1];
            uint64_t t0;
            portFcRoomCode(&a.c, bela, 0, code);
            openOne(&a, 0, 0, "ZqBela", sBinding, code, bela, 8, 0);
            CHECK(portFcMayFollow(&a.c, 0) == -1);
            openOne(&a, 0, 0, "ZqBela", sBinding, code, bela, 8, 1);
            t0 = sNow;
            /* the clock jumps an hour on and a day back: it still waits its ten seconds of frames */
            portFcTick(&a.c, sNow + 3600000);
            CHECK(portFcMayFollow(&a.c, 0) == 0);
            portFcTick(&a.c, 5);
            CHECK(portFcMayFollow(&a.c, 0) == 0);
            while (portFcMayFollow(&a.c, 0) == 0 && sNow - t0 < 60000) {
                sNow += 16;
                portFcTick(&a.c, sNow);
            }
            CHECK(portFcMayFollow(&a.c, 0) == -1 && sNow - t0 <= 10100);
            fprintf(stderr, "a silent host: left after %d ms, with clock jumps before\n", (int)(sNow - t0));
        }
        /* the tape of a real meeting played back, whole, to each side: the same room and code, a new link */
        {
            int followed = 0, known = 0;
            for (k = 0; k < 4; k++) {
                Dev* to = k & 1 ? &b : &a;
                lineOpen(&l, &b, &a, &kShapes[0], 0);
                lineRun(&l, 1500);
                CHECK(portFcWho(&a.c, 0) == bela);
                lineClose(&l);
                if (k & 2) {
                    newBinding(sBinding);
                }
                openOne(to, 0, to == &b, "ZqBela", sBinding, sRoom, to == &a ? bela : 0, 9, 1);
                for (i = 0; i < l.taped[to == &a ? 0 : 1]; i++) {
                    FcMsg m;
                    portFcHear(&to->c, 0, &l.tape[to == &a ? 0 : 1][i]);
                    portFcNext(&to->c, 0, &m);
                }
                followed += to == &a && portFcMayFollow(&to->c, 0) == 1;
                known += portFcWho(&to->c, 0) != 0;
                portFcLinkClose(&to->c, 0);
            }
            CHECK(followed == 0 && known == 0);
            /* its own messages sent back to it */
            openOne(&a, 0, 0, "ZqBela", sBinding, sRoom, bela, 9, 1);
            for (i = 0; i < 60; i++) {
                FcMsg m;
                if (portFcNext(&a.c, 0, &m)) {
                    portFcHear(&a.c, 0, &m);
                    m.a[0] ^= 1; /* (a number of its own, then the same tags) */
                    portFcHear(&a.c, 0, &m);
                }
            }
            CHECK(portFcWho(&a.c, 0) == 0);
            portFcLinkClose(&a.c, 0);
            /* in the middle, passing everything along between two links */
            {
                uint8_t one[FC_BINDING], two[FC_BINDING];
                int same;
                for (same = 0; same < 2; same++) {
                    newBinding(one);
                    newBinding(two);
                    openOne(&b, 0, 1, "ZqAnna", one, sRoom, 0, 9, 1);
                    openOne(&a, 0, 0, "ZqBela", same ? one : two, sRoom, bela, 9, 1);
                    for (i = 0; i < 100; i++) {
                        FcMsg m;
                        if (portFcNext(&b.c, 0, &m)) {
                            portFcHear(&a.c, 0, &m);
                        }
                        if (portFcNext(&a.c, 0, &m)) {
                            portFcHear(&b.c, 0, &m);
                        }
                    }
                    CHECK(portFcMayFollow(&a.c, 0) == (same ? 1 : -1));
                    portFcLinkClose(&a.c, 0);
                    portFcLinkClose(&b.c, 0);
                }
            }
            fprintf(stderr, "a taped meeting played back, its own words sent back, someone in the middle: nobody proved\n");
        }
    }
}

/* anything at all from the other side, mixed into a real meeting */
static void testHostile(void) {
    static Dev a, b, x;
    static Line l;
    long sent = 0, read = 0;
    int round, i, faked = 0;
    devWipe(&a, "ZqAnna");
    devWipe(&b, "ZqBela");
    makeFriends(&a, &b);
    for (round = 0; round < 400; round++) {
        const uint32_t bela = friendOf(&a);
        int rows = a.c.rows;
        devWipe(&x, "ZqBela");
        lineOpen(&l, &x, &a, &kShapes[0], 0);
        portFcLinkClose(&a.c, 0);
        openOne(&a, 0, 0, "ZqBela", sBinding, sRoom, bela, 1 + rnd() % 3, 1);
        l.autoYes[1] = 0;
        for (i = 0; i < 300; i++) {
            FcMsg m;
            int k;
            if (l.taped[0] > 0 && below(2)) {
                m = l.tape[0][below(l.taped[0])];
                m.a[below(16)] ^= (uint8_t)(1 << below(8));
            } else if (l.taped[1] > 0 && below(2)) {
                m = l.tape[1][below(l.taped[1])];
            } else {
                for (k = 0; k < 16; k++) {
                    m.a[k] = (uint8_t)rnd();
                    m.b[k] = (uint8_t)rnd();
                }
                if (!below(4)) {
                    memset(below(2) ? m.a : m.b, 0, 16);
                }
            }
            if (below(2)) {
                m.step = (uint8_t)(below(4) ? 1 + below(5) : rnd());
            }
            if (below(3) == 0) {
                lineFrame(&l);
            }
            if (round & 1) { /* (as if the count of bad ones never shut it up: every message is really read) */
                a.c.link[0].deaf = a.c.link[0].bad = 0;
                a.c.link[0].heard = 0;
            }
            read += !a.c.link[0].deaf;
            portFcHear(&a.c, 0, &m);
            portFcHear(&a.c, below(6) - 1, &m);
            sent += 2;
        }
        faked += portFcWho(&a.c, 0) != 0 || portFcMayFollow(&a.c, 0) == 1;
        CHECK(a.c.rows == rows && count(&a, FC_FRIEND) == 1 && friendOf(&a) == bela);
        lineClose(&l);
    }
    CHECK(faked == 0);
    fprintf(stderr, "%ld wrong or hostile messages, %ld read past the limit's check: no entry changed, nobody proved %s\n", sent,
            read, faked ? "(FAILED)" : "");
}

static void testNames(void) {
    static Dev a;
    char out[FC_NAME], name[64];
    int i, k, seen = 0;
    static char made[400][FC_NAME];
    portFcCleanName("Kylie", out, sizeof(out));
    CHECK(!strcmp(out, "Kylie"));
    portFcCleanName("<b>Ky\nlie{x}\x7f", out, sizeof(out));
    CHECK(!strcmp(out, "bKyliex"));
    portFcCleanName("ab\xE2\x80\xAE"
                    "cd\xE2\x80\x8B\xF0\x9F\x8D\x84",
                    out, sizeof(out));
    CHECK(!strcmp(out, "abcd\xF0\x9F\x8D\x84"));
    portFcCleanName("\xC0\xAF\xED\xA0\x80\xFF\xE2\x82", out, sizeof(out));
    CHECK(!strcmp(out, "Player"));
    portFcCleanName(NULL, out, sizeof(out));
    CHECK(!strcmp(out, "Player"));
    portFcCleanName("1234567890123456789012345678\xE3\x82\xAB\xE3\x82\xAB", out, sizeof(out));
    CHECK(!strcmp(out, "1234567890123456789012345678\xE3\x82\xAB"));
    for (i = 0; i < 20000; i++) {
        for (k = 0; k < 63; k++) {
            name[k] = (char)(below(3) ? 0x80 | rnd() : rnd());
        }
        name[63] = '\0';
        portFcCleanName(name, out, (size_t)(8 + below(25)));
        CHECK(strlen(out) > 0 && strlen(out) < FC_NAME);
    }
    for (i = 0; i < 400; i++) {
        CHECK(portFcMadeUpName(made[i], FC_NAME) && strlen(made[i]) <= 16);
        for (k = 0; k < i && strcmp(made[k], made[i]); k++) {
        }
        seen += k == i;
    }
    CHECK(seen > 250);
    CHECK(portFcPrivatePath("files/friends_private/friends.txt.prev") && portFcPrivatePath("C:\\u\\Friends_Private") &&
          !portFcPrivatePath("friends.txt") && !portFcPrivatePath("friends_private2/x") && !portFcPrivatePath(NULL));
    devWipe(&a, "ZqAnna");
    portFcOpen(&a.c, a.dir);
    /* the door, by session number */
    portFcDoorNew(&a.c);
    CHECK(portFcDoorAdmit(&a.c, 11) == FC_DOOR_OPEN);
    portFcDoorLetIn(&a.c, 11);
    portFcDoorLetIn(&a.c, 12);
    portFcDoorRemove(&a.c, 12, 1);
    CHECK(portFcDoorAdmit(&a.c, 11) == FC_DOOR_OPEN && portFcDoorAdmit(&a.c, 12) == FC_DOOR_SHUT);
    CHECK(portFcDoorAdmit(&a.c, 13) == FC_DOOR_SHUT && portFcDoorAdmit(&a.c, 0) == FC_DOOR_SHUT); /* (started again) */
    portFcDoorLetIn(&a.c, 13);
    CHECK(portFcDoorAdmit(&a.c, 13) == FC_DOOR_SHUT);
    portFcDoorShut(&a.c, 0);
    CHECK(portFcDoorAdmit(&a.c, 13) == FC_DOOR_OPEN && portFcDoorAdmit(&a.c, 12) == FC_DOOR_SHUT);
    /* mute: a stranger for this run */
    portFcMute(&a.c, -1, 77, 1);
    CHECK(portFcMuted(&a.c, -1, 77) && !portFcMuted(&a.c, -1, 78) && !portFcMuted(&a.c, -1, 0));
    portFcMute(&a.c, -1, 77, 0);
    CHECK(!portFcMuted(&a.c, -1, 77));
    fprintf(stderr, "names, the door, mute: done (%d different names in 400)\n", seen);
}

static void testMuteFriend(void) {
    static Dev a, b, x;
    static Line l;
    devWipe(&a, "ZqAnna");
    devWipe(&b, "ZqBela");
    makeFriends(&a, &b);
    lineOpen(&l, &a, &b, &kShapes[0], 0);
    lineRun(&l, 1000);
    portFcMute(&a.c, 0, a.c.link[0].session, 1);
    lineClose(&l);
    devRestart(&a);
    lineOpen(&l, &b, &a, &kShapes[0], 0);
    lineRun(&l, 1000);
    CHECK(portFcMuted(&a.c, 0, a.c.link[0].session)); /* (another evening, another session number) */
    portFcPlayed(&a.c, 0, "Zq\nNew", 1700000000);
    lineRun(&l, 6000);
    lineClose(&l);
    devRestart(&a);
    CHECK(a.c.rows == 1 && !strcmp(a.c.row[0].name, "ZqNew") && a.c.row[0].last == 1700000000 && a.c.row[0].muted);
    /* a muted stranger's question never shows */
    devWipe(&x, "ZqXeno");
    lineOpen(&l, &a, &x, &kShapes[0], 0);
    portFcMute(&a.c, 0, a.c.link[0].session, 1);
    portFcAsk(&x.c, 0, 0);
    lineRun(&l, 3000);
    CHECK(!portFcQuestion(&a.c, 0) && a.c.rows == 1);
    lineClose(&l);
}

/* the file: damage, a disk that fails at each step, one that can't be read, a newer version's */
static void testFile(void) {
    static Dev a, b;
    static char good[40000], text[40000];
    char path[900], prev[900];
    size_t n;
    FILE* f;
    int i, at, kind, lost = 0, tried = 0, whole = 0;
    devWipe(&a, "ZqAnna");
    for (i = 0; i < 5; i++) {
        char name[16];
        snprintf(name, sizeof(name), "ZqF%d", i);
        devWipe(&b, name);
        makeFriends(&a, &b);
    }
    devPath(&a, "", path, sizeof(path));
    devPath(&a, ".prev", prev, sizeof(prev));
    f = portFopen(path, "rb");
    n = f != NULL ? fread(good, 1, sizeof(good), f) : 0;
    if (f != NULL) {
        fclose(f);
    }
    CHECK(n > 500);
    /* the file damaged, its copy whole: nothing lost. Both damaged: no crash, the rest saved */
    for (i = 0; i < 3000; i++) {
        size_t len = n, k;
        const int both = i % 3 == 0;
        memcpy(text, good, n);
        switch (below(4)) {
            case 0:
                len = (size_t)below((int)n);
                break;
            case 1:
                for (k = 0; k < 8; k++) {
                    text[below((int)n)] = (char)rnd();
                }
                break;
            case 2:
                memset(text + below((int)n / 2), below(2) ? 0 : 'f', (size_t)below((int)n / 2));
                break;
            default:
                for (k = 0; k < len; k++) {
                    text[k] = (char)rnd();
                }
                break;
        }
        f = portFopen(path, "wb");
        fwrite(text, 1, len, f);
        fclose(f);
        f = portFopen(prev, "wb");
        fwrite(both ? text : good, 1, both ? len : n, f);
        fclose(f);
        portFcOpen(&a.c, a.dir);
        CHECK(a.c.rows <= FC_MAX && (both || a.c.rows == 5));
        lost += !both && a.c.rows != 5;
        whole += both && a.c.rows > 0;
        if (a.c.rows > 0) {
            char code[FC_CODE + 1];
            portFcRoomCode(&a.c, a.c.row[0].id, 0, code);
        }
        CHECK(portFcAt(&a.c, a.c.rows) == NULL);
    }
    fprintf(stderr, "3000 damaged files: %d lost an entry with a good copy; with both damaged %d of 1000 kept some\n", lost,
            whole);
    /* a lie with every check right: made by hand */
    f = portFopen(path, "wb");
    fwrite(good, 1, n, f);
    fclose(f);
    f = portFopen(prev, "wb");
    fwrite(good, 1, n, f);
    fclose(f);
    /* every step of a save failing, and the game dying there */
    for (kind = DISK_NO_OPEN; kind <= DISK_DIES; kind++) {
        if (kind == DISK_NO_READ) {
            continue;
        }
        for (at = 0; at < 14; at++) {
            uint32_t id;
            int left, ok;
            disk(DISK_OK, -1);
            f = portFopen(path, "wb");
            fwrite(good, 1, n, f);
            fclose(f);
            f = portFopen(prev, "wb");
            fwrite(good, 1, n, f);
            fclose(f);
            CHECK(portFcOpen(&a.c, a.dir) == FC_FILE_WHOLE && a.c.rows == 5);
            id = portFcAt(&a.c, 0)->id;
            disk(kind, at);
            ok = portFcRemove(&a.c, id) == FC_OK;
            CHECK(a.c.rows == 4 && portFcSaved(&a.c) == ok);
            if (!sDead) {
                /* (the disk is well again: saved by itself) */
                disk(DISK_OK, -1);
                for (i = 0; i < 700; i++) {
                    portFcTick(&a.c, sNow += 16);
                }
                CHECK(portFcSaved(&a.c));
                ok = 1;
            }
            disk(DISK_OK, -1);
            memset(&a.c, 0, sizeof(a.c));
            left = portFcOpen(&a.c, a.dir) != FC_FILE_WHOLE ? -1 : a.c.rows;
            tried++;
            CHECK(ok ? left == 4 : (left == 4 || left == 5));
        }
    }
    /* a full disk while friends are made: nobody is a friend on one side for good */
    for (at = 0; at < 24; at++) {
        static Line l;
        devWipe(&a, "ZqAnna");
        devWipe(&b, "ZqBela");
        disk(DISK_FULL, at);
        lineOpen(&l, &a, &b, &kShapes[0], 0);
        if (portFcAsk(&a.c, 0, 0) == FC_E_FILE) {
            CHECK(a.c.rows == 0);
            portFcAsk(&a.c, 0, 0);
        }
        lineRun(&l, 9000);
        lineClose(&l);
        disk(DISK_OK, -1);
        devRestart(&a);
        devRestart(&b);
        lineOpen(&l, &a, &b, &kShapes[0], 0);
        lineRun(&l, 2000);
        lineClose(&l);
        CHECK(agreeOn(&a, &b, 1));
        tried++;
    }
    /* there but not readable: never written over */
    devWipe(&a, "ZqAnna");
    devWipe(&b, "ZqBela");
    makeFriends(&a, &b);
    disk(DISK_NO_READ, -1);
    CHECK(devRestart(&a) == FC_FILE_BLOCKED);
    openOne(&a, 0, 1, "ZqNew", sBinding, sRoom, 0, 5, 1);
    CHECK(portFcAsk(&a.c, 0, 0) == FC_E_FILE);
    portFcLinkClose(&a.c, 0);
    disk(DISK_OK, -1);
    for (i = 0; i < 700; i++) {
        portFcTick(&a.c, sNow += 16);
    }
    CHECK(a.c.rows == 1 && count(&a, FC_FRIEND) == 1);
    /* the same while someone asks and the yes is pressed every frame (another program held the file for a moment) */
    {
        static Dev x;
        static Line l;
        devWipe(&x, "ZqXeno");
        disk(DISK_NO_READ, -1);
        CHECK(devRestart(&a) == FC_FILE_BLOCKED);
        lineOpen(&l, &x, &a, &kShapes[0], 0);
        portFcAsk(&x.c, 0, 0);
        lineRun(&l, 2000);
        CHECK(a.c.rows == 0);
        disk(DISK_OK, -1);
        lineRun(&l, 8000);
        lineClose(&l);
        CHECK(count(&a, FC_FRIEND) == 2 && agreeOn(&x, &x, 1));
        devRestart(&a);
        CHECK(count(&a, FC_FRIEND) == 2);
        devWipe(&a, "ZqAnna");
        makeFriends(&a, &b);
    }
    /* a newer Paper Cut's */
    devPath(&a, "", path, sizeof(path));
    f = portFopen(path, "wb");
    fprintf(f, "paper-cut-friends 2 bc86f19e\nsomething new\n");
    fclose(f);
    CHECK(devRestart(&a) == FC_FILE_NEWER);
    openOne(&a, 0, 1, "ZqNew", sBinding, sRoom, 0, 5, 1);
    CHECK(portFcAsk(&a.c, 0, 0) == FC_E_FILE);
    portFcClose(&a.c);
    f = portFopen(path, "rb");
    n = fread(text, 1, sizeof(text), f);
    fclose(f);
    CHECK(n == 43 && !memcmp(text, "paper-cut-friends 2 bc86f19e\nsomething new\n", 43));
    fprintf(stderr, "a disk that fails or a game that dies at each step of a save, %d ways: the old list or the new, whole\n",
            tried);
}

/* ---- "Play with Kylie" on a stand-in relay: one host a room, answers after `lag` ---- */
typedef struct {
    int host; /* who hosts: -1 nobody, 2 a socket left behind by a game that died */
    int hostAge;
} Relay;
typedef struct {
    FcJoin j;
    int ask, at, tries; /* what the relay was asked and when its answer comes */
} Caller;

static void callerStep(Caller* p, Relay* r, int me, int lag) {
    int todo = portFcJoinTick(&p->j, sNow);
    if (todo == FC_DO_LEAVE) {
        p->ask = FC_DO_NOTHING;
        if (r->host == me) {
            r->host = -1;
        }
    } else if (todo != FC_DO_NOTHING) {
        p->ask = todo;
        p->at = lag;
        p->tries++;
    }
    if (p->ask == FC_DO_NOTHING || --p->at > 0) {
        return;
    }
    if (p->ask == FC_DO_HOST || p->ask == FC_DO_RESUME) { /* (a place to come back to is the host's here) */
        p->ask = FC_DO_NOTHING;
        if (r->host >= 0) {
            portFcJoinEvent(&p->j, FC_EV_TAKEN);
        } else {
            r->host = me;
            portFcJoinEvent(&p->j, FC_EV_OPENED);
        }
    } else if (r->host < 0 || r->host == me) {
        p->ask = FC_DO_NOTHING;
        portFcJoinEvent(&p->j, FC_EV_NO_HOST);
    } else if (r->host == 2) {
        p->at = 10000 / 16; /* (KEY_WAIT_MS: in again, no answer) */
        portFcJoinEvent(&p->j, FC_EV_KEY_SILENT);
    } else {
        p->ask = FC_DO_NOTHING;
        portFcJoinEvent(&p->j, FC_EV_LINKED);
        portFcJoinEvent(&p->j, FC_EV_PROVED);
    }
}

static void testJoin(void) {
    int run, f, one = 0, worst = 0, back[2] = {0, 0};
    for (run = 0; run < 500; run++) { /* both press at once, then both press "Open the room" */
        Relay r = {-1, 0};
        Caller p[2];
        int pressed[2] = {0, 0}, k;
        memset(p, 0, sizeof(p));
        portFcJoinBegin(&p[0].j, 0, sNow);
        portFcJoinBegin(&p[1].j, 0, sNow);
        for (f = 0; f < 4000 && !(p[0].j.state == FC_JOIN_IN && p[1].j.state == FC_JOIN_IN); f++) {
            sNow += 16;
            for (k = 0; k < 2; k++) {
                callerStep(&p[k], &r, k, 1 + below(12));
                if (p[k].j.state == FC_JOIN_NOBODY && !below(20)) {
                    pressed[k]++;
                    portFcJoinEvent(&p[k].j, FC_EV_PRESS_OPEN);
                }
            }
        }
        one += p[0].j.state == FC_JOIN_IN && p[1].j.state == FC_JOIN_IN && (r.host == 0 || r.host == 1);
        worst = f * 16 > worst ? f * 16 : worst;
    }
    CHECK(one == 500);
    fprintf(stderr, "both press at once: one host and one guest %d of 500, worst %d ms\n", one, worst);
    /* the host's game died: its place is still held for 5 or 60 s, then free */
    for (run = 0; run < 2; run++) {
        Relay r = {2, 0};
        Caller p;
        int asks = 0;
        const int held = run ? 60000 : 5000;
        memset(&p, 0, sizeof(p));
        portFcJoinBegin(&p.j, 0, sNow);
        for (f = 0; f < 20000 && p.j.state != FC_JOIN_IN; f++) {
            sNow += 16;
            if (f * 16 > held && r.host == 2) {
                r.host = -1;
            }
            callerStep(&p, &r, 0, 5);
            if (p.j.state == FC_JOIN_NOBODY) {
                asks++;
                portFcJoinEvent(&p.j, FC_EV_PRESS_OPEN);
            }
        }
        back[run] = f * 16;
        CHECK(p.j.state == FC_JOIN_IN && r.host == 0 && p.tries < 20);
        fprintf(stderr, "a dead host's place held %d s: the room open again after %d ms, asked %d times, %d tries\n",
                held / 1000, back[run], asks, p.tries);
    }
    /* any events at all, no presses: it always comes to rest, and never tries more than 4 times */
    for (run = 0; run < 20000; run++) {
        FcJoin j;
        int tries = 0, todo;
        portFcJoinBegin(&j, below(2), sNow);
        for (f = 0; f < 40; f++) {
            if (!below(3)) {
                portFcJoinEvent(&j, below(4) ? below(FC_EV_FAILED + 1) : FC_EV_KEY_SILENT);
            }
            sNow += (uint64_t)below(500);
            todo = portFcJoinTick(&j, sNow);
            tries += todo == FC_DO_JOIN || todo == FC_DO_HOST || todo == FC_DO_RESUME;
        }
        for (; f < 800; f++) {
            todo = portFcJoinTick(&j, sNow += 500);
            tries += todo == FC_DO_JOIN || todo == FC_DO_HOST || todo == FC_DO_RESUME;
        }
        CHECK(tries <= 4 && (j.state == FC_JOIN_IN || j.state == FC_JOIN_NOBODY || j.state == FC_JOIN_STRANGER));
    }
    {
        FcJoin j;
        portFcJoinBegin(&j, 0, sNow);
        CHECK(portFcJoinTick(&j, sNow) == FC_DO_JOIN);
        portFcJoinEvent(&j, FC_EV_LINKED);
        portFcJoinEvent(&j, FC_EV_NOT_THEM);
        CHECK(j.state == FC_JOIN_STRANGER && portFcJoinTick(&j, sNow) == FC_DO_LEAVE);
        portFcJoinBegin(&j, 0, sNow);
        portFcJoinEvent(&j, FC_EV_NO_HOST);
        portFcJoinEvent(&j, FC_EV_PRESS_WAIT);
        portFcJoinTick(&j, sNow += 1ull << 40); /* (a clock that jumps doesn't end the wait) */
        CHECK(j.state == FC_JOIN_WAIT);
        portFcJoinEvent(&j, FC_EV_PRESS_CANCEL);
        CHECK(j.state == FC_JOIN_IDLE);
    }
}

static void testCodes(void) {
    static Dev a, b;
    static int seen[8][32];
    static const char kChars[] = "23456789ABCDEFGHJKMNPQRSTUVWXYZ";
    char first[FC_CODE + 1], again[FC_CODE + 1], alt[FC_CODE + 1];
    int i, k, worst = 0;
    devWipe(&a, "ZqAnna");
    devWipe(&b, "ZqBela");
    makeFriends(&a, &b);
    portFcRoomCode(&a.c, friendOf(&a), 0, first);
    for (i = 0; i < 3; i++) { /* three evenings */
        devRestart(&a);
        portFcRoomCode(&a.c, friendOf(&a), 0, again);
        CHECK(!strcmp(first, again));
    }
    CHECK(portFcRoomCode(&a.c, friendOf(&a), 1, alt) && strcmp(first, alt) && portFcNeverList(&a.c, alt));
    CHECK(!portFcRoomCode(&a.c, 99, 0, again) && again[0] == '\0');
    for (i = 0; i < 31000; i++) {
        for (k = 0; k < FC_HALF; k++) {
            a.c.row[0].mine[k] = (uint8_t)rnd();
        }
        portFcRoomCode(&a.c, a.c.row[0].id, 0, again);
        for (k = 0; k < 8; k++) {
            seen[k][strchr(kChars, again[k]) - kChars]++;
        }
    }
    for (k = 0; k < 8; k++) {
        for (i = 0; i < 31; i++) {
            const int off = abs(seen[k][i] - 1000);
            worst = off > worst ? off : worst;
        }
    }
    CHECK(worst < 180);
    fprintf(stderr, "one room for a pair, the same three evenings; 31000 codes: each character 1000 times, at most %d off\n",
            worst);
}

/* ---- pressing Add at awkward moments ---- */

/* the same one friend on both sides, and nothing half-finished or asked left over */
static int cleanPair(Dev* a, Dev* b) {
    return agreeOn(a, b, 1) && a->c.rows == 1 && b->c.rows == 1;
}

static void testAgain(void) {
    static Dev a, b, x;
    static Line l;
    int s, i, k, yes, clean = 0, runs = 0;
    /* an ask taken back and made again, before or after their yes, up to three times: their one yes is enough */
    for (s = 0; s < 3; s++) {
        for (k = 1; k <= 3; k++) {
            for (yes = 0; yes < 2; yes++) {
                devWipe(&a, "ZqAnna");
                devWipe(&b, "ZqBela");
                lineOpen(&l, &a, &b, &kShapes[s], 0);
                l.autoYes[1] = 0;
                portFcAsk(&a.c, 0, 0);
                lineRun(&l, 5000);
                CHECK(portFcQuestion(&b.c, 0));
                for (i = 0; i < k; i++) {
                    if (yes && i == 0) {
                        CHECK(portFcAnswer(&b.c, 0, 1, 0) == FC_OK); /* (it crosses with the taking back) */
                    }
                    CHECK(a.c.rows == 1 && portFcRemove(&a.c, a.c.row[0].id) == FC_OK);
                    if (yes) {
                        lineRun(&l, 60000); /* (every repeat of that yes comes to nothing) */
                    }
                    CHECK(portFcAsk(&a.c, 0, 0) == FC_OK);
                    if (!yes) {
                        lineRun(&l, 60000);
                    }
                }
                if (!yes) {
                    CHECK(portFcQuestion(&b.c, 0) && portFcAnswer(&b.c, 0, 1, 0) == FC_OK);
                }
                lineRun(&l, 8000);
                runs++;
                clean += cleanPair(&a, &b) && !a.c.link[0].deaf && !b.c.link[0].deaf;
                CHECK(cleanPair(&a, &b) && !a.c.link[0].deaf && !b.c.link[0].deaf);
                lineClose(&l);
                if (yes) {
                    break; /* (taken back once: from then on they're friends) */
                }
            }
        }
    }
    fprintf(stderr, "an ask taken back and made again: friends, nothing left over, %d of %d\n", clean, runs);
    /* "Not now" stays that when they take it back and ask again; a second thought still works */
    devWipe(&a, "ZqAnna");
    devWipe(&b, "ZqBela");
    lineOpen(&l, &a, &b, &kShapes[0], 0);
    l.autoYes[1] = 0;
    portFcAsk(&a.c, 0, 0);
    lineRun(&l, 1000);
    portFcAnswer(&b.c, 0, 0, 0);
    portFcRemove(&a.c, a.c.row[0].id);
    portFcAsk(&a.c, 0, 0);
    lineRun(&l, 5000);
    CHECK(!portFcQuestion(&b.c, 0) && b.c.rows == 0);
    CHECK(portFcAsk(&b.c, 0, 0) == FC_OK);
    lineRun(&l, 2000);
    CHECK(cleanPair(&a, &b));
    lineClose(&l);
    /* taken back for good, and a yes to it: their button asks anew, and the dead entry goes */
    devWipe(&a, "ZqAnna");
    devWipe(&b, "ZqBela");
    lineOpen(&l, &a, &b, &kShapes[0], 0);
    l.autoYes[1] = 0;
    portFcAsk(&a.c, 0, 0);
    lineRun(&l, 1000);
    portFcRemove(&a.c, a.c.row[0].id);
    portFcAnswer(&b.c, 0, 1, 0);
    lineRun(&l, 90000);
    CHECK(a.c.rows == 0 && count(&b, FC_PENDING) == 1);
    CHECK(portFcAsk(&b.c, 0, 0) == FC_OK);
    lineRun(&l, 2000);
    CHECK(cleanPair(&a, &b));
    lineClose(&l);
    /* both ask, one takes theirs back as they cross, then says yes to the other's: in the same meeting, or cut there */
    for (i = 0; i < 40; i++) {
        devWipe(&a, "ZqAnna");
        devWipe(&b, "ZqBela");
        lineOpen(&l, &a, &b, &kShapes[1], 0);
        l.autoYes[0] = l.autoYes[1] = 0;
        lineRun(&l, 1000);
        portFcAsk(&a.c, 0, 0);
        portFcAsk(&b.c, 0, 0);
        lineFrame(&l);
        lineFrame(&l);
        CHECK(portFcRemove(&a.c, a.c.row[0].id) == FC_OK);
        while (!portFcQuestion(&a.c, 0) && sNow - l.start < 20000) {
            lineFrame(&l);
        }
        CHECK(count(&b, FC_PENDING) == 1 || lineRun(&l, 400)); /* (their game: both pressed, so both said yes) */
        CHECK(portFcAnswer(&a.c, 0, 1, 0) == FC_OK);
        lineRun(&l, i < 20 ? 3000 : (i - 20) * 16);
        lineClose(&l);
        if (i >= 20) {
            devRestart(&a);
            devRestart(&b);
            lineOpen(&l, &b, &a, &kShapes[1], 0);
            l.autoYes[0] = l.autoYes[1] = 0;
            lineRun(&l, 5000);
            lineClose(&l);
        }
        CHECK(cleanPair(&a, &b));
    }
    /* asks without end from a hostile one: a question at most, never an entry, and few writes */
    devWipe(&a, "ZqAnna");
    devWipe(&x, "ZqXeno");
    lineOpen(&l, &a, &x, &kShapes[0], 0);
    l.autoYes[0] = 0;
    lineRun(&l, 1000);
    for (i = 0; i < 100; i++) {
        FcMsg m;
        memset(&m, 0, sizeof(m));
        m.step = FC_ASK;
        for (k = 0; k < FC_HALF; k++) {
            m.a[k] = (uint8_t)(1 + below(255));
        }
        portFcHear(&a.c, 0, &m);
    }
    CHECK(a.c.rows == 0 && a.c.link[0].deaf);
    lineClose(&l);

    /* friends already, and Add pressed in the first frame (by one, the other, both): no question, no second entry */
    clean = runs = 0;
    for (s = 0; s < 3; s++) {
        for (i = 0; i < 30; i++) {
            int asked = 0, t;
            devWipe(&a, "ZqAnna");
            devWipe(&b, "ZqBela");
            makeFriends(&a, &b);
            lineOpen(&l, &a, &b, &kShapes[s], 0);
            l.autoYes[0] = l.autoYes[1] = 0;
            if (i % 3 != 1) {
                CHECK(portFcAsk(&a.c, 0, 0) == FC_OK);
            }
            if (i % 3 != 0) {
                CHECK(portFcAsk(&b.c, 0, 0) == FC_OK);
            }
            if (i >= 24) { /* (and the line stands still for 20 s right then) */
                for (t = 0; t < 400; t++) {
                    l.last[0] = l.last[1] = sNow + 20000;
                }
            }
            for (t = 0; t < 2500; t++) {
                lineFrame(&l);
                asked |= portFcQuestion(&a.c, 0) | portFcQuestion(&b.c, 0);
            }
            lineClose(&l);
            devRestart(&a);
            devRestart(&b);
            runs++;
            clean += cleanPair(&a, &b) && !asked;
            CHECK(cleanPair(&a, &b) && !asked);
        }
    }
    fprintf(stderr, "Add pressed before they know each other, friends already: still one entry each, no question, %d of %d\n",
            clean, runs);
    /* the first meeting cut after each message, and at the second Add is pressed in the first frame */
    clean = runs = 0;
    for (k = 0; k < 9; k++) { /* who asks first, times who presses at the second meeting */
        for (i = 0; i < 60; i++) {
            int whole, said;
            devWipe(&a, "ZqAnna");
            devWipe(&b, "ZqBela");
            lineOpen(&l, &a, &b, &kShapes[i % 3], 0);
            l.cutAfter = i;
            if (k / 3 != 1) {
                portFcAsk(&a.c, 0, 0);
            }
            if (k / 3 != 0) {
                portFcAsk(&b.c, 0, 0);
            }
            whole = lineRun(&l, 12000);
            lineClose(&l);
            devRestart(&a);
            devRestart(&b);
            said = count(&a, FC_PENDING) + count(&b, FC_PENDING) + count(&a, FC_FRIEND) + count(&b, FC_FRIEND);
            lineOpen(&l, &b, &a, &kShapes[i % 3], 0);
            if (k % 3 != 1) {
                portFcAsk(&a.c, 0, 0);
            }
            if (k % 3 != 0) {
                portFcAsk(&b.c, 0, 0);
            }
            lineRun(&l, 20000);
            lineClose(&l);
            runs++;
            /* (an ask that never got its yes stays as one) */
            yes = agreeOn(&a, &b, 1) && (said == 0 || (a.c.rows == 1 && b.c.rows == 1));
            clean += yes;
            CHECK(yes);
            if (whole) {
                break;
            }
        }
    }
    fprintf(stderr, "the first meeting cut after each message, Add pressed at once at the second: one friend each %d of %d\n",
            clean, runs);
}

/* evenings of presses, answers, cuts and restarts in any order: whoever is a friend is one on both sides */
static void testEvenings(void) {
    static Dev a, b;
    static Line l;
    int run, back, same[2] = {0, 0}, runs[2] = {0, 0};
    for (run = 0; run < 200; run++) {
        int meet, ok;
        back = run & 1; /* (with asks taken back: then a yes to one can stay unfinished) */
        devWipe(&a, "ZqAnna");
        devWipe(&b, "ZqBela");
        for (meet = 0; meet < 4; meet++) {
            Dev* host = below(2) ? &a : &b;
            int f, frames = below(4) ? below(400) : 1500;
            lineOpen(&l, host, host == &a ? &b : &a, &kShapes[below(3)], 0);
            l.autoYes[0] = l.autoYes[1] = 0;
            for (f = 0; f < frames; f++) {
                Dev* d = l.d[below(2)];
                if (!below(f < 5 ? 5 : 80)) {
                    portFcAsk(&d->c, 0, 0);
                }
                if (portFcQuestion(&d->c, 0) && !below(60)) {
                    portFcAnswer(&d->c, 0, below(4) != 0, 0);
                }
                if (back && !below(100) && d->c.link[0].askId != 0) {
                    portFcRemove(&d->c, d->c.link[0].askId);
                }
                lineFrame(&l);
            }
            lineClose(&l);
            if (below(2)) {
                devRestart(&a);
            }
            if (below(2)) {
                devRestart(&b);
            }
        }
        devRestart(&a);
        devRestart(&b);
        lineOpen(&l, &a, &b, &kShapes[0], 0);
        lineRun(&l, 15000);
        portFcAsk(&a.c, 0, 0);
        lineRun(&l, 15000);
        lineClose(&l);
        {
            char ca[FC_CODE + 1] = "", cb[FC_CODE + 1] = "";
            ok = count(&a, FC_FRIEND) == 1 && count(&b, FC_FRIEND) == 1 && portFcRoomCode(&a.c, friendOf(&a), 0, ca) &&
                 portFcRoomCode(&b.c, friendOf(&b), 0, cb) && !strcmp(ca, cb) &&
                 (back || count(&a, FC_PENDING) + count(&b, FC_PENDING) == 0);
        }
        runs[back]++;
        same[back] += ok;
        CHECK(ok);
    }
    fprintf(stderr, "four evenings of any presses, cuts and restarts, then one more: one friend each, the same room, %d of %d; "
                    "with asks taken back too %d of %d\n",
            same[0], runs[0], same[1], runs[1]);
}

/* two players of one name: the first one's unfinished add is still theirs */
static void testSameName(void) {
    static Dev a, b, x;
    static Line l;
    devWipe(&a, "ZqAnna");
    devWipe(&b, "ZqKylie");
    devWipe(&x, "ZqKylie2");
    snprintf(x.name, sizeof(x.name), "ZqKylie");
    lineOpen(&l, &a, &b, &kShapes[0], 0);
    l.autoYes[1] = 0;
    portFcAsk(&a.c, 0, 0);
    lineRun(&l, 1000);
    CHECK(portFcAnswer(&b.c, 0, 1, 0) == FC_OK); /* (and the link is gone before it arrives) */
    lineClose(&l);
    lineOpen(&l, &a, &x, &kShapes[0], 0);
    l.autoYes[1] = 0;
    lineRun(&l, 1000);
    CHECK(portFcAsk(&a.c, 0, 0) == FC_OK);
    lineRun(&l, 1000);
    lineClose(&l);
    lineOpen(&l, &a, &b, &kShapes[0], 0);
    l.autoYes[0] = l.autoYes[1] = 0;
    lineRun(&l, 10000);
    lineClose(&l);
    CHECK(agreeOn(&a, &b, 1) && count(&a, FC_ASKED) == 1 && x.c.rows == 0);
    /* one player asked twice over a dropped link, their game still the same run: no leftover once they say yes */
    devWipe(&a, "ZqAnna");
    devWipe(&b, "ZqBela");
    newBinding(sBinding);
    lineOpen(&l, &a, &b, &kShapes[0], 0);
    l.autoYes[1] = 0;
    openOne(&a, 0, 1, "ZqBela", sBinding, sRoom, 0, 4242, 1);
    portFcAsk(&a.c, 0, 0);
    lineRun(&l, 1000);
    lineClose(&l);
    lineOpen(&l, &a, &b, &kShapes[0], 0);
    openOne(&a, 0, 1, "ZqBela", sBinding, sRoom, 0, 4242, 1);
    lineRun(&l, 1000);
    portFcAsk(&a.c, 0, 0);
    lineRun(&l, 2000);
    lineClose(&l);
    CHECK(cleanPair(&a, &b));
    fprintf(stderr, "another player of the same name asked: the first one's add still finishes: done\n");
}

/* an evening with one, two and three friends: how often the list is written */
static void testPlayed(void) {
    static Dev a, g[FC_LINKS];
    static Line l[FC_LINKS];
    int k, i, t, names;
    for (names = 0; names < 2; names++) {
        for (k = 1; k <= FC_LINKS; k++) {
            uint32_t seq;
            int writes;
            char last[32] = "";
            devWipe(&a, "ZqHost");
            for (i = 0; i < k; i++) {
                char name[16];
                snprintf(name, sizeof(name), "ZqG%d", i);
                devWipe(&g[i], name);
                makeFriends(&a, &g[i]);
            }
            for (i = 0; i < k; i++) { /* (it opens the host's link 0 each time: the real ones after all of them) */
                lineOpen(&l[i], &a, &g[i], &kShapes[0], 0);
                l[i].link[0] = i;
            }
            for (i = 0; i < k; i++) {
                uint8_t binding[FC_BINDING];
                newBinding(binding);
                openOne(&a, i, 1, g[i].name, binding, sRoom, 0, 100 + (uint64_t)i, 1);
                openOne(&g[i], 0, 0, "ZqHost", binding, sRoom, 0, 200, 1);
            }
            for (t = 0; t < 100; t++) {
                for (i = 0; i < k; i++) {
                    lineFrame(&l[i]);
                }
            }
            for (i = 0; i < k; i++) {
                CHECK(portFcWho(&a.c, i) != 0);
            }
            seq = a.c.nextSeq;
            writes = sWrites;
            for (t = 0; t < 60 * 60 * 10; t++) { /* an hour */
                portFcTick(&a.c, sNow += 100);
                for (i = 0; t % 10 == 0 && i < k; i++) {
                    snprintf(last, sizeof(last), "ZqG%d%c", i, names ? 'a' + t / 10 % 2 : 'z');
                    portFcPlayed(&a.c, i, last, 1700000000 + t / 10);
                }
            }
            writes = sWrites - writes;
            fprintf(stderr, "an hour with %d friend%s%s: the list written %d times\n", k, k > 1 ? "s" : "",
                    names ? ", their names changing every second" : "", writes / 2);
            CHECK(writes / 2 <= 14 && writes >= 12 && a.c.nextSeq - seq <= (uint32_t)k);
            CHECK(portFcAt(&a.c, 0)->last >= 1700000000 + 2990 && portFcAt(&a.c, k - 1)->last >= 1700000000 + 2990);
            for (i = 0; i < k; i++) {
                lineClose(&l[i]);
            }
            devRestart(&a);
            for (i = 0; i < k; i++) { /* (the last name is kept, at the latest when the game ends) */
                snprintf(last, sizeof(last), "ZqG%d%c", i, names ? 'b' : 'z');
                CHECK(portFcSameName(&a.c, last, 0) != 0);
            }
        }
    }
}

/* a listed room open all evening: whoever still plays, or only just dropped out, is let back in after it's shut */
static void testDoor(void) {
    static Dev a;
    int i;
    devWipe(&a, "ZqHost");
    portFcDoorNew(&a.c);
    for (i = 0; i < 2; i++) { /* (one of 0.7.0 as well) */
        openOne(&a, i, 1, "ZqG", sBinding, sRoom, 0, 1 + (uint64_t)i, i);
        portFcDoorLetIn(&a.c, 1 + (uint64_t)i);
    }
    for (i = 0; i < 200; i++) {
        openOne(&a, 2, 1, "ZqV", sBinding, sRoom, 0, 100 + (uint64_t)i, 1);
        portFcDoorLetIn(&a.c, 100 + (uint64_t)i);
        portFcLinkClose(&a.c, 2);
    }
    portFcLinkClose(&a.c, 0); /* (their Wi-Fi) */
    for (i = 0; i < 20; i++) {
        portFcDoorLetIn(&a.c, 500 + (uint64_t)i);
    }
    portFcDoorRemove(&a.c, 519, 1);
    CHECK(portFcDoorAdmit(&a.c, 1) == FC_DOOR_OPEN && portFcDoorAdmit(&a.c, 2) == FC_DOOR_OPEN);
    CHECK(portFcDoorAdmit(&a.c, 519) == FC_DOOR_SHUT && portFcDoorAdmit(&a.c, 100) == FC_DOOR_SHUT &&
          portFcDoorAdmit(&a.c, 9999) == FC_DOOR_SHUT);
    /* one removed isn't known again because their link closes after it */
    portFcDoorRemove(&a.c, 2, 1);
    portFcLinkClose(&a.c, 1);
    CHECK(portFcDoorAdmit(&a.c, 2) == FC_DOOR_SHUT);
    fprintf(stderr, "220 visitors, then shut: those who still play are let back in: done\n");
}

/* the join machine: the friend hosts already when this game comes back as the host; Cancel in the frame a try ends */
static void testJoinEdges(void) {
    static const int kPress[2] = {FC_EV_PRESS_CANCEL, FC_EV_PRESS_OPEN};
    FcJoin j;
    int i, ev, todo;
    {
        Relay r = {1, 0};
        Caller p;
        memset(&p, 0, sizeof(p));
        portFcJoinBegin(&p.j, 1, sNow);
        for (i = 0; i < 2000 && p.j.state != FC_JOIN_IN && p.j.state != FC_JOIN_NOBODY; i++) {
            sNow += 16;
            callerStep(&p, &r, 0, 5);
        }
        CHECK(p.j.state == FC_JOIN_IN && r.host == 1 && p.tries == 2);
        r.host = -1; /* (nobody there: its own place again) */
        memset(&p, 0, sizeof(p));
        portFcJoinBegin(&p.j, 1, sNow);
        for (i = 0; i < 2000 && p.j.state != FC_JOIN_IN && p.j.state != FC_JOIN_NOBODY; i++) {
            sNow += 16;
            callerStep(&p, &r, 0, 5);
        }
        CHECK(p.j.state == FC_JOIN_IN && r.host == 0 && p.tries == 1);
    }
    for (ev = 0; ev <= FC_EV_FAILED; ev++) {
        for (i = 0; i < 2; i++) {
            portFcJoinBegin(&j, 0, sNow);
            portFcJoinTick(&j, sNow);
            portFcJoinEvent(&j, FC_EV_LINKED);
            portFcJoinEvent(&j, ev);
            portFcJoinEvent(&j, kPress[i]);
            if (j.state == FC_JOIN_IN || j.state == FC_JOIN_PROOF) {
                continue; /* (they're in, or it goes on: nothing to leave) */
            }
            todo = portFcJoinTick(&j, sNow);
            CHECK(todo == FC_DO_LEAVE);
            todo = portFcJoinTick(&j, sNow);
            CHECK(todo == (j.state == FC_JOIN_HOST ? FC_DO_HOST : FC_DO_NOTHING));
        }
    }
    fprintf(stderr, "coming back to a room the friend hosts by now; Cancel in the frame a try ends: done\n");
}

static void testLog(const char* logPath) {
    static char log[1 << 24];
    FILE* f;
    size_t n;
    int i, found = 0;
    fflush(stdout);
    f = portFopen(logPath, "rb");
    n = f != NULL ? fread(log, 1, sizeof(log) - 1, f) : 0;
    if (f != NULL) {
        fclose(f);
    }
    log[n] = '\0';
    CHECK(n > 1000 && strstr(log, "[friends]") != NULL);
    for (i = 0; i < sSecretCount; i++) {
        if (strcmp(sSecrets[i], "00000000000000000000000000000000") != 0) {
            found += strstr(log, sSecrets[i]) != NULL;
        }
    }
    found += strstr(log, "Zq") != NULL;
    CHECK(found == 0 && sSecretCount > 500);
    fprintf(stderr, "the log, %u bytes, searched for %d secrets, codes and the names: %d found\n", (unsigned)n, sSecretCount,
            found);
}

int main(int argc, char** argv) {
    static Dev a;
    if (argc > 2 && (!strcmp(argv[1], "save") || !strcmp(argv[1], "check"))) {
        snprintf(a.dir, sizeof(a.dir), "%s", argv[2]);
        portMkdir(a.dir);
        sSync = 1;
        portFcOpen(&a.c, a.dir);
        if (argv[1][0] == 'c') {
            return a.c.file == FC_FILE_WHOLE && a.c.rows == FC_ASKED_MAX ? 0 : 1;
        }
        newBinding(sBinding);
        for (;;) { /* (an ask nobody answers: one entry gone, one new, saved) */
            char name[16];
            snprintf(name, sizeof(name), "ZqS%u", rnd() % 100000);
            openOne(&a, 0, 1, name, sBinding, sRoom, 0, 5, 1);
            portFcAsk(&a.c, 0, 0);
            portFcLinkClose(&a.c, 0);
        }
    }
    if (argc < 2) {
        fprintf(stderr, "friends_core_test DIR [seed]\n");
        return 2;
    }
    snprintf(sDir, sizeof(sDir), "%s", argv[1]);
    if (argc > 2) {
        sRand ^= strtoull(argv[2], NULL, 10) * 0x9E3779B97F4A7C15ull;
    }
    {
        char log[700];
        snprintf(log, sizeof(log), "%s/log.txt", sDir);
        if (freopen(log, "w", stdout) == NULL) {
            return 2;
        }
        testMaking();
        testCuts();
        testRefusals();
        testProof();
        testHostile();
        testNames();
        testMuteFriend();
        testCodes();
        testFile();
        testJoin();
        testAgain();
        testEvenings();
        testSameName();
        testPlayed();
        testDoor();
        testJoinEdges();
        testLog(log);
    }
    fprintf(stderr, "friends_core_test: %d checks, %d failed\n", sChecks, sFailures);
    return sFailures != 0;
}
