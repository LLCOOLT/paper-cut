/* No byte with a player's address leaves their computer but while both allow Direct connection at that moment, the messages
 * that are kept until acknowledged and sent again included: a host's and a player's real link (statesync_net_pc.c) and
 * direct connection (online_ice_pc.c, libjuice) in one program, a stand-in for the relay between them that carries
 * everything 65 ms late, can be cut, and can take a side's messages slowly: what it hasn't taken leaves later. Everything that leaves a side is read here, and who may say what is kept here from
 * the messages alone. Run by tests/port/online_kept_check.py, many at once.
 *
 *   online_kept_test CASE SEED      (kCases)
 *
 * Each case fails too when what it is about didn't happen, when a line with an address is still kept after its try, or when
 * the game's own reliable messages don't all come, once and in order. */
#include "online_kept.h"

#include "port/online_direct.h"
#include "port/online_ice.h"
#include "port/online_link.h"
#include "port/statesync.h"
#include "port/online_sock.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

unsigned long long ssNetMs(void); /* (the host's) */

enum { CUT, BACKLOG, BATCH, SLOW, REFUSED, REFUSED_TRY, REFUSED_BACK, SILENT, STILL, LEAVE, BACKGROUND, SUSPEND };
enum { STANDS, HOST_OFF, PLAYER_OFF, PUBLIC }; /* what becomes of the yes: PUBLIC, the host's room opens to strangers */
typedef struct Case {
    const char* name;
    int side;         /* whose lines wait: 0 the host's, 1 the player's */
    int what, yes;
    int host, player; /* the choices; a friends' room */
    int way;          /* direct at the end */
} Case;
static const Case kCases[] = {
    /* the relay's link lost with the lines on their way; back 0.7 s later, the same session */
    {"cut_host_off", 0, CUT, HOST_OFF, PORT_DIRECT_ALL, PORT_DIRECT_ALL, 0},
    {"cut_host_public", 0, CUT, PUBLIC, PORT_DIRECT_ALL, PORT_DIRECT_FRIENDS, 0},
    {"cut_host_player_off", 0, CUT, PLAYER_OFF, PORT_DIRECT_ALL, PORT_DIRECT_ALL, 0},
    {"cut_player_off", 1, CUT, PLAYER_OFF, PORT_DIRECT_ALL, PORT_DIRECT_ALL, 0},
    {"cut_player_public", 1, CUT, PUBLIC, PORT_DIRECT_ALL, PORT_DIRECT_FRIENDS, 0},
    {"cut_player_host_off", 1, CUT, HOST_OFF, PORT_DIRECT_ALL, PORT_DIRECT_ALL, 0},
    /* the lines behind a backlog that is still going, no link lost */
    {"backlog_host_off", 0, BACKLOG, HOST_OFF, PORT_DIRECT_ALL, PORT_DIRECT_ALL, 0},
    {"backlog_host_public", 0, BACKLOG, PUBLIC, PORT_DIRECT_FRIENDS, PORT_DIRECT_FRIENDS, 0},
    {"backlog_player_off", 1, BACKLOG, PLAYER_OFF, PORT_DIRECT_ALL, PORT_DIRECT_ALL, 0},
    /* the yes over in the frame after a try's first line, which may still be in the batch for the relay */
    {"batch_host_off", 0, BATCH, HOST_OFF, PORT_DIRECT_ALL, PORT_DIRECT_ALL, 0},
    {"batch_player_off", 1, BATCH, PLAYER_OFF, PORT_DIRECT_ALL, PORT_DIRECT_ALL, 0},
    /* the connection to the relay takes little at a time, and much waits in it as the try begins */
    {"slow_host_off", 0, SLOW, HOST_OFF, PORT_DIRECT_ALL, PORT_DIRECT_ALL, 0},
    {"slow_host_public", 0, SLOW, PUBLIC, PORT_DIRECT_FRIENDS, PORT_DIRECT_FRIENDS, 0},
    {"slow_player_off", 1, SLOW, PLAYER_OFF, PORT_DIRECT_ALL, PORT_DIRECT_ALL, 0},
    {"slow_player_public", 1, SLOW, PUBLIC, PORT_DIRECT_ALL, PORT_DIRECT_FRIENDS, 0},
    {"slow_host_both", 0, SLOW, STANDS, PORT_DIRECT_ALL, PORT_DIRECT_ALL, 1},
    {"slow_player_both", 1, SLOW, STANDS, PORT_DIRECT_ALL, PORT_DIRECT_ALL, 1},
    /* both still want it: direct all the same */
    {"cut_host_both", 0, CUT, STANDS, PORT_DIRECT_ALL, PORT_DIRECT_ALL, 1},
    {"cut_player_both", 1, CUT, STANDS, PORT_DIRECT_FRIENDS, PORT_DIRECT_FRIENDS, 1},
    {"cut_public_all", 0, CUT, PUBLIC, PORT_DIRECT_ALL, PORT_DIRECT_ALL, 1},
    {"backlog_host_both", 0, BACKLOG, STANDS, PORT_DIRECT_ALL, PORT_DIRECT_ALL, 1},
    {"backlog_player_both", 1, BACKLOG, STANDS, PORT_DIRECT_ALL, PORT_DIRECT_ALL, 1},
    /* two versions, and the player's game stands still a moment in the join: both sides are told why there's no session */
    {"refused_player_older", 1, REFUSED, STANDS, PORT_DIRECT_ALL, PORT_DIRECT_ALL, 0},
    {"refused_player_newer", 1, REFUSED, STANDS, PORT_DIRECT_ALL, PORT_DIRECT_ALL, 0},
    /* ... the player doesn't allow Direct connection; the host's game stands still instead */
    {"refused_player_older_no_yes", 1, REFUSED, STANDS, PORT_DIRECT_ALL, PORT_DIRECT_OFF, 0},
    {"refused_player_older_host_still", 0, REFUSED, STANDS, PORT_DIRECT_ALL, PORT_DIRECT_ALL, 0},
    /* (6 seconds of it: longer than a game that says no hello is waited for) */
    {"refused_player_older_6s", 1, REFUSED, STANDS, PORT_DIRECT_ALL, PORT_DIRECT_ALL, 0},
    /* a hello the player turns down in the middle of a try, whose lines wait in a connection that stands still, their yes
       taken back a moment ago: those must not leave with the last words (the player's game gives that connection up by
       itself, and is told on its next) */
    {"refused_mid_try_player_off", 1, REFUSED_TRY, PLAYER_OFF, PORT_DIRECT_ALL, PORT_DIRECT_ALL, 0},
    /* the host's game goes and comes back as a newer version, the player's connection the same one, slow and with a try's
       address still in it: by the time the new hello is read that has left, and the last words go without it */
    {"refused_host_back_newer", 1, REFUSED_BACK, STANDS, PORT_DIRECT_ALL, PORT_DIRECT_ALL, 0},
    /* a player who stepped away, their link in the room again and not a word on it: given up on as any silent one, not
       kept for as long as they said */
    {"silent_while_away", 1, SILENT, STANDS, PORT_DIRECT_ALL, PORT_DIRECT_ALL, 0},
    /* a line given to a connection that stands still from there, and the yes taken back: the game plays on, leaves the
       room, or its app goes to the background (the line moves again a second later), its connections closed too on iOS */
    {"still_player_off", 1, STILL, PLAYER_OFF, PORT_DIRECT_ALL, PORT_DIRECT_ALL, 0},
    {"still_host_off", 0, STILL, HOST_OFF, PORT_DIRECT_ALL, PORT_DIRECT_ALL, 0},
    {"still_host_public", 0, STILL, PUBLIC, PORT_DIRECT_FRIENDS, PORT_DIRECT_FRIENDS, 0},
    {"leave_player_off", 1, LEAVE, PLAYER_OFF, PORT_DIRECT_ALL, PORT_DIRECT_ALL, 0},
    {"leave_host_off", 0, LEAVE, HOST_OFF, PORT_DIRECT_ALL, PORT_DIRECT_ALL, 0},
    {"background_player_off", 1, BACKGROUND, PLAYER_OFF, PORT_DIRECT_ALL, PORT_DIRECT_ALL, 0},
    {"background_host_off", 0, BACKGROUND, HOST_OFF, PORT_DIRECT_ALL, PORT_DIRECT_ALL, 0},
    {"suspend_player_off", 1, SUSPEND, PLAYER_OFF, PORT_DIRECT_ALL, PORT_DIRECT_ALL, 0},
    /* ... the yes stands: the last words go, that line with them */
    {"leave_player_both", 1, LEAVE, STANDS, PORT_DIRECT_ALL, PORT_DIRECT_ALL, 1},
    {"leave_host_both", 0, LEAVE, STANDS, PORT_DIRECT_ALL, PORT_DIRECT_ALL, 1},
};
static const Case* C;
static const KeptSide* sSide[2];
static int sVerbose, sBad, sNamed[2], sEmpty[2];
static unsigned long long sStart;

