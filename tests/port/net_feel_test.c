/* net_feel_test: the online recorder's core (port/include/port/net_feel_core.h) driven by made-up sessions whose true
 * numbers are known, because they are made here, in one real time neither side sees.
 *   net_feel_test session DIR NAME key=value...   two files (DIR/NAME.host.txt, DIR/NAME.guest.txt) and the truth
 *   net_feel_test unit | hostile | long DIR | offline DIR | three DIR
 * tests/port/net_feel_check.py compiles it, runs all of it and compares tools/port/net_feel.py's answers. */
#include "port/net_feel_core.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static int sFailed;
#define CHECK(cond)                                                \
    do {                                                           \
        if (!(cond)) {                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            sFailed++;                                             \
        }                                                          \
    } while (0)

static uint64_t sRng = 88172645463325252ull;
static uint64_t rnd64(void) {
    sRng ^= sRng << 13;
    sRng ^= sRng >> 7;
    sRng ^= sRng << 17;
    return sRng;
}
static double rnd(void) {
    return (double)(rnd64() >> 11) / 9007199254740992.0;
}

/* ---- a session ---- */

typedef struct Opt {
    double minutes, oneway, jitter, loss, stallEvery, stallMs;
    int tcp, relay, fps;
    double draw, drawJit, recover; /* others drawn this late (true), more on some frames; back to it after a stall */
    double corr, pops, still;      /* a minute; share of the walking frames */
    double stallCorr, stallPops;   /* each stall */
    double held, pressLate;        /* units; share of presses a frame late */
    int missed, lost, sleep, dup, hitch, seed, wrap;
    double drift;                   /* parts in a million */
    double join, leave;             /* minutes: the guest comes so late, and goes so long before the end */
    int noPlace, noCorrect, noShow; /* calls the game forgot; walks that never show */
    int lock;                       /* the guest's phone locked for 45 s, three times: 1 its clock stands, 2 it runs */
    int mixed;                      /* 1 the WebSocket for the first 6 of 10 parts, then UDP; 2 UDP, for a minute of each 2.5 the WebSocket */
    double drawWs, wsMore, drawRoom;
    int foes; /* the guest's game runs the room: the host sees its enemies pop so often */
} Opt;

typedef struct Msg {
    double at;
    uint32_t clock;
    uint64_t number;
    int tcp;
} Msg;

#define QUEUE 65536
typedef struct Way {
    Msg q[QUEUE];
    int head, tail;
    uint64_t number, sent, dropped;
    double last;
} Way;

typedef struct Side {
    PortNetFeel f;
    FILE* out;
    double clock0, rate, jump;
    int who; /* the other's */
    Way in;
    double heardAt, stallFrom, backAt;
    /* the truth */
    uint64_t lateN[2][4000], held[200], pressN[20], frames;
    uint64_t corr, pops, stallCorr, stallPops, walk, still, good, missed, lost;
    double nextCorr, nextPop, x, small;
    int stallsSeen, afterStall, wakes, foePops;
    double foeX, joined;
    uint32_t behind; /* frames its enemies stood while it slept */
} Side;

static Side sSide[3];

static int toFile(void* user, const char* data, size_t len) {
    return fwrite(data, 1, len, (FILE*)user) == len;
}

static unsigned long long clockOf(const Side* s, double real) {
    return (unsigned long long)(s->clock0 + s->jump + real * s->rate);
}

static int stalled(const Opt* o, double t, double* end) {
    double in;
    if (o->stallEvery <= 0 || t < o->stallEvery) {
        return 0;
    }
    in = fmod(t, o->stallEvery);
    *end = t - in + o->stallMs;
    return in < o->stallMs;
}

static int tcpAt(const Opt* o, double t) {
    return o->mixed == 1 ? t < o->minutes * 36000 : o->mixed == 2 ? fmod(t, 150000) >= 90000
                                                                  : o->tcp;
}

/* this device's game doesn't run now: a load (its clock goes on), a locked phone */
static int away(const Opt* o, int i, double t, uint32_t n) {
    if (o->lock && i == 1 && t > 60000 && fmod(t, 180000) < 45000) {
        return 2;
    }
    return o->hitch == 2 ? n % 3600 >= (i ? 3000u : 1800u) && n % 3600 < (i ? 3090u : 1890u)
                         : o->hitch && i == 1 && n % 1500 >= 1400 && n % 1500 < 1490;
}

