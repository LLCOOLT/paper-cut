/* Plays Paper Mario 64's sound effects: small byte scripts, each with one voice. Every audio frame it says what the
 * sixteen voices do; which sound goes on which place, and the mixing, are the other half's work.
 *
 * What a script does in one frame is mostly heard in the next: a place keeps it as "owed" until then. */
#include "port/pm64_fx_player.h"
#include "port/pm64_envelope.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* ---- the effects' file ---- */

enum {
    AT_HAS_EXTRA = 0x0E,
    AT_SECTIONS = 0x10,
    AT_EXTRA = 0x20,
    ENTRY = 4,         /* bytes */
    LONG_ENTRIES = 0xC0, /* a section's entries from this one on are scripts themselves, in sections of their own */
    EXTRA_ENTRIES = 0x140,
    EXTRA_SOUND = 0x2000
};

/* (0 outside the file: as a command, that ends a script) */
static unsigned byteAt(const Pm64FxFiles* f, uint32_t at) {
    return f->effects != NULL && at < f->effectsSize ? f->effects[at] : 0;
}

static unsigned wordAt(const Pm64FxFiles* f, uint32_t at) {
    return byteAt(f, at) << 8 | byteAt(f, at + 1);
}

/* an entry's place, 0 if it is empty, outside, or its section isn't there */
static uint32_t entryAt(const Pm64FxFiles* f, uint32_t sectionAt, unsigned entry) {
    const uint32_t section = wordAt(f, sectionAt);
    const uint32_t at = section + entry * ENTRY;
    return section != 0 && at + ENTRY <= f->effectsSize && wordAt(f, at) != 0 ? at : 0;
}

static void addPart(const Pm64FxFiles* f, Pm64FxSound* found, uint32_t script) {
    if (script != 0 && script < f->effectsSize) {
        found->script[found->parts++] = script;
    }
}

void pm64FxFind(const Pm64FxFiles* files, unsigned sound, Pm64FxSound* found) {
    const unsigned entry = (sound - 1) & 0xFF;
    uint32_t at, list;
    unsigned facts, parts, i;
    memset(found, 0, sizeof(*found));
    if ((sound & 0x23FF) == 0) {
        return;
    }
    if (sound & EXTRA_SOUND) {
        const unsigned extra = (sound - 1) & 0x1FF;
        if (byteAt(files, AT_HAS_EXTRA) == 1 && extra < EXTRA_ENTRIES) {
            addPart(files, found, entryAt(files, AT_EXTRA, extra));
        }
        return;
    }
    if (entry >= LONG_ENTRIES) {
        const unsigned section = 4 + (((sound & 0x3FF) - 1) >> 8);
        addPart(files, found, entryAt(files, AT_SECTIONS + section * 2, entry - LONG_ENTRIES));
        return;
    }
    at = entryAt(files, AT_SECTIONS + ((sound >> 8) & 3) * 2, entry);
    if (at == 0) {
        return;
    }
    list = wordAt(files, at);
    facts = wordAt(files, at + 2);
    found->priority = (int)(facts >> 8 & 3);
    parts = 1u << (facts >> 5 & 3);
    if (parts == 1) {
        addPart(files, found, list);
        return;
    }
    found->many = 1;
    for (i = 0; i < parts; i++) {
        if (list + (i + 1) * ENTRY <= files->effectsSize) {
            addPart(files, found, wordAt(files, list + i * ENTRY));
        }
    }
}

/* ---- values that glide ---- */

typedef struct Glide {
    int64_t now, step, goal; /* with 16 bits behind the point */
    int ticks;               /* still to go, 0: it stands */
} Glide;

enum { ONE = 0x10000 };

static void glideTo(Glide* g, int whole, unsigned ticks) {
    g->ticks = ticks == 0 || ticks >= 0x8000 ? 1 : (int)ticks;
    g->goal = (int64_t)whole * ONE;
    g->step = (g->goal - g->now) / g->ticks;
}

/* 1: it moved */
static int glideStep(Glide* g) {
    if (g->ticks == 0) {
        return 0;
    }
    g->now = --g->ticks == 0 ? g->goal : g->now + g->step;
    return 1;
}

static int glideWhole(const Glide* g) {
    return (int)((g->now >= 0 ? g->now : g->now - (ONE - 1)) / ONE); /* (floor) */
}