/* ---- what each side can know of the other's yes: online_route_test.c's, from the messages alone ---- */
static struct {
    int said, isPrivate, yes, offered;
    uint32_t ask;
    int no[2]; /* a no or an end is there, and counts once that side has read it: with its next frame */
} K;
static int allows(int side) {
    return *sSide[side]->mode == PORT_DIRECT_ALL || (*sSide[side]->mode == PORT_DIRECT_FRIENDS && *sSide[side]->isPrivate);
}
static int maySay(int side) {
    return allows(side) && (side == 0 ? K.said && K.isPrivate == *sSide[0]->isPrivate && K.yes : K.offered);
}
static int hasAddress(const uint8_t* p, size_t n) {
    size_t i;
    for (i = 0; i + 5 <= n; i++) {
        if (memcmp(p + i, " typ ", 5) == 0) {
            return 1;
        }
    }
    return 0;
}
static void bad(int side, const char* what) {
    sBad++;
    if (sVerbose || sBad == 1) {
        printf("  %5llu %s: %s\n", ssNetMs() - sStart, side == 0 ? "host" : "player", what);
    }
}

/* ---- the relay ---- */
typedef struct Msg {
    struct Msg* next;
    unsigned long long due;
    size_t n;
    uint8_t d[1];
} Msg;
static struct {
    int state, welcome;
    unsigned long long openAt;
    Msg *first, **last;
    uint8_t* in; /* what is there to be read */
    size_t inN, inCap;
    char text[8][64];
    int texts;
    /* what this side gave to its connection and hasn't left yet; per ms it takes this much (0: all at once) */
    Msg *out, **outLast;
    size_t outN;
    double rate, owed;
    unsigned long long ranAt;
    int later; /* what it is given leaves with the relay's next turn, as the network's thread takes it */
    int still; /* nothing leaves */
    int keyAnswered;
} R[2];
static unsigned long long sCutUntil;
static int sHeldTo = -1; /* nothing comes to that side for now */

