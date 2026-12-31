/* The real playthrough's feet (port/include/port/rando_walk.h): a route over the game's rooms by their doors, and in
 * each room a path over its own collision (rays as Mario's own checks cast them), walked by the stick and the
 * buttons. Test builds only, and there only with $TTYD_RWALK=1 or $TTYD_RWALK_SURVEY.
 *
 * In a room: cells of CELL units by floor (a cell may have several floors), the steps between them:
 *   walk (a floor within a small step), jump (a floor up to JUMP_UP higher, or a gap), drop (lower), slit (the game's
 *   HIT_ATTR_PAPER_SLIT, with the Paper Curse), pipe (a pipe pair inside the room).
 * A step Mario didn't make as planned is struck out and the path made again from where he is. */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dolphin/pad.h>
#include "driver/camdrv.h"
#include "driver/hitdrv.h"
#include "driver/mapdrv.h"
#include "driver/mobjdrv.h"
#include "driver/seqdrv.h"
#include "driver/swdrv.h"
#include "evt/evt_bero.h"
#include "mario/mario.h"
#include "mario/mario_party.h"
#include "mario/mario_pouch.h"
#include "mario/mariost.h"
#include "port/area_maps.h"
#include "port/open_world.h"
#include "port/practice_more.h"
#include "port/rando_walk.h"

extern BeroEntry* BeroINFOARR[16];

#define CELL 14.0f
#define JUMP_UP 46.0f
#define STEP_UP 9.0f
#define MAX_NODES 60000
#define HASH 131072
#define MAX_PATH 2000
#define NODES_A_FRAME 700

enum { K_WALK, K_JUMP, K_DROP, K_SLIT, K_PIPE, K_LAST };
static const char* const kKind[] = {"walk", "jump", "drop", "slit", "pipe", "last"};

typedef struct Node {
    float x, y, z;
    float g, f;
    int parent;
    short ix, iz;
    unsigned char kind, closed;
} Node;

static int hasPaper(void) { return pouchCheckItem(ITEM_PAPER_CURSE) > 0; }

static int fieldFree(void) {
    return seqGetSeq() == SEQ_GAME && !seqCheckSeq() && gp != NULL && !gp->inBattle && marioChkKey() && marioChkCtrl();
}

/* the room's own name: "rsh_00_a" is rsh_00 */
static int sameRoom(const char* now, const char* map) {
    const size_t n = strlen(map);
    return strncmp(now, map, n) == 0 && (now[n] == '\0' || (now[n] == '_' && now[n + 1] != '\0' && now[n + 2] == '\0'));
}

/* --- rays --- */
static BOOL solid(HitCheckQuery* q, HitEntry* e) {
    (void)q;
    if (e->attributes & (HIT_ATTR_ALWAYS_SOLID | HIT_ATTR_TUBE_PASS)) return TRUE;
    if (!(e->attributes & HIT_ATTR_PARTY_PASS) && (e->attributes & HIT_ATTR_PASS_THROUGH)) return FALSE;
    if (e->attributes & HIT_ATTR_MOBJ) {
        const MapObjectEntry* m = mobjHitObjPtrToPtr(e);
        if (m != NULL && strstr(m->animName, "Hidden") != NULL) return FALSE;
    }
    return TRUE;
}

/* the floor under (x, from, z), within `down`: its height, or 0 for none or one Mario can't stand on */
static int floorAt(float x, float from, float z, float down, float* y) {
    float hx, hy, hz, d = down, nx, ny, nz;
    HitEntry* h = hitCheckFilter(solid, &hx, &hy, &hz, &d, &nx, &ny, &nz, x, from, z, 0.0f, -1.0f, 0.0f);
    if (h == NULL || ny < 0.64f) return 0;
    if (h->attributes & (HIT_ATTR_DEEP_WATER | HIT_ATTR_DAMAGE_LIQUID | HIT_ATTR_SPIKES)) return 0;
    *y = hy;
    return 1;
}

static HitEntry* wallTo(float x, float y, float z, float dx, float dz, float len) {
    float hx, hy, hz, d = len, nx, ny, nz;
    return hitCheckFilter(solid, &hx, &hy, &hz, &d, &nx, &ny, &nz, x, y, z, dx, 0.0f, dz);
}

/* nothing in Mario's way from (x, z) towards (dx, dz) for len units, his feet at y: his middle and both his sides */
static int clearFor(float x, float y, float z, float dx, float dz, float len) {
    static const float kHigh[] = {13.0f, 28.0f};
    int i, s;
    for (i = 0; i < 2; i++) {
        for (s = -1; s <= 1; s++) {
            const float ox = -dz * 8.0f * (float)s, oz = dx * 8.0f * (float)s;
            if (wallTo(x + ox, y + kHigh[i], z + oz, dx, dz, len) != NULL) return 0;
        }
    }
    return 1;
}
static int clearTo(float x, float y, float z, float dx, float dz, float len) {
    return clearFor(x, y, z, dx, dz, len + 9.0f);
}

/* --- the search --- */
static Node* sNodes;
static int* sHash;
static int* sHeap;
static int sCount, sHeapN;
static float sOx, sOz;
static struct { float x, y, z, rad, below, above; } sGoal;
static struct Struck { Vec from, to; } sStruck[96]; /* steps that weren't made here (by place: each search has its own grid) */
static int sStruckN;
static struct Slit { Vec c, n; } sSlits[24];
static int sSlitN;
static struct Pipe { Vec from, to; } sPipes[12];
static int sPipeN;
static float sBestH;
static int sBest;

static unsigned hashOf(int ix, int iz, int iy) {
    return ((unsigned)ix * 73856093u ^ (unsigned)iz * 19349663u ^ (unsigned)iy * 83492791u) % HASH;
}

static int findNode(int ix, int iz, float y) {
    int k;
    for (k = -1; k <= 1; k++) {
        const int iy = (int)floorf(y / 16.0f) + k;
        unsigned h = hashOf(ix, iz, iy);
        while (sHash[h] >= 0) {
            const Node* n = &sNodes[sHash[h]];
            if (n->ix == ix && n->iz == iz && fabsf(n->y - y) < 8.0f) return sHash[h];
            h = (h + 1) % HASH;
        }
    }
    return -1;
}

static void heapPush(int n) {
    int i = sHeapN++;
    while (i > 0 && sNodes[sHeap[(i - 1) / 2]].f > sNodes[n].f) {
        sHeap[i] = sHeap[(i - 1) / 2];
        i = (i - 1) / 2;
    }
    sHeap[i] = n;
}

static int heapPop(void) {
    const int top = sHeap[0], last = sHeap[--sHeapN];
    int i = 0;
    for (;;) {
        int c = 2 * i + 1;
        if (c >= sHeapN) break;
        if (c + 1 < sHeapN && sNodes[sHeap[c + 1]].f < sNodes[sHeap[c]].f) c++;
        if (sNodes[sHeap[c]].f >= sNodes[last].f) break;
        sHeap[i] = sHeap[c];
        i = c;
    }
    if (sHeapN > 0) sHeap[i] = last;
    return top;
}

static float toGoal(float x, float z) {
    const float d = sqrtf((x - sGoal.x) * (x - sGoal.x) + (z - sGoal.z) * (z - sGoal.z)) - sGoal.rad;
    return d > 0.0f ? d : 0.0f;
}

