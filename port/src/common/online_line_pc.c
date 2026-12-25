/* The rules of online play's line (port/include/port/online_line.h). No game, no socket. */
#include "port/online_line.h"
#include "port/online_wire.h"

#include <stdlib.h>
#include <string.h>

static uint32_t get32(const uint8_t* p) {
    uint32_t v;
    memcpy(&v, p, 4);
    return v;
}

/* ---- which news replaces which ---- */

#define FIRST_TYPE 10 /* SS_MSG_PLAYER */
#define TYPES 16
#define SUBS 8
#define LIST_HEAD 20 /* statesync_room_pc.c's ListHead (its count last), NpcSync, MobjSync */
#define LIST_NPC 116
#define LIST_MOBJ 36
#define OTHER_KEYS (1 + (SS_PLAYERS + 1) * TYPES * SUBS)
_Static_assert(OTHER_KEYS + 256 == PORT_LINE_KEYS, "a key each");
_Static_assert(SS_LIST_PARTS <= SUBS, "a key a part");

/* where a list's ListTail is, 0 it has none */
static size_t tailAt(const uint8_t* p, size_t n, size_t entry) {
    size_t at;
    if (n < LIST_HEAD || (at = get32(p + LIST_HEAD - 4)) > n / entry) {
        return 0;
    }
    at = LIST_HEAD + at * entry;
    return n >= at + sizeof(ListTail) ? at : 0;
}

/* a message passed on, as the one inside it: its player, else 0 */
static unsigned inside(int* type, const uint8_t** p, size_t* n) {
    const uint8_t* m = *p;
    unsigned origin;
    if (*type != SS_MSG_FWD || *n < 2 || m[0] < 1 || m[0] > SS_PLAYERS || m[1] < FIRST_TYPE ||
        m[1] >= FIRST_TYPE + TYPES || m[1] == SS_MSG_FWD) {
        return 0;
    }
    origin = m[0];
    *type = m[1];
    *p += 2;
    *n -= 2;
    return origin;
}

unsigned portLineKey(int type, const uint8_t* p, size_t n) {
    unsigned origin, sub = 0;
    if (type == SS_MSG_REL || type == SS_MSG_ACK || type == SS_MSG_HELLO || type == SS_MSG_PING) {
        return 0;
    }
    origin = inside(&type, &p, &n);
    if (type < FIRST_TYPE || type >= FIRST_TYPE + TYPES) {
        return OTHER_KEYS + (unsigned)(type & 255);
    }
    if (type == SS_MSG_PAD && n >= 6) {
        sub = p[5];
    } else if (type == SS_MSG_PLACE && n >= 9) {
        sub = p[8]; /* (PlaceHead.of) */
    } else if (type == SS_MSG_NPCS || type == SS_MSG_MOBJS) {
        const size_t at = tailAt(p, n, type == SS_MSG_NPCS ? LIST_NPC : LIST_MOBJ);
        sub = at != 0 ? p[at + offsetof(ListTail, part)] : 0;
    }
    return 1 + (origin * TYPES + (unsigned)(type - FIRST_TYPE)) * SUBS + (sub & (SUBS - 1));
}

int portLineNumbered(int type, const uint8_t* p, size_t n) {
    inside(&type, &p, &n);
    return type == SS_MSG_NPCS && tailAt(p, n, LIST_NPC) != 0;
}

int portLineLate(uint64_t* newest, unsigned key, uint64_t count) {
    if (key == 0 || key >= PORT_LINE_KEYS) {
        return 0;
    }
    if (count < newest[key]) {
        return 1;
    }
    newest[key] = count;
    return 0;
}

/* ---- who stands ---- */

