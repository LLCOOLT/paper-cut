/* A bad line's rules at work on a link (port/online_line.h holds the rules; part PORT_ONL_NET). Included by
 * statesync_net_pc.c after statesync_link_pc.inc.
 *
 * - On a stream (the relay's WebSocket, or by address) that stands still, only the newest place, list and own character
 *   of each player waits, unsealed; at least one goes every 200 ms, and one at which a player
 *   stops at once. Before, all of them went into the stream, and after a stall every one had to come through before the
 *   first new one. Needs the other game's word on what it holds
 *   (SS_ABIL_SEEN) and, where that is seldom, the answer to a ping.
 * - A co-op guest's controller: a message in which a button changed goes until it is there, and the host takes them in
 *   order.
 * - By UDP a reliable message has a wait of its own before it goes again, twice as long each time; at most 16 KB of them a
 *   round trip, and only the oldest while the other game stands still. One that a later packet passed goes again at once.
 * A game without the ability (0.7.0) gets everything as before; the resends are this game's alone. */

#define LINE_STILL_MS 600    /* nothing of the other game's by any way this long: it stands still */
#define LINE_PING_MS 1000    /* a guest's character going by the stream and no word of what came: asked this often */
#define LINE_HOST_PING_MS 3000 /* ... the host's lists (each answer is a relay message) */
#define LINE_HELD_PING_MS 400
#define LINE_PASSED_MS 40    /* packets come out of turn by so much */
#define LINE_TWICE_MS 15
#define LINE_PIECES 32       /* of a long message on their way by UDP at once */
#define LINE_FELL_MS 1000      /* (what is known to be there is one packet: earlier ones may be missing) */
#define LINE_PADS_BACK_MS 4000 /* a link made again: the presses since then go again */

static int lineOn(const Peer* P) {
    return S.line && (P->w.abil & SS_ABIL_SEEN) != 0;
}

/* reliable messages to that player go by UDP, each with its own wait */
static int lineUdp(const Peer* P) {
    return S.line && S.room && portIceUp(linkOf(P));
}

/* ---- the stream's hold ---- */

/* newest-wins news that may wait (a controller has its own way, below; what came is the other game's to know now) */
static unsigned lineKeyOf(const uint8_t* m, size_t len) {
    if (len < 5 || m[4] == SS_MSG_PAD || m[4] == SS_MSG_SEEN) {
        return 0;
    }
    return portLineKey(m[4], m + 5, len - 5);
}

/* a place at which somebody stopped: it waits nowhere, or the others would draw them running on until it came */
static int lineStops(const uint8_t* m, size_t len) {
    return len > 5 && portLineStops(m[4], m + 5, len - 5);
}

/* a new place may go by the stream now. While both ways are used (UDP looks shaky) what came says nothing about the
   stream: a few a second */
static int lineMay(const Peer* P, unsigned long long now) {
    return portIceUp(linkOf(P)) ? portLineLeast(&P->lag, now) : portLineMay(&P->lag, now);
}

static void linePadOut(void* user, const uint8_t* m, size_t n) {
    Peer* P = (Peer*)user;
    put(P, SS_MSG_PAD, m, n, 1);
    P->padsOut++;
}

static void linePads(Peer* P, int may, unsigned long long now) {
    PortLineWay way;
    int k;
    if (P->pads[0].have == 0 && P->pads[1].have == 0) {
        return;
    }
    memset(&way, 0, sizeof(way));
    way.udp = portIceUp(linkOf(P));
    way.may = may;
    way.there = P->lag.there;
    if (way.udp) {
        way.quiet = portIceQuiet(linkOf(P), &way.there);
    }
    for (k = 0; k < 2; k++) {
        portLinePadsRun(&P->pads[k], &way, now, linePadOut, P);
    }
}

/* what waited, the longest waiting first */
static void lineLetGo(Peer* P) {
    const uint8_t* m;
    size_t n;
    while (peerUp(P) && !P->writeFailed && portLineHoldTake(&P->news, &m, &n, ssNetMs())) {
        sLineGoes = 1;
        if (!writeAll(P, m, n)) {
            P->writeFailed = 1;
        }
        sLineGoes = 0;
    }
}