static int atGoal(const Node* n) {
    return toGoal(n->x, n->z) <= 0.0f && n->y >= sGoal.y - sGoal.below && n->y <= sGoal.y + sGoal.above;
}

static int near3(const Vec* a, float x, float y, float z) {
    return fabsf(a->x - x) < 0.7f * CELL && fabsf(a->z - z) < 0.7f * CELL && fabsf(a->y - y) < 24.0f;
}

static int struckOut(const Node* from, float x, float y, float z) {
    int i;
    for (i = 0; i < sStruckN; i++) {
        if (near3(&sStruck[i].from, from->x, from->y, from->z) && near3(&sStruck[i].to, x, y, z)) return 1;
    }
    return 0;
}

static void addNode(int from, float x, float y, float z, float cost, int kind) {
    const int ix = (int)lroundf((x - sOx) / CELL), iz = (int)lroundf((z - sOz) / CELL);
    const float g = from >= 0 ? sNodes[from].g + cost : 0.0f;
    int n = findNode(ix, iz, y);
    if (from >= 0 && struckOut(&sNodes[from], x, y, z)) return;
    if (n >= 0) {
        if (sNodes[n].closed || sNodes[n].g <= g) return;
    } else {
        unsigned h;
        if (sCount >= MAX_NODES || sHeapN >= MAX_NODES * 2 - 4) return;
        n = sCount++;
        sNodes[n].ix = (short)ix;
        sNodes[n].iz = (short)iz;
        sNodes[n].closed = 0;
        h = hashOf(ix, iz, (int)floorf(y / 16.0f));
        while (sHash[h] >= 0) h = (h + 1) % HASH;
        sHash[h] = n;
        sNodes[n].y = y;
    }
    sNodes[n].x = x;
    sNodes[n].z = z;
    sNodes[n].g = g;
    sNodes[n].f = g + toGoal(x, z);
    sNodes[n].parent = from;
    sNodes[n].kind = (unsigned char)kind;
    if (sHeapN < MAX_NODES * 2 - 4) heapPush(n);
}

/* the room's slits and pipe pairs, once a search */
static void roomWays(void) {
    MapWork* mw = mapGetWork();
    int i, j;
    sSlitN = 0;
    sPipeN = 0;
    for (i = 0; hasPaper() && i < mw->entries->count; i++) {
        MapEntry* map = &mw->entries[i];
        HitEntry* hit = map->hitEntries;
        for (j = 0; j < map->hitNumJoints; j++, hit++) {
            if ((hit->flags & (HIT_FLAG_DELETED | HIT_FLAG_OFF)) || !(hit->attributes & HIT_ATTR_PAPER_SLIT) ||
                hit->vectorCount <= 0 || hit->vectors == NULL || sSlitN >= 24) {
                continue;
            }
            hitObjGetPos(hitGetName(hit), &sSlits[sSlitN].c);
            sSlits[sSlitN].n = hit->vectors[0].normal;
            if (fabsf(sSlits[sSlitN].n.y) < 0.5f) sSlitN++;
        }
    }
    for (i = 0; i < 16; i++) {
        const BeroEntry* b = BeroINFOARR[i];
        if (b == NULL || b->hitName == NULL) break;
        if ((b->type & BERO_TYPE_MASK) != BERO_TYPE_PIPE || (b->nextMapName != NULL && b->nextMapName[0] != '\0') ||
            b->nextBeroName == NULL || hitNameToPtr(b->hitName) == NULL || hitNameToPtr(b->nextBeroName) == NULL ||
            sPipeN >= 12) {
            continue;
        }
        hitObjGetPos(b->hitName, &sPipes[sPipeN].from);
        hitObjGetPos(b->nextBeroName, &sPipes[sPipeN].to);
        sPipeN++;
    }
}

static void searchBegin(void) {
    const MarioWork* m = marioGetPtr();
    float y;
    int i;
    if (sNodes == NULL) {
        sNodes = (Node*)malloc(sizeof(Node) * MAX_NODES);
        sHash = (int*)malloc(sizeof(int) * HASH);
        sHeap = (int*)malloc(sizeof(int) * MAX_NODES * 2);
    }
    for (i = 0; i < HASH; i++) sHash[i] = -1;
    sCount = sHeapN = 0;
    sOx = m->position.x;
    sOz = m->position.z;
    sBest = -1;
    sBestH = 1e9f;
    if (!floorAt(sOx, m->position.y + 12.0f, sOz, 400.0f, &y)) y = m->position.y;
    roomWays();
    addNode(-1, sOx, y, sOz, 0.0f, K_WALK);
}

static void expand(int at) {
    static const int kDx[] = {1, -1, 0, 0, 1, 1, -1, -1}, kDz[] = {0, 0, 1, -1, 1, -1, 1, -1};
    const Node n = sNodes[at];
    int d, i;
    for (d = 0; d < 8; d++) {
        const float len = CELL * (d < 4 ? 1.0f : 1.41421356f);
        const float ux = (float)kDx[d] * CELL / len, uz = (float)kDz[d] * CELL / len;
        const float x = n.x + (float)kDx[d] * CELL, z = n.z + (float)kDz[d] * CELL;
        float y;
        /* walked: a floor within a step of his own, or lower (a drop) */
        const int open = clearTo(n.x, n.y, n.z, ux, uz, len);
        if (open && floorAt(x, n.y + STEP_UP + 4.0f, z, 700.0f, &y)) {
            if (y > n.y - 12.0f) {
                addNode(at, x, y, z, len, K_WALK);
            } else {
                addNode(at, x, y, z, len + 20.0f, K_DROP);
            }
            if (y > n.y - 30.0f) continue;
        }
        /* jumped: up onto a higher floor (a pipe, a block, a ledge, from as near as he can stand), or over a gap */
        {
            int gap = !open;
            for (i = 1; i <= 6; i++) {
                const float far = len * (float)i;
                const float jx = n.x + ux * far, jz = n.z + uz * far;
                if (far > 6.0f * CELL) break;
                if (!floorAt(jx, n.y + JUMP_UP + 2.0f, jz, JUMP_UP + 60.0f, &y) || y < n.y - 40.0f) {
                    gap = 1;
                    continue;
                }
                if (y <= n.y + STEP_UP && !gap) continue; /* (walked to) */
                /* (his feet over the edge at the jump's top: nothing in the way at that height) */
                if (!clearFor(n.x, (y > n.y ? y : n.y) + 1.0f, n.z, ux, uz, far)) break; /* (stairs: the next riser is near) */
                if (y > n.y + 30.0f && far > 4.0f * CELL) break;
                addNode(at, jx, y, jz, far * 2.0f + 40.0f, K_JUMP);
                break;
            }
        }
    }
    for (i = 0; i < sSlitN; i++) {
        const Vec* c = &sSlits[i].c;
        const Vec* nn = &sSlits[i].n;
        const float dx = n.x - c->x, dz = n.z - c->z;
        const float off = dx * nn->x + dz * nn->z, along = dx * -nn->z + dz * nn->x;
        const float side = off > 0.0f ? -28.0f : 28.0f;
        float y;
        if (fabsf(off) > 45.0f || fabsf(along) > CELL || fabsf(n.y - c->y) > 80.0f) continue;
        if (floorAt(c->x + nn->x * side, n.y + 20.0f, c->z + nn->z * side, 60.0f, &y)) {
            addNode(at, c->x + nn->x * side, y, c->z + nn->z * side, 120.0f, K_SLIT);
        }
    }
    for (i = 0; i < sPipeN; i++) {
        const struct Pipe* p = &sPipes[i];
        float y;
        if (fabsf(n.x - p->from.x) > CELL || fabsf(n.z - p->from.z) > CELL || n.y < p->from.y - 40.0f ||
            n.y > p->from.y + 60.0f) {
            continue;
        }
        if (floorAt(p->to.x, p->to.y + 60.0f, p->to.z, 140.0f, &y)) addNode(at, p->to.x, y, p->to.z, 200.0f, K_PIPE);
    }
}

