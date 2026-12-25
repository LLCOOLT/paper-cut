/* net_carry_test: a game says where its player is only when the others, carrying them on, would have them wrong. Here both
 * ends run together, the game's own code taken out of it by net_carry_check.py: the sending end (playerOutTo for each of
 * three others by their own line, or one word for all; coopOwnSend for a guest's own character) and the receiving end
 * (placeSpan, ownAt, port/net_smooth.h). A walk, a line's luck and both games' hitches are the same for every rule held
 * against another. How far a player is drawn from where they were at the moment drawn, how late that moment is, how often
 * they are put right by more than six units:
 *
 *   old    both ends by the last two places (0.7.0)
 *   apart  the sending end by the last two, the receiving one by the first 40 ms back: two rules, what this must catch
 *   cured  portNetCarryFrom at both ends
 *
 * No line and walk may be worse cured than by either: not later, no more hops, no further off. Two rules draw everyone
 * later, and who is drawn later is on their way more often, whatever the rule: against that one the cured is also played
 * just as late ("as late"), and it is that which must be as good.
 *
 * Then where movements end (ends()): a player who runs against a wall or whose lift stops keeps their pose, so nothing but
 * their place says that they stand. Straight from their game or passed on by the host (gotPlace, passPlace), with the very
 * packets lost that said it, nobody may be drawn running on. */
#include "port/net_smooth.h"
#include "port/online_line.h"
#include "port/online_switch.h"
#include "port/online_wire.h"
#include "port/player_menu.h"
#include "port/statesync.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "net_carry_real.inc"

#define FRAME (1000.0 / 60.0)
#define AHEAD 5000.0 /* the others' clocks are this far ahead */
#define OTHERS 3
#define SEEDS 4
#define MOST_FRAMES 20000

typedef struct Line {
    const char* name;
    int relay; /* 0 direct; else a batch goes every so many frames */
    int room;  /* a direct one: a place each frame */
    double way, jitter, loss, stall; /* ms, ms, of 1; 2 s lost (or held) every so many seconds */
} Line;
static const Line kRelay = {"relay, good", 3, 0, 30, 4, 0, 0}, kRelaySlow = {"relay, good, a batch each 100 ms", 6, 0, 30, 4, 0, 0},
                  kRelayFar = {"relay, far", 3, 0, 75, 20, 0.05, 0}, kRelayStall = {"relay, stalling", 3, 0, 75, 20, 0.05, 30},
                  kDirect = {"direct, good", 0, 1, 30, 4, 0, 0}, kDirectFull = {"direct, good, no room", 0, 0, 30, 4, 0, 0},
                  kDirectFar = {"direct, far", 0, 1, 75, 20, 0.05, 0}, kDirectFarFull = {"direct, far, no room", 0, 0, 75, 20, 0.05, 0},
                  kDirectStall = {"direct, stalling", 0, 1, 75, 20, 0.05, 30},
                  kDirectSlow = {"direct, filling up", 0, 0, 60, 10, 0, 0}; /* (a player's newest places 80 ms apart) */
typedef struct Room {
    const char* name;
    int own;  /* a guest's own character, to the host alone */
    int pace; /* each their own pace (PORT_ONL_PACE), else one word for all */
    double hitches; /* a minute, on each device */
    int slow; /* the sending game runs at half the frames, two steps each */
    const Line* to[OTHERS];
    int behind; /* the first is the host, who passes the places on to the two others; places go alone where there is room */
} Room;
static const Room kRooms[] = {
    {"four players", 0, 1, 0, 0, {&kRelay, &kRelayFar, &kDirect}, 0},
    {"four players, one stalling", 0, 1, 0, 0, {&kRelayStall, &kDirectFar, &kDirectStall}, 0},
    {"four players, slow and full lines", 0, 1, 0, 0, {&kRelaySlow, &kDirectFull, &kDirectFarFull}, 0},
    {"four players, one word for all", 0, 0, 0, 0, {&kRelay, &kDirect, &kDirectFar}, 0},
    {"four players, hitches", 0, 1, 6, 0, {&kRelay, &kRelayFar, &kDirect}, 0},
    {"three players, hitches, direct", 0, 1, 6, 0, {&kDirectFar, &kDirectFull, NULL}, 0},
    {"three players, a slow device", 0, 1, 0, 1, {&kRelay, &kDirect, NULL}, 0},
    {"a guest's own character", 1, 0, 0, 0, {&kRelay, NULL, NULL}, 0},
    {"a guest's own character", 1, 0, 6, 0, {&kRelayFar, NULL, NULL}, 0},
    {"a guest's own character", 1, 0, 0, 0, {&kRelayStall, NULL, NULL}, 0},
    {"a guest's own character", 1, 0, 0, 0, {&kDirect, NULL, NULL}, 0},
    {"a guest's own character", 1, 0, 6, 0, {&kDirectFar, NULL, NULL}, 0},
    {"behind the host, who has room", 0, 1, 0, 0, {&kDirect, &kRelay, &kDirectFar}, 1},
    {"behind the host, by the relay", 0, 1, 0, 0, {&kRelay, &kDirectFar, &kDirectFarFull}, 1},
    {"behind the host, far lines", 0, 1, 0, 0, {&kDirectFar, &kRelayFar, &kDirectFull}, 1},
};
enum { TURNS, TO_AND_FRO, CIRCLE, JUMPS, STOPS, FAST, WALKS };
static const char* const kWalks[WALKS] = {"sharp turns", "to and fro", "a circle", "jumps", "stop and go", "fast, all of it"};

typedef struct Step {
    uint32_t ms;
    float x, y, z, dir;
    int look; /* 0 stands, 1 walks, 2 in the air */
    float px, pdir; /* (ends(): the partner's) */
} Step;
static int sPlain; /* counts(): no partner comes and goes */
static int sEnds; /* ends() plays: the pose stays, the partner is beside them */
typedef struct Seen {
    double mean, hops, sent, late; /* late: ms, the mean */
    float far;     /* 99 of 100 are nearer their way than this */
    int half, most; /* ms late: half of the frames, 95 of 100 */
} Seen;

/* ---- the rules ---- */

enum { OLD, APART, CURED, AS_LATE, RULES };
static int sBy, sLater;
int portNetCarryFromBy(const uint32_t* ms, int n) {
    int i;
#undef portNetCarryFrom
#undef portNetCarryTo
#undef portNetSmoothNow
    if (sBy == CURED) {
        return portNetCarryFrom(ms, n);
    }
    if (sBy == OLD) {
        return n > 1;
    }
    for (i = 1; i < n; i++) {
        if (ms[0] - ms[i] >= 40u) {
            return i;
        }
    }
    return n > 1 && ms[0] - ms[n - 1] >= 15u ? n - 1 : 0;
}

int portNetCarryToBy(uint32_t from, uint32_t newest, long long at, int most, float* t) {
    const long long span = (long long)newest - (long long)from, past = at - (long long)newest;
    if (sBy == CURED) {
        return portNetCarryTo(from, newest, at, most, t);
    }
    if (span <= 0 || span > 60000 || past <= 0) {
        return 0;
    }
    *t = (float)(span + (past > most ? most : past)) / (float)span;
    return 1;
}
static int32_t nowBy(const PortNetSmooth* s) {
    return portNetSmoothNow(s) + sLater;
}

/* ---- the rest of the game ---- */

static unsigned long long sNow;
static const Room* sRoom;
typedef struct Out {
    union {
        PlayerMsg p;
        OwnMsg o;
        uint8_t place[PLACE_MOST];
    } m;
    int type;
    size_t n;
    double due;
} Out;
#define WAY 512
static Out sWait[OTHERS][64], sWay[OTHERS][WAY];
static int sWaits[OTHERS], sWays[OTHERS];
static long sSent[OTHERS], sBatches[OTHERS]; /* messages; packets, or the relay's messages */
/* the packets lost on a line: of those from frame sLoseAt on, by bit */
static unsigned sLoseAt, sLoseN;
static int sLoseOn = -1, sLoseWhich;
#define DIES (-1) /* sLoseWhich: the direct line dies there: DIES_FRAMES of silence, then the relay carries it */
#define DIES_FRAMES 60u
/* a silence on a line (gaps()) */
enum { NO_GAP, SILENT, SHAKY, DEAD, STALLED, GAPS };
static const char* const kGaps[GAPS] = {"", "nothing comes", "the relay takes over", "the relay dead too", "the stream stands"};
#define SHAKY_MS 600.0     /* online_ice_pc.c: nothing direct so long: both ways */
#define GIVEN_UP_MS 2000.0 /* ... the relay alone */
static int sGapOn = -1, sGapMode;
static double sGap0, sGap1, sAt; /* sAt: the moment something is sent */
static int sAlone; /* places go alone on every line with room */
enum { AS_IT_IS, BOTH, RELAY_ONLY, HELD_UP };
static int wayNow(int i) {
    if (i != sGapOn || i < 0 || sAt < sGap0) {
        return AS_IT_IS;
    }
    if (sGapMode == STALLED) { /* (over once the other side has said that it moves) */
        return sAt < sGap1 + 60.0 ? HELD_UP : AS_IT_IS;
    }
    if (sGapMode == SILENT || sAt < sGap0 + SHAKY_MS || (sAt >= sGap1 + 30.0 && sGap1 < sGap0 + GIVEN_UP_MS)) {
        return AS_IT_IS;
    }
    return sAt < sGap0 + GIVEN_UP_MS ? BOTH : sAt < sGap1 + 1000.0 ? RELAY_ONLY : AS_IT_IS;
}
static Peer sPeer[OTHERS];
static Out sRel[OTHERS][64]; /* into the relay's stream beside the direct line */
static int sRels[OTHERS];

