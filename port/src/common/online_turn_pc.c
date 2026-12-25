/* The hidden route's credential: port/include/port/online_turn.h, docs/ONLINE_RELAY.md "The faster route".
 * Nothing of a credential, nor of a word that didn't read as one, is ever printed. */
#include "port/online_turn.h"
#include "port/online_sock.h"
#include "port/statesync.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- a name looked up on a thread of its own ---- */

struct PortNameLook {
    char host[112];
    char addr[64]; /* "" none */
    volatile long state; /* 0 under way, 1 done, 2 let go by the game (it frees itself) */
};

static long cas(volatile long* v, long from, long to) {
#ifdef _WIN32
    return InterlockedCompareExchange(v, to, from);
#else
    long seen = from;
    __atomic_compare_exchange_n(v, &seen, to, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE);
    return seen;
#endif
}

static void lookRun(PortNameLook* l) {
    struct addrinfo hints, *res = NULL, *ai;
    int pass;
    memset(&hints, 0, sizeof(hints));
    hints.ai_socktype = SOCK_DGRAM;
    hints.ai_family = AF_UNSPEC;
#ifdef AI_ADDRCONFIG
    hints.ai_flags = strspn(l->host, "0123456789.") == strlen(l->host) ? 0 : AI_ADDRCONFIG; /* (only what this network has) */
#endif
    if (getaddrinfo(l->host, NULL, &hints, &res) != 0) {
        return;
    }
    for (pass = 0; pass < 2 && l->addr[0] == '\0'; pass++) {
        for (ai = res; ai != NULL; ai = ai->ai_next) {
            if (ai->ai_family == (pass == 0 ? AF_INET : AF_INET6) &&
                getnameinfo(ai->ai_addr, (socklen_t)ai->ai_addrlen, l->addr, sizeof(l->addr), NULL, 0, NI_NUMERICHOST) == 0) {
                break;
            }
            l->addr[0] = '\0';
        }
    }
    freeaddrinfo(res);
}

static void lookFinish(PortNameLook* l) {
    if (cas(&l->state, 0, 1) == 2) {
        free(l);
    }
}

#if defined(_WIN32)
static DWORD WINAPI lookThread(LPVOID arg) {
    lookRun((PortNameLook*)arg);
    lookFinish((PortNameLook*)arg);
    return 0;
}
#elif !defined(__EMSCRIPTEN__) || defined(__EMSCRIPTEN_PTHREADS__)
#include <pthread.h>
static void* lookThread(void* arg) {
    lookRun((PortNameLook*)arg);
    lookFinish((PortNameLook*)arg);
    return NULL;
}
#endif

PortNameLook* portNameLookStart(const char* host) {
    PortNameLook* l = (PortNameLook*)calloc(1, sizeof(*l));
    int started = 0;
    if (l == NULL) {
        return NULL;
    }
    snprintf(l->host, sizeof(l->host), "%s", host);
#if defined(_WIN32)
    {
        HANDLE t = CreateThread(NULL, 0, lookThread, l, 0, NULL);
        if (t != NULL) {
            CloseHandle(t);
            started = 1;
        }
    }
#elif !defined(__EMSCRIPTEN__) || defined(__EMSCRIPTEN_PTHREADS__)
    {
        pthread_t t;
        if (pthread_create(&t, NULL, lookThread, l) == 0) {
            pthread_detach(t);
            started = 1;
        }
    }
#endif
    if (!started) {
        l->state = 1; /* (no thread, no answer: never on the game's own) */
    }
    return l;
}

int portNameLookDone(PortNameLook* l, char* out, size_t cap) {
    if (l == NULL) {
        return 0;
    }
    if (cas(&l->state, 1, 1) != 1) {
        return -1;
    }
    if (l->addr[0] == '\0') {
        return 0;
    }
    snprintf(out, cap, "%s", l->addr);
    return 1;
}

void portNameLookFree(PortNameLook* l) {
    if (l != NULL && cas(&l->state, 0, 2) != 0) {
        free(l);
    }
}

