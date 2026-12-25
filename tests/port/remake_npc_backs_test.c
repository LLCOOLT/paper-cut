/* The townspeople's backs read from a linked remake (port/src/common/remake_npc_backs_read.c), without the game:
 *   remake_npc_backs_test <remake folder> <empty folder for the caches>
 * Counts alone are printed, no name of the remake's: rows, NPCs found with a kind and a back file. */
#include "port/remake_elf.h"
#include "port/remake_models.h"
#include "port/remake_names.h"
#include "port/remake_npc_backs.h"
#include "port/remake_script.h"

#include <io.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* the port's file layer, as plain files under the folder given */
static const char* sRoot = "";
static const char* sUser = "";
int portRemakeIsTreePath(const char* path) {
    (void)path;
    return 0;
}
FILE* portRemakeTreeOpen(const char* path) {
    (void)path;
    return NULL;
}
int portRemakeFolderFile(const char* rel, char* out, size_t size) {
    FILE* f;
    snprintf(out, size, "%s/%s", sRoot, rel);
    f = fopen(out, "rb");
    if (f != NULL) {
        fclose(f);
    }
    return f != NULL;
}
FILE* portRemakeOpenRead(const char* path) { return fopen(path, "rb"); }
const char* portRemakeMusicFolder(void) { return sRoot; }
FILE* portFopen(const char* path, const char* mode) { return fopen(path, mode); }
FILE* portFileWriteOpen(const char* path, const char* mode) { return fopen(path, mode); }
int portFileWriteClose(FILE* f, const char* path) {
    (void)path;
    return fclose(f) == 0;
}
/* (Windows alone: this is a check run by hand) */
static int each(const char* root, const char* rel, void (*fn)(const char*, void*), void* user) {
    char path[600];
    struct _finddata_t d;
    intptr_t h;
    int n = 0;
    snprintf(path, sizeof(path), "%s/%s*", root, rel);
    if ((h = _findfirst(path, &d)) == -1) {
        return 0;
    }
    do {
        char one[400];
        if (d.name[0] == '.') {
            continue;
        }
        snprintf(one, sizeof(one), (d.attrib & _A_SUBDIR) ? "%s%s/" : "%s%s", rel, d.name);
        if (d.attrib & _A_SUBDIR) {
            n += each(root, one, fn, user);
        } else {
            fn(one, user);
            n++;
        }
    } while (_findnext(h, &d) == 0);
    _findclose(h);
    return n;
}
int portRemakeFolderEach(const char* root, void (*fn)(const char* rel, void* user), void* user) {
    return each(root != NULL && root[0] != '\0' ? root : sRoot, "", fn, user);
}
const char* portPracticeUserDir(void) { return sUser; }

int main(int argc, char** argv) {
    RtNpcBack* v = NULL;
    int n, skipped = 0, i, k, placed = 0, off = 0, kind = 0, back = 0, from = 0, to = 0, areas = 0, npcs = 0, pairs = 0;
    clock_t t;
    if (argc < 3) {
        return 2;
    }
    sRoot = argv[1];
    sUser = argv[2];
    rtRemakeSetRoot(argv[1]);
    if (!rtNamesBuild(argv[2])) {
        printf("no names\n");
        return 1;
    }
    rtScriptSetup(argv[1], argv[2]);
    printf("room rows %d\n", rtScriptLoadAll());
    t = clock();
    n = rtNpcBacksRead(&v, &skipped, NULL);
    printf("read in %.1f s\n", (double)(clock() - t) / CLOCKS_PER_SEC);
    rtRemakeSetRoot(argv[1]);
    rtModelsLoad(argv[1], argv[2]);
    for (i = 0; i < n; i++) {
        const RtModelEntry* e = v[i].model[0] != '\0' ? rtModelFind("npc", v[i].model) : NULL;
        off += v[i].off;
        if (v[i].off) {
            continue;
        }
        npcs++;
        placed += v[i].placed;
        kind += v[i].model[0] != '\0';
        back += e != NULL && e->back != NULL && e->back[0] != '\0';
        from += v[i].from[0] != '\0';
        to += v[i].to[0] != '\0';
        areas += strlen(v[i].place) == 3;
        for (k = 0; k < i && (v[k].off || strcmp(v[k].place, v[i].place) != 0 || strcmp(v[k].who, v[i].who) != 0); k++) {
        }
        pairs += k == i;
    }
    printf("rows %d: npcs %d (pairs %d, placed %d, areas %d), with a kind %d, with a back file %d, from %d, to %d; player and "
           "partner %d; skipped %d\n", n, npcs, pairs, placed, areas, kind, back, from, to, off, skipped);
    free(v);
    return n > 0 && back == npcs ? 0 : 1;
}