int portLineStops(int type, const uint8_t* p, size_t n) {
    uint8_t s[5];
    int count = 0, all = 1, fresh = 0, i;
    inside(&type, &p, &n);
    if (type == SS_MSG_PLAYER && n >= PLAYER_STANDS_HELPER + 2) {
        s[count++] = p[PLAYER_STANDS];
        if (p[PLAYER_HAS_PARTNER]) {
            s[count++] = p[PLAYER_STANDS + 1];
        }
        if (p[PLAYER_STANDS - 1]) {
            s[count++] = p[PLAYER_STANDS + 2];
        }
        for (i = 0; i < 2; i++) {
            if (p[PLAYER_HAS_HELPER + i]) {
                s[count++] = p[PLAYER_STANDS_HELPER + i];
            }
        }
    } else if (type == SS_MSG_OWN && n > OWN_STANDS) {
        s[count++] = p[OWN_STANDS];
    } else if (type == SS_MSG_PLACE) {
        for (i = 0; i < 5 && (size_t)(i + 1) * PLACE_BODY + sizeof(PlaceHead) <= n; i++) {
            s[count++] = p[sizeof(PlaceHead) + (size_t)(i + 1) * PLACE_BODY - 1];
        }
    }
    for (i = 0; i < count; i++) {
        const int at = s[i] & 15, turn = s[i] >> 4;
        all &= portLineStood(s[i]);
        /* (a turn only of one who stands there: a shaking stick or a gentle curve ends one every few frames of a walk) */
        fresh |= at >= 1 && (at <= PORT_LINE_STOPPED || (turn >= 1 && turn <= PORT_LINE_STOPPED));
    }
    return count > 0 && (all || fresh);
}

/* a place or an own character */
static int twoDeep(unsigned key) {
    const unsigned type = key == 0 || key >= OTHER_KEYS ? 0 : (key - 1) / SUBS % TYPES + FIRST_TYPE;
    return type == SS_MSG_PLAYER || type == SS_MSG_OWN;
}

/* ---- what waits ---- */

int portLineHoldPut(PortLineHold* w, unsigned key, const void* msg, size_t len, unsigned long long now) {
    int i, same = 0, at = -1, oldest = 0;
    for (i = 0; i < w->n; i++) {
        if (w->h[i].order < w->h[oldest].order) {
            oldest = i;
        }
        if (w->h[i].key == key) {
            same++;
            if (at < 0 || w->h[i].order < w->h[at].order) {
                at = i;
            }
        }
    }
    if (same < (twoDeep(key) ? 2 : 1)) {
        at = w->n < PORT_LINE_HELD ? w->n : oldest; /* (never so many kinds from one game: the longest waiting one goes) */
    }
    if (w->h[at].cap < len) {
        uint8_t* grown = (uint8_t*)realloc(w->h[at].data, len);
        if (grown == NULL) {
            return 0;
        }
        w->h[at].data = grown;
        w->h[at].cap = len;
    }
    if (at == w->n) {
        w->n++;
    } else {
        w->replaced++;
    }
    memcpy(w->h[at].data, msg, len);
    w->h[at].len = len;
    w->h[at].key = key;
    w->h[at].order = ++w->order;
    w->h[at].at = now;
    return 1;
}

int portLineHoldTake(PortLineHold* w, const uint8_t** msg, size_t* len, unsigned long long now) {
    PortLineHeld first;
    int i, at = 0;
    if (w->n == 0) {
        return 0;
    }
    for (i = 1; i < w->n; i++) {
        if (w->h[i].order < w->h[at].order) {
            at = i;
        }
    }
    /* (its memory stays, behind those that still wait) */
    first = w->h[at];
    w->h[at] = w->h[--w->n];
    w->h[w->n] = first;
    if (now > first.at + PORT_LINE_HELD_MS) {
        return portLineHoldTake(w, msg, len, now);
    }
    *msg = first.data;
    *len = first.len;
    return 1;
}

void portLineHoldDrop(PortLineHold* w, int release) {
    int i;
    w->n = 0;
    if (release) {
        for (i = 0; i < PORT_LINE_HELD; i++) {
            free(w->h[i].data);
        }
        memset(w->h, 0, sizeof(w->h));
    }
}

/* ---- is it moving ---- */

void portLineLagReset(PortLineLag* l) {
    memset(l, 0, sizeof(*l));
}

void portLineSent(PortLineLag* l, int of, uint32_t ms, unsigned long long now) {
    if (l->sends == PORT_LINE_SENDS) {
        /* (many: the oldest and the newest matter; every other between them goes) */
        int i, k = 1;
        for (i = 1; i < l->sends; i += 2) {
            l->send[k++] = l->send[i];
        }
        l->sends = k;
    }
    if (l->sends == 0 || l->send[l->sends - 1] != now) {
        l->send[l->sends++] = now;
    }
    l->letAt = now;
    if (of > 0) {
        l->place[l->placeAt].of = of;
        l->place[l->placeAt].ms = ms;
        l->place[l->placeAt].at = now;
        l->placeAt = (l->placeAt + 1) % PORT_LINE_PLACES;
    }
}

