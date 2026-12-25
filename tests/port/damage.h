/* A good made-up file damaged at random, the same way each run: what a reader of other people's files must take
 * without reading or writing past its memory (build a test with -fsanitize=address to see it). */
#ifndef TESTS_PORT_DAMAGE_H
#define TESTS_PORT_DAMAGE_H

#include <stddef.h>
#include <stdint.h>

static uint32_t sDamageRand = 2463534242u;
static inline uint32_t damageRand(void) {
    sDamageRand ^= sDamageRand << 13;
    sDamageRand ^= sDamageRand >> 17;
    sDamageRand ^= sDamageRand << 5;
    return sDamageRand;
}

/* one to four changes in d's n bytes (most in its first head ones, 0: anywhere); its new length (it may be cut) */
static inline size_t damage(uint8_t* d, size_t n, size_t head) {
    static const uint32_t kWords[] = {0, 1, 2, 0x7F, 0x80, 0xFF, 0x100, 0x7FFF, 0x8000, 0xFFFF, 0x10000, 0x7FFFFFFF,
                                      0x80000000u, 0xFFFFFFF0u, 0xFFFFFFFEu, 0xFFFFFFFFu, 0x40000000, 0x15555556};
    int k = 1 + (int)(damageRand() % 4);
    for (; k > 0 && n > 0; k--) {
        const size_t room = head != 0 && head < n && damageRand() % 4 != 0 ? head : n;
        const size_t at = damageRand() % room;
        const uint32_t v = kWords[damageRand() % (sizeof(kWords) / sizeof(kWords[0]))];
        int i;
        switch (damageRand() % 6) {
        case 0: d[at] = (uint8_t)damageRand(); break;
        case 1: d[at] ^= (uint8_t)(1u << (damageRand() % 8)); break;
        case 2: /* a big-endian word, on its place */
            for (i = 0; i < 4 && (at & ~(size_t)3) + (size_t)i < n; i++) {
                d[(at & ~(size_t)3) + (size_t)i] = (uint8_t)(v >> (24 - 8 * i));
            }
            break;
        case 3: /* a little-endian one */
            for (i = 0; i < 4 && (at & ~(size_t)3) + (size_t)i < n; i++) {
                d[(at & ~(size_t)3) + (size_t)i] = (uint8_t)(v >> (8 * i));
            }
            break;
        case 4: d[at] = 0xFF; break;
        default:
            if (damageRand() % 8 == 0) {
                n = at;
            }
            break;
        }
    }
    return n;
}

#endif
