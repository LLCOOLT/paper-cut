/* 0.7.1's additions to a link (port/online_wire.h). Included by statesync_net_pc.c once a message can be put and kept.
 *
 * - The abilities: a hello says what its game takes (Hello.abil, 0 from 0.7.0 and from a game with every part off);
 *   a link has what both ends said.
 * - Long reliable messages in pieces, joined here (SS_R_PIECE).
 * - The newest place the other side holds of each player (SS_MSG_SEEN).
 * - A new session held until friends have proved themselves (portFriendsProve). */

uint32_t ssNetAbilOwn(void) {
    return S.on ? S.abil : 0;
}

uint32_t ssNetAbil(int player) {
    const Peer* P = S.on ? peerOf(player) : NULL;
    return P != NULL ? P->w.abil : 0;
}

uint64_t ssNetSessionOf(int player) {
    const Peer* P = S.on ? peerOf(player) : NULL;
    return P != NULL ? P->peerNonce : 0;
}

uint64_t ssNetSessionOwn(void) {
    return S.on ? S.nonce : 0;
}

/* what friends prove themselves with on that player's link (portSealBindingAt): 0 by address (not sealed) or no key */
int ssNetBinding(int player, uint8_t out[32]) {
    const Peer* P = S.on && S.room ? peerOf(player) : NULL;
    return P != NULL && P->keyed && portSealBindingAt(linkOf(P), out);
}

int ssNetFailed(void);

/* how the try at a room stands, for "Play with <friend>" (friends_pc.c) */
void ssNetTry(SsTry* t) {
    memset(t, 0, sizeof(*t));
    if (!S.on || !S.room) {
        return;
    }
    t->in = S.wsOpen;
    t->silent = S.keySilent;
    t->failed = ssNetFailed();
    t->wrongCode = strstr(S.failed, "code isn't right") != NULL;
    if (!S.wsOpen && !S.everIn) {
        t->noHost = !S.host && strstr(S.relayNote, "hosting") != NULL;
        t->taken = S.host && (strstr(S.relayNote, "has a host") != NULL || strstr(S.relayNote, "code is taken") != NULL);
    }
}

/* SipHash-2-4 of a fixed text with the session id as its key: nobody gets back from it to the id */
#define SIP_ROTL(x, b) (((x) << (b)) | ((x) >> (64 - (b))))
static void sipRounds(uint64_t v[4], int n) {
    while (n-- > 0) {
        v[0] += v[1], v[1] = SIP_ROTL(v[1], 13), v[1] ^= v[0], v[0] = SIP_ROTL(v[0], 32);
        v[2] += v[3], v[3] = SIP_ROTL(v[3], 16), v[3] ^= v[2];
        v[0] += v[3], v[3] = SIP_ROTL(v[3], 21), v[3] ^= v[0];
        v[2] += v[1], v[1] = SIP_ROTL(v[1], 17), v[1] ^= v[2], v[2] = SIP_ROTL(v[2], 32);
    }
}
static uint64_t countName(uint64_t session) {
    static const uint64_t kText = 0x73656C646E756270ull; /* ("pbundles") */
    const uint64_t k1 = ~session;
    uint64_t v[4] = {session ^ 0x736F6D6570736575ull, k1 ^ 0x646F72616E646F6Dull, session ^ 0x6C7967656E657261ull,
                     k1 ^ 0x7465646279746573ull};
    uint64_t name;
    if (session == 0) {
        return 0;
    }
    v[3] ^= kText;
    sipRounds(v, 2);
    v[0] ^= kText;
    v[3] ^= 8ull << 56;
    sipRounds(v, 2);
    v[0] ^= 8ull << 56;
    v[2] ^= 0xFF;
    sipRounds(v, 4);
    name = v[0] ^ v[1] ^ v[2] ^ v[3];
    return name != 0 ? name : 1;
}

uint64_t ssNetCountName(int player) {
    return countName(player == 0 ? ssNetSessionOwn() : ssNetSessionOf(player));
}

