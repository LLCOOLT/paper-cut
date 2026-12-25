/* The online messages' fuzzer (headless build only; docs/TESTING.md, "Online fuzzing").
 *
 * Included at the end of statesync_net_pc.c, so it reaches the connection's own static handlers.
 * $TTYD_NET_FUZZ=1 turns it on in a game that plays online as usual: every message this game takes from
 * the others is kept (a few of each type: the corpus), and from $TTYD_NET_FUZZ_FROM (default 300) to
 * $TTYD_NET_FUZZ_TO (default never) frames after another player first linked, each game frame hands
 * $TTYD_NET_FUZZ_RATE (default 4) mutated or made-up messages to the handlers, as a hostile or broken peer
 * would send them:
 *   truncated, grown (to past the biggest a handler takes), bytes flipped, counts and indexes set to edge
 *   values (0, -1, 255, 65535, INT_MAX), floats to NaN, infinity or huge, the type changed, two messages
 *   spliced, random bytes, old ones replayed, from the wrong player or a number no player has, and to a
 *   connection whose hello hasn't come.
 * $TTYD_NET_FUZZ_LAYERS picks where they go (default "mrdtfs"):
 *   m  ssOnMessage (the unreliable messages: places, the room's NPCs and objects, co-op pads, forwards)
 *   r  ssOnRel (every reliable one: progress, rooms, battle, settings, co-op, scenes, modes, forwards)
 *   d  dispatch (the connection's own: ack, ping, the reliable wrapper, unknown types)
 *   h  hellos (a session's start: these reset sessions, so off by default)
 *   t  the relay's words (roomText: peer, gone, peer N, ticket, framed, junk)
 *   f  the relay's frames (roomFrame/peerFrames: sealed, the old relay's note; not the key's rounds)
 *   k  the key's rounds too (R_PAKE1/2: they restart keys, off by default)
 *   w  by address: raw bytes into the message reader (bad lengths drop the connection)
 *   s  wrong seats: the "from" player 0, 5, 200, or another guest's
 *   n  0.7.1's messages (port/online_wire.h) and the co-op's own words, the hand-off's, the battle menus' and the
 *      rooms', shaped right and then mutated or not, each by its own way in (the switches on, $TTYD_ONL_ALL=1, else
 *      each is left out at the door), and any message as what changed in it (SS_MSG_DELTA)
 *   p  pre-handshake: to a connection with no hello yet (and an unused one)
 * $TTYD_NET_FUZZ_SEED seeds it (default 1). Each 600 frames it logs "[sync] fuzz: ..." counts; with
 * $TTYD_NET_FUZZ_LAST=<file> each mutant is written there before it's handed on (the one a crash came
 * with, for $TTYD_NET_FUZZ_REPLAY=<file>, which hands that one on at $TTYD_NET_FUZZ_FROM, once, and nothing
 * else). $TTYD_NET_FUZZ_INJECT (tests, fzInject below) hands the messages it spells out on once instead. */

#ifndef TTYD_BACKEND_AURORA

#define FZ_TYPES 256
#define FZ_KEEP 3
#define FZ_MAX (96u << 10) /* a mutant's bytes at most (past FRAME_MAX's slices are the relay's to cut) */

typedef struct FzMsg {
    uint8_t* data;
    size_t n;
} FzMsg;

static struct {
    int read, on, replayDone, inside;
    unsigned long long rng;
    unsigned from, to, rate;
    char layers[24];
    char last[260];
    char replay[260];
    const char* inject; /* $TTYD_NET_FUZZ_INJECT (tests): the messages to hand on once, else NULL */
    int atHere, armed;  /* $TTYD_NET_FUZZ_INJECT_AT=here: at the next linkHere once FROM has passed (armed) */
    FzMsg un[FZ_TYPES][FZ_KEEP]; /* unreliable (and connection) messages, by type */
    FzMsg rel[FZ_TYPES][FZ_KEEP]; /* reliable ones' inner messages, by inner type */
    unsigned unN[FZ_TYPES], relN[FZ_TYPES];
    unsigned long long sent[16];
    unsigned lastLog, base; /* (base: the frame of the first pump with a player linked, +1; 0 none yet) */
    int stopped;
    uint8_t buf[FZ_MAX + 64];
} FZ;

enum { FZ_L_MSG, FZ_L_REL, FZ_L_DISPATCH, FZ_L_HELLO, FZ_L_TEXT, FZ_L_FRAME, FZ_L_KEY, FZ_L_WIRE, FZ_L_NEW, FZ_L_N };
static const char kFzLayerName[FZ_L_N][9] = {"msg", "rel", "dispatch", "hello", "text", "frame", "key", "wire", "new"};

static unsigned long long fzRand(void) {
    unsigned long long x = FZ.rng;
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    FZ.rng = x;
    return x * 2685821657736338717ull;
}

static unsigned fzBelow(unsigned n) {
    return n != 0 ? (unsigned)(fzRand() % n) : 0;
}

static int fzLayer(char c) {
    return strchr(FZ.layers, c) != NULL;
}

static void fzRead(void) {
    const char* v;
    if (FZ.read) {
        return;
    }
    FZ.read = 1;
    v = getenv("TTYD_NET_FUZZ");
    FZ.on = v != NULL && v[0] != '\0' && v[0] != '0';
    FZ.inject = getenv("TTYD_NET_FUZZ_INJECT");
    if (FZ.inject != NULL && FZ.inject[0] != '\0') {
        const char* when = getenv("TTYD_NET_FUZZ_INJECT_AT");
        FZ.on = 1; /* (the messages given, once: no fuzzing) */
        FZ.atHere = when != NULL && strcmp(when, "here") == 0;
    } else {
        FZ.inject = NULL;
    }
    if (!FZ.on) {
        return;
    }
    v = getenv("TTYD_NET_FUZZ_SEED");
    FZ.rng = (v != NULL ? strtoull(v, NULL, 0) : 1) * 0x9E3779B97F4A7C15ull + 0x632BE59BD9B4E019ull;
    v = getenv("TTYD_NET_FUZZ_FROM");
    FZ.from = v != NULL ? (unsigned)strtoul(v, NULL, 10) : 300;
    v = getenv("TTYD_NET_FUZZ_TO");
    FZ.to = v != NULL ? (unsigned)strtoul(v, NULL, 10) : 0xFFFFFFFFu;
    v = getenv("TTYD_NET_FUZZ_RATE");
    FZ.rate = v != NULL ? (unsigned)strtoul(v, NULL, 10) : 4;
    v = getenv("TTYD_NET_FUZZ_LAYERS");
    snprintf(FZ.layers, sizeof(FZ.layers), "%s", v != NULL ? v : "mrdtfs");
    v = getenv("TTYD_NET_FUZZ_LAST");
    snprintf(FZ.last, sizeof(FZ.last), "%s", v != NULL ? v : "");
    v = getenv("TTYD_NET_FUZZ_REPLAY");
    snprintf(FZ.replay, sizeof(FZ.replay), "%s", v != NULL ? v : "");
    ssLog("fuzz: on (layers %s, %u a frame from frame %u%s)", FZ.layers, FZ.rate, FZ.from,
          FZ.replay[0] ? ", replaying one" : "");
}