/* the way found, start to end */
static struct { float x, y, z; int kind; } sPath[MAX_PATH];
static int sPathN, sAt;

/* a share of the search a frame: 1 found, -1 none, 0 going */
static int searchFrame(void) {
    int i;
    for (i = 0; i < NODES_A_FRAME; i++) {
        int n;
        float h;
        if (sHeapN == 0) return -1;
        n = heapPop();
        if (sNodes[n].closed) continue;
        sNodes[n].closed = 1;
        h = toGoal(sNodes[n].x, sNodes[n].z) + 0.5f * fabsf(sNodes[n].y - sGoal.y);
        if (h < sBestH) {
            sBestH = h;
            sBest = n;
        }
        if (atGoal(&sNodes[n])) {
            int k = n, c = 0, j;
            for (; k >= 0; k = sNodes[k].parent) c++;
            if (c > MAX_PATH) return -1;
            sPathN = c;
            for (k = n, j = c - 1; k >= 0; k = sNodes[k].parent, j--) {
                sPath[j].x = sNodes[k].x;
                sPath[j].y = sNodes[k].y;
                sPath[j].z = sNodes[k].z;
                sPath[j].kind = sNodes[k].kind;
            }
            sAt = 1;
            if (sGoal.rad <= 16.0f && sPathN < MAX_PATH) {
                /* (the last bit off the grid: onto the thing itself; not made, he is near enough) */
                sPath[sPathN] = sPath[sPathN - 1];
                sPath[sPathN].x = sGoal.x;
                sPath[sPathN].z = sGoal.z;
                sPath[sPathN].kind = K_LAST;
                sPathN++;
            }
            return 1;
        }
        expand(n);
    }
    return 0;
}

/* --- the walk --- */
enum { W_IDLE, W_ROUTE, W_SEARCH, W_GO, W_DOOR, W_CHANGE };
static int sState, sFrames, sStuckFor, sTries, sStep, sStepFor;
static unsigned sButtons;
static signed char sStickX, sStickY;
static char sWhy[256], sWhat[96], sToRoom[32], sFromRoom[32], sDoor[32], sLeadsTo[32], sCameBy[32];
static int sDoorKind, sDoorSide, sHopped; /* sDoorSide: a side pipe's way in, -1 west, 1 east */
static Vec sWas, sDoorPos;
static int sWalked, sHops, sLegs, sPlaces, sPlaceHops, sBusy;
/* doors that came to nothing from a way in, with the story and what was in hand then */
static struct Shut { char room[16], by[32], door[32]; int story, held, soft; } sShut[128]; /* soft: only a hop reaches it */
static int sHopRound; /* this trip has no real way left: hops to doors allowed */
static int sShutN;

static int heldNow(void) {
    int i, n = 0;
    const PouchData* p = pouchGetPtr();
    for (i = 0; i < MAX_KEY_ITEMS; i++) n += p->keyItems[i] != 0;
    for (i = 1; i < 8; i++) n += (p->partyData[i].flags & 1) != 0;
    return n * 16 + p->jumpLevel * 4 + p->hammerLevel;
}

static int hopsAllowed(void) {
    const char* v = getenv("TTYD_RWALK_HOPS");
    return v == NULL || atoi(v) != 0;
}

static void stickTo(float x, float z, int tilt) {
    const MarioWork* m = marioGetPtr();
    const CameraEntry* cam = camGetPtr(CAMERA_3D);
    float dx = x - m->position.x, dz = z - m->position.z, fx = 0.0f, fz = -1.0f, l = sqrtf(dx * dx + dz * dz), fl;
    if (l < 0.5f) return;
    dx /= l;
    dz /= l;
    if (cam != NULL) {
        fx = cam->cameraAt.x - cam->cameraPos.x;
        fz = cam->cameraAt.z - cam->cameraPos.z;
    }
    fl = sqrtf(fx * fx + fz * fz);
    if (fl < 1e-3f) {
        fx = 0.0f;
        fz = -1.0f;
        fl = 1.0f;
    }
    fx /= fl;
    fz /= fl;
    sStickX = (signed char)((dx * -fz + dz * fx) * (float)tilt);
    sStickY = (signed char)((dx * fx + dz * fz) * (float)tilt);
}

static int onGround(void) {
    const int mo = (u16)marioGetPtr()->currMotionId;
    return mo == MARIO_MOTION_STAY || mo == MARIO_MOTION_WALK || mo == MARIO_MOTION_DASH || mo == MARIO_MOTION_SLIT;
}

static int stuck(const char* why) {
    snprintf(sWhy, sizeof(sWhy), "%s", why);
    sState = W_IDLE;
    return PORT_RWALK_STUCK;
}

/* ways the rooms' own tables don't list (a script's map change), after portAreaExits' */
static const struct { const char *room, *hit, *to; } kMoreExits[] = {
    {"tik_08", "dokan", "usu_00"}, {"gor_04", "blimp", "tou_01"}, {"tou_01", "blimp", "gor_04"},
    {"gor_04", "train", "pik_00"}, {"gor_00", "ship", "muj_00"},  {"muj_00", "ship", "gor_00"},
    {"pik_00", "train", "gor_04"},
};
#define MORE_EXITS ((int)(sizeof(kMoreExits) / sizeof(kMoreExits[0])))
static int exitCount(void) { return portAreaExitCount + MORE_EXITS; }
static int roomIndex(const char* map);
static PortAreaExit exitAt(int i) {
    PortAreaExit e;
    if (i < portAreaExitCount) return portAreaExits[i];
    e.room = roomIndex(kMoreExits[i - portAreaExitCount].room);
    e.hit = kMoreExits[i - portAreaExitCount].hit;
    e.to = kMoreExits[i - portAreaExitCount].to;
    e.toRoom = roomIndex(e.to);
    e.dir = 0;
    return e;
}

/* where an exit leads in this file */
static const char* leadOf(const PortAreaExit* e) {
    const char* to = portRandoWalkLead(portAreaRooms[e->room].map, e->hit, e->to);
    return to != NULL ? to : e->to;
}

/* the ways to a door of this room written down: by hand (<room>.<door>.txt) or taken from the story chain's own run
 * (<room>.<door>.1.txt, .2 ...: tools/port/rando_legs.py). One may say where it starts ("#at X Y Z": walked to first)
 * and whom it needs ("#party N"). Each is tried once for each door, way in, story and state. */
