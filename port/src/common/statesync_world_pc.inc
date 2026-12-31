/* ---- the host's world (protocol 5; docs/STATE_SYNC.md "The host's world") ----
 *
 * Playing together (co-op, coopTogether), the host's game is the only one that changes the world: the story's
 * flags and words, the area's, the pouch, the counts, Mario's stats. Each frame the host compares its world with
 * the one it last sent (G.shadow) and sends what changed as one world delta (SS_R_WORLD): absolute values, the
 * revision it makes (one more than the last) and a hash of the world after it. A guest keeps a mirror, the
 * host's world at that revision, changed by the host's deltas alone, in order; and at the end of each of its
 * frames it pins its game's memory to the mirror (worldPin): whatever its own scripts wrote is undone the same
 * frame and never sent. A guest sends no progress of its own; the host takes none from a guest playing together.
 *
 * The hash after each delta is the mirror's by construction: a difference is a bug of the protocol (logged
 * "WORLD MISMATCH", a test's failure), answered by the host's whole world again (SS_R_WSNAP), never merged.
 *
 * A guest's join: the host's whole world at its revision (SS_R_WSNAP), then the deltas after it. A guest says
 * what its mirror holds (SS_R_WHAVE: the revision and the hash; 0 nothing) after a session begins and after a
 * mismatch; the host answers with the world whole when that isn't its own (statesync_world_pc.inc, below). */

/* world delta ops: u8 op, then its payload (fixed by op) */
enum {
    W_GSWF = 1,  /* u16 word, u32 value */
    W_GSW = 2,   /* u16 index, u8 value */
    W_GSW0 = 3,  /* s32 */
    W_AREA = 4,  /* char[4]: the host's area now (its flags follow whole: W_LSWF/W_LSW for each that isn't 0) */
    W_LSWF = 5,  /* u16 word, u32 value */
    W_LSW = 6,   /* u16 index, u8 value */
    W_ITEM = 7,  /* u8 list, s16 id, u8 count */
    W_COUNTS = 8, /* s16 coins, star pieces, shines */
    W_STATS = 9, /* Stats */
    W_DONE = 10, /* 0.7.1: u8 count, count x WorldDone (port/online_wire.h): what is counted of the lone guests' bundles.
                    Always a delta's last op, and not in the hash: 0.7.0 leaves it out and is in step all the same.
                    Never sent while nobody's bundle was counted */
};
#define WORLD_HDR 22 /* u32 rev, u32 base, u64 hash, u16 ops, u32 hostSession */
#define WORLD_MAX 16384

static struct {
    /* a guest */
    Progress mirror;   /* the host's world at rev */
    Progress pinned;   /* the game's memory as the last pin left it (a change since is this game's own) */
    int have;          /* the mirror holds a world (a snapshot came) */
    int hostOn;        /* the host: its world went out last frame (one coming back on goes out whole first) */
    int stale;         /* a new session with the host: its deltas wait for its whole world again (they follow it) */
    int pinnedOk;      /* pinned is set */
    uint32_t rev;
    uint32_t hostSession;
    unsigned long long hash;
    unsigned asked;    /* the frame the host's whole world was last asked for */
    uint32_t saidRev;
    unsigned saidAt;
    unsigned mismatches;
    unsigned undoneAt[8]; /* the frame each kind's undoing was last logged */
    unsigned undone[8];   /* undone since */
    unsigned pins, pinWrites;
    Stats statsFrom, statsLeft; /* the mirror's stats last written, and the game's after its revision */
    int statsSettled;
    unsigned kindWrites[8]; /* the pin's writes by kind (WK_*), for the status line */
    /* the host */
    uint32_t outRev;
    unsigned holds; /* the guests whose game holds this world now, a bit each (shareTheirs) */
    uint32_t session; /* this host's own (a new one each time it opens a room: a guest's rev from another is
                         nothing to it) */
    unsigned refused; /* progress a guest playing together sent (a protocol error: a newer guest never does) */
    /* 0.7.1, both: what the host counted of each lone guest's bundles, by session (the newest last) */
    WorldDone done[WORLD_DONE_MAX];
    int doneN, doneNew; /* (New: the host's changed since its last delta) */
} W;

/* a player here now, or whose place is kept, is counted under that name */
static int worldDoneHere(uint64_t who) {
    int p;
    for (p = 2; p <= SS_PLAYERS; p++) {
        if (ssNetCountName(p) == who) {
            return 1;
        }
    }
    return 0;
}

/* the host: the bundles counted under that name (ssNetCountName) up to upTo; why (DONE_NO_*): the next one was refused,
   and those after it, 0 none was */
static void worldDoneSet(uint64_t who, uint32_t upTo, uint8_t why) {
    WorldDone d;
    int i;
    if (who == 0) {
        return;
    }
    memset(&d, 0, sizeof(d));
    d.who = who;
    d.upTo = upTo;
    d.refused = why != DONE_OK;
    d.why = why;
    for (i = 0; i < W.doneN && W.done[i].who != who; i++) {
    }
    if (i == WORLD_DONE_MAX) {
        /* (the one counted longest ago of those not here: a game that comes back under new ids never pushes out a
           friend's count) */
        for (i = 0; i < WORLD_DONE_MAX - 1 && worldDoneHere(W.done[i].who); i++) {
        }
    }
    if (i < W.doneN) {
        memmove(&W.done[i], &W.done[i + 1], (size_t)(W.doneN - i - 1) * sizeof(d));
        W.doneN--;
    }
    W.done[W.doneN++] = d;
    W.doneNew = 1;
}

static const WorldDone* worldDoneOf(uint64_t who) {
    int i;
    for (i = 0; i < W.doneN; i++) {
        if (W.done[i].who == who) {
            return &W.done[i];
        }
    }
    return NULL;
}

/* the table as it crosses (u8 count, the entries), and back: the bytes read, 0 none that make sense */
static size_t worldDonePut(uint8_t* out) {
    out[0] = (uint8_t)W.doneN;
    memcpy(out + 1, W.done, (size_t)W.doneN * sizeof(WorldDone));
    return 1 + (size_t)W.doneN * sizeof(WorldDone);
}
static size_t worldDoneGet(const uint8_t* p, size_t n) {
    int i;
    if (n < 1 || p[0] > WORLD_DONE_MAX || n < 1 + p[0] * sizeof(WorldDone)) {
        return 0;
    }
    W.doneN = p[0];
    memcpy(W.done, p + 1, p[0] * sizeof(WorldDone));
    for (i = 0; i < W.doneN; i++) {
        WorldDone* d = &W.done[i];
        if (d->refused != 0 || d->why != DONE_OK) {
            d->refused = 1;
            d->why = d->why == DONE_OK || d->why >= DONE_NO_COUNT ? DONE_NO_VALUE : d->why;
        }
    }
    return 1 + p[0] * sizeof(WorldDone);
}
#define WORLD_DONE_BYTES (1 + 1 + WORLD_DONE_MAX * sizeof(WorldDone))

static int worldHasMirror(void) {
    return W.have;
}

/* the host's world is the host's now: playing together (no mode lending a loadout, no party game) */
static int worldOn(void) {
    return G.on && ssNetConnected() && coopTogether() && !modeHold();
}
static int worldHost(void) {
    return worldOn() && ssNetIsHost();
}
/* a guest in the host's world: its whole world taken (the host's word that the world is its own: a guest never
   guesses from a pick it may not have heard yet) */
static int worldGuest(void) {
    return W.have && worldOn() && !ssNetIsHost() && ssNetMe() >= 2;
}

