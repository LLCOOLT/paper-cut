/* online_line_test: the online play's line rules without a game (port/online_line.h, and the tests' own bad line,
 * port/online_faults.h). tests/port/online_line_check.py compiles and runs it. */
#include "port/online_faults.h"
#include "port/online_line.h"
#include "port/online_wire.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int sFailed;
#define CHECK(cond)                                                \
    do {                                                           \
        if (!(cond)) {                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            sFailed++;                                             \
        }                                                          \
    } while (0)

/* the far line loses 5 in 100 and takes 65 to 85 ms; the stall line is silent 2 s of each 30, the first from 30 s on */
static void testLine(void) {
    PortNetLine l;
    unsigned long long now, due[2];
    int n = 0, got = 0, lo = 1000, hi = 0, inStall = 0, first = 0, again = 0;
    memset(&l, 0, sizeof(l));
    CHECK(portNetLineRule(&l, "line:stall") && portNetLineRule(&l, "seed:7"));
    CHECK(!portNetLineRule(&l, "line:nosuch") && !portNetLineRule(&l, "stall_every:2+3") && !portNetLineRule(&l, "drop:5") &&
          !portNetLineRule(&l, "burst:5") && !portNetLineRule(&l, "") && !portNetLineRule(&l, "stall:x"));
    for (now = 1000; now < 1000 + 120000; now += 5) {
        const int k = portNetLinePacket(&l, now, 200, due);
        n++;
        if (k > 0) {
            const int late = (int)(due[0] - now);
            const unsigned long long t = (due[0] - 1000) % 30000;
            got++;
            lo = late < lo ? late : lo;
            hi = late > hi ? late : hi;
            inStall += due[0] >= 31000 && t < 2000;
            first += due[0] < 3000;
        }
    }
    CHECK(lo == 65 && hi <= 85 && hi >= 84);
    CHECK(inStall == 0 && first > 300);
    CHECK(l.lost * 100 > (unsigned)n * 4 && l.lost * 100 < (unsigned)n * 6);
    CHECK(l.stalled > 1000 && l.stalled < 1300 && got + (int)(l.lost + l.stalled) == n);
    /* the same seed, the same line */
    {
        PortNetLine a, b;
        memset(&a, 0, sizeof(a));
        CHECK(portNetLineRule(&a, "line:far") && portNetLineRule(&a, "seed:3"));
        b = a;
        for (now = 1; now < 4000; now++) {
            unsigned long long x[2] = {0, 0}, y[2] = {0, 0};
            again += portNetLinePacket(&a, now, 9, x) == portNetLinePacket(&b, now, 9, y) && x[0] == y[0];
        }
        CHECK(again == 3999);
    }
    /* bursts: only inside them; two stalls given; a slow line's queue */
    memset(&l, 0, sizeof(l));
    CHECK(portNetLineRule(&l, "burst:1000/200/100"));
    for (now = 5000, got = 0; now < 15000; now += 10) {
        const int k = portNetLinePacket(&l, now, 9, due);
        CHECK(k == ((now - 5000) % 1000 >= 200));
    }
    memset(&l, 0, sizeof(l));
    CHECK(portNetLineRule(&l, "stall:1+1/5+2.5"));
    l.start = 100;
    CHECK(portNetLineStall(&l, 1099) == 0 && portNetLineStall(&l, 1100) == 2100 && portNetLineStall(&l, 2100) == 0 &&
          portNetLineStall(&l, 7599) == 7600 && portNetLineStall(&l, 7600) == 0);
    memset(&l, 0, sizeof(l));
    CHECK(portNetLineRule(&l, "bw:10"));
    CHECK(portNetLinePacket(&l, 100, 1000, due) == 1 && due[0] == 200 && portNetLinePacket(&l, 100, 1000, due) == 1 &&
          due[0] == 300);
}

static uint32_t sRng = 2463534242u;
static unsigned rnd(unsigned n) {
    sRng ^= sRng << 13;
    sRng ^= sRng >> 17;
    sRng ^= sRng << 5;
    return sRng % n;
}

/* ---- which news replaces which ---- */

