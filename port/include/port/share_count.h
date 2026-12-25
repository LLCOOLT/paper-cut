/* The sums behind two files made one (statesync_own_pc.inc) and a file's lost ranks paid back (rank_mend_pc.c): plain
 * numbers only, so tests/port/share_count_test.c plays them over many made-up files. */
#ifndef PORT_SHARE_COUNT_H
#define PORT_SHARE_COUNT_H

/* what Merlon takes, in Shine Sprites. He ranks the seven partners alone: a friend's rank (Paper Mario 64's by Super
   Blocks, a Pixl's, Luigi's partners') costs none */
#define PORT_SHARE_RANK_PRICE 3
#define PORT_SHARE_LEGEND_PRICE 6

/* one thing's count: ca and cb held, pa and pb of its places emptied by each, pu by either. Each file's own difference
   from its places (sold, used up, bought) is kept: the one that spent, if either did, else the greater. Never less
   than either had. */
static inline int portShareCount(int ca, int cb, int pa, int pb, int pu) {
    const int ea = ca - pa, eb = cb - pb;
    const int e = ea < 0 || eb < 0 ? (ea < eb ? ea : eb) : (ea > eb ? ea : eb);
    const int most = ca > cb ? ca : cb;
    return pu + e > most ? pu + e : most;
}

/* ranks: the seven partners' Super and Ultra; legend: how many are Legend */
static inline int portShareShinesPaid(int ranks, int legend) {
    return ranks * PORT_SHARE_RANK_PRICE + legend * PORT_SHARE_LEGEND_PRICE;
}

/* the ranks a file paid for and doesn't have, -1 not knowable (it holds or spent more than its places gave) */
static inline int portShareRanksOwed(int found, int shines, int ranks, int legend) {
    const int spent = found - shines - legend * PORT_SHARE_LEGEND_PRICE;
    if (spent < 0) {
        return -1;
    }
    return spent / PORT_SHARE_RANK_PRICE > ranks ? spent / PORT_SHARE_RANK_PRICE - ranks : 0;
}

/* the Shine Sprites two files go on with. ha, hb: held; sa, sb: paid to Merlon for what each has (portShareShinesPaid);
   both: paid for what the two have together, which both files get; pa, pb, pu as portShareCount's. *back: how many
   were lost at an earlier join and are given back */
static inline int portShareShines(int ha, int hb, int sa, int sb, int both, int pa, int pb, int pu, int* back) {
    const int ea = ha + sa - pa, eb = hb + sb - pb; /* (from elsewhere than the places: Bonetail's) */
    int v;
    *back = 0;
    if (pu > 0 && ea >= 0 && eb >= 0) {
        v = pu + (ea > eb ? ea : eb) - both;
        return v > 0 ? v : 0;
    }
    v = portShareCount(ha, hb, pa, pb, pu);
    if (pu > 0 && pa == pu && pb == pu && ha == hb && sa == sb && pu - sa > v) {
        /* the very same places emptied and the same count, short of what those places held less every rank there is:
           0.7.0 made the two one by the higher count, and the difference vanished */
        *back = pu - sa - v;
        v = pu - sa;
    }
    return v;
}

#endif