/* ---- a place ---- */

typedef enum { IDLE, SINGLE, SEQUENCE } Kind;
typedef enum { FOR_TICKS, FOR_SILENCE, FOR_LENGTH } Waiting;

typedef struct Script {
    Kind kind;
    uint32_t begin, at; /* its first byte; the next one to read */
    uint32_t back;      /* where the "back" command leads */
    uint32_t repeatAt;  /* 0: no repeated part */
    int rounds;         /* of it, still to play; -1: for ever */
    Waiting waiting;
    int wait;           /* ticks until it is looked at again */
    /* what its notes are played with */
    const Pm64Tone* tone;
    Pm64Shape shape;
    const uint8_t* attack; /* in place of any other; NULL: none */
    int volume;            /* 0..32767 */
    Glide second;          /* the second volume, 0..32767 */
    Glide cents;           /* the note's pitch, moved by a sweep */
    int coarse, fine;      /* cents */
    int randomPitch, randomVelocity;
    int pan, reverb;
    /* the last note */
    int velocity;
    int length; /* ticks until its key is let go; 0: none left, or no end by itself */
    /* what this tick brought */
    uint8_t newNote, newVolume, newPlace;
} Script;

/* a note given to the voice, which starts with the next frame */
typedef struct Note {
    uint8_t given, keyIsUp;
    int loud;
    Pm64Shape shape;
    const uint8_t* attack;
} Note;

typedef struct Voice {
    Pm64Envelope envelope;
    Note next;
    const Pm64Tone* tone; /* these two are heard at once, even while the note before still sounds */
    float pitch;
    int pan, reverb;
    int toldRamp, toldPan; /* what the mixer knows */
    uint8_t cut;           /* in this frame */
    uint8_t oweStop, oweAim; /* with the next frame */
} Voice;

typedef struct Place {
    Script script;
    Voice voice;
} Place;

struct Pm64Fx {
    Pm64FxFiles files;
    int32_t clock; /* until the next tick */
    uint32_t ticks;
    uint32_t dice;
    Place place[PM64_FX_PLACES];
};

enum { TICK = 434782, CLOCK_STEP = 312500, MAX_COMMANDS = 256, LOUDEST = 32767 };

/* ---- the voice ---- */

static int voiceThere(const Voice* v) {
    return v->next.given || v->oweStop || pm64EnvelopeOn(&v->envelope);
}

/* silent from the next frame on */
static void voiceDrop(Voice* v) {
    if (voiceThere(v)) {
        v->oweStop = 1;
    }
    pm64EnvelopeDrop(&v->envelope);
    v->next.given = 0;
    v->oweAim = 0;
}

/* the same, gliding to silence within this frame */
static void voiceCut(Voice* v) {
    if (voiceThere(v)) {
        v->cut = 1;
    }
    voiceDrop(v);
}

static void voiceLetGo(Voice* v) {
    if (v->next.given) {
        v->next.keyIsUp = 1;
    } else if (!pm64EnvelopeReleasing(&v->envelope)) { /* (a release doesn't begin anew) */
        pm64EnvelopeLetGo(&v->envelope);
    }
}

static void voiceLoud(Voice* v, int loud) {
    if (v->next.given) {
        v->next.loud = loud;
    } else {
        pm64EnvelopeLoud(&v->envelope, loud);
    }
}

static void voicePitch(Voice* v, int cents) {
    if (v->tone != NULL) {
        v->pitch = (float)pow(2.0, (cents - v->tone->rootCents) / 1200.0) * v->tone->rate;
    }
}

/* the glide on record, in samples; none is one frame long too */
static int rampNow(const Voice* v) {
    const int ramp = pm64EnvelopeRamp(&v->envelope);
    return ramp > 0 ? ramp : PM64_FRAME;
}

