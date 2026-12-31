/* Paper Mario 64's songs, our own half: the sound archive (its file table, banks, samples), the mixer with its
 * reverb and limiter, and the calls the game makes. What the voices do comes from the player (pm64_player.h). */
#include "port/pm64_music.h"
#include "port/pm64.h"
#include "port/file_pc.h"
#include "port/settings.h"
#include "port/nostalgic.h"
#include "port/place_music.h"
#include "port/pm64_player.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void portWatchdogFrame(void); /* port/platform.h, which has the GameCube's types too */

#define RATE PM64_RATE
#define FRAME PM64_FRAME
#define VOICES PM64_SONG_VOICES
#define MAX_TONES 192

typedef uint8_t u8;
typedef int8_t s8;
typedef uint16_t u16;
typedef int16_t s16;
typedef uint32_t u32;
typedef int32_t s32;

static u32 rd32(const u8* p) {
    return (u32)p[0] << 24 | (u32)p[1] << 16 | (u32)p[2] << 8 | p[3];
}

static u16 rd16(const u8* p) {
    return (u16)(p[0] << 8 | p[1]);
}

typedef struct Mixed { /* a voice as the mixer has it */
    int playing;
    double pos;
    s32 loopsLeft;
    float gainL, gainR, wet; /* now */
    float toL, toR, toWet;   /* where they glide */
    s32 rampLeft;
} Mixed;

struct Pm64Song {
    const u8* sbn;
    size_t sbnSize;
    const u8* song;
    u32 songSize;
    const u8* bank[8][16]; /* a bank byte's set, its slots: a bank file each */
    const u8* drums;
    u32 drumCount;
    const u8* sounds;
    u32 soundCount;
    Pm64Tone tone[MAX_TONES];
    const u8* toneAt[MAX_TONES];
    int tones;
    Pm64Seq* seq;
    Pm64Heard heard[VOICES];
    Mixed voice[VOICES];
    short frame[FRAME * 2];
    int frameAt;
    int ended;
    /* the reverb: four combs, two all-passes */
    float comb[4][1700];
    int combLen[4], combAt[4];
    float combLp[4];
    float ap[2][600];
    int apLen[2], apAt[2];
    float limGain; /* the output limiter's gain (1 = none) */
    float trim;    /* the song's own level trim (songTrim) */
};

/* ---- VADPCM: 9-byte frames of 16 samples (a scale/predictor byte, 8 bytes
 * of nibbles); order-2 codebook, 8 x 2 coefficients a predictor ---- */

static void vadpcmDecode(const u8* in, s32 frames, const u8* book, int npred, s16* out) {
    s32 f, i, j, h;
    s16 last1 = 0, last2 = 0;
    for (f = 0; f < frames; f++) {
        const u8* fr = in + f * 9;
        const int scale = 1 << (fr[0] >> 4);
        int pred = fr[0] & 15;
        s32 ix[16];
        s16 c[2][8];
        if (pred >= npred) {
            pred = 0;
        }
        for (i = 0; i < 2; i++) {
            for (j = 0; j < 8; j++) {
                c[i][j] = (s16)rd16(book + (pred * 16 + i * 8 + j) * 2);
            }
        }
        for (i = 0; i < 16; i++) {
            int n = (i & 1) ? (fr[1 + i / 2] & 15) : (fr[1 + i / 2] >> 4);
            if (n >= 8) {
                n -= 16;
            }
            ix[i] = n * scale;
        }
        for (h = 0; h < 2; h++) {
            s16* o = out + f * 16 + h * 8;
            const s32* x = ix + h * 8;
            for (i = 0; i < 8; i++) {
                s32 acc = c[0][i] * last2 + c[1][i] * last1 + (x[i] << 11);
                for (j = 0; j < i; j++) {
                    acc += c[1][i - j - 1] * x[j];
                }
                acc >>= 11;
                o[i] = (s16)(acc > 32767 ? 32767 : acc < -32768 ? -32768 : acc);
            }
            last2 = o[6];
            last1 = o[7];
        }
    }
}

/* (as offsets, never p + n: a damaged cache's n or offset can't wrap the test) */
static int inRange(const Pm64Song* s, const u8* p, size_t n) {
    const uintptr_t at = (uintptr_t)p - (uintptr_t)s->sbn;
    return (uintptr_t)p >= (uintptr_t)s->sbn && at <= s->sbnSize && n <= s->sbnSize - at;
}

/* instrument ins (0..15) of BK file bk: decoded on first use */
static Pm64Tone* sampleOf(Pm64Song* s, const u8* bk, int ins) {
    const u8* r;
    u32 off, wav, len, book;
    s16* pcm;
    int i, type, codebookSize;
    Pm64Tone* in;
    if (bk == NULL || ins < 0 || ins > 15 || !inRange(s, bk, 0x40)) {
        return NULL;
    }
    off = rd16(bk + 0x12 + ins * 2);
    if (off == 0 || !inRange(s, bk + off, 0x30)) {
        return NULL;
    }
    r = bk + off;
    for (i = 0; i < s->tones; i++) {
        if (s->toneAt[i] == r) {
            return s->tone[i].pcm != NULL ? &s->tone[i] : NULL;
        }
    }
    if (s->tones >= MAX_TONES) {
        return NULL;
    }
    s->toneAt[s->tones] = r;
    in = &s->tone[s->tones++];
    memset(in, 0, sizeof(*in));
    in->id = (u32)(r - s->sbn);
    wav = rd32(r);
    len = rd32(r + 4);
    in->loopStart = (s32)rd32(r + 0x0C);
    in->loopEnd = (s32)rd32(r + 0x10);
    in->loopCount = (s32)rd32(r + 0x14);
    book = rd32(r + 0x18);
    codebookSize = rd16(r + 0x1C);
    in->rootCents = rd16(r + 0x1E);
    in->rate = (float)(s32)rd32(r + 0x20) / (float)RATE;
    type = r[0x24];
    if (len == 0 || !inRange(s, bk + wav, len)) {
        return NULL;
    }
    if (type == 0) { /* VADPCM */
        const s32 frames = (s32)(len / 9);
        if (book == 0 || codebookSize < 32 || !inRange(s, bk + book, (size_t)codebookSize)) {
            return NULL;
        }
        in->length = frames * 16;
        in->pcm = pcm = (s16*)malloc((size_t)in->length * sizeof(s16) + 2);
        if (in->pcm == NULL) {
            return NULL;
        }
        vadpcmDecode(bk + wav, frames, bk + book, codebookSize / 32, pcm);
    } else { /* 16-bit big-endian */
        s32 k;
        in->length = (s32)(len / 2);
        in->pcm = pcm = (s16*)malloc((size_t)in->length * sizeof(s16) + 2);
        if (in->pcm == NULL) {
            return NULL;
        }
        for (k = 0; k < in->length; k++) {
            pcm[k] = (s16)rd16(bk + wav + k * 2);
        }
    }
    if (in->loopEnd > in->length) {
        in->loopEnd = in->length;
    }
    if (in->loopStart < 0 || (in->loopEnd != 0 && in->loopStart >= in->loopEnd)) {
        in->loopEnd = 0; /* (a damaged cache's loop: plays once rather than reading before the samples) */
    }
    return in;
}


