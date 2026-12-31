/* Each their own game: how two files are made one, and the changes that need more than "take it as it is"
 * (port/include/port/online_share.h, docs/ONLINE_SHARING.md; included by statesync_pc.c).
 *
 * The join works out the same result in both games from the same two files, whichever way round. Items, Shine Sprites
 * and Star Pieces are counted from the places emptied: a place either player emptied is empty for both, so what lay
 * there must be in the pouch both share. (Taken as "the higher count", two players who had found 3 and 2 apart were
 * left with 13 of the 15, the places gone for good.)
 *
 * A game from before this one (0.7.0) takes "either has it" and "the higher" for everything. It leaves no mark on its
 * whole progress (OwnTail), and what this game made otherwise goes to it as changes, right after. */
#include "port/online_share.h"
#include "port/ap_native.h"
#include "port/legend_rank.h"
#include "port/share_count.h"

_Static_assert(PORT_SHARE_LEGEND_PRICE == PORT_LEGEND_PRICE, "share_count.h: Legend rank's price");

static void ownOldSet(int i, uint8_t v);

typedef struct ShareRow {
    short first, last;
    uint8_t chapter, rule;
} ShareRow;
#define SHARE_ROW(first, last, chapter, rule, what) {first, last, chapter, SHARE_##rule},
#define SHARE_ROW_(...) SHARE_ROW(__VA_ARGS__)
static const ShareRow kShareGsw[] = {PORT_SHARE_GSW(SHARE_ROW_)};
static const ShareRow kShareGswf[] = {PORT_SHARE_GSWF(SHARE_ROW_)};
#define SHARE_ROWS(t) ((int)(sizeof(t) / sizeof((t)[0])))

/* after the whole progress (SS_R_SNAPSHOT): 0.7.0 checks only that it is long enough */
typedef struct OwnTail {
    char magic[4];   /* "OWN1" */
    uint32_t places; /* its list of the places' items (portPlaceItems) */
    int64_t now;     /* its file's play time (the CLOCK rows' stamps are on that clock) */
} OwnTail;
WIRE_SIZE(OwnTail, 16);
/* after the tail, from 1.0: a player's own file or the host's world, never the title's no-save file (progressOut). An
   older game says nothing of it and reads no further than the tail */
static const char kOwnFile[4] = {'F', 'I', 'L', 'E'};

static int shareRuleOf(const ShareRow* t, int n, int i, int other) {
    int k;
    for (k = 0; k < n; k++) {
        if (i >= t[k].first && i <= t[k].last) {
            return t[k].rule;
        }
    }
    return other;
}

/* a word that never crosses by the table (ownWord's own list has the older ones) */
static int shareOwnWord(int i) {
    static uint8_t sOwn[0x800], sMade;
    if (!sMade) {
        int k;
        for (k = 0; k < 0x800; k++) {
            const int r = shareRuleOf(kShareGsw, SHARE_ROWS(kShareGsw), k, SHARE_HIGH);
            sOwn[k] = r == SHARE_OWN || r == SHARE_FILE || r == SHARE_MARK || r == SHARE_TRACK || r == SHARE_AWAY ||
                      r == SHARE_CLOCK;
        }
        sMade = 1;
    }
    return i >= 0 && i < 0x800 && sOwn[i];
}

/* word i of p as another game is told it: 0 for a player's own and for a file's marks (a stamp as it is, for 0.7.0) */
static uint8_t ownOut(const Progress* p, int i) {
    const int r = shareRuleOf(kShareGsw, SHARE_ROWS(kShareGsw), i, SHARE_HIGH);
    return r == SHARE_OWN || r == SHARE_MARK ? 0 : p->gsw[i];
}

/* a flag word's bits by the table: those that never cross; with marks only a file's marks; bare, those with no row,
   which the game never clears again */
enum { BITS_OWN, BITS_MARKS, BITS_BARE, BITS_KINDS };
static uint32_t shareFlagBits(int w, int kind) {
    static uint32_t sBits[BITS_KINDS][0x100];
    static int sMade;
    if (!sMade) {
        int k;
        for (k = 0; k < 0x2000; k++) {
            const int r = shareRuleOf(kShareGswf, SHARE_ROWS(kShareGswf), k, -1);
            const uint32_t bit = 1u << (k & 31);
            sBits[BITS_OWN][k >> 5] |= r == SHARE_OWN || r == SHARE_FILE || r == SHARE_MARK ? bit : 0;
            sBits[BITS_MARKS][k >> 5] |= r == SHARE_MARK ? bit : 0;
            sBits[BITS_BARE][k >> 5] |= r == -1 ? bit : 0;
        }
        sMade = 1;
    }
    return sBits[kind][w & 0xFF];
}
static uint32_t shareOwnFlagBits(int w) {
    return shareFlagBits(w, BITS_OWN);
}

/* ---- the marks in a 0.7.1 player's file ----
 * A file that 1.0 played has its marks there too when 0.7.1 plays it again, and to that game they are values as any: its
 * digest has them, and they are in what it sends. This game takes none, so it keeps what that player's file has and makes
 * the digest they compare with those. (Without it each called it a drift at every digest, and the two files were made one
 * again every ten seconds: an item just used came back.) A 1.0 game sends its marks as 0, and has them so in its digests */
typedef struct FileMarks {
    uint8_t gsw[0x800];
    uint32_t gswf[0x100];
} FileMarks;
static FileMarks sMarks[SS_PLAYERS + 1];

static int markWord(int i) {
    return shareRuleOf(kShareGsw, SHARE_ROWS(kShareGsw), i, SHARE_HIGH) == SHARE_MARK;
}