static void fzKeep(FzMsg* slot, unsigned* count, const uint8_t* p, size_t n) {
    FzMsg* m;
    uint8_t* copy;
    if (n > FZ_MAX) {
        return;
    }
    m = &slot[*count % FZ_KEEP];
    copy = (uint8_t*)realloc(m->data, n > 0 ? n : 1);
    if (copy == NULL) {
        return;
    }
    if (n > 0) {
        memcpy(copy, p, n);
    }
    m->data = copy;
    m->n = n;
    (*count)++;
}

/* dispatch's: every message as it came, kept (a few of each type) */
static void fzSeen(int type, const uint8_t* p, size_t n) {
    if (!FZ.on || FZ.inside || type < 0 || type >= FZ_TYPES) {
        return;
    }
    if (type == SS_MSG_REL && n >= 5) {
        fzKeep(FZ.rel[p[4]], &FZ.relN[p[4]], p + 5, n - 5);
    } else if (fzBelow(4) == 0 || FZ.unN[type] < FZ_KEEP) {
        fzKeep(FZ.un[type], &FZ.unN[type], p, n);
    }
}

/* a kept message of one of the two kinds (a type of one seen, any when none is), or 0 */
static const FzMsg* fzPick(int rel, int* type) {
    FzMsg(*box)[FZ_KEEP] = rel ? FZ.rel : FZ.un;
    unsigned* count = rel ? FZ.relN : FZ.unN;
    int tries;
    for (tries = 0; tries < 64; tries++) {
        const int t = (int)fzBelow(FZ_TYPES);
        if (count[t] > 0) {
            const FzMsg* m = &box[t][fzBelow(count[t] < FZ_KEEP ? count[t] : FZ_KEEP)];
            *type = t;
            return m->data != NULL ? m : NULL;
        }
    }
    return NULL;
}

/* the types worth making up (the ones handlers know, their neighbours, and a few nobody does) */
static int fzAnyType(int rel) {
    static const uint8_t kUn[] = {1, 2, 3, 4, 5, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 0, 255};
    static const uint8_t kRel[] = {0,  1,  2,  3,  4,  5,  6,  7,  8,  9,  10, 11, 12, 13, 14, 19, 20, 21, 22, 23,
                                   24, 25, 26, 29, 30, 31, 32, 35, 36, 37, 38, 39, 40, 41, 42, 43, 44, 45, 46, 47,
                                   50, 51, 60, 61, 62, 63, 64, 65, 66, 67, 68, 69, 70, 90, 255};
    if (fzBelow(8) == 0) {
        return (int)fzBelow(256);
    }
    return rel ? kRel[fzBelow(sizeof(kRel))] : kUn[fzBelow(sizeof(kUn))];
}

static void fzPut32(uint8_t* p, size_t n, size_t at, uint32_t v) {
    if (at + 4 <= n) {
        memcpy(p + at, &v, 4);
    }
}

/* one mutation of buf[0..*n) in place (the buffer holds FZ_MAX) */
static void fzMutateOnce(uint8_t* b, size_t* n) {
    static const uint32_t kEdge32[] = {0,          1,          0xFFFFFFFFu, 0x7FFFFFFFu, 0x80000000u, 0xFFFFu, 0x10000u,
                                       0xFFu,      0x100u,     0x7FFFu,     0x8000u,     0xFFFF8000u, 16,      64,
                                       0xFFFFFFFEu, 0x3FFFFFFFu, 1000000u};
    static const float kFloats[] = {0.0f, -0.0f, 1e30f, -1e30f, 3.4e38f, 1e-45f, 1e7f, -1e7f};
    const unsigned op = fzBelow(16);
    size_t at;
    switch (op) {
        case 0: /* truncated */
            *n = *n > 0 ? fzBelow((unsigned)*n) : 0;
            break;
        case 1: { /* grown: a little, or a lot */
            const size_t more = fzBelow(4) == 0 ? fzBelow(FZ_MAX - (unsigned)(*n < FZ_MAX ? *n : FZ_MAX)) : fzBelow(64);
            size_t k;
            for (k = 0; k < more && *n < FZ_MAX; k++) {
                b[(*n)++] = (uint8_t)fzRand();
            }
            break;
        }
        case 2: /* bits flipped */
        case 3:
            if (*n > 0) {
                unsigned k, many = 1 + fzBelow(8);
                for (k = 0; k < many; k++) {
                    b[fzBelow((unsigned)*n)] ^= (uint8_t)(1u << fzBelow(8));
                }
            }
            break;
        case 4: /* a byte to an edge value (a count, an index, a bool) */
            if (*n > 0) {
                static const uint8_t kEdge8[] = {0, 1, 2, 3, 4, 5, 7, 8, 15, 16, 31, 32, 63, 64, 0x7F, 0x80, 0xFE, 0xFF};
                b[fzBelow((unsigned)*n)] = kEdge8[fzBelow(sizeof(kEdge8))];
            }
            break;
        case 5: /* the first bytes (most messages' count or index) to an edge value */
        case 6:
            at = fzBelow(2) ? 0 : (size_t)fzBelow(16);
            fzPut32(b, *n, at, kEdge32[fzBelow(sizeof(kEdge32) / sizeof(kEdge32[0]))]);
            if (at + 2 <= *n && fzBelow(2)) {
                const uint16_t v = (uint16_t)kEdge32[fzBelow(sizeof(kEdge32) / sizeof(kEdge32[0]))];
                memcpy(b + at, &v, 2);
            }
            break;
        case 7: /* a 32-bit word anywhere (aligned) to an edge value */
            if (*n >= 4) {
                at = (size_t)fzBelow((unsigned)(*n / 4)) * 4;
                fzPut32(b, *n, at, kEdge32[fzBelow(sizeof(kEdge32) / sizeof(kEdge32[0]))]);
            }
            break;
        case 8: /* a float anywhere (aligned) to NaN, infinity or huge */
        case 9:
            if (*n >= 4) {
                uint32_t v;
                const unsigned which = fzBelow(4);
                at = (size_t)fzBelow((unsigned)(*n / 4)) * 4;
                if (which == 0) {
                    v = 0x7FC00000u | (uint32_t)fzBelow(0x3FFFFF); /* NaN */
                } else if (which == 1) {
                    v = fzBelow(2) ? 0x7F800000u : 0xFF800000u; /* +-infinity */
                } else {
                    const float f = kFloats[fzBelow(sizeof(kFloats) / sizeof(kFloats[0]))];
                    memcpy(&v, &f, 4);
                }
                fzPut32(b, *n, at, v);
            }
            break;
        case 10: /* a run of bytes random */
            if (*n > 0) {
                size_t k, from = fzBelow((unsigned)*n), len = 1 + fzBelow(32);
                for (k = from; k < from + len && k < *n; k++) {
                    b[k] = (uint8_t)fzRand();
                }
            }
            break;
        case 11: { /* another kept message spliced in */
            int t;
            const FzMsg* o = fzPick(fzBelow(2), &t);
            if (o != NULL && o->n > 0) {
                const size_t cut = *n > 0 ? fzBelow((unsigned)*n + 1) : 0;
                const size_t from = fzBelow((unsigned)o->n);
                size_t k;
                for (k = from; k < o->n && cut + (k - from) < FZ_MAX; k++) {
                    b[cut + (k - from)] = o->data[k];
                }
                *n = cut + (k - from);
            }
            break;
        }
        case 12: /* text fields: no end (a byte run of 'A's) */
            if (*n > 0) {
                size_t k, from = fzBelow((unsigned)*n), len = 8 + fzBelow(64);
                for (k = from; k < from + len && k < *n; k++) {
                    b[k] = 'A' + (uint8_t)fzBelow(3);
                }
            }
            break;
        case 13: { /* a name where a name was (a map, a model, an animation, a door): real ones and ones no game has */
            static const char* const kNames[] = {"gor_01", "gor_99", "zzz_01", "jon_00", "jon_99", "hei_03", "tik_00",
                                                 "", "a_mario", "c_pkr", "a_zzz", "M_S_1", "M_Z_9", "dokan_2",
                                                 "w_bero", "no_bero", "end_00", "dmo_00", "title", "aaa_00"};
            const char* name = kNames[fzBelow(sizeof(kNames) / sizeof(kNames[0]))];
            const size_t len = strlen(name) + 1;
            size_t at;
            /* (at a printable run's start when there's one: where a name field begins) */
            for (at = fzBelow((unsigned)(*n + 1)); at > 0 && at < *n && b[at - 1] >= 'A' && b[at - 1] <= 'z'; at--) {
            }
            if (at + len <= *n) {
                memcpy(b + at, name, len);
            }
            break;
        }
        default: /* all zero or all 0xFF */
            memset(b, fzBelow(2) ? 0xFF : 0, *n);
            break;
    }
}

