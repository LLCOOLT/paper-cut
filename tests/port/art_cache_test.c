/* The art cache (port/src/aurora/art_recipes_aurora.c, the file itself; the disc and the recipe runner are made up
 * here) through several starts on one user folder: its pictures are kept without a flush each, and one a power cut
 * left cut short, or at its full length with zeros in it, is made again, as is one beside a damaged or an older
 * release's .key. A player's own file (portFileWriteAllSdl) is still flushed.
 *   art_cache_test <scratch folder> */
#include "../../port/src/aurora/art_recipes_aurora.c"
#include "port/game_wait.h"

static int sFailures, sChecks, sMadeCount, sFirstMade, sFlushes;
#define CHECK(c)                                                                 \
    do {                                                                         \
        sChecks++;                                                               \
        if (!(c)) {                                                              \
            sFailures++;                                                         \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); \
        }                                                                        \
    } while (0)

/* ---- made up: the disc, the runner (three pictures), the wait counter ---- */
static const char* const kPaths[] = { "art/a.png", "art/b.png", "art/sub/c.png" };
#define PICTURES 3
static DVDDiskID sId;

BOOL DVDOpen(const char* path, DVDFileInfo* info) { (void)path; (void)info; return FALSE; }
s32 DVDReadPrio(DVDFileInfo* i, void* a, s32 n, s32 o, s32 p) { (void)i; (void)a; (void)n; (void)o; (void)p; return -1; }
BOOL DVDClose(DVDFileInfo* info) { (void)info; return TRUE; }
DVDDiskID* DVDGetCurrentDiskID(void) { return &sId; }
bool aurora_dvd_open(const char* path) { (void)path; return true; }
void aurora_dvd_close(void) {}
void portHdDiscYield(void) {}
PortArtDisc* portArtDiscOpen(PortArtReadFn read, void* user, const char* id) { (void)read; (void)user; (void)id; return (PortArtDisc*)&sId; }
void portArtDiscClose(PortArtDisc* disc) { (void)disc; }
const void* portArtBuiltIn(const char* path, unsigned int* size) {
    static const char kText[] = "recipe";
    (void)path;
    *size = sizeof(kText) - 1;
    return kText;
}
const char* portArtBuiltInIn(const char* folder, int i) { (void)folder; return i == 0 ? "art/recipes/x.recipe" : NULL; }
int portArtImages(const char* text, void (*fn)(void*, const char*), void* user) {
    int i;
    (void)text;
    for (i = 0; i < PICTURES; i++) {
        fn(user, kPaths[i]);
    }
    return PICTURES;
}
int portArtFallback(const char* t, const char* p, char* o, size_t n) { (void)t; (void)p; (void)o; (void)n; return 0; }
int portArtMake(const char* text, const char* path, PortArtDisc* disc, PortArtImage* out, char* err, size_t n) {
    int i;
    (void)text; (void)disc; (void)err; (void)n;
    out->w = out->h = 32;
    out->px = (uint8_t*)malloc(32 * 32 * 4);
    for (i = 0; i < 32 * 32 * 4; i++) {
        out->px[i] = (uint8_t)(i * 7 + i / 13 + path[4]);
    }
    for (i = 0; sMadeCount == 0 && i < PICTURES; i++) {
        sFirstMade = strcmp(path, kPaths[i]) == 0 ? i : sFirstMade;
    }
    sMadeCount++;
    return 1;
}
unsigned long long portGameWaitBegin(void) { return 1; }
void portGameWaitEnd(unsigned long long begun, int kind, const char* what) {
    (void)begun; (void)what;
    sFlushes += kind == PORT_WAIT_FLUSH;
}

/* the stage over the pictures being made (warmup.cpp): once one had to be made, told of each after it before its turn,
 * and of the end, so the window can say what it is at. Without it a first start's window showed nothing until the last
 * was made; told of those kept from before too, it stood there at every start from a slow card */
static int sStageCalls, sStageLast, sStageEnd;
void portPreparingWork(int done, int total) {
    CHECK(sMadeCount > 0 && total == PICTURES - 1 - sFirstMade);
    CHECK(done == (sStageCalls == 0 ? 0 : sStageLast + 1));
    CHECK(done == total || sMadeCount <= done + 1); /* before the picture is made, not after */
    sStageCalls++;
    sStageLast = done;
    sStageEnd += done == total;
}

/* ---- a start: nothing in memory, then Preparing graphics; how many pictures it made ---- */
static uint8_t* sFirst[PICTURES];
static unsigned int sFirstSize[PICTURES];