unsigned long long ssNetMs(void) {
    return sNow;
}
int ssNetRoom(void) {
    return 1;
}
static const Line* lineTo(int to) {
    to = to == 1 && sRoom->own ? 2 : to; /* (a guest's own character: to the host) */
    if (to - 2 == sLoseOn && sLoseWhich == DIES && G.frame >= sLoseAt + DIES_FRAMES && G.frame < sLoseAt + 2u * DIES_FRAMES) {
        return &kRelay;
    }
    if (to >= 2 && to < 2 + OTHERS && wayNow(to - 2) == RELAY_ONLY) {
        return &kRelay;
    }
    return to >= 2 && to < 2 + OTHERS ? sRoom->to[to - 2] : NULL;
}
int ssNetOnlyDirect(int to) {
    return lineTo(to) != NULL && lineTo(to)->relay == 0 && wayNow(to == 1 ? 0 : to - 2) != BOTH;
}
int ssNetAllDirect(void) {
    int i;
    for (i = 0; i < OTHERS; i++) {
        if (sRoom->to[i] != NULL && !ssNetOnlyDirect(i + 2)) {
            return sRoom->behind && ssNetOnlyDirect(2); /* (a guest has the host's line alone) */
        }
    }
    return sRoom->own || sRoom->pace; /* (one word for all: a fourth by the relay) */
}
int ssNetDirectRoomyTo(int to) {
    const Line* l = lineTo(to == 0 ? 2 : to);
    if (to == 0 && !sRoom->own && !sRoom->pace) {
        return 0; /* (a relay among them) */
    }
    return l != NULL && l->relay == 0 && l->room && (sRoom->behind || sAlone) && wayNow(to < 2 ? 0 : to - 2) != BOTH;
}
int portStateSyncCoopHost(void) {
    return 1;
}
int portStateSyncCoopGuest(void) {
    return 0;
}
static int anyoneHere(void) {
    return 1;
}
static int drPlaces(void) {
    return 1;
}
static int lightPlaces(void) {
    return 1;
}
int ssNetMe(void) {
    return sRoom->own ? 2 : 1;
}
static int sIsHost;
int ssNetIsHost(void) {
    return sIsHost;
}
int ssNetLinked(int p) {
    return lineTo(p) != NULL;
}
static int present(int p) { /* (passFrame: the guest whose places go on) */
    return p == 2;
}
static int ssNetWayOf(int to) {
    return lineTo(to) == NULL ? SS_WAY_NONE : lineTo(to)->relay ? SS_WAY_RELAY : SS_WAY_DIRECT;
}
static int portOnlBy(int part) {
    (void)part;
    return 1;
}
static void coopMarioWordCheck(int from, PlayerMsg* m) {
    (void)from, (void)m;
}
static void placeTrace(const PlayerMsg* m) {
    (void)m;
}
static void append(Out* to, int* count, int type, const void* m, size_t n) {
    if (*count == 64) {
        printf("the test's list is full (%s, way %d %d, gap %.0f at %.0f)\n", sRoom->name, sGapOn, sGapMode, sGap0, sAt);
        exit(3);
    }
    memset(&to[*count], 0, sizeof(Out));
    to[*count].type = type;
    to[*count].n = n;
    memcpy(&to[(*count)++].m, m, n);
}
static int linkOf(const Peer* P) {
    return (int)(P - sPeer);
}
static int iceUp(int link) { /* (a stream that stands is held as one beside a shaky direct line: one in 200 ms) */
    return wayNow(link) != RELAY_ONLY;
}
static int iceSlow(int link) {
    return sRoom->to[link] == &kDirectSlow;
}
/* a message as the link frames it, one the host passes on inside its own */
static size_t framed(uint8_t* b, int i, int type, const void* m, size_t n) {
    size_t at = 5;
    memset(b, 0, 5);
    b[4] = (uint8_t)type;
    if (sRoom->behind && i > 0) {
        b[4] = SS_MSG_FWD, b[5] = 2, b[6] = (uint8_t)type;
        at = 7;
    }
    memcpy(b + at, m, n);
    return at + n;
}
static int writeAll(Peer* P, const void* data, size_t len) {
    const uint8_t* b = (const uint8_t*)data;
    const int i = linkOf(P), fwd = b[4] == SS_MSG_FWD;
    const size_t at = fwd ? 7 : 5;
    if (iceSlow(i) && wayNow(i) == AS_IT_IS) {
        append(sWait[i], &sWaits[i], b[fwd ? 6 : 4], b + at, len - at);
        return 1;
    }
    append(sRel[i], &sRels[i], b[fwd ? 6 : 4], b + at, len - at);
    P->lag.letAt = ssNetMs();
    return 1;
}
static void put(int i, int type, const void* m, size_t n) {
    uint8_t b[sizeof(PlayerMsg) + 8];
    const int way = wayNow(i);
    const size_t len = framed(b, i, type, m, n);
    sSent[i]++;
    if (iceSlow(i) && lineSlows(&sPeer[i], b, len)) {
        return;
    }
    if (way == AS_IT_IS || way == BOTH) {
        append(sWait[i], &sWaits[i], type, m, n);
    }
    if (way != AS_IT_IS && (way == RELAY_ONLY || !lineWaits(&sPeer[i], b, len))) {
        (void)writeAll(&sPeer[i], b, len);
    }
}
static void playerSend(int to, const PlayerMsg* m, int now) {
    int i;
    (void)now;
    for (i = 0; i < OTHERS; i++) {
        if (sRoom->to[i] != NULL && (to == 0 || to == i + 2)) {
            put(i, SS_MSG_PLAYER, m, sizeof(*m));
        }
    }
}
void ssNetSendTo(int to, int type, const void* p, size_t n) {
    if (type == SS_MSG_PLACE && !sRoom->behind && !sAlone) {
        printf("a place alone where none goes\n");
        exit(3);
    }
    put(sRoom->own ? 0 : to - 2, type, p, n);
}
static void forward(int origin, unsigned to, int rel, int type, const uint8_t* p, size_t n, const char* map, int urgent) {
    int q;
    (void)origin, (void)rel, (void)map, (void)urgent;
    for (q = 3; q < 2 + OTHERS; q++) {
        if ((to >> q & 1) && lineTo(q) != NULL) {
            put(q - 2, type, p, n);
        }
    }
}

/* ---- the walk and the luck ---- */

static uint32_t sSeed;
static int sFirstSeed = 1;
static double rnd(void) {
    sSeed ^= sSeed << 13;
    sSeed ^= sSeed >> 17;
    sSeed ^= sSeed << 5;
    return sSeed / 4294967296.0;
}
/* a line's luck at a frame: whatever went before it */
static double luck(int seed, int lane, unsigned frame, int k) {
    uint32_t h = (uint32_t)seed * 2654435761u ^ (uint32_t)lane * 40503u ^ frame * 2246822519u ^ (uint32_t)k * 3266489917u;
    h = (h ^ h >> 15) * 2246822519u;
    h = (h ^ h >> 13) * 3266489917u;
    return (h ^ h >> 16) / 4294967296.0;
}