/* the player's question: the sample of a bank byte (bits 4-6 the set, bits 0-1 the envelope) and a patch byte
 * (the slot, the sample in it), with its envelope scripts */
static const Pm64Tone* toneFor(void* archive, int bank, int patch, Pm64Shape* shape) {
    Pm64Song* s = (Pm64Song*)archive;
    const u8* file = s->bank[(bank >> 4) & 7][(patch >> 4) & 15];
    const Pm64Tone* tone = sampleOf(s, file, patch & 15);
    const u32 env = tone != NULL ? rd32(s->sbn + tone->id + 0x2C) : 0;
    const int which = bank & 3;
    shape->attack = shape->release = NULL;
    shape->limit = s->sbn + s->sbnSize;
    if (env != 0 && inRange(s, file + env, 8) && which < file[env] && inRange(s, file + env + 4 + which * 4, 4)) {
        const u8* const table = file + env;
        const u8* const attack = table + rd16(table + 4 + which * 4);
        const u8* const release = table + rd16(table + 6 + which * 4);
        if (inRange(s, attack, 2) && inRange(s, release, 2)) {
            shape->attack = attack;
            shape->release = release;
        }
    }
    return tone;
}

/* ---- the archive ---- */

static const u8* sbnFile(const Pm64Song* s, u32 index, int format, u32* size) {
    const u8* t;
    u32 count, off, data;
    if (s->sbnSize < 0x40 || memcmp(s->sbn, "SBN ", 4) != 0) {
        return NULL;
    }
    count = rd32(s->sbn + 0x14);
    t = s->sbn + rd32(s->sbn + 0x10);
    if (index >= count || !inRange(s, t + index * 8, 8)) {
        return NULL;
    }
    off = rd32(t + index * 8) & 0xFFFFFF;
    data = rd32(t + index * 8 + 4);
    if ((int)(data >> 24) != format || off == 0 || !inRange(s, s->sbn + off, data & 0xFFFFFF)) {
        return NULL;
    }
    if (size != NULL) {
        *size = data & 0xFFFFFF;
    }
    return s->sbn + off;
}

static int setOf(int bankSet) {
    /* the INIT list's bank sets (1 aux .. 6) to the patch's set indices */
    switch (bankSet) {
    case 1:
        return 0;
    case 2:
        return 1;
    case 3:
        return 3;
    case 4:
        return 4;
    case 5:
        return 5;
    case 6:
        return 6;
    default:
        return -1;
    }
}

static int loadInit(Pm64Song* s, int songId) {
    const u8* init;
    u32 io, bankList, bankSize, songList, songSize, extra, i, size;
    const u8* song;
    if (s->sbnSize < 0x40 || (io = rd32(s->sbn + 0x24)) == 0 || !inRange(s, s->sbn + io, 0x20)) {
        return 0;
    }
    init = s->sbn + io;
    bankList = rd16(init + 8);
    bankSize = rd16(init + 0x0A);
    songList = rd16(init + 0x0C);
    songSize = rd16(init + 0x0E);
    extra = rd16(init + 0x10);
    if (songId < 0 || (u32)(songId + 1) * 8 > songSize || !inRange(s, init + songList + songId * 8, 8)) {
        return 0;
    }
    /* banks loaded at start */
    for (i = 0; i + 4 <= bankSize && i < 80 * 4; i += 4) {
        const u8* e = init + bankList + i;
        const u8* bk;
        int set;
        if (!inRange(s, e, 4) || rd16(e) == 0xFFFF) {
            break;
        }
        set = setOf(e[3]);
        if (set >= 0 && e[2] < 16 && (bk = sbnFile(s, rd16(e), 0x30, NULL)) != NULL) {
            s->bank[set][e[2]] = bk;
            if (set == 0) {
                s->bank[7][e[2]] = bk;
            }
        }
    }
    song = init + songList + songId * 8;
    if (rd16(song) == 0xFFFF || (s->song = sbnFile(s, rd16(song), 0x10, &s->songSize)) == NULL) {
        return 0;
    }
    for (i = 0; i < 3; i++) {
        const u8* bk = rd16(song + 2 + i * 2) != 0 ? sbnFile(s, rd16(song + 2 + i * 2), 0x30, NULL) : NULL;
        if (bk != NULL) {
            s->bank[0][i] = bk;
            s->bank[7][i] = bk;
        }
    }
    /* PER and PRG: the extra list's second and third */
    if (inRange(s, init + extra, 6)) {
        const u8* f;
        if ((f = sbnFile(s, rd16(init + extra + 2), 0x40, &size)) != NULL && size > 0x10) {
            s->drums = f + 0x10;
            s->drumCount = (rd32(f + 4) > 0x10 ? rd32(f + 4) - 0x10 : 0) / 12;
            if (s->drumCount > 72) {
                s->drumCount = 72;
            }
        }
        if ((f = sbnFile(s, rd16(init + extra + 4), 0x40, &size)) != NULL && size > 0x10) {
            s->sounds = f + 0x10;
            s->soundCount = (rd32(f + 4) > 0x10 ? rd32(f + 4) - 0x10 : 0) / 8;
            if (s->soundCount > 64) {
                s->soundCount = 64;
            }
        }
    }
    return 1;
}