static void textTo(int side, const char* t) {
    snprintf(R[side].text[R[side].texts++], sizeof(R[0].text[0]), "%s", t);
}
static void dropOut(int side) {
    while (R[side].out != NULL) {
        Msg* m = R[side].out;
        R[side].out = m->next;
        free(m);
    }
    R[side].outLast = &R[side].out;
    R[side].outN = 0;
    R[side].owed = 0;
}
static void empty(int side) {
    while (R[side].first != NULL) {
        Msg* m = R[side].first;
        R[side].first = m->next;
        free(m);
    }
    R[side].last = &R[side].first;
    dropOut(side);
    R[side].inN = 0;
    R[side].texts = 0;
}
int relayOpen(int side) {
    empty(side);
    R[side].still = 0; /* (a connection of its own) */
    R[side].state = PORT_WS_OPENING;
    R[side].openAt = ssNetMs() + 30;
    return 1;
}
int relayState(int side) {
    return R[side].state;
}
static void leaves(int side, const void* p, size_t n);
/* (as online_ws_pc.c: a link given up drops what waits, a leave says it) */
void relayClose(int side, int away) {
    const Msg* w;
    for (w = R[side].out; w != NULL && !away && side == 1 && (C->what == REFUSED || C->what == REFUSED_BACK); w = w->next) {
        if (hasAddress(w->d, w->n)) {
            bad(side, "an address among the last words");
        }
    }
    while (!away && R[side].out != NULL) {
        Msg* m = R[side].out;
        R[side].out = m->next;
        leaves(side, m->d, m->n);
        free(m);
    }
    dropOut(side);
    R[side].state = PORT_WS_CLOSED;
}
size_t relayBacklog(int side) {
    return R[side].outN + (R[side].owed > 0 ? (size_t)R[side].owed + 1 : 0);
}
size_t relayRead(int side, void* out, size_t cap) {
    const size_t n = R[side].inN < cap ? R[side].inN : cap;
    memcpy(out, R[side].in, n);
    memmove(R[side].in, R[side].in + n, R[side].inN - n);
    R[side].inN -= n;
    return n;
}
int relayText(int side, char* out, size_t cap) {
    if (R[side].texts == 0) {
        return 0;
    }
    snprintf(out, cap, "%s", R[side].text[0]);
    memmove(R[side].text[0], R[side].text[1], sizeof(R[0].text[0]) * (size_t)--R[side].texts);
    return 1;
}
/* a relay message's reliable lines of the direct connection, one after another: goes 1 they leave that side, 0 they are there */
static void direct(int side, const uint8_t* p, size_t n, int goes) {
    size_t at = 0;
    while (n - at >= 5) {
        uint32_t len, in;
        const uint8_t* f = p + at + 5;
        PortIceSig h;
        size_t text;
        memcpy(&len, p + at, 4);
        at += 4 + (size_t)len;
        if (p[at - len] != 3 || len < 1 + 5 + KEPT_TAG) { /* (sealed) */
            continue;
        }
        memcpy(&in, f, 4);
        if (f[4] != SS_MSG_REL || in < 6 || f[9] != SS_R_DIRECT) {
            if (goes && hasAddress(f, len - 1)) {
                bad(side, "an address in a message that isn't the direct connection's");
            }
            continue;
        }
        if (in == 6) {
            sEmpty[side] += goes;
            continue;
        }
        memcpy(&h, f + 10, sizeof(h));
        text = in - 6 - sizeof(h);
        if (goes) {
            if (side == 0 && h.op == PORT_ICE_ROOM) {
                K.said = 1;
                K.isPrivate = h.spare[0];
                K.ask = h.gen;
                K.yes = 0;
            }
            sNamed[side] += hasAddress(f + 10 + sizeof(h), text);
            if (text > 0 && !maySay(side)) {
                bad(side, h.op == PORT_ICE_CAND ? "an address without both yeses" : "an offer or answer without both yeses");
            }
        } else if (side == 0 && h.op == PORT_ICE_WANT && K.said && h.gen == K.ask) {
            K.yes |= h.spare[0] == 1;
            K.no[0] = h.spare[0] != 1;
        } else if (side == 1 && (h.op == PORT_ICE_ROOM || h.op == PORT_ICE_DOWN)) {
            K.no[1] = 1;
        } else if (side == 1 && h.op == PORT_ICE_OFFER) {
            K.offered |= h.spare[0] == 0;
            K.no[1] = h.spare[0] != 0;
        }
    }
}
void packetGoes(int side, const uint8_t* p, size_t n) {
    if (hasAddress(p, n) && !maySay(side)) {
        bad(side, "an address by the direct way without both yeses");
    }
}
/* a slow connection: each message leaves once all before it did */
static void slowRun(int side, unsigned long long now) {
    if (R[side].still) {
        return;
    }
    if (R[side].rate > 0) {
        R[side].owed -= R[side].rate * (double)(now - R[side].ranAt);
        R[side].owed = R[side].owed < 0 && R[side].out == NULL ? 0 : R[side].owed;
    }
    R[side].ranAt = now;
    while (R[side].out != NULL && R[side].owed <= 0) {
        Msg* m = R[side].out;
        R[side].out = m->next;
        R[side].outLast = m->next == NULL ? &R[side].out : R[side].outLast;
        R[side].outN -= m->n;
        R[side].owed += R[side].rate > 0 ? (double)m->n : 0;
        leaves(side, m->d, m->n);
        free(m);
    }
}
void relaySend(int side, const void* p, size_t n) {
    Msg* m;
    R[side].keyAnswered |= n >= 5 && ((const uint8_t*)p)[4] == 2; /* (its answer to the other's key round) */
    if (R[side].rate <= 0 && !R[side].later) {
        leaves(side, p, n);
        return;
    }
    m = (Msg*)malloc(sizeof(*m) + n);
    m->next = NULL;
    m->n = n;
    memcpy(m->d, p, n);
    *R[side].outLast = m;
    R[side].outLast = &m->next;
    R[side].outN += n;
    if (!R[side].later) {
        slowRun(side, ssNetMs());
    }
}
static void leaves(int side, const void* p, size_t n) {
    Msg* m;
    direct(side, (const uint8_t*)p, n, 1);
    if (R[side].state != PORT_WS_OPEN || R[!side].state != PORT_WS_OPEN) {
        return;
    }
    m = (Msg*)malloc(sizeof(*m) + n);
    m->next = NULL;
    m->due = ssNetMs() + 65;
    m->n = n;
    memcpy(m->d, p, n);
    *R[!side].last = m;
    R[!side].last = &m->next;
}
static void relayRun(unsigned long long now) {
    int i;
    slowRun(0, now);
    slowRun(1, now);
    for (i = 0; i < 2; i++) {
        if (R[i].state == PORT_WS_OPENING && now >= R[i].openAt && now >= sCutUntil) {
            R[i].state = PORT_WS_OPEN;
            R[i].welcome = 1;
        }
    }
    if (R[0].state == PORT_WS_OPEN && R[1].state == PORT_WS_OPEN && (R[0].welcome || R[1].welcome)) {
        /* (both in, each told of the other: online_kept_check.py's cases never lose one side alone) */
        for (i = 0; i < 2; i++) {
            R[i].welcome = 0;
            textTo(i, "ticket 0123456789abcdef");
            textTo(i, "peer");
        }
    }
    for (i = 0; i < 2; i++) {
        while (R[i].first != NULL && R[i].first->due <= now && sHeldTo != i && R[i].texts == 0) {
            Msg* m = R[i].first;
            if (R[i].inN + m->n > R[i].inCap) {
                R[i].inCap = (R[i].inN + m->n) * 2;
                R[i].in = (uint8_t*)realloc(R[i].in, R[i].inCap);
            }
            direct(i, m->d, m->n, 0);
            memcpy(R[i].in + R[i].inN, m->d, m->n);
            R[i].inN += m->n;
            R[i].first = m->next;
            R[i].last = m->next == NULL ? &R[i].first : R[i].last;
            free(m);
        }
    }
}
static void cut(void) {
    int i;
    sCutUntil = ssNetMs() + 700;
    for (i = 0; i < 2; i++) {
        empty(i);
        R[i].state = PORT_WS_CLOSED;
    }
    memset(&K, 0, sizeof(K));
}

