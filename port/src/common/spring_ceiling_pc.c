/* Spring Jump ceilings, as the remake has them (port/include/port/spring_ceiling.h).
 *
 * The behaviour, in our words: the remake's Spring Jump rises a fixed height over the floor it left, and a roof of the
 * room met on the way up stops it (the bonk, a short shake, then a slow fall to the floor). Whether that happens is up
 * to the room's collision alone; there is no list of rooms.
 *
 * Where the roofs come from, all of it at run time:
 *   - the remake linked: its own collision file for the room, read on the player's device from the room's load
 *     (spring_ceiling_rooms_pc.cpp) and placed by our fit of the room;
 *   - not linked: the GameCube room itself, the wide flat undersides its map draws over Mario (drawnRoof). A room
 *     whose map draws no roof there keeps the GameCube's jump.
 *   - and in a few rooms one of our own, asked for by players (kOurs): the tunnel by Rogueport's underground town,
 *     from all of its floor, and the town itself, from its rooftops. Linked or not, and not the remake's.
 *     Not linked only: the pipe room's ledge (tik_02), under the top of the walls the room draws there.
 * Left out of both: a roof beside something the GameCube game puts at its height for a Spring Jump to reach (kReach).
 *
 * In the game: at the jump's start (portSpringCeilingLaunch) the lowest roof over Mario above his head is picked; if
 * the GameCube has a ceiling or an object over him within its own Spring Jump's reach (345 over his feet), the
 * GameCube's comes first and the jump is the GameCube's: so a roof here only stands where the GameCube has nothing
 * over Mario, and nothing its jump rises to (a block, chest, bar or ledge) is ever cut off. One exception, with the
 * remake linked: a wide flat GameCube ceiling, with nothing under it (wideTop), over a roof of the remake's that the
 * GameCube room draws too (drawnOver), so a raised spot meets the same roof as the floor beside it. Where the room
 * draws none there, Mario would bump his head in the open, short of the ceiling he sees. Each frame of the rise the
 * head is checked against it (portSpringCeilingReached); the bump itself is the game's own (mot_jabara 0x28: the
 * quake, poses and float down; a jump short of full charge just falls, as under the GameCube's own ceilings). At the
 * bump (portSpringCeilingBump), the GameCube's or this roof's, the camera follows Mario up when he is at the top of
 * the shot or over it (with the remake linked, in the rooms it roofs). */
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "port/spring_ceiling.h"
#include "port/bg_write.h" /* (portLogFlushSoon) */
#include "port/map_pc.h"
#include "port/rules.h"
#include "port/settings.h"
#include "driver/hitdrv.h"
#include "driver/mapdrv.h"
#include "mario/mario.h"
#include "mario/mario_cam.h"
#include "mario/mario_hit.h"
#include "mario/mariost.h"

static const char kKey[] = "remake_spring_ceiling";
static int* sOn;

int portSpringCeiling(void) {
    if (sOn == NULL) {
        sOn = portSettingsDeclare(kKey, 0, 0, 1);
    }
    return *sOn;
}

const char* portSpringCeilingKey(void) {
    return kKey;
}

/* the remake's Spring Jump: how far it rises over the floor it left (GameCube units) */
#define RISE 288.0f
/* a GameCube ceiling or object over Mario up to this far over his feet comes first: the GameCube Spring Jump's own
 * reach (his head rises to about 300-340 over the floor; tik_01's GameCube top at 375 over the floor is out of it), so
 * a block, chest, bar or ledge it rises to is never cut off by a roof under it */
#define GC_REACH 345.0f

/* the things the GameCube's scripts place where a Spring Jump reaches them with a roof of the room's drawn or
 * standing just under them: the roof beside each is left out (rels/<area>/src/<room>.c: the item, lock or floor's own
 * place), so the jump to it stays the GameCube's */