/* a whole progress of player p's came */
static void marksLook(int p, const Progress* r) {
    int i;
    if (p < 1 || p > SS_PLAYERS) {
        return;
    }
    for (i = 0; i < 0x800; i++) {
        sMarks[p].gsw[i] = markWord(i) ? r->gsw[i] : 0;
    }
    for (i = 0; i < 0x100; i++) {
        sMarks[p].gswf[i] = r->gswf[i] & shareFlagBits(i, BITS_MARKS);
    }
}

/* the words and flags of a digest for player p, its own values out of them by now */
static void marksPut(int p, uint8_t* gsw, uint32_t* gswf) {
    int i;
    if (p < 1 || p > SS_PLAYERS || coopTogether()) {
        return;
    }
    for (i = 0; i < 0x800; i++) {
        gsw[i] |= sMarks[p].gsw[i];
    }
    for (i = 0; i < 0x100; i++) {
        gswf[i] |= sMarks[p].gswf[i];
    }
}

/* ---- the files that can't be played together this way ---- */

static int openStamp(const uint8_t* gsw) {
    return memcmp(gsw + PORT_OPEN_MAGIC, "PCOW", 4) == 0;
}

/* a file that plays an Archipelago slot: each of the two games is given the slot's items by the server, and they
   would cross as well */
static int ownApFile(const Progress* p) {
    int i, slot = 0;
    for (i = PORT_GSW_AP_RECEIVED_FIRST; i <= PORT_GSW_AP_COUNTERS_LAST; i++) {
        if ((i <= PORT_GSW_AP_RECEIVED_LAST || i >= PORT_GSW_AP_COUNTERS_FIRST) && p->gsw[i] != 0) {
            return 1;
        }
    }
    for (i = PORT_GSW_PCAP_SLOT_FIRST; i <= PORT_GSW_PCAP_SLOT_LAST; i++) {
        if (p->gsw[i] != 0) {
            return 1;
        }
    }
    if (openStamp(p->gsw) && (p->gsw[PORT_OPEN_FLAGS] & PORT_OPEN_FLAG_AP)) {
        return 1;
    }
    for (i = PORT_GSWF_AP_SLOT_FIRST; i < PORT_GSWF_AP_SLOT_LAST; i++) {
        slot |= (p->gswf[i >> 5] >> (i & 31)) & 1;
    }
    /* (the last flag: the player said it isn't that slot's file) */
    return slot && !((p->gswf[PORT_GSWF_AP_SLOT_LAST >> 5] >> (PORT_GSWF_AP_SLOT_LAST & 31)) & 1);
}

static const char* const kOwnApWhy = "An Archipelago file can only be played online together: play in co-op.";

/* why the two files can't share, NULL if they can (fileKindRefused asks this after its own look) */
static const char* ownRefused(const Progress* mine, const Progress* theirs) {
    if (ownApFile(mine) || ownApFile(theirs)) {
        return kOwnApWhy;
    }
    if (openStamp(mine->gsw) && openStamp(theirs->gsw) &&
        memcmp(mine->gsw + PORT_OPEN_LOGIC, theirs->gsw + PORT_OPEN_LOGIC, PORT_OPEN_END - PORT_OPEN_LOGIC) != 0) {
        /* (one seed text with other rules puts other items in the same places) */
        return "Your files are different randomizer, Archipelago or hardcore files: play your own "
               "files with matching seeds, or play together in co-op.";
    }
    return NULL;
}

/* a file can become a slot's while the room is open: looked at again now and then */
static void ownRefusalFrame(void) {
    int p;
    if (G.frame % 120 != 0 || gp == NULL || !G.baseline || coopTogether() || G.watch || modeHold() ||
        !ssNetConnected() || sFileRefuseFrom != 0) {
        return;
    }
    readProgress(&G.scratch);
    if (!ownApFile(&G.scratch)) {
        return;
    }
    for (p = 1; p <= SS_PLAYERS; p++) {
        if (p != ssNetMe() && ssNetLinked(p) && !G.pl[p].info.watch && progressCrosses(p)) {
            ssLog("merge: this file plays an Archipelago slot now: not shared with player %d", p);
            sFileRefuseFrom = p;
            sFileRefuseWhy = kOwnApWhy;
            return;
        }
    }
}

/* ---- the join: flags and words ---- */

static int bitOf(const uint32_t* f, int i) {
    return (int)((f[i >> 5] >> (i & 31)) & 1);
}

static void bitPut(uint32_t* f, int i, int on) {
    f[i >> 5] = on ? f[i >> 5] | (1u << (i & 31)) : f[i >> 5] & ~(1u << (i & 31));
}

/* how far a file is in a chapter: the randomizer's own story of it, else the game's */
static int storyIn(const Progress* p, int chapter) {
    if (chapter >= 1 && chapter <= 8 && openStamp(p->gsw)) {
        return p->gsw[PORT_OPEN_TRACKS + 2 * chapter] | (p->gsw[PORT_OPEN_TRACKS + 2 * chapter + 1] << 8);
    }
    return p->gsw0;
}

/* 1: b's is taken for a STORY group, -1: a's, 0: as far as each other */
static int further(const Progress* a, const Progress* b, int chapter) {
    const int sa = storyIn(a, chapter), sb = storyIn(b, chapter);
    if (sa != sb) {
        return sb > sa ? 1 : -1;
    }
    if (chapter == 3 && a->gsw[GSW_TOU_PLAYER_RANK] != b->gsw[GSW_TOU_PLAYER_RANK]) {
        return b->gsw[GSW_TOU_PLAYER_RANK] < a->gsw[GSW_TOU_PLAYER_RANK] ? 1 : -1; /* (0 the champion) */
    }
    return 0;
}

