/* strangers_test: the small rules for what comes from other people's files. Paths kept inside a folder on every
 * system (port/include/port/safe_path.h), a mod's or a pack's messages as printf formats and names as plain text
 * (msg_format.h), and tags taken out of names (name_clean.h). Run it with -fsanitize=address to see the memory. */
#include "port/msg_format.h"
#include "port/name_clean.h"
#include "port/safe_path.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int sFailures, sChecks;
#define CHECK(c)                                                                  \
    do {                                                                          \
        sChecks++;                                                                \
        if (!(c)) {                                                               \
            sFailures++;                                                          \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); \
        }                                                                         \
    } while (0)

/* (port_text.c's: the Japanese table, not in this test) */
void portTextCopied(const char* to, const char* from, const char* end) {
    (void)to;
    (void)from;
    (void)end;
}

static void testPaths(void) {
    static const char* const kGood[] = {"a.tpl",       "files/msg/US/global.txt", "a b/c.d.e",  "...a/b",
                                        ".hidden",     "console/x",               "com/x",      "com10",
                                        "nullify.txt", "\xE3\x81\x82/\xC3\xA9.txt", "lpt",      "icon.bin"};
    static const char* const kOut[] = {"",           "/etc/x",    "\\x",        "\\\\host\\share", "..",       "../x",
                                       "..\\x",      "a/../../x", "a\\..\\..\\x", "a/..",        "C:x",      "C:/x",
                                       "c:\\x",      "a/C:/x",    "a.txt:s",    ".. /x",          "a/.. ./x", "a/...",
                                       "NUL",        "nul.txt",   "a/Con",      "aux .b",         "COM1.txt", "lpt9",
                                       "com\xC2\xB9", "CONIN$",   "a\nb",       "a/\x01"};
    static const char* const kNotPlain[] = {"a\\b", "a//b", "a/", "./a", "a/.", "a./b", "a /b", "a?", "a*", "a|b", "<a>", "a\""};
    size_t i;
    CHECK(!portPathInside(NULL) && !portPathPlain(NULL));
    for (i = 0; i < sizeof(kGood) / sizeof(kGood[0]); i++) {
        if (!portPathInside(kGood[i]) || !portPathPlain(kGood[i])) {
            fprintf(stderr, "refused: %s\n", kGood[i]);
            CHECK(0);
        }
    }
    for (i = 0; i < sizeof(kOut) / sizeof(kOut[0]); i++) {
        if (portPathInside(kOut[i]) || portPathPlain(kOut[i])) {
            fprintf(stderr, "let through: %s\n", kOut[i]);
            CHECK(0);
        }
    }
    for (i = 0; i < sizeof(kNotPlain) / sizeof(kNotPlain[0]); i++) {
        if (portPathPlain(kNotPlain[i])) {
            fprintf(stderr, "written as it is: %s\n", kNotPlain[i]);
            CHECK(0);
        }
    }
    CHECK(portPathInside("./a") && portPathInside("a\\b")); /* (read from a mod's folder: a Windows author's) */
}

static int fitIs(const char* kinds, const char* fmt, const char* want) {
    char out[256];
    portMsgFit(out, sizeof(out), kinds, fmt);
    if (strcmp(out, want) != 0) {
        fprintf(stderr, "'%s' (%s): '%s', not '%s'\n", fmt, kinds, out, want);
        return 0;
    }
    return 1;
}