static float reverbSample(Pm64Song* s, float in) {
    float out = 0.0f;
    int k;
    for (k = 0; k < 4; k++) {
        float* b = &s->comb[k][s->combAt[k]];
        const float y = *b;
        s->combLp[k] = y * 0.6f + s->combLp[k] * 0.4f;
        *b = in + s->combLp[k] * 0.78f;
        if (++s->combAt[k] >= s->combLen[k]) {
            s->combAt[k] = 0;
        }
        out += y;
    }
    out *= 0.25f;
    for (k = 0; k < 2; k++) {
        float* b = &s->ap[k][s->apAt[k]];
        const float y = *b;
        *b = out + y * 0.5f;
        out = y - out * 0.5f;
        if (++s->apAt[k] >= s->apLen[k]) {
            s->apAt[k] = 0;
        }
    }
    return out;
}


/* what the player said for the frame's start, and a cut within it */
static void hear(Mixed* v, const Pm64Heard* h) {
    if (h->stop) {
        v->playing = 0;
    }
    if (h->start) {
        v->playing = h->tone != NULL && h->tone->pcm != NULL;
        v->pos = 0.0;
        v->loopsLeft = h->tone != NULL ? h->tone->loopCount : 0;
        v->gainL = v->gainR = v->wet = 0.0f;
    }
    if (h->aim) {
        const float vol = (float)h->level * (float)h->level / 32768.0f / 32768.0f; /* squared, as the N64's */
        const float a = (float)(h->pan > 127 ? 127 : h->pan) / 127.0f * 1.5707963f;
        v->toL = vol * cosf(a);
        v->toR = vol * sinf(a);
        v->toWet = vol * (float)(h->reverb > 127 ? 127 : h->reverb) / 127.0f;
        v->rampLeft = h->ramp > 0 ? h->ramp : FRAME;
    }
    if (h->cut) {
        v->toL = v->toR = v->toWet = 0.0f;
        v->rampLeft = FRAME;
    }
}

static void mixFrame(Pm64Song* s) {
    float mix[FRAME * 2];
    float wet[FRAME];
    int i, k;
    memset(mix, 0, sizeof(mix));
    memset(wet, 0, sizeof(wet));
    for (i = 0; i < VOICES; i++) {
        Mixed* v = &s->voice[i];
        const Pm64Tone* in = s->heard[i].tone;
        float step, dl, dr, dw;
        hear(v, &s->heard[i]);
        if (!v->playing || in == NULL) {
            continue;
        }
        step = s->heard[i].pitch < 1.99996f ? s->heard[i].pitch : 1.99996f;
        {
            const int n = v->rampLeft > FRAME ? FRAME : v->rampLeft;
            const float r = v->rampLeft > 0 ? (float)n / (float)v->rampLeft : 1.0f;
            const float eL = v->gainL + (v->toL - v->gainL) * r;
            const float eR = v->gainR + (v->toR - v->gainR) * r;
            const float eW = v->wet + (v->toWet - v->wet) * r;
            dl = (eL - v->gainL) / FRAME;
            dr = (eR - v->gainR) / FRAME;
            dw = (eW - v->wet) / FRAME;
            v->rampLeft -= n;
        }
        for (k = 0; k < FRAME; k++) {
            const s32 p = (s32)v->pos;
            const float f = (float)(v->pos - p);
            s32 q = p + 1;
            float smp;
            if (in->loopEnd != 0 && v->loopsLeft != 0 && q >= in->loopEnd) {
                q = in->loopStart + (q - in->loopEnd);
            }
            if (p >= in->length) {
                v->playing = 0;
                break;
            }
            smp = (float)in->pcm[p] + ((q < in->length ? (float)in->pcm[q] : 0.0f) - (float)in->pcm[p]) * f;
            mix[k * 2] += smp * v->gainL;
            mix[k * 2 + 1] += smp * v->gainR;
            wet[k] += smp * v->wet;
            v->gainL += dl;
            v->gainR += dr;
            v->wet += dw;
            v->pos += step;
            if (in->loopEnd != 0 && v->loopsLeft != 0 && v->pos >= in->loopEnd) {
                v->pos -= in->loopEnd - in->loopStart;
                if (v->loopsLeft > 0) {
                    v->loopsLeft--;
                }
            }
        }
        if (!v->playing) {
            pm64SeqSampleOver(s->seq, i); /* (the sample ran out: the voice is free) */
        }
    }
    /* The output: brought to the game's own music's level (Toad Town measured about 6 dB under TTYD's Rogueport
     * theme on the same channel at the same volume, so x1.95 over the old 0.8), then a peak limiter: past
     * kLimKnee the gain drops at once to keep the peak at the knee and comes back over about 80 ms, and a soft
     * knee above it keeps whatever slips through (the first sample of a sudden peak) under full scale. */
    for (k = 0; k < FRAME; k++) {
        static const float kGain = 1.8f, kLimKnee = 26000.0f, kRelease = 0.0004f;
        const float r = reverbSample(s, wet[k] * 0.5f);
        float o[2], peak;
        o[0] = (mix[k * 2] + r * 0.7f) * kGain * s->trim;
        o[1] = (mix[k * 2 + 1] + r * 0.7f) * kGain * s->trim;
        peak = fabsf(o[0]) > fabsf(o[1]) ? fabsf(o[0]) : fabsf(o[1]);
        s->limGain += (1.0f - s->limGain) * kRelease;
        if (peak * s->limGain > kLimKnee) {
            s->limGain = kLimKnee / peak;
        }
        for (i = 0; i < 2; i++) {
            float x = o[i] * s->limGain;
            const float ax = fabsf(x);
            if (ax > kLimKnee) {
                /* soft knee: kLimKnee .. +inf onto kLimKnee .. 32767 */
                const float room = 32767.0f - kLimKnee;
                const float y = kLimKnee + room * tanhf((ax - kLimKnee) / room);
                x = x < 0.0f ? -y : y;
            }
            s->frame[k * 2 + i] = (short)(x > 32767.0f ? 32767 : x < -32768.0f ? -32768 : (int)x);
        }
    }
}

