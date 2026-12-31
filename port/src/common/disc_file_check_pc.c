/* A mod's model, texture or map file tried on a copy (port/include/port/disc_file_check.h). */
#include "port/disc_file_check.h"
#include "port/anim_pc.h"
#include "port/bedecode.h"
#include "port/camroad_pc.h"
#include "port/map_pc.h"
#include "port/tpl_pc.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { KIND_NONE, KIND_MODEL, KIND_TPL, KIND_MAP, KIND_ROAD };

/* a disc path in lower case, without its "./" or "/" at the start, into p; its length, 0 for none or one too long */
static size_t plainPath(char* p, size_t size, const char* path) {
    size_t n = 0;
    if (path == NULL) {
        return 0;
    }
    if (path[0] == '.' && path[1] == '/') {
        path++;
    }
    while (*path == '/') {
        path++;
    }
    for (; path[n] != 0; n++) {
        if (n + 1 == size) {
            return 0;
        }
        p[n] = (char)(path[n] >= 'A' && path[n] <= 'Z' ? path[n] + 32 : path[n]);
    }
    p[n] = 0;
    return n;
}

static int kindOf(const char* path) {
    char p[160];
    size_t i;
    const size_t n = plainPath(p, sizeof(p), path);
    if (n == 0) {
        return KIND_NONE;
    }
    /* (a model's name has no dot. What has one is another kind of file: the disc's a/ag2tg.bin and a/vivian.bin are
     * plain tables, and a code mod may have its own) */
    if (strncmp(p, "a/", 2) == 0 && n > 2 && strchr(p, '.') == NULL) {
        return p[n - 1] == '-' ? KIND_TPL : KIND_MODEL;
    }
    if (n > 4 && strcmp(p + n - 4, ".tpl") == 0) {
        return KIND_TPL;
    }
    if (strncmp(p, "m/", 2) == 0 && n > 4 && p[n - 2] == '/') { /* m/gor_01/d */
        for (i = 2; i < n - 2; i++) {
            if (p[i] == '/') {
                return KIND_NONE;
            }
        }
        return p[n - 1] == 'd' ? KIND_MAP : p[n - 1] == 't' ? KIND_TPL : p[n - 1] == 'c' ? KIND_ROAD : KIND_NONE;
    }
    return KIND_NONE;
}

int portDiscFileChecked(const char* path) {
    return kindOf(path) != KIND_NONE;
}

int portDiscFileMayBeEmpty(const char* path) {
    char p[160];
    const size_t n = plainPath(p, sizeof(p), path);
    return n != 0 && (strncmp(p, "msg/", 4) == 0 || strncmp(p, "sound/", 6) == 0);
}

/* the file being tried, and what was said of it (one at a time, on the game's thread) */
static const char* sName;
static char sWhy[256];

#ifndef PORT_BEDECODE_STANDALONE
void OSPanic(const char* file, int line, const char* msg, ...);
#endif

static void tryError(PortDecodeCtx* ctx, const char* msg) {
    if (ctx->name == sName) {
        snprintf(sWhy, sizeof(sWhy), "%s", msg);
        return;
    }
#ifndef PORT_BEDECODE_STANDALONE /* (another file, read by the disc's thread meanwhile: as it always was) */
    OSPanic(ctx->name ? ctx->name : "bedecode", 0, "bedecode: %s\n", msg);
#endif
}

int portDiscFileCheck(const char* path, const void* bytes, uint32_t size, char* why, size_t whySize) {
    const int kind = kindOf(path);
    /* (the sizes the game's loaders give: filemgr.c and mapdrv.c read textures and models in whole 32 bytes) */
    const uint32_t given = kind == KIND_MAP || kind == KIND_ROAD ? size : (size + 31) & ~31u;
    unsigned char* copy;
    int good = 0;
    if (why != NULL && whySize != 0) {
        why[0] = 0;
    }
    if (kind == KIND_NONE) {
        return 1;
    }
    if (size == 0 || size > 0x10000000u) {
        snprintf(why, whySize, "%s", size == 0 ? "it is empty" : "it is too big");
        return 0;
    }
    copy = (unsigned char*)calloc(1, (size_t)given + 32);
    if (copy == NULL) {
        return 1; /* (no memory to tell) */
    }
    memcpy(copy, bytes, size);
    sName = path;
    sWhy[0] = 0;
    switch (kind) {
    case KIND_TPL: {
        void (*was)(struct PortDecodeCtx*, const char*) = portTplErrorHook;
        portTplErrorHook = tryError;
        good = portTplDecode(copy, given, path) != NULL;
        portTplErrorHook = was;
        if (good) {
            portTplRelease(copy);
        }
        break;
    }
    case KIND_MODEL: {
        void (*was)(struct PortDecodeCtx*, const char*) = portAnimErrorHook;
        portAnimErrorHook = tryError;
        good = portAnimDecode(copy, given, path) != NULL;
        portAnimErrorHook = was;
        if (good) {
            portAnimRelease(copy);
        }
        break;
    }
    case KIND_MAP: {
        void (*was)(struct PortDecodeCtx*, const char*) = portMapErrorHook;
        PortMapData* map;
        portMapErrorHook = tryError;
        map = portMapDecode(copy, given, path);
        portMapErrorHook = was;
        if (map == NULL && sWhy[0] == 0) {
            snprintf(sWhy, sizeof(sWhy), "its size isn't the one in its header");
        } else if (map != NULL && portMapChunk(map, "information") == NULL) {
            snprintf(sWhy, sizeof(sWhy), "no information chunk");
        } else {
            good = map != NULL;
        }
        if (map != NULL) {
            portMapRelease(map);
        }
        break;
    }
    case KIND_ROAD: {
        void (*was)(struct PortDecodeCtx*, const char*) = portCamRoadErrorHook;
        portCamRoadErrorHook = tryError;
        good = portCamRoadDecode(copy, given, path) != NULL;
        portCamRoadErrorHook = was;
        portCamRoadForget(copy);
        break;
    }
    }
    free(copy);
    sName = NULL;
    if (!good && why != NULL && whySize != 0) {
        snprintf(why, whySize, "%s", sWhy[0] != 0 ? sWhy : "it can't be read");
    }
    return good;
}