/* writeAll, by the stream: that message waits (1), or goes now, after those that waited */
static int lineWaits(Peer* P, const uint8_t* m, size_t len) {
    const unsigned long long now = ssNetMs();
    unsigned key;
    if (sLineGoes || !lineOn(P) || (key = lineKeyOf(m, len)) == 0) {
        return 0;
    }
    if (lineMay(P, now) || lineStops(m, len)) {
        linePads(P, 1, now);
        lineLetGo(P);
        return 0;
    }
    if (!portLineHoldPut(&P->news, key, m, len, now)) {
        return 0;
    }
    P->heldAll++;
    P->heldBoth = portIceUp(linkOf(P));
    if (P->heldSince == 0) {
        P->heldSince = now;
    }
    return 1;
}

/* writeAll, by UDP: that message waits, as that way fills up (portIceSlow: the hidden route's part), or goes now */
static int lineSlows(Peer* P, const uint8_t* m, size_t len) {
    const unsigned long long now = ssNetMs();
    unsigned key;
    if (sLineGoes || !S.line || (key = lineKeyOf(m, len)) == 0) {
        return 0;
    }
    if (!portIceSlow(linkOf(P))) {
        if (P->news.n > 0 && !P->heldBoth && portIceUp(linkOf(P))) {
            lineLetGo(P); /* (what waited, before anything newer) */
        }
        return 0;
    }
    if (now >= P->slowAt + PORT_LINE_SLOW_MS || lineStops(m, len)) {
        P->slowAt = now;
        lineLetGo(P);
        return 0;
    }
    if (now - P->slowAt < 5 || !portLineHoldPut(&P->news, key, m, len, now)) {
        return 0; /* (that moment's others) */
    }
    P->heldBoth = 0;
    P->slowed++;
    return 1;
}

/* a message went into the stream */
static void lineSent(Peer* P, const uint8_t* m, size_t len) {
    const unsigned long long now = ssNetMs();
    uint32_t ms = 0, asked = 1;
    if (!lineOn(P) || len < 13) {
        return;
    }
    if (m[4] == SS_MSG_PLAYER) {
        memcpy(&ms, m + 5, 4);
        portLineSent(&P->lag, ssNetMe(), ms, now);
    } else if (m[4] == SS_MSG_FWD && m[6] == SS_MSG_PLAYER) {
        memcpy(&ms, m + 7, 4);
        portLineSent(&P->lag, m[5], ms, now);
    } else if (m[4] == SS_MSG_PING) {
        memcpy(&asked, m + 9, 4);
        if (asked == 0 && !portIceUp(linkOf(P))) {
            const unsigned long long let = P->lag.letAt;
            portLineSent(&P->lag, 0, 0, now);
            P->lag.letAt = let; /* (no place) */
        }
    } else if (lineKeyOf(m, len) != 0) {
        P->lag.letAt = now;
        P->lineNews = 1;
    }
}

/* the answer to this game's ping: dt ms after it went */
static void linePong(Peer* P, uint32_t dt) {
    const unsigned long long now = ssNetMs();
    if (lineOn(P) && !portIceUp(linkOf(P))) {
        portLineRtt(&P->lag, (int)dt);
        portLineThere(&P->lag, now - dt, now);
    }
}

/* SS_MSG_SEEN came: the places the other side holds */
static void lineSeen(Peer* P) {
    int q;
    if (!lineOn(P) || portIceUp(linkOf(P)) || P->w.seenAt == 0) {
        return;
    }
    for (q = 1; q <= SS_PLAYERS; q++) {
        if (P->w.seen.ms[q - 1] != 0) {
            portLineSeen(&P->lag, q, P->w.seen.ms[q - 1], P->w.seenAt);
        }
    }
}

/* ---- a controller's messages ---- */

/* ssNetSendTo: a co-op guest's controller, 1 taken here */
static int linePadTake(Peer* P, const uint8_t* p, size_t n) {
    const unsigned long long now = ssNetMs();
    if (!lineOn(P) || n < 6 || p[5] > 1 || !portLinePadsTake(&P->pads[p[5]], p, n, 1, now)) {
        return 0;
    }
    linePads(P, lineMay(P, now), now);
    return 1;
}

static void linePadIn(void* user, const uint8_t* m, size_t n) {
    ssOnMessage(((Peer*)user)->player, SS_MSG_PAD, m, n);
}

/* dispatch: a guest's controller came, 1 taken here */
static int linePadCame(Peer* P, const uint8_t* p, size_t n) {
    if (!S.host || !lineOn(P) || n < 6 || p[5] > 1) {
        return 0;
    }
    portLinePadIn(&P->padIn[p[5]], p, n, ssNetMs(), linePadIn, P);
    return 1;
}

