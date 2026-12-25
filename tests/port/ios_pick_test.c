/* Host unit test for the iOS pickers' guard (port/include/port/picker_guard.h) and for the remake's romfs found where
 * the player copied it (port/include/port/remake_find.h), issue 143. The guard on a made-up clock; the finder on
 * made-up empty folders in the system's temp folder (no remake data: an empty data/data_ui.elf.zst stands for the
 * real one), removed after. */
#include "port/picker_guard.h"
#include "port/remake_find.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <direct.h>
#define makeDir(p) _mkdir(p)
#define removeDir(p) _rmdir(p)
#else
#include <sys/stat.h>
#include <unistd.h>
#define makeDir(p) mkdir(p, 0755)
#define removeDir(p) rmdir(p)
#endif

static int sFailures, sChecks;
#define CHECK(c)                                                                  \
    do {                                                                          \
        sChecks++;                                                                \
        if (!(c)) {                                                               \
            sFailures++;                                                          \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); \
        }                                                                         \
    } while (0)

static void guardTests(void) {
    const double t0 = 800000000.0; /* (a CFAbsoluteTime of 2026) */
    PortPickerGuard g = {0, 0};
    /* nothing asked yet: shows */
    CHECK(portPickerGuardCheck(&g, t0, 0, 0) == PORT_PICKER_GO);
    /* asked, not answered yet: a second request is told to wait (an error), never a silent cancel */
    portPickerGuardOpened(&g, t0);
    CHECK(portPickerGuardCheck(&g, t0 + 1.0, 0, 0) == PORT_PICKER_WAIT);
    CHECK(portPickerGuardCheck(&g, t0 + 9.9, 0, 0) == PORT_PICKER_WAIT);
    /* on screen: the open one answers for itself; a tap behind it is quiet */
    CHECK(portPickerGuardCheck(&g, t0 + 3.0, 1, 0) == PORT_PICKER_QUIET);
    /* issue 143: cancelled 2 s in; the same tap reaching the game is quiet, but a new tap after the rest shows, well
       inside the old 10 s */
    portPickerGuardAnswered(&g, t0 + 2.0);
    CHECK(g.openedAt == 0);
    CHECK(portPickerGuardCheck(&g, t0 + 2.1, 0, 0) == PORT_PICKER_QUIET);
    CHECK(portPickerGuardCheck(&g, t0 + 2.0 + PORT_PICKER_REST, 0, 0) == PORT_PICKER_GO);
    CHECK(portPickerGuardCheck(&g, t0 + 3.0, 0, 0) == PORT_PICKER_GO);
    /* pick, cancel, pick again: each shows */
    portPickerGuardOpened(&g, t0 + 3.0);
    portPickerGuardAnswered(&g, t0 + 4.0); /* picked */
    CHECK(portPickerGuardCheck(&g, t0 + 5.0, 0, 0) == PORT_PICKER_GO);
    portPickerGuardOpened(&g, t0 + 5.0);
    portPickerGuardAnswered(&g, t0 + 5.5); /* cancelled */
    CHECK(portPickerGuardCheck(&g, t0 + 6.5, 0, 0) == PORT_PICKER_GO);
    /* a presentation still moving (an alert going away): told to wait */
    CHECK(portPickerGuardCheck(&g, t0 + 6.5, 0, 1) == PORT_PICKER_WAIT);
    /* one that never showed and was given up on at the show wait: shows again after it */
    portPickerGuardOpened(&g, t0 + 10.0);
    CHECK(portPickerGuardCheck(&g, t0 + 10.0 + PORT_PICKER_SHOW_WAIT, 0, 0) == PORT_PICKER_GO);
    /* a clock that went back (answers from before now): never stuck */
    g.openedAt = 0;
    g.answeredAt = t0 + 100.0;
    CHECK(portPickerGuardCheck(&g, t0 + 50.0, 0, 0) == PORT_PICKER_GO);
}

/* ---- the finder, on made-up folders ---- */

static char sMade[64][600];
static int sMadeCount;
static int sMadeIsFile[64];

static void made(const char* path, int file) {
    if (sMadeCount < 64) {
        snprintf(sMade[sMadeCount], sizeof(sMade[0]), "%s", path);
        sMadeIsFile[sMadeCount++] = file;
    }
}

static void dirAt(const char* base, const char* rel) {
    char p[600];
    snprintf(p, sizeof(p), "%s/%s", base, rel);
    if (makeDir(p) == 0) {
        made(p, 0);
    }
}

