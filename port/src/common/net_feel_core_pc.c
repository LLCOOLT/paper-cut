/* The online recorder's core (port/include/port/net_feel_core.h): counts, and the lines they become.
 *
 * The file: text lines, one letter then whole numbers, t the ms since the start (tools/port/net_feel.py reads it):
 *   PCFEEL 1
 *   H build self host clock cap         clock: this game's clock (32 bits) at t 0
 *   L t who route ms rttN rttMean rttMax heard base clocked diffMin jitter*10 spread gapMax got lost
 *     lostInStall reordered again      base, diffMin: this clock less theirs; clocked 0: no place came, no diffMin
 *   D t who base b:n ... | b:n ...      drawn frames by lateness past base, (b - 64) * 4 ms; after the bar, in a stall
 *   N t who base b:n ... | b:n ...      the same of the room's NPCs, which who's game runs
 *                                       (both right after who's L, by whose route they came)
 *   C t id ms asked walk still corr pops [msS walkS stillS corrS popsS corrMax popMax]    (S: in a stall)
 *                                       ms: watched so long; asked: newer places held against where it is drawn
 *   U t who                             a stall seen (it began up to a second before)
 *   S t who began ms recovery corr pops a stall over: from when, how long, ms until play was as before (-1 not
 *                                       seen), the most corrections and pops any one character had in it
 *   O t units:n ...                     this game's own character moved by the host
 *   V t units:n ...                     ... and the longest step of it in one frame (an eased one is short)
 *   P t kind never msMax frames:n ...   press to seen
 *   G t good missed missedLong
 *   K t count who n
 *   I t hitches ms with fileMs          this device itself stood still (never counted against the line); with: how many
 *                                       of them had a file written on the game's own thread, the ms in those calls
 *   F t ms files fileMs                 ... for so long until t, long enough to be a stall to the others; files the
 *                                       game's own thread wrote meanwhile, the ms in those calls
 *   J t clock                           this device's clock jumped (it slept): the clock at t from here on
 *   B t who                             the other's did
 *   E t dropped lines                   the end, after so many lines (H the first); a file without it was cut off, and is good up to its last whole line
 */
#include "port/net_feel_core.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define LINE_MS 2000u
#define LINE_LONGEST 512u /* ... times this, as the file fills */
#define SLOW_LINES 3u     /* the characters' lines come this many times less often */
#define SEND_MS 10000u
#define STALL_MS 750u   /* silence past what was announced */
#define QUIET_MAX 5000u /* no announcement is believed past this */
#define RECOVER_MAX 10000u
#define RECOVER_LATE 40.0f /* as before: drawn this close to the usual lateness */
#define RECOVER_LAG 250
#define HITCH_MS 250u /* this device stood still */
#define ASLEEP_MS 10000u
#define LOAD_MS 500u  /* ... for so long that the others may see a stall */
#define MOVED_MS 1500 /* the other's clock moved when its words say so this much for a second */
#define MOVED_FOR 1000u
#define MOVED_FOR_STALL 250u /* ... right after a stall: a phone was locked, and its clock stood */
#define MOVED_WORDS 3
#define NEW_WAY_MS 2000u /* another route: its soonest word is looked for this long */
#define NEW_WAY_MAX 5000
#define GAP_MAX 64u   /* more packets than this can't go in a moment on a line that isn't silent */
#define SAMPLE_MS 12u /* faster screens are judged at 60 a second or so, as portLookCheck does */
#define GONE_MS 250u  /* a character not drawn this long: its next place isn't judged */
#define POP_UNITS 30.0f
#define POP_MORE 12.0f /* ... for each frame longer than one: the fastest anyone runs */
#define CORRECT_UNITS 6.0f
#define CORRECT_MS 150u /* one correction is eased out over about this: more in it are the same one */
#define STILL_UNITS 0.1f
#define PRESS_MS 2000u
#define LINE_MAX_BYTES 7000u
#define END_BYTES 64u
#define CAP_DEFAULT (2u << 20)

/* ---- lines ---- */

static void handOn(PortNetFeel* f) {
    if (f->len > 0 && f->on) {
        if (f->write == NULL || !f->write(f->user, f->buf, f->len)) {
            f->on = 0;
        }
    }
    f->len = 0;
    f->sentAt = f->t;
}

static void put(PortNetFeel* f, const char* fmt, ...) {
    va_list ap;
    int n;
    if (f->lineBad) {
        return;
    }
    va_start(ap, fmt);
    n = vsnprintf(f->buf + f->line, sizeof(f->buf) - f->line, fmt, ap);
    va_end(ap);
    if (n < 0 || (size_t)n >= sizeof(f->buf) - f->line) {
        f->lineBad = 1;
        return;
    }
    f->line += (size_t)n;
}

