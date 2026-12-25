/* seen_past_test: a guest's touch judged by the enemies where that guest saw them (port/include/port/seen_past.h), without a
 * game: enemies walking in the host's game, a guest's character among them, the enemies' lists, the host's Mario's places and
 * the character's words over a made-up line, each side drawn by the game's own net_smooth_pc.c and npc_smooth_pc.c. How much
 * of the time that either game has the two touching do both have it? Judged as before, and as the guest saw it.
 *
 *   clang -O2 -std=gnu11 -Iport/include tests/port/seen_past_test.c port/src/common/{seen_past,npc_smooth,net_smooth}_pc.c -o t
 *   t [HOST.txt GUEST.txt ...]     also with the walks of two games' traces ($TTYD_NPC_TRACE): the host's enemies, the guest's
 *                                  own character, their sizes; the line is the made-up one, not that run's */
#include "port/net_smooth.h"
#include "port/npc_smooth.h"
#include "port/seen_past.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int sFailures;
#define CHECK(c)                                                          \
    do {                                                                  \
        if (!(c)) {                                                       \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);           \
            sFailures++;                                                  \
        }                                                                 \
    } while (0)

static uint32_t sSeed = 12345;
static uint32_t rnd(void) {
    sSeed ^= sSeed << 13;
    sSeed ^= sSeed >> 17;
    sSeed ^= sSeed << 5;
    return sSeed;
}
static double frnd(void) {
    return (double)(rnd() & 0xFFFFFF) / (double)0x1000000;
}

/* ---- the walks: places every 16 ms or so ---- */

#define FOES 8
#define STEPS 40000
typedef struct Walk {
    int n;
    int t[STEPS];
    float p[STEPS][3];
    float width, height;
    char name[32];
} Walk;
static Walk sFoe[FOES], sMe;
static int sFoes, sEnd;

static void walkAt(const Walk* w, double t, float p[3]) {
    int lo = 0, hi = w->n - 1, k;
    float f;
    while (hi - lo > 1) {
        const int m = (lo + hi) / 2;
        if (w->t[m] <= t) {
            lo = m;
        } else {
            hi = m;
        }
    }
    f = w->t[hi] > w->t[lo] ? (float)((t - w->t[lo]) / (w->t[hi] - w->t[lo])) : 0.0f;
    f = f < 0.0f ? 0.0f : f > 1.0f ? 1.0f : f;
    for (k = 0; k < 3; k++) {
        p[k] = w->p[lo][k] + (w->p[hi][k] - w->p[lo][k]) * f;
    }
}

static void put(Walk* w, int t, float x, float y, float z) {
    if (w->n < STEPS && (w->n == 0 || t > w->t[w->n - 1])) {
        w->t[w->n] = t;
        w->p[w->n][0] = x, w->p[w->n][1] = y, w->p[w->n][2] = z;
        w->n++;
    }
}

