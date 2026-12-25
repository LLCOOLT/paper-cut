/* The other games' bosses' moves in flight (port/include/port/boss_looks.h).
 *
 * Super Paper Mario's and Sticker Star's bosses (spm_bosses_aurora.c, ss_bosses_aurora.c) play their moves on their
 * own models' poses; a throw flies the disc's own model where it has one. Their move sweeps (spmb_sweep_*,
 * ssb_sweep_*: three stills of every move) showed what was left between the wind-up and the hit: nothing on the
 * screen for a breath, a wave, a quake or a magic shot with no model. These looks fill that gap from TTYD's own
 * effect library (its PM64 effects among them, as pm64_bosses_aurora.c's looks use: the same breath stream recoloured,
 * the shape spell's ball of magic, rubble, dust), fired once as the move lets go, each lasting about as long as
 * the move's flight. Damage, timing and rules are the moves' own; this only draws. */
#include "port/boss_looks.h"
#include "port/boss_tells.h"
#include "port/bossfx_check.h"

#include "battle/battle.h"
#include "battle/battle_unit.h"
#include "eff/eff_hibashira.h"
#include "eff/n64/eff_akari_sflush_n64.h"
#include "eff/n64/eff_breath_fire_n64.h"
#include "eff/n64/eff_coin_n64.h"
#include "eff/n64/eff_explosion_n64.h"
#include "eff/n64/eff_fall_leaf_n64.h"
#include "eff/n64/eff_gareki_n64.h"
#include "eff/n64/eff_hokori_n64.h"
#include "eff/n64/eff_magic1_n64.h"
#include "eff/n64/eff_magic2_n64.h"
#include "eff/n64/eff_snow_dust_n64.h"
#include "eff/n64/eff_stardust_n64.h"

#include <math.h>
#include <stdio.h>

static const char* const kNames[BOSS_LOOK_COUNT] = {
    "none", "magic", "dark_orb", "fire", "ice_breath", "ink", "quake", "sweep", "rocks", "snow", "leaves",
    "sparkle", "dark_wave", "fire_pillar", "blast", "coins", "spells", "green_flame",
};

const char* portBossLookName(int look) {
    return look >= 0 && look < BOSS_LOOK_COUNT ? kNames[look] : "?";
}

int portBossLookArrival(int look) {
    switch (look) {
        case BOSS_LOOK_MAGIC:
        case BOSS_LOOK_DARK_ORB:
        case BOSS_LOOK_SPELLS: return 24;
        case BOSS_LOOK_FIRE: return 5; /* (Bowser's stream: in the nearest one's box 5 frames on) */
        case BOSS_LOOK_INK: return 13; /* (Gooper Blooper's: in the front one's box 12 to 14 frames on) */
        case BOSS_LOOK_ICE_BREATH: return 11; /* (Bonechill's: its frost in the target's box 11 frames on) */
        case BOSS_LOOK_ROCKS: return 29; /* (dropped from 150 over it: in the front one's box 30 frames on) */
        case BOSS_LOOK_LEAVES: return 24; /* (blown over from it: portBossLookReach has its own, as blown) */
        case BOSS_LOOK_SNOW:
        case BOSS_LOOK_GREEN_FLAME: return 12;
        default: return 4;
    }
}

/* a point on a unit: `fwd` of its width in front of it (the way it faces), `up` of its height */
static void at(const BattleUnit* u, float fwd, float up, float out[3]) {
    const float face = u->faceDirection < 0 ? -1.0f : 1.0f;
    out[0] = u->position.x + face * (float)u->width * u->sizeMultiplier * fwd;
    out[1] = u->position.y + (float)u->height * u->sizeMultiplier * up;
    out[2] = u->position.z + 5.0f;
}

/* the n-th of the player's side standing (NULL past the last) */
static const BattleUnit* foe(int n) {
    int i;
    for (i = 0; _battleWorkPointer != NULL && i < BATTLE_UNIT_MAX; i++) {
        const BattleUnit* u = BattleGetUnitPtr(_battleWorkPointer, i);
        if (u != NULL && u->alliance == 0 && (int)u->currentKind >= UNIT_MARIO && u->currentHp > 0 &&
            !(u->attributeFlags & UNIT_ATTR_INACTIVE) && /* (never the battle's system unit, in the stage's middle) */
            n-- == 0) {
            return u;
        }
    }
    return NULL;
}

