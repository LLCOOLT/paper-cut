/* The game's message table for makers_test.cpp: there once the game runs, not in the launcher. */
#include "driver/msgdrv.h"
#include "port/file_pc.h"
#include <stdio.h>
#include <string.h>

static MessageWork sWork;
MessageWork* msgw = &sWork;

int makersTextLoaded(int on) {
    sWork.entries[1].lookup = on ? (void*)&sWork : NULL;
    return on;
}

/* a file that is there but can't be read now (makers_test.cpp's sHeldByAnother): known until it has been read
   (port/file_write.h; without the second between two looks) */
static char sKept[8][512];
int portKeptHeld(const char* path) {
    int i;
    for (i = 0; i < 8; i++) {
        if (strcmp(sKept[i], path) == 0) {
            return 1;
        }
    }
    return 0;
}
FILE* portKeptOpen(const char* path, const char* mode, int* read) {
    FILE* f = portFopen(path, mode);
    int i;
    *read = f != NULL || portPathKind(path) == 0;
    for (i = 0; i < 8; i++) {
        if (*read ? strcmp(sKept[i], path) == 0 : sKept[i][0] == '\0' && !portKeptHeld(path)) {
            snprintf(sKept[i], sizeof(sKept[i]), "%s", *read ? "" : path);
        }
    }
    return f;
}
FILE* portFopenSoon(const char* path, const char* mode) { return portFopen(path, mode); }

/* what the pages tell the rest of the game, of which the test plays nothing */
void portUiAddPoster(void) {}
int portPm64Linked(void) { return 0; }
const char* portPlaceNameEnglish(const char* english) { return english; }