/* a mutant of a kept message (or a made-up one) in FZ.buf: its length; *type its type */
static size_t fzMake(int rel, int* type) {
    int t = 0;
    const FzMsg* m = fzBelow(10) != 0 ? fzPick(rel, &t) : NULL;
    size_t n;
    unsigned k, ops;
    if (m != NULL) {
        n = m->n;
        memcpy(FZ.buf, m->data, n);
        *type = t;
        if (fzBelow(12) == 0) {
            return n; /* (replayed as it was: an old one again) */
        }
        if (fzBelow(8) == 0) {
            *type = fzAnyType(rel); /* (as another type) */
        }
    } else {
        /* made up: random bytes, any length up to a few kilobytes (now and then far more) */
        n = fzBelow(8) == 0 ? fzBelow(FZ_MAX) : fzBelow(fzBelow(2) ? 64 : 4096);
        for (k = 0; k < n; k++) {
            FZ.buf[k] = (uint8_t)fzRand();
        }
        *type = fzAnyType(rel);
    }
    ops = 1 + fzBelow(fzBelow(4) == 0 ? 8 : 2);
    for (k = 0; k < ops; k++) {
        fzMutateOnce(FZ.buf, &n);
    }
    return n;
}

/* the player a mutant says it's from: the connection's own mostly, now and then a wrong one */
static int fzFrom(const Peer* P) {
    if (fzLayer('s') && fzBelow(6) == 0) {
        static const int kWrong[] = {0, 1, 2, 3, 4, 5, -1, 200};
        return kWrong[fzBelow(sizeof(kWrong) / sizeof(kWrong[0]))];
    }
    return P != NULL && P->player >= 1 ? P->player : (S.host ? 2 : 1);
}

#define FZ_SLOW_MS 2000 /* a message a game stands still over this long is as bad as a crash */
static struct {
    int layer, from, type, slow;
    size_t n;
    unsigned long long at; /* ms, its file written (a full disk's time isn't the message's) */
} sFzAt; /* the one handed on last */

static void fzLast(int layer, int from, int type, int peer, const uint8_t* p, size_t n) {
    FILE* f;
    uint32_t head[5];
    char name[280];
    sFzAt.layer = layer;
    sFzAt.from = from;
    sFzAt.type = type;
    sFzAt.n = n;
    sFzAt.at = ssNetMs();
    /* (one that held the game up is kept: the next goes beside it) */
    snprintf(name, sizeof(name), "%s%.*s", FZ.last, sFzAt.slow < 8 ? sFzAt.slow : 8, "xxxxxxxx");
    if (FZ.last[0] == '\0' || (f = fopen(name, "wb")) == NULL) {
        return;
    }
    head[0] = 0x5A465353u; /* "SSFZ" */
    head[1] = (uint32_t)layer;
    head[2] = (uint32_t)from;
    head[3] = ((uint32_t)type & 0xFFFFu) | ((uint32_t)peer << 16);
    head[4] = (uint32_t)n;
    fwrite(head, sizeof(head), 1, f);
    fwrite(p, 1, n, f);
    fclose(f);
    sFzAt.at = ssNetMs();
}

/* a connection to aim at: a linked one mostly (p: now and then one with no hello yet, or unused) */
static Peer* fzPeer(void) {
    int i, tries;
    if (fzLayer('p') && fzBelow(16) == 0) {
        return &S.peer[fzBelow(MAX_PEERS)];
    }
    for (tries = 0; tries < 8; tries++) {
        Peer* P = &S.peer[fzBelow(MAX_PEERS)];
        if (P->used && P->helloIn) {
            return P;
        }
    }
    for (i = 0; i < MAX_PEERS; i++) {
        if (S.peer[i].used && S.peer[i].helloIn) {
            return &S.peer[i];
        }
    }
    return NULL;
}