static unsigned long long worldHash(const Progress* p) {
    unsigned long long h = 0xCBF29CE484222325ull;
    int i, l;
    h = fnv(p->gswf, sizeof(p->gswf), h);
    for (i = 0; i < 0x800; i++) {
        const uint8_t v = i == 0 || ownWord(i) ? 0 : p->gsw[i]; /* (0: the story's step is gsw0, its own op) */
        h = fnv(&v, 1, h);
    }
    h = fnv(&p->gsw0, 4, h);
    h = fnv(p->area, 4, h);
    h = fnv(p->lswf, sizeof(p->lswf), h);
    h = fnv(p->lsw, sizeof(p->lsw), h);
    for (l = 0; l < LISTS; l++) {
        h = fnv(p->count[l], sizeof(p->count[l]), h);
    }
    h = fnv(&p->coins, 2, h);
    h = fnv(&p->starPieces, 2, h);
    h = fnv(&p->shines, 2, h);
    h = fnv(&p->stats.level, 2, h);
    h = fnv(&p->stats.baseMaxHP, 2, h);
    h = fnv(&p->stats.baseMaxFP, 2, h);
    h = fnv(&p->stats.maximumBP, 2, h);
    h = fnv(&p->stats.starPoints, 2, h);
    h = fnv(&p->stats.maximumSP, 2, h);
    h = fnv(&p->stats.rank, 2, h);
    h = fnv(&p->stats.starPowers, 2, h);
    h = fnv(&p->stats.jump, 1, h);
    h = fnv(&p->stats.hammer, 1, h);
    h = fnv(p->stats.partyFlags, sizeof(p->stats.partyFlags), h);
    h = fnv(p->stats.partyHPLevel, sizeof(p->stats.partyHPLevel), h);
    h = fnv(p->stats.partyAttack, sizeof(p->stats.partyAttack), h);
    h = fnv(p->stats.partyTech, sizeof(p->stats.partyTech), h);
    h = fnv(p->stats.partyBaseMaxHP, sizeof(p->stats.partyBaseMaxHP), h);
    return h;
}

/* ---- the host: its world log (a guest back from a drop or a relaunch takes the deltas it missed, not the whole
   world): the last WORLD_LOG deltas, at most WORLD_LOG_BYTES ---- */
#define WORLD_LOG 4096
#define WORLD_LOG_BYTES (2u << 20)
static struct {
    uint8_t* p[WORLD_LOG];
    uint32_t n[WORLD_LOG];
    uint32_t rev[WORLD_LOG];
    int head, count; /* (the oldest at head) */
    size_t bytes;
} WL;

static void worldLogClear(void) {
    int i;
    for (i = 0; i < WL.count; i++) {
        free(WL.p[(WL.head + i) % WORLD_LOG]);
    }
    memset(&WL, 0, sizeof(WL));
}

static void worldLogDrop(void) {
    WL.bytes -= WL.n[WL.head];
    free(WL.p[WL.head]);
    WL.p[WL.head] = NULL;
    WL.head = (WL.head + 1) % WORLD_LOG;
    WL.count--;
}

static void worldLogAdd(uint32_t rev, const uint8_t* p, size_t n) {
    uint8_t* c = (uint8_t*)malloc(n);
    int at;
    if (c == NULL) {
        worldLogClear(); /* (a gap in the log: a guest asking from before it gets the whole world) */
        return;
    }
    memcpy(c, p, n);
    while (WL.count > 0 && (WL.count == WORLD_LOG || WL.bytes + n > WORLD_LOG_BYTES)) {
        worldLogDrop();
    }
    at = (WL.head + WL.count) % WORLD_LOG;
    WL.p[at] = c;
    WL.n[at] = (uint32_t)n;
    WL.rev[at] = rev;
    WL.count++;
    WL.bytes += n;
}

/* the deltas after rev to a player (1), or 0 when the log doesn't reach back that far */
static int worldLogReplay(int to, uint32_t rev) {
    int i, first = -1;
    if (WL.count == 0 || rev == W.outRev) {
        return WL.count > 0 || rev == W.outRev;
    }
    if ((int32_t)(rev - (WL.rev[WL.head] - 1)) < 0 || (int32_t)(rev - W.outRev) > 0) {
        return 0;
    }
    for (i = 0; i < WL.count; i++) {
        if (WL.rev[(WL.head + i) % WORLD_LOG] == rev + 1) {
            first = i;
            break;
        }
    }
    if (first < 0) {
        return 0;
    }
    for (i = first; i < WL.count; i++) {
        const int at = (WL.head + i) % WORLD_LOG;
        ssNetSendRelTo(to, SS_R_WORLD, WL.p[at], WL.n[at]);
    }
    ssLog("world: player %d back at rev %u: the %d deltas after it (not the whole world)", to, rev,
          WL.count - first);
    return 1;
}

/* ---- the host: its world out ---- */

typedef struct WorldOut {
    uint8_t buf[WORLD_MAX + WORLD_DONE_BYTES]; /* (W_DONE's room kept past WORLD_MAX) */
    size_t n;
    unsigned ops;
} WorldOut;

static void worldFlush(WorldOut* o) {
    uint32_t base;
    unsigned long long hash;
    uint16_t ops;
    if (o->ops == 0 && !W.doneNew) {
        return;
    }
    if (W.doneNew) {
        W.doneNew = 0;
        o->buf[o->n] = W_DONE;
        o->n += 1 + worldDonePut(o->buf + o->n + 1);
        o->ops++;
    }
    base = W.outRev;
    W.outRev++;
    hash = worldHash(&G.shadow); /* (the shadow is the world sent: each op went into it as it was written) */
    ops = (uint16_t)o->ops;
    memcpy(o->buf, &W.outRev, 4);
    memcpy(o->buf + 4, &base, 4);
    memcpy(o->buf + 8, &hash, 8);
    memcpy(o->buf + 16, &ops, 2);
    memcpy(o->buf + 18, &W.session, 4);
    ssNetSendRel(SS_R_WORLD, o->buf, o->n);
    worldLogAdd(W.outRev, o->buf, o->n);
    G.sentOps++;
    o->n = WORLD_HDR;
    o->ops = 0;
}

static void worldReserve(WorldOut* o, size_t n) {
    if (o->n + 1 + n > WORLD_MAX) {
        worldFlush(o); /* (a delta that doesn't fit one message: the next revision takes the rest) */
    }
}

static void worldOp(WorldOut* o, uint8_t op, const void* p, size_t n) {
    worldReserve(o, n);
    o->buf[o->n] = op;
    memcpy(o->buf + o->n + 1, p, n);
    o->n += 1 + n;
    o->ops++;
}

static void worldOp16x32(WorldOut* o, uint8_t op, int i, uint32_t v) {
    uint8_t b[6];
    const uint16_t w = (uint16_t)i;
    memcpy(b, &w, 2);
    memcpy(b + 2, &v, 4);
    worldOp(o, op, b, 6);
}

static void worldOp16x8(WorldOut* o, uint8_t op, int i, uint8_t v) {
    uint8_t b[3];
    const uint16_t w = (uint16_t)i;
    memcpy(b, &w, 2);
    b[2] = v;
    worldOp(o, op, b, 3);
}