/* made up: three that chase somebody running to and fro, turning late as the game's do, and one flying to and fro */
static void walksMade(void) {
    float x[4] = {-150, 150, 80, 0}, z[4] = {0, 60, -90, 40}, vx[4] = {0}, vz[4] = {0}, mx = 0, mz = 0, tx = 100, tz = 0;
    int i, f;
    memset(sFoe, 0, sizeof(sFoe));
    memset(&sMe, 0, sizeof(sMe));
    sFoes = 4;
    sMe.width = 24, sMe.height = 30;
    for (i = 0; i < sFoes; i++) {
        snprintf(sFoe[i].name, 32, "foe_%d", i);
        sFoe[i].width = i == 2 ? 50 : 30;
        sFoe[i].height = 30;
    }
    for (f = 0; f < 60 * 180; f++) {
        const int t = f * 1000 / 60;
        float dx = tx - mx, dz = tz - mz, d = sqrtf(dx * dx + dz * dz);
        if (d < 5 || rnd() % 90 == 0) {
            tx = (float)(frnd() * 400 - 200), tz = (float)(frnd() * 200 - 100);
        } else {
            mx += dx / d * 3.5f, mz += dz / d * 3.5f;
        }
        put(&sMe, t, mx, 0, mz);
        for (i = 0; i < sFoes; i++) {
            const float s = i == 1 ? 6.0f : 3.0f;
            dx = (i == 3 ? 150.0f * sinf((float)f / 50.0f) : mx) - x[i];
            dz = (i == 3 ? 0.0f : mz) - z[i];
            d = sqrtf(dx * dx + dz * dz) + 0.01f;
            vx[i] = vx[i] * 0.95f + dx / d * s * 0.05f, vz[i] = vz[i] * 0.95f + dz / d * s * 0.05f;
            x[i] += vx[i], z[i] += vz[i];
            put(&sFoe[i], t, x[i], i == 3 ? 20.0f + 15.0f * sinf((float)f / 20.0f) : 0.0f, z[i]);
        }
    }
    sEnd = 60 * 180 * 1000 / 60;
}

static int walksRead(const char* host, const char* guest) {
    static char line[512];
    int pass, i;
    unsigned long long t0 = 0, t = 0;
    memset(sFoe, 0, sizeof(sFoe));
    memset(&sMe, 0, sizeof(sMe));
    sFoes = 0;
    for (pass = 0; pass < 2; pass++) {
        FILE* f = fopen(pass ? guest : host, "r");
        if (f == NULL) {
            printf("FAIL no %s\n", pass ? guest : host);
            sFailures++;
            return 0;
        }
        while (fgets(line, sizeof(line), f) != NULL) {
            char name[64], anim[64];
            float x, y, z, w, h;
            int fl;
            if (sscanf(line, "F %llu", &t) == 1) {
                t0 = t0 == 0 ? t : t0;
            } else if (pass && sscanf(line, "P 0 %f %f %f %f %f", &x, &y, &z, &w, &h) == 5) {
                put(&sMe, (int)(t - t0), x, y, z);
                sMe.width = w, sMe.height = h;
            } else if (!pass && sscanf(line, "N %31s %f %f %f %d %31s %f %f", name, &x, &y, &z, &fl, anim, &w, &h) == 8 && (fl & 4)) {
                for (i = 0; i < sFoes && strcmp(sFoe[i].name, name) != 0; i++) {
                }
                if (i == sFoes && sFoes < FOES) {
                    snprintf(sFoe[sFoes++].name, 32, "%s", name);
                }
                if (i < sFoes) {
                    put(&sFoe[i], (int)(t - t0), x, y, z);
                    sFoe[i].width = w, sFoe[i].height = h;
                }
            }
        }
        fclose(f);
    }
    sEnd = sMe.n > 0 ? sMe.t[sMe.n - 1] : 0;
    return sFoes > 0 && sMe.n > 100;
}

/* ---- the line ---- */

typedef struct Line {
    const char* name;
    int ws, rtt, jitter, loss, hostFps;
    double least; /* the touching time both must have, % */
    int stall;    /* nothing comes through for this long (ms), every STALL_EVERY */
} Line;
#define STALL_EVERY 9000

enum { MARIO = 1, LIST, OWN };
typedef struct Packet {
    double due;
    int kind;
    uint32_t ms, number, drawn;
    float at[3];
    PortNpcPlace e[FOES];
} Packet;
#define QUEUE 1024
static Packet sQ[QUEUE];
static double sLast[2];

static void sendTo(const Line* l, int up, double t, const Packet* p) {
    double due = t + l->rtt / 2.0 + frnd() * l->jitter;
    const int gone = (int)(rnd() % 100) < l->loss;
    const double into = fmod(due, STALL_EVERY);
    int i;
    if (l->stall && into < l->stall) {
        due += l->stall - into; /* (all of it at once when the line is back) */
    }
    if (l->ws) {
        due += gone ? l->rtt + 50.0 : 0.0;
        due = due < sLast[up] ? sLast[up] : due;
        sLast[up] = due;
    } else if (gone) {
        return;
    }
    for (i = 0; i < QUEUE; i++) {
        if (sQ[i].kind == 0) {
            sQ[i] = *p;
            sQ[i].due = due;
            return;
        }
    }
    printf("FAIL the queue is full\n");
    exit(1);
}