static void post(const Opt* o, Way* w, double t, uint32_t clock) {
    double end = 0, at = t + o->oneway + rnd() * o->jitter;
    int lost = rnd() * 100.0 < o->loss, n;
    const int tcp = tcpAt(o, t);
    const uint64_t number = tcp ? 0 : ++w->number;
    if (o->mixed == 2 && !tcp && fmod(t, 150000) > 88500) {
        return; /* (UDP dies, and a moment later the game goes back to the WebSocket) */
    }
    w->sent += !tcp;
    if (tcp) {
        at += o->wsMore;
        at += lost ? 3 * o->oneway : 0;
        at = stalled(o, at, &end) ? end : at;
        at = at < w->last ? w->last : at;
        w->last = at;
    } else if (stalled(o, at, &end)) {
        return; /* (counted apart: a stall's) */
    } else if (lost) {
        w->dropped++;
        return;
    }
    for (n = 0; n < (o->dup && !tcp && rnd() < 0.1 ? 2 : 1); n++) {
        int i = w->tail;
        while (i > w->head && w->q[(i - 1) % QUEUE].at > at) {
            w->q[i % QUEUE] = w->q[(i - 1) % QUEUE];
            i--;
        }
        w->q[i % QUEUE].at = at;
        w->q[i % QUEUE].clock = clock;
        w->q[i % QUEUE].number = number;
        w->q[i % QUEUE].tcp = tcp;
        w->tail++;
    }
}

static void frame(const Opt* o, Side* s, Side* other, double t, double dt, uint32_t n) {
    const unsigned long long now = clockOf(s, t);
    PortNetFeel* f = &s->f;
    double end = 0, late;
    int in, i;
    while (s->in.head < s->in.tail && s->in.q[s->in.head % QUEUE].at <= t) {
        const Msg* m = &s->in.q[s->in.head++ % QUEUE];
        if (!m->tcp) {
            portNetFeelPacket(f, now, s->who, m->number);
        }
        portNetFeelHeard(f, now, s->who, 1, m->clock, 0);
        if (s->wakes == 1) {
            s->wakes = 0;
            s->behind = 0;
            s->x += 900; /* it catches up with all that went on meanwhile */
        }
        if (t - s->heardAt > 800) {
            s->backAt = t; /* the stall's end as this side has it */
            s->stallFrom = s->heardAt;
            s->afterStall = 1;
            s->stallsSeen++;
        }
        s->heardAt = t;
    }
    in = stalled(o, t, &end) || t - s->heardAt > 300 || (s->backAt > 0 && t < s->backAt + o->recover);
    late = (tcpAt(o, t) && !o->tcp ? o->drawWs : o->draw) + (rnd() < 0.2 ? rnd() * o->drawJit : 0);
    if (t - s->heardAt > 300) {
        late += t - s->heardAt - 300;
    } else if (s->backAt > 0 && t < s->backAt + o->recover) {
        late += 300;
    }
    portNetFeelDrawn(f, now, s->who, (uint32_t)clockOf(other, t - late));
    if (s->who == 1 && !o->foes) {
        portNetFeelDrawnRoom(f, now, (uint32_t)clockOf(other, t - late - (o->drawRoom > 0 ? o->drawRoom - o->draw : 0)));
    }
    if (!in && t > s->joined + 1000) {
        s->lateN[tcpAt(o, t)][(int)late < 3999 ? (int)late : 3999]++;
    }
    /* its ghost: runs, now and then through a door (a jump that is no pop) */
    s->x += 3.0;
    i = PORT_FEEL_WALK;
    if (n % 977 == 0) {
        s->x += 700, i |= PORT_FEEL_PUT;
    }
    if (!in && s->nextPop > 0 && t > s->nextPop) {
        s->x += 80, s->pops++;
        s->nextPop += 60000.0 / o->pops;
    }
    if (s->afterStall && t >= s->backAt + 200 * (s->afterStall - 1)) {
        const int k = s->afterStall++;
        if (k <= (int)o->stallCorr && !o->noCorrect) {
            portNetFeelCorrect(f, now, PORT_FEEL_PLAYER(s->who), 25.0f);
            portNetFeelCorrect(f, now, PORT_FEEL_PLAYER(s->who), 28.0f); /* (the same one, seen twice) */
            s->stallCorr++;
        }
        if (k == 1 && o->stallCorr > 0 && !o->noCorrect) {
            portNetFeelCorrect(f, now, PORT_FEEL_PARTNER(s->who), 25.0f);
        }
        if (k <= (int)o->stallPops) {
            s->x += 90, s->stallPops++;
        }
        s->afterStall = k >= 5 ? 0 : s->afterStall;
    }
    if (!o->noPlace) {
        portNetFeelPlace(f, now, PORT_FEEL_PLAYER(s->who), (float)s->x, 0, 0, i);
    }
    if (o->foes) {
        portNetFeelOwner(f, now, 2);
        s->foeX += 1.5 + (s->who == 2 && n % (uint32_t)o->foes == 0 && !in ? 500 : 0);
        s->foePops += s->who == 2 && n % (uint32_t)o->foes == 0 && !in && t > 100;
        portNetFeelPlace(f, now, PORT_FEEL_NPC(0), (float)s->foeX, 0, 0, PORT_FEEL_WALK);
    }
    if (!in && s->nextCorr > 0 && t > s->nextCorr) {
        portNetFeelCorrect(f, now, PORT_FEEL_PLAYER(s->who), 15.0f);
        s->corr++;
        s->nextCorr += 60000.0 / o->corr;
    }
    if (n % 2 == 0 && !o->noCorrect) {
        portNetFeelCorrect(f, now, PORT_FEEL_PLAYER(s->who), 0.0f); /* (looked at, and it fits) */
    }
    if (n % 50 == 0 && !o->noCorrect) {
        portNetFeelCorrect(f, now, PORT_FEEL_PLAYER(s->who), 5.0f); /* (too small to see) */
    }
    if (s->who == 1) { /* the guest: enemies, its own character, its fights */
        for (i = 0; i < 6 && !o->foes; i++) {
            const int stop = i == 0 && rnd() < o->still;
            s->small += i == 0 && !stop ? 1.5 : 0;
            portNetFeelPlace(f, now, PORT_FEEL_NPC(i), i == 0 ? (float)s->small : (float)((n - s->behind) * 1.25), 0, (float)i,
                             PORT_FEEL_WALK);
            if (i == 0 && !in) {
                s->walk++, s->still += stop;
            }
        }
        if (n % 300 == 100) {
            portNetFeelPress(f, now, n % 600 == 100, n);
        }
        if (n % 300 == 100 || n % 300 == 101) {
            static int sHold;
            if (n % 300 == 100) {
                sHold = rnd() < o->pressLate;
                s->pressN[sHold]++;
            }
            if (n % 300 == 100 + (uint32_t)sHold && !(o->noShow && (n - (uint32_t)sHold) % 600 != 100)) {
                portNetFeelShown(f, now, (n - (uint32_t)sHold) % 600 == 100, n);
            }
        }
        if (n % 900 == 0) {
            const double u = n % 1800 == 0 ? o->held : 0;
            portNetFeelHeld(f, now, (float)u);
            s->held[(int)(u + 0.5)]++;
        }
        if (n % 1200 == 0) {
            const int miss = s->missed < (uint64_t)o->missed && n > 5000;
            portNetFeelJudged(f, now, 1, 1, miss);
            s->missed += miss, s->good += !miss;
        }
        if (s->lost < (uint64_t)o->lost && n > 5000) {
            portNetFeelCount(f, now, PORT_FEEL_LOST_SEAT, 2, 1);
            s->lost++;
        }
    }
    (void)dt;
    portNetFeelTick(f, now);
}

