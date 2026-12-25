/* The user folder a launcher gives (RecompLauncher's and Quiver's $RECOMPLAUNCHER_DATA/User, portable_aurora.c),
 * filled once from the folder the game used before it honoured that variable.
 *
 * 0.6.0 never read $RECOMPLAUNCHER_DATA: started by RecompLauncher or Quiver it kept its saves and settings where a
 * start of its own does (the system's folder for app data, SDL_GetPrefPath: ~/.local/share/ttyd on Linux,
 * %APPDATA%\ttyd on Windows, ~/Library/Application Support/ttyd on macOS; or User beside the program with
 * portable.txt). 0.7.0 moved the user folder to the launcher's data folder and brought nothing over, so an update
 * started with an empty one: no saves, no settings. Here, at the first start with that folder, everything the old
 * folder holds is brought in, and nothing either side has is ever lost:
 *  - a file only the old folder has: copied in;
 *  - the same file on both sides: nothing to do (a player who copied the folder over by hand);
 *  - different: the newer one is used (by its time). The launcher folder's copy loses whenever that folder holds no
 *    save yet (a 0.7.0 start that found nothing: its fresh settings.txt is newer, the player's own is wanted). The
 *    copy not used is kept in "Merge backup <date>" in the user folder (the old folder's under "old folder", the
 *    launcher folder's under "launcher folder"), and a memory card file not used also in Backups, where Saves >
 *    Restore a backup lists it.
 * The old folder is only read, never changed: 0.6.0 started again still finds everything there. Caches are
 * skipped (made again). Done once: .old_folder_merged.txt in the user folder says when and from where (not written
 * when a copy failed: tried again at the next start). $TTYD_OLD_USER_DIR stands for the old folder (tests). */
#include <SDL3/SDL_filesystem.h>
#include <SDL3/SDL_iostream.h>
#include <SDL3/SDL_stdinc.h>
#include <SDL3/SDL_time.h>
#include "port/file_pc.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MERGE_MARK ".old_folder_merged.txt"

/* a / at the end of dir (dir holds cap bytes) */
static void endSlash(char* dir, size_t cap) {
    const size_t n = strlen(dir);
    if (n > 0 && dir[n - 1] != '/' && dir[n - 1] != '\\' && n + 1 < cap) {
        dir[n] = '/';
        dir[n + 1] = '\0';
    }
}

/* whether a relative path is one to leave out: a cache of any kind (made again), this merge's own backups and mark */
static int skipped(const char* rel) {
    char low[1024];
    size_t i;
    for (i = 0; rel[i] != '\0' && i + 1 < sizeof(low); i++) {
        low[i] = (char)(rel[i] >= 'A' && rel[i] <= 'Z' ? rel[i] - 'A' + 'a' : rel[i]);
    }
    low[i] = '\0';
    /* (textures/_remake: the remake's art made on this device from the linked remake, made again too) */
    return strstr(low, "cache") != NULL || strstr(low, "_remake") != NULL || strncmp(low, "merge backup", 12) == 0 ||
           strcmp(low, MERGE_MARK) == 0 ||
           (i > 4 && strcmp(low + i - 4, ".tmp") == 0);
}

static int isFile(const char* path, SDL_PathInfo* info) {
    SDL_PathInfo own;
    SDL_PathInfo* p = info != NULL ? info : &own;
    return SDL_GetPathInfo(path, p) && p->type == SDL_PATHTYPE_FILE;
}

/* the same bytes in both files */
static int sameBytes(const char* a, const char* b, Sint64 size) {
    SDL_IOStream* x = SDL_IOFromFile(a, "rb");
    SDL_IOStream* y = SDL_IOFromFile(b, "rb");
    static char bufA[65536], bufB[65536];
    int same = x != NULL && y != NULL;
    while (same && size > 0) {
        const size_t want = size > (Sint64)sizeof(bufA) ? sizeof(bufA) : (size_t)size;
        same = SDL_ReadIO(x, bufA, want) == want && SDL_ReadIO(y, bufB, want) == want && memcmp(bufA, bufB, want) == 0;
        size -= (Sint64)want;
    }
    if (x != NULL) {
        SDL_CloseIO(x);
    }
    if (y != NULL) {
        SDL_CloseIO(y);
    }
    return same;
}

