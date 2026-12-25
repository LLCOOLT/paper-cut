/* The room effect on the remake's sounds (port/remake_reverb.h): our own effects, written from scratch, driven by the
 * remake's own parameters.
 *
 * What the remake does (in our words): each room's sound row names an effect preset
 * in the sound data; a preset is a list of effects, each on one of the two aux buses the voices send to (A or B),
 * with a level (the entry's gain x rate, x the bus's return volume: 1) and its parameter block. Effects on the same
 * bus run one after another; each bus comes back into the mix. A preset change releases the old effects and makes
 * the new ones: no crossfade. A fight sets its own preset by its theatre's size (small, middle, large, max: the stage
 * set, 0..3) with the return at 1; leaving it puts the room's preset back.
 *
 * What we read: the player's own sound data (remake_sound_tables_pc.c, on the device, never committed) gives every
 * preset's effects and parameters, and each sound's own sends to the two buses. The parameter blocks are three kinds:
 * - I3DL2 reverb (the remake's kinds 2 and 6): the room and room-HF gains (mB), the late decay time (ms) and its HF
 *   ratio, the reflections' gain (mB) and delay (ms), the reverb's gain (mB) and its delay after the reflections
 *   (ms), diffusion and density (%), the HF reference (Hz) and the dry gain. Their meanings are the I3DL2 guideline's
 *   (IA-SIG, 1999). The remake scales the dry gain by the entry's level, and the hardware kind's (2) reverb gain;
 *   the CPU kind's (6) reverb gain goes down a curve whose range is not known (kept unscaled, fxMake).
 * - reverb (kinds 1 and 7): early and late modes, early gain, pre-delay (ms), late gain, coloration, the HF decay
 *   ratio, the decay time (ms), the reverb gain, dry gain and output gain (the output gain scaled by the level).
 * - delay (kinds 3 and 8): its delay (ms), feedback, channel spread, low-pass amount, input gain x volume (scaled by
 *   the level) and dry gain.
 *
 * The algorithms are ours (the remake's own are not known to us): a feedback delay network of eight lines (Jot's, 1991:
 * a Householder mix, each line's loop gain set from the decay time, a one-pole low-pass in each loop set so the HF
 * decay at the HF reference follows the ratio), two Schroeder all-pass diffusers in front (diffusion sets their
 * gain, density shortens the lines), six early-reflection taps after the reflections' delay, a one-pole room-HF
 * shelf; and a plain feedback delay. The reverb kind's early and late modes and its coloration have no settled
 * meaning here: unused (open). It gives no HF reference: the I3DL2 default, 5 kHz.
 *
 * Open (not settled; left as said): the bus's return volume is taken as 1 (a preset's start
 * and the fight's set it so; a room script can set it otherwise: not modelled); each effect entry's first field (the
 * submix it goes to) is taken as the main one (0); the CPU I3DL2's reverb-gain curve below level 1; the reverb
 * kind's modes and coloration (above).
 *
 * Threads: the room and the fight are set on the game thread (a preset index, atomically); the mixer thread runs
 * portRemakeReverbProcess and makes its effects again when the preset changes. */
#include "port/remake_reverb.h"
#include "port/bg_write.h" /* (portLogFlushSoon: the log's lines out at most every 50 ms) */

#include "remake_sound_tables.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define strncasecmp _strnicmp
#else
#include <strings.h>
#endif

/* a remake sound's share into aux A when the remake's data leaves it to the sound's slot (ours, as before: the share
   most of the remake's voices give themselves) */
static const float kSendA = 0.4f;

/* the fight's presets by its theatre's size (0 small .. 3 max) */
static const char* const kBattleKeys[4] = {"#h628bfd7fa92f8e4f", "#hda16709cfaecc3cd", "#h083d837fd7d91367",
                                           "#hdd89d6fd9f661416"};

#define MAX_RATE 48000
#define FX_PER_BUS RV_PRESET_FX

/* ---- Our network ---- */

#define LINES 8
#define REVERB_LINE_MAX 4096  /* (67.3 ms at 48 kHz: 3231) */
#define PRE_MAX 32768  /* (the reflections' delay + its taps + the late delay: up to 680 ms at 48 kHz) */
#define AP_MAX 512
#define DLY_MAX 48000  /* (a delay up to 1 s at 48 kHz) */
#define TAPS 6

/* line lengths (ms), the early taps (ms after the reflections' delay), the diffusers (ms): ours,
   uneven lengths so their echoes don't line up, from no game's data */