static double opt(int argc, char** argv, const char* key, double otherwise) {
    int i;
    for (i = 0; i < argc; i++) {
        const size_t n = strlen(key);
        if (strncmp(argv[i], key, n) == 0 && argv[i][n] == '=') {
            return atof(argv[i] + n + 1);
        }
    }
    return otherwise;
}

static int session(const char* dir, const char* name, int argc, char** argv) {
    Opt o;
    int i, j;
    uint32_t n;
    double t, dt, length, ping = 0, word = 0;
    char path[600];
    FILE* truth;
#define O(field, otherwise) o.field = opt(argc, argv, #field, otherwise)
    O(minutes, 10), O(oneway, 20), O(jitter, 0), O(loss, 0), O(stallEvery, 0), O(stallMs, 2000), O(tcp, 0);
    O(fps, 60), O(draw, 50), O(drawJit, 8), O(recover, 500), O(corr, 0), O(pops, 0), O(still, 0.01), O(stallCorr, 1);
    O(stallPops, 0), O(held, 0), O(pressLate, 0), O(missed, 0), O(lost, 0), O(sleep, 0), O(dup, 0), O(hitch, 0);
    O(seed, 1), O(wrap, 0), O(drift, 40), O(join, 0), O(leave, 0), O(noPlace, 0), O(noCorrect, 0), O(noShow, 0);
    O(lock, 0), O(mixed, 0), O(drawWs, 0), O(wsMore, 0), O(drawRoom, 0), O(foes, 0);
#undef O
    sRng = 88172645463325252ull ^ ((uint64_t)o.seed * 0x9E3779B97F4A7C15ull);
    memset(sSide, 0, sizeof(sSide));
    for (i = 0; i < 2; i++) {
        Side* s = &sSide[i];
        s->who = 2 - i;
        s->rate = 1.0 + (i == 0 ? o.drift : -o.drift) / 1e6;
        s->clock0 = i == 0 ? 7654321.0 : o.wrap ? 4294967296.0 - 120000.0
                                                : 3000111222.0;
        s->joined = s->heardAt = o.join * 60000;
        s->nextCorr = o.corr > 0 ? s->joined + 9000 : 0;
        s->nextPop = o.pops > 0 ? s->joined + 9000 : 0;
        snprintf(path, sizeof(path), "%s/%s.%s.txt", dir, name, i == 0 ? "host" : "guest");
        s->out = fopen(path, "wb");
        if (s->out == NULL) {
            return 1;
        }
    }
    dt = 1000.0 / o.fps;
    length = o.minutes * 60000;
    for (n = 0, t = 0; t < length; n++, t += dt) {
        for (i = 0; i < 2; i++) {
            Side *s = &sSide[i], *other = &sSide[1 - i];
            const double at = t + i * 5.3; /* (their screens aren't in step) */
            const int together = t >= o.join * 60000 && t < length - o.leave * 60000;
            const int gone = away(&o, i, at, n);
            if (!s->f.on && (i == 0 ? n == 0 : together)) {
                portNetFeelStart(&s->f, clockOf(s, at), 1 + i, i == 0, 701, 0, toFile, s->out);
            }
            if (!together) {
                portNetFeelRoute(&s->f, clockOf(s, at), s->who, PORT_FEEL_NONE);
                portNetFeelStop(i == 1 ? &s->f : NULL, clockOf(s, at));
                portNetFeelTick(&s->f, clockOf(s, at));
                continue;
            }
            if (gone == 2) {
                s->jump -= o.lock == 1 ? dt : 0; /* (locked: Android's clock may stand meanwhile) */
                s->in.head = s->in.tail;
                s->heardAt = at + dt;
                s->wakes = 1;
                s->behind++;
                continue;
            }
            portNetFeelRoute(&s->f, clockOf(s, at), s->who, tcpAt(&o, t) ? PORT_FEEL_RELAY : PORT_FEEL_TURN);
            if (o.sleep && n == (uint32_t)(length / dt / 3) && i == 1) {
                s->jump += 45000; /* the phone slept, and its clock went on; the other sees it move */
            }
            if (o.sleep && n == (uint32_t)(length / dt * 2 / 3) && i == 0) {
                s->jump -= 5000;
            }
            if (t >= word && !gone) {
                post(&o, &other->in, at, (uint32_t)clockOf(s, at));
            }
            if (t >= ping && !gone) {
                double end = 0;
                if (!stalled(&o, t, &end)) {
                    portNetFeelRtt(&s->f, clockOf(s, at), s->who,
                                   (int)(2 * (o.oneway + (tcpAt(&o, t) ? o.wsMore : 0)) + (rnd() + rnd()) * o.jitter + 0.5));
                }
            }
            if (gone) {
                s->heardAt += dt; /* (1.5 s with no frame at all here, and nothing sent: not the line's silence) */
                continue;
            }
            frame(&o, s, other, at, dt, n);
        }
        if (t >= word) {
            word += 1000.0 / 30;
        }
        if (t >= ping) {
            ping += 1000;
        }
    }
    snprintf(path, sizeof(path), "%s/%s.truth.json", dir, name);
    truth = fopen(path, "wb");
    if (truth == NULL) {
        return 1;
    }
    fprintf(truth, "[");
    for (i = 0; i < 2; i++) {
        Side* s = &sSide[i];
        int p95[2] = {0, 0}, k;
        portNetFeelStop(&s->f, clockOf(s, length + 10));
        fclose(s->out);
        for (k = 0; k < 2; k++) {
            uint64_t all = 0, sum = 0;
            for (j = 0; j < 4000; j++) {
                all += s->lateN[k][j];
            }
            for (j = 0; j < 4000 && sum * 100 < all * 95; j++) {
                sum += s->lateN[k][j];
                p95[k] = j;
            }
        }
        fprintf(truth,
                "%s{\"late\":%d,\"lateWs\":%d,\"foePops\":%d,\"corr\":%llu,\"pops\":%llu,\"stallCorr\":%llu,\"stallPops\":%llu,\"walk\":%llu,"
                "\"still\":%llu,\"missed\":%llu,\"lost\":%llu,\"stalls\":%d,\"sent\":%llu,\"dropped\":%llu,"
                "\"pressLate\":%llu,\"jitterStep\":%.2f,\"rtt\":%.1f}",
                i ? "," : "", p95[0], p95[1], s->foePops, (unsigned long long)s->corr, (unsigned long long)s->pops,
                (unsigned long long)s->stallCorr, (unsigned long long)s->stallPops, (unsigned long long)s->walk,
                (unsigned long long)s->still, (unsigned long long)s->missed, (unsigned long long)s->lost,
                s->stallsSeen, (unsigned long long)s->in.sent, (unsigned long long)s->in.dropped,
                (unsigned long long)s->pressN[1], o.jitter / 3, 2 * o.oneway + o.jitter);
    }
    fprintf(truth, "]\n");
    fclose(truth);
    return 0;
}