/* the host each frame (sendDiffs' place, playing together): what changed since the last delta, as one */
static void worldOut(void) {
    static WorldOut sOut; /* (16 KB: not on the stack) */
    WorldOut* o = &sOut;
    Progress* now = &G.scratch;
    Progress* s = &G.shadow;
    int i, l, id;
    if (W.session == 0) {
        W.session = (uint32_t)(ssNetMs() ^ (ssNetMs() >> 32)) | 1u;
    }
    if (!W.hostOn) {
        /* (the world the host's again after a party game or a mode's loadout: the guests' mirrors went with it, so
           the whole world first, then the deltas) */
        W.hostOn = 1;
        if (G.baseline && W.outRev != 0) {
            sendSnapshot(SS_ALL);
            return;
        }
    }
    readProgress(now);
    o->n = WORLD_HDR;
    o->ops = 0;
    for (i = 0; i < 0x100; i++) {
        if (now->gswf[i] != s->gswf[i]) {
            worldReserve(o, 6);
            s->gswf[i] = now->gswf[i];
            worldOp16x32(o, W_GSWF, i, now->gswf[i]);
        }
    }
    for (i = 1; i < 0x800; i++) {
        if (now->gsw[i] != s->gsw[i]) {
            if (!ownWord(i)) {
                worldReserve(o, 3);
                s->gsw[i] = now->gsw[i];
                worldOp16x8(o, W_GSW, i, now->gsw[i]);
            } else {
                s->gsw[i] = now->gsw[i];
            }
        }
    }
    if (now->gsw0 != s->gsw0) {
        worldReserve(o, 4);
        ssLog("story GSW(0) %d -> %d here: sent", s->gsw0, now->gsw0);
        s->gsw0 = now->gsw0;
        worldOp(o, W_GSW0, &now->gsw0, 4);
    }
    if (memcmp(now->area, s->area, 4) != 0) {
        /* (a new area: its flags whole, from nothing) */
        worldReserve(o, 4);
        memcpy(s->area, now->area, 4);
        memset(s->lswf, 0, sizeof(s->lswf));
        memset(s->lsw, 0, sizeof(s->lsw));
        worldOp(o, W_AREA, now->area, 4);
    }
    for (i = 0; i < 0x10; i++) {
        if (now->lswf[i] != s->lswf[i]) {
            worldReserve(o, 6);
            s->lswf[i] = now->lswf[i];
            worldOp16x32(o, W_LSWF, i, now->lswf[i]);
        }
    }
    for (i = 0; i < 0x400; i++) {
        if (now->lsw[i] != s->lsw[i]) {
            worldReserve(o, 3);
            s->lsw[i] = now->lsw[i];
            worldOp16x8(o, W_LSW, i, now->lsw[i]);
        }
    }
    for (l = 0; l < LISTS; l++) {
        for (id = 1; id < IDS; id++) {
            if (now->count[l][id] != s->count[l][id]) {
                uint8_t b[4];
                const int16_t v = (int16_t)id;
                worldReserve(o, 4);
                ssLog("item %d %+d here (list %d): sent", id, (int)now->count[l][id] - (int)s->count[l][id], l);
                s->count[l][id] = now->count[l][id];
                b[0] = (uint8_t)l;
                memcpy(b + 1, &v, 2);
                b[3] = now->count[l][id];
                worldOp(o, W_ITEM, b, 4);
            }
        }
    }
    if (now->coins != s->coins || now->starPieces != s->starPieces || now->shines != s->shines) {
        int16_t c[3];
        worldReserve(o, sizeof(c));
        ssLog("coins %+d, star pieces %+d, shines %+d here: sent", now->coins - s->coins,
              now->starPieces - s->starPieces, now->shines - s->shines);
        s->coins = now->coins;
        s->starPieces = now->starPieces;
        s->shines = now->shines;
        c[0] = now->coins;
        c[1] = now->starPieces;
        c[2] = now->shines;
        worldOp(o, W_COUNTS, c, sizeof(c));
    }
    if (memcmp(&now->stats, &s->stats, sizeof(Stats)) != 0) {
        worldReserve(o, sizeof(Stats));
        s->stats = now->stats;
        worldOp(o, W_STATS, &now->stats, sizeof(Stats));
    }
    worldFlush(o);
}

/* the host's shadow is the world it sent (its revision's): only worldOut changes it */
static int worldShadowOwned(void) {
    return W.hostOn && G.on && ssNetIsHost() && coopTogether() && !modeHold();
}

/* the host: that guest's game holds this world now (SS_ALL: everyone's), whatever it played before */
static void worldHoldsSet(int player) {
    int p;
    W.holds |= player == SS_ALL ? ~0u : 1u << player;
    for (p = 1; p <= SS_PLAYERS; p++) {
        if (player == SS_ALL || player == p) {
            G.pl[p].titleFile = 0;
            G.pl[p].replay = REPLAY_NONE;
        }
    }
}

/* the host: its whole world, at its revision, to a guest (SS_ALL: every one) */
static void worldSnapshot(int to) {
    static uint8_t sBuf[16 + sizeof(Progress) + WORLD_DONE_BYTES];
    size_t n = 16 + sizeof(Progress);
    unsigned long long hash;
    if (getenv("TTYD_SYNC_WORLD_HOLD") != NULL && G.frame < (unsigned)atoi(getenv("TTYD_SYNC_WORLD_HOLD"))) {
        /* (tests: $TTYD_SYNC_WORLD_HOLD=<frame>: the host's whole world not sent before it, as a guest whose join is
           slow has not taken it when the pick comes) */
        ssLog("test: the host's whole world held back");
        return;
    }
    worldOut(); /* (this frame's changes first: the snapshot is the world as sent, at the revision sent) */
    hash = worldHash(&G.shadow);
    memcpy(sBuf, &W.outRev, 4);
    memcpy(sBuf + 4, &W.session, 4);
    memcpy(sBuf + 8, &hash, 8);
    memcpy(sBuf + 16, &G.shadow, sizeof(Progress));
    if (W.doneN > 0) {
        n += worldDonePut(sBuf + n); /* (after the world: an older game reads no further) */
    }
    ssNetSendRelTo(to, SS_R_WSNAP, sBuf, n);
    worldHoldsSet(to);
    if (to == SS_ALL) {
        ssLog("world: the whole world at rev %u to every player (story %d)", W.outRev, G.shadow.gsw0);
    } else {
        ssLog("world: the whole world at rev %u to player %d (story %d)", W.outRev, to, G.shadow.gsw0);
    }
}

/* the host: what a guest's mirror holds (SS_R_WHAVE): the world whole when it isn't this host's now */
static void worldHaveRel(int from, const uint8_t* p, size_t n) {
    uint32_t rev = 0, session = 0;
    unsigned long long hash = 0;
    if (!ssNetIsHost() || from < 2 || from > SS_PLAYERS || n < 16) {
        return;
    }
    memcpy(&rev, p, 4);
    memcpy(&hash, p + 4, 8);
    memcpy(&session, p + 12, 4);
    if (rev != 0 && W.session != 0 && session == W.session) {
        worldHoldsSet(from); /* (a party game on or not) */
    }
    if (!worldHost() || !G.baseline) {
        return; /* (the session's own snapshot comes once there's a file's world) */
    }
    if (rev != 0 && rev == W.outRev && session == W.session && hash == worldHash(&G.shadow)) {
        uint8_t ack[WORLD_HDR];
        uint16_t ops = 0;
        memcpy(ack, &W.outRev, 4);
        memcpy(ack + 4, &W.outRev, 4);
        memcpy(ack + 8, &hash, 8);
        memcpy(ack + 16, &ops, 2);
        memcpy(ack + 18, &W.session, 4);
        ssNetSendRelTo(from, SS_R_WORLD, ack, sizeof(ack));
        ssLog("world: player %d holds rev %u: in step", from, rev);
        return;
    }
    if (rev != 0 && rev != W.outRev && session == W.session && hash != 0 && worldLogReplay(from, rev)) {
        return; /* (back from a drop, a new session, a relaunch: the deltas it missed, in order) */
    }
    ssLog("world: player %d holds rev %u (this host's %u%s): the whole world", from, rev, W.outRev,
          session == W.session ? "" : ", another host's session");
    sendSnapshot(from); /* (its tests' rules too: $TTYD_SYNC_NO_SNAPSHOT) */
}

/* ---- a guest: the mirror ---- */

static void worldAskWhole(const char* why) {
    uint8_t m[16];
    const uint32_t zero = 0;
    const unsigned long long h0 = 0;
    if (W.asked != 0 && G.frame - W.asked < 120) {
        return;
    }
    W.asked = G.frame;
    W.have = 0;
    memcpy(m, &zero, 4);
    memcpy(m + 4, &h0, 8);
    memcpy(m + 12, &zero, 4);
    ssNetSendRelTo(1, SS_R_WHAVE, m, sizeof(m));
    ssLog("world: the host's whole world asked for (%s)", why);
}

