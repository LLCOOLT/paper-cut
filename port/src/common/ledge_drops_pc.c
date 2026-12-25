/* Ledge drops, as the remake has them (port/include/port/ledge_drops.h).
 *
 * How the table was made: the GameCube room's hit tree (the disc's m/<room>/d) and the remake's collision for the
 * same room (map/field/<room>.csb, placed by the room's remake row) compared along every walkable edge: an edge the
 * GameCube walls off above its drawn railing, where the remake's own walls end at the railing's top and the floor
 * below is the same in both games. The remake's data is only measured there, never kept: the rows below are the
 * GameCube's own objects and heights.
 *
 * The Creepy Steeple's hall (jin_00): the upper floor's balconies along both long sides. The GameCube draws a
 * railing about 25 high (y 222 to 227 at its top over the floor at 199) and walls it off to the roof (y 480); the
 * remake's railing is as low, with nothing over it, so Mario jumps it and drops to the hall's
 * floor. Every place below is reached from the hall's floor in the first place (its west door is the Steeple's
 * way in), so the drop skips nothing.
 *
 * The Steeple's tower (jin_04): the winding stairs' open side. The GameCube draws a railing along it and walls it
 * off to the flight above; the remake's railing has nothing over it on any step, so Mario jumps it and drops to the
 * tower's floor. No height is kept here (kStairs): each wall ends at the railing the player's own disc draws beside
 * it, and a wall with no railing drawn along it (the stairs' other side, against the tower) stays. The stairs start
 * on that floor and nothing on the way up is locked, so the drop skips nothing. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "port/ledge_drops.h"
#include "port/bg_write.h" /* (portLogFlushSoon) */
#include "port/rules.h"
#include "port/settings.h"
#include "port/spring_ceiling.h" /* (portMapDrawnFaces) */
#include "driver/hitdrv.h"
#include "driver/mapdrv.h"
#include "mario/mario.h"
#include "party.h"
#include "system.h"

static const char kKey[] = "remake_ledge_drops";
static int* sOn;

int portLedgeDrops(void) {
    if (sOn == NULL) {
        sOn = portSettingsDeclare(kKey, 0, 0, 1);
    }
    return *sOn;
}

const char* portLedgeDropsKey(void) {
    return kKey;
}

/* one GameCube wall: lowered to cap (world y) when every one of its corners is where the disc has it (a
 * vertical wall at z, x from xMin to xMax, y from yMin to yMax): any other shape (another version's room, a
 * mod's) is left as it is */
typedef struct Ledge {
    const char* map;
    const char* joint;
    float z, xMin, xMax, yMin, yMax;
    float cap;
} Ledge;

static const Ledge kLedges[] = {
    /* the hall's north balcony (z -128): its railing's top at y 227 */
    {"jin_00", "polySurface143", -128.0f, -603.0f, -375.0f, 195.0f, 481.0f, 227.0f},
    {"jin_00", "polySurface145", -128.0f, -265.0f, -164.0f, 195.0f, 481.0f, 227.0f},
    {"jin_00", "polySurface146", -128.0f, -166.0f, 170.0f, 195.0f, 481.0f, 227.0f},
    {"jin_00", "polySurface144", -128.0f, 168.0f, 603.0f, 195.0f, 481.0f, 227.0f},
    /* the south balcony (z 128): its railing's top at y 222 */
    {"jin_00", "polySurface133", 128.0f, -603.0f, -480.0f, 185.0f, 481.0f, 222.0f},
    {"jin_00", "polySurface137", 128.0f, -443.0f, -164.0f, 192.0f, 481.0f, 222.0f},
    {"jin_00", "polySurface138", 128.0f, -166.0f, 170.0f, 195.0f, 481.0f, 222.0f},
    {"jin_00", "polySurface136", 128.0f, 168.0f, 410.0f, 195.0f, 481.0f, 222.0f},
    {"jin_00", "polySurface132", 128.0f, 408.0f, 603.0f, 195.0f, 481.0f, 222.0f},
};
#define LEDGES ((int)(sizeof(kLedges) / sizeof(kLedges[0])))

