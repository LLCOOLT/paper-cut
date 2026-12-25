/* npc_smooth_test: the room owner's enemies drawn between its lists online (port/include/port/npc_smooth.h): a made-up
 * room of walkers, chasers, jumpers, warpers... on a host, its lists sent over a made-up line (Good, Far by UDP and by
 * the relay, Stall), drawn here at the moment the host's Mario is drawn at, and compared with where the host had them.
 * Then single cases, clocks that jump, and lists full of nonsense. No game, no network.
 *
 *   clang -O1 -g -std=c11 -Wall -Wextra -Iport/include tests/port/npc_smooth_test.c port/src/common/npc_smooth_pc.c -o npc_smooth_test
 *   npc_smooth_test [seconds a line, 120] [messages of nonsense, 1000000] [seed]
 *
 * The smoothing of Mario's clock is the game's own file (port/include/port/net_smooth.h). */
#include "../../port/src/common/net_smooth_pc.c"

#include "port/npc_smooth.h"

#include <stdio.h>
#include <stdlib.h>

static int sFailures;

#define CHECK(cond)                                                                                                    \
    do {                                                                                                               \
        if (!(cond)) {                                                                                                 \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                                    \
            sFailures++;                                                                                               \
        }                                                                                                              \
    } while (0)

static uint32_t sSeed = 1;
static uint32_t rnd(void) {
    sSeed ^= sSeed << 13;
    sSeed ^= sSeed >> 17;
    sSeed ^= sSeed << 5;
    return sSeed;
}
static double frnd(void) {
    return (double)(rnd() & 0xFFFFFF) / (double)0x1000000;
}

static float dist3f(const float a[3], const float b[3]) {
    const float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
    return sqrtf(x * x + y * y + z * z);
}

/* how the players' own places are drawn (port/net_smooth.h): 1 with the parts on, a place every frame by a direct line; 0 as
   before them, every second frame */
static int sPartsOn = 1;

/* ---- the room: a box with a block and a thin wall in it, and a slope ---- */

static const float kWalls[][4] = {{-100, 100, -50, 50}, {-220, -214, -300, 100}, {150, 160, -400, -120}};

static float depth(float x, float z) {
    float most = 0.0f;
    size_t i;
    for (i = 0; i < sizeof(kWalls) / sizeof(kWalls[0]); i++) {
        const float* w = kWalls[i];
        if (x > w[0] && x < w[1] && z > w[2] && z < w[3]) {
            const float d = fminf(fminf(x - w[0], w[1] - x), fminf(z - w[2], w[3] - z));
            most = d > most ? d : most;
        }
    }
    return fmaxf(most, fmaxf(fabsf(x), fabsf(z)) - 400.0f);
}

static float floorAt(float x) {
    return x < 200.0f ? 0.0f : x > 300.0f ? 50.0f : (x - 200.0f) * 0.5f;
}

static unsigned long sAsked;
static int roomClear(void* user, const char* name, const float from[3], float to[3]) {
    const float dx = to[0] - from[0], dy = to[1] - from[1], dz = to[2] - from[2];
    const int steps = (int)(sqrtf(dx * dx + dz * dz) * 2.0f) + 1;
    int i, ok = 1;
    (void)user;
    (void)name;
    sAsked++;
    for (i = 1; i <= steps; i++) {
        const float t = (float)i / (float)steps;
        if (depth(from[0] + dx * t, from[2] + dz * t) > 0.0f) {
            const float u = (float)(i - 1) / (float)steps;
            to[0] = from[0] + dx * u;
            to[1] = from[1] + dy * u;
            to[2] = from[2] + dz * u;
            ok = 0;
            break;
        }
    }
    if (to[1] < floorAt(to[0])) {
        to[1] = floorAt(to[0]);
    }
    return ok;
}

/* ---- the host's NPCs ---- */

enum { ROUND, PACE, CHASE, HOP, SLOPE, WARP, HIDE, STAND, TURN, POSE, MORTAL, SPAWN };
#define NPCS 22
#define NPC_ROOM (PORT_NPC_PARTS_MAX * 9)
static const int kKind[NPCS] = {ROUND, ROUND, ROUND, ROUND, ROUND, ROUND, PACE, PACE,  PACE, PACE, CHASE,
                                CHASE, CHASE, HOP,   SLOPE, WARP,  HIDE,  STAND, TURN, POSE, MORTAL, SPAWN};

typedef struct Mover {
    PortNpcPlace e;
    int here, wait, leg, life;
    float vx, vz, vy, speed;
    unsigned warps; /* moved by a script, appeared, went */
} Mover;

static void heading(Mover* m, float vx, float vz) {
    m->vx = vx;
    m->vz = vz;
    m->e.dir = fmodf((float)(atan2((double)vx, (double)-vz) * 180.0 / 3.14159265358979) + 360.0f, 360.0f);
}

static void moverInit(Mover* m, int i) {
    memset(m, 0, sizeof(*m));
    snprintf(m->e.name, sizeof(m->e.name), "npc_%02d", i);
    snprintf(m->e.anim, sizeof(m->e.anim), "S_1");
    snprintf(m->e.model, sizeof(m->e.model), "c_test");
    m->here = 1;
    m->speed = 2.0f + (float)(i % 4);
    switch (kKind[i]) {
    case ROUND:
        m->e.x = -104.0f;
        m->e.z = -54.0f + (float)(i * 15);
        m->leg = 3;
        break;
    case PACE:
        m->e.x = -200.0f + (float)i;
        m->e.z = 80.0f + 30.0f * (float)i;
        heading(m, m->speed, 0);
        break;
    case SLOPE:
        m->e.x = 180.0f;
        m->e.z = 200.0f;
        heading(m, 2.5f, 0);
        break;
    case WARP:
        m->e.x = -300.0f;
        m->e.z = -200.0f;
        break;
    case HOP:
        m->e.x = 180.0f;
        break;
    case CHASE:
        m->e.x = 250.0f;
        m->e.z = -200.0f + (float)(i * 20);
        break;
    default:
        m->e.x = 250.0f + (float)i;
        m->e.z = -380.0f + 30.0f * (float)i;
        break;
    }
    m->e.y = floorAt(m->e.x);
}

static void go(Mover* m, float x, float z) {
    if (depth(x, m->e.z) > -2.0f && depth(x, m->e.z) != 0.0f) {
        x = m->e.x;
    }
    if (depth(m->e.x, z) > -2.0f && depth(m->e.x, z) != 0.0f) {
        z = m->e.z;
    }
    if (depth(x, z) <= 0.0f) {
        m->e.x = x;
        m->e.z = z;
    }
}

