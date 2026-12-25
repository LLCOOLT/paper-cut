/* net_smooth_test: how late another player is drawn online, and how often they are put right, with every part on and
 * with them off (port/include/port/net_smooth.h), on the lines of tools/port/net_delay.py. A player walks about; their
 * places are made, lost, late and out of turn as on the line, and go through the real net_smooth_pc.c; what is drawn
 * is worked out as statesync_pc.c does (placeSpan, drCarry, drFitsOn, playerOut), the turns and the numbers from a seed.
 *
 * The rule it holds: with the parts on, the lateness 95 of 100 frames stay under, and the corrections, are no more than
 * with them off. tests/port/net_smooth_check.py compiles and runs it; no build ships without it. */
#include "port/net_smooth.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FRAME (1000.0 / 60.0)
#define MINUTES 6
#define SEEDS 8
#define GUEST_AHEAD 5000.0 /* the watching game's clock is this far ahead */
#define KEPT 32            /* SAMPLES */
#define FITS 4.0f          /* DR_EPS */
#define CORRECTION 6.0f    /* CORRECT_UNITS */

typedef struct Place {
    uint32_t ms;
    float x, z;
} Place;
typedef struct Packet {
    double due;
    uint32_t by; /* 0 whole; else a place alone (SS_MSG_PLACE): of no use without the whole one made then */
    Place p;
} Packet;
typedef struct Line {
    const char* name;
    double way, jitter, loss; /* ms there, ms, of 1 */
    double hitches;           /* a minute on each of the two devices: a frame of 60 to 150 ms more */
    int slow;                 /* the watching game's frames take twice as long */
} Line;
typedef struct Seen {
    int half, most, fps; /* ms late: half of the frames, 95 of 100 */
    double corrections;  /* a minute */
    double places;       /* sent a second */
} Seen;

static uint32_t sSeed;
static double rnd(void) {
    sSeed ^= sSeed << 13;
    sSeed ^= sSeed >> 17;
    sSeed ^= sSeed << 5;
    return sSeed / 4294967296.0;
}

/* the place carried on from a and b to the moment at */
static Place carried(const Place* a, const Place* b, uint32_t at) {
    const int32_t span = (int32_t)(b->ms - a->ms);
    int32_t past = (int32_t)(at - b->ms);
    Place p = *b;
    if (span > 0 && past > 0) {
        const float t = (float)(span + (past > 750 ? 750 : past)) / (float)span;
        p.x = a->x + (b->x - a->x) * t;
        p.z = a->z + (b->z - a->z) * t;
    }
    return p;
}

static float apart(Place a, Place b) {
    return hypotf(a.x - b.x, a.z - b.z);
}

static Place shown(const Place* h, int n, uint32_t at) {
    int i = n - 1;
    while (i >= 0 && (int32_t)(h[i].ms - at) > 0) {
        i--;
    }
    if (i < 0) {
        return h[0];
    }
    if (i == n - 1) {
        return n > 1 ? carried(&h[n - 2], &h[n - 1], at) : h[i];
    }
    {
        const float t = (float)(at - h[i].ms) / (float)(h[i + 1].ms - h[i].ms);
        Place p = {at, h[i].x + (h[i + 1].x - h[i].x) * t, h[i].z + (h[i + 1].z - h[i].z) * t};
        return p;
    }
}

static int byValue(const void* a, const void* b) {
    return *(const int*)a - *(const int*)b;
}