/* stairs whose walls end at the railing drawn along them, step by step */
typedef struct Stairs {
    const char* map;
    const char* walls[4]; /* the GameCube's hit objects */
    const char* rails[2]; /* the parts it draws the railing with */
} Stairs;

static const Stairs kStairs[] = {
    {"jin_04",
     {"A_kai_01b", "A_kai_02b", "A_kai_03b", "A_kai_04b"},
     {"polySurface122_q00059", "polySurface121_q00058"}},
};
#define STAIRS ((int)(sizeof(kStairs) / sizeof(kStairs[0])))
#define STAIR_WALLS 4
#define STAIR_RAILS 2

/* what a lowered wall was: its triangles and count, to put back */
typedef struct Kept {
    HitEntry* hit;
    HitVector* vectors; /* the hit's own array (the lowered triangles in it now) */
    HitVector* saved;   /* malloc'd copy of the GameCube's */
    HitVector* lowered; /* the same of the lowered ones */
    s16 count, newCount;
} Kept;

static Kept sKept[LEDGES + STAIRS * STAIR_WALLS];
static int sKeptCount;
static char sMap[16];
static HitEntry* sEntries;

extern MapWork* mapWork; /* driver/mapdrv.c */

static void forget(void) {
    int i;
    for (i = 0; i < sKeptCount; i++) {
        free(sKept[i].saved);
        free(sKept[i].lowered);
    }
    sKeptCount = 0;
    sMap[0] = '\0';
    sEntries = NULL;
}

static void edges(HitVector* v) {
    int k;
    const float* p0 = &v->v0.x;
    const float* p1 = &v->v1.x;
    const float* p2 = &v->v2.x;
    float* e0 = &v->edge0.x;
    float* e1 = &v->edge1.x;
    float* e2 = &v->edge2.x;
    for (k = 0; k < 3; k++) {
        e0[k] = p2[k] - p0[k];
        e1[k] = p0[k] - p1[k];
        e2[k] = p1[k] - p2[k];
    }
    v->normal.x = e0[1] * e1[2] - e0[2] * e1[1];
    v->normal.y = e0[2] * e1[0] - e0[0] * e1[2];
    v->normal.z = e0[0] * e1[1] - e0[1] * e1[0];
}

/* (4 units of slack: the table's numbers are whole, the disc's corners are not) */
static int fits(const Ledge* l, const Vec* p) {
    return p->z >= l->z - 3.0f && p->z <= l->z + 3.0f && p->x >= l->xMin - 4.0f && p->x <= l->xMax + 4.0f &&
           p->y >= l->yMin - 4.0f && p->y <= l->yMax + 4.0f;
}

static float lowered(float y, float cap) {
    return y > cap ? cap : y;
}

/* hit's triangles kept to put back: 0 no memory */
static int keep(Kept* k, HitEntry* hit) {
    const size_t size = sizeof(HitVector) * (size_t)hit->vectorCount;
    k->saved = malloc(size);
    k->lowered = malloc(size);
    if (k->saved == NULL || k->lowered == NULL) {
        free(k->saved);
        free(k->lowered);
        return 0;
    }
    memcpy(k->saved, hit->vectors, size);
    k->hit = hit;
    k->vectors = hit->vectors;
    k->count = hit->vectorCount;
    return 1;
}

/* v as the hit's triangle n; one left with no face (all of it at the railing's top) goes, so every triangle the
 * checks see still has one (the hit driver keeps none without one either). Returns the next n */
static s32 put(Kept* k, HitVector* v, s32 n) {
    edges(v);
    if (v->normal.x * v->normal.x + v->normal.y * v->normal.y + v->normal.z * v->normal.z < 1.0f) {
        return n;
    }
    k->vectors[n] = *v;
    return n + 1;
}