static void lineBegin(PortNetFeel* f, char letter) {
    if (f->len + LINE_MAX_BYTES > sizeof(f->buf)) {
        handOn(f);
    }
    f->line = f->len;
    f->lineBad = 0;
    put(f, "%c %u", letter, f->t);
}

static void lineEnd(PortNetFeel* f, int last) {
    size_t n;
    put(f, "\n");
    n = f->line - f->len;
    if (f->lineBad || f->used + n + (last ? 0u : END_BYTES) > f->cap) {
        f->dropped++;
        return;
    }
    f->used += n;
    f->len = f->line;
    f->linesN++;
}

static void putHist16(PortNetFeel* f, uint16_t* h, int n) {
    int i;
    for (i = 0; i < n; i++) {
        if (h[i] != 0) {
            put(f, " %d:%u", i, (unsigned)h[i]);
            h[i] = 0;
        }
    }
}

static void putHist32(PortNetFeel* f, uint32_t* h, int n) {
    int i;
    for (i = 0; i < n; i++) {
        if (h[i] != 0) {
            put(f, " %d:%u", i, h[i]);
            h[i] = 0;
        }
    }
}

/* lateness counted from newBase or up to 3 ms beside it (a whole number of steps: nothing is rounded) */
static void rebase(PortNetFeelPeer* p, int32_t newBase) {
    const int by = (int)(((int64_t)p->base - newBase) / 4);
    int i, k, g;
    if (by == 0) {
        return;
    }
    for (k = 0; k < 2; k++) {
        PortNetFeelLates* d = &p->drawn[k];
        for (i = 0; i < d->waitingN; i++) {
            const int b = (int)d->waiting[i] + by;
            d->waiting[i] = (uint16_t)(b < 0 ? 0 : b >= PORT_FEEL_LATES ? PORT_FEEL_LATES - 1
                                                                        : b);
        }
        for (g = 0; g < 2; g++) {
            uint16_t to[PORT_FEEL_LATES] = {0};
            for (i = 0; i < PORT_FEEL_LATES; i++) {
                const int b = i + by < 0 ? 0 : i + by >= PORT_FEEL_LATES ? PORT_FEEL_LATES - 1
                                                                         : i + by;
                const unsigned n = (unsigned)to[b] + d->n[g][i];
                to[b] = (uint16_t)(n < 0xFFFF ? n : 0xFFFF);
            }
            memcpy(d->n[g], to, sizeof(to));
        }
    }
    p->usualLate += (float)(by * 4);
    p->late += by * 4;
    p->base -= by * 4;
}

/* room: with the N line (it can wait: it comes as seldom as the characters', but before its route or clock changes) */
static void peerLines(PortNetFeel* f, int who, int room) {
    PortNetFeelPeer* p = &f->peer[who - 1];
    const uint32_t ms = f->t - p->since;
    int i, k;
    if (p->route == PORT_FEEL_NONE || ms == 0) {
        return;
    }
    lineBegin(f, 'L');
    put(f, " %d %d %u %u %u %u %u %d %d %d %u %u %u %u %d %d %u %u", who, p->route, ms, p->rttN,
        p->rttN > 0 ? (unsigned)(p->rttSum / p->rttN) : 0u, p->rttMax, p->heard, p->hasBase ? p->base : 0,
        p->hasDiff, p->hasDiff ? p->diffMin : 0, (unsigned)(p->jitter * 10.0f + 0.5f),
        p->hasDiff ? (unsigned)(p->diffMax - p->diffMin) : 0u, p->gapMax, p->got, p->lost[0], p->lost[1], p->reordered,
        p->again);
    lineEnd(f, 0);
    for (k = 0; k < (room ? 2 : 1); k++) {
        PortNetFeelLates* d = &p->drawn[k];
        int any = 0;
        for (i = 0; i < PORT_FEEL_LATES && !any; i++) {
            any = d->n[0][i] != 0 || d->n[1][i] != 0;
        }
        if (any) {
            lineBegin(f, k == 0 ? 'D' : 'N');
            put(f, " %d %d", who, p->base);
            putHist16(f, d->n[0], PORT_FEEL_LATES);
            put(f, " |");
            putHist16(f, d->n[1], PORT_FEEL_LATES);
            lineEnd(f, 0);
        }
    }
    if (p->hasDiff && p->hasBase) {
        rebase(p, p->diffMin); /* the next line's lateness counts from this one's soonest */
    }
    p->since = f->t;
    p->rttN = p->rttMax = p->heard = p->gapMax = p->got = p->reordered = p->again = 0;
    p->rttSum = 0;
    p->lost[0] = p->lost[1] = 0;
    p->hasDiff = 0;
}

