/* Online: a guest's touch judged by the enemies where it saw them: port/include/port/seen_past.h */
#include "port/seen_past.h"

#include <math.h>
#include <string.h>

#define GAP_MS 250    /* no frame for this long: another time */
#define CLOSE_MS 15   /* three frames within this long: the middle one isn't kept (a host faster than 60 a second) */
#define SLEW 0.25f    /* ms a ms */
#define ANEW_MS 2000  /* a seat not asked about for this long begins anew */
#define AHEAD_MS 50   /* a moment this far ahead of now is only the two clocks' rounding */
#define LEAP 40.0f    /* further from one frame to the next, and LEAP_A_MS more a ms between them: not a walk */
#define LEAP_A_MS 0.6f
#define QUIET_MS 900u
#define QUIET_STILL_MS 1400u
#define OLDEST_MS 2000 /* ... and one older than this no slow line's: not believed */

static int32_t since(uint32_t a, uint32_t b) {
    return (int32_t)(a - b);
}

void portSeenPastReset(PortSeenPast* h) {
    memset(h, 0, sizeof(*h));
}

/* i back from the newest */
static int frameAt(const PortSeenPast* h, int i) {
    return (h->head + PORT_SEEN_FRAMES - 1 - i) % PORT_SEEN_FRAMES;
}

void portSeenPastRecord(PortSeenPast* h, uint32_t now, uint32_t room, const PortSeenFoe* foe, int n) {
    if (h->frames > 0) {
        const int32_t gap = since(now, h->at[frameAt(h, 0)]);
        if (h->room != room || gap < 0 || gap > GAP_MS) {
            h->frames = h->head = 0;
        } else if (gap == 0 || (h->frames > 1 && since(now, h->at[frameAt(h, 1)]) < CLOSE_MS)) {
            h->head = frameAt(h, 0);
            h->frames--;
        }
    }
    h->room = room;
    n = n < 0 ? 0 : n > PORT_SEEN_FOES ? PORT_SEEN_FOES : n;
    h->at[h->head] = now;
    h->n[h->head] = (uint8_t)n;
    memcpy(h->foe[h->head], foe, sizeof(foe[0]) * (size_t)n);
    h->head = (h->head + 1) % PORT_SEEN_FRAMES;
    h->frames += h->frames < PORT_SEEN_FRAMES;
}

int portSeenLag(PortSeenLag* l, uint32_t now, uint32_t seen, uint32_t epoch) {
    const int32_t back = since(now, seen);
    float want;
    int32_t dt;
    if (seen == 0 || back < -AHEAD_MS || back > OLDEST_MS) {
        l->have = 0;
        return 0;
    }
    want = back < 0 ? 0.0f : back > PORT_SEEN_MOST_MS ? (float)PORT_SEEN_MOST_MS : (float)back;
    dt = since(now, l->at);
    if (!l->have || l->epoch != epoch || dt < 0 || dt > ANEW_MS) {
        l->lag = want;
    } else {
        const float most = SLEW * (float)dt, d = want - l->lag;
        l->lag += d > most ? most : d < -most ? -most : d;
    }
    l->have = 1;
    l->epoch = epoch;
    l->at = now;
    return (int)lroundf(l->lag);
}

static const PortSeenFoe* foeIn(const PortSeenPast* h, int frame, uint32_t id) {
    int i;
    for (i = 0; i < h->n[frame]; i++) {
        if (h->foe[frame][i].id == id) {
            return &h->foe[frame][i];
        }
    }
    return NULL;
}

/* no walk goes from a to b in ms */
static int leapt(const PortSeenFoe* a, const PortSeenFoe* b, int32_t ms) {
    const float x = b->p[0] - a->p[0], y = b->p[1] - a->p[1], z = b->p[2] - a->p[2];
    const float most = LEAP + LEAP_A_MS * (float)(ms > 0 ? ms : 0);
    return !(x * x + y * y + z * z <= most * most);
}

int portSeenPlace(const PortSeenPast* h, uint32_t now, int lag, const PortSeenFoe* today, float out[3]) {
    const uint32_t when = now - (uint32_t)lag;
    PortSeenFoe next = *today;
    uint32_t nextAt = now;
    float d = 0.0f;
    int i, k;
    if (lag <= 0 || !today->alive || today->id == 0) {
        return 0;
    }
    for (i = 0; i < h->frames; i++) {
        const int f = frameAt(h, i);
        const PortSeenFoe* a = foeIn(h, f, today->id);
        if (since(h->at[f], now) > 0) {
            return 0; /* (another clock) */
        }
        if (a == NULL || !a->alive) {
            return 0; /* (it came after that moment, or was dead then) */
        }
        if (leapt(a, &next, since(nextAt, h->at[f]))) {
            return 0; /* (a script moved it: where it is) */
        }
        if (since(h->at[f], when) <= 0) {
            const int32_t span = since(nextAt, h->at[f]);
            const float t = span > 0 ? (float)since(when, h->at[f]) / (float)span : 0.0f;
            for (k = 0; k < 3; k++) {
                out[k] = a->p[k] + (next.p[k] - a->p[k]) * t;
                d += (out[k] - today->p[k]) * (out[k] - today->p[k]);
            }
            return d <= PORT_SEEN_APART * PORT_SEEN_APART;
        }
        next = *a;
        nextAt = h->at[f];
    }
    return 0; /* (longer ago than is kept: just come into the room, or out of a battle) */
}

int portSeenQuiet(uint32_t silent, int still) {
    return (int32_t)silent > 0 && silent > (still ? QUIET_STILL_MS : QUIET_MS);
}
