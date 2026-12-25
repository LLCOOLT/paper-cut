/* An online guest playing Mario, without the wait: port/include/port/mario_lead_core.h */
#include "port/mario_lead_core.h"

#include <math.h>
#include <string.h>

#define WHY_COUNT 18 /* AR_COUNT */
#define BUTTON_A 0x0100
#define WAIST 12.0f /* where the wall rays run over his feet */
#define BODY 5.0f   /* ... and how far past his new place: his middle never comes nearer to a wall */

#define BEHIND_MAX 250 /* the most the host plays the guest's controller late (ms) */
#define SILENT_MS 250
#define LOST_MS 4000 /* silent this long: the host's place counts from here on */
#define AWAIT_MS 200 /* past the round trip */
#define AWAIT_MAX_MS 500
#define DONE_MS 80 /* a press the host has done, and it holds nobody for it this much later: it holds nobody */
#define WAIT_MS 500 /* past the round trip: the guest's Mario goes on by himself */
#define EXIT_MS 1000 /* an exit that takes nobody: this much longer, then he may walk off it again */
#define EXIT_MOST_MS 3000 /* ... if the host's Mario can't be heard to have reached it */
#define WORD_GONE_MS 10000
#define CLOCK_JUMP_MS 5000
#define EARLY 0.5f /* a controller frame may be played this much of a frame before it is due */
#define LAG_FORCE 15 /* controller frames behind what is due: dropped even when they differ */
#define PRESS_WAIT 6 /* host frames an A may wait to hear what it was for */

#define RISE 46.0f /* marioJumpData: up 38 units, down again after about 28 frames */
#define AIR 34.0f
#define EDGE 14.0f
#define STALE_MS 1500 /* today's way: a controller this old counts as let go */
#define GAVE_UP_MS 500 /* the controller comes, his places don't: the guest doesn't lead */
#define PAD_GAP_MS 260 /* a controller at rest is told four times a second */
#define NEAR 2.0f
#define FAR 40.0f
#define APART_FRAMES 20
#define APART_MOST 110 /* the guest still in the air then: long enough */
#define PULL_LEAST 1.5f
#define PULL_PART 0.15f
#define TRUST_MOST 160.0f
#define TRUST_MS 0.008f /* back a ms */
#define APART_STEP 3.5f
#define SLIDE_STEP 10.0f
#define SLIDE_FRAMES 240
#define EASE_MOST 120.0f
#define CREDIT_MOST 300.0f
#define BANK_MOST 16.0f
#define BAD_RUN 20
#define WINS 3 /* the host's place won this often in this long: no leading here */
#define WINS_MS 10000
#define WINS_LONG 6
#define WINS_LONG_MS 120000

#define SEEN_APART 120.0f

enum { M_STAY = 0, M_WALK = 1, M_DASH = 2, M_LAND = 0xD, M_COUNT = 0x28 };

int portMarioMotionGroup(int motion) {
    switch (motion) {
        case 0x0: /* stand, walk, run */
        case 0x1:
        case 0x2:
        case 0x3: /* jump, small jump */
        case 0x9:
        case 0xA: /* fall */
        case 0xB:
        case 0xC: /* a step up, a landing */
        case 0xD:
            return PORT_MARIO_WALK;
        case 0x10: /* Spin Jump, hammers, Spring Jump */
        case 0x11:
        case 0x12:
        case 0x13:
        case 0x14:
            return PORT_MARIO_STRIKE;
        case 0x15:
        case 0x16:
            return PORT_MARIO_PAPER;
        case 0x18:
        case 0x19:
            return PORT_MARIO_CRAFT;
        default:
            return 0;
    }
}

static int kindGroup(int kind) {
    switch (kind) {
        case PORT_MARIO_ACT_JUMP:
            return PORT_MARIO_WALK;
        case PORT_MARIO_ACT_HAMMER:
        case PORT_MARIO_ACT_SPIN_HAMMER:
        case PORT_MARIO_ACT_SPIN_DASH:
            return PORT_MARIO_STRIKE;
        case PORT_MARIO_ACT_PAPER:
        case PORT_MARIO_ACT_TUBE:
            return PORT_MARIO_PAPER;
        case PORT_MARIO_ACT_PLANE:
        case PORT_MARIO_ACT_BOAT:
            return PORT_MARIO_CRAFT;
        default:
            return 0;
    }
}

static int calmMotion(int motion) {
    return motion == M_STAY || motion == M_WALK || motion == M_DASH || motion == M_LAND;
}

/* a - b on a clock or count that wraps */
static int32_t since(uint32_t a, uint32_t b) {
    return (int32_t)(a - b);
}

static int placeOk(const PortMarioPlace* p) {
    return isfinite(p->x) && isfinite(p->y) && isfinite(p->z) && isfinite(p->vy) && isfinite(p->speed) &&
           isfinite(p->dir) && isfinite(p->face) && fabsf(p->x) < 1e5f && fabsf(p->y) < 1e5f && fabsf(p->z) < 1e5f;
}

static float flat(float ax, float az, float bx, float bz) {
    return sqrtf((ax - bx) * (ax - bx) + (az - bz) * (az - bz));
}

/* ---- the guest ---- */

void portMarioGuestReset(PortMarioGuest* g) {
    memset(g, 0, sizeof(*g));
}

/* the presses the host's word has dealt with */
static void guestConfirm(PortMarioGuest* g) {
    int i, k = 0;
    for (i = 0; i < g->presses; i++) {
        if ((int8_t)(g->word.actSeq - g->press[i].seq) < 0) {
            g->press[k++] = g->press[i];
        }
    }
    g->presses = k;
}

int portMarioGuestWord(PortMarioGuest* g, uint32_t now, const PortMarioWord* w) {
    int i;
    if (!placeOk(&w->at) || w->at.motion > M_COUNT) {
        return 0;
    }
    if (g->haveWord) {
        const int32_t d = since(w->ms, g->word.ms);
        if (d <= 0 && d > -CLOCK_JUMP_MS) {
            return 0;
        }
    }
    g->word = *w;
    if (g->word.run < 50 || g->word.run > 400) {
        g->word.run = 100;
    }
    if (g->word.held >= WHY_COUNT) {
        g->word.held = PORT_MARIO_WHY_CANT;
    }
    if (g->word.actWhy >= WHY_COUNT) {
        g->word.actWhy = PORT_MARIO_WHY_CANT;
    }
    g->haveWord = 1;
    g->wordAt = now;
    if ((g->state == PORT_MARIO_LEAD || g->state == PORT_MARIO_WAIT) && w->epoch == g->epoch && !w->held) {
        guestConfirm(g);
        /* how far its Mario was from this one, after the same controller frame */
        i = (int)(w->pad % PORT_MARIO_TRAIL);
        if (g->trail[i].pad == w->pad && w->pad != 0) {
            const float dx = w->at.x - g->trail[i].x, dy = w->at.y - g->trail[i].y, dz = w->at.z - g->trail[i].z;
            g->drift = sqrtf(dx * dx + dy * dy + dz * dz);
            g->driftSum += g->drift;
            g->drifts++;
            if (g->drift > g->driftMost) {
                g->driftMost = g->drift;
            }
        }
    }
    return 1;
}

static void guestEase(PortMarioGuestOut* out, const float from[3], const float to[3]) {
    float d = 0.0f;
    int i;
    for (i = 0; i < 3; i++) {
        out->from[i] = from[i] - to[i];
        d += out->from[i] * out->from[i];
    }
    out->fold = !(d <= EASE_MOST * EASE_MOST);
    out->ease = !out->fold && d > 0.0f;
    if (out->fold) {
        out->from[0] = out->from[1] = out->from[2] = 0.0f;
    }
}