void portLineThere(PortLineLag* l, unsigned long long sentAt, unsigned long long now) {
    int i = 0, k;
    if (sentAt <= l->there || sentAt > now) {
        return;
    }
    l->there = sentAt;
    if (l->sends > 0 && l->send[0] <= sentAt) {
        /* (how long the oldest of them wasn't known to be there) */
        l->wait[l->waits++ & 3] = now - l->send[0] < 60000 ? (int)(now - l->send[0]) : 60000;
    }
    while (i < l->sends && l->send[i] <= sentAt) {
        i++;
    }
    for (k = i; k < l->sends; k++) {
        l->send[k - i] = l->send[k];
    }
    l->sends -= i;
}

void portLineSeen(PortLineLag* l, int of, uint32_t ms, unsigned long long now) {
    unsigned long long at = 0;
    int i;
    for (i = 0; i < PORT_LINE_PLACES; i++) {
        if (l->place[i].of == of && l->place[i].ms == ms && l->place[i].at > at) {
            at = l->place[i].at;
        }
    }
    portLineThere(l, at, now);
}

void portLineRtt(PortLineLag* l, int rttMs) {
    if (rttMs >= 0) {
        l->rtt[l->rtts++ & 3] = rttMs < 2000 ? rttMs : 2000;
    }
}

int portLineMoves(const PortLineLag* l, unsigned long long now) {
    int i, rtt = l->rtts > 0 ? l->rtt[0] : 300, usual = 0, most;
    for (i = 1; i < l->rtts && i < 4; i++) {
        rtt = l->rtt[i] < rtt ? l->rtt[i] : rtt; /* (the least of the last few: one measured in a stall is the stall's) */
    }
    for (i = 0; i < l->waits && i < 4; i++) {
        usual = l->wait[i] > usual ? l->wait[i] : usual;
    }
    if (l->waits < 4 || usual > rtt + PORT_LINE_RIDE_MS) {
        usual = rtt + PORT_LINE_RIDE_MS; /* (not known yet; or a stall's, which is nothing usual) */
    }
    most = (usual > 2 * rtt ? usual : 2 * rtt) + PORT_LINE_SLACK_MS;
    return l->sends == 0 || now < l->send[0] + (unsigned long long)most;
}

int portLineLeast(const PortLineLag* l, unsigned long long now) {
    return now >= l->letAt + PORT_LINE_LEAST_MS || now < l->letAt + PORT_LINE_MOMENT_MS;
}

int portLineMay(const PortLineLag* l, unsigned long long now) {
    return portLineMoves(l, now) || portLineLeast(l, now);
}

/* ---- a controller's presses ---- */

#define PAD_GOES 2        /* by UDP a press goes again so often by itself */
#define PAD_GOES_BACK 4   /* ... after an outage, whose last moments take some of them */
#define PAD_GOES_MS 50    /* ... this far apart */
#define PAD_QUIET_MS 100  /* nothing comes through: all of them this often, so that the first to arrive are in order */
#define PAD_BEFORE_MS 100 /* what went so long before the last thing known to have come may be lost with the rest */
#define PAD_OLD_MS 10000

/* the buttons of two frames: PadRec's button, the analog A's mark, the port's own */
static int padSame(const uint8_t* a, const uint8_t* b) {
    return memcmp(a, b, 2) == 0 && a[8] == b[8] && memcmp(a + 12, b + 12, 4) == 0;
}

static const uint8_t* padRec(const uint8_t* m, int i) {
    return m + 8 + i * 16;
}

