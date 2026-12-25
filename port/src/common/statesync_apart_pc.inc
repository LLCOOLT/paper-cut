/* A guest alone in another room (onl-bundle, onl-apart; port/online_wire.h's RoomGoMsg, RoomOkMsg, TxHead). Included by
 * statesync_pc.c. Not built yet: what crosses is checked here, and the host says no to every ask. */

static struct {
    ShopMsg sent[SS_PLAYERS + 1]; /* the host: its shops as each guest heard them last (rev left out) */
    int told[SS_PLAYERS + 1];
    ShopMsg shop; /* a guest: the host's shops (shopHave) */
    int shopHave;
} AP;

_Static_assert(offsetof(BadgeShopWork, pad_116) == 0x116 && offsetof(BadgeShopWork, bottakuru_table) == 3 * STOCK_SMALL &&
                   sizeof(((BadgeShopWork*)0)->bteresa_table) == STOCK_LARGE,
               "ShopMsg's tables are BadgeShopWork's");

#define PLAY_TIME_MAX ((int64_t)OS_TIMER_CLOCK * 359999999) /* (where the game stops counting) */

/* the host's shops now */
static void shopFill(ShopMsg* m) {
    const PouchData* pd = pouchGetPtr();
    int i;
    memset(m, 0, sizeof(*m));
    m->points = clampTo(pd->shopPoints, 0, 300);
    m->gifts = (uint16_t)pd->shopPointRewardFlags;
    memcpy(m->small[STOCK_HOWZ], bdsw->special_table, STOCK_SMALL);
    memcpy(m->small[STOCK_BARGAIN], bdsw->bargain_table, STOCK_SMALL);
    memcpy(m->small[STOCK_DAZZLE], bdsw->starmaniac_table, STOCK_SMALL);
    memcpy(m->large[STOCK_CHARLIETON - STOCK_CHARLIETON], bdsw->bottakuru_table, STOCK_LARGE);
    memcpy(m->large[STOCK_PARLOR - STOCK_CHARLIETON], bdsw->bteresa_table, STOCK_LARGE);
    for (i = 0; i < 5; i++) {
        const int32_t b = bdsw->bargainBadges[i];
        m->bargain[i] = b >= BADGE_MIN && b < BADGE_MAX ? b : 0;
    }
    m->bargainNum = clampTo(bdsw->bargainNum, 0, 5);
    m->restock = bdsw->restockFlags & BADGESHOP_RESTOCK_PENDING;
}

/* the host: its shops to that guest, if it hasn't heard them as they are */
static void shopTo(int p, const ShopMsg* now) {
    if (!(ssNetAbil(p) & SS_ABIL_APART) || !ssNetLinked(p) || ssNetWaits(p) ||
        (AP.told[p] && memcmp(&AP.sent[p], now, sizeof(*now)) == 0)) {
        return;
    }
    AP.sent[p] = *now;
    AP.told[p] = 1;
    {
        ShopMsg m = *now;
        m.rev = W.outRev;
        ssNetSendRelTo(p, SS_R_SHOP, &m, sizeof(m));
    }
}

/* a guest: the host's shops, kept for when it goes alone (onl-apart; NULL not heard) */
static const ShopMsg* apartShop(void) {
    return AP.shopHave ? &AP.shop : NULL;
}

static void shopRel(int from, const uint8_t* p, size_t n) {
    ShopMsg m;
    int i, bad;
    if (n < sizeof(m)) {
        wireDrop(from, SS_R_SHOP, "too short");
        return;
    }
    memcpy(&m, p, sizeof(m));
    bad = m.points < 0 || m.points > 300 || m.bargainNum < 0 || m.bargainNum > 5 || m.reserved != 0 ||
          (m.restock & ~BADGESHOP_RESTOCK_PENDING);
    for (i = 0; i < 5; i++) {
        bad |= m.bargain[i] != 0 && (m.bargain[i] < BADGE_MIN || m.bargain[i] >= BADGE_MAX);
    }
    if (bad) {
        wireDrop(from, SS_R_SHOP, "shops no game has");
        return;
    }
    AP.shop = m;
    AP.shopHave = 1;
    if (sWireTest) {
        ssLog("wire: test: the host's shops: %d points, prizes %#x, %d bargains, stock %08x", m.points, m.gifts,
              (int)m.bargainNum, (unsigned)fnv(m.small, sizeof(m.small) + sizeof(m.large), 0xCBF29CE484222325ull));
    }
}

