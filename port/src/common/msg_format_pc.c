/* The game's messages as printf formats, safely (port/include/port/msg_format.h). */
#include "port/msg_format.h"

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "port/port_text.h"

#define FIT_MAX 0x1000 /* (the longest message the game fills in is under 0x400) */

/* the conversion at s ('%'): its length, its letter in *letter and, without any size letters (l, h), itself in out
 * (at least 12 letters), with a STAR_ bit for each '*' in it (a number the call gives, before the value itself: the
 * storytellers' "%.*s"); 0 when it is none this reads */
enum { STAR_WIDTH = 1, STAR_PRECISION = 2 };
static size_t conversionAt(const char* s, char* letter, char* out, int* stars) {
    size_t i = 1, n = 0, digits = 0;
    *stars = 0;
    out[n++] = '%';
    while (s[i] != '\0' && strchr("-+ #0", s[i]) != NULL) {
        if (n > 4) {
            return 0;
        }
        out[n++] = s[i++];
    }
    if (s[i] == '*') {
        *stars |= STAR_WIDTH;
        out[n++] = s[i++];
    }
    for (; !(*stars & STAR_WIDTH) && s[i] >= '0' && s[i] <= '9'; digits++) {
        if (digits == 2) {
            return 0; /* (a width of a hundred and more: no message's) */
        }
        out[n++] = s[i++];
    }
    if (s[i] == '.') {
        out[n++] = s[i++];
        if (s[i] == '*') {
            *stars |= STAR_PRECISION;
            out[n++] = s[i++];
        }
        for (digits = 0; !(*stars & STAR_PRECISION) && s[i] >= '0' && s[i] <= '9'; digits++) {
            if (digits == 2) {
                return 0;
            }
            out[n++] = s[i++];
        }
    }
    while (s[i] == 'l' || s[i] == 'h') {
        i++;
    }
    if (s[i] == '\0' || strchr("diuxXcsfgeFGE", s[i]) == NULL) {
        return 0;
    }
    *letter = s[i];
    out[n++] = s[i++];
    out[n] = '\0';
    return i;
}

static int fits(char letter, char kind) {
    switch (letter) {
    case 's': return kind == 's' || kind == 'w';
    case 'f': case 'F': case 'g': case 'G': case 'e': case 'E': return kind == 'f';
    default: return kind == 'i' || kind == 'w';
    }
}

/* whether the call's next arguments are a conversion's: its '*' numbers, each no more than a written one can be (a text's
 * precision can be any: it ends where the text does), then its value; how many they are in *used */
static int argsFit(char letter, int stars, const char* kinds, const uintptr_t* words, size_t arg, size_t* used) {
    const size_t args = strlen(kinds), first = arg;
    int star;
    for (star = STAR_WIDTH; star <= STAR_PRECISION; star <<= 1) {
        if (!(stars & star)) {
            continue;
        }
        if (arg >= args || !fits('d', kinds[arg])) {
            return 0;
        }
        if (words != NULL && !(star == STAR_PRECISION && letter == 's')) {
            const int v = (int)words[arg];
            if (v > 99 || (v < -99 && star == STAR_WIDTH)) {
                return 0;
            }
        }
        arg++;
    }
    if (arg >= args || !fits(letter, kinds[arg]) ||
        (letter == 's' && kinds[arg] == 'w' && words != NULL && words[arg] < 0x10000)) {
        return 0;
    }
    *used = arg + 1 - first;
    return 1;
}

/* words: the values of the number and text arguments, in order (NULL: not known); one used as a text must be able to
 * be one */
static void fit(char* out, size_t size, const char* kinds, const uintptr_t* words, const char* fmt) {
    size_t n = 0, arg = 0;
    while (*fmt != '\0' && n + 1 < size) {
        char conv[16], letter;
        size_t len, k, used;
        int stars;
        if (*fmt != '%') {
            out[n++] = *fmt++;
            continue;
        }
        if (fmt[1] == '%') {
            len = 0;
            fmt++; /* (one of the two: the other is written below) */
        } else {
            len = conversionAt(fmt, &letter, conv, &stars);
        }
        if (len != 0 && argsFit(letter, stars, kinds, words, arg, &used)) {
            k = strlen(conv);
            if (n + k >= size) {
                break;
            }
            memcpy(out + n, conv, k);
            n += k;
            fmt += len;
            arg += used;
            continue;
        }
        if (n + 2 >= size) {
            break;
        }
        out[n++] = '%';
        out[n++] = '%';
        fmt++;
    }
    out[n] = '\0';
}

void portMsgFit(char* out, size_t size, const char* kinds, const char* fmt) {
    if (size > 0) {
        fit(out, size, kinds, NULL, fmt);
    }
}

int portMsgPrintf(char* buf, size_t size, const char* kinds, const char* fmt, ...) {
    char fitted[FIT_MAX];
    uintptr_t words[16] = {0};
    va_list args;
    size_t i;
    int n;
    if (fmt == NULL || size == 0) {
        return 0;
    }
    if (size == (size_t)-1) {
        size = FIT_MAX * 2;
    }
    va_start(args, fmt);
    for (i = 0; kinds[i] != '\0' && i < 16; i++) {
        switch (kinds[i]) {
        case 's': words[i] = (uintptr_t)va_arg(args, const char*); break;
        case 'f': (void)va_arg(args, double); break;
        case 'w': words[i] = (uintptr_t)va_arg(args, uint64_t); break;
        default: words[i] = (uintptr_t)va_arg(args, int); break;
        }
    }
    va_end(args);
    fit(fitted, sizeof(fitted), kinds, words, fmt);
    va_start(args, fmt);
    n = vsnprintf(buf, size, fitted, args);
    va_end(args);
    return n < 0 ? 0 : (size_t)n >= size ? (int)size - 1 : n;
}

void portMsgAdd(char* buf, size_t size, int add, const char* msg) {
    size_t at = 0, n = strlen(msg);
    while (add && at < size && buf[at] != '\0') {
        at++;
    }
    if (at >= size) {
        return;
    }
    if (n > size - 1 - at) {
        n = size - 1 - at;
        while (n > 0 && ((unsigned char)msg[n] & 0xC0) == 0x80) {
            n--; /* (UTF-8's second and later bytes; a disc's own messages always fit) */
        }
    }
    memcpy(buf + at, msg, n);
    buf[at + n] = '\0';
}

const char* portMsgPlain(const char* msg) {
    static char* sRing[32];
    static unsigned sAt;
    char** slot;
    char* copy;
    size_t i, n = 0;
    if (msg == NULL || strstr(msg, "%%") == NULL) {
        return msg != NULL ? msg : "";
    }
    copy = (char*)malloc(strlen(msg) + 1);
    if (copy == NULL) {
        return msg;
    }
    for (i = 0; msg[i] != '\0'; i++) {
        copy[n++] = msg[i];
        if (msg[i] == '%' && msg[i + 1] == '%') {
            i++;
        }
    }
    copy[n] = '\0';
    slot = &sRing[sAt++ % (sizeof(sRing) / sizeof(sRing[0]))];
    free(*slot);
    *slot = copy;
    portTextCopied(copy, msg, NULL);
    return copy;
}