typedef struct Reach {
    const char* map;
    s16 x, y, z;
} Reach;
static const Reach kReach[] = {
    {"aji_08", -975, 170, 75},   /* a Star Piece */
    {"dou_04", 122, 110, -118},  /* the key */
    {"dou_04", -230, 200, 110},  /* a Star Piece */
    {"gon_04", 150, 400, -125},  /* a Star Piece */
    {"gon_05", -200, 240, -150}, /* an item */
    {"gon_05", -240, 750, 0},    /* a lock */
    {"gon_05", -240, 1900, 0},   /* a lock */
    {"gon_09", 575, 200, -110},  /* a Star Piece */
    {"gor_01", -150, 153, -120}, /* the shop's shelf */
    {"gor_01", -280, 153, -100}, /* the same */
    {"gor_02", 65, 150, -165},   /* a Star Piece */
    {"gor_02", -365, 150, -110}, /* the Ultra Stone */
    {"gor_02", 500, 124, -75},   /* the floor that turns over */
    {"jin_00", -435, 210, -245}, /* the lock */
    {"jin_00", -555, 200, 190},  /* the key */
    {"las_24", -495, 50, 0},     /* the big block over the floor that breaks (its foot) */
    {"mri_09", 0, 0, 75},        /* a floor that breaks */
    {"mri_12", -45, 0, -64},     /* the same */
    {"mri_17", 0, 0, -35},       /* the same */
    {"tou_02", -110, 200, -180}, /* an item */
    {"tou_06", 95, 210, 50},     /* the lock */
};

/* 1 when roof r of room map stands just under (60) or over (30) one of them */
static int beside(const char* map, const PortSpringRoof* r) {
    size_t i;
    for (i = 0; i < sizeof(kReach) / sizeof(kReach[0]); i++) {
        const Reach* k = &kReach[i];
        if (strcmp(k->map, map) == 0 && k->x >= r->x0 && k->x <= r->x1 && k->z >= r->z0 && k->z <= r->z1 &&
            r->y >= k->y - 60.0f && r->y <= k->y + 30.0f) {
            return 1;
        }
    }
    return 0;
}

/* the lowest of n roofs over (x, z) above head, not beside a kReach thing: 1 and *best when lower than it */
static int lowest(const char* map, const PortSpringRoof* r, int n, float x, float z, float head, float* best) {
    int i, found = 0;
    for (i = 0; i < n; i++) {
        if (x >= r[i].x0 && x <= r[i].x1 && z >= r[i].z0 && z <= r[i].z1 && r[i].y > head && r[i].y < *best &&
            !beside(map, &r[i])) {
            *best = r[i].y;
            found = 1;
        }
    }
    return found;
}

/* 1 when the GameCube's ceiling over (x, z) at y is a wide flat one, as big as a roof: no block, bar or ledge */
extern HitEntry* hitActiveListTop; /* driver/hitdrv.c */
#define WIDE_AREA 3000.0f
static int wideTop(float x, float z, float y) {
    const HitEntry* hit;
    for (hit = hitActiveListTop; hit != NULL; hit = hit->nextActive) {
        PortSpringRoof r[16];
        float* f;
        int n, i;
        if ((hit->flags & (HIT_FLAG_OFF | HIT_FLAG_DELETED | HIT_FLAG_NO_GEOMETRY)) || hit->vectorCount <= 0 ||
            hit->vectors == NULL || (f = malloc(sizeof(float) * 9 * (size_t)hit->vectorCount)) == NULL) {
            continue;
        }
        for (i = 0; i < hit->vectorCount; i++) {
            const HitVector* v = &hit->vectors[i];
            const float t[9] = {v->v0.x, v->v0.y, v->v0.z, v->v1.x, v->v1.y, v->v1.z, v->v2.x, v->v2.y, v->v2.z};
            memcpy(f + i * 9, t, sizeof(t));
        }
        n = portSpringRoofsOf(f, hit->vectorCount, WIDE_AREA, r, 16);
        free(f);
        for (i = 0; i < n; i++) {
            if (x >= r[i].x0 && x <= r[i].x1 && z >= r[i].z0 && z <= r[i].z1 && fabsf(r[i].y - y) <= 10.0f) {
                return 1;
            }
        }
    }
    return 0;
}