/* What the last frame left to say. */
static void voiceBeginFrame(Voice* v, const Pm64FxFiles* files, Pm64Heard* h) {
    h->stop = v->oweStop;
    h->start = v->next.given;
    h->aim = v->next.given || v->oweAim;
    v->oweStop = v->oweAim = v->cut = 0;
    if (v->next.given) {
        const Note* const n = &v->next;
        if (n->attack != NULL) {
            pm64EnvelopeBeginWith(&v->envelope, &n->shape, n->attack, files->effects + files->effectsSize, n->loud);
        } else {
            pm64EnvelopeBegin(&v->envelope, &n->shape, n->loud);
        }
        if (n->keyIsUp) {
            pm64EnvelopeLetGo(&v->envelope);
        }
        v->next.given = 0;
    }
    if (h->aim) {
        h->level = pm64EnvelopeLevel(&v->envelope);
        h->ramp = v->toldRamp = rampNow(v);
        v->toldPan = v->pan;
        h->pan = (uint8_t)v->pan;
        h->reverb = (uint8_t)v->reverb;
    }
}

static void voiceEndFrame(Voice* v, Pm64Heard* h) {
    /* (The note before a new one has nothing more to tell: the start takes over.) */
    if (!v->next.given && pm64EnvelopeOn(&v->envelope)) {
        const int news = pm64EnvelopeFrame(&v->envelope);
        if (news == PM64_ENV_OVER) {
            v->oweStop = 1;
            v->oweAim = 0;
        } else if (news == PM64_ENV_AIM || rampNow(v) != v->toldRamp || v->pan != v->toldPan) {
            /* (The mixer glides anew every frame with the last values, so a changed glide length alone counts: the
             * frame after a hold began.) */
            v->oweAim = 1;
        }
    }
    h->cut = v->cut;
    h->tone = v->tone;
    h->pitch = v->pitch;
}

/* ---- notes ---- */

/* `count` bits of the dice from bit `from` on */
static unsigned diceBits(const Pm64Fx* fx, int from, int count) {
    return fx->dice >> from & ((1u << count) - 1);
}

static int randomCents(const Pm64Fx* fx, int amount) {
    const int r = (int)(diceBits(fx, 1, 4) << 4 | diceBits(fx, 7, 4));
    const int cents = amount * 5 * r / 256;
    return diceBits(fx, 5, 1) != diceBits(fx, 2, 1) ? cents : -cents;
}

static int randomVelocity(const Pm64Fx* fx, int velocity, int amount) {
    const int r = (int)(diceBits(fx, 2, 2) | diceBits(fx, 0, 2) << 2 | diceBits(fx, 6, 2) << 4 | diceBits(fx, 4, 1) << 6);
    return velocity * (32768 - amount * r) / 32768 & 0xFF;
}

/* a volume byte in 0..32767 */
static int wide(unsigned v) {
    return v == 0 ? 0 : (int)v * 256 + 255;
}

/* a pan or reverb byte */
static int upTo127(unsigned v) {
    return v < 127 ? (int)v : 127;
}

static int loudnessNow(const Script* s) {
    const int64_t loud = (int64_t)(s->volume * s->velocity / 128) * glideWhole(&s->second) / 32768;
    return loud < LOUDEST ? (int)loud : LOUDEST;
}

static int centsNow(const Script* s) {
    return s->coarse + s->fine + glideWhole(&s->cents);
}

/* The voice is the new note's from now on. One still sounding there isn't cut: for this frame it goes on by its old
 * envelope, but with the new sample and pitch (a fault, kept as it was). */
static void giveNote(Place* p, int loud) {
    const Script* const s = &p->script;
    Voice* const v = &p->voice;
    if (s->tone == NULL) {
        voiceCut(v);
        return;
    }
    v->next.given = 1;
    v->next.keyIsUp = 0;
    v->next.loud = loud;
    v->next.shape = s->shape;
    v->next.attack = s->attack;
    v->pan = s->pan;
    v->reverb = s->reverb;
    v->tone = s->tone;
    voicePitch(v, centsNow(s));
}

static void setCents(Pm64Fx* fx, Script* s, unsigned semitone) {
    s->cents.now = (int64_t)((int)semitone * 100 + randomCents(fx, s->randomPitch)) * ONE;
}

static void chooseTone(Pm64Fx* fx, Script* s, unsigned bank, unsigned patch) {
    memset(&s->shape, 0, sizeof(s->shape));
    s->tone = fx->files.tone(fx->files.archive, (int)bank, (int)patch, &s->shape);
}

/* ---- a single note: the whole script is its few bytes ---- */

