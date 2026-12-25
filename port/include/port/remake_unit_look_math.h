#ifndef PORT_REMAKE_UNIT_LOOK_MATH_H
#define PORT_REMAKE_UNIT_LOOK_MATH_H
/* The sums behind a fighter's looks (port/remake_unit_look.h), without the game: tests/port/remake_unit_look_test.c.
 * The brightness and its step are the GameCube's own (battle_disp.c); the colours, the shine and the shimmer are ours. */
#include <math.h>
#include <stddef.h>

#define RUL_DONE 0x60 /* the GameCube's brightness of a fighter whose turn is over */
#define RUL_STEP 12   /* the GameCube's step back up, here both ways */

/* the brightness one frame on */
static inline int rulLevel(int now, int goal) {
    if (now < goal) {
        return now + RUL_STEP < goal ? now + RUL_STEP : goal;
    }
    return now - RUL_STEP > goal ? now - RUL_STEP : goal;
}

/* A burn's black: `frames` from the frame its flag first shows, whatever pose follows; again when it shows again.
 * 1 while it lasts */
typedef struct RulBurn {
    int left, flag;
} RulBurn;
static inline int rulBurn(RulBurn* b, int flag, int frames) {
    if (flag && !b->flag) {
        b->left = frames + 1;
    }
    b->flag = flag;
    if (b->left > 0) {
        b->left--;
    }
    return b->left > 0;
}

/* Dodgy: how much of him is seen, all of it and a third less in one slow, even swell a `period` (frames). Never under
 * the paper's own cut (a half), or he would lose his edges */
#define RUL_SHIMMER 0.34f
static inline float rulShimmer(double t, double period) {
    const double p = period > 1.0 ? fmod(t, period) / period : 0.0;
    return 1.0f - RUL_SHIMMER * (0.5f - 0.5f * (float)cos(6.283185307179586 * p));
}

static inline float rulLinear(float s) {
    return s <= 0.04045f ? s / 12.92f : powf((s + 0.055f) / 1.055f, 2.4f);
}
static inline float rulEncode(float l) {
    return l <= 0.0031308f ? l * 12.92f : 1.055f * powf(l, 1.0f / 2.4f) - 0.055f;
}
/* a colour (0..255, as shown) without its colour: its luminance (Rec. 709's), in linear light */
static inline unsigned char rulGrey(unsigned char r, unsigned char g, unsigned char b) {
    const float l = 0.2126f * rulLinear(r / 255.0f) + 0.7152f * rulLinear(g / 255.0f) + 0.0722f * rulLinear(b / 255.0f);
    const float v = rulEncode(l) * 255.0f + 0.5f;
    return (unsigned char)(v < 0.0f ? 0.0f : v > 255.0f ? 255.0f : v);
}

/* The GameCube's texture layouts made grey where they stand (big-endian, port/unit_grey.h) */
static inline void rulGreyRows(unsigned char* p, size_t size) { /* RGBA, four bytes a texel */
    size_t i;
    for (i = 0; i + 4 <= size; i += 4) {
        p[i] = p[i + 1] = p[i + 2] = rulGrey(p[i], p[i + 1], p[i + 2]);
    }
}
static inline void rulGreyTiles(unsigned char* p, size_t size) { /* RGBA8: 4x4 tiles, alpha-red then green-blue */
    size_t at;
    int k;
    for (at = 0; at + 64 <= size; at += 64) {
        for (k = 0; k < 32; k += 2) {
            unsigned char* q = p + at + k;
            q[1] = q[32] = q[33] = rulGrey(q[1], q[32], q[33]);
        }
    }
}
static inline unsigned rulGrey565(unsigned c) { /* (five bits of grey: six in the green alone would tint it) */
    const unsigned r = c >> 11 & 31, g = c >> 5 & 63, b = c & 31;
    const unsigned v = (rulGrey((unsigned char)(r << 3 | r >> 2), (unsigned char)(g << 2 | g >> 4),
                                (unsigned char)(b << 3 | b >> 2)) * 31u + 127u) / 255u;
    return v << 11 | (v << 1 | v >> 4) << 5 | v;
}
static inline void rulGrey16(unsigned char* p, size_t size, int a3) { /* RGB5A3 or RGB565, two bytes a texel */
    size_t i;
    for (i = 0; i + 2 <= size; i += 2) {
        unsigned c = (unsigned)p[i] << 8 | p[i + 1];
        if (!a3) {
            c = rulGrey565(c);
        } else if (c & 0x8000) {
            const unsigned r = c >> 10 & 31, g = c >> 5 & 31, b = c & 31;
            const unsigned v = (rulGrey((unsigned char)(r << 3 | r >> 2), (unsigned char)(g << 3 | g >> 2),
                                        (unsigned char)(b << 3 | b >> 2)) * 31u + 127u) / 255u;
            c = 0x8000 | v << 10 | v << 5 | v;
        } else {
            const unsigned v = (rulGrey((unsigned char)((c >> 8 & 15) * 17), (unsigned char)((c >> 4 & 15) * 17),
                                        (unsigned char)((c & 15) * 17)) * 15u + 127u) / 255u;
            c = (c & 0x7000) | v << 8 | v << 4 | v;
        }
        p[i] = (unsigned char)(c >> 8);
        p[i + 1] = (unsigned char)c;
    }
}
/* CMPR: blocks of two RGB565 ends and sixteen two-bit picks. The ends' order says whether a block has four colours or
 * three and clear, so it is kept: ends that change places take their picks along */
static inline void rulGreyCmpr(unsigned char* p, size_t size) {
    size_t at;
    int k, s;
    for (at = 0; at + 8 <= size; at += 8) {
        unsigned char* q = p + at;
        const unsigned c0 = (unsigned)q[0] << 8 | q[1], c1 = (unsigned)q[2] << 8 | q[3];
        const int four = c0 > c1;
        unsigned n0 = rulGrey565(c0), n1 = rulGrey565(c1);
        if (four && n0 == n1) { /* (one grey: the first end, the other just under it; black, the second) */
            const unsigned char pick = n0 == 0 ? 0x55 : 0;
            n0 = n0 == 0 ? 1 : n0;
            n1 = n0 - 1;
            q[4] = q[5] = q[6] = q[7] = pick;
        } else if (four != (n0 > n1) && n0 != n1) {
            const unsigned t = n0;
            n0 = n1;
            n1 = t;
            for (k = 4; k < 8; k++) {
                unsigned out = 0;
                for (s = 0; s < 8; s += 2) {
                    const unsigned v = (unsigned)(q[k] >> s) & 3;
                    out |= (four || v < 2 ? v ^ 1 : v) << s;
                }
                q[k] = (unsigned char)out;
            }
        }
        q[0] = (unsigned char)(n0 >> 8);
        q[1] = (unsigned char)n0;
        q[2] = (unsigned char)(n1 >> 8);
        q[3] = (unsigned char)n1;
    }
}

/* Charge: the shine's strip at u (0..1, the ends meeting): one soft band, its hues once round across it */
static inline void rulShine(float u, float rgb[3]) {
    const float band = 0.5f - 0.5f * cosf(6.2831853f * u);
    int k;
    for (k = 0; k < 3; k++) {
        const float h = 0.5f + 0.5f * cosf(6.2831853f * (u - (float)k / 3.0f));
        rgb[k] = band * band * h;
    }
}
#endif
