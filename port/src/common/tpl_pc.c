/* TPL header decoding on PC; see port/include/port/tpl_pc.h. */
/* what the decoders know, kept by the second screen's menu's frames (port/companion_section.h) */
#define PORT_SECTION_KEEP
#include "port/companion_section.h"
#include "port/tpl_pc.h"
#include "port/bedecode.h"
#include "sdk/texPalette.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern const PortType portBE_tpl_TEXPalette;

#ifdef PORT_BEDECODE_STANDALONE
#define LOCK() 0
#define UNLOCK(x) ((void)(x))
#include "port/snapheap.h" /* (portSnapOwns) */
#else
#include <dolphin/os.h>
#ifdef TTYD_SAVE_STATES
/* the game keeps pointers into these allocations: on the save-state heap */
#define PORT_SNAPHEAP_REDIRECT
#endif
#include "port/snapheap.h"
#define LOCK() OSDisableInterrupts()
#define UNLOCK(x) OSRestoreInterrupts(x)
#endif

typedef struct TplLive {
    void* blob;
    PortDecodeArena arena;
    uint32_t size;
} TplLive;

void (*portTplErrorHook)(struct PortDecodeCtx* ctx, const char* msg);

/* portTplIsLive's cache: a palette pointer found live, in the generation it was found in */
typedef struct TplSeen {
    const void* blob;
    uint32_t gen;
} TplSeen;
/* The files decoded, each known where its blob is: [0] those in the game's own memory, in the save states with it;
 * [1] those in the host's (the second screen's menu's files and a page's own win.tpl, kept for the run), in none: a
 * state loaded forgot those, and their pictures were blank for the rest of the run. Their tables likewise
 * (PortDecodeArena.host) */
typedef struct TplReg {
    TplLive* live;
    uint32_t count, cap;
    uint32_t gen; /* bumped on every change: the lookup cache holds answers of one generation only */
    TplSeen seen[64];
} TplReg;
static TplReg sState = {.gen = 1};
static TplReg sHost PORT_HOST_DATA = {.gen = 1};
static TplReg* regAt(int host) {
    return host ? &sHost : &sState;
}

static TplLive* findLive(TplReg* r, const void* blob) {
    uint32_t i;
    for (i = 0; i < r->count; i++) {
        if (r->live[i].blob == blob) {
            return &r->live[i];
        }
    }
    return NULL;
}

static void dropLive(TplReg* r, TplLive* e) {
    portDecodeArenaFree(&e->arena);
    *e = r->live[--r->count];
    r->gen++;
}

/* room for one more; 0 without */
static int regRoom(TplReg* r) {
    if (r->count == r->cap) {
        const uint32_t cap = r->cap ? r->cap * 2 : 64;
        TplLive* n = (TplLive*)portDecodeRealloc(r == &sHost, r->live, cap * sizeof(TplLive));
        if (!n) {
            return 0;
        }
        r->live = n;
        r->cap = cap;
    }
    return 1;
}

static int payloadOk(PortDecodeCtx* ctx, const void* p, const char* what) {
    if (p && (const uint8_t*)p < ctx->blob + sizeof(TEXPalette)) {
        portDecodeFail(ctx, "%s data at 0x%X overlaps the in-place native root", what,
                       (unsigned)((const uint8_t*)p - ctx->blob));
        return 0;
    }
    return 1;
}

/* a picture's bytes, its smaller sizes included; 0 for a format the console has none of */
static uint64_t texelBytes(uint32_t w, uint32_t h, uint32_t format, uint32_t levels) {
    uint32_t bw, bh, bytes = 32;
    uint64_t total = 0;
    switch (format) {
    case 0:  /* I4 */
    case 8:  /* C4 */
    case 14: bw = 8, bh = 8; break; /* CMPR */
    case 1:  /* I8 */
    case 2:  /* IA4 */
    case 9: bw = 8, bh = 4; break; /* C8 */
    case 3:  /* IA8 */
    case 4:  /* RGB565 */
    case 5:  /* RGB5A3 */
    case 10: bw = 4, bh = 4; break; /* C14X2 */
    case 6: bw = 4, bh = 4, bytes = 64; break; /* RGBA8 */
    default: return 0;
    }
    for (; levels > 0; levels--) {
        total += (uint64_t)((w + bw - 1) / bw) * ((h + bh - 1) / bh) * bytes;
        w = w > 1 ? w / 2 : 1;
        h = h > 1 ? h / 2 : 1;
    }
    return total;
}

