/* Anim model decoding on PC; see port/include/port/anim_pc.h. */
/* what the decoders know, kept by the second screen's menu's frames (port/companion_section.h) */
#define PORT_SECTION_KEEP
#include "port/companion_section.h"
#include "port/anim_pc.h"
#include "port/bedecode.h"
#include "driver/animdrv.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern const PortType portBE_anim_AnimationPoseData;
extern const PortType portBE_anim_AnimData;

#include "port/snapheap.h" /* (portSnapOwns) */
#ifdef PORT_BEDECODE_STANDALONE
#define LOCK() 0
#define UNLOCK(x) ((void)(x))
#else
#include <dolphin/os.h>
#define LOCK() OSDisableInterrupts()
#define UNLOCK(x) OSRestoreInterrupts(x)
#endif

#define ANIM_DISC_HEADER 0x1B0u /* sizeof(AnimationPoseData) on disc */

/* Game code that reads the native root/tables at disc offsets (evt_mobj's
 * FLD(f32, data, 0xD0..0xE4), imgdrv's fileName at +4, animSetMaterial_Texture's
 * texId/texType at +4/+8) relies on these staying put. */
_Static_assert(__builtin_offsetof(AnimationPoseData, fileName) == 0x4, "fileName");
_Static_assert(__builtin_offsetof(AnimationPoseData, bboxMin) == 0xD0, "bboxMin");
_Static_assert(__builtin_offsetof(AnimationPoseData, bboxMax) == 0xDC, "bboxMax");
_Static_assert(__builtin_offsetof(AnimTexBind, texId) == 0x4, "texId");
_Static_assert(__builtin_offsetof(AnimTexBind, texType) == 0x8, "texType");
_Static_assert(sizeof(PortAnimHeader) <= ANIM_DISC_HEADER, "marker fits the disc header");

typedef struct AnimLive {
    void* blob;
    PortDecodeArena arena;
} AnimLive;

void (*portAnimErrorHook)(struct PortDecodeCtx* ctx, const char* msg);

/* The models decoded, each known where its blob is: [0] those in the game's own memory, in the save states with it;
 * [1] those in the host's (the second screen's menu's files, kept for the run), in none: a state loaded put the first
 * back as it was and must not take the second away. Their tables likewise (PortDecodeArena.host) */
typedef struct AnimReg {
    AnimLive* live;
    uint32_t count, cap;
} AnimReg;
static AnimReg sState;
static AnimReg sHost PORT_HOST_DATA;
static AnimReg* regAt(int host) {
    return host ? &sHost : &sState;
}
static uint32_t sMended; /* draw calls and changes kept inside damaged models' tables (keepInside) */

static AnimLive* findLive(AnimReg* r, const void* blob) {
    uint32_t i;
    for (i = 0; i < r->count; i++) {
        if (r->live[i].blob == blob) {
            return &r->live[i];
        }
    }
    return NULL;
}

static void dropLive(AnimReg* r, AnimLive* e) {
    portDecodeArenaFree(&e->arena);
    *e = r->live[--r->count];
}

static void* arenaAlloc(void* user, size_t size, size_t align) {
    return portDecodeArenaAlloc((PortDecodeArena*)user, size, align);
}

/* [p, p + len) must lie in the blob past the 16 bytes we overwrite. */
static int rangeOk(PortDecodeCtx* ctx, const void* p, uint64_t len, const char* what) {
    uint64_t off;
    if (!p) {
        return 1;
    }
    off = (uint64_t)((const uint8_t*)p - ctx->blob);
    if ((const uint8_t*)p < ctx->blob + sizeof(PortAnimHeader) || off > ctx->size || len > ctx->size - off) {
        portDecodeFail(ctx, "%s: 0x%llX bytes at 0x%llX outside the model (0x%X bytes)", what,
                       (unsigned long long)len, (unsigned long long)off, (unsigned)ctx->size);
        return 0;
    }
    return 1;
}