/* ---- reliable messages by UDP ---- */

/* the first time that message may go now: no further ahead than the other side keeps (HOLD) */
static int lineRoom(const Peer* P, const Kept* k) {
    const uint32_t ahead = k->seq - P->txBase;
    return ahead < (k->data != NULL && k->data[0] == SS_R_PIECE ? LINE_PIECES : HOLD);
}

/* the next ones for the first time (a resume's again), as far as there is room */
static void lineNext(Peer* P, unsigned long long now) {
    int n = 0;
    while (P->resendNext != P->txNext && n++ < RESUME_PER_PUMP && peerUp(P)) {
        Kept* k = &P->log[P->resendNext % LOG_CAP];
        if (!lineRoom(P, k)) {
            break;
        }
        if (!k->sacked) {
            if (k->at != 0) {
                if (!portLineBrake(&P->brake, now, portIceRtt(linkOf(P)), k->len + 9)) {
                    break; /* (it went before: a resume's) */
                }
                P->resent++;
            }
            sendKept(P, k);
        }
        P->resendNext++;
    }
}

/* those that weren't acknowledged, each when its time comes */
static void lineAgain(Peer* P, unsigned long long now) {
    const int link = linkOf(P), rtt = portIceRtt(link), rto = portIceRtoMs(link);
    const int still = portIceDual(link) && now - P->lastRx > LINE_STILL_MS;
    const int passed = rtt + LINE_PASSED_MS; /* (its acknowledgement's way back, and packets that came out of turn) */
    unsigned long long there;
    uint32_t s;
    (void)portIceQuiet(link, &there);
    there = P->wentThere > there ? P->wentThere : there;
    if (P->stood && !still) {
        for (s = P->txBase; s != P->txNext; s++) {
            P->log[s % LOG_CAP].tries = 0; /* (it goes on: the long waits were the standstill's) */
        }
    }
    P->stood = still;
    if ((int32_t)(P->resendNext - P->txBase) < 0) {
        P->resendNext = P->txBase; /* (acknowledged meanwhile) */
    }
    for (s = P->txBase; s != P->resendNext && peerUp(P); s++) {
        Kept* k = &P->log[s % LOG_CAP];
        int wait;
        if (k->sacked || k->data == NULL) {
            continue;
        }
        if (k->twice && !still && now >= k->at + LINE_TWICE_MS) {
            /* (one already lost goes twice, a moment apart: lost again, all that came after it waits a round trip more) */
            k->twice = 0;
            if (portLineBrake(&P->brake, now, rtt, k->len + 9)) {
                sendKept(P, k);
            }
            continue;
        }
        wait = portLineAgainMs(rto, k->tries);
        if (there > k->at + LINE_PASSED_MS && passed < wait) {
            wait = passed; /* (what went after it is there, of whatever kind: lost. The longer waits are for a line
                              nothing comes through) */
        }
        if (now >= k->at + (unsigned long long)wait) {
            if (!portLineBrake(&P->brake, now, rtt, k->len + 9)) {
                return;
            }
            k->tries += k->tries < 16;
            k->twice = !still;
            P->resent++;
            sendKept(P, k);
        }
        if (still) {
            return; /* (the oldest alone) */
        }
    }
}

/* that message is there (acknowledged, or held after a gap) */
static void lineKeptThere(Peer* P, const Kept* k) {
    if (k->at > P->wentThere) {
        P->wentThere = k->at;
    }
}

/* a reliable message taken after it waited here for an earlier one */
static void lineWaited(Peer* P, unsigned long long since) {
    const unsigned ms = (unsigned)(ssNetMs() - since);
    const int rtt = portIceUp(linkOf(P)) ? portIceRtt(linkOf(P)) : P->rtt;
    P->waitedN++;
    P->waitedLong += rtt > 0 && ms > 2u * (unsigned)rtt;
    P->waitedMost = ms > P->waitedMost ? ms : P->waitedMost;
}

/* ---- the link's life ---- */