static void guestForget(PortMarioGuest* g) {
    g->presses = 0;
    g->waiting = 0;
    g->atExit = 0;
}

void portMarioGuestFrame(PortMarioGuest* g, const PortMarioGuestIn* in, PortMarioGuestOut* out) {
    const int led = g->state == PORT_MARIO_LEAD || g->state == PORT_MARIO_WAIT;
    const float own[3] = {in->own.x, in->own.y, in->own.z};
    int host;
    memset(out, 0, sizeof(*out));
    out->run = 100;
    g->pad = in->pad;
    if (!in->may || !g->haveWord || since(in->now, g->wordAt) > WORD_GONE_MS || !(in->groups & PORT_MARIO_WALK)) {
        if (led) {
            guestEase(out, own, in->ghost);
        }
        guestForget(g);
        g->state = PORT_MARIO_OFF;
        if (!in->may) {
            g->haveWord = 0; /* (another room or seat: the next word decides) */
        }
        return;
    }
    out->run = g->word.run;
    g->groups = in->groups & g->word.groups;
    host = !g->word.held && (g->groups & PORT_MARIO_WALK);
    if (led) {
        if (!host || g->word.epoch != g->epoch || in->locked) {
            guestEase(out, own, in->ghost);
            if (!host || g->word.epoch != g->epoch) {
                guestForget(g);
            } else {
                g->waiting = g->atExit = 0; /* (a lock of this game's own, which the host knows nothing of) */
            }
            g->state = out->state = PORT_MARIO_HELD;
            g->holds++;
            return;
        }
    } else {
        if (!host || in->locked || !calmMotion(g->word.at.motion)) {
            g->state = out->state = PORT_MARIO_HELD;
            return;
        }
        /* he starts exactly where the host's Mario stands */
        if (g->leads > 0 && g->word.epoch == g->epoch) {
            /* the host counts on under this epoch: a number may only be used once, whatever its word says so far */
            guestConfirm(g);
        } else {
            guestForget(g);
            g->epoch = g->word.epoch;
            g->seq = g->word.actSeq;
        }
        g->state = PORT_MARIO_LEAD;
        g->leads++;
        memset(g->trail, 0, sizeof(g->trail));
        out->place = 1;
        out->to = g->word.at;
        out->to.motion = M_STAY;
        out->to.sub = 0;
        out->to.vy = out->to.speed = 0.0f;
        {
            const float to[3] = {out->to.x, out->to.y, out->to.z};
            guestEase(out, in->ghost, to);
        }
    }
    if (g->state == PORT_MARIO_WAIT) {
        const int answered = g->waiting > 0 && (int8_t)(g->word.actSeq - (uint8_t)(g->waiting & 0xFF)) >= 0;
        if (answered && g->word.actWhy != PORT_MARIO_WHY_NONE) {
            out->why = g->word.actWhy;
            g->state = PORT_MARIO_LEAD;
        } else if (answered && !g->done) {
            g->done = 1;
            g->doneMs = g->word.ms;
        } else if (answered && since(g->word.ms, g->doneMs) >= DONE_MS) {
            g->state = PORT_MARIO_LEAD; /* (nothing came of it that holds him) */
        } else if (since(in->now, g->waitAt) > (int32_t)(in->rttMs + WAIT_MS)) {
            g->state = PORT_MARIO_LEAD;
        }
        if (g->state == PORT_MARIO_LEAD) {
            g->waiting = 0;
        }
    }
    if (!in->exitFloor) {
        g->atExit = 0;
    } else if (!g->atExit) {
        g->atExit = 1;
        g->exitAt = in->now;
        g->exitPad = in->pad;
    }
    out->stand = g->state == PORT_MARIO_WAIT;
    if (g->atExit == 1) {
        const int32_t stood = since(in->now, g->exitAt) - (int32_t)(in->rttMs + WAIT_MS);
        if (stood > EXIT_MOST_MS || (stood > EXIT_MS && since(g->word.pad, g->exitPad) >= 0)) {
            g->atExit = 2; /* (shut, in the host's game: he may walk until he has left it once) */
        } else if (stood > 0) {
            out->stand = 1;
        }
    }
    out->lead = 1;
    out->state = g->state;
    {
        const uint32_t after = in->pad - 1;
        const int i = (int)(after % PORT_MARIO_TRAIL);
        g->trail[i].pad = after;
        g->trail[i].x = out->place ? out->to.x : own[0];
        g->trail[i].y = out->place ? out->to.y : own[1];
        g->trail[i].z = out->place ? out->to.z : own[2];
    }
}

static void guestWait(PortMarioGuest* g, uint32_t now, int what) {
    if (g->state != PORT_MARIO_WAIT) {
        g->waits++;
        g->waitAt = now;
    }
    g->state = PORT_MARIO_WAIT;
    g->waiting = what;
    g->done = 0;
}

int portMarioGuestMotion(PortMarioGuest* g, uint32_t now, int motion) {
    if (g->state != PORT_MARIO_LEAD && g->state != PORT_MARIO_WAIT) {
        return 1; /* (the host's Mario is drawn: nothing to guard) */
    }
    if (portMarioMotionGroup(motion) & g->groups) {
        return 1;
    }
    if (g->state == PORT_MARIO_LEAD) {
        guestWait(g, now, -1);
    }
    return 0;
}

int portMarioGuestPress(PortMarioGuest* g, uint32_t now, int kind, uint32_t what) {
    PortMarioPress* p;
    int i;
    if (g->state != PORT_MARIO_LEAD || kind <= PORT_MARIO_ACT_NONE || kind >= PORT_MARIO_ACT_COUNT) {
        return 0;
    }
    if (g->presses == PORT_MARIO_PRESSES) {
        /* (a long silence: the oldest jump goes, a talk stays) */
        for (i = 0; i < g->presses - 1 && g->press[i].kind != PORT_MARIO_ACT_JUMP; i++) {
        }
        memmove(&g->press[i], &g->press[i + 1], sizeof(g->press[0]) * (size_t)(g->presses - 1 - i));
        g->presses--;
        g->lostPresses++;
    }
    p = &g->press[g->presses++];
    p->seq = ++g->seq;
    p->kind = (uint8_t)kind;
    p->pad = (uint16_t)g->pad;
    p->what = what;
    if (!(kindGroup(kind) & g->groups)) {
        guestWait(g, now, 0x100 | p->seq);
    }
    return 1;
}

int portMarioGuestSay(const PortMarioGuest* g, uint32_t ms, uint32_t seen, const PortMarioPlace* own, PortMarioSay* out) {
    int i;
    if (g->state != PORT_MARIO_LEAD && g->state != PORT_MARIO_WAIT) {
        return 0;
    }
    memset(out, 0, sizeof(*out));
    out->ms = ms;
    out->epoch = g->epoch;
    out->pad = g->pad - 1;
    out->seen = seen;
    out->at = *own;
    out->at.flags = (uint16_t)((own->flags & ~(PORT_MARIO_AT_EXIT | PORT_MARIO_WAITS)) | PORT_MARIO_LEADS |
                               (g->atExit ? PORT_MARIO_AT_EXIT : 0) | (g->state == PORT_MARIO_WAIT ? PORT_MARIO_WAITS : 0));
    for (i = 0; i < 2 && i < g->presses; i++) {
        out->act[i] = g->press[i];
    }
    return 1;
}

/* ---- the host ---- */

static float hostStep(const PortMarioHost* h) {
    const float s = 2.25f * (float)h->run / 100.0f * 1.15f + 0.2f;
    return h->groups & (PORT_MARIO_STRIKE | PORT_MARIO_PAPER | PORT_MARIO_CRAFT) ? s * 1.6f : s;
}