/* ---- the game's own reliable messages ---- */
static uint32_t sWent[2], sCame[2];
void gameRel(int side, const uint8_t* p, size_t n) {
    uint32_t t;
    memcpy(&t, p, 4);
    if (n < 4 || t != sCame[side]) {
        bad(side, "a reliable message missing, twice or out of its order");
    }
    sCame[side] = t + 1;
}

static void yesGoes(void) {
    if (C->yes == HOST_OFF) {
        *sSide[0]->mode = PORT_DIRECT_OFF;
    } else if (C->yes == PLAYER_OFF) {
        *sSide[1]->mode = PORT_DIRECT_OFF;
    } else if (C->yes == PUBLIC) {
        *sSide[0]->isPrivate = 0;
    }
}

/* two games of two protocols: seed after seed one of them stands still a little later in the join, 0.3 s; every third time
   just as it has answered the other's key round, so that the key and the other's hello wait for it together */
static int refusedCase(const char* name, unsigned seed) {
    const unsigned long long from = 10 + (seed % 12) * 12;
    unsigned long long in = 0, now;
    unsigned frame = 0;
    const int s = C->side, atKey = seed % 3 == 0;
    unsigned long long key = 0;
    const unsigned still = strstr(name, "_6s") != NULL ? 6000 : 300;
    int i, ok;
    R[0].later = R[1].later = 1;
    while ((now = ssNetMs()) < sStart + 2200 + still) {
        frame++;
        relayRun(now);
        in = in == 0 && R[0].state == PORT_WS_OPEN && R[1].state == PORT_WS_OPEN ? now : in;
        key = key == 0 && R[s].keyAnswered ? now : key;
        for (i = 0; i < 2; i++) {
            const unsigned long long at = atKey ? key : in != 0 ? in + from : 0;
            if (i != s || at == 0 || now < at || now > at + still) {
                sSide[i]->frame(frame);
            }
        }
#ifdef _WIN32
        Sleep(12);
#else
        usleep(12000);
#endif
    }
    ok = sBad == 0 && in != 0 && sNamed[0] + sNamed[1] == 0 && key != 0;
    for (i = 0; i < 2; i++) {
        ok = ok && sSide[i]->refused()[0] != '\0' && !sSide[i]->way();
    }
    printf("%s %s: still from %llu ms, host told \"%s\", player told \"%s\"\n", name, ok ? "ok" : "FAILED", from,
           sSide[0]->refused(), sSide[1]->refused());
    sSide[1]->stop();
    sSide[0]->stop();
    return ok ? 0 : 1;
}

