/* Luigi's L, read from a linked remake without the game: whichever clip he plays, whichever way his sheet faces, the L
 * on his cap must read right (port/settings/hd/remake_3d_sideclips.inc, and remake_3d.cpp's emblemMirrored):
 *   remake_sideclips_test <remake folder> <empty folder for the caches>
 * And who else has clips of their own for a mirrored sheet: no player's character and no partner may turn up there
 * unseen (one with writing or a one-sided detail would need the same). Counts alone are printed, no name of the remake's.
 * Built with port/src/common/remake_{elf,models,names}_pc.c and Zstandard, as remake_npc_backs_test. */
#include "port/remake_elf.h"
#include "port/remake_models.h"
#include "port/remake_names.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zstd.h>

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
int portRemakeFolderEach(const char* root, void (*fn)(const char* rel, void* user), void* user) {
    (void)root;
    (void)fn;
    (void)user;
    return 0;
}
const char* portPracticeUserDir(void) { return sUser; }

static unsigned char* sB; /* the model file */
static size_t sN;
static uint64_t rd(uint64_t o, int n) {
    uint64_t v = 0;
    if (o + (uint64_t)n <= sN) {
        memcpy(&v, sB + o, (size_t)n);
    }
    return v;
}
static const char* str(uint64_t o) { return o != 0 && o + 2 < sN ? (const char*)sB + o + 2 : ""; }

static int load(const char* path) {
    FILE* f = fopen(path, "rb");
    unsigned char* z;
    long n;
    unsigned long long want;
    if (f == NULL) {
        return 0;
    }
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    rewind(f);
    z = (unsigned char*)malloc((size_t)n);
    if (fread(z, 1, (size_t)n, f) != (size_t)n) {
        n = 0;
    }
    fclose(f);
    want = ZSTD_getFrameContentSize(z, (size_t)n);
    if (want == ZSTD_CONTENTSIZE_UNKNOWN || want == ZSTD_CONTENTSIZE_ERROR) {
        return 0;
    }
    sB = (unsigned char*)malloc((size_t)want);
    sN = ZSTD_decompress(sB, (size_t)want, z, (size_t)n);
    free(z);
    return !ZSTD_isError(sN);
}

#define CLIPS 256
static struct {
    const char* name;
    const char* cap; /* the cap's picture, the whole clip long; NULL: it changes in the clip */
    int other;       /* the clip of the same movement for the sheet's other side, or -1 */
    int right;       /* it is the mirrored sheet's */
} sClip[CLIPS];
static int sClips;
static int clipNamed(const char* name) {
    int i;
    for (i = 0; i < sClips && strcmp(sClip[i].name, name) != 0; i++) {
    }
    return i < sClips ? i : -1;
}

/* the alias of the same movement for the sheet as drawn */
static const RtModelAlias* plain(const RtModelEntry* e, const RtModelAlias* a) {
    int k;
    for (k = 0; k < e->aliasCount; k++) {
        const RtModelAlias* b = rtModelAliasAt(e->firstAlias + k);
        if (b->face == a->face - 2 && strcmp(b->from, a->from) == 0 && strcmp(b->state, a->state) == 0 &&
            strcmp(b->file, a->file) == 0) {
            return b;
        }
    }
    return NULL;
}

/* a partner: his entry names the partners' shared paper form too */
static int isPartner(const RtModelEntry* e) {
    char word[64];
    const char* p = e->files;
    while (*p != '\0') {
        size_t n = strcspn(p, " ");
        snprintf(word, sizeof(word), "%.*s", (int)n, p);
        if (rtNameEq("#h5d1c3fae5a2338f3", word)) {
            return 1;
        }
        p += n + (p[n] == ' ');
    }
    return 0;
}