static void moverStep(Mover* m, int i, long f) {
    float s = m->speed;
    snprintf(m->e.anim, sizeof(m->e.anim), "%s", m->wait > 0 ? "S_1" : "W_1");
    if (m->wait > 0) {
        m->wait--;
        if (kKind[i] != HOP) {
            return;
        }
    }
    switch (kKind[i]) {
    case ROUND: { /* close round the block's corners */
        static const float c[4][2] = {{-102, -52}, {102, -52}, {102, 52}, {-102, 52}};
        const float dx = c[m->leg][0] - m->e.x, dz = c[m->leg][1] - m->e.z, d = sqrtf(dx * dx + dz * dz);
        if (d <= s) {
            m->e.x = c[m->leg][0];
            m->e.z = c[m->leg][1];
            m->leg = (m->leg + (i & 1 ? 3 : 1)) % 4;
            if (rnd() % 6 == 0) {
                m->wait = 30 + (int)(rnd() % 90);
            }
        } else if (fabsf(dx) > 0.01f && fabsf(dz) > 0.01f) {
            heading(m, 0, dz > 0 ? s : -s); /* (starting off a corner: along the side first) */
            m->e.z += fabsf(dz) < s ? dz : m->vz;
        } else {
            heading(m, dx / d * s, dz / d * s);
            m->e.x += m->vx;
            m->e.z += m->vz;
        }
        break;
    }
    case PACE:
    case SLOPE: {
        const float a = kKind[i] == PACE ? -205.0f : 170.0f, b = kKind[i] == PACE ? 180.0f : 340.0f;
        m->e.x += m->vx;
        if (m->e.x > b || m->e.x < a) {
            m->e.x = m->e.x > b ? b : a;
            heading(m, -m->vx, 0);
            m->wait = rnd() % 2 ? 0 : 60;
        }
        m->e.y = floorAt(m->e.x);
        break;
    }
    case CHASE: { /* after somebody running about */
        const double w = (double)f / 60.0 * (0.7 + 0.1 * i);
        const float tx = 260.0f + 110.0f * (float)cos(w), tz = 150.0f * (float)sin(w * 1.7);
        const float dx = tx - m->e.x, dz = tz - m->e.z, d = sqrtf(dx * dx + dz * dz);
        if (d > 20.0f) {
            s = 4.5f;
            heading(m, m->vx * 0.85f + dx / d * s * 0.15f, m->vz * 0.85f + dz / d * s * 0.15f);
            go(m, m->e.x + m->vx, m->e.z + m->vz);
        } else {
            m->vx = m->vz = 0;
        }
        m->e.y = floorAt(m->e.x);
        break;
    }
    case HOP:
        if (m->wait == 0 && m->vy == 0.0f && m->e.y <= 0.0f) {
            m->vy = 6.0f;
            heading(m, m->e.x < 175.0f || (m->e.x < 185.0f && rnd() % 2) ? 1.5f : -1.5f, 1.0f);
        }
        if (m->vy != 0.0f || m->e.y > 0.0f) {
            m->e.y += m->vy;
            m->vy -= 0.4f;
            if (m->e.x + m->vx > 165.0f && m->e.x + m->vx < 195.0f) {
                m->e.x += m->vx;
            }
            if (m->e.y <= 0.0f) {
                m->e.y = m->vy = 0.0f;
                m->wait = 40;
            }
        }
        break;
    case WARP:
        m->e.x += 1.5f;
        if (f % 300 == 299) {
            m->e.x = -390.0f + (float)(rnd() % 40);
            m->e.z = m->e.z < 0 ? 200.0f : -200.0f;
            m->warps++;
        }
        if (m->e.x > -240.0f) {
            m->wait = 20;
            m->e.x = -240.0f;
        }
        break;
    case HIDE:
        if (f % 240 == 0) {
            m->e.status |= PORT_NPC_HIDDEN;
        } else if (f % 240 == 20) {
            m->e.z = m->e.z > 200.0f ? 100.0f : 300.0f;
            m->warps++;
        } else if (f % 240 == 40) {
            m->e.status &= ~PORT_NPC_HIDDEN;
        }
        break;
    case STAND:
        snprintf(m->e.anim, sizeof(m->e.anim), "S_1");
        break;
    case TURN:
        m->e.dir = fmodf(m->e.dir + 5.0f, 360.0f);
        break;
    case POSE:
        snprintf(m->e.anim, sizeof(m->e.anim), "T_%ld", f / 90 % 4);
        break;
    case MORTAL:
        m->life = (m->life + 1) % 600;
        m->e.status = m->life > 400 ? PORT_NPC_DEAD : 0;
        if (m->life == 460 || m->life == 0) {
            m->here = m->life == 0;
            m->warps++;
            m->e.x = 300.0f - (float)(rnd() % 100);
        }
        if (m->life < 400) {
            m->e.x += m->life / 100 % 2 ? -1.0f : 1.0f;
        }
        m->e.y = floorAt(m->e.x);
        break;
    default: /* SPAWN: a thrown one, under a new name each time */
        m->life = (m->life + 1) % 200;
        if (m->life == 0) {
            snprintf(m->e.name, sizeof(m->e.name), "made_%ld", f);
            m->e.x = -380.0f;
            m->e.z = 300.0f;
            m->here = 1;
            m->warps++;
        } else if (m->life == 150) {
            m->here = 0;
            m->warps++;
        }
        m->e.x += 1.0f;
        break;
    }
}

/* ---- the line ---- */

typedef struct Line {
    const char* name;
    int ws;
    int rtt, jitter, loss, stall; /* ms, ms, percent, 1: 2 s of nothing every 30 s */
    int parts;
    double most;  /* corrections over 6 units a minute an NPC, at most (the plan's; 1 more for each stall) */
    int pairs;    /* the host draws every other frame ("keep game speed" on a slow phone): its frames come in twos */
} Line;

typedef struct Packet {
    double due;
    int kind; /* 0 free, 1 Mario's place, 2 a list's part */
    uint32_t ms;
    uint32_t number, part, parts, n;
    PortNpcPlace e[PORT_NPC_LIST_MAX];
} Packet;

#define QUEUE 512
static Packet sQ[QUEUE];
static double sWsLast;

static int stalled(const Line* l, double t) {
    return l->stall && fmod(t, 30000.0) >= 28000.0;
}

static Packet* sendPacket(const Line* l, double t) {
    static Packet lost;
    double due = t + l->rtt / 2.0 + frnd() * l->jitter;
    const int gone = (int)(rnd() % 100) < l->loss;
    int i;
    if (!l->ws && l->jitter > 10 && rnd() % 100 < 2) {
        due += 60.0 + frnd() * 100.0; /* (overtaken by the next ones) */
    }
    if (l->ws) {
        /* a stream: a lost piece comes again a round trip and a bit later, and everything after it waits */
        if (gone) {
            due += l->rtt + 50.0;
        }
        if (stalled(l, t)) {
            due = (floor(t / 30000.0) + 1.0) * 30000.0 + l->rtt / 2.0;
        }
        due = due < sWsLast ? sWsLast : due;
        sWsLast = due;
    } else if (gone || stalled(l, t)) {
        return &lost;
    }
    for (i = 0; i < QUEUE; i++) {
        if (sQ[i].kind == 0) {
            sQ[i].due = due;
            return &sQ[i];
        }
    }
    printf("FAIL the test's queue is full\n");
    exit(1);
}

#define KEEP 1024 /* host frames kept, to know where it had each */
typedef struct Truth {
    float p[3];
    unsigned warps;
    int here, hidden;
    char name[32];
} Truth;
static Truth sTruth[KEEP][NPCS];
static uint32_t sTruthMs[KEEP];

/* where the host had NPC i at its time at (or NULL: not kept), how fast, and near a script's move or not */
static const Truth* truthAt(long frame, uint32_t at, int i, float p[3], float* pace, int* odd) {
    long f;
    int k;
    for (f = frame; f > frame - KEEP + 20 && f > 20; f--) {
        if ((int32_t)(sTruthMs[f % KEEP] - at) <= 0) {
            const Truth *a = &sTruth[f % KEEP][i], *b = &sTruth[(f + (f < frame)) % KEEP][i];
            const uint32_t gap = sTruthMs[(f + 1) % KEEP] - sTruthMs[f % KEEP];
            float t = f < frame && gap > 0 && gap < 1000 ? (float)(at - sTruthMs[f % KEEP]) / (float)gap : 0.0f;
            long g;
            *odd = 0;
            for (g = f - 12; g <= f + 12 && g <= frame; g++) {
                *odd |= sTruth[g % KEEP][i].warps != a->warps;
            }
            t = t > 1.0f ? 1.0f : t;
            for (k = 0; k < 3; k++) {
                p[k] = a->p[k] + (b->p[k] - a->p[k]) * t;
            }
            /* (walking: for a tenth of a second before and after) */
            *pace = 1e9f;
            for (g = f - 6; g < f + 6 && g < frame; g++) {
                *pace = fminf(*pace, dist3f(sTruth[g % KEEP][i].p, sTruth[(g + 1) % KEEP][i].p));
            }
            return a;
        }
    }
    return NULL;
}