/* ---- the credential ---- */

#define ANSWER_MS 10000ull   /* no answer in this long: a relay from before 0.7.1 */
#define GAP_MS 5000ull       /* between two asks at least */
#define AFTER_NO_MS 30000ull /* after any "no" at least */
#define REST_MS 60000ull
#define ASKS 8               /* in ten minutes (the relay takes ten on a connection) */
#define ASKS_MS 600000ull
#define LAST_MS 90000ull     /* a route is made again this long before its credential ends, calm or not */
#define WORD_MAX 400         /* a whole line is shorter, "turn " and all */

typedef struct Cred {
    unsigned serial; /* 0 none */
    unsigned long long until;
    char server[112];
    uint16_t port; /* 0: 3478, then 443 */
    char user[128], pass[132];
} Cred;

static struct {
    int on, up, asking, none, alone, fresh, asked, other, refused, saidNone;
    unsigned serials;
    unsigned long long now, askedAt, notBefore, renewAt;
    unsigned long long asks[ASKS];
    int askAt;
    Cred c;          /* the newest */
    unsigned was;    /* the one before: good to its own end */
    unsigned long long wasUntil;
    PortNameLook* look;
    char addr[64]; /* the server's number */
} U;

static void wipe(void* p, size_t n) {
    volatile unsigned char* q = (volatile unsigned char*)p;
    while (n-- > 0) {
        *q++ = 0;
    }
}

static void forget(void) {
    wipe(&U.c, sizeof(U.c));
    U.was = 0;
    U.wasUntil = 0;
    U.renewAt = 0;
    U.addr[0] = '\0';
    portNameLookFree(U.look);
    U.look = NULL;
}

void portTurnBegin(int host) {
    (void)host;
    portTurnEnd();
    U.on = 1;
    U.now = ssNetMs();
}

void portTurnEnd(void) {
    portNameLookFree(U.look);
    wipe(&U, sizeof(U));
}

static void linkIs(int up) {
    U.up = up;
    U.asking = U.none = U.alone = U.fresh = U.asked = 0;
    memset(U.asks, 0, sizeof(U.asks)); /* (a connection's own count) */
    /* (from another network the place gets a new credential and the old one is ended: asked again either way) */
}

void portTurnPeer(void) {
    if (U.alone) {
        U.alone = 0;
        U.notBefore = U.now;
    }
}

static int left(void) { /* an ask to spare in these ten minutes */
    return U.asks[U.askAt] == 0 || U.now - U.asks[U.askAt] > ASKS_MS;
}

int portTurnFrame(int up, int need, unsigned long long nowMs) {
    U.now = nowMs;
    if (!U.on) {
        return 0;
    }
    if ((up != 0) != U.up) {
        linkIs(up != 0);
    }
    if (U.look != NULL) {
        const int got = portNameLookDone(U.look, U.addr, sizeof(U.addr));
        if (got >= 0) {
            portNameLookFree(U.look);
            U.look = NULL;
            if (got == 0) {
                ssLog("net: the hidden route: its server's name wasn't found: the relay carries the game");
                U.fresh = 0;
                U.notBefore = nowMs + REST_MS;
            }
        }
    }
    if (U.c.serial != 0 && nowMs >= U.c.until) {
        forget();
    }
    if (U.asking && nowMs - U.askedAt > ANSWER_MS) {
        U.asking = 0;
        U.none = 1; /* (for this connection) */
        if (!U.saidNone) {
            U.saidNone = 1;
            ssLog("net: the hidden route: the relay doesn't answer that word: it carries the game itself");
        }
    }
    if (!U.up || !need || U.asking || U.none || U.alone || nowMs < U.notBefore ||
        (U.c.serial != 0 && U.fresh && nowMs < U.renewAt) || !left() ||
        (U.askedAt != 0 && nowMs - U.askedAt < GAP_MS && U.asked)) {
        return 0;
    }
    U.asking = U.asked = 1;
    U.askedAt = nowMs;
    U.asks[U.askAt] = nowMs;
    U.askAt = (U.askAt + 1) % ASKS;
    return 1;
}