/* The rooms with a roof of ours: one height for the room, reach over the lowest of its floors at or above from, read
 * off the room's own collision at the jump. Mario meets it from every floor at or above from; one so high that it would leave him under kOursRise to rise keeps the rest of the rule (tik_01's posts and gate top) */
static const struct {
    const char* map;
    float from;
    float reach; /* how far he rises to it (the GameCube Spring Jump's own rise is 309) */
    int linked;  /* 1: with the remake linked too, 0: the linked room's own roofs do */
} kOurs[] = {
    {"tik_01", -500.0f, 300.0f, 1}, /* the whole room */
    {"tik_00", 150.0f, 300.0f, 1},  /* the houses' roofs, not the street */
    {"tik_02", 100.0f, 168.0f, 0},  /* the ledge by the way in: the drawn walls end at this height */
};
#define OURS_RISE 60.0f
#define NO_FLOOR (HIT_ATTR_PASS_THROUGH | HIT_ATTR_DEEP_WATER | HIT_ATTR_DAMAGE_LIQUID | HIT_ATTR_SPIKES | HIT_ATTR_MOBJ)
static int oursRoof(const char* map, int linked, float floorY, float height, float head, float* best) {
    const HitEntry* hit;
    float low = FLT_MAX, roof;
    size_t k = 0;
    int i;
    while (k < sizeof(kOurs) / sizeof(kOurs[0]) && strcmp(kOurs[k].map, map) != 0) {
        k++;
    }
    if (k == sizeof(kOurs) / sizeof(kOurs[0]) || floorY < kOurs[k].from || (linked && !kOurs[k].linked)) {
        return 0;
    }
    for (hit = hitActiveListTop; hit != NULL; hit = hit->nextActive) {
        if ((hit->flags & (HIT_FLAG_OFF | HIT_FLAG_DELETED | HIT_FLAG_NO_GEOMETRY)) || (hit->attributes & NO_FLOOR) ||
            hit->vectors == NULL) {
            continue;
        }
        for (i = 0; i < hit->vectorCount; i++) {
            const HitVector* v = &hit->vectors[i];
            const float y = (v->v0.y + v->v1.y + v->v2.y) / 3.0f;
            if (v->normal.y > 0.6f && y >= kOurs[k].from && y < low) {
                low = y;
            }
        }
    }
    roof = low + kOurs[k].reach + height;
    if (low == FLT_MAX || roof < head + OURS_RISE || roof > floorY + kOurs[k].reach + height + 1.0f || roof >= *best) {
        return 0;
    }
    *best = roof;
    return 1;
}

/* a drawn part's triangles in the room, 9 floats a face, front out (malloc'd): the strips as hitdrv.c reads them */
int portMapDrawnFaces(const MapObject* obj, const MapVcdTable* vcd, float** out) {
    const MapFileJoint* joint = obj->joints;
    float* f = NULL;
    int n = 0, cap = 0, p, j, k, c;
    *out = NULL;
    for (p = 0; p < joint->partCount; p++) {
        const MapFileMesh* mesh = joint->parts[p].mesh;
        const u8* pos;
        int be, stride = 0;
        if (mesh == NULL || mesh->vcdTable == NULL || mesh->vcdTable->positions == NULL) {
            continue;
        }
        pos = mesh->vcdTable->positions->data;
        be = portMapIsDiscData(pos);
        for (c = 0; c < 12; c++) {
            stride += (int)(((u32)mesh->elementMask >> c) & 1) * 2;
        }
        for (j = 0; j < mesh->displayListCount; j++) {
            const MapRawDL* raw = mesh->isPackedDisplay ? NULL : mesh->displayLists.normalLists[j];
            const u8* packed =
                mesh->isPackedDisplay ? (const u8*)(AddrWord)mesh->displayLists.packedLists[j].offset : NULL;
            const int count = raw != NULL ? raw->count : portMapLoadU16(packed + 1, 1);
            Vec strip[3];
            for (k = 0; k < count; k++) {
                Vec v;
                strip[0] = strip[1];
                strip[1] = strip[2];
                if (raw != NULL) {
                    portMapLoadVec(pos, raw->vtx[k].pos, be, &v.x);
                } else {
                    const u8* at = pos + portMapLoadU16(packed + 3 + k * stride, 1) * 6;
                    v.x = ldexpf((f32)portMapLoadS16(at, be), -vcd->posFrac);
                    v.y = ldexpf((f32)portMapLoadS16(at + 2, be), -vcd->posFrac);
                    v.z = ldexpf((f32)portMapLoadS16(at + 4, be), -vcd->posFrac);
                }
                PSMTXMultVec((MtxPtr)obj->modelWorldMtx, &v, &strip[2]);
                if (k < 2) {
                    continue;
                }
                if (n == cap) {
                    float* more = realloc(f, sizeof(float) * 9 * (size_t)(cap + 256));
                    if (more == NULL) {
                        *out = f;
                        return n;
                    }
                    f = more;
                    cap += 256;
                }
                for (c = 0; c < 3; c++) { /* (the strip's second and third corners change places on even faces) */
                    const Vec* from = &strip[c == 0 ? 0 : (c == 1) == ((k & 1) == 0) ? 2 : 1];
                    f[n * 9 + c * 3] = from->x;
                    f[n * 9 + c * 3 + 1] = from->y;
                    f[n * 9 + c * 3 + 2] = from->z;
                }
                n++;
            }
        }
    }
    *out = f;
    return n;
}

