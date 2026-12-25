/* The direct connection's messages as what changed (port/src/common/online_delta_pc.c), without a game: lost, doubled, late
   and broken packets; what comes out is the message that went in, or nothing. tests/port/online_delta_check.py */
#include "port/online_delta.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int sFailed;
#define CHECK(c)                                                \
    do {                                                        \
        if (!(c)) {                                             \
            if (sFailed++ < 20) {                               \
                printf("FAIL line %d: %s\n", __LINE__, #c);     \
            }                                                   \
        }                                                       \
    } while (0)

static unsigned rnd(unsigned n) {
    static unsigned long long x = 88172645463325252ull;
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    return (unsigned)(x >> 11) % n;
}

#define NPCS 22
#define NPC 116
#define LEN (1 + 20 + NPCS * NPC + 8)
typedef struct Sent {
    unsigned long long due;
    uint64_t packet;
    size_t n;
    int at; /* which message */
    uint8_t d[PORT_DELTA_ROOM(LEN)];
} Sent;

/* a town's list: names and looks as text, six of them walking */
static void town(uint8_t* m, int t) {
    int i;
    float f;
    unsigned v = (unsigned)t * 50;
    memset(m, 0, LEN);
    m[0] = 11;
    memcpy(m + 1, "gor_01", 6);
    m[17] = NPCS;
    for (i = 0; i < NPCS; i++) {
        uint8_t* p = m + 21 + i * NPC;
        const int walks = i < 6;
        snprintf((char*)p, 32, "npc_of_the_square_%d", i);
        f = 10.0f * (float)i + (walks ? 0.73f * (float)t : 0.0f);
        memcpy(p + 32, &f, 4);
        f = 3.0f * (float)i - (walks ? 0.31f * (float)t : 0.0f);
        memcpy(p + 40, &f, 4);
        snprintf((char*)p + 48, 32, walks && t / 40 % 2 ? "W_1" : "S_1");
        snprintf((char*)p + 84, 32, "c_hito_%d", i);
    }
    memcpy(m + LEN - 8, &v, 4);
}

/* a minute of them over a line that loses, delays and doubles; `again`: the side that takes them begins anew half way
   through and the other doesn't know. The other hears each 150 ms, by the same line, what came */
static void line(int loss, int rtt, int jitter, int every, int again, int* bytes, int* came, int* missedN) {
    PortDelta *a = portDeltaNew(), *b = portDeltaNew();
    static Sent way[512];
    static uint8_t m[LEN], want[LEN], got[PORT_DELTA_MOST];
    struct {
        unsigned long long due;
        uint64_t top, seen;
        int missed;
    } ack[64];
    int n = 0, t = 0, i, last = -1, acks = 0, told = 0, wrong = 0;
    uint64_t packet = 0, top = 0, seen = 0;
    unsigned long long now;
    *bytes = *came = *missedN = 0;
    for (now = 1; now < 60000; now++) {
        if (again && now == 30000) {
            portDeltaReset(b);
        }
        if (now % (unsigned)every == 0) {
            Sent* s = &way[n];
            int mark, c;
            town(m, t);
            s->n = portDeltaPut(a, 7, m, LEN, now, s->d, &mark);
            CHECK(s->n > 0 && s->n <= sizeof(s->d));
            s->packet = ++packet;
            s->at = t++;
            portDeltaWent(a, mark, packet, packet);
            *bytes += (int)s->n;
            s->due = now + (unsigned)(rtt / 2) + rnd((unsigned)jitter + 1);
            c = rnd(100) >= (unsigned)loss;
            if (c && rnd(50) == 0) {
                way[n + 1] = *s; /* (twice) */
                way[n + 1].due += 30;
                c = 2;
            }
            n += c;
            CHECK(n < 510);
        }
        for (i = 0; i < n; i++) {
            if (way[i].due <= now) {
                int missed;
                const size_t k = portDeltaTake(b, way[i].d, way[i].n, got, sizeof(got), &missed);
                *missedN += missed;
                if (k != 0) {
                    town(want, way[i].at);
                    wrong += k != LEN || memcmp(got, want, LEN) != 0;
                    ++*came;
                    last = way[i].at > last ? way[i].at : last;
                }
                if (way[i].packet > top) {
                    const uint64_t up = way[i].packet - top;
                    seen = (up >= 64 ? 0 : seen << up) | (top != 0 && up <= 64 ? 1ull << (up - 1) : 0);
                    top = way[i].packet;
                } else if (way[i].packet < top && top - 1 - way[i].packet < 64) {
                    seen |= 1ull << (top - 1 - way[i].packet);
                }
                way[i--] = way[--n];
            }
        }
        if (now % 150 == 0 && top != 0 && rnd(100) >= (unsigned)loss && acks < 64) {
            ack[acks].due = now + (unsigned)(rtt / 2) + rnd((unsigned)jitter + 1);
            ack[acks].top = top;
            ack[acks].seen = seen;
            ack[acks++].missed = *missedN;
        }
        for (i = 0; i < acks; i++) {
            if (ack[i].due <= now) {
                if (ack[i].missed > told) {
                    told = ack[i].missed;
                    portDeltaForget(a, now, (unsigned)rtt + 200);
                }
                portDeltaThere(a, ack[i].top, ack[i].seen);
                ack[i--] = ack[--acks];
            }
        }
    }
    CHECK(wrong == 0);
    CHECK(last >= t - 80);
    CHECK(again || *missedN == 0); /* (the earlier one is always held) */
    *bytes /= t;
    *came = *came * 100 / t;
    portDeltaFree(a);
    portDeltaFree(b);
}

/* the other game stands for `ms`: what goes on meanwhile stays small (it was whole again after a second), and its first
   packets make their messages at once */
static void stands(unsigned ms) {
    PortDelta *a = portDeltaNew(), *b = portDeltaNew();
    static uint8_t m[LEN], got[PORT_DELTA_MOST], d[PORT_DELTA_ROOM(LEN)];
    unsigned long long now;
    size_t most = 0;
    int t, missed, mark;
    for (t = 0; t < 40 + (int)ms / 50 + 40; t++) {
        const int there = t < 40 || t >= 40 + (int)ms / 50;
        size_t n;
        now = 1000u + (unsigned)t * 50u;
        town(m, t);
        n = portDeltaPut(a, 7, m, LEN, now, d, &mark);
        portDeltaWent(a, mark, (uint64_t)t + 1, (uint64_t)t + 1);
        most = t > 2 && n > most ? n : most;
        if (there) {
            CHECK(portDeltaTake(b, d, n, got, sizeof(got), &missed) == LEN && !missed && memcmp(got, m, LEN) == 0);
            portDeltaThere(a, (uint64_t)t + 1, 0);
        }
    }
    printf("  the other game stands %u ms: at most %u bytes\n", ms, (unsigned)most);
    CHECK(most < 200);
    portDeltaFree(a);
    portDeltaFree(b);
}

static void keys(void) {
    /* more keys than places, and lengths that change: still the same messages */
    PortDelta *a = portDeltaNew(), *b = portDeltaNew();
    static uint8_t m[3000], got[PORT_DELTA_MOST], d[PORT_DELTA_ROOM(3000)];
    uint64_t packet = 0;
    int i, missed;
    for (i = 0; i < 60000; i++) {
        const unsigned key = 1 + rnd(PORT_DELTA_KEYS + 20);
        const size_t n = 1 + rnd(rnd(8) ? 200 : 3000);
        size_t k, j, len;
        int mark;
        memset(m, (int)key, n);
        for (j = rnd(20); j > 0; j--) {
            m[rnd((unsigned)n)] = (uint8_t)rnd(256);
        }
        if (rnd(20) == 0) {
            for (j = 0; j < n; j++) {
                m[j] = (uint8_t)(j % 4 ? key : rnd(256)); /* (the most runs there can be) */
            }
        }
        len = portDeltaPut(a, key, m, n, (unsigned long long)i * 7 + 1, d, &mark);
        CHECK(len > 0 && len <= PORT_DELTA_ROOM(n));
        packet++;
        portDeltaWent(a, mark, packet, packet);
        if (rnd(10) == 0) {
            continue;
        }
        k = portDeltaTake(b, d, len, got, sizeof(got), &missed);
        CHECK(k == n && memcmp(got, m, n) == 0 && !missed);
        portDeltaThere(a, packet, 0);
    }
    /* a message in several packets is there when each of them is */
    {
        int mark;
        size_t len;
        portDeltaReset(a);
        portDeltaReset(b);
        memset(m, 9, 500);
        (void)portDeltaPut(a, 5, m, 500, 1, d, &mark);
        portDeltaWent(a, mark, 10, 12);
        portDeltaThere(a, 12, 2);
        len = portDeltaPut(a, 5, m, 500, 2, d, &mark);
        CHECK(len > 400);
        portDeltaThere(a, 13, 3);
        len = portDeltaPut(a, 5, m, 500, 3, d, &mark);
        CHECK(len == PORT_DELTA_HEAD - 2);
        /* its earlier one never came: nothing is made of it, and that is said */
        CHECK(portDeltaTake(b, d, len, got, sizeof(got), &missed) == 0 && missed);
        portDeltaForget(a, 4, 300);
        len = portDeltaPut(a, 5, m, 500, 4, d, &mark);
        CHECK(portDeltaTake(b, d, len, got, sizeof(got), &missed) == 500 && !missed && memcmp(got, m, 500) == 0);
        d[len - 1] ^= 1;
        CHECK(portDeltaTake(b, d, len, got, sizeof(got), &missed) == 0 && missed); /* (a wrong check) */
    }
    /* anything at all may come: nothing is read or written past its end (with --sanitize) */
    for (i = 0; i < 400000; i++) {
        const size_t n = 1 + rnd(80);
        uint8_t* tight = (uint8_t*)malloc(n);
        size_t j;
        for (j = 0; j < n; j++) {
            tight[j] = (uint8_t)rnd(rnd(3) ? 8 : 256);
        }
        CHECK(portDeltaTake(b, tight, n, got, 1 + rnd(sizeof(got)), &missed) <= PORT_DELTA_MOST);
        free(tight);
    }
    CHECK(portDeltaPut(a, 5, m, PORT_DELTA_MOST + 1, 1, d, &i) == 0 && portDeltaPut(NULL, 5, m, 5, 1, d, &i) == 0);
    portDeltaFree(a);
    portDeltaFree(b);
}

int main(void) {
    static const int k[][5] = {{0, 40, 0, 50, 0},    {1, 80, 5, 50, 0},   {5, 150, 20, 50, 0},   {20, 300, 60, 50, 0},
                               {5, 150, 60, 17, 0},  {40, 600, 200, 17, 0}, {5, 150, 60, 50, 1}, {20, 300, 200, 17, 1}};
    size_t i;
    for (i = 0; i < sizeof(k) / sizeof(k[0]); i++) {
        int bytes, came, missed;
        line(k[i][0], k[i][1], k[i][2], k[i][3], k[i][4], &bytes, &came, &missed);
        printf("  a town's list of %d bytes, %d%% lost, %d ms there and back, up to %d ms late, one each %d ms%s: %d bytes, "
               "%d%% came, %d not made\n",
               LEN, k[i][0], k[i][1], k[i][2], k[i][3], k[i][4] ? ", a new start half way" : "", bytes, came, missed);
        CHECK(bytes < LEN / 4);
    }
    stands(900);
    stands(9000);
    keys();
    printf(sFailed ? "online_delta_test: %d FAILED\n" : "online_delta_test: ok\n", sFailed);
    return sFailed != 0;
}