static int touching(const float a[3], const float b[3], const Walk* foe) {
    const float dx = a[0] - b[0], dz = a[2] - b[2];
    return sqrtf(dx * dx + dz * dz) <= 0.5f * (sMe.width + foe->width) && a[1] < b[1] + foe->height && a[1] + sMe.height > b[1];
}

/* the touches one by one: when each began and ended, on a screen (by the guest's time) */
#define TOUCHES 4096
#define APART_MS 250  /* closer together: one touch */
#define PAIR_MS 150   /* this far apart they're still the same touch */
typedef struct Touches {
    int n;
    double from[TOUCHES], to[TOUCHES], start[TOUCHES], off[TOUCHES], began[TOUCHES];
} Touches;
static Touches sScreen[FOES], sJudged[2][FOES];

/* a frame with the two touching at t; now: the host's clock then; off: how far the enemy is put back */
static void touchAdd(Touches* c, double t, double now, double off) {
    if (c->n > 0 && t - c->to[c->n - 1] <= APART_MS) {
        c->to[c->n - 1] = t > c->to[c->n - 1] ? t : c->to[c->n - 1];
    } else if (c->n < TOUCHES) {
        c->from[c->n] = c->to[c->n] = t;
        c->began[c->n] = now;
        c->off[c->n++] = off;
    }
}

/* how many of a have none of b's beside them, of those from a time on */
static int touchAlone(const Touches* a, const Touches* b, double from, double to, int* all) {
    int i, k, n = 0;
    for (i = 0; i < a->n; i++) {
        if (a->from[i] < from || a->to[i] > to) {
            continue;
        }
        ++*all;
        for (k = 0; k < b->n && !(b->from[k] <= a->to[i] + PAIR_MS && b->to[k] >= a->from[i] - PAIR_MS); k++) {
        }
        n += k == b->n;
    }
    return n;
}

/* what the guest's screen had, by the guest's time: touching or not, a bit an enemy */
#define SAW 8192
static struct {
    double t;
    unsigned on;
} sSaw[SAW];
static int sSawN;

static unsigned sawAt(double t) {
    int i;
    for (i = 0; i < SAW && i < sSawN; i++) {
        const int k = (sSawN - 1 - i) % SAW;
        if (sSaw[k].t <= t) {
            return sSaw[k].on;
        }
    }
    return 0;
}

typedef struct Own {
    uint32_t ms, drawn;
    float at[3];
} Own;

