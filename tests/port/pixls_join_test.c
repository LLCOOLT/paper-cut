/* Native test: the Pixls at a room's door (statesync_net_pc.c joinAdopt, refusal and ssNetAdoptPixls, the real code, with
 * the real hellos of both games). A guest joins a host, a Pixl comes out in the host's game or goes, a battle brings the
 * host's switch along (statesync_battle_pc.c takeInvite), the guest's link drops for a moment and it comes back, with
 * another player still linked to the host or none: every mix of the disc linked, the switch, "Pixl moves" and who is out
 * in each file. Only one who joins without the disc while a Pixl is out is turned away; nobody who was in the room is. With
 * the disc in both games the guest plays on the host's switch and moves, from the join on, and has its own back after.
 * Then Luigi's partners switched in the room (luigiRooms), more mods of the players' own than a hello has room for
 * (longMods), and what holds a word while a place is kept (wordHeld). */
#include "../../port/src/common/statesync_net_pc.c"

typedef struct {
    const char* key;
    int v, known, def;
} Setting;
typedef struct {
    int disc, out;     /* Super Paper Mario linked; a Pixl out in this game's own file */
    int said;          /* what its hello said last (held while linked) */
    uint64_t nonce, met;
    Setting set[4];    /* pixls, pixl_moves, one of the Pixls' picks, and luigi_partners */
    int saidLuigi, noFit; /* (its disc's models aren't those Luigi's partners need) */
} Side;
static Side sHostSide, sGuestSide, *sAt;
static int sLinked, sHostKnown, sForce = -1, sForceLuigi = -1, sOldHost, sNotices;

static Setting* find(const char* key) {
    int i;
    for (i = 0; i < 4; i++) {
        if (sAt->set[i].key != NULL && strcmp(sAt->set[i].key, key) == 0) {
            return &sAt->set[i];
        }
    }
    return NULL;
}
int portSettingsExtraRaw(const char* key, int* v) {
    const Setting* s = find(key);
    if (s == NULL || !s->known) {
        return 0;
    }
    *v = s->v;
    return 1;
}
void portSettingsExtraForce(const char* key, const char* text) {
    Setting* s = find(key);
    if (s != NULL) {
        s->v = atoi(text);
        s->known = 1;
    }
}
int portSettingsExtraToDefault(const char* key) {
    Setting* s = find(key);
    if (s != NULL) {
        s->v = s->def;
        s->known = 0;
    }
    return 1;
}
void portSettingsExtraSaveAs(const char* key, int on, int v) { (void)key, (void)on, (void)v; }
void portSettingsApply(void) {}
void portGameplusDeclare(void) {}
void portSpmPixlDeclare(void) {}
void portCoopNotice(const char* t) { (void)t, sNotices++; }
int pixlOwnMoves(void) { return sAt->set[1].v; }
int portSpmLinked(void) { return sAt->disc; }
int pixlPlayChanged(void) {
    /* (a co-op guest's Pixls are the host's: portStateSyncCoopHostWorn, while his word is known here) */
    const int out = sAt == &sGuestSide && sHostKnown ? sHostSide.out && sHostSide.disc && sHostSide.set[0].v : sAt->out;
    return sForce >= 0 ? sForce : sAt->disc && sAt->set[0].v && out;
}
int portStateSyncLinked(void) { return sLinked; }
int portPm64Linked(void) { return 0; }
int portLuigiFriendsFit(void) { return !sAt->noFit; }
int portLuigiPartnersSetting(void) { return sForceLuigi >= 0 ? sForceLuigi : !sAt->noFit && sAt->set[3].v; }
const char* portPm64OnlineToken(void) { return ""; }
#ifdef PORT_MODS
const char* portModsOnlineList(void) { return ""; }
#endif
const PortVersionInfo* portVersionSelf(void) {
    static const PortVersionInfo k = {.version = "G8ME01", .id = "G8ME01", .label = "US", .shortName = "us"};
    return &k;
}
const char* portBuildVersion(void) { return "test"; }
const char* portSyncLowestVersion(unsigned p) { (void)p; return "0.7.1"; }
uint32_t portSyncPackVersion(const char* v) { (void)v; return 0; }
void portOnlineStatusLogLine(const char* t) { (void)t; }

