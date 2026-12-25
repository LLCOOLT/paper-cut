/* 0.7.1's messages on the game's side (port/online_wire.h), and the abilities of the whole room. Included by
 * statesync_pc.c after the world's part; statesync_apart_pc.inc, statesync_call_pc.inc and statesync_mario_pc.inc
 * follow it. */

/* a message that can't be one of ours: left out, said once a kind for each player and session */
static uint32_t sWireSaid[SS_PLAYERS + 1][4];
static void wireDrop(int from, int type, const char* why) {
    const int p = from >= 1 && from <= SS_PLAYERS ? from : 0;
    if (!(sWireSaid[p][(type >> 5) & 3] & (1u << (type & 31)))) {
        sWireSaid[p][(type >> 5) & 3] |= 1u << (type & 31);
        ssLog("wire: player %d's message (type %d) left out: %s", from, type >= 100 ? type - 100 : type, why);
    }
}

/* what every game in the room takes: the host sees them all and says it (PlayerMsg.roomAbil). A game whose link is
   down a moment is still in the room */
static uint32_t roomAbilNow(void) {
    uint32_t abil = ssNetAbilOwn(), theirs;
    int p;
    for (p = 2; p <= SS_PLAYERS; p++) {
        if (ssNetAbilKept(p, &theirs)) {
            abil &= theirs;
        }
    }
    return abil;
}

static void roomAbilSay(void) {
    static uint32_t sSaid;
    const uint32_t abil = ssRoomAbil();
    if (abil != sSaid) {
        sSaid = abil;
        ssLog("wire: every game in the room takes %#x now", (unsigned)abil);
    }
}

uint32_t ssRoomAbil(void) {
    if (!G.on) {
        return 0;
    }
    return ssNetIsHost() ? roomAbilNow() : ssNetLinked(1) ? ssNetAbilOwn() & G.pl[1].roomAbil : 0;
}

/* this game's place out. The host's fields since 0.7.1 go only to a game that takes some ability: to any other the
   message is 0.7.0's to the byte */
static void playerSend(int to, const PlayerMsg* m, int now) {
    int p, any = 0;
    if (to != 0) {
        (now ? ssNetSendToNow : ssNetSendTo)(to, SS_MSG_PLAYER, m,
                                             ssNetIsHost() && ssNetAbil(to) != 0 ? sizeof(*m) : PLAYER_070);
        return;
    }
    for (p = 2; p <= SS_PLAYERS && ssNetIsHost(); p++) {
        any |= ssNetLinked(p) && ssNetAbil(p) != 0;
    }
    if (!any) {
        (now ? ssNetSendToNow : ssNetSendTo)(SS_ALL, SS_MSG_PLAYER, m, PLAYER_070);
        return;
    }
    for (p = 2; p <= SS_PLAYERS; p++) {
        (now ? ssNetSendToNow : ssNetSendTo)(p, SS_MSG_PLAYER, m, ssNetAbil(p) != 0 ? sizeof(*m) : PLAYER_070);
    }
}

/* a body's four numbers and how long it has stood, after the message so far */
static size_t placePut(uint8_t* b, size_t n, float x, float y, float z, float dir, uint8_t stands) {
    const float v[4] = {x, y, z, dir};
    memcpy(b + n, v, sizeof(v));
    b[n + sizeof(v)] = stands;
    return n + PLACE_BODY;
}

static int placeGet(const uint8_t* p, size_t n, size_t* at, float* x, float* y, float* z, float* dir, uint8_t* stands) {
    float v[4];
    if (*at + PLACE_BODY > n) {
        return 0;
    }
    memcpy(v, p + *at, sizeof(v));
    *stands = p[*at + sizeof(v)];
    *at += PLACE_BODY;
    *x = saneFloat(v[0]), *y = saneFloat(v[1]), *z = saneFloat(v[2]), *dir = saneFloat(v[3]);
    return 1;
}

/* a message made so soon after a whole one goes as its places alone, if there is room for it by the direct lines */
#define PLACE_AFTER_MS (1000u * DIRECT_EVERY / 60u - 4u)

static void placeWhole(PlaceOut* O, const PlayerMsg* m) {
    O->said[0]++;
    O->full[1] = O->full[0];
    O->full[0] = *m;
}

