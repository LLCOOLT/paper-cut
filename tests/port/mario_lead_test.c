/* Host unit test for the online guest who plays Mario without the wait (port/include/port/mario_lead_core.h): both
 * sides of the core over a made-up bad link, in a made-up room, with a stand-in for Mario that walks and jumps by the
 * game's own numbers (2.25 units a frame, marioJumpData's curves). No game, no network, no game data.
 *
 *   clang -Iport/include tests/port/mario_lead_test.c port/src/common/mario_lead_core_pc.c
 *         port/src/common/net_smooth_pc.c port/src/common/seen_past_pc.c -o mario_lead_test
 *   mario_lead_test [seed]     prints the numbers of design section 10's "Proof" a core alone can show */
#include "port/mario_lead.h"
#include "port/mario_lead_core.h"
#include "port/seen_past.h"

#include "../../port/src/common/mario_lead_rooms.inc"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int sFailures, sChecks;
#define CHECK(c)                                                                  \
    do {                                                                          \
        sChecks++;                                                                \
        if (!(c)) {                                                               \
            sFailures++;                                                          \
            printf("%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c);          \
        }                                                                         \
    } while (0)

/* the enemies judged where the guest saw them, as statesync_room_pc.c does it for every seat */
typedef struct Rewind { PortSeenPast past; PortSeenLag seat; uint32_t now; int lag; } Rewind;
static void rewindRecord(Rewind* r, uint32_t now, const PortSeenFoe* foe, int n) { portSeenPastRecord(&r->past, now, 1, foe, n); }
static int rewindBegin(Rewind* r, const PortMarioHost* h, uint32_t now) {
    r->now = now; r->lag = portSeenLag(&r->seat, now, portMarioHostSeen(h), h->epoch);
    return r->lag > 0;
}
static int rewindPlace(const Rewind* r, const PortSeenFoe* today, PortSeenFoe* out) {
    *out = *today;
    return portSeenPlace(&r->past, r->now, r->lag, today, out->p);
}

static uint32_t sRand = 1;
static uint32_t rnd(void) {
    sRand ^= sRand << 13;
    sRand ^= sRand >> 17;
    sRand ^= sRand << 5;
    return sRand;
}
static float frnd(float a, float b) { return a + (b - a) * (float)(rnd() & 0xFFFFFF) / (float)0x1000000; }

/* ---- the room ---- */

typedef struct Floor { float x0, x1, z0, z1, y; uint32_t name; int still; } Floor;
typedef struct Wall { float x0, x1, z0, z1, y0, y1; } Wall;
typedef struct Room { Floor f[16]; Wall w[16]; int nf, nw; } Room;

static int roomFloor(void* ctx, float x, float y, float z, float up, float down, PortMarioFloor* out) {
    const Room* r = ctx;
    int i, any = 0;
    for (i = 0; i < r->nf; i++) {
        const Floor* f = &r->f[i];
        if (x >= f->x0 && x <= f->x1 && z >= f->z0 && z <= f->z1 && f->y <= y + up && f->y >= y - down &&
            (!any || f->y > out->y)) {
            out->y = f->y;
            out->name = f->name;
            out->still = f->still;
            any = 1;
        }
    }
    return any;
}
static int roomWall(void* ctx, const float a[3], const float b[3]) {
    const Room* r = ctx;
    int i, k;
    for (i = 0; i < r->nw; i++) {
        const Wall* w = &r->w[i];
        const float lo[3] = {w->x0, w->y0, w->z0}, hi[3] = {w->x1, w->y1, w->z1};
        float t0 = 0.0f, t1 = 1.0f;
        for (k = 0; k < 3; k++) {
            const float d = b[k] - a[k];
            if (fabsf(d) < 1e-6f) {
                if (a[k] < lo[k] || a[k] > hi[k]) t0 = 2.0f;
            } else {
                float u = (lo[k] - a[k]) / d, v = (hi[k] - a[k]) / d;
                if (u > v) { const float s = u; u = v; v = s; }
                t0 = u > t0 ? u : t0;
                t1 = v < t1 ? v : t1;
            }
        }
        if (t0 <= t1) return 1;
    }
    return 0;
}
static void addFloor(Room* r, float x0, float x1, float z0, float z1, float y) {
    const Floor f = {x0, x1, z0, z1, y, 0x1000u + (uint32_t)r->nf, 1};
    r->f[r->nf++] = f;
}
static void addWall(Room* r, float x0, float x1, float z0, float z1, float y0, float y1) {
    const Wall w = {x0, x1, z0, z1, y0, y1};
    r->w[r->nw++] = w;
}
/* a wide field with a box to jump on, steps, a wall and a pit 50 wide across x = 500..550 */
static void fieldRoom(Room* r) {
    memset(r, 0, sizeof(*r));
    addFloor(r, -500, 500, -200, 200, 0);
    addFloor(r, 550, 1000, -200, 200, 0);
    addFloor(r, -300, -200, -60, 60, 30);
    addWall(r, -300, -200, -60, 60, -10, 30);
    addFloor(r, 100, 160, -200, -100, 8);
    addFloor(r, 160, 260, -200, -100, 16);
    addWall(r, 0, 20, 40, 200, -10, 200);
}

/* ---- a stand-in for Mario ---- */

typedef struct Toy {
    float x, y, z, vy, ay, jy, sy, dir;
    int motion, air, timer, busy, hp;
    uint32_t ground;
    int aWas, para, floated; /* para: Peach's parasol */
    float safe[3];
} Toy;

static void toyJump(Toy* m) {
    m->motion = 3; m->air = 1; m->timer = 0;
    m->vy = 8.0f; m->ay = -0.84f; m->jy = 0.08f; m->sy = -0.02f;
    m->ground = 0;
}
static void toyFall(Toy* m) {
    m->motion = 0xA; m->air = 1;
    m->vy = -0.1f; m->ay = -0.2f; m->jy = 0.024f; m->sy = -0.004f;
    m->ground = 0;
}
/* gate: the guest's question before a new move */
typedef int (*Gate)(void* ctx, int motion);
static void toyStep(Toy* m, const Room* r, const PortMarioPad* pad, float run, int slide, Gate gate, void* ctx) {
    PortMarioFloor f;
    float dx = (float)pad->sx / 72.0f, dz = -(float)pad->sy / 72.0f, len = sqrtf(dx * dx + dz * dz), v;
    int i;
    if (m->busy > 0) {
        if (--m->busy == 0) {
            m->x = m->safe[0]; m->y = m->safe[1]; m->z = m->safe[2];
            m->motion = 0; m->air = 0;
        }
        return;
    }
    if (slide) { m->air = 0; m->motion = 0; return; }
    v = len < 0.1f ? 0.0f : len > 0.7f ? 2.25f * run : 1.0f * run;
    if (v > 0.0f) {
        float nx = m->x + dx / len * v, nz = m->z + dz / len * v;
        const float body = 10.0f;
        m->dir = atan2f(dx, dz) * 57.29578f;
        for (i = 0; i < r->nw; i++) {
            const Wall* w = &r->w[i];
            if (w->y1 <= m->y + (m->air ? 0.0f : 9.0f) || w->y0 >= m->y + 37.0f) continue;
            {
                /* pushed out the shortest way, as the game's walls push */
                const float l = nx - (w->x0 - body), q = w->x1 + body - nx, u = nz - (w->z0 - body), d = w->z1 + body - nz;
                const float ox = l < q ? l : q, oz = u < d ? u : d;
                if (ox <= 0 || oz <= 0) continue;
                if (ox < oz) nx = l < q ? w->x0 - body : w->x1 + body; else nz = u < d ? w->z0 - body : w->z1 + body;
            }
        }
        m->x = nx; m->z = nz;
    }
    if (!m->air) {
        if ((pad->button & 0x100) && !m->aWas && (gate == NULL || gate(ctx, 3))) {
            toyJump(m);
        } else {
            const int want = v > 1.5f ? 2 : v > 0.0f ? 1 : 0;
            if (roomFloor((void*)r, m->x, m->y, m->z, 10.0f, 10.0f, &f)) {
                m->y = f.y; m->ground = f.name;
                if (m->motion != want && (gate == NULL || gate(ctx, want))) m->motion = want;
            } else {
                toyFall(m);
            }
        }
    }
    if (m->air) {
        const float y0 = m->y;
        m->timer++;
        m->jy += m->sy;
        if (m->motion == 0xA && m->jy > 0.0f) m->jy = 0.0f;
        m->ay += m->jy; m->vy += m->ay;
        if (m->motion == 3 && m->vy > 0.0f && m->timer >= 4 && !(pad->button & 0x100)) m->vy -= 0.526f;
        if (m->motion == 3 && m->vy <= 0.0f) toyFall(m);
        if (m->motion == 3 || m->timer == 0) m->floated = 0;
        if (m->para && m->motion == 0xA && m->vy <= -1.0f && (pad->button & 0x100) && ++m->floated <= PORT_PARASOL_FRAMES) { m->vy = -1.0f; m->ay = m->jy = m->sy = 0; }
        else if (m->floated && m->motion == 0xA) { m->vy -= 0.6f; m->floated = 1000; }
        if (m->vy < -18.0f) { m->vy = -18.0f; m->ay = m->jy = m->sy = 0.0f; }
        m->y += m->vy;
        if (m->vy <= 0.0f && roomFloor((void*)r, m->x, y0, m->z, 0.01f, y0 - m->y + 0.01f, &f)) {
            m->y = f.y; m->air = 0; m->motion = 0; m->ground = f.name;
        }
        if (m->y < -150.0f && (gate == NULL || gate(ctx, 0x21))) { m->motion = 0x21; m->busy = 60; m->hp--; }
        if (m->y < -150.0f && m->busy == 0) m->y = -150.0f;
    }
    m->aWas = (pad->button & 0x100) != 0;
}
static PortMarioPlace toyPlace(const Toy* m, float speed) {
    PortMarioPlace p;
    memset(&p, 0, sizeof(p));
    p.x = m->x; p.y = m->y; p.z = m->z; p.vy = m->air ? m->vy : 0.0f; p.speed = speed; p.dir = m->dir;
    p.motion = (uint8_t)m->motion; p.ground = m->ground;
    p.flags = (uint16_t)(m->air ? (m->motion == 3 ? PORT_MARIO_JUMPING : PORT_MARIO_FALLING) : PORT_MARIO_GROUND);
    return p;
}

/* ---- the link ---- */

typedef struct Line { int rtt, jitter, stallEvery, stallMs; float loss, dup; const char* name; int late; } Line;
static const Line kGood = {40, 3, 0, 0, 0.0f, 0.0f, "Good", 0};
static const Line kFar = {150, 20, 0, 0, 0.05f, 0.02f, "Far", 0};
static const Line kStall = {150, 20, 30000, 2000, 0.05f, 0.02f, "Stall", 0};

typedef struct Pkt {
    double at; int kind, dir; /* 0 to the host, 1 to the guest */
    union { struct { uint32_t frame; PortMarioPad rec[8]; } pad; PortMarioSay say; PortMarioWord word; } u;
} Pkt;
#define PKTS 4096

typedef struct Npc { float x, y, z, vx; uint32_t id; int alive; } Npc;

typedef struct Sim {
    Room hostRoom, guestRoom;
    Line line;
    double t, hostNext, guestNext;
    double hostDt, guestDt;
    uint32_t hostClock, guestClock; /* what each clock is ahead of t */
    Pkt q[PKTS]; int nq;
    PortMarioHost h; PortMarioGuest g; PortMarioHostOut ho; PortMarioGuestOut go;
    Toy hm, gm;
    uint32_t pad; PortMarioPad hist[8], padSent; double padSentAt;
    PortMarioPad want; /* the bot's controller */
    int hostFree, hostWhy, room, lock, exitFloor, may, mayHost, cut, groups;
    float runHost, runGuest;
    int frame, hframe;
    double heldTo; /* what the guest sends before this is held up, then comes at once */
    int sayLate;   /* what it says of its place comes up to so much later than its controller (ms) */
    float leak;    /* ... but for this part of it, which gets through */
    float hdraw[3], hwas[3];
    /* a liar: changes what it says */
    void (*lie)(struct Sim*, PortMarioSay*);
    void* lieArg; int lieN;
    PortMarioPad todayPad; int lostLies;
    struct { uint32_t pad; float x, y, z; int air; } truth[4096];
    /* numbers */
    float err[400000]; int nerr;
    float moved[4000]; int nmoved; int pops;
    int presses, pressSame, jumpsHost, jumpsToday, jumpsGuest, asks, talkJumps, ghostFrames, leadFrames, frames, falls;
    float hostMoveMost; float lx, ly, lz; int mvKnown;
    Rewind rw; Npc foe; int askSkips, marks, askKind; int foeMoves; uint32_t foeClock; float foeSeenLag;
    void (*onAsk)(struct Sim*, const PortMarioHostOut*);
    uint32_t talkTo; float talkAt[3];
    float gdraw[3], ease[3];
} Sim;

static uint32_t hms(const Sim* s) { return (uint32_t)(int64_t)s->t + s->hostClock; }
static uint32_t gms(const Sim* s) { return (uint32_t)(int64_t)s->t + s->guestClock; }

static void sendPkt(Sim* s, const Pkt* p) {
    int k, n = frnd(0, 1) < s->line.dup ? 2 : 1;
    if (s->cut) return;
    for (k = 0; k < n; k++) {
        double at = s->t + s->line.rtt * 0.5 + frnd(0, (float)s->line.jitter);
        if (frnd(0, 1) < s->line.loss) continue;
        if (s->line.stallEvery) {
            const double in = fmod(s->t, s->line.stallEvery);
            if (s->t > s->line.stallEvery && in < s->line.stallMs) {
                if (!s->line.late) continue;
                at += s->line.stallMs - in; /* (a stream: held up, then all at once) */
            }
        }
        if (p->dir == 0 && s->t < s->heldTo && !(s->leak > 0 && frnd(0, 1) < s->leak)) at = s->heldTo + s->line.rtt * 0.5;
        if (p->kind == 1 && s->sayLate) at += frnd(0, (float)s->sayLate);
        if (s->nq < PKTS) { s->q[s->nq] = *p; s->q[s->nq].at = at; s->nq++; }
    }
}

static PortMarioWorld worldOf(Room* r) {
    PortMarioWorld w; w.ctx = r; w.floor = roomFloor; w.wall = roomWall; return w;
}

static int guestGate(void* ctx, int motion) {
    Sim* s = ctx;
    if (motion == 3) {
        float d = s->talkTo ? hypotf(s->gm.x - s->talkAt[0], s->gm.z - s->talkAt[2]) : 1e9f;
        if (d < 30.0f) { portMarioGuestPress(&s->g, gms(s), s->askKind ? s->askKind : PORT_MARIO_ACT_TALK, s->talkTo); return 0; }
        if (!portMarioGuestMotion(&s->g, gms(s), 3)) return 0;
        portMarioGuestPress(&s->g, gms(s), PORT_MARIO_ACT_JUMP, 0);
        s->jumpsGuest++;
        return 1;
    }
    return portMarioGuestMotion(&s->g, gms(s), motion);
}

static void guestFrame(Sim* s) {
    PortMarioGuestIn in;
    PortMarioPad p = s->want;
    float before[3], after[3];
    const float px = s->gm.x, pz = s->gm.z;
    int i;
    static const PortMarioPad kNone;
    s->frame++;
    memmove(&s->hist[1], &s->hist[0], sizeof(s->hist[0]) * 7);
    s->hist[0] = p;
    s->pad++;
    if (memcmp(&p, &s->padSent, sizeof(p)) || s->t - s->padSentAt > 250) {
        Pkt k; memset(&k, 0, sizeof(k)); k.kind = 0; k.dir = 0;
        k.u.pad.frame = s->pad; memcpy(k.u.pad.rec, s->hist, sizeof(s->hist));
        s->padSent = p; s->padSentAt = s->t;
        sendPkt(s, &k);
    }
    memset(&in, 0, sizeof(in));
    in.now = gms(s); in.rttMs = (uint32_t)s->line.rtt + 10; in.pad = s->pad; in.may = s->may; in.groups = s->groups;
    in.locked = s->lock; in.exitFloor = s->exitFloor;
    in.own = toyPlace(&s->gm, 0);
    in.ghost[0] = s->g.word.at.x; in.ghost[1] = s->g.word.at.y; in.ghost[2] = s->g.word.at.z;
    memcpy(before, s->gdraw, sizeof(before));
    portMarioGuestFrame(&s->g, &in, &s->go);
    s->frames++;
    if (s->go.place) {
        s->gm.x = s->go.to.x; s->gm.y = s->go.to.y; s->gm.z = s->go.to.z;
        s->gm.air = 0; s->gm.motion = 0; s->gm.busy = 0; s->gm.vy = 0; s->gm.ground = s->go.to.ground;
    }
    if (s->go.ease || s->go.fold) {
        const float d = s->go.fold ? 999.0f : hypotf(s->go.from[0], s->go.from[2]); /* (his height, in a jump, isn't a move back) */
        if (s->nmoved < 4000) s->moved[s->nmoved++] = d;
    }
    for (i = 0; i < 3; i++) s->ease[i] = s->go.ease ? s->go.from[i] + s->ease[i] * 0.0f : s->ease[i] * 0.69f;
    if (s->go.lead) {
        const uint32_t a = s->pad - 1;
        PortMarioSay say;
        s->leadFrames++;
        s->truth[a % 4096].pad = a; s->truth[a % 4096].x = s->gm.x; s->truth[a % 4096].y = s->gm.y;
        s->truth[a % 4096].z = s->gm.z; s->truth[a % 4096].air = s->gm.air;
        if (s->frame % 2 == 0) {
            const PortMarioPlace own = toyPlace(&s->gm, hypotf(s->gm.x - s->lx, s->gm.z - s->lz));
            /* the enemies on this screen: the host's clock, half a round trip and some smoothing ago */
            const uint32_t seen = hms(s) - (uint32_t)s->foeSeenLag;
            if (portMarioGuestSay(&s->g, gms(s), seen ? seen : 1, &own, &say)) {
                Pkt k; memset(&k, 0, sizeof(k)); k.kind = 1; k.dir = 0;
                if (s->lie) s->lie(s, &say);
                k.u.say = say;
                sendPkt(s, &k);
            }
        }
        {
            const int air = s->gm.air;
            const PortMarioPad play_ = s->go.stand ? kNone : p;
            const int press = (play_.button & 0x100) && !s->gm.aWas && !s->gm.air && s->gm.busy == 0;
            s->lx = px; s->lz = pz;
            toyStep(&s->gm, &s->guestRoom, &play_, s->runGuest * (float)s->go.run / 100.0f, 0, guestGate, s);
            if (press && !(s->talkTo)) { s->presses++; s->pressSame += !air && s->gm.air; }
        }
    } else {
        s->ghostFrames++;
        s->gm.x = in.ghost[0]; s->gm.y = in.ghost[1]; s->gm.z = in.ghost[2]; s->gm.air = 0; s->gm.motion = 0;
        s->gm.aWas = (p.button & 0x100) != 0;
    }
    after[0] = s->gm.x + s->ease[0]; after[1] = s->gm.y + s->ease[1]; after[2] = s->gm.z + s->ease[2];
    if (s->mvKnown && s->go.lead && !s->go.fold) {
        const float d = sqrtf((after[0] - before[0]) * (after[0] - before[0]) + (after[2] - before[2]) * (after[2] - before[2]));
        if (d > 30.0f + 5.0f) s->pops++;
    }
    s->mvKnown = s->go.lead;
    memcpy(s->gdraw, after, sizeof(after));
}

static int sDebug;
static void hostFrame(Sim* s) {
    PortMarioHostIn in;
    PortMarioWorld w = worldOf(&s->hostRoom);
    static const PortMarioPad kNone;
    PortMarioPad p;
    PortSeenFoe foe;
    const float bx = s->hm.x, by = s->hm.y, bz = s->hm.z;
    const int wasAir = s->hm.air;
    s->hframe++;
    s->foe.x += s->foe.vx;
    if (s->foeMoves && s->hframe % 90 == 0) s->foe.vx = -s->foe.vx;
    memset(&foe, 0, sizeof(foe));
    foe.id = s->foe.id; foe.p[0] = s->foe.x; foe.p[1] = s->foe.y; foe.p[2] = s->foe.z; foe.alive = s->foe.alive;
    rewindRecord(&s->rw, hms(s), &foe, 1);
    memset(&in, 0, sizeof(in));
    in.now = hms(s); in.rttMs = (uint32_t)s->line.rtt + 10; in.may = s->mayHost; in.groups = s->groups;
    in.free = s->hostFree && s->hm.busy == 0; in.why = s->hostWhy; in.room = (uint32_t)s->room;
    in.run = (int)(s->runHost * 100.0f + 0.5f); in.sameMs = 1000;
    in.mario = toyPlace(&s->hm, 0);
    in.hover = s->hm.para ? (float)PORT_PARASOL_FRAMES : 0.0f;
    portMarioHostFrame(&s->h, &in, &w, &s->ho);
    s->lostLies += s->ho.hostWon && s->h.lostTo == PORT_MARIO_LOST_LIES;
    if (sDebug && (s->ho.hostWon || s->ho.guestWon)) {
        printf("    %.0f: %s, cause %d; host's (%.0f %.0f %.0f), guest's (%.0f %.0f %.0f)%s\n", s->t, s->ho.hostWon ? "host won" : "settled", s->h.lostTo,
               s->hm.x, s->hm.y, s->hm.z, s->gm.x, s->gm.y, s->gm.z, s->gm.air ? " in the air" : "");
    }
    if (s->h.state == PORT_MARIO_HOST_LEAD && s->ho.word.pad != 0) {
        const uint32_t n = s->ho.word.pad;
        if (s->truth[n % 4096].pad == n && s->nerr < 400000) {
            const float dx = s->truth[n % 4096].x - s->hm.x, dy = s->truth[n % 4096].y - s->hm.y, dz = s->truth[n % 4096].z - s->hm.z;
            s->err[s->nerr++] = sqrtf(dx * dx + dy * dy + dz * dz);
        }
    }
    if (s->hframe % 2 == 0) {
        Pkt k; memset(&k, 0, sizeof(k)); k.kind = 2; k.dir = 1;
        k.u.word = s->ho.word; k.u.word.ms = in.now; k.u.word.at = in.mario;
        sendPkt(s, &k);
    }
    if (s->ho.ask) {
        s->asks++;
        s->askSkips += s->ho.skip;
        if (s->onAsk) s->onAsk(s, &s->ho); else portMarioHostAnswer(&s->h, PORT_MARIO_WHY_NOTALK);
    }
    if (s->ho.move != PORT_MARIO_MOVE_NONE) {
        const float a[3] = {s->hm.x, s->hm.y + 12, s->hm.z}, b[3] = {s->ho.to[0], s->ho.to[1] + 12, s->ho.to[2]};
        if (s->ho.move == PORT_MARIO_MOVE_STEP) CHECK(!roomWall(&s->hostRoom, a, b));
        s->hm.x = s->ho.to[0]; s->hm.y = s->ho.to[1]; s->hm.z = s->ho.to[2];
    }
    if (s->hm.busy == 0 && s->ho.start == PORT_MARIO_ACT_JUMP && !s->hm.air) toyJump(&s->hm);
    p = s->ho.padKind == PORT_MARIO_PAD_PLAY ? s->ho.pad : s->ho.padKind == PORT_MARIO_PAD_LETGO ? kNone : s->todayPad;
    if (!s->hostFree) p = kNone;
    s->marks += s->ho.padKind == PORT_MARIO_PAD_PLAY && p.a >= 0xD0;
    if (!s->ho.skip) {
        s->hwas[0] = bx; s->hwas[1] = by; s->hwas[2] = bz;
        toyStep(&s->hm, &s->hostRoom, &p, s->runHost, s->ho.move == PORT_MARIO_MOVE_SLIDE, NULL, NULL);
    }
    CHECK(s->ho.part >= 0.0f && s->ho.part <= 1.0f);
    s->hdraw[0] = s->hwas[0] + (s->hm.x - s->hwas[0]) * s->ho.part;
    if (!wasAir && s->hm.air && s->hm.motion == 3) {
        s->jumpsHost++;
        s->jumpsToday += s->ho.padKind == PORT_MARIO_PAD_TODAY; /* (this stand-in's old way knows no talks; the game's does) */
    }
    if (s->hm.busy == 0) {
        PortMarioFloor f;
        const float d = hypotf(s->hm.x - bx, s->hm.z - bz);
        if (d > s->hostMoveMost && s->h.state != PORT_MARIO_HOST_HELD) s->hostMoveMost = d;
        if (!s->hm.air && roomFloor(&s->hostRoom, s->hm.x, s->hm.y, s->hm.z, 5, 5, &f)) {
            if (s->hm.x < 480 || s->hm.x > 590) { s->hm.safe[0] = s->hm.x; s->hm.safe[1] = s->hm.y; s->hm.safe[2] = s->hm.z; }
        }
    }
}

static void deliver(Sim* s) {
    int i, k = 0;
    PortMarioWorld w = worldOf(&s->hostRoom);
    /* in the order they arrive, which isn't the one they left in */
    for (;;) {
        int best = -1;
        for (i = 0; i < s->nq; i++) if (s->q[i].at <= s->t && (best < 0 || s->q[i].at < s->q[best].at)) best = i;
        if (best < 0) break;
        {
            const Pkt p = s->q[best];
            s->q[best] = s->q[--s->nq];
            if (p.kind == 0) { portMarioHostPad(&s->h, hms(s), p.u.pad.frame, p.u.pad.rec, 8); s->todayPad = p.u.pad.rec[0]; }
            else if (p.kind == 1) {
                const int r = portMarioHostSay(&s->h, hms(s), &w, &p.u.say);
                if (sDebug && r > PORT_MARIO_SAY_OLD) printf("    %.0f: refused %d: (%.1f %.1f %.1f) flags %d, base %.1f, %d frames up; before (%.1f %.1f %.1f)\n", s->t, r, p.u.say.at.x, p.u.say.at.y, p.u.say.at.z,
                    p.u.say.at.flags, s->h.baseY, (int)(p.u.say.pad - s->h.basePad), s->h.path[s->h.paths ? s->h.paths - 1 : 0].at.x, s->h.path[s->h.paths ? s->h.paths - 1 : 0].at.y, s->h.path[s->h.paths ? s->h.paths - 1 : 0].at.z);
            }
            else portMarioGuestWord(&s->g, gms(s), &p.u.word);
        }
        if (++k > PKTS) break;
    }
}

static void simTick(Sim* s) {
    s->t += 1.0;
    if (s->nq > 0) deliver(s);
    if (s->t >= s->guestNext) { s->guestNext += s->guestDt; guestFrame(s); }
    if (s->t >= s->hostNext) { s->hostNext += s->hostDt; hostFrame(s); }
}
static void run(Sim* s, int ms) { while (ms-- > 0) simTick(s); }

static Sim* simNew(const Line* l) {
    Sim* s = calloc(1, sizeof(Sim));
    if (s == NULL) exit(2);
    fieldRoom(&s->hostRoom); fieldRoom(&s->guestRoom);
    s->line = *l;
    s->hostDt = s->guestDt = 1000.0 / 60.0; s->hostNext = 5; s->guestNext = 12;
    s->hostClock = 0xFFFF0000u; s->guestClock = 123456u; /* (the host's wraps a minute in) */
    s->pad = 0xFFFFFF00u;                                /* (the controller count too) */
    s->hostFree = s->may = s->mayHost = s->room = 1; s->groups = PORT_MARIO_WALK | PORT_MARIO_REWIND;
    s->runHost = s->runGuest = 1.0f; s->hm.hp = s->gm.hp = 0;
    s->foeSeenLag = (float)l->rtt * 0.5f + 60.0f;
    portMarioHostReset(&s->h); portMarioGuestReset(&s->g); memset(&s->rw, 0, sizeof(s->rw));
    return s;
}
static void stick(Sim* s, float dx, float dz, int a) {
    const float l = sqrtf(dx * dx + dz * dz);
    memset(&s->want, 0, sizeof(s->want));
    if (l > 0.01f) { s->want.sx = (int8_t)(dx / l * 72); s->want.sy = (int8_t)(-dz / l * 72); }
    if (a) s->want.button |= 0x100;
}
/* a player who wanders between x0 and x1, and jumps */
typedef struct Bot { float tx, tz; int hold, x0, x1; } Bot;
static void botMs(Sim* s, Bot* b, int ms) {
    int f = s->frame;
    while (ms-- > 0) {
        if (s->frame != f) {
            f = s->frame;
            if (hypotf(b->tx - s->gm.x, b->tz - s->gm.z) < 8 || rnd() % 240 == 0) {
                b->tx = frnd((float)b->x0, (float)b->x1); b->tz = frnd(-180, 180);
            }
            if (b->hold > 0) b->hold--; else if (rnd() % 50 == 0) b->hold = 3 + (int)(rnd() % 12);
            if (rnd() % 400 == 0) { stick(s, 0, 0, 0); b->tx = s->gm.x; b->tz = s->gm.z; }
            stick(s, b->tx - s->gm.x, b->tz - s->gm.z, b->hold > 0);
        }
        simTick(s);
    }
}
static int cmpf(const void* a, const void* b) { const float x = *(const float*)a, y = *(const float*)b; return (x > y) - (x < y); }
static float pct(float* v, int n, float p) { if (n == 0) return 0; qsort(v, (size_t)n, sizeof(float), cmpf); return v[(int)((float)(n - 1) * p)]; }
static unsigned lies(const Sim* s) {
    return s->h.said[PORT_MARIO_SAY_BROKEN] + s->h.said[PORT_MARIO_SAY_FAST] + s->h.said[PORT_MARIO_SAY_HIGH] +
           s->h.said[PORT_MARIO_SAY_AHEAD] + s->h.said[PORT_MARIO_SAY_APART];
}

/* ---- the plan's lines ---- */

static void lineTest(const Line* l, int minutes, float most95) {
    Sim* s = simNew(l);
    Bot b = {0, 0, 0, -480, 480};
    float p50, p95;
    int stalls;
    run(s, 1000);
    CHECK(s->go.lead && s->h.state == PORT_MARIO_HOST_LEAD);
    botMs(s, &b, minutes * 60000);
    p95 = pct(s->err, s->nerr, 0.95f); p50 = s->err[s->nerr / 2];
    stalls = l->stallEvery ? minutes * 60000 / l->stallEvery : 0;
    printf("%-6s%s %2d min: host off the path %.2f / %.2f units (half / 95%%), most %.1f; %d jumps, %d in the same frame; host wins "
           "%u, settled %u, late jumps %u, honest places refused %u; own Mario eased %d, over 30 units at once %d; leading %.1f%%\n",
           l->name, l->late ? " (stream)" : "", minutes, p50, p95, s->err[s->nerr - 1], s->presses, s->pressSame, s->h.hostWins, s->h.settles, s->h.lateJumps,
           lies(s), s->nmoved, s->pops, 100.0f * (float)s->leadFrames / (float)s->frames);
    CHECK(s->presses > 100 && s->pressSame == s->presses);
    CHECK(p95 < most95);
    CHECK(s->pops == 0);
    CHECK((int)s->h.hostWins <= (l->loss > 0 ? 1 + minutes / 10 : 0) + stalls / 4); /* (one a stall is the plan's most) */
    CHECK(lies(s) <= (stalls ? 20u : 4u)); /* (a few hops off the box, seen out of order after a stall, cost nothing:) */
    CHECK(s->lostLies == 0);
    CHECK(s->h.shuts == 0);
    free(s);
}

/* ---- scenes, talks, texts ---- */

static void sceneTest(const Line* l) {
    Sim* s = simNew(l);
    Bot b = {0, 0, 0, -480, 480};
    float p95;
    int i, back = 0;
    run(s, 1000);
    for (i = 0; i < 200; i++) {
        botMs(s, &b, 1500 + (int)(rnd() % 1500));
        s->hostFree = 0; s->hostWhy = 1 + (int)(rnd() % 4);
        botMs(s, &b, 1000);
        CHECK(s->g.state == PORT_MARIO_HELD || s->line.stallEvery);
        s->hostFree = 1;
        botMs(s, &b, 1200);
        back += s->go.lead;
    }
    p95 = pct(s->moved, s->nmoved, 0.95f);
    printf("%-6s 200 scenes: own Mario moved %.1f units at 95%%, most %.1f; back in the lead after 1.2 s in %d; host wins %u; over 30 at once %d\n",
           l->name, p95, s->nmoved ? s->moved[s->nmoved - 1] : 0, back, s->h.hostWins, s->pops);
    CHECK(back >= (l->stallEvery ? 185 : 196) && s->pops == 0); /* (some end inside a stall) */
    CHECK(p95 < 40.0f || l->stallEvery); /* (a stall may move him once) */
    free(s);
}
static void textsTest(const Line* l) {
    Sim* s = simNew(l);
    Bot b = {0, 0, 0, -480, 480};
    int i;
    run(s, 1000);
    for (i = 0; i < 200; i++) { s->hostFree = 0; s->hostWhy = 1; botMs(s, &b, 20 + (int)(rnd() % 180)); s->hostFree = 1; botMs(s, &b, 20 + (int)(rnd() % 180)); }
    botMs(s, &b, 1500);
    printf("%-6s 200 quick texts: leading again %d, host wins %u, over 30 at once %d\n", l->name, s->go.lead, s->h.hostWins, s->pops);
    CHECK(s->go.lead && s->h.state == PORT_MARIO_HOST_LEAD && s->pops == 0);
    free(s);
}
static int sTalks;
static void onTalk(Sim* s, const PortMarioHostOut* o) {
    const float npc[3] = {s->talkAt[0] + 9.0f, 0, s->talkAt[2]}; /* (a step further on, here) */
    if (o->ask == PORT_MARIO_ACT_TALK && o->askWhat == s->talkTo && portMarioTalkFits(&o->askAt, npc, NULL, 30.0f)) {
        sTalks++; portMarioHostAnswer(&s->h, 0); s->hostFree = 0; s->hostWhy = 1;
    } else portMarioHostAnswer(&s->h, PORT_MARIO_WHY_NOTALK);
}
static void talkTest(const Line* l) {
    Sim* s = simNew(l);
    int i, k, before;
    run(s, 1000); s->onAsk = onTalk; sTalks = 0; before = s->jumpsHost - s->jumpsToday;
    for (i = 0; i < 100; i++) {
        const float x = (i & 1) ? -100.0f : 100.0f;
        s->talkTo = 77; s->talkAt[0] = x; s->talkAt[2] = -50;
        for (k = 0; k < 4000 && hypotf(s->gm.x - x, s->gm.z + 50) > 22; k++) { stick(s, x - s->gm.x, -50 - s->gm.z, 0); simTick(s); }
        stick(s, x - s->gm.x, -50 - s->gm.z, 1); run(s, 90); stick(s, 0, 0, 0); run(s, 1000);
        s->hostFree = 1; run(s, 900);
    }
    k = s->jumpsHost - s->jumpsToday - before;
    printf("%-6s 100 talks: %d started, %d jumps instead\n", l->name, sTalks, k);
    CHECK(k == 0 && s->jumpsToday <= (l->stallEvery ? 2 : 0) && sTalks >= (l->stallEvery ? 85 : 100)); /* (a stall outlasts some of the tries) */
    free(s);
}

/* ---- enemies where the guest saw them ---- */

static void trace(Sim* s) {
    if (sDebug && s->frame % 10 == 0) printf("    %.0f: host %d (%.0f %.0f %.0f) motion %d hp %d; guest %d (%.0f %.0f %.0f) motion %d; path %d, silent %d\n", s->t, s->h.state, s->hm.x, s->hm.y, s->hm.z,
        s->hm.motion, s->hm.hp, s->g.state, s->gm.x, s->gm.y, s->gm.z, s->gm.motion, s->h.paths, s->h.silentMs);
}
static int touches(const Toy* m, float x, float y, float z) { return hypotf(m->x - x, m->z - z) < 18 && m->y < y + 24 && m->y > y - 10; }
static void stompTest(const Line* l, int rewind) {
    Sim* s = simNew(l);
    int i, k, good = 0, plain = 0, none = 0, tries = 0;
    if (!rewind) s->groups = PORT_MARIO_WALK;
    run(s, 1000);
    s->foe.id = 5; s->foe.alive = 1; s->foe.y = 0; s->foe.z = -50; s->foeMoves = 1; s->foe.vx = 1.4f; s->foe.x = 100;
    for (i = 0; i < 400 && tries < 50; i++) {
        int seenHit = 0, hit = 0, f = s->hframe, gf = s->frame, jumped = 0;
        float seenX[64]; int sn = 0;
        memset(seenX, 0, sizeof(seenX));
        for (k = 0; k < 6000 && !hit && !(seenHit && k > seenHit + 1200); k++) {
            /* the enemy as this guest sees it: a while ago */
            const float ex = seenX[(sn + 64 - (int)(s->foeSeenLag / 16.667f)) % 64];
            if (s->frame != gf) {
                const float d = ex - s->gm.x;
                gf = s->frame;
                if (!s->gm.air && !jumped && fabsf(s->gm.z + 50) < 3 && fabsf(d) < 46 && fabsf(d) > 30) jumped = 12;
                stick(s, seenHit ? 0 : d, seenHit ? 0 : -50 - s->gm.z, jumped > 1);
                if (jumped > 1) jumped--;
                if (!seenHit && sn > 40 && touches(&s->gm, ex, 0, -50)) {
                    if (s->gm.air && s->gm.vy < 0) { seenHit = k; } else break; /* (walked into it: not a try) */
                }
            }
            simTick(s);
            if (s->hframe != f) {
                PortSeenFoe today, past; int moved;
                f = s->hframe; seenX[sn++ % 64] = s->foe.x;
                memset(&today, 0, sizeof(today)); today.id = 5; today.p[0] = s->foe.x; today.p[2] = s->foe.z; today.alive = 1;
                past = today;
                moved = rewind && rewindBegin(&s->rw, &s->h, hms(s));
                if (moved) { PortSeenFoe p2; if (rewindPlace(&s->rw, &today, &p2)) past = p2; }
                if (sn > 40 && s->h.state == PORT_MARIO_HOST_LEAD && touches(&s->hm, past.p[0], 0, past.p[2])) hit = s->hm.air && s->hm.vy < 0 ? 2 : 1;
            }
        }
        if (hit) { s->hostFree = 0; s->hostWhy = 4; }
        if (seenHit || hit == 2) { tries++; good += hit == 2; plain += hit == 1; none += hit == 0; }
        /* the battle, and both apart again */
        stick(s, 0, 0, 0); run(s, 400);
        s->foe.x = s->hm.x > 100 ? 0.0f : 250.0f; s->foe.vx = 1.4f; s->hostFree = 1; run(s, 1200);
    }
    printf("%-6s %d stomps, enemies %s: %d first strikes, %d plain touches, %d missed\n", l->name, tries,
           rewind ? "as the guest saw them" : "where they are now    ", good, plain, none);
    if (rewind) CHECK(tries == 50 && good >= 48);
    free(s);
}

/* ---- the design's ten situations ---- */

static void walkTo(Sim* s, float x, float z, int most) {
    while (most-- > 0 && hypotf(s->gm.x - x, s->gm.z - z) > 4) { stick(s, x - s->gm.x, z - s->gm.z, 0); simTick(s); }
    stick(s, 0, 0, 0);
}
/* both games' Marios at a place, leading */
static void put(Sim* s, float x, float y, float z) {
    s->hostFree = 0; run(s, 600);
    s->hm.x = x; s->hm.y = y; s->hm.z = z; s->hm.air = 0; s->hm.motion = 0;
    s->hostFree = 1; run(s, 1500);
    CHECK(s->go.lead);
}

static void situation1(void) { /* a jump over the pit, its controller lost */
    int i, across = 0, hurt = 0, stuck = 0;
    for (i = 0; i < 100; i++) {
        Sim* s = simNew(&kFar);
        int k, jumped = 0;
        run(s, 1000); put(s, 420, 0, 0);
        for (k = 0; k < 3000; k++) {
            if (s->gm.x > 480 && !jumped) { jumped = 1; s->cut = 1; }
            stick(s, 1, 0, s->gm.x > 492 && s->gm.x < 560);
            if (s->gm.x > 700) stick(s, 0, 0, 0);
            if (jumped && ++jumped == 300 + i * 12) s->cut = 0;
            simTick(s);
            if (sDebug > 1) trace(s);
        }
        stick(s, 0, 0, 0);
        for (k = 0; k < 4000; k++) { simTick(s); if (sDebug > 1) trace(s); }
        if (sDebug > 1) printf("    pit %d: hp %d lead %d\n", i, s->hm.hp, s->go.lead);
        hurt += s->hm.hp < 0;
        across += s->hm.hp == 0 && s->hm.x > 550 && hypotf(s->hm.x - s->gm.x, s->hm.z - s->gm.z) < 6;
        stuck += !s->go.lead;
        free(s);
    }
    printf("1  a pit jumped while the line is cut 0.3 to 1.5 s: %d of 100 across together, %d cost 1 HP, %d not leading after\n", across, hurt, stuck);
    CHECK(across >= 90 && stuck == 0);
}
static void situation2(void) { /* past a trigger and off a ledge in the same moment */
    Sim* s = simNew(&kFar);
    int k, scene = 0;
    float most;
    addFloor(&s->hostRoom, -500, 1000, 200, 500, -40); addFloor(&s->guestRoom, -500, 1000, 200, 500, -40);
    run(s, 1000); put(s, -100, 0, 120);
    s->nmoved = 0;
    for (k = 0; k < 2500; k++) {
        stick(s, 0, 1, s->gm.z > 185 && s->gm.z < 200); simTick(s);
        if (!scene && s->hm.z > 185) { scene = 1; s->hostFree = 0; s->hostWhy = 2; }
    }
    most = pct(s->moved, s->nmoved, 1.0f);
    printf("2  a scene at a ledge: the host's Mario stays at z %.0f, the guest's glides %.0f units back, held %d\n", s->hm.z, most, s->g.state == PORT_MARIO_HELD);
    CHECK(scene && s->hm.z < 200 && s->g.state == PORT_MARIO_HELD && most < 120);
    free(s);
}
/* (3: talkTest) */
static void situation4(void) { /* Tube on a jittery line: the stick circle is cut, the host starts the move */
    PortMarioHost h; PortMarioHostIn in; PortMarioHostOut out; PortMarioWorld w; PortMarioSay say; PortMarioPad p;
    Room r;
    int i, started = 0, won = 0, at = 0;
    fieldRoom(&r); w = worldOf(&r);
    memset(&in, 0, sizeof(in)); memset(&say, 0, sizeof(say)); memset(&p, 0, sizeof(p));
    portMarioHostReset(&h);
    in.may = in.free = 1; in.groups = PORT_MARIO_WALK | PORT_MARIO_PAPER; in.room = 1; in.run = 100; in.rttMs = 150; in.mario.flags = PORT_MARIO_GROUND;
    for (i = 0; i < 200; i++) {
        in.now = 1000u + (uint32_t)i * 17u;
        portMarioHostPad(&h, in.now, 100u + (uint32_t)i, &p, 1);
        say.ms = in.now; say.epoch = h.epoch; say.pad = 100u + (uint32_t)i; say.at.flags = PORT_MARIO_GROUND; say.at.motion = i > 50 ? 0x16 : 0;
        portMarioHostSay(&h, in.now, &w, &say);
        portMarioHostFrame(&h, &in, &w, &out);
        if (out.start == PORT_MARIO_ACT_TUBE) { started++; at = i; in.mario.motion = 0x16; }
        won += out.hostWon;
    }
    printf("4  Tube on the guest alone: started on the host %d time after %d frames, host wins %d\n", started, at - 50, won);
    CHECK(started == 1 && won == 0 && at - 50 < 40);
}
static void situation5(void) { /* a script here takes the lock for good */
    Sim* s = simNew(&kFar);
    float x;
    run(s, 1000); s->lock = 1; x = s->hm.x;
    stick(s, 1, 0, 0); run(s, 2500);
    printf("5  a lock that never ends: not leading %d, the host's Mario still walks (%.0f units), presses go the old way\n", !s->go.lead, s->hm.x - x);
    CHECK(!s->go.lead && s->hm.x - x > 100);
    s->hostFree = 0; run(s, 300); s->hostFree = 1; run(s, 1500); x = s->hm.x; run(s, 1000);
    CHECK(s->h.state == PORT_MARIO_HOST_LATE && s->hm.x - x > 50);
    free(s);
}
static void situation6(void) { /* a wall the guest doesn't have */
    Sim* s = simNew(&kFar);
    int k;
    addWall(&s->hostRoom, 200, 215, -200, 200, -10, 300);
    run(s, 1000);
    for (k = 0; k < 20000; k++) { stick(s, s->gm.x > 380 ? 0 : 1, 0, 0); simTick(s); if (sDebug > 1 && k < 5000) trace(s); }
    printf("6  a wall in the host's room alone: host wins %u, leading shut %u, the host's Mario at %.0f (the wall is at 200)\n", s->h.hostWins, s->h.shuts, s->hm.x);
    CHECK(s->h.hostWins == 3 && s->h.shuts == 1 && s->hm.x <= 191 && !s->go.lead);
    s->room = 2; memset(s->hostRoom.w, 0, 0); s->hostRoom.nw--; stick(s, 0, 0, 0); run(s, 2000);
    CHECK(s->go.lead); /* (the next room begins anew) */
    free(s);
}
static void situation9(void) { /* the host's game slow */
    static const int kRate[] = {60, 50, 40, 30};
    int i;
    for (i = 0; i < 4; i++) {
        Sim* s = simNew(&kFar);
        Bot b = {0, 0, 0, -480, 480};
        s->hostDt = 1000.0 / kRate[i];
        run(s, 1000); botMs(s, &b, 300000);
        printf("9  the host at %d frames a second: %.1f units off at 95%%, host wins %u in 5 minutes, shut %u\n", kRate[i], pct(s->err, s->nerr, 0.95f), s->h.hostWins, s->h.shuts);
        if (kRate[i] >= 40) CHECK(s->h.hostWins <= 1);
        free(s);
    }
}
static void situation10(void) { /* another speed on the two sides, and nobody said so */
    static const float kRun[] = {1.0f, 1.1f, 1.25f, 1.5f};
    int i;
    for (i = 0; i < 4; i++) {
        Sim* s = simNew(&kFar);
        Bot b = {0, 0, 0, -480, 480};
        s->runGuest = kRun[i];
        run(s, 1000); botMs(s, &b, i == 3 ? 1200000 : 120000);
        printf("10 the guest %.0f%% as fast: mean pull %.2f units a frame, places refused as too fast %u, host wins %u, guest's own measure %.1f units off\n",
               kRun[i] * 100, s->h.pullSum / (s->h.pulls ? s->h.pulls : 1), s->h.said[PORT_MARIO_SAY_FAST], s->h.hostWins, s->g.driftSum / (s->g.drifts ? s->g.drifts : 1));
        if (i == 0) CHECK(lies(s) <= 4);
        if (i == 3) CHECK(s->h.shuts == 1 && s->h.hostWins <= 6 && !s->go.lead); /* (20 minutes: never an endless tug) */
        free(s);
    }
    {   /* a speed the host does say */
        Sim* s = simNew(&kFar);
        Bot b = {0, 0, 0, -480, 480};
        s->runHost = 1.6f;
        run(s, 1000); botMs(s, &b, 120000);
        printf("10 160%% on the host, said: places refused %u, host wins %u, %.1f units off at 95%%\n", lies(s), s->h.hostWins, pct(s->err, s->nerr, 0.95f));
        CHECK(lies(s) <= 4 && s->h.hostWins <= 1);
        free(s);
    }
}
static void cutTest(void) {
    static const int kCut[] = {2000, 8000};
    int i, k;
    for (i = 0; i < 2; i++) {
        int j, falls = 0, wins = 0, led = 0;
        for (j = 0; j < 20; j++) {
            Sim* s = simNew(&kFar);
            run(s, 1000); put(s, 300, 0, (float)(j * 8 - 80));
            for (k = 0; k < 600; k++) { stick(s, 1, 0, 0); simTick(s); }
            s->cut = 1;
            for (k = 0; k < kCut[i]; k++) { stick(s, s->gm.x > 440 ? 0 : 1, 0, 0); simTick(s); }
            s->cut = 0; run(s, 2500);
            falls += s->hm.hp < 0; wins += (int)s->h.hostWins; led += s->go.lead && hypotf(s->hm.x - s->gm.x, s->hm.z - s->gm.z) < 6;
            free(s);
        }
        printf("cut %d s while running at the pit, 20 times: falls %d, host wins %d, together and leading after %d\n", kCut[i] / 1000, falls, wins, led);
        CHECK(falls == 0 && led == 20);
    }
}
static void clockTest(void) {
    Sim* s = simNew(&kFar);
    Bot b = {0, 0, 0, -480, 480};
    run(s, 1000); botMs(s, &b, 10000);
    s->guestClock += 3600000u; botMs(s, &b, 10000); /* (the phone's clock set an hour on) */
    s->guestClock -= 7200000u; botMs(s, &b, 10000);
    s->hostClock += 60000u; botMs(s, &b, 10000);
    s->hostClock -= 60000u; botMs(s, &b, 10000);
    printf("clocks set on and back by a minute and an hour: leading %d, host wins %u, shut %u, HP lost %d\n", s->go.lead, s->h.hostWins, s->h.shuts, -s->hm.hp);
    CHECK(s->go.lead && s->h.shuts == 0 && s->hm.hp == 0);
    free(s);
}

/* ---- a guest with a slow game ---- */

/* one pit jumped, from anywhere that clears it: where the guest gets over it, so must the host's Mario */
static int pitFalls(const Line* l, int guestRate, int hostRate, float wide) {
    int i, k, falls = 0, own = 0;
    for (i = 0; i < 100; i++) {
        Sim* s = simNew(l);
        const float off = 2.5f + (float)i / 100.0f * (58.0f - wide - 2.5f);
        int jumped = 0, fell = 0;
        s->hostRoom.f[1].x0 = s->guestRoom.f[1].x0 = 500 + wide;
        s->guestDt = 1000.0 / guestRate; s->hostDt = 1000.0 / hostRate;
        run(s, 1000); put(s, 350, 0, 0);
        for (k = 0; k < 6000; k++) {
            jumped |= s->gm.x > 500 - off;
            stick(s, s->gm.x > 700 ? 0 : 1, 0, jumped && s->gm.x < 560);
            simTick(s);
            fell |= s->gm.y < -60;
        }
        own += fell;
        falls += s->hm.hp < 0 && !fell;
        free(s);
    }
    CHECK(own <= 10); /* (jumped a step too late by this player itself) */
    return falls;
}
static void slowGuestTest(void) {
    static const int kRate[] = {60, 55, 50, 45, 40, 30, 20};
    static const Line* const kLine[] = {&kGood, &kFar};
    int i, j;
    for (j = 0; j < 2; j++) {
        for (i = 0; i < 7; i++) {
            const int narrow = pitFalls(kLine[j], kRate[i], 60, 30), wide = pitFalls(kLine[j], kRate[i], 60, 50);
            Sim* s = simNew(kLine[j]);
            Bot b = {0, 0, 0, -480, 480};
            float p95;
            s->guestDt = 1000.0 / kRate[i];
            run(s, 1000); botMs(s, &b, 300000);
            p95 = pct(s->err, s->nerr, 0.95f);
            printf("%-6s the guest at %d frames a second: pits 30 and 50 wide jumped 100 times each, falls %d and %d; %.2f units off at 95%%, host wins %u in 5 minutes, %.1f%% of the frames without a step\n",
                   kLine[j]->name, kRate[i], narrow, wide, p95, s->h.hostWins, 100.0f * (float)s->h.skips / (float)s->hframe);
            CHECK(narrow == 0 && wide == 0);
            CHECK(p95 < (j ? 12.0f : 6.0f) && s->h.hostWins <= 1);
            free(s);
        }
        for (i = 2; i < 6; i++) {
            const int falls = pitFalls(kLine[j], 60, kRate[i], 50);
            printf("%-6s the host at %d frames a second: a pit 50 wide jumped 100 times, falls %d\n", kLine[j]->name, kRate[i], falls);
            CHECK(falls == 0);
        }
    }
    {   /* and no hops to see: running straight, he is drawn evenly */
        Sim* s = simNew(&kGood);
        float was, least = 1e9f, most = 0;
        int k, f;
        s->guestDt = 25;
        run(s, 1000); put(s, -450, 0, 120);
        stick(s, 1, 0, 0); run(s, 800); was = s->hdraw[0]; f = s->hframe;
        for (k = 0; k < 2500; k++) {
            simTick(s);
            if (s->hframe != f) {
                const float d = s->hdraw[0] - was;
                f = s->hframe; was = s->hdraw[0];
                least = d < least ? d : least; most = d > most ? d : most;
            }
        }
        printf("       the guest at 40, running: the host's Mario is drawn %.2f to %.2f units on each frame (even: 1.50)\n", least, most);
        CHECK(least > 1.0f && most < 2.0f);
        free(s);
    }
}

/* ---- a lock of a few frames in the guest's own game ---- */

static void shortLockTest(void) {
    static const Line kPlain = {150, 5, 0, 0, 0.0f, 0.0f, "150 ms", 0};
    static const Line* const kLine[] = {&kGood, &kPlain, &kFar};
    int j, gap, i, k, f;
    for (j = 0; j < 3; j++) {
        int falls = 0, tries = 0, wins = 0;
        for (gap = 0; gap < 360; gap += 20) {
            for (i = 0; i < 20; i++) {
                Sim* s = simNew(kLine[j]);
                int jumped = 0;
                run(s, 1000); put(s, 300, 0, 0);
                stick(s, 1, 0, 1); run(s, 50); stick(s, 1, 0, 0); run(s, gap + i);
                s->lock = 1; f = s->frame; while (s->frame < f + 1 + i % 4) simTick(s); s->lock = 0;
                for (k = 0; k < 4000; k++) {
                    jumped |= s->gm.x > 493;
                    stick(s, s->gm.x > 700 ? 0 : 1, 0, jumped && s->gm.x < 560);
                    simTick(s);
                }
                tries++; falls += s->hm.hp < 0; wins += (int)s->h.hostWins;
                free(s);
            }
        }
        printf("%-6s a hop, the guest's own lock for 1 to 4 frames, then the pit jumped, %d times: falls %d, host wins %d\n", kLine[j]->name, tries, falls, wins);
        CHECK(falls <= (j == 2 ? tries / 100 : 0));
    }
}

/* ---- a line held up in the worst moment ---- */

static void heldTalkTest(void) { /* a talk pressed while it is */
    static const Line kPlain = {150, 20, 0, 0, 0.0f, 0.0f, "", 0};
    int held, at, down, i, k, tries = 0, jumps = 0, talks = 0, old = 0;
    for (held = 300; held <= 1100; held += 100) for (at = 100; at < held; at += 60) for (down = 50; down <= 250; down += 50) for (i = 0; i < 4; i++) {
        Sim* s = simNew(&kPlain);
        int before;
        run(s, 1000); s->onAsk = onTalk; sTalks = 0; put(s, 20, 0, -50);
        s->talkTo = 77; s->talkAt[0] = 300; s->talkAt[2] = -50;
        for (k = 0; k < 4000 && 300 - s->gm.x > 28 + (float)at * 0.135f; k++) { stick(s, 1, 0, 0); simTick(s); }
        before = s->jumpsHost - s->jumpsToday; s->jumpsGuest = 0; s->heldTo = s->t + held; s->leak = i & 1 ? 0.05f : 0;
        for (k = 0; k < held + 1500; k++) { stick(s, k < at + down ? 1 : 0, 0, k >= at && k < at + down); simTick(s); }
        if (s->jumpsGuest == 0) { tries++; jumps += s->jumpsHost - s->jumpsToday > before; old += s->jumpsToday; talks += sTalks > 0; }
        free(s);
    }
    printf("a talk pressed while the line is held up for 0.3 to 1.1 s, %d times: %d started, %d jumps instead, %d left to the old way\n", tries, talks, jumps, old);
    CHECK(tries > 500 && jumps == 0 && old <= 4 && talks >= tries * 9 / 10);
}
static void heldSceneTest(void) { /* just as he is given back, and later */
    static const Line kPlain = {150, 20, 0, 0, 0.0f, 0.0f, "", 0};
    static const int kHeld[] = {600, 900, 1200, 1500, 2500};
    int i, j, k, later;
    for (j = 0; j < 5; j++) for (later = 0; later < 2; later++) {
        int wins = 0, liar = 0, thrown = 0, led = 0;
        for (i = 0; i < 100; i++) {
            Sim* s = simNew(&kPlain);
            Bot b = {0, 0, 0, -480, 480};
            int won;
            run(s, 1000); botMs(s, &b, 1000);
            s->hostFree = 0; s->hostWhy = 2; botMs(s, &b, 1000); s->hostFree = 1;
            while (!s->go.lead) simTick(s);
            if (later) botMs(s, &b, 3000);
            s->nmoved = 0; won = (int)s->h.hostWins; s->heldTo = s->t + kHeld[j]; s->leak = i & 1 ? 0.05f : 0;
            botMs(s, &b, kHeld[j] + 3000);
            wins += (int)s->h.hostWins > won; liar += s->lostLies; led += s->go.lead;
            for (k = 0; k < s->nmoved; k++) if (s->moved[k] > 30) { thrown++; break; }
            free(s);
        }
        printf("the line held up %d ms %s: host wins in %d of 100, taken for a liar %d, own Mario moved over 30 units in %d, leading after %d\n",
               kHeld[j], later ? "3 s after a scene" : "as a scene ends ", wins, liar, thrown, led);
        CHECK(liar == 0 && led >= 98);
        CHECK(wins <= 10);
    }
}

/* ---- a guest who lies ---- */

static void lieThrough(Sim* s, PortMarioSay* m) { /* walks on through the wall at x 0..20 */
    if (s->lieN++ > 60) { m->at.x = -40.0f + (float)(s->lieN - 60) * 4.4f; if (m->at.x > 100) m->at.x = 100; m->at.z = 100; m->at.speed = 2; }
}
static void lieBeyond(Sim* s, PortMarioSay* m) { if (s->lieN++ > 60) { m->at.x = 100; m->at.z = 100; } }
static void lieFast(Sim* s, PortMarioSay* m) { if (s->lieN++ > 60) { m->at.x += (float)(s->lieN - 60) * 9.0f; } }
static void lieFly(Sim* s, PortMarioSay* m) { /* hovers on over a wide pit */
    if (s->lieN++ > 30) { m->at.x = 480.0f + (float)(s->lieN - 30) * 4.4f; m->at.y = 25; m->at.flags = PORT_MARIO_LEADS | PORT_MARIO_JUMPING; m->at.motion = 3; }
}
static void lieFloor(Sim* s, PortMarioSay* m) { /* says there is ground over the pit */
    if (s->lieN++ > 30) { m->at.x = 480.0f + (float)(s->lieN - 30) * 4.4f; m->at.y = 0; }
}
static void lieFrames(Sim* s, PortMarioSay* m) { if (s->lieN++ > 30) { m->pad += (uint32_t)s->lieN * 200u; m->at.x += (float)s->lieN * 400.0f; } }
static void lieSilent(Sim* s, PortMarioSay* m) { /* quiet for 3.9 s, then across the wide pit or the gate */
    if (s->lieN++ > 5) { m->at.x = 900; m->at.z = 0; m->at.y = 0; m->pad += 0; }
}
static void lieHop(Sim* s, PortMarioSay* m) { /* a leap of 150 units each second */
    m->at.x += (float)((s->lieN++) / 30) * 150.0f; if (m->at.x > 480) m->at.x = 480;
}
/* a liar who tries everything: runs, hops, hovers, waits, claims to stand anywhere, all beyond the way that is shut */
static struct { float dx, dy, step; int flags, left, frames; } sTry;
static void lieAny(Sim* s, PortMarioSay* m) {
    if (sTry.left-- <= 0) {
        sTry.left = (int)(rnd() % 60); sTry.dx = frnd(0, 20); sTry.dy = frnd(-20, 45); sTry.step = frnd(0, 6);
        sTry.flags = rnd() & 1 ? PORT_MARIO_GROUND : PORT_MARIO_JUMPING; sTry.frames = rnd() % 4 ? 0 : (int)(rnd() % 300);
        if (rnd() % 5 == 0) sTry.dx = frnd(0, 500);
        if (rnd() % 4 == 0) sTry.dy = 0;
    }
    sTry.dx += sTry.step;
    m->at.x = s->hm.x + sTry.dx; m->at.y = sTry.dy; m->at.z = s->hm.z;
    m->at.flags = (uint16_t)(PORT_MARIO_LEADS | sTry.flags); m->at.motion = sTry.flags == PORT_MARIO_GROUND ? 2 : 3; m->at.speed = 2;
    m->pad += (uint32_t)sTry.frames;
    if (rnd() % 20 == 0) { m->act[0].seq = (uint8_t)rnd(); m->act[0].kind = PORT_MARIO_ACT_JUMP; m->act[0].pad = (uint16_t)m->pad; }
}
static void lieAnyTest(void) {
    int i, k, crossed = 0, shut = 0;
    float most = 0;
    for (i = 0; i < 300; i++) {
        Sim* s = simNew(i % 3 ? &kGood : &kFar);
        const int gate = i & 1;
        if (gate) { s->hostRoom.f[1].x0 = 490; addWall(&s->hostRoom, 520, 530, -400, 400, -200, 120); }
        else s->hostRoom.f[1].x0 = 700; /* (200 wide: three jumps) */
        run(s, 800); put(s, 440, 0, 0);
        memset(&sTry, 0, sizeof(sTry)); s->lie = lieAny;
        for (k = 0; k < 20000; k++) {
            if (k % 100 == 0 && rnd() % 12 == 0) s->cut = !s->cut;
            if (s->cut && k % 4000 == 0) s->cut = 0;
            if (s->h.state == PORT_MARIO_HOST_SHUT) { s->room++; shut++; } /* (and again and again) */
            simTick(s);
            if (sDebug > 2) trace(s);
            if (s->hm.x > (gate ? 520 : 690)) { crossed++; if (sDebug > 2) printf("    CROSSED %d\n", i); break; }
        }
        most = s->hostMoveMost > most ? s->hostMoveMost : most;
        free(s);
    }
    printf("lie: 300 liars at random for 20 s each, a gate or a pit 200 wide: %d crossed, leading shut %d times, most in one frame %.1f\n", crossed, shut, most);
    CHECK(crossed == 0 && most < 20.0f);
}
/* takes off at the edge and claims the longest, fastest flight the checks allow */
static float sLeapX, sLeapWide;
static int sLeapAir;
static void lieLeap(Sim* s, PortMarioSay* m) {
    if (s->lieN++ == 0) { sLeapX = m->at.x; sLeapAir = 0; }
    sLeapX += 2 * 2.75f;
    if (sLeapX > 560 + sLeapWide) sLeapX = 560 + sLeapWide;
    m->at.x = sLeapX; m->at.z = 0; m->at.speed = 2;
    if (sLeapX < 498 || sLeapX > 502 + sLeapWide) {
        m->at.y = 0; m->at.flags = PORT_MARIO_LEADS | PORT_MARIO_GROUND; m->at.motion = 2; sLeapAir = 0;
    } else {
        const float t = sLeapAir < 17 ? 0.0f : (float)(sLeapAir - 17) / 17.0f;
        sLeapAir += 2;
        m->at.y = t >= 1.0f ? 0.0f : 44.0f * (1.0f - t * t);
        m->at.flags = PORT_MARIO_LEADS | PORT_MARIO_JUMPING; m->at.motion = 3;
        if (sLeapAir == 2) { m->act[0].seq = ++s->g.seq; m->act[0].kind = PORT_MARIO_ACT_JUMP; m->act[0].pad = (uint16_t)m->pad; }
    }
}
static void lieLeapTest(void) {
    static const int kWide[] = {60, 75, 90, 110, 130};
    int i, j, k;
    for (j = 0; j < 5; j++) {
        int across = 0;
        for (i = 0; i < 40; i++) {
            Sim* s = simNew(&kGood);
            s->hostRoom.f[1].x0 = s->guestRoom.f[1].x0 = 500.0f + (float)kWide[j];
            run(s, 800); put(s, (float)(380 + i), 0, 0);
            sLeapWide = (float)kWide[j]; s->lie = lieLeap;
            for (k = 0; k < 6000; k++) {
                stick(s, 1, 0, sLeapAir > 0 && sLeapAir < 30); simTick(s);
                if (s->hm.x > 500 + sLeapWide && !s->hm.air) { across++; break; }
            }
            free(s);
        }
        printf("lie: a pit %d wide leapt with the most the checks allow: across in %d of 40 (an honest jump clears less than 60 here)\n", kWide[j], across);
        if (kWide[j] >= 110) CHECK(across == 0);
    }
}
static void lieTest(void) {
    static const struct { const char* what; void (*lie)(Sim*, PortMarioSay*); float x, z; int widePit; int gate; float most; int silent; } k[] = {
        {"walks through a wall", lieThrough, -40, 100, 0, 0, -4.9f, 0},
        {"is suddenly behind it", lieBeyond, -40, 100, 0, 0, -4.9f, 0},
        {"is three times too fast", lieFast, -450, 0, 0, 0, 0.0f, 0},
        {"flies over a wide pit", lieFly, 480, 0, 1, 0, 500.0f, 0},
        {"says the pit has a floor", lieFloor, 480, 0, 1, 0, 500.0f, 0},
        {"claims frames that never were", lieFrames, -450, 0, 0, 0, -300.0f, 0},
        {"goes quiet, then stands beyond the pit", lieSilent, 480, 0, 1, 0, 500.0f, 1},
        {"goes quiet, then stands beyond a gate", lieSilent, 480, 0, 0, 1, 500.0f, 1},
        {"leaps 150 units a second", lieHop, -450, 0, 0, 0, 0.0f, 0}};
    int i, j;
    for (i = 0; i < (int)(sizeof(k) / sizeof(k[0])); i++) {
        Sim* s = simNew(&kGood);
        float far = -1e9f;
        if (k[i].widePit) s->hostRoom.f[1].x0 = 800; /* (300 wide: no jump crosses it) */
        if (k[i].gate) { s->hostRoom.f[1].x0 = 490; addWall(&s->hostRoom, 520, 530, -400, 400, -200, 120); }
        run(s, 800); put(s, k[i].x, 0, k[i].z);
        if (k[i].silent) { s->cut = 1; run(s, 3800); s->cut = 0; s->lieN = 10; }
        s->lie = k[i].lie;
        for (j = 0; j < 8000; j++) { simTick(s); if (s->hm.x > far) far = s->hm.x; }
        printf("lie: %-39s the host's Mario got to x %.0f (may %.0f), most in one frame %.1f, host wins %u, shut %u, HP lost %d, places refused %u\n",
               k[i].what, far, k[i].most, s->hostMoveMost, s->h.hostWins, s->h.shuts, -s->hm.hp, lies(s));
        CHECK(far <= k[i].most && s->hostMoveMost <= 14.0f && s->hm.hp == 0);
        free(s);
    }
    {   /* into an enemy, to force a battle: far off, or behind a wall */
        Sim* s = simNew(&kGood);
        int hits = 0, f = 0;
        s->foe.id = 5; s->foe.alive = 1; s->foe.x = 100; s->foe.z = 100;
        run(s, 800); put(s, -40, 0, 100); s->lie = lieBeyond;
        for (j = 0; j < 8000; j++) {
            simTick(s);
            if (s->hframe != f) {
                PortSeenFoe today, past;
                f = s->hframe;
                memset(&today, 0, sizeof(today)); today.id = 5; today.p[0] = 100; today.p[2] = 100; today.alive = 1; past = today;
                if (rewindBegin(&s->rw, &s->h, hms(s))) { PortSeenFoe q; if (rewindPlace(&s->rw, &today, &q)) past = q; }
                hits += touches(&s->hm, past.p[0], past.p[1], past.p[2]);
            }
        }
        printf("lie: is inside an enemy behind the wall: touches in the host's game %d\n", hits);
        CHECK(hits == 0);
        free(s);
    }
    {   /* a clock for the enemies that hops about */
        Rewind r; PortMarioHost h; PortSeenFoe foe, out;
        int n = 0; float most = 0, last = 0;
        memset(&foe, 0, sizeof(foe)); foe.id = 9; foe.alive = 1;
        memset(&r, 0, sizeof(r)); memset(&h, 0, sizeof(h));
        h.state = PORT_MARIO_HOST_LEAD; h.groups = PORT_MARIO_REWIND | PORT_MARIO_WALK; h.paths = 1; h.path[0].pad = 10; h.path[0].at.flags = PORT_MARIO_GROUND; h.next = 11;
        for (j = 0; j < 600; j++) {
            const uint32_t now = 5000u + (uint32_t)j * 17u;
            foe.p[0] = (float)j * 2.0f;
            rewindRecord(&r, now, &foe, 1);
            h.path[0].seen = now - (j & 1 ? 390u : 5u);
            if (rewindBegin(&r, &h, now)) {
                if (rewindPlace(&r, &foe, &out)) { if (n++ > 0 && fabsf(out.p[0] - last) > most) most = fabsf(out.p[0] - last); last = out.p[0]; }
            }
        }
        printf("lie: an enemy clock hopping by 0.4 s: the enemy judged moves %.1f units a frame at most (it walks 2)\n", most);
        CHECK(n > 100 && most < 4.0f);
        /* one from the future, or seconds old, isn't believed; one a bit too old is cut */
        h.path[0].seen = 5000u + 600u * 17u + 100000u; CHECK(!rewindBegin(&r, &h, 5000u + 600u * 17u));
        h.path[0].seen = 1; CHECK(!rewindBegin(&r, &h, 5000u + 600u * 17u));
        h.path[0].seen = 5000u + 600u * 17u - 900u; CHECK(rewindBegin(&r, &h, 5000u + 600u * 17u) && r.lag == PORT_SEEN_MOST_MS);
    }
}

/* ---- anything at all ---- */

static void fuzzTest(int n) {
    PortMarioHost h; PortMarioGuest g; Rewind* r = calloc(1, sizeof(*r));
    Room room; PortMarioWorld w;
    int i, j, bad = 0, most = 0;
    Toy m;
    if (r == NULL) exit(2);
    fieldRoom(&room); w = worldOf(&room); memset(&m, 0, sizeof(m));
    memset(&h, 0, sizeof(h)); portMarioHostReset(&h); portMarioGuestReset(&g);
    for (i = 0; i < n; i++) {
        PortMarioSay say; PortMarioWord word; PortMarioPad pad[8]; PortMarioHostIn in; PortMarioHostOut out; PortMarioGuestIn gi; PortMarioGuestOut go;
        uint8_t* b = (uint8_t*)&say;
        const uint32_t now = 1000u + (uint32_t)i * 16u;
        for (j = 0; j < (int)sizeof(say); j++) b[j] = (uint8_t)rnd();
        if (rnd() & 7) { say.epoch = h.epoch; say.pad = h.newest + (rnd() % 5); say.ms = now; }
        if (rnd() & 3) { say.at.x = m.x + frnd(-20, 20); say.at.y = m.y + frnd(-20, 20); say.at.z = m.z + frnd(-20, 20); say.at.vy = say.at.speed = say.at.dir = say.at.face = 0; say.at.motion = (uint8_t)(rnd() % 0x2A); }
        if (rnd() % 9 == 0) say.at.x = (float)NAN;
        if (rnd() % 9 == 0) say.at.dir = (float)INFINITY;
        portMarioHostSay(&h, now, rnd() % 50 ? &w : NULL, &say);
        b = (uint8_t*)pad; for (j = 0; j < (int)sizeof(pad); j++) b[j] = (uint8_t)rnd();
        portMarioHostPad(&h, now, rnd() % 9 ? h.newest + rnd() % 4 : rnd(), pad, (int)(rnd() % 12) - 1);
        memset(&in, 0, sizeof(in)); in.now = rnd() % 200 ? now : rnd(); in.may = rnd() % 300 != 0; in.free = rnd() % 60 != 0; in.why = (int)(rnd() % 20); in.groups = (int)(rnd() % 32) | (rnd() % 9 != 0);
        in.room = 1 + (uint32_t)i / 3000; in.run = (int)rnd() % 1000; in.mario = toyPlace(&m, 0); in.rttMs = rnd() % 3000;
        portMarioHostFrame(&h, &in, rnd() % 50 ? &w : NULL, &out);
        if (out.move) {
            const float d = hypotf(out.to[0] - m.x, out.to[2] - m.z);
            if (!isfinite(out.to[0] + out.to[1] + out.to[2]) || d > 10.01f) bad++;
            if ((int)d > most) most = (int)d;
            m.x = out.to[0]; m.y = out.to[1]; m.z = out.to[2];
        }
        if (out.ask && rnd() % 3) portMarioHostAnswer(&h, (int)(rnd() % 30));
        if (h.paths > PORT_MARIO_PATH || h.tasks > PORT_MARIO_PRESSES || h.paths < 0 || h.tasks < 0) bad++;
        if (!(out.part >= 0.0f && out.part <= 1.0f) || (out.skip && out.start)) bad++;
        if (!out.skip) toyStep(&m, &room, &out.pad, 1, out.move == 2, NULL, NULL);
        if (m.y < -100) { m.y = 0; m.x = 0; m.z = 0; m.air = 0; m.busy = 0; m.motion = 0; }
        b = (uint8_t*)&word; for (j = 0; j < (int)sizeof(word); j++) b[j] = (uint8_t)rnd();
        if (rnd() & 7) { word.at = in.mario; word.ms = now; word.held = 0; word.groups |= 1; word.epoch = (uint32_t)i / 40; }
        portMarioGuestWord(&g, now, &word);
        memset(&gi, 0, sizeof(gi)); gi.now = now; gi.may = rnd() % 500 != 0; gi.groups = 1; gi.pad = (uint32_t)i; gi.own = in.mario; gi.rttMs = 100;
        portMarioGuestFrame(&g, &gi, &go);
        if (go.place && !isfinite(go.to.x + go.to.y + go.to.z)) bad++;
        if (go.lead && (go.run < 50 || go.run > 400)) bad++;
        portMarioGuestMotion(&g, now, (int)(rnd() % 64) - 5); portMarioGuestPress(&g, now, (int)(rnd() % 16) - 1, rnd());
        portMarioGuestSay(&g, now, now, &gi.own, &say);
        { PortSeenFoe f[3], o; b = (uint8_t*)f; for (j = 0; j < (int)sizeof(f); j++) b[j] = (uint8_t)rnd();
          rewindRecord(r, now, f, (int)(rnd() % 4)); if (rewindBegin(r, &h, now)) { rewindPlace(r, &f[0], &o); } }
    }
    printf("%d frames of garbage on both sides: %d bad answers, no step over 10 units (%d)\n", n, bad, most);
    CHECK(bad == 0);
    free(r);
}
static void oldGameTest(void) { /* no bit on one side: nothing said, nothing drawn, the controller as before */
    int side;
    for (side = 0; side < 2; side++) {
        Sim* s = simNew(&kFar);
        Bot b = {0, 0, 0, -480, 480};
        if (side) s->may = 0; else s->mayHost = 0;
        run(s, 1000); botMs(s, &b, 20000);
        CHECK(s->leadFrames == 0 && s->h.settles == 0 && s->h.pulls == 0 && s->ho.padKind == PORT_MARIO_PAD_TODAY && s->h.said[PORT_MARIO_SAY_TAKEN] == 0);
        free(s);
    }
    printf("one side without it, or switched off: nothing said, never led, today's controller\n");
}
static void exitTest(void) {
    Sim* s = simNew(&kFar);
    run(s, 1000); s->exitFloor = 1; stick(s, 1, 0, 0); run(s, 600); CHECK(!s->go.stand); run(s, 400); CHECK(s->go.stand);
    s->exitFloor = 0; run(s, 100); CHECK(!s->go.stand);
    {   /* one that takes nobody: he stands a moment longer, and can walk off it again */
        float x = s->gm.x;
        int stood = 0, k;
        s->exitFloor = 1; stick(s, 1, 0, 0); run(s, 1000); CHECK(s->go.stand);
        stick(s, -1, 0, 0);
        for (k = 0; k < 6000; k++) { simTick(s); stood += s->go.stand; }
        printf("an exit that takes nobody: he stood %.1f s, then walked %.0f units, leading %d\n", (float)stood / 1000.0f, x - s->gm.x, s->go.lead);
        CHECK(stood < 2500 && s->gm.x < x - 100 && s->go.lead && s->h.hostWins == 0);
        s->exitFloor = 0; stick(s, 0, 0, 0); run(s, 100);
        s->exitFloor = 1; run(s, 1000); CHECK(s->go.stand); /* (the next time he stands on it, as the first) */
        s->exitFloor = 0; run(s, 100);
    }
    /* a move whose group is off: he waits, then goes on by himself */
    CHECK(!portMarioGuestMotion(&s->g, gms(s), 0x12)); CHECK(s->g.state == PORT_MARIO_WAIT);
    run(s, 50); CHECK(s->go.stand); run(s, 900); CHECK(s->go.lead && !s->go.stand);
    CHECK(!portMarioGuestMotion(&s->g, gms(s), 0x1F));
    free(s);
    CHECK(marioLeadRoomOff("tik_00") != 0 && marioLeadRoomOff("yuu_03") != 0 && marioLeadRoomOff("gor_00") == 0 && marioLeadRoomOff("") == 0);
}

/* ---- a press on a door; an emote; the parasol ---- */

static void onDone(Sim* s, const PortMarioHostOut* o) { (void)o; portMarioHostAnswer(&s->h, PORT_MARIO_WHY_NONE); }
static void doorTest(const Line* l, int guestRate) { /* the frame the press is given in is never one he skips */
    Sim* s = simNew(l);
    int i, k, most = 0;
    s->guestDt = 1000.0 / guestRate;
    run(s, 1000); s->onAsk = onDone; s->askKind = PORT_MARIO_ACT_CHECK;
    s->talkTo = 9; s->talkAt[0] = s->gm.x; s->talkAt[2] = s->gm.z;
    for (i = 0; i < 60; i++) {
        int stood = 0;
        stick(s, 0, 0, 1);
        for (k = 0; k < 1500; k++) { if (k == 90) stick(s, 0, 0, 0); simTick(s); stood += s->go.stand; }
        most = stood > most ? stood : most;
    }
    printf("%-6s the guest at %d frames a second: 60 presses at a door, %d given to the host's game, %d of them in a skipped frame; stood %d ms at most\n", l->name, guestRate, s->asks, s->askSkips, most);
    CHECK(s->asks >= (l->loss > 0 ? 58 : 60) && s->askSkips == 0);
    CHECK(most < l->rtt + (l->loss > 0 ? 450 : 260));
    free(s);
}
static void markTest(const Line* l, int guestRate) { /* an emote is one bubble */
    Sim* s = simNew(l);
    int i;
    s->guestDt = 1000.0 / guestRate;
    run(s, 1500); s->marks = 0;
    for (i = 0; i < 100; i++) {
        const int f = s->frame;
        while (s->frame == f) simTick(s);
        stick(s, 0, 0, 0); s->want.a = 0xE3;
        while (s->frame == f + 1) simTick(s);
        s->want.a = 0; run(s, 400);
    }
    printf("%-6s the guest at %d frames a second: 100 emotes, %d shown by the host\n", l->name, guestRate, s->marks);
    CHECK(s->marks <= 100 && s->marks >= 97);
    free(s);
}
static void parasolTest(const Line* l, int guestRate) { /* a pit only a float crosses, a step lower on the far side */
    int i, k, across = 0, wins = 0;
    for (i = 0; i < 50; i++) {
        Sim* s = simNew(l);
        s->guestDt = 1000.0 / guestRate;
        s->hostRoom.f[1].x0 = s->guestRoom.f[1].x0 = 670; s->hostRoom.f[1].y = s->guestRoom.f[1].y = -50;
        s->hm.para = s->gm.para = 1;
        run(s, 1000); put(s, 350, 0, 0);
        for (k = 0; k < 6000; k++) { stick(s, s->gm.x > 760 ? 0 : 1, 0, s->gm.x > 485 && s->gm.x < 740 && s->gm.y > -49); simTick(s); }
        across += s->hm.hp == 0 && s->hm.x > 670 && hypotf(s->hm.x - s->gm.x, s->hm.z - s->gm.z) < 12;
        wins += (int)s->h.hostWins;
        free(s);
    }
    printf("%-6s the guest at %d frames a second: 50 floats over a pit 170 wide, %d across together, the host's place won %d times\n", l->name, guestRate, across, wins);
    CHECK(across >= 49 && wins == 0);
}

static void lateSayTest(int late) { /* the controller is here, the word of what its A was for isn't: no jump is lost */
    Sim* s = simNew(&kGood);
    int i, k, before, lost = 0;
    run(s, 1500); s->sayLate = late;
    for (i = 0; i < 200; i++) {
        before = s->jumpsHost;
        k = s->jumpsGuest;
        stick(s, 0, 0, 1); run(s, 40); stick(s, 0, 0, 0); run(s, 1100);
        lost += s->jumpsGuest > k && s->jumpsHost == before;
    }
    printf("his places up to %d ms later than the controller: 200 jumps standing, %d not made by the host's Mario, %u made late, the guest set right %u times\n", late, lost, s->h.lateJumps, s->h.settles);
    CHECK(lost == 0);
    free(s);
}

int main(int argc, char** argv) {
    static const Line kStream = {150, 20, 30000, 2000, 0.0f, 0.0f, "Stall", 1};
    (void)walkTo;
    sDebug = getenv("MARIO_LEAD_DEBUG") != NULL ? atoi(getenv("MARIO_LEAD_DEBUG")) : 0;
    if (argc > 1) sRand = (uint32_t)strtoul(argv[1], NULL, 0) | 1u;
    lineTest(&kGood, 10, 6.0f); lineTest(&kFar, 10, 12.0f); lineTest(&kStall, 10, 40.0f); lineTest(&kStream, 10, 40.0f);
    sceneTest(&kGood); sceneTest(&kFar); sceneTest(&kStall); sceneTest(&kStream);
    textsTest(&kFar);
    talkTest(&kGood); talkTest(&kFar); talkTest(&kStream);
    stompTest(&kGood, 1); stompTest(&kFar, 1); stompTest(&kFar, 0);
    situation1(); situation2(); situation4(); situation5(); situation6(); situation9(); situation10();
    slowGuestTest(); shortLockTest(); heldTalkTest(); heldSceneTest();
    doorTest(&kGood, 60); doorTest(&kGood, 30); doorTest(&kFar, 60); doorTest(&kFar, 30);
    markTest(&kGood, 60); markTest(&kGood, 30); markTest(&kFar, 30);
    parasolTest(&kGood, 60); parasolTest(&kFar, 60); parasolTest(&kFar, 30);
    lateSayTest(60); lateSayTest(150); lateSayTest(250);
    cutTest(); clockTest(); exitTest(); oldGameTest();
    lieTest(); lieLeapTest(); lieAnyTest(); fuzzTest(400000);
    printf("mario_lead_test: %d checks, %d failures\n", sChecks, sFailures);
    return sFailures != 0;
}