typedef struct Tally {
    unsigned long walk, still, pops, off6, walled, past, below, frames, wrongLook;
    double offSum, offMost, behind;
    unsigned long behindN;
    unsigned long popsBare; /* pops the caller isn't told of (jumped), so couldn't fold */
    unsigned popsMost;      /* the most of one NPC from one stall to the next */
} Tally;

static double pct(unsigned long a, unsigned long b) {
    return b ? 100.0 * (double)a / (double)b : 0.0;
}

static void lineRun(const Line* l, int seconds, int hostFps) {
    static Mover m[NPCS];
    static PortNpcSmooth s;
    static PortNpcPlace buf[NPCS], last[NPCS];
    static PortNpcPlace parts9[NPC_ROOM], today[NPC_ROOM]; /* as the game does it now: the newest whole list */
    static float todayAt[NPCS][3], wasAt[NPCS][3];
    static int wasOn[NPCS], offNow[NPCS];
    static char wasName[NPCS][32];
    static unsigned wasWarps[NPCS];
    static unsigned popsBy[NPCS]; /* since the last stall began */
    static uint32_t todayGot, todayNo;
    PortNetSmooth mario;
    PortNpcSend send = {0};
    Tally now, old;
    uint32_t number = 100, prevMario = 0, newest = 0;
    const double host0 = 4294900000.0; /* (the host's clock runs over its end in the first minute or so) */
    const double guest0 = 123456.0;
    double t = 0.0, nextHost = 0.0;
    long f = 0;
    unsigned lastSent = 0, lists = 0;
    int lastN = -1, i, k, todayN = 0;
    unsigned long kinds[12] = {0};
    float wallMost = 0.0f, floorMost = 0.0f;
    memset(&now, 0, sizeof(now));
    memset(&old, 0, sizeof(old));
    memset(sQ, 0, sizeof(sQ));
    memset(wasOn, 0, sizeof(wasOn));
    memset(offNow, 0, sizeof(offNow));
    memset(popsBy, 0, sizeof(popsBy));
    memset(sTruth, 0, sizeof(sTruth));
    sWsLast = 0.0;
    todayGot = todayNo = 0;
    portNpcSmoothReset(&s);
    portNetSmoothReset(&mario);
    for (i = 0; i < NPCS; i++) {
        moverInit(&m[i], i);
    }
    while (t < seconds * 1000.0) {
        uint32_t gnow, at;
        double marioOld;
        t += rnd() % 200 == 0 ? 50.0 : 1000.0 / 60.0; /* (now and then a frame that took three) */
        while (nextHost <= t) {
            const uint32_t ms = (uint32_t)(uint64_t)(host0 + nextHost);
            int n = 0;
            f++;
            for (i = 0; i < NPCS; i++) {
                int r;
                for (r = 0; r < 60 / hostFps; r++) {
                    moverStep(&m[i], i, f * (60 / hostFps) + r);
                }
                sTruth[f % KEEP][i].p[0] = m[i].e.x;
                sTruth[f % KEEP][i].p[1] = m[i].e.y;
                sTruth[f % KEEP][i].p[2] = m[i].e.z;
                sTruth[f % KEEP][i].warps = m[i].warps;
                sTruth[f % KEEP][i].here = m[i].here && !(m[i].e.status & PORT_NPC_DEAD);
                sTruth[f % KEEP][i].hidden = (m[i].e.status & PORT_NPC_HIDDEN) != 0;
                memcpy(sTruth[f % KEEP][i].name, m[i].e.name, 32);
                if (m[i].here) {
                    buf[n++] = m[i].e;
                }
            }
            sTruthMs[f % KEEP] = ms;
            if (f % (l->ws ? 3 : sPartsOn ? 1 : 2) == 0) {
                Packet* q = sendPacket(l, nextHost);
                q->kind = 1;
                q->ms = ms;
            }
            if (f % 3 == 0 && portNpcSendDue(&send, n != lastN || memcmp(buf, last, (size_t)n * sizeof(buf[0])) != 0,
                                             (unsigned)f - lastSent, 20, l->ws ? 1 : 2)) {
                const int per = l->parts ? 9 : NPCS, parts = (n + per - 1) / per;
                number++;
                lists++;
                lastSent = (unsigned)f;
                lastN = n;
                memcpy(last, buf, sizeof(buf));
                for (i = 0; i < parts; i++) {
                    const Packet first = {0};
                    Packet* q = sendPacket(l, nextHost);
                    const double due = q->due;
                    const int c = n - i * per < per ? n - i * per : per;
                    int again = rnd() % 100 < 2; /* (come twice) */
                    *q = first;
                    q->due = due;
                    q->kind = 2;
                    q->ms = ms;
                    q->number = number;
                    q->part = (uint32_t)i;
                    q->parts = (uint32_t)parts;
                    q->n = (uint32_t)c;
                    memcpy(q->e, &buf[i * per], (size_t)c * sizeof(buf[0]));
                    if (again && !l->ws) {
                        Packet* w = sendPacket(l, nextHost);
                        const double d = w->due;
                        *w = *q;
                        w->due = d;
                    }
                }
            }
            nextHost += !l->pairs ? 1000.0 / hostFps : f & 1 ? 1.0 : 2000.0 / hostFps - 1.0;
        }
        gnow = (uint32_t)(guest0 + t);
        for (;;) { /* what came, in the order it came */
            int best = -1;
            for (i = 0; i < QUEUE; i++) {
                /* (a stream's come at one moment are in the order they were sent) */
                if (sQ[i].kind != 0 && sQ[i].due <= t &&
                    (best < 0 || sQ[i].due < sQ[best].due ||
                     (sQ[i].due == sQ[best].due && (int32_t)(sQ[i].ms - sQ[best].ms) < 0))) {
                    best = i;
                }
            }
            if (best < 0) {
                break;
            }
            if (sQ[best].kind == 1) {
                if (prevMario == 0 || (int32_t)(sQ[best].ms - prevMario) > 0) {
                    const int apart = prevMario != 0 && sQ[best].ms - prevMario <= 120;
                    portNetSmoothAdd(&mario, gnow, (int32_t)(gnow - (apart ? prevMario : sQ[best].ms)));
                    prevMario = sQ[best].ms;
                }
            } else {
                PortNpcList in = {1, 7, sQ[best].ms, sQ[best].number, sQ[best].part, sQ[best].parts, sQ[best].n, sQ[best].e};
                portNpcSmoothTake(&s, gnow, &in);
                if (newest == 0 || (int32_t)(sQ[best].ms - newest) > 0) {
                    newest = sQ[best].ms;
                }
                /* today's: the whole list only (its parts are one message's packets there) */
                if (sQ[best].number != todayNo) {
                    todayNo = sQ[best].number;
                    todayGot = 0;
                }
                todayGot |= 1u << sQ[best].part;
                memcpy(&parts9[sQ[best].part * 9], sQ[best].e, sQ[best].n * sizeof(buf[0]));
                if (todayGot == (1u << sQ[best].parts) - 1u) {
                    todayN = (int)((sQ[best].parts - 1) * 9 + sQ[best].n);
                    memcpy(today, parts9, sizeof(today));
                }
            }
            sQ[best].kind = 0;
        }
        portNetSmoothCalm(&mario, sPartsOn);
        marioOld = portNetSmoothStep(&mario, gnow, 400, 0);
        at = gnow - (uint32_t)(int32_t)marioOld;
        portNpcSmoothFrame(&s, gnow, at, roomClear, NULL);
        if (t < 3000.0) {
            continue;
        }
        if (stalled(l, t)) {
            memset(popsBy, 0, sizeof(popsBy));
        }
        at = s.at; /* (later than Mario where the lists need it) */
        now.behind += (double)(int32_t)((uint32_t)(uint64_t)(host0 + t) - at);
        now.behindN++;
        for (i = 0; i < NPCS; i++) {
            float p[3], pace;
            int odd, on;
            const PortNpcDraw* d;
            const Truth* tr = truthAt(f, at, i, p, &pace, &odd);
            const int inStall = (int32_t)(at - newest) > 0 && (int32_t)(at - newest) > PORT_NPC_CARRY_MS;
            const int nearStall = l->stall && (fmod(t, 30000.0) >= 28000.0 || fmod(t, 30000.0) < 1000.0);
            if (tr == NULL) {
                continue;
            }
            d = portNpcSmoothFind(&s, tr->name);
            on = d != NULL && d->state == PORT_NPC_SHOWN && !d->hidden && strcmp(wasName[i], tr->name) == 0;
            if (d != NULL && d->state == PORT_NPC_SHOWN && !d->hidden) {
                const float q[3] = {d->x, d->y, d->z};
                CHECK(isfinite(d->x) && isfinite(d->y) && isfinite(d->z) && isfinite(d->dir));
                now.walled += depth(d->x, d->z) > 0.5f;
                wallMost = fmaxf(wallMost, depth(d->x, d->z));
                floorMost = fmaxf(floorMost, fminf(floorAt(d->x), p[1]) - d->y);
                now.below += d->y < floorAt(d->x) - 3.0f && d->y < p[1] - 3.0f; /* (over a slope's edge the line sags) */
                if (on && wasOn[i]) {
                    const float went = dist3f(q, wasAt[i]);
                    const int calm = !odd && tr->here && !tr->hidden;
                    now.frames++;
                    if (went > 30.0f && !odd && wasWarps[i] == tr->warps) {
                        now.pops++;
                        now.popsBare += !d->jumped;
                        popsBy[i]++;
                        now.popsMost = popsBy[i] > now.popsMost ? popsBy[i] : now.popsMost;
                    }
                    if (calm && pace > 1.0f && !nearStall && !inStall) {
                        now.walk++;
                        now.still += went < 0.25f * pace;
                    }
                    /* (long after the newest list: it must stand, near where the host last had it) */
                    if ((int32_t)(at - newest) > PORT_NPC_CARRY_MS + 1000 && went > 0.1f) {
                        now.past++;
                    }
                    if (calm && !nearStall) {
                        const double off = dist3f(q, p);
                        now.offSum += off;
                        now.offMost = off > now.offMost ? off : now.offMost;
                        if (off > 6.0) {
                            now.off6 += !offNow[i];
                            kinds[kKind[i]] += !offNow[i];
                            offNow[i] = 1;
                        } else if (off < 3.0) {
                            offNow[i] = 0;
                        }
                    }
                }
                memcpy(wasAt[i], q, sizeof(q));
                memcpy(wasName[i], tr->name, 32);
                wasWarps[i] = tr->warps;
                wasOn[i] = 1;
            } else {
                wasOn[i] = 0;
            }
            /* today's way: put at the newest list's place */
            for (k = 0; k < todayN; k++) {
                if (strcmp(today[k].name, tr->name) == 0) {
                    const float q[3] = {today[k].x, today[k].y, today[k].z};
                    const float went = dist3f(q, todayAt[i]);
                    if (!odd && tr->here && pace > 1.0f && !nearStall) {
                        old.walk++;
                        old.still += went < 0.25f * pace;
                        old.pops += went > 30.0f;
                    }
                    memcpy(todayAt[i], q, sizeof(q));
                }
            }
        }
    }
    printf("%-22s %4.0f ms late | still while walking %5.2f%% (today %4.1f%%) | pops %lu (today %lu) | off by over 6: "
           "%.2f a minute an NPC, mean %.2f, most %.0f | in a wall %lu, under the floor %lu, moving on %lu | corrections seen %.2f a minute an NPC, jumps %u | "
           "%.1f lists/s\n",
           l->name, now.behind / (double)now.behindN, pct(now.still, now.walk), pct(old.still, old.walk), now.pops, old.pops,
           (double)now.off6 * 60.0 / seconds / NPCS, now.offSum / (double)now.frames, now.offMost, now.walled, now.below,
           now.past, (double)s.corrected * 60.0 / seconds / NPCS, s.jumps, (double)lists / seconds);
    printf("    deepest in a wall %.2f under the floor %.2f; off by over 6, by kind", (double)wallMost, (double)floorMost);
    for (i = 0; i < 12; i++) {
        printf(" %lu", kinds[i]);
    }
    printf("\n");
    CHECK(now.walk > 1000);
    CHECK(pct(now.still, now.walk) < (l->loss ? 5.0 : 2.0));
    /* (a host at 30 frames makes 10 lists a second: two or three lost in a row are longer than an NPC is carried on,
       and with a wall in the way of the correction it is shown there at once. One in 100 s for all of them) */
    CHECK(l->stall || now.pops <= (hostFps < 60 ? (unsigned long)seconds / 100 + 1 : 0u));
    CHECK(now.popsMost <= 1); /* (one a stall, for each NPC: it went on on the host meanwhile) */
    CHECK(now.popsBare == 0);
    CHECK((double)s.corrected * 60.0 / seconds / NPCS <= l->most + (l->stall ? 2.0 : 0.0)); /* (two stalls a minute) */
    CHECK(now.walled == 0);
    CHECK(now.below == 0);
    CHECK(now.past == 0);
    CHECK(old.still * 2 > old.walk); /* (the test sees what players see today) */
}

