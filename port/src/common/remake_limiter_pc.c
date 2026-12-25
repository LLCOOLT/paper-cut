/* The remake sound's final peak limiter (port/remake_limiter.h). Our own design, not the remake's (its limiter is the
 * console SDK's):
 *  - each frame's need: the gain that brings its louder side to the ceiling (1 when it is under);
 *  - held over the look-ahead: the least need among the frames inside the window;
 *  - released smoothly: the gain climbs back toward 1 on a 60 ms time constant, never above the held need;
 *  - attack smoothed: a moving average over the look-ahead, so the gain falls in a straight ramp that is already
 *    down to the need when the loud frame leaves the delay line (every value averaged for it is at most that need).
 * Below the ceiling the gain stays exactly 1 and the mix passes through untouched, only delayed. */
#include "port/remake_limiter.h"

#include <math.h>
#include <string.h>

#define LOOK 64                /* look-ahead frames (2 ms at 32 kHz) */
#define CEILING 32112.0f       /* just under full scale: -0.18 dBFS */
#define RELEASE_S 0.060        /* release time constant */

static struct {
    int on, rate;
    unsigned pos;              /* ring position */
    float in[LOOK * 2];        /* the delay line: the last LOOK frames in */
    float need[LOOK];          /* each of those frames' need */
    double held[LOOK];         /* the held, released gain of the last LOOK frames */
    double heldSum;            /* their sum (for the average) */
    double last;               /* the held gain a frame ago */
    double rel;                /* the release step's share */
    unsigned resum;            /* frames since the sum was made afresh (float drift) */
} s;

static short toShort(float y) {
    const float r = y >= 0.f ? y + 0.5f : y - 0.5f;
    return (short)(r > 32767.0f ? 32767 : r < -32768.0f ? -32768 : (int)r);
}

static void reset(int rate) {
    int i;
    memset(&s, 0, sizeof(s));
    s.on = 1;
    s.rate = rate;
    for (i = 0; i < LOOK; i++) {
        s.need[i] = 1.f;
        s.held[i] = 1.0;
    }
    s.heldSum = LOOK;
    s.last = 1.0;
    s.rel = 1.0 - exp(-1.0 / (RELEASE_S * (double)(rate > 0 ? rate : 32000)));
}

void portRemakeLimit(const float* mix, short* out, unsigned frames, int on, int rate) {
    unsigned n;
    int i;
    if (!on) {
        s.on = 0;
        for (n = 0; n < frames * 2; n++) {
            /* (the old path: truncated, as the mixer's sums always were) */
            const float y = mix[n];
            out[n] = (short)(y > 32767.0f ? 32767 : y < -32768.0f ? -32768 : (int)y);
        }
        return;
    }
    if (!s.on || s.rate != rate) {
        reset(rate);
    }
    for (n = 0; n < frames; n++) {
        const float l = mix[n * 2], r = mix[n * 2 + 1];
        const float pk = fabsf(l) > fabsf(r) ? fabsf(l) : fabsf(r);
        const unsigned p = s.pos;
        float least = pk > CEILING ? CEILING / pk : 1.f;
        double h, g;
        /* (the frame leaving the delay line now: the oldest, at p) */
        const float ol = s.in[p * 2], orr = s.in[p * 2 + 1];
        const float mine = least;
        /* (held over the window and the frame leaving it too: every gain averaged for the leaving frame below,
           the last LOOK, was made while its need was still in here) */
        for (i = 0; i < LOOK; i++) {
            if (s.need[i] < least) {
                least = s.need[i];
            }
        }
        s.in[p * 2] = l;
        s.in[p * 2 + 1] = r;
        s.need[p] = mine;
        h = s.last + (1.0 - s.last) * s.rel;
        if (least < h) {
            h = least;
        }
        s.last = h;
        s.heldSum += h - s.held[p];
        s.held[p] = h;
        if (++s.resum >= 32768u) {
            s.resum = 0;
            s.heldSum = 0.0;
            for (i = 0; i < LOOK; i++) {
                s.heldSum += s.held[i];
            }
        }
        g = s.heldSum / LOOK;
        if (g > 1.0) {
            g = 1.0;
        }
        /* the oldest frame out: every held value averaged now came after it entered, each at most its need */
        if (g >= 1.0 - 1e-9) {
            out[n * 2] = toShort(ol);
            out[n * 2 + 1] = toShort(orr);
        } else {
            out[n * 2] = toShort((float)(ol * g));
            out[n * 2 + 1] = toShort((float)(orr * g));
        }
        s.pos = (p + 1) % LOOK;
    }
}
