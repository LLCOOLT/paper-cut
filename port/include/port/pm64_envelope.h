#ifndef PORT_PM64_ENVELOPE_H
#define PORT_PM64_ENVELOPE_H

/* How loud a voice of Paper Mario 64's songs and sound effects is over time (both players use it). */

#include "port/pm64_player.h"

#ifdef __cplusplus
extern "C" {
#endif

/* A place in a script: where to read on, and the part being repeated (repeatFrom NULL: none). */
typedef struct Pm64Script {
    const uint8_t* at;
    const uint8_t* limit;
    const uint8_t* repeatFrom;
    int roundsLeft; /* -1: for ever */
} Pm64Script;

/* All zero: a voice without a note. The fields are the envelope's own; use the calls. */
typedef struct Pm64Envelope {
    int stage;            /* silent, attack, held, release */
    Pm64Script script;    /* what is being read: the attack, later the release */
    const uint8_t* release;
    const uint8_t* releaseLimit;
    int from, to;         /* the line's two points, 0..127 */
    int32_t time, left;   /* its length and what is left of it, in microseconds */
    float slope;          /* points a microsecond */
    int base, scale;      /* 128: whole */
    int loud;             /* 0..32767 */
    int level, ramp;      /* what the mixer was told last */
    uint8_t loudIsNew, keyIsUp; /* asked for since the last frame that could act on it */
    uint8_t rejoin;       /* the last frame gave a point within the line: the line's end is to be given again */
} Pm64Envelope;

enum { PM64_ENV_SAME, PM64_ENV_AIM, PM64_ENV_OVER };

/* A note begins: shape's scripts (the standard ones where NULL), loud 0..32767. level and ramp are ready after it. */
void pm64EnvelopeBegin(Pm64Envelope* e, const Pm64Shape* shape, int loud);
/* The same with another attack in place of shape's; it has a limit of its own. */
void pm64EnvelopeBeginWith(Pm64Envelope* e, const Pm64Shape* shape, const uint8_t* attack, const uint8_t* attackLimit, int loud);
/* The note's loudness changed; the key was let go; it is dropped at once. Before begin and after the end: no effect. */
void pm64EnvelopeLoud(Pm64Envelope* e, int loud);
void pm64EnvelopeLetGo(Pm64Envelope* e);
void pm64EnvelopeDrop(Pm64Envelope* e);
/* One audio frame on: nothing new, a new level and ramp, or the end of the release. */
int pm64EnvelopeFrame(Pm64Envelope* e);
int pm64EnvelopeLevel(const Pm64Envelope* e); /* 0..32767 */
int pm64EnvelopeRamp(const Pm64Envelope* e);  /* samples */
int pm64EnvelopeOn(const Pm64Envelope* e);        /* begun and not at its end */
int pm64EnvelopeReleasing(const Pm64Envelope* e);

#ifdef __cplusplus
}
#endif

#endif