static void apartAnswer(int to, uint32_t ask, uint8_t why, uint32_t grant) {
    RoomOkMsg m;
    if (why == ROOM_YES && bdsw != NULL) {
        ShopMsg now;
        shopFill(&now);
        shopTo(to, &now); /* (before the yes: the room's scripts read it as they start) */
    }
    memset(&m, 0, sizeof(m));
    m.playTime = gp == NULL || gp->retraceLocalTime < 0 ? 0 : gp->retraceLocalTime > PLAY_TIME_MAX ? PLAY_TIME_MAX : gp->retraceLocalTime;
    m.ask = ask;
    m.rev = W.outRev;
    m.why = why;
    m.grant = why == ROOM_YES ? grant : 0;
    ssNetSendRelTo(to, SS_R_ROOM_OK, &m, sizeof(m));
}

/* the host: a guest asks to go alone (checked) */
static void apartAsked(int from, const RoomGoMsg* m) {
    apartAnswer(from, m->ask, sWireTest ? ROOM_YES : ROOM_NO_RULE, sWireTest ? m->ask | 1u : 0); /* (tests: a yes) */
}

/* a guest: the host's answer (checked) */
static void apartAnswered(const RoomOkMsg* m) {
    if (sWireTest) {
        ssLog("wire: test: the host's file has played %lld s, its shops %s", (long long)(m->playTime / OS_TIMER_CLOCK),
              apartShop() != NULL ? "heard" : "not heard yet");
    }
}

/* the host: this bundle isn't taken, and its guest hears why. The first refusal stands until that guest starts again */
static void apartRefuse(const TxHead* h, uint8_t why) {
    const WorldDone* d = worldDoneOf(h->who);
    if (d != NULL && (d->refused || h->bundle <= d->upTo)) {
        return;
    }
    worldDoneSet(h->who, d != NULL ? d->upTo : 0, why);
}

/* the host: a guest's bundle, whole and in range (checked) */
static void apartBundle(int from, const TxHead* h, const TxChange* c) {
    (void)from;
    (void)h;
    (void)c;
}

/* a change with every number where the game has one (what it was before is the host's to compare): DONE_OK, or why it
   can't be taken */
static uint8_t txWhy(const TxChange* in) {
    TxChange copy = *in;
    const TxChange* c = &copy;
    const int expect = (copy.op & TX_EXPECT) != 0;
    static const struct {
        int32_t index, most;
    } kRange[TX_COUNT] = {
        [TX_GSWF] = {0x100 * 32, 1}, [TX_GSW] = {0x800, 255}, [TX_LSWF] = {0x10 * 32, 1}, [TX_LSW] = {0x400, 255},
        [TX_ITEM] = {IDS, 255}, [TX_COINS] = {1, 9999}, [TX_STAR_PIECES] = {1, 999}, [TX_SHINES] = {1, 999},
        [TX_POINTS] = {1, 100}, [TX_LEVEL] = {1, 99}, [TX_PARTY] = {4, 0xFFFF}, [TX_STAT] = {4, 0xFFFF},
        [TX_SHOP_POINTS] = {1, 300}, [TX_SHOP_GIFT] = {16, 1}, [TX_GSW_ADD] = {0x800, 255},
        [TX_STOCK] = {STOCK_LARGE, 255},
    };
    int ok;
    copy.op &= (uint8_t)~TX_EXPECT;
    if (c->op < 1 || c->op >= TX_COUNT) {
        return DONE_NO_KIND;
    }
    if (c->index >= kRange[c->op].index || c->before < 0 || c->after < 0 ||
        c->before > kRange[c->op].most || c->after > kRange[c->op].most ||
        (expect && (c->before != c->after || c->op == TX_GSW_ADD || c->op == TX_LEVEL))) {
        return DONE_NO_VALUE;
    }
    switch (c->op) {
        case TX_GSW:
            ok = c->list == 0 && c->index != 0 && !ownWord(c->index); /* (0: the story's step, never a guest's) */
            break;
        case TX_GSW_ADD:
            ok = c->list == 0 && c->index != 0 && !ownWord(c->index) && c->before == 0 && c->after > 0;
            break;
        case TX_ITEM:
            ok = c->list < LISTS && c->index > 0 && itemOk(c->list, c->index);
            break;
        case TX_LEVEL:
            ok = c->list < 3 && c->after == c->before + 1;
            break;
        case TX_PARTY:
            ok = c->list < 8;
            break;
        case TX_STOCK:
            ok = c->list < STOCK_TABLES && (c->list >= STOCK_CHARLIETON || c->index < STOCK_SMALL);
            break;
        default:
            ok = c->list == 0;
            break;
    }
    return ok ? DONE_OK : DONE_NO_VALUE;
}