static void testMessages(void) {
    char small[8], buf[64];
    const char* volatile hostile = "%s%s%n%x";
    /* the game's own: as they are */
    CHECK(fitIs("s", "You got %s!", "You got %s!"));
    CHECK(fitIs("si", "%s: %3d", "%s: %3d"));
    CHECK(fitIs("i", "%04d%%", "%04d%%"));
    CHECK(fitIs("i", "%ld", "%d"));
    CHECK(fitIs("f", "%.2f", "%.2f"));
    CHECK(fitIs("w", "%d", "%d"));
    CHECK(fitIs("ws", "%.*s", "%.*s"));
    CHECK(fitIs("www", "tale %.*s for %d", "tale %.*s for %d"));
    CHECK(fitIs("iii", "%*.*d", "%*.*d"));
    CHECK(fitIs("iis", "%-*.*s!", "%-*.*s!"));
    /* more than the call has, or another kind: letters */
    CHECK(fitIs("", "50% stronger", "50%% stronger"));
    CHECK(fitIs("", "%s", "%%s"));
    CHECK(fitIs("i", "%s", "%%s"));
    CHECK(fitIs("s", "%d", "%%d"));
    CHECK(fitIs("i", "%d %d", "%d %%d"));
    CHECK(fitIs("i", "%n%d", "%%n%d"));
    CHECK(fitIs("i", "%*d", "%%*d"));
    CHECK(fitIs("i", "%9999d", "%%9999d"));
    CHECK(fitIs("s", "%1$s", "%%1$s"));
    CHECK(fitIs("i", "100%", "100%%"));
    /* the result in its buffer */
    memset(small, 'z', sizeof(small));
    CHECK(portMsgPrintf(small, sizeof(small), "s", "%s", "a badge's very long name") == 7 && strcmp(small, "a badge") == 0);
    CHECK(MSG_SPRINTF(small, "%s %d", "HP", 12345678) == 7 && strcmp(small, "HP 1234") == 0);
    CHECK(MSG_SPRINTF(buf, "%s has %d%%", "Goombella", 5) > 0 && strcmp(buf, "Goombella has 5%") == 0);
    CHECK(MSG_SPRINTF(buf, hostile, "x") > 0 && strcmp(buf, "x%s%n%x") == 0);
    CHECK(MSG_SPRINTF(buf, hostile) > 0 && strcmp(buf, "%s%s%n%x") == 0);
    CHECK(MSG_SPRINTF_N(buf, sizeof(buf), "%d", 7) == 1 && strcmp(buf, "7") == 0);
    CHECK(MSG_SPRINTF(buf, NULL) == 0);
    /* the storytellers' shape: a length, a text not ended there, a price, all a script's words */
    {
        const char* const tale = "Koopa Troop|more";
        const long long len = 11, price = 30;
        const long long at = (long long)(size_t)tale;
        CHECK(MSG_SPRINTF(buf, "The tale of\n%.*s\nfor %d", len, at, price) > 0 &&
              strcmp(buf, "The tale of\nKoopa Troop\nfor 30") == 0);
        CHECK(MSG_SPRINTF(buf, "The tale of\n%.*s\nbefore", len, at) > 0 &&
              strcmp(buf, "The tale of\nKoopa Troop\nbefore") == 0);
        /* a length out of all bounds: the text, as much as there is room for */
        CHECK(MSG_SPRINTF(buf, "%.*s %d", -1ll, at, price) > 0 && strcmp(buf, "Koopa Troop|more 30") == 0);
        CHECK(MSG_SPRINTF(small, "%.*s", 0x7FFFFFFFll, at) == 7 && strcmp(small, "Koopa T") == 0);
        CHECK(MSG_SPRINTF(buf, "%.*s", len, 5ll) > 0 && strcmp(buf, "%.*s") == 0);
        CHECK(MSG_SPRINTF(buf, "%*d", 4, 7) == 4 && strcmp(buf, "   7") == 0);
        CHECK(MSG_SPRINTF(buf, "%*d", 0x7FFFFFFF, 7) > 0 && strcmp(buf, "%*d") == 0);
        CHECK(MSG_SPRINTF(buf, "%*d", -0x7FFFFFFF - 1, 7) > 0 && strcmp(buf, "%*d") == 0);
        CHECK(MSG_SPRINTF(buf, "%.*d", 0x7FFFFFFF, 7) > 0 && strcmp(buf, "%.*d") == 0);
    }
    /* a name as the format and its argument */
    snprintf(buf, sizeof(buf), MSG_PLAIN(hostile));
    CHECK(strcmp(buf, hostile) == 0);
    snprintf(buf, sizeof(buf), MSG_PLAIN("50%% off, 5% on"));
    CHECK(strcmp(buf, "50% off, 5% on") == 0);
    /* copied and added to, as much as there is room for */
    MSG_COPY(small, "Yoshi");
    CHECK(strcmp(small, "Yoshi") == 0);
    MSG_COPY(small, "Goombella");
    CHECK(strcmp(small, "Goombel") == 0);
    MSG_COPY(small, "123456\xC3\xA9");
    CHECK(strcmp(small, "123456") == 0);
    MSG_COPY_N(small, 4, "12345");
    CHECK(strcmp(small, "123") == 0);
    MSG_ADD(small, sizeof(small), "45678");
    CHECK(strcmp(small, "1234567") == 0);
    MSG_ADD(small, sizeof(small), "9");
    CHECK(strcmp(small, "1234567") == 0);
    /* any letters at all: fitted, the text only the arguments' own */
    {
        static const char kLetters[] = "%%%%%%sdnxfgc*.0123456789lhqjzL-+ #$<";
        static const char* const kKinds[] = {"", "s", "i", "si", "is", "f", "w", "sisi", "iis", "iw"};
        unsigned seed = 1;
        int i;
        for (i = 0; i < 200000; i++) {
            char fmt[24], out[96], text[200];
            int k, n;
            for (k = 0; k < 23; k++) {
                seed = seed * 1103515245u + 12345u;
                fmt[k] = kLetters[(seed >> 16) % (sizeof(kLetters) - 1)];
            }
            fmt[(seed >> 8) % 24] = '\0';
            fmt[23] = '\0';
            portMsgFit(out, (seed >> 4) % sizeof(out) + 1, kKinds[i % 10], fmt);
            switch (i % 10) {
            case 0: n = portMsgPrintf(text, sizeof(text), "", fmt); break;
            case 1: n = portMsgPrintf(text, sizeof(text), "s", fmt, "text"); break;
            case 2: n = portMsgPrintf(text, sizeof(text), "i", fmt, 42); break;
            case 3: n = portMsgPrintf(text, sizeof(text), "si", fmt, "text", 42); break;
            case 4: n = portMsgPrintf(text, sizeof(text), "is", fmt, 42, "text"); break;
            case 5: n = portMsgPrintf(text, sizeof(text), "f", fmt, 1.5); break;
            case 6: n = portMsgPrintf(text, sizeof(text), "w", fmt, (unsigned long long)42); break;
            case 8: n = portMsgPrintf(text, sizeof(text), "iis", fmt, 1 << (seed >> 27), -(int)(seed >> 20), "text"); break;
            case 9: n = portMsgPrintf(text, sizeof(text), "iw", fmt, (int)seed, (unsigned long long)(size_t)"text"); break;
            default: n = portMsgPrintf(text, sizeof(text), "sisi", fmt, "text", 42, "more", 7); break;
            }
            if (n < 0 || n >= (int)sizeof(text)) {
                CHECK(0);
                break;
            }
        }
    }
}

