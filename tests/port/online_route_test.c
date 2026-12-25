/* The hidden route and the direct one without a game: a host's and a player's online_ice_pc.c and online_turn_pc.c in one
 * program (compiled twice, their names apart), libjuice's own TURN server beside them, the relay a queue with a far line's
 * delay. Real sockets on this computer, real time. Run by tests/port/online_route_check.py, many at once.
 *
 *   online_route_test MODE SEED PORT
 *   join          up on both sides; how long after the link
 *   refused       a wrong password: never up, both go on by the relay
 *   garbled none  the relay's answer broken, or none
 *   stop          up, then the relay's "turn stop": both closed at once, asked again a minute later
 *   expired       a credential of 8 seconds: closed as it ends, and up again with the next
 *   dies          up, then the server is gone: both back on the relay within a few seconds
 *   relink        up, then the relay's link lost for a second: up again soon after
 *   blocked       nothing at the credential's port, ever: the relay carries the game
 *   less          a game's messages as what changed in them, on a line that loses, delays and doubles, and that is made
 *                 again half way: what comes is what went, byte for byte, as often as the packets do
 *   whole         the same, one of the two sending its own whole
 *   say_*         who may see an address (Direct connection: port/online_direct.h). Each side's choice, and what ends a yes
 *                 (kSay): no line of a direct try leaves a side but while both yeses for this very word of the room stand,
 *                 as far as that side can know (maySay), and the way that leaves
 *   sessions      "less" four times over in one game's life (the address sanitizer's build only): what a session held is
 *                 all given back at its end */
#include "port/net_feel.h"
#include "port/online_direct.h"
#include "port/online_ice.h"
#include "port/online_switch.h"
#include "port/online_turn.h"
#include "port/statesync.h"
#include "port/online_sock.h"

#include <juice/juice.h>

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__has_feature)
#if __has_feature(address_sanitizer)
#define COUNTS_MEMORY
size_t __sanitizer_get_current_allocated_bytes(void);
#endif
#endif

/* the player's own copies of both files (online_route_check.py: -DportIceBegin=B_portIceBegin...) */
void B_portIceBegin(int host, int sealed, const PortIceHooks* hooks);
void B_portIceEnd(void);
void B_portIceHiddenTo(int link, int able);
void B_portIceDeltaTo(int link, int able);
void B_portIceTick(int link, int player, int linked, unsigned frame, unsigned long long now);
void B_portIceSignalIn(int link, const uint8_t* p, size_t n);
void B_portIceStop(int link);
int B_portIceUp(int link);
int B_portIceHidden(int link);
int B_portIceSend(int link, const void* msg, size_t len);
void B_portIceFlush(void);
void B_portTurnBegin(int host);
void B_portTurnEnd(void);
int B_portDirectMode(void);
int B_portDirectRoomPrivate(void);
void B_portDirectHostSays(int isPrivate);
int B_portTurnFrame(int up, int need, unsigned long long nowMs);
void B_portTurnWord(const char* text);

typedef struct Side {
    void (*begin)(int, int, const PortIceHooks*);
    void (*end)(void);
    void (*hiddenTo)(int, int);
    void (*deltaTo)(int, int);
    void (*tick)(int, int, int, unsigned, unsigned long long);
    void (*signalIn)(int, const uint8_t*, size_t);
    void (*stop)(int);
    int (*up)(int);
    int (*hidden)(int);
    int (*send)(int, const void*, size_t);
    void (*flush)(void);
    void (*turnBegin)(int);
    void (*turnEnd)(void);
    int (*turnFrame)(int, int, unsigned long long);
    void (*turnWord)(const char*);
} Side;
static const Side kSide[2] = {
    {portIceBegin, portIceEnd, portIceHiddenTo, portIceDeltaTo, portIceTick, portIceSignalIn, portIceStop, portIceUp, portIceHidden,
     portIceSend, portIceFlush, portTurnBegin, portTurnEnd, portTurnFrame, portTurnWord},
    {B_portIceBegin, B_portIceEnd, B_portIceHiddenTo, B_portIceDeltaTo, B_portIceTick, B_portIceSignalIn, B_portIceStop, B_portIceUp,
     B_portIceHidden, B_portIceSend, B_portIceFlush, B_portTurnBegin, B_portTurnEnd, B_portTurnFrame, B_portTurnWord}};

