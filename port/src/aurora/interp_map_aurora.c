/* Frame rates above 60 (docs/FRAME_INTERPOLATION.md): the map's own motion in the in-between frames. Before 0.7.1 the
 * map moved at the game's rate: its animations (mapMain: a joint's matrix, a material's texture scroll, its alpha, a
 * light) were stepped once a game frame and every in-between frame drew them as the game frame computed next, as were
 * the parts scripts move (mapObjRotate/Translate/Scale: doors, platforms, gears). At 144 Hz they stepped by the game
 * frames' uneven 2 and 3 frames shown.
 *
 * Now, at each game frame (portInterpMapSnapshot, with interp_aurora.c's snapshot) the time of every playing
 * animation and the script transform of every part are kept; in an in-between frame t of the way to the next
 * (portInterpMapBlend, inside its draw so what it writes is put back after it):
 * - each animation is evaluated at its time t of the way between the two (a loop's wrap followed): its joints'
 *   matrices, and its material, alpha and light tracks (mapdrv.c portMapAnimTracksAt);
 * - each part's script transform is blended (translation and scale by lerp, each axis normalized: a turn of up to 90
 *   degrees a frame; more, or a jump of over 150 units, is drawn as it is now);
 * - and every part's world matrix is computed again from them, as mapDisp's mapReCalcMatrix would.
 * An animation started since (not in the snapshot), a map changed or the entries set up again: drawn as it is.
 * $TTYD_INTERP_SMOOTH_FIX=0: none of it (0.7.0). */
#include <dolphin/mtx.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "driver/mapdrv.h"
#include "mario/mariost.h"
#include "port/aurora_pc.h"
#include "port/platform.h"

extern MapWork* mapWork; /* mapdrv.c */
extern s32 activeGroup;
void portMapAnimTracksAt(MapEntryAnimData* anim, f32 time, void (*keep)(void* p, unsigned int n)); /* mapdrv.c */
void portInterpKeepAlways(void* p, unsigned int n);                                                 /* interp_aurora.c */

#define ENTRIES 2
#define JUMP 150.0f

typedef struct {
    MapObject* objects; /* identity: the entry's parts and animations as they were */
    s32 numJoints;
    MapEntryAnimData* anims;
    s32 numAnims;
    Mtx* transform; /* each part's script transform (numJoints) */
    u32* flags;     /* each part's flags */
    f32* time;      /* each animation's time (numAnims) */
    u16* animFlags;
    MapAnimHeader** animOf;
} Kept;

static Kept sKept[ENTRIES];
static int sValid;
static s32 sGroup;
/* an in-between frame's: each part's local matrix (its animation's at the blended time, else its own), whether one
 * was set, and its world matrix */
static Mtx* sLocal;
static u8* sHasLocal;
static Mtx* sTransform;
static Mtx* sWorld;
static s32 sCap;

static int on(void) {
    return portInterpSmoothFix() && mapWork != NULL && gp != NULL;
}

static void* grow(void* p, size_t n) {
    void* q = realloc(p, n);
    return q != NULL ? q : p;
}

static int reserve(Kept* k, s32 joints, s32 anims) {
    k->transform = (Mtx*)grow(k->transform, (size_t)(joints > 0 ? joints : 1) * sizeof(Mtx));
    k->flags = (u32*)grow(k->flags, (size_t)(joints > 0 ? joints : 1) * sizeof(u32));
    k->time = (f32*)grow(k->time, (size_t)(anims > 0 ? anims : 1) * sizeof(f32));
    k->animFlags = (u16*)grow(k->animFlags, (size_t)(anims > 0 ? anims : 1) * sizeof(u16));
    k->animOf = (MapAnimHeader**)grow(k->animOf, (size_t)(anims > 0 ? anims : 1) * sizeof(MapAnimHeader*));
    return k->transform != NULL && k->flags != NULL && k->time != NULL && k->animFlags != NULL && k->animOf != NULL;
}

void portInterpMapSnapshot(void) {
    MapWork* wp;
    s32 e, i;
    sValid = 0;
    if (!on()) {
        return;
    }
    wp = &mapWork[activeGroup];
    sGroup = activeGroup;
    for (e = 0; e < ENTRIES; e++) {
        sKept[e].objects = NULL;
        sKept[e].anims = NULL;
    }
    for (e = 0; e < wp->entries[0].count && e < ENTRIES; e++) {
        MapEntry* entry = &wp->entries[e];
        Kept* k = &sKept[e];
        if (!reserve(k, entry->numJoints, entry->numAnims)) {
            return;
        }
        k->objects = entry->objects;
        k->numJoints = entry->numJoints;
        k->anims = entry->animData;
        k->numAnims = entry->numAnims;
        for (i = 0; i < entry->numJoints && entry->objects != NULL; i++) {
            MTXCopy(entry->objects[i].transformMtx, k->transform[i]);
            k->flags[i] = entry->objects[i].flags;
        }
        for (i = 0; i < entry->numAnims && entry->animData != NULL; i++) {
            k->time[i] = entry->animData[i].time;
            k->animFlags[i] = entry->animData[i].flags;
            k->animOf[i] = entry->animData[i].anim;
        }
    }
    sValid = 1;
}