/* the relay's words, mostly real ones with odd numbers, some junk */
static void fzText(char* t, size_t cap) {
    static const char* const kWords[] = {"peer", "gone", "framed", "you 127.0.0.1:1", "you ::1", "open", "ticket ",
                                         "peer ", "peergone ", "list", "rooms 3", "caps split", "busy", "watch 2"};
    static const char* const kNums[] = {"0", "1", "2", "-1", "3", "99999999999", "", " ", "1x", "-2147483648", "0x1"};
    const char* w = kWords[fzBelow(sizeof(kWords) / sizeof(kWords[0]))];
    if (!fzLayer('k') && (!strcmp(w, "peer") || !strcmp(w, "gone"))) {
        w = "peer "; /* (the relay's own word that the link came or went restarts its key: layer k's, as the key's
                        rounds are; "peer N" with a place no relay has instead. A ticket, framed or caps after
                        the relay's welcome are left out, so they're this layer's: 0.5.1) */
    }
    if (fzBelow(8) == 0) {
        size_t k, n = fzBelow((unsigned)cap - 1);
        for (k = 0; k < n; k++) {
            t[k] = (char)(1 + fzBelow(255));
        }
        t[n] = '\0';
        return;
    }
    if (strcmp(w, "ticket ") == 0) {
        /* (letters, or one shaped as a relay's: lowercase hex, 16 or 32 digits) */
        const int hex = fzBelow(2);
        size_t k, n = hex ? (fzBelow(2) ? 16u : 32u) : fzBelow((unsigned)cap - 8);
        snprintf(t, cap, "%s", w);
        for (k = 0; k < n; k++) {
            t[7 + k] = hex ? "0123456789abcdef"[fzBelow(16)] : (char)('a' + fzBelow(26));
        }
        t[7 + n] = '\0';
        return;
    }
    {
        static const char* const kOff[] = {"2", "3", "99999999999", "", " ", "x", "-2147483648", "+2"};
        const char* num = fzLayer('k') ? kNums[fzBelow(sizeof(kNums) / sizeof(kNums[0]))]
                                       : kOff[fzBelow(sizeof(kOff) / sizeof(kOff[0]))];
        snprintf(t, cap, "%s%s", w, w[strlen(w) - 1] == ' ' ? num : "");
    }
}

/* a type for the connection's own ways in: a hello is layer h's; one that says what changed in a message this side
   doesn't hold takes the link again, as it must, so only now and then (else nothing else would come through) */
static int fzLinkType(int type) {
    return type == SS_MSG_HELLO || (type == SS_MSG_DELTA && fzBelow(256) != 0) ? SS_MSG_PING : type;
}

/* a message of the others as what changed in it (port/online_delta.h), on a line of the fuzzer's own (the link's isn't
   put out of step): garbled on the way or not, and made whole again, in FZ.buf: its length, 0 none came out */
static size_t fzDelta(const Peer* P, int from, int* type) {
    static PortDelta *sOut, *sIn;
    static uint8_t m[PORT_DELTA_MOST], less[PORT_DELTA_ROOM(PORT_DELTA_MOST) + 64];
    static uint64_t sGone;
    const FzMsg* o = fzPick(0, type);
    size_t n, k;
    unsigned ops = fzBelow(2) ? 0 : 1 + fzBelow(3);
    unsigned key;
    int mark = 0, missed = 0;
    if ((sOut == NULL && (sOut = portDeltaNew()) == NULL) || (sIn == NULL && (sIn = portDeltaNew()) == NULL) || o == NULL ||
        o->n + 1 > sizeof(m) || (key = portLineKey(*type, o->data, o->n)) == 0) {
        return 0;
    }
    m[0] = (uint8_t)*type;
    memcpy(m + 1, o->data, o->n);
    n = portDeltaPut(sOut, key, m, o->n + 1, ssNetMs(), less, &mark);
    if (n == 0) {
        return 0;
    }
    sGone++;
    portDeltaWent(sOut, mark, sGone, sGone);
    portDeltaThere(sOut, sGone, 0);
    memcpy(FZ.buf, less, n);
    while (ops-- > 0) {
        fzMutateOnce(FZ.buf, &n);
    }
    fzLast(FZ_L_DISPATCH, from, SS_MSG_DELTA, (int)(P - S.peer), FZ.buf, n);
    k = portDeltaTake(sIn, FZ.buf, n, m, sizeof(m), &missed);
    if (k == 0 || m[0] == SS_MSG_DELTA) {
        portDeltaReset(sOut); /* (a new link, as dispatch and the direct way have it) */
        portDeltaReset(sIn);
        return 0;
    }
    *type = m[0];
    memcpy(FZ.buf, m + 1, k - 1);
    return k - 1;
}

/* a co-op word (statesync_coop_pc.inc's CoopMsg: u8 kind, 3 spare, six s32), its numbers small, packed or anything; never
   the goodbye, the removal or the host's pick, which take a player out of the room as they should */
static size_t fzCoopWord(uint8_t* b) {
    static const uint8_t kKinds[] = {1, 2, 3, 4, 6, 7, 10, 11, 12, 13, 14, 15, 16, 17, 18, 1, 16, 17, 18, 18};
    int32_t v[6];
    unsigned i;
    b[0] = kKinds[fzBelow(sizeof(kKinds))];
    for (i = 0; i < 6; i++) {
        const unsigned how = fzBelow(4);
        v[i] = how == 0 ? (int32_t)fzRand() : how == 1 ? (int32_t)(fzRand() & 0x07070707u) : (int32_t)fzBelow(how == 2 ? 8 : 400);
    }
    if (b[0] == 1 && fzBelow(2)) {
        v[4] |= 1 << 24; /* (the seats' characters said) */
    } else if (b[0] == 17) {
        v[0] = (int32_t)(fzBelow(4) | (1 + fzBelow(4)) << 8 | fzBelow(4) << 16); /* (a part of the badges worn) */
    } else if (b[0] == 18) {
        v[0] = (int32_t)(fzBelow(4) | (1 + fzBelow(12)) << 16); /* (a list's number and its word) */
    }
    memcpy(b + 4, v, sizeof(v));
    return 4 + sizeof(v);
}