static const float kLoopMs[LINES] = {29.7f, 37.1f, 41.1f, 43.7f, 47.9f, 53.3f, 59.9f, 67.3f};
static const float kEarlyTapMs[TAPS] = {0.0f, 3.1f, 7.3f, 11.9f, 17.3f, 23.9f};
static const float kApMs[2] = {4.77f, 7.13f};

typedef struct Net {
    float room, roomHfA, roomHf; /* (the room gain, the HF shelf's pole, its HF gain) */
    float refl, late, dry, wet;  /* (the reflections', the late part's, the dry and the whole wet path's gains) */
    int tap[TAPS], lateAt;       /* (samples back: each reflection, the late input) */
    float g[LINES], lpA[LINES];  /* (each line's loop gain and its loop low-pass pole) */
    int len[LINES];
    float apG;
    int apLen[2];
    float preBuf[PRE_MAX];
    int preIdx;
    float shelfLow;
    float line[LINES][REVERB_LINE_MAX];
    int lineIdx[LINES];
    float loopLow[LINES];
    float ap[2][AP_MAX];
    int apIdx[2];
} Net;

typedef struct Dly {
    float in, fb, spread, lpA, dry;
    int len;
    float buf[2][DLY_MAX];
    int idx;
    float lp[2];
} Dly;

typedef struct Fx {
    int kind; /* 0 none, 1 the network, 2 the delay */
    Net net;
    Dly dly;
} Fx;

static Fx sFx[2][FX_PER_BUS]; /* (by bus, in the preset's order) */
static int sFxN[2];

static float mBLin(float mB) {
    return mB <= -10000.f ? 0.f : powf(10.f, mB / 2000.f);
}

static float wordF(const RvFx* f, int i) {
    float v;
    memcpy(&v, &f->word[i], 4);
    return v;
}

static int wordI(const RvFx* f, int i) {
    return (int)(int32_t)f->word[i];
}

static float clampf(float v, float lo, float hi) {
    return v < lo ? lo : v > hi ? hi : v;
}

/* a one-pole low-pass's pole so its gain at w (radians a sample) is r (0 < r <= 1) */
static float poleFor(float r, float w) {
    const float c = cosf(w), A = 1.f - r * r, B = -2.f + 2.f * r * r * c;
    float d;
    if (r >= 0.9999f) {
        return 0.f;
    }
    d = B * B - 4.f * A * A;
    return clampf((-B - sqrtf(d > 0.f ? d : 0.f)) / (2.f * A), 0.f, 0.999f);
}

/* the network from its numbers: gains linear, times in ms */
static void netSet(Net* n, int rate, float room, float roomHf, float decayMs, float hfShare, float refl,
                   float earlyMs, float late, float lateMs, float diffusion, float density, float hfRef, float dry,
                   float wet) {
    const float w = 2.f * 3.14159265f * (hfRef > 20.f && hfRef < 0.45f * (float)rate ? hfRef : 5000.f) / (float)rate;
    const float decay = decayMs > 10.f ? decayMs * 0.001f : 0.01f;
    const float scale = 1.f - 0.4f * clampf(density, 0.f, 100.f) / 100.f;
    const float hf = decay * (hfShare > 0.05f ? hfShare : 0.05f);
    const int pre = (int)(clampf(earlyMs, 0.f, 300.f) * 0.001f * (float)rate);
    int k;
    memset(n, 0, sizeof(*n));
    n->room = room;
    n->roomHf = roomHf;
    n->roomHfA = poleFor(0.7071f, w); /* (the shelf's split: half power at the reference) */
    n->refl = refl;
    n->late = late;
    n->dry = dry;
    n->wet = wet;
    for (k = 0; k < TAPS; k++) {
        n->tap[k] = pre + (int)(kEarlyTapMs[k] * 0.001f * (float)rate);
    }
    n->lateAt = pre + (int)(clampf(lateMs, 0.f, 300.f) * 0.001f * (float)rate);
    for (k = 0; k < LINES; k++) {
        const float sec = kLoopMs[k] * scale * 0.001f;
        n->len[k] = (int)(sec * (float)rate);
        n->len[k] = n->len[k] < 1 ? 1 : n->len[k] >= REVERB_LINE_MAX ? REVERB_LINE_MAX - 1 : n->len[k];
        n->g[k] = powf(10.f, -3.f * sec / decay);
        n->lpA[k] = hfShare >= 1.f ? 0.f : poleFor(powf(10.f, -3.f * sec / hf) / n->g[k], w);
    }
    n->apG = 0.7f * clampf(diffusion, 0.f, 100.f) / 100.f;
    for (k = 0; k < 2; k++) {
        n->apLen[k] = (int)(kApMs[k] * 0.001f * (float)rate);
    }
}

