/* What Mario's paper moves do to the room's music: a slight dulling (a one-pole low-pass) and a narrowing of its left and
 * right toward the middle, each by an amount from 0 (nothing at all: the samples come out as they went in) to 1. Pure
 * (tests/port/remake_paper_music_test.c); remake_music_pc.c runs it on the remake's streams, remake_snd_env_pc.c
 * moves the amounts. The curve and the levels are ours. */
#ifndef PORT_REMAKE_PAPER_MUSIC_H
#define PORT_REMAKE_PAPER_MUSIC_H

#include <math.h>

typedef struct PaperMusic {
    float low, narrow; /* the amounts the last block ended at */
    float y[2];        /* the low-pass's last output */
    int on;            /* (y holds something) */
} PaperMusic;

/* the pole of the low-pass at amount: from 25600 Hz at nothing to ten octaves lower at 1 (as the port's low-pass on the
   remake's sounds), so a little is nearly nothing and the way there has no step */
static inline float paperMusicPole(float amount, float rate) {
    const float hz = fmaxf(80.f, 25600.f * exp2f(-10.f * amount));
    return amount <= 0.f ? 0.f : expf(-6.2831853f * hz / rate);
}

/* L and R toward each other by r, as loud together as before (sides that have nothing in common) */
static inline void paperMusicNarrow(float* l, float* r, float amount) {
    const float k = 1.f / sqrtf(1.f + amount * amount), a = *l, b = *r;
    *l = (a + amount * b) * k;
    *r = (b + amount * a) * k;
}

static inline short paperMusicShort(float v) {
    return (short)(v > 32767.f ? 32767 : v < -32768.f ? -32768 : lrintf(v));
}

/* frames of interleaved stereo at rate, the amounts going in a line to low and narrow over them. 0: nothing was done */
static inline int paperMusicRun(PaperMusic* m, short* out, int frames, float rate, float low, float narrow) {
    const float p0 = paperMusicPole(m->low, rate), n0 = m->narrow;
    const float dp = frames > 0 ? (paperMusicPole(low, rate) - p0) / (float)frames : 0.f;
    const float dn = frames > 0 ? (narrow - n0) / (float)frames : 0.f;
    int i;
    if (frames <= 0) {
        return 0;
    }
    if (low <= 0.f && narrow <= 0.f && m->low <= 0.f && m->narrow <= 0.f) {
        m->on = 0;
        return 0;
    }
    if (!m->on) { /* (it starts from where the music is) */
        m->y[0] = out[0];
        m->y[1] = out[1];
        m->on = 1;
    }
    for (i = 0; i < frames; i++) {
        const float p = p0 + dp * (float)(i + 1);
        float l = out[i * 2], r = out[i * 2 + 1];
        l = m->y[0] = l + p * (m->y[0] - l);
        r = m->y[1] = r + p * (m->y[1] - r);
        paperMusicNarrow(&l, &r, n0 + dn * (float)(i + 1));
        out[i * 2] = paperMusicShort(l);
        out[i * 2 + 1] = paperMusicShort(r);
    }
    m->low = low;
    m->narrow = narrow;
    return 1;
}

#endif