/* A sub-block range [first, first + count) of 'stride'-byte elements at base,
 * inside the AnimData's own blob view. */
static int deltaOk(PortDecodeCtx* sub, const void* base, s32 first, s32 count, uint32_t stride,
                   const char* what) {
    uint64_t off;
    if (count <= 0) {
        return 1;
    }
    if (!base || first < 0) {
        portDecodeFail(sub, "%s: keyframe range %d+%d without a table", what, (int)first, (int)count);
        return 0;
    }
    off = (uint64_t)((const uint8_t*)base - sub->blob) + (uint64_t)first * stride;
    if (off > sub->size || (uint64_t)count * stride > sub->size - off) {
        portDecodeFail(sub, "%s: keyframe range %d+%d runs past the model", what, (int)first, (int)count);
        return 0;
    }
    return 1;
}

/* 32-bit word arrays the CPU reads (Vec and AnimPoseNode floats, loopInfo):
 * native copy, swapped word by word (bit patterns kept, so integer words
 * stored in float slots survive). */
static uint32_t* decodeWords(PortDecodeCtx* ctx, uint32_t off, uint64_t count, const char* what) {
    uint32_t* out;
    uint64_t i;
    if (off == 0 || count == 0) {
        return NULL;
    }
    /* (count in 64 bits: a count of points times 3 never wraps to a small one) */
    if (!portDecodeCheck(ctx, off, 4, what) || count > (ctx->size - off) / 4) {
        portDecodeFail(ctx, "%s: %llu words at 0x%X run past the model", what, (unsigned long long)count, (unsigned)off);
        return NULL;
    }
    /* AnimData contexts allocate from the model's arena through ctx->alloc. */
    out = (uint32_t*)(ctx->alloc ? ctx->alloc(ctx->allocUser, (size_t)count * sizeof(uint32_t), _Alignof(uint32_t))
                                 : portDecodeArenaAlloc(&ctx->arena, (size_t)count * sizeof(uint32_t),
                                                        _Alignof(uint32_t)));
    if (!out) {
        portDecodeFail(ctx, "out of memory (%s)", what);
        return NULL;
    }
    for (i = 0; i < count; i++) {
        out[i] = portBE32(ctx->blob + off + i * 4);
    }
    return out;
}

/* A count without its table (a damaged file's) is none: the counts are what the game's loops trust. */
static void countsOf(AnimData* a) {
#define NONE_WITHOUT(count, table)  \
    if ((table) == NULL) {          \
        (count) = 0;                \
    }
    NONE_WITHOUT(a->keyframeCount, a->keyframes)
    NONE_WITHOUT(a->vtxPosDeltaCount, a->vtxPosDeltas)
    NONE_WITHOUT(a->vtxNrmDeltaCount, a->vtxNrmDeltas)
    NONE_WITHOUT(a->texDeltaCount, a->texDeltas)
    NONE_WITHOUT(a->visDeltaCount, a->visDeltas)
    NONE_WITHOUT(a->nodeDeltaCount, a->nodeDeltas)
    NONE_WITHOUT(a->valueKeyCount, a->valueKeys)
}

static void countsOfModel(AnimationPoseData* r) {
    int i;
    NONE_WITHOUT(r->shapeCount, r->shapes)
    NONE_WITHOUT(r->drawCallCount, r->drawCalls)
    NONE_WITHOUT(r->bufferPosNum, r->bufferVtxPos)
    NONE_WITHOUT(r->bufferPosIdxNum, r->posIndex)
    NONE_WITHOUT(r->bufferNrmNum, r->nrmVtxBuffer)
    NONE_WITHOUT(r->bufferNrmIdxNum, r->nrmIndex)
    NONE_WITHOUT(r->clr0Num, r->clr0VtxBuffer)
    NONE_WITHOUT(r->clr0IdxNum, r->clr0Index)
    NONE_WITHOUT(r->texVtxNum, r->texVtxBuffer)
    NONE_WITHOUT(r->bufferTexAnimNum, r->texAnimEntries)
    NONE_WITHOUT(r->texDataCount, r->texData)
    NONE_WITHOUT(r->texBindCount, r->texBinds)
    NONE_WITHOUT(r->drawCount, r->draws)
    NONE_WITHOUT(r->bufferVisibilityNum, r->groupVisibility)
    NONE_WITHOUT(r->bufferNodeNum, r->nodeData)
    NONE_WITHOUT(r->groupCount, r->groups)
    NONE_WITHOUT(r->animCount, r->anims)
    for (i = 0; i < 8; i++) {
        NONE_WITHOUT(r->texIdxNum[i], r->texIndex[i])
    }
#undef NONE_WITHOUT
}