static int walk(Step* w, int kind, int seed, double long_, double hitches, int slow) {
    const float pace = kind == FAST ? 5.0f : 3.0f;
    const double step = slow ? 2.0 * FRAME : FRAME;
    double next, stood = 0.0, last = 0.0;
    float a = 0.0f, vx = 0.0f, vz = 0.0f, vy = 0.0f, x = 0.0f, y = 0.0f, z = 0.0f, side = 0.0f;
    int left = 0, up = 0, n = 0;
    sSeed = (uint32_t)(seed * 7919 + kind * 31 + 1);
    for (next = 100.0; next < long_ && n < MOST_FRAMES; next += step) {
        int k;
        double at = next + rnd() * 2.0; /* (no game's frames are quite even) */
        if (rnd() < hitches / 3600.0) {
            stood = next + 60.0 + rnd() * 90.0;
        }
        /* (it stood: then its frames one after another, 2 ms each, until it has caught up) */
        at = at < stood ? stood : at;
        at = at < last + 2.0 ? last + 2.0 : at;
        last = at;
        for (k = 0; k < (slow ? 2 : 1); k++) {
            if (left-- <= 0) {
                left = 20 + (int)(rnd() * 50.0);
                if (kind == TURNS || kind == FAST) {
                    a += (rnd() < 0.5 ? 1.0f : -1.0f) * (float)(0.5 + rnd() * 2.2);
                    vx = pace * cosf(a), vz = pace * sinf(a);
                    if (kind == FAST && rnd() < 0.15) {
                        vx = vz = 0.0f;
                    }
                } else if (kind == TO_AND_FRO) {
                    vx = vx > 0.0f ? -pace : pace;
                } else if (kind == JUMPS || (kind == STOPS && vx == 0.0f && vz == 0.0f)) {
                    a = (float)(rnd() * 6.2831853);
                    vx = pace * cosf(a), vz = pace * sinf(a);
                } else {
                    vx = vz = 0.0f;
                }
            }
            if (kind == CIRCLE) {
                a += pace / 60.0f;
                vx = pace * cosf(a), vz = pace * sinf(a);
            }
            if ((kind == JUMPS || kind == FAST) && !up && rnd() < 0.03) {
                up = 1, vy = 6.0f;
            }
            if (up) {
                y += vy;
                vy -= 0.35f;
                if (y <= 0.0f) {
                    y = 0.0f, up = 0;
                }
            }
            x += vx, z += vz;
        }
        side = vx > 0.5f ? 0.0f : vx < -0.5f ? 180.0f : side;
        w[n].ms = (uint32_t)at;
        w[n].x = x, w[n].y = y, w[n].z = z;
        w[n].dir = side;
        w[n++].look = up ? 2 : vx != 0.0f || vz != 0.0f;
    }
    return n;
}

/* ---- both ends ---- */

static const char* const kLook[3] = {"M_S_1", "M_W_1", "M_J_1"};
static void say(const Step* w, int f) {
    int i;
    sNow = w[f].ms;
    if (sRoom->own) {
        OwnMsg m;
        memset(&m, 0, sizeof(m));
        m.ms = w[f].ms;
        m.epoch = 1;
        m.seat = 2;
        m.owned = 1;
        m.x = w[f].x, m.y = w[f].y, m.z = w[f].z;
        m.dir = f > 0 && (w[f].x != w[f - 1].x || w[f].z != w[f - 1].z) /* (which way it walks) */
                          && !sEnds
                    ? atan2f(w[f].z - w[f - 1].z, w[f].x - w[f - 1].x) * 57.29578f
                    : sEnds ? w[f].dir : 0.0f;
        m.face = sEnds ? 0 : (int16_t)(OWN_FACE + (int)w[f].dir * 10);
        snprintf(m.anim, sizeof(m.anim), "%s", kLook[w[f].look]);
        ownOut(m);
        return;
    }
    {
        PlayerMsg m;
        const Step* q = &w[f > 12 ? f - 12 : 0]; /* (the partner, on their heels) */
        memset(&m, 0, sizeof(m));
        m.ms = w[f].ms;
        snprintf(m.map, sizeof(m.map), "gor_01");
        m.seq = 2;
        m.roomFrames = (uint32_t)f;
        m.x = w[f].x, m.y = w[f].y, m.z = w[f].z, m.dir = w[f].dir;
        snprintf(m.anim, sizeof(m.anim), "%s", kLook[w[f].look]);
        if (sPlain) {
        } else if (sEnds) {
            m.hasPartner = 1;
            m.px = w[f].px, m.pdir = w[f].pdir;
        } else if (sRoom->own == 0 && sRoom->slow == 0 && (f / 1200) % 2 == 1) { /* (twenty seconds with, twenty without) */
            m.hasPartner = 1;
            m.px = q->x - 20.0f, m.py = q->y, m.pz = q->z, m.pdir = q->dir;
            snprintf(m.panim, sizeof(m.panim), "%s", kLook[q->look]);
        }
#ifdef HAVE_STANDS
        placeStands(&m);
#endif
        if (!sRoom->pace) {
            playerOutTo(&sPO[0], 0, &m);
        }
        for (i = 0; i < OTHERS && sRoom->pace; i++) {
            if (sRoom->to[i] != NULL && (i == 0 || !sRoom->behind)) {
                playerOutTo(&sPO[i + 2], i + 2, &m);
            }
        }
    }
}

/* what a frame said, on its way: a batch by the relay, all in order; a packet by the direct line, there or not */
static void go(int i, int seed, double at, unsigned* lastBatch, double* lastDue) {
    const Line* l = lineTo(i + 2);
    const int stalls = l->stall > 0.0 && fmod(at, l->stall * 1000.0) > l->stall * 1000.0 - 2000.0;
    double due = at + l->way + luck(seed, i, G.frame, 0) * l->jitter;
    int k;
    if (sWaits[i] == 0 || (l->relay && G.frame - *lastBatch < (unsigned)l->relay)) {
        return;
    }
    if (l->relay && stalls) {
        if (sWaits[i] > 2) { /* (online_line.h: the last two wait) */
            memmove(&sWait[i][0], &sWait[i][sWaits[i] - 2], 2 * sizeof(Out));
            sWaits[i] = 2;
        }
        return;
    }
    sBatches[i]++;
    if (i == sLoseOn && sLoseWhich == DIES && G.frame >= sLoseAt && G.frame < sLoseAt + DIES_FRAMES) {
        sWaits[i] = 0;
        return;
    }
    if (i == sLoseOn && sLoseWhich != DIES && G.frame >= sLoseAt && sLoseN < 8 && (sLoseWhich >> sLoseN++ & 1)) {
        sWaits[i] = 0;
        return;
    }
    if (i == sGapOn && sGapMode != STALLED && at >= sGap0 && at < sGap1) {
        sWaits[i] = 0;
        return;
    }
    if (luck(seed, i, G.frame, 1) < l->loss || stalls) {
        if (!l->relay) {
            sWaits[i] = 0;
            return;
        }
        due += 2.0 * l->way + 50.0; /* (sent again, all behind it held up) */
    }
    if (l->relay) {
        due = due < *lastDue ? *lastDue : due;
        *lastDue = due;
    }
    for (k = 0; k < sWaits[i] && sWays[i] < WAY; k++) {
        sWay[i][sWays[i]] = sWait[i][k];
        sWay[i][sWays[i]++].due = due;
    }
    sWaits[i] = 0;
    *lastBatch = G.frame;
}

static int drawnAll(int i, float at[3], float* dir, float* px, float* pdir) {
    if (sRoom->own) {
        OwnMsg m;
        if (O[2].histN == 0) {
            return 0;
        }
        m = ownAt(2);
        at[0] = *px = m.x, at[1] = m.y, at[2] = m.z, *dir = *pdir = m.dir;
    } else {
        SsGhostPose p[OTHER_EASES];
        const int had = bodiesAt(i + 2, p);
        if (!had) {
            return 0;
        }
        at[0] = p[0].x, at[1] = p[0].y, at[2] = p[0].z, *dir = p[0].dir;
        *px = had & 2 ? p[1].x : 0.0f, *pdir = had & 2 ? p[1].dir : 0.0f;
    }
    return 1;
}
static int drawn(int i, float at[3]) {
    float d[3];
    return drawnAll(i, at, &d[0], &d[1], &d[2]);
}

static uint32_t newest(int i) {
    const Other* o = &G.pl[i + 2];
    return sRoom->own ? O[2].histN > 0 ? O[2].hist[O[2].histN - 1].ms : 0u
                      : o->count > 0 ? o->s[(o->head + SAMPLES - 1) % SAMPLES].ms : 0u;
}

