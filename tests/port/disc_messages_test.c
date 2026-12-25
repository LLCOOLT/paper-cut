/* disc_messages_test: every message of the game's own files filled in by the port's safe sprintf (msg_format.h) reads
 * byte for byte as plain sprintf writes it with the same good arguments. Run by tests/port/disc_messages_check.py on
 * the player's own discs: FILE... (each "id\0text\0..."); prints numbers and ids, never a text. Windows x64 only (an
 * argument of any kind is one 8 byte slot there). */
#include "port/msg_format.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void portTextCopied(const char* to, const char* from, const char* end) {
    (void)to;
    (void)from;
    (void)end;
}

#define ARGS 8
static int sMessages, sFilled, sStars, sCases, sFailed, sSkipped;

/* the next conversion as C reads it (not the port's reader): the arguments it takes added to kinds ('i', 's', 'f') */
static const char* next(const char* s, char* kinds, int* n) {
    static const char kLetters[] = "diouxXcsfFeEgGaApn";
    const char* p = strchr(s, '%');
    if (p == NULL) {
        return NULL;
    }
    p++;
    if (*p == '%') {
        return p + 1;
    }
    p += strspn(p, "-+ #0");
    if (*p == '*') {
        kinds[(*n)++] = '*', p++;
        sStars++;
    } else {
        p += strspn(p, "0123456789");
    }
    if (*p == '.') {
        p++;
        if (*p == '*') {
            kinds[(*n)++] = '*', p++;
            sStars++;
        } else {
            p += strspn(p, "0123456789");
        }
    }
    p += strspn(p, "hlLqjzt");
    if (*p == '\0' || strchr(kLetters, *p) == NULL) {
        return p; /* (letters after a '%': no conversion) */
    }
    kinds[(*n)++] = *p == 's' ? 's' : strchr("fFeEgGaA", *p) ? 'f' : strchr("pn", *p) ? '?' : 'i';
    return p + 1;
}

static void message(const char* file, const char* id, const char* text) {
    static const char* const kTexts[] = {"x", "", "a much longer name, 100% of it", "\xE3\x81\x82\xE3\x81\x84\xC3\xA9"};
    static const int kNumbers[] = {0, 7, -3, 12345678};
    static char want[0x4000], got[0x4000];
    char kinds[64] = {0};
    int n = 0, set, wide, i, odd = 0;
    const char* p = text;
    sMessages++;
    while (n < ARGS && p != NULL) {
        p = next(p, kinds, &n);
    }
    if (n == 0 || strcmp(id, "stg4_usu_136") == 0) { /* (a percentage before a word: printed as it is, by no sprintf) */
        return;
    }
    for (i = 0; i < n; i++) {
        odd |= kinds[i] == '?';
    }
    if (odd || n > ARGS || p != NULL) {
        printf("  not compared: %s %s (%s)\n", file, id, kinds);
        sSkipped++;
        return;
    }
    sFilled++;
    for (set = 0; set < 4; set++) {
        uint64_t a[ARGS] = {0};
        for (i = 0; i < n; i++) {
            double f = 1.5 * set;
            switch (kinds[i]) {
            case '*': a[i] = (uint64_t)(int64_t)(set * 3); break;
            case 's': a[i] = (uint64_t)(uintptr_t)kTexts[(set + i) % 4]; break;
            case 'f': memcpy(&a[i], &f, sizeof(f)); break;
            default: a[i] = (uint64_t)(int64_t)kNumbers[(set + i) % 4]; break;
            }
        }
        for (wide = 0; wide < 2; wide++) { /* (the C calls' kinds, then a script's words) */
            char k[ARGS + 1] = {0};
            int w, g;
            for (i = 0; i < n; i++) {
                k[i] = kinds[i] == 'f' ? 'f' : wide ? 'w' : kinds[i] == 's' ? 's' : 'i';
            }
            memset(want, 1, sizeof(want));
            memset(got, 1, sizeof(got));
            w = sprintf(want, text, a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7]);
            g = portMsgPrintf(got, (size_t)-1, k, text, a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7]);
            sCases++;
            if (w != g || memcmp(want, got, (size_t)w + 1) != 0) {
                printf("  DIFFERS: %s %s (%s)\n", file, id, k);
                sFailed++;
                return;
            }
        }
    }
}

int main(int argc, char** argv) {
    int i;
    for (i = 1; i < argc; i++) {
        FILE* f = fopen(argv[i], "rb");
        char *data, *p, *end;
        long size;
        if (f == NULL) {
            return 2;
        }
        fseek(f, 0, SEEK_END);
        size = ftell(f);
        rewind(f);
        data = (char*)calloc((size_t)size + 2, 1);
        if (fread(data, 1, (size_t)size, f) != (size_t)size) {
            return 2;
        }
        fclose(f);
        for (p = data, end = data + size; p < end && *p != '\0';) {
            const char* text = p + strlen(p) + 1;
            if (text >= end) {
                break;
            }
            message(argv[i], p, text);
            p = (char*)text + strlen(text) + 1;
        }
        free(data);
    }
    printf("disc_messages_test: %d files, %d messages, %d with something to fill in (%d '*'), %d cases, %d not "
           "compared, %d differ\n", argc - 1, sMessages, sFilled, sStars, sCases, sSkipped, sFailed);
    return sFailed != 0 || sSkipped != 0 || sFilled == 0;
}