static AnimData* decodeAnim(PortDecodeCtx* ctx, uint32_t off) {
    PortDecodeCtx sub;
    AnimData* a;
    s32 i;

    if (off < ANIM_DISC_HEADER || off >= ctx->size) {
        portDecodeFail(ctx, "anim data at 0x%X outside the model", (unsigned)off);
        return NULL;
    }
    /* AnimData pointers are relative to the AnimData itself. */
    portDecodeBegin(&sub, ctx->blob + off, ctx->size - off, ctx->name);
    sub.alloc = arenaAlloc;
    sub.allocUser = &ctx->arena;
    sub.onError = ctx->onError;
    a = (AnimData*)portDecode(&sub, &portBE_anim_AnimData, 0);
    if (a) {
        countsOf(a);
    }
    for (i = 0; a && i < a->keyframeCount; i++) {
        const AnimKeyframe* k = &a->keyframes[i];
        if (!deltaOk(&sub, a->vtxPosDeltas, k->vtxPosStart, k->vtxPosCount, 4, "vtxPosDeltas") ||
            !deltaOk(&sub, a->vtxNrmDeltas, k->vtxNrmStart, k->vtxNrmCount, 4, "vtxNrmDeltas") ||
            !deltaOk(&sub, a->visDeltas, k->visStart, k->visCount, 2, "visDeltas") ||
            !deltaOk(&sub, a->nodeDeltas, k->nodeStart, k->nodeCount, 4, "nodeDeltas")) {
            a = NULL;
            break;
        }
        if (k->texCount > 0 && (k->texStart < 0 || (s64)k->texStart + k->texCount > a->texDeltaCount)) {
            portDecodeFail(&sub, "texDeltas: keyframe range %d+%d past %d entries", (int)k->texStart,
                           (int)k->texCount, (int)a->texDeltaCount);
            a = NULL;
            break;
        }
    }
    /* loopInfo: [0] loop flag (read as s32), [1] start, [2] end frame. */
    if (a && !sub.failed) {
        a->loopInfo = (f32*)decodeWords(&sub, (uint32_t)(uintptr_t)a->loopInfo, (uint64_t)(a->loopInfoCount ? a->loopInfoCount : 1) * 3,
                                        "loopInfo");
        if (!a->loopInfo && !sub.failed) {
            portDecodeFail(&sub, "anim data without loopInfo");
        }
    }
    if (sub.failed) {
        ctx->failed = 1;
        a = NULL;
    }
    portDecodeEnd(&sub);
    return a;
}

/* Retail shape entries are 0xA8 bytes (named). a/OFF_hei_01b (built
 * 2003/02/26, never loaded by the game) is a pre-release model with unnamed
 * 0x68-byte shapes and 0x18-byte groups: read with the retail layout its
 * shapes overlap the draw-call table and every shape/group field is garbage.
 * Name that instead of reporting whichever garbage index trips first. */