/* a number of at most 5 digits and nothing else, -1 not one */
static long number(const char* t, size_t n) {
    long v = 0;
    size_t i;
    if (n < 1 || n > 5) {
        return -1;
    }
    for (i = 0; i < n; i++) {
        if (t[i] < '0' || t[i] > '9') {
            return -1;
        }
        v = v * 10 + (t[i] - '0');
    }
    return v;
}

static const char* whyOf(const char* t, size_t n) {
    static const char* const kWhy[] = {"off", "alone", "wait", "today", "busy"};
    size_t i;
    for (i = 0; i < sizeof(kWhy) / sizeof(kWhy[0]); i++) {
        if (strlen(kWhy[i]) == n && memcmp(kWhy[i], t, n) == 0) {
            return kWhy[i];
        }
    }
    return "busy"; /* (one from later) */
}

static void rest(const char* why, long seconds, int stopped) {
    unsigned long long wait = (unsigned long long)seconds * 1000ull;
    if (strcmp(why, "off") == 0) {
        U.none = 1;
    } else if (strcmp(why, "alone") == 0) {
        U.alone = 1;
    }
    if (stopped && strcmp(why, "off") != 0 && strcmp(why, "alone") != 0) {
        wait = REST_MS;
    }
    U.notBefore = U.now + (wait > AFTER_NO_MS ? wait : AFTER_NO_MS);
}

/* a host name or an IPv4 number, and perhaps :port */
static int serverOf(const char* t, size_t n, Cred* c) {
    const char* colon = (const char*)memchr(t, ':', n);
    const size_t h = colon != NULL ? (size_t)(colon - t) : n;
    size_t i;
    if (n > 106 || h < 1) {
        return 0;
    }
    for (i = 0; i < h; i++) {
        if (!((t[i] >= 'a' && t[i] <= 'z') || (t[i] >= 'A' && t[i] <= 'Z') || (t[i] >= '0' && t[i] <= '9') || t[i] == '.' ||
              t[i] == '-')) {
            return 0;
        }
    }
    memcpy(c->server, t, h);
    c->server[h] = '\0';
    c->port = 0;
    if (colon != NULL) {
        const long p = number(colon + 1, n - h - 1);
        if (p < 1 || p > 65535) {
            return 0;
        }
        c->port = (uint16_t)p;
    }
    return 1;
}

static int secretOf(const char* t, size_t n, size_t most, char* out) {
    size_t i;
    if (n < 1 || n > most) {
        return 0;
    }
    for (i = 0; i < n; i++) {
        if (t[i] < '!' || t[i] > '~') {
            return 0;
        }
    }
    memcpy(out, t, n);
    out[n] = '\0';
    return 1;
}