static void charLines(PortNetFeel* f) {
    int i;
    for (i = 0; i < PORT_FEEL_CHARS; i++) {
        PortNetFeelChar* c = &f->ch[i];
        if ((c->ms[0] | c->ms[1] | c->asked | c->walk[0] | c->walk[1] | c->corr[0] | c->corr[1] | c->pops[0] | c->pops[1]) == 0) {
            continue;
        }
        lineBegin(f, 'C');
        put(f, " %d %u %u %u %u %u %u", i, c->ms[0], c->asked, c->walk[0], c->still[0], c->corr[0], c->pops[0]);
        if ((c->ms[1] | c->walk[1] | c->corr[0] | c->corr[1] | c->pops[0] | c->pops[1]) != 0) {
            put(f, " %u %u %u %u %u %u %u", c->ms[1], c->walk[1], c->still[1], c->corr[1], c->pops[1], (unsigned)c->corrMax,
                (unsigned)c->popMax);
        }
        lineEnd(f, 0);
        memset(c->ms, 0, sizeof(c->ms));
        c->asked = 0;
        memset(c->walk, 0, sizeof(c->walk));
        memset(c->still, 0, sizeof(c->still));
        memset(c->corr, 0, sizeof(c->corr));
        memset(c->pops, 0, sizeof(c->pops));
        c->corrMax = c->popMax = 0.0f;
    }
}

static void ownLines(PortNetFeel* f) {
    int i, j;
    if (f->heldsN > 0) {
        lineBegin(f, 'O');
        putHist32(f, f->helds, PORT_FEEL_HELDS);
        lineEnd(f, 0);
        f->heldsN = 0;
    }
    if (f->stepsN > 0) {
        lineBegin(f, 'V');
        putHist32(f, f->steps, PORT_FEEL_HELDS);
        lineEnd(f, 0);
        f->stepsN = 0;
    }
    for (i = 0; i < PORT_FEEL_PRESSES; i++) {
        int any = f->never[i] != 0;
        for (j = 0; j < PORT_FEEL_FRAMES && !any; j++) {
            any = f->shown[i][j] != 0;
        }
        if (any) {
            lineBegin(f, 'P');
            put(f, " %d %u %u", i, f->never[i], f->shownMs[i]);
            putHist32(f, f->shown[i], PORT_FEEL_FRAMES);
            lineEnd(f, 0);
            f->never[i] = f->shownMs[i] = 0;
        }
    }
    if ((f->good | f->missed | f->missedLong) != 0) {
        lineBegin(f, 'G');
        put(f, " %u %u %u", f->good, f->missed, f->missedLong);
        lineEnd(f, 0);
        f->good = f->missed = f->missedLong = 0;
    }
    for (i = 0; i < PORT_FEEL_COUNTS; i++) {
        for (j = 0; j <= PORT_FEEL_PLAYERS; j++) {
            if (f->count[i][j] != 0) {
                lineBegin(f, 'K');
                put(f, " %d %d %u", i, j, f->count[i][j]);
                lineEnd(f, 0);
                f->count[i][j] = 0;
            }
        }
    }
    if (f->hitches != 0) {
        lineBegin(f, 'I');
        put(f, " %u %u %u %u", f->hitches, f->hitchMs, f->hitchFiles, f->hitchFileMs);
        lineEnd(f, 0);
        f->hitches = f->hitchMs = f->hitchFiles = f->hitchFileMs = 0;
    }
}

static void lines(PortNetFeel* f, int slow, int room) {
    int i;
    for (i = 1; i <= PORT_FEEL_PLAYERS; i++) {
        peerLines(f, i, room);
    }
    ownLines(f);
    f->lineAt = f->t;
    if (slow) {
        charLines(f);
        f->slowAt = f->t;
    }
}

/* ---- which group what was drawn since the last word belongs to: known at the next word, or once it's a stall ---- */

static PortNetFeelPeer* peerOf(PortNetFeel* f, int who) {
    return who >= 1 && who <= PORT_FEEL_PLAYERS && who != f->self && f->peer[who - 1].route != PORT_FEEL_NONE
               ? &f->peer[who - 1]
               : NULL;
}

/* the player whose word moves this character (id in range); NULL: nobody else's */
static PortNetFeelPeer* peerWhoseIs(PortNetFeel* f, int id) {
    return peerOf(f, id < 2 * PORT_FEEL_PLAYERS ? id % PORT_FEEL_PLAYERS + 1 : f->owner);
}

/* the next place of each character p's word moves is only looked at, not judged */
static void notJudged(PortNetFeel* f, const PortNetFeelPeer* p) {
    int i;
    for (i = 0; i < PORT_FEEL_CHARS; i++) {
        if (peerWhoseIs(f, i) == p) {
            f->ch[i].has = 0;
        }
    }
}

