/* The Tattle Log's own lists of foes tattled (Paper Cut's page, tattles_plus_aurora.c, and Paper Mario 64's bosses,
 * pm64_enemy_pc.c): each foe tattled in a game of its own, every one of them is kept to the last. Both files as they are,
 * the rest of the game a stub each (stub_undefined.py); a program for each game.
 *
 *   tattle_keys_test <a folder it may write in> */
#include TATTLES_PLUS_C /* (its list's own functions) */

#include "port/pm64_enemy.h"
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

#define FOES 48   /* (as many as the page can list) */
#define BOSSES 80 /* (more than there are) */

static const char* sUser;

const char* portSettingsUserPath(void) {
    return sUser;
}

FILE* portFopen(const char* path, const char* mode) {
    return fopen(path, mode);
}

FILE* portKeptOpen(const char* path, const char* mode, int* read) { /* (all of the test's files can be read) */
    *read = 1;
    return fopen(path, mode);
}

FILE* portFileWriteOpen(const char* path, const char* mode) {
    return fopen(path, mode);
}

int portFileWriteClose(FILE* f, const char* path) {
    return fclose(f) == 0;
}

static int lines(const char* name) {
    char path[1024], line[256];
    int n = 0;
    FILE* f;
    snprintf(path, sizeof(path), "%s/%s", sUser, name);
    f = fopen(path, "r");
    while (f != NULL && fgets(line, sizeof(line), f) != NULL) {
        n++;
    }
    if (f != NULL) {
        fclose(f);
    }
    return n;
}

int main(int argc, char** argv) {
    char text[1200];
    int i, failed = 0;
    if (argc < 2) {
        return 2;
    }
    sUser = argv[1];
    if (argc > 2) { /* a game: one more foe on each list */
        i = atoi(argv[2]);
        snprintf(text, sizeof(text), "raid Foe %d", i);
        failed = i < FOES && !(keyMark(text) && keyTattled(text));
        snprintf(text, sizeof(text), "Boss %d %X", i, i * 57);
        return failed || !(portPm64BossTattleMarkKey(text) && portPm64BossTattledKey(text));
    }
    makeFolder(sUser);
    for (i = 0; i < 2; i++) {
        snprintf(text, sizeof(text), "%s/%s", sUser, i ? "pm64_boss_tattles.txt" : "pc_tattles.txt");
        remove(text);
    }
    for (i = 0; i < BOSSES; i++) {
#ifdef _WIN32
        snprintf(text, sizeof(text), "\"\"%s\" \"%s\" %d\"", argv[0], sUser, i);
#else
        snprintf(text, sizeof(text), "\"%s\" \"%s\" %d", argv[0], sUser, i);
#endif
        if (system(text) != 0) {
            printf("game %d: its foes weren't kept\n", i + 1);
            failed++;
        }
    }
    for (i = 0; i < BOSSES; i++) { /* (every one still there) */
        snprintf(text, sizeof(text), "raid Foe %d", i);
        failed += i < FOES && !keyTattled(text);
        snprintf(text, sizeof(text), "Boss %d %X", i, i * 57);
        failed += !portPm64BossTattledKey(text);
    }
    if (lines("pc_tattles.txt") != FOES + 1 || lines("pm64_boss_tattles.txt") != BOSSES + 1) {
        printf("%d and %d lines\n", lines("pc_tattles.txt"), lines("pm64_boss_tattles.txt"));
        failed++;
    }
    printf("tattle_keys_test: %s\n", failed ? "FAILED" : "ok");
    return failed != 0;
}
