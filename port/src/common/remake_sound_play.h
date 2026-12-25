/* The remake's sound engine, the part with no sound in it: which waves a sound of the remake's plays, when and how loud
   (its rows in the player's own voice tables: varied, layered and one after another), how many may play at once, and
   which sounds turn which others down. remake_sound_play_pc.c; pure (tests/port/remake_sound_play_test.c builds it with
   tables of its own). remake_sfx_pc.c plays what comes out. Nothing of the remake's ships: the rows are read on the
   player's device (remake_sound_tables_pc.c) and kept in the user folder. */
#ifndef PORT_REMAKE_SOUND_PLAY_H
#define PORT_REMAKE_SOUND_PLAY_H

#include <stddef.h>
#include <stdint.h>

/* ---- The rows ---- */

#define RSP_UNSET (-10000.f) /* (a field its row leaves to the row its sound names) */

enum {
    RSF_VOLUME, RSF_FIELD, RSF_BATTLE, /* (one of the last two at a time: a further factor) */
    RSF_SCALE, RSF_RVOL_LO, RSF_RVOL_HI,
    RSF_PITCH, RSF_RPITCH_LO, RSF_RPITCH_HI, /* octaves */
    RSF_PAN, RSF_RPAN_LO, RSF_RPAN_HI,
    RSF_DELAY, RSF_RDELAY_LO, RSF_RDELAY_HI, /* ms */
    RSF_SWVOL, RSF_SWPITCH = RSF_SWVOL + 4,  /* four each: low, high, shortest and longest time (ms) */
    RSF_LOWPASS = RSF_SWPITCH + 4, RSF_FILTER, RSF_FILTER_AMOUNT,
    RSF_SEND_A, RSF_SEND_B,
    RSF_START, RSF_RSTART, RSF_LONGEST, /* ms */
    RSF_ATTACK, RSF_HOLD, RSF_DECAY, RSF_SUSTAIN, RSF_RELEASE,
    RSF_LOOKUP, /* (1 its sound names another row, 0 it is a wave) */
    RSF_REPEAT, RSF_SILENT, RSF_LOOP,
    RSF_LIMIT, RSF_PRIORITY, RSF_KEEP_OLDEST, RSF_SOFT_END,
    RSF_THIN_MS, RSF_THIN_RANGE, RSF_THIN_VOLUME, RSF_THIN_LOWPASS,
    RSF_ENV_OPTION, /* (option 12: takes part in the environment silences) */
    RSF_COUNT
};

/* a sequence's kinds (0: a plain voice) */
enum { RSP_VOICE = 0, RSP_RANDOM = 1, RSP_SHUFFLE = 2, RSP_CYCLE = 3, RSP_PARALLEL = 4, RSP_AFTER = 6 };

/* making the tables: a voice row or a sequence (its own row), then its members; name and sound are the row's, group and
   triggers their names ("" none). settle sorts them and joins the names; 1 when there are rows */
void rspClear(void);
void rspAddTop(int type, const char* name, const char* sound, const char* group, const char* triggers,
               const float f[RSF_COUNT]);
void rspAddMember(const char* sound, const char* group, const char* triggers, const float f[RSF_COUNT]);
void rspAddGroup(const char* name, const char* parent, int limit, float volume, float muffle, const char* sets[4]);
/* a trigger: release 1 fires as the sound lets go; ms its own time (0: until the sound ends) */
void rspAddTrigger(const char* name, int release, float ms, const char* action);
void rspAddTriggerSet(const char* name, const char* const* triggers, int n);
/* an action's volume and low-pass, each a value and a time (setX 0: leaves it) */
void rspAddAction(const char* name, int setVolume, float volume, float volumeMs, int setLow, float low, float lowMs);
void rspAddActionSet(const char* name, const char* const* actions, int n);
int rspSettle(void);
int rspReady(void);
int rspTopCount(void);

/* the zones that change a room's music as Mario walks (their reader: rspZoneSet; remake units) */
#define RSP_PLACES 32
typedef struct RspPlace {
    int shape; /* 3 a line, 4 a box, 5 a circle (1 everywhere) */
    float a[3], b[3];
} RspPlace;
typedef struct RspZone {
    int kind;           /* 1 a placed voice, 6 a mark, 12 a circle, 13 a trigger */
    float fade;         /* ms; a circle's inner radius */
    float level;
    unsigned mask[2];
    unsigned name;      /* (rspZoneName) */
    int places, firstPlace;
} RspZone;
void rspAddZoneSet(const char* set);
void rspAddZone(const char* name, int kind, float fade, float level, unsigned mask0, unsigned mask1,
                const RspPlace* places, int n);