/* a guest's session with the host began: what its mirror holds */
static void worldHelloForce(int force) {
    uint8_t m[16];
    const uint32_t rev = W.have ? W.rev : 0;
    if (ssNetIsHost() || ssNetMe() < 2) {
        return;
    }
    if (!force && W.saidAt != 0 && W.saidRev == rev && G.frame - W.saidAt < 60) {
        return; /* (said this frame or just now: the session's start and the file's both ask) */
    }
    W.saidRev = rev;
    W.saidAt = G.frame;
    memcpy(m, &rev, 4);
    memcpy(m + 4, &W.hash, 8);
    memcpy(m + 12, &W.hostSession, 4);
    ssNetSendRelTo(1, SS_R_WHAVE, m, sizeof(m));
}

static void worldHello(void) {
    worldHelloForce(0);
}

/* a guest: a new session with the host (not one resumed): the reliable stream starts again, so the deltas sent
   while apart never come; the host's whole world does (its session's snapshot), and the deltas after it */
static void worldSessionNew(void) {
    W.stale = W.have;
    if (W.have) {
        worldHelloForce(1); /* (what it holds: the host sends the deltas after it, or the whole world) */
    }
}

/* the game's memory set from the mirror wherever it differs (each frame's end, and as a delta comes): only the
   words that differ are written (a frame with nothing new compares and writes nothing). A difference from what
   the last pin left is this game's own change, undone (logged once a minute for each kind) */
enum { WK_GSWF, WK_GSW, WK_GSW0, WK_LSW, WK_ITEMS, WK_COUNTS, WK_STATS };
static void worldUndone(int kind, const char* what, int index) {
    W.undone[kind]++;
    if (W.undoneAt[kind] == 0 || G.frame - W.undoneAt[kind] >= 3600) {
        W.undoneAt[kind] = G.frame;
        if (index < 0) {
            ssLog("world: this game's own change to %s undone: the host's world (%u since)", what, W.undone[kind]);
        } else {
            ssLog("world: this game's own change to %s %d undone: the host's world (%u since)", what, index,
                  W.undone[kind]);
        }
        W.undone[kind] = 0;
    }
}

static void worldPin(void) {
    static Progress sSafe; /* (the mirror kept to this game's ranges and tables: what is written) */
    const Progress* m = &sSafe;
    Progress* last = &W.pinned;
    PouchData* pd;
    char myArea[4];
    int i, l, id, statsDiffer, writes = 0;
    if (!W.have || gp == NULL || !G.baseline || (G.seq != SEQ_GAME && G.seq != SEQ_BATTLE)) {
        return;
    }
    pd = pouchGetPtr();
    W.pins++;
    sSafe = W.mirror;
    sSafe.gsw0 = sSafe.gsw0 < 0 ? 0 : sSafe.gsw0;
    for (l = 0; l < LISTS; l++) {
        for (id = 0; id < IDS; id++) {
            if (sSafe.count[l][id] != 0 && !itemOk(l, id)) {
                sSafe.count[l][id] = 0;
            }
        }
    }
    sSafe.coins = clampTo(sSafe.coins, 0, 9999);
    sSafe.starPieces = clampTo(sSafe.starPieces, 0, 999);
    sSafe.shines = clampTo(sSafe.shines, 0, 999);
    statsClamp(&sSafe.stats);
    for (i = 0; i < 0x100; i++) {
        if (gp->gswf[i] != m->gswf[i]) {
            if (W.pinnedOk && gp->gswf[i] != last->gswf[i]) {
                worldUndone(WK_GSWF, "GSWF word", i);
            }
            gp->gswf[i] = m->gswf[i];
            writes++;
            W.kindWrites[WK_GSWF]++;
        }
    }
    for (i = 1; i < 0x800; i += 64) {
        int k;
        const int end = i + 64 < 0x800 ? i + 64 : 0x800;
        if (!memcmp(gp->gsw + i, m->gsw + i, (size_t)(end - i))) {
            continue; /* (64 words alike: the usual frame compares and writes nothing) */
        }
        for (k = i; k < end; k++) {
            if (gp->gsw[k] != m->gsw[k] && !ownWord(k)) {
                if (W.pinnedOk && gp->gsw[k] != last->gsw[k]) {
                    worldUndone(WK_GSW, "GSW", k);
                }
                gp->gsw[k] = m->gsw[k];
                writes++;
                W.kindWrites[WK_GSW]++;
            }
        }
    }
    if (gp->gsw0 != m->gsw0) {
        if (W.pinnedOk && gp->gsw0 != last->gsw0) {
            worldUndone(WK_GSW0, "the story's step", gp->gsw0);
        }
        gp->gsw0 = m->gsw0;
        writes++;
        W.kindWrites[WK_GSW0]++;
    }
    area(gp->currentMapName, myArea);
    if (!memcmp(myArea, m->area, 4)) {
        /* (the host's area: its flags are the host's; another area's are this game's own until it comes) */
        if (memcmp(gp->lswf, m->lswf, sizeof(m->lswf)) != 0 || memcmp(gp->lsw, m->lsw, sizeof(m->lsw)) != 0) {
            if (W.pinnedOk && !memcmp(last->area, myArea, 4) &&
                (memcmp(gp->lswf, last->lswf, sizeof(last->lswf)) != 0 ||
                 memcmp(gp->lsw, last->lsw, sizeof(last->lsw)) != 0)) {
                worldUndone(WK_LSW, "the area's flags", -1);
            }
            memcpy(gp->lswf, m->lswf, sizeof(gp->lswf));
            memcpy(gp->lsw, m->lsw, sizeof(gp->lsw));
            writes++;
            W.kindWrites[WK_LSW]++;
        }
        C.areaPending = 0;
    }
    /* the pouch: by counts, the extra ones out first (a full bag makes room), then the missing in */
    readProgress(&G.scratch);
    if (memcmp(G.scratch.count, m->count, sizeof(m->count)) != 0) {
        int changed = 0;
        if (W.pinnedOk && memcmp(G.scratch.count, last->count, sizeof(last->count)) != 0) {
            worldUndone(WK_ITEMS, "the pouch", -1);
        }
        for (l = 0; l < LISTS; l++) {
            for (id = 1; id < IDS; id++) {
                int k;
                for (k = m->count[l][id]; k < G.scratch.count[l][id] && removeItem(l, id); k++) {
                    changed++;
                }
            }
        }
        for (l = 0; l < LISTS; l++) {
            for (id = 1; id < IDS; id++) {
                int k;
                if (!itemOk(l, id)) {
                    continue;
                }
                for (k = G.scratch.count[l][id]; k < m->count[l][id] && addItem(l, id); k++) {
                    changed++;
                }
            }
        }
        writes += changed;
        W.kindWrites[WK_ITEMS] += (unsigned)changed;
    }
    if (pd->coins != m->coins || pd->starPieceCount != m->starPieces || pd->shineSpriteCount != m->shines) {
        if (W.pinnedOk && (pd->coins != last->coins || pd->starPieceCount != last->starPieces ||
                           pd->shineSpriteCount != last->shines)) {
            worldUndone(WK_COUNTS, "the coins, now", pd->coins);
        }
        pd->coins = m->coins;
        pd->starPieceCount = m->starPieces;
        pd->shineSpriteCount = m->shines;
        writes++;
        W.kindWrites[WK_COUNTS]++;
    }
    /* (the game's own revision of the stats, pouchReviseMarioParam/PartyParam, may settle a value the host's game
       left as it was: a partner's max HP from its level's table. The stats as written from this mirror and as the
       game then left them are kept: the same again is no difference, never written each frame) */
    statsDiffer = memcmp(&G.scratch.stats, &m->stats, sizeof(Stats)) != 0 &&
                  !(W.statsSettled && !memcmp(&W.statsFrom, &m->stats, sizeof(Stats)) &&
                    !memcmp(&W.statsLeft, &G.scratch.stats, sizeof(Stats)));
    if (statsDiffer) {
        const Stats* r = &m->stats;
        if (W.pinnedOk && memcmp(&G.scratch.stats, &last->stats, sizeof(Stats)) != 0) {
            worldUndone(WK_STATS, "Mario's stats, level", G.scratch.stats.level);
        }
        W.statsFrom = m->stats;
        pd->level = r->level;
        pd->baseMaxHP = r->baseMaxHP;
        pd->baseMaxFP = r->baseMaxFP;
        pd->maximumBP = r->maximumBP;
        pd->starPoints = r->starPoints;
        pd->maximumSP = r->maximumSP;
        pd->rank = r->rank;
        pd->starPowersObtained = r->starPowers;
        pd->jumpLevel = r->jump;
        pd->hammerLevel = r->hammer;
        for (i = 0; i < 8; i++) {
            PouchPartyData* d = &pd->partyData[i];
            d->flags = r->partyFlags[i];
            d->HPLevel = r->partyHPLevel[i];
            d->attackLevel = r->partyAttack[i];
            d->techLevel = r->partyTech[i];
            d->baseMaxHP = r->partyBaseMaxHP[i];
        }
        pouchReviseMarioParam();
        pouchRevisePartyParam();
        writes++;
        W.kindWrites[WK_STATS]++;
    }
    /* what this pin left: the next difference from it is this game's own */
    memcpy(last->gswf, gp->gswf, sizeof(last->gswf));
    memcpy(last->gsw, gp->gsw, sizeof(last->gsw));
    last->gsw0 = gp->gsw0;
    memcpy(last->area, myArea, 4);
    memcpy(last->lswf, gp->lswf, sizeof(last->lswf));
    memcpy(last->lsw, gp->lsw, sizeof(last->lsw));
    if (writes > 0) {
        readProgress(&G.scratch);
    }
    if (statsDiffer) {
        W.statsLeft = G.scratch.stats;
        W.statsSettled = 1;
    }
    memcpy(last->count, G.scratch.count, sizeof(last->count));
    last->coins = pd->coins;
    last->starPieces = pd->starPieceCount;
    last->shines = pd->shineSpriteCount;
    last->stats = G.scratch.stats;
    W.pinnedOk = 1;
    W.pinWrites += (unsigned)writes;
    /* (this game's own shadow is the host's world: nothing of it is a change to send if the world is ever its
       own again, a party game's pick) */
    G.shadow = G.scratch;
}