static void settle(PortNetFeel* f, PortNetFeelPeer* p, int group) {
    int i, k;
    for (k = 0; k < 2; k++) {
        PortNetFeelLates* d = &p->drawn[k];
        for (i = 0; i < d->waitingN; i++) {
            uint16_t* n = &d->n[group][d->waiting[i]];
            *n += *n < 0xFFFF;
            if (group == 0 && k == 0) {
                const float late = (float)((int)d->waiting[i] - PORT_FEEL_LATE_0) * 4.0f + 2.0f;
                p->usualLate = p->hasLate ? p->usualLate + (late - p->usualLate) / 16.0f : late;
                p->hasLate = 1;
            }
        }
        d->waitingN = 0;
    }
    for (i = 0; i < p->charWaitN; i++) {
        PortNetFeelChar* c = &f->ch[p->charWaits[i]];
        c->ms[group] += c->wMs;
        c->walk[group] += c->wWalk;
        c->still[group] += c->wStill;
        c->corr[group] += c->wCorr;
        c->pops[group] += c->wPops;
        if (group == 1) {
            c->stallCorr += c->wCorr;
            c->stallPops += c->wPops;
            p->stallCorr = c->stallCorr > p->stallCorr ? c->stallCorr : p->stallCorr;
            p->stallPops = c->stallPops > p->stallPops ? c->stallPops : p->stallPops;
        }
        c->wMs = 0;
        c->wWalk = c->wStill = c->wCorr = c->wPops = 0;
        c->waits = 0;
    }
    p->charWaitN = 0;
}

static void stallBegins(PortNetFeel* f, PortNetFeelPeer* p) {
    int i;
    p->stallAt = p->heardAt + p->quiet;
    p->stallCorr = p->stallPops = 0;
    for (i = 0; i < PORT_FEEL_CHARS; i++) {
        if (peerWhoseIs(f, i) == p) {
            f->ch[i].stallCorr = f->ch[i].stallPops = 0;
        }
    }
}

static void stallOver(PortNetFeel* f, int who, int32_t recovery) {
    PortNetFeelPeer* p = &f->peer[who - 1];
    settle(f, p, 1);
    lineBegin(f, 'S');
    put(f, " %d %u %u %d %u %u", who, p->stallAt, p->stallEnd - p->stallAt, recovery, p->stallCorr, p->stallPops);
    lineEnd(f, 0);
    p->stall = 0;
}

static uint32_t silence(const PortNetFeel* f, const PortNetFeelPeer* p) {
    const uint32_t s = p->hasHeard ? f->t - p->heardAt : 0;
    return s > p->quiet ? s - p->quiet : 0;
}

static void peerGone(PortNetFeel* f, int who) {
    PortNetFeelPeer* p = &f->peer[who - 1];
    if (p->route == PORT_FEEL_NONE) {
        return;
    }
    if (p->stall == 0 && silence(f, p) <= STALL_MS) {
        settle(f, p, 0);
    } else {
        if (p->stall == 0) {
            stallBegins(f, p);
        }
        if (p->stall != 2) {
            p->stallEnd = f->t;
        }
        stallOver(f, who, -1);
    }
    peerLines(f, who, 1);
    charLines(f);
    memset(p, 0, sizeof(*p));
}

/* ---- the clock ---- */

/* the time of a call; 0: not recording. Sees this device standing still, asleep, or its clock put back */
static int enter(PortNetFeel* f, unsigned long long now) {
    int i;
    unsigned long long d;
    unsigned wrote = 0, wroteMs = 0;
    if (f == NULL || !f->on) {
        return 0;
    }
    if (now < f->now) {
        if (f->now - now < 1000) {
            return 1; /* (a moment taken a little earlier: this one still holds) */
        }
        d = ASLEEP_MS;
    } else {
        d = now - f->now;
    }
    if (f->files != NULL) {
        /* (what was written since the call before this one) */
        unsigned ms;
        const unsigned n = f->files(&ms);
        wrote = n - f->filesN, wroteMs = ms - f->filesMs;
        f->filesN = n, f->filesMs = ms;
    }
    if (d < HITCH_MS) {
        f->now = now;
        f->t += (uint32_t)d;
        return 1;
    }
    for (i = 0; i < PORT_FEEL_CHARS; i++) {
        f->ch[i].has = 0;
    }
    if (d < ASLEEP_MS) {
        /* it stood still (a load, a slow frame): the words waited here, not on the line */
        f->now = now;
        f->t += (uint32_t)d;
        f->hitches++;
        f->hitchMs += (uint32_t)d;
        f->hitchFiles += wrote != 0;
        f->hitchFileMs += wroteMs;
        if (d >= LOAD_MS) {
            lineBegin(f, 'F');
            put(f, " %u %u %u", (uint32_t)d, wrote, wroteMs);
            lineEnd(f, 0);
        }
        for (i = 0; i < PORT_FEEL_PLAYERS; i++) {
            if (f->peer[i].stall == 0) {
                f->peer[i].heardAt += (uint32_t)d;
            }
        }
        return 1;
    }
    lines(f, 0, 1);
    f->now = now;
    f->t++;
    f->clock0 = (uint32_t)now - f->t;
    lineBegin(f, 'J');
    put(f, " %u", (uint32_t)now);
    lineEnd(f, 0);
    for (i = 0; i < PORT_FEEL_PLAYERS; i++) {
        PortNetFeelPeer* p = &f->peer[i];
        if (p->stall == 0) {
            settle(f, p, 0);
        }
        p->hasBase = p->hasDiff = p->moved = p->hasLate = 0;
        p->heardAt = f->t;
        p->woke = 1;
    }
    memset(f->press, 0, sizeof(f->press));
    return 1;
}