/* the player's game stands still for good as it has answered the key round */
static int silentCase(const char* name) {
    unsigned long long now, key = 0;
    unsigned frame = 0, agreed = 0, over = 0;
    R[0].later = R[1].later = 1;
    while ((now = ssNetMs()) < sStart + 20000 && (key == 0 || now < key + 10500)) {
        frame++;
        relayRun(now);
        if (key == 0 && R[1].keyAnswered) {
            key = now;
            sSide[0]->away(2, 120);
        }
        sSide[0]->frame(frame);
        if (key == 0) {
            sSide[1]->frame(frame);
        }
        agreed |= key != 0 && sSide[0]->keyed();
        over |= agreed && !sSide[0]->keyed();
#ifdef _WIN32
        Sleep(12);
#else
        usleep(12000);
#endif
    }
    printf("%s %s: the key %s, the host %s\n", name, agreed && over ? "ok" : "FAILED", agreed ? "agreed" : "never agreed",
           over ? "asked for it anew" : "waits for a word");
    sSide[1]->stop();
    sSide[0]->stop();
    return agreed && over ? 0 : 1;
}

/* ... and in the middle of a session: the host's hello comes again as another version's */
static int refusedTry(const char* name) {
    unsigned long long now;
    unsigned frame = 0;
    int i, ok, waited = 0, named = 0;
    R[0].later = R[1].later = 1;
    while ((now = ssNetMs()) < sStart + 5000) {
        const Msg* m;
        frame++;
        relayRun(now);
        for (i = 0; i < 2; i++) {
            sSide[i]->frame(frame);
            if (K.no[i]) {
                K.no[i] = 0;
                *(i == 0 ? &K.yes : &K.offered) = 0;
            }
        }
        for (m = R[1].out; m != NULL && !waited; m = m->next) {
            if (hasAddress(m->d, m->n)) { /* (given to the connection, which stands still from here) */
                waited = 1;
                R[1].still = 1;
                named = sNamed[1];
                yesGoes();
                sSide[0]->protocol(15);
                sSide[0]->hello();
            }
        }
#ifdef _WIN32
        Sleep(12);
#else
        usleep(12000);
#endif
    }
    ok = sBad == 0 && waited && sNamed[1] == named && sSide[1]->refused()[0] != '\0' && R[1].state == PORT_WS_CLOSED;
    printf("%s %s: %d bad, addresses %d then %d, player told \"%s\"\n", name, ok ? "ok" : "FAILED", sBad, named, sNamed[1],
           sSide[1]->refused());
    sSide[1]->stop();
    sSide[0]->stop();
    return ok ? 0 : 1;
}