/* one of 0.7.1's messages as a real game would send it, in FZ.buf: its length; *type its type, *rel a reliable one */
static size_t fzNewMake(const Peer* P, int from, int* type, int* rel) {
    enum { UNRELIABLE = 7, HANDOFF = SS_R_MODES + 6, MAIL = SS_R_MODES + 8 };
    static const uint8_t kTypes[] = {SS_MSG_SEEN, SS_MSG_MARIO, SS_MSG_PLACE, SS_MSG_NPCS, SS_MSG_MOBJS, SS_MSG_PLAYER,
                                     SS_MSG_DELTA, /* (the UNRELIABLE first ones) */
                                     SS_R_PIECE, SS_R_ROOM_GO, SS_R_ROOM_OK, SS_R_TX, SS_R_CALL,
                                     SS_R_SHOP, SS_R_FRIEND, SS_R_WORLD, SS_R_WSNAP, SS_R_WHAVE, SS_R_ROOM_ASK,
                                     SS_R_ROOM_STATE, SS_R_PING, SS_R_COOP, SS_R_COOP, SS_R_BATTLE, SS_R_BATTLE,
                                     HANDOFF, MAIL};
    const unsigned k = fzBelow(sizeof(kTypes));
    uint8_t* b = FZ.buf;
    size_t n = 0;
    unsigned i;
    *type = kTypes[k];
    *rel = k >= UNRELIABLE;
    memset(b, 0, 8192);
    switch (*type + (*rel ? 1000 : 0)) {
        case SS_MSG_SEEN:
            n = sizeof(SeenMsg);
            break;
        case SS_MSG_DELTA:
            n = fzDelta(P, from, type);
            break;
        case 1000 + SS_R_WSNAP: {
            /* (the host's whole world as it came, with a count of bundles after it; now and then, as below) */
            const FzMsg* m = &FZ.rel[SS_R_WSNAP][fzBelow(FZ_KEEP)];
            if (fzBelow(64) != 0 || m->data == NULL || m->n > FZ_MAX - 4096) {
                return 0;
            }
            memcpy(b, m->data, n = m->n);
            b[n] = (uint8_t)fzBelow(WORLD_DONE_MAX + 2);
            memset(b + n + 1, 0, (size_t)b[n] * sizeof(WorldDone));
            n += 1 + (size_t)b[n] * sizeof(WorldDone);
            break;
        }
        case 1000 + SS_R_WHAVE: /* (each is answered with the whole world) */
            if (fzBelow(64) != 0) {
                return 0;
            }
            for (n = 0; n < 16; n++) {
                b[n] = (uint8_t)(n < 4 ? (n == 0 ? fzBelow(8) : 0) : fzRand());
            }
            break;
        case 1000 + SS_R_ROOM_ASK:
            snprintf((char*)b, 16, "gor_0%u", fzBelow(5));
            b[16] = (uint8_t)fzRand();
            n = 20;
            break;
        case 1000 + SS_R_ROOM_STATE: {
            extern size_t ssRoomStateNext(uint8_t* out); /* statesync_room_pc.c */
            n = ssRoomStateNext(b);
            break;
        }
        case 1000 + SS_R_PING:
            b[0] = (uint8_t)fzBelow(6);
            for (i = 2; i < 6; i++) {
                b[i] = (uint8_t)fzRand();
            }
            snprintf((char*)b + 6, 16, "gor_01");
            n = 22;
            break;
        case 1000 + SS_R_COOP:
            n = fzCoopWord(b);
            break;
        case 1000 + SS_R_BATTLE: {
            extern size_t ssBattleMirrorNext(int from, unsigned r, uint8_t* out); /* statesync_battle_sac_pc.inc */
            n = ssBattleMirrorNext(from, (unsigned)fzRand(), b);
            break;
        }
        case 1000 + HANDOFF: {
            /* (an offer with a save of nothing, a yes, a no, who takes the room after the host...; never the go itself,
               which moves the room as it should) */
            static const uint8_t kWords[] = {1, 2, 3, 4, 6, 7, 8};
            b[0] = kWords[fzBelow(sizeof(kWords))];
            b[1] = 1;
            n = b[0] == 2 ? 128 + 0x4000 : b[0] == 3 ? 58 : b[0] == 8 ? 256 : 2;
            memset(b + 2, 0, n - 2);
            for (i = 2; i < n && i < 128; i++) {
                b[i] = (uint8_t)fzRand();
            }
            b[3] = (uint8_t)(1 + fzBelow(SS_PLAYERS));
            if (b[0] == 2) {
                const uint32_t len = 0x4000; /* (PORT_CARD_SLOT_SIZE) */
                memcpy(b + 124, &len, 4);
            }
            break;
        }
        case 1000 + MAIL:
            n = 1 + fzBelow(80);
            for (i = 0; i < n; i++) {
                b[i] = (uint8_t)(32 + fzBelow(224));
            }
            break;
        case SS_MSG_PLACE: {
            /* (by a message this game holds of that player, or by none) */
            extern uint32_t ssPlaceNewest(int player); /* statesync_feel_pc.inc */
            const uint32_t base = ssPlaceNewest(from);
            PlaceHead h;
            memset(&h, 0, sizeof(h));
            h.back = (uint16_t)fzBelow(40);
            h.ms = base + h.back;
            h.of = (uint8_t)fzBelow(3);
            h.has = (uint8_t)fzBelow(fzBelow(4) != 0 ? 32 : 256);
            for (i = sizeof(h); i < PLACE_MOST; i++) {
                b[i] = (uint8_t)fzRand();
            }
            memcpy(b, &h, sizeof(h));
            n = fzBelow(4) != 0 ? sizeof(h) + PLACE_BODY * (1 + fzBelow(5)) + (h.has & PLACE_PAD ? 4 : 0) : fzBelow(PLACE_MOST + 8);
            break;
        }
        case SS_MSG_MARIO: {
            MarioMsg m;
            memset(&m, 0, sizeof(m));
            m.ms = (uint32_t)ssNetMs();
            m.x = (float)fzBelow(400) - 200.0f;
            m.motion = (uint8_t)fzBelow(4);
            m.act[0].kind = (uint8_t)fzBelow(MARIO_ACT_COUNT);
            memcpy(b, &m, n = sizeof(m));
            break;
        }
        case SS_MSG_NPCS:
        case SS_MSG_MOBJS:
        case SS_MSG_PLAYER: {
            /* (a real one, with the word after its last entry as an owner with its parts on sends it) */
            const FzMsg* m = &FZ.un[*type][fzBelow(FZ_KEEP)];
            ListTail t;
            if (m->data == NULL) {
                return 0;
            }
            memcpy(b, m->data, n = m->n);
            memset(&t, 0, sizeof(t));
            t.ms = (uint32_t)ssNetMs();
            t.parts = (uint8_t)(1 + fzBelow(3));
            t.part = (uint8_t)fzBelow(3);
            memcpy(b + n, &t, sizeof(t));
            n += sizeof(t);
            break;
        }
        case 1000 + SS_R_PIECE: {
            /* (the next piece wanted, or a first one) */
            PieceHead h;
            memset(&h, 0, sizeof(h));
            if (P->w.join != NULL && fzBelow(4) != 0) {
                h = P->w.joinHead;
                h.piece = (uint16_t)P->w.joinNext;
            } else {
                h.id = (uint32_t)fzRand();
                h.count = (uint16_t)(1 + fzBelow(4));
                h.type = (uint8_t)(fzBelow(4) != 0 ? SS_R_TX + fzBelow(3) : fzBelow(256));
            }
            memcpy(b, &h, sizeof(h));
            n = sizeof(h) + (h.piece + 1 < h.count ? SS_PIECE_MAX : fzBelow(SS_PIECE_MAX + 1));
            break;
        }
        case 1000 + SS_R_ROOM_GO: {
            RoomGoMsg m;
            memset(&m, 0, sizeof(m));
            m.ask = (uint32_t)fzRand();
            snprintf(m.map, sizeof(m.map), "gor_0%u", fzBelow(5));
            snprintf(m.entrance, sizeof(m.entrance), "w_bero");
            memcpy(b, &m, n = sizeof(m));
            break;
        }
        case 1000 + SS_R_ROOM_OK: {
            RoomOkMsg m;
            memset(&m, 0, sizeof(m));
            m.why = (uint8_t)fzBelow(ROOM_NO_COUNT);
            m.grant = m.why == ROOM_YES;
            m.playTime = (int64_t)fzBelow(1u << 30);
            memcpy(b, &m, n = sizeof(m));
            break;
        }
        case 1000 + SS_R_TX: {
            TxHead h;
            memset(&h, 0, sizeof(h));
            h.who = ssNetCountName(from);
            h.bundle = 1 + fzBelow(1000);
            h.changes = (uint16_t)(1 + fzBelow(fzBelow(8) == 0 ? TX_CHANGES_MAX : 8));
            memcpy(b, &h, n = sizeof(h));
            for (i = 0; i < h.changes; i++, n += sizeof(TxChange)) {
                TxChange c;
                memset(&c, 0, sizeof(c));
                c.op = (uint8_t)(1 + fzBelow(TX_COUNT - 1));
                c.index = (uint16_t)(c.op == TX_ITEM ? 0x80 + fzBelow(0x40) : c.op <= TX_LSW ? 1 + fzBelow(500) : 0);
                c.list = (uint8_t)(c.op == TX_ITEM ? 1 + fzBelow(2) : 0);
                c.before = (int32_t)fzBelow(2);
                c.after = c.op == TX_LEVEL ? c.before + 1 : (int32_t)fzBelow(2);
                if (c.op == TX_STOCK) {
                    c.list = (uint8_t)fzBelow(STOCK_TABLES + 1);
                    c.index = (uint16_t)fzBelow(STOCK_LARGE + 1);
                } else if (c.op == TX_GSW_ADD) {
                    c.index = (uint16_t)(1 + fzBelow(0x800));
                    c.before = 0;
                } else if (fzBelow(4) == 0) {
                    c.op |= TX_EXPECT;
                    c.after = c.before;
                }
                memcpy(b + n, &c, sizeof(c));
            }
            break;
        }
        case 1000 + SS_R_CALL: {
            CallMsg m;
            memset(&m, 0, sizeof(m));
            m.kind = (uint8_t)(1 + fzBelow(CALL_COUNT - 1));
            m.answer = m.kind == CALL_ANSWER;
            m.from = (uint8_t)from;
            m.to = (uint8_t)(m.kind == CALL_EVERYONE ? 0 : 1 + fzBelow(SS_PLAYERS));
            m.why = (uint8_t)fzBelow(CALL_WHY_COUNT + 1);
            snprintf(m.map, sizeof(m.map), "gor_01");
            memcpy(b, &m, n = sizeof(m));
            break;
        }
        case 1000 + SS_R_SHOP: {
            ShopMsg m;
            memset(&m, 0, sizeof(m));
            m.points = (int16_t)fzBelow(301);
            m.gifts = (uint16_t)fzRand();
            m.bargainNum = (int32_t)fzBelow(6);
            m.bargain[0] = (int32_t)fzBelow(400);
            for (i = 0; i < STOCK_SMALL; i++) {
                m.small[STOCK_HOWZ][i] = (uint8_t)fzRand();
            }
            memcpy(b, &m, n = sizeof(m));
            break;
        }
        case 1000 + SS_R_FRIEND:
            n = sizeof(FriendMsg);
            b[0] = (uint8_t)(1 + fzBelow(FRIEND_STEPS - 1));
            break;
        default: /* the world's next delta, holding only the count of bundles (now and then: each asks for the world) */
            if (fzBelow(64) != 0 || (n = ssWorldNext(b)) == 0) {
                return 0;
            }
            b[n++] = 10; /* (W_DONE) */
            b[n] = (uint8_t)fzBelow(WORLD_DONE_MAX + 2);
            n += 1 + (size_t)b[n] * sizeof(WorldDone);
            break;
    }
    return n;
}