/* gotPlayer's and gotOwn's way: 1 it was put right by more than six units */
static int took(int i, const Out* m) {
    PortNetSmooth* s = sRoom->own ? &O[2].smooth : &G.pl[i + 2].smooth;
    PortNetEase* e = sRoom->own ? &O[2].ease : &G.pl[i + 2].ease[0];
    float a[3], b[3], d[3];
    int had, k;
    if (newest(i) != 0 && (int32_t)((sRoom->own ? m->m.o.ms : m->m.p.ms) - newest(i)) <= 0) {
#ifdef HAVE_PASS
        Other* o = &G.pl[i + 2];
        if (sRoom->own) {
            return 0;
        }
        sHeldAgainst = 1;
        had = drawn(i, a);
        if (ringPut(o->s, o->at, SAMPLES, &o->head, &o->count, &m->m.p, sNow) && drawn(i, b) && had) {
            portNetEaseAdd(e, (uint32_t)sNow, a[0] - b[0], a[1] - b[1], a[2] - b[2]);
        }
        sHeldAgainst = 0;
#endif
        return 0;
    }
    portNetSmoothAdd(s, (uint32_t)sNow,
                     sRoom->own ? ownLate(2, &m->m.o, (uint32_t)sNow) : placeLate(&G.pl[i + 2], &m->m.p, (uint32_t)sNow));
    if (sRoom->own) {
        O[2].rep = m->m.o;
        O[2].any = 1, O[2].from = 2;
    }
    sHeldAgainst = 1;
    had = drawn(i, a);
    if (sRoom->own) {
        if (O[2].histN == OWN_HIST) {
            memmove(&O[2].hist[0], &O[2].hist[1], sizeof(O[2].hist[0]) * (OWN_HIST - 1));
            O[2].histN--;
        }
        O[2].hist[O[2].histN++] = m->m.o;
    } else {
        Other* o = &G.pl[i + 2];
        o->s[o->head] = m->m.p;
        o->head = (o->head + 1) % SAMPLES;
        o->count += o->count < SAMPLES;
        o->lastAt = sNow;
    }
    had = drawn(i, b) && had;
    sHeldAgainst = 0;
    for (k = 0; k < 3 && had; k++) {
        d[k] = a[k] - b[k];
    }
    if (!had) {
        return 0;
    }
    if (d[0] * d[0] + d[1] * d[1] + d[2] * d[2] > 0.01f) {
        portNetEaseAdd(e, (uint32_t)sNow, d[0], d[1], d[2]);
    }
    return d[0] * d[0] + d[1] * d[1] + d[2] * d[2] > 36.0f;
}

/* gotPlayer, as gotPlace and the rest of ssOnMessage call it */
static int sHops;
static void gotPlayer(int from, const PlayerMsg* m) {
    Out w;
    w.m.p = *m;
    sHops += took(from - 2, &w);
}
static void gotOwn(int from, const uint8_t* p, size_t n) {
    Out w;
    (void)from;
    memcpy(&w.m.o, p, n);
    sHops += took(0, &w);
}
static int came(int i, const Out* m) {
    sHops = 0;
    sIsHost = i == 0 && (sRoom->behind || sRoom->own);
    if (m->type == SS_MSG_PLACE) {
        gotPlace(i + 2, m->m.place, m->n);
    } else if (sIsHost && sRoom->behind) {
#ifdef HAVE_PASS
        gotPlayer(2, &m->m.p);
        if (newest(0) == m->m.p.ms) {
            passPlace(2, SS_MSG_PLAYER, (const uint8_t*)&m->m.p, m->n, 0, 0);
        }
#else
        forward(2, ~0u, 0, SS_MSG_PLAYER, (const uint8_t*)&m->m.p, m->n, NULL, 0);
        gotPlayer(2, &m->m.p);
#endif
    } else {
        sHops = took(i, m);
    }
    sIsHost = 0;
    return sHops;
}

/* the host's frame: the places passed on, on their way */
static void hostFrame(int seed, double at, unsigned* lastBatch, double* lastDue) {
    int i;
    if (!sRoom->behind) {
        return;
    }
#ifdef HAVE_PASS
    sIsHost = 1;
    passFrame();
    sIsHost = 0;
#endif
    for (i = 1; i < OTHERS; i++) {
        if (sRoom->to[i] != NULL) {
            go(i, seed, at, &lastBatch[i], &lastDue[i]);
        }
    }
}

static int byFloat(const void* a, const void* b) {
    const float x = *(const float*)a, y = *(const float*)b;
    return (x > y) - (x < y);
}
static int byInt(const void* a, const void* b) {
    return *(const int*)a - *(const int*)b;
}

static void clean(void) {
    int i;
    memset(sPO, 0, sizeof(sPO));
    memset(sOwnFull, 0, sizeof(sOwnFull));
    memset(sRels, 0, sizeof(sRels));
    for (i = 0; i < OTHERS; i++) {
        portLineHoldDrop(&sPeer[i].news, 0);
        sPeer[i].slowAt = sPeer[i].lag.letAt = 0;
    }
#ifdef HAVE_STANDS
    memset(sStood, 0, sizeof(sStood));
#endif
#ifdef HAVE_PASS
    memset(sPass, 0, sizeof(sPass));
#endif
}

static void play(const Room* room, int kind, int rule, double minutes, const int later[OTHERS], Seen seen[OTHERS]) {
    static Step w[MOST_FRAMES];
    static float off[OTHERS][SEEDS * MOST_FRAMES];
    static int late[OTHERS][SEEDS * MOST_FRAMES];
    int n[OTHERS] = {0}, hops[OTHERS] = {0}, seed, i;
    double sum[OTHERS] = {0}, lates[OTHERS] = {0};
    sRoom = room;
    memset(sSent, 0, sizeof(sSent));
    for (seed = sFirstSeed; seed < sFirstSeed + SEEDS; seed++) {
        const double all = minutes * 60000.0;
        const int steps = walk(w, kind, seed, all, room->hitches, room->slow);
        double at, stood[OTHERS] = {0}, lastDue[OTHERS] = {0};
        unsigned lastBatch[OTHERS] = {0}, frame = 0;
        int f = 0, now[OTHERS] = {0};
        memset(&G, 0, sizeof(G));
        memset(&O, 0, sizeof(O));
        clean();
        memset(sWaits, 0, sizeof(sWaits));
        memset(sWays, 0, sizeof(sWays));
        sOwnResend = 1;
        for (at = 100.0; at < all; at += FRAME, frame++) {
            sBy = rule == CURED ? CURED : OLD;
            for (; f < steps && w[f].ms <= at; f++) {
                G.frame += room->slow ? 2 : 1;
                say(w, f);
                for (i = 0; i < OTHERS; i++) {
                    if (room->to[i] != NULL && (i == 0 || !room->behind)) {
                        go(i, seed, w[f].ms, &lastBatch[i], &lastDue[i]);
                    }
                }
            }
            sBy = rule;
            for (i = 0; i < OTHERS; i++) {
                PortNetSmooth* s = room->own ? &O[2].smooth : &G.pl[i + 2].smooth;
                const PortNetEase* e = room->own ? &O[2].ease : &G.pl[i + 2].ease[0];
                float p[3];
                if (room->to[i] == NULL || at < stood[i]) {
                    continue; /* (that device's own hitch: no frame) */
                }
                if (luck(seed, i, frame, 2) < room->hitches / 3600.0) {
                    stood[i] = at + 60.0 + 90.0 * luck(seed, i, frame, 3);
                }
                sNow = (unsigned long long)(at + AHEAD);
                sLater = later[i];
                for (;;) {
                    int k, first = -1;
                    Out m;
                    for (k = 0; k < sWays[i]; k++) {
                        if (sWay[i][k].due <= at && (first < 0 || sWay[i][k].due < sWay[i][first].due)) {
                            first = k;
                        }
                    }
                    if (first < 0) {
                        break;
                    }
                    m = sWay[i][first];
                    memmove(&sWay[i][first], &sWay[i][first + 1], sizeof(Out) * (size_t)(sWays[i] - first - 1));
                    sWays[i]--;
                    hops[i] += came(i, &m) && at > 5000.0;
                }
                if (i == 0) {
                    hostFrame(seed, at, lastBatch, lastDue);
                }
                if (s->n == 0) {
                    continue;
                }
                portNetSmoothCalm(s, 1);
                portNetSmoothStep(s, (uint32_t)sNow, INTERP_MAX_MS, 0);
                if (at > 5000.0 && drawn(i, p)) {
                    const uint32_t t = (uint32_t)((uint32_t)sNow - (uint32_t)nowBy(s));
                    const Step *a, *b;
                    float k;
                    portNetEaseAt(e, (uint32_t)sNow, &p[0], &p[1], &p[2]);
                    while (now[i] + 1 < steps && (int32_t)(w[now[i] + 1].ms - t) <= 0) {
                        now[i]++;
                    }
                    while (now[i] > 0 && (int32_t)(w[now[i]].ms - t) > 0) {
                        now[i]--;
                    }
                    a = &w[now[i]];
                    b = now[i] + 1 < steps ? a + 1 : a;
                    k = b != a ? (float)(int32_t)(t - a->ms) / (float)(b->ms - a->ms) : 0.0f;
                    p[0] -= a->x + (b->x - a->x) * k;
                    p[1] -= a->y + (b->y - a->y) * k;
                    p[2] -= a->z + (b->z - a->z) * k;
                    off[i][n[i]] = sqrtf(p[0] * p[0] + p[1] * p[1] + p[2] * p[2]);
                    sum[i] += off[i][n[i]];
                    lates[i] += nowBy(s) - AHEAD;
                    late[i][n[i]++] = nowBy(s) - (int)AHEAD;
                }
            }
        }
    }
    for (i = 0; i < OTHERS; i++) {
        if (room->to[i] == NULL) {
            continue;
        }
        qsort(off[i], (size_t)n[i], sizeof(float), byFloat);
        qsort(late[i], (size_t)n[i], sizeof(int), byInt);
        seen[i].mean = sum[i] / n[i];
        seen[i].late = lates[i] / n[i];
        seen[i].far = off[i][n[i] * 99 / 100];
        seen[i].half = late[i][n[i] / 2];
        seen[i].most = late[i][n[i] * 95 / 100];
        seen[i].hops = hops[i] / (SEEDS * minutes);
        seen[i].sent = (double)sSent[i] / (SEEDS * minutes * 60.0);
    }
}