/* a room where nobody moves: no more lists than today */
static void stillRoom(void) {
    PortNpcSend send = {0};
    int f, sent = 0;
    for (f = 0; f < 60; f++) { /* (settled) */
        portNpcSendDue(&send, 0, 3, 20, 2);
    }
    {
        unsigned last = 0;
        int old = 0;
        unsigned oldLast = 0;
        for (f = 0; f < 6000; f += 3) {
            if (portNpcSendDue(&send, 0, (unsigned)f - last, 20, 2)) {
                last = (unsigned)f;
                sent++;
            }
            if ((unsigned)f - oldLast >= 20) {
                oldLast = (unsigned)f;
                old++;
            }
        }
        printf("a still room: %.2f lists a second, today %.2f\n", sent / 100.0, old / 100.0);
        CHECK(sent <= old);
    }
}

/* ---- single cases ---- */

static PortNpcSmooth S;
static uint32_t cNow, cClock, cNumber;

static PortNpcPlace place(const char* name, float x, float y, float z) {
    PortNpcPlace e;
    memset(&e, 0, sizeof(e));
    snprintf(e.name, sizeof(e.name), "%s", name);
    snprintf(e.anim, sizeof(e.anim), "W_1");
    e.x = x;
    e.y = y;
    e.z = z;
    return e;
}