/* a SET group's row: which group (0 the Trouble Center's, 1 the players' own) */
static int setCompare(const Progress* a, const Progress* b, int group) {
    int k, i;
    for (k = 0; k < SHARE_ROWS(kShareGsw); k++) {
        if (kShareGsw[k].rule == SHARE_SET && kShareGsw[k].chapter == group) {
            for (i = kShareGsw[k].first; i <= kShareGsw[k].last; i++) {
                if (a->gsw[i] != b->gsw[i]) {
                    return b->gsw[i] > a->gsw[i] ? 1 : -1;
                }
            }
        }
    }
    for (k = 0; k < SHARE_ROWS(kShareGswf); k++) {
        if (kShareGswf[k].rule == SHARE_SET && kShareGswf[k].chapter == group) {
            for (i = kShareGswf[k].first; i <= kShareGswf[k].last; i++) {
                if (bitOf(a->gswf, i) != bitOf(b->gswf, i)) {
                    return bitOf(b->gswf, i) ? 1 : -1;
                }
            }
        }
    }
    return 0;
}

/* the Trouble p has taken, if nobody has done it (out: the flags of both) */
static int troubleTaken(const Progress* p, const Progress* out) {
    const int id = p->gsw[GSW_TROUBLE_ACTIVE];
    return id >= 1 && id <= 30 && !bitOf(out->gswf, GSWF_TROUBLE_SOLVED_BASE + id) ? id : 0;
}

/* a, b: the two files; out: the one both go on with. Symmetric: a and b the other way round give the same */
static void ownJoinWords(const Progress* a, const Progress* b, Progress* out) {
    int i, k, set[2];
    for (i = 0; i < 0x100; i++) {
        out->gswf[i] = a->gswf[i] | (b->gswf[i] & sharedFlagBits(i));
    }
    for (k = 0; k < 2; k++) {
        set[k] = setCompare(a, b, k);
    }
    {
        const int ta = troubleTaken(a, out), tb = troubleTaken(b, out);
        if (!ta != !tb) {
            set[0] = tb ? 1 : -1;
        }
    }
    for (k = 0; k < SHARE_ROWS(kShareGswf); k++) {
        const ShareRow* r = &kShareGswf[k];
        const int who = r->rule == SHARE_STORY ? further(a, b, r->chapter) : r->rule == SHARE_SET ? set[r->chapter] : 0;
        if (who != 0) {
            for (i = r->first; i <= r->last; i++) {
                bitPut(out->gswf, i, bitOf(who > 0 ? b->gswf : a->gswf, i));
            }
        }
    }
    for (k = 0; k < SHARE_ROWS(kShareGsw); k++) {
        const ShareRow* r = &kShareGsw[k];
        const int n = r->last - r->first + 1;
        const uint8_t *x = a->gsw + r->first, *y = b->gsw + r->first;
        uint8_t* o = out->gsw + r->first;
        int who = 0;
        switch (r->rule) {
            case SHARE_NUM:
            case SHARE_NUMB: {
                const int lo = r->rule == SHARE_NUM ? 0 : 1;
                for (i = 0; i + 1 < n; i += 2) {
                    const int va = x[i + lo] | (x[i + 1 - lo] << 8), vb = y[i + lo] | (y[i + 1 - lo] << 8);
                    memcpy(o + i, vb > va ? y + i : x + i, 2);
                }
                break;
            }
            case SHARE_BITS:
                for (i = 0; i < n; i++) {
                    o[i] = x[i] | y[i];
                }
                break;
            case SHARE_STORY:
            case SHARE_SET:
                who = r->rule == SHARE_STORY ? further(a, b, r->chapter) : set[r->chapter];
                for (i = 0; i < n; i++) {
                    o[i] = who > 0 ? y[i] : who < 0 ? x[i] : y[i] > x[i] ? y[i] : x[i];
                }
                break;
            case SHARE_OWN:
            case SHARE_FILE:
            case SHARE_MARK:
            case SHARE_TRACK: /* (ownTracks) */
            case SHARE_AWAY:
            case SHARE_CLOCK: /* (ownClocksJoin) */
                memcpy(o, x, (size_t)n);
                break;
            default:
                for (i = 0; i < n; i++) {
                    o[i] = y[i] > x[i] ? y[i] : x[i];
                }
                break;
        }
    }
    /* the Power Bounce record's two bytes lie apart */
    {
        const int va = a->gsw[GSW_POWER_BOUNCE_RECORD_LO] | (a->gsw[GSW_POWER_BOUNCE_RECORD_HI] << 8),
                  vb = b->gsw[GSW_POWER_BOUNCE_RECORD_LO] | (b->gsw[GSW_POWER_BOUNCE_RECORD_HI] << 8),
                  v = vb > va ? vb : va;
        out->gsw[GSW_POWER_BOUNCE_RECORD_LO] = (uint8_t)v;
        out->gsw[GSW_POWER_BOUNCE_RECORD_HI] = (uint8_t)(v >> 8);
    }
    if (out->gsw[GSW_TROUBLE_ACTIVE] != 0 && troubleTaken(out, out) == 0) {
        out->gsw[GSW_TROUBLE_ACTIVE] = 0; /* (one player did the Trouble the other had taken) */
    }
    /* the Riddle Tower's keys: as many as stands are full */
    for (i = 0, k = 0; i < SHARE_TOWER_FLAGS; i++) {
        k += bitOf(out->gswf, SHARE_TOWER_FLAG + i);
    }
    out->gsw[SHARE_TOWER_COUNT] = (uint8_t)k;
    out->gsw0 = b->gsw0 > a->gsw0 ? b->gsw0 : a->gsw0;
}

/* ---- the join: what is owned, counted from the places ---- */

/* partner i's rank in p (0 when it hasn't joined: its levels are nobody's yet, applyStats) */
static int partnerRank(const Progress* p, int i) {
    return p->stats.partyFlags[i] & POUCH_PARTY_FLAG_JOINED ? p->stats.partyHPLevel[i] : 0;
}