static void done(Kept* k, s32 n) {
    k->hit->vectorCount = (s16)n;
    k->newCount = (s16)n;
    memcpy(k->lowered, k->vectors, sizeof(HitVector) * (size_t)n);
    sKeptCount++;
}

/* l's wall lowered to its cap: 1 done (kept to put back), 0 not this room's shape */
static int lower(const Ledge* l, HitEntry* hit) {
    Kept* k = &sKept[sKeptCount];
    s32 i, n = 0;
    if (hit->vectors == NULL || hit->vectorCount <= 0 ||
        (hit->flags & (HIT_FLAG_ANIM_MTX | HIT_FLAG_BOUND | HIT_FLAG_DELETED)) != 0) {
        return 0;
    }
    for (i = 0; i < hit->vectorCount; i++) {
        const HitVector* v = &hit->vectors[i];
        if (!fits(l, &v->v0) || !fits(l, &v->v1) || !fits(l, &v->v2)) {
            printf("[ledge drops] %s: %s is not the wall the table knows (a corner at %.0f,%.0f,%.0f); left as it is\n",
                   l->map, l->joint, v->v0.x, v->v0.y, v->v0.z);
            return 0;
        }
    }
    if (!keep(k, hit)) {
        return 0;
    }
    /* each corner over the railing's top comes down to it */
    for (i = 0; i < k->count; i++) {
        HitVector v = k->saved[i];
        v.v0.y = lowered(v.v0.y, l->cap);
        v.v1.y = lowered(v.v1.y, l->cap);
        v.v2.y = lowered(v.v2.y, l->cap);
        n = put(k, &v, n);
    }
    done(k, n);
    printf("[ledge drops] %s: %s lowered to y %.0f (%d of %d triangles)\n", l->map, l->joint, l->cap, (int)n,
           (int)k->count);
    return 1;
}

/* --- the stairs: each wall down to the railing drawn beside it --- */

/* how near the wall the drawn railing stands, and how far over the step its top can be (units) */
#define RAIL_NEAR 14.0f
#define RAIL_LOW 8.0f
#define RAIL_HIGH 45.0f

/* the step under a wall's corner: the lowest of the wall's own corners in line with it; a wall that leans has none
 * there but its top, then the lowest within a step's width */
static float stepUnder(const HitVector* v, s32 count, const Vec* p) {
    float lo = p->y, hi = p->y, wide = p->y;
    s32 i;
    int c;
    for (i = 0; i < count; i++) {
        const Vec* at[3];
        at[0] = &v[i].v0;
        at[1] = &v[i].v1;
        at[2] = &v[i].v2;
        for (c = 0; c < 3; c++) {
            const float dx = at[c]->x - p->x, dz = at[c]->z - p->z;
            const float d = dx * dx + dz * dz;
            if (d < 3.0f * 3.0f) {
                lo = at[c]->y < lo ? at[c]->y : lo;
                hi = at[c]->y > hi ? at[c]->y : hi;
            }
            if (d < 20.0f * 20.0f && at[c]->y < wide) {
                wide = at[c]->y;
            }
        }
    }
    return hi - lo < 30.0f ? wide : lo;
}

/* the top of the railing (n faces) beside p, over the step under it: 1 and *top; 0 none drawn there */
static int railTop(const float* f, int n, const Vec* p, float step, float* top) {
    int i, c, found = 0;
    for (i = 0; i < n; i++) {
        for (c = 0; c < 3; c++) {
            const float* a = f + i * 9 + c * 3;
            const float* b = f + i * 9 + (c + 1) % 3 * 3;
            const float dx = b[0] - a[0], dz = b[2] - a[2];
            const float len = dx * dx + dz * dz;
            float t, x, y, z;
            t = len < 1e-6f ? (b[1] > a[1] ? 1.0f : 0.0f) : ((p->x - a[0]) * dx + (p->z - a[2]) * dz) / len;
            t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
            x = a[0] + t * dx - p->x;
            y = a[1] + t * (b[1] - a[1]);
            z = a[2] + t * dz - p->z;
            if (x * x + z * z <= RAIL_NEAR * RAIL_NEAR && y >= step + RAIL_LOW && y <= step + RAIL_HIGH &&
                (!found || y > *top)) {
                *top = y;
                found = 1;
            }
        }
    }
    return found;
}