/* ---- the calls ---- */

void portNetFeelStart(PortNetFeel* f, unsigned long long now, int self, int host, int build, size_t cap,
                      PortNetFeelWrite write, void* user) {
    if (f == NULL) {
        return;
    }
    memset(f, 0, sizeof(*f));
    f->self = self >= 1 && self <= PORT_FEEL_PLAYERS ? self : 0;
    f->host = host != 0;
    f->owner = 1;
    f->write = write;
    f->user = user;
    f->now = now;
    f->clock0 = (uint32_t)now;
    f->period = 1;
    f->cap = cap == 0 ? CAP_DEFAULT : cap<(64u << 10) ? (64u << 10) : cap>(16u << 20) ? (16u << 20)
                                                                                      : cap;
    f->on = write != NULL;
    f->len = (size_t)snprintf(f->buf, sizeof(f->buf), "PCFEEL 1\nH %d %d %d %u %u\n", build, f->self, f->host,
                              f->clock0, (unsigned)f->cap);
    f->used = f->len;
    f->linesN = 1;
}

void portNetFeelStop(PortNetFeel* f, unsigned long long now) {
    int i;
    if (!enter(f, now)) {
        return;
    }
    for (i = 1; i <= PORT_FEEL_PLAYERS; i++) {
        peerGone(f, i);
    }
    lines(f, 1, 1);
    lineBegin(f, 'E');
    put(f, " %u %u", f->dropped, f->linesN);
    lineEnd(f, 1);
    handOn(f);
    f->on = 0;
}

void portNetFeelTick(PortNetFeel* f, unsigned long long now) {
    int i;
    uint32_t every;
    if (!enter(f, now)) {
        return;
    }
    for (i = 1; i <= PORT_FEEL_PLAYERS; i++) {
        PortNetFeelPeer* p = peerOf(f, i);
        if (p == NULL) {
            continue;
        }
        if (p->stall != 1 && silence(f, p) > STALL_MS) {
            if (p->stall == 2) {
                stallOver(f, i, -1); /* (another before play was as before) */
            }
            p->stall = 1;
            stallBegins(f, p);
            settle(f, p, 1);
            lineBegin(f, 'U');
            put(f, " %d", i);
            lineEnd(f, 0);
        } else if (p->stall == 2) {
            const uint32_t since = f->t - p->stallEnd;
            const int drawn = p->drawn[0].at != 0 && f->t - p->drawn[0].at < 500;
            if ((!p->hasBase || p->diffLast - p->base <= RECOVER_LAG) &&
                (!drawn || !p->hasLate || (float)p->late <= p->usualLate + RECOVER_LATE)) {
                stallOver(f, i, (int32_t)since);
            } else if (since >= RECOVER_MAX) {
                stallOver(f, i, (int32_t)since);
            }
        }
    }
    for (i = 0; i < PORT_FEEL_PRESSES; i++) {
        if (f->press[i].on && f->t - f->press[i].at > PRESS_MS) {
            f->press[i].on = 0;
            f->never[i]++;
        }
    }
    every = f->period * LINE_MS;
    if (f->t - f->lineAt >= every) {
        const int slow = f->t - f->slowAt >= every * SLOW_LINES;
        size_t left;
        lines(f, slow, slow);
        /* half the file full: lines half as often, and again at each half of what is left */
        left = f->cap - (f->used < f->cap ? f->used : f->cap);
        for (f->period = 1; f->period < LINE_LONGEST && left < f->cap / (2 * f->period); f->period *= 2) {
        }
    }
    if (f->t - f->sentAt >= SEND_MS) {
        handOn(f);
    }
}

void portNetFeelRoute(PortNetFeel* f, unsigned long long now, int who, int route) {
    PortNetFeelPeer* p;
    if (f == NULL || who < 1 || who > PORT_FEEL_PLAYERS || who == f->self || route < 0 || route >= PORT_FEEL_ROUTES ||
        f->peer[who - 1].route == route || !enter(f, now)) {
        return;
    }
    p = &f->peer[who - 1];
    if (route == PORT_FEEL_NONE) {
        peerGone(f, who);
        return;
    }
    if (p->route == PORT_FEEL_NONE) {
        memset(p, 0, sizeof(*p));
        p->since = f->t;
    } else {
        peerLines(f, who, 1);
        charLines(f);     /* (each way is held to limits of its own) */
        p->hasNumber = 0; /* (another way counts its packets anew) */
        p->hasLate = 0;   /* (and has its own usual lateness) */
        p->hasDiff = 0;
        p->newWay = 1;
    }
    p->route = (uint8_t)route;
}

