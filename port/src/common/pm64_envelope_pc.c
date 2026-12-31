/* Paper Mario 64's envelopes: a note's loudness over time, as straight lines between the points of two small scripts
 * (one from the key's stroke on, one from its release on). The mixer draws the slopes; it is told a line's end and
 * length once, when the line begins, and again only when the note's loudness changes on the way. */
#include "port/pm64_envelope.h"
#include <string.h>

enum { SILENT, ATTACK, HELD, RELEASE };
enum { WHOLE = 128, MAX_PAIRS = 64, RELATIVE = 0x80 };
enum { OP_SCALE_BY = 0xFD, OP_SCALE = 0xFE, OP_REPEAT = 0xFC, OP_AGAIN = 0xFB, OP_END = 0xFF };

/* the times by number: milliseconds, then a few in audio frames; all later numbers mean no time at all */
static const uint16_t kMilliseconds[80] = {
    60000, 55000, 50000, 45000, 40000, 35000, 30000, 27500, 25000, 22500, 20000, 19000, 18000, 17000, 16000, 15000,
    14000, 13000, 12000, 11000, 10000, 9000,  8000,  7000,  6000,  5000,  4500,  4000,  3500,  3000,  2750,  2500,
    2250,  2000,  1900,  1800,  1700,  1600,  1500,  1400,  1300,  1200,  1100,  1000,  950,   900,   850,   800,
    750,   700,   650,   600,   550,   500,   450,   400,   375,   350,   325,   300,   290,   280,   270,   260,
    250,   240,   230,   220,   210,   200,   190,   180,   170,   160,   150,   140,   130,   120,   110,   100};
static const uint8_t kFrames[14] = {16, 14, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1};

/* for samples without scripts of their own */
static const uint8_t kStandardAttack[4] = {61, 127, OP_END, 0};
static const uint8_t kStandardRelease[4] = {52, 0, OP_END, 0};

static int32_t timeOf(int number) {
    if (number < 80) {
        return (int32_t)kMilliseconds[number] * 1000;
    }
    return number < 94 ? (int32_t)kFrames[number - 80] * PM64_FRAME_US : 0;
}

static void scriptOpen(Pm64Script* s, const uint8_t* at, const uint8_t* limit) {
    s->at = at;
    s->limit = limit;
    s->repeatFrom = NULL;
    s->roundsLeft = 0;
}

static int scriptPair(Pm64Script* s, int pair[2]) {
    if (s->at == NULL || s->limit == NULL || s->at >= s->limit || s->limit - s->at < 2) {
        return 0;
    }
    pair[0] = s->at[0];
    pair[1] = s->at[1];
    s->at += 2;
    return 1;
}

static int within(int v, int low, int high) {
    return v < low ? low : v > high ? high : v;
}

/* Reads on to the next point; 0: the script is over. */
static int nextPoint(Pm64Envelope* e, int pair[2]) {
    Pm64Script* const s = &e->script;
    int n;
    for (n = 0; n < MAX_PAIRS && scriptPair(s, pair); n++) {
        if (pair[0] < 0x80) {
            return 1;
        }
        switch (pair[0]) {
        case OP_END:
            return 0;
        case OP_SCALE:
            e->scale = within(pair[1], 0, WHOLE);
            break;
        case OP_SCALE_BY:
            e->scale = within(e->scale + (pair[1] < 0x80 ? pair[1] : pair[1] - 0x100), 0, WHOLE);
            break;
        case OP_REPEAT:
            s->repeatFrom = s->at;
            s->roundsLeft = pair[1] == 0 ? -1 : pair[1];
            break;
        case OP_AGAIN:
            if (s->repeatFrom != NULL) {
                if (s->roundsLeft > 0) {
                    s->roundsLeft--;
                }
                if (s->roundsLeft != 0) {
                    s->at = s->repeatFrom;
                } else {
                    s->repeatFrom = NULL;
                }
            }
            break;
        default:
            break;
        }
    }
    return 0;
}

static int levelAt(const Pm64Envelope* e, int point) {
    const int64_t whole = (int64_t)point * e->loud * e->base / (WHOLE * WHOLE);
    const int64_t level = whole * e->scale / WHOLE;
    return level < 0 ? 0 : level > 32767 ? 32767 : (int)level;
}

static int glideFor(int32_t time) {
    return (int)(time / PM64_FRAME_US) * PM64_FRAME;
}

static void tell(Pm64Envelope* e, int point, int ramp) {
    e->level = levelAt(e, point);
    e->ramp = ramp;
}

/* where on the line the note is, by the time that is left of it (a release's first line has another line's slope and
 * can lead out of 0..127; that is heard in one song, so only the level is kept in its range) */
static int pointNow(const Pm64Envelope* e) {
    return e->from + (int)(e->slope * (float)(e->time - e->left));
}

/* the slope is the caller's: a release's first line keeps the old one */
static void setLine(Pm64Envelope* e, int from, int to, int32_t time) {
    e->from = from;
    e->to = to;
    e->time = e->left = time;
}