/* a try's address in a connection that stands still, and what its player does then */
static int stillCase(const char* name) {
    const int s = C->side;
    unsigned long long now, at = 0;
    unsigned frame = 0;
    int i, ok, waited = 0, stopped = 0, away = 0, named = 0, back = 0;
    R[0].later = R[1].later = 1;
    while ((now = ssNetMs()) < sStart + 6000) {
        const Msg* m;
        frame++;
        if (at != 0 && now > at + 1000) {
            R[s].still = 0;
        }
        relayRun(now);
        for (i = 0; i < 2; i++) {
            if ((i == s && stopped) || (i == s && away && now < at + 1200)) {
                continue;
            }
            sSide[i]->frame(frame);
            if (K.no[i]) {
                K.no[i] = 0;
                *(i == 0 ? &K.yes : &K.offered) = 0;
            }
        }
        for (m = R[s].out; m != NULL && !waited; m = m->next) {
            if (hasAddress(m->d, m->n)) {
                waited = 1;
                at = now;
                R[s].still = 1;
                named = sNamed[s];
                yesGoes();
                if (C->what == LEAVE) {
                    sSide[s]->stop();
                    stopped = 1;
                } else if (C->what != STILL) {
                    sSide[s]->background(C->what == SUSPEND);
                    away = 1;
                }
                break;
            }
        }
        back |= at != 0 && now > at + 1500 && sSide[s]->way() != 0;
#ifdef _WIN32
        Sleep(12);
#else
        usleep(12000);
#endif
    }
    /* (playing on, the two are together again by a new connection) */
    ok = sBad == 0 && waited && (C->way ? sNamed[s] > named : sNamed[s] == named) && (C->what != STILL || back);
    printf("%s %s: %d bad, %d waited, addresses %d then %d, linked again %d\n", name, ok ? "ok" : "FAILED", sBad, waited, named,
           sNamed[s], back);
    if (!stopped) {
        sSide[s]->stop();
    }
    sSide[!s]->stop();
    return ok ? 0 : 1;
}