/* the highest he can be k frames after he left the ground, over it */
static float highest(const PortMarioHost* h, float k) {
    const float half = h->air * 0.5f;
    if (k <= half) {
        return h->rise;
    }
    if (h->hover > 0.0f) {
        /* floating from the top on he sinks a unit a frame, then falls */
        const float t = (k - half - h->hover) / half, sunk = h->rise - (k - half < h->hover ? k - half : h->hover);
        return t <= 0.0f ? sunk : t <= 1.0f ? sunk - h->rise * t * t : sunk - h->rise - 2.0f * h->rise * (t - 1.0f);
    }
    if (k <= h->air) {
        const float t = (k - half) / half;
        return h->rise * (1.0f - t * t);
    }
    return -2.0f * h->rise / half * (k - h->air);
}

static int floorAt(const PortMarioWorld* w, float x, float y, float z, float up, float down, PortMarioFloor* f) {
    memset(f, 0, sizeof(*f));
    return w != NULL && w->floor != NULL && w->floor(w->ctx, x, y, z, up, down, f) && isfinite(f->y);
}

/* a wall between the two places, his body's width past the second */
static int wallBetween(const PortMarioWorld* w, const float a[3], const float b[3], int body) {
    float p[3], q[3];
    const float d = flat(a[0], a[2], b[0], b[2]);
    if (w == NULL || w->wall == NULL) {
        return 1;
    }
    memcpy(p, a, sizeof(p));
    memcpy(q, b, sizeof(q));
    p[1] += WAIST;
    q[1] += WAIST;
    if (body && d > 0.001f) {
        q[0] += (b[0] - a[0]) / d * BODY;
        q[2] += (b[2] - a[2]) / d * BODY;
    }
    return w->wall(w->ctx, p, q);
}

static void hostForget(PortMarioHost* h) {
    h->paths = 0;
    h->tasks = 0;
    h->asked = h->askWait = 0;
    h->dealt = h->taken; /* (what was pressed before a hold is gone with it: the guest counts on from here) */
    h->apart = h->oddAir = h->startWait = 0;
    h->badRun = 0;
    h->silentMs = 0;
    h->padWait = h->strip = 0;
    h->ranOn = 0;
    h->carry = 0;
    h->mark = 0;
    h->haveJumped = 0;
    h->lose = 0;
    h->ways = 0;
    h->bank = BANK_MOST;
}

static void hostHold(PortMarioHost* h, int why) {
    hostForget(h);
    h->epoch++;
    h->why = why > 0 && why < WHY_COUNT ? why : PORT_MARIO_WHY_CANT;
    h->state = PORT_MARIO_HOST_HELD;
    h->holds++;
}

void portMarioHostReset(PortMarioHost* h) {
    const uint32_t epoch = h->epoch;
    memset(h, 0, sizeof(*h));
    h->epoch = epoch + 1;
    h->run = 100;
    h->rise = RISE;
    h->air = AIR;
    h->trust = TRUST_MOST;
    h->msPad = 1000.0f / 60.0f;
}

static void hostWins(PortMarioHost* h, uint32_t now) {
    int i, lately = 1, longer = 1;
    h->hostWins++;
    for (i = 0; i < h->wins; i++) {
        lately += (uint32_t)(now - h->winAt[i]) <= WINS_MS;
        longer += (uint32_t)(now - h->winAt[i]) <= WINS_LONG_MS;
    }
    if (lately >= WINS || longer >= WINS_LONG) {
        hostHold(h, PORT_MARIO_WHY_CANT); /* (no endless tug) */
        h->state = PORT_MARIO_HOST_SHUT;
        h->shuts++;
        return;
    }
    if (h->wins == PORT_MARIO_WINS) {
        memmove(&h->winAt[0], &h->winAt[1], sizeof(h->winAt[0]) * (PORT_MARIO_WINS - 1));
        h->wins--;
    }
    h->winAt[h->wins++] = now;
    hostHold(h, PORT_MARIO_WHY_MISMATCH);
}

void portMarioHostPad(PortMarioHost* h, uint32_t now, uint32_t frame, const PortMarioPad* rec, int n) {
    int i;
    if (h->state == PORT_MARIO_HOST_NONE || rec == NULL || n < 1) {
        return;
    }
    n = n > 8 ? 8 : n;
    if (h->padAny && (since(frame, h->newest) > 1000 || since(frame, h->newest) < -1000)) {
        h->padAny = 0; /* (a count of its own: its game began again) */
    }
    if (!h->padAny) {
        memset(h->pad, 0, sizeof(h->pad));
        h->newest = h->next = frame;
        h->padAny = 1;
    }
    for (i = n - 1; i >= 0; i--) {
        const uint32_t f = frame - (uint32_t)i;
        const int at = (int)(f % PORT_MARIO_PADS);
        if (since(f, h->next) < 0 || since(h->newest, f) >= PORT_MARIO_PADS || (h->pad[at].have && h->pad[at].frame == f)) {
            continue;
        }
        h->pad[at].have = 1;
        h->pad[at].frame = f;
        h->pad[at].rec = rec[i];
    }
    if (since(frame, h->newest) > 0) {
        h->newest = frame;
    }
    if (h->padOnly) {
        /* (a silence of the whole line isn't one of his places alone) */
        const int32_t gap = since(now, h->heardAt);
        h->padOnlyMs += gap < 0 ? 0 : gap > PAD_GAP_MS ? PAD_GAP_MS : gap;
    } else {
        h->padOnly = 1;
        h->padOnlyMs = 0;
    }
    h->heard = 1;
    h->heardAt = now;
}

static int sayCheck(PortMarioHost* h, uint32_t now, const PortMarioWorld* world, const PortMarioSay* say) {
    const PortMarioStep* b = h->paths > 0 ? &h->path[h->paths - 1] : NULL;
    const PortMarioPlace* at = &say->at;
    PortMarioFloor f;
    float dist, reach, high;
    int32_t frames;
    int ground;
    const int32_t dt = since(now, h->creditAt);
    h->creditAt = now;
    h->credit += (dt < 0 ? 0.0f : dt > 6000 ? 6000.0f : (float)dt) * 0.066f;
    if (h->credit > CREDIT_MOST) {
        h->credit = CREDIT_MOST;
    }
    ground = (at->flags & PORT_MARIO_GROUND) && floorAt(world, at->x, at->y, at->z, 10.0f, 14.0f, &f) &&
             fabsf(f.y - at->y) <= 14.0f;
    if (b == NULL) {
        /* the first of this epoch: where he was given back */
        const int32_t gone = since(now, h->awaitAt);
        const float far = (h->state == PORT_MARIO_HOST_AWAIT ? FAR : TRUST_MOST) +
                          (gone < 0 ? 0.0f : gone > LOST_MS ? (float)LOST_MS : (float)gone) * 0.06f * APART_STEP;
        if (flat(at->x, at->z, h->mario.x, h->mario.z) > far || fabsf(at->y - h->mario.y) > far) {
            return PORT_MARIO_SAY_APART;
        }
        h->baseY = h->mario.y;
        h->basePad = say->pad;
        h->bank = BANK_MOST;
        /* (it may come late, with all that was sent since: he has been free from awaitAt on) */
        h->credit = 40.0f + (float)(gone < 0 ? 0 : gone > LOST_MS ? LOST_MS : gone) * 0.066f;
        if (ground) {
            h->baseY = at->y;
        }
        return PORT_MARIO_SAY_TAKEN;
    }
    frames = since(say->pad, b->pad);
    if ((float)frames > h->credit) {
        return PORT_MARIO_SAY_AHEAD;
    }
    dist = flat(at->x, at->z, b->at.x, b->at.z);
    reach = (float)frames * hostStep(h);
    if (dist > reach + h->bank) {
        return PORT_MARIO_SAY_FAST;
    }
    high = highest(h, (float)since(say->pad, h->basePad));
    if (!ground && floorAt(world, at->x, at->y, at->z, 10.0f, 8.0f * (float)(frames < 8 ? frames : 8), &f) &&
        f.y + h->rise > h->baseY + high) {
        /* (a landing between two places isn't told: he may have jumped again from here) */
        h->baseY = f.y;
        h->basePad = say->pad;
        high = h->rise;
    }
    if (ground) {
        const float steps = 3.0f * (float)frames + 10.0f; /* (stairs) */
        high = high > steps ? high : steps;
    }
    if (at->y > h->baseY + high + 4.0f) {
        /* a longer gap: over a floor within a jump's height he may be at the top of another one (nobody hovers to an
           edge and flies a whole jump on from there) */
        if (!floorAt(world, at->x, at->y, at->z, 10.0f, h->rise + 4.0f, &f)) {
            return PORT_MARIO_SAY_HIGH;
        }
        h->baseY = f.y;
        h->basePad = say->pad - (uint32_t)(h->air * 0.5f);
    }
    h->credit -= (float)frames;
    h->bank += 0.1f * (float)frames - (dist > reach ? dist - reach : 0.0f);
    h->bank = h->bank > BANK_MOST ? BANK_MOST : h->bank < 0.0f ? 0.0f : h->bank;
    if (ground) {
        h->baseY = at->y;
        h->basePad = say->pad;
    }
    return PORT_MARIO_SAY_TAKEN;
}

