/* Where the other games' bosses are touched (port/include/port/boss_contact.h). */
#include "port/boss_contact.h"

#include "port/platform.h"

#include "battle/battle.h"
#include "battle/battle_unit.h"
#include "driver/animdrv.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define READ_STALE 1.0e9f /* (as boss_tells_aurora.c marks a place read: a group not drawn since keeps it) */
#define PER_SHAPE 32      /* (vertices read of each drawn shape, spread over it) */
#define LOW 40.0f         /* (what a hammer or a partner's run meets: from the floor to Mario's height) */
#define HAMMER_REACH 35.0f /* (battle_mario.c: a hammer stands this far in front of the spot) */
#define BODY 12.0f        /* (half of Mario, about: his middle this far off what he stands in front of) */
#define FOOT 3.0f
#define INSET 6.0f        /* (the spot this far inside the front, a foot on it and not past it) */
#define HIGH_SHARE 0.55f  /* (a jump lands on what's at least this much of its height, never on its toes) */
#define SINK 3.0f         /* (and the feet this far into it: TTYD's own spots sit just under the top) */

static float aheadOf(const BattleUnit* u, float x) {
    /* (toward its foes: the way its side attacks, as BtlUnit_GetHitPos turns the spot) */
    const float dir = _battleWorkPointer != NULL && _battleWorkPointer->alliances[u->alliance].attackDirection > 0
                          ? 1.0f : -1.0f;
    return (x - u->position.x) * dir;
}

float portBossOutlineTop(const PortBossOutline* o, float ahead) {
    float best = -1.0f;
    int i, j;
    for (i = 0; i < o->n; i++) {
        /* (each shape's upper line: the highest of the lines between two of its vertices over this place) */
        if (fabsf(o->p[i][0] - ahead) < 0.5f && o->p[i][1] > best) {
            best = o->p[i][1];
        }
        for (j = i + 1; j < o->n && o->shape[j] == o->shape[i]; j++) {
            const float a = o->p[i][0], b = o->p[j][0];
            if ((a <= ahead && ahead <= b) || (b <= ahead && ahead <= a)) {
                const float t = fabsf(b - a) < 0.01f ? 0.0f : (ahead - a) / (b - a);
                const float y = o->p[i][1] + (o->p[j][1] - o->p[i][1]) * t;
                best = y > best ? y : best;
            }
        }
    }
    return best;
}

/* its reaches and its spot, from its points */
static void measure(PortBossOutline* o) {
    float x, y;
    int i;
    o->front = o->back = o->top = 0.0f;
    o->low = -1.0e9f;
    for (i = 0; i < o->n; i++) {
        o->front = i == 0 || o->p[i][0] > o->front ? o->p[i][0] : o->front;
        o->back = i == 0 || o->p[i][0] < o->back ? o->p[i][0] : o->back;
        o->top = i == 0 || o->p[i][1] > o->top ? o->p[i][1] : o->top;
        if (o->p[i][1] <= LOW && o->p[i][0] > o->low) {
            o->low = o->p[i][0];
        }
    }
    if (o->low < -1.0e8f) {
        o->low = o->front; /* (floating, all of it over a hammer) */
    }
    /* from just inside its front near the floor, back until it's tall enough there to be landed on; no further back
     * than leaves a hammer in front of its feet (one with nothing that tall there: its highest place on the way) */
    o->hitX = o->low - INSET > 0.0f ? o->low - INSET : 0.0f;
    y = -1.0f;
    for (x = o->hitX; x >= 0.0f && x >= o->low - HAMMER_REACH + BODY; x -= 1.0f) {
        /* (a foot's width of it, not the tip of a nose) */
        const float t = fminf(portBossOutlineTop(o, x), portBossOutlineTop(o, x + FOOT));
        if (t > y + 1.0f) {
            y = t;
            o->hitX = x;
        }
        if (t >= o->top * HIGH_SHARE) {
            break;
        }
    }
    y = portBossOutlineTop(o, o->hitX); /* (its highest there: a hat's brim over the nose) */
    o->hitY = y > SINK ? y - SINK : o->top * 0.8f;
}