static char sLegPath[512];
static struct { unsigned key; } sLegsTried[1024];
static int sLegsTriedN, sLegsPlayed, sLegGoing;
static struct { float x, y, z, rad, below, above; } sLegGoalWas;
static int heldNow(void);
static unsigned legKey(const char* door, int k) {
    char s[160];
    unsigned h = 2166136261u;
    int i;
    snprintf(s, sizeof(s), "%.6s.%s.%d.%d.%d", gp->currentMapName, door, k, gp->gsw0, heldNow());
    for (i = 0; s[i]; i++) h = (h ^ (unsigned char)s[i]) * 16777619u;
    return h;
}
/* 1: a leg to play from here; 2: one that starts elsewhere in the room (sGoal set to its start) */
static int legFor(const char* door) {
    const char* dir = getenv("TTYD_RWALK_LEGS");
    int k, i;
    if (dir == NULL || !dir[0]) return 0;
    for (k = 0; k < 9; k++) {
        const unsigned key = legKey(door, k);
        char line[256];
        float x, y, z;
        int at = 0, party = 0;
        FILE* f;
        for (i = 0; i < sLegsTriedN && sLegsTried[i].key != key; i++) {
        }
        if (i < sLegsTriedN) continue;
        if (k == 0) snprintf(sLegPath, sizeof(sLegPath), "%s/%.6s.%s.txt", dir, gp->currentMapName, door);
        else snprintf(sLegPath, sizeof(sLegPath), "%s/%.6s.%s.%d.txt", dir, gp->currentMapName, door, k);
        f = fopen(sLegPath, "rb");
        if (f == NULL) {
            if (k == 0) continue;
            return 0;
        }
        while (fgets(line, sizeof(line), f) != NULL) {
            if (sscanf(line, "#at %f %f %f", &x, &y, &z) == 3) at = 1;
            if (sscanf(line, "#party %d", &i) == 1 && i > 0 && i < 8 && !(pouchGetPtr()->partyData[i].flags & 1)) party = 1;
        }
        fclose(f);
        if (party) continue; /* (that partner isn't found yet) */
        sLegsTried[sLegsTriedN < 1024 ? sLegsTriedN++ : (int)(key % 1024u)].key = key;
        if (at) {
            sLegGoalWas.x = sGoal.x, sLegGoalWas.y = sGoal.y, sLegGoalWas.z = sGoal.z;
            sLegGoalWas.rad = sGoal.rad, sLegGoalWas.below = sGoal.below, sLegGoalWas.above = sGoal.above;
            sGoal.x = x, sGoal.y = y, sGoal.z = z;
            sGoal.rad = 15.0f, sGoal.below = 20.0f, sGoal.above = 20.0f;
            sLegGoing = 1;
            return 2;
        }
        sLegsPlayed++;
        printf("[rwalk] LEG in %s to %s: %s\n", gp->currentMapName, door, sLegPath);
        gPortRandoWalk->note("leg", door, sLegPath);
        fflush(stdout);
        return 1;
    }
    return 0;
}
static void legGoalBack(void) {
    sGoal.x = sLegGoalWas.x, sGoal.y = sLegGoalWas.y, sGoal.z = sLegGoalWas.z;
    sGoal.rad = sLegGoalWas.rad, sGoal.below = sLegGoalWas.below, sGoal.above = sLegGoalWas.above;
    sLegGoing = 0;
}
static const char* walkLeg(void) { return sLegPath; }

static int roomIndex(const char* map) {
    int i;
    for (i = 0; i < portAreaRoomCount; i++) {
        if (sameRoom(map, portAreaRooms[i].map)) return i;
    }
    return -1;
}

static int isShut(const char* room, const char* by, const char* door) {
    int i;
    for (i = 0; i < sShutN; i++) {
        if (strcmp(sShut[i].room, room) == 0 && strcmp(sShut[i].door, door) == 0 &&
            (by == NULL || strcmp(sShut[i].by, by) == 0) && sShut[i].story == gp->gsw0 && sShut[i].held == heldNow()) {
            return 1;
        }
    }
    return 0;
}

/* the next door on the shortest way to sToRoom: its hit and where it leads; 0 none */
static int nextDoor(void) {
    static int from[512], via[512], queue[512];
    int head = 0, tail = 0, i, at = roomIndex(gp->currentMapName);
    if (at < 0 || portAreaRoomCount > 512) return 0;
    for (i = 0; i < portAreaRoomCount; i++) from[i] = -2;
    from[at] = -1;
    queue[tail++] = at;
    while (head < tail) {
        const int r = queue[head++];
        if (sameRoom(portAreaRooms[r].map, sToRoom) || sameRoom(sToRoom, portAreaRooms[r].map)) {
            int k = r, e = -1;
            while (from[k] >= 0) {
                e = via[k];
                k = from[k];
            }
            if (e < 0) return 0;
            {
                const PortAreaExit x = exitAt(e);
                snprintf(sDoor, sizeof(sDoor), "%s", x.hit);
                snprintf(sLeadsTo, sizeof(sLeadsTo), "%s", leadOf(&x));
            }
            return 1;
        }
        for (i = 0; i < exitCount(); i++) {
            const PortAreaExit x = exitAt(i);
            const PortAreaExit* e = &x;
            int to;
            if (e->room != r || e->to == NULL || e->to[0] == '\0') continue;
            if (isShut(portAreaRooms[r].map, r == at ? sCameBy : NULL, e->hit)) continue;
            to = roomIndex(leadOf(e));
            if (to < 0 || from[to] != -2) continue;
            from[to] = r;
            via[to] = i;
            queue[tail++] = to;
        }
    }
    return 0;
}

static void shutDoor(void) {
    struct Shut* s = &sShut[sShutN < 128 ? sShutN++ : 127];
    snprintf(s->room, sizeof(s->room), "%.6s", gp->currentMapName);
    snprintf(s->by, sizeof(s->by), "%s", sCameBy);
    snprintf(s->door, sizeof(s->door), "%s", sDoor);
    s->story = gp->gsw0;
    s->held = heldNow();
    s->soft = 0;
}

/* no way left by his own feet: the doors only a hop reaches opened again, once a trip; 1 some were */
static int hopRound(void) {
    int i, n = 0, k = 0;
    if (sHopRound || !hopsAllowed()) return 0;
    sHopRound = 1;
    for (i = 0; i < sShutN; i++) {
        if (sShut[i].soft) n++;
        else sShut[k++] = sShut[i];
    }
    sShutN = k;
    if (n > 0) {
        printf("[rwalk] %s: no way to %s on foot: %d doors tried again with a hop\n", gp->currentMapName, sToRoom, n);
        gPortRandoWalk->note("hop_round", sToRoom, "");
        fflush(stdout);
    }
    return n > 0;
}

static void beginSearch(void) {
    sState = W_SEARCH;
    sFrames = 0;
    searchBegin();
}