/* A damaged file's pictures kept inside it: one whose texels or palette run past its end becomes a small one that
 * doesn't (the palette: its colours that are there). The number mended. */
static uint32_t keepInside(const uint8_t* blob, uint32_t size, TEXPalette* root) {
    uint32_t i, mended = 0;
    for (i = 0; i < root->numDescriptors; i++) {
        TEXHeader* t = root->descriptorArray[i].textureHeader;
        CLUTHeader* c = root->descriptorArray[i].CLUTHeader;
        if (t && t->data) {
            const uint64_t at = (uint64_t)((const uint8_t*)t->data - blob);
            const uint64_t want = texelBytes(t->width, t->height, t->format, t->maxLOD > 10 ? 11 : t->maxLOD + 1u);
            if (want == 0 || t->maxLOD > 10 || at > size || want > size - at) {
                t->format = 1; /* (I8, 8 by 4: 32 bytes) */
                t->width = 8;
                t->height = 4;
                t->minLOD = t->maxLOD = 0;
                t->data = (Ptr)blob;
                mended++;
            }
        }
        if (c && c->data) {
            const uint64_t at = (uint64_t)((const uint8_t*)c->data - blob);
            const uint64_t room = at < size ? (size - at) / 2 : 0;
            if (c->numEntries > room) {
                c->numEntries = (u16)room;
                mended++;
            }
        }
    }
    return mended;
}

TEXPalette* portTplDecode(void* blob, uint32_t size, const char* name) {
    PortDecodeCtx ctx;
    TEXPalette* root;
    TplLive* e;
    TplReg* const reg = regAt(!portSnapOwns(blob));
    uint32_t i;
    int lvl;

    portDecodeBegin(&ctx, blob, size, name ? name : "tpl");
    ctx.arena.host = reg == &sHost;
    ctx.onError = portTplErrorHook;
    if (!blob || size < sizeof(TEXPalette) || ((uintptr_t)blob & (_Alignof(TEXPalette) - 1))) {
        portDecodeFail(&ctx, "TPL blob %p (0x%X bytes) is too small or misaligned", blob, (unsigned)size);
        return NULL;
    }
    if (((TEXPalette*)blob)->versionNumber == PORT_TPL_VERSION) {
        return (TEXPalette*)blob; /* already native */
    }
    if (portBE32(blob) != PORT_TPL_VERSION) {
        portDecodeFail(&ctx, "invalid version number for texture palette (0x%08X)", (unsigned)portBE32(blob));
        return NULL;
    }
    root = (TEXPalette*)portDecode(&ctx, &portBE_tpl_TEXPalette, 0);
    portDecodeEnd(&ctx);
    if (root && root->descriptorArray == NULL) {
        root->numDescriptors = 0; /* (a damaged file's count of pictures without any) */
    }
    for (i = 0; root && i < root->numDescriptors; i++) {
        TEXDescriptor* d = &root->descriptorArray[i];
        if ((d->textureHeader && !payloadOk(&ctx, d->textureHeader->data, "texel")) ||
            (d->CLUTHeader && !payloadOk(&ctx, d->CLUTHeader->data, "CLUT"))) {
            root = NULL;
        }
    }
    if (!root) {
        portDecodeArenaFree(&ctx.arena);
        return NULL;
    }
    i = keepInside(ctx.blob, size, root);
    if (i != 0) {
        printf("[files] %s: %u of its pictures run past its end (left out)\n", name ? name : "a texture file", (unsigned)i);
        fflush(stdout);
    }

    lvl = LOCK();
    e = findLive(reg, blob);
    if (e) {
        dropLive(reg, e); /* an earlier TPL lived at this address */
    }
    if (!regRoom(reg)) {
        UNLOCK(lvl);
        portDecodeFail(&ctx, "out of memory (TPL registry)");
        portDecodeArenaFree(&ctx.arena);
        return NULL;
    }
    reg->live[reg->count].blob = blob;
    reg->live[reg->count].arena = ctx.arena;
    reg->live[reg->count].size = size;
    reg->count++;
    reg->gen++;
    memcpy(blob, root, sizeof(TEXPalette)); /* the root lives in place */
    UNLOCK(lvl);
    return (TEXPalette*)blob;
}