static void testKeys(void) {
    static uint64_t newest[PORT_LINE_KEYS], old[256];
    static uint8_t m[4096];
    uint8_t seen[PORT_LINE_KEYS];
    unsigned i, o, k;
    ListTail t;
    CHECK(portLineKey(SS_MSG_REL, m, 9) == 0 && portLineKey(SS_MSG_ACK, m, 9) == 0 && portLineKey(SS_MSG_PING, m, 9) == 0 &&
          portLineKey(SS_MSG_HELLO, m, 9) == 0);
    /* every player's every kind is its own */
    memset(seen, 0, sizeof(seen));
    for (o = 0; o <= SS_PLAYERS; o++) {
        for (i = 10; i < 26; i++) {
            if (i == SS_MSG_FWD) {
                continue;
            }
            m[0] = (uint8_t)o;
            m[1] = (uint8_t)i;
            memset(m + 2, 0, 64);
            k = o == 0 ? portLineKey((int)i, m + 2, 64) : portLineKey(SS_MSG_FWD, m, 66);
            CHECK(k > 0 && k < PORT_LINE_KEYS && !seen[k]);
            seen[k] = 1;
        }
    }
    /* any bytes at all: a key in range, nothing read past the end */
    for (i = 0; i < 1000000; i++) {
        const size_t n = rnd(64);
        uint8_t* q = (uint8_t*)malloc(n > 0 ? n : 1);
        size_t j;
        for (j = 0; j < n; j++) {
            q[j] = (uint8_t)(rnd(3) ? rnd(20) : rnd(256));
        }
        CHECK(portLineKey((int)rnd(256), q, n) < PORT_LINE_KEYS);
        portLineNumbered(rnd(2) ? SS_MSG_NPCS : SS_MSG_FWD, q, n);
        free(q);
    }
    /* a second controller, a list's parts, a numbered list */
    memset(m, 0, sizeof(m));
    k = portLineKey(SS_MSG_PAD, m, 136);
    m[5] = 1;
    CHECK(portLineKey(SS_MSG_PAD, m, 136) != k);
    memset(m, 0, sizeof(m));
    m[16] = 9;
    memset(&t, 0, sizeof(t));
    t.parts = 3;
    CHECK(!portLineNumbered(SS_MSG_NPCS, m, 20 + 9 * 116));
    k = portLineKey(SS_MSG_NPCS, m, 20 + 9 * 116 + 8);
    t.part = 2;
    memcpy(m + 20 + 9 * 116, &t, sizeof(t));
    CHECK(portLineKey(SS_MSG_NPCS, m, 20 + 9 * 116 + 8) == k + 2 && portLineNumbered(SS_MSG_NPCS, m, 20 + 9 * 116 + 8));
    /* players 2 and 3's places passed on by a host over a line that turns them round: none thrown away wrongly */
    {
        struct {
            unsigned long long due;
            uint64_t count;
            int origin, n;
        } way[40];
        int w = 0, wrong = 0, wrongOld = 0, last[4] = {0}, took = 0;
        uint64_t count = 0;
        unsigned long long now;
        for (now = 0; now < 60000; now++) {
            if (now % 16 == 0) {
                for (o = 2; o <= 3; o++) {
                    way[w].due = now + 20 + rnd(60);
                    way[w].count = count++;
                    way[w].origin = (int)o;
                    way[w++].n = (int)(now / 16) + 1;
                }
            }
            for (i = 0; i < (unsigned)w; i++) {
                if (way[i].due <= now) {
                    const int fresh = way[i].n > last[way[i].origin];
                    int late, lateOld;
                    uint8_t f[8] = {0, SS_MSG_PLAYER};
                    f[0] = (uint8_t)way[i].origin;
                    late = portLineLate(newest, portLineKey(SS_MSG_FWD, f, 8), way[i].count);
                    lateOld = way[i].count < old[SS_MSG_FWD];
                    old[SS_MSG_FWD] = lateOld ? old[SS_MSG_FWD] : way[i].count;
                    wrong += late && fresh;
                    wrongOld += lateOld && fresh;
                    CHECK(late || fresh);
                    last[way[i].origin] = fresh ? way[i].n : last[way[i].origin];
                    took += !late;
                    way[i--] = way[--w];
                }
            }
        }
        printf("  players 2 and 3 passed on: %d taken, thrown away wrongly %d (by the outer type alone: %d)\n", took, wrong,
               wrongOld);
        CHECK(wrong == 0 && wrongOld > 100);
    }
}

