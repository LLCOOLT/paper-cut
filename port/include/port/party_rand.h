/* The party games' and the daily seed's own random numbers (port/party.h's portPartyHash, portPartyNext and
 * portPartyBelow), here for code without the game (port/archipelago/daily_day.h and its test). The same on every
 * device and version: the day's rules are drawn with them. */
#ifndef PORT_PARTY_RAND_H
#define PORT_PARTY_RAND_H

#include <stddef.h>

typedef struct PortPartyRand {
    unsigned long long s;
} PortPartyRand;

/* a seed's text as a number (FNV-1a) */
static inline unsigned long long portPartyRandHash(const char* text) {
    unsigned long long h = 1469598103934665603ull;
    if (text == NULL) {
        return h;
    }
    while (*text != '\0') {
        h ^= (unsigned char)*text++;
        h *= 1099511628211ull;
    }
    return h;
}

/* splitmix64 */
static inline unsigned portPartyRandNext(PortPartyRand* r) {
    unsigned long long z = (r->s += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return (unsigned)((z ^ (z >> 31)) >> 32);
}

/* 0..n-1 */
static inline int portPartyRandBelow(PortPartyRand* r, int n) {
    return n <= 1 ? 0 : (int)(portPartyRandNext(r) % (unsigned)n);
}

#endif
