/* Paper Mario 64's songs: reads a song file and says, every audio frame, what each of the 24 voices does.
 *
 * A song is a list of phrases; a phrase has up to 16 tracks of commands that run side by side; a track plays its
 * notes on a few voices of its own. Musical time goes in ticks, at most one in an audio frame. */
#include "port/pm64_envelope.h"
#include "port/pm64_player.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

enum {
    LABELS = 32,
    REPEATS = 5,             /* one within another */
    ENTRIES_A_TICK = 8,      /* of the list */
    COMMANDS_A_TICK = 4096,  /* of a track; both only stop damaged files */
    OWN_ATTACKS = 3,
    OWN_POINTS = 9,
    INSTRUMENT_BYTES = 8,
    DRUM_BYTES = 12,
    SHARED_DRUM_KEYS = 72    /* a drum track's keys from here on are the song's own */
};

/* ---- Fades: tempo, master volume, a track's instrument volume ---- */

typedef struct Fade {
    int32_t now, goal, step;
    int32_t ticks; /* left; 0: nothing moves */
} Fade;

static void fadeTo(Fade* f, int32_t goal, int ticks) {
    f->goal = goal;
    f->ticks = ticks > 0 ? ticks : 1;
    f->step = (goal - f->now) / f->ticks;
}

/* 1: it moved. (A volume set anew while it fades goes on by the old step, which can lead past the range's ends.) */
static int fadeStep(Fade* f) {
    int64_t next;
    if (f->ticks == 0) {
        return 0;
    }
    next = --f->ticks == 0 ? f->goal : (int64_t)f->now + f->step;
    f->now = next < 0 ? 0 : next > INT32_MAX ? INT32_MAX : (int32_t)next;
    return 1;
}

/* Volumes 0..127 have 24 bits behind the point; loudness is worked out in eighths. */
static int32_t volumeOf(int v) {
    return (int32_t)v * (1 << 24);
}

static int eighths(const Fade* f) {
    return (int)(f->now >> 21);
}

/* ---- What a song consists of while it plays ---- */

typedef struct Track {
    int active;   /* it has commands in this phrase */
    int isDrums;
    uint32_t at;  /* the next byte, from the file's beginning */
    int wait;     /* ticks until it is read */
    int inBranch;
    uint32_t branchBack;
    int detourLeft; /* bytes; 0: none */
    uint32_t detourBack;
    int firstVoice, voices;
    int looked;   /* how many of its voices this tick's notes have gone through */
    /* the instrument */
    const Pm64Tone* tone;
    Pm64Shape shape;
    int ownAttack; /* 1..3; 0: the sample's */
    Fade volume;
    int trackVolume, pan, panSpread, reverb;
    int coarse, fine, bend;
    int vibratoWait, vibratoSpeed, vibratoDepth;
    /* what sounding notes have to follow in this tick */
    int loudMoved, placeMoved, bendMoved;
} Track;

enum { FREE, STRUCK, SOUNDING }; /* STRUCK: its note was read, its sample starts with the next frame */

typedef struct Voice {
    int state;
    Pm64Envelope envelope;
    int stopNext, aimNext; /* for the next frame */
    uint32_t round;        /* in which its note was read */
    /* the note */
    Pm64Shape shape;
    int ownAttack;
    int loud, pan, reverb;
    int velocity;  /* 0..128 */
    int drumForce; /* what a drum track makes its loudness from */
    int cents;     /* without the bend */
    int length;    /* ticks left; 0: let go */
    int vibrato, vibratoWait, vibratoPlace;
} Voice;

typedef struct OwnAttack {
    int points;
    uint8_t script[OWN_POINTS * 2 + 2];
} OwnAttack;

typedef struct Repeat {
    uint32_t word; /* the jump's place */
    int left;
} Repeat;

struct Pm64Seq {
    Pm64SongFiles files;
    uint32_t ownDrums, ownDrumCount, ownSounds, ownSoundCount;
    /* the list */
    uint32_t list, listAt;
    uint32_t label[LABELS];
    Repeat repeat[REPEATS];
    int repeats;
    int inPhrase, over, loopsTaken;
    /* time */
    int32_t tickTime, clock, speed; /* a tick falls due when speed, taken every frame, has used up tickTime */
    Fade tempo;                     /* hundredths of beats per minute */
    uint32_t frame, round;
    uint32_t random;
    /* the music */
    Fade master;
    int transpose;
    OwnAttack attack[OWN_ATTACKS];
    int writing; /* the attack being written, 1..3; 0: none */
    Track track[PM64_SONG_TRACKS];
    Voice voice[PM64_SONG_VOICES];
};