int portLinePadsTake(PortLinePads* w, const uint8_t* m, size_t n, int says, unsigned long long now) {
    PortLinePad e;
    uint32_t frame;
    int32_t fresh;
    int i, changed = 0;
    uint16_t count;
    if (n != PORT_LINE_PAD_LEN || m[4] != PORT_LINE_PAD_REC) {
        return 0;
    }
    if (w->q == NULL && (w->q = (PortLinePad*)malloc(sizeof(PortLinePad) * PORT_LINE_PADS)) == NULL) {
        return 0;
    }
    frame = get32(m);
    memset(&e, 0, sizeof(e));
    memcpy(e.m, m, n);
    e.frame = e.first = frame;
    e.born = e.made = now;
    fresh = w->have ? (int32_t)(frame - w->last.frame) : 0;
    if (!w->have || fresh < 0 || fresh > 1000000) {
        changed = 1; /* (the first, or a count begun again) */
        w->n = 0;
        w->changes = 0;
    } else {
        /* (frames left out between two messages were the same as the last one sent: sendPad) */
        for (i = (fresh < PORT_LINE_PAD_REC ? (int)fresh : PORT_LINE_PAD_REC) - 1; i >= 0; i--) {
            const uint8_t* before = i + 1 < PORT_LINE_PAD_REC && i + 1 < fresh ? padRec(m, i + 1) : padRec(w->last.m, 0);
            if (!padSame(padRec(m, i), before)) {
                e.first = changed ? e.first : frame - (uint32_t)i;
                changed = 1;
                w->changes++;
            }
        }
    }
    if (says) {
        count = (uint16_t)(w->changes % 65535 + 1); /* (never 0: not said) */
        memcpy(e.m + 6, &count, 2);
    }
    w->last = e;
    w->have = 1;
    if (!changed) {
        return 1;
    }
    while (w->n > 0 && frame - w->q[w->n - 1].first < PORT_LINE_PAD_REC) {
        e.first = w->q[w->n - 1].first; /* (held whole in this one) */
        e.born = w->q[w->n - 1].born;
        w->n--;
    }
    if (w->n == PORT_LINE_PADS) {
        memmove(w->q, w->q + 1, sizeof(w->q[0]) * (PORT_LINE_PADS - 1));
        w->n--;
        w->thrown++;
    }
    w->q[w->n++] = e;
    return 1;
}

static void padGo(PortLinePad* e, unsigned long long now, PortLinePadOut out, void* user) {
    e->at = now;
    out(user, e->m, sizeof(e->m));
}

/* by UDP: not surely there yet */
static int padUnsure(const PortLinePad* e, const PortLineWay* way) {
    return e->left > 0 || way->there < e->made + PAD_BEFORE_MS;
}

/* those that never went (again: and those that went since `from`: one made before it may have gone again into the
   outage alone, after a hitch), in order, then the newest message when it says more */
static void padsGo(PortLinePads* w, int again, unsigned long long from, int goes, unsigned long long now,
                   PortLinePadOut out, void* user) {
    int i;
    for (i = 0; i < w->n; i++) {
        PortLinePad* e = &w->q[i];
        if (e->at == 0 || (again && e->at >= from)) {
            e->left = goes;
            padGo(e, now, out, user);
        }
    }
    if (w->last.at == 0 || again) {
        if (w->n > 0 && w->q[w->n - 1].frame == w->last.frame) {
            w->last.at = now;
        } else {
            padGo(&w->last, now, out, user);
        }
    }
}

void portLinePadsRun(PortLinePads* w, const PortLineWay* way, unsigned long long now, PortLinePadOut out, void* user) {
    const int goes = way->udp ? PAD_GOES : 0;
    int i, k;
    if (!w->have) {
        return;
    }
    if (!way->udp) {
        w->quiet = 0;
        if (way->may) {
            padsGo(w, 0, 0, goes, now, out, user);
        }
    } else if (way->quiet) {
        if (!w->quiet) {
            w->quiet = 1;
            w->from = way->there > PAD_BEFORE_MS ? way->there - PAD_BEFORE_MS : 0;
            w->tryAt = 0;
        }
        if (now >= w->tryAt + PAD_QUIET_MS) {
            w->tryAt = now;
            padsGo(w, 1, w->from, goes, now, out, user);
        }
        return;
    } else if (w->quiet) {
        w->quiet = 0;
        padsGo(w, 1, w->from, PAD_GOES_BACK, now, out, user); /* (before anything newer) */
    } else {
        for (i = 0; i < w->n; i++) {
            PortLinePad* e = &w->q[i];
            if (e->at != 0 && padUnsure(e, way) && now >= e->at + PAD_GOES_MS) {
                e->left -= e->left > 0;
                padGo(e, now, out, user);
            }
        }
        padsGo(w, 0, 0, goes, now, out, user);
    }
    /* those that are there, or too old to matter to a line that is up */
    for (i = k = 0; i < w->n; i++) {
        const PortLinePad* e = &w->q[i];
        const int there = way->udp ? !padUnsure(e, way) && e->at + PAD_BEFORE_MS < way->there : e->at <= way->there;
        if (e->at == 0 || !(there || now > e->born + PAD_OLD_MS)) {
            if (k != i) {
                w->q[k] = w->q[i];
            }
            k++;
        }
    }
    w->n = k;
}