/* path's folder made (SDL makes the folders above it too) */
static void makeFolderOf(const char* path) {
    char dir[1200];
    char* cut;
    snprintf(dir, sizeof(dir), "%s", path);
    cut = strrchr(dir, '/');
    if (cut != NULL) {
        *cut = '\0';
        SDL_CreateDirectory(dir);
    }
}

/* from copied to to whole or not at all (a .tmp beside it, renamed over it). 1 copied */
static int copyWhole(const char* from, const char* to) {
    char tmp[1210];
    SDL_PathInfo a, b;
    int ok;
    makeFolderOf(to);
    snprintf(tmp, sizeof(tmp), "%s.tmp", to);
    ok = isFile(from, &a) && SDL_CopyFile(from, tmp) && isFile(tmp, &b) && b.size == a.size;
    if (ok && portRename(tmp, to) == 0) {
        return 1;
    }
    SDL_RemovePath(tmp);
    return 0;
}

/* whether the folder holds a memory card file or a save library file (*.gci anywhere but a skipped place) */
static int holdsSaves(const char* dir) {
    int count = 0, i, found = 0;
    /* (every name, the ending checked here: a pattern's * doesn't reach into the folders below) */
    char** names = SDL_GlobDirectory(dir, NULL, 0, &count);
    if (names == NULL) {
        return 0;
    }
    for (i = 0; i < count && !found; i++) {
        const size_t n = strlen(names[i]);
        found = n > 4 && SDL_strcasecmp(names[i] + n - 4, ".gci") == 0 && !skipped(names[i]);
    }
    SDL_free(names);
    return found;
}

/* a memory card file (<JAP|USA|EUR>/Card A/<name>.gci) not used: also into Backups/<region>/<name> <its date>.gci,
 * as the game's own backups are named (port/settings/features/saves.cpp), so Restore a backup lists it */
static void intoCardBackups(const char* userDir, const char* rel, const char* file, SDL_Time modified) {
    char region[8], name[512], to[1200];
    const char* card = strstr(rel, "/Card A/");
    size_t n;
    SDL_DateTime dt;
    if (card == NULL || card - rel != 3 || strchr(card + 8, '/') != NULL) {
        return;
    }
    memcpy(region, rel, 3);
    region[3] = '\0';
    snprintf(name, sizeof(name), "%s", card + 8);
    n = strlen(name);
    if (n < 5 || strcmp(name + n - 4, ".gci") != 0) {
        return;
    }
    name[n - 4] = '\0';
    SDL_TimeToDateTime(modified, &dt, true);
    snprintf(to, sizeof(to), "%sBackups/%s/%s %04d-%02d-%02d %02d.%02d.%02d.gci", userDir, region, name, dt.year,
             dt.month, dt.day, dt.hour, dt.minute, dt.second);
    if (!isFile(to, NULL) && copyWhole(file, to)) {
        printf("[user folder] %s: also in Saves > Restore a backup (%s)\n", rel, to);
    }
}