/* a guest whose mirror holds the host's world, playing together now */
static int worldMirrorHeld(void) {
    return worldGuest();
}

int ssWorldMirrorHeld(void) {
    return worldMirrorHeld();
}

/* each frame's end: the pin, where this game takes the host's world now (the field: a battle's or a scene's
   world is the battle's until it ends, as the host's deltas wait meanwhile) */
static void worldPinFrame(void) {
    static uint32_t sLetGo; /* the mirror let go for a mode; then the frame this game was together again (0: not) */
    static uint32_t sBackAt;
    if (!G.on || ssNetIsHost() || W.have) {
        sLetGo = sBackAt = 0;
    }
    if (G.on && (!coopTogether() || modeHold())) {
        /* (a party game, a mode's lent loadout: the world each game's own meanwhile; the host's whole world comes
           again after) */
        W.hostOn = 0;
        if (W.have && !ssNetIsHost()) {
            W.have = 0;
            sLetGo = 1;
            ssLog("world: playing apart for now: the mirror let go");
        }
        sBackAt = 0;
        return;
    }
    if (sLetGo && worldOn()) {
        /* (the host out of the mode first, its world sent while this game was still in it: let go, and nothing sent it
           again until the digests said drift, ten seconds in which what the host changed didn't show here. The host's
           pick usually brings it: asked for only when it hasn't) */
        if (sBackAt == 0) {
            sBackAt = G.frame != 0 ? G.frame : 1;
        } else if (G.frame - sBackAt >= 60) {
            sLetGo = sBackAt = 0;
            worldAskWhole("playing together again");
        }
    }
    if (worldMirrorHeld() && !relMustWait(SS_R_WORLD) && G.seq == SEQ_GAME) {
        worldPin();
        partyPin(); /* (HP, FP, Star Power and the worn badges: statesync_party_pc.inc) */
    }
}

static void worldApplyOps(const uint8_t* p, size_t n, unsigned ops) {
    Progress* m = &W.mirror;
    size_t at = 0;
    unsigned k;
    for (k = 0; k < ops && at < n; k++) {
        const uint8_t op = p[at++];
        uint16_t w;
        uint32_t v;
        switch (op) {
            case W_GSWF:
            case W_LSWF:
                if (at + 6 > n) {
                    return;
                }
                memcpy(&w, p + at, 2);
                memcpy(&v, p + at + 2, 4);
                if (op == W_GSWF) {
                    m->gswf[w & 0xFF] = v;
                } else {
                    m->lswf[w & 0xF] = v;
                }
                at += 6;
                break;
            case W_GSW:
            case W_LSW:
                if (at + 3 > n) {
                    return;
                }
                memcpy(&w, p + at, 2);
                if (op == W_GSW) {
                    if (!ownWord(w & 0x7FF)) {
                        m->gsw[w & 0x7FF] = p[at + 2];
                    }
                } else {
                    m->lsw[w & 0x3FF] = p[at + 2];
                }
                at += 3;
                break;
            case W_GSW0:
                if (at + 4 > n) {
                    return;
                }
                memcpy(&m->gsw0, p + at, 4);
                at += 4;
                break;
            case W_AREA:
                if (at + 4 > n) {
                    return;
                }
                memcpy(m->area, p + at, 4);
                memset(m->lswf, 0, sizeof(m->lswf));
                memset(m->lsw, 0, sizeof(m->lsw));
                at += 4;
                break;
            case W_ITEM:
                if (at + 4 > n) {
                    return;
                }
                {
                    const int l = p[at] & 3, id = rd16(p + at + 1);
                    if (id > 0 && id < IDS) {
                        m->count[l][id] = p[at + 3]; /* (as the host has it: the pin takes only items of their list) */
                    }
                }
                at += 4;
                break;
            case W_COUNTS:
                if (at + 6 > n) {
                    return;
                }
                m->coins = (int16_t)rd16(p + at); /* (as the host has them: the pin keeps them to the game's ranges) */
                m->starPieces = (int16_t)rd16(p + at + 2);
                m->shines = (int16_t)rd16(p + at + 4);
                at += 6;
                break;
            case W_STATS:
                if (at + sizeof(Stats) > n) {
                    return;
                }
                memcpy(&m->stats, p + at, sizeof(Stats)); /* (as the host has them: the pin clamps its copy) */
                at += sizeof(Stats);
                break;
            case W_DONE: {
                const size_t k = worldDoneGet(p + at, n - at);
                if (k == 0) {
                    return;
                }
                at += k;
                break;
            }
            default:
                ssLog("world: op %d not known: the rest of rev %u left out", op, W.rev);
                return;
        }
    }
}

/* a mismatch's mirror, kept to compare with the host's whole world when it comes: where they differ (a bug's
   place, for the log) */
static Progress sMismatched;
static int sMismatchKept;

static void worldMismatchSay(const Progress* a, const Progress* b) {
    int i, l;
    for (i = 0; i < 0x100; i++) {
        if (a->gswf[i] != b->gswf[i]) {
            ssLog("world: the mismatch was GSWF word %d (mirror %08x, the host's %08x)", i, a->gswf[i], b->gswf[i]);
            return;
        }
    }
    for (i = 1; i < 0x800; i++) {
        if (a->gsw[i] != b->gsw[i] && !ownWord(i)) {
            ssLog("world: the mismatch was GSW %d (mirror %d, the host's %d)", i, a->gsw[i], b->gsw[i]);
            return;
        }
    }
    if (a->gsw0 != b->gsw0 || memcmp(a->area, b->area, 4) != 0) {
        ssLog("world: the mismatch was the story or the area (%d %.4s, the host's %d %.4s)", a->gsw0, a->area, b->gsw0,
              b->area);
        return;
    }
    for (i = 0; i < 0x10; i++) {
        if (a->lswf[i] != b->lswf[i]) {
            ssLog("world: the mismatch was LSWF word %d (mirror %08x, the host's %08x)", i, a->lswf[i], b->lswf[i]);
            return;
        }
    }
    for (i = 0; i < 0x400; i++) {
        if (a->lsw[i] != b->lsw[i]) {
            ssLog("world: the mismatch was LSW %d (mirror %d, the host's %d)", i, a->lsw[i], b->lsw[i]);
            return;
        }
    }
    for (l = 0; l < LISTS; l++) {
        for (i = 0; i < IDS; i++) {
            if (a->count[l][i] != b->count[l][i]) {
                ssLog("world: the mismatch was item %d of list %d (mirror %d, the host's %d)", i, l, a->count[l][i],
                      b->count[l][i]);
                return;
            }
        }
    }
    if (a->coins != b->coins || a->starPieces != b->starPieces || a->shines != b->shines) {
        ssLog("world: the mismatch was the counts (mirror %d %d %d, the host's %d %d %d)", a->coins, a->starPieces,
              a->shines, b->coins, b->starPieces, b->shines);
        return;
    }
    {
        const uint8_t* x = (const uint8_t*)&a->stats;
        const uint8_t* y = (const uint8_t*)&b->stats;
        for (i = 0; i < (int)sizeof(Stats); i++) {
            if (x[i] != y[i]) {
                ssLog("world: the mismatch was the stats' byte %d (mirror %02x, the host's %02x)", i, x[i], y[i]);
                return;
            }
        }
    }
    ssLog("world: the mismatch isn't in the host's whole world now (a change since put it right)");
}

