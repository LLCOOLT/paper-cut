/* Online: the room owner's enemies and townsfolk drawn between its lists: port/include/port/npc_smooth.h */
#include "port/npc_smooth.h"

#include <math.h>
#include <string.h>

#define PLACE_MOST 1e6f
#define TICK_MS 50u /* the owner makes a list every 3 frames; until its own pace is known */
#define TICK_LEAST 16u
#define TICK_MOST 200u
#define CARRY_FULL_MS 150.0f /* carried on at its pace this long, then slower and slower to PORT_NPC_CARRY_MS */
#define CARRY_WAY_MS 200.0f  /* ... which makes this much of its pace in all */
#define CARRY_UP_MS 60.0f    /* a jump or a fall: its height no longer than this (it bends) */
#define CARRY_FASTEST 0.6f   /* units a ms (10 a frame): nothing is carried on faster */
#define STEEP 1.2f           /* height a unit of ground: more isn't a slope but a jump or a fall */
#define MOVED_MOST 120.0f    /* further between two lists: a script moved it ... */
#define MOVED_A_MS 0.6f      /* ... and so much more a ms between them past TICK_MS ... */
#define MOVED_EVER 600.0f    /* ... up to this */
#define EASE_MOST 120.0f     /* a correction bigger than this is shown at once */
#define EASE_MS 45.0f        /* a small correction to a third in this long, a big one slower (EASE_SLOW a unit) */
#define EASE_SLOW 2.5f
#define JUMP_LEAST 30.0f
#define WALL_LEAST 3.0f      /* a way shorter than this needs no asking for walls */
#define WALL_EASE 0.5f       /* (a correction beside a wall is asked about to its end) */
#define AT_FAR_MS 3000       /* the moment asked for this far from the newest list's ... */
#define AT_FAR_LONG 1000u    /* ... for this long isn't a stall: the lists' own clock then */
#define AT_OFF_MS 1000       /* ... or this far for longer */
#define AT_OFF_LONG 3000u
#define SEEN_LEAST 6.0f
#define FLOOR_MOST 120.0f    /* a floor further than this above the way isn't the one it walks on */
#define FLOOR_UNDER 2.0f     /* a list's place this far under the floor there: in the ground on purpose */
#define OWN_BEHIND 150
#define AT_JUMP_MS 400       /* the moment moved by more than this in a frame: at once, eased where it's small enough ... */
#define AT_GLIDE 0.25f       /* ... else no faster than this part of the time passing. Mario's own may move at once while
                                he stands still (port/net_smooth.h unseen): the NPCs walk on meanwhile */
#define NEED_CARRY 25        /* on a line that loses nothing the NPCs may be carried on this long past the newest list, no
                                more: they are drawn that much sooner, and where they turn it's too little to see */
#define LATER_MOST 60        /* never drawn later than the moment asked for by more */
#define NEED_LISTS 12        /* (fewer don't tell how the line is) */
#define LOST_LONG 8000u      /* a list lost counts for this long */
#define AHEAD_MOST 10000     /* a clock this much further on than the time that passed, or a late list's this far back */
#define LATE_LISTS 64        /* a number this far back came late; further: another count */
#define ODD_ROW 3

static int32_t since(uint32_t a, uint32_t b) {
    return (int32_t)(a - b);
}

static float len3(const float v[3]) {
    return sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
}

