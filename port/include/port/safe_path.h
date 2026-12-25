/* Paths from other people's files (a mod's archive, a Riivolution XML, a patched disc's file table, a pack's list):
 * whether one stays inside the folder it is put under or read from, by the rules of every system, not only the one
 * this runs on (a pack is the same file everywhere). Plain C, so both halves of the port and the native tests
 * (tests/port/strangers_test.c) use the same rules. */
#ifndef PORT_SAFE_PATH_H
#define PORT_SAFE_PATH_H

#include <stddef.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

/* a name Windows opens a device by, whatever follows its first dot: CON, PRN, AUX, NUL, CONIN$, CONOUT$, COM0-9 and
 * LPT0-9 (and with a raised 1, 2 or 3) */
static inline int portPathDevice(const char* part, size_t len) {
    static const char* const kWhole[] = {"con", "prn", "aux", "nul", "conin$", "conout$"};
    char stem[8];
    size_t n = 0, i;
    while (n < len && part[n] != '.' && part[n] != ':') {
        n++;
    }
    while (n > 0 && part[n - 1] == ' ') {
        n--;
    }
    if (n < 3 || n > 7) {
        return 0;
    }
    for (i = 0; i < n; i++) {
        stem[i] = (char)(part[i] >= 'A' && part[i] <= 'Z' ? part[i] + 32 : part[i]);
    }
    stem[n] = '\0';
    for (i = 0; i < sizeof(kWhole) / sizeof(kWhole[0]); i++) {
        if (strcmp(stem, kWhole[i]) == 0) {
            return 1;
        }
    }
    if (strncmp(stem, "com", 3) != 0 && strncmp(stem, "lpt", 3) != 0) {
        return 0;
    }
    return (n == 4 && stem[3] >= '0' && stem[3] <= '9') ||
           (n == 5 && (unsigned char)stem[3] == 0xC2 &&
            ((unsigned char)stem[4] == 0xB9 || (unsigned char)stem[4] == 0xB2 || (unsigned char)stem[4] == 0xB3));
}

/* 1: the path, read under a folder, stays in it: relative, with / or \ between its parts, no part that is ".." or
 * that Windows reads as it (dots and spaces alone), no drive or stream (:), no device name, no control characters */
static inline int portPathInside(const char* path) {
    const char* p = path;
    if (path == NULL || *path == '\0' || *path == '/' || *path == '\\') {
        return 0;
    }
    for (;;) {
        size_t len = 0, dots = 0, other = 0;
        while (p[len] != '\0' && p[len] != '/' && p[len] != '\\') {
            const unsigned char c = (unsigned char)p[len++];
            if (c < 0x20 || c == ':') {
                return 0;
            }
            dots += c == '.';
            other += c != '.' && c != ' ';
        }
        if ((other == 0 && dots > 1) || portPathDevice(p, len)) {
            return 0;
        }
        p += len;
        if (*p == '\0') {
            return 1;
        }
        p++;
    }
}

/* 1: the path can be written under a folder on any system: inside it (above), '/' between its parts, and every part
 * a plain name that no system changes (none empty, "." or ending in a dot or a space, none of * ? " < > |) */
static inline int portPathPlain(const char* path) {
    const char* p = path;
    if (!portPathInside(path)) {
        return 0;
    }
    for (;;) {
        size_t len = 0;
        while (p[len] != '\0' && p[len] != '/') {
            if (strchr("\\*?\"<>|", p[len]) != NULL) {
                return 0;
            }
            len++;
        }
        if (len == 0 || p[len - 1] == '.' || p[len - 1] == ' ') {
            return 0;
        }
        p += len;
        if (*p == '\0') {
            return 1;
        }
        p++;
    }
}

#ifdef __cplusplus
}
#endif
#endif