/* ---- Reading: outside the file there are zeros ---- */

static int byteAt(const Pm64Seq* q, uint32_t at) {
    return at < q->files.songSize ? q->files.song[at] : 0;
}

static uint32_t halfAt(const Pm64Seq* q, uint32_t at) {
    return (uint32_t)byteAt(q, at) << 8 | (uint32_t)byteAt(q, at + 1);
}

static uint32_t wordAt(const Pm64Seq* q, uint32_t at) {
    return halfAt(q, at) << 16 | halfAt(q, at + 2);
}

static int signed8(int v) {
    return v < 0x80 ? v : v - 0x100;
}

static int signed16(int v) {
    return v < 0x8000 ? v : v - 0x10000;
}

static int within(int v, int low, int high) {
    return v < low ? low : v > high ? high : v;
}

/* A track's next byte. A detour counts every byte, so it can end between a command and its argument. */
static int next8(const Pm64Seq* q, Track* t) {
    const int b = byteAt(q, t->at++);
    if (t->detourLeft > 0 && --t->detourLeft == 0) {
        t->at = t->detourBack;
    }
    return b;
}

/* ---- Tempo ---- */

static int32_t tempoOf(const Pm64Seq* q, int bpm) {
    return within(bpm, 1, q->tickTime / 1000) * 100;
}

static void useTempo(Pm64Seq* q) {
    q->speed = q->tempo.now * 10;
}

/* ---- Random values: all notes of a tick share one number ---- */

static int bits(uint32_t v, int from, int count) {
    return (int)(v >> from & ((1u << count) - 1));
}

static int randomPan(const Pm64Seq* q, int pan, int spread) {
    const int r = bits(q->random, 2, 2) << 6 | bits(q->random, 8, 6);
    const int d = spread * r / 256;
    return within(bits(q->random, 7, 1) != bits(q->random, 2, 1) ? pan + d : pan - d, 0, 127);
}

static int randomTuning(const Pm64Seq* q, int spread) {
    const int r = bits(q->random, 2, 4) << 4 | bits(q->random, 6, 4);
    const int d = spread * 5 * r / 256;
    return bits(q->random, 4, 1) != bits(q->random, 1, 1) ? d : -d;
}

/* ---- Notes ---- */

static float pitchOf(const Pm64Tone* tone, int cents) {
    return (float)pow(2.0, cents / 1200.0) * tone->rate;
}

/* A note's loudness by the rules of the track that has its voice now. When a phrase's end leaves an instrument's note
 * to a drum track, its next loudness is made from the one it had, as if that were velocity times drum volume. It comes
 * out a little too loud or too soft: a fault that is heard, and kept. */
static int loudnessOf(const Pm64Seq* q, const Track* t, Voice* v) {
    const int64_t both = (int64_t)eighths(&q->master) * eighths(&t->volume) * 1023 >> 20;
    int64_t loud = both * t->trackVolume;
    loud = t->isDrums ? loud * v->drumForce >> 16 : loud * v->velocity >> 9;
    loud = loud > 32767 ? 32767 : loud;
    if (!t->isDrums) {
        v->drumForce = (int)loud;
    }
    return (int)loud;
}

/* The voice for a track's next note; -1: the note is dropped. */
static int chooseVoice(const Pm64Seq* q, Track* t) {
    int i, best = -1;
    while (t->looked < t->voices) {
        i = t->firstVoice + t->looked++;
        if (q->voice[i].state == FREE) {
            return i;
        }
    }
    if (t->voices == 1) {
        return t->firstVoice;
    }
    /* none is free: the note nearest its end makes room, one that was let go first of all */
    for (i = t->firstVoice; i < t->firstVoice + t->voices; i++) {
        const Voice* v = &q->voice[i];
        if (v->round != q->round && (best < 0 || v->length < q->voice[best].length)) {
            best = i;
        }
    }
    return best;
}