unsigned long long ssNetMs(void);
void ssLog(const char* fmt, ...);
unsigned long long ssNetMs(void) {
#ifdef _WIN32
    static LARGE_INTEGER sFreq;
    LARGE_INTEGER now;
    if (sFreq.QuadPart == 0) {
        QueryPerformanceFrequency(&sFreq);
    }
    QueryPerformanceCounter(&now);
    return (unsigned long long)((double)now.QuadPart * 1000.0 / (double)sFreq.QuadPart);
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (unsigned long long)ts.tv_sec * 1000ull + (unsigned long long)ts.tv_nsec / 1000000ull;
#endif
}
static int sVerbose, sLeaks;
static unsigned long long sStart;
/* an IPv4 address in a line of the log: it would go into a report */
static int hasAddress(const char* s) {
    int a, b, c, d;
    for (; *s != '\0'; s++) {
        if (*s >= '0' && *s <= '9' && sscanf(s, "%3d.%3d.%3d.%3d", &a, &b, &c, &d) == 4) {
            return 1;
        }
    }
    return 0;
}
static void check(const char* line) {
    sLeaks += strstr(line, "SECRET") != NULL || hasAddress(line);
    if (sVerbose) {
        printf("  %5llu %s\n", ssNetMs() - sStart, line);
    }
}
void ssLog(const char* fmt, ...) {
    char line[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    check(line);
}

/* the rest of the game, as far as those two files ask */
int portOnl(PortOnlPart part) {
    return part == PORT_ONL_NET || part == PORT_ONL_ROUTE;
}
PortNetFeel* portNetFeel(void) {
    return NULL;
}
void portNetFeelPacket(PortNetFeel* f, unsigned long long now, int player, unsigned long long count) {
    (void)f, (void)now, (void)player, (void)count;
}
/* each side's choice, and whether the room is a friends' one (the host knows; the player's game by the host's word) */
static int sMode[2], sPrivate[2];
int portDirectMode(void) {
    return sMode[0];
}
int B_portDirectMode(void) {
    return sMode[1];
}
int portDirectRoomPrivate(void) {
    return sPrivate[0];
}
int B_portDirectRoomPrivate(void) {
    return sPrivate[1];
}
/* (a host's own word is nobody else's) */
static int sTold[2];
void portDirectHostSays(int isPrivate) {
    if (sTold[0]) {
        sPrivate[0] = isPrivate;
    }
}
void B_portDirectHostSays(int isPrivate) {
    if (sTold[1]) {
        sPrivate[1] = isPrivate;
    }
}
/* who may see an address: the way that is left, and whether both allow it from the start */
enum { W_RELAY, W_HIDDEN, W_DIRECT };
typedef struct Say {
    const char* name;
    int host, player, friends; /* the choices; a friends' room */
    int both;                  /* both allow it here: 1 from the start, 2 only a while (named or not: by the moment) */
    int way;                   /* the way at the end */
    int when;                  /* what ends the yes, and when: M_* */
} Say;
enum { M_NEVER, M_TRY, M_UP }; /* a few frames after the host's direct offer left; 2.5 s after the way was up */
static const Say kSay[] = {
    {"say_nobody", PORT_DIRECT_OFF, PORT_DIRECT_OFF, 1, 0, W_HIDDEN},
    {"say_both", PORT_DIRECT_ALL, PORT_DIRECT_ALL, 0, 1, W_DIRECT},
    {"say_friends", PORT_DIRECT_FRIENDS, PORT_DIRECT_FRIENDS, 1, 1, W_DIRECT},
    {"say_all_friends", PORT_DIRECT_ALL, PORT_DIRECT_FRIENDS, 1, 1, W_DIRECT},
    {"say_listed", PORT_DIRECT_FRIENDS, PORT_DIRECT_FRIENDS, 0, 0, W_HIDDEN},
    {"say_all_listed", PORT_DIRECT_ALL, PORT_DIRECT_FRIENDS, 0, 0, W_HIDDEN},
    {"say_host", PORT_DIRECT_ALL, PORT_DIRECT_OFF, 1, 0, W_HIDDEN},
    {"say_player", PORT_DIRECT_OFF, PORT_DIRECT_ALL, 1, 0, W_HIDDEN},
    {"say_host_relay", PORT_DIRECT_ALL, PORT_DIRECT_OFF, 1, 0, W_RELAY},   /* (no hidden route to go on to) */
    {"say_player_relay", PORT_DIRECT_OFF, PORT_DIRECT_ALL, 1, 0, W_RELAY},
    {"say_unsaid", PORT_DIRECT_ALL, PORT_DIRECT_ALL, 1, 0, W_HIDDEN},      /* the player's answer never comes (0.7.0 has none) */
    {"say_stale", PORT_DIRECT_ALL, PORT_DIRECT_OFF, 1, 0, W_HIDDEN},       /* a yes to another word comes instead of it */
    {"say_offered", PORT_DIRECT_OFF, PORT_DIRECT_OFF, 1, 0, W_HIDDEN},     /* a host's game offers all the same */
    {"say_no_more", PORT_DIRECT_ALL, PORT_DIRECT_ALL, 0, 1, W_HIDDEN, M_UP},     /* the player takes it back */
    {"say_no_soon", PORT_DIRECT_ALL, PORT_DIRECT_ALL, 0, 2, W_HIDDEN, M_TRY},
    {"say_host_no_more", PORT_DIRECT_ALL, PORT_DIRECT_ALL, 0, 1, W_HIDDEN, M_UP}, /* the host does */
    {"say_host_no_soon", PORT_DIRECT_ALL, PORT_DIRECT_ALL, 0, 2, W_HIDDEN, M_TRY},
    {"say_host_less", PORT_DIRECT_ALL, PORT_DIRECT_ALL, 0, 2, W_HIDDEN, M_TRY},   /* ... for a listed room only: Friends' rooms */
    {"say_public_more", PORT_DIRECT_ALL, PORT_DIRECT_FRIENDS, 1, 1, W_HIDDEN, M_UP}, /* the friends' room turns public */
    {"say_public_soon", PORT_DIRECT_ALL, PORT_DIRECT_FRIENDS, 1, 2, W_HIDDEN, M_TRY},
    {"say_public_friends", PORT_DIRECT_FRIENDS, PORT_DIRECT_FRIENDS, 1, 2, W_HIDDEN, M_TRY},
    {"say_public_all", PORT_DIRECT_ALL, PORT_DIRECT_ALL, 1, 1, W_DIRECT, M_TRY},  /* (both want it there too: asked anew first) */
    {"say_public_all_more", PORT_DIRECT_ALL, PORT_DIRECT_ALL, 1, 1, W_DIRECT, M_UP},
    {"say_passed", PORT_DIRECT_FRIENDS, PORT_DIRECT_ALL, 1, 2, W_HIDDEN, M_TRY},  /* the room to the other as its host, public */
    {"say_passed_all", PORT_DIRECT_ALL, PORT_DIRECT_ALL, 1, 1, W_DIRECT, M_TRY},
    {"say_removed", PORT_DIRECT_ALL, PORT_DIRECT_ALL, 1, 2, W_HIDDEN, M_TRY},     /* and one who said no comes in its place */
    {"say_removed_more", PORT_DIRECT_ALL, PORT_DIRECT_ALL, 1, 1, W_HIDDEN, M_UP},
    {"say_relink", PORT_DIRECT_ALL, PORT_DIRECT_ALL, 1, 2, W_HIDDEN, M_TRY},      /* the link lost; the player's no meanwhile */
    {"say_relink_all", PORT_DIRECT_ALL, PORT_DIRECT_ALL, 1, 1, W_DIRECT, M_TRY},
    {"say_relink_public", PORT_DIRECT_ALL, PORT_DIRECT_FRIENDS, 1, 2, W_HIDDEN, M_TRY}, /* ... the room public meanwhile */
};
static const Say* sSay;
static int sHost;     /* the side that hosts (the other one, once the room is passed on) */
static int sShown[2]; /* how many addresses that side named */
/* what each side can know of the other's yes, kept here from the messages alone, apart from the code under test */
static struct {
    int said, isPrivate;   /* the host: a word of the room went on this link, and which */
    uint32_t ask;          /* ... its number */
    int yes;               /* the player's yes to that very number is here */
    int offered;           /* a player: a direct offer is here, since the last word, and not taken back */
    uint32_t directGen[8]; /* the direct tries' numbers */
    int directs, tried;    /* tried: the frames since the first direct offer went, 0 none */
} sKnows;
static int choiceAllows(int side) {
    return sMode[side] == PORT_DIRECT_ALL || (sMode[side] == PORT_DIRECT_FRIENDS && sPrivate[side]);
}
static int maySay(int side) {
    return choiceAllows(side) &&
           (side == sHost ? sKnows.said && sKnows.isPrivate == sPrivate[side] && sKnows.yes : sKnows.offered);
}
static void linkForgets(void) {
    const int tried = sKnows.tried;
    memset(&sKnows, 0, sizeof(sKnows));
    sKnows.tried = tried;
}
size_t portSealAt(int link, int channel, const uint8_t* plain, size_t n, uint8_t* out);
int portOpenAt(int link, int channel, const uint8_t* sealed, size_t n, uint8_t* out, size_t* m);
size_t portSealAt(int link, int channel, const uint8_t* plain, size_t n, uint8_t* out) {
    (void)link, (void)channel, (void)plain, (void)n, (void)out;
    return 0;
}
int portOpenAt(int link, int channel, const uint8_t* sealed, size_t n, uint8_t* out, size_t* m) {
    (void)link, (void)channel, (void)sealed, (void)n, (void)out, (void)m;
    return 0;
}

/* ---- the relay between them ---- */

typedef struct Msg {
    int to, word;
    size_t n;
    unsigned long long due;
    uint8_t d[5000];
} Msg;
#define MSGS 256
static Msg sQ[MSGS];
static int sQHead, sQN, sLinked, sAddresses;
static unsigned long long sHeard[2], sLast[2];
static int sGot[2], sFell[2];
static unsigned sRng;

static void later(int to, int word, const void* p, size_t n, int ms) {
    Msg* m;
    unsigned long long due = ssNetMs() + (unsigned)ms;
    if (sQN == MSGS || n > sizeof(sQ[0].d)) {
        printf("the test's queue is full\n");
        exit(3);
    }
    m = &sQ[(sQHead + sQN++) % MSGS];
    m->to = to;
    m->word = word;
    m->n = n;
    memcpy(m->d, p, n);
    /* (a stream: in order; one in twenty sent again after a while, all behind it held up) */
    sRng = sRng * 1103515245u + 12345u;
    due += (sRng >> 16) % 40 + ((sRng >> 8) % 20 == 0 ? 250 : 0);
    m->due = due > sLast[to] ? due : sLast[to];
    sLast[to] = m->due;
}

/* what one game tells the other: nothing that looks like an address but the server's, 127.0.0.1 */
static void signalFrom(int me, const void* p, size_t n) {
    char text[5000];
    const size_t k = n - 8 < sizeof(text) - 1 ? n - 8 : sizeof(text) - 1;
    memcpy(text, (const uint8_t*)p + 8, k);
    text[k] = '\0';
    {
        PortIceSig h;
        const int named = strstr(text, " typ host") != NULL || strstr(text, " typ srflx") != NULL || strstr(text, " typ prflx") != NULL;
        int i, direct = named;
        memcpy(&h, p, sizeof(h));
        if (me == sHost && h.op == PORT_ICE_ROOM) {
            sKnows.said = 1;
            sKnows.isPrivate = h.spare[0];
            sKnows.ask = h.gen;
            sKnows.yes = 0;
        }
        if (me == sHost && h.op == PORT_ICE_OFFER && h.spare[0] == 0) {
            sKnows.directGen[sKnows.directs++ % 8] = h.gen;
            sKnows.tried += sKnows.tried == 0;
        }
        for (i = 0; i < 8 && i < sKnows.directs; i++) {
            direct |= h.op >= PORT_ICE_OFFER && h.op <= PORT_ICE_DONE && sKnows.directGen[i] == h.gen;
        }
        if (direct && !maySay(me)) {
            sAddresses++;
            if (sVerbose) {
                printf("  %5llu %s: a direct try's line (%d) without both yeses\n", ssNetMs() - sStart, me == sHost ? "host" : "player", h.op);
            }
        }
        sShown[me] += named;
    }
    if (sSay != NULL && me != sHost && ((const uint8_t*)p)[0] == PORT_ICE_WANT) {
        if (strcmp(sSay->name, "say_unsaid") == 0) {
            return;
        }
        if (strcmp(sSay->name, "say_stale") == 0) {
            PortIceSig h;
            memcpy(&h, p, sizeof(h));
            h.gen -= 1;
            h.spare[0] = 1;
            later(0, 0, &h, sizeof(h), 65);
            return;
        }
    }
    if (sLinked) {
        later(!me, 0, p, n, 65);
    }
}
/* that message is here: what its game knows from now on */
static void signalKnown(int k, const uint8_t* p) {
    PortIceSig h;
    memcpy(&h, p, sizeof(h));
    if (k == sHost && h.op == PORT_ICE_WANT && sKnows.said && h.gen == sKnows.ask) {
        sKnows.yes = h.spare[0] == 1;
    } else if (k != sHost && (h.op == PORT_ICE_ROOM || (h.op == PORT_ICE_DOWN && h.spare[0] == 0))) {
        sKnows.offered = 0;
    } else if (k != sHost && h.op == PORT_ICE_OFFER) {
        sKnows.offered = h.spare[0] == 0;
    }
}
static void signalA(int link, const void* p, size_t n) {
    (void)link;
    signalFrom(0, p, n);
}
static void signalB(int link, const void* p, size_t n) {
    (void)link;
    signalFrom(1, p, n);
}
/* "less": what a game sends in frame t, by its kind (a list's part): the same from its number alone, on either side */
enum { L_PLAYER, L_NPCS, L_NPCS1, L_NPCS2, L_WHOLE, L_OWN, L_PLACE, L_PAD, L_REL, L_KINDS };
static const int kEvery[L_KINDS] = {2, 3, 3, 3, 5, 2, 1, 4, 7};
static int sLess, sSentN[2][L_KINDS], sCame[2][L_KINDS], sWrong;
static size_t lessMake(uint8_t* m, int k, uint32_t t) {
    static const uint8_t kType[L_KINDS] = {SS_MSG_PLAYER, SS_MSG_NPCS, SS_MSG_NPCS, SS_MSG_NPCS, SS_MSG_FWD,
                                           SS_MSG_OWN,    SS_MSG_PLACE, SS_MSG_PAD, SS_MSG_REL};
    static const uint16_t kLen[L_KINDS] = {612, 0, 0, 0, 3000, 100, 28, 136, 60};
    uint8_t* p = m + 5;
    size_t n = kLen[k], i;
    float f;
    m[4] = kType[k];
    if (k >= L_NPCS && k <= L_NPCS2) {
        const uint32_t count = k == L_NPCS2 ? 4 + t / 300 % 3 : 9; /* (one comes, one goes) */
        n = 20 + count * 116;
        memset(p, 0, n + 8);
        memcpy(p, "gor_01", 6);
        memcpy(p + 16, &count, 4);
        for (i = 0; i < count; i++) {
            uint8_t* e = p + 20 + i * 116;
            snprintf((char*)e, 32, "one_of_%d_%d", k, (int)i);
            f = (float)i * 20.0f + (i < 3 ? (float)t * 0.37f : 0.0f);
            memcpy(e + 32, &f, 4);
            snprintf((char*)e + 48, 32, i < 3 && t / 50 % 2 ? "W_1" : "S_1");
            snprintf((char*)e + 84, 32, "c_look_%d", (int)i);
        }
        memcpy(p + n, &t, 4);
        p[n + 6] = (uint8_t)(k - L_NPCS);
        p[n + 7] = 3;
        n += 8;
    } else {
        for (i = 0; i < n; i++) {
            p[i] = (uint8_t)(i * 7 + (i % 40 == 9 ? t : 0) + (i % 90 == 30 ? t / 60 : 0));
        }
        if (k == L_WHOLE) {
            p[0] = 3; /* (passed on for player 3: a list in several packets) */
            p[1] = SS_MSG_NPCS;
            memset(p + 2, 0, 20);
            memcpy(p + 22, &t, 4);
        } else {
            memcpy(p, &t, 4);
        }
        if (k == L_PLACE || k == L_PAD) {
            p[k == L_PLACE ? 8 : 5] = 0;
        }
    }
    {
        const uint32_t len = (uint32_t)n + 1;
        memcpy(m, &len, 4);
    }
    return n + 5;
}
static void lessCame(int side, int type, const uint8_t* p, size_t n) {
    static uint8_t want[5000];
    uint32_t t;
    int k;
    for (k = 0; k < L_KINDS; k++) {
        const size_t at = k >= L_NPCS && k <= L_NPCS2 ? n - 8 : k == L_WHOLE ? 22 : 0;
        if (at + 4 <= n) {
            memcpy(&t, p + at, 4);
            if (lessMake(want, k, t) == n + 5 && want[4] == type && memcmp(want + 5, p, n) == 0) {
                sCame[side][k]++;
                return;
            }
        }
    }
    sWrong++;
}
static void inA(int link, int type, const uint8_t* p, size_t n) {
    (void)link;
    if (sLess) {
        lessCame(0, type, p, n);
    }
    sGot[0]++;
}
static void inB(int link, int type, const uint8_t* p, size_t n) {
    (void)link;
    if (sLess) {
        lessCame(1, type, p, n);
    }
    sGot[1]++;
}
static void fellA(int link) {
    (void)link;
    sFell[0]++;
}
static void fellB(int link) {
    (void)link;
    sFell[1]++;
}
static void logA(const char* line) {
    char t[1100];
    snprintf(t, sizeof(t), "host: %s", line);
    check(t);
}
static void logB(const char* line) {
    char t[1100];
    snprintf(t, sizeof(t), "player: %s", line);
    check(t);
}
static unsigned long long heardA(int link) {
    (void)link;
    return sHeard[0];
}
static unsigned long long heardB(int link) {
    (void)link;
    return sHeard[1];
}
static int settled(int link) {
    (void)link;
    return ssNetMs() - sStart > 1000; /* (the join's burst: a second) */
}
static int calm(void) {
    return 1;
}
/* a side's session (again): as the host or as a player */
static void beginSide(int i);
/* the relay's link cut, as the game's own code does it (statesync_net_pc.c keyReset): nothing of it arrives any more */
static void cutLink(void) {
    sLinked = 0;
    sQN = 0;
    kSide[0].stop(0);
    kSide[1].stop(0);
    linkForgets();
}
/* what ends a yes. Returns when the link is back (ms from now), 0 it never went */
static int yesEnds(void) {
#define SAY(m) (strcmp(sSay->name, m) == 0)
    if (SAY("say_no_more") || SAY("say_no_soon")) {
        sMode[1] = PORT_DIRECT_OFF;
    } else if (SAY("say_host_no_more") || SAY("say_host_no_soon")) {
        sMode[0] = PORT_DIRECT_OFF;
    } else if (SAY("say_host_less")) {
        sMode[0] = PORT_DIRECT_FRIENDS;
    } else if (strncmp(sSay->name, "say_public", 10) == 0) {
        sPrivate[0] = 0;
    } else if (strncmp(sSay->name, "say_passed", 10) == 0) {
        int i;
        cutLink();
        sHost = 1;
        sPrivate[0] = sPrivate[1] = 0;
        for (i = 0; i < 2; i++) {
            kSide[i].end();
            kSide[i].turnEnd();
            beginSide(i);
        }
        return 700;
    } else if (strncmp(sSay->name, "say_removed", 11) == 0) {
        cutLink();
        sMode[1] = PORT_DIRECT_OFF;
        sPrivate[1] = 0;
        kSide[1].end();
        kSide[1].turnEnd();
        beginSide(1);
        return 700;
    } else if (strncmp(sSay->name, "say_relink", 10) == 0) {
        cutLink();
        sMode[1] = SAY("say_relink") ? PORT_DIRECT_OFF : sMode[1];
        sPrivate[0] = !SAY("say_relink_public");
        return 700;
    }
#undef SAY
    return 0;
}
static const PortIceHooks kHooks[2] = {{signalA, inA, fellA, logA, heardA, settled, calm},
                                       {signalB, inB, fellB, logB, heardB, settled, calm}};

static void beginSide(int i) {
    sTold[i] = i != sHost;
    kSide[i].turnBegin(i == sHost);
    kSide[i].begin(i == sHost, 0, &kHooks[i]);
}

static juice_server_t* server(int port) {
    static juice_server_credentials_t who;
    juice_server_config_t c;
    memset(&who, 0, sizeof(who));
    memset(&c, 0, sizeof(c));
    who.username = "userSECRET";
    who.password = "passSECRET";
    c.credentials = &who;
    c.credentials_count = 1;
    c.max_allocations = 60;
    c.max_peers = 8;
    c.bind_address = "127.0.0.1";
    c.port = (uint16_t)port;
    c.relay_port_range_begin = (uint16_t)(port + 1);
    c.relay_port_range_end = (uint16_t)(port + 60);
    c.realm = "papercut-test";
    return juice_server_create(&c);
}

/* one session of both, from its begin to its end */
static int play(const char* mode, unsigned seed, int port) {
    char good[200];
    juice_server_t* srv = NULL;
    unsigned long long upAt[2] = {0, 0}, downAt[2] = {0, 0}, againAt[2] = {0, 0}, event = 0, back = 0, end, slowest = 0;
    unsigned frame = 0;
    int i, asks[2] = {0, 0}, ok, upNow[2] = {0, 0};
    sSay = NULL;
    for (i = 0; i < (int)(sizeof(kSay) / sizeof(kSay[0])); i++) {
        sSay = strcmp(kSay[i].name, mode) == 0 ? &kSay[i] : sSay;
    }
    if (sSay == NULL && strncmp(mode, "say_", 4) == 0) {
        printf("no such case: %s\n", mode);
        return 3;
    }
    sMode[0] = sSay != NULL ? sSay->host : PORT_DIRECT_OFF;
    sMode[1] = sSay != NULL ? sSay->player : PORT_DIRECT_OFF;
    sPrivate[0] = sSay != NULL && sSay->friends;
    sPrivate[1] = 0;
    sHost = 0;
    memset(&sKnows, 0, sizeof(sKnows));
    sShown[0] = sShown[1] = 0;
#define IS(m) (strcmp(mode, m) == 0)
    sRng = seed * 7919u + 1u;
    sQHead = sQN = 0;
    memset(sHeard, 0, sizeof(sHeard));
    memset(sLast, 0, sizeof(sLast));
    memset(sGot, 0, sizeof(sGot));
    memset(sFell, 0, sizeof(sFell));
    memset(sSentN, 0, sizeof(sSentN));
    memset(sCame, 0, sizeof(sCame));
    if (!IS("blocked") && (srv = server(port)) == NULL) {
        printf("no TURN server at %d\n", port);
        return 3;
    }
    snprintf(good, sizeof(good), "%d 127.0.0.1:%d userSECRET %s", IS("expired") ? 8 : 3600, port,
             IS("refused") ? "wrongSECRET" : "passSECRET");
    sLess = IS("less") || IS("whole");
    sStart = ssNetMs();
    sLinked = 1;
    for (i = 0; i < 2; i++) {
        beginSide(i);
    }
    if (IS("say_offered")) {
        /* (what a changed game could send: a direct offer nobody here asked for, and a candidate of its own) */
        static const char kSdp[] = "a=ice-ufrag:abcd\r\na=ice-pwd:abcdefghijklmnopqrstuvwx\r\na=ice-options:ice2,trickle\r\n";
        static const char kCand[] = "a=candidate:1 1 UDP 2122317823 127.0.0.1 9 typ host";
        uint8_t b[300];
        PortIceSig h;
        memset(&h, 0, sizeof(h));
        h.op = PORT_ICE_OFFER;
        h.gen = 77;
        memcpy(b, &h, sizeof(h));
        memcpy(b + sizeof(h), kSdp, sizeof(kSdp) - 1);
        later(1, 0, b, sizeof(h) + sizeof(kSdp) - 1, 65);
        h.op = PORT_ICE_CAND;
        memcpy(b, &h, sizeof(h));
        memcpy(b + sizeof(h), kCand, sizeof(kCand) - 1);
        later(1, 0, b, sizeof(h) + sizeof(kCand) - 1, 65);
    }
    end = sStart + (sSay != NULL ? (sSay->when != M_NEVER ? 13000 : 9000) : IS("join") ? 7000 : IS("expired") ? 24000 : IS("dies") || IS("stop") ? 13000 : IS("relink") || sLess ? 12000 : 16000);
    while (ssNetMs() < end) {
        const unsigned long long now = ssNetMs();
        frame++;
        /* the relay's messages */
        while (sQN > 0) {
            Msg* m = NULL;
            int k;
            for (k = 0; k < sQN; k++) { /* (each side's own order) */
                Msg* q = &sQ[(sQHead + k) % MSGS];
                if (q->to >= 0 && q->due <= now) {
                    m = q;
                    break;
                }
            }
            if (m == NULL) {
                break;
            }
            k = m->to;
            m->to = -1;
            sHeard[k] = now;
            if (m->word) {
                m->d[m->n] = '\0';
                kSide[k].turnWord((const char*)m->d);
            } else if (sLinked) {
                signalKnown(k, m->d);
                kSide[k].signalIn(0, m->d, m->n);
            }
            while (sQN > 0 && sQ[sQHead].to < 0) {
                sQHead = (sQHead + 1) % MSGS;
                sQN--;
            }
        }
        sHeard[0] = sHeard[1] = sLinked ? now : sHeard[0]; /* (the relay goes on bringing the other's words) */
        if (sSay != NULL && sSay->when == M_TRY && event == 0 && sKnows.tried > 0 && sKnows.tried++ > (int)(seed % 2 ? seed % 16 : 0)) {
            event = now; /* (as the first candidates are found, or later; between two frames: what this game's own part of the frame does before the network's) */
            back = yesEnds();
            back += back != 0 ? now : 0;
        }
        if (back != 0 && now > back) {
            back = 0;
            sLinked = 1;
        }
        for (i = 0; i < 2; i++) {
            const unsigned long long t0 = ssNetMs();
            unsigned long long took;
            uint8_t m[45] = {41, 0, 0, 0, 10};
            kSide[i].hiddenTo(0, sLinked);
            kSide[i].deltaTo(0, sLess && sLinked && !(IS("whole") && i == 1));
            if (kSide[i].turnFrame(sLinked, sLinked, now)) {
                asks[i]++;
                if (!IS("none") && !(sSay != NULL && sSay->way == W_RELAY)) {
                    const char* w = IS("garbled") ? "3600 127.0.0.1:99999 userSECRET" : good;
                    later(i, 1, w, strlen(w), 130);
                }
            }
            kSide[i].tick(0, i == sHost ? 2 : 1, sLinked, frame, now);
            if (sLess) {
                static uint8_t big[5000];
                int k;
                for (k = 0; k < L_KINDS; k++) {
                    if (frame % (unsigned)kEvery[k] == 0) {
                        sSentN[i][k] += kSide[i].send(0, big, lessMake(big, k, frame));
                    }
                }
            } else if (frame % 2 == 0) {
                kSide[i].send(0, m, sizeof(m));
            }
            kSide[i].flush();
            took = ssNetMs() - t0;
            slowest = took > slowest ? took : slowest;
            if (sVerbose && took > 20) {
                printf("  %5llu %s: a frame took %llu ms\n", ssNetMs() - sStart, i == 0 ? "host" : "player", took);
            }
            if (kSide[i].up(0)) {
                if (!kSide[i].hidden(0) && !(sSay != NULL && sSay->both)) {
                    printf("up, but not by the hidden route\n");
                    return 1;
                }
                if (upAt[i] == 0) {
                    upAt[i] = now;
                } else if (downAt[i] != 0 && againAt[i] == 0) {
                    againAt[i] = now;
                }
            } else if (upNow[i] && downAt[i] == 0) {
                downAt[i] = now;
            }
            upNow[i] = kSide[i].up(0);
        }
        if (event == 0 && upAt[0] != 0 && upAt[1] != 0 && now > upAt[0] + 2500 && now > upAt[1] + 2500) {
            event = now;
            if (sSay != NULL && sSay->when == M_UP) {
                back = yesEnds();
                back += back != 0 ? now : 0;
            } else if (IS("stop")) {
                later(0, 1, "stop busy", 9, 30);
                later(1, 1, "stop busy", 9, 30);
            } else if (IS("dies")) {
                juice_server_destroy(srv);
                srv = NULL;
            } else if (IS("relink") || sLess) {
                sLinked = 0;
                sQN = 0;
                kSide[0].stop(0);
                kSide[1].stop(0);
            }
        }
        if ((IS("relink") || sLess) && event != 0 && !sLinked && now > event + 1000) {
            sLinked = 1;
        }
#ifdef _WIN32
        Sleep(12);
#else
        usleep(12000);
#endif
    }
    if (sSay != NULL) {
        ok = 1;
        for (i = 0; i < 2; i++) {
            const int way = !upNow[i] ? W_RELAY : kSide[i].hidden(0) ? W_HIDDEN : W_DIRECT;
            ok = ok && way == sSay->way && (sSay->both == 2 || (sSay->both ? sShown[i] > 0 : sShown[i] == 0));
        }
        ok = ok && (sSay->when == M_NEVER || event != 0); /* (it did happen) */
    } else if (IS("join")) {
        ok = upAt[0] != 0 && upAt[1] != 0 && upNow[0] && upNow[1] && downAt[0] == 0 && downAt[1] == 0 && sGot[0] > 50 &&
             sGot[1] > 50;
    } else if (IS("stop")) {
        ok = downAt[0] != 0 && downAt[1] != 0 && downAt[0] < event + 1000 && downAt[1] < event + 1000 && !upNow[0] &&
             !upNow[1] && asks[0] == 1 && asks[1] == 1;
    } else if (IS("dies")) {
        ok = downAt[0] != 0 && downAt[1] != 0 && downAt[0] < event + 3500 && downAt[1] < event + 3500 && !upNow[0] &&
             !upNow[1] && sFell[0] == 1 && sFell[1] == 1;
    } else if (IS("expired") || IS("relink") || sLess) {
        ok = downAt[0] != 0 && downAt[1] != 0 && againAt[0] != 0 && againAt[1] != 0;
    } else {
        ok = upAt[0] == 0 && upAt[1] == 0 && asks[0] <= 4 && asks[1] <= 4;
    }
    for (i = 0; sLess && i < 2; i++) {
        int k;
        ok = ok && sWrong == 0;
        for (k = 0; k < L_KINDS; k++) {
            /* (one in several packets is lost with any of them; a place each frame is late when the next one overtook it) */
            const int most = k == L_WHOLE || IS("whole") ? 60 : k == L_PLACE ? 70 : 80;
            if (sSentN[i][k] < 20 || sCame[!i][k] * 100 < sSentN[i][k] * most) {
                printf("%s: kind %d: %d of %d came\n", mode, k, sCame[!i][k], sSentN[i][k]);
                ok = 0;
            }
        }
    }
    for (i = 0; i < 2; i++) {
        const unsigned long long t0 = ssNetMs();
        kSide[i].end();
        kSide[i].turnEnd();
        slowest = ssNetMs() - t0 > slowest ? ssNetMs() - t0 : slowest;
    }
    if (srv != NULL) {
        juice_server_destroy(srv);
    }
    ok = ok && sLeaks == 0 && sAddresses == 0;
    printf("%s %s: up %lld/%lld ms, down %lld/%lld ms after it, again %lld/%lld ms, asked %d/%d, slowest frame %llu ms, "
           "leaks %d, addresses %d (named %d/%d)\n",
           mode, ok ? "ok" : "FAILED", upAt[0] ? (long long)(upAt[0] - sStart) : -1,
           upAt[1] ? (long long)(upAt[1] - sStart) : -1, downAt[0] && event ? (long long)(downAt[0] - event) : -1,
           downAt[1] && event ? (long long)(downAt[1] - event) : -1, againAt[0] ? (long long)(againAt[0] - downAt[0]) : -1,
           againAt[1] ? (long long)(againAt[1] - downAt[1]) : -1, asks[0], asks[1], slowest, sLeaks, sAddresses, sShown[0], sShown[1]);
    return ok ? 0 : 1;
}

/* the same game's sessions one after another: after the first (what is made once) no more is held after one than before it */
static int sessions(unsigned seed, int port) {
#ifdef COUNTS_MEMORY
    long long held[4];
    int i, bad = 0;
    for (i = 0; i < 4; i++) {
        bad |= play("less", seed + (unsigned)i, port);
        held[i] = (long long)__sanitizer_get_current_allocated_bytes();
    }
    bad |= held[3] - held[0] > 8192; /* (a delta store alone is a hundred times that; the C library keeps a page now and then) */
    printf("sessions %s: held after each: %lld, %lld, %lld, %lld bytes\n", bad ? "FAILED" : "ok", held[0], held[1], held[2],
           held[3]);
    return bad;
#else
    (void)seed, (void)port;
    printf("sessions: only with the address sanitizer\n");
    return 3;
#endif
}

int main(int argc, char** argv) {
    const char* mode = argc > 1 ? argv[1] : "join";
    const unsigned seed = argc > 2 ? (unsigned)atoi(argv[2]) : 0u;
    const int port = argc > 3 ? atoi(argv[3]) : 23478;
    sVerbose = getenv("ROUTE_VERBOSE") != NULL;
    if (!onlineNetStart()) {
        return 3;
    }
    juice_set_log_level(JUICE_LOG_LEVEL_WARN);
    return strcmp(mode, "sessions") == 0 ? sessions(seed, port) : play(mode, seed, port);
}