int ssNetAbilKept(int player, uint32_t* abil) {
    const Peer* P = S.on ? peerOf(player) : NULL;
    const unsigned long long now = ssNetMs();
    if (P == NULL || !(peerUp(P) || P->awayUntil > now || (P->w.upAt != 0 && now - P->w.upAt < placeGraceMs()))) {
        return 0;
    }
    *abil = P->w.abil;
    return 1;
}

int ssNetWaits(int player) {
    const Peer* P = S.on ? peerOf(player) : NULL;
    return P != NULL && P->w.waits;
}

/* that player's game says what it takes: unknown bits (a later game's) and those this game doesn't offer left out */
static void linkAbil(Peer* P, const Hello* h) {
    P->w.abil = h->abil & S.abil;
    if (P->w.abil != 0) {
        ssLog("net: player %d and this game both take: %#x", P->player, (unsigned)P->w.abil);
    }
}

/* a message of the other side's that can't be one: left out, said once a kind and a session */
static void linkBad(Peer* P, unsigned bit, const char* why) {
    if (!(P->w.said & bit)) {
        P->w.said |= bit;
        ssLog("net: player %d's message left out: %s", P->player, why);
    }
}

/* a reliable message is lost for good here (no memory for it): the link again, and the session from its start, which
   says everything again. The next hello asks for that (fillHello, gotHello); the link alone would resume past the hole */
static void linkAnew(Peer* P) {
    P->w.anew = 1;
    P->writeFailed = 1;
}

/* ---- pieces ---- */

static void joinDrop(Peer* P) {
    free(P->w.join);
    P->w.join = NULL;
    P->w.joinLen = 0;
    P->w.joinNext = 0;
}

static void relIn(Peer* P, int type, const uint8_t* p, size_t n);

/* the pieces come in order on the reliable line, so one that isn't the next is no piece of ours */
static void pieceIn(Peer* P, const uint8_t* p, size_t n) {
    PieceHead h;
    size_t len;
    uint8_t* whole;
    if (!(P->w.abil & SS_ABIL_PIECES)) {
        linkBad(P, 1, "a piece from a game that sends none");
        return;
    }
    if (n < sizeof(h)) {
        linkBad(P, 1, "a piece too short");
        return;
    }
    memcpy(&h, p, sizeof(h));
    p += sizeof(h);
    len = n - sizeof(h);
    if (h.count < 1 || h.count > (SS_WHOLE_MAX + SS_PIECE_MAX - 1) / SS_PIECE_MAX || h.piece >= h.count ||
        len > SS_PIECE_MAX || (h.piece + 1 < h.count && len != SS_PIECE_MAX) || h.type == SS_R_PIECE ||
        h.type == SS_R_DIRECT || (size_t)h.piece * SS_PIECE_MAX + len > SS_WHOLE_MAX) {
        linkBad(P, 1, "a piece that fits no message");
        joinDrop(P);
        return;
    }
    if (h.piece == 0) {
        joinDrop(P); /* (one never finished: gone) */
        P->w.join = (uint8_t*)malloc((size_t)h.count * SS_PIECE_MAX);
        if (P->w.join == NULL) {
            linkAnew(P); /* (a reliable message lost) */
            return;
        }
        P->w.joinHead = h;
    } else if (P->w.join == NULL || h.id != P->w.joinHead.id || h.count != P->w.joinHead.count ||
               h.type != P->w.joinHead.type || h.piece != P->w.joinNext) {
        linkBad(P, 1, "a piece out of its place");
        joinDrop(P);
        return;
    }
    if (len > 0) {
        memcpy(P->w.join + P->w.joinLen, p, len);
    }
    P->w.joinLen += len;
    if (++P->w.joinNext < h.count) {
        return;
    }
    whole = P->w.join;
    len = P->w.joinLen;
    P->w.join = NULL; /* (taking it may end the session, and with it what is kept here) */
    joinDrop(P);
    relIn(P, h.type, whole, len);
    free(whole);
}