static void takePresses(PortMarioHost* h, const PortMarioSay* say) {
    int i;
    h->pressTo = say->pad;
    for (i = 0; i < 2; i++) {
        const PortMarioPress* a = &say->act[i];
        const uint32_t pad = say->pad - (uint32_t)(uint16_t)((uint16_t)say->pad - a->pad);
        const int ahead = (int8_t)(a->seq - h->taken);
        if (a->kind == PORT_MARIO_ACT_NONE || a->kind >= PORT_MARIO_ACT_COUNT || since(say->pad, pad) > 1000) {
            continue;
        }
        if (i == 1) {
            h->pressTo = pad; /* (both full: a later one may still wait at the guest's) */
        }
        if (ahead <= 0 || ahead > 32 || h->tasks == PORT_MARIO_PRESSES) {
            continue;
        }
        h->taken = a->seq;
        h->task[h->tasks].seq = a->seq;
        h->task[h->tasks].kind = a->kind;
        h->task[h->tasks].pad = pad;
        h->task[h->tasks].what = a->what;
        h->tasks++;
    }
}

int portMarioHostSay(PortMarioHost* h, uint32_t now, const PortMarioWorld* world, const PortMarioSay* say) {
    PortMarioStep* s;
    const PortMarioStep* b;
    int r, afterStall;
    if ((h->state != PORT_MARIO_HOST_AWAIT && h->state != PORT_MARIO_HOST_LATE && h->state != PORT_MARIO_HOST_LEAD &&
         h->state != PORT_MARIO_HOST_SLIDE) || say->epoch != h->epoch) {
        h->said[PORT_MARIO_SAY_OLD]++;
        return PORT_MARIO_SAY_OLD;
    }
    if (!placeOk(&say->at) || say->at.motion >= M_COUNT) {
        h->said[PORT_MARIO_SAY_BROKEN]++;
        return PORT_MARIO_SAY_BROKEN;
    }
    b = h->paths > 0 ? &h->path[h->paths - 1] : NULL;
    if (b != NULL && since(say->pad, b->pad) <= 0) {
        h->said[PORT_MARIO_SAY_OLD]++;
        return PORT_MARIO_SAY_OLD;
    }
    r = sayCheck(h, now, world, say);
    h->said[r]++;
    if (r != PORT_MARIO_SAY_TAKEN) {
        if (++h->badRun >= BAD_RUN) {
            h->lose = 1;
            h->lostTo = PORT_MARIO_LOST_LIES;
        }
        return r;
    }
    h->badRun = 0;
    afterStall = b != NULL && since(now, h->saidAt) > SILENT_MS;
    if (afterStall && since(now, h->saidAt) > h->silentMs) {
        h->silentMs = since(now, h->saidAt);
    }
    if (b != NULL) {
        const int32_t ms = since(say->ms, b->ms), n = since(say->pad, b->pad);
        if (ms < 0 || ms > (int32_t)(now - h->saidAt) + CLOCK_JUMP_MS) {
            portNetSmoothReset(&h->smooth); /* (another clock) */
        } else if (n <= 60 && ms > 0) {
            float per = (float)ms / (float)n;
            per = per < 8.0f ? 8.0f : per > 50.0f ? 50.0f : per;
            h->msPad += (per - h->msPad) * 0.05f;
        }
    }
    if (!afterStall) {
        portNetSmoothAdd(&h->smooth, now, (int32_t)(now - say->ms));
    }
    if (h->paths == PORT_MARIO_PATH) {
        memmove(&h->path[0], &h->path[1], sizeof(h->path[0]) * (PORT_MARIO_PATH - 1));
        h->paths--;
    }
    s = &h->path[h->paths++];
    s->ms = say->ms;
    s->pad = say->pad;
    s->seen = say->seen;
    s->at = say->at;
    takePresses(h, say);
    if (!h->padAny || since(say->pad, h->newest) > 1000 || since(say->pad, h->newest) < -1000) {
        memset(h->pad, 0, sizeof(h->pad));
        h->newest = h->next = say->pad;
        h->padAny = 1;
    }
    if (since(say->pad, h->newest) > 0) {
        h->newest = say->pad;
    }
    h->saidAt = h->heardAt = now;
    h->padOnly = 0;
    h->heard = 1;
    return PORT_MARIO_SAY_TAKEN;
}

/* the guest's place after controller frame n: 1 known */
static int pathAt(const PortMarioHost* h, uint32_t n, PortMarioStep* out) {
    int i;
    const PortMarioStep *a, *b;
    for (i = h->paths - 1; i >= 0 && since(h->path[i].pad, n) > 0; i--) {
    }
    if (i < 0) {
        return 0;
    }
    a = &h->path[i];
    *out = *a;
    out->pad = n;
    if (a->pad == n) {
        return 1;
    }
    if (i + 1 < h->paths) {
        const float t = (float)since(n, a->pad) / (float)since(h->path[i + 1].pad, a->pad);
        b = &h->path[i + 1];
        out->at.x += (b->at.x - a->at.x) * t;
        out->at.y += (b->at.y - a->at.y) * t;
        out->at.z += (b->at.z - a->at.z) * t;
        out->ms = a->ms + (uint32_t)(int64_t)((double)since(b->ms, a->ms) * t);
        out->seen = a->seen == 0 || b->seen == 0 ? 0 : a->seen + (uint32_t)(int64_t)((double)since(b->seen, a->seen) * t);
        if (!(b->at.flags & PORT_MARIO_GROUND)) {
            out->at.flags = (uint16_t)(out->at.flags & ~PORT_MARIO_GROUND);
        }
        return 1;
    }
    if ((a->at.flags & PORT_MARIO_GROUND) && a->at.speed == 0.0f) {
        return 1;
    }
    if (i > 0 && since(n, a->pad) <= 4 && since(a->pad, h->path[i - 1].pad) <= 8 &&
        (a->at.flags & h->path[i - 1].at.flags & PORT_MARIO_GROUND)) {
        const float t = (float)since(n, a->pad) / (float)since(a->pad, h->path[i - 1].pad);
        out->at.x += (a->at.x - h->path[i - 1].at.x) * t;
        out->at.z += (a->at.z - h->path[i - 1].at.z) * t;
        return 1;
    }
    return 0;
}