static void testHold(void) {
    static PortLineHold w;
    const uint8_t* m;
    size_t n;
    uint8_t a[8] = {0};
    int i, got[8], k = 0;
    const unsigned place = portLineKey(SS_MSG_PLAYER, a, 8), list = portLineKey(SS_MSG_MOBJS, a, 8);
    for (i = 1; i <= 5; i++) {
        a[0] = (uint8_t)i;
        CHECK(portLineHoldPut(&w, place, a, 1 + (size_t)i, 5000));
        a[0] = (uint8_t)(100 + i);
        CHECK(portLineHoldPut(&w, list, a, 8, 5000));
    }
    while (portLineHoldTake(&w, &m, &n, 5100)) {
        got[k++] = m[0];
    }
    CHECK(k == 3 && got[0] == 4 && got[1] == 5 && got[2] == 105);
    for (i = 0; i < 300; i++) {
        a[0] = (uint8_t)i;
        CHECK(portLineHoldPut(&w, 641 + (unsigned)i % 256, a, 8, 5000) && w.n <= PORT_LINE_HELD);
    }
    portLineHoldTake(&w, &m, &n, 5100);
    CHECK(m[0] == 300 - 64 - 256 + 256); /* (the longest waiting of the 64 left) */
    /* what a way that went left behind is never let out later (the review's find: a host thrown back minutes) */
    portLineHoldDrop(&w, 0);
    CHECK(portLineHoldPut(&w, 1, a, 8, 5000) && portLineHoldPut(&w, 641, a, 8, 5000) && portLineHoldPut(&w, 642, a, 8, 65000));
    CHECK(portLineHoldTake(&w, &m, &n, 65100) && !portLineHoldTake(&w, &m, &n, 65100));
    portLineHoldDrop(&w, 1);
    CHECK(!portLineHoldTake(&w, &m, &n, 5100));
}

/* who stands goes at once, and what is said in one moment goes together */
static void testStops(void) {
    uint8_t m[620], f[640], o[96], b[PLACE_MOST];
    const size_t body = PLACE_BODY;
    PortLineLag l;
    memset(m, 0, sizeof(m)), memset(o, 0, sizeof(o)), memset(b, 0, sizeof(b));
    CHECK(!portLineStops(SS_MSG_PLAYER, m, 584)); /* (an older game's: not said) */
    m[PLAYER_STANDS] = 0xF0;
    CHECK(!portLineStops(SS_MSG_PLAYER, m, 584)); /* (walks, looking one way) */
    m[PLAYER_STANDS] = 0x10;
    CHECK(!portLineStops(SS_MSG_PLAYER, m, 584)); /* (walks with a shaking stick, or in a gentle curve) */
    m[PLAYER_STANDS] = 0x1F;
    CHECK(portLineStops(SS_MSG_PLAYER, m, 584)); /* (has turned on the spot) */
    m[PLAYER_STANDS] = 0xF1;
    CHECK(portLineStops(SS_MSG_PLAYER, m, 584) && portLineStops(SS_MSG_PLAYER, m, 612) && !portLineStops(SS_MSG_PLAYER, m, 400));
    m[PLAYER_STANDS] = 0xFF;
    CHECK(portLineStops(SS_MSG_PLAYER, m, 584));
    m[PLAYER_HAS_PARTNER] = 1;
    CHECK(!portLineStops(SS_MSG_PLAYER, m, 584)); /* (stands for long, the partner walks on) */
    m[PLAYER_STANDS + 1] = 0x1F;
    CHECK(portLineStops(SS_MSG_PLAYER, m, 584)); /* (the partner has just finished turning) */
    m[PLAYER_STANDS + 1] = 0xFF, m[PLAYER_HAS_HELPER + 1] = 1;
    CHECK(!portLineStops(SS_MSG_PLAYER, m, 584));
    m[PLAYER_STANDS_HELPER + 1] = 0xF2;
    CHECK(portLineStops(SS_MSG_PLAYER, m, 584));
    f[0] = 3, f[1] = SS_MSG_PLAYER;
    memcpy(f + 2, m, 584);
    CHECK(portLineStops(SS_MSG_FWD, f, 586) && !portLineStops(SS_MSG_NPCS, m, 584));
    CHECK(!portLineStops(SS_MSG_OWN, o, sizeof(o)));
    o[OWN_STANDS] = 0x60;
    CHECK(!portLineStops(SS_MSG_OWN, o, sizeof(o)));
    o[OWN_STANDS] = 0x11;
    CHECK(portLineStops(SS_MSG_OWN, o, sizeof(o)) && !portLineStops(SS_MSG_OWN, o, OWN_STANDS));
    CHECK(!portLineStops(SS_MSG_PLACE, b, 12) && !portLineStops(SS_MSG_PLACE, b, 12 + 2 * body + 4));
    b[12 + 2 * body - 1] = 0xF3;
    CHECK(portLineStops(SS_MSG_PLACE, b, 12 + 2 * body + 4) && !portLineStops(SS_MSG_PLACE, b, 12 + body));
    portLineLagReset(&l);
    portLineSent(&l, 1, 1, 10000);
    CHECK(portLineLeast(&l, 10000) && portLineLeast(&l, 10004) && !portLineLeast(&l, 10016) && !portLineLeast(&l, 10199) &&
          portLineLeast(&l, 10200));
}