/* this game's turn: linked or not to anyone as its hello is made, its word held as it was when it is */
static void at(Side* s, int linked) {
    sAt = s;
    S.host = s == &sHostSide;
    S.nonce = s->nonce;
    memset(S.peer, 0, sizeof(S.peer));
    S.peer[0].peerNonce = s->met;
    S.on = S.host && s->met != 0;
    if (S.on) { /* (the host keeps his place: dropped a second ago) */
        S.peer[0].used = 1;
        S.peer[0].player = 2;
        S.peer[0].conn = BAD_SOCKET;
        S.peer[0].w.upAt = ssNetMs() - 1000;
    }
    sForce = s->said;
    sForceLuigi = s->saidLuigi;
    sLinked = 0;
    (void)pixlsOnlineToken();
    (void)luigiOnlineToken();
    sForce = sForceLuigi = -1;
    sLinked = linked;
    s->said = pixlsOnlineToken()[0] != '\0';
    s->saidLuigi = luigiOnlineToken()[0] != '\0';
}

/* the two hellos cross; 0 the guest is in, 1 the host turned it away, 2 it stops by itself */
static int meet(int hostLinked) {
    Hello h, g;
    char why[256];
    int no = 0;
    at(&sGuestSide, 0);
    fillHello(&g, NULL, 0, 0);
    at(&sHostSide, hostLinked);
    fillHello(&h, NULL, 0, 0);
    if (sOldHost) {
        char* moves = strstr(h.match, ",pixl_moves="); /* (0.7.1's list has none) */
        if (moves != NULL) {
            memset(moves, 0, sizeof(h.match) - (size_t)(moves - h.match));
        }
    }
    no = refusal(&g, why, sizeof(why)) ? 1 : 0;
    at(&sGuestSide, 0);
    joinAdopt(&h);
    no = refusal(&h, why, sizeof(why)) ? 2 : no;
    sGuestSide.said = pixlsOnlineToken()[0] != '\0';
    sGuestSide.saidLuigi = luigiOnlineToken()[0] != '\0';
    if (no == 0) {
        sGuestSide.met = sHostSide.nonce;
        sHostSide.met = sGuestSide.nonce;
        sHostKnown = 1;
    }
    return no;
}

static void setUp(Side* s, int disc, int on, int own, int out, int known, uint64_t nonce) {
    const Side k = {disc, out, 0, nonce, 0, {{"pixls", on, 1, 1}, {"pixl_moves", own, known, 1}, {"spm_pixl_on_1", out, 1, 1}, {"luigi_partners", 0, 1, 0}}};
    *s = k;
}

#define BIT(k) (m >> (k) & 1)

/* the host switches Luigi's partners in the room, on or off, and the guest's link drops for a moment. While linked the word
   stays what it was. Back with the host, the guest has the host's switch now if nobody else is linked there (its own back
   after), and is never kept out, not even one whose disc can't bring them. 0 right, else which was wrong */
static int luigiRooms(void) {
    int m;
    for (m = 0; m < 1 << 3; m++) {
        const int from = BIT(0), others = BIT(1), noFit = BIT(2), own = 1 - from;
        setUp(&sHostSide, 0, 0, 0, 0, 1, 0x1111);
        setUp(&sGuestSide, 0, 0, 0, 0, 1, 0x2222);
        sHostSide.set[3].v = from;
        sGuestSide.set[3].v = own;
        sGuestSide.noFit = noFit;
        sHostKnown = sOldHost = sAdoptN = sAdoptTold = 0;
        if ((meet(0) != 0) != (from && noFit)) {
            return 10 * m + 1; /* (at the door only one who can't bring them is turned away, and only by a host who has them) */
        }
        if (from && noFit) {
            continue;
        }
        if (!noFit && sGuestSide.set[3].v != from) {
            return 10 * m + 2;
        }
        sHostSide.set[3].v = !from;
        at(&sHostSide, 1);
        if ((strstr(modsName(), "luigip") != NULL) != from) {
            return 10 * m + 3;
        }
        if (meet(others) != 0) {
            return 10 * m + 4;
        }
        if (!noFit && sGuestSide.set[3].v != (others ? from : !from)) {
            return 10 * m + 5;
        }
        at(&sGuestSide, 0);
        ssNetJoinAdoptBack("the test");
        if (sGuestSide.set[3].v != own) {
            return 10 * m + 6;
        }
    }
    return 0;
}

/* the players' own mods, more of them than a hello has room for (15 names of 20 letters): the same in both games, one
   of the last ones another, one more there, or few in one game. Both games are 1.0's, or one is 0.7.1's, which cuts its
   list and says nothing of it. Then with Luigi's partners on in the host's game: their word went with the end of the
   list. 0 right, else which was wrong */