int portBossOutlineRead(const BattleUnit* u, const int* parts, PortBossOutline* out) {
    int k, i, v;
    out->n = 0;
    out->byHand = 0;
    for (k = 0; parts[k] != 0; k++) {
        const BattleUnitPart* part = BtlUnit_GetPartsPtr((BattleUnit*)u, parts[k]);
        AnimationPose* pose;
        const AnimationPoseData* d;
        Mtx* m;
        int groups;
        if (part == NULL || part->kindPartParams->partNum != parts[k] || part->poseId < 0 ||
            (part->attributes & PART_ATTR_HIDDEN)) {
            continue;
        }
        pose = animPoseGetAnimPosePtr(part->poseId);
        d = animPoseGetAnimBaseDataPtr(part->poseId);
        if (pose == NULL || d == NULL || d->groups == NULL || d->shapes == NULL || pose->bufferVtxPos == NULL) {
            continue;
        }
        if (!(pose->flags & ANIM_POSE_FLAG_WORLD_MATRICES)) {
            animPoseWorldMatrixEvalOn(part->poseId); /* (read once it has been drawn with them) */
            continue;
        }
        if (pose->worldMatrices == NULL || *pose->worldMatrices == NULL) {
            continue;
        }
        m = *pose->worldMatrices;
        groups = pose->numWorldMatrices < d->groupCount ? pose->numWorldMatrices : d->groupCount;
        for (i = 0; i < groups; i++) {
            const int sh = d->groups[i].shapeId;
            if (m[i][0][3] != READ_STALE && (m[i][0][0] != 0.0f || m[i][1][1] != 0.0f || m[i][2][2] != 0.0f) &&
                sh >= 0 && sh < d->shapeCount) {
                const AnimPoseShape* s = &d->shapes[sh];
                const int count = s->vtxPos.count, step = count > PER_SHAPE ? count / PER_SHAPE : 1;
                /* (3 or less: a marker of its makers', Brobot L-type's foot_loc a robot's length ahead of it) */
                for (v = 0; count > 3 && v < count && out->n < CONTACT_POINTS; v += step) {
                    const int at = s->vtxPos.first + v;
                    const Vec* q;
                    float x, y;
                    if (at < 0 || (u32)at >= d->bufferPosNum) {
                        break;
                    }
                    q = &pose->bufferVtxPos[at];
                    x = aheadOf(u, m[i][0][0] * q->x + m[i][0][1] * q->y + m[i][0][2] * q->z + m[i][0][3]);
                    y = m[i][1][0] * q->x + m[i][1][1] * q->y + m[i][1][2] * q->z + m[i][1][3] - u->position.y;
                    if (fabsf(x) < 400.0f && y > -60.0f && y < 400.0f) {
                        out->p[out->n][0] = x, out->p[out->n][1] = y;
                        out->shape[out->n++] = (short)(k * 1000 + i);
                    }
                }
            }
            m[i][0][3] = READ_STALE;
        }
    }
    if (out->n >= 4) {
        measure(out);
        if (portBossContactOn() && getenv("TTYD_BOSS_CONTACT_SHAPES") != NULL) {
            for (i = 0; i < out->n; i = v) {
                float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
                for (v = i; v < out->n && out->shape[v] == out->shape[i]; v++) {
                    x0 = fminf(x0, out->p[v][0]), x1 = fmaxf(x1, out->p[v][0]);
                    y0 = fminf(y0, out->p[v][1]), y1 = fmaxf(y1, out->p[v][1]);
                }
                {
                    const BattleUnitPart* part = BtlUnit_GetPartsPtr((BattleUnit*)u, parts[out->shape[i] / 1000]);
                    const AnimationPoseData* d = animPoseGetAnimBaseDataPtr(part->poseId);
                    printf("[contact] shape %d %s (%d points): %.0f..%.0f ahead, %.0f..%.0f up\n", (int)out->shape[i],
                           d->groups[out->shape[i] % 1000].name, v - i, x0, x1, y0, y1);
                }
            }
            fflush(stdout);
        }
        return 1;
    }
    return 0;
}

void portBossOutlineBox(float width, float bottom, float top, PortBossOutline* out) {
    const float w = width * 0.5f;
    int i;
    out->n = 4;
    out->byHand = 0;
    for (i = 0; i < 4; i++) {
        out->p[i][0] = i & 1 ? w : -w;
        out->p[i][1] = i & 2 ? top : bottom;
        out->shape[i] = 0;
    }
    measure(out);
}

int portBossShadowSize(float width) {
    const float s = width * 0.66f;
    return (int)(s < 14.0f ? 14.0f : s > 106.0f ? 106.0f : s); /* (106: Magnus von Grapple's, the game's widest) */
}

void portBossOutlineByHand(PortBossOutline* o, float x, float y, float halfWidth) {
    o->hitX = x;
    o->hitY = y;
    if (halfWidth > 0.0f) {
        o->front = o->low = halfWidth;
        o->back = -halfWidth;
    }
    o->byHand = 1;
}