static void fzOne(unsigned frame) {
    int layer, tries, type = 0, from;
    Peer* P;
    size_t n;
    char opts[FZ_L_N];
    int nOpts = 0;
    (void)frame;
    if (fzLayer('m')) {
        opts[nOpts++] = FZ_L_MSG;
    }
    if (fzLayer('r')) {
        opts[nOpts++] = FZ_L_REL;
    }
    if (fzLayer('d')) {
        opts[nOpts++] = FZ_L_DISPATCH;
    }
    if (fzLayer('h')) {
        opts[nOpts++] = FZ_L_HELLO;
    }
    if (fzLayer('t') && S.room) {
        opts[nOpts++] = FZ_L_TEXT;
    }
    if (fzLayer('f') && S.room) {
        opts[nOpts++] = FZ_L_FRAME;
    }
    if (fzLayer('k') && S.room) {
        opts[nOpts++] = FZ_L_KEY;
    }
    if (fzLayer('w') && !S.room) {
        opts[nOpts++] = FZ_L_WIRE;
    }
    if (fzLayer('n')) {
        opts[nOpts++] = FZ_L_NEW;
    }
    if (nOpts == 0) {
        return;
    }
    (void)tries;
    layer = opts[fzBelow((unsigned)nOpts)];
    P = fzPeer();
    if (P == NULL) {
        return; /* (no one linked yet: nothing a peer could send would reach a handler) */
    }
    from = fzFrom(P);
    FZ.sent[layer]++;
    switch (layer) {
        case FZ_L_MSG:
            n = fzMake(0, &type);
            fzLast(layer, from, type, (int)(P - S.peer), FZ.buf, n);
            ssOnMessage(from, type, FZ.buf, n);
            break;
        case FZ_L_REL:
            n = fzMake(1, &type);
            fzLast(layer, from, type, (int)(P - S.peer), FZ.buf, n);
            if (type == SS_R_DIRECT) {
                relIn(P, type, FZ.buf, n); /* (the link's own) */
                break;
            }
            ssOnRel(from, type, FZ.buf, n);
            break;
        case FZ_L_DISPATCH: {
            static const uint8_t kConn[] = {SS_MSG_ACK, SS_MSG_PING, SS_MSG_REL, 0, 5, 6, 9, 16, 99, 255};
            n = fzMake(0, &type);
            type = fzLinkType(fzBelow(2) ? kConn[fzBelow(sizeof(kConn))] : type);
            if (type == SS_MSG_REL && n >= 4 && fzBelow(2)) {
                /* (a seq near the expected one, never the very one: that would take the real next's place) */
                const uint32_t seqNear = P->rxExpect + (uint32_t)(fzBelow(2) ? -1 - (int)fzBelow(3) : 1 + (int)fzBelow(3));
                memcpy(FZ.buf, &seqNear, 4);
            } else if (type == SS_MSG_REL && n >= 4) {
                uint32_t s;
                memcpy(&s, FZ.buf, 4);
                if (s == P->rxExpect) {
                    s += 7;
                    memcpy(FZ.buf, &s, 4);
                }
            }
            fzLast(layer, from, type, (int)(P - S.peer), FZ.buf, n);
            dispatch(P, type, FZ.buf, n);
            break;
        }
        case FZ_L_HELLO: {
            Hello h;
            fillHello(&h, P, 0, 0);
            h.host = (uint32_t)!S.host;
            memcpy(FZ.buf, &h, sizeof(h));
            n = sizeof(h);
            if (fzBelow(4) != 0) {
                fzMutateOnce(FZ.buf, &n);
            }
            fzLast(layer, from, SS_MSG_HELLO, (int)(P - S.peer), FZ.buf, n);
            dispatch(P, SS_MSG_HELLO, FZ.buf, n);
            break;
        }
        case FZ_L_TEXT: {
            char t[128];
            fzText(t, sizeof(t));
            fzLast(layer, 0, 0, 0, (const uint8_t*)t, strlen(t));
            roomText(t);
            break;
        }
        case FZ_L_FRAME: {
            /* a sealed frame (the test relay's: a message as it is) with a mutant inside, or a mutated frame
               list (a peer's, FROM_PEER's inside) */
            int kind = fzBelow(8) == 0 ? (int)fzBelow(256) : fzBelow(8) == 0 ? R_OLD_RELAY : R_SEALED;
            if (kind == R_PAKE1 || kind == R_PAKE2) {
                kind = R_SEALED; /* (the key's rounds restart a session: layer k's alone) */
            }
            size_t inner = fzMake(0, &type);
            if (inner + 5 > FZ_MAX) {
                inner = FZ_MAX - 5;
            }
            memmove(FZ.buf + 5, FZ.buf, inner);
            {
                uint32_t len = (uint32_t)(inner + 1);
                if (fzBelow(6) == 0) {
                    len = (uint32_t)fzRand(); /* (a length that lies) */
                }
                memcpy(FZ.buf, &len, 4);
            }
            FZ.buf[4] = (uint8_t)(type == SS_MSG_REL ? SS_MSG_PING : fzLinkType(type));
            n = inner + 5;
            if (kind == R_OLD_RELAY && fzBelow(2)) {
                n = 0; /* (the old relay's note as the host sends it: the kind alone; or garbled, with bytes) */
            }
            fzLast(layer, kind, type, (int)(P - S.peer), FZ.buf, n);
            if (S.host && fzBelow(3) == 0) {
                /* a list of frames as FROM_PEER's insides: this one wrapped as a room frame of that kind */
                memmove(FZ.buf + 5, FZ.buf, n < FZ_MAX - 5 ? n : FZ_MAX - 5);
                {
                    const uint32_t len = (uint32_t)(n + 1);
                    memcpy(FZ.buf, &len, 4);
                }
                FZ.buf[4] = (uint8_t)(fzBelow(8) == 0 ? 0xF1 : kind);
                peerFrames(P, FZ.buf, n + 5 - (fzBelow(4) == 0 ? fzBelow(6) : 0));
            } else {
                roomFrame(P, kind, FZ.buf, n);
            }
            break;
        }
        case FZ_L_KEY:
            n = fzMake(0, &type);
            if (n > 600) {
                n = fzBelow(600);
            }
            fzLast(layer, R_PAKE1, 0, (int)(P - S.peer), FZ.buf, n);
            roomFrame(P, fzBelow(2) ? R_PAKE1 : R_PAKE2, FZ.buf, n);
            break;
        case FZ_L_WIRE: {
            /* the reader's own: a length, then a type and bytes, the length often a lie */
            size_t body = fzMake(0, &type);
            uint32_t len = (uint32_t)(body + 1);
            if (body + 5 > FZ_MAX) {
                body = FZ_MAX - 5;
            }
            memmove(FZ.buf + 5, FZ.buf, body);
            if (fzBelow(3) == 0) {
                static const uint32_t kLens[] = {0, 1, 2, 0xFFFFFFFFu, RX_CAP - 8, RX_CAP - 7, RX_CAP, 0x80000000u};
                len = kLens[fzBelow(sizeof(kLens) / sizeof(kLens[0]))];
            }
            memcpy(FZ.buf, &len, 4);
            FZ.buf[4] = (uint8_t)fzLinkType(type);
            n = body + 5;
            if (P->conn == BAD_SOCKET) {
                break;
            }
            fzLast(layer, from, type, (int)(P - S.peer), FZ.buf, n);
            (void)takeMessages(P, FZ.buf, n);
            break;
        }
        case FZ_L_NEW: {
            int rel = 0;
            unsigned ops = fzBelow(4) == 0 ? 0 : 1 + fzBelow(3);
            n = fzNewMake(P, from, &type, &rel);
            if (n == 0) {
                FZ.sent[layer]--;
                break;
            }
            while (ops-- > 0) {
                fzMutateOnce(FZ.buf, &n);
            }
            fzLast(rel ? FZ_L_REL : FZ_L_MSG, from, type, (int)(P - S.peer), FZ.buf, n);
            if (type == SS_MSG_SEEN && !rel) {
                dispatch(P, type, FZ.buf, n);
            } else if (rel && type == SS_R_PIECE) {
                relIn(P, type, FZ.buf, n);
            } else if (rel) {
                ssOnRel(from, type, FZ.buf, n);
            } else {
                ssOnMessage(from, type, FZ.buf, n);
            }
            break;
        }
        default:
            break;
    }
}