void portLinePadsAgain(PortLinePads* w, unsigned long long since) {
    int i;
    w->quiet = 0;
    for (i = 0; i < w->n; i++) {
        if (w->q[i].at >= since) {
            w->q[i].at = 0;
        }
    }
    w->last.at = 0;
}

void portLinePadsDrop(PortLinePads* w) {
    free(w->q);
    memset(w, 0, sizeof(*w));
}

static uint16_t padCount(const uint8_t* m) {
    uint16_t c;
    memcpy(&c, m + 6, 2);
    return c;
}

/* the button changes since the newest frame taken that aren't in this message; seen: those that are */
static int padMissing(const PortLinePadIn* w, const uint8_t* m, uint32_t frame, int* inIt) {
    const uint32_t fresh = frame - w->frame;
    const int said = (padCount(m) + 65535 - w->count) % 65535;
    int i, seen = 0;
    for (i = (fresh < PORT_LINE_PAD_REC ? (int)fresh : PORT_LINE_PAD_REC) - 1; i >= 0; i--) {
        const uint8_t* before =
            i + 1 < PORT_LINE_PAD_REC && (uint32_t)(i + 1) < fresh ? padRec(m, i + 1) : w->rec;
        seen += !padSame(padRec(m, i), before);
    }
    *inIt = seen;
    return said - seen;
}

static void padTaken(PortLinePadIn* w, const uint8_t* m, uint32_t frame, PortLinePadOut out, void* user) {
    uint8_t copy[PORT_LINE_PAD_LEN];
    memcpy(copy, m, sizeof(copy)); /* (m may be one of those waiting) */
    w->have = 1;
    w->frame = frame;
    w->count = padCount(m);
    memcpy(w->rec, padRec(m, 0), sizeof(w->rec));
    out(user, copy, sizeof(copy));
}

/* those whose time it is, in their order */
static void padInGo(PortLinePadIn* w, unsigned long long now, PortLinePadOut out, void* user) {
    while (w->n > 0) {
        const uint32_t frame = w->q[0].frame;
        uint8_t m[PORT_LINE_PAD_LEN];
        if ((int32_t)(frame - w->frame) > 0) {
            int inIt;
            const int missing = padMissing(w, w->q[0].m, frame, &inIt);
            if (missing != 0 && w->q[0].waited < PORT_LINE_PAD_WAIT_MS &&
                now < w->q[0].at + PORT_LINE_PAD_MOST_MS) {
                return;
            }
            w->givenUp += missing != 0;
            w->missing += missing > 0 ? (unsigned)missing : 0;
            w->changes += (unsigned)inIt;
        }
        memcpy(m, w->q[0].m, sizeof(m));
        memmove(w->q, w->q + 1, sizeof(w->q[0]) * (size_t)--w->n);
        if ((int32_t)(frame - w->frame) > 0) {
            padTaken(w, m, frame, out, user);
        }
    }
}

/* A press sent again can't come while the line brings nothing or one of the two games stands still, and 400 ms by the
   clock went by in a busy PC's hitch: 40 of 20000 button changes were given up that way. */
void portLinePadInRun(PortLinePadIn* w, unsigned long long now, unsigned long long heard, PortLinePadOut out, void* user) {
    const unsigned long long took = now - w->ran;
    const unsigned step = took < PORT_LINE_PAD_STEP_MS ? (unsigned)took : PORT_LINE_PAD_STEP_MS;
    int i;
    w->ran = now;
    for (i = 0; i < w->n && now < heard + PORT_LINE_PAD_HEARD_MS; i++) {
        w->q[i].waited += step;
    }
    padInGo(w, now, out, user);
}