/* ---- where movements end ---- */

static const Room kEnds[] = {
    {"straight from their game", 0, 1, 0, 0, {&kDirect, &kDirectFull, &kRelay}, 0},
    {"straight, one word for all", 0, 0, 0, 0, {&kDirect, &kRelay, &kDirectFull}, 0},
    {"a guest's own character", 1, 0, 0, 0, {&kDirect, NULL, NULL}, 0},
    {"a guest's own character", 1, 0, 0, 0, {&kDirectFull, NULL, NULL}, 0},
    {"a guest's own character", 1, 0, 0, 0, {&kRelay, NULL, NULL}, 0},
    {"by the host (direct, room)", 0, 1, 0, 0, {&kDirect, &kRelay, &kDirect}, 1},
    {"by the host (direct, room)", 0, 1, 0, 0, {&kDirect, &kRelaySlow, &kDirectFull}, 1},
    {"by the host (direct, full)", 0, 1, 0, 0, {&kDirectFull, &kRelay, &kDirect}, 1},
    {"by the host (relay)", 0, 1, 0, 0, {&kRelay, &kDirect, &kDirectFull}, 1},
};
enum { WALL, SPIN, CORNER, KINDS };
static const char* const kKinds[KINDS] = {"runs against a wall", "has turned round", "turns a corner"};
#define STAND 130 /* frames */

/* back and forth along x (or round and round on the spot), standing in between, always in one pose; a corner: on along z.
   The partner does the same three frames later. Returns the frames; ends[]: each movement's last frame + 1 */
static int endsWalk(Step* w, int kind, float pace, int seed, int* ends, int* nEnds) {
    float x = 0.0f, z = 0.0f, dir = 0.0f, side = 1.0f;
    int n = 0, k, i;
    sSeed = (uint32_t)(seed * 7919 + kind * 31 + 1);
    *nEnds = 0;
    for (k = 0; k < 24; k++) {
        const int run = 61 + (int)(rnd() * 40.0) + k % 2;
        for (i = 0; i < run + STAND; i++, n++) {
            if (kind == SPIN) {
                dir += i < run ? pace * 3.0f : 0.0f;
                dir = dir >= 360.0f ? dir - 360.0f : dir;
            } else if (i < run) {
                x += pace * side;
            } else if (kind == CORNER) {
                z += pace;
            }
            w[n].ms = (uint32_t)(100.0 + n * FRAME + rnd() * 2.0);
            w[n].x = x, w[n].y = 0.0f, w[n].z = z, w[n].dir = dir, w[n].look = 1;
            w[n].px = n >= 3 ? w[n - 3].x : 0.0f, w[n].pdir = n >= 3 ? w[n - 3].dir : 0.0f;
            if (i == run) {
                ends[(*nEnds)++] = n;
            }
        }
        side = -side;
    }
    return n;
}

static float turned(float a, float b) {
    const float d = fabsf(fmodf(a - b, 360.0f));
    return d > 180.0f ? 360.0f - d : d;
}

/* the furthest player i is drawn from their way (units; degrees for SPIN), the packets `which` (by bit) of line `on` lost from
   each end on; *frames: the most frames in one end over six units */
static float endsPlay(const Room* room, int kind, float pace, int seed, int on, int which, float most[OTHERS], int frames[OTHERS]) {
    static Step w[MOST_FRAMES];
    int ends[32], nEnds, end = 0, i, f = 0, over[OTHERS] = {0};
    const int steps = endsWalk(w, kind, pace, seed, ends, &nEnds);
    double at, lastDue[OTHERS] = {0};
    unsigned lastBatch[OTHERS] = {0};
    sRoom = room;
    sBy = CURED, sLater = 0, sEnds = 1;
    memset(&G, 0, sizeof(G));
    memset(&O, 0, sizeof(O));
    clean();
    memset(sWaits, 0, sizeof(sWaits));
    memset(sWays, 0, sizeof(sWays));
    memset(most, 0, sizeof(float) * OTHERS);
    memset(frames, 0, sizeof(int) * OTHERS);
    sOwnResend = 1;
    for (at = 100.0; f < steps; at += FRAME) {
        for (; f < steps && w[f].ms <= at; f++) {
            G.frame++;
            if (end < nEnds && f == ends[end]) {
                sLoseOn = on, sLoseWhich = which, sLoseAt = G.frame, sLoseN = 0;
                end++;
                memset(over, 0, sizeof(over));
            }
            say(w, f);
            for (i = 0; i < OTHERS; i++) {
                if (room->to[i] != NULL && (i == 0 || !room->behind)) {
                    go(i, seed, w[f].ms, &lastBatch[i], &lastDue[i]);
                }
            }
        }
        for (i = 0; i < OTHERS && room->to[i] != NULL; i++) {
            PortNetSmooth* s = room->own ? &O[2].smooth : &G.pl[i + 2].smooth;
            const PortNetEase* e = room->own ? &O[2].ease : &G.pl[i + 2].ease[0];
            float p[3], dir, px, pdir, off;
            int k;
            sNow = (unsigned long long)(at + AHEAD);
            for (k = 0; k < sWays[i];) {
                if (sWay[i][k].due <= at) {
                    const Out m = sWay[i][k];
                    memmove(&sWay[i][k], &sWay[i][k + 1], sizeof(Out) * (size_t)(sWays[i] - k - 1));
                    sWays[i]--;
                    (void)came(i, &m);
                } else {
                    k++;
                }
            }
            if (i == 0) {
                hostFrame(seed, at, lastBatch, lastDue);
            }
            if (s->n == 0) {
                continue;
            }
            portNetSmoothCalm(s, 1);
            portNetSmoothStep(s, (uint32_t)sNow, INTERP_MAX_MS, 0);
            if (which == DIES && (G.frame < sLoseAt + DIES_FRAMES + 20u || G.frame > sLoseAt + STAND - 5u)) {
                continue; /* (nothing comes: they run on. The relay's first word has to end it) */
            }
            if (end > 1 && drawnAll(i, p, &dir, &px, &pdir)) {
                const uint32_t t = (uint32_t)((uint32_t)sNow - (uint32_t)portNetSmoothNow(s));
                const Step *a, *b;
                float u;
                int j = f - 1;
                portNetEaseAt(e, (uint32_t)sNow, &p[0], &p[1], &p[2]);
                while (j > 0 && (int32_t)(w[j].ms - t) > 0) {
                    j--;
                }
                a = &w[j], b = j + 1 < steps ? a + 1 : a;
                u = b != a ? (float)(int32_t)(t - a->ms) / (float)(b->ms - a->ms) : 0.0f;
                if (kind == SPIN) {
                    off = turned(dir, lerpAngle(a->dir, b->dir, u));
                    off = room->own ? off : fmaxf(off, turned(pdir, lerpAngle(a->pdir, b->pdir, u)));
                } else {
                    off = hypotf(p[0] - (a->x + (b->x - a->x) * u), p[2] - (a->z + (b->z - a->z) * u));
                    /* (the partner's line isn't eased here: only while everyone stands does it say anything) */
                    if (!room->own && kind == WALL && j >= ends[end - 1] + 3) {
                        off = fmaxf(off, fabsf(px - (a->px + (b->px - a->px) * u)));
                    }
                }
                most[i] = fmaxf(most[i], off);
                over[i] += off > 6.0f;
                frames[i] = over[i] > frames[i] ? over[i] : frames[i];
            }
        }
    }
    sLoseOn = -1, sEnds = 0;
    return most[0];
}