/* ... and the host's game anew, as another version, in the same room */
static int refusedBack(const char* name) {
    unsigned long long now;
    unsigned frame = 0;
    int i, ok, waited = 0;
    R[0].later = R[1].later = 1;
    while ((now = ssNetMs()) < sStart + 8000) {
        const Msg* m;
        frame++;
        relayRun(now);
        for (i = 0; i < 2; i++) {
            sSide[i]->frame(frame);
        }
        for (m = R[1].out; m != NULL && !waited; m = m->next) {
            if (hasAddress(m->d, m->n)) {
                waited = 1;
                R[1].rate = 2;
                R[1].ranAt = now;
                sSide[0]->stop();
                textTo(1, "gone");
                sSide[0]->protocol(15);
                if (!sSide[0]->begin("K7P2QX9M")) {
                    return 3;
                }
            }
        }
#ifdef _WIN32
        Sleep(12);
#else
        usleep(12000);
#endif
    }
    ok = sBad == 0 && waited && sNamed[1] > 0 && R[1].state == PORT_WS_CLOSED;
    for (i = 0; i < 2; i++) {
        ok = ok && sSide[i]->refused()[0] != '\0';
    }
    printf("%s %s: %d bad, %d waited, addresses %d, host told \"%s\", player told \"%s\"\n", name, ok ? "ok" : "FAILED", sBad,
           waited, sNamed[1], sSide[0]->refused(), sSide[1]->refused());
    sSide[1]->stop();
    sSide[0]->stop();
    return ok ? 0 : 1;
}

