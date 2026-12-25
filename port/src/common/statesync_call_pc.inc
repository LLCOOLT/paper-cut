/* "Come to me", "Call everyone", "Go to" (port/include/port/calls.h; port/online_wire.h's CallMsg). Included by
 * statesync_pc.c. The caller's game sends it; the host sends a guest's on to the player it's for; that player's game asks
 * (or, for "Go to", answers by itself: 1, or 2 when it muted the caller); the host, which has every character, puts the one
 * who comes beside the other at the next calm moment, and gives up after a while: nobody is ever held. */

void portCoopNoticeMade(const char* shown); /* second_player_pc.c: a notice in the game's encoding (keeps the pointer) */
int portCoopPlaceBeside(struct PartyEntry* mover, struct PartyEntry* by); /* second_player_pc.c */

#define CALL_GAP_MS 10000ull   /* one call a player ($TTYD_CALL_GAP_MS in tests) */
#define CALL_WAIT_MS 25000ull  /* an answer is for a call no older than this */
#define CALL_LAND_MS 15000ull  /* the host's try to find the calm moment */
#define CALL_BESIDE 60.0f      /* already there */

static struct {
    uint32_t id;               /* this game's last call (0 none) */
    int kind;
    unsigned long long at;
    unsigned long long heard[SS_PLAYERS + 1]; /* the last call taken from each player */
    CallMsg ask;               /* the one being asked about on the card (kind 0: none) */
    struct {                   /* the host: each player's last call, and who answered it */
        uint32_t id;
        int kind, to;
        unsigned long long at;
        uint8_t used[SS_PLAYERS + 1];
    } rec[SS_PLAYERS + 1];
    struct {                   /* the host: each seat's character on its way beside a player */
        int to;                /* 0 none */
        uint32_t id;
        unsigned long long until;
    } land[5];
} CL;

static unsigned long long callGap(void) {
    static unsigned long long sGap;
    if (sGap == 0) {
        const char* v = getenv("TTYD_CALL_GAP_MS");
        sGap = v != NULL && atoi(v) > 0 ? (unsigned long long)atoi(v) : CALL_GAP_MS;
    }
    return sGap;
}

static void callSend(int to, const CallMsg* m) {
    if (ssNetAbil(to) & SS_ABIL_CALL) {
        ssNetSendRelTo(to, SS_R_CALL, m, sizeof(*m));
    }
}

/* to the player it's for, or everyone: a guest's go to the host, which sends them on */
static void callPost(const CallMsg* m) {
    int q;
    if (!ssNetIsHost()) {
        callSend(1, m);
        return;
    }
    for (q = 2; q <= SS_PLAYERS; q++) {
        if (q != m->from && (m->to == 0 || m->to == q) && ssNetLinked(q)) {
            callSend(q, m);
        }
    }
}

static int callFill(CallMsg* m, int kind, int to, uint32_t id) {
    memset(m, 0, sizeof(*m));
    if (gp == NULL || !ssMapNameOk(gp->currentMapName, sizeof(gp->currentMapName))) {
        return 0;
    }
    m->kind = (uint8_t)kind;
    m->from = (uint8_t)ssNetMe();
    m->to = (uint8_t)to;
    m->id = id;
    snprintf(m->map, sizeof(m->map), "%s", gp->currentMapName);
    return 1;
}

/* "<name> is coming.": the line kept, as a notice keeps its pointer */
static void callSay(int player, const char* form) {
    static char sLine[4][160];
    static int sAt;
    char name[64];
    char* line = sLine[sAt++ & 3];
    portStateSyncPlayerNameShown(player, name, sizeof(name));
    if (name[0] == '\0') {
        snprintf(name, sizeof(name), "%s", portTrGame("A player"));
    }
    snprintf(line, sizeof(sLine[0]), portTrGame(form), name);
    portCoopNoticeMade(line);
}

/* strangers may be in the room: no calls, but anyone may still go to Mario (a character that is stuck or lost) */
static int callAllowed(int kind, int to) {
    return portDirectStrangers() == 0 || (kind == CALL_GO_TO && to != 0 && to == holder(1));
}

int portCallOn(void) {
    return portOnl(PORT_ONL_CALL) && G.on && !G.watch && ssNetConnected() && coopTogether();
}

/* that player's game takes calls: the host knows each, a guest its host, and of the others what all of them take */
static int callAble(int p) {
    return ((ssNetIsHost() || p == 1 ? ssNetAbil(p) : ssRoomAbil()) & SS_ABIL_CALL) != 0;
}