/* ---- each song's level ----
 * The songs were mixed for the N64's own levels, some well under or over the rest. Measured with TTYD_PM64_LOUDNESS
 * (portPm64LoudnessReport: the gated RMS of each song's first minute through this player, 11-25: the places' and
 * battles' songs' middle -16.6 dB), each song more than 3 dB from that middle is brought to about 2 dB from it;
 * the limiter after it keeps the peaks. (Pleasant Path, reported too quiet in Petal Meadows, measured -15.9 dB,
 * in the middle, and 1.2 dB over the game's own Petal Meadows in hei_01's mix: left as it is.) */
static const struct {
    int song;
    float trim;
} kSongTrims[] = {
    {0x00, 1.20f}, /* Toad Town -20.2 dB */
    {0x19, 1.62f}, /* Ruins Basement -22.8 */
    {0x26, 1.41f}, /* Yoshi's Village -21.6 */
    {0x1D, 1.23f}, /* Gusty Gulch -20.4 */
    {0x1B, 1.55f}, /* Boo's Mansion -22.4 */
    {0x3C, 1.38f}, /* Starborn Valley -21.4 */
    {0x61, 1.17f}, /* Shooting Star Summit -20.0 */
    {0x37, 1.36f}, /* Crystal Palace -21.3 */
    {0x5F, 0.78f}, /* Bowser's Castle Falls -12.4 */
    {0x05, 0.87f}, /* Final Bowser Battle -13.4 */
};

static float songTrim(int songId) {
    size_t i;
    for (i = 0; i < sizeof(kSongTrims) / sizeof(kSongTrims[0]); i++) {
        if (kSongTrims[i].song == songId) {
            return kSongTrims[i].trim;
        }
    }
    return 1.0f;
}

/* ---- the API ---- */

static void audioFrame(Pm64Song* s) {
    int i, any = 0;
    pm64SeqFrame(s->seq, s->heard);
    mixFrame(s);
    for (i = 0; i < VOICES; i++) {
        any |= s->voice[i].playing;
    }
    s->ended = pm64SeqOver(s->seq) && !any;
}

static Pm64Song* songOpen(int songId, int variation) {
    size_t size;
    const u8* sbn = portPm64Linked() != PM64_NONE ? portPm64Segment(PM64_SEG_AUDIO, &size) : NULL;
    Pm64Song* s;
    int k;
    static const int kComb[4] = {1116, 1188, 1277, 1356};
    static const int kAp[2] = {556, 441};
    if (sbn == NULL || size < 0x40) {
        return NULL;
    }
    if ((s = (Pm64Song*)calloc(1, sizeof(Pm64Song))) == NULL) {
        return NULL;
    }
    s->sbn = sbn;
    s->sbnSize = size;
    if (!portPm64AudioHold(sbn, 1)) { /* (the segment stays while the song plays, an unlink or not) */
        free(s);
        return NULL;
    }
    if (loadInit(s, songId)) {
        Pm64SongFiles f;
        memset(&f, 0, sizeof(f));
        f.song = s->song;
        f.songSize = s->songSize;
        f.drums = s->drums;
        f.drumCount = s->drumCount;
        f.sounds = s->sounds;
        f.soundCount = s->soundCount;
        f.tone = toneFor;
        f.archive = s;
        s->seq = pm64SeqOpen(&f, variation);
    }
    if (s->seq == NULL) {
        portPm64SongClose(s);
        return NULL;
    }
    for (k = 0; k < 4; k++) {
        s->combLen[k] = kComb[k];
    }
    for (k = 0; k < 2; k++) {
        s->apLen[k] = kAp[k];
    }
    s->limGain = 1.0f;
    s->trim = songTrim(songId);
    s->frameAt = FRAME;
    return s;
}

Pm64Song* portPm64SongOpen(int songId) {
    return songOpen(songId, 0);
}

int portPm64SongRender(Pm64Song* s, short* out, int frames) {
    int n = 0;
    if (s == NULL) {
        return 0;
    }
    while (n < frames) {
        int take;
        if (s->frameAt >= FRAME) {
            if (s->ended) {
                break;
            }
            audioFrame(s);
            s->frameAt = 0;
        }
        take = FRAME - s->frameAt;
        if (take > frames - n) {
            take = frames - n;
        }
        memcpy(out + n * 2, s->frame + s->frameAt * 2, (size_t)take * 2 * sizeof(short));
        s->frameAt += take;
        n += take;
    }
    return n;
}

void portPm64SongClose(Pm64Song* s) {
    int i;
    if (s == NULL) {
        return;
    }
    if (s->seq != NULL) {
        pm64SeqClose(s->seq);
    }
    for (i = 0; i < s->tones; i++) {
        free((void*)s->tone[i].pcm);
    }
    portPm64AudioHold(s->sbn, -1);
    free(s);
}

/* ---- TTYD tracks to PM64 songs (the song list is kept out of the docs) ---- */

typedef struct {
    const char* track; /* without "BGM_" and the "M_" of the muffled copies */
    int song;
} TrackSong;