/* m differs from that whole one by its places, who stands and clocks alone */
static int placeBy(const PlayerMsg* m, const PlayerMsg* full) {
    PlayerMsg q = *m;
    int k;
    if ((uint32_t)(m->ms - full->ms) > 1000u) {
        return 0;
    }
    q.ms = full->ms;
    q.roomFrames = full->roomFrames;
    q.marioPad = full->marioPad;
    q.sameMs = full->sameMs;
    q.x = full->x, q.y = full->y, q.z = full->z, q.dir = full->dir;
    q.px = full->px, q.py = full->py, q.pz = full->pz, q.pdir = full->pdir;
    q.lx = full->lx, q.ly = full->ly, q.lz = full->lz, q.ldir = full->ldir;
    memcpy(q.stands, full->stands, sizeof(q.stands));
    memcpy(q.standsHelper, full->standsHelper, sizeof(q.standsHelper));
    for (k = 0; k < 2; k++) {
        q.hx[k] = full->hx[k], q.hy[k] = full->hy[k], q.hz[k] = full->hz[k], q.hdir[k] = full->hdir[k];
    }
    return memcmp(&q, full, sizeof(q)) == 0;
}

/* m, made soon after a whole one: 1 sent, 0 it must go whole. By the whole one before the last where that will do: the
   last one lost then costs its own place alone */
static int placeSend(PlaceOut* O, int to, const PlayerMsg* m) {
    uint8_t b[PLACE_MOST];
    PlaceHead h;
    const PlayerMsg* full = &O->full[1];
    size_t n = sizeof(h);
    int k;
    if ((uint32_t)(m->ms - O->full[0].ms) >= PLACE_AFTER_MS || !ssNetDirectRoomyTo(to) ||
        (!placeBy(m, full) && !placeBy(m, full = &O->full[0]))) {
        return 0;
    }
    memset(&h, 0, sizeof(h));
    h.ms = m->ms;
    h.back = (uint16_t)(m->ms - full->ms);
    h.roomFrames = (uint16_t)(m->roomFrames - full->roomFrames);
    h.of = PLACE_OF_PLAYER;
    n = placePut(b, n, m->x, m->y, m->z, m->dir, m->stands[0]);
    if (m->hasPartner) {
        h.has |= PLACE_PARTNER;
        n = placePut(b, n, m->px, m->py, m->pz, m->pdir, m->stands[1]);
    }
    if (m->hasLuigi) {
        h.has |= PLACE_LUIGI;
        n = placePut(b, n, m->lx, m->ly, m->lz, m->ldir, m->stands[2]);
    }
    for (k = 0; k < 2; k++) {
        if (m->hasHelper[k]) {
            h.has |= (uint8_t)(PLACE_HELPER << k);
            n = placePut(b, n, m->hx[k], m->hy[k], m->hz[k], m->hdir[k], m->standsHelper[k]);
        }
    }
    if (m->marioPad != full->marioPad) {
        h.has |= PLACE_PAD;
        memcpy(b + n, &m->marioPad, 4);
        n += 4;
    }
    memcpy(b, &h, sizeof(h));
    ssNetSendTo(to, SS_MSG_PLACE, b, n);
    O->said[1]++;
    sPlaces[0]++;
    return 1;
}

/* ... and as it comes: 1 *m made; 0 it isn't whole */
static int placeFrom(PlayerMsg* m, const PlayerMsg* full, const uint8_t* p, size_t n) {
    PlaceHead h;
    size_t at = sizeof(h);
    int k;
    memcpy(&h, p, sizeof(h));
    *m = *full;
    m->ms = h.ms;
    m->roomFrames = full->roomFrames + h.roomFrames;
    if ((h.has & ~PLACE_ALL) != 0 || !placeGet(p, n, &at, &m->x, &m->y, &m->z, &m->dir, &m->stands[0]) ||
        ((h.has & PLACE_PARTNER) && !placeGet(p, n, &at, &m->px, &m->py, &m->pz, &m->pdir, &m->stands[1])) ||
        ((h.has & PLACE_LUIGI) && !placeGet(p, n, &at, &m->lx, &m->ly, &m->lz, &m->ldir, &m->stands[2]))) {
        return 0;
    }
    for (k = 0; k < 2; k++) {
        if ((h.has & (PLACE_HELPER << k)) &&
            !placeGet(p, n, &at, &m->hx[k], &m->hy[k], &m->hz[k], &m->hdir[k], &m->standsHelper[k])) {
            return 0;
        }
    }
    if (h.has & PLACE_PAD) {
        if (at + 4 > n) {
            return 0;
        }
        memcpy(&m->marioPad, p + at, 4);
        at += 4;
    }
    return at == n;
}

/* the clock player `player` is drawn at on this screen now (theirs, PlayerMsg.ms): 1, or 0 nothing of theirs yet */
int ssDrawnMoment(int player, uint32_t* ms) {
    if (!G.on || player < 1 || player > SS_PLAYERS || player == ssNetMe() || G.pl[player].count == 0) {
        return 0;
    }
    *ms = (uint32_t)interpTarget(player);
    return 1;
}

