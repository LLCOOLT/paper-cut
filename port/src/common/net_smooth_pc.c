/* How far behind its own game another player's character is drawn online: port/include/port/net_smooth.h */
#include "port/net_smooth.h"

#include <math.h>
#include <string.h>

#define WINDOW_MS 8000 /* what came longer ago doesn't count (but the last ATLEAST) */
#define ATLEAST 4
#define FEW 12
#define HITCH_MS 30u    /* a frame of this game's own this long, and this many times its usual ones */
#define HITCH_TIMES 2.2f
#define HITCH_MOST_MS 1000u /* (no frames drawn of it for so long: not a frame) */
#define SAME_MS 3      /* what came this close together came at once (a batch): one, its latest */
#define MARGIN_MS 6
#define NEW_MARGIN_MS 30 /* until FEW came: not known yet how the link is */
#define RISE 0.25      /* ms a ms: the character at three quarters of its pace meanwhile */
#define FALL 0.05
#define FAR_MS 1000    /* this far from where it should be isn't a link's doing (another clock): at once */
#define EASE_MS 45.0f  /* a correction to a third in this long */
#define EASE_MOST 120.0f /* a correction this big (units) is a jump of the player's own: shown as one */

void portNetSmoothReset(PortNetSmooth* s) {
    memset(s, 0, sizeof(*s));
}

/* i back from the newest */
static int evAt(const PortNetSmooth* s, int i) {
    return (s->head + PORT_NET_SMOOTH_EVENTS - 1 - i) % PORT_NET_SMOOTH_EVENTS;
}

/* of the last seconds' places: the one all but one in twenty came before (of six or more, one) */
#define LATE_MOST ((PORT_NET_SMOOTH_EVENTS + 14) / 20 + 1)
static void measure(PortNetSmooth* s, uint32_t now) {
    int32_t top[LATE_MOST]; /* the latest ones, the latest first */
    int i, n, k = 0, j;
    for (n = 0; n < s->n && (n < ATLEAST || now - s->ev[evAt(s, n)].at <= WINDOW_MS); n++) {
    }
    s->low = s->ev[evAt(s, 0)].late;
    for (i = 0; i < n; i++) {
        const int32_t late = s->ev[evAt(s, i)].late;
        s->low = late < s->low ? late : s->low;
        if (k == LATE_MOST && late <= top[k - 1]) {
            continue;
        }
        k += k < LATE_MOST;
        for (j = k - 1; j > 0 && top[j - 1] < late; j--) {
            top[j] = top[j - 1];
        }
        top[j] = late;
    }
    s->goal = top[(n + 14) / 20];
}

void portNetSmoothCalm(PortNetSmooth* s, int on) {
    s->calm = on != 0;
}

int portNetSmoothHitch(const PortNetSmooth* s, uint32_t now) {
    const uint32_t frame = now - s->curAt;
    return s->calm && s->started && frame > HITCH_MS && (float)frame > HITCH_TIMES * s->usual;
}

uint32_t portNetSmoothHeldAt(const PortNetSmooth* s, uint32_t now) {
    return portNetSmoothHitch(s, now) ? s->curAt : now;
}

void portNetSmoothAdd(PortNetSmooth* s, uint32_t now, int32_t late) {
    if (s->n >= FEW && now - s->curAt < HITCH_MOST_MS && portNetSmoothHitch(s, now)) {
        return; /* (it waited for this game's frame) */
    }
    if (s->n > 0) {
        const int last = evAt(s, 0);
        if (now - s->ev[last].at <= SAME_MS) {
            if (late > s->ev[last].late) {
                s->ev[last].late = late;
                measure(s, now);
            }
            return;
        }
    }
    s->ev[s->head].at = now;
    s->ev[s->head].late = late;
    s->head = (s->head + 1) % PORT_NET_SMOOTH_EVENTS;
    if (s->n < PORT_NET_SMOOTH_EVENTS) {
        s->n++;
    }
    measure(s, now);
}