/* without the remake: the lowest wide flat underside the GameCube room draws over (x, z) above head. Only one-sided
 * parts shown now count (a two-sided card has no underside), as big as a room's corner at least */
#define DRAWN_AREA 30000.0f
static int drawnRoof(const char* map, float x, float z, float head, float* best) {
    const MapEntry* room = &mapGetWork()->entries[0];
    int i, found = 0;
    for (i = 0; i < room->numJoints; i++) {
        const MapObject* obj = &room->objects[i];
        const MapFileJoint* joint = obj->joints;
        PortSpringRoof r[16];
        float* f;
        int n;
        if ((obj->flags & (MAPOBJ_FLAG_HIDE | MAPOBJ_FLAG_DISABLE)) || joint == NULL || joint->partCount <= 0 ||
            joint->drawMode == NULL || joint->drawMode->cullMode != 1) {
            continue;
        }
        n = portMapDrawnFaces(obj, room->vcdTable, &f);
        n = portSpringRoofsOf(f, n, DRAWN_AREA, r, 16);
        free(f);
        found |= lowest(map, r, n, x, z, head, best);
    }
    return found;
}

/* 1 when the GameCube room draws a face right over (x, z) within 25 of y */
static int drawnOver(float x, float z, float y) {
    const MapEntry* room = &mapGetWork()->entries[0];
    int i, k, c, found = 0;
    for (i = 0; i < room->numJoints && !found; i++) {
        const MapObject* obj = &room->objects[i];
        float* f;
        int n;
        if ((obj->flags & (MAPOBJ_FLAG_HIDE | MAPOBJ_FLAG_DISABLE)) || obj->joints == NULL ||
            obj->joints->partCount <= 0) {
            continue;
        }
        n = portMapDrawnFaces(obj, room->vcdTable, &f);
        for (k = 0; k < n && !found; k++) {
            const float* t = &f[k * 9];
            int left = 0, right = 0;
            for (c = 0; c < 3; c++) {
                const float* a = &t[c * 3];
                const float* b = &t[(c + 1) % 3 * 3];
                const float side = (b[0] - a[0]) * (z - a[2]) - (b[2] - a[2]) * (x - a[0]);
                if (fabsf(a[1] - y) > 25.0f) {
                    break;
                }
                left += side > 0.0f;
                right += side < 0.0f;
            }
            found = c == 3 && (left == 0) != (right == 0); /* (an upright face has both, or neither) */
        }
        free(f);
    }
    return found;
}

static float sRoof; /* this jump's roof, sOver 1 while there is one */
static int sOver;
static char sOverMap[16];

void portSpringCeilingRoom(const char* map, int group) {
    static int checked;
    if (group != 0 || !portSpringCeiling()) {
        return;
    }
    portSpringRoofsLoad(map);
    if (!checked) {
        checked = 1;
        portSpringRoofsCheck();
    }
}