static int start(const char* user) {
    int i;
    for (i = 0; i < sCount; i++) {
        free(sImages[i].data);
        sImages[i].data = NULL;
        sImages[i].size = 0;
        sImages[i].state = sImages[i].saved = 0;
    }
    sMadeCount = 0;
    sStageCalls = sStageEnd = 0;
    portArtPrepare(user);
    CHECK(sStageCalls == (sMadeCount > 0 ? PICTURES - sFirstMade : 0) && sStageEnd == (sMadeCount > 0));
    for (i = 0; i < PICTURES; i++) { /* whatever the disk held: the game gets the right pictures, and they are kept */
        CHECK(sImages[i].state == 1 && sImages[i].saved);
        if (sFirst[i] != NULL) {
            CHECK(sImages[i].size == sFirstSize[i] && memcmp(sImages[i].data, sFirst[i], sFirstSize[i]) == 0);
        }
    }
    return sMadeCount;
}

/* the cached file at picture i's path + ext: its bytes from `from` on zeroed (length kept), or cut off there */
static void damage(int i, const char* ext, size_t from, int zero) {
    char path[768];
    size_t n = 0;
    uint8_t* d;
    cachePath(&sImages[i], ext, path, sizeof(path));
    d = (uint8_t*)SDL_LoadFile(path, &n);
    CHECK(d != NULL && from < n);
    if (d != NULL && from < n) {
        memset(d + from, 0, n - from);
        CHECK(SDL_SaveFile(path, d, zero ? n : from));
    }
    SDL_free(d);
}

int main(int argc, char** argv) {
    char path[768], old[32];
    int i;
    if (argc < 2) {
        fprintf(stderr, "usage: %s <scratch folder>\n", argv[0]);
        return 2;
    }
    memcpy(sId.gameName, "TEST", 4);
    memcpy(sId.company, "01", 2);

    for (i = 0; i < PICTURES; i++) { /* (an earlier run's) */
        snprintf(path, sizeof(path), "%s/art_cache/TEST01/%s", argv[1], kPaths[i]);
        SDL_RemovePath(path);
        snprintf(path, sizeof(path), "%s/art_cache/TEST01/%s.key", argv[1], kPaths[i]);
        SDL_RemovePath(path);
    }

    CHECK(start(argv[1]) == PICTURES); /* the first start */
    CHECK(sFlushes == 0);
    for (i = 0; i < PICTURES; i++) {
        sFirstSize[i] = sImages[i].size;
        sFirst[i] = (uint8_t*)malloc(sFirstSize[i]);
        memcpy(sFirst[i], sImages[i].data, sFirstSize[i]);
    }
    CHECK(start(argv[1]) == 0); /* the second: all read back */

    damage(0, "", sFirstSize[0] / 2, 0); /* cut short */
    CHECK(start(argv[1]) == 1);
    damage(1, "", 0, 0); /* empty */
    CHECK(start(argv[1]) == 1);
    damage(1, "", 0, 1); /* its length kept, all zeros */
    CHECK(start(argv[1]) == 1);
    damage(2, "", sFirstSize[2] - 40, 1); /* only its last bytes */
    CHECK(start(argv[1]) == 1);
    damage(0, ".key", 0, 1); /* the key zeroed, its picture whole */
    CHECK(start(argv[1]) == 1);
    damage(0, ".key", 20, 0); /* the key cut short after its first number */
    CHECK(start(argv[1]) == 1);
    for (i = 0; i < PICTURES; i++) { /* everything of the last seconds gone at once */
        damage(i, "", 0, 1);
        damage(i, ".key", 0, 1);
    }
    CHECK(start(argv[1]) == PICTURES);

    /* 0.7.0's key (the first number only): made once more, then kept */
    cachePath(&sImages[0], ".key", path, sizeof(path));
    snprintf(old, sizeof(old), "%016llx\n", (unsigned long long)imageKey(&sImages[0]));
    CHECK(SDL_SaveFile(path, old, strlen(old)));
    CHECK(start(argv[1]) == 1);
    CHECK(start(argv[1]) == 0);
    CHECK(sFlushes == 0);

    /* a player's own file: on the disk before it replaces the old */
    snprintf(path, sizeof(path), "%s/settings.txt", argv[1]);
    CHECK(portFileWriteAllSdl(path, "a=1\n", 4) == 1);
    CHECK(sFlushes == 1);

    printf("art_cache_test: %d checks, %d failed\n", sChecks, sFailures);
    return sFailures != 0;
}