static void netRun(Net* n, float* io, unsigned frames) {
    unsigned i;
    int k;
    for (i = 0; i < frames; i++) {
        const float l = io[i * 2], r = io[i * 2 + 1];
        float x = (l + r) * 0.5f * n->room, el = 0.f, er = 0.f, v, sum = 0.f, outL = 0.f, outR = 0.f;
        float o[LINES];
        int rd;
        /* the room's HF shelf */
        n->shelfLow = x * (1.f - n->roomHfA) + n->shelfLow * n->roomHfA;
        x = n->shelfLow + (x - n->shelfLow) * n->roomHf;
        n->preBuf[n->preIdx] = x;
        /* the reflections, alternating sides */
        for (k = 0; k < TAPS; k++) {
            rd = n->preIdx - n->tap[k];
            rd += rd < 0 ? PRE_MAX : 0;
            if (k & 1) {
                er += n->preBuf[rd];
            } else {
                el += n->preBuf[rd];
            }
        }
        /* the late input, diffused */
        rd = n->preIdx - n->lateAt;
        rd += rd < 0 ? PRE_MAX : 0;
        v = n->preBuf[rd];
        if (++n->preIdx >= PRE_MAX) {
            n->preIdx = 0;
        }
        for (k = 0; k < 2; k++) {
            const float b = n->ap[k][n->apIdx[k]];
            const float y = b - n->apG * v;
            n->ap[k][n->apIdx[k]] = v + n->apG * y;
            if (++n->apIdx[k] >= n->apLen[k]) {
                n->apIdx[k] = 0;
            }
            v = y;
        }
        /* the lines: each one's output low-passed in its loop, mixed (Householder) and fed back */
        for (k = 0; k < LINES; k++) {
            const float y = n->line[k][n->lineIdx[k]];
            n->loopLow[k] = y * (1.f - n->lpA[k]) + n->loopLow[k] * n->lpA[k];
            o[k] = n->loopLow[k] * n->g[k];
            sum += o[k];
            if (k & 1) {
                outR += (k & 2) ? -y : y;
            } else {
                outL += (k & 2) ? -y : y;
            }
        }
        sum *= 2.f / LINES;
        for (k = 0; k < LINES; k++) {
            n->line[k][n->lineIdx[k]] = v + o[k] - sum;
            if (++n->lineIdx[k] >= n->len[k]) {
                n->lineIdx[k] = 0;
            }
        }
        /* (four lines a side: their sum at the input's power; three taps a side likewise) */
        io[i * 2] = n->wet * (el * n->refl * 0.577f + outL * 0.5f * n->late) + l * n->dry;
        io[i * 2 + 1] = n->wet * (er * n->refl * 0.577f + outR * 0.5f * n->late) + r * n->dry;
    }
}

static void dlySet(Dly* d, int rate, float ms, float fb, float spread, float lp, float in, float dry) {
    memset(d, 0, sizeof(*d));
    d->len = (int)(ms * 0.001f * (float)rate);
    d->len = d->len < 1 ? 1 : d->len >= DLY_MAX ? DLY_MAX - 1 : d->len;
    d->fb = clampf(fb, 0.f, 0.99f);
    d->spread = clampf(spread, 0.f, 1.f);
    d->lpA = clampf(lp, 0.f, 0.99f);
    d->in = in;
    d->dry = dry;
}

static void dlyRun(Dly* d, float* io, unsigned frames) {
    unsigned i;
    for (i = 0; i < frames; i++) {
        const float l = io[i * 2], r = io[i * 2 + 1];
        const float yl = d->buf[0][d->idx], yr = d->buf[1][d->idx];
        /* the feedback: low-passed, each side spread into the other */
        d->lp[0] = yl * (1.f - d->lpA) + d->lp[0] * d->lpA;
        d->lp[1] = yr * (1.f - d->lpA) + d->lp[1] * d->lpA;
        d->buf[0][d->idx] = l * d->in + d->fb * (d->lp[0] * (1.f - d->spread) + d->lp[1] * d->spread);
        d->buf[1][d->idx] = r * d->in + d->fb * (d->lp[1] * (1.f - d->spread) + d->lp[0] * d->spread);
        if (++d->idx >= d->len) {
            d->idx = 0;
        }
        io[i * 2] = yl + l * d->dry;
        io[i * 2 + 1] = yr + r * d->dry;
    }
}