int portCallTakes(int player) {
    return player == ssNetMe() ? portOnl(PORT_ONL_CALL) : callAble(player);
}

int portCallCan(int kind, int player, const char** why) {
    const int me = ssNetMe();
    int p;
    *why = NULL;
    if (!portCallOn() || seatOf(me) == 0 || player == me) {
        return 0;
    }
    if (kind == PORT_CALL_EVERYONE) {
        for (p = 1; p <= SS_PLAYERS && !(p != me && seatOf(p) >= 2 && callAble(p)); p++) {
        }
        if (p > SS_PLAYERS) {
            return 0;
        }
    } else {
        if (player < 1 || player > SS_PLAYERS || seatOf(player) == 0) {
            return 0;
        }
        if (seatOf(kind == PORT_CALL_COME ? player : me) == 1) {
            if (kind == PORT_CALL_COME) {
                *why = "They play Mario, who leads the way: go to them instead.";
            }
            return 0; /* (Mario's player goes nowhere by a call) */
        }
        if (!callAble(player)) {
            *why = "Their Paper Cut doesn't take calls yet.";
            return 0;
        }
    }
    if (!callAllowed(kind, player)) {
        *why = "Not in a room that anyone can find.";
        return 0;
    }
    if (CL.at != 0 && ssNetMs() - CL.at < callGap()) {
        *why = "One call every 10 seconds.";
        return 0;
    }
    return 1;
}

static void callAnswer(const CallMsg* call, int answer, int why) {
    CallMsg m;
    if (!callFill(&m, CALL_ANSWER, call->from, call->id)) {
        return;
    }
    m.answer = (uint8_t)answer;
    m.why = (uint8_t)why;
    callPost(&m);
}

static void callAsked(int answer) {
    const CallMsg call = CL.ask;
    CL.ask.kind = 0;
    if (call.kind != 0) {
        callAnswer(&call, answer > 0 ? 1 : 2, answer < 0 ? CALL_WHY_BUSY : CALL_WHY_NONE);
    }
}

static void callAskUp(const CallMsg* m) {
    PortFieldAsk a;
    char name[64];
    memset(&a, 0, sizeof(a));
    portStateSyncPlayerNameShown(m->from, name, sizeof(name));
    if (name[0] == '\0') {
        snprintf(name, sizeof(name), "%s", portTrGame("A player"));
    }
    a.id = "call";
    a.title = "Come over?";
    a.yes = "Go";
    a.no = "Not now";
    snprintf(a.text, sizeof(a.text), portTrGame("%s calls you. You land beside them."), name);
    a.waitFrames = 5 * 60;
    a.upFrames = 10 * 60;
    a.stays = 1;
    a.done = callAsked;
    CL.ask = *m;
    if (!portFieldAsk(&a)) {
        CL.ask.kind = 0;
        callAnswer(m, 2, CALL_WHY_BUSY);
    }
}

/* the host: this player's answer to a call it passed on (or its own) puts that character on its way */
static void callComes(int q, const CallMsg* m) {
    const int c = m->to;
    int mover, to, s;
    if (c < 1 || c > SS_PLAYERS || CL.rec[c].id != m->id || CL.rec[c].at == 0 || CL.rec[c].used[q] ||
        (CL.rec[c].to != 0 && CL.rec[c].to != q) || ssNetMs() - CL.rec[c].at > CALL_WAIT_MS) {
        return;
    }
    CL.rec[c].used[q] = 1;
    if (m->answer != 1) {
        return;
    }
    mover = CL.rec[c].kind == CALL_GO_TO ? c : q;
    to = mover == c ? q : c;
    s = seatOf(mover);
    if (s < 2 || seatOf(to) == 0) {
        return;
    }
    CL.land[s].to = to;
    CL.land[s].id = m->id;
    CL.land[s].until = ssNetMs() + CALL_LAND_MS;
}

/* the host: a call as it leaves its caller: one a player every 10 s. 1 it goes on */
static int callTake(const CallMsg* m) {
    const unsigned long long now = ssNetMs();
    if (CL.rec[m->from].at != 0 && now - CL.rec[m->from].at + 500 < callGap()) {
        return 0;
    }
    memset(&CL.rec[m->from], 0, sizeof(CL.rec[0]));
    CL.rec[m->from].id = m->id;
    CL.rec[m->from].kind = m->kind;
    CL.rec[m->from].to = m->to;
    CL.rec[m->from].at = now;
    return 1;
}