void portTurnWord(const char* text) {
    const char* w[5];
    size_t n[5];
    int k = 0;
    const char* p = text;
    const size_t len = strlen(text);
    Cred c;
    if (!U.on || !U.up || len + 5 >= WORD_MAX) {
        ssLog("net: the hidden route: a word of the relay's that doesn't read");
        return;
    }
    U.now = ssNetMs();
    while (k < 5) {
        const char* e = strchr(p, ' ');
        w[k] = p;
        n[k++] = e != NULL ? (size_t)(e - p) : strlen(p);
        if (e == NULL) {
            break;
        }
        p = e + 1;
    }
    if (k == 2 && n[0] == 4 && memcmp(w[0], "stop", 4) == 0) {
        const char* why = whyOf(w[1], n[1]);
        if (U.c.serial == 0 && U.was == 0) {
            return; /* (none was given) */
        }
        forget();
        U.asking = U.fresh = 0;
        rest(why, 0, 1);
        ssLog("net: the hidden route: the relay ends it (%s): it carries the game itself", why);
        return;
    }
    if (!U.asked) {
        return; /* (never asked on this connection) */
    }
    if (k == 3 && n[0] == 2 && memcmp(w[0], "no", 2) == 0) {
        const char* why = whyOf(w[1], n[1]);
        const long s = number(w[2], n[2]);
        U.asking = 0;
        rest(why, s > 0 ? s : 0, 0);
        ssLog("net: the hidden route: not now (%s): the relay carries the game", why);
        return;
    }
    memset(&c, 0, sizeof(c));
    if (k == 4) {
        const long s = number(w[0], n[0]);
        if (s >= 1 && s <= 86400 && serverOf(w[1], n[1], &c) && secretOf(w[2], n[2], 126, c.user) &&
            secretOf(w[3], n[3], 128, c.pass)) {
            const int same = U.c.serial != 0 && strcmp(U.c.user, c.user) == 0 && strcmp(U.c.pass, c.pass) == 0 &&
                             strcmp(U.c.server, c.server) == 0 && U.c.port == c.port;
            c.until = U.now + (unsigned long long)s * 1000ull;
            if (same) {
                c.serial = U.c.serial;
            } else {
                U.was = U.c.serial;
                U.wasUntil = U.c.until;
                c.serial = ++U.serials;
                U.refused = 0;
            }
            if (!same || U.addr[0] == '\0') {
                portNameLookFree(U.look);
                U.look = portNameLookStart(c.server);
                U.addr[0] = '\0';
            }
            U.c = c;
            U.asking = U.none = 0;
            U.fresh = 1;
            U.renewAt = U.now + (unsigned long long)s * 800ull; /* (a fifth of it left) */
            if (U.renewAt < U.now + REST_MS) {
                U.renewAt = U.now + REST_MS;
            }
            ssLog("net: the hidden route: the relay lends one for %ld minutes", (s + 59) / 60);
            wipe(&c, sizeof(c));
            return;
        }
    }
    wipe(&c, sizeof(c));
    U.asking = 0;
    U.notBefore = U.now + AFTER_NO_MS;
    ssLog("net: the hidden route: an answer of the relay's that doesn't read: the relay carries the game");
}

int portTurnReady(void) {
    if (!U.on || !U.up) {
        return -1;
    }
    if (U.c.serial != 0 && U.now < U.c.until && U.now >= U.notBefore) {
        if (U.addr[0] != '\0' && (U.fresh || !left())) {
            return 1;
        }
        if (U.look != NULL || (U.fresh && U.addr[0] != '\0')) {
            return 0;
        }
    }
    return U.asking || (!U.none && !U.alone && U.now >= U.notBefore && left()) ? 0 : -1;
}

static uint16_t portNow(void);

int portTurnGet(PortTurnServer* out) {
    if (portTurnReady() != 1) {
        return 0;
    }
    snprintf(out->addr, sizeof(out->addr), "%s", U.addr);
    out->port = portNow();
    out->user = U.c.user;
    out->pass = U.c.pass;
    out->serial = U.c.serial;
    return 1;
}

void portTurnRefused(unsigned serial) {
    if (serial == 0 || serial != U.c.serial) {
        return;
    }
    U.fresh = 0;
    if (U.refused++ > 0) {
        U.refused = 0;
        U.notBefore = U.now + REST_MS;
    }
}

static uint16_t portNow(void) {
    return U.c.port != 0 ? U.c.port : U.other ? 443 : 3478;
}

void portTurnSilent(unsigned serial, uint16_t port) {
    if (serial != 0 && serial == U.c.serial && port == portNow()) {
        U.other = !U.other; /* (a network that lets only 443 through) */
    }
}

void portTurnWorked(unsigned serial) {
    if (serial == U.c.serial) {
        U.refused = 0;
    }
}

void portTurnAgain(void) {
    U.fresh = 0;
}

int portTurnGood(unsigned serial, unsigned long long nowMs) {
    if (serial != 0 && serial == U.c.serial) {
        return nowMs < U.c.until ? 1 : 0;
    }
    if (serial != 0 && serial == U.was && nowMs < U.wasUntil) {
        return U.wasUntil - nowMs < LAST_MS ? 3 : 2;
    }
    return 0;
}