/* a room's or a story's set by its name ("gon_04", "gon_05_1"): its zones and how many (0 none) */
const RspZone* rspZoneSet(const char* set, int* count);
const RspPlace* rspZonePlaces(const RspZone* z);
const char* rspZoneName(const RspZone* z);

/* the tables as one file beside the text cache: 1 done */
int rspWrite(const char* path, const char* key);
int rspRead(const char* path, const char* key);

/* ---- What a sound plays ---- */

#define RSP_LAYERS 12
#define RSP_PATH 4

#define RSP_ENVELOPES 3
typedef struct RspEnvelope {
    float attack, hold, decay, sustain; /* ms, ms, ms, a level */
    float age;                          /* ms it has run when the layer starts */
} RspEnvelope;

typedef struct RspLayer {
    const char* wave;  /* the archive's name for it */
    float delay;       /* ms */
    float volume;      /* its rows' volumes and output scales and the random part, all multiplied */
    float mode[2];     /* a further factor: in the field, in a battle */
    float pitch;       /* octaves, its rows' own */
    float pitchRandom; /* octaves, drawn */
    float pan;         /* -1..1 */
    float muffle, highPass, bandPass;
    float sendA, sendB; /* -1: no row says */
    float start, longest; /* ms (0 none) */
    int envelopes;
    RspEnvelope envelope[RSP_ENVELOPES]; /* (multiplied: its own and its sequences') */
    float release; /* ms: a stop's fade when the caller's is shorter */
    float swingVolume[4], swingPitch[4];
    int loop;     /* 1 its row says so (else its wave's own) */
    int repeat;   /* starts again as long as another layer plays */
    int stage;    /* (one after another: this one waits for the stage before) */
    int option;   /* option 12 */
    int group;    /* -1 none */
    int priority;
    int path[RSP_PATH]; /* the rows it came through, the sound asked for first; -1 past the end */
    int id;             /* (the caller's own mark) */
} RspLayer;

typedef struct RspPlay {
    int top;
    int layers;
    RspLayer layer[RSP_LAYERS];
    int triggers[RSP_LAYERS]; /* the trigger sets its rows name */
    int triggerCount;
    int dropped; /* (layers past RSP_LAYERS, the quietest left out) */
    int deep;    /* (a name inside itself, or too deep: its wave) */
} RspPlay;

/* the row (a voice or a sequence) of this name, -1 none; its name, its kind */
int rspFind(const char* name);
const char* rspName(int top);
int rspType(int top);
/* the random, shuffle or cycle sequence name (X_2, X2) is a member of by its own name (X), -1 none */
int rspVariedOf(const char* name);
/* a play of it: draws and moves its varied sequences on. reference 1: nothing drawn or moved (every range at its
   middle, every varied sequence its first member): what its loudness is measured by. layers 0: nothing to hear */
void rspPlay(int top, int reference, RspPlay* out);
/* every layer any play of it can have, with no draws (what to load) */
void rspEach(int top, void (*fn)(const RspLayer* l, void* user), void* user);
/* (tests) the draws' seed */
void rspSeed(unsigned seed);

/* ---- How many at once ---- */

/* one voice sounding (or still in its delay): the caller's own list, used 0 a free one */
typedef struct RspLive {
    int used;     /* 1; 2 on its way out (counts for nothing) */
    unsigned play;
    float start;  /* ms */
    int group, priority;
    int path[RSP_PATH];
} RspLive;

enum { RSP_OK = 0, RSP_TOO_SOON = 1, RSP_ROW_FULL = 2, RSP_GROUP_FULL = 3 };

/* may play p (its number play) start at now (ms)? Layers that may not are taken out of p; the voices that must make
   room are marked in stop (1 at once, 2 through their own release; the caller's list order). *volume and *muffle: a
   play close on the last one's heels is turned down. The answer: RSP_OK, or why nothing of it plays */
int rspAdmit(RspPlay* p, unsigned play, float now, RspLive* live, int n, unsigned char* stop, float* volume,
             float* muffle);
/* 1 when some row or group of p has a limit of its own (else the caller's cap holds) */
int rspLimited(const RspPlay* p);

/* ---- Sounds that turn others down ---- */

void rspEventStart(const RspPlay* p, unsigned play);
void rspEventEnd(unsigned play);
void rspEventStep(float ms);
void rspEventReset(void);
int rspGroupCount(void);
const char* rspGroupName(int group);
/* a group's volume and low-pass amount now, its parents' in it (group -1: 1 and 0) */
float rspGroupVolume(int group);
float rspGroupMuffle(int group);

#endif
