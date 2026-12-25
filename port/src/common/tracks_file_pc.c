/* A linked game's tracks.txt when a later link has more music: port/include/port/tracks_file.h */
#include "port/tracks_file.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "port/file_write.h"
#include "port/file_pc.h"

static int lower(int c) {
    return c >= 'A' && c <= 'Z' ? c + 32 : c;
}

static int same(const char* a, const char* b, size_t n) {
    size_t i;
    for (i = 0; i < n; i++) {
        if (lower((unsigned char)a[i]) != lower((unsigned char)b[i])) {
            return 0;
        }
    }
    return 1;
}

static int ends(int c) {
    return c == '\0' || c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '=' || c == '#';
}

int portTracksFileNames(const char* text, const char* name) {
    const size_t n = strlen(name);
    const char* p = text;
    while (n > 0 && *p != '\0') {
        size_t w = 0;
        while (!ends((unsigned char)p[w])) {
            w++;
        }
        if (w == n && same(p, name, n)) {
            return 1;
        }
        p += w > 0 ? w : 1;
    }
    return 0;
}

int portTracksFileLine(const char* text, const char* key) {
    const size_t n = strlen(key);
    const char* p = text;
    int r = PORT_TRACKS_LINE_NONE;
    while (*p != '\0') {
        int off = 0;
        while (*p == ' ' || *p == '\t' || *p == '#') {
            off |= *p == '#';
            p++;
        }
        if (strlen(p) > n && same(p, key, n)) {
            const char* q = p + n;
            while (*q == ' ' || *q == '\t') {
                q++;
            }
            if (*q == '=') {
                q++;
                while (*q == ' ' || *q == '\t' || *q == '\r') {
                    q++;
                }
                if (!off || (*q != '\n' && *q != '\0')) {
                    return PORT_TRACKS_LINE_SAID;
                }
                r = PORT_TRACKS_LINE_BLANK;
            }
        }
        while (*p != '\0' && *p != '\n') {
            p++;
        }
        p += *p == '\n';
    }
    return r;
}

char* portTracksFileRead(const char* path) {
    FILE* f = portFopen(path, "rb");
    char* text = NULL;
    long size;
    if (f == NULL) {
        return NULL;
    }
    if (fseek(f, 0, SEEK_END) == 0 && (size = ftell(f)) >= 0 && fseek(f, 0, SEEK_SET) == 0 &&
        (text = (char*)malloc((size_t)size + 1)) != NULL) {
        if (fread(text, 1, (size_t)size, f) != (size_t)size) {
            free(text);
            text = NULL;
        } else {
            text[size] = '\0';
        }
    }
    fclose(f);
    return text;
}

int portTracksFileAdd(const char* path, const char* text, const char* add) {
    const size_t n = strlen(text);
    FILE* f = portFileWriteOpen(path, "wb");
    if (f == NULL) {
        return 0;
    }
    fwrite(text, 1, n, f);
    if (n > 0 && text[n - 1] != '\n') {
        fputc('\n', f);
    }
    fputs(add, f);
    return portFileWriteClose(f, path);
}