/* on: this game's parts (portNetSmoothCalm, a place every frame); every: a moving player's places, frames apart */
static Seen play(const Line* l, int calm, int every) {
    static int late[SEEDS * MINUTES * 3600];
    static Packet way[1024];
    int lates = 0, corrections = 0, seed;
    long sentAll = 0;
    Seen r;
    for (seed = 1; seed <= SEEDS; seed++) {
        PortNetSmooth s;
        Place had[KEPT], sent = {0}, before = {0}, me = {0};
        uint32_t whole = 0, wholeBefore = 0;
        double tMe = 0.0, tThem = 0.0, nextStep = 0.0;
        float vx = 0.0f, vz = 0.0f;
        int nWay = 0, nHad = 0, nSent = 0, sentAt = 0, left = 0, f = 0;
        sSeed = (uint32_t)seed * 7919u;
        portNetSmoothReset(&s);
        while (tMe < MINUTES * 60000.0) {
            uint32_t now;
            tMe += FRAME * (l->slow ? 2.0 : 1.0);
            if (rnd() < l->hitches / 3600.0) {
                tMe += 60.0 + rnd() * 90.0;
            }
            /* their game's frames up to now */
            for (; nextStep <= tMe; nextStep += FRAME, f++) {
                int fits = 0, moved;
                if (tThem > nextStep) {
                    continue; /* (their own hitch: no frame) */
                }
                tThem = nextStep;
                if (rnd() < l->hitches / 3600.0) {
                    tThem += 60.0 + rnd() * 90.0;
                }
                if (left-- <= 0) {
                    const double a = rnd() * 6.2831853;
                    const float v = rnd() < 0.3 ? 0.0f : 2.0f;
                    vx = v * (float)cos(a);
                    vz = v * (float)sin(a);
                    left = 40 + (int)(rnd() * 40.0);
                }
                me.x += vx;
                me.z += vz;
                me.ms = (uint32_t)nextStep;
                moved = nSent == 0 || me.x != sent.x || me.z != sent.z;
                if (nSent > 1) {
                    fits = apart(carried(&before, &sent, me.ms), me) < FITS;
                }
                if (nSent < 2 || !fits || (moved && f - sentAt >= every) || (!moved && me.ms - sent.ms > 250u)) {
                    if (rnd() >= l->loss) {
                        way[nWay].due = nextStep + l->way + rnd() * l->jitter;
                        way[nWay].by = every == 1 && me.ms - whole < 29u ? wholeBefore : 0;
                        way[nWay++].p = me;
                    }
                    if (every != 1 || me.ms - whole >= 29u) {
                        wholeBefore = whole; /* (placeSend: by the one before the last, so one lost loses one place) */
                        whole = me.ms;
                    }
                    before = sent;
                    sent = me;
                    sentAt = f;
                    nSent++;
                    sentAll++;
                }
            }
            now = (uint32_t)(tMe + GUEST_AHEAD);
            for (;;) {
                int i, first = -1;
                Place p, was = {0};
                uint32_t by;
                uint32_t at;
                for (i = 0; i < nWay; i++) {
                    if (way[i].due <= tMe && (first < 0 || way[i].due < way[first].due)) {
                        first = i;
                    }
                }
                if (first < 0) {
                    break;
                }
                p = way[first].p;
                by = way[first].by;
                way[first] = way[--nWay];
                if (nHad > 0 && (int32_t)(p.ms - had[nHad - 1].ms) <= 0) {
                    continue; /* (older than one that came) */
                }
                if (by != 0) {
                    for (i = 0; i < nHad && had[i].ms != by; i++) {
                    }
                    if (i == nHad) {
                        continue;
                    }
                }
                {
                    const Place* b = nHad > 0 ? &had[nHad - 1] : NULL;
                    const int turned = b != NULL && p.ms - b->ms <= 120u &&
                                       apart(nHad > 1 ? carried(&had[nHad - 2], b, p.ms) : *b, p) >= FITS;
                    portNetSmoothAdd(&s, now, (int32_t)(now - (turned ? b->ms : p.ms)));
                }
                at = portNetSmoothHeldAt(&s, now) - (uint32_t)portNetSmoothNow(&s);
                if (nHad > 0) {
                    was = shown(had, nHad, at);
                }
                if (nHad == KEPT) {
                    memmove(had, had + 1, sizeof(had) - sizeof(had[0]));
                    nHad--;
                }
                had[nHad++] = p;
                corrections += nHad > 2 && apart(was, shown(had, nHad, at)) > CORRECTION;
            }
            portNetSmoothCalm(&s, calm);
            portNetSmoothStep(&s, now, 400, 0);
            if (nHad > 1 && tMe > 10000.0) {
                late[lates++] = portNetSmoothNow(&s) - (int)GUEST_AHEAD;
            }
        }
    }
    qsort(late, (size_t)lates, sizeof(late[0]), byValue);
    r.half = late[lates / 2];
    r.most = late[lates * 95 / 100];
    r.fps = lates / (SEEDS * MINUTES * 60);
    r.corrections = (double)corrections / (SEEDS * MINUTES);
    r.places = (double)sentAll / (SEEDS * MINUTES * 60.0);
    return r;
}

static void say(const char* what, Seen r) {
    printf("  %-34s %3d ms late, 95 of 100 under %3d; %5.1f corrections a minute; %2.0f places a second\n", what, r.half,
           r.most, r.corrections, r.places);
}

/* a player runs to and fro at 0.12 units a ms; its game's frames are 17 ms apart, but now and then it stands and then
   catches up with frames 2 ms apart, a step each. How far off its way it is drawn, carried on for 100 ms from each of its
   places: by the last two places, by the rule (that both ends of a line carry on alike: net_carry_test.c) */