static char sMods[2][400];
static void modsSet(int who) { /* 0 the host's, 1 the guest's */
#ifdef _WIN32
    _putenv_s("TTYD_SYNC_MODS", sMods[who]);
#else
    setenv("TTYD_SYNC_MODS", sMods[who], 1);
#endif
}
/* as meet(), each with its own mods, the guest's look last (its why); old: that one's hello as 0.7.1 says it (1 the
   host's, 2 the guest's), and what it makes of the other's left out */
static int modsMeet(int old, char* why, size_t cap) {
    Hello h, g;
    int no;
    modsSet(1);
    at(&sGuestSide, 0);
    fillHello(&g, NULL, 0, 0);
    modsSet(0);
    at(&sHostSide, 0);
    fillHello(&h, NULL, 0, 0);
    h.links &= old == 1 ? 15u : ~0u;
    g.links &= old == 2 ? 15u : ~0u;
    no = old != 1 && refusal(&g, why, cap) ? 1 : 0;
    modsSet(1);
    at(&sGuestSide, 0);
    if (old != 2) {
        joinAdopt(&h);
        no = refusal(&h, why, cap) ? 2 : no;
    }
    return no;
}
static int longMods(void) {
    char why[256];
    int k, i, bad = 0;
    for (k = 0; k < 8 && bad == 0; k++) {
        const int luigi = k >= 6, old = k == 4 ? 1 : k == 5 ? 2 : 0;
        int r;
        for (i = 0; i < 2; i++) {
            int m, n = 0;
            const int most = k == 3 && i == 0 ? 3 : 15;
            sMods[i][0] = '\0';
            for (m = 0; m < most; m++) {
                n += snprintf(sMods[i] + n, sizeof(sMods[i]) - (size_t)n, "%s%c.some-mod-of-mine-%c", m > 0 ? "," : "", 'a' + m,
                              k == 1 && i == 1 && m == 13 ? 'y' : 'x');
            }
            if (k == 2 && i == 1) {
                snprintf(sMods[i] + n, sizeof(sMods[i]) - (size_t)n, ",z.one-more");
            }
        }
        setUp(&sHostSide, 0, 0, 0, 0, 1, 0x1111);
        setUp(&sGuestSide, 0, 0, 0, 0, 1, 0x2222);
        sHostSide.set[3].v = luigi;
        sGuestSide.noFit = k == 7;
        sHostKnown = sOldHost = sAdoptN = sAdoptTold = 0;
        r = modsMeet(old, why, sizeof(why));
        if ((r != 0) != (k == 1 || k == 2 || k == 3 || k == 7)) {
            bad = 10 * k + 1;
        } else if ((k == 1 || k == 2) && strcmp(why, "The other player has different mods on (both need the same).") != 0) {
            bad = 10 * k + 2; /* (which one, a list that isn't whole can't say) */
        } else if (k == 3 && strstr(why, "turn d.some-mod-of-mine-x, e.some-mod-of-mine-x") == NULL) {
            bad = 10 * k + 3;
        } else if (k == 6 && !sGuestSide.set[3].v) {
            bad = 10 * k + 4; /* (let in without the host's partners) */
        }
    }
    sMods[0][0] = '\0';
    modsSet(0);
    return bad;
}

/* what the hello said of the Paper Mario 64 partners holds (friends_ask_test.c) while someone is linked, and while a host
   keeps a dropped player's place. 0 right, else which was wrong */
static int wordHeld(void) {
    Peer* const P = &S.peer[0];
    int bad = 0;
    sHostSide.met = 0;
    at(&sHostSide, 0);
    S.on = 1;
    bad = ssNetWordHeld() ? 1 : 0;
    P->used = 1;
    P->player = 2;
    P->conn = BAD_SOCKET;
    sLinked = 1;
    bad = bad == 0 && !ssNetWordHeld() ? 2 : bad;
    sLinked = 0;
    P->w.upAt = ssNetMs() - 1000;
    bad = bad == 0 && !ssNetWordHeld() ? 3 : bad; /* (dropped a second ago) */
    P->w.upAt = ssNetMs() - 5000;
    P->awayUntil = ssNetMs() + 600000;
    bad = bad == 0 && !ssNetWordHeld() ? 4 : bad; /* (stepped away, as he said) */
    P->awayUntil = 0;
    P->w.upAt = 0;
    bad = bad == 0 && ssNetWordHeld() ? 5 : bad; /* (his place given up) */
    S.on = 0;
    return bad;
}