static int layoutOk(PortDecodeCtx* ctx, const AnimationPoseData* r) {
    uint32_t shapes = portBE32(ctx->blob + 0x14C), drawCalls = portBE32(ctx->blob + 0x150);
    if (r->shapeCount > 0 && drawCalls > shapes &&
        (uint64_t)(drawCalls - shapes) < (uint64_t)r->shapeCount * sizeof(AnimPoseShape)) {
        portDecodeFail(ctx, "%d shapes in 0x%X bytes before the draw calls (0x%X each in the retail layout): "
                       "pre-release model format", (int)r->shapeCount, (unsigned)(drawCalls - shapes),
                       (unsigned)sizeof(AnimPoseShape));
        return 0;
    }
    return 1;
}

/* Cross-table indices animdrv follows without checks (renderProc, dispProc,
 * evalProc). Also guards the count fields the decode sizes come from.
 * A start index with a zero count is never dereferenced (renderProc and
 * materialProc only form &draws[start] / &drawCalls[first] and loop 0 times). */
static int indicesOk(PortDecodeCtx* ctx, const AnimationPoseData* r) {
    s32 i, j;
    for (i = 0; i < r->shapeCount; i++) {
        const AnimPoseShape* sh = &r->shapes[i];
        if (sh->shapeDrawCount < 0 ||
            (sh->shapeDrawCount > 0 &&
             (sh->shapeDrawStart < 0 || (s64)sh->shapeDrawStart + sh->shapeDrawCount > r->drawCount))) {
            portDecodeFail(ctx, "shape %d: draws %d+%d past %d", (int)i, (int)sh->shapeDrawStart,
                           (int)sh->shapeDrawCount, (int)r->drawCount);
            return 0;
        }
    }
    for (i = 0; i < r->drawCount; i++) {
        const AnimPoseShapeDraw* d = &r->draws[i];
        if (d->drawCallCount < 0 ||
            (d->drawCallCount > 0 &&
             (d->firstDrawCall < 0 || (s64)d->firstDrawCall + d->drawCallCount > r->drawCallCount)) ||
            d->texCount < 0 || d->texCount > 8) {
            portDecodeFail(ctx, "draw %d: draw calls %d+%d past %d (texCount %d)", (int)i, (int)d->firstDrawCall,
                           (int)d->drawCallCount, (int)r->drawCallCount, (int)d->texCount);
            return 0;
        }
        /* texDataIds[j] may name no texture entry: c_kamek_bb/c_kamek_be draw 34
         * (shape pPlaneShape4, group pPlane4) has -1, on a plane whose group is
         * hidden in every animation, so the game never draws it. If it were drawn
         * the GameCube would read the words before texData / the pose's tex
         * matrices and its bindId range check would fall back to bind 0;
         * animdrv's ANIM_TEX_ID_OK takes that fallback without the stray reads.
         * texArrayIds pick texIndex[]/texVtxIndices[] directly: those must fit. */
        for (j = 0; j < d->texCount; j++) {
            if (d->texArrayIds[j] >= 8) {
                portDecodeFail(ctx, "draw %d: texture %d uses vertex array %d", (int)i, (int)j,
                               (int)d->texArrayIds[j]);
                return 0;
            }
        }
    }
    for (i = 0; i < r->groupCount; i++) {
        const AnimPoseGroup* g = &r->groups[i];
        if (g->shapeId < -1 || g->shapeId >= r->shapeCount || g->childGroupId < -1 || g->childGroupId >= r->groupCount ||
            g->brotherGroupId < -1 || g->brotherGroupId >= r->groupCount || g->visibilityId < 0 ||
            (u32)g->visibilityId >= r->bufferVisibilityNum || g->nodeId < 0 ||
            (u64)g->nodeId + sizeof(AnimPoseNode) / sizeof(f32) > r->bufferNodeNum) {
            portDecodeFail(ctx, "group %d (%s): an index is out of range", (int)i, g->name);
            return 0;
        }
    }
    return 1;
}