/* a stream with a round trip and stalls: how much waits in it when it moves again, and that a good line holds nothing */
static void testLag(int rtt, int ride, int stallMs, int* mostWait, int* held, int* slowest) {
    static PortLineLag l;
    static struct {
        unsigned long long at;
        uint32_t ms;
    } way[4096], back[4096];
    int w = 0, b = 0, i, lastLet = 0;
    unsigned long long now, there = 0, ackAt = 0;
    uint32_t have = 0;
    portLineLagReset(&l);
    *mostWait = *held = *slowest = 0;
    for (now = 1; now < 60000; now++) {
        const int stalled = stallMs > 0 && now % 20000 >= 10000 && now % 20000 < 10000u + (unsigned)stallMs;
        if (now % 4000 == 1) {
            portLineRtt(&l, rtt + (stalled ? stallMs : 0));
        }
        if (now % 50 == 0) {
            if (portLineMay(&l, now)) {
                portLineSent(&l, 1, (uint32_t)now, now);
                way[w].at = now + (unsigned)rtt / 2;
                way[w++].ms = (uint32_t)now;
                *slowest = lastLet != 0 && (int)now - lastLet > *slowest ? (int)now - lastLet : *slowest;
                lastLet = (int)now;
            } else {
                *held += 1;
            }
        }
        if (!stalled) {
            for (i = 0; i < w && way[i].at <= now; i++) {
                have = way[i].ms;
            }
            memmove(way, way + i, sizeof(way[0]) * (size_t)(w - i));
            w -= i;
        }
        *mostWait = w > *mostWait ? w : *mostWait;
        if (have != there && now >= ackAt + (unsigned)ride) {
            there = have;
            ackAt = now;
            back[b].at = now + (unsigned)rtt / 2;
            back[b++].ms = have;
        }
        for (i = 0; i < b && back[i].at <= now; i++) {
            portLineSeen(&l, 1, back[i].ms, now);
        }
        memmove(back, back + i, sizeof(back[0]) * (size_t)(b - i));
        b -= i;
    }
}

/* ---- presses ---- */

typedef struct Rec {
    uint16_t button;
    uint8_t rest[10];
    uint32_t ext;
} Rec;
typedef struct Pad {
    uint32_t frame;
    uint8_t n, sub, pad[2];
    Rec rec[8];
} Pad;
_Static_assert(sizeof(Pad) == PORT_LINE_PAD_LEN, "PadMsg");

#define WAY 20000
static struct {
    unsigned long long due;
    uint8_t m[PORT_LINE_PAD_LEN];
    size_t n;
    unsigned long long sent;
} sWay[WAY];
static int sWayN;
static PortNetLine sUp, sDown;
static unsigned long long sNow, sStreamLast;
static int sUdp;
static unsigned long long sBytes;

