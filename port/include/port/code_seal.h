/* A shared code's own check (setups PCSET1, challenges PCRULE1, battles PCBATTLE1, enemies PCFOE1, Master Quest sets
 * PCMQ1): whether all of it is there. A chat's length limit or a careless copy cuts a code, and what is left of a
 * "key=value;key=value" list reads as a whole one: "hp=150" cut to "hp=15", and all that came after it back at its
 * default. The check is the list's first pair (at its end it would be what is cut off), a number made from all the text
 * after it: "zz=<number>;key=value;...". Older versions of Paper Cut take it as a key they don't know and leave it out;
 * their own codes, without it, still read. Only what is copied to share has it, not the lists in the user folder. A Master
 * Quest set is a text, kept as it is: its check stands before the code (master_quest_pc.c), where those look past it. */
#ifndef PORT_CODE_SEAL_H
#define PORT_CODE_SEAL_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PORT_CODE_SEAL_MAX 16 /* the most a check takes, "zz=1073741823;" and its NUL */

static inline unsigned portCodeSealOf(const char* pairs) {
    unsigned h = 2166136261u;
    for (; *pairs != '\0'; pairs++) {
        h = (h ^ (unsigned char)*pairs) * 16777619u;
    }
    return (h ^ (h >> 30)) & 0x3FFFFFFFu;
}

/* the check that goes before pairs, into out; key: "zz", or "z" where a key is one letter (PCFOE1). Its length */
static inline int portCodeSeal(const char* key, const char* pairs, char out[PORT_CODE_SEAL_MAX]) {
    return snprintf(out, PORT_CODE_SEAL_MAX, "%s=%u;", key, portCodeSealOf(pairs));
}

/* the pairs after their check; pairs itself when it has none (an older version's); NULL when they aren't all there */
static inline const char* portCodeUnseal(const char* key, const char* pairs) {
    const size_t n = strlen(key);
    char* end;
    unsigned long sum;
    if (*pairs != '\0' && strncmp(key, pairs, strlen(pairs)) == 0) {
        return NULL; /* (cut in the check's own name) */
    }
    if (strncmp(pairs, key, n) != 0 || pairs[n] != '=') {
        return pairs;
    }
    sum = strtoul(pairs + n + 1, &end, 10);
    return end != pairs + n + 1 && *end == ';' && sum == portCodeSealOf(end + 1) ? end + 1 : NULL;
}

#ifdef __cplusplus
}
#endif
#endif