/* Mario set down on a floor near the goal (a HOP): 1 done */
static int hop(const char* why) {
    MarioWork* m = marioGetPtr();
    int r, a;
    if (!hopsAllowed() || sHopped) return 0;
    for (r = 0; r < 8; r++) {
        for (a = 0; a < 16; a++) {
            const float ang = (float)a * 0.3927f, d = (sGoal.rad > 20.0f ? 8.0f : 0.0f) + (float)r * 10.0f;
            const float x = sGoal.x + cosf(ang) * d, z = sGoal.z + sinf(ang) * d;
            float y;
            if (!floorAt(x, sGoal.y + sGoal.above + 5.0f, z, sGoal.above + sGoal.below + 40.0f, &y)) continue;
            if (d > 9.0f && wallTo(x, y + 13.0f, z, (sGoal.x - x) / d, (sGoal.z - z) / d, d - 9.0f) != NULL) continue;
            m->position.x = x;
            m->position.y = y;
            m->position.z = z;
            sHopped = 1;
            if (sToRoom[0] == '\0') sPlaceHops++; else sHops++;
            printf("[rwalk] HOP in %s to %s: %s\n", gp->currentMapName, sWhat, why);
            gPortRandoWalk->note("hop", sWhat, why);
            fflush(stdout);
            return 1;
        }
    }
    return 0;
}

static void toDoor(void) {
    HitEntry* h = hitNameToPtr(sDoor);
    Vec lo = {1e9f, 1e9f, 1e9f}, hi = {-1e9f, -1e9f, -1e9f};
    int i;
    sDoorKind = BERO_TYPE_ROAD;
    sDoorSide = 0;
    for (i = 0; i < 16 && BeroINFOARR[i] != NULL && BeroINFOARR[i]->hitName != NULL; i++) {
        if (strcmp(BeroINFOARR[i]->hitName, sDoor) != 0) continue;
        sDoorKind = BeroINFOARR[i]->type & BERO_TYPE_MASK;
        if (sDoorKind == BERO_TYPE_PIPE && BeroINFOARR[i]->directionId == BERO_DIR_W) sDoorSide = -1;
        if (sDoorKind == BERO_TYPE_PIPE && BeroINFOARR[i]->directionId == BERO_DIR_E) sDoorSide = 1;
    }
    if (h != NULL && h->vectorCount > 0 && h->vectors != NULL) {
        for (i = 0; i < h->vectorCount; i++) {
            const Vec* v[3] = {&h->vectors[i].v0, &h->vectors[i].v1, &h->vectors[i].v2};
            int k;
            for (k = 0; k < 3; k++) {
                if (v[k]->x < lo.x) lo.x = v[k]->x;
                if (v[k]->y < lo.y) lo.y = v[k]->y;
                if (v[k]->z < lo.z) lo.z = v[k]->z;
                if (v[k]->x > hi.x) hi.x = v[k]->x;
                if (v[k]->y > hi.y) hi.y = v[k]->y;
                if (v[k]->z > hi.z) hi.z = v[k]->z;
            }
        }
    } else if (h != NULL) {
        hitObjGetPos(sDoor, &lo);
        hi = lo;
    } else {
        lo = hi = marioGetPtr()->position;
    }
    sGoal.x = sDoorPos.x = 0.5f * (lo.x + hi.x);
    sGoal.z = sDoorPos.z = 0.5f * (lo.z + hi.z);
    sDoorPos.y = lo.y;
    if (sDoorSide != 0) {
        /* (its mouth, 20 before the pipe: evt_bero.c's bero_get_position_pipe_sub) */
        sGoal.x = sDoorPos.x = 0.5f * (lo.x + hi.x) - 20.0f * (float)sDoorSide;
        sGoal.y = lo.y;
        sGoal.rad = 12.0f;
        sGoal.below = 50.0f;
        sGoal.above = 40.0f;
    } else if (sDoorKind == BERO_TYPE_PIPE) {
        sGoal.y = hi.y;
        sGoal.rad = 15.0f;
        sGoal.below = 12.0f;
        sGoal.above = 40.0f;
    } else {
        sGoal.y = lo.y;
        sGoal.rad = 34.0f;
        sGoal.below = 50.0f;
        sGoal.above = 60.0f;
    }
    snprintf(sWhat, sizeof(sWhat), "door %s (to %s)", sDoor, sLeadsTo);
    sHopped = 0;
    sTries = 0;
    sStruckN = 0;
}

static void toRoom(const char* map) {
    snprintf(sToRoom, sizeof(sToRoom), "%s", map);
    sLegGoing = 0;
    sHopRound = 0;
    sWhy[0] = '\0';
    sBusy = 0;
    sLegs = 0;
    sFrames = 0;
    sState = W_ROUTE;
}

static void toPoint(float x, float y, float z, float reach, const char* what) {
    sToRoom[0] = '\0';
    sWhy[0] = '\0';
    sGoal.x = x;
    sGoal.y = y;
    sGoal.z = z;
    sGoal.rad = reach;
    sGoal.below = 75.0f; /* (an item in the air: from the floor under it) */
    sGoal.above = 20.0f;
    snprintf(sWhat, sizeof(sWhat), "%s", what);
    snprintf(sFromRoom, sizeof(sFromRoom), "%s", gp->currentMapName);
    sHopped = 0;
    sTries = 0;
    sStruckN = 0;
    sBusy = 0;
    sPlaces++;
    beginSearch();
}

/* no way there on foot: a hop, else the door left out (another way round), else stuck */
static int noWay(const char* why) {
    if (sLegGoing) legGoalBack(); /* (a leg whose start can't be walked to) */
    if (sToRoom[0] != '\0' && !sHopped) {
        const int leg = legFor(sDoor);
        if (leg == 2) {
            sTries = 0;
            beginSearch();
            return PORT_RWALK_GOING;
        }
        if (leg == 1) {
            sState = W_ROUTE;
            sFrames = 0;
            return PORT_RWALK_LEG;
        }
    }
    if (sToRoom[0] != '\0' && !sHopRound && hopsAllowed()) {
        /* (another door first: a hop may set him down behind a barrier that is there for a reason) */
        shutDoor();
        sShut[sShutN - 1].soft = 1;
        printf("[rwalk] %s: %s left for later: %s\n", gp->currentMapName, sWhat, why);
        gPortRandoWalk->note("later", sWhat, why);
        fflush(stdout);
        sState = W_ROUTE;
        sFrames = 0;
        return PORT_RWALK_GOING;
    }
    if (hop(why)) {
        sState = sToRoom[0] != '\0' ? W_DOOR : W_GO;
        sPathN = sAt = 0;
        sFrames = 0;
        return PORT_RWALK_GOING;
    }
    if (sToRoom[0] == '\0') return stuck(why);
    printf("[rwalk] %s: %s not reached: %s\n", gp->currentMapName, sWhat, why);
    fflush(stdout);
    shutDoor();
    sState = W_ROUTE;
    sFrames = 0;
    return PORT_RWALK_GOING;
}