/* A drum's 12 bytes for a key; NULL: there is none. */
static const uint8_t* drumOf(const Pm64Seq* q, int key) {
    uint32_t n;
    if (key < SHARED_DRUM_KEYS) {
        return q->files.drums != NULL && (uint32_t)key < q->files.drumCount ? q->files.drums + key * DRUM_BYTES : NULL;
    }
    n = (uint32_t)(key - SHARED_DRUM_KEYS);
    if (q->ownDrumCount == 0) {
        return NULL;
    }
    return q->files.song + q->ownDrums + (n < q->ownDrumCount ? n : 0) * DRUM_BYTES;
}

static void playNote(Pm64Seq* q, Track* t, Pm64Heard* heard, int key, int velocity, int length) {
    const int i = chooseVoice(q, t);
    const Pm64Tone* tone = t->tone;
    const uint8_t* drum = NULL;
    Pm64Shape shape = t->shape;
    Voice* v;
    if (i < 0) {
        return;
    }
    v = &q->voice[i];
    if (v->state != FREE) { /* the old note is cut: silent at this frame's end */
        heard[i].cut = 1;
        pm64EnvelopeDrop(&v->envelope);
        v->state = FREE;
        v->stopNext = 1;
        v->aimNext = 0;
    }
    if (t->isDrums) {
        drum = drumOf(q, key);
        tone = drum != NULL ? q->files.tone(q->files.archive, drum[0], drum[1], &shape) : NULL;
    }
    if (length < 2 || tone == NULL) {
        return;
    }
    v->state = STRUCK;
    v->round = q->round;
    v->shape = shape;
    v->velocity = velocity > 0 ? velocity + 1 : 0;
    v->length = length;
    if (drum != NULL) {
        v->ownAttack = 0;
        v->drumForce = v->velocity * drum[4];
        v->pan = drum[8] != 0 ? randomPan(q, drum[5], drum[8]) : drum[5];
        v->reverb = drum[6];
        v->cents = (drum[2] << 8 | drum[3]) + t->coarse * 100 + t->fine + randomTuning(q, drum[7]) - tone->rootCents;
    } else {
        v->ownAttack = t->ownAttack;
        v->pan = t->panSpread != 0 ? randomPan(q, t->pan, t->panSpread) : t->pan;
        v->reverb = t->reverb;
        v->cents = (key + t->coarse + q->transpose) * 100 + t->fine - tone->rootCents;
    }
    v->vibrato = t->vibratoDepth != 0; /* (a drum's is heard only when an instrument track gets its voice) */
    v->vibratoWait = t->vibratoWait;
    v->vibratoPlace = 0;
    v->loud = loudnessOf(q, t, v);
    /* Both count from this frame on: a cut note's last frame is played from the new sample at the new pitch
     * (kept as it always sounded here). */
    heard[i].tone = tone;
    heard[i].pitch = pitchOf(tone, v->cents + t->bend);
}

/* How far a vibrato is from the note, in cents, at a place in its circle of 256. */
static int vibratoAt(int place, int depth) {
    const int k = place % 64;
    const int w = (place / 64) % 2 == 0 ? 4 * k + 3 : 253 - 4 * k;
    const int d = w * depth / 256;
    return place < 128 ? d : -d;
}

/* One tick of a sounding note: its length, and what the track changed. */
static void moveNote(const Pm64Seq* q, const Track* t, Voice* v, Pm64Heard* h) {
    if (v->length > 0 && --v->length == 0) {
        pm64EnvelopeLetGo(&v->envelope);
    }
    if (v->vibrato && !t->isDrums) {
        if (v->vibratoWait > 0) {
            v->vibratoWait--;
        } else {
            v->vibratoPlace = (v->vibratoPlace + t->vibratoSpeed) % 256;
            h->pitch = pitchOf(h->tone, v->cents + t->bend + vibratoAt(v->vibratoPlace, t->vibratoDepth));
        }
    } else if (t->bendMoved) {
        h->pitch = pitchOf(h->tone, v->cents + t->bend);
    }
    if (!t->isDrums && (t->loudMoved || t->placeMoved)) {
        v->pan = t->pan;
        v->reverb = t->reverb;
    }
    if (t->loudMoved) {
        v->loud = loudnessOf(q, t, v);
        pm64EnvelopeLoud(&v->envelope, v->loud);
    } else if (t->placeMoved && !t->isDrums) {
        v->aimNext = 1; /* the last level once more: a slow attack's glide starts over at its full length */
    }
}