/* what p paid Merlon; with q, what the two have between them */
static int shinesPaid(const Progress* p, const Progress* q) {
    int i, ranks = 0, legend = 0;
    for (i = 1; i < 8; i++) {
        const int x = partnerRank(p, i), y = q != NULL ? partnerRank(q, i) : 0;
        ranks += x > y ? x : y;
        legend += bitOf(p->gswf, PORT_GSWF_LEGEND_FIRST + i) || (q != NULL && bitOf(q->gswf, PORT_GSWF_LEGEND_FIRST + i));
    }
    return portShareShinesPaid(ranks, legend);
}

/* what either's places hold that the other hasn't got: added to out's counts. places: the two games' lists are the
   same (else the higher count of each, as before) */
static void ownJoinCounts(const Progress* a, const Progress* b, Progress* out, int places) {
    static uint8_t pa[IDS], pb[IDS], pu[IDS];
    const PortPlaceItem* list = NULL;
    unsigned key;
    int l, id, i, n = places ? portPlaceItems(&list, &key) : 0;
    memset(pa, 0, sizeof(pa));
    memset(pb, 0, sizeof(pb));
    memset(pu, 0, sizeof(pu));
    for (i = 0; i < n; i++) {
        if (list[i].item > 0 && list[i].item < IDS && list[i].flag < 0x2000) {
            const int x = bitOf(a->gswf, list[i].flag), y = bitOf(b->gswf, list[i].flag);
            pa[list[i].item] = (uint8_t)(pa[list[i].item] + x);
            pb[list[i].item] = (uint8_t)(pb[list[i].item] + y);
            pu[list[i].item] = (uint8_t)(pu[list[i].item] + (x | y));
        }
    }
    for (l = 0; l < LISTS; l++) {
        for (id = 0; id < IDS; id++) {
            out->count[l][id] = a->count[l][id] > b->count[l][id] ? a->count[l][id] : b->count[l][id];
        }
    }
    for (id = 1; id < IDS; id++) {
        if (pu[id] == 0) {
            continue;
        }
        if ((id >= KEY_ITEM_MIN && id < KEY_ITEM_MAX && id != ITEM_SHINE_SPRITE) || (id >= BADGE_MIN && id < BADGE_MAX)) {
            l = id < KEY_ITEM_MAX ? L_KEY : L_BADGE;
            out->count[l][id] =
                (uint8_t)portShareCount(a->count[l][id], b->count[l][id], pa[id], pb[id], pu[id]);
        } else if (id > ITEM_GOLD_BAR_X3 && id < ITEM_MAX) {
            /* (an item is used up: only when neither has used any found so far) */
            const int ca = a->count[L_HELD][id] + a->count[L_STORED][id],
                      cb = b->count[L_HELD][id] + b->count[L_STORED][id],
                      have = out->count[L_HELD][id] + out->count[L_STORED][id];
            if (ca >= pa[id] && cb >= pb[id]) {
                const int want = portShareCount(ca, cb, pa[id], pb[id], pu[id]);
                if (want > have) {
                    out->count[L_HELD][id] = (uint8_t)(out->count[L_HELD][id] + want - have);
                }
            }
        }
    }
    out->coins = a->coins > b->coins ? a->coins : b->coins;
    out->starPieces = (int16_t)clampTo(portShareCount(a->starPieces, b->starPieces, pa[ITEM_STAR_PIECE], pb[ITEM_STAR_PIECE],
                                                pu[ITEM_STAR_PIECE]), 0, 999);
    {
        int back;
        const int v = portShareShines(a->shines, b->shines, shinesPaid(a, NULL), shinesPaid(b, NULL), shinesPaid(a, b),
                                      pa[ITEM_SHINE_SPRITE], pb[ITEM_SHINE_SPRITE], pu[ITEM_SHINE_SPRITE], &back);
        if (back > 0) {
            ssLog("merge: %d Shine Sprites lost at an earlier join given back", back);
        }
        out->shines = (int16_t)clampTo(v, 0, 999);
    }
}

/* the chapters' stories (a randomizer file): theirs taken into this file, only ever up */
static unsigned ownTracks(const uint8_t* theirs) {
    int c;
    unsigned n = 0;
    if (!openStamp(gp->gsw)) {
        return 0;
    }
    for (c = 1; c <= 8; c++) {
        const uint8_t* t = theirs + PORT_OPEN_TRACKS + 2 * c;
        n += portOpenStoryTaken(c, t[0] | (t[1] << 8)) != 0;
    }
    return n;
}

/* ---- the play-time stamps (CLOCK rows): each file's own clock ----
 * A stamp (the contact lens ordered, Frankly reading, a shop's double points) is the file's play time then, high byte
 * first. Another file's clock is hours off either way, so a stamp's bytes never cross: what crosses is that it was
 * made. Taken as bytes, a player with a shorter file waited for hours, and that player's own time, sent back, ended
 * the other's wait at once. */
static int64_t clockGet(const uint8_t* p) {
    uint64_t v = 0;
    int i;
    for (i = 0; i < 8; i++) {
        v = v << 8 | p[i];
    }
    return (int64_t)v;
}

static void clockPut(uint8_t* p, int64_t t) {
    int i;
    for (i = 7; i >= 0; i--) {
        p[i] = (uint8_t)t;
        t = (int64_t)((uint64_t)t >> 8);
    }
}

/* theirs only: made here as long ago as it was there (now, from a game that doesn't say its clock). Each its own: kept */
static void ownClocksJoin(const Progress* r, const OwnTail* tail) {
    const int64_t now = gp->retraceLocalTime;
    int k;
    for (k = 0; k < SHARE_ROWS(kShareGsw); k++) {
        const int i = kShareGsw[k].first;
        int64_t theirs, ago;
        if (kShareGsw[k].rule != SHARE_CLOCK || clockGet(gp->gsw + i) != 0 || (theirs = clockGet(r->gsw + i)) == 0) {
            continue;
        }
        ago = tail != NULL && theirs > 0 && tail->now > theirs ? tail->now - theirs : 0;
        clockPut(gp->gsw + i, now - ago > 1 ? now - ago : 1);
        ssLog("merge: GSW %d: the other game's time, %lld s ago there, on this file's clock", i,
              (long long)(ago / OS_TIMER_CLOCK));
    }
}