/* a long reliable message in pieces (onl-net calls it for the ones worth it): 0 it goes whole */
static int pieceOut(Peer* P, int type, const void* p, size_t n) {
    uint8_t m[sizeof(PieceHead) + SS_PIECE_MAX];
    PieceHead h;
    size_t at;
    if (!(P->w.abil & SS_ABIL_PIECES) || n <= SS_PIECE_MAX || n > SS_WHOLE_MAX || type == SS_R_PIECE ||
        type == SS_R_DIRECT) {
        return 0;
    }
    memset(&h, 0, sizeof(h));
    h.id = ++P->w.pieceId;
    h.type = (uint8_t)type;
    h.count = (uint16_t)((n + SS_PIECE_MAX - 1) / SS_PIECE_MAX);
    for (at = 0; at < n; at += SS_PIECE_MAX, h.piece++) {
        const size_t k = n - at < SS_PIECE_MAX ? n - at : SS_PIECE_MAX;
        memcpy(m, &h, sizeof(h));
        memcpy(m + sizeof(h), (const uint8_t*)p + at, k);
        keepRel(P, SS_R_PIECE, m, sizeof(h) + k);
    }
    return 1;
}

int ssNetSendPieces(int player, int type, const void* p, size_t n) {
    Peer* P = S.on ? peerOf(player) : NULL;
    return P != NULL && !P->w.waits && pieceOut(P, type, p, n); /* (waiting: ssNetSendRelTo leaves it out) */
}

/* ---- the newest places the other side holds ---- */

static void seenIn(Peer* P, const uint8_t* p, size_t n) {
    SeenMsg m;
    if (!(P->w.abil & SS_ABIL_SEEN) || n < sizeof(m)) {
        linkBad(P, 2, "a word on places seen that isn't one");
        return;
    }
    memcpy(&m, p, sizeof(m));
    P->w.seen = m;
    P->w.seenAt = ssNetMs();
}

int ssNetSeen(int player, int of, uint32_t* ms) {
    const Peer* P = S.on ? peerOf(player) : NULL;
    if (P == NULL || P->w.seenAt == 0 || of < 1 || of > SS_PLAYERS || P->w.seen.ms[of - 1] == 0) {
        return 0;
    }
    *ms = P->w.seen.ms[of - 1];
    return 1;
}

/* ---- a new session, held until its friends have proved themselves ----
 * Meanwhile only SS_R_FRIEND crosses: nothing else is told (a new session's start says everything again), and what the
 * other side, done first, already sends is kept in its order. Past HELD_BYTES no more is taken (gotRel): the other side
 * keeps those and sends them again. A proof that never comes ends the link after PROVE_WAIT_MS. */

#define HELD_BYTES (1u << 20) /* (each with its own bookkeeping) */
#define PROVE_WAIT_MS 30000

static void heldDrop(Peer* P) {
    while (P->w.held != NULL) {
        HeldRel* h = P->w.held;
        P->w.held = h->next;
        free(h);
    }
    P->w.heldLast = NULL;
    P->w.heldN = 0;
    P->w.heldBytes = 0;
}

/* a waiting session has no room left for the message wanted next (its payload n bytes): it isn't taken now */
static int heldFull(Peer* P, int type, size_t n) {
    if (!P->w.waits || type == SS_R_FRIEND || type == SS_R_DIRECT ||
        P->w.heldBytes + sizeof(HeldRel) + n <= HELD_BYTES) {
        return 0;
    }
    if (!P->w.fullSaid) {
        P->w.fullSaid = 1;
        ssLog("net: player %d's session waits with %d messages kept: the rest later", P->player, P->w.heldN);
    }
    return 1;
}