/* ---- A track's commands ---- */

/* An instrument from the song's own table (below 0x80) or the shared one. */
static void useInstrument(Pm64Seq* q, Track* t, int number) {
    const uint8_t* b = NULL;
    const uint32_t n = (uint32_t)number & 0x7F;
    if (number < 0x80) {
        b = n < q->ownSoundCount ? q->files.song + q->ownSounds + n * INSTRUMENT_BYTES : NULL;
    } else {
        b = q->files.sounds != NULL && n < q->files.soundCount ? q->files.sounds + n * INSTRUMENT_BYTES : NULL;
    }
    if (b == NULL) {
        t->tone = NULL;
        return;
    }
    t->tone = q->files.tone(q->files.archive, b[0], b[1], &t->shape);
    t->volume.now = volumeOf(b[2] & 0x7F);
    t->pan = b[3] & 0x7F;
    t->reverb = b[4] & 0x7F;
    t->coarse = signed8(b[5]);
    t->fine = signed8(b[6]);
    t->loudMoved = 1;
}

/* Attacks a song writes for itself: kind 2 empties one, 3 adds a point, 4 puts one to use. */
static void ownAttackCommand(Pm64Seq* q, Track* t, int kind, int x, int y) {
    /* the time bytes for the numbers 0 to 39 */
    static const uint8_t kTimes[40] = {0x5E, 0x5D, 0x5C, 0x5B, 0x5A, 0x58, 0x56, 0x53, 0x51, 0x4F,
                                       0x4A, 0x45, 0x40, 0x3B, 0x37, 0x35, 0x33, 0x31, 0x2F, 0x2D,
                                       0x2B, 0x29, 0x27, 0x26, 0x25, 0x23, 0x21, 0x20, 0x1F, 0x1E,
                                       0x1D, 0x1C, 0x1B, 0x1A, 0x19, 0x18, 0x17, 0x16, 0x15, 0x14};
    const int known = x >= 1 && x <= OWN_ATTACKS;
    if (kind == 2) {
        q->writing = known ? x : 0;
        if (known) {
            q->attack[x - 1].points = 0;
            q->attack[x - 1].script[0] = 0xFF;
        }
    } else if (kind == 3 && q->writing != 0) {
        OwnAttack* const a = &q->attack[q->writing - 1];
        if (a->points < OWN_POINTS) {
            uint8_t* const b = a->script + a->points++ * 2;
            b[0] = x < 40 ? kTimes[x] : (uint8_t)x;
            b[1] = (uint8_t)y;
            b[2] = 0xFF;
            b[3] = 0;
        }
    } else if (kind == 4) {
        t->ownAttack = known ? x : 0;
    }
}

/* To the first of the variants a branch lists; back at its 00. */
static void enterBranch(const Pm64Seq* q, Track* t, uint32_t variants) {
    t->branchBack = t->at;
    t->inBranch = 1;
    t->at = halfAt(q, variants);
    t->isDrums = byteAt(q, variants + 2) != 0;
    t->coarse = t->fine = t->bend = 0;
    t->ownAttack = 0;
    t->vibratoDepth = 0;
    t->panSpread = 0;
    t->volume.ticks = 0;
}

/* How many bytes follow each command from E0 on. */
static const uint8_t kArguments[32] = {2, 1, 1, 1, 4, 3, 2, 0, 2, 1, 1, 1, 1, 1, 1, 2,
                                       3, 1, 1, 0, 2, 1, 3, 1, 0, 0, 0, 0, 3, 3, 3, 3};