void portInterpMapForget(void) {
    sValid = 0;
}

/* where obj is: its entry and its place there (-1 if in neither) */
static s32 place(MapWork* wp, MapObject* obj, s32* entryOut) {
    s32 e;
    for (e = 0; e < wp->entries[0].count && e < ENTRIES; e++) {
        MapEntry* entry = &wp->entries[e];
        if (entry->objects != NULL && obj >= entry->objects && obj < entry->objects + entry->numJoints) {
            *entryOut = e;
            return (s32)(obj - entry->objects);
        }
    }
    return -1;
}

static f32 vlen(f32 x, f32 y, f32 z) {
    return sqrtf(x * x + y * y + z * z);
}

/* a script transform t of the way from a to b into out; 0 when it turned or moved too far in a frame */
static int blendMtx(Mtx a, Mtx b, f32 t, Mtx out) {
    s32 c, r;
    for (r = 0; r < 3; r++) {
        const f32 d = b[r][3] - a[r][3];
        if (d > JUMP || d < -JUMP) {
            return 0;
        }
    }
    for (c = 0; c < 3; c++) {
        const f32 la = vlen(a[0][c], a[1][c], a[2][c]);
        const f32 lb = vlen(b[0][c], b[1][c], b[2][c]);
        f32 len, l;
        if (la > 0.0f && lb > 0.0f &&
            (a[0][c] * b[0][c] + a[1][c] * b[1][c] + a[2][c] * b[2][c]) / (la * lb) < 0.0f) {
            return 0; /* (over 90 degrees in a frame: a jump) */
        }
        for (r = 0; r < 3; r++) {
            out[r][c] = a[r][c] + (b[r][c] - a[r][c]) * t;
        }
        len = la + (lb - la) * t;
        l = vlen(out[0][c], out[1][c], out[2][c]);
        if (l > 0.0f) {
            for (r = 0; r < 3; r++) {
                out[r][c] *= len / l;
            }
        }
    }
    for (r = 0; r < 3; r++) {
        out[r][3] = a[r][3] + (b[r][3] - a[r][3]) * t;
    }
    return 1;
}

/* as mapReCalcMatrix, into sWorld at base + its place: a part whose matrix or script transform was blended, and every
 * part under one; the rest keep the game's own (computed again they could differ from it in the last bit, and a frame
 * drawn again as it is, frame advance's, would not be the game's frame) */
static void world(MapObject* obj, Mtx parent, MapObject* objects, s32 count, s32 base, int anc) {
    for (; obj != NULL; obj = obj->next) {
        const s32 i = (s32)(obj - objects);
        Mtx* w;
        if (i < 0 || i >= count) {
            return;
        }
        w = &sWorld[base + i];
        if (!anc && sHasLocal[base + i] == 0) {
            MTXCopy(obj->modelWorldMtx, *w);
            if (obj->child != NULL) {
                world(obj->child, *w, objects, count, base, 0);
            }
            continue;
        }
        if (sHasLocal[base + i] & 1) {
            PSMTXConcat(parent, sLocal[base + i], *w);
        } else if (obj->flags & MAPOBJ_FLAG_ANIM_MTX) {
            PSMTXConcat(parent, obj->animMtx, *w);
        } else {
            PSMTXConcat(parent, obj->localMtx, *w);
        }
        if (obj->flags & MAPOBJ_FLAG_TRANSFORM_MTX) {
            PSMTXConcat(*w, sTransform[base + i], *w);
        }
        if (obj->child != NULL) {
            world(obj->child, *w, objects, count, base, 1);
        }
    }
}