static int goFrame(void) {
    MarioWork* m = marioGetPtr();
    float dx, dz, len;
    if (sAt >= sPathN) {
        if (sLegGoing) { /* (where the leg starts: its steps now, then the door looked for again) */
            legGoalBack();
            sLegsPlayed++;
            printf("[rwalk] LEG in %s to %s: %s\n", gp->currentMapName, sDoor, sLegPath);
            gPortRandoWalk->note("leg", sDoor, sLegPath);
            fflush(stdout);
            sState = W_ROUTE;
            sFrames = 0;
            return PORT_RWALK_LEG;
        }
        if (sToRoom[0] == '\0') {
            sState = W_IDLE;
            return PORT_RWALK_THERE;
        }
        sState = W_DOOR;
        sFrames = 0;
        return PORT_RWALK_GOING;
    }
    dx = sPath[sAt].x - m->position.x;
    dz = sPath[sAt].z - m->position.z;
    len = sqrtf(dx * dx + dz * dz);
    sStepFor++;
    if (sPath[sAt].kind == K_LAST && (len < 4.0f || sStepFor > 30)) {
        sAt = sPathN;
        return PORT_RWALK_GOING;
    }
    if (fabsf(m->position.x - sWas.x) + fabsf(m->position.z - sWas.z) + fabsf(m->position.y - sWas.y) > 4.0f) {
        sWas = m->position;
        sStuckFor = 0;
    } else {
        sStuckFor++;
    }
    if (sStuckFor > 50 || sStepFor > 420 ||
        (onGround() && m->position.y < sPath[sAt].y - 60.0f && sPath[sAt].kind != K_PIPE)) {
        /* not made: struck out, a new way from here */
        const int p = sAt > 0 ? sAt - 1 : 0;
        if (sStruckN < 96) {
            struct Struck* s = &sStruck[sStruckN++];
            s->from.x = sPath[p].x, s->from.y = sPath[p].y, s->from.z = sPath[p].z;
            s->to.x = sPath[sAt].x, s->to.y = sPath[sAt].y, s->to.z = sPath[sAt].z;
        }
        if (getenv("TTYD_RWALK_LOG") != NULL) {
            printf("[rwalk] %s: %s step %d/%d (%.0f %.0f %.0f) not made, Mario at %.0f %.0f %.0f\n", gp->currentMapName,
                   kKind[sPath[sAt].kind], sAt, sPathN, sPath[sAt].x, sPath[sAt].y, sPath[sAt].z, m->position.x,
                   m->position.y, m->position.z);
            fflush(stdout);
        }
        if (++sTries > 10) {
            char why[200];
            snprintf(why, sizeof(why), "a %s at %.0f %.0f %.0f not made in %d tries", kKind[sPath[sAt].kind], sPath[sAt].x,
                     sPath[sAt].y, sPath[sAt].z, sTries);
            return noWay(why);
        }
        beginSearch();
        return PORT_RWALK_GOING;
    }
    switch (sPath[sAt].kind) {
    case K_JUMP:
        /* face it, then the stick and A held till he lands */
        stickTo(sPath[sAt].x, sPath[sAt].z, len > 12.0f ? 127 : 60);
        if (sStepFor < 4) return PORT_RWALK_GOING;
        if (sStepFor < 26) sButtons = PAD_BUTTON_A;
        if (sStepFor > 12 && onGround() && len < 16.0f && fabsf(m->position.y - sPath[sAt].y) < 14.0f) break;
        if (sStepFor > 70 && onGround()) sStuckFor = 51; /* (landed short) */
        return PORT_RWALK_GOING;
    case K_SLIT:
        sButtons = PAD_TRIGGER_R;
        if (sStepFor < 40) return PORT_RWALK_GOING;
        sStuckFor = sStepFor > 200 ? 51 : 0;
        stickTo(sPath[sAt].x, sPath[sAt].z, 127);
        if (len < 14.0f) break;
        return PORT_RWALK_GOING;
    case K_PIPE:
        sStuckFor = 0;
        if (len < 30.0f && sStepFor > 30) break;
        sStickY = -127;
        return PORT_RWALK_GOING;
    default:
        stickTo(sPath[sAt].x, sPath[sAt].z, 127);
        if (len < (sPath[sAt].kind == K_DROP ? 12.0f : sAt == sPathN - 1 ? 8.0f : 10.0f) &&
            (sPath[sAt].kind != K_DROP || onGround())) {
            break;
        }
        return PORT_RWALK_GOING;
    }
    sAt++;
    sStep = 0;
    sStepFor = 0;
    if (sAt < sPathN && sPath[sAt].kind == K_WALK) stickTo(sPath[sAt].x, sPath[sAt].z, 127);
    return PORT_RWALK_GOING;
}

static int doorFrame(void) {
    MarioWork* m = marioGetPtr();
    const float dx = sDoorPos.x - m->position.x, dz = sDoorPos.z - m->position.z;
    sFrames++;
    if (sDoorSide != 0) {
        /* in front of its mouth, then into it */
        if (fabsf(dz) > 6.0f && sFrames % 120 < 60) stickTo(sDoorPos.x, sDoorPos.z, 50);
        else stickTo(m->position.x + 100.0f * (float)sDoorSide, m->position.z, 127);
    } else if (sDoorKind == BERO_TYPE_PIPE) {
        /* down it from its top */
        if (fabsf(dx) + fabsf(dz) > 7.0f && sFrames < 60) {
            stickTo(sDoorPos.x, sDoorPos.z, 50);
        } else if (sFrames % 90 > 15) {
            sStickY = -127;
        }
    } else {
        /* into it and on through; A for a door's handle */
        if (fabsf(dx) + fabsf(dz) > 6.0f) {
            stickTo(sDoorPos.x, sDoorPos.z, 127);
        } else {
            stickTo(m->position.x + (sPathN > 1 ? sDoorPos.x - sPath[0].x : dx),
                    m->position.z + (sPathN > 1 ? sDoorPos.z - sPath[0].z : dz), 127);
        }
        if (sFrames % 40 > 30 && sFrames % 40 < 33) sButtons = PAD_BUTTON_A;
    }
    if (sFrames <= 480) return PORT_RWALK_GOING;
    if (hop("the door didn't take him where the walk stood")) {
        sFrames = 0;
        return PORT_RWALK_GOING;
    }
    printf("[rwalk] %s: SHUT: %s doesn't open, Mario at %.0f %.0f %.0f, story %d\n", gp->currentMapName, sWhat,
           m->position.x, m->position.y, m->position.z, (int)swByteGet(0));
    fflush(stdout);
    shutDoor();
    sState = W_ROUTE;
    sFrames = 0;
    return PORT_RWALK_GOING;
}