static void dealt(PortMarioHost* h, int why) {
    h->dealt = h->task[0].seq;
    h->dealtWhy = (uint8_t)why;
    h->tasks--;
    memmove(&h->task[0], &h->task[1], sizeof(h->task[0]) * (size_t)h->tasks);
    h->asked = h->askWait = 0;
}

void portMarioHostAnswer(PortMarioHost* h, int why) {
    if (h->asked && h->tasks > 0) {
        dealt(h, why > 0 && why < WHY_COUNT ? why : 0);
    }
}

/* could he have walked and jumped from a to b on this room's floors? */
static int walkable(const PortMarioHost* h, const PortMarioWorld* w, const float a[3], const float b[3]) {
    const float d = flat(a[0], a[2], b[0], b[2]);
    const float leap = 2.25f * (float)h->run / 100.0f * (h->air + 0.75f * h->hover) + 12.0f;
    const int n = (int)(d / 12.0f) + 1;
    float y = a[1], gap = 0.0f;
    int i;
    for (i = 1; i <= n; i++) {
        const float t = (float)i / (float)n;
        PortMarioFloor f;
        const int has = floorAt(w, a[0] + (b[0] - a[0]) * t, y, a[2] + (b[2] - a[2]) * t, h->rise, h->rise + 600.0f, &f);
        gap += d / (float)n;
        if (has && f.y >= y - 40.0f) {
            y = f.y;
            gap = 0.0f;
        } else if (gap > leap) {
            if (!has) {
                return 0;
            }
            y = f.y; /* (too wide to jump: he is down there) */
            gap = 0.0f;
        }
    }
    return b[1] <= y + h->rise;
}

/* the guest is right about the place, if the host's room agrees: 1 he slides there */
static int settle(PortMarioHost* h, uint32_t now, const PortMarioWorld* w, const PortMarioPlace* g) {
    const PortMarioPlace* m = &h->mario;
    const int fell = !(m->flags & PORT_MARIO_GROUND) && h->haveFirm;
    const float from[3] = {fell ? h->firm.x : m->x, fell ? h->firm.y : m->y, fell ? h->firm.z : m->z};
    const float to[3] = {g->x, g->y, g->z};
    const float d = sqrtf((to[0] - from[0]) * (to[0] - from[0]) + (to[1] - from[1]) * (to[1] - from[1]) +
                          (to[2] - from[2]) * (to[2] - from[2]));
    const int32_t gone = since(now, h->togetherAt);
    const float went = (float)(gone < 0 ? 0 : gone > LOST_MS ? LOST_MS : gone) * 0.06f * APART_STEP;
    const float over = d > went ? d - went : 0.0f;
    const int32_t dt = since(now, h->trustAt);
    PortMarioFloor f;
    float top;
    h->trust += (dt < 0 ? 0.0f : dt > 60000 ? 60000.0f : (float)dt) * TRUST_MS;
    h->trust = h->trust > TRUST_MOST ? TRUST_MOST : h->trust;
    h->trustAt = now;
    h->lostTo = !(g->flags & PORT_MARIO_GROUND) ? PORT_MARIO_LOST_AIR
                : over > h->trust               ? PORT_MARIO_LOST_TRUST
                : !floorAt(w, to[0], to[1], to[2], 10.0f, 14.0f, &f) || !f.still || fabsf(f.y - to[1]) > 10.0f
                    ? PORT_MARIO_LOST_FLOOR
                : !walkable(h, w, from, to) ? PORT_MARIO_LOST_GROUND
                                            : PORT_MARIO_LOST_NONE;
    if (h->lostTo != PORT_MARIO_LOST_NONE) {
        return 0;
    }
    h->ways = 0;
    h->wayAt = 0;
    if (fell) {
        memcpy(h->way[h->ways++], from, sizeof(from));
    }
    if (wallBetween(w, from, to, 0)) {
        /* over it, as high as he jumps */
        float a[3], b[3];
        memcpy(a, from, sizeof(a));
        memcpy(b, to, sizeof(b));
        top = (from[1] < to[1] ? from[1] : to[1]) + h->rise * 0.8f;
        a[1] = a[1] > top ? a[1] : top;
        b[1] = b[1] > top ? b[1] : top;
        if (wallBetween(w, from, a, 0) || wallBetween(w, a, b, 0) || wallBetween(w, b, to, 0)) {
            h->lostTo = PORT_MARIO_LOST_WALL;
            return 0;
        }
        memcpy(h->way[h->ways++], a, sizeof(a));
        memcpy(h->way[h->ways++], b, sizeof(b));
    }
    memcpy(h->way[h->ways++], to, sizeof(to));
    h->trust -= over;
    h->togetherAt = now;
    h->silentMs = 0;
    h->slideFrames = h->slideBlocked = 0;
    h->state = PORT_MARIO_HOST_SLIDE;
    h->settles++;
    return 1;
}

/* the guest stands still and may leave that unsaid for a while */
static int stillSaid(const PortMarioHost* h) {
    const PortMarioPlace* at = &h->path[h->paths > 0 ? h->paths - 1 : 0].at;
    return h->paths > 0 && (at->flags & PORT_MARIO_GROUND) && at->speed == 0.0f && h->cur.sx == 0 && h->cur.sy == 0;
}

/* running on as his last places go, he would be over an edge in a few frames */
static int edgeAhead(const PortMarioHost* h, const PortMarioWorld* w) {
    const PortMarioPlace* m = &h->mario;
    const PortMarioStep *b, *a;
    PortMarioFloor f;
    float d;
    if (h->paths < 2) {
        return 0;
    }
    b = &h->path[h->paths - 1];
    a = &h->path[h->paths - 2];
    d = flat(a->at.x, a->at.z, b->at.x, b->at.z);
    return d > 0.1f && !floorAt(w, m->x + (b->at.x - a->at.x) / d * EDGE, m->y, m->z + (b->at.z - a->at.z) / d * EDGE, 20.0f,
                                40.0f, &f);
}

/* how much of the last step has gone by, the next one being due in -past frames */
static float drawnPart(float past) {
    const float part = past + 1.0f + EARLY;
    return part < 0.0f ? 0.0f : part > 1.0f ? 1.0f : part;
}

/* a press in controller frame n was a jump, as the guest told */
static int jumpTold(const PortMarioHost* h, uint32_t n) {
    int i;
    for (i = 0; i < h->tasks; i++) {
        if (h->task[i].pad == n && h->task[i].kind == PORT_MARIO_ACT_JUMP) {
            return 1;
        }
    }
    return 0;
}

/* the next frame to play is like the last one, or never came */
static int nextAlike(const PortMarioHost* h) {
    const int at = (int)(h->next % PORT_MARIO_PADS);
    if (!h->pad[at].have || h->pad[at].frame != h->next) {
        return !jumpTold(h, h->next);
    }
    return memcmp(&h->pad[at].rec, &h->cur, sizeof(h->cur)) == 0;
}

/* an emote or a pick is one frame's mark (player_menu.h's PORT_PLAYER_MENU_MARK): given out once, never repeated */
static int marked(uint8_t a) {
    return a >= 0xD0;
}