/* a breath stream (FIRE_BREATH's puffs, as pm64_bosses_aurora.c fxBreath) from a mouth to a point, in two colours
 * (NULL: its own fire), count more after the first, one every other frame */
static void puffs(const float a[3], const float b[3], float scale, int life, const int col[6], int count) {
    EffectEntry* e = effBreathFireN64Entry(2, count, 1, life, a[0], a[1], a[2], b[0], b[1], b[2]);
    if (e != NULL && e->userdata != NULL) {
        EffBreathFireN64Work* w = (EffBreathFireN64Work*)e->userdata;
        int k;
        for (k = 0; col != NULL && k < 6; k++) {
            w->color[k] = col[k];
        }
        w->scale = w->initialScale = 0.04f;
        w->targetScale = scale;
        w->scaleRate = count > 0 ? 0.025f : 0.3f; /* (one puff: at its size at once) */
    }
}

/* where a breath or a spit comes out: its model's own mouth (boss_tells.h portBossMouth), else about its face */
static void mouthOf(const BattleUnit* self, float out[3]) {
    if (!portBossMouth(self, out)) {
        at(self, 0.35f, 0.6f, out);
    }
}

/* the last breath's: its look, the frames from its start until it's in the nearest target's box */
static int sReachLook = BOSS_LOOK_NONE, sReach;

int portBossLookReach(int look) {
    return look == sReachLook && sReach > 0 ? sReach : portBossLookArrival(look);
}

#define BREATH_SPEED 5.0f /* (a frame: slow enough to be seen coming and guarded) */
#define BREATH_FRONT 28.0f /* (its first flame's half width: that much sooner on them than its middle) */

/* a breath from its mouth over its target (NULL: everyone on the player's side, past the farthest by 40), its first
 * flames in the nearest one's box after portBossLookReach frames, streaming on a little after */
static void breath(int look, const BattleUnit* self, const BattleUnit* target, float scale, const int col[6]) {
    const BattleUnit* u;
    float a[3], b[3], far = 0.0f, near = 1.0e9f, total;
    int k, life;
    mouthOf(self, a);
    b[1] = self->position.y + 20.0f;
    for (k = 0; (u = target != NULL ? (k == 0 ? target : NULL) : foe(k)) != NULL; k++) {
        const float d = fabsf(u->position.x - a[0]);
        const float half = (float)u->width * u->sizeMultiplier * 0.5f + BREATH_FRONT;
        if (d > far) {
            far = d;
        }
        if (d - half < near) {
            near = d - half;
            b[1] = u->position.y + (float)u->height * u->sizeMultiplier * 0.45f;
        }
    }
    if (far <= 0.0f) {
        return;
    }
    near = near < 6.0f ? 6.0f : near;
    b[0] = a[0] + (self->position.x > (target != NULL ? target : foe(0))->position.x ? -1.0f : 1.0f) * (far + 40.0f);
    b[2] = self->position.z + 5.0f;
    total = far + 40.0f;
    life = (int)(total / BREATH_SPEED);
    life = life < 24 ? 24 : life > 60 ? 60 : life;
    sReachLook = look;
    sReach = (int)((float)life * near / total + 0.5f);
    sReach = sReach < 5 ? 5 : sReach;
    /* (a flame every other frame) */
    puffs(a, b, scale, life, col, (sReach + 24) / 2);
    printf("[bosslook] a breath from its mouth %.0f ahead, %.0f up: on the nearest in %d frames\n",
           fabsf(a[0] - self->position.x), a[1] - self->position.y, sReach);
    fflush(stdout);
}

/* the leaves of a Leaf Storm: gusts of them blown from it over everyone, one after another. (Spawned on their targets,
 * as they were, some were in them on the first frame and the hit came 12 later) */