static void lineRun(const Line* l, const char* walks) {
    static PortNpcSmooth s;
    static PortSeenPast past;
    PortSeenLag seat = {0};
    PortNetSmooth mario, own;
    static Own h[256];
    const uint32_t host0 = 4294900000u, guest0 = 777777u; /* (the host's clock goes round) */
    double t, nextHost = 0.0, nextGuest = 5.0, lagSum = 0.0, wantSum = 0.0, heard = 0.0;
    uint32_t number = 100, prevMario = 0, prevOwn = 0;
    long f = 0, judged = 0;
    int hn = 0, i, k;
    unsigned long both[2] = {0}, saw[2] = {0}, counted[2] = {0};

    memset(sQ, 0, sizeof(sQ));
    memset(sScreen, 0, sizeof(sScreen));
    memset(sJudged, 0, sizeof(sJudged));
    sLast[0] = sLast[1] = 0.0;
    sSawN = 0;
    portNpcSmoothReset(&s);
    portSeenPastReset(&past);
    portNetSmoothReset(&mario);
    portNetSmoothReset(&own);
    for (t = 0.0; t < sEnd - 1000; t += 1.0) {
        for (;;) {
            int best = -1;
            for (i = 0; i < QUEUE; i++) {
                if (sQ[i].kind != 0 && sQ[i].due <= t && (best < 0 || sQ[i].due < sQ[best].due)) {
                    best = i;
                }
            }
            if (best < 0) {
                break;
            }
            {
                const Packet* q = &sQ[best];
                if (q->kind == MARIO && (prevMario == 0 || (int32_t)(q->ms - prevMario) > 0)) {
                    const uint32_t now = guest0 + (uint32_t)t;
                    portNetSmoothAdd(&mario, now, (int32_t)(now - (prevMario != 0 && q->ms - prevMario <= 120 ? prevMario : q->ms)));
                    prevMario = q->ms;
                } else if (q->kind == LIST) {
                    const PortNpcList in = {1, 7, q->ms, q->number, 0, 1, (uint32_t)sFoes, q->e};
                    portNpcSmoothTake(&s, guest0 + (uint32_t)t, &in);
                } else if (q->kind == OWN && (prevOwn == 0 || (int32_t)(q->ms - prevOwn) > 0)) {
                    const uint32_t now = host0 + (uint32_t)t;
                    portNetSmoothAdd(&own, now, (int32_t)(now - (prevOwn != 0 && q->ms - prevOwn <= 120 ? prevOwn : q->ms)));
                    prevOwn = q->ms;
                    heard = t;
                    h[hn % 256].ms = q->ms, h[hn % 256].drawn = q->drawn;
                    memcpy(h[hn++ % 256].at, q->at, sizeof(q->at));
                }
            }
            sQ[best].kind = 0;
        }
        if (t >= nextGuest) {
            const uint32_t now = guest0 + (uint32_t)t;
            Packet p;
            float me[3];
            nextGuest += 1000.0 / 60.0;
            walkAt(&sMe, t, me);
            portNetSmoothCalm(&mario, 1);
            portNpcSmoothFrame(&s, now, now - (uint32_t)portNetSmoothStep(&mario, now, 400, 0), NULL, NULL);
            sSaw[sSawN % SAW].t = t;
            sSaw[sSawN % SAW].on = 0;
            for (i = 0; i < sFoes && s.framed; i++) {
                const PortNpcDraw* d = portNpcSmoothFind(&s, sFoe[i].name);
                if (d != NULL) {
                    const float at[3] = {d->x, d->y, d->z};
                    if (touching(me, at, &sFoe[i])) {
                        sSaw[sSawN % SAW].on |= 1u << i;
                        touchAdd(&sScreen[i], t, t, 0.0);
                    }
                }
            }
            sSawN++;
            memset(&p, 0, sizeof(p));
            p.kind = OWN;
            p.ms = now;
            p.drawn = s.framed ? s.at - now : 0;
            memcpy(p.at, me, sizeof(me));
            sendTo(l, 1, t, &p);
        }
        if (t >= nextHost) {
            const uint32_t now = host0 + (uint32_t)t;
            static PortSeenFoe foe[FOES];
            Packet p;
            nextHost += 1000.0 / l->hostFps;
            f++;
            for (i = 0; i < sFoes; i++) {
                foe[i].id = (uint32_t)i + 1;
                foe[i].alive = 1;
                walkAt(&sFoe[i], t, foe[i].p);
            }
            portSeenPastRecord(&past, now, 1, foe, sFoes);
            memset(&p, 0, sizeof(p));
            p.kind = MARIO;
            p.ms = now;
            sendTo(l, 0, t, &p);
            if (f % 3 == 0) {
                p.kind = LIST;
                p.number = ++number;
                for (i = 0; i < sFoes; i++) {
                    snprintf(p.e[i].name, 32, "%s", sFoe[i].name);
                    snprintf(p.e[i].anim, 32, "W_1");
                    p.e[i].x = foe[i].p[0], p.e[i].y = foe[i].p[1], p.e[i].z = foe[i].p[2];
                }
                sendTo(l, 0, t, &p);
            }
            if (hn > 1) {
                const uint32_t at = now - (uint32_t)portNetSmoothStep(&own, now, 400, 0);
                const Own *a = NULL, *b = NULL;
                float me[3];
                uint32_t drawn;
                int lag;
                portNetSmoothCalm(&own, 1);
                for (i = 0; i < 200 && i < hn; i++) {
                    const Own* o = &h[(hn - 1 - i) % 256];
                    if ((int32_t)(o->ms - at) <= 0) {
                        a = o;
                        break;
                    }
                    b = o;
                }
                if (a == NULL || t < 3000) {
                    continue;
                }
                memcpy(me, a->at, sizeof(me));
                drawn = a->drawn;
                if (b != NULL) {
                    const float u = (float)(at - a->ms) / (float)(b->ms - a->ms);
                    for (k = 0; k < 3; k++) {
                        me[k] += (b->at[k] - a->at[k]) * u;
                    }
                }
                lag = portSeenLag(&seat, now, drawn != 0 ? at + drawn : 0, 1);
                judged++;
                lagSum += lag;
                wantSum += (double)(int32_t)(now - (at + drawn));
                {
                    const unsigned guest = sawAt((double)(int32_t)(at - guest0));
                    for (i = 0; i < sFoes; i++) {
                        float p2[3];
                        int way;
                        if (!portSeenPlace(&past, now, lag, &foe[i], p2)) {
                            memcpy(p2, foe[i].p, sizeof(p2));
                        }
                        for (way = 0; way < 2; way++) {
                            const int there = !(way && portSeenQuiet((uint32_t)(t - heard), 0)) &&
                                              touching(me, way ? p2 : foe[i].p, &sFoe[i]), here = guest >> i & 1;
                            if (there) {
                                const float dx = p2[0] - foe[i].p[0], dz = p2[2] - foe[i].p[2];
                                touchAdd(&sJudged[way][i], (double)(int32_t)(at - guest0), t, way ? sqrtf(dx * dx + dz * dz) : 0.0);
                            }
                            both[way] += (unsigned long)(there && here);
                            saw[way] += (unsigned long)(!there && here);
                            counted[way] += (unsigned long)(there && !here);
                        }
                    }
                }
            }
        }
    }
    {
        double part[2];
        int way;
        for (way = 0; way < 2; way++) {
            const unsigned long all = both[way] + saw[way] + counted[way];
            part[way] = all ? 100.0 * (double)both[way] / (double)all : 0.0;
        }
        printf("%-9s %-26s judged %3.0f ms back (%3.0f needed) | touching in both games: %5.1f%% -> %5.1f%% | screen only %4.1f s -> %4.1f, "
               "host only %4.1f -> %4.1f\n", walks, l->name, lagSum / (double)judged, wantSum / (double)judged, part[0], part[1],
               (double)saw[0] / l->hostFps, (double)saw[1] / l->hostFps, (double)counted[0] / l->hostFps,
               (double)counted[1] / l->hostFps);
        for (way = 0; way < 2; way++) {
            int seen = 0, fights = 0, missed = 0, wrong = 0, k2, n = 0;
            double off = 0.0, most = 0.0;
            for (i = 0; i < sFoes; i++) {
                missed += touchAlone(&sScreen[i], &sJudged[way][i], 4000.0, sEnd - 3000.0, &seen);
                wrong += touchAlone(&sJudged[way][i], &sScreen[i], 4000.0, sEnd - 3000.0, &fights);
                for (k2 = 0; k2 < sJudged[way][i].n; k2++, n++) {
                    off += sJudged[way][i].off[k2];
                    most = sJudged[way][i].off[k2] > most ? sJudged[way][i].off[k2] : most;
                }
            }
            printf("  %s: %3d touches on the guest's screen, %3d missed (%4.1f%%) | %3d judged, %3d nobody saw (%4.1f%%) | enemy put back "
                   "%3.0f units, most %3.0f\n", way ? "as seen" : "before ", seen, missed, seen ? 100.0 * missed / seen : 0.0, fights, wrong,
                   fights ? 100.0 * wrong / fights : 0.0, n ? off / n : 0.0, most);
        }
        CHECK(part[1] >= l->least);
        CHECK(part[1] > part[0]);
        CHECK(both[1] > 100);
    }

}