static int cleaned(const char* name, const char* want) {
    const size_t n = strlen(name) + 1;
    char* s = (char*)malloc(n); /* (its own bytes only: a read past them is seen) */
    int ok;
    memcpy(s, name, n);
    portNameClean(s);
    ok = strcmp(s, want) == 0;
    if (!ok) {
        fprintf(stderr, "'%s': '%s', not '%s'\n", name, s, want);
    }
    free(s);
    return ok;
}

static void testNames(void) {
    CHECK(cleaned("Mario", "Mario"));
    CHECK(cleaned("", ""));
    CHECK(cleaned("<wait 9999>", "(wait 9999)"));
    CHECK(cleaned("<3 Star", "(3 Star"));
    CHECK(cleaned("{A} press", "(A) press"));
    CHECK(cleaned("a\nb\x1b\x7f", "a b  "));
    CHECK(cleaned("Pok\xC3\xA9", "Pok\xC3\xA9"));
    CHECK(cleaned("Pok\xC3", "Pok"));
    CHECK(cleaned("\xE3\x81\x82\xE3\x81", "\xE3\x81\x82"));
    CHECK(cleaned("\xF0\x9F\x98", ""));
    CHECK(cleaned("\xF0\x9F\x98\x80", "\xF0\x9F\x98\x80"));
}

int main(void) {
    testPaths();
    testMessages();
    testNames();
    printf("strangers_test: %d checks, %d failed\n", sChecks, sFailures);
    return sFailures != 0;
}