/* the host and two guests, who hear each other through it: 145 ms late on every screen, on the far line */
static int three(const char* dir) {
    static Way w[3][3];
    static const double clock0[3] = {5000.0, 4294900000.0, 2000000000.0};
    Opt o;
    char path[600];
    int i, j;
    uint32_t n;
    memset(&o, 0, sizeof(o));
    memset(sSide, 0, sizeof(sSide));
    o.jitter = 20, o.loss = 5;
    for (i = 0; i < 3; i++) {
        sSide[i].clock0 = clock0[i];
        sSide[i].rate = 1.0 + (i - 1) * 60 / 1e6;
        snprintf(path, sizeof(path), "%s/three.%d.txt", dir, i + 1);
        sSide[i].out = fopen(path, "wb");
        if (sSide[i].out == NULL) {
            return 1;
        }
        portNetFeelStart(&sSide[i].f, clockOf(&sSide[i], 0), i + 1, i == 0, 701, 0, toFile, sSide[i].out);
    }
    for (n = 0; n < 36000; n++) {
        const double t = n * 1000.0 / 60;
        for (i = 0; i < 3; i++) {
            Side* s = &sSide[i];
            const unsigned long long now = clockOf(s, t);
            for (j = 0; j < 3; j++) {
                Way* in = &w[j][i];
                if (j == i) {
                    continue;
                }
                portNetFeelRoute(&s->f, now, j + 1, PORT_FEEL_TURN);
                if (n % 2 == 0) {
                    o.oneway = i == 0 || j == 0 ? 65 : 130;
                    post(&o, &w[i][j], t, (uint32_t)now);
                }
                for (; in->head < in->tail && in->q[in->head % QUEUE].at <= t; in->head++) {
                    portNetFeelHeard(&s->f, now, j + 1, 1, in->q[in->head % QUEUE].clock, 0);
                    if (i == 0 || j == 0) {
                        portNetFeelPacket(&s->f, now, j + 1, in->q[in->head % QUEUE].number);
                    }
                }
                if (n % 60 == 0 && (i == 0 || j == 0)) {
                    portNetFeelRtt(&s->f, now, j + 1, 150);
                }
                portNetFeelDrawn(&s->f, now, j + 1, (uint32_t)clockOf(&sSide[j], t - 145));
                portNetFeelPlace(&s->f, now, PORT_FEEL_PLAYER(j + 1), (float)(n * 2 % 4000), 0, 0,
                                 n * 2 % 4000 == 0 ? PORT_FEEL_PUT : 0);
                portNetFeelCorrect(&s->f, now, PORT_FEEL_PLAYER(j + 1), 0);
            }
            portNetFeelDrawnRoom(&s->f, now, (uint32_t)clockOf(&sSide[0], t - 145));
            portNetFeelTick(&s->f, now);
        }
    }
    for (i = 0; i < 3; i++) {
        portNetFeelStop(&sSide[i].f, clockOf(&sSide[i], 600000));
        fclose(sSide[i].out);
    }
    return 0;
}