static void apartRel(int from, int type, const uint8_t* p, size_t n) {
    if (type == SS_R_ROOM_GO) {
        RoomGoMsg m;
        if (n < sizeof(m)) {
            wireDrop(from, type, "too short");
            return;
        }
        memcpy(&m, p, sizeof(m));
        if (!ssMapNameOk(m.map, sizeof(m.map)) || memchr(m.entrance, 0, sizeof(m.entrance)) == NULL) {
            wireDrop(from, type, "no such room");
            return;
        }
        apartAsked(from, &m);
    } else if (type == SS_R_ROOM_OK) {
        RoomOkMsg m;
        if (n < sizeof(m)) {
            wireDrop(from, type, "too short");
            return;
        }
        memcpy(&m, p, sizeof(m));
        if (m.why >= ROOM_NO_COUNT) {
            m.why = ROOM_NO_RULE; /* (a later game's reason: a no all the same) */
        }
        if ((m.why == ROOM_YES) != (m.grant != 0) || m.playTime < 0 ||
            m.playTime > PLAY_TIME_MAX) {
            wireDrop(from, type, "neither a yes nor a no");
            return;
        }
        apartAnswered(&m);
    } else if (type == SS_R_SHOP) {
        shopRel(from, p, n);
    } else {
        static TxChange sIn[TX_CHANGES_MAX];
        TxHead h;
        int i;
        if (n < sizeof(h)) {
            wireDrop(from, type, "too short");
            return;
        }
        memcpy(&h, p, sizeof(h));
        if (h.changes < 1 || h.changes > TX_CHANGES_MAX || n < sizeof(h) + h.changes * sizeof(TxChange) ||
            h.bundle == 0 || h.who == 0 || h.who != ssNetCountName(from) || (h.flags & ~TX_RESTART)) {
            wireDrop(from, type, "a bundle that doesn't add up");
            return;
        }
        memcpy(sIn, p + sizeof(h), h.changes * sizeof(TxChange));
        for (i = 0; i < h.changes; i++) {
            const uint8_t why = txWhy(&sIn[i]);
            if (why != DONE_OK) {
                /* (whole in shape, so its guest gets an answer: a newer game's kind of change, or a value none has) */
                wireDrop(from, type, why == DONE_NO_KIND ? "a kind of change this game doesn't know" : "a change no game makes");
                apartRefuse(&h, why);
                return;
            }
        }
        apartBundle(from, &h, sIn);
    }
}

static void apartFrame(void) {
    static ShopMsg sNow;
    int p;
    if (!(ssNetAbilOwn() & SS_ABIL_APART) || !worldHost() || !G.baseline || bdsw == NULL || gp == NULL ||
        G.seq != SEQ_GAME) {
        return;
    }
    shopFill(&sNow);
    for (p = 2; p <= SS_PLAYERS; p++) {
        shopTo(p, &sNow);
    }
}

static void apartSession(int player, int fresh) {
    if (fresh && player >= 1 && player <= SS_PLAYERS) {
        AP.told[player] = 0;
        AP.shopHave = ssNetIsHost() ? AP.shopHave : 0;
    }
}

static void apartReset(void) {
    memset(&AP, 0, sizeof(AP));
}