/* the newest place this game holds of each player, to the games that send them (SS_MSG_SEEN): when it changed, at most
   every SEEN_MS; it rides along as an acknowledgement does */
#define SEEN_MS 100
static struct {
    SeenMsg last[SS_PLAYERS + 1];
    unsigned long long at[SS_PLAYERS + 1];
} SE;
static void seenOut(void) {
    const unsigned long long now = ssNetMs();
    int p, q;
    for (p = 1; p <= SS_PLAYERS; p++) {
        SeenMsg m;
        if (!(ssNetAbil(p) & SS_ABIL_SEEN) || !ssNetLinked(p) || now - SE.at[p] < SEEN_MS) {
            continue;
        }
        memset(&m, 0, sizeof(m));
        for (q = 1; q <= SS_PLAYERS; q++) {
            const Other* o = &G.pl[q];
            if (q != ssNetMe() && (q == p || !ssNetIsHost()) && o->count > 0) {
                m.ms[q - 1] = o->s[(o->head + SAMPLES - 1) % SAMPLES].ms;
            }
        }
        if (memcmp(&m, &SE.last[p], sizeof(m)) != 0) {
            SE.last[p] = m;
            SE.at[p] = now;
            ssNetSendTo(p, SS_MSG_SEEN, &m, sizeof(m));
        }
    }
}

/* the types that belong to one link alone: inside a message passed on (SS_R_FWD) they are nobody's */
static int wireOneLink(int type) {
    return (type >= SS_R_PIECE && type <= SS_R_SHOP) || type == SS_R_FRIEND || type == SS_R_FWD;
}

static void apartRel(int from, int type, const uint8_t* p, size_t n);
static void callRel(int from, const uint8_t* p, size_t n);

static void friendRel(int from, const uint8_t* p, size_t n) {
    FriendMsg m;
    if (n < sizeof(m)) {
        wireDrop(from, SS_R_FRIEND, "too short");
        return;
    }
    memcpy(&m, p, sizeof(m));
    if (m.step < 1 || m.step >= FRIEND_STEPS) {
        wireDrop(from, SS_R_FRIEND, "no such step");
        return;
    }
    portFriendsRel(from, &m);
}

static int sWireTest; /* $TTYD_ONL_WIRE_TEST, below */

/* tests: $TTYD_ONL_HELD_TEST=<n>: from the start of each new session n numbered messages of 1,000 bytes to that
   player (calls answered "later", which nothing acts on), HELD_A_FRAME a frame; the other game says whether they came
   in an unbroken run */
#define HELD_A_FRAME 16
#define HELD_BYTES_EACH 1000
static struct {
    int n, read;
    int out[SS_PLAYERS + 1], in[SS_PLAYERS + 1], hole[SS_PLAYERS + 1];
} HT;
static int heldTestOn(void) {
    if (!HT.read) {
        const char* v = getenv("TTYD_ONL_HELD_TEST");
        HT.read = 1;
        HT.n = v != NULL ? atoi(v) : 0;
    }
    return HT.n > 0;
}
static void heldTestFrame(void) {
    int p, k;
    for (p = 1; p <= SS_PLAYERS && heldTestOn(); p++) {
        for (k = 0; k < HELD_A_FRAME && p != ssNetMe() && ssNetLinked(p) && !ssNetWaits(p) && HT.out[p] < HT.n; k++) {
            uint8_t m[HELD_BYTES_EACH];
            CallMsg c;
            memset(m, 0, sizeof(m));
            memset(&c, 0, sizeof(c));
            c.kind = CALL_ANSWER;
            c.answer = 2;
            c.from = (uint8_t)ssNetMe();
            c.to = (uint8_t)p;
            c.id = (uint32_t)++HT.out[p];
            snprintf(c.map, sizeof(c.map), "gor_01");
            memcpy(m, &c, sizeof(c));
            ssNetSendRelTo(p, SS_R_CALL, m, sizeof(m));
        }
    }
}
static void heldTestIn(int from, const uint8_t* p, size_t n) {
    CallMsg c;
    if (n != HELD_BYTES_EACH || !heldTestOn() || from < 1 || from > SS_PLAYERS) {
        return;
    }
    memcpy(&c, p, sizeof(c));
    if ((int)c.id != ++HT.in[from] && !HT.hole[from]) {
        HT.hole[from] = 1;
        ssLog("wire: test: player %d's numbered messages have a hole: %u came where %d was next", from, (unsigned)c.id,
              HT.in[from]);
    }
    if ((int)c.id == HT.n) {
        ssLog("wire: test: player %d's %d numbered messages came, %s", from, HT.n, HT.hole[from] ? "some lost" : "every one in order");
    }
}