static float dist3(const float a[3], const float b[3]) {
    const float d[3] = {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
    return len3(d);
}

static int okValue(float v) {
    return isfinite(v) && fabsf(v) < PLACE_MOST;
}

static void copyName(char out[32], const char in[32]) {
    memcpy(out, in, 32);
    out[31] = '\0';
}

static void drawsClear(PortNpcSmooth* s) {
    memset(s->draw, 0, sizeof(s->draw));
}

void portNpcSmoothReset(PortNpcSmooth* s) {
    memset(s, 0, sizeof(*s));
}

/* what the lists said forgotten; where each NPC is drawn kept when keep (the clock alone began again) */
static void forgetLists(PortNpcSmooth* s, int keep) {
    int i;
    for (i = 0; i < PORT_NPC_SLOTS; i++) {
        PortNpc* n = &s->npc[i];
        if (keep && n->used && n->drawn) {
            if (n->count > 0) {
                n->s[0] = n->s[n->count - 1]; /* (its pose and facing until it comes again) */
            }
            n->count = 0;
            n->gone = n->carrySet = 0;
            n->changed = 1;
        } else {
            memset(n, 0, sizeof(*n));
        }
    }
    memset(s->list, 0, sizeof(s->list));
    s->listNext = 0;
    s->has = s->whole = 0;
    s->odd = 0;
    s->gapN = s->gapNext = 0;
    s->turning = s->own = 0;
    s->later = 0;
    if (keep) { /* (another clock; another room of the same owner's comes by the same line) */
        portNetSmoothReset(&s->need);
        s->lost = 0;
    }
}

void portNpcSmoothRoom(PortNpcSmooth* s) {
    if (s->has) {
        s->floorSet = 1;
        s->floorNumber = s->number;
        s->floorClock = s->clock;
    }
    forgetLists(s, 0);
    s->framed = 0;
    drawsClear(s);
}

/* ---- the lists ---- */

static int listAt(const PortNpcSmooth* s, uint32_t number) {
    int i;
    for (i = 0; i < PORT_NPC_LISTS; i++) {
        if (s->list[i].used && s->list[i].number == number) {
            return i;
        }
    }
    return -1;
}

/* the owner's time between two lists while something moves: the mean of the last ones, less the longest and the shortest.
   (Not the least: an owner whose game draws every other frame makes its frames in pairs, and its lists come 35 and 65 ms
   apart in turn) */
static uint32_t tick(const PortNpcSmooth* s) {
    uint32_t least = TICK_MOST, most = 0, sum = 0;
    int i;
    if (s->gapN < 3) {
        return TICK_MS;
    }
    for (i = 0; i < s->gapN; i++) {
        const uint32_t g = s->gaps[i];
        least = g < least ? g : least;
        most = g > most ? g : most;
        sum += g;
    }
    sum = (sum - least - most) / (uint32_t)(s->gapN - 2);
    return sum < TICK_LEAST ? TICK_LEAST : sum;
}

/* the two lists before a new one: their time apart, when both had changed */
static void gapSeen(PortNpcSmooth* s, uint32_t number) {
    const int b = listAt(s, number - 1u), a = listAt(s, number - 2u);
    if (a >= 0 && b >= 0 && s->list[a].changed && s->list[b].changed) {
        const int32_t g = since(s->list[b].clock, s->list[a].clock);
        if (g > 0) {
            s->gaps[s->gapNext] = (uint32_t)g > TICK_MOST ? TICK_MOST : (uint32_t)g;
            s->gapNext = (s->gapNext + 1) % 8;
            if (s->gapN < 8) {
                s->gapN++;
            }
        }
    }
}

static int slotOf(const PortNpcSmooth* s, const char* name) {
    int i;
    for (i = 0; i < PORT_NPC_SLOTS; i++) {
        if (s->npc[i].used && strcmp(s->npc[i].name, name) == 0) {
            return i;
        }
    }
    return -1;
}

static uint32_t lastNumber(const PortNpc* n) {
    return n->count > 0 ? n->s[n->count - 1].number : 0u;
}

static int inList(const uint8_t* who, int slot) {
    return (who[slot >> 3] >> (slot & 7)) & 1;
}

/* a slot for a new name: a free one, else the one unheard of longest that isn't in this list */
static int slotFor(PortNpcSmooth* s, int l) {
    int i, best = -1;
    int32_t old = 0;
    for (i = 0; i < PORT_NPC_SLOTS; i++) {
        if (!s->npc[i].used) {
            best = i;
            break;
        }
        if (!inList(s->list[l].who, i)) {
            const int32_t age = since(s->list[l].number, lastNumber(&s->npc[i]));
            if (age > old) {
                old = age;
                best = i;
            }
        }
    }
    if (best >= 0) {
        for (i = 0; i < PORT_NPC_LISTS; i++) {
            s->list[i].who[best >> 3] &= (uint8_t)~(1u << (best & 7));
        }
        memset(&s->npc[best], 0, sizeof(s->npc[best]));
        memset(&s->draw[best], 0, sizeof(s->draw[best]));
    }
    return best;
}

/* an entry's place among the NPC's samples, by its list's clock; 1 when it says something new about it */
static int sampleAdd(PortNpc* n, const PortNpcPlace* e, uint32_t clock, uint32_t number, uint16_t order) {
    PortNpcSample* q;
    int i = n->count, differs;
    while (i > 0 && since(n->s[i - 1].clock, clock) > 0) {
        i--;
    }
    if (i > 0 && n->s[i - 1].number == number) {
        q = &n->s[i - 1]; /* (two of that name in one list) */
        if (q->order <= order) {
            return 0;
        }
    } else {
        if (n->count == PORT_NPC_SAMPLES) {
            if (i == 0) {
                return 0;
            }
            memmove(&n->s[0], &n->s[1], (PORT_NPC_SAMPLES - 1) * sizeof(n->s[0]));
            n->count--;
            i--;
        }
        memmove(&n->s[i + 1], &n->s[i], (size_t)(n->count - i) * sizeof(n->s[0]));
        n->count++;
        q = &n->s[i];
    }
    memset(q, 0, sizeof(*q));
    q->clock = clock;
    q->number = number;
    q->order = order;
    q->p[0] = e->x;
    q->p[1] = e->y;
    q->p[2] = e->z;
    q->dir = e->dir;
    q->status = e->status & (PORT_NPC_DEAD | PORT_NPC_HIDDEN);
    copyName(q->anim, e->anim);
    i = (int)(q - n->s);
    if (i + 1 < n->count) {
        n->s[i + 1].wall = 0; /* (another way to it now) */
    } else {
        copyName(n->model, e->model);
        n->carrySet = 0;
    }
    differs = i == 0 || dist3(q->p, q[-1].p) > 0.0f || q->dir != q[-1].dir || q->status != q[-1].status ||
              strcmp(q->anim, q[-1].anim) != 0;
    n->changed = 1;
    return differs;
}

/* A list (or a part of one) came: how late it could be drawn at the soonest without its NPCs carried on past the one
   before. One that stood until now set off a list's time ago */
static void needSeen(PortNpcSmooth* s, uint32_t now, const PortNpcList* l) {
    const int k = listAt(s, l->number - 1u);
    const uint32_t t = tick(s);
    uint32_t from = l->clock - t;
    int i, others = 0; /* (the room's first list has none before it) */
    for (i = 0; i < PORT_NPC_LISTS; i++) {
        others |= s->list[i].used && s->list[i].number != l->number;
    }
    if (others && (k < 0 || s->list[k].got != (1u << s->list[k].parts) - 1u)) {
        s->lost = 1;
        s->lostAt = now;
    }
    if (k >= 0 && l->clock - s->list[k].clock < t + t / 2u) {
        from = s->list[k].clock;
    }
    portNetSmoothAdd(&s->need, now, since(now, from));
}

/* every part of list l is here: who isn't in it is gone from its clock on */
static void listWhole(PortNpcSmooth* s, int l) {
    int i;
    for (i = 0; i < PORT_NPC_SLOTS; i++) {
        PortNpc* n = &s->npc[i];
        if (!n->used || inList(s->list[l].who, i) ||
            (n->count > 0 && since(lastNumber(n), s->list[l].number) > 0)) {
            continue;
        }
        if (!n->gone || since(n->goneNumber, s->list[l].number) > 0) {
            n->gone = 1;
            n->goneClock = s->list[l].clock;
            n->goneNumber = s->list[l].number;
        }
    }
    s->whole = 1;
}

static int drop(PortNpcSmooth* s, int why) {
    s->why[why]++;
    return 0;
}

/* does a list this game doesn't know yet fit after (1) or among (2) those it does? 0: no */
static int fits(const PortNpcSmooth* s, uint32_t now, const PortNpcList* l) {
    int i;
    if (!s->has) {
        return !s->floorSet || (since(l->number, s->floorNumber) > 0 && since(l->clock, s->floorClock) > 0);
    }
    if (since(l->number, s->number) > 0) {
        const int32_t on = since(l->clock, s->clock);
        return on > 0 && (double)on - (double)(uint32_t)(now - s->came) < (double)AHEAD_MOST;
    }
    if (since(s->clock, l->clock) >= AHEAD_MOST) {
        return 0; /* (the count and the clock begun again, not a list that took that long) */
    }
    for (i = 0; i < PORT_NPC_LISTS; i++) {
        if (s->list[i].used && (since(s->list[i].number, l->number) > 0) != (since(s->list[i].clock, l->clock) > 0)) {
            return 0;
        }
    }
    return 2;
}

int portNpcSmoothTake(PortNpcSmooth* s, uint32_t now, const PortNpcList* l) {
    uint32_t i;
    int k, news = 0;
    if (l->parts < 1 || l->parts > PORT_NPC_PARTS_MAX || l->part >= l->parts || l->n > PORT_NPC_LIST_MAX ||
        (l->n > 0 && l->e == NULL)) {
        return drop(s, PORT_NPC_WHY_FORM);
    }
    for (i = 0; i < l->n; i++) {
        const PortNpcPlace* e = &l->e[i];
        if (e->name[0] == '\0' || !okValue(e->x) || !okValue(e->y) || !okValue(e->z) || !okValue(e->dir)) {
            return drop(s, PORT_NPC_WHY_VALUE);
        }
    }
    if ((s->has || s->floorSet) && (s->owner != l->owner || s->session != l->session)) {
        s->floorSet = 0; /* (another game's lists, or another session's: nothing of the last one's counts) */
        forgetLists(s, 1);
        s->clocks++;
    }
    s->owner = l->owner;
    s->session = l->session;
    k = s->has ? listAt(s, l->number) : -1;
    if (k >= 0) {
        if (s->list[k].clock != l->clock || s->list[k].parts != l->parts) {
            return drop(s, PORT_NPC_WHY_CLOCK);
        }
        if (s->list[k].got & (1u << l->part)) {
            return drop(s, PORT_NPC_WHY_TWICE);
        }
    } else {
        int fit = fits(s, now, l);
        if (fit == 2 && since(s->number, l->number) < LATE_LISTS) {
            const int32_t back = since(s->number, l->number);
            if (back >= PORT_NPC_LISTS - 1) {
                return drop(s, PORT_NPC_WHY_OLD); /* (too old to matter) */
            }
        } else if (fit != 1) {
            /* It fits nothing: one come very late, or nonsense. Several in a row that fit each other are the owner's
               clock or count begun again */
            if (s->odd > 0 && since(l->number, s->oddNumber) == 0 && l->clock == s->oddClock) {
                return drop(s, PORT_NPC_WHY_CLOCK); /* (another part of the same) */
            }
            s->odd = s->odd > 0 && since(l->number, s->oddNumber) > 0 && since(l->clock, s->oddClock) > 0 &&
                             since(l->clock, s->oddClock) < AHEAD_MOST
                         ? s->odd + 1
                         : 1;
            s->oddNumber = l->number;
            s->oddClock = l->clock;
            if (s->odd < ODD_ROW) {
                return drop(s, PORT_NPC_WHY_CLOCK);
            }
            s->floorSet = 0;
            forgetLists(s, 1);
            s->clocks++;
            fit = 1;
        }
        if (fit == 1) {
            gapSeen(s, l->number);
            s->odd = 0;
        }
        k = s->listNext;
        s->listNext = (s->listNext + 1) % PORT_NPC_LISTS;
        memset(&s->list[k], 0, sizeof(s->list[k]));
        s->list[k].used = 1;
        s->list[k].number = l->number;
        s->list[k].clock = l->clock;
        s->list[k].parts = l->parts;
        if (fit == 1) {
            const int32_t off = since(l->clock, now);
            s->ownOff = s->has ? s->ownOff + since((uint32_t)off, (uint32_t)s->ownOff) / 8 : off;
            s->has = 1;
            s->floorSet = 0;
            s->number = l->number;
            s->clock = l->clock;
            s->came = now;
        }
    }
    s->list[k].got |= 1u << l->part;
    for (i = 0; i < l->n; i++) {
        PortNpcPlace e = l->e[i];
        int slot;
        PortNpc* n;
        e.name[31] = e.anim[31] = e.model[31] = '\0';
        slot = slotOf(s, e.name);
        if (slot < 0) {
            /* (a late list's: gone since, or a newer list would have it) */
            slot = s->whole && since(s->number, l->number) > 0 ? -1 : slotFor(s, k);
            if (slot < 0) {
                continue;
            }
            n = &s->npc[slot];
            copyName(n->name, e.name);
            n->used = 1;
            n->fresh = s->whole;
        }
        n = &s->npc[slot];
        news |= sampleAdd(n, &e, l->clock, l->number, (uint16_t)(l->part * PORT_NPC_LIST_MAX + i));
        s->list[k].who[slot >> 3] |= (uint8_t)(1u << (slot & 7));
        if (n->gone && since(l->number, n->goneNumber) > 0) {
            int j;
            n->gone = 0; /* (back: another of that name, or itself put back; never slid from where it went) */
            for (j = 0; j < n->count; j++) {
                n->s[j].cut |= n->s[j].number == l->number;
            }
        } else if (n->gone && n->goneNumber == l->number) {
            n->gone = 0;
        }
    }
    s->list[k].changed |= (uint8_t)news;
    if (s->list[k].got == (1u << l->parts) - 1u) {
        listWhole(s, k);
    }
    needSeen(s, now, l);
    s->taken++;
    return 1;
}

/* ---- the drawing ---- */

typedef struct Raw {
    float p[3], dir;
    PortNpcSample* look; /* whose pose */
    uint32_t status;
    const PortNpcSample* step; /* the last one moved to at once by then, or NULL */
    int paused;
    int before; /* it isn't there yet */
} Raw;

static float turn(float a, float b, float t) {
    float d, r;
    if (t <= 0.0f || a == b) {
        return a;
    }
    if (t >= 1.0f) {
        return b;
    }
    d = fmodf(b - a, 360.0f);
    if (d > 180.0f) {
        d -= 360.0f;
    } else if (d < -180.0f) {
        d += 360.0f;
    }
    r = a + d * t;
    if (a >= 0.0f && a <= 360.0f && b >= 0.0f && b <= 360.0f) {
        r = r < 0.0f ? r + 360.0f : r >= 360.0f ? r - 360.0f : r;
    }
    return r;
}

/* when the NPC set off from s[i - 1] to be at s[i] at its clock */
static uint32_t setOff(const PortNpcSmooth* s, const PortNpc* n, int i) {
    const PortNpcSample *a = &n->s[i - 1], *b = &n->s[i];
    const uint32_t gap = b->clock - a->clock, t = tick(s);
    const uint32_t lists = b->number - a->number; /* (1: none lost in between) */
    const uint32_t most = lists < 64u ? lists * t : gap;
    /* (one on its way anyway: the owner's lists may be a bit apart) */
    const int moving = i >= 2 && dist3(a->p, n->s[i - 2].p) > 0.01f;
    return gap > most + (moving ? t : t / 4u) ? b->clock - most : a->clock;
}

/* no walk takes it from s[i - 1] to s[i] */
static int stepped(const PortNpcSmooth* s, const PortNpc* n, int i) {
    const PortNpcSample *a = &n->s[i - 1], *b = &n->s[i];
    const float ms = (float)(b->clock - setOff(s, n, i));
    float most = MOVED_MOST + (ms > (float)TICK_MS ? (ms - (float)TICK_MS) * MOVED_A_MS : 0.0f);
    most = most > MOVED_EVER ? MOVED_EVER : most;
    return b->cut || b->wall == 2 || (a->status & PORT_NPC_DEAD) || !(dist3(a->p, b->p) <= most);
}

/* The game's answer, taken only when it's on the way asked about: how far along it goes, and the floor there. The floor
   only ever holds it up: one that flies or jumps over it stays up. by is the list's place this is reckoned from; one the
   owner has in the ground (digging, coming out of it) is left in it, and NULL asks for no floor. up: how much of to[1]
   is the floor's doing */
static int asked(PortNpcClear clear, void* user, const char* name, PortNpcSample* by, const float from[3], float to[3],
                 float* up) {
    const float want[3] = {to[0], to[1], to[2]};
    const float wx = want[0] - from[0], wz = want[2] - from[2], whole = sqrtf(wx * wx + wz * wz);
    const int ok = clear(user, name, from, to);
    const float floor = to[1], gx = to[0] - from[0], gz = to[2] - from[2];
    float part = 1.0f;
    if (!okValue(to[0]) || !okValue(to[2]) || !(gx * gx + gz * gz <= whole * whole + 1.0f)) {
        to[0] = ok ? want[0] : from[0];
        to[2] = ok ? want[2] : from[2];
        part = ok ? 1.0f : 0.0f;
    } else if (!ok) {
        /* (straight up or down: as far as the answer says, if that is on the way) */
        const float wy = want[1] - from[1];
        part = whole > 0.01f                         ? sqrtf(gx * gx + gz * gz) / whole
               : fabsf(wy) > 0.01f && okValue(floor) ? (floor - from[1]) / wy
                                                     : 0.0f;
        part = part >= 0.0f && part <= 1.01f ? part : 0.0f;
        part = part > 1.0f ? 1.0f : part;
    }
    to[1] = part < 1.0f ? from[1] + (want[1] - from[1]) * part : want[1];
    *up = 0.0f;
    if (by != NULL && okValue(floor) && floor > to[1] + 0.01f && floor - to[1] < FLOOR_MOST) {
        if (by->floor == 0) {
            float at[3] = {by->p[0], by->p[1], by->p[2]};
            clear(user, name, by->p, at);
            by->floor = okValue(at[1]) && at[1] > by->p[1] + FLOOR_UNDER ? 2 : 1;
        }
        if (by->floor == 1) {
            *up = floor - to[1];
            to[1] = floor;
        }
    }
    return ok;
}

/* the way on from the newest place, as far as it's carried on at all */
static void carryFind(const PortNpcSmooth* s, PortNpc* n, PortNpcClear clear, void* user) {
    PortNpcSample* b = &n->s[n->count - 1];
    const PortNpcSample* a;
    float v[3], ms, ground, fast, low, up;
    int i = n->count - 1, k;
    n->carrySet = 1;
    n->carryMoving = 0;
    n->carryPart = 1.0f;
    memset(n->carry, 0, sizeof(n->carry));
    if (i < 1 || (b->status & (PORT_NPC_DEAD | PORT_NPC_HIDDEN)) || stepped(s, n, i)) {
        return;
    }
    a = &n->s[i - 1];
    if (dist3(a->p, b->p) < 0.01f || strcmp(a->anim, b->anim) != 0 || (a->status & PORT_NPC_HIDDEN)) {
        return; /* (it stands, or does something else now) */
    }
    ms = (float)(b->clock - setOff(s, n, i));
    if (s->gapN >= 3 && b->number - a->number < 64u) {
        /* (its pace is a step a frame of the owner's game, and a list is made every so many of those: by the lists between,
           not by the time, which one late or hurried frame of the owner's makes half as much again or less) */
        const float usual = (float)((b->number - a->number) * tick(s));
        ms = ms > usual * 0.5f && ms < usual * 2.0f ? usual : ms;
    }
    ms = ms < (float)TICK_LEAST ? (float)TICK_LEAST : ms;
    for (k = 0; k < 3; k++) {
        v[k] = (b->p[k] - a->p[k]) / ms;
    }
    ground = sqrtf(v[0] * v[0] + v[2] * v[2]);
    fast = len3(v);
    if (fast > CARRY_FASTEST) {
        for (k = 0; k < 3; k++) {
            v[k] *= CARRY_FASTEST / fast;
        }
    }
    n->carryMoving = 1;
    n->carry[0] = v[0] * CARRY_WAY_MS;
    n->carry[2] = v[2] * CARRY_WAY_MS;
    if (fabsf(v[1]) <= STEEP * ground) {
        n->carry[1] = v[1] * CARRY_WAY_MS;
    } else {
        n->carry[1] = v[1] * CARRY_UP_MS;
        /* (falling: no lower than it was lately, the floor it jumped from) */
        for (low = b->p[1], k = 0; k < n->count; k++) {
            low = n->s[k].p[1] < low ? n->s[k].p[1] : low;
        }
        if (b->p[1] + n->carry[1] < low) {
            n->carry[1] = low - b->p[1];
        }
    }
    if (clear != NULL) {
        float to[3] = {b->p[0] + n->carry[0], b->p[1] + n->carry[1], b->p[2] + n->carry[2]};
        const float whole = sqrtf(n->carry[0] * n->carry[0] + n->carry[2] * n->carry[2]);
        const int ok = asked(clear, user, n->name, b, b->p, to, &up);
        for (k = 0; k < 3; k++) {
            n->carry[k] = to[k] - b->p[k];
        }
        if (!ok) {
            const float got = sqrtf(n->carry[0] * n->carry[0] + n->carry[2] * n->carry[2]);
            n->carryPart = whole > 0.01f && got < whole ? got / whole : 1.0f;
            if (got < 0.01f) {
                memset(n->carry, 0, sizeof(n->carry));
            }
        }
    }
}

/* the way from s[i] to s[i + 1], when it isn't the straight one the owner's game took: lists were lost, or it turned.
   Round a corner the straight line may cut through the wall: then on as it went before, and there from the point of
   that way nearest to where it got */
static void wayFind(const PortNpcSmooth* s, PortNpc* n, int i, uint32_t from, PortNpcClear clear, void* user) {
    PortNpcSample *a = &n->s[i], *b = &n->s[i + 1];
    const uint32_t t = tick(s);
    float to[3] = {b->p[0], b->p[1], b->p[2]}, bend[3], x, z, vx = 0.0f, vz = 0.0f, v = 0.0f, along = 0.0f, up;
    int k;
    b->wall = 1;
    if (clear == NULL || !(dist3(a->p, b->p) > WALL_LEAST) || stepped(s, n, i + 1)) {
        return;
    }
    x = b->p[0] - a->p[0];
    z = b->p[2] - a->p[2];
    if (i > 0 && !stepped(s, n, i)) {
        vx = a->p[0] - a[-1].p[0];
        vz = a->p[2] - a[-1].p[2];
        v = sqrtf(vx * vx + vz * vz);
    }
    if (v > 0.01f) {
        along = (x * vx + z * vz) / v;
        /* (straight on, as near as makes no difference) */
        if (b->clock - from <= t + t / 2u && along > 0.0f && fabsf(x * vz - z * vx) / v < 1.0f) {
            return;
        }
    }
    if (asked(clear, user, n->name, NULL, a->p, to, &up)) {
        return;
    }
    b->wall = 2;
    if (v > 0.01f && along > 0.0f) {
        const float d = sqrtf(x * x + z * z);
        bend[0] = a->p[0] + vx / v * along;
        bend[1] = a->p[1] + (b->p[1] - a->p[1]) * (along / d);
        bend[2] = a->p[2] + vz / v * along;
        memcpy(to, bend, sizeof(to));
        if (asked(clear, user, n->name, a, a->p, to, &up)) {
            for (k = 0; k < 3; k++) {
                bend[k] = to[k];
                to[k] = b->p[k];
            }
            if (asked(clear, user, n->name, NULL, bend, to, &up)) {
                memcpy(b->bend, bend, sizeof(bend));
                b->wall = 3;
            }
        }
    }
}

/* where the lists alone have it at time at */
static void rawAt(const PortNpcSmooth* s, PortNpc* n, uint32_t at, PortNpcClear clear, void* user, Raw* r) {
    PortNpcSample* a;
    int i = n->count - 1, k;
    memset(r, 0, sizeof(*r));
    while (i >= 0 && since(n->s[i].clock, at) > 0) {
        i--;
    }
    if (i < 0) {
        r->before = 1;
        i = 0;
    }
    a = &n->s[i];
    memcpy(r->p, a->p, sizeof(r->p));
    r->dir = a->dir;
    r->look = a;
    r->status = a->status;
    for (k = i; k > 0 && r->step == NULL; k--) {
        r->step = stepped(s, n, k) ? &n->s[k] : NULL;
    }
    if (r->before) {
        return;
    }
    if (i + 1 < n->count) {
        PortNpcSample* b = &n->s[i + 1];
        const uint32_t from = setOff(s, n, i + 1);
        const float t = since(at, from) <= 0 ? 0.0f : (float)(at - from) / (float)(b->clock - from);
        if (b->wall == 0) {
            wayFind(s, n, i, from, clear, user);
        }
        if (stepped(s, n, i + 1)) {
            return;
        }
        if (b->wall == 3) {
            const float one = dist3(a->p, b->bend), all = one + dist3(b->bend, b->p), gone = all * t;
            for (k = 0; k < 3; k++) {
                r->p[k] = gone < one ? a->p[k] + (b->bend[k] - a->p[k]) * (gone / one)
                                     : b->bend[k] + (b->p[k] - b->bend[k]) * ((gone - one) / (all - one + 0.0001f));
            }
        } else {
            for (k = 0; k < 3; k++) {
                r->p[k] = a->p[k] + (b->p[k] - a->p[k]) * t;
            }
        }
        r->dir = turn(a->dir, b->dir, t);
        if (t >= 0.5f) {
            r->look = b;
            r->status |= b->status & PORT_NPC_HIDDEN;
        }
        return;
    }
    if (!n->carrySet) {
        carryFind(s, n, clear, user);
    }
    if (n->carryMoving) {
        float past = (float)(at - a->clock), way;
        r->paused = past >= (float)PORT_NPC_CARRY_MS;
        past = past > (float)PORT_NPC_CARRY_MS ? (float)PORT_NPC_CARRY_MS : past;
        way = past - CARRY_FULL_MS;
        way = way <= 0.0f ? past : CARRY_FULL_MS + way - way * way / (2.0f * ((float)PORT_NPC_CARRY_MS - CARRY_FULL_MS));
        way /= CARRY_WAY_MS;
        way = n->carryPart > 0.0f && way < n->carryPart ? way / n->carryPart : 1.0f;
        for (k = 0; k < 3; k++) {
            r->p[k] += n->carry[k] * way;
        }
    }
}

/* the moment to draw: the one asked for, or by the lists' own clock while that can't be right (no place of Mario's
   yet, or his clock and the lists' aren't the same any more) */
static uint32_t moment(PortNpcSmooth* s, uint32_t now, uint32_t at) {
    const int32_t off = since(s->clock + (now - s->came), at);
    const int far = off <= -AT_FAR_MS || off >= AT_FAR_MS;
    const int wrong = off <= -AT_OFF_MS || off >= AT_OFF_MS;
    int32_t needs;
    portNetSmoothCalm(&s->need, 1);
    needs = portNetSmoothStep(&s->need, now, 400, 0);
    s->lost = s->lost && now - s->lostAt < LOST_LONG;
    needs -= s->lost ? 0 : NEED_CARRY;
    if (!s->framed) {
        s->own = far;
        s->turning = 0;
    } else if (wrong == s->own) {
        s->turning = 0;
    } else {
        if (!s->turning) {
            s->turning = 1;
            s->turnAt = now;
        }
        if (now - s->turnAt >= (wrong && !far ? AT_OFF_LONG : AT_FAR_LONG)) {
            s->own = wrong;
            s->turning = 0;
        }
    }
    if (s->own) {
        s->later = 0;
        return now + (uint32_t)s->ownOff - (uint32_t)OWN_BEHIND;
    }
    if (s->need.n < NEED_LISTS) {
        s->later = 0;
        return at;
    }
    s->later = since(at, now - (uint32_t)needs);
    s->later = s->later < 0 ? 0 : s->later > LATER_MOST ? LATER_MOST : s->later;
    return at - (uint32_t)s->later;
}

static void easeTo(PortNpcSmooth* s, PortNpc* n, const float from[3], const float to[3]) {
    float d[3], big;
    int k;
    for (k = 0; k < 3; k++) {
        d[k] = n->ease[k] + from[k] - to[k];
    }
    big = len3(d);
    if (!(big < EASE_MOST)) {
        memset(n->ease, 0, sizeof(n->ease));
        return;
    }
    if (dist3(from, to) > 0.01f) {
        memcpy(n->ease, d, sizeof(d));
        n->easeMs = big * EASE_SLOW > EASE_MS ? big * EASE_SLOW : EASE_MS;
        s->corrected += dist3(from, to) > SEEN_LEAST;
    }
}

int portNpcSmoothFrame(PortNpcSmooth* s, uint32_t now, uint32_t at, PortNpcClear clear, void* user) {
    const uint32_t passed = s->framed ? now - s->now : 0u;
    uint32_t dt = passed > 1000u ? 1000u : passed;
    int i, k, shown = 0, leapt;
    drawsClear(s);
    if (!s->has) {
        return 0;
    }
    at = moment(s, now, at);
    leapt = 0;
    if (s->framed && passed > 0u) {
        const int32_t off = since(at, s->at + passed);
        const int32_t most = (int32_t)((float)dt * AT_GLIDE) + 1;
        leapt = off > AT_JUMP_MS || off < -AT_JUMP_MS;
        if (!leapt) {
            at = s->at + passed + (uint32_t)(off > most ? most : off < -most ? -most : off);
        }
    }
    for (i = 0; i < PORT_NPC_SLOTS; i++) {
        PortNpc* n = &s->npc[i];
        PortNpcDraw* d = &s->draw[i];
        Raw r;
        float p[3], off, up = 0.0f;
        if (!n->used || n->count == 0) {
            if (n->used) {
                /* (the clock began again and it hasn't come yet: it stands, or lies dead, until a whole list hasn't it) */
                d->state = n->gone                             ? PORT_NPC_GONE
                           : (n->s[0].status & PORT_NPC_DEAD) ? PORT_NPC_DIED
                                                              : PORT_NPC_SHOWN;
                n->used = !n->gone;
                d->x = n->at[0];
                d->y = n->at[1];
                d->z = n->at[2];
                d->dir = n->s[0].dir;
                d->name = n->name;
                d->anim = n->s[0].anim;
                d->model = n->model;
                d->hidden = (uint8_t)n->wasHidden;
                d->paused = 1;
                shown++;
            }
            continue;
        }
        shown++;
        d->name = n->name;
        d->model = n->model;
        rawAt(s, n, at, clear, user, &r);
        if (n->drawn && (n->changed || leapt)) {
            /* what the new lists say of the moment drawn last, against what was drawn then */
            if (leapt) {
                easeTo(s, n, n->raw, r.p);
            } else {
                Raw was;
                rawAt(s, n, s->at, clear, user, &was);
                easeTo(s, n, n->raw, was.p);
            }
        }
        n->changed = 0;
        if (r.step != NULL && (!n->drawn || r.step->number != n->stepped)) {
            /* (moved at once: what was left to ease belonged to the place before) */
            n->stepped = r.step->number;
            memset(n->ease, 0, sizeof(n->ease));
        }
        off = len3(n->ease);
        if (off > 0.0f) {
            const float left = expf(-(float)dt / (n->easeMs > 0.0f ? n->easeMs : EASE_MS));
            for (k = 0; k < 3; k++) {
                n->ease[k] *= left;
            }
            off *= left;
            if (off < 0.05f || n->wasHidden || !n->drawn) {
                memset(n->ease, 0, sizeof(n->ease));
                off = 0.0f;
            }
        }
        if (off > WALL_EASE && clear != NULL) {
            float to[3] = {r.p[0] + n->ease[0], r.p[1] + n->ease[1], r.p[2] + n->ease[2]};
            asked(clear, user, n->name, r.look, r.p, to, &up);
            for (k = 0; k < 3; k++) {
                /* (held up by the floor: no part of what is left to correct, or it would never get less) */
                n->ease[k] = to[k] - (k == 1 ? up : 0.0f) - r.p[k];
            }
        }
        for (k = 0; k < 3; k++) {
            p[k] = r.p[k] + n->ease[k];
        }
        p[1] += up;
        if (n->drawn && !n->wasHidden && dist3(p, n->at) > JUMP_LEAST) {
            d->jumped = 1; /* (a script's move, or too far to ease) */
            s->jumps++;
        }
        d->x = p[0];
        d->y = p[1];
        d->z = p[2];
        d->dir = r.dir;
        d->anim = r.look->anim;
        d->hidden = (r.status & PORT_NPC_HIDDEN) != 0;
        d->paused = (uint8_t)r.paused;
        d->state = (r.status & PORT_NPC_DEAD) ? PORT_NPC_DIED : PORT_NPC_SHOWN;
        if (r.before && n->fresh && !n->drawn) {
            d->state = PORT_NPC_WAIT;
            d->hidden = 1;
            continue;
        }
        memcpy(n->raw, r.p, sizeof(n->raw));
        memcpy(n->at, p, sizeof(n->at));
        n->wasHidden = d->hidden;
        n->drawn = 1;
        if (n->gone && since(at, n->goneClock) >= 0) {
            d->state = PORT_NPC_GONE; /* (its words are kept until the next frame's: used is all that frees it) */
            n->used = 0;
        }
    }
    s->framed = 1;
    s->now = now;
    s->at = at;
    return shown;
}

const PortNpcDraw* portNpcSmoothFind(const PortNpcSmooth* s, const char* name) {
    int i;
    for (i = 0; i < PORT_NPC_SLOTS; i++) {
        if (s->draw[i].state != PORT_NPC_NONE && strcmp(s->draw[i].name, name) == 0) {
            return &s->draw[i];
        }
    }
    return NULL;
}

uint32_t portNpcSmoothQuietMs(const PortNpcSmooth* s, uint32_t now) {
    return s->has ? now - s->came : 0xFFFFFFFFu;
}

int portNpcKeep(PortNpcKeep* k, uint32_t now, int following, int own, int linkDown) {
    if (!following || own) {
        k->on = 0;
        return 0;
    }
    if (linkDown) {
        if (!k->on) {
            k->on = 1;
            k->since = now;
        }
        k->back = 0;
        return now - k->since < PORT_NPC_KEEP_MS;
    }
    if (!k->on) {
        return 0; /* (the owner left the room, linked all along) */
    }
    if (!k->back) {
        k->back = 1;
        k->backAt = now;
    }
    if (now - k->backAt < PORT_NPC_KEEP_BACK_MS) {
        return 1;
    }
    k->on = 0;
    return 0;
}

float portNpcPoseFrame(PortNpcPose* h, int hold, float frame) {
    if (!hold) {
        h->held = 0;
        return -1.0f;
    }
    if (!h->held) {
        h->held = 1;
        h->frame = isfinite(frame) && frame > 0.0f ? frame : 0.0f;
    }
    return h->frame;
}

int portNpcSendDue(PortNpcSend* s, int changed, unsigned since_, unsigned every, int again) {
    if (changed) {
        s->same = 0;
        return 1;
    }
    if (s->same < again) {
        s->same++;
        return 1;
    }
    return since_ >= every;
}