/* each pump, a link that is up */
static void lineFrame(Peer* P, unsigned long long now) {
    const unsigned long long ask = P->heldSince != 0 ? LINE_HELD_PING_MS : S.host ? LINE_HOST_PING_MS : LINE_PING_MS;
    int k, may;
    if (P->news.n > 0 && !P->heldBoth && peerUp(P) && onlyDirect(P) &&
        (!portIceSlow(linkOf(P)) || now >= P->slowAt + PORT_LINE_SLOW_MS)) {
        P->slowAt = now;
        lineLetGo(P);
    }
    if (!lineOn(P) || !peerUp(P)) {
        return;
    }
    may = lineMay(P, now);
    linePads(P, may, now);
    if (P->news.n > 0 && P->heldBoth && onlyDirect(P)) {
        portLineHoldDrop(&P->news, 0); /* (all of it went by UDP as well, and that way is sound again) */
    }
    if (P->news.n > 0 && may) {
        lineLetGo(P);
    }
    if (P->news.n == 0 && P->heldSince != 0 && portLineMoves(&P->lag, now)) {
        const unsigned ms = (unsigned)(now - P->heldSince);
        P->heldSince = 0;
        P->heldTimes++;
        P->heldMost = ms > P->heldMost ? ms : P->heldMost;
    }
    if (!portIceUp(linkOf(P)) &&
        now - P->lastPing > ask && (P->heldSince != 0 || (P->lineNews && now > P->lag.there + ask))) {
        const uint32_t t[2] = {(uint32_t)now, 0};
        P->lastPing = now;
        P->lineNews = 0;
        sUrgent = P->heldSince != 0;
        put(P, SS_MSG_PING, t, sizeof(t), 1);
        sUrgent = 0;
    }
    for (k = 0; S.host && k < 2; k++) {
        portLinePadInRun(&P->padIn[k], now, P->lastRx, linePadIn, P);
    }
}

/* the way changed (the link lost, UDP come or gone): what went by the old one tells nothing of the new */
static void lineLost(Peer* P, int dropped) {
    portLineLagReset(&P->lag);
    P->heldSince = 0;
    P->wentThere = 0;
    P->stood = 0;
    if (dropped) {
        portLineHoldDrop(&P->news, 0); /* (places from before a drop are nobody's) */
    }
}

/* the UDP way went (statesync_net_pc.c directFellBack): what waited for it goes by the relay now, never later (to a game
   without the ability nothing would let it go until the next such way); and the presses the other side may not have, sent
   into it before this side knew */
static void lineFell(Peer* P) {
    const unsigned long long now = ssNetMs();
    unsigned long long there;
    int k;
    lineLost(P, 0);
    if (!lineOn(P)) {
        lineLetGo(P);
    }
    (void)portIceQuiet(linkOf(P), &there);
    there = there > now - LINE_PADS_BACK_MS ? there : now - LINE_PADS_BACK_MS;
    for (k = 0; k < 2; k++) {
        portLinePadsAgain(&P->pads[k], there - LINE_FELL_MS);
    }
}

/* the same session again: the presses lost with the link */
static void lineResumed(Peer* P) {
    const unsigned long long now = ssNetMs();
    int k;
    for (k = 0; k < 2; k++) {
        portLinePadsAgain(&P->pads[k], now > LINE_PADS_BACK_MS ? now - LINE_PADS_BACK_MS : 0);
    }
}

/* a new session (resetReliable) */
static void lineReset(Peer* P) {
    int k;
    lineLost(P, 1);
    for (k = 0; k < 2; k++) {
        portLinePadsDrop(&P->pads[k]);
        memset(&P->padIn[k], 0, sizeof(P->padIn[k]));
    }
}

/* the session's end: the log's word, the memory */
static void lineEnd(Peer* P) {
    if (S.line && P->used) {
        ssLog("net: line: player %d: %u places waited in %u stalls (the longest %u ms), %u replaced; the controller's "
              "messages %u, those that came: %u waited for an older one, %u of %u button changes lost; %u held back on a full way; reliable: %u waited for an earlier one, "
              "%u over two round trips, the longest %u ms; sent again at most %u bytes in a round trip",
              P->player, P->heldAll, P->heldTimes, P->heldMost, P->news.replaced, P->padsOut,
              P->padIn[0].waited + P->padIn[1].waited, P->padIn[0].missing + P->padIn[1].missing,
              P->padIn[0].changes + P->padIn[1].changes, P->slowed, P->waitedN, P->waitedLong, P->waitedMost,
              (unsigned)P->brake.most);
    }
    portLineHoldDrop(&P->news, 1);
}

int ssNetOnlyDirect(int player) {
    const Peer* P = S.on && S.room ? peerOf(player) : NULL;
    return P != NULL && peerUp(P) && onlyDirect(P);
}