static int give(uint32_t clock, uint32_t number, uint32_t part, uint32_t parts, const PortNpcPlace* e, uint32_t n) {
    const PortNpcList l = {1, 7, clock, number, part, parts, n, e};
    return portNpcSmoothTake(&S, cNow, &l);
}

static void begin(void) {
    portNpcSmoothReset(&S);
    cNow = 5000;
    cClock = 900000;
    cNumber = 10;
}

/* the next list: 50 ms on */
static int next(const PortNpcPlace* e, uint32_t n) {
    cNow += 50;
    cClock += 50;
    cNumber++;
    return give(cClock, cNumber, 0, 1, e, n);
}

static const PortNpcDraw* drawAt(uint32_t at, const char* name) {
    portNpcSmoothFrame(&S, cNow, at, roomClear, NULL);
    return portNpcSmoothFind(&S, name);
}

static int isNear(float a, float b, float by) {
    return fabsf(a - b) <= by;
}

static void cases(void) {
    PortNpcPlace e[3];
    const PortNpcDraw* d;
    int i;
    /* between two lists; the pose at the half; the facing by the short way */
    begin();
    e[0] = place("a", 300, 50, 0);
    e[0].dir = 350;
    next(e, 1);
    e[0].x = 310;
    e[0].dir = 10;
    strcpy(e[0].anim, "R_1");
    next(e, 1);
    d = drawAt(cClock - 30, "a");
    CHECK(d && isNear(d->x, 304, 0.01f) && isNear(d->dir, 358, 0.01f) && !strcmp(d->anim, "W_1"));
    cNow += 10;
    d = drawAt(cClock - 20, "a");
    CHECK(d && isNear(d->x, 306, 0.01f) && isNear(d->dir, 2, 0.01f) && !strcmp(d->anim, "R_1"));
    /* nothing changed for 300 ms, then it sets off: it stood until just now */
    begin();
    e[0] = place("a", 300, 50, 0);
    next(e, 1);
    next(e, 1);
    cNow += 300, cClock += 300, cNumber++;
    e[0].x = 305;
    give(cClock, cNumber, 0, 1, e, 1);
    d = drawAt(cClock - 60, "a");
    CHECK(d && d->x == 300.0f);
    cNow += 35;
    d = drawAt(cClock - 25, "a");
    CHECK(d && isNear(d->x, 302.5f, 0.05f));
    /* carried on for 250 ms at most, then it stands, its pose held; one that stopped isn't carried on at all */
    begin();
    for (i = 0; i < 6; i++) {
        e[0] = place("a", 300.0f + 5.0f * (float)i, 50, 300);
        e[1] = place("b", 300.0f + (i < 4 ? 5.0f * (float)i : 20.0f), 50, 200);
        next(e, 2);
        drawAt(cClock - 40, "a");
    }
    {
        float x = 0, most = 0;
        for (i = 0; i < 180; i++) {
            cNow += 16;
            d = drawAt(S.at + 16, "a");
            CHECK(d && d->x >= x - 0.001f);
            x = d ? d->x : 0;
            if ((int32_t)(S.at - cClock) == 232) {
                CHECK(!d->paused);
                most = x;
            }
        }
        CHECK(most > 340.0f && isNear(x, 345, 0.01f) && d && d->paused); /* (0.1 a ms for 200 ms' worth) */
        d = portNpcSmoothFind(&S, "b");
        CHECK(d && d->x == 320.0f && !d->paused);
    }
    /* towards a wall: it stops there, not in it */
    begin();
    for (i = 0; i < 4; i++) {
        e[0] = place("a", -145.0f + 12.0f * (float)i, 0, 0);
        next(e, 1);
    }
    for (i = 0; i < 40; i++) {
        cNow += 16;
        d = drawAt(cClock + (uint32_t)i * 16, "a");
        CHECK(d && depth(d->x, d->z) <= 0.0f);
    }
    CHECK(d && d->x > -102.0f);
    /* moved by a script: there at once, not before its list, never in between */
    begin();
    e[0] = place("a", 300, 50, -300);
    next(e, 1);
    e[0].z = 300;
    next(e, 1);
    d = drawAt(cClock - 5, "a");
    CHECK(d && d->z == -300.0f && !d->jumped);
    cNow += 10;
    d = drawAt(cClock + 5, "a");
    CHECK(d && d->z == 300.0f && d->jumped);
    /* new to the room: not before its moment; gone: at its moment, for one frame, only by a whole list */
    begin();
    e[0] = place("a", 300, 50, 0);
    e[1] = place("new", 300, 50, 100);
    next(e, 1);
    next(e, 2);
    d = drawAt(cClock - 20, "new");
    CHECK(d && d->state == PORT_NPC_WAIT && d->hidden);
    d = drawAt(cClock + 1, "new");
    CHECK(d && d->state == PORT_NPC_SHOWN && !d->hidden);
    cNow += 50, cClock += 50, cNumber++;
    CHECK(give(cClock, cNumber, 1, 2, e, 1) == 1); /* one part of two: nobody is missing yet */
    cNow += 50, cClock += 50, cNumber++;
    CHECK(give(cClock, cNumber, 0, 2, e, 1) == 1);
    d = drawAt(cClock + 10, "new");
    CHECK(d && d->state == PORT_NPC_SHOWN);
    CHECK(give(cClock, cNumber, 1, 2, NULL, 0) == 1);
    d = drawAt(cClock - 10, "new");
    CHECK(d && d->state == PORT_NPC_SHOWN);
    d = drawAt(cClock + 10, "new");
    CHECK(d && d->state == PORT_NPC_GONE);
    CHECK(drawAt(cClock + 20, "new") == NULL && portNpcSmoothFind(&S, "a") != NULL);
    /* ... and a late list from before doesn't bring it back */
    CHECK(give(cClock - 25, cNumber - 1, 1, 2, &e[1], 1) == 0);
    cClock += 100, cNumber += 2, cNow += 100;
    CHECK(give(cClock, cNumber, 0, 1, e, 1) == 1);
    CHECK(give(cClock - 50, cNumber - 1, 0, 1, e, 2) == 1);
    CHECK(drawAt(cClock + 20, "new") == NULL);
    /* back under the same name elsewhere near: not slid there */
    begin();
    e[0] = place("a", 300, 50, 0);
    e[1] = place("b", 300, 50, 0);
    next(e, 2);
    next(e, 2);
    next(e, 1);
    e[1].z = 60;
    next(e, 2);
    drawAt(cClock - 120, "b");
    d = drawAt(cClock - 10, "b");
    CHECK(d == NULL || d->z == 0.0f || d->state == PORT_NPC_GONE);
    d = drawAt(cClock, "b");
    CHECK(d == NULL || d->z == 60.0f);
    /* dead: at its moment */
    begin();
    e[0] = place("a", 300, 50, 0);
    next(e, 1);
    e[0].status = PORT_NPC_DEAD | 0xFFFFFFF0u;
    next(e, 1);
    CHECK((d = drawAt(cClock - 5, "a")) != NULL && d->state == PORT_NPC_SHOWN);
    CHECK((d = drawAt(cClock, "a")) != NULL && d->state == PORT_NPC_DIED && !d->hidden);
    /* hidden, moved, shown: never seen at the wrong place */
    begin();
    for (i = 0; i < 8; i++) {
        e[0] = place("a", 300, 50, i < 4 ? 0.0f : 80.0f);
        e[0].status = i >= 2 && i < 6 ? PORT_NPC_HIDDEN : 0;
        next(e, 1);
    }
    for (i = 0; i < 40; i++) {
        cNow += 10;
        d = drawAt(cClock - 400 + (uint32_t)i * 10, "a");
        CHECK(d && (d->hidden || d->z == (i < 20 ? 0.0f : 80.0f)));
    }
    /* another room: nothing left, and a list sent before isn't the new room's */
    begin();
    next(e, 1);
    next(e, 1);
    portNpcSmoothRoom(&S);
    CHECK(portNpcSmoothFrame(&S, cNow, cClock, NULL, NULL) == 0);
    CHECK(give(cClock - 50, cNumber - 1, 0, 1, e, 1) == 0);
    CHECK(next(e, 1) == 1 && drawAt(cClock - 60, "a") != NULL);
    /* another owner, another session: their own numbers count from the first */
    {
        PortNpcList l = {2, 7, 77, 1, 0, 1, 1, e};
        CHECK(portNpcSmoothTake(&S, cNow, &l) == 1);
        l.session = 8, l.clock = 55;
        CHECK(portNpcSmoothTake(&S, cNow, &l) == 1);
    }
}