/* a call for this game's player (checked) */
static void callHeard(const CallMsg* m) {
    const unsigned long long now = ssNetMs();
    const int me = ssNetMe();
    if (!portCallOn()) {
        return;
    }
    if (m->kind == CALL_ANSWER) {
        if (CL.id == 0 || m->id != CL.id || now - CL.at > CALL_WAIT_MS + CALL_LAND_MS) {
            return;
        }
        if (m->answer != 1) {
            callSay(m->from, m->answer == 3 ? "%s can't come." : m->why == CALL_WHY_BUSY ? "%s is busy now." : "%s: not now.");
        } else if (CL.kind != CALL_GO_TO) {
            callSay(m->from, "%s is coming.");
        }
        return;
    }
    if (CL.heard[m->from] != 0 && now - CL.heard[m->from] + 500 < callGap()) {
        return;
    }
    CL.heard[m->from] = now;
    if (portFriendsMuted(m->from) || !callAllowed(m->kind, me)) {
        if (m->kind == CALL_GO_TO) {
            callAnswer(m, 2, CALL_WHY_NONE); /* (the same as any "not now") */
        }
        return;
    }
    if (m->kind == CALL_GO_TO) {
        callAnswer(m, 1, CALL_WHY_NONE);
        if (ssNetIsHost()) { /* (its own answer goes nowhere but here) */
            CallMsg a = *m;
            a.answer = 1;
            a.to = m->from;
            callComes(me, &a);
        }
        return;
    }
    if (seatOf(me) < 2) {
        if (m->kind == CALL_COME) {
            callAnswer(m, 3, CALL_WHY_HOST);
        }
        return;
    }
    if (portFieldAskBusy()) {
        callAnswer(m, 2, CALL_WHY_BUSY);
        return;
    }
    callAskUp(m);
}

static void callRel(int from, const uint8_t* p, size_t n) {
    CallMsg m;
    if (n < sizeof(m)) {
        wireDrop(from, SS_R_CALL, "too short");
        return;
    }
    memcpy(&m, p, sizeof(m));
    if (ssNetIsHost()) {
        m.from = (uint8_t)from; /* (never as it says) */
    }
    if (m.why >= CALL_WHY_COUNT) {
        m.why = CALL_WHY_NONE;
    }
    if (m.kind < 1 || m.kind >= CALL_COUNT || m.from < 1 || m.from > SS_PLAYERS || m.to > SS_PLAYERS ||
        m.from == m.to || m.from == ssNetMe() || (m.kind == CALL_ANSWER) != (m.answer != 0) || m.answer > 3 ||
        (m.kind != CALL_EVERYONE && m.to == 0) || (m.kind == CALL_EVERYONE && m.to != 0) ||
        !ssMapNameOk(m.map, sizeof(m.map)) || !isfinite(m.x) || !isfinite(m.y) || !isfinite(m.z) || fabsf(m.x) > 1e5f ||
        fabsf(m.y) > 1e5f || fabsf(m.z) > 1e5f) {
        wireDrop(from, SS_R_CALL, "a call that doesn't add up");
        return;
    }
    if (ssNetIsHost()) {
        if (m.kind == CALL_ANSWER) {
            callComes(from, &m);
        } else if (!callAllowed(m.kind, m.to) || !callTake(&m)) {
            return;
        }
        callPost(&m);
    }
    if (m.to == 0 || m.to == ssNetMe()) {
        callHeard(&m);
    }
}

int portCallSend(int kind, int player, const char** why) {
    static uint32_t sId;
    CallMsg m;
    if (!portCallCan(kind, player, why)) {
        if (*why == NULL) {
            *why = "They're not here now.";
        }
        return 0;
    }
    if (sId == 0) {
        sId = (uint32_t)ssNetMs() * 2654435761u; /* (another start each run: an old answer is no answer) */
    }
    if (++sId == 0) {
        sId = 1;
    }
    if (!callFill(&m, kind, player, sId) || (ssNetIsHost() && !callTake(&m))) {
        *why = "Not now.";
        return 0;
    }
    CL.id = sId;
    CL.kind = kind;
    CL.at = ssNetMs();
    callPost(&m);
    ssLog("call: %s player %d", kind == CALL_GO_TO ? "go to" : kind == CALL_EVERYONE ? "everyone, as asked by" : "come to me, to",
          kind == CALL_EVERYONE ? ssNetMe() : player);
    return 1;
}