void portNetFeelHeard(PortNetFeel* f, unsigned long long now, int who, int hasClock, uint32_t theirClock,
                      unsigned quietMs) {
    PortNetFeelPeer* p;
    if (!enter(f, now) || (p = peerOf(f, who)) == NULL) {
        return;
    }
    p->heard++;
    if (silence(f, p) > p->gapMax) {
        p->gapMax = silence(f, p);
    }
    if (hasClock && p->newWay && p->hasBase) {
        /* another way: its soonest word is another, and that is no clock that moved */
        const int32_t diff = (int32_t)((uint32_t)now - theirClock);
        const int64_t off = (int64_t)diff - p->base;
        if (p->newWay == 2 && f->t - p->newWayAt >= NEW_WAY_MS) {
            p->newWay = 0;
        } else if (off >= -NEW_WAY_MAX && off <= NEW_WAY_MAX) {
            if (p->newWay == 1 || off < 0) {
                rebase(p, diff);
            }
            if (p->newWay == 1) {
                p->newWay = 2;
                p->newWayAt = f->t;
                p->diffPrev = diff;
            }
        }
    }
    if (p->stall == 1) {
        settle(f, p, 1);
        p->stall = 2;
        p->stallEnd = f->t;
        p->lastStallMs = f->t - p->stallAt;
        p->lastStallAt = f->t;
    } else {
        settle(f, p, p->stall != 0);
    }
    p->hasHeard = 1;
    p->heardAt = f->t;
    if (!hasClock) {
        return; /* (what it announced with its last place still holds) */
    }
    p->quiet = quietMs > QUIET_MAX ? QUIET_MAX : quietMs;
    {
        const int32_t diff = (int32_t)((uint32_t)now - theirClock);
        const int64_t off = (int64_t)diff - (p->hasBase ? p->base : diff);
        if (p->woke) {
            p->woke = 0;
            notJudged(f, p);
        }
        if (!p->hasBase) {
            p->hasBase = 1;
            p->base = diff;
            p->diffPrev = diff;
        } else if (off > MOVED_MS || off < -200) {
            /* far from what it was: kept out, until it says the same for a while (its device slept, a new game).
               Nothing it moves is judged meanwhile: it catches up with a moment that isn't where it was */
            const int64_t same = (int64_t)diff - p->movedTo;
            if (!p->moved || same > 200 || same < -200) {
                p->moved = 1;
                p->movedTo = diff;
                p->movedMin = diff;
                p->movedAt = f->t;
                p->movedN = 1;
            } else {
                p->movedN += p->movedN < 255;
                p->movedMin = diff < p->movedMin ? diff : p->movedMin;
            }
            if (p->movedN >= MOVED_WORDS && f->t - p->movedAt >= (p->stall == 2 ? MOVED_FOR_STALL : MOVED_FOR)) {
                peerLines(f, who, 1);
                lineBegin(f, 'B');
                put(f, " %d", who);
                lineEnd(f, 0);
                p->moved = p->hasDiff = 0;
                p->base = p->movedMin; /* (what is usual past it still is) */
                p->diffPrev = diff;
                notJudged(f, p);
            }
            if (p->moved) {
                p->diffLast = p->base < INT32_MAX - RECOVER_LAG ? p->base + RECOVER_LAG + 1 : INT32_MAX;
                notJudged(f, p);
                return;
            }
        } else {
            p->moved = 0;
        }
        p->diffLast = diff;
        if (p->stall == 0) {
            const float step = fabsf((float)((int64_t)diff - p->diffPrev));
            p->jitter += (step - p->jitter) / 16.0f; /* (as RFC 3550's) */
            if (!p->hasDiff || diff > p->diffMax) {
                p->diffMax = diff;
            }
        } else if (!p->hasDiff) {
            p->diffMax = diff;
        }
        if (!p->hasDiff || diff < p->diffMin) {
            p->diffMin = diff;
        }
        p->hasDiff = 1;
        p->diffPrev = diff;
    }
}