/* a guest: one world delta of the host's */
static void worldRel(const uint8_t* p, size_t n) {
    uint32_t rev, base, session;
    unsigned long long hash, mine;
    uint16_t ops;
    if (n < WORLD_HDR || ssNetIsHost()) {
        return;
    }
    memcpy(&rev, p, 4);
    memcpy(&base, p + 4, 4);
    memcpy(&hash, p + 8, 8);
    memcpy(&ops, p + 16, 2);
    memcpy(&session, p + 18, 4);
    if (!W.have) {
        return; /* (before the host's whole world: it carries this one) */
    }
    if (W.stale) {
        /* (a new session: the deltas sent while apart never come; the host sends those after this mirror's rev,
           or the whole world. A live one before them is newer than this mirror: left, it comes again after) */
        if (session != W.hostSession || base != W.rev) {
            return;
        }
        W.stale = 0;
        C.took = 1;
    }
    if (session != W.hostSession || base != W.rev) {
        if (session == W.hostSession && (int32_t)(rev - W.rev) <= 0) {
            return; /* (one this mirror has: a resend) */
        }
        W.mismatches++;
        ssLog("WORLD MISMATCH rev %u: its base %u isn't this mirror's rev %u%s", rev, base, W.rev,
              session != W.hostSession ? " (another host's session)" : "");
        resyncWorldMismatch(); /* (not healed in a few seconds: the whole state again, statesync_resync_pc.inc) */
        worldAskWhole("a delta out of order");
        return;
    }
    worldApplyOps(p + WORLD_HDR, n - WORLD_HDR, ops);
    W.rev = rev;
    mine = worldHash(&W.mirror);
    W.hash = hash;
    G.applied++;
    if (mine != hash) {
        W.mismatches++;
        ssLog("WORLD MISMATCH rev %u: the mirror's hash %016llx, the host's %016llx (%u ops)", rev, mine, hash,
              (unsigned)ops);
        sMismatched = W.mirror;
        sMismatchKept = 1;
        resyncWorldMismatch();
        worldAskWhole("the mirror's hash differs");
        return;
    }
    worldPinFrame();
}

/* tests (the fuzzer): the head of the delta this guest's mirror wants next, changing nothing: its bytes, 0 none */
size_t ssWorldNext(uint8_t* out) {
    const uint32_t rev = W.rev + 1;
    const unsigned long long hash = W.have ? worldHash(&W.mirror) : 0;
    const uint16_t ops = 1;
    if (!W.have || ssNetIsHost()) {
        return 0;
    }
    memcpy(out, &rev, 4);
    memcpy(out + 4, &W.rev, 4);
    memcpy(out + 8, &hash, 8);
    memcpy(out + 16, &ops, 2);
    memcpy(out + 18, &W.hostSession, 4);
    return WORLD_HDR;
}

/* a watcher's game holds the host's world too, the pin writes it (and in a room where each plays their own game, the
   host's progress is merged into it): never saved over its own file, and its own game to go back to */
static void watcherTakes(void) {
    if (!sHostWorld) {
        ownKeepTry(1);
        K.ownSlot = coopOwnFile();
        sHostWorld = 1;
    }
    snprintf(sWorldRoom, sizeof(sWorldRoom), "%s", ssNetCode());
}

/* a guest: the host's whole world */
static void worldSnapRel(const uint8_t* p, size_t n) {
    uint32_t rev, session;
    unsigned long long hash;
    if (n < 16 + sizeof(Progress) || ssNetIsHost()) {
        return;
    }
    memcpy(&rev, p, 4);
    memcpy(&session, p + 4, 4);
    memcpy(&hash, p + 8, 8);
    if (resyncSnapDropped()) {
        return;
    }
    if (sMismatchKept) {
        static Progress sHost;
        memcpy(&sHost, p + 16, sizeof(Progress));
        worldMismatchSay(&sMismatched, &sHost);
        sMismatchKept = 0;
    }
    memcpy(&W.mirror, p + 16, sizeof(Progress)); /* (exactly the host's: its hash is the host's; what the pin
                                                     writes into this game is kept to the game's ranges there) */
    W.doneN = 0;
    (void)worldDoneGet(p + 16 + sizeof(Progress), n - 16 - sizeof(Progress));
    W.rev = rev;
    W.hostSession = session;
    W.hash = hash;
    W.have = 1;
    W.stale = 0;
    W.statsSettled = 0;
    W.pinnedOk = 0;
    W.asked = 0;
    if (worldHash(&W.mirror) != hash) {
        /* (an item the host has that this game's tables don't take, progressCheck: the same disc says never) */
        ssLog("world: the host's whole world at rev %u taken, its hash differs here (%016llx, %016llx)", rev,
              worldHash(&W.mirror), hash);
        W.hash = worldHash(&W.mirror);
    }
    if (!G.watch) {
        /* (the co-op guest's bookkeeping: its own file to go back to, the area's, the join's step 4. The host's
           whole world says it plays together, whatever this game has heard of the host's pick yet) */
        takeSnapshot(&W.mirror);
    } else {
        watcherTakes();
    }
    readProgress(&G.shadow);
    ssLog("world: the host's whole world taken at rev %u (story %d%s)", rev, W.mirror.gsw0,
          worldOn() ? "" : "; playing apart here for now");
    resyncWorldTaken();
    worldPinFrame();
}

/* a guest playing together sent progress of its own (a protocol error: never taken, never passed on) */
static int worldRefuse(int from, int type) {
    if (!worldHost() || from < 2 || type == SS_R_DIGEST ||
        !((type >= SS_R_SNAPSHOT && type <= SS_R_COUNTS_ABS) || type == SS_R_WORLD || type == SS_R_WSNAP)) {
        return 0;
    }
    if (type == SS_R_SNAPSHOT) {
        /* (a guest's own file at its join, before the host's world came: never taken; its answer is the host's
           whole world) */
        if (G.baseline) {
            ssLog("world: player %d joins with its own file: the host's whole world to it", from);
            sendSnapshot(from);
        }
        return 1;
    }
    if (W.refused++ < 4) {
        ssLog("world: player %d's progress (type %d) not taken: playing together, the host's world is the world",
              from, type);
    }
    return 1;
}

/* ---- whose progress crosses (port/progress_share.h: the one rule; docs/STATE_SYNC.md) ---- */

static PortSharePlay sharePlay(void) {
    return coopTogether() ? PORT_SHARE_TOGETHER : C.pick < 0 ? PORT_SHARE_OWN : PORT_SHARE_PARTY;
}

