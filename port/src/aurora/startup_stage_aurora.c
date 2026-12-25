#include "port/startup_stage.h"

#include "port/platform.h"

#include <SDL3/SDL.h>
#include <stdio.h>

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

void portStartupNote(const char* what, unsigned long long ms) {
    char line[200];
    snprintf(line, sizeof(line), "[startup] %s: %llu ms", what, ms);
    printf("%s\n", line);
    fflush(stdout);
    portCrashLogLine(line);
}