/* ---- the rules ---- */

static void rules(void) {
    static PortSeenPast h;
    PortSeenLag l;
    PortSeenFoe foe[2];
    float p[3];
    uint32_t now = 0xFFFFFF00u;
    int f, lag;
    memset(foe, 0, sizeof(foe));
    foe[0].id = 5, foe[1].id = 6;
    foe[0].alive = foe[1].alive = 1;
    portSeenPastReset(&h);
    memset(&l, 0, sizeof(l));
    for (f = 0; f < 60; f++, now += 16) {
        foe[0].p[0] = (float)f * 2.0f;
        portSeenPastRecord(&h, now, 1, foe, 2);
    }
    now -= 16; /* the newest's */
    /* where it was, between two frames too, over the clock's end */
    CHECK(portSeenPlace(&h, now, 160, &foe[0], p) && fabsf(p[0] - 98.0f) < 0.01f);
    CHECK(portSeenPlace(&h, now, 168, &foe[0], p) && fabsf(p[0] - 97.0f) < 0.01f);
    CHECK(!portSeenPlace(&h, now, 0, &foe[0], p));
    /* never further back than the limit, however old the word; nor at all for one ahead of now or seconds old */
    CHECK(portSeenLag(&l, now, now - 900u, 1) == PORT_SEEN_MOST_MS);
    CHECK(portSeenLag(&l, now, now + 5000u, 1) == 0 && portSeenLag(&l, now, now - 60000u, 1) == 0 && portSeenLag(&l, now, 0, 1) == 0);
    /* a word that hops about: a quarter of the time passing */
    memset(&l, 0, sizeof(l));
    lag = portSeenLag(&l, now, now - 100u, 1);
    CHECK(lag == 100);
    CHECK(portSeenLag(&l, now, now - 300u, 1) == 100); /* (twice in a frame: the same) */
    CHECK(portSeenLag(&l, now + 16u, now + 16u - 300u, 1) == 104 && portSeenLag(&l, now + 32u, now + 32u, 1) == 100);
    CHECK(portSeenLag(&l, now + 48u, now + 48u - 200u, 2) == 200); /* (its words begun anew) */
    /* beaten or gone: nothing in the past brings it back */
    foe[0].alive = 0;
    CHECK(!portSeenPlace(&h, now, 160, &foe[0], p));
    foe[0].alive = 1;
    /* it wasn't there yet, or was dead then */
    foe[1].id = 7;
    CHECK(!portSeenPlace(&h, now, 160, &foe[1], p));
    /* moved by a script: where it is */
    foe[0].p[0] += 500.0f;
    CHECK(!portSeenPlace(&h, now, 160, &foe[0], p));
    foe[0].p[0] -= 500.0f;
    foe[0].p[0] += 90.0f; /* (near, but no walk) */
    portSeenPastRecord(&h, now + 16u, 1, foe, 1);
    CHECK(!portSeenPlace(&h, now + 16u, 160, &foe[0], p));
    CHECK(portSeenPlace(&h, now + 16u, 8, &foe[0], p) == 0);
    now += 16u;
    foe[0].p[0] -= 90.0f;
    /* another room, or back from a battle: nothing from before */
    portSeenPastRecord(&h, now + 16u, 2, foe, 1);
    CHECK(!portSeenPlace(&h, now + 16u, 160, &foe[0], p));
    portSeenPastRecord(&h, now + 32u, 2, foe, 1);
    CHECK(h.frames == 2);
    portSeenPastRecord(&h, now + 9000u, 2, foe, 1);
    CHECK(h.frames == 1);
    /* a host at 240 frames a second still keeps the limit */
    portSeenPastReset(&h);
    for (f = 0; f < 2000; f++) {
        foe[0].p[0] = (float)f * 0.1f;
        portSeenPastRecord(&h, 1000u + (uint32_t)f * 4u, 1, foe, 1);
    }
    CHECK(portSeenPlace(&h, 1000u + 1999u * 4u, PORT_SEEN_MOST_MS, &foe[0], p) && fabsf(foe[0].p[0] - p[0] - 0.1f * PORT_SEEN_MOST_MS / 4.0f) < 0.2f);
    /* the fastest enemies, 6 units a frame, the whole of the limit back */
    portSeenPastReset(&h);
    for (f = 0; f < 100; f++) {
        foe[0].p[0] = (float)f * 6.0f;
        portSeenPastRecord(&h, 1000u + (uint32_t)f * 16u, 1, foe, 1);
    }
    CHECK(portSeenPlace(&h, 1000u + 99u * 16u, 720, &foe[0], p) && fabsf(foe[0].p[0] - p[0] - 270.0f) < 0.1f);
    /* a line that stands still */
    CHECK(!portSeenQuiet(850u, 0) && portSeenQuiet(950u, 0) && !portSeenQuiet(1300u, 1) && portSeenQuiet(1500u, 1));
    CHECK(!portSeenQuiet((uint32_t)-5, 0));
    /* nonsense */
    for (f = 0; f < 200000; f++) {
        PortSeenFoe any[3];
        uint8_t* b = (uint8_t*)any;
        size_t i;
        for (i = 0; i < sizeof(any); i++) {
            b[i] = (uint8_t)rnd();
        }
        portSeenPastRecord(&h, rnd() % 9 ? now += rnd() % 40 : rnd(), rnd() % 50 == 0, any, (int)(rnd() % 6) - 2 > 3 ? 3 : (int)(rnd() % 4));
        lag = portSeenLag(&l, now, rnd() % 3 ? now - rnd() % 500 : rnd(), rnd() % 20 == 0);
        CHECK(lag >= 0 && lag <= PORT_SEEN_MOST_MS);
        portSeenPlace(&h, now, lag, &any[0], p);
    }
}

