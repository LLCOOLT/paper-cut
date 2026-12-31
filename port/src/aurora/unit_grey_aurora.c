/* Grey copies of a GameCube-made fighter's pictures and colours (port/unit_grey.h): made as he first shows each, kept
 * for the fight, each with a texture object of its own so Aurora finds it at once the next time */
#include "port/unit_grey.h"
#include "port/cosmetics.h"
#include "port/remake_unit_look.h"
#include "port/remake_unit_look_math.h"

#include <dolphin/gx/GXAurora.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define GREYS 256
#define KIND_TLUT 0x1000
#define KIND_COLORS 0x2000

typedef struct Grey {
    const void* data;
    int w, h, kind, wrap;
    uint32_t sum;
    unsigned use;
    size_t size;
    uint8_t* out; /* NULL: nothing in it to grey */
    GXTexObj obj;
} Grey;
static Grey sGrey[GREYS];
static unsigned sUse;

/* what stands at an address now, by a few hundred of its words: a file may have come in another's place */
static uint32_t sumOf(const uint8_t* p, size_t size) {
    const size_t words = size / 4, step = words > 256 ? words / 256 : 1;
    uint32_t h = 2166136261u;
    size_t i;
    for (i = 0; i < words; i += step) {
        uint32_t v;
        memcpy(&v, p + i * 4, 4);
        h = (h ^ v) * 16777619u;
    }
    return h;
}

static void drop(Grey* g) {
    if (g->out != NULL) {
        AuroraGXSync(); /* (Aurora's thread reads the texels as it goes) */
        AuroraForgetMemory(g->out, g->out + g->size);
        free(g->out);
    }
    memset(g, 0, sizeof(*g));
}

/* the copy of size bytes at data; *made: new, still as it was. NULL: no memory */
static Grey* greyOf(const void* data, int w, int h, int kind, int wrap, size_t size, int* made) {
    const uint32_t sum = sumOf((const uint8_t*)data, size);
    Grey* g = NULL;
    int i;
    *made = 0;
    for (i = 0; i < GREYS; i++) {
        Grey* a = &sGrey[i];
        if (a->data == data && a->w == w && a->h == h && a->kind == kind && a->wrap == wrap) {
            if (a->sum == sum) {
                a->use = ++sUse;
                return a;
            }
            g = a;
            break;
        }
        if (g == NULL || (g->data != NULL && (a->data == NULL || a->use < g->use))) {
            g = a;
        }
    }
    drop(g);
    g->out = (uint8_t*)malloc(size);
    if (g->out == NULL) {
        return NULL;
    }
    memcpy(g->out, data, size);
    g->data = data;
    g->w = w;
    g->h = h;
    g->kind = kind;
    g->wrap = wrap;
    g->sum = sum;
    g->size = size;
    g->use = ++sUse;
    *made = 1;
    return g;
}

static void say(const char* what, int w, int h, int fmt) {
    static int log = -1;
    if (log < 0) {
        const char* e = getenv("TTYD_REMAKE_UNITLOOK_LOG");
        log = e != NULL && e[0] != '\0' && e[0] != '0';
    }
    if (log) {
        printf("[unitlook] a GameCube-made fighter's %s in grey: %dx%d, format 0x%x\n", what, w, h, (unsigned)fmt);
        fflush(stdout);
    }
}

GXTexObj* portUnitGreyObj(GXTexObj* obj) {
    const void *data, *worn;
    Grey* g;
    int w, h, fmt, wrap, made;
    size_t size;
    if (!portRemakeUnitLookGrey() || (data = GXGetTexObjData(obj)) == NULL) {
        return obj;
    }
    w = GXGetTexObjWidth(obj);
    h = GXGetTexObjHeight(obj);
    fmt = (int)GXGetTexObjFmt(obj);
    wrap = (int)GXGetTexObjWrapS(obj) << 4 | (int)GXGetTexObjWrapT(obj);
    /* (in the Wardrobe's colours: Aurora lays them over the game's own texels by their address, so a copy of those would
       be the character without them) */
    worn = portCosmeticsTexPixels(data, &w, &h);
    if (worn != NULL) {
        data = worn;
        fmt = GX_TF_RGBA8_PC;
    }
    if (fmt == GX_TF_CMPR) {
        size = (size_t)((w + 7) / 8) * ((h + 7) / 8) * 32;
    } else if (fmt == GX_TF_RGBA8) {
        size = (size_t)((w + 3) / 4) * ((h + 3) / 4) * 64;
    } else if (fmt == GX_TF_RGB5A3 || fmt == GX_TF_RGB565) {
        size = (size_t)((w + 3) / 4) * ((h + 3) / 4) * 32;
    } else if (fmt == GX_TF_RGBA8_PC) {
        size = (size_t)w * h * 4;
    } else {
        return obj; /* (grey as it is, or by its palette) */
    }
    g = greyOf(data, w, h, fmt, wrap, size, &made);
    if (g == NULL) {
        return obj;
    }
    if (made) {
        if (fmt == GX_TF_CMPR) {
            rulGreyCmpr(g->out, size);
        } else if (fmt == GX_TF_RGBA8) {
            rulGreyTiles(g->out, size);
        } else if (fmt == GX_TF_RGBA8_PC) {
            rulGreyRows(g->out, size);
        } else {
            rulGrey16(g->out, size, fmt == GX_TF_RGB5A3);
        }
        /* (the first level alone: how many more the original holds isn't told) */
        if (worn != NULL || GXGetTexObjMipMap(obj)) {
            GXInitTexObj(&g->obj, g->out, (u16)w, (u16)h, (GXTexFmt)fmt, GXGetTexObjWrapS(obj), GXGetTexObjWrapT(obj),
                         GX_FALSE);
        } else {
            g->obj = *obj;
            GXInitTexObjData(&g->obj, g->out);
        }
        say(worn != NULL ? "picture in the Wardrobe's colours" : "picture", w, h, fmt);
    }
    return &g->obj;
}

void* portUnitGreyTlut(void* data, int fmt, int n) {
    Grey* g;
    int made;
    if (data == NULL || n <= 0 || (fmt != GX_TL_RGB5A3 && fmt != GX_TL_RGB565) || !portRemakeUnitLookGrey()) {
        return data;
    }
    g = greyOf(data, n, 1, KIND_TLUT | fmt, 0, (size_t)n * 2, &made);
    if (g == NULL) {
        return data;
    }
    if (made) {
        rulGrey16(g->out, (size_t)n * 2, fmt == GX_TL_RGB5A3);
        say("palette", n, 1, fmt);
    }
    return g->out;
}

const GXColor* portUnitGreyColors(const GXColor* colors, int n) {
    Grey* g;
    int made;
    if (colors == NULL || n <= 0 || !portRemakeUnitLookGrey()) {
        return colors;
    }
    g = greyOf(colors, n, 1, KIND_COLORS, 0, (size_t)n * 4, &made);
    if (g == NULL) {
        return colors;
    }
    if (made) {
        rulGreyRows(g->out, (size_t)n * 4);
    }
    return (const GXColor*)g->out;
}

void portUnitGreyForget(void) {
    int i;
    for (i = 0; i < GREYS; i++) {
        if (sGrey[i].data != NULL) {
            drop(&sGrey[i]);
        }
    }
}