/* one of the preset's effects as ours, at the mixer's rate */
static void fxMake(Fx* fx, const RvFx* f, int rate) {
    fx->kind = 0;
    switch (f->type) {
    case 2: /* I3DL2 (the hardware one: the reverb gain in mB and the dry gain both scaled by the level, as the
               remake's are) */
        fx->kind = 1;
        netSet(&fx->net, rate, mBLin(wordF(f, 0)), mBLin(wordF(f, 1)), (float)wordI(f, 2), wordF(f, 3),
               mBLin(wordF(f, 4)), (float)wordI(f, 5), mBLin(wordF(f, 6) * f->level), (float)wordI(f, 7),
               wordF(f, 8), wordF(f, 9), wordF(f, 10), wordF(f, 11) * f->level, 1.f);
        break;
    case 6: /* CPU I3DL2: the dry gain scaled by the level as above, but its reverb gain is taken down a curve toward
               a minimum as the level falls, whose range is not known: kept as the data has it (every such entry in the remake's data is at level 1, where the curve
               gives the data's own value; open below 1) */
        fx->kind = 1;
        netSet(&fx->net, rate, mBLin(wordF(f, 0)), mBLin(wordF(f, 1)), (float)wordI(f, 2), wordF(f, 3),
               mBLin(wordF(f, 4)), (float)wordI(f, 5), mBLin(wordF(f, 6)), (float)wordI(f, 7),
               wordF(f, 8), wordF(f, 9), wordF(f, 10), wordF(f, 11) * f->level, 1.f);
        break;
    case 1: /* reverb (the output gain scaled by the level) */
    case 7:
        fx->kind = 1;
        netSet(&fx->net, rate, 1.f, 1.f, (float)wordI(f, 7), wordF(f, 6), wordF(f, 1), (float)wordI(f, 2),
               wordF(f, 4), 0.f, 100.f, 50.f, 5000.f, wordF(f, 9), wordF(f, 8) * wordF(f, 10) * f->level);
        break;
    case 3: /* delay (its input gain x volume scaled by the level) */
    case 8:
        fx->kind = 2;
        dlySet(&fx->dly, rate, (float)wordI(f, 1), wordF(f, 2), wordF(f, 3), wordF(f, 4),
               wordF(f, 5) * wordF(f, 7) * f->level, wordF(f, 6));
        break;
    default:
        break;
    }
}

/* ---- The preset ---- */

static volatile int sWant = -1; /* (game thread: the preset wanted, -1 dry) */
static int sHave = -2, sRate;   /* (mixer: the preset its effects are made for) */
static float sTail;             /* (frames left of ringing after the last input) */

static void buildFor(int preset, int rate) {
    int i;
    sFxN[0] = sFxN[1] = 0;
    for (i = 0; preset >= 0 && i < rvDataPresetFxCount(preset); i++) {
        const RvFx* f = rvDataPresetFx(preset, i);
        int b;
        if (f == NULL || (f->aux != 0 && f->aux != 1)) {
            continue;
        }
        b = f->aux;
        if (sFxN[b] >= FX_PER_BUS) {
            continue;
        }
        fxMake(&sFx[b][sFxN[b]], f, rate);
        if (sFx[b][sFxN[b]].kind != 0) {
            sFxN[b]++;
        }
    }
    sTail = 0.f;
}

/* ---- The API ---- */

float portRemakeReverbSend(const char* sound, int bus) {
    float a, b;
    if (sound == NULL || (bus != 0 && bus != 1)) {
        return 0.f;
    }
    rsSoundSends(sound, &a, &b);
    if (bus == 1) {
        return b >= 0.f ? b : 0.f; /* (unsettled: nothing, as before) */
    }
    if (a >= 0.f) {
        return a;
    }
    /* (unsettled: our share, as before; the menus' and the system's own sounds dry, a menu isn't in the room) */
    if (strncasecmp(sound, "SE_SYS", 6) == 0 || strncasecmp(sound, "SFX_SYS", 7) == 0 ||
        strncasecmp(sound, "SE_MENU", 7) == 0 || strncasecmp(sound, "SYS_", 4) == 0) {
        return 0.f;
    }
    return kSendA;
}

