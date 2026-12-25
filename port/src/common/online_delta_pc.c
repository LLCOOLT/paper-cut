/* The direct connection's messages as what changed in them (port/online_delta.h). */
#include "port/online_delta.h"

#include <stdlib.h>
#include <string.h>

enum { KEEP = 0x80, ALIKE = 0x40, PLACE = 0x3F, HEAD_LEAST = 6, SLOW_BACK = 12, SLOW_MS = 1000 };

typedef struct Held {
    uint8_t* m;
    size_t n;
    uint16_t number;
    int have;
    int went, there; /* out: its packets are known; the other side has it */
    uint64_t first, last;
} Held;

typedef struct OutKey {
    unsigned key;   /* 0 free */
    unsigned count; /* kept so far: the numbers, which never begin again on a connection */
    unsigned long long keptAt, usedAt;
    Held held[PORT_DELTA_KEEPS]; /* by number % PORT_DELTA_KEEPS */
} OutKey;

struct PortDelta {
    unsigned long long forgotAt;
    OutKey out[PORT_DELTA_KEYS];
    Held in[PORT_DELTA_KEYS][PORT_DELTA_KEEPS];
};

static void drop(Held* h) {
    free(h->m);
    memset(h, 0, sizeof(*h));
}

static int hold(Held* h, const uint8_t* m, size_t n, uint16_t number) {
    uint8_t* to = h->m != NULL && h->n == n ? h->m : (uint8_t*)realloc(h->m, n);
    if (to == NULL) {
        drop(h);
        return 0;
    }
    memcpy(to, m, n);
    memset(h, 0, sizeof(*h));
    h->m = to;
    h->n = n;
    h->number = number;
    h->have = 1;
    return 1;
}

PortDelta* portDeltaNew(void) {
    return (PortDelta*)calloc(1, sizeof(PortDelta));
}

void portDeltaReset(PortDelta* d) {
    int k, i;
    if (d == NULL) {
        return;
    }
    for (k = 0; k < PORT_DELTA_KEYS; k++) {
        for (i = 0; i < PORT_DELTA_KEEPS; i++) {
            drop(&d->out[k].held[i]);
            drop(&d->in[k][i]);
        }
        d->out[k].key = 0; /* (its count goes on: a side that began anew alone never says an old number again) */
        d->out[k].keptAt = d->out[k].usedAt = 0;
    }
    d->forgotAt = 0;
}

void portDeltaFree(PortDelta* d) {
    portDeltaReset(d);
    free(d);
}

static uint16_t check(const uint8_t* m, size_t n) {
    uint32_t h = 2166136261u;
    size_t i;
    for (i = 0; i < n; i++) {
        h = (h ^ m[i]) * 16777619u;
    }
    return (uint16_t)(h ^ h >> 16);
}

static int before(const Held* base, const uint8_t* m, size_t i) {
    return m[i] == (base != NULL && i < base->n ? base->m[i] : 0);
}

/* a count of 15 or more, after its half byte: the rest of it, in bytes of 255 and one below */
static size_t more(uint8_t* out, size_t v) {
    size_t at = 0;
    for (; v >= 255; v -= 255) {
        out[at++] = 255;
    }
    out[at++] = (uint8_t)v;
    return at;
}

/* the bytes that aren't as in base; a gap of one costs no less than its byte */
static size_t runs(const Held* base, const uint8_t* m, size_t n, uint8_t* out) {
    size_t i = 0, at = 0;
    while (i < n) {
        size_t same = 0, len = 0, gap = 0;
        while (i + same < n && before(base, m, i + same)) {
            same++;
        }
        i += same;
        if (i == n) {
            break; /* (the rest is as before: not said) */
        }
        while (i + len + gap < n && gap < 2) {
            if (before(base, m, i + len + gap)) {
                gap++;
            } else {
                len += gap + 1;
                gap = 0;
            }
        }
        out[at++] = (uint8_t)((same < 15 ? same : 15) << 4 | (len < 15 ? len : 15));
        at += same < 15 ? 0 : more(out + at, same - 15);
        at += len < 15 ? 0 : more(out + at, len - 15);
        memcpy(out + at, m + i, len);
        at += len;
        i += len;
    }
    return at;
}

/* such a count as it comes; past the end: more than any message is long */
static size_t moreIn(const uint8_t* p, size_t n, size_t* at) {
    size_t v = 15;
    while (*at < n) {
        const uint8_t b = p[(*at)++];
        v += b;
        if (b != 255) {
            return v;
        }
    }
    return (size_t)PORT_DELTA_MOST * 256;
}

static OutKey* outKey(PortDelta* d, unsigned key) {
    OutKey* to = NULL;
    int k;
    for (k = 0; k < PORT_DELTA_KEYS; k++) {
        OutKey* o = &d->out[k];
        if (o->key == key) {
            return o;
        }
        if (to == NULL || (to->key != 0 && (o->key == 0 || o->usedAt < to->usedAt))) {
            to = o; /* (a free place, or the one not used the longest) */
        }
    }
    /* (another key's: what the other side holds of it is never a base for this one) */
    for (k = 0; k < PORT_DELTA_KEEPS; k++) {
        to->held[k].have = 0;
    }
    to->key = key;
    to->keptAt = 0;
    return to;
}