static void playSingle(Pm64Fx* fx, Place* p) {
    Script* const s = &p->script;
    unsigned b[8], volume, semitone;
    int i;
    for (i = 0; i < 8; i++) {
        b[i] = byteAt(&fx->files, s->begin + (uint32_t)i);
    }
    chooseTone(fx, s, b[1], b[2]);
    if (s->tone == NULL) {
        s->kind = IDLE;
        return;
    }
    if ((b[0] & 3) == 2) { /* the short form */
        volume = b[3] >> 1 | 3;
        semitone = 48;
        s->randomPitch = (int)(b[3] & 7) * 8;
    } else {
        volume = b[3];
        s->pan = upTo127(b[4]);
        s->reverb = upTo127(b[5]);
        semitone = b[6] & 0x7F;
        s->randomPitch = (int)(b[7] & 15) * 8;
    }
    setCents(fx, s, semitone);
    giveNote(p, wide(volume));
    s->at++; /* (played) */
    s->waiting = FOR_SILENCE;
    s->wait = 1;
}

/* ---- a sequence ---- */

enum {
    LAST_SHORT_WAIT = 0x77,
    FIRST_NOTE = 0x80,
    LAST_NOTE = 0xD7,
    VOLUME = 0xE0,
    PAN,
    TONE,
    REVERB,
    ENVELOPE,
    COARSE,
    FINE,
    UNTIL_SILENT,
    SWEEP,
    REPEAT,
    REPEAT_END,
    UNTIL_LENGTH_OVER,
    SECOND_VOLUME,
    SECOND_GLIDE,
    CUT = 0xEF,
    GO,
    BACK,
    RANDOM_PITCH = 0xF3,
    RANDOM_VELOCITY,
    ATTACK = 0xF6,
    LAST_COMMAND = 0xF8
};

/* how many bytes follow each command from VOLUME to LAST_COMMAND; those without a case below do nothing for us */
static const uint8_t kArguments[LAST_COMMAND - VOLUME + 1] = {
    1, 1, 2, 1, 1, 1, 1, 0, 3, 1, 0, 0, 1, 3, 3, 0, /* E0.. */
    2, 0, 0, 1, 1, 1, 2, 4, 1                       /* F0.. */
};

/* the two envelopes a script can choose in place of its sample's: attack, then release */
enum { ATTACK_BYTES_0 = 10, ATTACK_BYTES_1 = 18 };
static const uint8_t kEnvelope0[ATTACK_BYTES_0 + 4] = {60, 127, 45, 127, 43, 95, 29, 0, 255, 0, 39, 0, 255, 0};
static const uint8_t kEnvelope1[ATTACK_BYTES_1 + 4] = {60, 127, 35, 127, 60, 63, 42, 31, 42, 15, 42,
                                                       7,  42,  3,  54,  0,  255, 0, 54, 0,  255, 0};

static void chooseEnvelope(Script* s, unsigned kind) {
    if (kind == 0) {
        s->shape.attack = kEnvelope0;
        s->shape.release = kEnvelope0 + ATTACK_BYTES_0;
        s->shape.limit = kEnvelope0 + sizeof(kEnvelope0);
    } else {
        s->shape.attack = kEnvelope1;
        s->shape.release = kEnvelope1 + ATTACK_BYTES_1;
        s->shape.limit = kEnvelope1 + sizeof(kEnvelope1);
    }
}

static int signedByte(unsigned b) {
    return b < 0x80 ? (int)b : (int)b - 0x100;
}

static void endSequence(Place* p) {
    p->script.kind = IDLE;
    voiceCut(&p->voice);
}

static unsigned nextByte(const Pm64Fx* fx, Script* s) {
    const unsigned b = byteAt(&fx->files, s->at);
    if (s->at < fx->files.effectsSize) {
        s->at++;
    }
    return b;
}

static void playNote(Pm64Fx* fx, Place* p, unsigned semitone) {
    Script* const s = &p->script;
    const int velocity = (int)(nextByte(fx, s) & 0x7F);
    int length = (int)nextByte(fx, s);
    if (length >= 0xC0) {
        length = (length & 0x3F) * 256 + (int)nextByte(fx, s) + 0xC0;
    }
    s->length = length;
    s->velocity = randomVelocity(fx, velocity, s->randomVelocity);
    s->newNote = 1;
    setCents(fx, s, semitone);
    giveNote(p, loudnessNow(s));
}

