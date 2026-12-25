/* The Multiplayer page's way back (port/include/port/online_pages.h): from any page, reached in any order, with any of the
 * pages emptied meanwhile (a player gone, a room closed), B comes to the front and never to the same page twice. */
#include "port/online_pages.h"
#include <stdio.h>
#include <string.h>

static unsigned long long sWalks;
static int sBad;

static void fail(const char* what, const int* walk, int n) {
    int i;
    if (sBad++ < 10) {
        printf("FAIL %s:", what);
        for (i = 0; i < n; i++) {
            printf(" %d", walk[i]);
        }
        printf("\n");
    }
}

/* the page's build(): a page with no rows gives way to the one before it */
static int shown(PortPagePath* p, unsigned empty) {
    int kind, arg, sub = portPathNow(p);
    while (sub != SUB_MAIN && (empty >> sub & 1)) {
        sub = portPathBack(p, &kind, &arg);
    }
    return sub;
}

static void out(PortPagePath p, unsigned empty, const int* walk, int n) {
    unsigned seen = 0;
    int kind, arg, sub = shown(&p, empty), presses = 0;
    sWalks++;
    while (sub != SUB_MAIN) {
        if (seen >> sub & 1 || ++presses > SUB_COUNT) {
            fail("B comes back to a page", walk, n);
            return;
        }
        seen |= 1u << sub;
        portPathBack(&p, &kind, &arg);
        sub = shown(&p, empty);
    }
    if (p.n != 0) {
        fail("the front with pages left on the way", walk, n);
    }
}

/* every order of pages up to depth, each opened by a row (or not) */
static void every(const PortPagePath* p, int* walk, int n, int depth) {
    int to;
    out(*p, 0, walk, n);
    for (to = 0; to < SUB_COUNT; to++) { /* (each page alone emptied) */
        out(*p, 1u << to, walk, n);
    }
    if (n == depth) {
        return;
    }
    for (to = SUB_MAIN; to < SUB_COUNT; to++) {
        PortPagePath q = *p;
        portPathTo(&q, to, portPathNow(p), 7, to);
        if (portPathNow(&q) != to) {
            fail("the page shown isn't the last on the way", walk, n);
        }
        walk[n] = to;
        every(&q, walk, n + 1, depth);
    }
}

static unsigned long long sSeed = 88172645463325252ull;
static unsigned rnd(void) {
    sSeed ^= sSeed << 13, sSeed ^= sSeed >> 7, sSeed ^= sSeed << 17;
    return (unsigned)(sSeed >> 16);
}

static void expect(const char* what, int is, int want) {
    if (is != want) {
        printf("FAIL %s: %d, not %d\n", what, is, want);
        sBad++;
    }
}

int main(void) {
    PortPagePath p;
    int walk[64], kind, arg, i, k, sub;
    memset(&p, 0, sizeof(p));
    every(&p, walk, 0, 4);
    for (i = 0; i < 200000; i++) { /* long ones: rows, jumps, B and pages emptied in turn */
        unsigned empty = 0;
        memset(&p, 0, sizeof(p));
        for (k = 0; k < 64; k++) {
            const unsigned r = rnd() % 8;
            walk[k] = (int)(rnd() % SUB_COUNT);
            if (r == 0) {
                portPathBack(&p, &kind, &arg);
            } else if (r == 1) {
                empty = rnd() & rnd() & rnd();
            } else {
                portPathTo(&p, walk[k], r == 2 ? -1 : portPathNow(&p), (int)r, 0);
            }
            shown(&p, empty);
            if (p.n < 0 || p.n >= SUB_COUNT) {
                fail("the way too long", walk, k);
                break;
            }
        }
        out(p, rnd() & rnd(), walk, k);
        out(p, 0, walk, k);
    }
    for (sub = 0; sub < SUB_COUNT; sub++) { /* the 0.7.0 pages' own ways */
        for (k = 0, i = sub; i != SUB_MAIN && k <= SUB_COUNT; k++) {
            i = portPageOwner(i);
        }
        expect("a page's lists come to the front", i, SUB_MAIN);
    }
    /* a player's page from the front, Remove: Players, then the front */
    memset(&p, 0, sizeof(p));
    portPathTo(&p, SUB_PERSON, SUB_MAIN, 5, 2);
    portPathTo(&p, SUB_PLAYERS, SUB_PERSON, 6, 0);
    expect("removed from the front: Players", portPathNow(&p), SUB_PLAYERS);
    expect("then B: the front", portPathBack(&p, &kind, &arg), SUB_MAIN);
    /* the same page from Players: back to its row there, then the front's */
    portPathTo(&p, SUB_PLAYERS, SUB_MAIN, 1, 0);
    portPathTo(&p, SUB_PERSON, SUB_PLAYERS, 2, 3);
    portPathTo(&p, SUB_SAME, SUB_PERSON, 3, 0);
    portPathTo(&p, SUB_PERSON, SUB_SAME, 4, 0);
    expect("answered: the player's page", portPathBack(&p, &kind, &arg), SUB_PLAYERS);
    expect("on the player's row", kind * 10 + arg, 23);
    expect("B again: the front", portPathBack(&p, &kind, &arg), SUB_MAIN);
    expect("on Players...", kind, 1);
    printf("online_pages_test: %llu ways out, %d wrong\n", sWalks, sBad);
    return sBad != 0;
}
