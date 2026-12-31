/* A file of the game that can't be read: what both backends share (port/include/port/disc_error.h). */
#include "port/disc_error.h"
#include "port/platform.h" /* portThreadIsMain */
#include <dolphin/dvd.h>
#include <dolphin/os.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int sUp, sAsks;
static char sFile[64];

void portDiscReadFailed(const char* file) {
    if (sUp) {
        return;
    }
    snprintf(sFile, sizeof(sFile), "%s", file != NULL ? file : "");
    sUp = 1;
    sAsks++;
    printf("[disc] can't read %s: the game waits for an answer\n", sFile);
    fflush(stdout);
}

int portDiscErrorUp(void) {
    return sUp;
}

const char* portDiscErrorFile(void) {
    return sFile;
}

int portDiscErrorAsks(void) {
    return sAsks;
}

void portDiscErrorAgain(void) {
    if (sUp) {
        sUp = 0;
        printf("[disc] %s: tried again\n", sFile);
        fflush(stdout);
    }
}

void portDiscErrorYield(void) {
    if (sUp && portThreadIsMain()) {
        portDiscErrorHold();
    }
}

int portDiscReadAsking(const char* file, struct DVDFileInfo* info, void* to, int size, int offset, int asks) {
    int result;
    while ((result = portDiscFailTest(file) ? DVD_RESULT_FATAL_ERROR : DVDRead(info, to, size, offset)) < 0 && asks-- > 0) {
        portDiscReadFailed(file);
        while (portDiscErrorUp()) {
            OSYieldThread();
        }
    }
    if (result < 0) {
        printf("[disc] %s: the game goes on without this piece of it\n", file);
        fflush(stdout);
    }
    return result;
}

int portDiscFailTest(const char* file) {
    static struct {
        char part[64];
        int left; /* -1: every one */
    } fails[4];
    static int count = -1;
    int i;
    if (count < 0) {
        const char* spec = getenv("TTYD_DISC_FAIL");
        count = 0;
        while (spec != NULL && *spec != '\0' && count < (int)(sizeof(fails) / sizeof(fails[0]))) {
            const size_t len = strcspn(spec, ","), part = strcspn(spec, ":,");
            if (part > 0 && part < len) {
                snprintf(fails[count].part, sizeof(fails[count].part), "%.*s", (int)part, spec);
                fails[count].left = atoi(spec + part + 1);
                fails[count].left = fails[count].left > 0 ? fails[count].left : -1;
                count++;
            }
            spec += len + (spec[len] == ',');
        }
    }
    for (i = 0; i < count; i++) {
        if (fails[i].left != 0 && strstr(file, fails[i].part) != NULL) {
            fails[i].left -= fails[i].left > 0;
            return 1;
        }
    }
    return 0;
}