void portLinePadIn(PortLinePadIn* w, const uint8_t* m, size_t n, unsigned long long now, PortLinePadOut out, void* user) {
    uint32_t frame;
    int32_t ahead;
    int i;
    if (n != PORT_LINE_PAD_LEN || padCount(m) == 0) {
        out(user, m, n); /* (as it is: an older game's) */
        return;
    }
    frame = get32(m);
    ahead = (int32_t)(frame - w->frame);
    if (!w->have || ahead > 1000 || ahead < -1000) {
        w->n = 0; /* (its first, or its game began again: gotPad's own rule) */
        padTaken(w, m, frame, out, user);
        return;
    }
    if (ahead <= 0) {
        return; /* (had) */
    }
    for (i = w->n; i > 0 && (int32_t)(w->q[i - 1].frame - frame) >= 0; i--) {
        if (w->q[i - 1].frame == frame) {
            return; /* (twice) */
        }
    }
    if (w->n == PORT_LINE_PAD_WAITS) {
        w->q[0].waited = PORT_LINE_PAD_WAIT_MS; /* (no room: the oldest goes on as it is) */
        padInGo(w, now, out, user);
        portLinePadIn(w, m, n, now, out, user);
        return;
    }
    memmove(w->q + i + 1, w->q + i, sizeof(w->q[0]) * (size_t)(w->n - i));
    memcpy(w->q[i].m, m, n);
    w->q[i].frame = frame;
    w->q[i].at = now;
    w->q[i].waited = 0;
    w->n++;
    padInGo(w, now, out, user);
    w->waited += w->n > 0;
}

/* ---- a reliable message again ---- */

int portLineAgainMs(int rtoMs, int tries) {
    int ms = rtoMs < PORT_LINE_RTO_LEAST_MS ? PORT_LINE_RTO_LEAST_MS : rtoMs;
    while (tries-- > 0 && ms < PORT_LINE_RTO_MOST_MS) {
        ms *= 2;
    }
    return ms < PORT_LINE_RTO_MOST_MS ? ms : PORT_LINE_RTO_MOST_MS;
}

int portLineBrake(PortLineBrake* b, unsigned long long now, int rttMs, size_t len) {
    const unsigned long long round = rttMs > PORT_LINE_RTO_LEAST_MS ? (unsigned long long)rttMs : PORT_LINE_RTO_LEAST_MS;
    if (b->from == 0 || now >= b->from + round) {
        b->from = now;
        b->bytes = 0;
    }
    if (b->bytes > 0 && b->bytes + len > PORT_LINE_AGAIN_MOST) {
        return 0; /* (one longer than that goes alone) */
    }
    b->bytes += len;
    if (b->bytes > b->most) {
        b->most = b->bytes;
    }
    return 1;
}

/* ---- a way that fills up ---- */

#define FULL_HALF_MS 30000ull

void portLineFullReset(PortLineFull* f) {
    memset(f, 0, sizeof(*f));
}

void portLineFullRtt(PortLineFull* f, int rttMs, int lossPct, unsigned long long now) {
    int best, turn;
    f->rtt = f->half == 0 ? rttMs : 0.875 * f->rtt + 0.125 * rttMs;
    if (f->half == 0) {
        f->best[0] = f->best[1] = rttMs;
        f->half = now;
    } else if (now >= f->half + FULL_HALF_MS) {
        f->best[1] = f->best[0];
        f->best[0] = rttMs;
        f->half = now;
    }
    f->best[0] = rttMs < f->best[0] ? rttMs : f->best[0];
    best = f->best[0] < f->best[1] ? f->best[0] : f->best[1];
    turn = f->full ? f->rtt < best + 40 : f->rtt > best + (lossPct >= 8 ? 40 : 80);
    if (!turn) {
        f->since = 0;
    } else if (f->since == 0) {
        f->since = now;
    } else if (now >= f->since + (f->full ? 2000u : 1000u)) {
        f->full = !f->full;
        f->since = 0;
    }
}