#define GUSTS 8
#define GUST_EVERY 4     /* (frames between two) */
#define GUST_SPEED 6.0f
#define LEAF_PLACE 4     /* (eff_fall_leaf_n64.c's work: a leaf's place, */
#define LEAF_SIZE 0x30   /* this much each, the first the gust's own, the leaves' off it) */
static struct {
    EffectEntry* e;
    void* work;
    EffectCallback own;
    int wait;
    float vx, vy;
} sGust[GUSTS * 2];

static float* leafPlace(EffectEntry* e, int i) {
    return (float*)((char*)e->userdata + LEAF_SIZE * i + LEAF_PLACE);
}

/* a gust's frame: held at its start until its turn, then along its way; the leaves' own drift and spin their own */
static void gustMain(EffectEntry* e) {
    int i;
    for (i = 0; i < GUSTS * 2; i++) {
        if (sGust[i].e == e && sGust[i].work == e->userdata) {
            const EffectCallback own = sGust[i].own;
            if (sGust[i].wait > 0) {
                sGust[i].wait--;
            } else {
                float* p = leafPlace(e, 0);
                p[0] += sGust[i].vx;
                p[1] += sGust[i].vy;
            }
            own(e); /* (it may end here) */
            return;
        }
    }
    effDelete(e);
}

static void leaves(const BattleUnit* self) {
    const BattleUnit* u;
    const BattleUnit* first = NULL;
    static int next;
    float a[3], far = 0.0f, near = 1.0e9f, dir, half, high, frames;
    int k, i, soonest = 1000;
    at(self, 0.2f, 0.5f, a);
    for (k = 0; (u = foe(k)) != NULL; k++) {
        const float d = fabsf(u->position.x - a[0]);
        far = d > far ? d : far;
        if (d < near) {
            near = d;
            first = u;
        }
    }
    if (first == NULL) {
        return;
    }
    dir = first->position.x < a[0] ? -1.0f : 1.0f;
    half = (float)first->width * first->sizeMultiplier * 0.5f;
    high = (float)first->height * first->sizeMultiplier;
    frames = near / GUST_SPEED;
    for (k = 0; k < GUSTS; k++) {
        /* (some higher, some lower, all down to about the front one's middle as they get there) */
        const float lift = (float)((k * 3) % GUSTS) * 5.0f - 15.0f;
        const float y0 = a[1] + lift, y1 = first->position.y + high * 0.75f + lift * 0.5f;
        EffectEntry* e = effFallLeafN64Entry(2, a[0], y0, a[2] + (float)(k % 3) * 4.0f,
                                             k * GUST_EVERY + (int)((far + 60.0f) / GUST_SPEED));
        if (e == NULL || e->userdata == NULL) {
            continue;
        }
        for (i = 0; i < GUSTS * 2; i++) {
            if (sGust[i].e == e) {
                sGust[i].e = NULL; /* (an ended one's, its place taken again) */
            }
        }
        sGust[next].e = e;
        sGust[next].work = e->userdata;
        sGust[next].own = e->callback;
        sGust[next].wait = k * GUST_EVERY;
        sGust[next].vx = dir * GUST_SPEED;
        sGust[next].vy = (y1 - y0) / (frames > 1.0f ? frames : 1.0f);
        next = (next + 1) % (GUSTS * 2);
        e->callback = gustMain;
        /* (the first leaf at the front one's box: how far ahead of its gust it is) */
        for (i = 1; i < e->count; i++) {
            const float* p = leafPlace(e, i);
            const int f = k * GUST_EVERY + (int)((near - half - dir * p[0]) / GUST_SPEED + 0.5f);
            if (fabsf(y1 + p[1] - 8.0f - (first->position.y + high * 0.5f)) <= high * 0.5f && f < soonest) {
                soonest = f;
            }
        }
    }
    sReachLook = BOSS_LOOK_LEAVES;
    sReach = soonest < 1000 ? soonest : (int)frames;
    sReach = sReach < 5 ? 5 : sReach;
    printf("[bosslook] leaves blown from it: on the front one in %d frames\n", sReach);
    fflush(stdout);
}