static void lineOut(void* user, const uint8_t* m, size_t n) {
    unsigned long long due[2] = {0, 0};
    int k, c;
    (void)user;
    sBytes += n;
    if (sUdp) {
        k = portNetLinePacket(&sUp, sNow, n, due);
    } else {
        /* (a stream: in order, a lost piece and a stall hold what is behind them) */
        const PortNetLine was = sUp;
        PortNetLine l = sUp;
        l.loss = 0;
        l.stalls = 0;
        l.everyS = 0;
        k = portNetLinePacket(&l, sNow, n, due);
        l.loss = was.loss;
        l.stalls = was.stalls;
        l.everyS = was.everyS;
        sUp = l;
        due[0] += rnd(1000) < (unsigned)(sUp.loss * 10) ? 255 : 0;
        while (portNetLineStall(&sUp, due[0]) > due[0]) {
            due[0] = portNetLineStall(&sUp, due[0]);
        }
        due[0] = due[0] > sStreamLast ? due[0] : sStreamLast;
        sStreamLast = due[0];
    }
    for (c = 0; c < k && sWayN < WAY; c++) {
        sWay[sWayN].due = due[c];
        sWay[sWayN].sent = sNow;
        sWay[sWayN].n = n;
        memcpy(sWay[sWayN++].m, m, n);
    }
}

/* the host's queue: gotPad's rule */
static struct {
    uint32_t frame;
    int have, down, got;
} sHost;
static void hostPad(void* user, const uint8_t* p, size_t n) {
    Pad m;
    int k;
    (void)user;
    CHECK(n == sizeof(m));
    memcpy(&m, p, sizeof(m));
    for (k = sHost.have ? 7 : 0; k >= 0; k--) {
        const uint32_t f = m.frame - (uint32_t)k;
        if (!sHost.have || (int32_t)(f - sHost.frame) > 0) {
            const int d = m.rec[k].button != 0;
            sHost.got += d && !sHost.down;
            sHost.down = d;
            sHost.frame = f;
            sHost.have = 1;
        }
    }
}

/* a player presses `presses` times over that line; the host's side is gotPad's rule (statesync_coop_pc.inc): the presses
   lost. How: 0 as before 0.7.1 (each message once), 1 these rules */
/* the UDP way is ended by the host each 20 s: what arrives from then on is lost, this side knows a quarter second later
   and goes on by the stream (statesync_line_pc.inc lineFell), 5 s after by UDP again */
static int sEnds;
/* each game stands still so long now and then (a busy PC), the two at different moments: nothing sent, nothing taken */
static int sStands;
static int stands(int host) {
    return sStands > 0 && (sNow + (host ? 1700 : 0)) % 3100 < (unsigned long long)sStands;
}