static int walkFrame(void) {
    sButtons = 0;
    sStickX = sStickY = 0;
    if (gp == NULL || sState == W_IDLE) return stuck("nothing to walk to");
    if (sState != W_CHANGE && sState != W_ROUTE && sFromRoom[0] != '\0' && seqGetSeq() == SEQ_GAME &&
        strcmp(gp->currentMapName, sFromRoom) != 0) {
        /* (the room changed under him: a door crossed on the way, a pit's, a scene's) */
        if (sToRoom[0] == '\0') return stuck("the room changed on the way to it");
        sState = W_CHANGE;
        sFrames = 0;
    }
    if (!fieldFree()) {
        /* a battle, a message (the row's hands play it), a scene: up to five minutes of game time */
        if (seqGetSeq() == SEQ_GAME && !gp->inBattle && ++sBusy > 18000) {
            char why[200];
            snprintf(why, sizeof(why), "no control for %d frames in %s on the way to %s", sBusy, gp->currentMapName, sWhat);
            return stuck(why);
        }
        /* (a chapter's title card, sys_01, waits on A as its first visit plays it: pressed, as a player does) */
        if (seqGetSeq() == SEQ_GAME && strcmp(gp->currentMapName, "sys_01") == 0 && sBusy > 120 && sBusy % 30 < 2) {
            sButtons = PAD_BUTTON_A;
        }
        return PORT_RWALK_GOING;
    }
    sBusy = 0;
    switch (sState) {
    case W_ROUTE:
        if (sameRoom(gp->currentMapName, sToRoom)) {
            sState = W_IDLE;
            return PORT_RWALK_THERE;
        }
        if (++sFrames < 20) return PORT_RWALK_GOING;
        snprintf(sFromRoom, sizeof(sFromRoom), "%s", gp->currentMapName);
        if (++sLegs > 160 || (!nextDoor() && !(hopRound() && nextDoor()))) {
            char why[200];
            snprintf(why, sizeof(why), "no way left from %s (came by %s) to %s: %d doors tried shut", gp->currentMapName,
                     sCameBy[0] ? sCameBy : "?", sToRoom, sShutN);
            return stuck(why);
        }
        toDoor();
        if (hitNameToPtr(sDoor) == NULL && legFor(sDoor) == 1) {
            sFrames = 0;
            return PORT_RWALK_LEG;
        }
        if (hitNameToPtr(sDoor) == NULL) {
            printf("[rwalk] %s: no door %s here\n", gp->currentMapName, sDoor);
            shutDoor();
            return PORT_RWALK_GOING;
        }
        beginSearch();
        return PORT_RWALK_GOING;
    case W_SEARCH: {
        const int r = searchFrame();
        char why[200];
        if (r == 0) return PORT_RWALK_GOING;
        if (r > 0) {
            sState = W_GO;
            sStep = sStepFor = sStuckFor = 0;
            sWas = marioGetPtr()->position;
            return PORT_RWALK_GOING;
        }
        snprintf(why, sizeof(why), "no path (%d cells, nearest %.0f %.0f %.0f, it at %.0f %.0f %.0f)", sCount,
                 sBest >= 0 ? sNodes[sBest].x : 0.0f, sBest >= 0 ? sNodes[sBest].y : 0.0f,
                 sBest >= 0 ? sNodes[sBest].z : 0.0f, sGoal.x, sGoal.y, sGoal.z);
        return noWay(why);
    }
    case W_GO: return goFrame();
    case W_DOOR: return doorFrame();
    case W_CHANGE:
        if (++sFrames < 30) return PORT_RWALK_GOING;
        {
            /* the way he came in by, when it is one of this room's doors */
            const int here = roomIndex(gp->currentMapName);
            int i;
            sCameBy[0] = '\0';
            for (i = 0; i < portAreaExitCount; i++) {
                if (portAreaExits[i].room == here && strcmp(portAreaExits[i].hit, gp->beroEnterName) == 0) {
                    snprintf(sCameBy, sizeof(sCameBy), "%s", portAreaExits[i].hit);
                }
            }
            sWalked++;
            printf("[rwalk] %s -> %s by %s%s, story %d%s\n", sFromRoom, gp->currentMapName, sDoor,
                   sHopped ? " (hopped)" : "", (int)swByteGet(0),
                   sameRoom(gp->currentMapName, sLeadsTo) ? "" : " (not where that door leads)");
            fflush(stdout);
        }
        sState = W_ROUTE;
        sFrames = 0;
        return PORT_RWALK_GOING;
    default: return stuck("?");
    }
}

static unsigned walkPad(signed char* x, signed char* y) {
    *x = sStickX;
    *y = sStickY;
    return sButtons;
}

static const char* walkWhy(void) { return sWhy; }

static void report(const char* wanted) {
    static const char* const kNames[] = {"", "Goombella", "Koops", "Bobbery", "Yoshi", "Flurrie", "Vivian", "Ms. Mowz"};
    const PouchData* p = pouchGetPtr();
    const MarioWork* m = marioGetPtr();
    int i;
    printf("[rwalk] STUCK: seed %s, room %s (Mario at %.0f %.0f %.0f, came by %s), story %d (its chapters:",
           portOpenFileSeed(), gp->currentMapName, m->position.x, m->position.y, m->position.z, sCameBy[0] ? sCameBy : "?",
           (int)swByteGet(0));
    for (i = 0; i <= 8; i++) printf(" %d", portOpenStoryNow(i));
    printf(")\n[rwalk] STUCK: has boots %d, hammer %d, %d coins, HP %d; partners:", p->jumpLevel, p->hammerLevel, p->coins,
           p->currentHP);
    for (i = 1; i < 8; i++) {
        if (p->partyData[i].flags & 1) printf(" %s", kNames[i]);
    }
    printf("; stars %d; key items:", portOpenStarsIn());
    for (i = 0; i < MAX_KEY_ITEMS; i++) {
        if (p->keyItems[i]) printf(" 0x%X", p->keyItems[i]);
    }
    printf("\n[rwalk] STUCK: wanted %s: %s\n", wanted, sWhy);
    gPortRandoWalk->note("stuck", wanted, sWhy);
    fflush(stdout);
}

static void totals(void) {
    printf("[rwalk] walked: %d rooms entered by their doors (%d hopped to), %d legs by hand, %d places gone to (%d hopped to)\n",
           sWalked, sHops, sLegsPlayed, sPlaces, sPlaceHops);
    portRandoCheckTotals();
    fflush(stdout);
}

/* --- the survey: every room's ways, from each way in to each way out, by the path alone --- */
static int sSvExit = -1, sSvOut, sSvWait, sSvWarped, sSvYes, sSvNo;

static int realExit(const PortAreaExit* e) { return e->to != NULL && e->to[0] != '\0'; }

static int survey(void) {
    const char* only = getenv("TTYD_RWALK_SURVEY");
    for (;;) {
        const PortAreaExit* in;
        const char* map;
        if (sSvExit < 0 || sSvOut >= portAreaExitCount) {
            do {
                sSvExit++;
            } while (sSvExit < portAreaExitCount &&
                     (!realExit(&portAreaExits[sSvExit]) ||
                      (strcmp(only, "all") != 0 && strstr(only, portAreaRooms[portAreaExits[sSvExit].room].map) == NULL)));
            if (sSvExit >= portAreaExitCount) {
                printf("[rwalk] survey over: %d ways across a room found, %d not\n", sSvYes, sSvNo);
                fflush(stdout);
                return 1;
            }
            sSvOut = 0;
            sSvWarped = 0;
        }
        in = &portAreaExits[sSvExit];
        map = portAreaRooms[in->room].map;
        if (!sSvWarped) {
            static char sIn[32], sMap[32];
            if (seqGetSeq() != SEQ_GAME || seqCheckSeq()) return 0;
            snprintf(sIn, sizeof(sIn), "%s", in->hit);
            snprintf(sMap, sizeof(sMap), "%s", map);
            marioStSystemLevel(0);
            seqSetSeq(SEQ_MAP_CHANGE, sMap, sIn);
            sSvWarped = 1;
            sSvWait = 0;
            return 0;
        }
        if (sSvWarped == 1) {
            if (++sSvWait < 60) return 0;
            if (!sameRoom(gp->currentMapName, map) || !fieldFree()) {
                if (sSvWait < 3000) return 0;
                printf("[rwalk] survey %s by %s: no control\n", map, in->hit);
                fflush(stdout);
                sSvOut = portAreaExitCount;
                continue;
            }
            for (; sSvOut < portAreaExitCount; sSvOut++) {
                if (portAreaExits[sSvOut].room == in->room && sSvOut != sSvExit && realExit(&portAreaExits[sSvOut])) break;
            }
            if (sSvOut >= portAreaExitCount) continue;
            snprintf(sDoor, sizeof(sDoor), "%s", portAreaExits[sSvOut].hit);
            snprintf(sLeadsTo, sizeof(sLeadsTo), "%s", portAreaExits[sSvOut].to);
            if (hitNameToPtr(sDoor) == NULL) {
                sSvOut++;
                continue;
            }
            toDoor();
            searchBegin();
            sSvWarped = 2;
        }
        {
            const int r = searchFrame();
            if (r == 0) return 0;
            printf("[rwalk] survey %s: %s -> %s: %s", map, in->hit, sDoor, r > 0 ? "way" : "NO WAY");
            if (r < 0 && sBest >= 0) {
                printf(" (nearest %.0f %.0f %.0f, it at %.0f %.0f %.0f, %d cells)", sNodes[sBest].x, sNodes[sBest].y,
                       sNodes[sBest].z, sGoal.x, sGoal.y, sGoal.z, sCount);
            }
            printf("\n");
            fflush(stdout);
            if (r < 0) {
                float y;
                HitEntry* h = hitNameToPtr(sDoor);
                printf("[rwalk]   door kind %d, attributes 0x%X, floor over it %s", sDoorKind, h != NULL ? h->attributes : 0u,
                       floorAt(sGoal.x, sGoal.y + 60.0f, sGoal.z, 200.0f, &y) ? "" : "none");
                if (floorAt(sGoal.x, sGoal.y + 60.0f, sGoal.z, 200.0f, &y)) printf("%.0f", y);
                printf(", Mario at %.0f %.0f %.0f\n", marioGetPtr()->position.x, marioGetPtr()->position.y,
                       marioGetPtr()->position.z);
            }
            if (r > 0) sSvYes++; else sSvNo++;
            sSvWarped = 1;
            sSvOut++;
        }
    }
}