/* a leaf of a gust in the front one's box (as bossfx_check_aurora.c reads it) */
static int leafIn(void) {
    const BattleUnit* u = foe(0);
    int i, k;
    for (i = 0; u != NULL && i < GUSTS * 2; i++) {
        EffectEntry* e = sGust[i].e;
        if (e == NULL || e->callback != gustMain || e->userdata != sGust[i].work) {
            continue;
        }
        for (k = 1; k < e->count; k++) {
            const float* o = leafPlace(e, 0);
            const float* p = leafPlace(e, k);
            const float y = o[1] + p[1] - u->position.y;
            if (fabsf(o[0] + p[0] - u->position.x) <= (float)u->width * u->sizeMultiplier * 0.5f + 10.0f && y >= -6.0f &&
                y <= (float)u->height * u->sizeMultiplier + 10.0f) {
                return 1;
            }
        }
    }
    return 0;
}

int portBossLookIn(int look, int frames) {
    if (look == BOSS_LOOK_LEAVES) {
        return leafIn() || frames >= portBossLookReach(look) + 8;
    }
    return frames >= portBossLookReach(look);
}

static const int kIce[6] = {220, 240, 255, 110, 180, 255};
static const int kInk[6] = {40, 30, 60, 90, 60, 120};
static const int kGreen[6] = {200, 255, 170, 40, 190, 60};

void portBossLookLand(int look, const BattleUnit* self, const BattleUnit* target) {
    int n;
    if (self != NULL && look == BOSS_LOOK_ICE_BREATH) {
        /* (its frost on each as it gets there) */
        for (n = 0; foe(n) != NULL; n++) {
            const BattleUnit* u = foe(n);
            effSnowDustN64Entry(1, 16, 60, u->position.x, u->position.y + (float)u->height * u->sizeMultiplier * 0.5f,
                                u->position.z + 5.0f, 30.0f, 30.0f, 1.0f);
        }
        return;
    }
    if (self == NULL || (look != BOSS_LOOK_SNOW && look != BOSS_LOOK_GREEN_FLAME)) {
        return;
    }
    portBossFxSeen(self); /* (its dust on the first one: what's seen as it lands) */
    for (n = 0;; n++) {
        const BattleUnit* u = target != NULL ? (n == 0 ? target : NULL) : foe(n);
        if (u == NULL) {
            break;
        }
        effHokoriN64Entry(2, 30, u->position.x, u->position.y, u->position.z + 5.0f);
    }
}

void portBossLookTrail(int look, const BattleUnit* self) {
    if (self != NULL && look == BOSS_LOOK_GREEN_FLAME) {
        /* one puff (no chain: count 0) on his body, left behind him as he goes, licking up */
        const float up = (float)self->height * self->sizeMultiplier;
        const float a[3] = {self->position.x, self->position.y + up * 0.4f, self->position.z - 3.0f};
        const float b[3] = {a[0], a[1] + 14.0f, a[2]};
        puffs(a, b, 0.24f, 20, kGreen, 0);
    }
}