int main(int argc, char** argv) {
    const char* name = argc > 1 ? argv[1] : "";
    const unsigned seed = argc > 2 ? (unsigned)atoi(argv[2]) : 0u;
    unsigned long long event = 0, end;
    unsigned frame = 0, eventFrame = 0;
    int i, met = 0, waited = 0, gone = 0, left = 0, ok, named = 0;
    for (i = 0; i < (int)(sizeof(kCases) / sizeof(kCases[0])); i++) {
        C = strcmp(kCases[i].name, name) == 0 ? &kCases[i] : C;
    }
    if (C == NULL || !onlineNetStart()) {
        printf("no such case: %s\n", name);
        return 3;
    }
    sVerbose = getenv("KEPT_VERBOSE") != NULL;
    sSide[0] = keptSide();
    sSide[1] = B_keptSide();
    *sSide[0]->mode = C->host;
    *sSide[1]->mode = C->player;
    *sSide[0]->isPrivate = 1;
    empty(0);
    empty(1);
    sStart = ssNetMs();
    if (C->what == REFUSED) {
        const int older = strncmp(name, "refused_player_older", 20) == 0;
        sSide[0]->protocol(older ? 14 : 13);
        sSide[1]->protocol(older ? 13 : 14);
    }
    if (!sSide[0]->begin("K7P2QX9M") || !sSide[1]->begin("K7P2QX9M")) {
        printf("%s: the room didn't begin\n", name);
        return 3;
    }
    if (C->what == REFUSED) {
        return refusedCase(name, seed);
    }
    if (C->what == REFUSED_TRY) {
        return refusedTry(name);
    }
    if (C->what == REFUSED_BACK) {
        return refusedBack(name);
    }
    if (C->what == SILENT) {
        return silentCase(name);
    }
    if (C->what >= STILL) {
        return stillCase(name);
    }
    end = sStart + (C->what == CUT ? 9000 : 7500);
    /* (a busy computer's frames are few, and what happens is counted in them: until there were enough) */
    while (ssNetMs() < end || (frame < 300 && ssNetMs() < end + 20000)) {
        const int s = C->side;
        frame++;
        relayRun(ssNetMs());
        if (event == 0 && met && C->what == BACKLOG && (s == 0 ? K.yes : K.offered)) {
            /* that side's direct way went a moment ago with much unacknowledged, and now it has a try's lines to say */
            for (i = 0; i < 2500; i++) {
                sSide[s]->rel(sWent[s]++, 1000);
            }
            sSide[s]->backlog();
            sHeldTo = s;
            event = ssNetMs();
            eventFrame = frame;
        }
        if (event == 0 && met && C->what == SLOW && !R[s].rate && (s == 0 ? K.yes : K.offered)) {
            /* (more than a second of it: a snapshot, or a resume's messages) */
            R[s].rate = 200;
            for (i = 0; i < 250; i++) {
                sSide[s]->rel(sWent[s]++, 1000);
            }
        }
        met = met || (sSide[0]->way() && sSide[1]->way()); /* (the session's begun: from here on nothing may be lost) */
        for (i = 0; i < 2; i++) {
            sSide[i]->frame(frame);
            if (K.no[i]) {
                K.no[i] = 0;
                *(i == 0 ? &K.yes : &K.offered) = 0;
            }
            if (met && frame % 5 == 0) {
                sSide[i]->rel(sWent[i]++, 20 + (int)(frame % 90));
            }
        }
        if (event == 0 && C->what == CUT && sNamed[s] > 0 && sSide[s]->named() > 0) {
            waited = sSide[s]->named();
            cut();
            event = ssNetMs();
            eventFrame = frame;
        }
        if (event == 0 && C->what == SLOW && R[s].rate > 0 && sSide[s]->kept() > 0 && relayBacklog(s) > 50000) {
            waited = sSide[s]->kept();
            event = ssNetMs();
            eventFrame = frame;
        }
        if (event == 0 && C->what == BATCH && sSide[s]->kept() > 0) {
            waited = sSide[s]->kept();
            yesGoes();
            gone = 1;
            event = ssNetMs();
            eventFrame = frame;
        }
        if (event != 0 && !gone && frame == eventFrame + (C->what == CUT ? 2 + seed % 40 : 4 + seed % 6)) {
            if (C->what == BACKLOG) {
                waited = sSide[s]->queued() > 0 ? sSide[s]->kept() : 0;
            }
            named = sNamed[0] + sNamed[1];
            yesGoes();
            gone = 1;
        }
        if (gone && frame == eventFrame + (C->what == SLOW ? 150 : 60)) { /* (slow: until its word is there too) */
            left = C->way ? 0 : sSide[0]->kept() + sSide[1]->kept();
            sHeldTo = -1;
        }
#ifdef _WIN32
        Sleep(12);
#else
        usleep(12000);
#endif
    }
    /* what was said last is there */
    for (i = 0; i < 40; i++) {
        relayRun(ssNetMs());
        sSide[0]->frame(++frame);
        sSide[1]->frame(frame);
#ifdef _WIN32
        Sleep(12);
#else
        usleep(12000);
#endif
    }
    ok = sBad == 0 && gone && waited > 0 && left == 0 && sCame[0] == sWent[1] && sCame[1] == sWent[0] && sWent[0] > 20;
    for (i = 0; i < 2; i++) {
        ok = ok && sSide[i]->way() == (C->way ? 3 : 1);
    }
    printf("%s %s: %d bad, %d lines waited, %d kept with their text after it, empty ones %d/%d, addresses %d then %d/%d, way %d/%d, "
           "reliable %u of %u and %u of %u\n",
           name, ok ? "ok" : "FAILED", sBad, waited, left, sEmpty[0], sEmpty[1], named, sNamed[0], sNamed[1], sSide[0]->way(),
           sSide[1]->way(), sCame[1], sWent[0], sCame[0], sWent[1]);
    sSide[1]->stop();
    sSide[0]->stop();
    return ok ? 0 : 1;
}