void portTplRelease(void* blob) {
    int h, lvl = LOCK();
    for (h = 0; h < 2; h++) {
        TplLive* e = findLive(regAt(h), blob);
        if (e) {
            dropLive(regAt(h), e);
        }
    }
    UNLOCK(lvl);
}

void portTplForgetRange(const void* lo, const void* hi) {
    uint32_t i;
    int h, lvl = LOCK();
    for (h = 0; h < 2; h++) {
        TplReg* r = regAt(h);
        for (i = 0; i < r->count;) {
            const uint8_t* b = (const uint8_t*)r->live[i].blob;
            if (b >= (const uint8_t*)lo && b < (const uint8_t*)hi) {
                dropLive(r, &r->live[i]);
            } else {
                i++;
            }
        }
    }
    UNLOCK(lvl);
}

/* (the map drivers' files alone, the game's own memory's) */
void* portTplDetach(void* blob) {
    TplLive* h = NULL;
    int lvl = LOCK();
    TplLive* e = findLive(&sState, blob);
    if (e) {
        h = (TplLive*)malloc(sizeof(TplLive));
        if (h) {
            *h = *e;
            *e = sState.live[--sState.count]; /* unregister, keep the arena */
            sState.gen++;
        }
    }
    UNLOCK(lvl);
    return h;
}

/* Repoints one data pointer from the old blob into the new one. */
static void* moveData(void* p, const TplLive* h, uint8_t* newBlob) {
    uint8_t* old = (uint8_t*)h->blob;
    if (p && (uint8_t*)p >= old && (uint8_t*)p < old + h->size) {
        return newBlob + ((uint8_t*)p - old);
    }
    return p;
}

void portTplAttach(void* handle, void* newBlob) {
    TplLive* h = (TplLive*)handle;
    TEXPalette* root = (TEXPalette*)newBlob;
    uint32_t i, j;
    int lvl;
    if (!h) {
        return;
    }
    if (!newBlob || root->versionNumber != PORT_TPL_VERSION) {
        portDecodeArenaFree(&h->arena); /* not the copied native root: drop the graph */
        free(h);
        return;
    }
    if (newBlob != h->blob) {
        /* Headers may be shared between descriptors: move each one once. */
        for (i = 0; i < root->numDescriptors; i++) {
            TEXDescriptor* d = &root->descriptorArray[i];
            int seenTex = 0, seenClut = 0;
            for (j = 0; j < i; j++) {
                seenTex |= d->textureHeader && root->descriptorArray[j].textureHeader == d->textureHeader;
                seenClut |= d->CLUTHeader && root->descriptorArray[j].CLUTHeader == d->CLUTHeader;
            }
            if (d->textureHeader && !seenTex) {
                d->textureHeader->data = moveData(d->textureHeader->data, h, (uint8_t*)newBlob);
            }
            if (d->CLUTHeader && !seenClut) {
                d->CLUTHeader->data = moveData(d->CLUTHeader->data, h, (uint8_t*)newBlob);
            }
        }
    }
    lvl = LOCK();
    {
        TplLive* e = findLive(&sState, newBlob);
        if (e) {
            dropLive(&sState, e);
        }
        if (!regRoom(&sState)) {
            UNLOCK(lvl);
            portDecodeArenaFree(&h->arena);
            free(h);
            return;
        }
        h->blob = newBlob;
        sState.live[sState.count++] = *h;
        sState.gen++;
    }
    UNLOCK(lvl);
    free(h);
}

uint32_t portTplLiveCount(void) {
    return sState.count + sHost.count;
}

int portTplIsLive(const void* pal) {
    const uint32_t at = (uint32_t)((uintptr_t)pal >> 5) & 63;
    int h;
    if (pal == NULL) {
        return 0;
    }
    for (h = 0; h < 2; h++) {
        const TplReg* r = regAt(h);
        if (r->seen[at].blob == pal && r->seen[at].gen == r->gen) {
            return 1;
        }
    }
    for (h = 0; h < 2; h++) {
        TplReg* r = regAt(h);
        if (findLive(r, pal) != NULL) {
            r->seen[at].blob = pal;
            r->seen[at].gen = r->gen;
            return 1;
        }
    }
    return 0;
}