/* a stamp made here: its eight bytes into a GSW message */
static size_t ownClocksOut(const Progress* now, uint8_t* buf, size_t cap) {
    size_t n = 0;
    int k, i;
    if (coopTogether()) {
        return 0;
    }
    for (k = 0; k < SHARE_ROWS(kShareGsw); k++) {
        const int first = kShareGsw[k].first;
        if (kShareGsw[k].rule != SHARE_CLOCK || !memcmp(now->gsw + first, G.shadow.gsw + first, 8) || n + 24 > cap) {
            continue;
        }
        for (i = first; i < first + 8; i++, n += 3) {
            const uint16_t w = (uint16_t)i;
            memcpy(buf + n, &w, 2);
            buf[n + 2] = now->gsw[i];
            ownOldSet(i, now->gsw[i]);
        }
    }
    return n;
}

/* another player's, just made: made here too, now */
static void ownClocksIn(const uint8_t* p, size_t n) {
    int k;
    size_t at;
    if (coopTogether()) {
        return;
    }
    for (k = 0; k < SHARE_ROWS(kShareGsw); k++) {
        const int first = kShareGsw[k].first;
        int got = 0, set = 0;
        if (kShareGsw[k].rule != SHARE_CLOCK) {
            continue;
        }
        for (at = 0; at + 3 <= n; at += 3) {
            const int i = (int)((uint16_t)rd16(p + at)) & 0x7FF;
            if (i >= first && i < first + 8) {
                got++;
                set |= p[at + 2] != 0;
            }
        }
        if (got) {
            /* (all eight and nothing in them: put back to none there. A game from before 0.7.1 sends only those of the
               bytes that changed) */
            clockPut(gp->gsw + first, got == 8 && !set ? 0 : gp->retraceLocalTime > 0 ? gp->retraceLocalTime : 1);
            memcpy(G.shadow.gsw + first, gp->gsw + first, 8);
            G.applied++;
            ssLog("merge: GSW %d: a time made in the other game: now, on this file's clock", first);
        }
    }
}

/* this game put words right for this file alone (share_cure_pc.c): not a change to send */
void portStateSyncWordsHere(int first, int n) {
    if (portStateSyncOn() && gp != NULL && first >= 0 && first + n <= 0x800) {
        memcpy(G.shadow.gsw + first, gp->gsw + first, (size_t)n);
    }
}

/* ---- the digest with a game from before 0.7.1 ----
 * Its digest takes in values this game keeps each player's own: the run rules' notes (which every file sets), play-time
 * stamps. So this game remembers what that player's game holds there (its whole progress, its changes since) and makes
 * the digest with those: the two are the same as long as everything shared is, and a real difference still shows. A
 * friend's rank in its pouch (Other.friends) can't be the same, nor what was missed on the way: without this it would
 * send its whole progress and take this one's every few seconds for as long as the room is open. Such a digest goes
 * out as one not to compare. */
#define OLD_APART_AT 3 /* digests in a row that differ in the story, one more than a merge again takes */
static uint8_t sOldHas[SS_PLAYERS + 1][0x800];
static uint8_t sOldApart[SS_PLAYERS + 1];

static int ownOldPlayer(int p) {
    return p >= 1 && p <= SS_PLAYERS && !coopTogether() && !(G.pl[p].caps & PLAYER_CAP_RANKS);
}

static int ownOldDiffers(int p) {
    return ownOldPlayer(p) && (sOldApart[p] >= OLD_APART_AT || G.pl[p].friends != 0);
}

/* a value 0.7.0 shares and this game doesn't */
static int ownOldOnly(int i) {
    return ownWord(i) && !oldOwnWord(i);
}

/* every older game here has that now (a host passes a change on as it came, to all) */
static void ownOldSet(int i, uint8_t v) {
    int p;
    for (p = 1; p <= SS_PLAYERS; p++) {
        sOldHas[p][i] = v;
    }
}

/* a whole progress came from p, and this file's went there: it takes the higher of each */
static void ownOldLook(int p, const Progress* mine, const Progress* r) {
    int i;
    if (p < 1 || p > SS_PLAYERS) {
        return;
    }
    for (i = 1; i < 0x800; i++) {
        const uint8_t sent = ownOut(mine, i);
        sOldHas[p][i] = r->gsw[i] > sent ? r->gsw[i] : sent;
    }
}

/* a change came */
static void ownOldIn(const uint8_t* p, size_t n) {
    size_t at;
    if (coopTogether()) {
        return;
    }
    for (at = 0; at + 3 <= n; at += 3) {
        const int i = (int)((uint16_t)rd16(p + at)) & 0x7FF;
        if (ownOldOnly(i)) {
            ownOldSet(i, p[at + 2]);
        }
    }
}

/* that player's own values into a digest's words */
static uint8_t ownOldWord(int p, int i, uint8_t mine) {
    return ownOldOnly(i) ? sOldHas[p][i] : mine;
}

/* a digest of p's compared: a story that never comes to be the same */
static int ownOldApart(int p, int same) {
    if (!ownOldPlayer(p)) {
        return 0;
    }
    sOldApart[p] = same ? 0 : sOldApart[p] < OLD_APART_AT ? sOldApart[p] + 1 : OLD_APART_AT;
    return sOldApart[p] >= OLD_APART_AT;
}

/* ---- the join itself ---- */

/* 0.7.0 made the two files one by its own rules: what came out otherwise here goes to that player alone. (Not as this
   game's changes: the others have made the join themselves) */
