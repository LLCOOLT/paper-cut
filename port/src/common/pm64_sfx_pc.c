/* Paper Mario 64's sound effects (port/include/port/pm64_sfx.h), our own half: the archive (its file table, banks,
 * samples), the table that says which of the game's sounds become which of PM64's, the places they play on, the
 * mixer. The scripts are read by the player behind pm64_fx_player.h. */
#include "port/file_pc.h"
#include "port/pm64_sfx.h"
#include "port/audio_mix.h"
#include "port/enemy_variant.h"
#include "port/pm64.h"
#include "port/pm64_sound_ids.h"
#include "port/settings.h"
#include "port/sound_shuffle.h"
#include "port/pm64_fx_player.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "battle/battle.h"
#include "battle/battle_unit.h"
#include "mario/mario_party.h"
#include "mario/mariost.h"
#include "party.h"

#define RATE PM64_RATE
#define FRAME PM64_FRAME
#define PLAYERS PM64_FX_PLACES
#define SLOTS 40
#define MAX_TONES 1024 /* (all sounds together use 632; at 256 the rest of a session stayed silent) */
#define SILENT_ID 0xFFFF /* the table's "no sound": the game's is silenced and nothing plays */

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

/* ---- the ROM's audio: the SBN, its SEF, the banks loaded at start, the instruments decoded ---- */

static struct {
    int ready;           /* 1 loaded, -1 tried and failed (until the link changes) */
    unsigned generation; /* portPm64Generation() it was loaded at */
    const u8* sbn;
    size_t sbnSize;
    const u8* sef;
    u32 sefSize;
    const u8* bank[8][16];
    Pm64Tone tone[MAX_TONES];
    const u8* toneAt[MAX_TONES];
    int tones;
} sRom;

/* (as offsets, never p + n: a damaged cache's n or offset can't wrap the test) */
static int within(const u8* base, size_t size, const u8* p, size_t n) {
    const uintptr_t at = (uintptr_t)p - (uintptr_t)base;
    return base != NULL && (uintptr_t)p >= (uintptr_t)base && at <= size && n <= size - at;
}

static int inRange(const u8* p, size_t n) {
    return within(sRom.sbn, sRom.sbnSize, p, n);
}

static const u8* sbnFile(u32 index, int format, u32* size) {
    const u8* t;
    u32 count, off, data;
    if (sRom.sbnSize < 0x40 || memcmp(sRom.sbn, "SBN ", 4) != 0) {
        return NULL;
    }
    count = rd32(sRom.sbn + 0x14);
    t = sRom.sbn + rd32(sRom.sbn + 0x10);
    if (index >= count || !inRange(t + index * 8, 8)) {
        return NULL;
    }
    off = rd32(t + index * 8) & 0xFFFFFF;
    data = rd32(t + index * 8 + 4);
    if ((int)(data >> 24) != format || off == 0 || !inRange(sRom.sbn + off, data & 0xFFFFFF)) {
        return NULL;
    }
    if (size != NULL) {
        *size = data & 0xFFFFFF;
    }
    return sRom.sbn + off;
}

/* VADPCM: 9-byte frames of 16 samples, an order-2 codebook (as pm64_music_pc.c) */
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