static int on(void) {
    const char* v = getenv("TTYD_RWALK");
    return v != NULL && atoi(v) != 0;
}

/* --- each step for a program to read (the offline checker compares a walk with its model): one line of JSON after
 * "[rstep] ", numbered, always with the room, the story the room reads and the chapters' own stories:
 *   room (what: the room left, how: the door gone through), got / gone (what: an item's id; gone: used, sold, eaten or
 *   taken), partner_in / partner_out (what: 1..7), star, boots, hammer, story (what: the story before), chapterN (what:
 *   that chapter's before), and note()'s own: place, missed, stuck, hop, leg, segment, end --- */
static int sStepNo;
static void quoted(const char* s) {
    putchar('"');
    for (; s != NULL && *s; s++) {
        if (*s == '"' || *s == '\\') putchar('\\');
        putchar((unsigned char)*s < 32 ? ' ' : *s);
    }
    putchar('"');
}
static void note(const char* ev, const char* what, const char* how) {
    int i;
    if (gp == NULL) return;
    printf("[rstep] {\"n\":%d,\"room\":", ++sStepNo);
    quoted(gp->currentMapName);
    printf(",\"story\":%d,\"chapters\":[", (int)swByteGet(0));
    for (i = 1; i <= 8; i++) printf("%s%d", i > 1 ? "," : "", portOpenStoryNow(i));
    printf("],\"ev\":\"%s\",\"what\":", ev);
    quoted(what);
    printf(",\"how\":");
    quoted(how);
    printf("}\n");
}
static void noteItems(const s16* was, const s16* now, int n, const char* where) {
    int i, k, a, b;
    char id[12];
    for (i = 0; i < 2 * n; i++) {
        const int item = i < n ? was[i] : now[i - n];
        if (item == 0) continue;
        for (k = 0; k < i; k++) {
            if ((k < n ? was[k] : now[k - n]) == item) break;
        }
        if (k < i) continue; /* (each kind once) */
        for (k = a = b = 0; k < n; k++) {
            a += was[k] == item;
            b += now[k] == item;
        }
        snprintf(id, sizeof(id), "0x%X", item);
        for (; b > a; a++) note("got", id, where);
        for (; a > b; b++) note("gone", id, where);
    }
}
static void watch(void) {
    static PouchData sPouchWas;
    static char sRoom[16];
    static int sBegun, sChapters[9], sStoryWas;
    const PouchData* p = pouchGetPtr();
    char v[16];
    int i;
    portRandoCheckFrame();
    if (!gPortRandoWalk->on() || p == NULL || gp == NULL || !portOpenOn()) return;
    if (!sBegun) {
        sBegun = 1;
        sPouchWas = *p;
        snprintf(sRoom, sizeof(sRoom), "%s", gp->currentMapName);
        sStoryWas = swByteGet(0);
        for (i = 1; i <= 8; i++) sChapters[i] = portOpenStoryNow(i);
        note("start", portOpenFileSeed(), "");
        return;
    }
    if (strcmp(sRoom, gp->currentMapName) != 0) {
        char left[16];
        snprintf(left, sizeof(left), "%s", sRoom);
        snprintf(sRoom, sizeof(sRoom), "%s", gp->currentMapName);
        note("room", left, gp->beroEnterName);
        sStoryWas = swByteGet(0); /* (another chapter's room reads its own story: no step of it) */
    } else if (sStoryWas != swByteGet(0)) {
        snprintf(v, sizeof(v), "%d", sStoryWas);
        sStoryWas = swByteGet(0);
        note("story", v, "");
    }
    for (i = 1; i <= 8; i++) {
        const int now = portOpenStoryNow(i);
        if (now != sChapters[i]) {
            char ev[12];
            snprintf(ev, sizeof(ev), "chapter%d", i);
            snprintf(v, sizeof(v), "%d", sChapters[i]);
            sChapters[i] = now;
            note(ev, v, "");
        }
    }
    if (memcmp(&sPouchWas, p, sizeof(sPouchWas)) == 0) return;
    noteItems(sPouchWas.keyItems, p->keyItems, MAX_KEY_ITEMS, "key items");
    noteItems(sPouchWas.heldItems, p->heldItems, (int)(sizeof(p->heldItems) / sizeof(p->heldItems[0])), "items");
    noteItems(sPouchWas.badges, p->badges, (int)(sizeof(p->badges) / sizeof(p->badges[0])), "badges");
    for (i = 1; i < 8; i++) {
        if ((sPouchWas.partyData[i].flags ^ p->partyData[i].flags) & 1) {
            snprintf(v, sizeof(v), "%d", i);
            note(p->partyData[i].flags & 1 ? "partner_in" : "partner_out", v, "");
        }
    }
    if (sPouchWas.starPowersObtained != p->starPowersObtained) {
        snprintf(v, sizeof(v), "0x%X", p->starPowersObtained);
        note("star", v, "");
    }
    if (sPouchWas.jumpLevel != p->jumpLevel) {
        snprintf(v, sizeof(v), "%d", p->jumpLevel);
        note("boots", v, "");
    }
    if (sPouchWas.hammerLevel != p->hammerLevel) {
        snprintf(v, sizeof(v), "%d", p->hammerLevel);
        note("hammer", v, "");
    }
    sPouchWas = *p;
}

static const PortRandoWalk kWalk = {on,      toRoom, toPoint, walkFrame, walkPad, walkLeg,
                                    walkWhy, report, totals,  survey,    watch,   note};

__attribute__((constructor)) static void rwalkInit(void) { gPortRandoWalk = &kWalk; }