int main(void) {
    int bad = 0, told = 0, n = 0, in = 0, away = 0, m;
    char is[200];
    freopen(
#ifdef _WIN32
        "NUL",
#else
        "/dev/null",
#endif
        "w", stdout); /* (the link's own log) */
#define FAIL(...) \
    do { \
        bad++; \
        if (told++ < 12) { \
            fprintf(stderr, "FAILED %s: ", is); \
            fprintf(stderr, __VA_ARGS__); \
            fprintf(stderr, "\n"); \
        } \
    } while (0)
    for (m = 0; m < 1 << 12; m++) {
        const int later = BIT(8), others = BIT(9), known = BIT(10);
        int r, before, both;
        Side own;
        sOldHost = BIT(11);
        setUp(&sHostSide, BIT(0), BIT(1), BIT(2), BIT(3), 1, 0x1111);
        setUp(&sGuestSide, BIT(4), BIT(5), BIT(6), BIT(7), BIT(6) == 0 || BIT(7), 0x2222);
        own = sGuestSide;
        sHostKnown = 0;
        sAdoptN = sAdoptTold = 0;
        snprintf(is, sizeof(is), "host%s (disc %d, Pixls %d, own moves %d, out %d then %d), guest (disc %d, Pixls %d, own moves %d, "
                 "out %d), %s", sOldHost ? " 0.7.1" : "", BIT(0), BIT(1), BIT(2), BIT(3), later, BIT(4), BIT(5), BIT(6), BIT(7),
                 others ? "another player there" : "nobody else there");
        n++;
        before = sHostSide.disc && sHostSide.set[0].v && sHostSide.out;
        both = sHostSide.disc && sHostSide.set[0].v && sGuestSide.disc;
        r = meet(0);
        if ((r != 0) != (before && !sGuestSide.disc)) {
            FAIL("joining: %s", r == 0 ? "let in without the disc" : r == 1 ? "the host turned it away" : "it was turned away");
        }
        if (r != 0) {
            away++;
            continue;
        }
        in++;
        if (both && (!sGuestSide.set[0].v || (!sOldHost && sGuestSide.set[1].v != sHostSide.set[1].v))) {
            FAIL("in the room, the guest's Pixls %d, own moves %d", sGuestSide.set[0].v, sGuestSide.set[1].v);
        }
        if (sOldHost && sGuestSide.set[1].v != own.set[1].v) {
            FAIL("0.7.1's host says nothing of the moves, the guest's changed");
        }
        /* the battle with the host's Pixl out, then the guest's link gone for a moment and back */
        sHostSide.out = later;
        if (later && both) {
            at(&sGuestSide, 1);
            ssNetAdoptPixls(sOldHost ? -1 : sHostSide.set[1].v);
            if (!sGuestSide.set[0].v || sGuestSide.set[1].v != (sOldHost ? own.set[1].v : sHostSide.set[1].v)) {
                FAIL("in the battle, the guest's Pixls %d, own moves %d", sGuestSide.set[0].v, sGuestSide.set[1].v);
            }
        }
        sHostKnown = known;
        r = meet(others);
        if (r != 0) {
            FAIL("back after a drop (the host's Pixls %s there): %s", known ? "known" : "not known",
                 r == 1 ? "the host turned it away" : "it stopped by itself");
        }
        at(&sGuestSide, 0);
        ssNetJoinAdoptBack("the test");
        if (sGuestSide.set[0].v != own.set[0].v || sGuestSide.set[1].v != own.set[1].v ||
            sGuestSide.set[1].known != own.set[1].known || sGuestSide.set[2].v != own.set[2].v) {
            FAIL("after it, the guest's own settings aren't back");
        }
    }
    snprintf(is, sizeof(is), "Luigi's partners switched in the room");
    if ((m = luigiRooms()) != 0) {
        FAIL("wrong in room %d at step %d", m / 10, m % 10);
    }
    snprintf(is, sizeof(is), "more mods than a hello has room for");
    if ((m = longMods()) != 0) {
        FAIL("wrong in case %d at step %d", m / 10, m % 10);
    }
    snprintf(is, sizeof(is), "a dropped player's place kept");
    if ((m = wordHeld()) != 0) {
        FAIL("the word's hold is wrong at step %d", m);
    }
    if (in < 3000 || away < 200) {
        fprintf(stderr, "FAILED: %d let in, %d turned away: not the rooms this is for\n", in, away);
        bad++;
    }
    fprintf(stderr, "pixls_join_test: %s (%d rooms, %d turned away at the door, %d wrong)\n", bad == 0 ? "ok" : "FAILED", n, away, bad);
    return bad != 0;
}