void portUserFolderMergeOld(const char* oldDirIn, const char* userDirIn) {
    char oldDir[1100], userDir[1100], mark[1200], backup[1200], stamp[40];
    char from[1200], to[1200], aside[1300];
    char** names;
    int count = 0, i, destSaves, failed = 0, copied = 0, same = 0, replaced = 0, kept = 0;
    SDL_PathInfo info, a, b;
    SDL_Time now;
    SDL_DateTime dt;
    FILE* f;
    if (oldDirIn == NULL || oldDirIn[0] == '\0' || userDirIn == NULL || userDirIn[0] == '\0') {
        return;
    }
    snprintf(oldDir, sizeof(oldDir), "%s", oldDirIn);
    snprintf(userDir, sizeof(userDir), "%s", userDirIn);
    endSlash(oldDir, sizeof(oldDir));
    endSlash(userDir, sizeof(userDir));
    snprintf(mark, sizeof(mark), "%s%s", userDir, MERGE_MARK);
    if (isFile(mark, NULL)) {
        return; /* (done before) */
    }
    if (strncmp(userDir, oldDir, strlen(oldDir)) == 0 || strncmp(oldDir, userDir, strlen(userDir)) == 0) {
        return; /* (one in the other, or the same: nothing to bring) */
    }
    SDL_GetCurrentTime(&now);
    SDL_TimeToDateTime(now, &dt, true);
    snprintf(stamp, sizeof(stamp), "%04d-%02d-%02d %02d.%02d.%02d", dt.year, dt.month, dt.day, dt.hour, dt.minute,
             dt.second);
    snprintf(backup, sizeof(backup), "%sMerge backup %s/", userDir, stamp);
    destSaves = holdsSaves(userDir);
    names = SDL_GetPathInfo(oldDir, &info) && info.type == SDL_PATHTYPE_DIRECTORY
                ? SDL_GlobDirectory(oldDir, NULL, 0, &count)
                : NULL;
    for (i = 0; names != NULL && i < count; i++) {
        char rel[1024];
        size_t k;
        /* (/ between the parts: Windows' glob gives \, the folders below and the card's place are found by /) */
        snprintf(rel, sizeof(rel), "%s", names[i]);
        for (k = 0; rel[k] != '\0'; k++) {
            rel[k] = rel[k] == '\\' ? '/' : rel[k];
        }
        if (skipped(rel)) {
            continue;
        }
        snprintf(from, sizeof(from), "%s%s", oldDir, rel);
        if (!isFile(from, &a)) {
            continue; /* (a folder: its files come one by one) */
        }
        snprintf(to, sizeof(to), "%s%s", userDir, rel);
        if (!isFile(to, &b)) {
            if (copyWhole(from, to)) {
                copied++;
            } else {
                failed++;
                printf("[user folder] %s: NOT copied (%s)\n", rel, SDL_GetError());
            }
        } else if (a.size == b.size && sameBytes(from, to, (Sint64)a.size)) {
            same++;
        } else if (!destSaves || a.modify_time > b.modify_time) {
            /* the old folder's: the launcher folder's copy kept aside first, else nothing replaced */
            snprintf(aside, sizeof(aside), "%slauncher folder/%s", backup, rel);
            if (copyWhole(to, aside) && copyWhole(from, to)) {
                intoCardBackups(userDir, rel, aside, b.modify_time);
                replaced++;
                printf("[user folder] %s: the old folder's copy used (%s); the launcher folder's kept in %s\n", rel,
                       destSaves ? "newer" : "the launcher folder had no save yet", aside);
            } else {
                failed++;
                printf("[user folder] %s: NOT replaced (%s)\n", rel, SDL_GetError());
            }
        } else {
            /* the launcher folder's (newer): the old folder's copy kept aside */
            snprintf(aside, sizeof(aside), "%sold folder/%s", backup, rel);
            if (copyWhole(from, aside)) {
                intoCardBackups(userDir, rel, aside, a.modify_time);
                kept++;
                printf("[user folder] %s: the launcher folder's newer copy kept; the old folder's in %s\n", rel, aside);
            } else {
                failed++;
                printf("[user folder] %s: the old folder's copy NOT kept aside (%s)\n", rel, SDL_GetError());
            }
        }
    }
    if (names != NULL) {
        SDL_free(names);
    }
    printf("[user folder] the launcher's folder %s: %d file(s) brought from the old folder %s, %d already the same, "
           "%d replaced by the old folder's, %d newer kept, %d failed%s\n",
           userDir, copied, oldDir, same, replaced, kept, failed,
           failed != 0 ? " (tried again at the next start)" : "");
    fflush(stdout);
    if (failed != 0) {
        return;
    }
    makeFolderOf(mark);
    f = portFopen(mark, "w");
    if (f != NULL) {
        fprintf(f,
                "Paper Cut brought its saves and settings here on %s from the folder it used before\n"
                "(%s): %d copied, %d already the same, %d different (the copies not used are in \"Merge backup %s\").\n"
                "That folder was left as it was. Delete this file to bring it over again.\n",
                stamp, oldDir, copied, same, replaced + kept, stamp);
        fclose(f);
    }
}
