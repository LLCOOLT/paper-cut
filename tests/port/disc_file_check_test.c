/* A mod's model, texture and map files tried before the game is given them (port/include/port/disc_file_check.h), on
 * the made-up ones of map_test.c and anim_test.c, whole, empty, cut short, of another kind and damaged at random: one
 * the game's own decoder would stop the game for is told, one it reads is let through, and the bytes stay as they are. */
#define CHECK MAP_CHECK
#define main mapTestMain
#include "map_test.c"
#undef main
#undef CHECK
#define sFailures animFailures
#define sChecks animChecks
#define sLastError animLastError
#define onError animOnError
#define testDecode animTestDecode
#define testDamaged animTestDamaged
#define main animTestMain
#include "anim_test.c"
#undef main
#undef onError
#undef testDecode
#undef testDamaged
#undef sLastError
#undef sFailures
#undef sChecks
#include "port/camroad_pc.h"
#include "port/disc_file_check.h"

static int sFailed, sTold;
static char sSaid[256];

static void expect(int ok, const char* what) {
    if (!ok) {
        printf("FAIL: %s (%s)\n", what, sSaid);
        sFailed++;
    }
}

static int check(const char* path, const uint8_t* bytes, uint32_t size) {
    uint8_t* before = (uint8_t*)malloc(size + 1);
    int good;
    memcpy(before, bytes, size);
    good = portDiscFileCheck(path, bytes, size, sSaid, sizeof(sSaid));
    if (memcmp(before, bytes, size) != 0) {
        expect(0, "the file itself was changed");
    }
    if (!good && sSaid[0] == 0) {
        expect(0, "refused without a reason");
    }
    free(before);
    return good;
}

/* the game's own answer: would its decoder have stopped it? */
static int sStopped;
static void stopped(struct PortDecodeCtx* ctx, const char* msg) {
    (void)ctx, (void)msg;
    sStopped = 1;
}
static int gameReads(const char* path, const uint8_t* bytes, uint32_t size) {
    const char last = path[strlen(path) - 1];
    const uint32_t given = last == 'd' ? size : (size + 31) & ~31u;
    uint8_t* copy = (uint8_t*)calloc(1, given + 32);
    int ok;
    memcpy(copy, bytes, size);
    sStopped = 0;
    portMapErrorHook = portTplErrorHook = portAnimErrorHook = stopped;
    if (last == 'd') {
        PortMapData* d = portMapDecode(copy, given, "x");
        ok = d != NULL && portMapChunk(d, "information") != NULL;
        portMapRelease(d);
    } else if (last == '-' || last == 't') {
        ok = portTplDecode(copy, given, "x") != NULL;
        portTplRelease(copy);
    } else {
        ok = portAnimDecode(copy, given, "x") != NULL;
        portAnimRelease(copy);
    }
    portMapErrorHook = portTplErrorHook = portAnimErrorHook = NULL;
    free(copy);
    return ok && !sStopped;
}

static uint8_t* buildTpl(uint32_t* size) {
    uint8_t* t = (uint8_t*)calloc(1, 0x80);
    portPutBE32(t, PORT_TPL_VERSION);
    portPutBE32(t + 4, 1);
    portPutBE32(t + 8, 0xC);
    portPutBE32(t + 0xC, 0x20);
    portPutBE16(t + 0x20, 4);
    portPutBE16(t + 0x22, 8);
    portPutBE32(t + 0x24, 1);
    portPutBE32(t + 0x28, 0x60);
    *size = 0x80;
    return t;
}

static void tryAll(const char* path, const uint8_t* good, uint32_t size) {
    static const char kText[] = "This is not such a file at all, only a text of some length that somebody renamed.";
    int i;
    printf("%s:\n", path);
    sSaid[0] = 0;
    expect(check(path, good, size), "a whole one is refused");
    expect(!check(path, good, 0), "an empty one is let through");
    expect(!check(path, good, 16), "one of 16 bytes is let through");
    expect(!check(path, (const uint8_t*)kText, sizeof(kText)), "a text is let through");
    for (i = 0; i < 20000; i++) {
        uint8_t* bad = (uint8_t*)malloc(size);
        uint32_t n;
        int is;
        memcpy(bad, good, size);
        n = i < (int)size ? (uint32_t)i : (uint32_t)damage(bad, size, 0);
        if (n > 4 && path[strlen(path) - 1] == 'd' && i % 2) {
            portPutBE32(bad, n);
        }
        is = n != 0 && gameReads(path, bad, n);
        sTold += !is;
        if (check(path, bad, n) != is) {
            expect(0, is ? "one the game reads is refused" : "one that would stop the game is let through");
        }
        free(bad);
    }
}

int main(void) {
    static const struct {
        const char* path;
        int checked;
    } kPaths[] = {{"/a/c_kuribo", 1}, {"a/c_kuribo-", 1}, {"./m/gor_01/d", 1}, {"/M/gor_01/T", 1}, {"/m/gor_01/c", 1},
                  {"/w/us/win.tpl", 1}, {"/m/gor_01/s", 0}, {"/m/gor_01/x/d", 0}, {"/msg/us/global.txt", 0},
                  {"/sound/stream/a.dsp", 0}, {"/a/", 0}, {"", 0}, {"/a/ag2tg.bin", 0},
                  {"a/vivian.bin", 0}, {"/a/a_mod's own.dat", 0}, {"/a/own.tpl", 1}};
    Layout L;
    uint8_t* f;
    uint32_t n;
    int i;
    for (i = 0; i < (int)(sizeof(kPaths) / sizeof(kPaths[0])); i++) {
        snprintf(sSaid, sizeof(sSaid), "%s", kPaths[i].path);
        expect(portDiscFileChecked(kPaths[i].path) == kPaths[i].checked, "a path of the wrong kind");
    }
    f = buildMap(&L, 0);
    tryAll("/m/gor_01/d", f, L.size);
    free(f);
    f = buildModel();
    tryAll("/a/c_kuribo", f, MODEL_SIZE);
    free(f);
    f = buildTpl(&n);
    tryAll("/a/c_kuribo-", f, n);
    tryAll("/m/gor_01/t", f, n);
    free(f);
    /* a camera road: only that a bad one is told, and that its place in the decoder's list is given back */
    f = (uint8_t*)calloc(1, 0x200);
    strcpy((char*)f, "1.02");
    for (i = 0; i < 40; i++) {
        sSaid[0] = 0;
        expect(check("/m/gor_01/c", f, 0x200), "a camera road without anything in it is refused");
    }
    expect(!check("/m/gor_01/c", f, 0x40), "a camera road cut in its header is let through");
    portPutBE32(f + 0xE8, 0x7FFFFFFF);
    expect(!check("/m/gor_01/c", f, 0x200), "a camera road that points past its end is let through");
    free(f);
    expect(check("/msg/us/global.txt", (const uint8_t*)"", 0), "a file of another kind is refused");
    printf("disc_file_check_test: %d damaged ones told, %s\n", sTold, sFailed ? "FAIL" : "ok");
    return sFailed != 0;
}