/* A wall check that says the floor's height whatever was asked, as the header lets it: the way free up to sEdge */
static float sEdge;
static int floorClear(void* user, const char* name, const float from[3], float to[3]) {
    int ok = 1;
    (void)user;
    (void)name;
    if (to[0] > sEdge && from[0] <= sEdge) {
        to[2] = from[2] + (to[2] - from[2]) * (sEdge - from[0]) / (to[0] - from[0]);
        to[0] = sEdge;
        ok = 0;
    }
    to[1] = floorAt(to[0]);
    return ok;
}

/* One that walks at height y along x (2 a frame) from x0, turns round while four lists are lost, and whose lists end at
   last: the lowest and highest it was drawn over the height the lists have it at */
static void heightRun(float x0, float y, int onFloor, float* least, float* most) {
    int i;
    begin();
    *least = 1e9f;
    *most = -1e9f;
    for (i = 0; i < 260; i++) {
        const PortNpcDraw* d;
        cNow += 16;
        if (i % 3 == 0) {
            const float x = x0 + 2.0f * (float)(i < 60 ? i : 120 - i);
            PortNpcPlace e = place("a", x, onFloor ? floorAt(x) : y, 200);
            cNumber++;
            if (!(i >= 60 && i < 72) && i < 180) {
                give(900000u + (uint32_t)i * 16u, cNumber, 0, 1, &e, 1);
            }
        }
        portNpcSmoothFrame(&S, cNow, 900000u + (uint32_t)i * 16u - 60u, floorClear, NULL);
        d = portNpcSmoothFind(&S, "a");
        if (d != NULL) {
            const float over = d->y - (onFloor ? floorAt(d->x) : y);
            *least = fminf(*least, over);
            *most = fmaxf(*most, over);
        }
    }
    CHECK(S.corrected > 0); /* (it did have something to ease) */
}

/* the floor a wall check speaks of holds an NPC up, and does nothing else */
static void heights(void) {
    float least, most;
    int i;
    sEdge = 1e9f;
    heightRun(-100, 60, 0, &least, &most); /* flying */
    CHECK(least > -0.01f && most < 0.01f);
    heightRun(-100, 200, 0, &least, &most); /* ... high up */
    CHECK(least > -0.01f && most < 0.01f);
    heightRun(-100, -40, 0, &least, &most); /* in the ground */
    CHECK(least > -0.01f && most < 0.01f);
    sEdge = 15.0f; /* ... and flying with a wall where it turns */
    heightRun(-100, 60, 0, &least, &most);
    CHECK(least > -0.01f && most < 0.01f);
    sEdge = 1e9f;
    heightRun(140, 0, 1, &least, &most); /* walking, up a slope: never far in it, and not left over it */
    CHECK(least > -3.0f && most < 6.0f);
    /* coming to a slope when the lists end: carried on up it, not into it */
    begin();
    for (i = 0; i < 6; i++) {
        PortNpcPlace e = place("a", 170.0f + 6.0f * (float)i, 0, 200);
        next(&e, 1);
    }
    for (i = 0; i < 30; i++) {
        cNow += 16;
        portNpcSmoothFrame(&S, cNow, cClock + (uint32_t)i * 16u, floorClear, NULL);
    }
    CHECK(portNpcSmoothFind(&S, "a")->x > 215.0f && portNpcSmoothFind(&S, "a")->y >= floorAt(portNpcSmoothFind(&S, "a")->x) - 0.01f);
}

/* dead when the session, the owner or the clock begins again: dead until the new lists say otherwise */
static void deadStays(void) {
    int how, i;
    for (how = 0; how < 3; how++) {
        PortNpcPlace e[2];
        PortNpcList l = {how == 0 ? 2 : 1, how == 1 ? 8 : 7, 500, 1, 0, 2, 1, e};
        const PortNpcDraw* d;
        begin();
        e[0] = place("live", 300, 50, 0);
        e[1] = place("dead", 300, 50, 100);
        for (i = 0; i < 4; i++) {
            e[1].status = i > 1 ? PORT_NPC_DEAD : 0;
            next(e, 2);
            d = drawAt(cClock, "dead");
            CHECK(d && d->state == (i > 1 ? PORT_NPC_DIED : PORT_NPC_SHOWN));
        }
        for (i = 0; i < 10; i++) { /* (its part never comes) */
            cNow += 50, l.clock += 50, l.number++;
            portNpcSmoothTake(&S, cNow, &l);
            d = drawAt(how == 2 && i < 2 ? cClock : l.clock, "dead");
            CHECK(d && d->state == PORT_NPC_DIED);
        }
        CHECK(S.clocks == 1);
        cNow += 50, l.clock += 50, l.number++, l.part = 1, l.e = &e[1];
        e[1].status = 0;
        portNpcSmoothTake(&S, cNow, &l);
        d = drawAt(l.clock, "dead");
        CHECK(d && d->state == PORT_NPC_SHOWN);
    }
}

/* the room is player 3's: drawn at the moment of that player's own clock; by the lists' own when given another's */
static void otherOwner(void) {
    int i, wrong;
    for (wrong = 0; wrong < 2; wrong++) {
        const PortNpcDraw* d = NULL;
        begin();
        for (i = 0; i < 240; i++) {
            const uint32_t clock = 77000000u + (uint32_t)i * 16u;
            cNow += 16;
            if (i % 3 == 0) {
                const PortNpcPlace e = place("a", -390.0f + (float)i, 0, 390);
                const PortNpcList l = {3, 7, clock, ++cNumber, 0, 1, 1, &e};
                portNpcSmoothTake(&S, cNow, &l);
            }
            d = drawAt(wrong ? 900000u + (uint32_t)i * 16u : clock - 75u, "a");
        }
        CHECK(S.own == wrong);
        CHECK(d && isNear(d->x, -390.0f + 239.0f - (wrong ? 150.0f : 75.0f) / 16.0f, 1.0f));
    }
}