static void ownCorrect(int to, const Progress* a, const Progress* b, const Progress* out) {
    uint8_t buf[4096];
    size_t n = 0;
    int i, l;
    int16_t d[3];
    for (i = 0; i < 0x100; i++) {
        const uint32_t bits = oldSharedFlagBits(i) & sharedFlagBits(i), was = (a->gswf[i] | b->gswf[i]) & bits,
                       now = out->gswf[i] & bits;
        if (was != now && n + 10 <= sizeof(buf)) {
            const uint16_t w = (uint16_t)i;
            const uint32_t set = now & ~was, clr = was & ~now;
            memcpy(buf + n, &w, 2);
            memcpy(buf + n + 2, &set, 4);
            memcpy(buf + n + 6, &clr, 4);
            n += 10;
        }
    }
    if (n) {
        progressOut(to, SS_R_GSWF, buf, n);
    }
    for (i = 1, n = 0; i < 0x800; i++) {
        const uint8_t was = a->gsw[i] > b->gsw[i] ? a->gsw[i] : b->gsw[i];
        if (was != out->gsw[i] && !oldOwnWord(i) && !ownWord(i) && n + 3 <= sizeof(buf)) {
            const uint16_t w = (uint16_t)i;
            memcpy(buf + n, &w, 2);
            buf[n + 2] = out->gsw[i];
            n += 3;
        }
    }
    if (n) {
        progressOut(to, SS_R_GSW, buf, n);
    }
    for (l = 0, n = 0; l < LISTS; l++) {
        for (i = 1; i < IDS; i++) {
            const int was = a->count[l][i] > b->count[l][i] ? a->count[l][i] : b->count[l][i];
            const int more = (int)out->count[l][i] - was;
            if (more > 0 && n + 4 <= sizeof(buf)) {
                const int16_t v = (int16_t)i;
                buf[n] = (uint8_t)l;
                memcpy(buf + n + 1, &v, 2);
                buf[n + 3] = (uint8_t)(int8_t)more;
                n += 4;
            }
        }
    }
    if (n) {
        progressOut(to, SS_R_ITEMS, buf, n);
    }
    d[0] = 0;
    d[1] = (int16_t)(out->starPieces - (a->starPieces > b->starPieces ? a->starPieces : b->starPieces));
    d[2] = (int16_t)(out->shines - (a->shines > b->shines ? a->shines : b->shines));
    if (d[1] != 0 || d[2] != 0) {
        progressOut(to, SS_R_COUNTS, d, sizeof(d));
    }
    ssLog("merge: player %d's game is from before 0.7.1: told what came out otherwise here", to);
}

/* the whole progress of another game, made one with this file's. tail: what came after it, NULL from a game from
   before 0.7.1 */
static void ownJoin(const Progress* r, const OwnTail* tail) {
    static Progress mine, out; /* (large) */
    PouchData* pd = pouchGetPtr();
    const PortPlaceItem* list;
    const unsigned back = partyBack(); /* (by this file's own story) */
    unsigned key = 0, flags = 0, words = 0, items = 0, tracks;
    int i, l, id, places;
    portMemberMendNow(); /* (by this file's own counts, before the other's are in them) */
    marksLook(sRelFrom, r);
    readProgress(&mine);
    out = mine;
    places = portPlaceItems(&list, &key) > 0 && (tail == NULL || tail->places == key);
    ownJoinWords(&mine, r, &out);
    ownJoinCounts(&mine, r, &out, places);
    for (i = 0; i < 0x100; i++) {
        flags += (unsigned)__builtin_popcount(out.gswf[i] & ~mine.gswf[i]);
        if (mine.gswf[i] & ~out.gswf[i]) {
            ssLog("merge: GSWF word %d: %08x cleared (the player further in the story has it so)", i,
                  mine.gswf[i] & ~out.gswf[i]);
        }
        gp->gswf[i] = out.gswf[i];
    }
    for (i = 1; i < 0x800; i++) {
        if (out.gsw[i] != gp->gsw[i] && !notTakenWord(i)) {
            gp->gsw[i] = out.gsw[i];
            words++;
        }
    }
    if (out.gsw0 > gp->gsw0) {
        ssLog("merge: story %d -> %d (the other game's is further)", gp->gsw0, out.gsw0);
        gp->gsw0 = out.gsw0;
    }
    tracks = ownTracks(r->gsw);
    ownClocksJoin(r, tail);
    if (tail == NULL) {
        ownOldLook(sRelFrom, &mine, r);
    }
    if (!memcmp(r->area, mine.area, 4)) {
        for (i = 0; i < 0x10; i++) {
            gp->lswf[i] |= r->lswf[i];
        }
        for (i = 0; i < 0x400; i++) {
            if (r->lsw[i] > gp->lsw[i]) {
                gp->lsw[i] = r->lsw[i];
            }
        }
    }
    for (l = 0; l < LISTS; l++) {
        for (id = 1; id < IDS; id++) {
            int n;
            for (n = mine.count[l][id]; n < out.count[l][id] && addItem(l, id); n++) {
                items++;
            }
        }
    }
    if (out.shines != mine.shines || out.starPieces != mine.starPieces) {
        ssLog("merge: Shine Sprites %d and %d -> %d, Star Pieces %d and %d -> %d", mine.shines, r->shines, out.shines,
              mine.starPieces, r->starPieces, out.starPieces);
    }
    pd->coins = out.coins;
    pd->starPieceCount = out.starPieces;
    pd->shineSpriteCount = out.shines;
    if (ssNetIsHost() && (out.coins != mine.coins || out.starPieces != mine.starPieces || out.shines != mine.shines)) {
        sCountsAbs = 1; /* (every guest gets the counts as they are now, not the older ones) */
    }
    applyStats(&r->stats, 1, peerParty(&r->stats, 0), back);
    if (pd->starPowersObtained != mine.stats.starPowers) {
        portOpenStarStone(); /* (a randomizer file: the Star Power is by how many stars, in any order) */
    }
    if (openStamp(gp->gsw)) {
        for (i = 1; i < 8; i++) { /* (a partner away in a scene there comes back here too: portOpenPartyJoin) */
            const uint8_t bit = (uint8_t)(1u << i);
            if (pd->partyData[i].flags & POUCH_PARTY_FLAG_JOINED) {
                gp->gsw[PORT_OPEN_AWAY] &= (uint8_t)~bit;
            } else {
                gp->gsw[PORT_OPEN_AWAY] |= r->gsw[PORT_OPEN_AWAY] & bit;
            }
        }
    }
    G.merges++;
    ssLog("merge: joined the other game's progress: +%u flags, +%u words, +%u items, story %d, coins %d%s%s", flags,
          words, items, gp->gsw0, pd->coins, tracks ? ", chapters further" : "",
          places ? "" : ", places not counted (other placements)");
    if (tail == NULL && sRelFrom >= 1 && sRelFrom <= SS_PLAYERS && (ssNetIsHost() || sRelFrom == 1)) {
        ownCorrect(sRelFrom, &mine, r, &out);
    }
}

