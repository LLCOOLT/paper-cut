/* The Shine Sprites and items of two files made one (port/include/port/share_count.h), over many made-up files: two
 * players each empty some of the game's 42 places, get some from elsewhere (Bonetail) and pay Merlon for ranks. */
#include "port/share_count.h"

#include <stdio.h>
#include <string.h>

#define PLACES 42
#define FILES 400000

typedef struct File {
    unsigned long long places; /* emptied, a bit each */
    int rank[7], legend[7];
    int held;
} File;

static unsigned long long sSeed = 0x9E3779B97F4A7C15ull;
static int sBad;

static int rnd(int n) {
    sSeed ^= sSeed << 13;
    sSeed ^= sSeed >> 7;
    sSeed ^= sSeed << 17;
    return (int)((sSeed >> 20) % (unsigned)n);
}

static int bits(unsigned long long v) {
    return __builtin_popcountll(v);
}

static int paid(const File* f) {
    int i, r = 0, l = 0;
    for (i = 0; i < 7; i++) {
        r += f->rank[i];
        l += f->legend[i];
    }
    return portShareShinesPaid(r, l);
}

/* at Merlon's, as long as there is something to pay with and he feels like it */
static void spend(File* f) {
    int n = rnd(12);
    while (n-- > 0) {
        const int p = rnd(7);
        if (f->rank[p] < 2 && f->held >= PORT_SHARE_RANK_PRICE) {
            f->rank[p]++;
            f->held -= PORT_SHARE_RANK_PRICE;
        } else if (f->rank[p] == 2 && !f->legend[p] && f->held >= PORT_SHARE_LEGEND_PRICE) {
            f->legend[p] = 1;
            f->held -= PORT_SHARE_LEGEND_PRICE;
        }
    }
}

static void find(File* f, unsigned long long at) {
    f->held += bits(at & ~f->places);
    f->places |= at;
}

static unsigned long long some(void) {
    unsigned long long v = 0;
    int i;
    const int share = 1 + rnd(9);
    for (i = 0; i < PLACES; i++) {
        v |= (unsigned long long)(rnd(10) < share) << i;
    }
    return v;
}

static File together(const File* a, const File* b) {
    File o = *a;
    int i;
    o.places |= b->places;
    for (i = 0; i < 7; i++) {
        o.rank[i] = a->rank[i] > b->rank[i] ? a->rank[i] : b->rank[i];
        o.legend[i] = a->legend[i] | b->legend[i];
    }
    return o;
}

static File join(const File* a, const File* b, int* back) {
    File o = together(a, b);
    o.held = portShareShines(a->held, b->held, paid(a), paid(b), paid(&o), bits(a->places), bits(b->places),
                             bits(o.places), back);
    return o;
}

static void check(int ok, const char* what, const File* a, const File* b, const File* o) {
    if (!ok && sBad++ < 10) {
        printf("FAIL %s: a %d held %d paid %d places; b %d, %d, %d; joined %d, %d, %d\n", what, a->held, paid(a),
               bits(a->places), b->held, paid(b), bits(b->places), o->held, paid(o), bits(o->places));
    }
}

static void one(void) {
    File a, b, o, o2, r;
    int back, extra;
    memset(&a, 0, sizeof(a));
    memset(&b, 0, sizeof(b));
    /* a start together, then apart */
    find(&a, some() & some());
    spend(&a);
    b = a;
    find(&a, some());
    find(&b, some());
    extra = rnd(3) == 0 ? PORT_SHARE_LEGEND_PRICE : 0;
    a.held += extra;
    b.held += rnd(2) ? extra : 0;
    spend(&a);
    spend(&b);

    o = join(&a, &b, &back);
    o2 = join(&b, &a, &back);
    check(o.held == o2.held, "the same whichever way round", &a, &b, &o);
    check(o.held + paid(&o) >= a.held + paid(&a) && o.held + paid(&o) >= b.held + paid(&b), "nobody loses", &a, &b, &o);
    extra = bits(o.places) + extra - paid(&o);
    check(o.held == (extra > 0 ? extra : 0), "all of the places' less what the ranks cost", &a, &b, &o);
    r = join(&o, &o, &back);
    check(r.held == o.held && back == 0, "joined again: the same", &o, &o, &r);
    check(o.held + paid(&o) > bits(o.places) || portShareRanksOwed(bits(o.places), o.held, (paid(&o)) / 3, 0) <= 0,
          "nothing owed after a join", &a, &b, &o);

    /* one of them spends, and they join again: spent stays spent */
    a = b = o;
    spend(&a);
    r = join(&a, &b, &back);
    check(r.held == a.held && paid(&r) == paid(&a), "spent alone, joined: not back", &a, &b, &r);

    /* 0.7.0's join: the higher count. The repair gives back what vanished, once, and never more than the places held */
    a = o;
    memset(&b, 0, sizeof(b));
    memset(&o, 0, sizeof(o));
    find(&b, some());
    find(&o, some());
    spend(&b);
    spend(&o);
    r = together(&b, &o);
    r.held = b.held > o.held ? b.held : o.held;
    a = join(&r, &r, &back);
    {
        const int due = bits(r.places) - paid(&r);
        check(a.held == (r.held > due ? r.held : due), "lost at 0.7.0's join: given back", &r, &r, &a);
        check(back == (due > r.held ? due - r.held : 0), "and said so", &r, &r, &a);
    }
    o = join(&a, &a, &back);
    check(o.held == a.held && back == 0, "given back once", &a, &a, &o);

    /* ranks lost (#149): what was paid and isn't there is owed, to the rank */
    memset(&a, 0, sizeof(a));
    find(&a, some());
    spend(&a);
    {
        int i, ranks = 0, legend = 0, lost = 0;
        for (i = 0; i < 7; i++) {
            if (a.rank[i] > 0 && !a.legend[i] && rnd(3) == 0) {
                lost += a.rank[i];
                a.rank[i] = 0;
            }
            ranks += a.rank[i];
            legend += a.legend[i];
        }
        check(portShareRanksOwed(bits(a.places), a.held, ranks, legend) == lost, "the ranks owed", &a, &a, &a);
        a.held += lost * PORT_SHARE_RANK_PRICE;
        check(portShareRanksOwed(bits(a.places), a.held, ranks, legend) == 0, "owed once", &a, &a, &a);
    }
}

static void named(const char* what, int got, int want) {
    if (got != want) {
        sBad++;
        printf("FAIL %s: %d, not %d\n", what, got, want);
    }
}

int main(void) {
    int i, back;
    named("3 and 2 found apart", portShareShines(3, 2, 0, 0, 0, 3, 2, 5, &back), 5);
    named("13 kept of 15", portShareShines(13, 13, 0, 0, 0, 15, 15, 15, &back), 15);
    named("18 places, 4 ranks, none held", portShareShines(0, 0, 12, 12, 12, 18, 18, 18, &back), 6);
    named("Bonetail's 6 spent on Legend by one", portShareShines(0, 6, 48, 42, 48, 42, 42, 42, &back), 0);
    named("a badge in two places, one each", portShareCount(1, 1, 1, 1, 2), 2);
    named("a badge sold by one", portShareCount(0, 1, 1, 1, 1), 1);
    named("a key used on its lock", portShareCount(0, 0, 1, 0, 1), 0);
    for (i = 0; i < FILES && sBad == 0; i++) {
        one();
    }
    printf("share_count_test: %d pairs of files, %s\n", i, sBad ? "FAILED" : "fine");
    return sBad != 0;
}