/* (tests, $TTYD_REMAKE_REVERB_PROBE: "1" each preset as it's set, "all" every one at once) each of a preset's reverbs
   measured on its own: an impulse through a copy at 48 kHz, filtered to a band, the band's decay time from its
   energy's backward integral (Schroeder's, 1965: T30 from -5 to -35 dB; the high band's T20, -5 to -25 dB, as the slow
   low band leaks into its skirts further down). The decay time is the low band's (under 300 Hz, as the I3DL2 guideline
   defines it); the high band's (around the HF reference) is the decay x the HF ratio.
   tools/port/audio_oracle.py's reverb check judges both against the preset's numbers */
static int probeOn(void) {
    static int on = -1;
    if (on < 0) {
        const char* e = getenv("TTYD_REMAKE_REVERB_PROBE");
        on = e == NULL || e[0] == '\0' || e[0] == '0' ? 0 : strcmp(e, "all") == 0 ? 2 : 1;
    }
    return on;
}

/* the decay time (ms) of y (len mono frames at rate) from its fall from -5 dB to -5 - range dB, scaled to 60 dB; -1
   when it never falls that far */
static double decayOf(const float* y, int len, int rate, double* tail, double range) {
    int n, t5 = -1, tEnd = -1;
    tail[len] = 0.0;
    for (n = len - 1; n >= 0; n--) {
        tail[n] = tail[n + 1] + (double)y[n] * y[n];
    }
    for (n = 0; n < len && tail[0] > 0.0; n++) {
        const double db = 10.0 * log10(tail[n] / tail[0] + 1e-30);
        if (t5 < 0 && db <= -5.0) {
            t5 = n;
        }
        if (db <= -5.0 - range) {
            tEnd = n;
            break;
        }
    }
    return t5 >= 0 && tEnd > t5 ? 60.0 / range * (tEnd - t5) * 1000.0 / rate : -1.0;
}

static void probe(int preset) {
    const int on = probeOn();
    int i;
    for (i = 0; on && preset >= 0 && i < rvDataPresetFxCount(preset); i++) {
        const RvFx* f = rvDataPresetFx(preset, i);
        const int rate = 48000, len = rate * 10, i3 = f->type == 2 || f->type == 6;
        const int want = i3 ? wordI(f, 2) : wordI(f, 7);
        const float ratio = i3 ? wordF(f, 3) : wordF(f, 6);
        const float hfRef = i3 && wordF(f, 10) > 20.f ? wordF(f, 10) : 5000.f;
        Fx* fx;
        float *buf, *lo, *hi;
        double* tail;
        int n;
        if (f->type != 1 && f->type != 2 && f->type != 6 && f->type != 7) {
            continue;
        }
        fx = (Fx*)calloc(1, sizeof(Fx));
        buf = (float*)calloc((size_t)len * 2, sizeof(float));
        lo = (float*)calloc((size_t)len, sizeof(float));
        hi = (float*)calloc((size_t)len, sizeof(float));
        tail = (double*)calloc((size_t)len + 1, sizeof(double));
        if (fx != NULL && buf != NULL && lo != NULL && hi != NULL && tail != NULL) {
            /* (the bands: two one-pole low-passes at 300 Hz; a two-pole band-pass at the HF reference, Q 12) */
            const float aLo = expf(-2.f * 3.14159265f * 300.f / rate);
            const float w = 2.f * 3.14159265f * hfRef / rate, q = 12.f, al = sinf(w) / (2.f * q);
            const float b0 = al / (1.f + al), a1 = -2.f * cosf(w) / (1.f + al), a2 = (1.f - al) / (1.f + al);
            float l1 = 0.f, l2 = 0.f, x1 = 0.f, x2 = 0.f, y1 = 0.f, y2 = 0.f;
            fxMake(fx, f, rate);
            fx->net.dry = 0.f;
            buf[0] = buf[1] = 1000.f;
            for (n = 0; n < len; n += 1024) {
                netRun(&fx->net, buf + n * 2, (unsigned)(len - n < 1024 ? len - n : 1024));
            }
            for (n = 0; n < len; n++) {
                const float x = buf[n * 2] + buf[n * 2 + 1];
                const float y = b0 * x - b0 * x2 - a1 * y1 - a2 * y2;
                l1 = x * (1.f - aLo) + l1 * aLo;
                l2 = l1 * (1.f - aLo) + l2 * aLo;
                lo[n] = l2;
                x2 = x1;
                x1 = x;
                y2 = y1;
                y1 = y;
                hi[n] = y;
            }
            {
                const double gl = decayOf(lo, len, rate, tail, 30.0);
                const double gh = decayOf(hi, len, rate, tail, 20.0);
                printf("[remake reverb] probe %s effect %d: kind %d, decay %.0f ms measured, %d ms asked; high band "
                       "%.0f ms measured, %.0f ms asked\n",
                       rvDataPresetName(preset), i, f->type, gl, want, gh,
                       (double)want * (ratio < 1.f ? ratio : 1.f));
                portLogFlushSoon();
            }
        }
        free(fx);
        free(buf);
        free(lo);
        free(hi);
        free(tail);
    }
}