/* what a stop may cost: with nothing lost, and with the first two or so of its packets lost (the repeat after them has to come) */
#define ENDS_CLEAN 5.0f /* frames of the movement */
#define ENDS_LOST 13.0f
static int ends(void) {
    static const float kPaces[] = {2.0f, 3.0f, 4.0f};
    static const int kLost[] = {0, 1, 2, 3, 4, 6, DIES};
    static const char* const kLosses[] = {"nothing lost", "the 1st packet lost", "the 2nd lost", "the first 2 lost", "the 3rd lost", "the 2nd and 3rd lost",
                                           "the line dead"};
    int bad = 0, r, kind, on, l, i, v, seed;
    printf("where a movement ends, the pose the same: the furthest off (units, or degrees), the most frames over six, over all paces\n");
    for (r = 0; r < (int)(sizeof(kEnds) / sizeof(kEnds[0])); r++) {
        const Room* room = &kEnds[r];
        for (kind = 0; kind < KINDS; kind++) {
            for (on = 0; on < OTHERS && room->to[on] != NULL; on++) {
                for (l = 0; l < (int)(sizeof(kLost) / sizeof(kLost[0])); l++) {
                    float far[OTHERS] = {0}, of[OTHERS] = {0};
                    int long_[OTHERS] = {0};
                    if (l == 0 ? on > 0 : room->to[on]->relay != 0) {
                        continue; /* (the relay's stream loses nothing) */
                    }
                    for (v = 0; v < 3; v++) {
                        for (seed = sFirstSeed; seed < sFirstSeed + 2; seed++) {
                            float most[OTHERS];
                            int frames[OTHERS];
                            endsPlay(room, kind, kPaces[v], seed, on, kLost[l], most, frames);
                            for (i = 0; i < OTHERS; i++) {
                                const float step = kPaces[v] * (kind == SPIN ? 3.0f : 1.0f);
                                far[i] = fmaxf(far[i], most[i]);
                                of[i] = fmaxf(of[i], most[i] / step);
                                long_[i] = frames[i] > long_[i] ? frames[i] : long_[i];
                            }
                        }
                    }
                    for (i = 0; i < OTHERS && room->to[i] != NULL; i++) {
                        const int hit = l > 0 && (i == on || (room->behind && on == 0));
                        const int over = of[i] > (hit ? ENDS_LOST : ENDS_CLEAN);
                        if (l > 0 && !hit) {
                            continue;
                        }
                        if (over || l == 0 || l == 3 || kLost[l] == DIES) {
                            printf("  %-28s to the %s%s, %s, %s on the %d. line: %5.1f, %2d frames%s\n", room->name,
                                   room->behind && i > 0 ? "other by " : "one by ", room->to[i]->name, kKinds[kind], kLosses[l], on + 1,
                                   (double)far[i], long_[i], over ? "  FAIL: runs on" : "");
                        }
                        bad += over;
                    }
                }
            }
        }
    }
    return bad;
}

/* ---- a silence around where a movement ends ---- */

static const Room kGapRooms[] = {
    {"straight from their game", 0, 1, 0, 0, {&kDirect, &kDirectSlow, &kDirectFar}, 0},
    {"straight from their game", 0, 1, 0, 0, {&kRelay, &kRelaySlow, &kRelayFar}, 0},
    {"straight, one word for all", 0, 0, 0, 0, {&kDirect, &kRelay, &kDirectFull}, 0},
    {"a guest's own character", 1, 0, 0, 0, {&kDirect, NULL, NULL}, 0},
    {"a guest's own character", 1, 0, 0, 0, {&kDirectSlow, NULL, NULL}, 0},
    {"a guest's own character", 1, 0, 0, 0, {&kDirectFar, NULL, NULL}, 0},
    {"a guest's own character", 1, 0, 0, 0, {&kRelay, NULL, NULL}, 0},
    {"a guest's own character", 1, 0, 0, 0, {&kRelayFar, NULL, NULL}, 0},
    {"by the host (direct, room)", 0, 1, 0, 0, {&kDirect, &kRelay, &kDirect}, 1},
    {"by the host (direct, full)", 0, 1, 0, 0, {&kDirectFull, &kRelaySlow, &kDirectFull}, 1},
    {"by the host (relay)", 0, 1, 0, 0, {&kRelay, &kDirect, &kRelayFar}, 1},
};
/* past the stop at most, from the first word that comes, whatever it says: 12 units, three frames of the fastest walk here, and
   four frames of a turn (a clean line may cost five: ends()). On a line that loses packets of itself, or sends them again,
   from the first said since everyone stopped: which of a stop's own words are lost there is ends()'s business. A relay
   with a batch each 100 ms waits three frames longer for the next word than the usual one, silence or not: as much more */
#define GAP_PAST 12.0f
#define GAP_TURN 4.0f
#define GAP_LEAST 100
#define GAP_MOST 2500
#define GAP_STEP 100
#define GAP_FROM_STEP 50 /* ms: from so far on to so far on the silences begin */
#define GAP_AFTER 350    /* ... until so long after the stop */

/* the relay's part of what a frame said (put): what waited, and each batch */
static void relayGoes(int i, int seed, double at, unsigned* last, double* lastDue) {
    Peer* P = &sPeer[i];
    const int way = wayNow(i);
    double due = at + 30.0 + luck(seed, i, G.frame, 0) * 4.0;
    int k;
    if (P->news.n > 0) { /* (lineFrame's way) */
        if (iceSlow(i) && way == AS_IT_IS && !P->heldBoth) {
            if (sNow >= P->slowAt + PORT_LINE_SLOW_MS) {
                P->slowAt = sNow;
                lineLetGo(P);
            }
        } else if (way == AS_IT_IS && sRoom->to[i]->relay == 0) {
            portLineHoldDrop(&P->news, 0);
        } else if (way != BOTH && way != HELD_UP) {
            lineLetGo(P);
        } else if (lineMay(P, sNow)) {
            lineLetGo(P);
        }
    }
    if (sRels[i] == 0 || G.frame - *last < 3u) {
        return;
    }
    if ((sGapMode == DEAD || sGapMode == STALLED) && at < sGap1) {
        due = sGap1 + 30.0;
    }
    due = due < *lastDue ? *lastDue : due;
    *lastDue = due;
    for (k = 0; k < sRels[i] && sWays[i] < WAY; k++) {
        sWay[i][sWays[i]] = sRel[i][k];
        sWay[i][sWays[i]++].due = due;
    }
    sRels[i] = 0;
    *last = G.frame;
}

typedef struct Past {
    float raw, seen; /* past the stop: where the places have them, and as drawn (corrections eased out) 300 ms on */
    int frames;      /* the most frames past the limit in one silence */
    int gap, from;   /* the worst's: the silence's length, its start less the stop's */
} Past;