static int pressRun(const char* line, int udp, int presses, int how, int* kbPerS) {
    static PortLinePads w;
    static PortLinePadIn in;
    static PortLineLag lag;
    Rec hist[8], sentRec;
    uint32_t frame = 1000;
    unsigned long long peerHeard = 0, peerRead = 0 /* (when it came, and when the host read it) */, there = 0, probeAt = 0, ackAt = 0, streamHeard = 0, sameAt = 0, end = 0;
    int down = 0, left = 60 /* (the host has heard this game before its player presses) */, made = 0, i, any = 0, frames = 0;
    char spec[128], *t;
    memset(&w, 0, sizeof(w));
    memset(&in, 0, sizeof(in));
    memset(&sHost, 0, sizeof(sHost));
    portLineLagReset(&lag);
    memset(hist, 0, sizeof(hist));
    memset(&sentRec, 0, sizeof(sentRec));
    memset(&sUp, 0, sizeof(sUp));
    snprintf(spec, sizeof(spec), "%s", line);
    for (t = strtok(spec, ","); t != NULL; t = strtok(NULL, ",")) {
        CHECK(portNetLineRule(&sUp, t));
    }
    sDown = sUp;
    sDown.rng ^= 0x1234567;
    sUp.start = sDown.start = 1;
    sUdp = udp;
    sWayN = 0;
    sStreamLast = 0;
    sBytes = 0;
    for (sNow = 1; end == 0 || sNow < end; sNow++) {
        if (made >= presses && !down && end == 0) {
            end = sNow + 6000;
        }
        if (sEnds && sNow % 20000 >= 14750 && sNow % 20000 < 15000) {
            for (i = 0; i < sWayN; i++) {
                if (sWay[i].due <= sNow) {
                    memmove(sWay + i, sWay + i + 1, sizeof(sWay[0]) * (size_t)(sWayN - i - 1));
                    sWayN--;
                    i--;
                }
            }
        }
        if (sEnds && sNow % 20000 == 15000) {
            udp = sUdp = 0;
            sWayN = 0;
            sStreamLast = sNow;
            portLineLagReset(&lag);
            portLinePadsAgain(&w, (there > sNow - 4000 ? there : sNow - 4000) - 1000);
        } else if (sEnds && sNow % 20000 == 0) {
            udp = sUdp = 1;
            there = sNow;
        }
        if (sNow % 17 == 0 && !stands(0)) {
            frames++;
            frame++;
            memmove(hist + 1, hist, sizeof(hist[0]) * 7);
            if (left-- <= 0 && end == 0) {
                down = !down;
                made += down;
                left = down ? 1 + (int)rnd(6) : 1 + (int)rnd(rnd(4) ? 8 : 60);
            }
            hist[0].button = down ? 0x100 : 0;
            hist[0].ext = 0;
            if (memcmp(&hist[0], &sentRec, sizeof(Rec)) != 0 || sNow - sameAt > 250) {
                Pad m;
                memset(&m, 0, sizeof(m));
                m.frame = frame;
                m.n = 8;
                memcpy(m.rec, hist, sizeof(hist));
                sentRec = hist[0];
                sameAt = sNow;
                if (how == 0) {
                    lineOut(NULL, (const uint8_t*)&m, sizeof(m));
                } else {
                    CHECK(portLinePadsTake(&w, (const uint8_t*)&m, sizeof(m), 1, sNow));
                }
            }
            if (how != 0) {
                PortLineWay way;
                memset(&way, 0, sizeof(way));
                way.udp = udp;
                way.there = udp ? there : lag.there;
                way.quiet = udp && sNow > there + 170 + 400;
                way.may = portLineMay(&lag, sNow);
                i = (int)sBytes;
                portLinePadsRun(&w, &way, sNow, lineOut, NULL);
                if (!udp && (int)sBytes != i) {
                    portLineSent(&lag, 0, 0, sNow);
                }
            }
        }
        if (sNow % 17 == 0 && !stands(1)) {
            for (i = 0; i < sWayN; i++) {
                /* (the queue in order of arrival) */
                int k, at = -1;
                for (k = 0; k < sWayN; k++) {
                    if (sWay[k].due <= sNow && (at < 0 || sWay[k].due < sWay[at].due)) {
                        at = k;
                    }
                }
                if (at < 0) {
                    break;
                }
                {
                    peerHeard = sWay[at].due > peerHeard ? sWay[at].due : peerHeard;
                    peerRead = sNow;
                    streamHeard = sWay[at].sent > streamHeard ? sWay[at].sent : streamHeard;
                    if (how == 0) {
                        hostPad(NULL, sWay[at].m, sWay[at].n);
                    } else {
                        portLinePadIn(&in, sWay[at].m, sWay[at].n, sNow, hostPad, NULL);
                    }
                }
                memmove(sWay + at, sWay + at + 1, sizeof(sWay[0]) * (size_t)(sWayN - at - 1));
                sWayN--;
                any = 1;
                i = -1;
            }
            portLinePadInRun(&in, sNow, peerRead, hostPad, NULL);
        }
        if (how != 0 && sNow >= probeAt + 150) {
            /* the probes both ways: when this side was last heard there, as it knows it now */
            unsigned long long due[2];
            probeAt = sNow;
            if (udp && !stands(0)) {
                const int ended = sEnds && sNow % 20000 >= 14750 && sNow % 20000 < 15000; /* (the host hears nothing) */
                if (portNetLinePacket(&sUp, sNow, 40, due) > 0 && !ended) {
                    peerHeard = sNow; /* (heard about now, near enough) */
                    peerRead = stands(1) ? peerRead : sNow;
                }
                if (portNetLinePacket(&sDown, sNow, 40, due) > 0 && peerHeard > 170) {
                    there = peerHeard - 170 > there ? peerHeard - 170 : there;
                }
            }
        }
        if (how != 0 && !udp && streamHeard > ackAt) {
            ackAt = streamHeard;
            portLineThere(&lag, streamHeard, sNow);
        }
    }
    CHECK(any && (how == 0 || (w.thrown == 0 && in.missing == 0 && in.changes >= 2 * (unsigned)presses - 1)));
    *kbPerS = (int)(sBytes / (unsigned long long)frames * 59 / 1000);
    portLinePadsDrop(&w);
    return made - sHost.got;
}

