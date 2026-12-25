/* The remake's romfs found where the player left it (port/include/port/remake_find.h). Only stats and one folder's
 * listing: nothing of the remake is opened or read here. */
#include "port/remake_find.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#endif

#define FIND_PATH 1024
#define FIND_MAX 256 /* (folders in dir looked at: Documents holds a few, never thousands) */

#ifdef _WIN32
static int pathKind(const char* path) { /* 0 none, 1 a file, 2 a folder */
    wchar_t w[FIND_PATH + 8];
    DWORD a;
    if (MultiByteToWideChar(CP_UTF8, 0, path, -1, w, FIND_PATH + 8) <= 0) {
        return 0;
    }
    a = GetFileAttributesW(w);
    if (a == INVALID_FILE_ATTRIBUTES) {
        return 0;
    }
    return (a & FILE_ATTRIBUTE_DIRECTORY) ? 2 : 1;
}
#else
static int pathKind(const char* path) {
    struct stat st;
    if (stat(path, &st) != 0) {
        return 0;
    }
    return S_ISDIR(st.st_mode) ? 2 : 1;
}
#endif

static int kindIn(const char* dir, const char* rel) {
    char p[FIND_PATH];
    if (snprintf(p, sizeof(p), "%s/%s", dir, rel) >= (int)sizeof(p)) {
        return 0;
    }
    return pathKind(p);
}

int portRemakeIsRomfs(const char* dir) {
    if (dir == NULL || dir[0] == '\0' || pathKind(dir) != 2) {
        return 0;
    }
    if (kindIn(dir, "data/data_ui.elf.zst") == 1) {
        return 1;
    }
    return kindIn(dir, "sound") == 2 && kindIn(dir, "ui") == 2 && kindIn(dir, "character") == 2 &&
           kindIn(dir, "map") == 2;
}

static int byName(const void* a, const void* b) {
    return strcmp(*(const char* const*)a, *(const char* const*)b);
}

/* dir's folders' names (not hidden ones), malloc'd, sorted; their count */
static int listFolders(const char* dir, char** names, int max) {
    int n = 0;
#ifdef _WIN32
    wchar_t w[FIND_PATH + 8];
    char pattern[FIND_PATH + 4];
    WIN32_FIND_DATAW fd;
    HANDLE h;
    snprintf(pattern, sizeof(pattern), "%s/*", dir);
    if (MultiByteToWideChar(CP_UTF8, 0, pattern, -1, w, FIND_PATH + 8) <= 0) {
        return 0;
    }
    h = FindFirstFileW(w, &fd);
    if (h == INVALID_HANDLE_VALUE) {
        return 0;
    }
    do {
        char name[512];
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || fd.cFileName[0] == L'.' ||
            WideCharToMultiByte(CP_UTF8, 0, fd.cFileName, -1, name, sizeof(name), NULL, NULL) <= 0) {
            continue;
        }
        names[n] = (char*)malloc(strlen(name) + 1);
        if (names[n] != NULL) {
            memcpy(names[n++], name, strlen(name) + 1);
        }
    } while (n < max && FindNextFileW(h, &fd));
    FindClose(h);
#else
    DIR* d = opendir(dir);
    struct dirent* e;
    if (d == NULL) {
        return 0;
    }
    while (n < max && (e = readdir(d)) != NULL) {
        if (e->d_name[0] == '.' || kindIn(dir, e->d_name) != 2) {
            continue;
        }
        names[n] = (char*)malloc(strlen(e->d_name) + 1);
        if (names[n] != NULL) {
            memcpy(names[n++], e->d_name, strlen(e->d_name) + 1);
        }
    }
    closedir(d);
#endif
    qsort(names, (size_t)n, sizeof(names[0]), byName);
    return n;
}

int portRemakeFindIn(const char* dir, char* out, size_t size) {
    char* names[FIND_MAX];
    int n, i, found = 0;
    if (out == NULL || size == 0) {
        return 0;
    }
    out[0] = '\0';
    if (dir == NULL || dir[0] == '\0') {
        return 0;
    }
    n = listFolders(dir, names, FIND_MAX);
    for (i = 0; i < n; i++) {
        char p[FIND_PATH];
        if (!found && snprintf(p, sizeof(p), "%s/%s", dir, names[i]) < (int)sizeof(p)) {
            if (portRemakeIsRomfs(p)) {
                found = 1;
            } else {
                const size_t len = strlen(p);
                if (len + 7 < sizeof(p)) {
                    memcpy(p + len, "/romfs", 7);
                    found = portRemakeIsRomfs(p);
                }
            }
            if (found) {
                snprintf(out, size, "%s", p);
            }
        }
        free(names[i]);
    }
    return found;
}