static void command(Pm64Fx* fx, Place* p, unsigned op) {
    Script* const s = &p->script;
    unsigned arg[4] = {0, 0, 0, 0};
    unsigned word;
    int i;
    for (i = 0; i < kArguments[op - VOLUME]; i++) {
        arg[i] = nextByte(fx, s);
    }
    word = arg[0] << 8 | arg[1];
    switch (op) {
    case VOLUME:
        s->volume = wide(arg[0]);
        s->newVolume = 1;
        break;
    case PAN:
        s->pan = upTo127(arg[0]);
        s->newPlace = 1;
        break;
    case TONE:
        chooseTone(fx, s, arg[0], arg[1]);
        break;
    case REVERB:
        s->reverb = upTo127(arg[0]);
        s->newPlace = 1;
        break;
    case ENVELOPE:
        chooseEnvelope(s, arg[0] & 0x7F);
        break;
    case COARSE:
        s->coarse = signedByte(arg[0]) * 100;
        break;
    case FINE:
        s->fine = (int)arg[0];
        break;
    case UNTIL_SILENT:
        s->waiting = FOR_SILENCE;
        break;
    case SWEEP:
        glideTo(&s->cents, (int)(arg[2] & 0x7F) * 100, word);
        break;
    case REPEAT:
        s->repeatAt = s->at;
        s->rounds = arg[0] == 0 ? -1 : (int)arg[0];
        break;
    case REPEAT_END:
        if (s->repeatAt != 0) {
            if (s->rounds > 0) {
                s->rounds--;
            }
            if (s->rounds != 0) {
                s->at = s->repeatAt;
            } else {
                s->repeatAt = 0;
            }
        }
        break;
    case UNTIL_LENGTH_OVER:
        s->waiting = FOR_LENGTH;
        break;
    case SECOND_VOLUME: /* (a glide goes on from here, by its old step) */
        s->second.now = arg[0] == 0 ? 0 : (int64_t)arg[0] * 0x1000000 + 0xFFFFFF;
        s->newVolume = 1;
        break;
    case SECOND_GLIDE:
        glideTo(&s->second, wide(arg[2]), word);
        break;
    case CUT:
        voiceCut(&p->voice);
        break;
    case GO:
        s->back = s->at;
        s->at = word;
        if (word >= fx->files.effectsSize) {
            endSequence(p);
        }
        break;
    case BACK:
        s->at = s->back;
        break;
    case RANDOM_PITCH:
        s->randomPitch = (int)arg[0];
        break;
    case RANDOM_VELOCITY:
        s->randomVelocity = (int)arg[0];
        break;
    case ATTACK:
        s->attack = word != 0 && word < fx->files.effectsSize ? fx->files.effects + word : NULL;
        break;
    default:
        break;
    }
}

/* 1: what the script waits for is there; else it looks again a little later */
static int waitOver(Place* p) {
    Script* const s = &p->script;
    if (s->waiting == FOR_SILENCE && voiceThere(&p->voice)) {
        s->wait = s->kind == SINGLE ? 1 : 2;
        return 0;
    }
    if (s->waiting == FOR_LENGTH && s->length > 0) {
        s->wait = 3;
        return 0;
    }
    s->waiting = FOR_TICKS;
    return 1;
}

/* the script's bytes up to its next wait */
static void readSequence(Pm64Fx* fx, Place* p) {
    Script* const s = &p->script;
    int n;
    for (n = 0; n < MAX_COMMANDS; n++) {
        const unsigned op = nextByte(fx, s);
        if (op == 0 || op > LAST_COMMAND || (op > LAST_NOTE && op < VOLUME)) {
            break;
        }
        if (op <= LAST_SHORT_WAIT) {
            s->wait = (int)op;
            return;
        }
        if (op < FIRST_NOTE) {
            s->wait = (int)((op & 7) * 256 + nextByte(fx, s) + 0x78);
            return;
        }
        if (op <= LAST_NOTE) {
            playNote(fx, p, op - FIRST_NOTE);
        } else {
            command(fx, p, op);
        }
        if (s->kind == IDLE || !waitOver(p)) {
            return;
        }
    }
    endSequence(p);
}