/* SS_R_ROOM_GO to SS_R_SHOP, and SS_R_FRIEND: taken at once, whatever this game is doing (a door asked for while the
   host is in a battle gets its answer then); only from a game that said it has the ability, and only the way it goes */
static void wireRel(int from, int type, const uint8_t* p, size_t n) {
    static const struct {
        uint8_t type, toHost, toGuest;
        uint32_t abil;
    } kWays[] = {
        {SS_R_ROOM_GO, 1, 0, SS_ABIL_APART}, {SS_R_ROOM_OK, 0, 1, SS_ABIL_APART}, {SS_R_TX, 1, 0, SS_ABIL_APART},
        {SS_R_SHOP, 0, 1, SS_ABIL_APART},
        {SS_R_CALL, 1, 1, SS_ABIL_CALL}, {SS_R_FRIEND, 1, 1, SS_ABIL_FRIEND},
    };
    size_t i;
    for (i = 0; i < sizeof(kWays) / sizeof(kWays[0]) && kWays[i].type != type; i++) {
    }
    if (i == sizeof(kWays) / sizeof(kWays[0]) || !(ssNetIsHost() ? kWays[i].toHost : kWays[i].toGuest) ||
        !(ssNetAbil(from) & kWays[i].abil)) {
        wireDrop(from, type, "not one that player's game sends");
        return;
    }
    if (sWireTest) {
        ssLog("wire: test: player %d's message %d taken (%u bytes%s)", from, type, (unsigned)n,
              relMustWait(SS_R_GSWF) ? ", while the story's wait" : "");
    }
    if (type == SS_R_CALL) {
        heldTestIn(from, p, n);
        callRel(from, p, n);
    } else if (type == SS_R_FRIEND) {
        friendRel(from, p, n);
    } else {
        apartRel(from, type, p, n);
    }
}

/* tests: $TTYD_ONL_WIRE_TEST=<frames>: every so often one of each new message to every linked game, as its part will
   send it (the switches on: $TTYD_ONL_ALL=1), and what came of them said in the log */