int main(int argc, char** argv) {
    static const Line kLines[] = {
        {"direct, 40 ms", 0, 40, 4, 0, 60, 80, 0},       {"direct, 150 ms, 5% lost", 0, 150, 20, 5, 60, 80, 0},
        {"relay, 40 ms", 1, 40, 4, 0, 60, 80, 0},        {"relay, 150 ms, 5% lost", 1, 150, 20, 5, 60, 80, 0},
        {"direct, 150 ms, host at 30", 0, 150, 20, 5, 30, 80, 0},
        {"relay, 100 ms, stalls 0.7 s", 1, 100, 10, 0, 60, 60, 700},
        {"relay, 100 ms, stalls 2 s", 1, 100, 10, 0, 60, 50, 2000},
    };
    size_t i;
    int k;
    rules();
    walksMade();
    for (k = 1; k <= argc; k += 2) {
        char what[16] = "made up";
        if (k > 1) {
            if (k - 1 >= argc || !walksRead(argv[k - 2], argv[k - 1])) {
                break;
            }
            snprintf(what, sizeof(what), "trace %d", k / 2);
        }
        for (i = 0; i < sizeof(kLines) / sizeof(kLines[0]); i++) {
            sSeed = 12345u + (uint32_t)i;
            lineRun(&kLines[i], what);
        }
    }
    printf("seen_past_test: %s\n", sFailures ? "FAILED" : "ok");
    return sFailures != 0;
}