/* ---- the rest ---- */

static char sText[20 << 20];
static size_t sTextN;
static int toText(void* user, const char* data, size_t len) {
    (void)user;
    if (sTextN + len >= sizeof(sText)) {
        return 0;
    }
    memcpy(sText + sTextN, data, len);
    sTextN += len;
    sText[sTextN] = '\0';
    return 1;
}
static unsigned sFilesN, sFilesMs;
static unsigned filesNow(unsigned* ms) {
    *ms = sFilesMs;
    return sFilesN;
}

static int noDisk(void* user, const char* data, size_t len) {
    (void)data;
    (void)len;
    ++*(int*)user;
    return 0;
}

/* only what the file's own words are made of, whole lines, within its cap */
static void sane(size_t cap) {
    size_t i;
    CHECK(sTextN <= cap && sTextN > 0 && sText[sTextN - 1] == '\n');
    CHECK(strncmp(sText, "PCFEEL 1\nH ", 11) == 0);
    for (i = 9; i < sTextN; i++) {
        const char c = sText[i];
        if (!((c >= '0' && c <= '9') || c == ' ' || c == ':' || c == '-' || c == '|' || c == '\n' ||
              (c >= 'A' && c <= 'Z' && sText[i - 1] == '\n'))) {
            CHECK(!"a letter that doesn't belong");
            return;
        }
    }
}

static PortNetFeel sF;

static const char* line(const char* start) {
    const char* p = strstr(sText, start);
    return p != NULL ? p + 1 : "";
}