/* the controller frame due now. 1: out's pad is set to it, and h->next is past it */
static int play(PortMarioHost* h, const PortMarioHostIn* in, const PortMarioWorld* w, PortMarioHostOut* out) {
    const PortMarioStep* last = &h->path[h->paths - 1];
    const int32_t quiet = since(in->now, h->heardAt);
    PortMarioPad rec;
    int32_t behind, lag, known;
    float due, past;
    int real, n;
    behind = portNetSmoothStep(&h->smooth, in->now, BEHIND_MAX, 0);
    due = (float)((int32_t)(in->now - last->ms) - behind) / h->msPad;
    due = due > 600.0f ? 600.0f : due < -600.0f ? -600.0f : due;
    if (since(h->newest, h->next) > PORT_MARIO_PADS - 8) {
        h->dropped += (unsigned)(since(h->newest, h->next) - LAG_FORCE);
        h->next = h->newest - LAG_FORCE;
    }
    past = due - (float)since(h->next, last->pad); /* since the next one was due */
    known = since(h->newest, h->next);
    while (h->ranOn > 0 && known >= 0 && nextAlike(h)) {
        h->next++; /* (its step was made already, before it was here) */
        h->ranOn--;
        known--;
        past -= 1.0f;
    }
    lag = (int32_t)floorf(past);
    lag = lag > known ? known : lag < 0 ? 0 : lag;
    out->padKind = PORT_MARIO_PAD_PLAY;
    out->pad = h->cur;
    if (h->strip) {
        out->pad.button &= (uint16_t)~BUTTON_A;
    }
    if (quiet > SILENT_MS + (stillSaid(h) ? in->sameMs : 0) && known < 0) {
        out->padKind = PORT_MARIO_PAD_LETGO; /* (he never runs on into a pit by himself) */
        h->letGo++;
        return 0;
    }
    /* he is drawn between the last two frames' places, so that a slower guest's steps don't show as hops */
    out->part = drawnPart(past - (float)h->ranOn);
    if (past - (float)h->ranOn < -EARLY) {
        out->skip = 1; /* (the guest's game is slower than this one: a step more would be one he never made) */
        h->skips++;
        return 0;
    }
    if (known < 0) {
        /* due, and not here: on as the last, but not over an edge he may have jumped from meanwhile */
        if ((h->mario.flags & PORT_MARIO_GROUND) && edgeAhead(h, w)) {
            out->padKind = PORT_MARIO_PAD_LETGO;
            return 0;
        }
        h->ranOn++;
        out->part = drawnPart(past - (float)h->ranOn);
        return 0;
    }
    for (n = 0; n < 4 && lag > 0; n++) {
        /* late: one that is like its neighbour can go */
        if (!nextAlike(h)) {
            break;
        }
        h->next++;
        h->dropped++;
        lag--;
    }
    while (lag > LAG_FORCE) {
        const int at = (int)(h->next % PORT_MARIO_PADS);
        if (h->pad[at].have && h->pad[at].frame == h->next) {
            h->carry |= (uint16_t)(h->pad[at].rec.button & ~h->cur.button & ~BUTTON_A);
            h->mark = marked(h->pad[at].rec.a) ? h->pad[at].rec.a : h->mark;
            if (!(h->pad[at].rec.button & BUTTON_A)) {
                h->strip = 0;
            } else if (!(h->cur.button & BUTTON_A)) {
                h->strip = !jumpTold(h, h->next); /* (still down in the frame that is played: a new press there) */
            }
            h->cur = h->pad[at].rec;
            h->cur.a = marked(h->cur.a) ? 0 : h->cur.a;
        }
        h->next++;
        h->dropped++;
        lag--;
    }
    {
        const int at = (int)(h->next % PORT_MARIO_PADS);
        real = h->pad[at].have && h->pad[at].frame == h->next;
        rec = real ? h->pad[at].rec : h->cur;
        if (!real && jumpTold(h, h->next)) {
            rec.button |= BUTTON_A; /* (that frame was lost, the word of its jump wasn't) */
        }
    }
    if ((rec.button & BUTTON_A) && !(h->cur.button & BUTTON_A)) {
        /* what was it for? A jump goes on; a talk is never turned into one */
        const int jump = jumpTold(h, h->next);
        if (!jump && since(h->pressTo, h->next) < 0 && h->padWait < PRESS_WAIT && lag < LAG_FORCE) {
            h->padWait++;
            if ((h->mario.flags & PORT_MARIO_GROUND) && edgeAhead(h, w)) {
                out->skip = 1;
            } else {
                h->ranOn++;
            }
            return 0;
        }
        h->strip = !jump;
        if (jump) {
            h->jumped = h->next;
            h->haveJumped = 1;
        }
    } else if (!(rec.button & BUTTON_A)) {
        h->strip = 0;
    }
    h->padWait = h->ranOn = 0;
    h->filled += !real;
    h->cur = rec;
    h->cur.a = marked(rec.a) ? 0 : rec.a;
    h->next++;
    out->part = drawnPart(due - (float)since(h->next, last->pad));
    out->pad = rec;
    out->pad.button |= h->carry;
    h->carry = 0;
    if (h->mark != 0 && !marked(rec.a)) {
        out->pad.a = h->mark;
        h->mark = 0;
    }
    if (h->strip) {
        out->pad.button &= (uint16_t)~BUTTON_A;
    }
    return 1;
}

static void presses(PortMarioHost* h, const PortMarioHostIn* in, PortMarioHostOut* out) {
    const PortMarioTask* t = &h->task[0];
    const uint32_t played = h->next - 1;
    PortMarioStep g;
    if (h->tasks == 0) {
        return;
    }
    if (h->asked) {
        if (++h->askWait > 60) {
            dealt(h, PORT_MARIO_WHY_CANT);
        }
        return;
    }
    if (since(t->pad, played) > 0) {
        return; /* (its frame hasn't been played) */
    }
    if (kindGroup(t->kind) & h->groups) {
        const int at = (int)(t->pad % PORT_MARIO_PADS);
        const int came = t->kind == PORT_MARIO_ACT_JUMP ? h->haveJumped && h->jumped == t->pad
                                                        : h->pad[at].have && h->pad[at].frame == t->pad;
        if (came) {
            dealt(h, PORT_MARIO_WHY_NONE);
        } else if ((h->mario.flags & PORT_MARIO_GROUND) && (float)since(played, t->pad) < h->air && pathAt(h, played, &g) &&
                   (t->kind == PORT_MARIO_ACT_JUMP ? !(g.at.flags & PORT_MARIO_GROUND)
                                                   : portMarioMotionGroup(g.at.motion) == kindGroup(t->kind))) {
            out->start = t->kind; /* (its controller frames were lost: he starts it a moment late) */
            h->lateJumps++;
            dealt(h, PORT_MARIO_WHY_NONE);
        } else {
            dealt(h, PORT_MARIO_WHY_MOVED);
        }
        return;
    }
    if (t->kind != PORT_MARIO_ACT_TALK && t->kind != PORT_MARIO_ACT_CHECK) {
        /* a move that is off goes by the controller; here only if that frame never came */
        const int at = (int)(t->pad % PORT_MARIO_PADS);
        if (h->pad[at].have && h->pad[at].frame == t->pad) {
            dealt(h, PORT_MARIO_WHY_NONE);
            return;
        }
    }
    /* where the guest stood, first */
    if (!pathAt(h, t->pad, &g)) {
        dealt(h, PORT_MARIO_WHY_MOVED);
        return;
    }
    if (flat(g.at.x, g.at.z, in->mario.x, in->mario.z) > 6.0f && ++h->askWait < APART_FRAMES + 10) {
        return;
    }
    if (flat(g.at.x, g.at.z, in->mario.x, in->mario.z) > FAR) {
        dealt(h, PORT_MARIO_WHY_MOVED);
        return;
    }
    out->ask = t->kind;
    out->askWhat = t->what;
    out->askAt = g.at;
    h->asked = 1;
    h->askWait = 0;
}

