/* Strings the game keeps by pointer (port/include/port/keep_str.h): one lasting copy per text, found by its
 * hash. The texts are names (poses, maps, entrances, message tags): a few thousand at most in a session. A
 * text over KEEP_LONG, or one past the pool's room, is handed back as it came (as before: the caller's) and
 * said once in the log. Game thread only, as the functions that call it. */
#include "port/keep_str.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define KEEP_SLOTS 16384           /* the table (a power of two), at most three quarters full */
#define KEEP_BLOCK (64 * 1024)     /* the copies' blocks */
#define KEEP_MAX_BYTES (4u << 20)  /* all the copies at most */
#define KEEP_LONG 1024             /* a longer text is no name */

static const char* sSlot[KEEP_SLOTS];
static unsigned sCount;
static char* sBlock;
static size_t sBlockUsed, sBytes;
static int sFullSaid, sLongSaid;

static uint32_t keepHash(const char* s, size_t* len) {
    uint32_t h = 2166136261u; /* FNV-1a */
    const char* p = s;
    while (*p != '\0') {
        h ^= (uint8_t)*p++;
        h *= 16777619u;
    }
    *len = (size_t)(p - s);
    return h;
}

static char* keepCopy(const char* s, size_t len) {
    char* out;
    if (sBlock == NULL || sBlockUsed + len + 1 > KEEP_BLOCK) {
        if (sBytes + KEEP_BLOCK > KEEP_MAX_BYTES) {
            return NULL;
        }
        sBlock = (char*)malloc(KEEP_BLOCK);
        if (sBlock == NULL) {
            return NULL;
        }
        sBlockUsed = 0;
        sBytes += KEEP_BLOCK;
    }
    out = sBlock + sBlockUsed;
    memcpy(out, s, len + 1);
    sBlockUsed += len + 1;
    return out;
}

static const char* keepStr(const char* s);

/* $TTYD_KEEPSTR_SELFTEST=1 (tests): at the first call, a name from a buffer written again afterwards must still read
   as it was kept, and the same text from anywhere must be the same kept pointer */
static void keepSelfTest(void) {
    static int done;
    const char *a, *b;
    char buf[16];
    if (done) {
        return;
    }
    done = 1;
    if (getenv("TTYD_KEEPSTR_SELFTEST") == NULL) {
        return;
    }
    snprintf(buf, sizeof(buf), "%s", "M_W_1");
    a = keepStr(buf);
    snprintf(buf, sizeof(buf), "%s", "M_S_1");
    b = keepStr("M_W_1");
    printf("[keepstr] self-test %s\n",
           a != buf && strcmp(a, "M_W_1") == 0 && a == b && keepStr(buf) != a ? "ok" : "FAILED");
    fflush(stdout);
}

const char* portKeepStr(const char* s) {
    keepSelfTest();
    return keepStr(s);
}

static const char* keepStr(const char* s) {
    size_t len;
    uint32_t i;
    char* copy;
    /* (a small number passed where a name goes is the caller's flag, not text: seq_battle.c's and
       battle_seq_end.c's seqSetSeq(SEQ_GAME / SEQ_GAME_OVER, (const char*)1, NULL) back from a battle) */
    if ((uintptr_t)s < 0x10000u) {
        return s;
    }
    i = keepHash(s, &len) & (KEEP_SLOTS - 1);
    if (len > KEEP_LONG) {
        if (!sLongSaid) {
            sLongSaid = 1;
            printf("[keepstr] a text of %u bytes kept by pointer as it came (no name: not copied)\n", (unsigned)len);
            fflush(stdout);
        }
        return s;
    }
    while (sSlot[i] != NULL) {
        if (sSlot[i] == s || strcmp(sSlot[i], s) == 0) {
            return sSlot[i];
        }
        i = (i + 1) & (KEEP_SLOTS - 1);
    }
    if (sCount >= KEEP_SLOTS / 4 * 3 || (copy = keepCopy(s, len)) == NULL) {
        if (!sFullSaid) {
            sFullSaid = 1;
            printf("[keepstr] full at %u texts: '%.40s' and later ones kept as they came\n", sCount, s);
            fflush(stdout);
        }
        return s;
    }
    sSlot[i] = copy;
    sCount++;
    return copy;
}
