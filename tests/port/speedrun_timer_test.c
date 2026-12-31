/* The Speedrun timer's kept numbers when a run is started over, or its splits asked for again, before its end
 * (practice_pc.c and splits_lss_pc.c as they are, the rest of the game a stub each: stub_undefined.py):
 *
 *   speedrun_timer_test <a folder it may write in> */
#include "port/practice.h"
#include "port/settings.h"
#include "driver/swdrv.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#define makeFolder(p) _mkdir(p)
#else
#include <sys/stat.h>
#define makeFolder(p) mkdir(p, 0755)
#endif

static int sFailures, sChecks;
#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        sChecks++;                                                                                                     \
        if (!(c)) {                                                                                                    \
            sFailures++;                                                                                               \
            printf("%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c);                                               \
        }                                                                                                              \
    } while (0)

/* the settings, the clock and the files the two sources use */
static struct {
    const char* key;
    int value;
} sSettings[32];

int* portSettingsDeclare(const char* key, int defaultValue, int min, int max) {
    int i;
    for (i = 0; i < 32; i++) {
        if (sSettings[i].key == NULL) {
            sSettings[i].key = key;
            sSettings[i].value = defaultValue;
        }
        if (strcmp(sSettings[i].key, key) == 0) {
            return &sSettings[i].value;
        }
    }
    return NULL;
}

s32 swByteGet(s32 id) { /* (the story's step: it stays) */
    return 0;
}

static double sNow = 100.0;

double portHostSeconds(void) {
    return sNow;
}

FILE* portFopen(const char* path, const char* mode) {
    return fopen(path, mode);
}

static int sHeld; /* another program has the kept times' file */
static void (*sOwed)(void);

FILE* portKeptOpen(const char* path, const char* mode, int* read) {
    *read = !sHeld;
    return sHeld ? NULL : fopen(path, mode);
}

void portRecordOwedDevice(void (*again)(void)) {
    sOwed = again;
}

int portPathKind(const char* path) {
    FILE* f = fopen(path, "rb");
    if (f != NULL) {
        fclose(f);
    }
    return f != NULL;
}

FILE* portFileWriteOpen(const char* path, const char* mode) {
    return fopen(path, mode);
}

int portFileWriteClose(FILE* f, const char* path) {
    return fclose(f) == 0;
}

int portMkdir(const char* path) {
    return makeFolder(path);
}

int portFieldRate(void) {
    return 60;
}

void portLiveSplitSend(const char* command) {
}

static void put(const char* path, const char* text) {
    FILE* f = fopen(path, "wb");
    CHECK(f != NULL);
    if (f != NULL) {
        fputs(text, f);
        fclose(f);
    }
}

/* the best segment kept for a split of the category's list (real time), -1 none; its attempts too */
static double gold(const char* dir, const char* file, int split, int* attempts) {
    char path[1024], line[256];
    double best = -1.0;
    FILE* f;
    *attempts = 0;
    snprintf(path, sizeof(path), "%s/splits/%s", dir, file);
    f = fopen(path, "r");
    while (f != NULL && fgets(line, sizeof(line), f) != NULL) {
        int at;
        double a, b, c, d;
        sscanf(line, "attempts %d", attempts);
        if (sscanf(line, "seg %d %lf %lf %lf %lf", &at, &a, &b, &c, &d) == 5 && at == split) {
            best = d;
        }
    }
    if (f != NULL) {
        fclose(f);
    }
    return best;
}

/* a whole run of n splits, each this long */
static void run(int n, double each) {
    portTimerStart();
    for (; n > 0; n--) {
        sNow += each;
        portTimerSplit();
    }
}

/* the personal best at a split (real time) */
static double best(const char* dir, const char* file, int split) {
    char path[1024], line[256];
    double pb = -1.0;
    FILE* f;
    snprintf(path, sizeof(path), "%s/splits/%s", dir, file);
    f = fopen(path, "r");
    while (f != NULL && fgets(line, sizeof(line), f) != NULL) {
        int at;
        double a;
        if (sscanf(line, "seg %d %*lf %lf", &at, &a) == 2 && at == split) {
            pb = a;
        }
    }
    if (f != NULL) {
        fclose(f);
    }
    return pb;
}

int main(int argc, char** argv) {
    static char user[1100];
    char path[1200];
    const char* customFile;
    char custom[64];
    int attempts, *category;
    if (argc < 2) {
        return 2;
    }
    makeFolder(argv[1]);
    snprintf(user, sizeof(user), "TTYD_USER_DIR=%s", argv[1]);
    putenv(user);
    snprintf(path, sizeof(path), "%s/splits.txt", argv[1]);
    put(path, "26 First\n40 Second\n60 Third\n");
    portPracticeDeclare();
    category = portSettingsDeclare("split_category", 0, 0, 2);
    *category = 2;
    portSplitsReload();
    customFile = strrchr(portSplitsFilePath(), '/') + 1;
    snprintf(custom, sizeof(custom), "%.*s.txt", (int)strlen(customFile) - 4, customFile);
    snprintf(path, sizeof(path), "%s/splits/%s", argv[1], custom);
    remove(path);

    /* a run started over before its end: its best segments are kept, in its own category */
    portTimerStart();
    sNow += 10.0;
    portTimerSplit();
    sNow += 20.0;
    portTimerSplit();
    portTimerStart();
    CHECK(gold(argv[1], custom, 0, &attempts) == 10.0 && attempts == 1);
    CHECK(gold(argv[1], custom, 1, &attempts) == 20.0);
    CHECK(portSplitTime(0) < 0.0 && portSplitNext() == 0);

    /* another category chosen during a run: still that run's */
    sNow += 5.0;
    portTimerSplit();
    *category = 0;
    portTimerStart();
    CHECK(gold(argv[1], custom, 0, &attempts) == 5.0 && attempts == 2);
    CHECK(portSplitCategory() == 0);
    portTimerReset();
    *category = 2;

    /* splits.txt read again during a run: the splits made stay made */
    portTimerStart();
    sNow += 30.0;
    portTimerSplit();
    portSplitsReload();
    CHECK(portSplitNext() == 1 && portSplitRealTime(0) == 30.0);
    portTimerReset();
    portSplitsReload(); /* (and is once the run is over) */
    CHECK(portSplitCount() == 3 && portSplitNext() == 0);

    /* splits.txt changed by hand: a name put right keeps every time, one more split keeps the others' */
    {
        char before[1200], list[1100];
        double was[3], golds[3];
        int i;
        snprintf(list, sizeof(list), "%s/splits.txt", argv[1]);
        snprintf(before, sizeof(before), "%s/splits/%.*s (before).txt", argv[1], (int)strlen(custom) - 4, custom);
        remove(before);
        run(3, 15.0);
        for (i = 0; i < 3; i++) {
            was[i] = best(argv[1], custom, i);
            golds[i] = gold(argv[1], custom, i, &attempts);
        }
        CHECK(was[2] == 45.0 && portSplitsBest() >= 0.0);
        portTimerReset();
        put(list, "26 First\n40 The second\n60 Third\n");
        portSplitsReload();
        CHECK(portSplitsBest() >= 0.0);
        run(1, 100.0);
        portTimerStart(); /* (one split, then over again) */
        CHECK(best(argv[1], custom, 1) == was[1] && best(argv[1], custom, 2) == was[2]);
        CHECK(gold(argv[1], custom, 0, &attempts) == golds[0] && gold(argv[1], custom, 2, &attempts) == golds[2]);
        CHECK(portPathKind(before) == 0);
        portTimerReset();
        put(list, "26 First\n40 The second\n50 Between\n60 Third\n");
        portSplitsReload();
        run(1, 100.0);
        portTimerStart();
        CHECK(best(argv[1], custom, 1) == was[1] && best(argv[1], custom, 2) < 0.0 && best(argv[1], custom, 3) == was[2]);
        CHECK(gold(argv[1], custom, 1, &attempts) == golds[1] && gold(argv[1], custom, 3, &attempts) < 0.0);
        CHECK(portPathKind(before) == 1); /* (the last segment's best was another segment's) */

        /* attempts made while another program has the file: they wait for the times before, and go in with them */
        i = attempts;
        sHeld = 1;
        run(1, 1.0);
        portTimerStart();
        run(1, 2.0);
        portTimerStart();
        sHeld = 0;
        CHECK(best(argv[1], custom, 3) == was[2] && gold(argv[1], custom, 0, &attempts) == golds[0] && attempts == i);
        CHECK(sOwed != NULL);
        if (sOwed != NULL) {
            sOwed();
        }
        CHECK(gold(argv[1], custom, 0, &attempts) == 1.0 && attempts == i + 4 && best(argv[1], custom, 3) == was[2]);
    }
    printf("speedrun_timer_test: %d checks, %d failed\n", sChecks, sFailures);
    return sFailures != 0;
}