static void fileAt(const char* base, const char* rel) {
    char p[600];
    FILE* f;
    snprintf(p, sizeof(p), "%s/%s", base, rel);
    f = fopen(p, "wb");
    if (f != NULL) {
        fclose(f);
        made(p, 1);
    }
}

static void cleanUp(void) {
    while (sMadeCount > 0) {
        sMadeCount--;
        if (sMadeIsFile[sMadeCount]) {
            remove(sMade[sMadeCount]);
        } else {
            removeDir(sMade[sMadeCount]);
        }
    }
}

static int endsWith(const char* s, const char* tail) {
    const size_t a = strlen(s), b = strlen(tail);
    return a >= b && strcmp(s + a - b, tail) == 0;
}

static void findTests(void) {
    const char* tmp = getenv("TMPDIR");
    char docs[512], out[1024];
    if (tmp == NULL || tmp[0] == '\0') {
        tmp = getenv("TEMP");
    }
    if (tmp == NULL || tmp[0] == '\0') {
        tmp = "/tmp";
    }
    snprintf(docs, sizeof(docs), "%s/ios_pick_test_%ld", tmp, (long)time(NULL));
    if (makeDir(docs) != 0) {
        fprintf(stderr, "can't make %s\n", docs);
        sFailures++;
        return;
    }
    made(docs, 0);

    /* Documents with a disc and the Saves folder only: nothing found */
    fileAt(docs, "disc.iso");
    dirAt(docs, "Saves");
    dirAt(docs, "Saves/remake_music");
    CHECK(portRemakeFindIn(docs, out, sizeof(out)) == 0 && out[0] == '\0');
    CHECK(!portRemakeIsRomfs(docs));

    /* the update dumped alone is still a romfs (its own check says what it lacks); here: a folder with only some of
       the four and no data file is not */
    dirAt(docs, "partial");
    dirAt(docs, "partial/ui");
    dirAt(docs, "partial/ui/cmn");
    CHECK(portRemakeFindIn(docs, out, sizeof(out)) == 0);

    /* a dump's own folder holding romfs (and exefs beside it): the romfs inside is found */
    dirAt(docs, "TTYD Remake");
    dirAt(docs, "TTYD Remake/exefs");
    dirAt(docs, "TTYD Remake/romfs");
    dirAt(docs, "TTYD Remake/romfs/data");
    fileAt(docs, "TTYD Remake/romfs/data/data_ui.elf.zst");
    CHECK(portRemakeFindIn(docs, out, sizeof(out)) == 1);
    CHECK(endsWith(out, "/TTYD Remake/romfs"));

    /* Documents/romfs too (a romfs by its four folders): with two, the first by name wins ("TTYD Remake" sorts
       before "romfs"), the same on every start */
    dirAt(docs, "romfs");
    dirAt(docs, "romfs/sound");
    dirAt(docs, "romfs/ui");
    dirAt(docs, "romfs/character");
    dirAt(docs, "romfs/map");
    CHECK(portRemakeIsRomfs(out));
    {
        char second[600];
        snprintf(second, sizeof(second), "%s/romfs", docs);
        CHECK(portRemakeIsRomfs(second));
    }
    CHECK(portRemakeFindIn(docs, out, sizeof(out)) == 1 && endsWith(out, "/TTYD Remake/romfs"));
    cleanUp();

    /* only Documents/romfs: found as it is */
    if (makeDir(docs) == 0) {
        made(docs, 0);
        dirAt(docs, "romfs");
        dirAt(docs, "romfs/data");
        fileAt(docs, "romfs/data/data_ui.elf.zst");
        CHECK(portRemakeFindIn(docs, out, sizeof(out)) == 1 && endsWith(out, "/romfs"));
        /* a too-small out: nothing half written past it */
        {
            char tiny[8];
            portRemakeFindIn(docs, tiny, sizeof(tiny));
            CHECK(strlen(tiny) < sizeof(tiny));
        }
    }
    cleanUp();
    CHECK(portRemakeFindIn(NULL, out, sizeof(out)) == 0);
    CHECK(portRemakeFindIn("", out, sizeof(out)) == 0);
}

int main(void) {
    guardTests();
    findTests();
    printf("ios_pick_test: %d checks, %d failed\n", sChecks, sFailures);
    return sFailures == 0 ? 0 : 1;
}