size_t portDeltaPut(PortDelta* d, unsigned key, const uint8_t* m, size_t n, unsigned long long now, uint8_t* out, int* mark) {
    const Held* base = NULL;
    OutKey* o;
    unsigned i;
    size_t len = HEAD_LEAST;
    uint16_t v, number;
    int back = 0;
    *mark = 0;
    if (d == NULL || key == 0 || n == 0 || n > PORT_DELTA_MOST) {
        return 0;
    }
    o = outKey(d, key);
    o->usedAt = now;
    /* the newest one that is there, while the other side still holds it (never the oldest: newer ones may take its place
       there before this message comes) */
    for (i = 1; i <= PORT_DELTA_BACK && i <= o->count && base == NULL; i++) {
        const Held* h;
        number = (uint16_t)(o->count - i);
        h = &o->held[number % PORT_DELTA_KEEPS];
        if (h->have && h->there && h->number == number) {
            base = h;
            back = (int)i;
        }
    }
    number = (uint16_t)o->count;
    out[0] = (uint8_t)(o - d->out);
    memcpy(out + 1, &number, 2);
    out[3] = (uint8_t)back;
    v = check(m, n);
    memcpy(out + 4, &v, 2);
    if (base != NULL && base->n == n) {
        out[0] |= ALIKE;
    } else {
        v = (uint16_t)n;
        memcpy(out + 6, &v, 2);
        len = PORT_DELTA_HEAD;
    }
    len += runs(base, m, n, out + len);
    /* (nothing new is there for a while, the other game stands or the line does: few more are kept, so that the one that is
       there stays among the newest, and what goes on meanwhile stays small) */
    if (o->keptAt == 0 || now - o->keptAt >= (base != NULL && back >= SLOW_BACK ? SLOW_MS : PORT_DELTA_KEEP_MS)) {
        const int at = number % PORT_DELTA_KEEPS;
        if (hold(&o->held[at], m, n, number)) {
            o->count++;
            o->keptAt = now;
            out[0] |= KEEP;
            *mark = 1 + (int)(o - d->out) * PORT_DELTA_KEEPS + at;
        }
    }
    return len;
}

void portDeltaWent(PortDelta* d, int mark, uint64_t firstPacket, uint64_t lastPacket) {
    if (d != NULL && mark > 0 && mark <= PORT_DELTA_KEYS * PORT_DELTA_KEEPS) {
        Held* h = &d->out[(mark - 1) / PORT_DELTA_KEEPS].held[(mark - 1) % PORT_DELTA_KEEPS];
        h->went = 1;
        h->first = firstPacket;
        h->last = lastPacket;
    }
}

static int isThere(uint64_t packet, uint64_t top, uint64_t seen) {
    return packet == top || (packet < top && top - 1 - packet < 64 && (seen >> (top - 1 - packet) & 1u) != 0);
}

void portDeltaThere(PortDelta* d, uint64_t top, uint64_t seen) {
    int k, i;
    if (d == NULL) {
        return;
    }
    for (k = 0; k < PORT_DELTA_KEYS; k++) {
        for (i = 0; i < PORT_DELTA_KEEPS; i++) {
            Held* h = &d->out[k].held[i];
            if (h->have && h->went && !h->there) {
                /* (in several packets: each of them known to be there, one after another) */
                while (h->first <= h->last && isThere(h->first, top, seen)) {
                    h->first++;
                }
                h->there = h->first > h->last;
            }
        }
    }
}

void portDeltaForget(PortDelta* d, unsigned long long now, unsigned soon) {
    int k, i;
    if (d == NULL || (d->forgotAt != 0 && now - d->forgotAt < soon)) {
        return;
    }
    d->forgotAt = now;
    for (k = 0; k < PORT_DELTA_KEYS; k++) {
        d->out[k].keptAt = 0; /* (the next one is kept) */
        for (i = 0; i < PORT_DELTA_KEEPS; i++) {
            d->out[k].held[i].have = 0;
        }
    }
}

size_t portDeltaTake(PortDelta* d, const uint8_t* p, size_t n, uint8_t* out, size_t cap, int* missed) {
    const Held* base = NULL;
    size_t i = 0, at = HEAD_LEAST;
    uint16_t len = 0, sum, number;
    int k;
    *missed = 0;
    if (d == NULL || n < HEAD_LEAST || (k = p[0] & PLACE) >= PORT_DELTA_KEYS) {
        return 0;
    }
    memcpy(&number, p + 1, 2);
    memcpy(&sum, p + 4, 2);
    if (p[3] != 0) {
        const uint16_t from = (uint16_t)(number - p[3]);
        base = &d->in[k][from % PORT_DELTA_KEEPS];
        if (!base->have || base->number != from) {
            *missed = 1;
            return 0;
        }
    }
    if ((p[0] & ALIKE) && base != NULL) {
        len = (uint16_t)base->n;
    } else if (!(p[0] & ALIKE) && n >= PORT_DELTA_HEAD) {
        memcpy(&len, p + 6, 2);
        at = PORT_DELTA_HEAD;
    }
    if (len == 0 || len > cap || len > PORT_DELTA_MOST) {
        return 0;
    }
    memset(out, 0, len);
    if (base != NULL) {
        memcpy(out, base->m, base->n < len ? base->n : len);
    }
    while (at < n) {
        const uint8_t both = p[at++];
        size_t run;
        i += both >> 4 < 15 ? (size_t)(both >> 4) : moreIn(p, n, &at);
        run = (both & 15) < 15 ? (size_t)(both & 15) : moreIn(p, n, &at);
        if (run > n - at || i > len || run > len - i) {
            return 0;
        }
        memcpy(out + i, p + at, run);
        i += run;
        at += run;
    }
    if (check(out, len) != sum) {
        *missed = 1;
        if (base != NULL) {
            d->in[k][base->number % PORT_DELTA_KEEPS].have = 0; /* (not the one it was made from) */
        }
        return 0;
    }
    if (p[0] & KEEP) {
        Held* h = &d->in[k][number % PORT_DELTA_KEEPS];
        /* (one that comes late never takes a newer one's place) */
        if (!h->have || (int16_t)(uint16_t)(number - h->number) >= 0) {
            (void)hold(h, out, len, number);
        }
    }
    return len;
}