static const TrackSong kTrackSongs[] = {
    {"TITLE1", 0x6A},           {"FILE_MENU1", 0x69},        {"OPENING1", 0x95},
    {"ENDING1", 0x3F},          {"STAFF_ROLL1", 0x6E},
    {"STG0_GOR1", 0x00},        {"STG0_TIK1", 0x4B},         {"STG0_TIK2", 0x19},
    {"STG0_CSN1", 0x5D},        {"STG0_100DN1", 0x65},
    {"STG1_HEI1", 0x11},        {"STG1_NOK1", 0x13},         {"STG1_TORIDE1", 0x18},
    {"STG1_GON1", 0x14},
    {"STG2_WIN1", 0x1A},        {"STG2_MRI1", 0x25},         {"STG2_MRI2", 0x26},
    {"STG3_URN1", 0x20},        {"STG3_TOU1", 0x21},         {"STG3_TOU2", 0x85},
    {"STG4_USU1", 0x1D},        {"STG4_GRA1", 0x1A},         {"STG4_JIN1", 0x1B},
    {"STG5_MUJ1", 0x24},        {"STG5_DOU1", 0x18},
    {"STG6_RSH1", 0x80},        {"STG6_RSH2", 0x79},         {"STG6_RSH3", 0x39},
    {"STG6_HOM1", 0x15},        {"STG6_EKI1", 0x3C},         {"STG6_PIK1", 0x31},
    {"STG6_PIK2", 0x35},
    {"STG7_BOM1", 0x38},        {"STG7_MON1", 0x61},         {"STG7_DUN1", 0x37},
    {"STG7_DUN2", 0x62},
    {"STG8_LST1", 0x64},        {"STG8_LST2", 0x65},         {"STG8_LST3", 0x5F},
    {"STGK_CASTLE1", 0x66},
    {"STGK_FIELD1", 0x11},      {"STGK_FIELD2", 0x66},       {"STGK_FIELD3", 0x24},
    {"STGK_FIELD4", 0x15},      {"STGK_FIELD1_UP1", 0x11},   {"STGK_FIELD1_UP2", 0x11},
    {"STGK_FIELD3_UP1", 0x24},  {"STGK_FIELD4_UP1", 0x15},
    {"ZAKO_BATTLE1", 0x02},     {"KOBOSS_BATTLE1", 0x03},    {"CHUBOSS_BATTLE1", 0x5B},
    {"BOSS_STG1_GONBABA1", 0x0D}, {"BOSS_STG3_3RDLEADER1", 0x0C}, {"BOSS_STG3_3WOMEN1", 0x0A},
    {"BOSS_STG3_CHAMP1", 0x08}, {"BOSS_STG3_GANCE1", 0x07},  {"BOSS_STG4_RUNPELL1", 0x0B},
    {"BOSS_STG4_FAKEMARIO1", 0x09}, {"BOSS_STG5_KORTESS1", 0x0F}, {"BOSS_STG5_SHIP1", 0x04},
    {"BOSS_STG6_GREAT_MOAMOA1", 0x0E}, {"BOSS_STG8_3RDHEAD1", 0x0D}, {"BOSS_STG8_WITCH", 0x2C},
    {"BOSS_STG8_KOOPA", 0x67},  {"BOSS_STG8_LAST_BOSS1", 0x05}, {"BOSS_STG8_LAST_BOSS2", 0x05},
    {"BATTLE_WIN1", 0x8B},      {"BATTLE_WIN2", 0x8B},       {"BATTLE_WIN3", 0x8B},
    {"BATTLE_LOSE1", 0x87},
    {"EVT_DANGER1", 0x6B},      {"EVT_DANGER2", 0x27},       {"EVT_REST1", 0x88},
    {"EVT_PEACH1", 0x73},       {"EVT_MARIO_HOUSE1", 0x94},  {"EVT_MARIO_HOUSE2", 0x94},
    {"EVT_KUPPA1", 0x66},       {"EVT_KUPPA2", 0x66},        {"EVT_MINIGAME1", 0x85},
    {"EVT_COOKING1", 0x71},     {"EVT_HAPPY1", 0x7F},        {"EVT_STAGE_CLEAR1", 0x40},
    {"EVT_SAILING1", 0x81},     {"EVT_STG4_TRAIN1", 0x80},   {"EVT_PEACH_WALTZ1", 0x68},
    {"EVT_WITCH1", 0x46},       {"EVT_QUIZ1", 0x77},         {"EVT_QUIZ2", 0x77},
    {"EVT_DOT_MARIO1", 0x85},
    {"FF_GET_PARTY1", 0x82},    {"FF_GET_STARSTONE1", 0x40}, {"FF_STG_START1", 0x41},
    {"FF_POWERUP1", 0x8E},      {"FF_GO_SLEEPING1", 0x88},
    {"FF_KUPPA_GOAL1", 0x40},   {"FF_KUPPA_DOWN1", 0x87},
};

/* (each name is also the player's file name for the song, PM64_ and the name in capitals: portPm64SongFileName,
   docs/SOUND.md. Renaming one renames the player's file: keep them) */
static const struct {
    int song;
    const char* name;
} kSongNames[] = {
    {0x00, "Toad Town"}, {0x02, "Battle"}, {0x03, "Special Battle"}, {0x04, "Jr. Troopa Battle"},
    {0x05, "Final Bowser Battle"}, {0x07, "Goomba King Battle"}, {0x08, "Koopa Bros. Battle"},
    {0x09, "Fake Bowser Battle"}, {0x0A, "Tutankoopa Battle"}, {0x0B, "Tubba Blubba Battle"},
    {0x0C, "General Guy Battle"}, {0x0D, "Lava Piranha Battle"}, {0x0E, "Huff N. Puff Battle"},
    {0x0F, "Crystal King Battle"}, {0x11, "Pleasant Path"}, {0x13, "Koopa Village"},
    {0x14, "Koopa Bros. Fortress"}, {0x15, "Dry Dry Outpost"}, {0x18, "Dry Dry Ruins"},
    {0x19, "Ruins Basement"}, {0x1A, "Forever Forest"}, {0x1B, "Boo's Mansion"}, {0x1D, "Gusty Gulch"},
    {0x20, "Shy Guy's Toy Box"}, {0x21, "Toy Box Train"}, {0x24, "Jade Jungle"}, {0x25, "Deep Jungle"},
    {0x26, "Yoshi's Village"}, {0x27, "Yoshi's Panic"}, {0x2C, "Master Battle"}, {0x31, "Flower Fields"},
    {0x35, "Sun Tower"}, {0x37, "Crystal Palace"}, {0x38, "Shiver City"}, {0x39, "Penguin Mystery"},
    {0x3C, "Starborn Valley"}, {0x3F, "Peach's Castle Party"}, {0x40, "Chapter End"},
    {0x41, "Chapter Start"}, {0x42, "Item Upgrade"}, {0x46, "Kammy Koopa"}, {0x4B, "Toad Town Tunnels"},
    {0x5B, "Miniboss Battle"},
    {0x5D, "Club 64"}, {0x5F, "Bowser's Castle Falls"}, {0x60, "Star Haven"}, {0x61, "Shooting Star Summit"},
    {0x62, "Starship"}, {0x64, "Bowser's Castle"}, {0x65, "Bowser's Castle Caves"},
    {0x66, "Bowser's Theme"}, {0x67, "Bowser Battle"}, {0x68, "Peach's Wishes"}, {0x69, "File Select"},
    {0x6A, "Main Theme"}, {0x6B, "Bowser Attacks"}, {0x6E, "The End"}, {0x71, "Stirring the Cake"},
    {0x73, "Prisoner Peach"}, {0x77, "Peach's Quiz"}, {0x79, "Whodunit"}, {0x7F, "Sunshine Returns"},
    {0x80, "Riding the Rails"}, {0x81, "Riding the Whale"}, {0x82, "New Partner"}, {0x85, "Playroom"},
    {0x87, "Game Over"}, {0x88, "Taking a Rest"}, {0x8B, "Battle Won"}, {0x8D, "Boo Minigame"},
    {0x8E, "Level Up"}, {0x94, "Mario Bros.' House"}, {0x95, "Story"},
};