/* the whole progress as it is sent: with its tail, and (each their own game) without what is this player's alone and what
   this file alone was given. An older game would take it: a run's own rules (0.7.0), the gifts and payments a file had
   (0.7.1), which its player then never got */
static void ownSnapshotSend(int to, Progress* p) {
    static uint8_t sOut[sizeof(Progress) + sizeof(OwnTail) + sizeof(kOwnFile)];
    const PortPlaceItem* list;
    OwnTail t;
    unsigned key = 0;
    if (!coopTogether()) {
        int i;
        for (i = 1; i < 0x800; i++) {
            if (!oldOwnWord(i)) {
                p->gsw[i] = ownOut(p, i);
            }
        }
        for (i = 0; i < 0x100; i++) {
            p->gswf[i] &= ~shareFlagBits(i, BITS_MARKS);
        }
    }
    memcpy(sOut, p, sizeof(*p));
    memcpy(t.magic, "OWN1", 4);
    portPlaceItems(&list, &key);
    t.places = key;
    t.now = gp->retraceLocalTime;
    memcpy(sOut + sizeof(*p), &t, sizeof(t));
    memcpy(sOut + sizeof(*p) + sizeof(t), kOwnFile, sizeof(kOwnFile));
    /* (tests: as a game from before this) */
    progressOut(to, SS_R_SNAPSHOT, sOut, getenv("TTYD_SYNC_OLD_JOIN") != NULL ? sizeof(*p) : sizeof(sOut));
}

static const OwnTail* ownTailOf(const uint8_t* p, size_t n) {
    static OwnTail t;
    if (n < sizeof(Progress) + sizeof(OwnTail) || memcmp(p + sizeof(Progress), "OWN1", 4) != 0) {
        return NULL;
    }
    memcpy(&t, p + sizeof(Progress), sizeof(t));
    return &t;
}

static int ownFileSaid(const uint8_t* p, size_t n) {
    return ownTailOf(p, n) != NULL && n >= sizeof(Progress) + sizeof(OwnTail) + sizeof(kOwnFile) &&
           !memcmp(p + sizeof(Progress) + sizeof(OwnTail), kOwnFile, sizeof(kOwnFile));
}

/* ---- live: the chapters' stories ---- */

/* this file's chapters' stories changed: both bytes of each into a GSW message (a game from before 0.7.1 leaves them
   out: they were each file's own). The bytes added */
static size_t ownTracksOut(const Progress* now, uint8_t* buf, size_t cap) {
    size_t n = 0;
    int c;
    if (coopTogether() || !openStamp(now->gsw)) {
        return 0;
    }
    for (c = 1; c <= 8; c++) {
        const int i = PORT_OPEN_TRACKS + 2 * c;
        if (memcmp(now->gsw + i, G.shadow.gsw + i, 2) != 0 && n + 6 <= cap) {
            const uint16_t w[2] = {(uint16_t)i, (uint16_t)(i + 1)};
            memcpy(buf + n, &w[0], 2);
            buf[n + 2] = now->gsw[i];
            memcpy(buf + n + 3, &w[1], 2);
            buf[n + 5] = now->gsw[i + 1];
            n += 6;
        }
    }
    if (now->gsw[PORT_OPEN_AWAY] != G.shadow.gsw[PORT_OPEN_AWAY] && n + 3 <= cap) {
        const uint16_t w = PORT_OPEN_AWAY;
        memcpy(buf + n, &w, 2);
        buf[n + 2] = now->gsw[PORT_OPEN_AWAY];
        n += 3;
    }
    return n;
}

/* a GSW message's (before its other words) */
static void ownTracksIn(const uint8_t* p, size_t n) {
    uint8_t v[20] = {0}, has[20] = {0};
    size_t at;
    int c;
    if (coopTogether() || !openStamp(gp->gsw)) {
        return;
    }
    for (at = 0; at + 3 <= n; at += 3) {
        const int i = (int)((uint16_t)rd16(p + at)) & 0x7FF;
        if (i >= PORT_OPEN_TRACKS && i < PORT_OPEN_TRACKS + 20) {
            v[i - PORT_OPEN_TRACKS] = p[at + 2];
            has[i - PORT_OPEN_TRACKS] = 1;
        } else if (i == PORT_OPEN_AWAY) {
            gp->gsw[i] = G.shadow.gsw[i] = p[at + 2] & 0xFE;
        }
    }
    for (c = 1; c <= 8; c++) {
        if (has[2 * c] && has[2 * c + 1] && portOpenStoryTaken(c, v[2 * c] | (v[2 * c + 1] << 8))) {
            memcpy(G.shadow.gsw + PORT_OPEN_TRACKS + 2 * c, gp->gsw + PORT_OPEN_TRACKS + 2 * c, 2);
            G.applied++;
        }
    }
}