static double wanted(const PortNetSmooth* s, int cap) {
    const double goal = (double)s->goal + (s->n < FEW ? NEW_MARGIN_MS : MARGIN_MS);
    return goal > (double)s->low + cap ? (double)s->low + cap : goal;
}

int32_t portNetSmoothWanted(const PortNetSmooth* s, int cap) {
    return s->n > 0 ? (int32_t)lround(wanted(s, cap)) : 0;
}

int32_t portNetSmoothStep(PortNetSmooth* s, uint32_t now, int cap, int unseen) {
    double goal, dt;
    if (s->n == 0) {
        return 0;
    }
    goal = wanted(s, cap);
    dt = (double)(uint32_t)(now - s->curAt);
    if (s->started && dt > 0.0 && dt < HITCH_MOST_MS) {
        s->usual += ((float)dt - s->usual) / 32.0f; /* (a game that runs slow all the time: its frames are usual soon) */
    }
    s->curAt = now;
    if (!s->started || unseen || fabs(goal - s->cur) > FAR_MS) {
        s->usual = s->started ? s->usual : 1000.0f / 60.0f;
        s->started = 1;
        s->cur = goal;
        return (int32_t)lround(s->cur);
    }
    if (dt > 100.0) {
        dt = 100.0;
    }
    if (goal > s->cur) {
        s->cur = fmin(goal, s->cur + RISE * dt);
    } else {
        s->cur = fmax(goal, s->cur - FALL * dt);
    }
    return (int32_t)lround(s->cur);
}

int32_t portNetSmoothNow(const PortNetSmooth* s) {
    return s->started ? (int32_t)lround(s->cur) : s->n > 0 ? s->goal + NEW_MARGIN_MS : 0;
}

int portNetSmoothBehindMs(const PortNetSmooth* s) {
    return s->n > 0 ? (int)(portNetSmoothNow(s) - s->low) : 0;
}

int portNetSmoothJitterMs(const PortNetSmooth* s) {
    return s->n > 0 ? (int)(s->goal - s->low) : 0;
}

int portNetCarryFrom(const uint32_t* ms, int n) {
    int i;
    for (i = 1; i < n && i < PORT_NET_CARRY_BACK; i++) {
        if (ms[0] - ms[i] >= PORT_NET_CARRY_LEAST_MS * (uint32_t)i) {
            return i;
        }
    }
    return 0;
}

int portNetCarryTo(uint32_t from, uint32_t newest, long long at, int most, float* t) {
    const uint32_t apart = newest - from;
    const long long past = at - (long long)newest;
    float span = (float)apart;
    if (newest <= from || apart > 60000u || past <= 0) {
        return 0;
    }
    if (apart >= PORT_NET_CARRY_LEAST_MS && apart < 25u) {
        span = 1000.0f / 60.0f;
    }
    *t = 1.0f + (float)(past < most ? past : most) / span;
    return 1;
}

static float easeLeft(const PortNetEase* e, uint32_t now) {
    const uint32_t dt = now - e->at;
    return dt > 400u ? 0.0f : expf(-(float)dt / EASE_MS);
}

void portNetEaseAdd(PortNetEase* e, uint32_t now, float dx, float dy, float dz) {
    const float k = easeLeft(e, now);
    e->d[0] = e->d[0] * k + dx;
    e->d[1] = e->d[1] * k + dy;
    e->d[2] = e->d[2] * k + dz;
    e->at = now;
    if (!(e->d[0] * e->d[0] + e->d[1] * e->d[1] + e->d[2] * e->d[2] < EASE_MOST * EASE_MOST)) {
        e->d[0] = e->d[1] = e->d[2] = 0.0f; /* (or not a number) */
    }
}

void portNetEaseAt(const PortNetEase* e, uint32_t now, float* x, float* y, float* z) {
    const float k = easeLeft(e, now);
    *x += e->d[0] * k;
    *y += e->d[1] * k;
    *z += e->d[2] * k;
}