const char* portPm64SongName(int songId) {
    size_t i;
    for (i = 0; i < sizeof(kSongNames) / sizeof(kSongNames[0]); i++) {
        if (kSongNames[i].song == songId) {
            return kSongNames[i].name;
        }
    }
    return "";
}

int portPm64SongFileName(int songId, char* out, size_t size) {
    const char* n = portPm64SongName(songId);
    size_t k;
    int gap = 0;
    if (out == NULL || size < 6 || n[0] == '\0') {
        if (out != NULL && size > 0) {
            out[0] = '\0';
        }
        return 0;
    }
    memcpy(out, "PM64_", 5);
    k = 5;
    for (; *n != '\0' && k + 1 < size; n++) {
        const char c = *n;
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) {
            if (gap && out[k - 1] != '_') {
                out[k++] = '_';
            }
            out[k++] = c;
            gap = 0;
        } else if (c >= 'a' && c <= 'z') {
            if (gap && out[k - 1] != '_') {
                out[k++] = '_';
            }
            out[k++] = (char)(c - 32);
            gap = 0;
        } else if (c != '\'' && c != '.') {
            gap = 1; /* (a space, a dash: one _; an apostrophe or a full stop: nothing) */
        }
    }
    out[k < size ? k : size - 1] = '\0';
    return 1;
}

int portPm64SongCount(void) {
    return (int)(sizeof(kSongNames) / sizeof(kSongNames[0]));
}

int portPm64SongAt(int i) {
    return i >= 0 && i < portPm64SongCount() ? kSongNames[i].song : -1;
}

int portPm64SongForTrack(const char* track) {
    size_t i;
    if (track == NULL || strncmp(track, "BGM_", 4) != 0) {
        return -1;
    }
    track += 4;
    if (strncmp(track, "M_", 2) == 0) {
        track += 2;
    }
    for (i = 0; i < sizeof(kTrackSongs) / sizeof(kTrackSongs[0]); i++) {
        if (strcmp(kTrackSongs[i].track, track) == 0) {
            return kTrackSongs[i].song;
        }
    }
    return -1;
}

/* The Pianta Parlor's four games (yuu_00..03) share one track, BGM_EVT_MINIGAME1: each plays one of Paper Mario
 * 64's own minigame and toy-box songs, matched to its mood. The Plane game the Playroom's (Jump Attack's
 * and Smash Attack's room), the Boat game the Boo Minigame's (a quick, playful chase), the Tube game's rolling course
 * Toy Box Train, the Paper game's slots Shy Guy's Toy Box; anywhere else the track is the Playroom's (kTrackSongs). */
static const struct {
    const char* map;
    int song;
} kMinigameRooms[] = {
    {"yuu_00", 0x85}, /* Plane game: Playroom */
    {"yuu_01", 0x8D}, /* Boat game: Boo Minigame */
    {"yuu_02", 0x21}, /* Tube game: Toy Box Train */
    {"yuu_03", 0x20}, /* Paper game: Shy Guy's Toy Box */
};

/* the minigame room's own song for track in map, or -1 */
static int minigameRoomSong(const char* track, const char* map) {
    size_t i;
    if (track == NULL || map == NULL || strcmp(track, "BGM_EVT_MINIGAME1") != 0) {
        return -1;
    }
    for (i = 0; i < sizeof(kMinigameRooms) / sizeof(kMinigameRooms[0]); i++) {
        if (strcmp(map, kMinigameRooms[i].map) == 0) {
            return kMinigameRooms[i].song;
        }
    }
    return -1;
}

/* a place's or a battle's own song (looping music the player sits in), not a scene's or a jingle */
static int loudnessCounts(const char* track) {
    return strncmp(track, "STG", 3) == 0 || strstr(track, "_BATTLE1") != NULL || strncmp(track, "BOSS_", 5) == 0;
}

/* tests (tools/port/audio_oracle.py pm64): $TTYD_PM64_SONG_DUMP=<folder>: each song as this player renders it, from
   its start for the report's seconds, to <folder>/<id>_<name>.wav (32 kHz stereo), and the frames where its
   composition took its endless loop to <folder>/<id>_<name>.loops (one frame a line): the seams to check */