/* the host: whoever is on the way lands once it's calm */
static void callLand(void) {
    int s;
    for (s = 2; s <= 4; s++) {
        struct PartyEntry *mover, *by;
        const MarioWork* mario = marioGetPtr();
        const int to = CL.land[s].to, toSeat = to != 0 ? seatOf(to) : 0, p = holder(s);
        const Vec* at;
        if (to == 0) {
            continue;
        }
        if (p == 0 || toSeat == 0) {
            CL.land[s].to = 0; /* (one of them left) */
            continue;
        }
        if (ssNetMs() > CL.land[s].until) {
            CL.land[s].to = 0;
            ssLog("call: seat %d: no calm moment came: it stays where it is", s);
            continue;
        }
        if (!hostFieldFree() || mario == NULL || seatBusy(s) || (toSeat >= 2 && seatBusy(toSeat))) {
            continue;
        }
        mover = seatParty(s);
        by = toSeat >= 2 ? seatParty(toSeat) : NULL;
        if (mover == NULL || (toSeat >= 2 && by == NULL) || mover == by) {
            continue;
        }
        at = by != NULL ? &by->position : &mario->position;
        if (hypotf(mover->position.x - at->x, mover->position.z - at->z) < CALL_BESIDE &&
            fabsf(mover->position.y - at->y) < CALL_BESIDE) {
            CL.land[s].to = 0;
            ssLog("call: seat %d is beside seat %d already", s, toSeat);
            continue;
        }
        if (!portCoopPlaceBeside(mover, by)) {
            continue; /* (the other is in the air: in a moment) */
        }
        CL.land[s].to = 0;
        ssLog("call: seat %d landed beside seat %d, %.0f away", s, toSeat,
              hypotf(mover->position.x - at->x, mover->position.z - at->z));
        portStateSyncCoopSeatMoved(s, "a call");
    }
}

/* tests: $TTYD_CALL_AT=<frames>:<come|all|go>:<player>[:<every>],...: a call then (every so many frames again), counted
   from when that player's game is in the field too (0: any other's): a slow one still came in as a fixed frame passed */
static void callTest(void) {
    static struct {
        unsigned at, every, in;
        int kind, to;
    } sT[8];
    static int sN = -1;
    int i;
    if (sN < 0) {
        const char* v = getenv("TTYD_CALL_AT");
        sN = 0;
        while (v != NULL && *v != '\0' && sN < 8) {
            char verb[8] = "";
            unsigned at = 0, every = 0;
            int to = 0;
            if (sscanf(v, "%u:%7[a-z]:%d:%u", &at, verb, &to, &every) < 3) {
                break;
            }
            sT[sN].at = at;
            sT[sN].every = every;
            sT[sN].to = to;
            sT[sN++].kind = strcmp(verb, "go") == 0 ? CALL_GO_TO : strcmp(verb, "all") == 0 ? CALL_EVERYONE : CALL_COME;
            v = strchr(v, ',');
            v = v != NULL ? v + 1 : NULL;
        }
    }
    for (i = 0; i < sN; i++) {
        const char* why = NULL;
        int p, in = 0;
        for (p = 1; p <= SS_PLAYERS; p++) {
            in |= (sT[i].to == 0 || sT[i].to == p) && present(p) && G.pl[p].info.seq == SEQ_GAME;
        }
        sT[i].in += (unsigned)(in && G.seq == SEQ_GAME);
        if (sT[i].at == 0 || sT[i].in < sT[i].at || !portCallOn()) {
            continue;
        }
        sT[i].at = sT[i].every > 0 ? sT[i].in + sT[i].every : 0;
        if (!portCallSend(sT[i].kind, sT[i].kind == CALL_EVERYONE ? 0 : sT[i].to, &why)) {
            ssLog("call: test: not sent: %s", why);
        }
    }
}

static void callFrame(void) {
    if (CL.ask.kind != 0 && (!portCallOn() || seatOf(CL.ask.from) == 0)) {
        CL.ask.kind = 0;
        portFieldAskDrop("call"); /* (they left) */
    }
    if (ssNetIsHost() && portOnl(PORT_ONL_CALL)) {
        callLand();
    }
    callTest();
}

static void callReset(void) {
    if (CL.ask.kind != 0) {
        portFieldAskDrop("call");
    }
    memset(&CL, 0, sizeof(CL));
}