/* the preset wanted now, and its line in the log when it or the place changes */
static void want(int preset, const char* place) {
    static int lastPreset = -3;
    static char lastPlace[48];
    if (preset != lastPreset || strncmp(lastPlace, place, sizeof(lastPlace) - 1) != 0) {
        int i;
        lastPreset = preset;
        snprintf(lastPlace, sizeof(lastPlace), "%s", place);
        printf("[remake reverb] %s: %s (%d effects", place, preset >= 0 ? rvDataPresetName(preset) : "no preset",
               rvDataPresetFxCount(preset));
        for (i = 0; i < rvDataPresetFxCount(preset); i++) {
            const RvFx* f = rvDataPresetFx(preset, i);
            printf("%s kind %d on aux %c at %.2f", i == 0 ? ":" : ",", f->type, f->aux == 1 ? 'B' : 'A',
                   (double)f->level);
        }
        printf(")\n");
        portLogFlushSoon();
        if (probeOn() == 2) {
            /* (every preset the data has, once: the whole set judged in one run) */
            static int all;
            if (!all && rvDataLoad() && rvDataPresetName(0)[0] != '\0') {
                int p;
                all = 1;
                for (p = 0; rvDataPresetName(p)[0] != '\0'; p++) {
                    probe(p);
                }
            }
        } else {
            probe(preset);
        }
    }
    sWant = preset;
}

void portRemakeReverbRoom(const char* room) {
    int preset = -1;
    if (room == NULL || room[0] == '\0') {
        sWant = -1;
        return;
    }
    if (rvDataLoad()) {
        preset = rvDataRoomPreset(room);
    }
    want(preset, room);
}

void portRemakeReverbBattle(int rank) {
    static const char* const kSize[4] = {"battle (small theatre)", "battle (middle theatre)",
                                         "battle (large theatre)", "battle (max theatre)"};
    rank = rank < 0 ? 0 : rank > 3 ? 3 : rank;
    want(rvDataLoad() ? rvDataPresetKeyed(kBattleKeys[rank]) : -1, kSize[rank]);
}

int portRemakeReverbProcess(float* aux, float* auxB, unsigned frames, int rate) {
    const int preset = sWant;
    float peakIn = 0.f;
    unsigned n;
    int k;
    if (rate <= 0 || rate > MAX_RATE) {
        rate = 32000;
    }
    if (preset != sHave || rate != sRate) {
        /* (a new preset: the old effects go and the new ones start empty, as the remake's do) */
        sHave = preset;
        sRate = rate;
        buildFor(preset, rate);
    }
    if (sFxN[0] == 0 && sFxN[1] == 0) {
        return 0;
    }
    for (n = 0; n < frames * 2; n++) {
        const float a = fabsf(aux[n]) + fabsf(auxB[n]);
        peakIn = a > peakIn ? a : peakIn;
    }
    if (peakIn > 0.5f) {
        sTail = 6.f * (float)rate; /* (the longest decay the presets have is 5 s) */
    } else if (sTail <= 0.f) {
        return 0;
    }
    sTail -= (float)frames;
    if (sFxN[0] == 0) {
        memset(aux, 0, sizeof(float) * 2u * frames); /* (no effect on aux A: nothing comes back from it) */
    }
    for (k = 0; k < sFxN[0]; k++) {
        if (sFx[0][k].kind == 1) {
            netRun(&sFx[0][k].net, aux, frames);
        } else {
            dlyRun(&sFx[0][k].dly, aux, frames);
        }
    }
    for (k = 0; k < sFxN[1]; k++) {
        if (sFx[1][k].kind == 1) {
            netRun(&sFx[1][k].net, auxB, frames);
        } else {
            dlyRun(&sFx[1][k].dly, auxB, frames);
        }
    }
    if (sFxN[1] > 0) {
        for (n = 0; n < frames * 2; n++) {
            aux[n] += auxB[n];
        }
    }
    return 1;
}