static void unit(void) {
    unsigned long long now = 5000;
    int i, writes = 0;
    unsigned a, b, c, d;
    /* never started, a wrong start, twice stopped */
    memset(&sF, 0, sizeof(sF));
    portNetFeelTick(&sF, 1);
    portNetFeelStop(&sF, 1);
    portNetFeelTick(NULL, 1);
    portNetFeelStart(&sF, 1, 2, 0, 701, 0, NULL, NULL);
    portNetFeelStop(&sF, 2);
    /* a disk that is full: asked once, then never again */
    portNetFeelStart(&sF, 1, 2, 0, 701, 0, noDisk, &writes);
    for (i = 0; i < 10000; i++) {
        portNetFeelTick(&sF, 1 + (unsigned)i * 16);
    }
    portNetFeelStop(&sF, 200000);
    CHECK(writes == 1);
    /* stands: one with two files written in it (40 ms), one without; a file written in a frame that didn't stand is
       nobody's, also when a moment taken a little earlier is asked about in between */
    sTextN = 0;
    sFilesN = 7, sFilesMs = 100;
    portNetFeelStart(&sF, 1000, 2, 0, 701, 0, toText, NULL);
    sF.files = filesNow;
    sF.filesN = sFilesN, sF.filesMs = sFilesMs;
    portNetFeelTick(&sF, 1016);
    sFilesN += 2, sFilesMs += 40;
    portNetFeelTick(&sF, 1010);
    portNetFeelTick(&sF, 2016);
    portNetFeelTick(&sF, 2800);
    sFilesN += 1, sFilesMs += 5;
    portNetFeelTick(&sF, 2816);
    portNetFeelTick(&sF, 3500);
    portNetFeelStop(&sF, 3516);
    sText[sTextN < sizeof(sText) ? sTextN : sizeof(sText) - 1] = '\0';
    CHECK(strstr(sText, "F 1016 1000 2 40\n") != NULL);
    CHECK(strstr(sText, " 784 0 0\n") != NULL);
    CHECK(strstr(sText, " 684 0 0\n") != NULL);
    CHECK(strstr(sText, " 3 2468 1 40\n") != NULL);
    /* the packets' numbers: 1 2 4 3 3 5 9, then far back (begun anew) */
    sTextN = 0;
    portNetFeelStart(&sF, now, 2, 0, 701, 0, toText, NULL);
    portNetFeelRoute(&sF, now, 1, PORT_FEEL_DIRECT);
    {
        static const uint64_t k[] = {100000, 100001, 100003, 100002, 100002, 100004, 100008, 7, 8, 99};
        for (i = 0; i < 10; i++) {
            portNetFeelPacket(&sF, now, 1, k[i]);
        }
    }
    /* presses: the same frame, two frames, never; a second press while one waits */
    portNetFeelPress(&sF, now, PORT_FEEL_PRESS_JUMP, 0xFFFFFFFFu);
    portNetFeelShown(&sF, now, PORT_FEEL_PRESS_JUMP, 0xFFFFFFFFu);
    portNetFeelPress(&sF, now, PORT_FEEL_PRESS_JUMP, 0xFFFFFFFFu);
    portNetFeelPress(&sF, now, PORT_FEEL_PRESS_JUMP, 5);
    portNetFeelShown(&sF, now, PORT_FEEL_PRESS_JUMP, 1);
    portNetFeelShown(&sF, now, PORT_FEEL_PRESS_JUMP, 1);
    portNetFeelPress(&sF, now, PORT_FEEL_PRESS_WALK, 1);
    portNetFeelHeld(&sF, now, 0.4f);
    portNetFeelHeld(&sF, now, 9.6f);
    portNetFeelHeld(&sF, now, NAN);
    portNetFeelHeld(&sF, now, -1e30f);
    /* a still player says its next word may take 3 s: no stall for 3 s; then one */
    portNetFeelHeard(&sF, now, 1, 1, 0, 3000);
    for (i = 0; i < 3700; i += 10) {
        portNetFeelTick(&sF, now + (unsigned)i);
    }
    CHECK(sF.peer[0].stall == 0);
    portNetFeelTick(&sF, now + 3760);
    CHECK(sF.peer[0].stall == 1);
    portNetFeelJudged(&sF, now + 3900, 1, 1, 1); /* a miss in a short stall counts */
    for (i = 3900; i < 7500; i += 10) {
        portNetFeelTick(&sF, now + (unsigned)i);
    }
    portNetFeelJudged(&sF, now + 7500, 1, 1, 1); /* 4.5 s silent past what it said: excused */
    portNetFeelJudged(&sF, now + 7500, 1, 0, 1); /* a bad press is a miss rightly */
    portNetFeelStop(&sF, now + 7500);
    sane(2u << 20);
    CHECK(sscanf(line("\nL "), "L %*u 1 2 %*u 0 0 0 %*u %*d %*d %*d %*u %*u %*u %u %u 90 %u %u", &a, &b, &c, &d) == 4);
    CHECK(a == 9 && b == 3 && c == 1 && d == 1); /* (8 -> 99 is a gap of 90: more than a line that lives can lose in a moment) */
    CHECK(strstr(sText, " 1 0 0 0:1 2:1\n") != NULL);
    CHECK(strstr(line("\nO "), " 0:1 10:1 95:1\n") != NULL);
    CHECK(strstr(sText, " 0 1 0\n") != NULL);
    CHECK(sscanf(line("\nS "), "S %*u 1 %*u %u -1", &a) == 1 && a >= 4490 && a <= 4510);
    {
        unsigned g = 0, m = 0, l = 0;
        const char* p = sText;
        while ((p = strstr(p, "\nG ")) != NULL) {
            p++;
            CHECK(sscanf(p, "G %*u %u %u %u", &a, &b, &c) == 3);
            g += a, m += b, l += c;
        }
        CHECK(g == 0 && m == 1 && l == 1);
    }
    printf("unit: %s\n", sFailed ? "FAIL" : "ok");
}