/* one silence of each length from each start, one after another: they run (turn), stop, stand; line `on` silent */
static void gapPlay(const Room* room, int kind, float pace, int seed, int on, int mode, Past past[OTHERS]) {
    static Step w[600];
    const float step = kind == SPIN ? pace * 3.0f : pace, limit = kind == SPIN ? GAP_TURN * step : GAP_PAST;
    float x = 0.0f, dir = 0.0f, side = 1.0f;
    double t = 100.0, at = 100.0, lastDue[OTHERS] = {0};
    unsigned lastBatch[OTHERS] = {0}, lastRel[OTHERS] = {0};
    int gap, from, i;
    sRoom = room, sBy = CURED, sLater = 0, sEnds = 1, sAlone = 1;
    memset(&G, 0, sizeof(G));
    memset(&O, 0, sizeof(O));
    clean();
    memset(sWaits, 0, sizeof(sWaits));
    memset(sWays, 0, sizeof(sWays));
    memset(past, 0, sizeof(Past) * OTHERS);
    sGapOn = on, sGapMode = mode;
    sGap0 = sGap1 = 1e18;
    sOwnResend = 1;
    sSeed = (uint32_t)(seed * 7919 + kind * 31 + 1);
    for (gap = GAP_LEAST; gap <= GAP_MOST; gap += GAP_STEP) {
        for (from = -gap - 50 + (int)(rnd() * GAP_FROM_STEP); from <= GAP_AFTER; from += GAP_FROM_STEP) {
            const int run = (int)((500 + (from < 0 ? -from : 0)) / FRAME); /* (half a second in which all is well first) */
            const int all = run + (int)(((from + gap > 0 ? from + gap : 0) + 900) / FRAME);
            double first[OTHERS] = {0}, stop;
            int over[OTHERS] = {0}, f = 0, k;
            float px0, end, pend;
            for (k = 0; k < all; k++) {
                if (k < run) {
                    x += kind == SPIN ? 0.0f : pace * side;
                    dir += kind == SPIN && k >= run - (int)(150.0f / step) ? step * side : 0.0f; /* (half round and back) */
                }
                w[k].ms = (uint32_t)(t + k * FRAME + rnd() * 2.0);
                w[k].x = x, w[k].y = w[k].z = 0.0f, w[k].dir = dir, w[k].look = 1;
                px0 = k >= 3 ? w[k - 3].x : k > 0 ? w[k - 1].px : x - 3.0f * pace * side;
                w[k].px = px0;
                w[k].pdir = k >= 3 ? w[k - 3].dir : w[k].dir;
            }
            t += all * FRAME;
            end = w[run - 1].x, pend = end;
            stop = w[run - 1].ms;
            sGap0 = stop + from;
            sGap1 = sGap0 + gap;
            for (; f < all; at += FRAME) {
                sAt = at;
                for (; f < all && w[f].ms <= at; f++) {
                    G.frame++;
                    say(w, f);
                    for (i = 0; i < OTHERS; i++) {
                        if (room->to[i] != NULL && (i == 0 || !room->behind)) {
                            relayGoes(i, seed, at, &lastRel[i], &lastDue[i]);
                            go(i, seed, at, &lastBatch[i], &lastDue[i]);
                        }
                    }
                }
                for (i = 0; i < OTHERS && room->to[i] != NULL; i++) {
                    PortNetSmooth* s = room->own ? &O[2].smooth : &G.pl[i + 2].smooth;
                    const PortNetEase* e = room->own ? &O[2].ease : &G.pl[i + 2].ease[0];
                    const int loses = room->to[i]->loss > 0.0 || (room->behind && room->to[0]->loss > 0.0);
                    float p[3], look, px, pdir, off, eased[3] = {0};
                    sNow = (unsigned long long)(at + AHEAD);
                    for (;;) { /* (the soonest due first, those of one moment in their order) */
                        int soonest = -1;
                        Out m;
                        for (k = 0; k < sWays[i]; k++) {
                            if (sWay[i][k].due <= at && (soonest < 0 || sWay[i][k].due < sWay[i][soonest].due)) {
                                soonest = k;
                            }
                        }
                        if (soonest < 0) {
                            break;
                        }
                        m = sWay[i][soonest];
                        memmove(&sWay[i][soonest], &sWay[i][soonest + 1], sizeof(Out) * (size_t)(sWays[i] - soonest - 1));
                        sWays[i]--;
                        (void)came(i, &m);
                    }
                    if (i == 0 && room->behind) {
#ifdef HAVE_PASS
                        sIsHost = 1;
                        passFrame();
                        sIsHost = 0;
#endif
                        for (k = 1; k < OTHERS; k++) {
                            relayGoes(k, seed, at, &lastRel[k], &lastDue[k]);
                            go(k, seed, at, &lastBatch[k], &lastDue[k]);
                        }
                    }
                    if (s->n == 0) {
                        continue;
                    }
                    portNetSmoothCalm(s, 1);
                    portNetSmoothStep(s, (uint32_t)sNow, INTERP_MAX_MS, 0);
                    if (first[i] == 0.0 && at >= sGap0 && (double)newest(i) > sGap0 &&
                        (!loses || newest(i) > w[room->own ? run - 1 : run + 2].ms)) {
                        first[i] = at;
                    }
                    if (first[i] == 0.0 || at < stop || !drawnAll(i, p, &look, &px, &pdir)) {
                        continue;
                    }
                    portNetEaseAt(e, (uint32_t)sNow, &eased[0], &eased[1], &eased[2]);
                    if (kind == SPIN) {
                        off = remainderf(look - w[all - 1].dir, 360.0f) * side;
                        off = room->own ? off : fmaxf(off, remainderf(pdir - w[all - 1].dir, 360.0f) * side);
                    } else {
                        off = (p[0] - end) * side;
                        off = room->own ? off : fmaxf(off, (px - pend) * side);
                    }
                    if (off > past[i].raw) {
                        past[i].raw = off, past[i].gap = gap, past[i].from = from;
                    }
                    over[i] += off > limit + (room->to[i]->relay > 3 ? (float)(room->to[i]->relay - 3) * step : 0.0f);
                    past[i].frames = over[i] > past[i].frames ? over[i] : past[i].frames;
                    if (kind != SPIN && at > first[i] + 300.0) {
                        past[i].seen = fmaxf(past[i].seen, (p[0] + eased[0] - end) * side);
                    }
                }
            }
            side = -side;
        }
    }
    sGapOn = -1, sEnds = 0, sAlone = 0;
}

/* (this room of so many, that one turn: several of these side by side) */
static int gaps(int turn, int turns) {
    static const float kPaces[] = {2.0f, 4.0f};
    int bad = 0, r, kind, on, mode, i, v;
    printf("a silence of %d to %d ms around the end of a movement, from every %d ms on: the furthest past it from the first word on "
           "(units, or degrees), the most frames over %.0f units or %.0f frames of a turn, and as drawn 300 ms later\n", GAP_LEAST, GAP_MOST,
           GAP_FROM_STEP, (double)GAP_PAST, (double)GAP_TURN);
    for (r = 0; r < (int)(sizeof(kGapRooms) / sizeof(kGapRooms[0])); r++) {
        const Room* room = &kGapRooms[r];
        if (r % turns != turn) {
            continue;
        }
        for (kind = WALL; kind <= SPIN; kind++) {
            for (on = 0; on < OTHERS && room->to[on] != NULL; on++) {
                for (mode = SILENT; mode < GAPS; mode++) {
                    Past worst[OTHERS];
                    if ((mode == STALLED) != (room->to[on]->relay != 0)) {
                        continue;
                    }
                    memset(worst, 0, sizeof(worst));
                    for (v = 0; v < 2; v++) {
                        Past p[OTHERS];
                        gapPlay(room, kind, kPaces[v], sFirstSeed, on, mode, p);
                        for (i = 0; i < OTHERS; i++) {
                            const float seen = fmaxf(worst[i].seen, p[i].seen);
                            const int frames = p[i].frames > worst[i].frames ? p[i].frames : worst[i].frames;
                            worst[i] = p[i].raw > worst[i].raw ? p[i] : worst[i];
                            worst[i].seen = seen, worst[i].frames = frames;
                        }
                    }
                    for (i = 0; i < OTHERS && room->to[i] != NULL; i++) {
                        const int over = worst[i].frames > 0 || worst[i].seen > GAP_PAST;
                        if (i != on && !(room->behind && on == 0)) {
                            continue;
                        }
                        printf("  %-28s to the %s%s, %s, %s on the %d. line: %5.1f, %2d frames (%4d ms from %5d), %4.1f%s\n", room->name,
                               room->behind && i > 0 ? "other by " : "one by ", room->to[i]->name, kKinds[kind], kGaps[mode], on + 1,
                               (double)worst[i].raw, worst[i].frames, worst[i].gap, worst[i].from, (double)worst[i].seen,
                               over ? "  FAIL: runs on" : "");
                        bad += over;
                    }
                }
            }
        }
        fflush(stdout);
    }
    return bad;
}

/* what the relay carries a minute: standing, walking straight, walking about; and the packets by the direct lines */
static void counts(void) {
    static const char* const kDoes[] = {"standing", "straight on", "turning about", "stop and go"};
    int r, d, i;
    printf("a minute's messages by the relay (packets by a direct line) that carry a player's place:\n");
    for (r = 0; r < (int)(sizeof(kEnds) / sizeof(kEnds[0])); r++) {
        const Room* room = &kEnds[r];
        for (d = 0; d < 4; d++) {
            static Step w[MOST_FRAMES];
            const int steps = walk(w, d == 3 ? STOPS : TURNS, 1, 70000.0, 0.0, 0);
            unsigned lastBatch[OTHERS] = {0};
            double lastDue[OTHERS] = {0};
            int f;
            for (f = 0; f < steps && d < 2; f++) {
                w[f].x = d == 1 ? 3.0f * (float)f : 0.0f, w[f].z = 0.0f, w[f].look = d, w[f].dir = 0.0f;
            }
            sRoom = room, sBy = CURED, sLater = 0, sPlain = 1;
            memset(&G, 0, sizeof(G));
            memset(&O, 0, sizeof(O));
            clean();
            memset(sWaits, 0, sizeof(sWaits));
            memset(sWays, 0, sizeof(sWays));
            sOwnResend = 1;
            for (f = 0; f < steps; f++) {
                const double at = w[f].ms;
                int k;
                if (at < 10000.0) {
                    memset(sBatches, 0, sizeof(sBatches));
                }
                G.frame++;
                say(w, f);
                for (i = 0; i < OTHERS; i++) {
                    if (room->to[i] != NULL && (i == 0 || !room->behind)) {
                        go(i, 1, at, &lastBatch[i], &lastDue[i]);
                    }
                }
                sNow = (unsigned long long)(at + AHEAD);
                for (i = 0; i < OTHERS; i++) {
                    for (k = 0; k < sWays[i];) {
                        const Out m = sWay[i][k];
                        if (m.due > at) {
                            k++;
                            continue;
                        }
                        memmove(&sWay[i][k], &sWay[i][k + 1], sizeof(Out) * (size_t)(sWays[i] - k - 1));
                        sWays[i]--;
                        (void)came(i, &m);
                    }
                    if (i == 0) {
                        hostFrame(1, at, lastBatch, lastDue);
                    }
                }
            }
            printf("  %-28s %-14s", room->name, kDoes[d]);
            for (i = 0; i < OTHERS && room->to[i] != NULL; i++) {
                printf("| %s: %5ld ", room->to[i]->name, sBatches[i]);
            }
            printf("\n");
        }
    }
}