void portNetFeelPacket(PortNetFeel* f, unsigned long long now, int who, uint64_t number) {
    PortNetFeelPeer* p;
    if (!enter(f, now) || (p = peerOf(f, who)) == NULL) {
        return;
    }
    p->got++;
    if (!p->hasNumber || (number > p->number && number - p->number > 4096) ||
        (number < p->number && p->number - number > 4096)) {
        p->hasNumber = 1; /* (the first, or a count begun anew: nothing to say about those before) */
        p->number = number;
        p->seen = ~(uint64_t)0;
        return;
    }
    if (number > p->number) {
        const uint64_t d = number - p->number;
        p->seen = d >= 64 ? 1 : (p->seen << d) | 1;
        p->number = number;
        p->lost[p->stall != 0 || silence(f, p) > STALL_MS || d > GAP_MAX] += (int32_t)(d - 1);
    } else {
        const uint64_t back = p->number - number;
        if (back < 64 && !(p->seen >> back & 1)) {
            p->seen |= (uint64_t)1 << back;
            p->reordered++;
            p->lost[0]--; /* (it was only late) */
        } else {
            p->again++;
            p->got--;
        }
    }
}

void portNetFeelRtt(PortNetFeel* f, unsigned long long now, int who, int ms) {
    PortNetFeelPeer* p;
    if (ms < 0 || ms > 60000 || !enter(f, now) || (p = peerOf(f, who)) == NULL) {
        return;
    }
    p->rttN++;
    p->rttSum += (unsigned)ms;
    if ((uint32_t)ms > p->rttMax) {
        p->rttMax = (uint32_t)ms;
    }
}

static void drawn(PortNetFeel* f, unsigned long long now, PortNetFeelPeer* p, int k, uint32_t theirMoment) {
    PortNetFeelLates* d;
    int64_t late, b;
    if (p == NULL || !p->hasBase || p->moved) {
        return; /* (moved: not known yet by which clock that moment is) */
    }
    d = &p->drawn[k];
    if (d->at != 0 && f->t - d->at < SAMPLE_MS) {
        return;
    }
    late = (int64_t)(int32_t)((uint32_t)now - theirMoment) - p->base;
    late = late < -100000 ? -100000 : late > 100000 ? 100000
                                                    : late;
    if (k == 0) {
        p->late = (int32_t)late;
    }
    d->at = f->t;
    b = (late + PORT_FEEL_LATE_0 * 4) >> 2;
    b = b < 0 ? 0 : b >= PORT_FEEL_LATES ? PORT_FEEL_LATES - 1
                                         : b;
    if (d->waitingN == PORT_FEEL_WAITING) {
        settle(f, p, p->stall != 0);
    }
    d->waiting[d->waitingN++] = (uint16_t)b;
}

void portNetFeelDrawn(PortNetFeel* f, unsigned long long now, int who, uint32_t theirMoment) {
    if (enter(f, now)) {
        drawn(f, now, peerOf(f, who), 0, theirMoment);
    }
}

void portNetFeelDrawnRoom(PortNetFeel* f, unsigned long long now, uint32_t theirMoment) {
    if (enter(f, now)) {
        drawn(f, now, peerOf(f, f->owner), 1, theirMoment);
    }
}

void portNetFeelOwner(PortNetFeel* f, unsigned long long now, int who) {
    int i;
    if (f == NULL || who < 1 || who > PORT_FEEL_PLAYERS || who == f->owner || !enter(f, now)) {
        return;
    }
    if (peerOf(f, f->owner) != NULL) {
        settle(f, &f->peer[f->owner - 1], f->peer[f->owner - 1].stall != 0);
    }
    f->owner = who;
    for (i = 2 * PORT_FEEL_PLAYERS; i < PORT_FEEL_CHARS; i++) {
        f->ch[i].has = f->ch[i].hasCorr = 0;
    }
}

/* a character with the player whose word moves it; NULL: nobody else's, or no such one */
static PortNetFeelChar* charOf(PortNetFeel* f, int id, PortNetFeelPeer** p) {
    if (id < 0 || id >= PORT_FEEL_CHARS) {
        return NULL;
    }
    *p = peerWhoseIs(f, id);
    return *p != NULL ? &f->ch[id] : NULL;
}

static void charWait(PortNetFeelPeer* p, PortNetFeelChar* c, int id) {
    if (!c->waits && p->charWaitN < PORT_FEEL_CHARS) {
        c->waits = 1;
        p->charWaits[p->charWaitN++] = (uint8_t)id;
    }
}