void portBossContactSet(BattleUnit* u, BattleUnitPart* part, const PortBossOutline* o) {
    BattleUnitKindPart* kp = part->kindPartParams;
    /* (the spot is over its part's own place) */
    part->hitBaseOffset.x = o->hitX;
    part->hitBaseOffset.y = o->hitY - part->positionOffset.y;
    part->shadowSize = (s16)portBossShadowSize(o->front - o->back);
    if (kp != NULL) {
        /* (its kind's too: what a form change copies from) */
        kp->hitBaseOffset.x = part->hitBaseOffset.x;
        kp->hitBaseOffset.y = part->hitBaseOffset.y;
        kp->shadowSize = part->shadowSize;
    }
    /* where Ms. Mowz slaps and Bobbery blows up (12 and 20 on from it), and Flurrie kisses: its front, not its middle */
    u->bintaHitOffset.x = u->kissHitOffset.x = o->low - 6.0f > 0.0f ? o->low - 6.0f : 0.0f;
}

int portBossContactOn(void) {
    static int on = -1;
    if (on < 0) {
        const char* v = getenv("TTYD_BOSS_CONTACT");
        on = v == NULL || v[0] == '0' ? 0 : strcmp(v, "shots") == 0 ? 2 : 1;
    }
    return on;
}

void portBossContactHit(const char* boss, const PortBossOutline* o, const BattleUnit* attacker,
                        const BattleUnit* target, const BattleUnitPart* part, const BattleWeapon* weapon) {
    static unsigned sShots;
    const int jump = (weapon->targetPropertyFlags & TARGET_PROP_JUMPLIKE) != 0;
    const int hammer = (weapon->targetPropertyFlags & TARGET_PROP_HAMMERLIKE) != 0;
    const float ax = aheadOf(target, attacker->position.x), ay = attacker->position.y - target->position.y;
    const float top = fmaxf(portBossOutlineTop(o, ax), portBossOutlineTop(o, ax - FOOT)); /* (it sways) */
    /* (up on legs, by hand: under it and among them) */
    const float low = o->byHand ? fminf(o->low, o->hitX + INSET) : o->low;
    const char* verdict = "OK";
    float hx, hy, hz;
    if (!portBossContactOn() || o->n == 0 || (int)attacker->currentKind < UNIT_MARIO) {
        return; /* (the battle's own: what falls from the stage) */
    }
    BtlUnit_GetHitPos((BattleUnit*)target, (BattleUnitPart*)part, &hx, &hy, &hz);
    if (ay > 4.0f && jump) {
        /* a landing: the feet on its outline there */
        verdict = o->byHand ? (fabsf(ax - o->hitX) < 8.0f && ay > o->hitY - 14.0f && ay < o->hitY + 24.0f
                                   ? "OK" : "THROUGH") /* (a little over one just knocked flat) */
                  : top < 0.0f ? "SHORT" : ay < top - 14.0f ? "THROUGH" : ay > top + 14.0f ? "SHORT" : "OK";
    } else if (ay <= 4.0f && (hammer || ax < low + 60.0f)) {
        /* on the floor: in front of what's there, within a swing of it (Koops's shell touches it) */
        const float least = attacker->currentKind == UNIT_KOOPS ? low - 24.0f : low + 4.0f;
        verdict = ax < least ? "THROUGH" : ax > low + HAMMER_REACH + 18.0f ? "SHORT" : "OK";
    } else {
        verdict = "far"; /* (thrown, or from where it stands) */
    }
    printf("[contact] %s: %s by kind %d (%s) at %.0f ahead, %.0f up; its front %.0f (near the floor %.0f), its top there "
           "%.0f, its spot %.0f ahead, %.0f up: %s\n",
           boss, jump ? "jump" : hammer ? "hammer" : "other", (int)attacker->currentKind,
           weapon->name != NULL ? weapon->name : "?", ax, ay, o->front, o->low, top, aheadOf(target, hx),
           hy - target->position.y, verdict);
    if (portBossContactOn() == 2 && sShots < 60) {
        char name[40];
        snprintf(name, sizeof(name), "contact_%02u_k%d", ++sShots, (int)attacker->currentKind);
        portShotRequestIn(name, 1);
    }
    fflush(stdout);
}

void portBossContactShadow(const char* boss, const BattleUnitPart* part, float width) {
    if (portBossContactOn() && part != NULL) {
        const float size = (float)part->shadowSize * part->shadowScale;
        printf("[contact] %s: its shadow %.0f for %.0f drawn wide: %s\n", boss, size, width,
               size > width * 0.85f + 4.0f ? "OVERSIZED" : size < width * 0.4f ? "SMALL" : "OK");
        fflush(stdout);
    }
}