void portSpringCeilingLaunch(void) {
    MarioWork* mario = marioGetPtr();
    const char* map = gp->currentMapName;
    const float height = mario->wPlayerCollisionBox.y;
    const float head = mario->position.y + height;
    const float floorY = mario->lastGroundPos.y;
    const PortSpringRoof* roofs;
    float roof = FLT_MAX;
    int n, found, ours;
    sOver = 0;
    if (!portSpringCeiling()) {
        return;
    }
    n = portSpringRoofs(map, &roofs);
    found = n >= 0 ? lowest(map, roofs, n, mario->position.x, mario->position.z, head, &roof)
                   : drawnRoof(map, mario->position.x, mario->position.z, head, &roof);
    ours = oursRoof(map, n >= 0, floorY, height, head, &roof);
    if (!found && !ours) {
        printf("[spring ceiling] %s: no roof over Mario at %.0f %.0f\n", map, mario->position.x, mario->position.z);
        portLogFlushSoon();
        return;
    }
    if (!ours && roof > floorY + RISE + height) {
        printf("[spring ceiling] %s: roof at y %.0f over the floor at %.0f: out of reach\n", map, roof, floorY);
        portRuleTrace(kKey, 0, "%s: the roof at %.0f is out of the jump's reach", map, roof);
        portLogFlushSoon();
        return;
    }
    {
        /* the GameCube's own ceiling or an object over Mario within its jump's reach: the GameCube's */
        Vec p = mario->position;
        f32 h = height;
        HitEntry* hit = marioSearchHead(&p, &h, GC_REACH - 1.5f * height); /* (its rays start halfway up him) */
        const float top = hit != NULL ? p.y + height : head + h;
        if ((hit != NULL || h >= 0.0f) &&
            !(top > roof + 25.0f && roof >= head + OURS_RISE && wideTop(p.x, p.z, top) &&
              (ours || (n >= 0 && drawnOver(p.x, p.z, roof))))) {
            printf("[spring ceiling] %s: the GameCube's own ceiling at y %.0f comes first (roof %.0f)\n", map, top,
                   roof);
            portRuleTrace(kKey, 0, "%s: the GameCube's ceiling over Mario", map);
            portLogFlushSoon();
            return;
        }
    }
    sRoof = roof;
    sOver = 1;
    snprintf(sOverMap, sizeof(sOverMap), "%s", map);
    printf("[spring ceiling] %s: %s at y %.0f over the floor at %.0f: in reach\n", map, ours ? "our own roof" : "roof",
           roof, floorY);
    portLogFlushSoon();
}

int portSpringCeilingReached(float* footY) {
    MarioWork* mario = marioGetPtr();
    const float height = mario->wPlayerCollisionBox.y;
    float roof;
    if (!sOver || !portSpringCeiling() || strcmp(sOverMap, gp->currentMapName) != 0) {
        return 0;
    }
    roof = sRoof;
    if (mario->position.y + height + (mario->jumpVelocityY > 0.0f ? mario->jumpVelocityY : 0.0f) < roof) {
        return 0;
    }
    sOver = 0;
    *footY = roof - height - 0.1f;
    printf("[spring ceiling] %s: bonk at y %.0f (roof %.0f)\n", gp->currentMapName, *footY, roof);
    portRuleTrace(kKey, 1, "%s: the Spring Jump bonks the roof at %.0f", gp->currentMapName, roof);
    portLogFlushSoon();
    return 1;
}

void portSpringCeilingBump(void) {
    MarioWork* mario = marioGetPtr();
    const PortSpringRoof* roofs;
    if (!portSpringCeiling()) {
        return;
    }
    /* the bump at the top of the shot or over it (screen y from the top, 480 high); the remake linked: in a room it
       roofs */
    if (mario->screenY >= 60 || portSpringRoofs(gp->currentMapName, &roofs) == 0) {
        return;
    }
    camFollowYOn();
    printf("[spring ceiling] %s: the bump at y %.0f, the camera follows\n", gp->currentMapName, mario->position.y);
    portLogFlushSoon();
}