static PortShareGame shareMine(void) {
    if (sHostWorld && (ssNetIsHost() || strcmp(sWorldRoom, ssNetCode()) == 0)) {
        return PORT_SHARE_WORLD;
    }
    if (sHostWorld) {
        return PORT_SHARE_TITLE; /* (another room's host's, still in memory: nobody's here) */
    }
    if (portTitleTempFile()) {
        return G.watch ? PORT_SHARE_FILE : PORT_SHARE_TITLE; /* (a watcher gives none and shows the host's in it) */
    }
    if (portChapterActive() > 0) {
        return PORT_SHARE_REPLAY;
    }
    return ssNetIsHost() ? PORT_SHARE_WORLD : PORT_SHARE_FILE;
}

/* player p's, as far as this game knows. The host knows whose game holds its world (W.holds); a guest hears of another
   guest's only through the host, which passes on what crosses */
static PortShareGame shareTheirs(int p) {
    if (p >= 1 && p <= SS_PLAYERS && G.pl[p].titleFile) {
        return PORT_SHARE_TITLE;
    }
    if (p >= 1 && p <= SS_PLAYERS && G.pl[p].replay != REPLAY_NONE) {
        return PORT_SHARE_REPLAY;
    }
    return !ssNetIsHost() || (p >= 1 && p <= SS_PLAYERS && (W.holds >> p & 1)) ? PORT_SHARE_WORLD : PORT_SHARE_FILE;
}

/* progress goes between this game and player p's, either way */
static int progressCrosses(int p) {
    return portShareCrosses(sharePlay(), shareMine(), shareTheirs(p));
}

/* ... with anyone it is linked to */
static int progressAny(void) {
    int p;
    for (p = 1; p <= SS_PLAYERS; p++) {
        if (p != ssNetMe() && ssNetLinked(p) && progressCrosses(p)) {
            return 1;
        }
    }
    return sharePlay() == PORT_SHARE_TOGETHER;
}

static PortShareKind relKind(int type); /* (statesync_pc.c's end: every message's name is known there) */

/* another player's scene, act or world may reach into this game, and this one's into theirs */
int ssHostsCross(void) {
    return portShareKindCrosses(sharePlay(), PORT_SHARE_K_HOST);
}

/* What the room plays by its pick alone. A raid, a versus fight or a Lua mode ends in each game at its own moment: the
   host out of it first, its whole world, its changes and its next scene come while this game is still in it. They wait
   for its end here (relMustWait, sceneFrame), as what the host's world sends always did, and aren't lost */
static PortSharePlay roomPlay(void) {
    return pickTogether(C.pick) ? PORT_SHARE_TOGETHER : sharePlay();
}

int ssHostsRoom(void) {
    return portShareKindCrosses(roomPlay(), PORT_SHARE_K_HOST);
}

/* a reliable message as it comes (one that waits is asked before it waits: it belongs to what was played then): 1 it is
   taken, and passed on */
static int relCrosses(int from, int type, const uint8_t* p, size_t n) {
    static unsigned sSaid;
    const int waits = type < SS_R_BATTLE || type == SS_R_SCENE; /* (takeRel; a scene's start: sceneFrame) */
    if (portShareKindCrosses(waits ? roomPlay() : sharePlay(), relKind(type)) || (type == SS_R_SCENE && !ssSceneStarts(p, n))) {
        return 1; /* (a scene's end always comes: this game may be held for it still, from when it was together) */
    }
    if (sSaid++ < 8) {
        ssLog("player %d's message (type %d) not taken: %s", from, type,
              relKind(type) == PORT_SHARE_K_NEW ? "not known here" : "everyone is in their own place here");
    }
    return 0;
}

/* a message of a file's progress (progressType) to a player (SS_ALL: every one): the only way out for one */
static void progressOut(int to, int type, const void* p, size_t n) {
    int q;
    for (q = 1; q <= SS_PLAYERS; q++) {
        if (q != ssNetMe() && (to == SS_ALL || to == q) && progressCrosses(q)) {
            ssNetSendRelTo(q, type, p, n);
        }
    }
}

/* the title's no-save file (title_menu_aurora.c tempPrepare), which an older game sends as any other's: it stands at the
   story table's last step, and the story as it is played ends one before (gor_00.c, STORY_STG9_02_RETURN_TO_ROGUEPORT).
   Its level, partners and Star Powers say nothing: it is played on, and the host's progress is made one with it */
static int titleProgress(const Progress* r) {
    return r->gsw0 >= STORY_STG9_END_ROGUEPORT && !openStamp(r->gsw);
}

/* the chapter this file is in the middle of again, as Chapter select marks it in the save (chapters_aurora.c mark) */
static int replayMark(const Progress* r) {
    int i, chapter = 0;
    for (i = 0; i < 4; i++) {
        const int f = PORT_GSWF_CHAPTER_REPLAY_FIRST + i;
        chapter |= (int)(r->gswf[f / 32] >> (f % 32) & 1u) << i;
    }
    return chapter;
}

/* ... with its story moved: 0.7.1's Trick practice warps in a room too, and says nothing of it. Known by what is lent in
   it: the last bosses are in its Tattle Log, which no file has before its story is over (a New Game+ that kept the Log
   apart), and Star Powers whose Crystal Stars it doesn't have. It may have those since, from the host it was made one
   with; it is still the title's then, if it was before (was), unless its story is over with all of them */
static int titleMoved(const Progress* r, int was) {
    static const uint16_t kLast[] = {UNIT_GLOOMTAIL, UNIT_BOWSER_CHAPTER8, UNIT_GRODUS, UNIT_SHADOW_QUEEN_DEMON,
                                     UNIT_BONETAIL};
    size_t k;
    int i, all = 1, lent = 0;
    for (k = 0; k < sizeof(kLast) / sizeof(kLast[0]); k++) {
        const int f = GSWF_TATTLE_BASE + kLast[k];
        if (!(r->gswf[f / 32] >> (f % 32) & 1u)) {
            return 0;
        }
    }
    for (i = 1; i <= 7; i++) {
        if (!(r->stats.partyFlags[i] & POUCH_PARTY_FLAG_JOINED)) {
            return 0;
        }
        if (r->count[L_KEY][ITEM_DIAMOND_STAR + i - 1] == 0) {
            all = 0;
            lent |= r->stats.starPowers >> i & 1;
        }
    }
    if (r->stats.level < 15 || openStamp(r->gsw)) {
        return 0;
    }
    return was ? !(all && r->gsw0 >= STORY_STG9_02_RETURN_TO_ROGUEPORT) : lent;
}

/* a player's whole progress as it comes: is it the title's file? Once it was, a later one is another when nothing in it is
   the title's and no chapter is played again in it, when the player has been on their title since, where a file is
   chosen, or when it says that it is their own */
static void titleLook(int from, const uint8_t* p, size_t n) {
    static Progress sLook; /* (the payload sits at any offset) */
    Other* o = &G.pl[from];
    const int own = ownFileSaid(p, n);
    memcpy(&sLook, p, sizeof(sLook));
    if (!own && (titleProgress(&sLook) || titleMoved(&sLook, o->titleFile && !o->titleAnew))) {
        o->titleFile = 1;
        o->titleRun = ssNetSessionOf(from);
        o->titleAnew = 0;
    } else if (own || o->titleAnew || !replayMark(&sLook)) {
        o->titleFile = 0;
    }
}

/* A 0.7.1 game in Chapter select doesn't say so (a 1.0 game sends nothing of one: shareMine). The chapter's flags and
   words cleared for it went out as a change like any, and this player's own finished story lost that chapter. It is known by
   the chapter in its whole progress, or by the story flags cleared all at once: the game itself never clears any of
   those. It is over with the story finished again, but the rest of what is put back then goes out in the same moment, items
   and all, and none of it is a change either: over with their next digest, then, or another whole progress. (A guest hears
   no digest of another guest's: some seconds after.) 1: the message is the replay's, not taken */