/* a line that fills up gets one who walks at its slowed pace, whatever their stick does: a hand that shakes a little or a gentle
   curve turns them by a hair in every frame, and each time they "finished turning just now" */
#define FILLS_MOST 760 /* packets a minute: one in PORT_LINE_SLOW_MS (750), and a few */
static int fills(void) {
    static const Room kSlow[] = {
        {"a guest's own character", 1, 0, 0, 0, {&kDirectSlow, NULL, NULL}, 0},
        {"straight from their game", 0, 1, 0, 0, {&kDirectSlow, NULL, NULL}, 0},
        {"by the host (direct, full)", 0, 1, 0, 0, {&kDirectFull, &kDirectSlow, NULL}, 1},
    };
    static const struct {
        const char* name;
        float shake, curve; /* degrees either way; degrees a frame */
    } kHands[] = {{"a steady hand", 0.0f, 0.0f}, {"a shaking hand", 0.8f, 0.0f}, {"a gentle curve", 0.0f, 0.2f},
                  {"a wider curve", 0.0f, 0.45f}, {"both", 0.8f, 0.2f}};
    int bad = 0, r, h, i;
    printf("a minute's packets of one who walks, by a line that fills up (at most %d):\n", FILLS_MOST);
    for (r = 0; r < (int)(sizeof(kSlow) / sizeof(kSlow[0])); r++) {
        const Room* room = &kSlow[r];
        for (h = 0; h < (int)(sizeof(kHands) / sizeof(kHands[0])); h++) {
            static Step w[MOST_FRAMES];
            const int steps = (int)(70000.0 / FRAME), to = room->behind;
            unsigned lastBatch[OTHERS] = {0}, lastRel[OTHERS] = {0};
            double lastDue[OTHERS] = {0};
            float way = 0.0f;
            int f, k, over;
            sSeed = (uint32_t)(sFirstSeed * 7919 + h * 31 + 1);
            memset(w, 0, sizeof(w));
            for (f = 0; f < steps; f++) {
                Step* s = &w[f];
                const Step* q = &w[f >= 3 ? f - 3 : 0];
                way += kHands[h].curve;
                s->ms = (uint32_t)(100.0 + f * FRAME + rnd() * 2.0);
                s->dir = way + kHands[h].shake * (float)(rnd() * 2.0 - 1.0);
                s->x = (f > 0 ? w[f - 1].x : 0.0f) + 3.0f * cosf(s->dir / 57.29578f);
                s->z = (f > 0 ? w[f - 1].z : 0.0f) + 3.0f * sinf(s->dir / 57.29578f);
                s->look = 1;
                s->px = q->x, s->pdir = q->dir;
            }
            sRoom = room, sBy = CURED, sLater = 0, sEnds = 1;
            memset(&G, 0, sizeof(G));
            memset(&O, 0, sizeof(O));
            clean();
            memset(sWaits, 0, sizeof(sWaits));
            memset(sWays, 0, sizeof(sWays));
            sOwnResend = 1;
            for (f = 0; f < steps; f++) {
                const double at = w[f].ms;
                if (at < 10000.0) {
                    memset(sBatches, 0, sizeof(sBatches));
                }
                G.frame++;
                say(w, f);
                relayGoes(0, 1, at, &lastRel[0], &lastDue[0]);
                go(0, 1, at, &lastBatch[0], &lastDue[0]);
                sNow = (unsigned long long)(at + AHEAD);
                for (i = 0; i <= to; i++) {
                    for (k = 0; k < sWays[i];) {
                        const Out m = sWay[i][k];
                        if (m.due > at) {
                            k++;
                            continue;
                        }
                        memmove(&sWay[i][k], &sWay[i][k + 1], sizeof(Out) * (size_t)(sWays[i] - k - 1));
                        sWays[i]--;
                        (void)came(i, &m);
                    }
                    if (i == 0 && to) {
#ifdef HAVE_PASS
                        sIsHost = 1;
                        passFrame();
                        sIsHost = 0;
#endif
                        relayGoes(1, 1, at, &lastRel[1], &lastDue[1]);
                        go(1, 1, at, &lastBatch[1], &lastDue[1]);
                    }
                }
            }
            over = sBatches[to] > FILLS_MOST || sBatches[to] < 60; /* (none: nothing was tried) */
            printf("  %-28s %-16s %5ld%s\n", room->name, kHands[h].name, sBatches[to], over ? "  FAIL: not slowed" : "");
            bad += over;
        }
    }
    sEnds = 0;
    return bad;
}

/* net_carry_test [FIRST_SEED [short | ends | gaps [TURN TURNS]]]: short: too few minutes to judge by, it only runs
   through; gaps: only those, which the others leave out */
int main(int argc, char** argv) {
    const int brief = argc > 2 && strcmp(argv[2], "short") == 0;
    const double minutes = brief ? 1.25 : 5.0;
    static const char* const kRules[RULES] = {"old", "apart", "cured", "as late"};
    int bad = 0, apart = 0, r, k, i, v;
    sFirstSeed = argc > 1 ? atoi(argv[1]) : 1;
    if (argc > 2 && strcmp(argv[2], "gaps") == 0) {
        bad = gaps(argc > 3 ? atoi(argv[3]) : 0, argc > 4 ? atoi(argv[4]) : 1);
        printf("net_carry_test: %s\n", bad ? "FAILED" : "ok");
        return bad != 0;
    }
    bad += ends();
    counts();
    bad += fills();
    if (argc > 2 && strcmp(argv[2], "ends") == 0) {
        printf("net_carry_test: %s\n", bad ? "FAILED" : "ok");
        return bad != 0;
    }
    printf("off: units off their way, the mean and 99 of 100 frames under; ms late, the mean and 95 of 100 under; hops a minute; places a "
           "second\n");
    for (r = 0; r < (int)(sizeof(kRooms) / sizeof(kRooms[0])); r++) {
        const Room* room = &kRooms[r];
        static Seen s[WALKS][RULES][OTHERS];
        for (k = 0; k < WALKS; k++) {
            int later[OTHERS] = {0};
            for (v = 0; v <= CURED; v++) {
                play(room, k, v, minutes, later, s[k][v]);
            }
            for (i = 0; i < OTHERS && room->to[i] != NULL; i++) {
                const double by = s[k][APART][i].late - s[k][CURED][i].late;
                later[i] = by > 0.0 ? (int)lround(by) : 0;
            }
            play(room, k, CURED, minutes, later, s[k][AS_LATE]);
        }
        for (i = 0; i < OTHERS; i++) {
            if (room->to[i] == NULL) {
                continue;
            }
            printf("%s%s: %s\n", room->name, room->own && room->hitches > 0 ? ", hitches" : "", room->to[i]->name);
            for (k = 0; k < WALKS; k++) {
                const Seen* c = &s[k][CURED][i];
                printf("  %-16s", kWalks[k]);
                for (v = 0; v < RULES; v++) {
                    const Seen* o = &s[k][v][i];
                    printf("| %s %5.2f %5.1f off, %3.0f %3d ms, %4.1f hops", kRules[v], o->mean, (double)o->far, o->late, o->most,
                           o->hops);
                    if (v < AS_LATE) {
                        printf(", %4.1f/s ", o->sent);
                    }
                }
                printf("\n");
                for (v = 0; v < CURED; v++) {
                    const Seen *o = &s[k][v][i], *e = v == APART ? &s[k][AS_LATE][i] : c;
                    /* (the mean swings by some ms on a stalling line, either way: a few late words more or less) */
                    /* (the 95 in 100 goes by steps of half a frame, and flips over one with the mean the same; behind the host
                       a word waits for a frame twice: a whole one) */
                    const int later = (c->most > o->most + (room->behind ? 18 : 5) && c->late > o->late + 1.0) || c->late > o->late * 1.05 + 6.0;
                    const int hops = e->hops > o->hops * 1.15 + 1.0;
                    const int off = e->mean > o->mean * 1.1 + 0.1 || e->far > o->far * 1.1f + 0.5f;
                    if (later || hops || off) {
                        printf("    FAIL: cured is%s%s%s than %s\n", later ? " later" : "", hops ? " hopping more" : "",
                               off ? " further off" : "", kRules[v]);
                        bad++;
                    }
                }
                apart += s[k][APART][i].most > c->most + 15;
            }
        }
        fflush(stdout);
    }
    printf("drawn later by two rules than by one, on %d lines and walks\n", apart);
    if (apart < 3) {
        printf("  FAIL: this test no longer sees what it is for\n");
        bad++;
    }
    printf("net_carry_test: %s\n", brief ? "run through, not judged" : bad ? "FAILED" : "ok");
    return !brief && bad != 0;
}