/* one checked step towards g: 1 made */
static int pull(PortMarioHost* h, const PortMarioWorld* w, const PortMarioPlace* g, int air, PortMarioHostOut* out) {
    const PortMarioPlace* m = &h->mario;
    const float at[3] = {m->x, m->y, m->z};
    float d[3] = {g->x - m->x, air ? g->y - m->y : 0.0f, g->z - m->z}, to[3];
    const float far = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    float step = far;
    PortMarioFloor f;
    if (far < 0.01f) {
        return 1;
    }
    if (far >= NEAR) {
        step = PULL_LEAST + PULL_PART * far;
        step = step > far ? far : step;
    }
    to[0] = at[0] + d[0] / far * step;
    to[1] = at[1] + d[1] / far * step;
    to[2] = at[2] + d[2] / far * step;
    if (wallBetween(w, at, to, 1)) {
        return 0;
    }
    if (air) {
        /* (his feet too: not into the side of what he jumps on) */
        const float a[3] = {at[0], at[1] - WAIST + 2.0f, at[2]}, b[3] = {to[0], to[1] - WAIST + 2.0f, to[2]};
        if (wallBetween(w, a, b, 0)) {
            return 0;
        }
    }
    if (!air && !floorAt(w, to[0], to[1], to[2], 20.0f, 30.0f, &f)) {
        return 0; /* (never over an edge) */
    }
    memcpy(out->to, to, sizeof(to));
    out->move = PORT_MARIO_MOVE_STEP;
    h->pulls++;
    h->pullSum += step;
    if (step > h->pullMost) {
        h->pullMost = step;
    }
    return 1;
}

/* the controller frame whose place he is at: the last one played, or as many past it as he ran on without them */
static uint32_t stepsMade(const PortMarioHost* h) {
    return h->next - 1 + (uint32_t)h->ranOn;
}

/* the two Marios after the same controller frame */
static void compare(PortMarioHost* h, const PortMarioHostIn* in, const PortMarioWorld* w, PortMarioHostOut* out) {
    const PortMarioPlace* m = &h->mario;
    const PortMarioStep* last = &h->path[h->paths - 1];
    PortMarioStep g;
    const uint32_t made = stepsMade(h);
    float d, dy;
    int air, guestAir, far, odd, blocked = 0;
    if (!pathAt(h, made, &g) || (since(in->now, h->saidAt) > SILENT_MS && since(made, last->pad) >= 0 && last->at.speed != 0.0f)) {
        return; /* (nothing to go by: a silence is judged when it ends) */
    }
    air = !(m->flags & PORT_MARIO_GROUND);
    guestAir = !(g.at.flags & PORT_MARIO_GROUND);
    d = flat(m->x, m->z, g.at.x, g.at.z);
    dy = fabsf(g.at.y - m->y);
    if (d > h->apartMost) {
        h->apartMost = d;
    }
    far = d > FAR || dy > FAR;
    odd = air != guestAir || (!air && dy > 15.0f) ||
          (!air && d > NEAR && m->ground != 0 && g.at.ground != 0 && m->ground != g.at.ground) ||
          portMarioMotionGroup(m->motion) != portMarioMotionGroup(g.at.motion);
    h->oddAir = !air && guestAir ? h->oddAir + 1 : 0;
    if (!far && !(h->oddAir > 3)) {
        blocked = !pull(h, w, &g.at, air && guestAir, out);
    }
    if (far || h->oddAir > 3) {
        out->padKind = PORT_MARIO_PAD_LETGO; /* (his own steps would only take him farther) */
    }
    if (!far && !odd && !blocked) {
        h->apart = h->startWait = 0;
        if (flat(m->x, m->z, last->at.x, last->at.z) < FAR) { /* (not only on the way across a silence) */
            h->togetherAt = in->now;
            h->silentMs = 0;
        }
        return;
    }
    h->apart++;
    if (h->apart == APART_FRAMES && !far && !h->startWait && portMarioMotionGroup(g.at.motion) != PORT_MARIO_WALK &&
        portMarioMotionGroup(m->motion) == PORT_MARIO_WALK && !air && !guestAir) {
        /* in another move for long: the host's Mario begins it too (a stick circle cut by losses) */
        static const uint8_t kStart[] = {PORT_MARIO_ACT_SPIN_HAMMER, 0, PORT_MARIO_ACT_PAPER, PORT_MARIO_ACT_TUBE, 0,
                                         PORT_MARIO_ACT_PLANE, PORT_MARIO_ACT_BOAT};
        const int k = g.at.motion - 0x13;
        out->start = k >= 0 && k < (int)sizeof(kStart) ? kStart[k] : 0;
        h->startWait = 1;
        h->apart = 0;
        return;
    }
    if (h->apart < APART_FRAMES && !(far && h->silentMs > SILENT_MS && (last->at.flags & PORT_MARIO_GROUND))) {
        return;
    }
    if (!(last->at.flags & PORT_MARIO_GROUND) && h->apart < APART_MOST) {
        return; /* (still in the air: where he comes down decides) */
    }
    if (settle(h, in->now, w, &last->at)) {
        out->guestWon = 1;
        return;
    }
    h->lose = 1;
}

/* along the way settle() found, to the place it judged and no farther: where the guest has gone on to meanwhile is
   judged again from there */
static void slide(PortMarioHost* h, uint32_t now, const PortMarioWorld* w, PortMarioHostOut* out) {
    const PortMarioPlace* m = &h->mario;
    const float at[3] = {m->x, m->y, m->z};
    float to[3], d[3], far;
    const int lastWay = h->wayAt >= h->ways - 1;
    out->move = PORT_MARIO_MOVE_SLIDE;
    memcpy(out->to, at, sizeof(at));
    if (++h->slideFrames > SLIDE_FRAMES || h->slideBlocked > APART_FRAMES) {
        h->lose = 1;
        h->lostTo = PORT_MARIO_LOST_SLIDE;
        return;
    }
    memcpy(to, h->way[h->wayAt], sizeof(to));
    d[0] = to[0] - at[0];
    d[1] = to[1] - at[1];
    d[2] = to[2] - at[2];
    far = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    if (far > SLIDE_STEP) {
        to[0] = at[0] + d[0] / far * SLIDE_STEP;
        to[1] = at[1] + d[1] / far * SLIDE_STEP;
        to[2] = at[2] + d[2] / far * SLIDE_STEP;
    }
    if (lastWay) {
        PortMarioFloor f;
        if (wallBetween(w, at, to, 0)) {
            h->slideBlocked++; /* (one that closed meanwhile) */
            return;
        }
        if (far > SLIDE_STEP && floorAt(w, to[0], to[1], to[2], h->rise, 20.0f, &f) && f.y > to[1]) {
            to[1] = f.y; /* (over the steps between) */
        }
    }
    memcpy(out->to, to, sizeof(to));
    if (far > SLIDE_STEP) {
        return;
    }
    if (!lastWay) {
        h->wayAt++;
        return;
    }
    h->state = PORT_MARIO_HOST_LEAD;
    h->apart = 0;
    h->ways = 0;
    h->silentMs = since(now, h->togetherAt); /* (the time he had to go on) */
    h->next = h->path[h->paths - 1].pad + 1;
    h->ranOn = 0;
    {
        const int i = (int)((h->next - 1) % PORT_MARIO_PADS);
        if (h->pad[i].have && h->pad[i].frame == h->next - 1) {
            h->cur = h->pad[i].rec;
            h->cur.a = marked(h->cur.a) ? 0 : h->cur.a;
        }
    }
    h->strip = (h->cur.button & BUTTON_A) != 0;
}