void portInterpMapBlend(f32 t) {
    MapWork* wp;
    s32 e, i, total = 0, base;
    s32 bases[ENTRIES];
    if (!sValid || !on() || activeGroup != sGroup) {
        return;
    }
    wp = &mapWork[activeGroup];
    for (e = 0; e < wp->entries[0].count && e < ENTRIES; e++) {
        MapEntry* entry = &wp->entries[e];
        if (entry->objects != sKept[e].objects || entry->numJoints != sKept[e].numJoints ||
            entry->animData != sKept[e].anims || entry->numAnims != sKept[e].numAnims) {
            return; /* set up again since */
        }
        bases[e] = total;
        total += entry->numJoints;
    }
    if (total > sCap) {
        Mtx* l = (Mtx*)realloc(sLocal, (size_t)total * sizeof(Mtx));
        Mtx* tr = l != NULL ? (Mtx*)realloc(sTransform, (size_t)total * sizeof(Mtx)) : NULL;
        Mtx* w = tr != NULL ? (Mtx*)realloc(sWorld, (size_t)total * sizeof(Mtx)) : NULL;
        u8* h = w != NULL ? (u8*)realloc(sHasLocal, (size_t)total) : NULL;
        if (l != NULL) sLocal = l;
        if (tr != NULL) sTransform = tr;
        if (w != NULL) sWorld = w;
        if (h != NULL) sHasLocal = h;
        if (h == NULL) {
            return;
        }
        sCap = total;
    }
    if (total == 0) {
        return;
    }
    memset(sHasLocal, 0, (size_t)total);
    /* the animations at their blended time: joints into sLocal, the other tracks applied (kept) */
    for (e = 0; e < wp->entries[0].count && e < ENTRIES; e++) {
        MapEntry* entry = &wp->entries[e];
        Kept* k = &sKept[e];
        for (i = 0; i < entry->numAnims; i++) {
            MapEntryAnimData* anim = &entry->animData[i];
            MapEntryAnimData at;
            MapAnimList* jl;
            f32 from = k->time[i], to = anim->time, len;
            s32 j;
            if (!(anim->flags & MAP_ANIM_FLAG_PLAYING) || !(k->animFlags[i] & MAP_ANIM_FLAG_PLAYING) ||
                anim->anim != k->animOf[i] || anim->anim == NULL || from == to) {
                continue; /* not playing in both, another one, or still */
            }
            len = anim->anim->length;
            if (to < from) {
                if (!(anim->flags & MAP_ANIM_FLAG_LOOP) || len <= 0.0f || from - to < len * 0.5f) {
                    continue; /* (started again, or stepped back: drawn as it is) */
                }
                to += len; /* a loop's wrap */
            }
            at = *anim;
            at.time = from + (to - from) * t;
            if (len > 0.0f && at.time > len) {
                at.time -= len;
            }
            jl = anim->anim->jointAnims;
            for (j = 0; jl != NULL && j < jl->count; j++) {
                s32 ent = -1;
                MapObject* o = mapGetMapObj((const char*)jl->items[j]->name);
                const s32 p = o != NULL ? place(wp, o, &ent) : -1;
                if (p >= 0) {
                    mapCalcAnimMatrix(sLocal[bases[ent] + p], o->localMtx, &at, (MapAnimJoint*)jl->items[j]);
                    sHasLocal[bases[ent] + p] = 1;
                }
            }
            portMapAnimTracksAt(anim, at.time, portInterpKeepAlways);
        }
    }
    /* the script transforms, blended */
    for (e = 0; e < wp->entries[0].count && e < ENTRIES; e++) {
        MapEntry* entry = &wp->entries[e];
        Kept* k = &sKept[e];
        base = bases[e];
        for (i = 0; i < entry->numJoints; i++) {
            MapObject* o = &entry->objects[i];
            if (!(o->flags & MAPOBJ_FLAG_TRANSFORM_MTX) || !(k->flags[i] & MAPOBJ_FLAG_TRANSFORM_MTX) ||
                memcmp(k->transform[i], o->transformMtx, sizeof(Mtx)) == 0 ||
                !blendMtx(k->transform[i], o->transformMtx, t, sTransform[base + i])) {
                MTXCopy(o->transformMtx, sTransform[base + i]);
            } else {
                sHasLocal[base + i] |= 2; /* (blended: its world matrix computed again) */
            }
        }
    }
    /* every part's world matrix again, written where it differs (kept) */
    for (e = 0; e < wp->entries[0].count && e < ENTRIES; e++) {
        MapEntry* entry = &wp->entries[e];
        Mtx scale;
        if (entry->rootMapObj == NULL || entry->objects == NULL) {
            continue;
        }
        base = bases[e];
        for (i = 0; i < entry->numJoints; i++) {
            MTXCopy(entry->objects[i].modelWorldMtx, sWorld[base + i]); /* (a part outside the tree: as it is) */
        }
        PSMTXScale(scale, 10.0f, 10.0f, 10.0f);
        world(entry->rootMapObj, scale, entry->objects, entry->numJoints, base, 0);
        for (i = 0; i < entry->numJoints; i++) {
            MapObject* o = &entry->objects[i];
            if (memcmp(o->modelWorldMtx, sWorld[base + i], sizeof(Mtx)) != 0) {
                portInterpKeepAlways(o->modelWorldMtx, sizeof(Mtx));
                MTXCopy(sWorld[base + i], o->modelWorldMtx);
            }
        }
    }
}