/* the owner's clock begins again, goes back, or far ahead; Mario's is right or wrong meanwhile */
static void clocks(void) {
    static const int32_t kLeap[] = {-900000, -60000, -3000, 20000, 3600000, 2000000000};
    size_t k;
    for (k = 0; k < sizeof(kLeap) / sizeof(kLeap[0]); k++) {
        int mode;
        for (mode = 0; mode < 3; mode++) { /* 0: Mario's clock leaps too; 1: it never does; 2: one bad list only */
            PortNpcPlace e;
            float x = 0, most = 0;
            int i, lost = 0;
            uint32_t base = 0;
            begin();
            for (i = 0; i < 1200; i++) {
                const PortNpcDraw* d;
                cNow += 16;
                if (i == 400 && mode != 2) {
                    cNumber = k & 1 ? 1 : cNumber;
                    base = (uint32_t)kLeap[k];
                }
                if (i % 3 == 0) {
                    const uint32_t clock = 900000u + (uint32_t)i * 16u + base;
                    e = place("a", 250.0f + (float)fabs(fmod(i * 1.5, 280.0) - 140.0), 50, 0);
                    e.y = floorAt(e.x);
                    cNumber++;
                    give(mode == 2 && i == 402 ? clock + (uint32_t)kLeap[k] : clock, cNumber, 0, 1, &e, 1);
                }
                d = drawAt(900000u + (uint32_t)i * 16u - 60u + (mode == 0 ? base : 0u), "a");
                lost += d == NULL || d->state != PORT_NPC_SHOWN;
                if (d != NULL && i > 0) {
                    const float went = fabsf(d->x - x);
                    most = went > most && i > 10 ? went : most;
                    x = d->x;
                }
            }
            if (lost > 0 || most > 30.0f || S.own != (mode == 1)) {
                printf("  clock by %d, mode %d: %d frames without it, most %.1f in a frame, own clock %d\n", (int)kLeap[k],
                       mode, lost, most, S.own);
            }
            CHECK(lost == 0);
            CHECK(most <= 30.0f);
            CHECK(S.own == (mode == 1)); /* (Mario's clock wrong for good: the lists' own) */
        }
    }
    /* the lists at nought */
    begin();
    {
        PortNpcPlace e = place("a", 300, 50, 0);
        CHECK(give(0, 0, 0, 1, &e, 1) == 1 && give(0, 0, 0, 1, &e, 1) == 0 && give(0, 1, 0, 1, &e, 1) == 0);
        CHECK(drawAt(0, "a") != NULL && drawAt(0xFFFFFFFFu, "a") != NULL);
    }
}

/* the owner's Mario stands still: his clock is put where the line wants it at once (nobody sees it on him). An enemy
   that runs meanwhile neither hops on nor is thrown back */
static void stillMario(int step) {
    float x = 0, most = 0, least = 1e9f;
    int32_t asked = 0;
    int i;
    begin();
    for (i = 0; i < 60 * 12; i++) {
        const uint32_t t = (uint32_t)(i * 1000.0 / 60.0);
        const PortNpcDraw* d;
        cNow = 5000 + t;
        if (i % 3 == 0) {
            const PortNpcPlace e = place("a", -3000.0f + 4.0f * (float)i, 0, 390);
            cNumber++;
            give(900000 + t - 33, cNumber, 0, 1, &e, 1);
        }
        /* (later by step, then back, every two seconds; never past the newest list) */
        asked = i / 120 % 2 ? 100 + step : 100;
        portNpcSmoothFrame(&S, cNow, 900000 + t - (uint32_t)asked, NULL, NULL); /* (no walls: it runs far) */
        d = portNpcSmoothFind(&S, "a");
        if (i > 60 && d) {
            most = fmaxf(most, d->x - x);
            least = fminf(least, d->x - x);
        }
        x = d ? d->x : x;
    }
    printf("Mario still, his clock %d ms at once: a runner's steps %.2f to %.2f (4 on the host)\n", step, (double)least,
           (double)most);
    CHECK(least > 2.0f && most < 6.0f);
}

/* a short drop of the link, and a pose stopped where it was */
static void keepAndPose(void) {
    PortNpcKeep k = {0};
    PortNpcPose h = {0};
    float clock = 0, shown = 0, was, stood = 0;
    int i;
    CHECK(!portNpcKeep(&k, 100, 1, 0, 0));    /* the owner went to another room: linked, not kept */
    CHECK(portNpcKeep(&k, 1000, 1, 0, 1));    /* down */
    CHECK(portNpcKeep(&k, 9000, 1, 0, 1));
    CHECK(portNpcKeep(&k, 9016, 1, 0, 0));    /* up again, no word of the owner's yet */
    CHECK(portNpcKeep(&k, 10900, 1, 0, 0));
    CHECK(!portNpcKeep(&k, 11100, 1, 0, 0));  /* none came: it isn't here */
    CHECK(!portNpcKeep(&k, 11200, 1, 0, 0));
    CHECK(portNpcKeep(&k, 0xFFFFF000u, 1, 0, 1) && portNpcKeep(&k, 0x00000100u, 1, 0, 1)); /* (the clock goes round) */
    CHECK(!portNpcKeep(&k, 0x00000200u, 1, 1, 1)); /* the seat's time is over: this game's room now */
    CHECK(portNpcKeep(&k, 0x00000300u, 1, 0, 1));
    CHECK(!portNpcKeep(&k, 0x00000300u + PORT_NPC_KEEP_MS, 1, 0, 1));
    CHECK(!portNpcKeep(&k, 0x00010000u, 0, 0, 1)); /* nobody followed */
    /* the game's clock of a pose: the frames since a moment, which setting it moves (animPoseMain) */
    for (i = 0; i < 300; i++) {
        const int hold = i >= 100 && i < 200;
        float set;
        clock += 1.0f;
        was = shown;
        set = portNpcPoseFrame(&h, hold, was);
        clock = set >= 0.0f ? set : clock;
        shown = clock;
        stood = i == 100 ? was : stood;
        CHECK(hold ? shown == stood : fabsf(shown - was - 1.0f) < 0.01f);
    }
}

/* ---- nonsense ---- */

static float badFloat(void) {
    static const uint32_t k[] = {0x7F800000u, 0xFF800000u, 0x7FC00000u, 0x7F7FFFFFu, 0x00000001u, 0x49742400u, 0xC974241Fu};
    float f;
    uint32_t u = rnd() % 3 ? k[rnd() % 7] : rnd();
    memcpy(&f, &u, 4);
    return f;
}

static int badClear(void* user, const char* name, const float from[3], float to[3]) {
    (void)user;
    (void)from;
    if (strlen(name) > 31) {
        abort();
    }
    if (rnd() % 4 == 0) {
        to[rnd() % 3] = badFloat();
    }
    return (int)(rnd() % 2);
}

/* The lists need more time than Mario's own places: drawn later than asked, by no more than 60 ms and never at once;
   no later at all when Mario is late enough himself; and the next room of the same owner's goes on with it */