static void heldKeep(Peer* P, int type, const uint8_t* p, size_t n) {
    static int sKept; /* $TTYD_SYNC_LOSE_TEST=<n> (tests): no memory for the nth one kept, once */
    const char* lose = getenv("TTYD_SYNC_LOSE_TEST");
    HeldRel* h = lose != NULL && ++sKept == atoi(lose) ? NULL : (HeldRel*)malloc(sizeof(*h) + n);
    if (h == NULL) {
        ssLog("net: no memory for player %d's message: the session from its start", P->player);
        linkAnew(P);
        return;
    }
    h->next = NULL;
    h->type = type;
    h->n = n;
    if (n > 0) {
        memcpy(h->data, p, n);
    }
    if (P->w.heldLast != NULL) {
        P->w.heldLast->next = h;
    } else {
        P->w.held = h;
    }
    P->w.heldLast = h;
    P->w.heldN++;
    P->w.heldBytes += sizeof(*h) + n;
}

/* a new session agreed (gotHello): begun now, or once the friends say so (linkFrame) */
static void linkSession(Peer* P) {
    const int may = portFriendsProve(P->player, P->peerNonce);
    if (may > 0) {
        P->w.waits = 0;
        ssOnSession(P->player, 1);
        return;
    }
    P->w.waits = 1;
    P->w.fullSaid = 0;
    P->w.waitAt = ssNetMs();
    if (may == 0) {
        ssLog("net: player %d's session waits for the friends' proof", P->player);
    }
}

/* $TTYD_SYNC_PROVE_END=<ms> (tests): how long a proof is waited for (PROVE_WAIT_MS else) */
static unsigned long long proveWaitMs(void) {
    const char* v = getenv("TTYD_SYNC_PROVE_END");
    return v != NULL && atoi(v) > 0 ? (unsigned long long)atoi(v) : PROVE_WAIT_MS;
}

static void takeOut(Peer* P, const char* why);

/* that link, each pump */
static void linkFrame(Peer* P) {
    int may, n;
    if (!peerUp(P)) {
        return;
    }
    P->w.upAt = ssNetMs();
    if (!P->w.waits) {
        return;
    }
    may = portFriendsProve(P->player, P->peerNonce);
    if (may == 0) {
        if (ssNetMs() - P->w.waitAt < proveWaitMs()) {
            return;
        }
        /* (nobody's fault for sure, a slow or an unfinished game: told so and out, but free to come again) */
        ssLog("net: player %d's proof never came: the link ends", P->player);
        heldDrop(P);
        if (S.host) {
            takeOut(P, "no proof");
        } else {
            snprintf(S.refused, sizeof(S.refused), "%s", "Your friend's game didn't answer. Try again.");
            dropConn(P, "no proof");
        }
        return;
    }
    if (may < 0) {
        ssLog("net: player %d isn't the friend this room is for: the link ends", P->player);
        heldDrop(P);
        if (S.host) {
            ssNetRemove(P->player);
        } else {
            snprintf(S.refused, sizeof(S.refused), "%s", "This isn't your friend's room.");
            dropConn(P, "not the friend's room");
        }
        return;
    }
    n = P->w.heldN;
    ssLog("net: player %d's session begins (the friends' proof is there), %d messages kept meanwhile", P->player, n);
    P->w.waits = 0;
    ssOnSession(P->player, 1);
    while (P->w.held != NULL && !P->w.waits) {
        HeldRel* h = P->w.held;
        P->w.held = h->next;
        P->w.heldLast = h->next == NULL ? NULL : P->w.heldLast;
        P->w.heldN--;
        P->w.heldBytes -= sizeof(*h) + h->n;
        relIn(P, h->type, h->data, h->n);
        free(h);
    }
}

/* the numbering starts again (resetReliable): what was half here is gone with it */
static void linkReset(Peer* P) {
    joinDrop(P);
    heldDrop(P);
    memset(&P->w.seen, 0, sizeof(P->w.seen));
    P->w.seenAt = 0;
    P->w.said = 0;
}

/* ask the relay for the hidden route's credential (onl-route) */
int ssNetTurnAsk(void) {
    if (!S.on || !S.room || !S.wsOpen || !(S.abil & SS_ABIL_TURN)) {
        return 0;
    }
    pipe_()->sendText("turn");
    return 1;
}