/* A table's entries as far as the file goes (bytes each): its count is what the walks below trust. */
static uint32_t roomFor(const PortDecodeCtx* ctx, const void* p, uint32_t count, uint32_t bytes) {
    const uint64_t off = p ? (uint64_t)((const uint8_t*)p - ctx->blob) : ctx->size;
    const uint64_t room = off < ctx->size ? (ctx->size - off) / bytes : 0;
    return count < room ? count : (uint32_t)room;
}

/* A draw call's run of one index array (each entry's low half names a point, past the shape's first): 1 if the run
 * is in the array. An index past the points is made the shape's first one. */
static int indexRunOk(uint8_t* idx, uint32_t idxNum, s64 from, s32 count, s32 first, uint32_t points, uint32_t* mended) {
    s32 k;
    if (from < 0 || from + count > (s64)idxNum || first < 0 || (uint32_t)first >= points) {
        return 0;
    }
    idx += from * 4;
    for (k = 0; k < count; k++, idx += 4) {
        if ((uint32_t)first + portBE16(idx + 2) >= points) {
            idx[2] = idx[3] = 0;
            (*mended)++;
        }
    }
    return 1;
}

/* A damaged model's draw calls and animation changes kept inside its own tables (renderProc and evalProc follow them
 * unchecked, evalProc writing): a call that isn't is left out, an animation's run of changes stops at the last one
 * the model has. Of the game's own models only a/menu_party has any: one leftover animation, made for a bigger model.
 * The number mended. */
static uint32_t keepInside(PortDecodeCtx* ctx, AnimationPoseData* r) {
    uint8_t* const blob = (uint8_t*)ctx->blob;
    const uint32_t posIdx = roomFor(ctx, r->posIndex, r->bufferPosIdxNum, 4);
    const uint32_t nrmIdx = roomFor(ctx, r->nrmIndex, r->bufferNrmIdxNum, 4);
    const uint32_t clrIdx = roomFor(ctx, r->clr0Index, r->clr0IdxNum, 4);
    const uint32_t clrs = roomFor(ctx, r->clr0VtxBuffer, r->clr0Num, 4);
    const uint32_t texs = roomFor(ctx, r->texVtxBuffer, r->texVtxNum, 8);
    uint32_t mended = 0, texIdx[8];
    s32 i, j, c, t, k;
#define AT(p) (blob + ((const uint8_t*)(p) - ctx->blob))
    for (i = 0; i < 8; i++) {
        texIdx[i] = roomFor(ctx, r->texIndex[i], r->texIdxNum[i], 4);
    }
    for (i = 0; i < r->shapeCount; i++) {
        const AnimPoseShape* sh = &r->shapes[i];
        for (j = 0; j < sh->shapeDrawCount; j++) {
            const AnimPoseShapeDraw* d = &r->draws[sh->shapeDrawStart + j];
            for (c = 0; c < d->drawCallCount; c++) {
                AnimDrawCallEntry* dc = &r->drawCalls[d->firstDrawCall + c];
                int ok;
                if (dc->count <= 0) {
                    continue;
                }
                ok = dc->count <= 0xFFFF &&
                     indexRunOk(posIdx ? AT(r->posIndex) : blob, posIdx, (s64)dc->first + d->firstIdPos, dc->count,
                                sh->vtxPos.first, r->bufferPosNum, &mended) &&
                     indexRunOk(nrmIdx ? AT(r->nrmIndex) : blob, nrmIdx, (s64)dc->first + d->firstIdNrm, dc->count,
                                sh->vtxNrm.first, r->bufferNrmNum, &mended) &&
                     indexRunOk(clrIdx ? AT(r->clr0Index) : blob, clrIdx, (s64)dc->first + d->firstIdClr0, dc->count,
                                sh->vtxClr0.first, clrs, &mended);
                for (t = 0; ok && t < d->texCount; t++) {
                    const int arr = d->texArrayIds[t];
                    ok = indexRunOk(texIdx[arr] ? AT(r->texIndex[arr]) : blob, texIdx[arr],
                                    (s64)dc->first + d->firstIdTex[arr], dc->count, sh->vtxTex[arr].first, texs, &mended);
                }
                if (!ok) {
                    dc->count = 0;
                    mended++;
                }
            }
        }
    }
#undef AT
    for (i = 0; i < r->animCount; i++) {
        AnimData* a = r->anims[i].data;
        for (k = 0; a && k < a->keyframeCount; k++) {
            AnimKeyframe* kf = &a->keyframes[k];
            const struct {
                const uint8_t* steps; /* each entry's first byte: how many entries further the change is */
                s32 start;
                s32* count;
                uint32_t stride, limit;
            } runs[5] = {
                {a->vtxPosDeltas, kf->vtxPosStart, &kf->vtxPosCount, 4, r->bufferPosNum},
                {a->vtxNrmDeltas, kf->vtxNrmStart, &kf->vtxNrmCount, 4, r->bufferNrmNum},
                {(const uint8_t*)a->texDeltas, kf->texStart, &kf->texCount, sizeof(AnimTexDelta), r->bufferTexAnimNum},
                {a->visDeltas, kf->visStart, &kf->visCount, 2, r->bufferVisibilityNum},
                {a->nodeDeltas, kf->nodeStart, &kf->nodeCount, 4, r->bufferNodeNum},
            };
            for (t = 0; t < 5; t++) {
                uint32_t at = 0;
                for (j = 0; j < *runs[t].count; j++) {
                    at += runs[t].steps[(size_t)(runs[t].start + j) * runs[t].stride];
                    if (at >= runs[t].limit) {
                        *runs[t].count = j;
                        mended++;
                    }
                }
            }
        }
    }
    return mended;
}