static void offline(const char* dir) {
    char path[600];
    unsigned long long now = 1000;
    int i;
    FILE* fp;
    sTextN = 0;
    portNetFeelStart(&sF, now, 1, 1, 701, 0, toText, NULL);
    for (i = 0; i < 36000; i++, now += 16 + i % 3 / 2) {
        portNetFeelPlace(&sF, now, PORT_FEEL_NPC(i % 9), (float)(rnd() * 500), 0, 0, PORT_FEEL_WALK);
        portNetFeelPlace(&sF, now, PORT_FEEL_PLAYER(1), (float)(rnd() * 500), 0, 0, PORT_FEEL_WALK);
        portNetFeelCorrect(&sF, now, PORT_FEEL_PLAYER(2), 50);
        portNetFeelTick(&sF, now);
    }
    portNetFeelStop(&sF, now);
    sane(2u << 20);
    snprintf(path, sizeof(path), "%s/offline.host.txt", dir);
    fp = fopen(path, "wb");
    if (fp != NULL) {
        fwrite(sText, 1, sTextN, fp);
        fclose(fp);
    }
    printf("offline: 10 minutes alone, a file of %u bytes\n%s", (unsigned)sTextN, sText);
}

static float badFloat(void) {
    static const float k[] = {0, -0.0f, 1e38f, -1e38f, 1e-40f, 29.9f, 30.1f, 6.0f, 1e6f};
    const uint64_t r = rnd64();
    if (r % 7 == 0) {
        return NAN;
    }
    if (r % 7 == 1) {
        return r & 64 ? INFINITY : -INFINITY;
    }
    if (r % 7 < 5) {
        return k[(r >> 8) % 9];
    }
    {
        const uint32_t bits = (uint32_t)(r >> 20);
        float f;
        memcpy(&f, &bits, 4);
        return f;
    }
}
static int badInt(void) {
    static const int k[] = {0, 1, 2, 3, 4, 5, -1, 71, 72, 73, 0x7FFFFFFF, -0x7FFFFFFF - 1, 1000, 60000, 60001};
    return rnd64() % 3 ? (int)(rnd64() % 73) : k[rnd64() % 15];
}

static void hostile(void) {
    int round, i;
    size_t most = 0;
    for (round = 0; round < 60; round++) {
        unsigned long long now = rnd64() >> (rnd64() % 40);
        const size_t cap = round % 3 == 0 ? 65536 : 1u << 20;
        sTextN = 0;
        portNetFeelStart(&sF, now, badInt(), badInt(), badInt(), cap, toText, NULL);
        for (i = 1; i <= 4; i++) {
            portNetFeelRoute(&sF, now, i, 1 + i % 4);
        }
        for (i = 0; i < 100000; i++) {
            const uint64_t r = rnd64();
            if (r % 1000 == 0) {
                now = rnd64() >> (rnd64() % 64); /* the clock anywhere */
            } else if (round % 2) {
                now += r % 100 == 0 ? rnd64() % 20000 : r % 20;
            } else {
                now += r % 5;
            }
            switch ((r >> 32) % 15) {
                case 0:
                    portNetFeelRoute(&sF, now, badInt(), rnd64() % 50 ? 1 + (int)(rnd64() % 4) : badInt());
                    break;
                case 1:
                case 2:
                    portNetFeelHeard(&sF, now, badInt() % 6, badInt() & 1, (uint32_t)rnd64(), (unsigned)badInt());
                    break;
                case 3:
                    portNetFeelHeard(&sF, now, 1 + (int)(r >> 40) % 4, 1, (uint32_t)now, (unsigned)badInt());
                    break;
                case 4:
                    portNetFeelPacket(&sF, now, badInt() % 6, rnd64() >> (rnd64() % 64));
                    break;
                case 5:
                    portNetFeelRtt(&sF, now, badInt() % 6, badInt());
                    break;
                case 6:
                    portNetFeelDrawn(&sF, now, badInt() % 6, rnd64() & 1 ? (uint32_t)now : (uint32_t)rnd64());
                    portNetFeelDrawnRoom(&sF, now, rnd64() & 1 ? (uint32_t)now : (uint32_t)rnd64());
                    break;
                case 7:
                    portNetFeelOwner(&sF, now, badInt());
                    break;
                case 8:
                    portNetFeelPlace(&sF, now, badInt(), badFloat(), badFloat(), badFloat(), badInt());
                    break;
                case 9:
                    portNetFeelCorrect(&sF, now, badInt(), badFloat());
                    break;
                case 10:
                    portNetFeelHeld(&sF, now, badFloat());
                    break;
                case 11:
                    portNetFeelPress(&sF, now, badInt(), (uint32_t)badInt());
                    break;
                case 12:
                    portNetFeelShown(&sF, now, badInt(), (uint32_t)badInt());
                    break;
                case 13:
                    portNetFeelJudged(&sF, now, badInt(), badInt(), badInt() & 1);
                    portNetFeelCount(&sF, now, badInt() % 20, badInt(), (uint32_t)rnd64());
                    break;
                default:
                    portNetFeelTick(&sF, now);
                    break;
            }
        }
        portNetFeelStop(&sF, now);
        sane(cap);
        most = sTextN > most ? sTextN : most;
        CHECK(strstr(sText, "\nE ") != NULL);
    }
    printf("hostile: 6,000,000 calls with values from anywhere: %s, largest file %u bytes\n", sFailed ? "FAIL" : "ok",
           (unsigned)most);
}