/* the railing's faces as the room draws them (malloc'd) */
static int railFaces(const MapEntry* me, const Stairs* st, float** out) {
    int i, r, n = 0;
    *out = NULL;
    for (i = 0; i < me->numJoints; i++) {
        const MapObject* obj = &me->objects[i];
        const MapFileJoint* joint = obj->joints;
        for (r = 0; joint != NULL && joint->name != NULL && r < STAIR_RAILS; r++) {
            float *f, *more;
            int k;
            if (strcmp(joint->name, st->rails[r]) != 0) {
                continue;
            }
            k = portMapDrawnFaces(obj, me->vcdTable, &f);
            more = k > 0 ? realloc(*out, sizeof(float) * 9 * (size_t)(n + k)) : NULL;
            if (more != NULL) {
                memcpy(more + n * 9, f, sizeof(float) * 9 * (size_t)k);
                *out = more;
                n += k;
            }
            free(f);
        }
    }
    return n;
}

/* a stairs' wall: every triangle with the railing beside all three of its corners comes down to it */
static int lowerStairs(const Stairs* st, HitEntry* hit, const float* rail, int faces) {
    Kept* k = &sKept[sKeptCount];
    s32 i, n = 0, cut = 0;
    if (hit->vectors == NULL || hit->vectorCount <= 0 ||
        (hit->flags & (HIT_FLAG_ANIM_MTX | HIT_FLAG_BOUND | HIT_FLAG_DELETED)) != 0 || !keep(k, hit)) {
        return 0;
    }
    for (i = 0; i < k->count; i++) {
        HitVector v = k->saved[i];
        Vec* at[3];
        float top[3];
        int c;
        at[0] = &v.v0;
        at[1] = &v.v1;
        at[2] = &v.v2;
        for (c = 0; c < 3; c++) {
            if (!railTop(rail, faces, at[c], stepUnder(k->saved, k->count, at[c]), &top[c])) {
                break;
            }
        }
        if (c < 3) {
            hit->vectors[n++] = v; /* (the GameCube's as it is) */
            continue;
        }
        for (c = 0; c < 3; c++) {
            at[c]->y = lowered(at[c]->y, top[c]);
        }
        cut++;
        n = put(k, &v, n);
    }
    done(k, n);
    printf("[ledge drops] %s: %s lowered to the railing drawn along it (%d of %d triangles)\n", st->map,
           hit->joint->name, (int)cut, (int)k->count);
    return 1;
}

static void putBack(void) {
    int i;
    for (i = 0; i < sKeptCount; i++) {
        Kept* k = &sKept[i];
        memcpy(k->vectors, k->saved, sizeof(HitVector) * (size_t)k->count);
        k->hit->vectorCount = k->count;
        printf("[ledge drops] %s: %s put back\n", sMap,
               k->hit->joint != NULL && k->hit->joint->name != NULL ? k->hit->joint->name : "?");
    }
    forget();
}

/* the lowered walls are still the room's as left: a new room, the same room loaded again (its arrays can come
 * back at the same places) or the hit driver's own rebuild gives the GameCube's tall walls back */
static int stillOurs(const MapEntry* me) {
    int i;
    if (sKeptCount == 0 || me->hitEntries != sEntries || strncmp(me->name, sMap, sizeof(sMap)) != 0) {
        return 0;
    }
    for (i = 0; i < sKeptCount; i++) {
        const Kept* k = &sKept[i];
        if (k->hit->vectors != k->vectors || k->hit->vectorCount != k->newCount ||
            memcmp(k->vectors, k->lowered, sizeof(HitVector) * (size_t)k->newCount) != 0) {
            return 0;
        }
    }
    return 1;
}