static void command(Pm64Seq* q, Track* t, int code) {
    int a[4] = {0, 0, 0, 0};
    int i, wide;
    for (i = 0; i < kArguments[code - 0xE0]; i++) {
        a[i] = next8(q, t);
    }
    wide = a[0] << 8 | a[1];
    switch (code) {
    case 0xE0:
        q->tempo.now = tempoOf(q, wide);
        q->tempo.ticks = 0;
        useTempo(q);
        break;
    case 0xE1: /* only this track's notes follow at once */
        q->master.now = volumeOf(a[0] & 0x7F);
        q->master.ticks = 0;
        t->loudMoved = 1;
        break;
    case 0xE2:
        q->transpose = signed8(a[0]);
        break;
    case 0xE4:
        fadeTo(&q->tempo, tempoOf(q, a[2] << 8 | a[3]), wide);
        break;
    case 0xE5:
        fadeTo(&q->master, volumeOf(a[2] & 0x7F), wide);
        break;
    case 0xE8:
        t->tone = q->files.tone(q->files.archive, a[0], a[1], &t->shape);
        break;
    case 0xE9: /* (a fade goes on from here, by its old step) */
        t->volume.now = volumeOf(a[0] & 0x7F);
        t->loudMoved = 1;
        break;
    case 0xEA:
        t->pan = a[0] & 0x7F;
        t->panSpread = 0;
        t->placeMoved = 1;
        break;
    case 0xEB:
        t->reverb = a[0] & 0x7F;
        t->placeMoved = 1;
        break;
    case 0xEC:
        t->trackVolume = a[0] & 0x7F;
        t->loudMoved = 1;
        break;
    case 0xED:
        t->coarse = signed8(a[0]);
        break;
    case 0xEE:
        t->fine = signed8(a[0]);
        break;
    case 0xEF:
        t->bend = signed16(wide);
        t->bendMoved = 1;
        break;
    case 0xF0:
        t->vibratoWait = a[0];
        t->vibratoSpeed = a[1];
        t->vibratoDepth = a[2];
        break;
    case 0xF1:
        t->vibratoSpeed = a[0];
        break;
    case 0xF2:
        t->vibratoDepth = a[0];
        break;
    case 0xF3:
        t->vibratoDepth = 0;
        break;
    case 0xF4: /* (for the notes to come) */
        t->pan = a[0] & 0x7F;
        t->panSpread = a[1] & 0x7F;
        break;
    case 0xF5:
        useInstrument(q, t, a[0]);
        break;
    case 0xF6:
        if (t->volume.now != volumeOf(a[2] & 0x7F)) {
            fadeTo(&t->volume, volumeOf(a[2] & 0x7F), wide);
        }
        break;
    case 0xFC:
        enterBranch(q, t, (uint32_t)wide);
        break;
    case 0xFE:
        t->detourBack = t->at;
        t->detourLeft = a[2]; /* 0: it never comes back */
        t->at = (uint32_t)wide;
        break;
    case 0xFF:
        ownAttackCommand(q, t, a[0], a[1], a[2]);
        break;
    default: /* E3, E6, E7, F7..FB, FD: nothing to hear */
        break;
    }
}

/* Reads until the next wait. 1: the phrase is over. */
static int readTrack(Pm64Seq* q, Track* t, Pm64Heard* heard) {
    int n;
    for (n = 0; n < COMMANDS_A_TICK; n++) {
        const int code = next8(q, t);
        if (code == 0) {
            if (!t->inBranch) {
                return 1;
            }
            t->inBranch = 0;
            t->at = t->branchBack;
        } else if (code < 0x78) {
            t->wait = code;
            return 0;
        } else if (code < 0x80) {
            t->wait = (code & 7) * 256 + next8(q, t) + 0x78;
            return 0;
        } else if (code < 0xD4) {
            const int velocity = next8(q, t);
            int length = next8(q, t);
            if (length >= 0xC0) {
                length = (length & 0x3F) * 256 + next8(q, t) + 0xC0;
            }
            playNote(q, t, heard, code - 0x80, velocity, length);
        } else if (code >= 0xE0) {
            command(q, t, code);
        }
    }
    return 0;
}

/* One tick of a track. 1: it ends the phrase. */
static int trackTick(Pm64Seq* q, Track* t, Pm64Heard* heard) {
    int i, ends = 0;
    t->looked = 0;
    if (fadeStep(&t->volume)) {
        t->loudMoved = 1;
    }
    if (t->wait > 0) {
        t->wait--;
    }
    if (t->wait == 0) {
        ends = readTrack(q, t, heard);
    }
    for (i = t->firstVoice; i < t->firstVoice + t->voices; i++) {
        if (q->voice[i].state != FREE && q->voice[i].round != q->round) {
            moveNote(q, t, &q->voice[i], &heard[i]);
        }
    }
    t->loudMoved = t->placeMoved = t->bendMoved = 0;
    return ends;
}

/* ---- The list ---- */