static void songDump(const char* dir, int song, int seconds) {
    enum { STEP = 160 }; /* 5 ms: a seam's frame to within it */
    static short buf[STEP * 2];
    char path[700], name[64];
    const char* n = portPm64SongName(song);
    Pm64Song* s = portPm64SongOpen(song);
    FILE *w, *l;
    unsigned frames = 0, total = (unsigned)seconds * 32000u, i;
    int jumps = 0;
    if (s == NULL) {
        return;
    }
    for (i = 0; n[i] != '\0' && i + 1 < sizeof(name); i++) {
        const char c = n[i];
        name[i] = (char)((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ? c : '_');
    }
    name[i] = '\0';
    portMkdir(dir);
    snprintf(path, sizeof(path), "%s/%02X_%s.wav", dir, song, name);
    w = fopen(path, "wb");
    snprintf(path, sizeof(path), "%s/%02X_%s.loops", dir, song, name);
    l = fopen(path, "w");
    if (w == NULL || l == NULL) {
        if (w != NULL) fclose(w);
        if (l != NULL) fclose(l);
        portPm64SongClose(s);
        return;
    }
    {
        static const unsigned char hdr[44] = {'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ',
                                              16, 0, 0, 0, 1, 0, 2, 0, 0x00, 0x7D, 0, 0, 0x00, 0xF4, 1, 0, 4, 0, 16, 0,
                                              'd', 'a', 't', 'a', 0, 0, 0, 0};
        fwrite(hdr, 1, sizeof(hdr), w);
    }
    while (frames < total) {
        const int got = portPm64SongRender(s, buf, STEP);
        if (got <= 0) {
            break;
        }
        if (pm64SeqLoopsTaken(s->seq) != jumps) {
            jumps = pm64SeqLoopsTaken(s->seq);
            fprintf(l, "%u\n", frames);
        }
        fwrite(buf, 4, (size_t)got, w);
        frames += (unsigned)got;
        if (got < STEP) {
            break;
        }
    }
    {
        const unsigned data = frames * 4u, riff = 36u + data;
        unsigned char b[4];
        fseek(w, 4, SEEK_SET);
        b[0] = (unsigned char)riff; b[1] = (unsigned char)(riff >> 8); b[2] = (unsigned char)(riff >> 16); b[3] = (unsigned char)(riff >> 24);
        fwrite(b, 1, 4, w);
        fseek(w, 40, SEEK_SET);
        b[0] = (unsigned char)data; b[1] = (unsigned char)(data >> 8); b[2] = (unsigned char)(data >> 16); b[3] = (unsigned char)(data >> 24);
        fwrite(b, 1, 4, w);
    }
    fclose(w);
    fclose(l);
    portPm64SongClose(s);
    printf("[pm64] song dump 0x%02X %s: %u frames, %d endless-loop jumps\n", song, n, frames, jumps);
}

void portPm64LoudnessReport(int seconds) {
    enum { BLOCK = 12800, MAXS = sizeof(kTrackSongs) / sizeof(kTrackSongs[0]) }; /* 400 ms */
    static short buf[BLOCK * 2];
    static double level[MAXS], sorted[MAXS];
    size_t i, j;
    int n = 0;
    double mid = 0.0;
    if (seconds <= 0) {
        seconds = 60;
    }
    for (i = 0; i < MAXS; i++) {
        level[i] = -99.0;
    }
    for (i = 0; i < MAXS; i++) {
        const int song = kTrackSongs[i].song;
        Pm64Song* s;
        double sum = 0.0, peak = 0.0;
        long long counted = 0;
        int b, blocks = seconds * 32000 / BLOCK;
        for (j = 0; j < i && kTrackSongs[j].song != song; j++) {
        }
        if (j < i) {
            continue; /* (each song once) */
        }
        /* (tests: every song rendered before the first frame, minutes long on a loaded machine: progress, not a
           stall for $TTYD_WATCHDOG; roomchg_parlor_pm64 was killed at 60 s mid-pass) */
        portWatchdogFrame();
        if (getenv("TTYD_PM64_SONG_DUMP") != NULL && getenv("TTYD_PM64_SONG_DUMP")[0] != '\0') {
            songDump(getenv("TTYD_PM64_SONG_DUMP"), song, seconds);
        }
        if ((s = portPm64SongOpen(song)) == NULL) {
            continue;
        }
        for (b = 0; b < blocks; b++) {
            const int n = portPm64SongRender(s, buf, BLOCK);
            double e = 0.0;
            int k;
            for (k = 0; k < n * 2; k++) {
                const double x = buf[k] / 32768.0;
                e += x * x;
                peak = fabs(x) > peak ? fabs(x) : peak;
            }
            if (n > 0 && e / (n * 2) > 1e-5) { /* (gated: blocks under -50 dBFS left out) */
                sum += e;
                counted += n * 2;
            }
            if (n < BLOCK) {
                break;
            }
        }
        portPm64SongClose(s);
        level[i] = counted > 0 ? 10.0 * log10(sum / (double)counted) : -99.0;
        printf("[pm64] loudness 0x%02X %-24s %6.1f dB RMS, peak %5.1f dB, trim %.2f (BGM_%s)\n", song,
               portPm64SongName(song), level[i], peak > 0.0 ? 20.0 * log10(peak) : -99.0, songTrim(song),
               kTrackSongs[i].track);
        if (loudnessCounts(kTrackSongs[i].track) && level[i] > -99.0) {
            sorted[n++] = level[i];
        }
    }
    /* the places' and battles' songs' middle, and those more than 3 dB from it */
    for (i = 1; i < (size_t)n; i++) {
        for (j = i; j > 0 && sorted[j - 1] > sorted[j]; j--) {
            const double t = sorted[j];
            sorted[j] = sorted[j - 1];
            sorted[j - 1] = t;
        }
    }
    if (getenv("TTYD_PM64_SONG_DUMP") != NULL && getenv("TTYD_PM64_SONG_DUMP")[0] != '\0') {
        /* (and the songs features play that are no game track's: Star Haven's own, its room by the gold pipe) */
        static const int kFeatureSongs[] = {0x60, 0x8D, 0x20, 0x21}; /* (and the Parlor games' own, kMinigameRooms) */
        for (i = 0; i < sizeof(kFeatureSongs) / sizeof(kFeatureSongs[0]); i++) {
            songDump(getenv("TTYD_PM64_SONG_DUMP"), kFeatureSongs[i], seconds);
        }
    }
    mid = n > 0 ? sorted[n / 2] : 0.0;
    printf("[pm64] loudness: the places' and battles' songs' middle %.1f dB RMS (%d songs)\n", mid, n);
    for (i = 0; i < MAXS; i++) {
        if (loudnessCounts(kTrackSongs[i].track) && level[i] > -99.0 && fabs(level[i] - mid) > 3.0) {
            printf("[pm64] loudness outlier: 0x%02X %s %+.1f dB from the middle\n", kTrackSongs[i].song,
                   portPm64SongName(kTrackSongs[i].song), level[i] - mid);
        }
    }
    fflush(stdout);
}

/* Mixed by area: these areas (and the battles fought there) keep the game's
 * own music, the rest play PM64's: about half each, the same every time. */
static int areaKeepsTtyd(const char* map) {
    static const char* const kKeep[] = {"gor", "tik", "hei", "gon", "win", "tou", "usu", "jin",
                                        "dou", "rsh", "pik", "moo", "las", "aji", "bom", "jon"};
    size_t i;
    if (map == NULL || map[0] == '\0') {
        return 1;
    }
    for (i = 0; i < sizeof(kKeep) / sizeof(kKeep[0]); i++) {
        if (strncmp(map, kKeep[i], 3) == 0) {
            return 1;
        }
    }
    return 0;
}

/* a Paper Mario 64 boss fight's own battle song (portPm64MusicBossSong): armed as the fight is set up, played in
 * place of its battle track, let go at the first other track after it played */
static int sBossSong = -1, sBossPlayed;

void portPm64MusicBossSong(int songId) {
    sBossSong = songId;
    sBossPlayed = 0;
}

int portPm64MusicBossFor(const char* track) {
    const int* on = portSettingsDeclare("pm64_boss_music", 1, 0, 1);
    return sBossSong >= 0 && track != NULL && strcmp(track, PM64_BOSS_TRACK) == 0 && on != NULL && *on != 0 &&
                   portPm64Linked() != PM64_NONE
               ? sBossSong
               : -1;
}

void portPm64MusicBattleStarted(void) {
    if (!sBossPlayed) {
        sBossSong = -1;
    }
}

/* port/src/aurora/rogue_pm64_aurora.c: a roguelike run's Paper Mario 64 floors (none off Aurora) */
__attribute__((weak)) int portPm64MusicForced(const char* track) {
    (void)track;
    return -1;
}

/* Star Haven's partner talks (port/src/aurora/pm64_haven_aurora.c): the title theme plays while one is talked to */
static int sTitleHold;

void portPm64MusicTitleHold(int on) {
    sTitleHold = on;
}

/* a Super Block's upgrade (rank_blocks_aurora.c): its fanfare track plays PM64's jingle while held */
static int sJingleSong = -1;

void portPm64MusicJingleHold(int songId) {
    sJingleSong = songId;
}

int portPm64MusicTitleReady(void) {
    int* mode = portSettingsDeclare("pm64_music", 0, 0, 2);
    return mode != NULL && *mode != 0 && portPm64Linked() != PM64_NONE;
}

/* tests ($TTYD_PM64_MUSIC_CHECK="yuu_00:BGM_EVT_MINIGAME1,gor_03:BGM_STG0_CSN1"): what each track plays in each
   room by the settings now, logged once at the first track asked for ("[pm64] music check: ...") */
static void musicCheck(void) {
    static int sDone;
    const char* e = getenv("TTYD_PM64_MUSIC_CHECK");
    char list[1024], *item, *next;
    if (sDone || e == NULL || e[0] == '\0') {
        return;
    }
    sDone = 1;
    snprintf(list, sizeof(list), "%s", e);
    for (item = list; item != NULL; item = next) {
        char* colon;
        int song;
        next = strchr(item, ',');
        if (next != NULL) {
            *next++ = '\0';
        }
        colon = strchr(item, ':');
        if (colon == NULL) {
            continue;
        }
        *colon = '\0';
        song = portPm64MusicPick(colon + 1, item);
        if (song >= 0) {
            printf("[pm64] music check: %s in %s: 0x%02X %s\n", colon + 1, item, song, portPm64SongName(song));
        } else {
            printf("[pm64] music check: %s in %s: (the game's)\n", colon + 1, item);
        }
    }
    fflush(stdout);
}

int portPm64MusicPick(const char* track, const char* mapName) {
    static int* sMode;
    static int* sBossMusic;
    musicCheck();
    if (sMode == NULL) {
        sMode = portSettingsDeclare("pm64_music", 0, 0, 2);
        sBossMusic = portSettingsDeclare("pm64_boss_music", 1, 0, 1);
    }
    if (sTitleHold && track != NULL && strcmp(track, "BGM_TITLE1") == 0 && sMode != NULL && *sMode != 0 &&
        portPm64Linked() != PM64_NONE) {
        return portPm64SongForTrack(track); /* (whatever the area: the partner's talk) */
    }
    if (sJingleSong >= 0 && track != NULL && strcmp(track, PM64_JINGLE_TRACK) == 0 && portPm64Linked() != PM64_NONE) {
        return sJingleSong;
    }
    if (sBossSong >= 0) {
        if (track != NULL && strcmp(track, PM64_BOSS_TRACK) == 0) {
            if (sBossMusic != NULL && *sBossMusic != 0 && portPm64Linked() != PM64_NONE) {
                sBossPlayed = 1;
                return sBossSong;
            }
            /* (said: a boss on TTYD's mid-boss track is otherwise a mystery in a player's log) */
            printf("[music] %s: Paper Mario 64's boss song 0x%02X not played (%s): the game's track\n", track,
                   sBossSong, portPm64Linked() == PM64_NONE ? "no ROM linked" : "pm64_boss_music off");
            fflush(stdout);
        } else if (sBossPlayed) {
            sBossSong = -1; /* (the fight is over: its win jingle, the field's music) */
        }
    }
    if (portPm64Linked() != PM64_NONE) {
        const int forced = portPm64MusicForced(track); /* (a roguelike run's PM64 floor) */
        if (forced >= 0) {
            return forced;
        }
    }
    /* Star Haven's own room (pm64_haven_aurora.c): with a Paper Mario 64 ROM linked, its own Star Haven theme, whatever
       the area and whether or not the Soundtrack's Paper Mario 64 music is on (playtest 12-13: it played the Thousand-Year
       Door's chamber theme); not linked, the game's track stays */
    if (mapName != NULL && strcmp(mapName, "tik_hv") == 0 && track != NULL && strcmp(track, "BGM_STG0_TIK2") == 0 &&
        portPm64Linked() != PM64_NONE && !portNostalgicWorn()) {
        return 0x60;
    }
    if (sMode == NULL || *sMode == 0 || portPm64Linked() == PM64_NONE || portNostalgicWorn()) {
        return -1; /* (Nostalgic Tunes worn: the disc's music; a boss's own song above still plays) */
    }
    {
        /* a place's own pick (port/place_music.h: Audio > Soundtrack, Places' music): a song, or the game's; it
           wins over "by area" too */
        const int picked = portPlaceMusicPick(PORT_PLACE_MUSIC_PM64, track);
        if (picked != PORT_PLACE_MUSIC_NONE) {
            return picked == PORT_PLACE_MUSIC_GAME ? -1 : picked;
        }
    }
    if (sMode != NULL && *sMode == 2 && areaKeepsTtyd(mapName)) {
        return -1;
    }
    {
        const int room = minigameRoomSong(track, mapName); /* (a Pianta Parlor game's own) */
        if (room >= 0) {
            return room;
        }
    }
    return portPm64SongForTrack(track);
}