uint32_t portAnimMended(void) {
    return sMended;
}

AnimationPoseData* portAnimDecode(void* blob, uint32_t size, const char* name) {
    PortDecodeCtx ctx;
    AnimationPoseData* root;
    PortAnimHeader hdr;
    AnimLive* e;
    AnimReg* const reg = regAt(!portSnapOwns(blob));
    s32 i, j;
    int lvl;

    portDecodeBegin(&ctx, blob, size, name ? name : "anim");
    ctx.arena.host = reg == &sHost;
    ctx.onError = portAnimErrorHook;
    if (!blob || size < ANIM_DISC_HEADER || ((uintptr_t)blob & (_Alignof(PortAnimHeader) - 1))) {
        portDecodeFail(&ctx, "anim blob %p (0x%X bytes) is too small or misaligned", blob, (unsigned)size);
        return NULL;
    }
    if (((PortAnimHeader*)blob)->magic == PORT_ANIM_MAGIC) {
        lvl = LOCK();
        e = findLive(reg, blob);
        UNLOCK(lvl);
        if (e) {
            return ((PortAnimHeader*)blob)->root; /* already decoded */
        }
    }

    root = (AnimationPoseData*)portDecode(&ctx, &portBE_anim_AnimationPoseData, 0);
    if (root) {
        countsOfModel(root);
        root->bufferVtxPos = (Vec*)decodeWords(&ctx, (uint32_t)(uintptr_t)root->bufferVtxPos, (uint64_t)root->bufferPosNum * 3,
                                               "bufferVtxPos");
        root->nrmVtxBuffer = (Vec*)decodeWords(&ctx, (uint32_t)(uintptr_t)root->nrmVtxBuffer, (uint64_t)root->bufferNrmNum * 3,
                                               "nrmVtxBuffer");
        /* nodeData: bufferNodeNum floats (groups index it by float). */
        root->nodeData = (AnimPoseNode*)decodeWords(&ctx, (uint32_t)(uintptr_t)root->nodeData, root->bufferNodeNum,
                                                    "nodeData");
    }

    for (i = 0; root && !ctx.failed && i < root->animCount; i++) {
        uint32_t off = (uint32_t)(uintptr_t)root->anims[i].data;
        AnimData* a = NULL;
        if (off) {
            /* entries may share an AnimData: reuse one decoded earlier (the
             * disc table is still intact; 0x1AC = anims, 0x3C = .data) */
            uint32_t table = portBE32(ctx.blob + 0x1AC);
            for (j = 0; j < i; j++) {
                uint32_t prev = portBE32(ctx.blob + table + j * 0x40 + 0x3C);
                if (prev == off) {
                    a = root->anims[j].data;
                    break;
                }
            }
            if (!a) {
                a = decodeAnim(&ctx, off);
            }
        }
        root->anims[i].data = a;
    }
    if (root && !ctx.failed && layoutOk(&ctx, root) && indicesOk(&ctx, root)) {
        /* Payloads stay in the blob: none may sit in the bytes we overwrite. */
        if (rangeOk(&ctx, root->posIndex, 4, "posIndex") && rangeOk(&ctx, root->nrmIndex, 4, "nrmIndex") &&
            rangeOk(&ctx, root->clr0VtxBuffer, 4, "clr0VtxBuffer") && rangeOk(&ctx, root->clr0Index, 4, "clr0Index") &&
            rangeOk(&ctx, root->texVtxBuffer, 8, "texVtxBuffer") &&
            rangeOk(&ctx, root->groupVisibility, root->bufferVisibilityNum, "groupVisibility")) {
            for (i = 0; i < 8; i++) {
                if (!rangeOk(&ctx, root->texIndex[i], 4, "texIndex")) {
                    break;
                }
            }
        }
        if (!ctx.failed) {
            const uint32_t n = keepInside(&ctx, root);
            if (n != 0) {
                sMended += n;
                printf("[files] %s: %u of its drawings and animation changes reach past its own tables (left out)\n",
                       name ? name : "a model", (unsigned)n);
                fflush(stdout);
            }
        }
    }
    portDecodeEnd(&ctx);
    if (!root || ctx.failed) {
        portDecodeArenaFree(&ctx.arena);
        return NULL;
    }

    lvl = LOCK();
    e = findLive(reg, blob);
    if (e) {
        dropLive(reg, e); /* an earlier model lived at this address */
    }
    if (reg->count == reg->cap) {
        uint32_t cap = reg->cap ? reg->cap * 2 : 64;
        AnimLive* n = (AnimLive*)portDecodeRealloc(ctx.arena.host, reg->live, cap * sizeof(AnimLive));
        if (!n) {
            UNLOCK(lvl);
            ctx.failed = 0;
            portDecodeFail(&ctx, "out of memory (anim registry)");
            portDecodeArenaFree(&ctx.arena);
            return NULL;
        }
        reg->live = n;
        reg->cap = cap;
    }
    reg->live[reg->count].blob = blob;
    reg->live[reg->count].arena = ctx.arena;
    reg->count++;
    hdr.magic = PORT_ANIM_MAGIC;
    hdr.discSize = root->size;
    hdr.root = root;
    memcpy(blob, &hdr, sizeof(hdr));
    UNLOCK(lvl);
    return root;
}

void portAnimRelease(void* blob) {
    int h, lvl = LOCK();
    for (h = 0; h < 2; h++) {
        AnimLive* e = findLive(regAt(h), blob);
        if (e) {
            dropLive(regAt(h), e);
        }
    }
    UNLOCK(lvl);
}

void portAnimForgetRange(const void* lo, const void* hi) {
    uint32_t i;
    int h, lvl = LOCK();
    for (h = 0; h < 2; h++) {
        AnimReg* r = regAt(h);
        for (i = 0; i < r->count;) {
            const uint8_t* b = (const uint8_t*)r->live[i].blob;
            if (b >= (const uint8_t*)lo && b < (const uint8_t*)hi) {
                dropLive(r, &r->live[i]); /* moves the last entry here */
            } else {
                i++;
            }
        }
    }
    UNLOCK(lvl);
}

uint32_t portAnimLiveCount(void) {
    return sState.count + sHost.count;
}