void portNetFeelPlace(PortNetFeel* f, unsigned long long now, int id, float x, float y, float z, int flags) {
    PortNetFeelPeer* p;
    PortNetFeelChar* c;
    float dx, dy, dz, step, frames;
    uint32_t ms;
    if (!enter(f, now) || (c = charOf(f, id, &p)) == NULL) {
        return;
    }
    if (p->moved || p->woke || (flags & PORT_FEEL_UNSEEN) || !isfinite(x) || !isfinite(y) || !isfinite(z)) {
        c->has = 0;
        return;
    }
    ms = f->t - c->at;
    if (c->has && !(flags & PORT_FEEL_PUT) && ms < SAMPLE_MS) {
        return;
    }
    dx = x - c->x, dy = y - c->y, dz = z - c->z;
    c->x = x, c->y = y, c->z = z;
    c->at = f->t;
    if (!c->has || (flags & PORT_FEEL_PUT) || ms > GONE_MS) {
        c->has = 1;
        return;
    }
    charWait(p, c, id);
    c->wMs += ms;
    frames = (float)ms / 16.667f;
    step = sqrtf(dx * dx + dy * dy + dz * dz);
    if (step > POP_UNITS + (frames > 1.0f ? (frames - 1.0f) * POP_MORE : 0.0f)) {
        c->wPops++;
        c->popMax = step > c->popMax ? (step < 1e6f ? step : 1e6f) : c->popMax;
        return;
    }
    if (flags & PORT_FEEL_WALK) {
        c->wWalk += c->wWalk < 0xFFFF;
        c->wStill += c->wStill < 0xFFFF && step / frames < STILL_UNITS;
    }
}

void portNetFeelCorrect(PortNetFeel* f, unsigned long long now, int id, float units) {
    PortNetFeelPeer* p;
    PortNetFeelChar* c;
    if (!enter(f, now) || (c = charOf(f, id, &p)) == NULL || !isfinite(units)) {
        return;
    }
    c->asked++;
    if (!(units > CORRECT_UNITS)) {
        return;
    }
    units = units < 1e6f ? units : 1e6f;
    c->corrMax = units > c->corrMax ? units : c->corrMax;
    if (c->hasCorr && f->t - c->corrAt < CORRECT_MS) {
        return;
    }
    c->hasCorr = 1;
    c->corrAt = f->t;
    charWait(p, c, id);
    c->wCorr++;
}

/* its place in the list of lengths: a unit each to 63, then 32 each */
static int heldAt(float units) {
    int b;
    units = fabsf(units);
    b = units < 63.5f ? (int)(units + 0.5f) : units < 1056.0f ? 64 + (int)((units - 63.5f) / 32.0f)
                                                              : PORT_FEEL_HELDS - 1;
    return b < PORT_FEEL_HELDS ? b : PORT_FEEL_HELDS - 1;
}

void portNetFeelHeld(PortNetFeel* f, unsigned long long now, float units) {
    if (!isfinite(units) || !enter(f, now)) {
        return;
    }
    f->helds[heldAt(units)]++;
    f->heldsN++;
}

void portNetFeelHeldStep(PortNetFeel* f, unsigned long long now, float units) {
    if (!isfinite(units) || !enter(f, now)) {
        return;
    }
    f->steps[heldAt(units)]++;
    f->stepsN++;
}

void portNetFeelPress(PortNetFeel* f, unsigned long long now, int kind, uint32_t frame) {
    if (kind < 0 || kind >= PORT_FEEL_PRESSES || !enter(f, now) || f->press[kind].on) {
        return;
    }
    f->press[kind].on = 1;
    f->press[kind].frame = frame;
    f->press[kind].at = f->t;
}

void portNetFeelShown(PortNetFeel* f, unsigned long long now, int kind, uint32_t frame) {
    uint32_t n, ms;
    if (kind < 0 || kind >= PORT_FEEL_PRESSES || !enter(f, now) || !f->press[kind].on) {
        return;
    }
    n = frame - f->press[kind].frame;
    ms = f->t - f->press[kind].at;
    f->press[kind].on = 0;
    f->shown[kind][n < PORT_FEEL_FRAMES ? n : PORT_FEEL_FRAMES - 1]++;
    f->shownMs[kind] = ms > f->shownMs[kind] ? ms : f->shownMs[kind];
}

void portNetFeelUnpress(PortNetFeel* f, int kind) {
    if (f != NULL && kind >= 0 && kind < PORT_FEEL_PRESSES) {
        f->press[kind].on = 0;
    }
}

void portNetFeelJudged(PortNetFeel* f, unsigned long long now, int owner, int good, int calledMiss) {
    PortNetFeelPeer* p;
    uint32_t quiet;
    if (!enter(f, now) || !good || (p = peerOf(f, owner)) == NULL) {
        return;
    }
    if (!calledMiss) {
        f->good++;
        return;
    }
    quiet = silence(f, p);
    if (p->lastStallAt != 0 && f->t - p->lastStallAt < RECOVER_MAX && p->lastStallMs > quiet) {
        quiet = p->lastStallMs;
    }
    if (quiet > 4000) {
        f->missedLong++;
    } else {
        f->missed++;
    }
}

void portNetFeelCount(PortNetFeel* f, unsigned long long now, int count, int who, uint32_t n) {
    uint32_t* c;
    if (count < 0 || count >= PORT_FEEL_COUNTS || who < 0 || who > PORT_FEEL_PLAYERS || !enter(f, now)) {
        return;
    }
    c = &f->count[count][who];
    *c = n > 1000000000u - (*c < 1000000000u ? *c : 1000000000u) ? 1000000000u : *c + n;
}