static void beginPhrase(Pm64Seq* q, uint32_t phrase) {
    static const uint8_t kVoices[8] = {0, 1, 0, 0, 0, 2, 3, 4};
    int i, dealt = 0;
    for (i = 0; i < PM64_SONG_TRACKS; i++) {
        Track* const t = &q->track[i];
        const uint32_t w = wordAt(q, phrase + (uint32_t)i * 4);
        const int silent = (w >> 16) == 0 || (w & 0x1F00) != 0; /* (or the half of a mix that isn't used) */
        t->active = !silent;
        t->at = phrase + (w >> 16);
        t->wait = 0;
        t->inBranch = 0;
        t->detourLeft = 0;
        t->isDrums = (w & 0x80) != 0;
        t->firstVoice = dealt;
        t->voices = silent ? 0 : kVoices[w >> 13 & 7];
        if (t->voices > PM64_SONG_VOICES - dealt) {
            t->voices = PM64_SONG_VOICES - dealt;
        }
        dealt += t->voices;
    }
    q->inPhrase = 1;
}

/* A jump back, a number of times or (0) for ever. A repeat's own count lives only while it is being repeated. */
static void jumpBack(Pm64Seq* q, uint32_t word, uint32_t to, int times) {
    Repeat* r;
    if (times == 0) {
        q->loopsTaken++;
        q->listAt = to;
        return;
    }
    if (q->repeats == 0 || q->repeat[q->repeats - 1].word != word) {
        if (q->repeats == REPEATS) {
            return;
        }
        q->repeat[q->repeats].word = word;
        q->repeat[q->repeats].left = times;
        q->repeats++;
    }
    r = &q->repeat[q->repeats - 1];
    if (r->left == 0) {
        q->repeats--;
    } else {
        r->left--;
        q->listAt = to;
    }
}

static void nextEntry(Pm64Seq* q) {
    const uint32_t at = q->listAt;
    const uint32_t w = wordAt(q, at);
    q->tempo.ticks = 0;
    if (w == 0) {
        q->over = 1;
        return;
    }
    q->listAt += 4;
    switch (w >> 28) {
    case 1:
        beginPhrase(q, q->list + (w & 0xFFFF) * 4);
        break;
    case 5:
    case 6:
        jumpBack(q, at, q->label[w & 31], (int)(w >> 5 & 0x7F));
        break;
    default:
        break;
    }
}

static void findLabels(Pm64Seq* q) {
    uint32_t at, w;
    int i;
    for (i = 0; i < LABELS; i++) {
        q->label[i] = q->list;
    }
    for (at = q->list; (w = wordAt(q, at)) != 0; at += 4) {
        if (w >> 28 == 3) {
            q->label[w & 31] = at + 4;
        }
    }
}

/* ---- Time ---- */

/* Everything a tick does once. 1: the phrase ended in it. */
static int playRound(Pm64Seq* q, Pm64Heard* heard) {
    int i, ends = 0;
    q->round++;
    if (fadeStep(&q->tempo)) {
        useTempo(q);
    }
    if (fadeStep(&q->master)) {
        for (i = 0; i < PM64_SONG_TRACKS; i++) {
            q->track[i].loudMoved = 1;
        }
    }
    for (i = 0; i < PM64_SONG_TRACKS; i++) {
        if (q->track[i].active) {
            ends |= trackTick(q, &q->track[i], heard);
        }
    }
    return ends;
}

static void tick(Pm64Seq* q, Pm64Heard* heard) {
    int entries = 0;
    q->random = (q->random & 0xFFFF) + 2 * (q->frame & 0xFFFF);
    for (;;) {
        while (!q->inPhrase) {
            if (q->over || entries++ >= ENTRIES_A_TICK) {
                return;
            }
            nextEntry(q);
        }
        if (!playRound(q, heard)) {
            return;
        }
        q->inPhrase = 0; /* the next phrase begins in this same tick */
    }
}

/* ---- The calls ---- */

/* A table's place and count from the song's head, cut down to what lies in the file. */
static void findTable(const Pm64Seq* q, uint32_t head, uint32_t entry, uint32_t* at, uint32_t* count) {
    const uint32_t place = halfAt(q, head) * 4;
    const uint32_t size = q->files.songSize;
    const uint32_t fits = place != 0 && place < size ? (size - place) / entry : 0;
    *at = place;
    *count = halfAt(q, head + 2);
    if (*count > fits) {
        *count = fits;
    }
}