#define REPLAY_CLEARS 16
#define REPLAY_REST_MS 5000
static int replayLook(int from, int type, const uint8_t* p, size_t n) {
    Other* o = &G.pl[from];
    int was;
    size_t at;
    if (o->replay == REPLAY_OVER && !ssNetIsHost() && from != 1 && ssNetMs() - o->replayEnd > REPLAY_REST_MS) {
        o->replay = REPLAY_NONE;
        ssLog("merge: player %d is back in their own story: shared again", from);
    }
    was = o->replay;
    if (type == SS_R_SNAPSHOT) {
        static Progress sLook;
        memcpy(&sLook, p, sizeof(sLook));
        o->older = !ownFileSaid(p, n);
        o->replay = o->older && replayMark(&sLook) != 0 ? REPLAY_ON : REPLAY_NONE;
    } else if (type == SS_R_GSWF && o->older) {
        int cleared = 0;
        for (at = 0; at + 10 <= n; at += 10) {
            uint32_t bits = rd32(p + at + 6) & shareFlagBits(rd16(p + at) & 0xFF, BITS_BARE);
            for (; bits != 0; bits &= bits - 1) {
                cleared++;
            }
        }
        o->replay = cleared >= REPLAY_CLEARS ? REPLAY_ON : was;
    } else if (type == SS_R_GSW0 && was == REPLAY_ON && n >= 4) {
        o->replay = (int32_t)rd32(p) >= STORY_STG9_02_RETURN_TO_ROGUEPORT ? REPLAY_OVER : REPLAY_ON;
        o->replayEnd = ssNetMs();
    } else if (type == SS_R_DIGEST && was == REPLAY_OVER) {
        o->replay = REPLAY_NONE;
    }
    if ((was == REPLAY_NONE) != (o->replay == REPLAY_NONE)) {
        ssLog("merge: player %d %s", from,
              was == REPLAY_NONE ? "plays a chapter again (0.7.1): none of it is shared" : "is back in their own story: shared again");
        if (was != REPLAY_NONE && (ssNetIsHost() || from == 1)) {
            sResumeMerge |= 1u << from; /* (the two files made one, as after a party game) */
        }
    }
    return was != REPLAY_NONE && type != SS_R_SNAPSHOT;
}

/* a message of a file's progress came from a player: 1 it may be taken (and passed on). The only way in for one */
static int progressTaken(int from, int type, const uint8_t* p, size_t n) {
    static unsigned sSaid;
    int replay = 0;
    if ((type != SS_R_SNAPSHOT || n >= sizeof(Progress)) && from >= 1 && from <= SS_PLAYERS && !coopTogether() &&
        !(ssNetIsHost() && sFlushing)) { /* (the host looked as it came: one that waited is older than those since) */
        if (type == SS_R_SNAPSHOT) {
            titleLook(from, p, n);
        }
        replay = !G.watch && replayLook(from, type, p, n);
    }
    if (!replay && progressCrosses(from) && !(G.watch && !sHostWorld && type != SS_R_SNAPSHOT && !coopTogether())) {
        return 1; /* (a watcher's own file takes no change: its copy begins with a whole progress, watcherTakes) */
    }
    if (type == SS_R_SNAPSHOT || sSaid++ < 8) {
        ssLog("merge: player %d's progress (type %d) not taken: each file is its player's own here", from, type);
    }
    return 0;
}

/* the host: that player's game holds this world no more (SS_ALL: nobody's does). A session begun again by the same run of
   their game (the link's numbering lost) finds it in the file it was in: the title's stays the title's */
static void worldHoldsClear(int player) {
    W.holds &= player == SS_ALL ? 0u : ~(1u << player);
    if (player >= 1 && player <= SS_PLAYERS && G.pl[player].titleRun != ssNetSessionOf(player)) {
        G.pl[player].titleFile = 0;
    }
}

/* each frame: a player on their title or their file select has let the host's world go (their next one may be their own),
   and what they play next is looked at anew. And a world taken over with the room (the hand-off) is this room's */
static void worldHoldsFrame(void) {
    int p;
    if (ssNetIsHost() && sHostWorld) {
        snprintf(sWorldRoom, sizeof(sWorldRoom), "%s", ssNetCode());
    }
    for (p = 1; p <= SS_PLAYERS; p++) {
        const int seq = G.pl[p].info.seq;
        if (G.pl[p].info.valid && (seq == SEQ_TITLE || seq == SEQ_LOAD || seq == SEQ_LOGO)) {
            W.holds &= ~(1u << p);
            G.pl[p].titleAnew = 1; /* (not cleared here: the word of where they are may be older than their progress) */
        }
    }
}

/* the logs' world line (each status line): this game's revision and the hash of what it holds */
static void worldStatus(char* out, size_t cap) {
    if (worldHost()) {
        snprintf(out, cap, "world: host rev %u hash %016llx", W.outRev, worldHash(&G.shadow));
    } else if (W.have) {
        snprintf(out, cap,
                 "world: mirror rev %u hash %016llx, %u pins (%u writes: flags %u, words %u, story %u, area %u, items "
                 "%u, counts %u, stats %u), %u mismatches",
                 W.rev, worldHash(&W.mirror), W.pins, W.pinWrites, W.kindWrites[WK_GSWF], W.kindWrites[WK_GSW],
                 W.kindWrites[WK_GSW0], W.kindWrites[WK_LSW], W.kindWrites[WK_ITEMS], W.kindWrites[WK_COUNTS],
                 W.kindWrites[WK_STATS], W.mismatches);
    } else {
        snprintf(out, cap, "world: none yet");
    }
}

/* a guest taking the room (succession, a hand-off): its mirror is the world it hosts from, at the old host's
   session and revision, so every other guest's mirror is in step with it at once (no whole world, nothing merged).
   Take before the session is left (worldReset), Put once this game hosts */
typedef struct WorldCarry {
    int have;
    uint32_t rev, session;
    Progress mirror;
    WorldDone done[WORLD_DONE_MAX];
    int doneN;
} WorldCarry;
static WorldCarry sCarry;
static int sCarried; /* (put: the file's game that begins next keeps the shadow; what differs goes out as a delta) */

/* the next file's game here (the room's save loading): 1 once when the shadow is the carried world */
static int worldCarriedBegin(void) {
    const int c = sCarried && G.on && ssNetIsHost();
    sCarried = 0;
    return c;
}

static void worldCarryTake(void) {
    sCarry.have = W.have && !ssNetIsHost();
    sCarry.rev = W.rev;
    sCarry.session = W.hostSession;
    sCarry.mirror = W.mirror;
    memcpy(sCarry.done, W.done, sizeof(sCarry.done));
    sCarry.doneN = W.doneN;
}

static void worldCarryPut(void) {
    if (!sCarry.have) {
        return;
    }
    sCarry.have = 0;
    sCarried = 1;
    worldLogClear();
    W.session = sCarry.session;
    W.outRev = sCarry.rev;
    memcpy(W.done, sCarry.done, sizeof(W.done)); /* (what the old host counted stays counted) */
    W.doneN = sCarry.doneN;
    W.hostOn = 1;
    G.shadow = sCarry.mirror; /* (the world as sent: this game's own changes from it go out as the next revision) */
    ssLog("world: this game hosts the world from its mirror: the old host's session %08x, rev %u (hash %016llx)",
          sCarry.session, sCarry.rev, worldHash(&sCarry.mirror));
}

/* a host that lets its room go for a guest and then hosts it again after all (hoRevert): its game still has what those
   bundles brought, so what was counted of them stays counted. Kept as it leaves, put back once it hosts */
static WorldDone sDoneKept[WORLD_DONE_MAX];
static int sDoneKeptN;

static void worldDoneKeep(void) {
    memcpy(sDoneKept, W.done, sizeof(sDoneKept));
    sDoneKeptN = W.doneN;
}

static void worldDoneBack(void) {
    memcpy(W.done, sDoneKept, sizeof(W.done));
    W.doneN = sDoneKeptN;
    W.doneNew = W.doneN > 0;
    if (W.doneN > 0) {
        ssLog("world: the room hosted again: what was counted of %d players' bundles stays counted", W.doneN);
    }
}

/* the room's over (left, a new room): the mirror is nothing now; a host's next room is a new session */
static void worldReset(void) {
    memset(&W, 0, sizeof(W));
    worldLogClear();
}