static void fzReplay(void) {
    FILE* f = fopen(FZ.replay, "rb");
    uint32_t head[5];
    size_t n;
    Peer* P;
    FZ.replayDone = 1;
    if (f == NULL) {
        ssLog("fuzz: no replay file %s", FZ.replay);
        return;
    }
    if (fread(head, sizeof(head), 1, f) != 1 || head[0] != 0x5A465353u || head[4] > FZ_MAX) {
        fclose(f);
        ssLog("fuzz: %s isn't a fuzz mutant", FZ.replay);
        return;
    }
    n = fread(FZ.buf, 1, head[4], f);
    fclose(f);
    P = &S.peer[(head[3] >> 16) % MAX_PEERS];
    ssLog("fuzz: replaying a %s mutant: from %d, type %u, %u bytes", head[1] < FZ_L_N ? kFzLayerName[head[1]] : "?",
          (int)head[2], head[3] & 0xFFFFu, (unsigned)n);
    switch (head[1]) {
        case FZ_L_MSG:
            ssOnMessage((int)head[2], (int)(head[3] & 0xFFFFu), FZ.buf, n);
            break;
        case FZ_L_REL:
            if ((head[3] & 0xFFFFu) == SS_R_PIECE || (head[3] & 0xFFFFu) == SS_R_DIRECT) {
                relIn(P, (int)(head[3] & 0xFFFFu), FZ.buf, n);
                break;
            }
            ssOnRel((int)head[2], (int)(head[3] & 0xFFFFu), FZ.buf, n);
            break;
        case FZ_L_DISPATCH:
        case FZ_L_HELLO:
            dispatch(P, (int)(head[3] & 0xFFFFu), FZ.buf, n);
            break;
        case FZ_L_TEXT:
            FZ.buf[n < FZ_MAX ? n : FZ_MAX - 1] = 0;
            roomText((const char*)FZ.buf);
            break;
        case FZ_L_FRAME:
        case FZ_L_KEY:
            roomFrame(P, (int)head[2], FZ.buf, n);
            break;
        case FZ_L_WIRE:
            if (P->conn != BAD_SOCKET) {
                (void)takeMessages(P, FZ.buf, n);
            }
            break;
        default:
            break;
    }
    ssLog("fuzz: the replayed mutant was taken (no crash)");
}