static void testPads(void) {
    static const struct {
        const char* line;
        int udp;
    } k[] = {{"line:good,seed:1", 1},
             {"line:far,seed:2", 1},
             {"line:stall,seed:3", 1},
             {"line:far,burst:3000/300/100,seed:4", 1},
             {"line:far,stall_every:9+4,seed:5", 1},
             {"line:far,loss:15,seed:6", 1},
             {"line:far,seed:7", 0},
             {"line:stall,seed:8", 0},
             {"line:far,stall_every:9+4,seed:9", 0}};
    size_t i;
    for (i = 0; i < sizeof(k) / sizeof(k[0]); i++) {
        int kb, kbOld;
        const int was = pressRun(k[i].line, k[i].udp, 10000, 0, &kbOld), lost = pressRun(k[i].line, k[i].udp, 10000, 1, &kb);
        printf("  10000 presses, %s, %s: %d lost (before: %d), %d KB/s of controller (before: %d)\n", k[i].line,
               k[i].udp ? "UDP" : "stream", lost, was, kb, kbOld);
        CHECK(lost == 0);
    }
    {
        int kb, lost;
        sEnds = 1;
        lost = pressRun("line:far,seed:11", 1, 10000, 1, &kb);
        sEnds = 0;
        printf("  10000 presses, line:far, a UDP way the host ends every 20 s: %d lost\n", lost);
        CHECK(lost == 0);
        for (sStands = 150; sStands <= 600; sStands += 150) {
            for (sEnds = 0; sEnds < 2; sEnds++) {
                for (i = 0; i < 4; i++) {
                    static const char* const kLines[] = {"line:far,seed:12", "line:far,stall_every:20+2,seed:7",
                                                         "line:far,stall_every:20+2,seed:21", "line:good,seed:5"};
                    const char* line = kLines[i];
                    lost = pressRun(line, 1, 10000, 1, &kb);
                    printf("  10000 presses, %s, each game standing %d ms every 3 s%s: %d lost\n", line, sStands,
                           sEnds ? ", the way ended every 20 s" : "", lost);
                    CHECK(lost == 0);
                }
            }
        }
        sStands = sEnds = 0;
    }
}

/* ---- sent again ---- */

static void testAgain(void) {
    PortLineBrake b;
    unsigned long long now;
    size_t bytes = 0, gone[20];
    int i, r;
    CHECK(portLineAgainMs(20, 0) == 80 && portLineAgainMs(90, 0) == 90 && portLineAgainMs(90, 3) == 720 &&
          portLineAgainMs(300, 5) == 2000 && portLineAgainMs(80, 1000) == 2000);
    memset(&b, 0, sizeof(b));
    memset(gone, 0, sizeof(gone));
    for (now = 1; now <= 3000; now++) {
        for (i = 0; i < 30; i++) {
            if (portLineBrake(&b, now, 150, 1100)) {
                gone[(now - 1) / 150] += 1100;
            }
        }
    }
    for (r = 0; r < 20; r++) {
        bytes = gone[r] > bytes ? gone[r] : bytes;
        CHECK(gone[r] > 10000);
    }
    CHECK(bytes <= PORT_LINE_AGAIN_MOST && b.most <= PORT_LINE_AGAIN_MOST);
    memset(&b, 0, sizeof(b));
    CHECK(portLineBrake(&b, 5, 100, 30000) && !portLineBrake(&b, 6, 100, 1) && portLineBrake(&b, 105, 100, 1));
}