/* hours of play, everyone walking all the time on a jittery line: four players and 20 enemies for four hours (the
 * largest file there can be), two players and six enemies for twelve; full: longer than fits, still ended rightly */
static void longRun(const char* dir, const char* name, int others, int foes, uint32_t hours, int full) {
    unsigned long long now = 1u << 20;
    unsigned long long calls = 0;
    uint32_t n;
    char path[600];
    clock_t from;
    FILE* fp;
    sTextN = 0;
    portNetFeelStart(&sF, now, 2, 0, 701, 0, toText, NULL);
    portNetFeelRoute(&sF, now, 1, PORT_FEEL_TURN);
    if (others > 1) {
        portNetFeelRoute(&sF, now, 3, PORT_FEEL_TURN);
        portNetFeelRoute(&sF, now, 4, PORT_FEEL_TURN);
    }
    from = clock();
    for (n = 0; n < hours * 3600 * 60; n++, now += 16 + (n % 3 != 0)) {
        static const int who[3] = {1, 3, 4};
        int i;
        for (i = 0; i < others; i++) {
            if (n % 2 == 0) {
                portNetFeelHeard(&sF, now, who[i], 1, (uint32_t)(now - 60 - n * 7 % 40), 0);
                portNetFeelPacket(&sF, now, who[i], n);
            }
            portNetFeelDrawn(&sF, now, who[i], (uint32_t)(now - 150 - n * 13 % 120));
            portNetFeelPlace(&sF, now, PORT_FEEL_PLAYER(who[i]), (float)n, 0, 0, PORT_FEEL_WALK);
            portNetFeelPlace(&sF, now, PORT_FEEL_PARTNER(who[i]), (float)n, 0, 0, PORT_FEEL_WALK);
        }
        portNetFeelDrawnRoom(&sF, now, (uint32_t)(now - 150 - n * 11 % 120));
        for (i = 0; i < foes; i++) {
            portNetFeelPlace(&sF, now, PORT_FEEL_NPC(i), (float)(n / 3), 0, 0, PORT_FEEL_WALK);
        }
        portNetFeelTick(&sF, now);
        calls += (unsigned)(others * 4 + foes);
    }
    portNetFeelStop(&sF, now);
    {
        const double s = (double)(clock() - from) / CLOCKS_PER_SEC;
        printf("long: %u hours, %d players, %d enemies: %u bytes of %u, lines every %u s at the end, left out %u; %.0f ns "
               "a call, %.4f ms a frame; %u bytes of memory\n",
               hours, others + 1, foes, (unsigned)sTextN, 2u << 20, sF.period * 2, sF.dropped, s * 1e9 / (double)calls, s * 1000 / (double)n,
               (unsigned)sizeof(PortNetFeel));
        CHECK(s * 1000 / (double)n < 0.05);
    }
    sane(2u << 20);
    CHECK(strstr(sText, "\nE ") != NULL && (sF.dropped != 0) == full);
    snprintf(path, sizeof(path), "%s/%s.guest.txt", dir, name);
    fp = fopen(path, "wb");
    if (fp != NULL) {
        fwrite(sText, 1, sTextN, fp);
        fclose(fp);
    }
}

int main(int argc, char** argv) {
    if (argc >= 4 && strcmp(argv[1], "session") == 0) {
        return session(argv[2], argv[3], argc - 4, argv + 4);
    }
    if (argc >= 3 && strcmp(argv[1], "three") == 0) {
        return three(argv[2]);
    }
    if (argc >= 2 && strcmp(argv[1], "unit") == 0) {
        unit();
    } else if (argc >= 2 && strcmp(argv[1], "hostile") == 0) {
        hostile();
    } else if (argc >= 3 && strcmp(argv[1], "offline") == 0) {
        offline(argv[2]);
    } else if (argc >= 3 && strcmp(argv[1], "long") == 0) {
        longRun(argv[2], "long2", 1, 6, 12, 0);
        longRun(argv[2], "long4", 3, 20, 4, 0);
        longRun(argv[2], "longfull", 3, 20, 12, 1);
    } else {
        printf("net_feel_test: see the top of tests/port/net_feel_test.c\n");
        return 2;
    }
    return sFailed != 0;
}
