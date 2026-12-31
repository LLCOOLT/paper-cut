#include "port/startup_stage.h"

#include "port/boot_fail.h"
#include "port/platform.h"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static Uint64 sFirst, sLast;

void portStartupStage(const char* what) {
    char line[200];
    const Uint64 now = SDL_GetTicksNS();
    if (sFirst == 0) {
        sFirst = sLast = now;
    }
    snprintf(line, sizeof(line), "[startup] %s: +%llu ms, %llu ms in", what, (unsigned long long)((now - sLast) / 1000000ull),
             (unsigned long long)((now - sFirst) / 1000000ull));
    sLast = now;
    printf("%s\n", line);
    fflush(stdout);
    portCrashLogLine(line);
}

void portStartupNext(int stage) {
    const char* hold = getenv("TTYD_START_HOLD");
    portCrashBootStage(stage);
    if (hold != NULL && atoi(hold) == stage && strchr(hold, ':') != NULL) {
        const int secs = atoi(strchr(hold, ':') + 1);
        printf("[startup] test: held %d s while %s\n", secs, portBootStageName(stage));
        fflush(stdout);
        SDL_Delay((Uint32)secs * 1000u);
    }
}

void portStartupNote(const char* what, unsigned long long ms) {
    char line[200];
    snprintf(line, sizeof(line), "[startup] %s: %llu ms", what, ms);
    printf("%s\n", line);
    fflush(stdout);
    portCrashLogLine(line);
}