static int carriedFar(void) {
    enum { N = 20000 };
    static uint32_t ms[N];
    static float x[N];
    float worst[2] = {0.0f, 0.0f};
    uint32_t t = 1000;
    int i, k, way = 1, owed = 0, bad = 0;
    for (i = 0; i < N; i++) {
        if (i % 97 == 50) {
            t += 150, owed = 8;
        } else {
            t += owed > 0 ? 2 : 17;
            owed -= owed > 0;
        }
        way = i % 211 == 0 ? -way : way;
        ms[i] = t;
        x[i] = (i > 0 ? x[i - 1] : 0.0f) + 2.0f * (float)way;
    }
    for (i = 32; i < N - 60; i++) {
        uint32_t back[32];
        float least = x[i], most = x[i];
        int from[2];
        for (k = 0; k < 32; k++) {
            back[k] = ms[i - k];
        }
        for (k = i - 60; k < i + 60; k++) {
            least = k >= 0 && x[k] < least ? x[k] : least;
            most = k >= 0 && x[k] > most ? x[k] : most;
        }
        from[0] = 1;
        from[1] = portNetCarryFrom(back, 32);
        for (k = 0; k < 2; k++) {
            const float f = from[k] > 0 ? 100.0f / (float)(ms[i] - ms[i - from[k]]) : 0.0f;
            const float at = x[i] + (x[i] - x[i - from[k]]) * f;
            const float off = at > most ? at - most : at < least ? least - at : 0.0f;
            worst[k] = off > worst[k] ? off : worst[k];
        }
    }
    printf("carried on 100 ms past the newest place, at most off its way: %.0f units by the last two places, %.0f by the rule\n",
           (double)worst[0], (double)worst[1]);
    bad += !(worst[1] < 45.0f && worst[0] > 2.0f * worst[1]);
    {
        static const uint32_t apart[] = {1000, 983, 966, 949, 932}, near2[] = {1000, 998}, near3[] = {1000, 998, 980};
        static const uint32_t caught[] = {1000, 998, 996, 994, 992, 850}, turn[] = {1000, 983, 500};
        float t = 0.0f;
        bad += portNetCarryFrom(apart, 5) != 1 || portNetCarryFrom(apart, 1) != 0 || portNetCarryFrom(near2, 2) != 0 ||
               portNetCarryFrom(near3, 3) != 0 || portNetCarryFrom(apart, 0) != 0 || portNetCarryFrom(caught, 6) != 5 ||
               portNetCarryFrom(turn, 3) != 1;
        /* (a frame is a frame, 14 ms or 19 by its clock; and no further on than told, never back) */
        bad += !portNetCarryTo(986, 1000, 1050, 750, &t) || fabsf(t - 4.0f) > 0.001f || !portNetCarryTo(900, 1000, 9000, 750, &t) ||
               fabsf(t - 8.5f) > 0.001f || portNetCarryTo(986, 1000, 1000, 750, &t) || portNetCarryTo(1000, 1000, 1050, 750, &t);
    }
    if (bad) {
        printf("  FAIL: carried on by a wrong place\n");
    }
    return bad;
}

int main(void) {
    /* (the way there: half the round trip and 10 ms of the games' own) */
    static const Line kLines[] = {
        {"good", 30, 4, 0.0, 0, 0},          {"far", 75, 20, 0.05, 0, 0},
        {"far, hitching", 75, 20, 0.05, 6, 0}, {"far, hitching badly", 75, 20, 0.05, 20, 0},
        {"good, hitching", 30, 4, 0.0, 6, 0}, {"far, a slow device", 75, 20, 0.05, 6, 1},
    };
    int bad = 0;
    size_t i;
    for (i = 0; i < sizeof(kLines) / sizeof(kLines[0]); i++) {
        const Seen off = play(&kLines[i], 0, 2), on = play(&kLines[i], 1, 1), less = play(&kLines[i], 1, 2);
        printf("%s\n", kLines[i].name);
        say("off", off);
        say("on", on);
        say("on, the line full (every second)", less);
        if (on.most > off.most || on.corrections > off.corrections || less.most > off.most) {
            printf("  FAIL: later, or put right more often, than with the parts off\n");
            bad++;
        }
    }
    bad += carriedFar();
    printf("net_smooth_test: %s\n", bad ? "FAILED" : "ok");
    return bad != 0;
}