static void wireTestFrame(void) {
    static int sRead;
    static int sDoneTest; /* $TTYD_ONL_DONE_TEST=<n>: the host counts n bundles of each guest's once, and never again */
    static int sDoneSet[SS_PLAYERS + 1];
    int p;
    if (!sRead) {
        const char* v = getenv("TTYD_ONL_WIRE_TEST");
        sRead = 1;
        sWireTest = v != NULL ? atoi(v) : 0;
        v = getenv("TTYD_ONL_DONE_TEST");
        sDoneTest = v != NULL ? atoi(v) : 0;
    }
    if (sWireTest <= 0 || G.frame % (unsigned)sWireTest != 0 || !ssNetConnected() || gp == NULL ||
        !ssMapNameOk(gp->currentMapName, sizeof(gp->currentMapName))) {
        return;
    }
    if (worldHost()) {
        pouchGetPtr()->shopPoints = (s16)(1 + G.frame / (unsigned)sWireTest % 300); /* (another each time) */
    }
    for (p = 1; p <= SS_PLAYERS; p++) {
        uint32_t seen = 0, drawn = 0;
        CallMsg call;
        FriendMsg fr;
        if (p == ssNetMe() || !ssNetLinked(p)) {
            continue;
        }
        ssLog("wire: test: player %d: link %#x room %#x, holds my place of %d, drawn at %d", p, (unsigned)ssNetAbil(p),
              (unsigned)ssRoomAbil(), ssNetSeen(p, ssNetMe(), &seen), ssDrawnMoment(p, &drawn));
        if (ssNetAbil(p) & SS_ABIL_CALL) {
            memset(&call, 0, sizeof(call));
            call.kind = CALL_COME;
            call.from = (uint8_t)ssNetMe();
            call.to = (uint8_t)p;
            call.id = G.frame;
            snprintf(call.map, sizeof(call.map), "%s", gp->currentMapName);
            ssNetSendRelTo(p, SS_R_CALL, &call, sizeof(call));
        }
        if (ssNetAbil(p) & SS_ABIL_FRIEND) {
            memset(&fr, 0, sizeof(fr));
            fr.step = FRIEND_ASK;
            fr.id = G.frame;
            ssNetSendRelTo(p, SS_R_FRIEND, &fr, sizeof(fr));
        }
        if (ssNetIsHost() && (ssNetAbil(p) & SS_ABIL_APART)) {
            if (sDoneTest == 0) {
                worldDoneSet(ssNetCountName(p), G.frame, DONE_OK);
            } else if (!sDoneSet[p]) {
                sDoneSet[p] = 1;
                worldDoneSet(ssNetCountName(p), (uint32_t)sDoneTest, DONE_OK);
            }
        }
        if (!ssNetIsHost() && (ssNetAbil(p) & SS_ABIL_APART)) {
            static const TxChange kKinds[] = { /* (one of each kind with rules of its own, the rest flags) */
                {TX_GSW_ADD, 0, 1200, 0, 1},
                {TX_STOCK, STOCK_HOWZ, STOCK_SMALL - 1, 5, 4},
                {TX_STOCK, STOCK_PARLOR, STOCK_LARGE - 1, 0x55, 0x54},
                {TX_SHOP_POINTS, 0, 0, 300, 0},
                {TX_GSW | TX_EXPECT, 0, 1978, 3, 3},
                {TX_STOCK | TX_EXPECT, STOCK_CHARLIETON, 0, 2, 2},
            };
            static uint8_t sBig[sizeof(TxHead) + 300 * sizeof(TxChange)];
            RoomGoMsg go;
            TxHead h;
            int i;
            const WorldDone* d = worldDoneOf(ssNetCountName(0));
            ssLog("wire: test: the world says this game is done up to %u", d != NULL ? d->upTo : 0);
            for (i = 0; i < W.doneN; i++) {
                if (W.done[i].who == ssNetSessionOwn()) {
                    ssLog("wire: test: the count tells everyone this game's session id");
                }
            }
            memset(&go, 0, sizeof(go));
            go.ask = G.frame;
            snprintf(go.map, sizeof(go.map), "%s", gp->currentMapName);
            go.rev = W.rev;
            ssNetSendRelTo(p, SS_R_ROOM_GO, &go, sizeof(go));
            memset(&h, 0, sizeof(h));
            h.who = ssNetCountName(0);
            h.bundle = G.frame;
            h.changes = 300;
            memcpy(sBig, &h, sizeof(h));
            for (i = 0; i < 300; i++) {
                TxChange c;
                memset(&c, 0, sizeof(c));
                c.op = TX_GSWF;
                c.index = (uint16_t)i;
                c.after = 1;
                if (i < (int)(sizeof(kKinds) / sizeof(kKinds[0]))) {
                    c = kKinds[i];
                }
                memcpy(sBig + sizeof(h) + (size_t)i * sizeof(c), &c, sizeof(c));
            }
            ssLog("wire: test: a bundle of %u bytes %s%s", (unsigned)sizeof(sBig),
                  ssNetSendPieces(p, SS_R_TX, sBig, sizeof(sBig)) ? "in pieces" : "not sent",
                  ssNetWaits(p) ? " while the friends' proof is awaited" : "");
        }
        if (!ssNetIsHost() && (ssNetAbil(p) & SS_ABIL_MARIO)) {
            MarioMsg m;
            memset(&m, 0, sizeof(m));
            m.ms = (uint32_t)ssNetMs();
            ssNetSendTo(p, SS_MSG_MARIO, &m, sizeof(m));
        }
    }
}

static void apartFrame(void);
static void apartSession(int player, int fresh);
static void apartReset(void);
static void callFrame(void);
static void callReset(void);
static void coopMarioGuestFrame(void);
static void coopMarioReset(void);

/* the parts' turns: each frame (after the co-op's own characters and actions), a session, the room left */
static void wireFrame(void) {
    if (!ssNetIsHost()) {
        coopMarioGuestFrame();
    }
    apartFrame();
    callFrame();
    portFriendsLinkFrame();
    roomAbilSay();
    wireTestFrame();
    heldTestFrame();
}

static void wireSession(int player, int fresh) {
    if (fresh && player >= 1 && player <= SS_PLAYERS) {
        memset(sWireSaid[player], 0, sizeof(sWireSaid[player]));
        memset(&SE.last[player], 0, sizeof(SE.last[player]));
        SE.at[player] = 0;
        HT.out[player] = HT.in[player] = HT.hole[player] = 0;
    }
    apartSession(player, fresh);
    portFriendsSession(player, fresh);
}

static void wireReset(void) {
    memset(sWireSaid, 0, sizeof(sWireSaid));
    memset(&SE, 0, sizeof(SE));
    apartReset();
    callReset();
    coopMarioReset();
    feelReset();
}