int main(int argc, char** argv) {
    char path[600];
    const char* turned = NULL; /* the cap's picture with the L turned, by the tables' pairs, and the plain one */
    const char* straight = NULL;
    int i, j, k, bad = 0, pairs = 0, alone = 0, people = 0, ours = 0, partners = 0;
    if (argc < 3) {
        return 2;
    }
    sRoot = argv[1];
    sUser = argv[2];
    rtRemakeSetRoot(argv[1]);
    rtNamesBuild(argv[2]);
    rtRemakeSetRoot(argv[1]);
    snprintf(path, sizeof(path), "%s/character/pera/LUG.bfres.zst", sRoot);
    if (rtModelsLoad(argv[1], argv[2]) == 0 || !load(path)) {
        printf("no tables or no model\n");
        return 1;
    }
    for (i = 0; i < (int)rd(0xE4, 2) && sClips < CLIPS; i++) {
        const uint64_t o = rd(0x68, 8) + (uint64_t)i * 0x70, mats = rd(o + 0x28, 8), names = rd(o + 0x38, 8);
        for (k = 0; k < (int)rd(o + 0x62, 2); k++) {
            const uint64_t m = mats + (uint64_t)k * 0x40, tp = rd(m + 0x10, 8);
            if (tp == 0 || !rtNameEq("#h2293fd76c5a2fa6f", str(rd(m, 8)))) {
                continue;
            }
            sClip[sClips].name = str(rd(o + 8, 8));
            sClip[sClips].other = -1;
            if (rd(tp + 8, 2) == 0xFFFF && rd(tp + 0xA, 2) != 0xFFFF) {
                sClip[sClips].cap = str(rd(names + 8 * rd(rd(m + 0x20, 8) + 8 * rd(tp + 0xA, 2) + 4, 4), 8));
            }
            sClips++;
            break;
        }
    }
    for (i = 0; i < rtModelEntryCount(); i++) {
        const RtModelEntry* e = rtModelEntryAt(i);
        const int us = strcmp(e->family, "player") == 0 || isPartner(e);
        int own = 0;
        partners += us;
        for (j = 0; j < e->aliasCount; j++) {
            const RtModelAlias* a = rtModelAliasAt(e->firstAlias + j);
            const RtModelAlias* b = a->face == 2 || a->face == 3 ? plain(e, a) : NULL;
            int l, r;
            if (b == NULL || strcmp(a->to, b->to) == 0) {
                continue;
            }
            own = 1;
            bad += strcmp(e->family, "npc") != 0; /* (the side clips are read from that family alone) */
            if (strcmp(a->file, "LUG") == 0 && (l = clipNamed(b->to)) >= 0 && (r = clipNamed(a->to)) >= 0 &&
                sClip[l].other < 0 && sClip[r].other < 0) {
                sClip[l].other = r;
                sClip[r].other = l;
                sClip[r].right = 1;
                pairs++;
                turned = sClip[r].cap;
                straight = sClip[l].cap;
            }
        }
        people += own;
        ours += own && us;
    }
    printf("clips %d, pairs %d; entries with clips of their own for a mirrored sheet %d, of the %d players and partners %d\n",
           sClips, pairs, people, partners, ours);
    if (pairs == 0 || partners == 0 || turned == NULL || straight == NULL || strcmp(turned, straight) == 0) {
        printf("remake_sideclips: FAILED (nothing to compare)\n");
        return 1;
    }
    for (i = 0; i < sClips; i++) {
        const char* cap = sClip[i].cap != NULL ? sClip[i].cap : "";
        const int side = strcmp(cap, turned) == 0;
        alone += sClip[i].other < 0;
        /* two pictures and no third; every mirrored sheet's clip has the turned one, and none of the others does. A clip
         * with no other for its other side may have either: the cap's picture is turned where it doesn't suit */
        bad += (!side && strcmp(cap, straight) != 0) || (sClip[i].other >= 0 && side != sClip[i].right);
    }
    printf("clips with none for the other side (the cap's picture turned there) %d; wrong %d\n", alone, bad);
    printf("%s\n", bad == 0 && ours == 0 ? "remake_sideclips: ok" : "remake_sideclips: FAILED");
    return bad == 0 && ours == 0 ? 0 : 1;
}