static void listsLater(void) {
    PortNpcPlace e[1];
    int f, most = 0, room;
    float wasX = 0.0f, stepMost = 0.0f, stepLeast = 1e9f;
    begin();
    e[0] = place("a", -380, 0, 380);
    for (room = 0; room < 2; room++) {
        for (f = 1; f <= 240; f++) {
            const PortNpcDraw* d;
            cNow += f % 3 == 0 ? 16 : 17;
            cClock += f % 3 == 0 ? 16 : 17;
            e[0].x += 2.0f;
            if (f % 3 == 0) {
                give(cClock - 80, ++cNumber, 0, 1, e, 1); /* (80 ms on the way, the place of then) */
            }
            if (f < 3) {
                continue;
            }
            d = drawAt(cClock - 90, "a"); /* (Mario: 90 ms late; the lists need 80 + 50) */
            CHECK(S.later >= 0 && S.later <= 60);
            CHECK((int32_t)(cClock - 90 - S.at) >= 0);
            most = S.later > most ? S.later : most;
            if (d != NULL && f > 10) {
                stepMost = fmaxf(stepMost, d->x - wasX);
                stepLeast = fminf(stepLeast, d->x - wasX);
            }
            wasX = d != NULL ? d->x : wasX;
        }
        CHECK(S.later > 5 && S.later < 40);
        if (room == 0) {
            const int was = S.need.n;
            portNpcSmoothRoom(&S);
            CHECK(was > 12 && S.need.n == was && !S.lost);
            e[0].x = -380.0f;
        }
    }
    CHECK(stepLeast > 1.2f && stepMost < 2.8f); /* (2 a frame on the host) */
    for (f = 0; f < 240; f++) {
        cNow += 17;
        cClock += 17;
        if (f % 3 == 0) {
            give(cClock - 80, ++cNumber, 0, 1, e, 1);
        }
        drawAt(cClock - 200, "a");
    }
    CHECK(S.later == 0);
    printf("lists every 50 ms, Mario every frame: drawn up to %d ms later than him, steps %.2f to %.2f (2 on the host)\n", most,
           (double)stepLeast, (double)stepMost);
}

static void nonsense(long count) {
    static PortNpcPlace e[PORT_NPC_LIST_MAX + 1];
    long i, taken = 0, frames = 0;
    uint32_t now = 0, clock = 0, number = 0;
    int j, k;
    portNpcSmoothReset(&S);
    for (i = 0; i < count; i++) {
        PortNpcList l;
        const int wild = rnd() % 8 == 0;
        now += rnd() % 40;
        clock += rnd() % 60;
        number += rnd() % 3;
        l.owner = rnd() % 5000 ? 1 : (int)(rnd() % 5);
        l.session = rnd() % 5000 ? 1 : rnd();
        l.clock = wild ? rnd() : clock - rnd() % 200;
        l.number = wild && rnd() % 2 ? rnd() : number - rnd() % 4;
        l.parts = rnd() % 50 ? 1 + rnd() % 8 : rnd();
        l.part = rnd() % 50 && l.parts ? rnd() % l.parts : rnd();
        l.n = rnd() % 200 ? rnd() % 10 : rnd() % 10 ? PORT_NPC_LIST_MAX : rnd();
        l.e = rnd() % 1000 ? e : NULL;
        for (j = 0; j < (l.n < 64 ? (int)l.n : 64); j++) {
            snprintf(e[j].name, sizeof(e[j].name), "n%u", rnd() % (wild ? 100000u : 70u));
            if (rnd() % 64 == 0) {
                memset(e[j].name, (int)(rnd() % 256), 32); /* (no end) */
            }
            memset(e[j].anim, (int)(rnd() % 256), 32);
            memset(e[j].model, (int)(rnd() % 256), 32);
            e[j].x = (float)(rnd() % 800) - 400.0f;
            e[j].y = (float)(rnd() % 100);
            e[j].z = (float)(rnd() % 800) - 400.0f;
            e[j].dir = (float)(rnd() % 720) - 360.0f;
            e[j].status = rnd() % 4 ? 0 : rnd();
            if (rnd() % 200 == 0) {
                (&e[j].x)[rnd() % 4] = badFloat();
            }
        }
        taken += portNpcSmoothTake(&S, now, &l);
        if (rnd() % 100000 == 0) {
            portNpcSmoothRoom(&S);
        }
        if (rnd() % 4 == 0) {
            int shown;
            frames++;
            shown = portNpcSmoothFrame(&S, now, rnd() % 100 ? clock - 100 : rnd(), rnd() % 2 ? badClear : NULL, NULL);
            CHECK(shown >= 0 && shown <= PORT_NPC_SLOTS);
            for (j = 0; j < PORT_NPC_SLOTS; j++) {
                const PortNpcDraw* d = &S.draw[j];
                if (d->state == PORT_NPC_NONE) {
                    continue;
                }
                if (!(fabsf(d->x) < 1.1e6f && fabsf(d->y) < 1.1e6f && fabsf(d->z) < 1.1e6f && isfinite(d->dir)) ||
                    strlen(d->name) > 31 || strlen(d->anim) > 31 || strlen(d->model) > 31 || d->name[0] == '\0') {
                    CHECK(!"a value of nonsense drawn");
                    return;
                }
            }
        }
    }
    printf("nonsense: %ld messages, %ld taken, %ld frames drawn; dropped: form %u, value %u, twice %u, old %u, clock %u; "
           "%u clocks begun again\n",
           count, taken, frames, S.why[0], S.why[1], S.why[2], S.why[3], S.why[4], S.clocks);
    /* and a good owner is followed again at once after it */
    for (k = 0; k < 20; k++) {
        PortNpcPlace g = place("good", 10.0f * (float)k, 0, 200);
        PortNpcList l = {3, 99, 5000u + 50u * (uint32_t)k, 1u + (uint32_t)k, 0, 1, 1, &g};
        now += 50;
        CHECK(portNpcSmoothTake(&S, now, &l) == 1);
        portNpcSmoothFrame(&S, now, 5000u + 50u * (uint32_t)k - 60u, NULL, NULL);
    }
    CHECK(portNpcSmoothFind(&S, "good") != NULL && portNpcSmoothFrame(&S, now, 5890, NULL, NULL) == 1);
}

int main(int argc, char** argv) {
    static const Line kLines[] = {
        {"Good, UDP", 0, 40, 4, 0, 0, 1, 0, 0},         {"Good, relay", 1, 40, 4, 0, 0, 1, 0, 0},
        {"Far, UDP", 0, 150, 20, 5, 0, 1, 1, 0},        {"Far, relay", 1, 150, 20, 5, 0, 1, 2, 0},
        {"Stall, UDP", 0, 150, 20, 5, 1, 1, 1, 0},      {"Stall, relay", 1, 150, 20, 5, 1, 1, 2, 0},
        {"Good, UDP, in pairs", 0, 40, 4, 0, 0, 1, 0, 1}, {"Good, relay, in pairs", 1, 40, 4, 0, 0, 1, 0, 1},
        {"Far, UDP, in pairs", 0, 150, 20, 5, 0, 1, 1, 1}, {"Far, relay, in pairs", 1, 150, 20, 5, 0, 1, 2, 1},
    };
    const int seconds = argc > 1 ? atoi(argv[1]) : 120;
    const uint32_t seed = argc > 3 ? (uint32_t)atol(argv[3]) : 12345u;
    sPartsOn = getenv("PARTS_OFF") == NULL;
    size_t i;
    for (i = 0; i < sizeof(kLines) / sizeof(kLines[0]); i++) {
        sSeed = seed + (uint32_t)i;
        sAsked = 0;
        lineRun(&kLines[i], seconds, 60);
        printf("    (walls asked %.0f times a second for %d NPCs)\n", (double)sAsked / seconds, NPCS);
        /* (once a list for each at most, and the few being corrected) */
        CHECK((double)sAsked / seconds < 20.0 * NPCS);
    }
    {
        const Line slow = {"Far, UDP, host at 30", 0, 150, 20, 5, 0, 1, 12, 0}; /* (the plan's are for 60) */
        sSeed = seed + 99u;
        lineRun(&slow, seconds, 30);
    }
    stillRoom();
    cases();
    heights();
    deadStays();
    otherOwner();
    clocks();
    stillMario(30);
    stillMario(90);
    stillMario(200);
    keepAndPose();
    listsLater();
    nonsense(argc > 2 ? atol(argv[2]) : 1000000);
    printf("npc_smooth_test: %s\n", sFailures ? "FAILED" : "ok");
    return sFailures != 0;
}