/* ---- live: one place emptied by two players at once ----
 * Each had it in their own room before the other's word came: both pouches got one, and each game added the other's.
 * The host sees it (a guest says a place's flag is set that is set here already: said before it had heard so) and takes
 * one back from everybody, as a change of its own. */
#define TWICE_FRAMES 180
#define TWICE_MAX 16
typedef struct OwnGain {
    short id;
    uint8_t from, used;
    unsigned at;
} OwnGain;
static OwnGain sGain[TWICE_MAX], sTwice[TWICE_MAX];
static unsigned sGains, sTwices;
static short sTakeBack[TWICE_MAX];
static int sTakeBacks;

static int gainMatch(OwnGain* t, int id) {
    int i;
    for (i = 0; i < TWICE_MAX; i++) {
        if (t[i].id == id && t[i].from == sRelFrom && !t[i].used && G.frame - t[i].at < TWICE_FRAMES) {
            t[i].used = 1;
            return 1;
        }
    }
    return 0;
}

static void gainNote(OwnGain* t, unsigned* n, int id) {
    OwnGain* g = &t[(*n)++ % TWICE_MAX];
    g->id = (short)id;
    g->from = (uint8_t)sRelFrom;
    g->used = 0;
    g->at = G.frame;
}

static void takeBackLater(int id) {
    if (sTakeBacks < TWICE_MAX) {
        sTakeBack[sTakeBacks++] = (short)id;
    }
}

static int twiceLooks(void) {
    return ssNetIsHost() && !coopTogether() && sRelFrom >= 2;
}

/* a guest set flags of word w that are set here already */
static void ownTwiceFlags(int w, uint32_t both) {
    const PortPlaceItem* list;
    unsigned key;
    int i, n;
    if (both == 0 || !twiceLooks()) {
        return;
    }
    n = portPlaceItems(&list, &key);
    for (i = 0; i < n; i++) {
        if ((list[i].flag >> 5) == w && (both >> (list[i].flag & 31) & 1)) {
            ssLog("merge: place %d emptied by player %d too, at the same moment (item %d)", list[i].flag, sRelFrom,
                  list[i].item);
            if (gainMatch(sGain, list[i].item)) {
                takeBackLater(list[i].item);
            } else {
                gainNote(sTwice, &sTwices, list[i].item);
            }
        }
    }
}

/* a guest's pouch got n of an item */
static void ownTwiceGain(int id, int n) {
    if (!twiceLooks()) {
        return;
    }
    for (; n > 0; n--) {
        if (gainMatch(sTwice, id)) {
            takeBackLater(id);
        } else {
            gainNote(sGain, &sGains, id);
        }
    }
}

/* before this frame's own changes go out */
static void ownTwiceFrame(void) {
    PouchData* pd;
    int i;
    if (sTakeBacks == 0 || gp == NULL) {
        return;
    }
    pd = pouchGetPtr();
    for (i = 0; i < sTakeBacks; i++) {
        const int id = sTakeBack[i];
        ssLog("merge: one item %d taken back: two players emptied its place at once", id);
        if (id == ITEM_SHINE_SPRITE) {
            pd->shineSpriteCount = (s16)(pd->shineSpriteCount > 0 ? pd->shineSpriteCount - 1 : 0);
        } else if (id == ITEM_STAR_PIECE) {
            pd->starPieceCount = (s16)(pd->starPieceCount > 0 ? pd->starPieceCount - 1 : 0);
        } else {
            removeItem(id < KEY_ITEM_MAX ? L_KEY : id >= BADGE_MIN && id < BADGE_MAX ? L_BADGE : L_HELD, id);
        }
    }
    sTakeBacks = 0;
}

/* ---- live: the week's Star Piece ----
 * A raid pays each file its Star Piece of the week in that player's own game, but where the file was given the week's
 * before (raid_aurora.c). Whoever is given it says so, as a file that wasn't would lose it to the host's counts; with two
 * or more given it, each had one from every other as well. It's one piece for the room: said with its week, it is added
 * where this raid hasn't paid it, once. An older game doesn't say it, and adds each one said (the host's counts put that
 * right). To an older host nobody says it before its counts show that its own file wasn't given it. */

/* another player's file was given the week's piece: 1 when this one has it from the same raid */
static int weekPieceSame(int week) {
    if (G.pieceWeek == week + 1) {
        G.pieceOwed = 0; /* (the host has theirs) */
        return 1;
    }
    G.pieceWeek = (int16_t)(week + 1);
    raidWeekTaken(week); /* (this file's of that week, then: no other) */
    return 0;
}

/* the raid is over here, and paid this file its piece: with an older host it isn't said yet */
static void weekPieceWaits(void) {
    if (G.paidPieces != 0 && !ssNetIsHost() && !(G.pl[1].caps & PLAYER_CAP_ROUNDS)) {
        G.pieceOwed = G.paidPieces;
        G.pieceAsked = 0;
        G.paidPieces = 0;
    }
}

/* an older host's counts, with s Star Pieces: how many more this file has, and whether they are told now. The guests one
   after another, so that the second hears of the first's */
static int weekPieceOwed(int s, int* told) {
    const int owed = G.pieceOwed;
    *told = 0;
    if (owed == 0 || s >= pouchGetPtr()->starPieceCount) {
        G.pieceOwed = 0; /* (its file was given it too) */
        return 0;
    }
    if (!sFlushing && ++G.pieceAsked >= ssNetMe() - 1) { /* (counts that waited here may be from before the raid) */
        G.pieceOwed = 0;
        G.paidPieces = (int16_t)owed;
        *told = 1;
    }
    return owed;
}
