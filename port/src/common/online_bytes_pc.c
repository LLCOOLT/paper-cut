/* What the online play sends, by kind of message (port/online_bytes.h): bytes, how many, and how many of the bytes were the
   same as in the message of that kind before it. For the tests alone. */
#include "port/online_bytes.h"
#include "port/online_line.h"
#include "port/statesync.h"

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define KINDS 1024 /* plain; +256 reliable; +512 passed on by the host; +768 reliable and passed on */
#define KEPT 256   /* the last one of so many keys */
#define KEPT_LEN 2048

typedef struct Kind {
    unsigned long long bytes, same, twin, sent;
    unsigned n;
} Kind;
typedef struct Kept {
    unsigned key;
    int kind, dir, player;
    size_t len;
    uint8_t m[KEPT_LEN];
} Kept;
static struct {
    int every; /* seconds; -1 not asked yet, 0 off */
    unsigned long long since;
    unsigned from;
    Kind kind[2][KINDS];
    unsigned packets[2];
    unsigned long long wire[2];
    Kept* kept;
    int keptAt;
} B = {.every = -1};

static int on(void) {
    if (B.every < 0) {
        const char* v = getenv("TTYD_ONL_BYTES");
        B.every = v != NULL ? atoi(v) : 0;
        B.kept = B.every > 0 ? (Kept*)calloc(KEPT, sizeof(Kept)) : NULL;
        B.every = B.kept != NULL ? B.every : 0;
    }
    return B.every > 0;
}

static int kindOf(const uint8_t* m, size_t n) {
    int k = m[4], base = 0;
    if (k == SS_MSG_REL && n >= 10) {
        k = m[9];
        base = 256;
        if (k == SS_R_FWD && n >= 12) {
            k = m[11];
            base = 768;
        }
    } else if (k == SS_MSG_FWD && n >= 7) {
        k = m[6];
        base = 512;
    }
    return base + k;
}

/* the last one of that kind, player and part */
static Kept* lastOf(int player, int out, int kind, unsigned key) {
    int i;
    for (i = 0; i < KEPT; i++) {
        Kept* k = &B.kept[i];
        if (k->len != 0 && k->key == key && k->kind == kind && k->dir == out && k->player == player) {
            return k;
        }
    }
    i = B.keptAt++ % KEPT;
    memset(&B.kept[i], 0, offsetof(Kept, m));
    B.kept[i].key = key;
    B.kept[i].kind = kind;
    B.kept[i].dir = out;
    B.kept[i].player = player;
    return &B.kept[i];
}

void portBytesMessage(int player, int out, const uint8_t* m, size_t n, size_t sent) {
    Kind* k;
    Kept* was;
    size_t i, same = 0, len;
    int kind;
    if (!on() || n < 5) {
        return;
    }
    out = out != 0;
    kind = kindOf(m, n);
    k = &B.kind[out][kind];
    k->n++;
    k->bytes += n;
    k->sent += sent;
    was = lastOf(player, out, kind, portLineKey(m[4], m + 5, n - 5));
    len = n < KEPT_LEN ? n : KEPT_LEN;
    for (i = 0; i < len && i < was->len; i++) {
        same += m[i] == was->m[i];
    }
    k->same += same;
    k->twin += was->len == len && same + 4 >= len; /* (its clock aside) */
    memcpy(was->m, m, len);
    was->len = len;
}

void portBytesPacket(int player, int out, size_t n) {
    (void)player;
    if (on()) {
        B.packets[out != 0]++;
        B.wire[out != 0] += n;
    }
}

void portBytesRun(unsigned frame, unsigned long long now, int end, void (*say)(const char* fmt, ...)) {
    int d;
    if (!on()) {
        return;
    }
    if (B.since == 0) {
        B.since = now;
        B.from = frame;
    }
    if (!end && now - B.since < (unsigned long long)B.every * 1000) {
        return;
    }
    for (d = 1; d >= 0; d--) {
        unsigned long long all = 0;
        int i;
        for (i = 0; i < KINDS; i++) {
            all += B.kind[d][i].sent;
        }
        say("bytes: %s f%u-%u %llu ms: %llu bytes in %u packets, %llu of them heads", d ? "out" : "in", B.from, frame,
            now - B.since, B.wire[d], B.packets[d], B.wire[d] > all ? B.wire[d] - all : 0ull);
        for (i = 0; i < KINDS; i++) {
            const Kind* k = &B.kind[d][i];
            if (k->n != 0) {
                static const char* const kWay[4] = {"", "reliable ", "passed on ", "reliable, passed on "};
                say("bytes: %s f%u kind %s%d: %u messages, %llu bytes, sent as %llu, %llu the same as before, %u all the same",
                    d ? "out" : "in", frame, kWay[i >> 8], i & 255, k->n, k->bytes, k->sent, k->same, (unsigned)k->twin);
            }
        }
    }
    memset(B.kind, 0, sizeof(B.kind));
    memset(B.packets, 0, sizeof(B.packets));
    memset(B.wire, 0, sizeof(B.wire));
    B.since = now;
    B.from = frame;
}