void portBossLook(int look, const BattleUnit* self, const BattleUnit* target) {
    float a[3], t[3];
    int n;
    if (self == NULL || look <= BOSS_LOOK_NONE || look >= BOSS_LOOK_COUNT) {
        return;
    }
    if (portBossLookArrival(look) <= 4) {
        portBossFxSeen(self); /* (put on its targets at once: what's seen on the first one now) */
    }
    printf("[bosslook] %s from kind %d\n", kNames[look], (int)self->currentKind);
    fflush(stdout);
    at(self, 0.35f, 0.6f, a);
    for (n = 0;; n++) {
        const BattleUnit* u = target != NULL ? (n == 0 ? target : NULL) : foe(n);
        if (u == NULL) {
            break;
        }
        t[0] = u->position.x;
        t[1] = u->position.y + (float)u->height * u->sizeMultiplier * 0.5f;
        t[2] = u->position.z + 5.0f;
        switch (look) {
            case BOSS_LOOK_MAGIC:
                effMagic1N64Entry(0, 24, a[0], a[1], a[2], t[0], t[1], t[2]);
                break;
            case BOSS_LOOK_DARK_ORB:
                /* (type 0, the ball that flies: type 2 stays where it starts, which the move checks caught) */
                effMagic1N64Entry(0, 24, a[0], a[1], a[2], t[0], t[1], t[2]);
                effMagic2N64Entry(1, 40, t[0], t[1], t[2], 1.0f);
                break;
            case BOSS_LOOK_FIRE:
                if (n == 0) {
                    /* (one stream over the whole side, to 40 past the farthest: as Bowser's) */
                    breath(look, self, target, 1.8f, NULL);
                }
                break;
            case BOSS_LOOK_ICE_BREATH:
                if (n == 0) {
                    breath(look, self, target, 1.6f, kIce);
                }
                break;
            case BOSS_LOOK_INK:
                if (n == 0) {
                    breath(look, self, target, 1.2f, kInk);
                }
                break;
            case BOSS_LOOK_QUAKE:
            case BOSS_LOOK_SWEEP: {
                /* dust along the floor from its feet to theirs, a puff every 30 units */
                const float x0 = self->position.x, x1 = u->position.x;
                const float dx = x1 < x0 ? -30.0f : 30.0f;
                float x;
                int k = 0;
                for (x = x0 + dx; (dx < 0.0f ? x > x1 : x < x1) && k < 12; x += dx, k++) {
                    effHokoriN64Entry(look == BOSS_LOOK_QUAKE ? 2 : 1, 30, x, u->position.y, t[2]);
                }
                effHokoriN64Entry(2, 30, x1, u->position.y, t[2]);
                if (look == BOSS_LOOK_QUAKE) {
                    effGarekiN64Entry(0, x1, u->position.y + 10.0f, t[2], u->position.y);
                }
                break;
            }
            case BOSS_LOOK_ROCKS:
                effGarekiN64Entry(0, u->position.x, u->position.y + 150.0f, t[2], u->position.y);
                break;
            case BOSS_LOOK_SNOW:
                effSnowDustN64Entry(1, 24, 70, u->position.x, u->position.y + 60.0f, t[2], 40.0f, 60.0f, 1.2f);
                break;
            case BOSS_LOOK_LEAVES:
                if (n == 0) {
                    leaves(self);
                }
                break;
            case BOSS_LOOK_SPARKLE:
                effStardustN64Entry(0, u->position.x, u->position.y + 40.0f, t[2], 40.0f);
                break;
            case BOSS_LOOK_DARK_WAVE:
                if (n == 0) {
                    effMagic2N64Entry(1, 40, a[0], a[1], a[2], 2.0f);
                }
                effAkariSflushN64Entry(0, 20, t[0], t[1], t[2], 1.0f);
                break;
            case BOSS_LOOK_FIRE_PILLAR:
                effHibashiraEntry(0, 1, 45, u->position.x, u->position.y, t[2], u->position.x, u->position.y, t[2],
                                  2.0f);
                break;
            case BOSS_LOOK_BLAST:
                effExplosionN64Entry(0, 30, t[0], t[1], t[2], 1.0f);
                break;
            case BOSS_LOOK_COINS: {
                int k;
                for (k = 0; k < 3; k++) {
                    /* (on its head at once: a coin's sparkle doesn't fall) */
                    effCoinN64Entry(0, 0, u->position.x - 15.0f + 15.0f * (float)k,
                                    u->position.y + (float)u->height * u->sizeMultiplier + 12.0f, t[2], 1.0f);
                }
                break;
            }
            case BOSS_LOOK_SPELLS:
                effMagic1N64Entry(0, 24, a[0], a[1], a[2], t[0], t[1], t[2]);
                break;
            case BOSS_LOOK_GREEN_FLAME: {
                /* (it goes up with him, portBossLookTrail each few frames of his jump: a stream poured over the
                   target from his takeoff on stood there as a green cone, alone, while he was still in the air) */
                portBossLookTrail(look, self);
                break;
            }
            default:
                break;
        }
    }
}