/* a round trip each 150 ms: base, +-jitter, `more` on top in the middle twenty seconds: how long it was slow then, and
   the rest of the time */
static void testFull(int base, int jitter, int more, int loss, int* in, int* out) {
    PortLineFull f;
    int t;
    portLineFullReset(&f);
    *in = *out = 0;
    for (t = 0; t < 60000; t += 150) {
        const int on = t >= 20000 && t < 40000;
        const int j = jitter > 0 ? (int)rnd((unsigned)(2 * jitter + 1)) - jitter : 0;
        portLineFullRtt(&f, base + j + (on ? more : 0), loss, 1000ull + (unsigned long long)t);
        *(t >= 20000 && t < 46000 ? in : out) += f.full * 150;
    }
}

/* the tests' bad line ($TTYD_NET_FAULTS), when writing a message closes the line or sends more: nothing is freed twice,
 * what was held at the closing never goes, what is sent after it does (--sanitize sees the memory) */
static char sWrote[32];
static int faultsWrite(const void* data, size_t len) {
    const char c = *(const char*)data;
    size_t n = strlen(sWrote);
    if (n + 1 < sizeof(sWrote)) {
        sWrote[n] = c;
        sWrote[n + 1] = 0;
    }
    if (c == 'b') {
        portNetFaultsSend("x", 1, 0, 1000, faultsWrite); /* a pass inside the pass */
    } else if (c == 'c') {
        portNetFaultsReset();
        portNetFaultsReset();
        portNetFaultsSend("n", 1, 0, 1000, faultsWrite);
    }
    return *((const char*)data + len - 1) == c; /* (the message being written is still there) */
}

static void testFaultsReset(void) {
    const char* m;
#ifdef _WIN32
    _putenv_s("TTYD_NET_FAULTS", "delay:10-10");
#else
    setenv("TTYD_NET_FAULTS", "delay:10-10", 1);
#endif
    for (m = "abcde"; *m != 0; m++) {
        CHECK(portNetFaultsSend(m, 1, 0, 100, faultsWrite));
    }
    CHECK(sWrote[0] == 0);
    CHECK(portNetFaultsPoll(200, faultsWrite));
    CHECK(strcmp(sWrote, "abc") == 0);
    CHECK(portNetFaultsPoll(2000, faultsWrite));
    CHECK(strcmp(sWrote, "abcn") == 0);
    portNetFaultsSend("d", 1, 0, 2000, faultsWrite);
    portNetFaultsReset(); /* outside a pass: gone at once */
    CHECK(portNetFaultsPoll(3000, faultsWrite));
    CHECK(strcmp(sWrote, "abcn") == 0);
}

int main(void) {
    int in, out;
    int wait, held, slowest, plain;
    testLine();
    testKeys();
    testHold();
    testStops();
    testLag(40, 50, 0, &wait, &held, &slowest);
    CHECK(held == 0);
    testLag(40, 340, 0, &wait, &held, &slowest);
    CHECK(held == 0);
    testLag(300, 340, 0, &wait, &held, &slowest);
    CHECK(held == 0);
    testLag(150, 50, 0, &plain, &held, &slowest);
    CHECK(held == 0);
    testLag(150, 50, 4000, &wait, &held, &slowest);
    printf("  a stream stalled 4 s: %d places waiting in it (before: %d)\n", wait, plain + 80);
    CHECK(wait <= 32 && held > 100 && slowest <= 250);
    testPads();
    testAgain();
    testFull(150, 20, 0, 0, &in, &out);
    CHECK(in == 0 && out == 0);
    testFull(150, 20, 0, 35, &in, &out); /* (lost packets alone: never) */
    CHECK(in == 0 && out == 0);
    testFull(150, 20, 150, 0, &in, &out);
    CHECK(in > 15000 && out == 0);
    testFull(60, 10, 60, 0, &in, &out);
    CHECK(in == 0 && out == 0);
    testFull(60, 10, 60, 12, &in, &out);
    CHECK(in > 15000 && out == 0);
    testFaultsReset();
    printf(sFailed ? "online_line_test: %d FAILED\n" : "online_line_test: ok\n", sFailed);
    return sFailed != 0;
}