static void setSlope(Pm64Envelope* e) {
    e->slope = e->time > 0 ? (float)(e->to - e->from) / (float)e->time : 0.0f;
}

static void hold(Pm64Envelope* e) {
    e->stage = HELD;
    e->from = e->to;
    e->time = e->left = 0;
    e->slope = 0.0f;
    e->ramp = PM64_FRAME;
}

/* The loudness changed on the way: first to where the line will be in a frame, and from there on along it again. */
static void retell(Pm64Envelope* e) {
    if (e->left > PM64_FRAME_US) {
        e->left -= PM64_FRAME_US;
        tell(e, pointNow(e), PM64_FRAME);
        e->rejoin = 1;
    } else {
        tell(e, e->to, PM64_FRAME);
    }
    e->loudIsNew = 0;
}

static void beginRelease(Pm64Envelope* e) {
    int pair[2] = {OP_END, 0};
    const int stand = within(e->left > PM64_FRAME_US ? pointNow(e) : e->to, 0, 127);
    e->stage = RELEASE;
    e->keyIsUp = 0;
    scriptOpen(&e->script, e->release, e->releaseLimit);
    (void)scriptPair(&e->script, pair); /* (always a point) */
    if (pair[1] & RELATIVE) {
        e->base = stand;
    }
    /* The slope stays the interrupted line's, 0 after a hold: a fault of the N64's own, heard when a volume fade
     * meets a release. */
    setLine(e, stand, pair[1] & 0x7F, timeOf(pair[0]));
}

void pm64EnvelopeBeginWith(Pm64Envelope* e, const Pm64Shape* shape, const uint8_t* attack, const uint8_t* attackLimit, int loud) {
    int pair[2];
    memset(e, 0, sizeof(*e));
    e->stage = ATTACK;
    e->base = e->scale = WHOLE;
    e->loud = within(loud, 0, 32767);
    if (attack != NULL) {
        scriptOpen(&e->script, attack, attackLimit);
    } else {
        scriptOpen(&e->script, kStandardAttack, kStandardAttack + sizeof(kStandardAttack));
    }
    if (shape != NULL && shape->release != NULL) {
        e->release = shape->release;
        e->releaseLimit = shape->limit;
    } else {
        e->release = kStandardRelease;
        e->releaseLimit = kStandardRelease + sizeof(kStandardRelease);
    }
    if (nextPoint(e, pair)) {
        setLine(e, 0, pair[1] & 0x7F, timeOf(pair[0]));
        setSlope(e);
        tell(e, e->to, glideFor(e->time));
    } else {
        hold(e); /* (an attack without a point: silence) */
    }
}

void pm64EnvelopeBegin(Pm64Envelope* e, const Pm64Shape* shape, int loud) {
    pm64EnvelopeBeginWith(e, shape, shape != NULL ? shape->attack : NULL, shape != NULL ? shape->limit : NULL, loud);
}

void pm64EnvelopeLoud(Pm64Envelope* e, int loud) {
    if (e->stage != SILENT) {
        e->loud = within(loud, 0, 32767);
        e->loudIsNew = 1;
    }
}

void pm64EnvelopeLetGo(Pm64Envelope* e) {
    if (e->stage != SILENT) {
        e->keyIsUp = 1;
    }
}

void pm64EnvelopeDrop(Pm64Envelope* e) {
    memset(e, 0, sizeof(*e));
}

int pm64EnvelopeFrame(Pm64Envelope* e) {
    int pair[2];
    if (e->stage == SILENT) {
        return PM64_ENV_SAME;
    }
    if (e->rejoin) { /* (its time was taken a frame ago; whatever came in meanwhile waits for the next one) */
        e->rejoin = 0;
        tell(e, e->to, glideFor(e->left));
        return PM64_ENV_AIM;
    }
    if (e->keyIsUp) {
        beginRelease(e);
    } else {
        if (e->stage != HELD) {
            e->left -= PM64_FRAME_US;
        }
        if (e->stage == HELD || e->left > 0) {
            if (!e->loudIsNew) {
                return PM64_ENV_SAME;
            }
            retell(e);
            return PM64_ENV_AIM;
        }
        if (nextPoint(e, pair)) {
            setLine(e, e->to, pair[1] & 0x7F, timeOf(pair[0]));
            setSlope(e);
        } else if (e->stage == RELEASE) {
            pm64EnvelopeDrop(e);
            return PM64_ENV_OVER;
        } else {
            hold(e); /* (a new loudness waits for the next frame) */
            return PM64_ENV_SAME;
        }
    }
    if (e->loudIsNew) {
        retell(e);
    } else {
        tell(e, e->to, glideFor(e->time));
    }
    return PM64_ENV_AIM;
}

int pm64EnvelopeLevel(const Pm64Envelope* e) {
    return e->level;
}

int pm64EnvelopeRamp(const Pm64Envelope* e) {
    return e->ramp;
}

int pm64EnvelopeOn(const Pm64Envelope* e) {
    return e->stage != SILENT;
}

int pm64EnvelopeReleasing(const Pm64Envelope* e) {
    return e->stage == RELEASE;
}
