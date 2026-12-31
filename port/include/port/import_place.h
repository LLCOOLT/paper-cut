/* Where a file picked on iPhone or iPad goes in the app's folder (port/ios/ios_app.m importIntoDocuments). The picker's
 * copy has the name the player gave it, and two discs often have the same one ("Paper Mario.iso", the US and the
 * Japanese game): the second took the first one's place, and that game was gone from the library without a word. A file
 * there is never replaced: the very same file is used as it is, any other keeps its place and the new one gets a free
 * name ("Paper Mario (2).iso"). Header-only plain C: tests/port/import_place_test.c. */
#ifndef PORT_IMPORT_PLACE_H
#define PORT_IMPORT_PLACE_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>

enum {
    PORT_IMPORT_NONE,  /* left where it is (there already itself; too long a path; a thousand of that name) */
    PORT_IMPORT_FREE,  /* out is free: the copy to be moved there */
    PORT_IMPORT_THERE, /* out is that very file, there already: the copy isn't needed */
};

/* both are files of the same size and contents (two different discs part at their first bytes: only the same one is read
 * whole) */
static inline int portImportSame(const char* a, const char* b) {
    enum { PIECE = 1 << 20 };
    struct stat sa, sb;
    FILE *fa, *fb;
    char* room;
    int same = 0;
    if (stat(a, &sa) != 0 || stat(b, &sb) != 0 || (sa.st_mode & S_IFMT) != S_IFREG || (sb.st_mode & S_IFMT) != S_IFREG ||
        sa.st_size != sb.st_size) {
        return 0;
    }
    fa = fopen(a, "rb");
    fb = fopen(b, "rb");
    room = (char*)malloc(2 * (size_t)PIECE);
    if (fa != NULL && fb != NULL && room != NULL) {
        size_t na, nb, first = 4096; /* (a small first piece: another disc is told at once) */
        do {
            na = fread(room, 1, first, fa);
            nb = fread(room + PIECE, 1, first, fb);
            same = na == nb && memcmp(room, room + PIECE, na) == 0;
            first = PIECE;
        } while (same && na > 0);
        same = same && !ferror(fa) && !ferror(fb);
    }
    free(room);
    if (fa != NULL) {
        fclose(fa);
    }
    if (fb != NULL) {
        fclose(fb);
    }
    return same;
}

static inline int portImportPlace(const char* src, const char* dir, char* out, size_t size) {
    const char* name = strrchr(src, '/') != NULL ? strrchr(src, '/') + 1 : src;
    const char* ext = strrchr(name, '.');
    struct stat own;
    int n;
    if (ext == NULL || ext == name) {
        ext = name + strlen(name);
    }
    if (stat(src, &own) != 0) {
        return PORT_IMPORT_NONE;
    }
    for (n = 1; name[0] != '\0' && n < 1000; n++) {
        struct stat s;
        const int len = n == 1 ? snprintf(out, size, "%s/%s", dir, name)
                               : snprintf(out, size, "%s/%.*s (%d)%s", dir, (int)(ext - name), name, n, ext);
        if (len < 0 || (size_t)len >= size) {
            break;
        }
        if (stat(out, &s) != 0) {
            return PORT_IMPORT_FREE;
        }
        if (own.st_ino != 0 && s.st_ino == own.st_ino && s.st_dev == own.st_dev) {
            break; /* (src is that file itself, by another path: it's in place, and never "the copy") */
        }
        if (portImportSame(src, out)) {
            return PORT_IMPORT_THERE;
        }
    }
    return PORT_IMPORT_NONE;
}

#endif