/* what goes on in every tick while a sequence waits */
static void moveSequence(Place* p) {
    Script* const s = &p->script;
    Voice* const v = &p->voice;
    if (glideStep(&s->second)) {
        s->newVolume = 1;
    }
    if (!s->newNote) {
        if (s->length > 0 && --s->length == 0) {
            voiceLetGo(v);
        }
        if (glideStep(&s->cents)) {
            voicePitch(v, centsNow(s));
        }
        if (s->newPlace) {
            v->pan = s->pan;
            v->reverb = s->reverb;
            v->oweAim = pm64EnvelopeOn(&v->envelope) != 0; /* (told again even if it is the same) */
        }
    }
    if (s->newVolume) {
        voiceLoud(v, loudnessNow(s));
    }
}

/* ---- the clock ---- */

static void placeTick(Pm64Fx* fx, Place* p) {
    Script* const s = &p->script;
    if (s->kind == IDLE) {
        return;
    }
    s->newNote = s->newVolume = s->newPlace = 0;
    if (--s->wait <= 0 && waitOver(p)) {
        if (s->kind == SEQUENCE) {
            readSequence(fx, p);
        } else if (s->at == s->begin) {
            playSingle(fx, p);
        } else {
            s->kind = IDLE; /* (its note is over) */
        }
    }
    if (s->kind == SEQUENCE) {
        moveSequence(p);
    }
}

void pm64FxFrame(Pm64Fx* fx, Pm64Heard* heard) {
    int i;
    for (i = 0; i < PM64_FX_PLACES; i++) {
        voiceBeginFrame(&fx->place[i].voice, &fx->files, &heard[i]);
    }
    fx->clock -= CLOCK_STEP;
    if (fx->clock <= 0) {
        fx->clock += TICK;
        fx->ticks++;
        fx->dice = (fx->dice & 0xFFFF) + (fx->ticks & 0xFFFF);
        for (i = 0; i < PM64_FX_PLACES; i++) {
            placeTick(fx, &fx->place[i]);
        }
    }
    for (i = 0; i < PM64_FX_PLACES; i++) {
        voiceEndFrame(&fx->place[i].voice, &heard[i]);
    }
}

/* ---- from outside ---- */

Pm64Fx* pm64FxOpen(const Pm64FxFiles* files, uint32_t tick) {
    Pm64Fx* const fx = (Pm64Fx*)calloc(1, sizeof(*fx));
    if (fx != NULL) {
        fx->files = *files;
        fx->clock = TICK;
        fx->ticks = tick;
    }
    return fx;
}

void pm64FxClose(Pm64Fx* fx) {
    free(fx);
}

void pm64FxSampleOver(Pm64Fx* fx, int place) {
    Voice* const v = &fx->place[place].voice;
    /* (a note given in this very frame starts all the same) */
    pm64EnvelopeDrop(&v->envelope);
    v->oweStop = v->oweAim = 0;
}

void pm64FxStart(Pm64Fx* fx, int place, uint32_t script) {
    Place* const p = &fx->place[place];
    Script* const s = &p->script;
    voiceDrop(&p->voice);
    memset(s, 0, sizeof(*s));
    if (script >= fx->files.effectsSize) {
        return;
    }
    s->kind = (byteAt(&fx->files, script) & 3) == 1 ? SEQUENCE : SINGLE;
    s->begin = s->at = script;
    if (s->kind == SEQUENCE) {
        s->at++;
    }
    s->back = s->at;
    s->wait = 1; /* it is looked at in the next tick */
    s->volume = LOUDEST;
    s->second.now = 0x7FFFFFFF;
    s->pan = 64;
}

void pm64FxLetGo(Pm64Fx* fx, int place) {
    fx->place[place].script.kind = IDLE;
    voiceLetGo(&fx->place[place].voice);
}

void pm64FxCut(Pm64Fx* fx, int place) {
    fx->place[place].script.kind = IDLE;
    voiceDrop(&fx->place[place].voice);
}

int pm64FxDoing(const Pm64Fx* fx, int place) {
    const Place* const p = &fx->place[place];
    int doing = p->script.kind != IDLE ? PM64_FX_SCRIPT : 0;
    if (voiceThere(&p->voice)) {
        doing |= PM64_FX_VOICE;
        if (!p->voice.next.given && pm64EnvelopeReleasing(&p->voice.envelope)) {
            doing |= PM64_FX_RELEASING;
        }
    }
    return doing;
}