Pm64Seq* pm64SeqOpen(const Pm64SongFiles* files, int variation) {
    static const uint8_t kBeat[8] = {48, 24, 32, 40, 48, 56, 64, 48};
    Pm64Seq* q;
    int i;
    if (files == NULL || files->song == NULL || files->tone == NULL || files->songSize < 0x24 ||
        memcmp(files->song, "BGM ", 4) != 0 || variation < 0 || variation > 3) {
        return NULL;
    }
    if ((q = (Pm64Seq*)calloc(1, sizeof(*q))) == NULL) {
        return NULL;
    }
    q->files = *files;
    q->list = halfAt(q, 0x14 + (uint32_t)variation * 2) * 4;
    if (q->list == 0 || q->list >= files->songSize) {
        free(q);
        return NULL;
    }
    findTable(q, 0x1C, DRUM_BYTES, &q->ownDrums, &q->ownDrumCount);
    findTable(q, 0x20, INSTRUMENT_BYTES, &q->ownSounds, &q->ownSoundCount);
    q->listAt = q->list;
    findLabels(q);
    q->tickTime = within(10434782 / kBeat[byteAt(q, 0x10) & 7], 80000, 500000);
    q->clock = q->tickTime;
    q->speed = q->tickTime < 156250 ? q->tickTime : 156250; /* until the first tempo command */
    q->tempo.now = 156 * 100;
    q->master.now = volumeOf(127);
    for (i = 0; i < PM64_SONG_TRACKS; i++) {
        q->track[i].volume.now = 0x7FFF * (1 << 16); /* a little over 127, and it is heard */
        q->track[i].trackVolume = 127;
        q->track[i].pan = 64;
    }
    return q;
}

void pm64SeqClose(Pm64Seq* q) {
    free(q);
}

/* What came out of the frame before: stops, starts, new levels. */
static void beginFrame(Pm64Seq* q, Voice* v, Pm64Heard* h) {
    h->stop = (uint8_t)v->stopNext;
    h->start = v->state == STRUCK;
    h->aim = h->start || v->aimNext;
    h->cut = 0;
    if (h->start) {
        const OwnAttack* const own = v->ownAttack != 0 ? &q->attack[v->ownAttack - 1] : NULL;
        if (own != NULL && own->points > 0) {
            pm64EnvelopeBeginWith(&v->envelope, &v->shape, own->script, own->script + sizeof(own->script), v->loud);
        } else {
            pm64EnvelopeBegin(&v->envelope, &v->shape, v->loud);
        }
        v->state = SOUNDING;
    }
    if (h->aim) {
        h->level = pm64EnvelopeLevel(&v->envelope);
        h->ramp = pm64EnvelopeRamp(&v->envelope);
        h->pan = (uint8_t)v->pan;
        h->reverb = (uint8_t)v->reverb;
    }
    v->stopNext = v->aimNext = 0;
}

void pm64SeqFrame(Pm64Seq* q, Pm64Heard* heard) {
    int i;
    q->frame++;
    for (i = 0; i < PM64_SONG_VOICES; i++) {
        beginFrame(q, &q->voice[i], &heard[i]);
    }
    if (!q->over) {
        q->clock -= q->speed;
        if (q->clock <= 0) {
            q->clock += q->tickTime;
            tick(q, heard);
        }
    }
    for (i = 0; i < PM64_SONG_VOICES; i++) {
        Voice* const v = &q->voice[i];
        if (v->state == SOUNDING) {
            const int what = pm64EnvelopeFrame(&v->envelope);
            if (what == PM64_ENV_AIM) {
                v->aimNext = 1;
            } else if (what == PM64_ENV_OVER) {
                v->state = FREE;
                v->stopNext = 1;
                v->aimNext = 0;
            }
        }
    }
}

void pm64SeqSampleOver(Pm64Seq* q, int voice) {
    if (voice >= 0 && voice < PM64_SONG_VOICES && q->voice[voice].state == SOUNDING) {
        Voice* const v = &q->voice[voice];
        pm64EnvelopeDrop(&v->envelope);
        v->state = FREE;
        v->stopNext = v->aimNext = 0;
    }
}

int pm64SeqOver(const Pm64Seq* q) {
    return q->over;
}

int pm64SeqLoopsTaken(const Pm64Seq* q) {
    return q->loopsTaken;
}