int portLedgeDropsHop(const PartyEntry* party, float dir) {
    HitCheckQuery q;
    HitEntry* hit;
    float s, c;
    int i, k;
    if (sKeptCount == 0 || party->playerPtr->position.y > party->position.y - 30.0f) {
        return 0;
    }
    sincosf(&s, &c, dir);
    for (k = 0; k < 2; k++) { /* (at her knees, and at her feet: a flier's are over the step) */
        memset(&q, 0, sizeof(q));
        q.targetPos = party->position;
        q.targetPos.y += k == 0 ? 12.0f : 2.0f;
        q.targetDir.x = s;
        q.targetDir.z = c;
        q.targetDistance = 40.0f;
        hit = hitCheckVecFilter(&q, NULL);
        for (i = 0; hit != NULL && i < sKeptCount; i++) {
            if (sKept[i].hit == hit) {
                return 1;
            }
        }
    }
    return 0;
}

static const Stairs* stairsOf(const char* map) {
    int i;
    for (i = 0; i < STAIRS; i++) {
        if (strcmp(kStairs[i].map, map) == 0) {
            return &kStairs[i];
        }
    }
    return NULL;
}

static int roomListed(const char* map) {
    int i;
    for (i = 0; i < LEDGES; i++) {
        if (strcmp(kLedges[i].map, map) == 0) {
            return 1;
        }
    }
    return stairsOf(map) != NULL;
}

static HitEntry* hitNamed(const MapEntry* me, const char* name) {
    int j;
    for (j = 0; j < me->hitNumJoints; j++) {
        HitEntry* hit = &me->hitEntries[j];
        if (hit->joint != NULL && hit->joint->name != NULL && strcmp(hit->joint->name, name) == 0) {
            return hit;
        }
    }
    return NULL;
}

void portLedgeDropsFrame(void) {
    const Stairs* st;
    MapEntry* me;
    int want, i;
    if (mapWork == NULL) {
        return;
    }
    me = &mapWork->entries[0];
    if (sKeptCount > 0 && !stillOurs(me)) {
        forget(); /* (the room's collision was built again: the GameCube's, nothing to put back) */
    }
    if (me->hitEntries == NULL || me->hitNumJoints <= 0 || me->name[0] == '\0') {
        return;
    }
    want = portLedgeDrops() && roomListed(me->name);
    if (!want) {
        if (sKeptCount > 0) {
            putBack();
            portRuleTrace(kKey, 0, "%s: the GameCube's walls over the railings", me->name);
            portLogFlushSoon();
        }
        return;
    }
    if (sKeptCount > 0 || (sEntries == me->hitEntries && strncmp(me->name, sMap, sizeof(sMap)) == 0)) {
        return; /* (done for this room, or tried and nothing fitted) */
    }
    sEntries = me->hitEntries;
    memcpy(sMap, me->name, sizeof(sMap));
    sMap[sizeof(sMap) - 1] = '\0';
    for (i = 0; i < LEDGES; i++) {
        if (strcmp(kLedges[i].map, sMap) != 0) {
            continue;
        }
        HitEntry* hit = hitNamed(me, kLedges[i].joint);
        if (hit != NULL) {
            lower(&kLedges[i], hit);
        }
    }
    st = stairsOf(sMap);
    if (st != NULL) {
        float* rail;
        const int faces = railFaces(me, st, &rail);
        for (i = 0; faces > 0 && i < STAIR_WALLS; i++) {
            HitEntry* hit = hitNamed(me, st->walls[i]);
            if (hit != NULL) {
                lowerStairs(st, hit, rail, faces);
            }
        }
        free(rail);
    }
    portRuleTrace(kKey, 1, "%s: %d railing walls end at the railing's top", sMap, sKeptCount);
    portLogFlushSoon();
}