void portMarioHostFrame(PortMarioHost* h, const PortMarioHostIn* in, const PortMarioWorld* world, PortMarioHostOut* out) {
    const int ground = (in->mario.flags & PORT_MARIO_GROUND) != 0;
    int free;
    memset(out, 0, sizeof(*out));
    out->padKind = PORT_MARIO_PAD_TODAY;
    out->part = 1.0f;
    h->mario = in->mario;
    h->run = in->run < 50 ? 100 : in->run > 400 ? 400 : in->run;
    h->groups = in->groups;
    h->rise = in->rise > 0.0f ? in->rise : RISE;
    h->air = in->air > 0.0f ? in->air : AIR;
    h->hover = in->hover > 0.0f && in->hover < 1000.0f ? in->hover : 0.0f;
    if (h->msPad < 8.0f) {
        h->msPad = 1000.0f / 60.0f; /* (a struct only zeroed) */
        h->trust = TRUST_MOST;
    }
    if (!in->may || !(in->groups & PORT_MARIO_WALK) || !placeOk(&in->mario)) {
        if (h->state != PORT_MARIO_HOST_NONE) {
            hostHold(h, PORT_MARIO_WHY_CANT);
            h->state = PORT_MARIO_HOST_NONE;
            h->padAny = 0;
        }
        out->word.epoch = h->epoch;
        out->word.held = PORT_MARIO_WHY_CANT;
        out->word.actSeq = h->dealt;
        return;
    }
    if (h->state == PORT_MARIO_HOST_NONE || in->room != h->room) {
        hostHold(h, PORT_MARIO_WHY_ROOM);
        h->room = in->room;
        h->wins = h->noShow = 0;
        h->haveFirm = 0;
    }
    if (ground) {
        PortMarioFloor f;
        if (h->state == PORT_MARIO_HOST_LEAD && floorAt(world, in->mario.x, in->mario.y, in->mario.z, 10.0f, 14.0f, &f) && f.still) {
            h->firm = in->mario;
            h->haveFirm = 1;
        }
    }
    free = in->free && (portMarioMotionGroup(in->mario.motion) & in->groups);
    if (h->state >= PORT_MARIO_HOST_AWAIT && h->state <= PORT_MARIO_HOST_SLIDE && !free) {
        hostHold(h, in->free ? PORT_MARIO_WHY_BUSYMOVE : in->why);
    }
    if (h->state >= PORT_MARIO_HOST_LEAD && h->state <= PORT_MARIO_HOST_SLIDE) {
        if (since(in->now, h->saidAt) > LOST_MS && since(in->now, h->heardAt) > LOST_MS) {
            hostHold(h, PORT_MARIO_WHY_MISMATCH); /* (gone that long: back where the host has him) */
        } else if (h->lose) {
            out->hostWon = 1;
            hostWins(h, in->now);
        } else if (h->padOnly && h->padOnlyMs > GAVE_UP_MS + (stillSaid(h) ? in->sameMs : 0)) {
            hostHold(h, PORT_MARIO_WHY_MISMATCH); /* (a lock or a menu on its side) */
            h->state = PORT_MARIO_HOST_LATE;
        }
    }
    if (h->state == PORT_MARIO_HOST_HELD && !out->hostWon && free && ground && calmMotion(in->mario.motion)) {
        h->state = PORT_MARIO_HOST_AWAIT;
        h->awaitAt = in->now;
    }
    if (h->state == PORT_MARIO_HOST_AWAIT || h->state == PORT_MARIO_HOST_LATE) {
        uint32_t wait = in->rttMs + AWAIT_MS;
        wait = wait > AWAIT_MAX_MS ? AWAIT_MAX_MS : wait;
        if (h->paths > 0) {
            /* there he is: what was pressed before counts no more */
            const int32_t gone = since(in->now, h->awaitAt);
            h->silentMs = gone > SILENT_MS ? gone : 0;
            h->togetherAt = h->awaitAt;
            h->state = PORT_MARIO_HOST_LEAD;
            h->noShow = 0;
            h->next = h->path[0].pad + 1;
            h->ranOn = 0;
            if (since(h->next, h->newest) > 1) {
                h->newest = h->next - 1;
            }
            {
                const int at = (int)(h->path[0].pad % PORT_MARIO_PADS);
                memset(&h->cur, 0, sizeof(h->cur));
                if (h->pad[at].have && h->pad[at].frame == h->path[0].pad) {
                    h->cur = h->pad[at].rec;
                    h->cur.a = marked(h->cur.a) ? 0 : h->cur.a;
                }
                h->strip = (h->cur.button & BUTTON_A) != 0;
            }
        } else if (h->lose) {
            hostWins(h, in->now);
            out->hostWon = 1;
        } else if (h->state == PORT_MARIO_HOST_AWAIT && (h->noShow >= 2 || since(in->now, h->awaitAt) > (int32_t)wait)) {
            h->state = PORT_MARIO_HOST_LATE; /* (never frozen for a guest who can't take him) */
            h->noShow++;
        } else if (h->state == PORT_MARIO_HOST_AWAIT) {
            out->padKind = PORT_MARIO_PAD_LETGO;
        } else if (h->state == PORT_MARIO_HOST_LATE && h->heard && since(in->now, h->heardAt) > STALE_MS) {
            out->padKind = PORT_MARIO_PAD_LETGO;
        }
    }
    if (h->state == PORT_MARIO_HOST_SLIDE) {
        out->padKind = PORT_MARIO_PAD_LETGO;
        slide(h, in->now, world, out);
    } else if (h->state == PORT_MARIO_HOST_LEAD) {
        PortMarioHostOut c = *out;
        int jumps = 0;
        compare(h, in, world, &c);
        out->word.pad = stepsMade(h); /* (the place this frame's message has) */
        if (h->state == PORT_MARIO_HOST_LEAD) {
            presses(h, in, out);
            jumps = play(h, in, world, out) && h->haveJumped && h->jumped == h->next - 1;
            if (c.start && !out->start) {
                out->start = c.start;
            }
            if (out->skip && out->ask) {
                /* (what is asked needs a frame of his; the guest made none: he stands in it) */
                out->pad.sx = out->pad.sy = out->pad.cx = out->pad.cy = 0;
            }
            out->skip = out->skip && !out->start && !out->ask;
        }
        out->move = c.move;
        memcpy(out->to, c.to, sizeof(out->to));
        out->guestWon = c.guestWon;
        /* (the frame of his jump is played whatever: he is only behind because its word came late) */
        if ((c.padKind == PORT_MARIO_PAD_LETGO && !jumps) || h->state == PORT_MARIO_HOST_SLIDE) {
            out->padKind = PORT_MARIO_PAD_LETGO;
            out->skip = 0;
        }
    }
    out->state = h->state;
    out->word.epoch = h->epoch;
    out->word.held = (uint8_t)(h->state == PORT_MARIO_HOST_HELD || h->state == PORT_MARIO_HOST_SHUT ? h->why : 0);
    out->word.actSeq = h->dealt;
    out->word.actWhy = h->dealtWhy;
    out->word.run = (uint16_t)h->run;
    out->word.groups = (uint16_t)in->groups;
}

int portMarioTalkFits(const PortMarioPlace* guest, const float npc[3], const float npcSeen[3], float reach) {
    const float most = reach + 40.0f;
    if (!placeOk(guest) || !(reach >= 0.0f && reach < 1000.0f)) {
        return 0;
    }
    if (flat(guest->x, guest->z, npc[0], npc[2]) <= most && fabsf(guest->y - npc[1]) <= 60.0f) {
        return 1;
    }
    /* (where the guest saw it: only if the NPC can have come from there) */
    return npcSeen != NULL && flat(npc[0], npc[2], npcSeen[0], npcSeen[2]) <= SEEN_APART &&
           flat(guest->x, guest->z, npcSeen[0], npcSeen[2]) <= reach && fabsf(guest->y - npcSeen[1]) <= 60.0f;
}

/* ---- enemies judged where the guest saw them ---- */

uint32_t portMarioHostSeen(const PortMarioHost* h) {
    PortMarioStep g;
    return h->state == PORT_MARIO_HOST_LEAD && pathAt(h, h->next - 1, &g) ? g.seen : 0u;
}