static Pm64Tone* sampleOf(const u8* bk, int ins) {
    const u8* r;
    u32 off, wav, len, book;
    s16* pcm;
    int i, type, codebookSize;
    Pm64Tone* in;
    if (bk == NULL || ins < 0 || ins > 15 || !inRange(bk, 0x40)) {
        return NULL;
    }
    off = rd16(bk + 0x12 + ins * 2);
    if (off == 0 || !inRange(bk + off, 0x30)) {
        return NULL;
    }
    r = bk + off;
    for (i = 0; i < sRom.tones; i++) {
        if (sRom.toneAt[i] == r) {
            return sRom.tone[i].pcm != NULL ? &sRom.tone[i] : NULL;
        }
    }
    if (sRom.tones >= MAX_TONES) {
        return NULL;
    }
    sRom.toneAt[sRom.tones] = r;
    in = &sRom.tone[sRom.tones++];
    memset(in, 0, sizeof(*in));
    in->id = (u32)(r - sRom.sbn);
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
    if (len == 0 || !inRange(bk + wav, len)) {
        return NULL;
    }
    if (type == 0) {
        const s32 frames = (s32)(len / 9);
        if (book == 0 || codebookSize < 32 || !inRange(bk + book, (size_t)codebookSize)) {
            return NULL;
        }
        in->length = frames * 16;
        if ((in->pcm = pcm = (s16*)malloc((size_t)in->length * sizeof(s16) + 2)) == NULL) {
            return NULL;
        }
        vadpcmDecode(bk + wav, frames, bk + book, codebookSize / 32, pcm);
    } else {
        s32 k;
        in->length = (s32)(len / 2);
        if ((in->pcm = pcm = (s16*)malloc((size_t)in->length * sizeof(s16) + 2)) == NULL) {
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
    const u8* file = sRom.bank[(bank >> 4) & 7][(patch >> 4) & 15];
    const Pm64Tone* tone = sampleOf(file, patch & 15);
    const u32 env = tone != NULL ? rd32(sRom.sbn + tone->id + 0x2C) : 0;
    const int which = bank & 3;
    (void)archive;
    shape->attack = shape->release = NULL;
    shape->limit = sRom.sbn + sRom.sbnSize;
    if (env != 0 && inRange(file + env, 8) && which < file[env] && inRange(file + env + 4 + which * 4, 4)) {
        const u8* const table = file + env;
        const u8* const attack = table + rd16(table + 4 + which * 4);
        const u8* const release = table + rd16(table + 6 + which * 4);
        if (inRange(attack, 2) && inRange(release, 2)) {
            shape->attack = attack;
            shape->release = release;
        }
    }
    return tone;
}

/* the INIT's banks and the SEF; 1 when they're there and held (romReady publishes them). The game thread,
 * outside the lock: the first call reads the whole segment from disk (several MB), and the audio thread
 * doesn't look at sRom until ready is 1 */
static Pm64Fx* sNewFx; /* romLoad made it, romReady publishes it */
static const char* sWhyNot = ""; /* why romLoad gave 0 */

static int romLoad(void) {
    size_t size;
    const u8* init;
    u32 io, bankList, bankSize, extra, i;
    sRom.generation = portPm64Generation();
    sRom.ready = -1;
    if ((sRom.sbn = portPm64Segment(PM64_SEG_AUDIO, &size)) == NULL || size < 0x40) {
        sRom.sbn = NULL;
        sWhyNot = "the cache's sound part couldn't be read";
        return 0;
    }
    sRom.sbnSize = size;
    if ((io = rd32(sRom.sbn + 0x24)) == 0 || !inRange(sRom.sbn + io, 0x20)) {
        sWhyNot = "no table of the sound banks in it";
        return 0;
    }
    init = sRom.sbn + io;
    bankList = rd16(init + 8);
    bankSize = rd16(init + 0x0A);
    extra = rd16(init + 0x10);
    for (i = 0; i + 4 <= bankSize && i < 80 * 4; i += 4) {
        const u8* e = init + bankList + i;
        const u8* bk;
        int set;
        if (!inRange(e, 4) || rd16(e) == 0xFFFF) {
            break;
        }
        /* the INIT list's bank sets (1 aux, 2, 3 music, 4..6) to the patches' set indices */
        set = e[3] == 1 ? 0 : e[3] == 2 ? 1 : e[3] >= 3 && e[3] <= 6 ? e[3] : -1;
        if (set >= 0 && e[2] < 16 && (bk = sbnFile(rd16(e), 0x30, NULL)) != NULL) {
            sRom.bank[set][e[2]] = bk;
            if (set == 0) {
                sRom.bank[7][e[2]] = bk;
            }
        }
    }
    if (!inRange(init + extra, 2) || (sRom.sef = sbnFile(rd16(init + extra), 0x20, &sRom.sefSize)) == NULL ||
        sRom.sefSize < 0x22 || memcmp(sRom.sef, "SEF ", 4) != 0) {
        sRom.sef = NULL;
        sWhyNot = "no sound effects in it";
        return 0;
    }
    {
        Pm64FxFiles files;
        files.effects = sRom.sef;
        files.effectsSize = sRom.sefSize;
        files.tone = toneFor;
        files.archive = NULL;
        if ((sNewFx = pm64FxOpen(&files, 0)) == NULL) {
            sWhyNot = "out of memory";
            return 0;
        }
    }
    /* (the segment stays while we read it, an unlink or not) */
    if (!portPm64AudioHold(sRom.sbn, 1)) {
        pm64FxClose(sNewFx);
        sNewFx = NULL;
        sWhyNot = "too many of its songs are open";
        return 0;
    }
    return 1;
}

/* ---- the places the sounds play on ---- */

typedef struct Mixed { /* a voice as the mixer has it */
    int playing;
    double pos;
    s32 loopsLeft;
    float gainL, gainR; /* now */
    float toL, toR;     /* where they glide */
    s32 rampLeft;
} Mixed;

typedef struct Player {
    u16 soundId;
    int priority;
    int owner;  /* the game's effect slot, or -1 */
    unsigned serial;
    int orphan; /* audio frames since its slot ended (0: still live) */
    int asked;  /* portPm64SfxStopName stopped it (a loop ended by its move) */
    int cap;    /* how many it may go on for then */
    int fixedVol; /* without a slot: its volume */
    int scripted; /* its script ran after the last frame */
    Mixed v;
} Player;

static struct {
    int vol, pan;      /* the game's for the slot, each frame */
    unsigned serial;   /* the sound armed (serial) */
    u16 sound;         /* its PM64 sound, 0 none */
    int live;          /* the slot was seen this frame */
    int started;       /* its PM64 sound was started (once a slot's sound) */
    int maxFrames;     /* the PM64 sound's longest life after its slot ended (audio frames) */
    int standIn;       /* the game's own is silent by its entry (volume 0: Mario's jump): ours at STAND_IN_VOL */
} sSlot[SLOTS];

/* A game sound silent by its entry (volume 0: Mario's field and battle jump, only his voice heard) has no level of
 * its own; the game passes its stand-ins the volume as if the entry were full (127). PM64 plays Mario's jump and his
 * hammer swing at one level (both at the player, the default volume), and the hammer swing here plays at the game's
 * hammer entry (SFX_MARIO_HAMMER_FURU1, 80): the jump at the same, PM64's own balance. At 127 it came out ~8 dB
 * over that, ~5 dB over Mario's jump voice under it (the audio oracle's aoracle_sfx_pm64: the jump-voice window
 * +6.5 dB against the GameCube's, where the jump itself is silent). */
#define STAND_IN_VOL 80

static Player sPlayer[PLAYERS];
static Pm64Fx* sFx; /* there while sRom.ready is 1 */
static Pm64Heard sHeard[PLAYERS];
/* a spin lock (as pm64_pc.c's audio lock): the game thread holds it for a table entry's start, the audio thread
 * for one mix call */
static char sLock;
#define LOCK() while (__atomic_test_and_set(&sLock, __ATOMIC_ACQUIRE))
#define UNLOCK() __atomic_clear(&sLock, __ATOMIC_RELEASE)

static int doing(int i) {
    return sFx != NULL ? pm64FxDoing(sFx, i) : 0;
}

static int slotVolume(const Player* p) {
    return p->owner >= 0 ? sSlot[p->owner].vol : p->fixedVol;
}

static int slotPan(const Player* p) {
    return p->owner >= 0 ? sSlot[p->owner].pan : 64;
}

/* a place without a sound; what still sounds on it is silent from the next frame on */
static void playerFree(Player* p) {
    p->soundId = 0;
    p->priority = 0;
    p->owner = -1;
}

static int isLoopSound(u16 id);

/* starts a script on place i */
static void playerStart(int i, u32 script, u16 soundId, int priority, int owner) {
    Player* p = &sPlayer[i];
    p->owner = owner;
    p->serial = owner >= 0 ? sSlot[owner].serial : 0;
    p->cap = owner >= 0 && sSlot[owner].maxFrames > 0 ? sSlot[owner].maxFrames : 2 * RATE / FRAME;
    if (owner < 0 && isLoopSound(soundId)) {
        p->cap = 20 * RATE / FRAME; /* (a loop played on its own plays until its move stops it: portPm64SfxStopName) */
    }
    p->orphan = 0;
    p->asked = 0;
    p->fixedVol = 100;
    p->soundId = soundId;
    p->priority = priority;
    p->scripted = 1;
    pm64FxStart(sFx, i, script);
}

/* the place for a sound: where it plays already for the same slot, else a free one, else the orphan longest gone or
 * the lowest priority; -1 none */
static int placeFor(u16 soundId, int owner, int priority) {
    int i, best = -1;
    for (i = 0; i < PLAYERS; i++) {
        if ((doing(i) & PM64_FX_SCRIPT) && sPlayer[i].soundId == soundId && sPlayer[i].owner == owner) {
            return i;
        }
    }
    for (i = 0; i < PLAYERS; i++) {
        if (!doing(i)) {
            return i;
        }
    }
    for (i = 0; i < PLAYERS; i++) {
        if (sPlayer[i].priority <= priority &&
            (best < 0 || sPlayer[i].orphan > sPlayer[best].orphan ||
             (sPlayer[i].orphan == sPlayer[best].orphan && sPlayer[i].priority < sPlayer[best].priority))) {
            best = i;
        }
    }
    return best;
}

static Pm64FxFiles fxFiles(void) {
    Pm64FxFiles f;
    f.effects = sRom.sef;
    f.effectsSize = sRom.sefSize;
    f.tone = toneFor;
    f.archive = NULL;
    return f;
}

/* a sound, each of its parts on a place */
static void trySound(u16 soundId, int owner) {
    const Pm64FxFiles files = fxFiles();
    Pm64FxSound found;
    int i, k;
    if (sRom.sef == NULL || sFx == NULL) {
        return;
    }
    pm64FxFind(&files, soundId, &found);
    if (found.parts == 0) {
        return;
    }
    if (!found.many) {
        if ((i = placeFor(soundId, owner, found.priority)) >= 0) {
            playerStart(i, found.script[0], soundId, found.priority, owner);
        }
        return;
    }
    for (i = 0; i < PLAYERS; i++) { /* the same sound from the same slot ends first */
        if ((doing(i) & PM64_FX_SCRIPT) && sPlayer[i].soundId == soundId && sPlayer[i].owner == owner) {
            playerFree(&sPlayer[i]);
            pm64FxCut(sFx, i);
        }
    }
    for (k = 0; k < found.parts; k++) {
        for (i = 0; i < PLAYERS && doing(i); i++) {
        }
        if (i < PLAYERS) {
            playerStart(i, found.script[k], soundId, found.priority, owner);
        }
    }
}

/* ---- the audio frame ---- */

/* what the player said for the frame's start, and a cut within it */
static void hear(Player* p, const Pm64Heard* h) {
    Mixed* v = &p->v;
    if (h->stop) {
        v->playing = 0;
    }
    if (h->start) {
        v->playing = h->tone != NULL && h->tone->pcm != NULL;
        v->pos = 0.0;
        v->loopsLeft = h->tone != NULL ? h->tone->loopCount : 0;
        v->gainL = v->gainR = 0.0f;
    }
    if (v->playing) { /* the slot's volume and pan follow the game's */
        const float vol = (float)h->level * (float)h->level / 32768.0f / 32768.0f;
        const float sv = (float)slotVolume(p) / 127.0f;
        int pan = (int)h->pan + (slotPan(p) - 64);
        float a;
        pan = salPcMono() ? 64 : pan < 0 ? 0 : pan > 127 ? 127 : pan; /* (the game's Mono: no pan heard) */
        a = (pan <= 64 ? (float)pan / 64.0f : 1.0f + (float)(pan - 64) / 63.0f) * 0.78539816f; /* (64 the middle exactly) */
        v->toL = vol * sv * sv * cosf(a);
        v->toR = vol * sv * sv * sinf(a);
        v->rampLeft = h->ramp > 0 ? h->ramp : FRAME;
    }
    if (h->cut) {
        v->toL = v->toR = 0.0f;
        v->rampLeft = FRAME;
    }
}

static void synthFrame(float* mix) {
    int i, k;
    for (i = 0; i < PLAYERS; i++) {
        Mixed* v = &sPlayer[i].v;
        const Pm64Tone* in = sHeard[i].tone;
        float step, dl, dr;
        hear(&sPlayer[i], &sHeard[i]);
        if (!v->playing || in == NULL) {
            continue;
        }
        step = sHeard[i].pitch < 1.99996f ? sHeard[i].pitch : 1.99996f;
        {
            const int n = v->rampLeft > FRAME ? FRAME : v->rampLeft;
            const float r = v->rampLeft > 0 ? (float)n / (float)v->rampLeft : 1.0f;
            dl = (v->gainL + (v->toL - v->gainL) * r - v->gainL) / FRAME;
            dr = (v->gainR + (v->toR - v->gainR) * r - v->gainR) / FRAME;
            v->rampLeft -= n;
        }
        for (k = 0; k < FRAME; k++) {
            const s32 at = (s32)v->pos;
            const float f = (float)(v->pos - at);
            s32 q = at + 1;
            float smp;
            if (in->loopEnd != 0 && v->loopsLeft != 0 && q >= in->loopEnd) {
                q = in->loopStart + (q - in->loopEnd);
            }
            if (at >= in->length) {
                v->playing = 0;
                break;
            }
            smp = (float)in->pcm[at] + ((q < in->length ? (float)in->pcm[q] : 0.0f) - (float)in->pcm[at]) * f;
            mix[k * 2] += smp * v->gainL;
            mix[k * 2 + 1] += smp * v->gainR;
            v->gainL += dl;
            v->gainR += dr;
            v->pos += step;
            if (in->loopEnd != 0 && v->loopsLeft != 0 && v->pos >= in->loopEnd) {
                v->pos -= in->loopEnd - in->loopStart;
                if (v->loopsLeft > 0) {
                    v->loopsLeft--;
                }
            }
        }
        if (!v->playing) {
            pm64FxSampleOver(sFx, i);
        }
    }
}

static int sLoopLog; /* $TTYD_PM64_SFX_LOG=1: the loops' ends are logged too */
static int sLoopLogSet;

/* one audio frame into mix (FRAME stereo floats, added) */
static void audioFrame(float* mix) {
    int i;
    pm64FxFrame(sFx, sHeard);
    for (i = 0; i < PLAYERS; i++) {
        Player* p = &sPlayer[i];
        int now = doing(i);
        if (p->scripted && !(now & PM64_FX_SCRIPT)) {
            playerFree(p); /* (its script came to its end) */
        }
        if (p->owner < 0 || sSlot[p->owner].serial != p->serial || !sSlot[p->owner].live) {
            /* its slot ended (or it has none): a one-shot finishes, anything longer is let go after its cap */
            if (++p->orphan > p->cap && now) {
                if ((now & PM64_FX_SCRIPT) || !(now & PM64_FX_RELEASING)) {
                    pm64FxLetGo(sFx, i);
                    now = doing(i);
                }
                if (sLoopLog && !p->asked && isLoopSound(p->soundId)) {
                    /* (a loop its move never stopped: only its cap ended it) */
                    printf("[pm64sfx] loop 0x%04X outlasted its move, ended by its cap (%s)\n", p->soundId,
                           p->owner < 0 ? "no slot" : "slot ended");
                    fflush(stdout);
                }
            }
            if (p->orphan > p->cap + RATE / FRAME && !(now & PM64_FX_SCRIPT) && (now & PM64_FX_VOICE)) {
                /* released a second ago and still sounding (a looped sample whose release never ended): cut it */
                pm64FxCut(sFx, i);
                sHeard[i].cut = 1;
                if (sLoopLog) {
                    printf("[pm64sfx] cut 0x%04X still sounding after its release\n", p->soundId);
                    fflush(stdout);
                }
            }
        }
        p->scripted = (doing(i) & PM64_FX_SCRIPT) != 0;
    }
    synthFrame(mix);
}

/* ---- the API ---- */

static int* sSetting;
static int* sGeneral;
static int* sJump;
static int* sHammer;
static int* sSfxVolume;
static int* sSfxMute;

static void declareSettings(void) {
    if (sSetting == NULL) {
        sSetting = portSettingsDeclare("pm64_sfx", 1, 0, 1);
        sGeneral = portSettingsDeclare("pm64_sfx_general", 0, 0, 1);
        sJump = portSettingsDeclare("pm64_sfx_jump", 2, 0, 2); /* (2: as "pm64_sfx_general") */
        /* (3, its default: as "pm64_sfx_jump", which was the jump's and the hammer's both before 0.7.1, so a
         * settings.txt saved then plays as it did) */
        sHammer = portSettingsDeclare("pm64_sfx_hammer", 3, 0, 3);
        sSfxMute = portSettingsDeclare("sfx_mute", 0, 0, 1); /* (for the mixer, here on the game thread) */
        sSfxVolume = portSettingsDeclare("sfx_volume", 100, 0, 100);
    }
}

int portPm64SfxActive(void) {
    declareSettings();
    return sSetting != NULL && *sSetting != 0 && portPm64Linked() != PM64_NONE;
}

int portPm64SfxGeneralActive(void) {
    declareSettings();
    return sGeneral != NULL && *sGeneral != 0 && portPm64Linked() != PM64_NONE;
}

/* a jump or hammer setting's 0 off, 1 on, 2 as "pm64_sfx_general" */
static int followsGeneral(int v) {
    return v == 2 ? sGeneral != NULL && *sGeneral != 0 : v != 0;
}

int portPm64SfxJumpActive(void) {
    declareSettings();
    if (sJump == NULL || portPm64Linked() == PM64_NONE) {
        return 0;
    }
    return followsGeneral(*sJump);
}

int portPm64SfxHammerActive(void) {
    declareSettings();
    if (sHammer == NULL || sJump == NULL || portPm64Linked() == PM64_NONE) {
        return 0;
    }
    return followsGeneral(*sHammer == 3 ? *sJump : *sHammer);
}

static int romReady(void);

int portPm64SfxReady(void) {
    return portPm64Linked() != PM64_NONE && romReady();
}

/* the game thread: every player stopped and the ROM's audio let go (the lock held only to take it away from
 * the audio thread; the instruments are freed and the segment released after) */
static void romDrop(void) {
    const s16* pcm[MAX_TONES];
    const u8* sbn;
    Pm64Fx* fx;
    int i, n, held;
    LOCK();
    for (i = 0; i < PLAYERS; i++) {
        memset(&sPlayer[i], 0, sizeof(sPlayer[i]));
        sPlayer[i].owner = -1;
    }
    n = sRom.tones;
    for (i = 0; i < n; i++) {
        pcm[i] = sRom.tone[i].pcm;
    }
    held = sRom.ready > 0;
    sbn = sRom.sbn;
    memset(&sRom, 0, sizeof(sRom));
    memset(sHeard, 0, sizeof(sHeard));
    fx = sFx;
    sFx = NULL;
    UNLOCK();
    if (fx != NULL) {
        pm64FxClose(fx);
    }
    for (i = 0; i < n; i++) {
        free((void*)pcm[i]);
    }
    if (held) {
        portPm64AudioHold(sbn, -1);
    }
}

/* the ROM's audio ready on the game thread (NOT under the lock: the first load reads from disk); 0 if
 * there's none */
static int romReady(void) {
    declareSettings();
    if (sRom.ready != 0 && sRom.generation != portPm64Generation()) {
        romDrop();
    }
    if (sRom.ready == 0) {
        const int ok = romLoad();
        if (ok) {
            LOCK();
            sFx = sNewFx;
            sNewFx = NULL;
            sRom.ready = 1; /* (published: the audio thread mixes from here on) */
            UNLOCK();
        }
        if (portPm64Linked() != PM64_NONE) { /* (in every log: which sounds a player hears) */
            printf("[pm64] sounds (%s): %s\n", portPm64VersionName(portPm64Linked()), ok ? "read" : sWhyNot);
            fflush(stdout);
        }
    }
    return sRom.ready > 0;
}

int portPm64SfxFailed(void) {
    return sRom.ready < 0 && sRom.generation == portPm64Generation() && portPm64Linked() != PM64_NONE;
}

const char* portPm64SfxState(void) {
    return portPm64SfxReady() ? "read" : portPm64Linked() != PM64_NONE ? sWhyNot : "";
}

int portPm64SfxHas(const char* name) {
    const unsigned id = portPm64SfxId(name);
    Pm64FxFiles files;
    Pm64FxSound found;
    if (id == 0 || !portPm64SfxReady()) {
        return 0;
    }
    files = fxFiles();
    pm64FxFind(&files, id, &found);
    return found.parts > 0;
}

/* ---- the table: the game's sounds that become PM64's ---- */

enum {
    W_OWN,   /* the name is its host's own: partner arg is on that host */
    W_OUT,   /* a partner's shared name: partner arg is the one out (battle or field) */
    W_ACT,   /* anyone's name: partner arg is the battle's acting unit (in the field: out) */
    W_ENEMY, /* an enemy's name: a PM64 enemy whose host is unit type arg is in the battle */
    W_GEN,   /* anyone's general action (coin, heart, item, menu): with "pm64_sfx_general" on */
    W_JUMP,  /* Mario's jump: with "pm64_sfx_jump" on (2, the default: as "pm64_sfx_general") */
    W_HAMMER, /* Mario's hammer: with "pm64_sfx_hammer" on (3, the default: as "pm64_sfx_jump") */
};

enum { GOOMBARIO = 1, KOOPER, BOMBETTE, PARAKARRY, WATT, SUSHIE, LAKILESTER, BOW };

typedef struct SfxMap {
    const char* name;
    u8 who;
    u16 arg;
    u16 sound;
    u16 cap; /* audio frames it may go on after the game's sound ended (0: 2 s) */
} SfxMap;

/* PM64 sound ids (our names, typed in as numbers) */
#define S_GOOMBARIO_OFF_GROUND 0x200D
#define S_GOOMBARIO_HEAD_HIT 0x0281
#define S_GOOMBARIO_POWER_COMES 0x2003
#define S_TATTLE_CARD 0x0282
#define S_POWER_GATHERS 0x208F
#define S_PARTNER_WALK_1 0x0141
#define S_PARTNER_WALK_2 0x0142
#define S_SOFT_LANDING 0x0148
#define S_MARIO_JUMPS 0x2081
#define S_KOOPA_WALK 0x0100
#define S_KOOPER_SHELL_OFF 0x0283
#define S_KOOPER_SHELL_BACK 0x0284
#define S_KOOPER_HOLDS_ITEM 0x0286
#define S_KOOPER_IN_SHELL 0x200C
#define S_KOOPER_FIRE_OFF 0x028F
#define S_KOOPER_DIZZY_OFF 0x0290
#define S_BOMBETTE_LIT_LOOP 0x0287
#define S_BOMBETTE_BANG_SMALL 0x2016
#define S_BOMBETTE_BANG_MIDDLE 0x2017
#define S_BOMBETTE_BANG_HUGE 0x2018
#define S_BOMBETTE_BUMP 0x2020
#define S_PARAKARRY_READY 0x2004
#define S_PARAKARRY_SWOOP 0x2005
#define S_PARAKARRY_SHELL_OFF 0x2006
#define S_PARAKARRY_WINGS 0x2009
#define S_PARAKARRY_RAID_CIRCLE 0x200A
#define S_PARAKARRY_RAID_PASS 0x200B
#define S_WATT_BUILDS 0x0289
#define S_WATT_LONG_SHOCK 0x028A
#define S_WATT_GIVES_POWER 0x028B
#define S_WATT_BIG_SHOCK 0x028C
#define S_WATT_BIG_WAVE 0x2024
#define S_WATT_LIGHTS_ROOM 0x2011
#define S_SUSHIE_FLAPS 0x029A
#define S_SUSHIE_UNDER 0x0294
#define S_SUSHIE_JET 0x0297
#define S_SUSHIE_SPOUT 0x0298
#define S_SUSHIE_UP_AGAIN 0x2013
#define S_SUSHIE_BELLY_DOWN 0x2034
#define S_SUSHIE_LEAP_OUT 0x029B
#define S_SUSHIE_WAVE 0x029D
#define S_SUSHIE_WATER_SHELTER 0x2035
#define S_CLOUD_RIDE 0x0295
#define S_LAKI_SPINY_OFF_1 0x201B
#define S_LAKI_SPINY_OFF_2 0x201C
#define S_LAKI_CLOUD_SHELTER 0x201D
#define S_LAKI_BREATH_IN 0x201E
#define S_LAKI_BREATH_OUT 0x201F
#define S_LAKI_WIND 0x0288
#define S_GOOMBA_WALK 0x20DD
#define S_WINGED_FOE_FLAP 0x20DF
#define S_WINGED_FOE_SWOOP 0x02C1
#define S_FOE_SHELL_OFF 0x037C
#define S_FOE_BOMB_LIT_LOOP 0x02A8
#define S_FOE_BOMB_BANG 0x2076
#define S_FUZZY_UP 0x0331
#define S_FUZZY_DOWN 0x0332
#define S_CACTUS_WALK 0x0343
#define S_CACTUS_THROW 0x02CE
#define S_BONE_THROWN 0x02D1
#define S_BONES_APART 0x02D2
#define S_BONES_TOGETHER 0x02D3
#define S_WIZARD_SPELL 0x02DC
#define S_WIZARD_GONE 0x02DB
#define S_HAMMER_THROWN 0x02E9
#define S_FOE_SPINY_OFF 0x20D2
#define S_SPINY_ROLLS 0x02C7
#define S_BULLET_OFF 0x02C8
#define S_BULLET_BANG 0x2078
#define S_MASKED_FOE_WALK_1 0x03B6
#define S_MASKED_FOE_WALK_2 0x03B7
#define S_SPIRIT_COMES 0x2041

static const SfxMap kMap[] = {
    /* Goombario (Goombella's place): his jump, Headbonk, Multibonk, Tattle, Charge */
    {"SFX_PARTY_BATTLE_JUMP1", W_OUT, GOOMBARIO, S_GOOMBARIO_OFF_GROUND, 0},
    {"SFX_PARTY_JUMP1", W_OUT, GOOMBARIO, S_GOOMBARIO_OFF_GROUND, 0},
    {"SFX_PARTY_BATTLE_MOVE1L", W_OUT, GOOMBARIO, S_PARTNER_WALK_1, 0},
    {"SFX_PARTY_BATTLE_MOVE1R", W_OUT, GOOMBARIO, S_PARTNER_WALK_2, 0},
    {"SFX_PARTY_BATTLE_SUBMOVE1L", W_OUT, GOOMBARIO, S_PARTNER_WALK_1, 0},
    {"SFX_PARTY_BATTLE_SUBMOVE1R", W_OUT, GOOMBARIO, S_PARTNER_WALK_2, 0},
    {"SFX_PARTY_MOVE1L", W_OUT, GOOMBARIO, S_PARTNER_WALK_1, 0},
    {"SFX_PARTY_MOVE1R", W_OUT, GOOMBARIO, S_PARTNER_WALK_2, 0},
    {"SFX_PARTY_BATTLE_LANDING1", W_OUT, GOOMBARIO, S_SOFT_LANDING, 0},
    {"SFX_BTL_KURI_ATTACK1", W_OWN, GOOMBARIO, S_GOOMBARIO_HEAD_HIT, 0},
    {"SFX_BTL_KURI_ATTACK2", W_OWN, GOOMBARIO, S_GOOMBARIO_HEAD_HIT, 0},
    {"SFX_BTL_KURI_LEARNED1", W_OWN, GOOMBARIO, S_TATTLE_CARD, 0},
    {"SFX_BTL_KURI_LEARNED2", W_OWN, GOOMBARIO, S_TATTLE_CARD, 0},
    {"SFX_CONDITION_CHARGE1", W_ACT, GOOMBARIO, S_GOOMBARIO_POWER_COMES, 0},

    /* Kooper (Koops' place): his steps, the shell's spin-up, kick and swirl, Power Shell, Fire and Dizzy Shell */
    {"SFX_PARTY_BATTLE_JUMP1", W_OUT, KOOPER, S_MARIO_JUMPS, 0},
    {"SFX_PARTY_JUMP1", W_OUT, KOOPER, S_MARIO_JUMPS, 0},
    {"SFX_PARTY_BATTLE_MOVE1L", W_OUT, KOOPER, S_KOOPA_WALK, 0},
    {"SFX_PARTY_BATTLE_MOVE1R", W_OUT, KOOPER, S_KOOPA_WALK, 0},
    {"SFX_PARTY_BATTLE_SUBMOVE1L", W_OUT, KOOPER, S_KOOPA_WALK, 0},
    {"SFX_PARTY_BATTLE_SUBMOVE1R", W_OUT, KOOPER, S_KOOPA_WALK, 0},
    {"SFX_PARTY_MOVE1L", W_OUT, KOOPER, S_KOOPA_WALK, 0},
    {"SFX_PARTY_MOVE1R", W_OUT, KOOPER, S_KOOPA_WALK, 0},
    {"SFX_BTL_NOKO_ATTACK1", W_OWN, KOOPER, S_KOOPER_IN_SHELL, 0},
    {"SFX_BTL_NOKO_ATTACK2", W_OWN, KOOPER, S_KOOPER_SHELL_OFF, 0},
    {"SFX_BTL_NOKO_SHUBIBIN1", W_OWN, KOOPER, S_KOOPER_IN_SHELL, 0},
    {"SFX_BTL_NOKO_SHUBIBIN2", W_OWN, KOOPER, S_KOOPER_SHELL_BACK, 0},
    {"SFX_BTL_NOKO_IPPATSU1", W_OWN, KOOPER, S_KOOPER_IN_SHELL, 0},
    {"SFX_BTL_NOKO_IPPATSU2", W_OWN, KOOPER, S_KOOPER_FIRE_OFF, 0},
    {"SFX_PARTY_PNK_KOURA1", W_OUT, KOOPER, S_KOOPER_SHELL_OFF, 0},
    {"SFX_PARTY_PNK_KOURA_BACK1", W_OUT, KOOPER, S_KOOPER_SHELL_BACK, 0},
    {"SFX_PARTY_PNK_HOLD1", W_OUT, KOOPER, S_KOOPER_HOLDS_ITEM, 0},
    {"SFX_AUDIENCE_THROW_OBJECT1", W_ACT, KOOPER, S_KOOPER_DIZZY_OFF, 0},

    /* Bombette (Bobbery's place): the fuse, Body Slam, Bomb, Power Bomb, Mega Bomb's blasts */
    {"SFX_PARTY_BATTLE_JUMP1", W_OUT, BOMBETTE, S_MARIO_JUMPS, 0},
    {"SFX_PARTY_JUMP1", W_OUT, BOMBETTE, S_MARIO_JUMPS, 0},
    {"SFX_PARTY_BATTLE_MOVE1L", W_OUT, BOMBETTE, S_PARTNER_WALK_1, 0},
    {"SFX_PARTY_BATTLE_MOVE1R", W_OUT, BOMBETTE, S_PARTNER_WALK_2, 0},
    {"SFX_PARTY_BATTLE_SUBMOVE1L", W_OUT, BOMBETTE, S_PARTNER_WALK_1, 0},
    {"SFX_PARTY_BATTLE_SUBMOVE1R", W_OUT, BOMBETTE, S_PARTNER_WALK_2, 0},
    {"SFX_PARTY_MOVE1L", W_OUT, BOMBETTE, S_PARTNER_WALK_1, 0},
    {"SFX_PARTY_MOVE1R", W_OUT, BOMBETTE, S_PARTNER_WALK_2, 0},
    {"SFX_BTL_THUNDERS_ATTACK1", W_OWN, BOMBETTE, S_BOMBETTE_LIT_LOOP, 180},
    {"SFX_BTL_THUNDERS_ATTACK2", W_OWN, BOMBETTE, S_BOMBETTE_BUMP, 0},
    {"SFX_BTL_THUNDERS_ATTACK3", W_OWN, BOMBETTE, S_BOMBETTE_BANG_SMALL, 0},
    {"SFX_BTL_THUNDERS_ATTACK4", W_OWN, BOMBETTE, S_BOMBETTE_BANG_HUGE, 0},
    {"SFX_BTL_THUNDERS_BOMB1", W_OWN, BOMBETTE, S_BOMBETTE_BANG_MIDDLE, 0},
    {"SFX_BTL_THUNDERS_BOMB2", W_OWN, BOMBETTE, S_BOMBETTE_BANG_MIDDLE, 0},
    {"SFX_PARTY_PBM_FUSE1", W_OUT, BOMBETTE, S_BOMBETTE_LIT_LOOP, 180},
    {"SFX_PARTY_PBM_FUSE2", W_OUT, BOMBETTE, S_BOMBETTE_LIT_LOOP, 180},
    {"SFX_PARTY_PBM_BOMB1", W_OUT, BOMBETTE, S_BOMBETTE_BANG_SMALL, 0},

    /* Parakarry (Yoshi's place, flying): wing flaps for steps and jumps, Sky Dive, Shell Shot, Air Lift, Air Raid */
    {"SFX_PARTY_BATTLE_JUMP1", W_OUT, PARAKARRY, S_PARAKARRY_WINGS, 0},
    {"SFX_PARTY_JUMP1", W_OUT, PARAKARRY, S_PARAKARRY_WINGS, 0},
    {"SFX_PARTY_BATTLE_MOVE1L", W_OUT, PARAKARRY, S_PARAKARRY_WINGS, 0},
    {"SFX_PARTY_BATTLE_MOVE1R", W_OUT, PARAKARRY, SILENT_ID, 0},
    {"SFX_PARTY_BATTLE_SUBMOVE1L", W_OUT, PARAKARRY, S_PARAKARRY_WINGS, 0},
    {"SFX_PARTY_BATTLE_SUBMOVE1R", W_OUT, PARAKARRY, SILENT_ID, 0},
    {"SFX_PARTY_BATTLE_LANDING1", W_OUT, PARAKARRY, SILENT_ID, 0},
    {"SFX_PARTY_YOSH_MOVE1", W_OUT, PARAKARRY, S_PARAKARRY_WINGS, 0},
    {"SFX_PARTY_YOSH_JUMP1", W_OUT, PARAKARRY, S_PARAKARRY_WINGS, 0},
    {"SFX_PARTY_YOSH_RIDE1", W_OUT, PARAKARRY, S_PARAKARRY_WINGS, 0},
    {"SFX_BTL_YOSHI_ATTACK1", W_OWN, PARAKARRY, S_PARAKARRY_SWOOP, 0},
    {"SFX_BTL_YOSHI_EGG1", W_OWN, PARAKARRY, S_PARAKARRY_READY, 0},
    {"SFX_BTL_YOSHI_EGG2", W_OWN, PARAKARRY, S_PARAKARRY_SHELL_OFF, 0},
    {"SFX_BTL_YOSHI_EGG3", W_OWN, PARAKARRY, S_PARAKARRY_SHELL_OFF, 0},
    {"SFX_BTL_YOSHI_SWALLOW1", W_OWN, PARAKARRY, S_PARAKARRY_WINGS, 0},
    {"SFX_BTL_YOSHI_SWALLOW5", W_OWN, PARAKARRY, S_PARAKARRY_RAID_CIRCLE, 0},
    {"SFX_BTL_YOSHI_TAIGUN1", W_OWN, PARAKARRY, S_PARAKARRY_RAID_PASS, 0},

    /* Watt (Ms. Mowz's place): no steps (she floats), Electro Dash, Power Shock, Turbo Charge, Mega Shock */
    {"SFX_PARTY_BATTLE_MOVE1L", W_OUT, WATT, SILENT_ID, 0},
    {"SFX_PARTY_BATTLE_MOVE1R", W_OUT, WATT, SILENT_ID, 0},
    {"SFX_PARTY_BATTLE_SUBMOVE1L", W_OUT, WATT, SILENT_ID, 0},
    {"SFX_PARTY_BATTLE_SUBMOVE1R", W_OUT, WATT, SILENT_ID, 0},
    {"SFX_PARTY_BATTLE_LANDING1", W_OUT, WATT, SILENT_ID, 0},
    {"SFX_PARTY_MOVE1L", W_OUT, WATT, SILENT_ID, 0},
    {"SFX_PARTY_MOVE1R", W_OUT, WATT, SILENT_ID, 0},
    {"SFX_BTL_CHUCHURINA_ATTACK1", W_OWN, WATT, S_WATT_BUILDS, 0},
    {"SFX_BTL_CHUCHURINA_ATTACK2", W_OWN, WATT, S_WATT_LONG_SHOCK, 0},
    {"SFX_BTL_CHUCHURINA_ATTACK3", W_OWN, WATT, S_WATT_LONG_SHOCK, 0},
    {"SFX_BTL_CHURINA_CONFUSE1", W_OWN, WATT, S_WATT_BIG_WAVE, 0},
    {"SFX_BTL_CHURINA_CONFUSE1_2", W_OWN, WATT, S_WATT_BIG_SHOCK, 0},
    {"SFX_BTL_CHURINA_CONFUSE_MOVE1L", W_OWN, WATT, SILENT_ID, 0},
    {"SFX_BTL_CHURINA_CONFUSE_MOVE1R", W_OWN, WATT, SILENT_ID, 0},
    {"SFX_BTL_DAMAGE_BIRIBIRI1", W_ACT, WATT, S_WATT_LONG_SHOCK, 0},
    {"SFX_CONDITION_CHARGE1", W_ACT, WATT, S_WATT_GIVES_POWER, 0},
    {"SFX_PARTY_CHURINA_SMELL1", W_OUT, WATT, S_WATT_LIGHTS_ROOM, 0},

    /* Sushie (Vivian's place): her steps, diving under, Belly Flop, Squirt, Water Block, Tidal Wave */
    {"SFX_PARTY_BATTLE_JUMP1", W_OUT, SUSHIE, S_SUSHIE_LEAP_OUT, 0},
    {"SFX_PARTY_JUMP1", W_OUT, SUSHIE, S_MARIO_JUMPS, 0},
    {"SFX_PARTY_BATTLE_MOVE1L", W_OUT, SUSHIE, S_SUSHIE_FLAPS, 0},
    {"SFX_PARTY_BATTLE_MOVE1R", W_OUT, SUSHIE, S_SUSHIE_FLAPS, 0},
    {"SFX_PARTY_BATTLE_SUBMOVE1L", W_OUT, SUSHIE, S_SUSHIE_FLAPS, 0},
    {"SFX_PARTY_BATTLE_SUBMOVE1R", W_OUT, SUSHIE, S_SUSHIE_FLAPS, 0},
    {"SFX_PARTY_MOVE1L", W_OUT, SUSHIE, S_SUSHIE_FLAPS, 0},
    {"SFX_PARTY_MOVE1R", W_OUT, SUSHIE, S_SUSHIE_FLAPS, 0},
    {"SFX_BTL_VIVIAN_ATTACK1", W_OWN, SUSHIE, S_SUSHIE_LEAP_OUT, 0},
    {"SFX_BTL_VIVIAN_ATTACK2", W_OWN, SUSHIE, S_SUSHIE_BELLY_DOWN, 0},
    {"SFX_BTL_VIVIAN_ATTACK3", W_OWN, SUSHIE, S_SUSHIE_BELLY_DOWN, 0},
    {"SFX_BTL_VIVIAN_ATTACK4", W_OWN, SUSHIE, S_SUSHIE_JET, 0},
    {"SFX_BTL_VIVIAN_SHADOW1_1", W_OWN, SUSHIE, S_SUSHIE_UNDER, 0},
    {"SFX_BTL_VIVIAN_SHADOW1_2", W_OWN, SUSHIE, S_SUSHIE_UP_AGAIN, 0},
    {"SFX_BTL_VIVIAN_MAGIC1", W_OWN, SUSHIE, S_SUSHIE_WAVE, 0},
    {"SFX_BTL_VIVIAN_MEROMERO1", W_OWN, SUSHIE, S_SUSHIE_WATER_SHELTER, 0},
    {"SFX_PARTY_VIVIAN_SHADOW1", W_OUT, SUSHIE, S_SUSHIE_UNDER, 0},
    {"SFX_PARTY_VIVIAN_SHADOW1_1", W_OUT, SUSHIE, S_SUSHIE_UNDER, 0},
    {"SFX_PARTY_VIVIAN_SHADOW1_2", W_OUT, SUSHIE, S_SUSHIE_UNDER, 0},
    {"SFX_PARTY_VIVIAN_SHADOW2", W_OUT, SUSHIE, S_SUSHIE_UP_AGAIN, 0},

    /* Lakilester (Flurrie's place, on his cloud): the cloud's flight; Gale Force in the field his Hurricane's wind
     * (his battle moves name their PM64 sounds in pm64_partner_pc.c's scripts: Spiny Flip, Spiny Surge, Cloud
     * Nine, Hurricane's breath in and out) */
    {"SFX_PARTY_BATTLE_JUMP1", W_OUT, LAKILESTER, S_CLOUD_RIDE, 0},
    {"SFX_PARTY_JUMP1", W_OUT, LAKILESTER, S_CLOUD_RIDE, 0},
    {"SFX_PARTY_BATTLE_MOVE1L", W_OUT, LAKILESTER, S_CLOUD_RIDE, 0},
    {"SFX_PARTY_BATTLE_MOVE1R", W_OUT, LAKILESTER, SILENT_ID, 0},
    {"SFX_PARTY_BATTLE_SUBMOVE1L", W_OUT, LAKILESTER, S_CLOUD_RIDE, 0},
    {"SFX_PARTY_BATTLE_SUBMOVE1R", W_OUT, LAKILESTER, SILENT_ID, 0},
    {"SFX_PARTY_BATTLE_LANDING1", W_OUT, LAKILESTER, SILENT_ID, 0},
    {"SFX_PARTY_CLAUD_WIND1", W_OWN, LAKILESTER, S_LAKI_WIND, 0},
    {"SFX_CONDITION_CHARGE1", W_ACT, LAKILESTER, S_LAKI_CLOUD_SHELTER, 0},

    /* Bow (Vivian's place): she floats without a sound; Outta Sight in the field (her battle moves name their
     * PM64 sounds in pm64_partner_pc.c's scripts) */
    {"SFX_PARTY_BATTLE_MOVE1L", W_OUT, BOW, SILENT_ID, 0},
    {"SFX_PARTY_BATTLE_MOVE1R", W_OUT, BOW, SILENT_ID, 0},
    {"SFX_PARTY_BATTLE_SUBMOVE1L", W_OUT, BOW, SILENT_ID, 0},
    {"SFX_PARTY_BATTLE_SUBMOVE1R", W_OUT, BOW, SILENT_ID, 0},
    {"SFX_PARTY_BATTLE_LANDING1", W_OUT, BOW, SILENT_ID, 0},
    {"SFX_PARTY_MOVE1L", W_OUT, BOW, SILENT_ID, 0},
    {"SFX_PARTY_MOVE1R", W_OUT, BOW, SILENT_ID, 0},
    {"SFX_PARTY_VIVIAN_SHADOW1", W_OUT, BOW, PM64_SOUND_BOW_UNSEEN, 0},
    {"SFX_PARTY_VIVIAN_SHADOW1_1", W_OUT, BOW, PM64_SOUND_BOW_UNSEEN, 0},
    {"SFX_PARTY_VIVIAN_SHADOW1_2", W_OUT, BOW, PM64_SOUND_BOW_UNSEEN, 0},
    {"SFX_PARTY_VIVIAN_SHADOW2", W_OUT, BOW, PM64_SOUND_BOW_SEEN_AGAIN, 0},

    /* the PM64 enemies (by the TTYD enemy each fights as) */
    {"SFX_ENM_KURI_MOVE1", W_ENEMY, UNIT_GOOMBA, S_GOOMBA_WALK, 0},
    {"SFX_ENM_KURI_MOVE2", W_ENEMY, UNIT_GOOMBA, S_GOOMBA_WALK, 0},
    {"SFX_ENM_KURI_MOVE1", W_ENEMY, UNIT_HYPER_GOOMBA, S_GOOMBA_WALK, 0},
    {"SFX_ENM_KURI_MOVE2", W_ENEMY, UNIT_HYPER_GOOMBA, S_GOOMBA_WALK, 0},
    {"SFX_ENM_KURI_MOVE1", W_ENEMY, UNIT_GLOOMBA, S_GOOMBA_WALK, 0},
    {"SFX_ENM_KURI_MOVE2", W_ENEMY, UNIT_GLOOMBA, S_GOOMBA_WALK, 0},
    {"SFX_ENM_KURI_MOVE1", W_ENEMY, UNIT_SPIKY_GOOMBA, S_GOOMBA_WALK, 0},
    {"SFX_ENM_KURI_MOVE2", W_ENEMY, UNIT_SPIKY_GOOMBA, S_GOOMBA_WALK, 0},
    {"SFX_ENM_KURI_MOVE1", W_ENEMY, UNIT_GOOMBA_GLITZVILLE, S_MASKED_FOE_WALK_1, 0},
    {"SFX_ENM_KURI_MOVE2", W_ENEMY, UNIT_GOOMBA_GLITZVILLE, S_MASKED_FOE_WALK_2, 0},
    {"SFX_ENM_PATAKURI_MOVE1", W_ENEMY, UNIT_PARAGOOMBA, S_WINGED_FOE_FLAP, 0},
    {"SFX_ENM_PATAKURI_MOVE2", W_ENEMY, UNIT_PARAGOOMBA, S_WINGED_FOE_FLAP, 0},
    {"SFX_ENM_PATAKURI_MOVE3", W_ENEMY, UNIT_PARAGOOMBA, S_WINGED_FOE_FLAP, 0},
    {"SFX_ENM_KURI_ATTACK1", W_ENEMY, UNIT_PARAGOOMBA, S_WINGED_FOE_SWOOP, 0},
    {"SFX_ENM_NOKO_SHELL1", W_ENEMY, UNIT_KOOPA_TROOPA, S_FOE_SHELL_OFF, 0},
    {"SFX_ENM_NOKO_SHELL1", W_ENEMY, UNIT_PARATROOPA, S_FOE_SHELL_OFF, 0},
    {"SFX_ENM_NOKO_SHELL1", W_ENEMY, UNIT_DARK_KOOPA, S_FOE_SHELL_OFF, 0},
    {"SFX_ENM_NOKO_MOVE1", W_ENEMY, UNIT_KOOPA_TROOPA, S_KOOPA_WALK, 0},
    {"SFX_ENM_NOKO_MOVE2", W_ENEMY, UNIT_KOOPA_TROOPA, S_KOOPA_WALK, 0},
    {"SFX_ENM_BOMB_SPARK1", W_ENEMY, UNIT_BOB_OMB, S_FOE_BOMB_LIT_LOOP, 120},
    {"SFX_BTL_ENM_BOMB_ATTACK2", W_ENEMY, UNIT_BOB_OMB, S_FOE_BOMB_BANG, 0},
    {"SFX_ENM_CHORO1_MOVE1", W_ENEMY, UNIT_FUZZY, S_FUZZY_UP, 0},
    {"SFX_ENM_CHORO1_LANDING1", W_ENEMY, UNIT_FUZZY, S_FUZZY_DOWN, 0},
    {"SFX_ENM_CHORO1_MOVE1", W_ENEMY, UNIT_GREEN_FUZZY, S_FUZZY_UP, 0},
    {"SFX_ENM_CHORO1_LANDING1", W_ENEMY, UNIT_GREEN_FUZZY, S_FUZZY_DOWN, 0},
    {"SFX_ENM_CHORO1_MOVE1", W_ENEMY, UNIT_FLOWER_FUZZY, S_FUZZY_UP, 0},
    {"SFX_ENM_CHORO1_LANDING1", W_ENEMY, UNIT_FLOWER_FUZZY, S_FUZZY_DOWN, 0},
    {"SFX_ENM_SAMBO_MOVE1", W_ENEMY, UNIT_POKEY, S_CACTUS_WALK, 0},
    {"SFX_ENM_SAMBO_MOVE2", W_ENEMY, UNIT_POKEY, S_CACTUS_WALK, 0},
    {"SFX_ENM_SAMBO_ATTACK1", W_ENEMY, UNIT_POKEY, S_CACTUS_THROW, 0},
    {"SFX_ENM_SAMBO_MOVE1", W_ENEMY, UNIT_POISON_POKEY, S_CACTUS_WALK, 0},
    {"SFX_ENM_SAMBO_MOVE2", W_ENEMY, UNIT_POISON_POKEY, S_CACTUS_WALK, 0},
    {"SFX_ENM_SAMBO_ATTACK1", W_ENEMY, UNIT_POISON_POKEY, S_CACTUS_THROW, 0},
    {"SFX_ENM_HONENOKO_BONE_THROW2", W_ENEMY, UNIT_DRY_BONES, S_BONE_THROWN, 0},
    {"SFX_ENM_HONENOKO_BONE_THROW3", W_ENEMY, UNIT_DRY_BONES, S_BONE_THROWN, 0},
    {"SFX_ENM_HONENOKO_CRUMBLE1", W_ENEMY, UNIT_DRY_BONES, S_BONES_APART, 0},
    {"SFX_ENM_HONENOKO_UNITE1", W_ENEMY, UNIT_DRY_BONES, S_BONES_TOGETHER, 0},
    {"SFX_ENM_KAMEKU_MAGIC1", W_ENEMY, UNIT_MAGIKOOPA, S_WIZARD_SPELL, 0},
    {"SFX_ENM_KAMEKU_OFFSHOOT1", W_ENEMY, UNIT_MAGIKOOPA, S_WIZARD_GONE, 0},
    {"SFX_ENM_HUMMER_ATTACK1", W_ENEMY, UNIT_HAMMER_BRO, S_HAMMER_THROWN, 0},
    {"SFX_ENM_JUGEM_THROW1", W_ENEMY, UNIT_LAKITU, S_FOE_SPINY_OFF, 0},
    {"SFX_ENM_TOGEZO_ROLL1", W_ENEMY, UNIT_SPINY, S_SPINY_ROLLS, 0},
    {"SFX_ENM_KILLER_ATTACK1", W_ENEMY, UNIT_BULLET_BILL, S_BULLET_OFF, 0},
    {"SFX_BTL_ENEMY_DIE1_2", W_ENEMY, UNIT_BULLET_BILL, S_BULLET_BANG, 0},

    /* general actions, last, so a partner's or enemy's own entry above wins: Mario's jump ("pm64_sfx_jump",
     * which follows "pm64_sfx_general" until set) and hammer ("pm64_sfx_hammer", which follows the jump's until
     * set), then the pick-ups and the menus
     * ("pm64_sfx_general", off by default). */
    {"SFX_MARIO_JUMP1", W_JUMP, 0, PM64_SOUND_MARIO_JUMPS, 0},
    {"SFX_MARIO_BATTLE_JUMP1", W_JUMP, 0, PM64_SOUND_MARIO_JUMPS, 0},
    {"SFX_BTL_JUMP_CONTINUE1", W_JUMP, 0, PM64_SOUND_JUMP_ROW_1, 0},
    {"SFX_BTL_JUMP_CONTINUE2", W_JUMP, 0, PM64_SOUND_JUMP_ROW_2, 0},
    {"SFX_BTL_JUMP_CONTINUE3", W_JUMP, 0, PM64_SOUND_JUMP_ROW_3, 0},
    {"SFX_BTL_JUMP_CONTINUE4", W_JUMP, 0, PM64_SOUND_JUMP_ROW_4, 0},
    {"SFX_BTL_JUMP_CONTINUE5", W_JUMP, 0, PM64_SOUND_JUMP_ROW_5, 0},
    {"SFX_BTL_JUMP_CONTINUE6", W_JUMP, 0, PM64_SOUND_JUMP_ROW_6, 0},
    {"SFX_BTL_JUMP_CONTINUE7", W_JUMP, 0, PM64_SOUND_JUMP_ROW_7, 0},
    {"SFX_BTL_JUMP_CONTINUE8", W_JUMP, 0, PM64_SOUND_JUMP_ROW_8, 0},
    {"SFX_MARIO_HAMMER_HOLD1", W_HAMMER, 0, PM64_SOUND_HAMMER_HELD_BACK, 0},
    {"SFX_MARIO_HAMMER_HOLD2", W_HAMMER, 0, PM64_SOUND_HAMMER_HELD_BACK, 0},
    {"SFX_MARIO_HAMMER_HOLD3", W_HAMMER, 0, PM64_SOUND_HAMMER_HELD_BACK, 0},
    {"SFX_MARIO_HAMMER_FURU1", W_HAMMER, 0, PM64_SOUND_HAMMER_ROUND_PLAIN, 0},
    {"SFX_MARIO_HAMMER_FURU2", W_HAMMER, 0, PM64_SOUND_HAMMER_ROUND_SUPER, 0},
    {"SFX_MARIO_HAMMER_FURU3", W_HAMMER, 0, PM64_SOUND_HAMMER_ROUND_ULTRA, 0},
    {"SFX_MARIO_HAMMER_SWING1", W_HAMMER, 0, PM64_SOUND_HAMMER_ROUND_PLAIN, 0},
    {"SFX_MARIO_HAMMER_SWING2", W_HAMMER, 0, PM64_SOUND_HAMMER_ROUND_SUPER, 0},
    {"SFX_MARIO_HAMMER_SWING3", W_HAMMER, 0, PM64_SOUND_HAMMER_ROUND_ULTRA, 0},
    {"SFX_MARIO_HAMMER_DON1", W_HAMMER, 0, PM64_SOUND_HAMMER_DOWN_PLAIN, 0},
    {"SFX_MARIO_HAMMER_DON2", W_HAMMER, 0, PM64_SOUND_HAMMER_DOWN_SUPER, 0},
    {"SFX_MARIO_HAMMER_DON3", W_HAMMER, 0, PM64_SOUND_HAMMER_DOWN_ULTRA, 0},
    {"SFX_MARIO_HAMMER_HIT_GROUND1", W_HAMMER, 0, PM64_SOUND_HAMMER_DOWN_PLAIN, 0},
    {"SFX_MARIO_HAMMER_HIT_GROUND2", W_HAMMER, 0, PM64_SOUND_HAMMER_DOWN_SUPER, 0},
    {"SFX_MARIO_HAMMER_HIT_GROUND3", W_HAMMER, 0, PM64_SOUND_HAMMER_DOWN_ULTRA, 0},
    {"SFX_COIN_GET1", W_GEN, 0, PM64_SOUND_GOT_COIN, 0},
    {"SFX_COIN_LEAPED1", W_GEN, 0, PM64_SOUND_DROP_COIN, 0},
    {"SFX_HEART_GET1", W_GEN, 0, PM64_SOUND_GOT_HEART, 0},
    {"SFX_HEART_LEAPED1", W_GEN, 0, PM64_SOUND_DROP_HEART, 0},
    {"SFX_FLOWER_GET1", W_GEN, 0, PM64_SOUND_GOT_FLOWER, 0},
    {"SFX_STAR_POINT_GET1", W_GEN, 0, PM64_SOUND_GOT_STAR_POINT, 0},
    {"SFX_ITEM_LEAPED1", W_GEN, 0, PM64_SOUND_DROP_ITEM, 0},
    {"SFX_BADGE_LEAPED1", W_GEN, 0, PM64_SOUND_DROP_BADGE, 0},
    {"SFX_STAR_PIECE_LEAPED1", W_GEN, 0, PM64_SOUND_DROP_STAR_PIECE, 0},
    {"SFX_ITEM_MARIO_USE1", W_GEN, 0, PM64_SOUND_ITEM_USED, 0},
    {"SFX_ITEM_PARTY_USE1", W_GEN, 0, PM64_SOUND_ITEM_USED, 0},
    {"SFX_MESSAGE_SAVE_OK1", W_GEN, 0, PM64_SOUND_GAME_SAVED, 0},
    {"SFX_CURSOR_MOVE1", W_GEN, 0, PM64_SOUND_LIST_NEXT, 0},
    {"SFX_CURSOR_MOVE2", W_GEN, 0, PM64_SOUND_LIST_NEXT, 0},
    {"SFX_CURSOR_OK1", W_GEN, 0, PM64_SOUND_LIST_CHOSEN, 0},
    {"SFX_CURSOR_CANCEL1", W_GEN, 0, PM64_SOUND_LIST_CANCEL, 0},
    {"SFX_CURSOR_NOT_CHOICE1", W_GEN, 0, PM64_SOUND_LIST_REFUSED, 0},
    {"SFX_BTL_CURSOR_MOVE1", W_GEN, 0, PM64_SOUND_LIST_NEXT, 0},
    {"SFX_BTL_CURSOR_MOVE2", W_GEN, 0, PM64_SOUND_LIST_NEXT, 0},
    {"SFX_BTL_CURSOR_OK1", W_GEN, 0, PM64_SOUND_LIST_CHOSEN, 0},
    {"SFX_BTL_CURSOR_CANCEL1", W_GEN, 0, PM64_SOUND_LIST_CANCEL, 0},
    {"SFX_FILE_CURSOR_MOVE1", W_GEN, 0, PM64_SOUND_FILE_LIST_NEXT, 0},
    {"SFX_FILE_CURSOR_MOVE2", W_GEN, 0, PM64_SOUND_FILE_LIST_NEXT, 0},
    {"SFX_BADGE_PUT1", W_GEN, 0, PM64_SOUND_BADGE_ON, 0},
    {"SFX_BADGE_REMOVE1", W_GEN, 0, PM64_SOUND_BADGE_OFF, 0},
};
#define MAPS (int)(sizeof(kMap) / sizeof(kMap[0]))

/* the battle's partner unit's host (TTYD PartyId), 0 none */
static int battleHost(const BattleUnit* unit) {
    static const u8 kHost[7] = {1, 2, 4, 5, 6, 3, 7}; /* UNIT_GOOMBELLA .. UNIT_MS_MOWZ */
    if (unit == NULL || unit->currentKind < UNIT_GOOMBELLA || unit->currentKind > UNIT_MS_MOWZ) {
        return 0;
    }
    return kHost[unit->currentKind - UNIT_GOOMBELLA];
}

/* the PM64 partner out now: in battle on the partner unit (acting: only while it's the acting unit) */
static int partnerNow(int acting) {
    if (gp == NULL) {
        return 0;
    }
    if (gp->inBattle) {
        BattleWork* wp = _battleWorkPointer;
        const BattleUnit* party;
        if (wp == NULL || (party = BattleGetPartyPtr(wp)) == NULL) {
            return 0;
        }
        if (acting && BattleGetUnitPtr(wp, wp->activeUnitId) != party) {
            return 0;
        }
        return portPm64PartnerOn(battleHost(party));
    }
    return portPm64PartnerOut();
}

/* a PM64 enemy fighting as unit type host is in the battle */
static int enemyIn(int host) {
    BattleWork* wp = _battleWorkPointer;
    int i;
    if (gp == NULL || !gp->inBattle || wp == NULL) {
        return 0;
    }
    for (i = 0; i < BATTLE_UNIT_MAX; i++) {
        const BattleUnit* unit = BattleGetUnitPtr(wp, i);
        const PortEnemyVariant* v;
        if (unit != NULL && unit->alliance == 1 && (int)unit->currentKind == host &&
            (v = portEnemyVariantOf(unit)) != NULL && v->pm64 > 0) {
            return 1;
        }
    }
    return 0;
}

/* name's PM64 sound now (index into kMap, or -1); forPartner >= 0: as if that partner were out and acting */
static int pick(const char* name, int forPartner) {
    int i, out = -1, act = -1;
    int partners = forPartner >= 0 || portPm64SfxActive(), general = forPartner >= 0 || portPm64SfxGeneralActive();
    int jump = forPartner >= 0 || portPm64SfxJumpActive(), hammer = forPartner >= 0 || portPm64SfxHammerActive();
    if (name == NULL || strncmp(name, "SFX_", 4) != 0) {
        return -1;
    }
    for (i = 0; i < MAPS; i++) {
        const SfxMap* m = &kMap[i];
        int yes = 0;
        if (strcmp(m->name, name) != 0 ||
            !(m->who == W_GEN      ? general
              : m->who == W_JUMP   ? jump
              : m->who == W_HAMMER ? hammer
                                   : partners)) {
            continue;
        }
        switch (m->who) {
        case W_GEN:
        case W_JUMP:
        case W_HAMMER:
            yes = 1;
            break;
        case W_OWN:
            yes = forPartner >= 0 ? forPartner == m->arg
                                  : portPm64PartnerOn(portPm64PartnerHost(m->arg)) == m->arg;
            break;
        case W_OUT:
            if (out < 0) {
                out = forPartner >= 0 ? forPartner : partnerNow(0);
            }
            yes = out == m->arg;
            break;
        case W_ACT:
            if (act < 0) {
                act = forPartner >= 0 ? forPartner : partnerNow(1);
            }
            yes = act == m->arg;
            break;
        case W_ENEMY:
            yes = forPartner < 0 && enemyIn(m->arg);
            break;
        }
        if (yes) {
            return i;
        }
    }
    return -1;
}

unsigned portPm64SfxLookup(const char* name, int pm64Partner) {
    const int i = pick(name, pm64Partner);
    return i >= 0 ? kMap[i].sound : 0;
}

/* ---- by name: our own names for them (port/include/port/pm64_sound_ids.h) ---- */

typedef struct SoundName {
    const char* name; /* without "SOUND_" */
    u16 id;
} SoundName;

static const SoundName kNames[] = {
#define PM64_SOUND_ROW(n, v) {#n, v},
    PM64_SOUND_LIST(PM64_SOUND_ROW)
#undef PM64_SOUND_ROW
};
#define NAMES (int)(sizeof(kNames) / sizeof(kNames[0]))

/* name's id: "SOUND_X", "PM64_SOUND_X" or "X", up to len characters (len < 0: all); 0 unknown */
static unsigned idOf(const char* name, int len) {
    int lo = 0, hi = NAMES - 1;
    if (name == NULL) {
        return 0;
    }
    if (len < 0) {
        len = (int)strlen(name);
    }
    if (len > 5 && strncmp(name, "PM64_", 5) == 0) {
        name += 5, len -= 5;
    }
    if (len > 6 && strncmp(name, "SOUND_", 6) == 0) {
        name += 6, len -= 6;
    }
    if (len > 2 && len <= 6 && name[0] == '0' && name[1] == 'x') { /* by its number: SOUND_0x2019 */
        unsigned id = 0;
        int i;
        for (i = 2; i < len; i++) {
            const char c = name[i];
            const int digit = c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
            if (digit < 0) {
                return 0;
            }
            id = id * 16 + (unsigned)digit;
        }
        return id;
    }
    while (lo <= hi) {
        const int mid = (lo + hi) / 2;
        int c = strncmp(kNames[mid].name, name, (size_t)len);
        if (c == 0 && kNames[mid].name[len] != '\0') {
            c = 1;
        }
        if (c == 0) {
            return kNames[mid].id;
        }
        if (c < 0) {
            lo = mid + 1;
        } else {
            hi = mid - 1;
        }
    }
    return 0;
}

unsigned portPm64SfxId(const char* name) {
    return idOf(name, -1);
}

const char* portPm64SfxName(unsigned id) {
    int i;
    for (i = 0; i < NAMES; i++) {
        if (kNames[i].id == id && strncmp(kNames[i].name, "LOOP_", 5) != 0) {
            return kNames[i].name;
        }
    }
    return NULL;
}

/* The game thread's "SOUND_X|SFX_Y" name: the PM64 sound for the TTYD sound list's entry it found, until the
 * next name looked up (a packed numeric id keeps it: evt_npc.c looks the name up, then plays the number). */
static int sNamedIndex = -1;
static u16 sNamedSound;
static int sOwnNext;   /* portPm64SfxOwnNext: the next name looked up plays its PM64 sound whatever "pm64_sfx" is */
static int sNamedOwn;  /* ...and that name's */

const char* portPm64SfxSplit(const char* name, unsigned* pm64) {
    const char* bar;
    *pm64 = 0;
    if (name == NULL || name[0] != 'S' || strncmp(name, "SOUND_", 6) != 0 || (bar = strchr(name, '|')) == NULL) {
        return name;
    }
    *pm64 = idOf(name, (int)(bar - name));
    return bar + 1;
}

void portPm64SfxNamed(int index, unsigned pm64) {
    sNamedIndex = pm64 != 0 ? index : -1;
    sNamedSound = (u16)pm64;
    sNamedOwn = sOwnNext;
    sOwnNext = 0;
}

void portPm64SfxOwnNext(void) {
    sOwnNext = 1;
}

static int sLog = -1;

void portPm64SfxArm(int slot, unsigned serial, const char* name, int index) {
    int i = -1, ready;
    u16 sound = 0, cap = 0;
    if (slot < 0 || slot >= SLOTS || portPm64Linked() == PM64_NONE) {
        return;
    }
    if (index >= 0 && index == sNamedIndex && (sNamedOwn || portPm64SfxActive())) { /* a writer's "SOUND_X|SFX_Y" */
        sound = sNamedSound;
    } else if ((i = pick(name, -1)) >= 0) {
        sound = kMap[i].sound;
        cap = kMap[i].cap;
    }
    sNamedIndex = -1;
    sNamedOwn = 0;
    ready = sound != 0 && romReady(); /* (before the lock: it may read the segment from disk) */
    LOCK();
    sSlot[slot].serial = serial;
    sSlot[slot].sound = 0;
    sSlot[slot].started = 0;
    sSlot[slot].standIn = 0;
    if (ready) {
        unsigned fx;
        int vol = 127, pitch;
        sSlot[slot].standIn = index >= 0 && portPsndSfxInfo(index, &fx, &vol, &pitch) && vol == 0;
        sSlot[slot].sound = sound;
        sSlot[slot].maxFrames = cap != 0 ? cap : 2 * RATE / FRAME;
    }
    UNLOCK();
    if (sLog < 0) {
        const char* e = getenv("TTYD_PM64_SFX_LOG");
        sLog = e != NULL && e[0] == '1';
    }
    if (sLog && sound != 0) {
        const char* pm = portPm64SfxName(sound);
        printf("[pm64sfx] %s -> 0x%04X %s (slot %d)\n", name, sound, pm != NULL ? pm : "-", slot);
        fflush(stdout);
    }
}

int portPm64SfxCategory(int slot, unsigned serial, int cat) {
    int armed;
    if (slot < 0 || slot >= SLOTS || sRom.ready <= 0) {
        return cat;
    }
    LOCK();
    armed = sSlot[slot].serial == serial && sSlot[slot].sound != 0;
    UNLOCK();
    return armed ? PORT_MIX_SILENT : cat;
}

void portPm64SfxSlot(int slot, unsigned serial, int volume, int pan) {
    if (slot < 0 || slot >= SLOTS || sRom.ready <= 0) {
        return;
    }
    LOCK();
    if (sSlot[slot].serial == serial && sSlot[slot].sound != 0) {
        const u16 sound = sSlot[slot].sound;
        if (sSlot[slot].standIn) {
            volume = volume * STAND_IN_VOL / 127;
        }
        sSlot[slot].vol = volume < 0 ? 0 : volume > 127 ? 127 : volume;
        sSlot[slot].pan = pan < 0 ? 0 : pan > 127 ? 127 : pan;
        sSlot[slot].live = 2;
        if (sound != SILENT_ID && !sSlot[slot].started) {
            sSlot[slot].started = 1;
            trySound(sound, slot);
        }
    }
    UNLOCK();
}

void portPm64SfxOff(int slot) {
    int i;
    if (slot < 0 || slot >= SLOTS || sRom.ready <= 0) {
        return;
    }
    LOCK();
    for (i = 0; i < PLAYERS; i++) {
        Player* p = &sPlayer[i];
        if (p->owner == slot && p->serial == sSlot[slot].serial) {
            pm64FxLetGo(sFx, i);
            p->scripted = 0;
            p->owner = -1;
        }
    }
    sSlot[slot].sound = 0;
    sSlot[slot].live = 0;
    UNLOCK();
}

/* Tests ($TTYD_PM64_SFX_DUMP="<folder>|NAME,NAME,..."): once, each named PM64 sound rendered alone (centred, volume
 * 100, until it ends or 4 s) to <folder>/<NAME>.wav, its length logged. The live players are put back after. */
static void writeWav(const char* path, const s16* pcm, u32 frames) {
    FILE* f = portFopen(path, "wb");
    u8 h[44];
    const u32 bytes = frames * 4;
    if (f == NULL) {
        return;
    }
    memcpy(h, "RIFF", 4);
    h[4] = (u8)(bytes + 36), h[5] = (u8)((bytes + 36) >> 8), h[6] = (u8)((bytes + 36) >> 16), h[7] = (u8)((bytes + 36) >> 24);
    memcpy(h + 8, "WAVEfmt ", 8);
    h[16] = 16, h[17] = h[18] = h[19] = 0;
    h[20] = 1, h[21] = 0, h[22] = 2, h[23] = 0;                            /* PCM, stereo */
    h[24] = (u8)RATE, h[25] = (u8)(RATE >> 8), h[26] = h[27] = 0;          /* 32000 Hz */
    h[28] = (u8)(RATE * 4), h[29] = (u8)((RATE * 4) >> 8), h[30] = (u8)((RATE * 4) >> 16), h[31] = 0;
    h[32] = 4, h[33] = 0, h[34] = 16, h[35] = 0;
    memcpy(h + 36, "data", 4);
    h[40] = (u8)bytes, h[41] = (u8)(bytes >> 8), h[42] = (u8)(bytes >> 16), h[43] = (u8)(bytes >> 24);
    fwrite(h, 1, 44, f);
    fwrite(pcm, 4, frames, f);
    fclose(f);
}

static void dumpSounds(void) {
    static int sDone;
    static Player sSave[PLAYERS];
    static Pm64Heard sHeardSave[PLAYERS];
    Pm64Fx* const live = sFx;
    const Pm64FxFiles files = fxFiles();
    static s16 sPcm[4 * RATE * 2];
    const char* e = getenv("TTYD_PM64_SFX_DUMP");
    const char* bar;
    char dir[512], name[96], path[640];
    const char* at;
    if (sDone || e == NULL || (bar = strchr(e, '|')) == NULL || (size_t)(bar - e) >= sizeof(dir) || sRom.ready <= 0) {
        return;
    }
    sDone = 1;
    memcpy(dir, e, (size_t)(bar - e));
    dir[bar - e] = '\0';
    memcpy(sSave, sPlayer, sizeof(sPlayer));
    memcpy(sHeardSave, sHeard, sizeof(sHeard));
    for (at = bar + 1; *at != '\0';) {
        const char* end = strchr(at, ',');
        const size_t n = end != NULL ? (size_t)(end - at) : strlen(at);
        unsigned id;
        u32 frames = 0, last = 0;
        int i, k, peak = 0, crossings = 0;
        if (n > 0 && n < sizeof(name)) {
            memcpy(name, at, n);
            name[n] = '\0';
            id = portPm64SfxId(name);
            for (i = 0; i < PLAYERS; i++) {
                memset(&sPlayer[i], 0, sizeof(sPlayer[i]));
                sPlayer[i].owner = -1;
            }
            memset(sHeard, 0, sizeof(sHeard));
            sFx = pm64FxOpen(&files, 0); /* (a player of its own, the live one untouched) */
            if (id != 0 && sFx != NULL) {
                trySound((u16)id, -1);
                while (frames + FRAME <= 4 * RATE) {
                    float mix[FRAME * 2];
                    int any = 0;
                    for (i = 0; i < PLAYERS; i++) {
                        any |= doing(i) != 0;
                    }
                    if (!any) {
                        break;
                    }
                    memset(mix, 0, sizeof(mix));
                    audioFrame(mix);
                    for (k = 0; k < FRAME * 2; k++) { /* the gain portPm64SfxMix gives it at full volume */
                        const float y = mix[k] * 1.6f;
                        const s16 s = (s16)(y > 32767.0f ? 32767 : y < -32768.0f ? -32768 : (int)y);
                        const u32 t = frames + (u32)k / 2;
                        const int a = s < 0 ? -s : s;
                        sPcm[t * 2 + (k & 1)] = s;
                        if (k & 1) {
                            continue;
                        }
                        if (a > peak) {
                            peak = a;
                        }
                        if (a > 64) {
                            last = t + 1;
                        }
                        if (t > 0 && (s < 0) != (sPcm[(t - 1) * 2] < 0)) {
                            crossings++;
                        }
                    }
                    frames += FRAME;
                }
                snprintf(path, sizeof(path), "%s/%s.wav", dir, name);
                writeWav(path, sPcm, frames);
            }
            if (sFx != NULL) {
                pm64FxClose(sFx);
            }
            printf("[pm64sfx] dump %s 0x%04X: %u frames (%.3f s, sound for %.3f s), peak %d, ~%d Hz\n", name, id, frames,
                   (double)frames / RATE, (double)last / RATE, peak, frames > 0 ? (int)((long long)crossings * RATE / 2 / frames) : 0);
            fflush(stdout);
        }
        if (end == NULL) {
            break;
        }
        at = end + 1;
    }
    sFx = live;
    memcpy(sPlayer, sSave, sizeof(sPlayer));
    memcpy(sHeard, sHeardSave, sizeof(sHeard));
}

/* a sound whose name says it loops (BOWSER_FIRE_LOOP, STORM_WIND_LOOP): played without a game slot, it
 * has nothing to stop it but its cap */
static int isLoopSound(u16 id) {
    int i;
    for (i = 0; i < NAMES; i++) {
        if (kNames[i].id == id && strstr(kNames[i].name, "LOOP") != NULL) {
            return 1;
        }
    }
    return 0;
}

/* Stops name's PM64 sound that was started with portPm64SfxPlayName (no game slot): it is let go at its next audio
 * frame (its release plays; cut a second later if it still sounds). The loop a move started, stopped as it ends. */
void portPm64SfxStopName(const char* name) {
    const unsigned id = portPm64SfxId(name);
    int i;
    if (id == 0 || sRom.ready <= 0) {
        return;
    }
    LOCK();
    for (i = 0; i < PLAYERS; i++) {
        Player* p = &sPlayer[i];
        if (p->owner < 0 && p->soundId == (u16)id && doing(i)) {
            p->orphan = p->cap; /* (its next audio frame lets it go) */
            p->asked = 1;
            if (sLoopLog) {
                printf("[pm64sfx] stop 0x%04X (asked)\n", p->soundId);
                fflush(stdout);
            }
        }
    }
    UNLOCK();
}

/* A battle is over: every looping PM64 sound the port started without a game slot (a boss move's breath or wind)
 * and every looping one on a slot stops now, whatever its move did or did not stop (a breath that went on sounding
 * through the rest of the battle). One-shots (a boss's death sound) finish as they are. */
void portPm64SfxBattleEnd(void) {
    int i, n = 0;
    if (!sLoopLogSet) {
        const char* e = getenv("TTYD_PM64_SFX_LOG");
        sLoopLog = e != NULL && e[0] == '1';
        sLoopLogSet = 1;
    }
    if (sRom.ready <= 0) {
        return;
    }
    LOCK();
    for (i = 0; i < PLAYERS; i++) {
        Player* p = &sPlayer[i];
        if (doing(i) && ((p->owner < 0 && isLoopSound(p->soundId)) || (p->soundId & 0x2000) != 0)) {
            if (sLoopLog) {
                printf("[pm64sfx] battle over: stopped 0x%04X (%s)\n", p->soundId, p->owner < 0 ? "no slot" : "loop");
            }
            n++;
            p->owner = -1;
            p->scripted = 0;
            pm64FxCut(sFx, i);
        }
    }
    UNLOCK();
    if (sLoopLog) {
        printf("[pm64sfx] battle over: %d sounds stopped\n", n);
        fflush(stdout);
    }
}

void portPm64SfxFrame(void) {
    int i;
    if (!sLoopLogSet) {
        const char* e = getenv("TTYD_PM64_SFX_LOG");
        sLoopLog = e != NULL && e[0] == '1';
        sLoopLogSet = 1;
    }
    if (portPm64Linked() != PM64_NONE && getenv("TTYD_PM64_SFX_DUMP") != NULL && romReady()) {
        LOCK();
        dumpSounds();
        UNLOCK();
    }
    if (sRom.ready == 0) {
        return;
    }
    if (sRom.generation != portPm64Generation() || portPm64Linked() == PM64_NONE) {
        romDrop();
        LOCK();
        memset(sSlot, 0, sizeof(sSlot));
    } else {
        LOCK();
        for (i = 0; i < SLOTS; i++) { /* live: seen this frame (2), then 1 until the next */
            if (sSlot[i].live > 0) {
                sSlot[i].live--;
            }
        }
    }
    UNLOCK();
}

void portPm64SfxPlay(unsigned soundId, int volume) {
    int i;
    if (!portPm64SfxActive() || !romReady()) { /* (before the lock: it may read the segment from disk) */
        return;
    }
    LOCK();
    trySound((u16)soundId, -1);
    for (i = 0; i < PLAYERS; i++) {
        if (sPlayer[i].owner < 0 && sPlayer[i].soundId == (u16)soundId && (doing(i) & PM64_FX_SCRIPT)) {
            sPlayer[i].fixedVol = volume < 0 ? 0 : volume > 127 ? 127 : volume;
        }
    }
    UNLOCK();
}

int portPm64SfxPlayName(const char* name, int volume) {
    const unsigned id = portPm64SfxId(name);
    int ok;
    if (id == 0 || !portPm64SfxActive()) {
        return 0;
    }
    ok = romReady();
    if (ok) {
        portPm64SfxPlay(id, volume);
    }
    return ok;
}

void portPm64SfxGreet(int p) {
    /* Goombario's jump, Kooper's shell, Bombette's fuse, Parakarry's wings, Watt's charge, Sushie's splash,
     * Lakilester's cloud, Bow appearing */
    static const u16 kGreet[9] = {0, S_GOOMBARIO_OFF_GROUND, S_KOOPER_SHELL_OFF, S_BOMBETTE_LIT_LOOP, S_PARAKARRY_WINGS,
                                  S_WATT_BUILDS, S_SUSHIE_UP_AGAIN, S_LAKI_CLOUD_SHELTER, PM64_SOUND_BOW_SEEN_AGAIN};
    if (p > 0 && p < 9) {
        portPm64SfxPlay(kGreet[p], 100);
    }
}

void portPm64SfxStarSpirit(void) {
    portPm64SfxPlay(S_SPIRIT_COMES, 100);
}

void portPm64SfxMix(short* out, unsigned frames) {
    static float sMix[FRAME * 2];
    static int sAt = FRAME;
    static float sLim = 1.0f;
    float gain;
    unsigned n;
    int i;
    if (sRom.ready <= 0 || sSfxVolume == NULL || sSfxMute == NULL) {
        return; /* (the settings are declared on the game thread before anything loads) */
    }
    /* The level: PM64's effects brought to the game's own (measured: the captures in docs/ROM_LINK.md's
     * notes), times the settings page's sound effect volume. */
    gain = 1.6f * portVolumeGain(*sSfxMute ? 0 : *sSfxVolume);
    LOCK();
    for (n = 0; n < frames; n++) {
        if (sAt >= FRAME) {
            int any = 0;
            for (i = 0; i < PLAYERS; i++) {
                any |= doing(i) != 0;
            }
            memset(sMix, 0, sizeof(sMix));
            if (any) {
                audioFrame(sMix);
            }
            sAt = 0;
        }
        for (i = 0; i < 2; i++) {
            /* added to the game's mix under a peak limiter (fast down, about 80 ms back up), never clipping */
            const float add = sMix[sAt * 2 + i] * gain;
            const float sum = (float)out[n * 2 + i] + add * sLim;
            const float a = sum < 0.0f ? -sum : sum;
            if (a > 32000.0f && add != 0.0f) {
                const float room = 32000.0f - ((float)out[n * 2 + i] < 0.0f ? -(float)out[n * 2 + i] : (float)out[n * 2 + i]);
                const float add_a = add < 0.0f ? -add : add;
                const float want = room > 0.0f ? room / add_a : 0.0f;
                if (want < sLim) {
                    sLim = want;
                }
            }
            {
                const float y = (float)out[n * 2 + i] + add * sLim;
                out[n * 2 + i] = (short)(y > 32767.0f ? 32767 : y < -32768.0f ? -32768 : (int)y);
            }
        }
        sLim += (1.0f - sLim) * 0.0004f;
        sAt++;
    }
    UNLOCK();
}