static int fzHex(char c) {
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

/* $TTYD_NET_FUZZ_INJECT (tests: a message no real game sends, to show a handler leaves it out): messages split
   by ';', each LAYER:FROM:TYPE:SIZE then @OFFSET=HEX ... (SIZE bytes, zero but for the HEX written at each
   OFFSET); LAYER m (ssOnMessage), r (ssOnRel) or f (roomFrame: TYPE the room frame's kind, on the link to
   player FROM); or t:WORD, a relay word as it is (roomText). Handed on once, at $TTYD_NET_FUZZ_FROM frames
   after the first link */
static void fzInject(const char* spec) {
    const char* at = spec;
    while (*at != '\0') {
        const char layer = *at;
        int from = 0, type = 0;
        unsigned size = 0;
        char* end;
        if (layer == 't' && at[1] == ':') {
            /* a relay word, as it is (to the next ';') */
            char word[128];
            size_t k = 0;
            at += 2;
            while (at[k] != '\0' && at[k] != ';' && k < sizeof(word) - 1) {
                word[k] = at[k];
                k++;
            }
            word[k] = '\0';
            ssLog("fuzz: inject: the relay's word \"%s\"", word);
            roomText(word);
            ssLog("fuzz: inject: taken (no crash)");
            at += k;
            at += *at == ';' ? 1 : 0;
            continue;
        }
        if ((layer != 'm' && layer != 'r' && layer != 'f') || at[1] != ':') {
            ssLog("fuzz: inject: can't read \"%s\"", at);
            return;
        }
        from = (int)strtol(at + 2, &end, 10);
        type = *end == ':' ? (int)strtol(end + 1, &end, 10) : 0;
        size = *end == ':' ? (unsigned)strtoul(end + 1, &end, 10) : 0;
        if (size > FZ_MAX) {
            size = FZ_MAX;
        }
        memset(FZ.buf, 0, size);
        while (*end == '@') {
            unsigned off = (unsigned)strtoul(end + 1, &end, 10);
            if (*end != '=') {
                break;
            }
            end++;
            while (fzHex(end[0]) >= 0 && fzHex(end[1]) >= 0) {
                if (off < size) {
                    FZ.buf[off] = (uint8_t)(fzHex(end[0]) * 16 + fzHex(end[1]));
                }
                off++;
                end += 2;
            }
        }
        ssLog("fuzz: inject: %s from player %d, type %d, %u bytes",
              layer == 'm' ? "a message" : layer == 'r' ? "a reliable one" : "a room frame", from, type, size);
        if (layer == 'm') {
            ssOnMessage(from, type, FZ.buf, size);
        } else if (layer == 'r') {
            ssOnRel(from, type, FZ.buf, size);
        } else {
            /* (a frame of the relay's room, TYPE its kind, on the link to player FROM: a joining game's one
               link is the host's) */
            Peer* P = S.host ? NULL : RP;
            int i;
            for (i = 0; P == NULL && i < MAX_PEERS; i++) {
                if (S.peer[i].used && S.peer[i].player == from) {
                    P = &S.peer[i];
                }
            }
            if (P != NULL && S.room) {
                roomFrame(P, type, FZ.buf, size);
            } else {
                ssLog("fuzz: inject: no link to player %d in a room", from);
            }
        }
        ssLog("fuzz: inject: taken (no crash)");
        at = *end == ';' ? end + 1 : end + strlen(end);
    }
}

/* linkHere's (the relay says the other's in the room: this side's key round just went): with
   $TTYD_NET_FUZZ_INJECT_AT=here, the inject once armed (above) is handed on now, before that key agrees */
static void fzLinkHere(void) {
    fzRead();
    if (FZ.inject != NULL && FZ.armed && !FZ.replayDone) {
        FZ.replayDone = 1;
        fzInject(FZ.inject);
    }
}

/* ssNetPump's, each game frame */
static void fzPump(unsigned frame) {
    unsigned k;
    fzRead();
    if (!FZ.on || frame == 0xFFFFFFFFu || !S.on) {
        return;
    }
    if (FZ.base == 0 && fzPeer() == NULL) {
        return;
    }
    if (FZ.base == 0) {
        FZ.base = frame + 1;
    }
    frame -= FZ.base - 1; /* (from here on: frames since the first link) */
    if (frame > FZ.to && !FZ.stopped) {
        FZ.stopped = 1;
        ssLog("fuzz: stopped (%u frames after the first link)", frame);
    }
    if (frame < FZ.from || frame > FZ.to) {
        return;
    }
    if (FZ.inject != NULL) {
        if (!FZ.replayDone && fzPeer() != NULL) {
            if (!FZ.atHere) {
                FZ.replayDone = 1;
                fzInject(FZ.inject);
            } else if (!FZ.armed) {
                FZ.armed = 1;
                ssLog("fuzz: inject: at the next time the other's in the room (before its key)");
            }
        }
        return;
    }
    if (FZ.replay[0] != '\0') {
        if (!FZ.replayDone && fzPeer() != NULL) {
            fzReplay();
        }
        return;
    }
    FZ.inside = 1; /* (what the fuzzer hands on isn't kept as a peer's) */
    for (k = 0; k < FZ.rate; k++) {
        unsigned long long took;
        sFzAt.at = ssNetMs();
        fzOne(frame);
        took = ssNetMs() - sFzAt.at;
        if (took >= FZ_SLOW_MS) {
            ssLog("fuzz: SLOW: %llu ms over one message (%s, from %d, type %d, %u bytes; kept: %s, %d of them before it)",
                  took, kFzLayerName[sFzAt.layer], sFzAt.from, sFzAt.type, (unsigned)sFzAt.n, FZ.last, sFzAt.slow);
            sFzAt.slow++;
        }
    }
    FZ.inside = 0;
    if (frame - FZ.lastLog >= 600) {
        int i;
        char line[200];
        size_t at = 0;
        FZ.lastLog = frame;
        for (i = 0; i < FZ_L_N; i++) {
            if (FZ.sent[i]) {
                at += (size_t)snprintf(line + at, sizeof(line) - at, " %s %llu", kFzLayerName[i], FZ.sent[i]);
            }
        }
        line[at] = '\0';
        ssLog("fuzz: link frame %u, handed on:%s", frame, at ? line : " none yet (no one linked)");
    }
}

#endif
