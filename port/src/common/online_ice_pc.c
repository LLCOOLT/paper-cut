/* Online play's direct connection between two games of a room (port/include/port/online_ice.h): ICE
 * with libjuice (MPL-2.0), the relay as the way the offer, the answer and the candidates go and as
 * the way back; every packet sealed (online_seal_pc.c, PORT_SEAL_PACKET).
 *
 * A try, per link (the host's guest and players 3 and 4; a player's host):
 * - the host, a few seconds after the link's hellos (and later again, later and later, after a failed
 *   or a lost try), makes an agent (controlling), sends its description (OFFER) and its candidates as
 *   it finds them (CAND, then DONE);
 * - the player, with the setting on, makes its own (controlled) from the offer and answers (ANSWER,
 *   CAND, DONE); with it off, NO (the host asks again after two minutes: the setting may change);
 * - when ICE says connected, each side sends probes (every 100 ms, then every 250 ms: the round trip
 *   and keeping the NATs' mappings); the first sealed packet that opens makes the way up on that side,
 *   and from then on its messages go direct;
 * - no packet from the other game for 0.6 s: everything goes both ways (direct and by the relay) until
 *   one comes; for 2 s, with that game's words still coming by the relay: the try is over (DOWN to the
 *   other), the messages are the relay's again at once, what wasn't acknowledged is sent again there (the
 *   reliable layer's numbers keep it in order and once), and the host tries again soon. Nothing by the
 *   relay either: that game stands still (a room loading, a phone's app away a moment), and the way is
 *   kept up to 20 s. This game's own standstill never counts as the other's quiet;
 * - not up within 15 s, or ICE failed: over too, nothing lost (it was never used).
 * libjuice calls back on a thread of its own: the packets and candidates wait in a locked queue for the
 * game's pump; nothing here is ever called from that thread but the four callbacks. A try's sockets are opened, and an
 * agent is let go, on a thread of this file's own (workerMain): either can wait, and the game's thread never does. */
#include "port/online_bytes.h"
#include "port/online_delta.h"
#include "port/online_ice.h"
#include "port/net_feel.h"
#include "port/online_direct.h"
#include "port/online_faults.h"
#include "port/online_line.h"
#include "port/online_link.h"
#include "port/online_switch.h"
#include "port/online_turn.h"
#include "port/settings.h"
#include "port/labs.h"
#include "port/statesync.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

WIRE_SIZE(PortIceSig, 8);

int portIceWanted(void) {
#if defined(PORT_DIRECT)
    const char* env = getenv("TTYD_SYNC_DIRECT");
    const int mode = portDirectMode(); /* (declares the setting) */
    if (env != NULL && *env != '\0' && strcmp(env, "auto") != 0) {
        return strcmp(env, "force") == 0 || strcmp(env, "on") == 0 || strcmp(env, "1") == 0;
    }
    /* (All rooms: the player's own switch, a plain setting as 0.5.1 shipped it; Friends' rooms: only one joined by its
       code, never one a stranger can find: port/online_direct.h) */
    return mode == PORT_DIRECT_ALL || (mode == PORT_DIRECT_FRIENDS && portDirectRoomPrivate());
#else
    return 0;
#endif
}

int portIceAvailable(void) {
#if defined(PORT_DIRECT)
    return 1;
#else
    return 0;
#endif
}

#if !defined(PORT_DIRECT)

void portIceBegin(int host, int sealed, const PortIceHooks* hooks) {
    (void)host;
    (void)sealed;
    (void)hooks;
}
void portIceEnd(void) {}
void portIceTick(int link, int player, int linked, unsigned frame, unsigned long long now) {
    (void)link;
    (void)player;
    (void)linked;
    (void)frame;
    (void)now;
}
void portIceSignalIn(int link, const uint8_t* p, size_t n) {
    (void)link;
    (void)p;
    (void)n;
}
int portIceMayGo(int link, const uint8_t* p, size_t n) {
    (void)link;
    (void)p;
    return n <= sizeof(PortIceSig);
}
int portIceTakenBack(int link) {
    (void)link;
    return 0;
}
void portIceStop(int link) {
    (void)link;
}
int portIceUp(int link) {
    (void)link;
    return 0;
}
int portIceDual(int link) {
    (void)link;
    return 0;
}
int portIceHidden(int link) {
    (void)link;
    return 0;
}
int portIceSlow(int link) {
    (void)link;
    return 0;
}
int portIceRoomy(int link) {
    (void)link;
    return 0;
}
void portIceHiddenTo(int link, int able) {
    (void)link;
    (void)able;
}
int portIceSend(int link, const void* msg, size_t len) {
    (void)link;
    (void)msg;
    (void)len;
    return 0;
}
void portIceFlush(void) {}
int portIcePending(int link) {
    (void)link;
    return 0;
}
void portIceFlushLink(int link) {
    (void)link;
}
int portIceRtoMs(int link) {
    (void)link;
    return 300;
}
int portIceRtt(int link) {
    (void)link;
    return 300;
}
int portIceQuiet(int link, unsigned long long* there) {
    (void)link;
    *there = 0;
    return 0;
}
void portIceDeltaTo(int link, int able) {
    (void)link;
    (void)able;
}
int portIceStats(int link, PortIceStats* out) {
    (void)link;
    (void)out;
    return 0;
}

#else

#include <juice/juice.h>
#include "juice_relay_only.h"
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
static SRWLOCK sLock = SRWLOCK_INIT;
#define LOCK() AcquireSRWLockExclusive(&sLock)
#define UNLOCK() ReleaseSRWLockExclusive(&sLock)
static CONDITION_VARIABLE sWake = CONDITION_VARIABLE_INIT; /* (the worker's) */
#define WAIT() SleepConditionVariableSRW(&sWake, &sLock, INFINITE, 0)
#define WAKE() WakeConditionVariable(&sWake)
#else
#include <pthread.h>
static pthread_mutex_t sLock = PTHREAD_MUTEX_INITIALIZER;
#define LOCK() pthread_mutex_lock(&sLock)
#define UNLOCK() pthread_mutex_unlock(&sLock)
static pthread_cond_t sWake = PTHREAD_COND_INITIALIZER; /* (the worker's) */
#define WAIT() pthread_cond_wait(&sWake, &sLock)
#define WAKE() pthread_cond_signal(&sWake)
#endif

#define DGRAM_MAX 1500                   /* a packet taken at most (ours are PORT_ICE_MTU + 25) */
#define RING 256                          /* packets waiting for the game's pump, per link (4 s of a busy one) */
#define CANDS 24                          /* candidates found and not yet sent, per link */
#define FRAG_DATA (PORT_ICE_MTU - 9)      /* a piece's bytes: kind, id, index, count in front */
#define FRAG_SLOTS 4                      /* long messages coming in pieces at once, per link */
#define FRAG_MS 3000                      /* a long message's pieces wait this long for the rest */
#define DELAYED 512                       /* the faults' delayed packets, per link */
#define UDP_HEAD 28 /* IPv4's and UDP's */
#define ROOMY_LOSS 13 /* percent */
#define TRY_MS 15000ull                   /* a try not up in this long is over */
#define SHAKY_MS 600ull                   /* nothing direct this long: both ways */
#define QUIET_MS 2000ull                  /* nothing direct this long, and the relay still brings that game's words:
                                             the way is gone, back on the relay */
#define RELAY_PAST_MS 400ull              /* (its words by the relay this long after the last direct one: the relay's
                                             own way there is longer, one on its way then says nothing) */
#define STALL_MS 20000ull                 /* nothing by either way: that game stands still a while (a room loading, a
                                             phone's app away a moment); the way kept so long, all of it both ways */
#define OWN_STALL_MS 250ull               /* this game's own pump stood still this long: not the other's quiet */
#define FIRST_TRY_MS 3000ull              /* after the hellos, before the first try (the join's burst first) */
#define AGAIN_MS 500ull                   /* the relay's link made again (its key anew) under a way that worked */
#define LOST_AGAIN_MS 2000ull             /* a way that worked a good while went: tried again this soon */
#define GOOD_WHILE_MS 10000ull
#define SETTLE_MS 3000ull                 /* a way found is used once the join's burst is through, or after so long */
#define HIDDEN_TRY_MS 12000ull            /* a hidden try (the other game may still wait for its credential) */
#define DIRECT_FIRST_MS 6000ull           /* a direct one, with the hidden route to go on to */
#define OWN_MS 3000ull                    /* the TURN server's answer: else its other port */
#define ASKED_MS 9000ull                  /* a player with the host's offer, its own credential on its way */
#define EARLY CANDS                       /* the other's candidates kept until the agent can take them */
#define PROBE_TRYING_MS 100ull
#define PROBE_UP_MS 170ull   /* on its own; */
#define PROBE_RIDE_MS 110ull /* ... with this pump's messages: at a list each 50 ms, all of them */
#define PROBE_MOST 36
#define THERE_MS 400                      /* the other side's word of what came is this old at most (its probes, one
                                             lost), and the round trip */

enum { K_MSGS = 1, K_FRAG = 2, K_PROBE = 3, K_LESS = 4 };
enum { IDLE, TRYING, UP };

typedef struct Dgram {
    unsigned long long at; /* when it came: the game's pump reads it up to a frame later, a busy game's much later */
    uint16_t len;
    uint8_t d[DGRAM_MAX];
} Dgram;

typedef struct Frag {
    uint32_t id; /* 0 free */
    uint16_t count;
    uint32_t have; /* pieces in (bit per index) */
    size_t lastLen;
    uint64_t newest; /* the newest packet count among its pieces */
    unsigned long long at;
    uint8_t buf[((PORT_ICE_BIG + 5 + FRAG_DATA - 1) / FRAG_DATA) * FRAG_DATA];
} Frag;

typedef struct Delayed {
    unsigned long long due;
    uint16_t len;
    uint8_t d[PORT_ICE_MTU + 64];
} Delayed;

typedef struct Slot {
    juice_agent_t* agent;
    int phase;
    int player;
    uint32_t gen;  /* this try's (the host counts them) */
    unsigned epoch; /* changes whenever the agent goes (a deliver that ended it is seen) */
    int remoteSet;  /* the other's description taken */
    int doneSent;
    int heard;      /* a packet of this try opened */
    unsigned long long startedAt, upAt, lastRx, lastProbe, nextTry, linkedAt;
    unsigned long long cameAt; /* when the newest packet came: lastRx is when this game read it, which a hitch makes late */
    int linked, fails, peerOff;
    /* the hidden route */
    int hidden;      /* this try is one */
    int able;        /* that game takes it, and this one */
    uint16_t port;   /* and at which of its server's ports */
    unsigned cred;   /* the credential this try was made with */
    int own;         /* its own addresses at the server, told to the other */
    int hiddenFails;
    unsigned long long nextHidden;
    char* offer;     /* a player: the host's, kept until the credential is here, and its candidates */
    char early[EARLY][JUICE_MAX_CANDIDATE_SDP_STRING_LEN]; /* what came before the agent could take it */
    int earlyN, earlyDone;
    char* earlySdp;  /* the host: the player's answer, that soon (NULL none) */
    int earlyWaits;  /* these to be given to it */
    juice_agent_t* live; /* (under the lock) whose callbacks count; one being let go calls on for a moment */
    int starting;        /* (under the lock) START_* */
    uint32_t offerGen;
    unsigned long long offerAt; /* 0 none */
    PortLineFull full;
    uint64_t lossTop, lossIn; /* packets of the other's: the newest number and how many came, at lossAt */
    uint64_t newest;
    unsigned lossPkts;
    unsigned long long lossAt;
    int lossPct;     /* of the other's packets lost lately, told in the probes */
    int lossThere;   /* ... and of this game's, as the other tells it */
    int again;       /* up as its relay link went: tried again soon after it's back */
    int quietSaid;   /* the other game standing still, said in the log */
    int saidRoom;    /* the host: what it last told that player of the room (portDirectRoomPrivate + 1), 0 nothing */
    uint32_t ask;    /* the host's word of the room, numbered: the answer to an older one counts for nothing */
    uint32_t askTry; /* ... that this direct try was begun under: a newer word ends it */
    unsigned long long askedAt; /* the host: when it said that word */
    int hostSaid;    /* a player: the host's word of the room is here (PORT_ICE_ROOM), since the key was made */
    int wasWanted;   /* a player: portIceWanted as the host last heard it (+ 1), 0 nothing */
    int peerSays;    /* the host: whether that player's game wants it (+ 1); 0 it hasn't said: as no */
    unsigned long long lastTick, upMs;
    /* the round trip, from the probes (RFC 6298's smoothing) */
    int hasRtt;
    double srtt, rttvar;
    uint32_t peerT; /* the other's last probe's clock, and when it came */
    unsigned long long peerTAt;
    unsigned peerTWait; /* ... and how long it had waited here for the pump */
    uint32_t peerRxAge; /* what the other last said: ms since it heard from this side */
    unsigned long long peerRxAgeAt;
    /* in: packets the callback queued; replays (unsealed: the tests' window), types' newest */
    Dgram* ring;
    int ringHead, ringN;
    unsigned ringDropped;
    uint64_t rxTop, rxSeen; /* (unsealed only: as online_seal_pc.c's window) */
    uint64_t typeNewest[PORT_LINE_KEYS]; /* (port/online_line.h; the part off: by the outer type alone) */
    uint64_t outerNewest[256];           /* (for the log: what the outer type alone would have thrown away) */
    unsigned late, lateOuter;
    unsigned long long there;            /* what went up to then has come there, some of it */
    Frag* frag;
    /* candidates found (the callback's), its state */
    char cand[CANDS][JUICE_MAX_CANDIDATE_SDP_STRING_LEN];
    int candN, gathered, jstate;
    /* out: this pump's messages, packed; the unsealed count; the pieces' id */
    uint8_t tx[PORT_ICE_MTU];
    size_t txLen;
    /* messages as what changed in them (port/online_delta.h): to a game that takes them */
    PortDelta* delta;
    int deltaOn;
    int txMark[32], txMarks;    /* those in tx that the other side keeps */
    uint64_t wentCount;         /* the last packet's */
    uint64_t cameTop, cameSeen; /* the packets that came: the newest, and a bit for each of the 64 before it */
    uint8_t missed, peerMissed; /* messages whose earlier one wasn't here; the other side's count of them */
    uint64_t txCount;
    uint32_t fragId;
    Delayed* delayed;
    int delayedN;
    /* counts, for the log */
    unsigned tries, ups, fallbacks, pktOut, pktIn, pktBad;
    unsigned long long bytesOut, bytesIn; /* the packets' own headers too (UDP_HEAD) */
} Slot;

enum { STARTED, START_RUNS, START_FAILED };

static struct {
    int on, host, sealed;
    int route; /* the hidden route (PORT_ONL_ROUTE, as the session began) */
    PortNameLook* look; /* the STUN server's name, looked up: as the session begins, as a link is made again (another
                           network, perhaps), and before a try while there is none */
    unsigned long long lookAt;
    char stunAddr[64];
    int rules; /* a bad line's rules (PORT_ONL_NET, as the session began) */
    PortIceHooks hooks;
    unsigned frame;
    Slot slot[PORT_ICE_LINKS];
    char stunHost[128];
    uint16_t stunPort;
    char bind[64];
    /* the tests' faults ($TTYD_SYNC_UDP_FAULTS) */
    int dropPct, dupPct, delayMin, delayMax, noCand;
    long bhFrom, bhTo;
    long bhUpAfter, bhUpLen;            /* blackhole_up:<ms>-<ms>: that long after the first link up, for so long */
    volatile unsigned long long now, firstUpAt; /* (the game's clock at its last tick; the first link up, 0 none) */
    uint64_t rng;
    PortNetLine line; /* a line in netshape.py's words (port/online_faults.h) */
} I;

static void say(const char* fmt, ...) {
    char line[320];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    if (I.hooks.log != NULL) {
        I.hooks.log(line);
    }
}

static Slot* slotAt(int link) {
    return I.on && link >= 0 && link < PORT_ICE_LINKS ? &I.slot[link] : NULL;
}

static uint32_t rnd(void) {
    I.rng ^= I.rng << 13;
    I.rng ^= I.rng >> 7;
    I.rng ^= I.rng << 17;
    return (uint32_t)(I.rng >> 11);
}

static void put64(uint8_t* p, uint64_t v) {
    int i;
    for (i = 0; i < 8; i++) {
        p[i] = (uint8_t)(v >> (8 * i));
    }
}

static uint64_t get64(const uint8_t* p) {
    uint64_t v = 0;
    int i;
    for (i = 0; i < 8; i++) {
        v |= (uint64_t)p[i] << (8 * i);
    }
    return v;
}

static void put32(uint8_t* p, uint32_t v) {
    memcpy(p, &v, 4); /* (little-endian on every platform played on, as the rest of the wire) */
}

static uint32_t get32(const uint8_t* p) {
    uint32_t v;
    memcpy(&v, p, 4);
    return v;
}

/* ---- libjuice's thread: these four only, under the lock ---- */

static void onState(juice_agent_t* a, juice_state_t state, void* user) {
    Slot* s = (Slot*)user;
    LOCK();
    if (a == s->live) {
        s->jstate = (int)state;
    }
    UNLOCK();
}

static void onCandidate(juice_agent_t* a, const char* sdp, void* user) {
    Slot* s = (Slot*)user;
    LOCK();
    if (a == s->live && s->candN < CANDS) {
        snprintf(s->cand[s->candN++], sizeof(s->cand[0]), "%s", sdp);
    }
    UNLOCK();
}

static void onGathered(juice_agent_t* a, void* user) {
    Slot* s = (Slot*)user;
    LOCK();
    if (a == s->live) {
        s->gathered = 1;
    }
    UNLOCK();
}

static void onRecv(juice_agent_t* a, const char* data, size_t size, void* user) {
    Slot* s = (Slot*)user;
    if (size == 0 || size > DGRAM_MAX) {
        return;
    }
    LOCK();
    if (a != s->live) {
        UNLOCK();
        return;
    }
    if (s->ring != NULL && s->ringN == RING) {
        s->ringHead = (s->ringHead + 1) % RING; /* (the game's pump stopped a while: the oldest as lost on the way) */
        s->ringN--;
        s->ringDropped++;
    }
    if (s->ring != NULL) {
        Dgram* d = &s->ring[(s->ringHead + s->ringN++) % RING];
        d->len = (uint16_t)size;
        d->at = ssNetMs();
        memcpy(d->d, data, size);
    }
    UNLOCK();
}

/* libjuice's warnings, their addresses out (anything of digits, letters a-f, dots and colons with two dots or colons
   in it): a log goes into reports */
static void juiceLog(juice_log_level_t level, const char* message) {
    char line[256];
    size_t i = 0, n = 0;
    (void)level;
    if (strstr(message, "username") != NULL || strstr(message, "password") != NULL) {
        return; /* (nor any name or password of a connection's) */
    }
    while (message[i] != '\0' && n + 8 < sizeof(line)) {
        size_t k = strspn(message + i, "0123456789abcdefABCDEF.:"), j, marks = 0;
        for (j = 0; j < k; j++) {
            marks += message[i + j] == '.' || message[i + j] == ':';
        }
        if (marks >= 2) {
            memcpy(line + n, "(addr)", 6);
            n += 6;
            i += k;
        } else {
            do {
                line[n++] = message[i++];
            } while (k > 0 && --k > 0 && n + 8 < sizeof(line));
        }
    }
    line[n] = '\0';
    printf("[sync] juice: %s\n", line);
    fflush(stdout);
}

/* ---- the faults (tests) ---- */

static void readFaults(void) {
    const char* v = getenv("TTYD_SYNC_UDP_FAULTS");
    const char* p = v;
    I.dropPct = I.dupPct = I.delayMin = I.delayMax = I.noCand = 0;
    I.bhFrom = I.bhTo = I.bhUpAfter = -1;
    I.bhUpLen = 0;
    while (p != NULL && *p != '\0') {
        if (strncmp(p, "drop:", 5) == 0) {
            I.dropPct = atoi(p + 5);
        } else if (strncmp(p, "dup:", 4) == 0) {
            I.dupPct = atoi(p + 4);
        } else if (strncmp(p, "delay:", 6) == 0) {
            const char* dash = strchr(p + 6, '-');
            I.delayMin = atoi(p + 6);
            I.delayMax = dash != NULL && (strchr(p + 6, ',') == NULL || dash < strchr(p + 6, ',')) ? atoi(dash + 1)
                                                                                                   : I.delayMin;
        } else if (strncmp(p, "blackhole_at:", 13) == 0) {
            const char* dash = strchr(p + 13, '-');
            I.bhFrom = atol(p + 13);
            I.bhTo = dash != NULL && (strchr(p + 13, ',') == NULL || dash < strchr(p + 13, ',')) ? atol(dash + 1)
                                                                                                 : 0x7FFFFFFFL;
        } else if (strncmp(p, "blackhole_up:", 13) == 0) {
            /* (wall-clock, from the first direct link up: a frame window missed it in fast tests, before the link was
               up or shorter than QUIET_MS) */
            const char* dash = strchr(p + 13, '-');
            I.bhUpAfter = atol(p + 13);
            I.bhUpLen = dash != NULL && (strchr(p + 13, ',') == NULL || dash < strchr(p + 13, ',')) ? atol(dash + 1)
                                                                                                    : 4000L;
        } else if (strncmp(p, "nocand", 6) == 0) {
            I.noCand = 1;
        } else {
            char rule[64];
            snprintf(rule, sizeof(rule), "%.*s", (int)strcspn(p, ","), p);
            if (!portNetLineRule(&I.line, rule)) {
                say("net: direct: test faults: no such rule: %s", rule);
            } else if (I.line.seeded) {
                I.rng = (I.line.rng ^ (I.host ? 0x51ull : 0xA7ull)) | 1ull;
            }
        }
        p = strchr(p, ',');
        if (p != NULL) {
            p++;
        }
    }
    I.line.rng ^= I.rng; /* (each side its own) */
    if (v != NULL && *v != '\0') {
        say("net: direct: test faults: %s", v);
    }
}

static int blackholed(void) {
    const unsigned long long up = I.firstUpAt, now = I.now;
    if (I.bhUpAfter >= 0 && up != 0 && now >= up + (unsigned long long)I.bhUpAfter &&
        now < up + (unsigned long long)I.bhUpAfter + (unsigned long long)I.bhUpLen) {
        return 1;
    }
    return I.bhFrom >= 0 && (long)I.frame >= I.bhFrom && (long)I.frame < I.bhTo;
}

static void juiceOut(Slot* s, const uint8_t* p, size_t n) {
    if (s->agent != NULL && juice_send(s->agent, (const char*)p, n) == JUICE_ERR_SUCCESS) {
        s->pktOut++;
        s->bytesOut += n + UDP_HEAD;
        portBytesPacket(s->player, 1, n + UDP_HEAD);
    }
}

static int delayOne(Slot* s, const uint8_t* p, size_t n, unsigned long long due) {
    Delayed* d;
    if (s->delayed == NULL || s->delayedN >= DELAYED || n > sizeof(s->delayed[0].d)) {
        return 0;
    }
    d = &s->delayed[s->delayedN++];
    d->due = due;
    d->len = (uint16_t)n;
    memcpy(d->d, p, n);
    return 1;
}

/* a sealed packet onto the wire, through the faults */
static void faultsOut(Slot* s, const uint8_t* p, size_t n, unsigned long long now) {
    int copies = 1, c;
    if (blackholed() || (I.dropPct > 0 && (int)(rnd() % 100) < I.dropPct)) {
        return;
    }
    if (I.line.rules > 0) {
        unsigned long long due[2];
        copies = portNetLinePacket(&I.line, now, n, due);
        for (c = 0; c < copies; c++) {
            if (due[c] <= now || !delayOne(s, p, n, due[c])) {
                juiceOut(s, p, n);
            }
        }
        return;
    }
    if (I.dupPct > 0 && (int)(rnd() % 100) < I.dupPct) {
        copies = 2;
    }
    for (c = 0; c < copies; c++) {
        const int span = I.delayMax - I.delayMin;
        if (I.delayMax <= 0 ||
            !delayOne(s, p, n, now + (unsigned long long)(I.delayMin + (span > 0 ? (int)(rnd() % (unsigned)(span + 1)) : 0)))) {
            juiceOut(s, p, n);
        }
    }
}

static void delayedOut(Slot* s, unsigned long long now) {
    int i = 0;
    while (i < s->delayedN) {
        if (s->delayed[i].due <= now) {
            juiceOut(s, s->delayed[i].d, s->delayed[i].len);
            s->delayed[i] = s->delayed[--s->delayedN]; /* (any order: they reorder anyway) */
        } else {
            i++;
        }
    }
}

/* ---- packets ---- */

static int linkOfSlot(const Slot* s) {
    return (int)(s - I.slot);
}

/* one packet's plain bytes sealed and sent */
static int wire(Slot* s, const uint8_t* plain, size_t n) {
    uint8_t pkt[PORT_ICE_MTU + PORT_SEAL_COUNT + PORT_SEAL_TAG + 16];
    size_t m;
    if (s->agent == NULL || n == 0 || n > PORT_ICE_MTU) {
        return 0;
    }
    if (I.sealed) {
        m = portSealAt(linkOfSlot(s), PORT_SEAL_PACKET, plain, n, pkt);
        if (m == 0) {
            return 0;
        }
    } else {
        put64(pkt, s->txCount++); /* (the stand-in relay's tests: unsealed, counted as sealed ones are) */
        memcpy(pkt + 8, plain, n);
        m = n + 8;
    }
    s->wentCount = get64(pkt);
    faultsOut(s, pkt, m, ssNetMs());
    return 1;
}

/* a probe's bytes: 17 for 0.7.0's, 19, or PROBE_MOST to a game that takes messages as what changed in them */
static size_t probePut(Slot* s, uint8_t* b, unsigned long long now) {
    const uint32_t t = (uint32_t)now | 1u;
    b[0] = K_PROBE;
    put32(b + 1, t);
    put32(b + 5, s->peerT);
    put32(b + 9, s->peerT != 0 ? (uint32_t)(now - s->peerTAt) : 0u);
    put32(b + 13, s->heard ? (uint32_t)(now - s->cameAt < 60000 ? now - s->cameAt : 60000) : 60000u);
    b[17] = (uint8_t)s->lossPct; /* (0.7.0 reads the first 17) */
    b[18] = (uint8_t)(s->peerTWait < 255 ? s->peerTWait : 255);
    s->lastProbe = now;
    if (!s->deltaOn || !s->heard) {
        return s->able || I.rules ? 19 : 17;
    }
    put64(b + 19, s->cameTop);
    put64(b + 27, s->cameSeen);
    b[35] = s->missed;
    return PROBE_MOST;
}

/* this pump's messages with less around them (K_LESS), to a game that takes them as what changed: a probe's length and the
   probe, when one is due soon anyway (each of its own costs 52 bytes of heads), then the messages, each with a length of
   one byte, or two (the low seven bits | 128, the rest). Never longer than they were: 5 bytes each */
static size_t lessPut(Slot* s, uint8_t* b) {
    const unsigned long long now = ssNetMs();
    size_t at = 1, n = 2, k = 0;
    b[0] = K_LESS;
    while (at < s->txLen) {
        const uint32_t len = get32(s->tx + at);
        k += (len < 128 ? 1 : 2) + len;
        at += 4 + len;
    }
    b[1] = 0;
    if (s->phase == UP && now - s->lastProbe >= PROBE_RIDE_MS && n + PROBE_MOST + k <= PORT_ICE_MTU) {
        b[1] = (uint8_t)probePut(s, b + n, now);
        n += b[1];
    }
    for (at = 1; at < s->txLen;) {
        const uint32_t len = get32(s->tx + at);
        if (len < 128) {
            b[n++] = (uint8_t)len;
        } else {
            b[n++] = (uint8_t)(len | 128);
            b[n++] = (uint8_t)(len >> 7);
        }
        memcpy(b + n, s->tx + at + 4, len);
        n += len;
        at += 4 + len;
    }
    return n;
}

static void txFlush(Slot* s) {
    uint8_t b[PORT_ICE_MTU];
    const uint8_t* p = s->tx;
    size_t n = s->txLen;
    if (n > 1 && s->deltaOn) {
        n = lessPut(s, b);
        p = b;
    }
    if (n > 1 && wire(s, p, n)) {
        int i;
        for (i = 0; i < s->txMarks; i++) {
            portDeltaWent(s->delta, s->txMark[i], s->wentCount, s->wentCount);
        }
    }
    s->txLen = 0;
    s->txMarks = 0;
}

static void probe(Slot* s, unsigned long long now) {
    uint8_t b[PROBE_MOST];
    const size_t n = probePut(s, b, now);
    wire(s, b, n);
}

static void rttSample(Slot* s, double r) {
    if (!s->hasRtt) {
        s->srtt = r;
        s->rttvar = r / 2;
        s->hasRtt = 1;
        return;
    }
    s->rttvar = 0.75 * s->rttvar + 0.25 * (s->srtt > r ? s->srtt - r : r - s->srtt);
    s->srtt = 0.875 * s->srtt + 0.125 * r;
}

/* unreliable messages: the latest of each player, kind and controller wins (a late one, older than one taken, is let
   go: UDP reorders); the reliable layer's own and the pings always pass (its numbers order them), and a list of NPCs with
   a number of its own (its reader orders those) */
static int lateUnreliable(Slot* s, int type, const uint8_t* p, size_t n, uint64_t count) {
    const unsigned key = portLineKey(type, p, n);
    int late, outer;
    if (key == 0 || portLineNumbered(type, p, n)) {
        return 0;
    }
    outer = count < s->outerNewest[type & 255];
    if (!outer) {
        s->outerNewest[type & 255] = count;
    }
    late = I.rules ? portLineLate(s->typeNewest, key, count) : outer;
    s->late += late;
    s->lateOuter += outer && !late;
    return late;
}

/* a whole message in (its [u32 length][u8 type] first); 0 when the slot ended meanwhile */
static int message(Slot* s, const uint8_t* m, size_t n, uint64_t count) {
    const unsigned epoch = s->epoch;
    uint32_t len;
    if (n < 5) {
        return 1;
    }
    len = get32(m);
    if (len == 0 || len != n - 4) {
        s->pktBad++;
        return 1;
    }
    if (m[4] == SS_MSG_DELTA) {
        static uint8_t whole[4 + PORT_DELTA_MOST];
        int missed = 0;
        size_t k;
        if (s->delta == NULL) {
            s->delta = portDeltaNew(); /* (a game that sends its own whole still takes them) */
        }
        k = portDeltaTake(s->delta, m + 5, len - 1, whole + 4, PORT_DELTA_MOST, &missed);
        s->missed += (uint8_t)missed;
        if (k == 0 || whole[4] == SS_MSG_DELTA) {
            return 1; /* (as if it had been lost) */
        }
        put32(whole, (uint32_t)k);
        portBytesMessage(s->player, 0, whole, k + 4, n);
        if (!lateUnreliable(s, whole[4], whole + 5, k - 1, count) && I.hooks.deliver != NULL) {
            I.hooks.deliver(linkOfSlot(s), whole[4], whole + 5, k - 1);
        }
        return s->epoch == epoch;
    }
    portBytesMessage(s->player, 0, m, n, n);
    if (lateUnreliable(s, m[4], m + 5, len - 1, count)) {
        return 1;
    }
    if (I.hooks.deliver != NULL) {
        I.hooks.deliver(linkOfSlot(s), m[4], m + 5, len - 1);
    }
    return s->epoch == epoch;
}

static void fragIn(Slot* s, const uint8_t* p, size_t n, uint64_t count, unsigned long long now) {
    uint32_t id;
    uint16_t idx, cnt;
    Frag* f = NULL;
    int i, oldest = 0;
    if (n < 9 || s->frag == NULL) {
        return;
    }
    id = get32(p + 1);
    memcpy(&idx, p + 5, 2);
    memcpy(&cnt, p + 7, 2);
    p += 9;
    n -= 9;
    if (id == 0 || cnt < 2 || cnt > 32 || idx >= cnt || n > FRAG_DATA || (idx + 1 < cnt && n != FRAG_DATA) ||
        (size_t)cnt * FRAG_DATA > sizeof(s->frag[0].buf)) {
        s->pktBad++;
        return;
    }
    for (i = 0; i < FRAG_SLOTS; i++) {
        Frag* g = &s->frag[i];
        if (g->id != 0 && now - g->at > FRAG_MS) {
            g->id = 0; /* (its rest lost: the reliable layer sends it again, an unreliable one is newer by now) */
        }
        if (g->id == id) {
            f = g;
        }
    }
    if (f == NULL) {
        /* a free place, or the one waiting the longest */
        for (i = 0; i < FRAG_SLOTS; i++) {
            if (s->frag[i].id == 0) {
                oldest = i;
                break;
            }
            if (s->frag[i].at < s->frag[oldest].at) {
                oldest = i;
            }
        }
        f = &s->frag[oldest];
        f->id = id;
        f->count = cnt;
        f->have = 0;
        f->lastLen = 0;
        f->newest = 0;
        f->at = now;
    }
    if (f->count != cnt || (f->have >> idx & 1u)) {
        return;
    }
    memcpy(f->buf + (size_t)idx * FRAG_DATA, p, n);
    f->have |= 1u << idx;
    if (idx + 1 == cnt) {
        f->lastLen = n;
    }
    if (count > f->newest) {
        f->newest = count;
    }
    if (f->have == (cnt == 32 ? 0xFFFFFFFFu : (1u << cnt) - 1u)) {
        const size_t total = (size_t)(cnt - 1) * FRAG_DATA + f->lastLen;
        f->id = 0;
        message(s, f->buf, total, f->newest);
    }
}

/* the tests' stand-in (unsealed): online_seal_pc.c's window, here */
static int unsealedFresh(Slot* s, uint64_t count) {
    if (count < s->rxTop) {
        const uint64_t back = s->rxTop - 1 - count;
        if (back >= PORT_SEAL_WINDOW || (s->rxSeen >> back & 1ull)) {
            return 0;
        }
        s->rxSeen |= 1ull << back;
        return 1;
    }
    {
        const uint64_t up = count + 1 - s->rxTop;
        s->rxSeen = (up >= PORT_SEAL_WINDOW ? 0ull : s->rxSeen << up) | 1ull;
        s->rxTop = count + 1;
    }
    return 1;
}

static void probeIn(Slot* s, const uint8_t* plain, size_t m, unsigned long long now, unsigned waited) {
    if (m < 17) {
        return;
    }
    const uint32_t t = get32(plain + 1), echo = get32(plain + 5), held = get32(plain + 9);
    s->peerT = t;
    s->peerTAt = now;
    s->peerTWait = waited;
    s->peerRxAge = get32(plain + 13);
    s->peerRxAgeAt = now;
    if (m >= 36) {
        if (plain[35] != s->peerMissed) {
            s->peerMissed = plain[35];
            portDeltaForget(s->delta, now, (s->hasRtt ? (unsigned)(s->srtt + 4.0 * s->rttvar) : 300u) + 200u);
        }
        portDeltaThere(s->delta, get64(plain + 19), get64(plain + 27));
    }
    if (echo != 0) {
        const uint32_t r = (uint32_t)now - echo - held;
        if (r < 10000u) {
            rttSample(s, (double)r);
            if (m >= 19 && (s->able || I.rules) && plain[18] < 255) {
                /* (the line's own round trip: a busy game reads late at either end, and that isn't a full
                   line. 40 ms of it took a far line for one) */
                const int own = (int)waited + plain[18];
                s->lossThere = plain[17];
                portLineFullRtt(&s->full, (int)r > own ? (int)r - own : 0, plain[17], now);
            }
        }
    }
    {
        /* (from when this answer came, not from when a game that stood still read it: the mark was too late
           by that much, and presses sent into an outage counted as there) */
        const unsigned long long back =
            (unsigned long long)s->peerRxAge + waited + (s->hasRtt ? (unsigned)s->srtt : 300u);
        if (s->peerRxAge < 60000u && now > back && now - back > s->there) {
            s->there = now - back;
        }
    }
}

/* K_LESS: a probe, then messages, each made as K_MSGS has them. 0: the way was stopped meanwhile */
static int lessIn(Slot* s, const uint8_t* plain, size_t m, uint64_t count, unsigned long long now, unsigned waited) {
    uint8_t whole[4 + DGRAM_MAX];
    size_t at = 2;
    if (m < 2 || plain[1] > m - 2) {
        s->pktBad++;
        return 1;
    }
    if (plain[1] != 0) {
        if (plain[2] == K_PROBE) {
            probeIn(s, plain + 2, plain[1], now, waited);
        }
        at += plain[1];
    }
    while (at < m) {
        uint32_t len = plain[at++];
        if (len >= 128) {
            if (at == m) {
                s->pktBad++;
                break;
            }
            len = (len & 127u) | (uint32_t)plain[at++] << 7;
        }
        if (len == 0 || len > m - at) {
            s->pktBad++;
            break;
        }
        put32(whole, len);
        memcpy(whole + 4, plain + at, len);
        if (!message(s, whole, len + 4, count)) {
            return 0;
        }
        at += len;
    }
    return 1;
}

static void packetIn(Slot* s, const uint8_t* d, size_t n, unsigned long long now, unsigned waited) {
    uint8_t plain[DGRAM_MAX];
    size_t m = 0, at;
    uint64_t count;
    if (blackholed() || n < 8 + 1) {
        return;
    }
    count = get64(d);
    if (I.sealed) {
        if (n > sizeof(plain) || !portOpenAt(linkOfSlot(s), PORT_SEAL_PACKET, d, n, plain, &m) || m == 0) {
            s->pktBad++; /* (changed on the way, a repeat, another key: never taken) */
            return;
        }
    } else {
        if (!unsealedFresh(s, count)) {
            return;
        }
        m = n - 8;
        memcpy(plain, d + 8, m);
    }
    s->pktIn++;
    if (s->cameTop == 0 && s->cameSeen == 0) {
        s->cameTop = count;
    } else if (count > s->cameTop) {
        const uint64_t up = count - s->cameTop;
        s->cameSeen = (up >= 64 ? 0 : s->cameSeen << up) | (up <= 64 ? 1ull << (up - 1) : 0);
        s->cameTop = count;
    } else if (count < s->cameTop && s->cameTop - 1 - count < 64) {
        s->cameSeen |= 1ull << (s->cameTop - 1 - count);
    }
    s->bytesIn += n + UDP_HEAD;
    portBytesPacket(s->player, 0, n + UDP_HEAD);
    portNetFeelPacket(portNetFeel(), now, s->player, count); /* (loss: counted from the packets' own numbers) */
    s->heard = 1;
    s->lastRx = now;
    s->cameAt = now - waited > s->cameAt ? now - waited : s->cameAt;
    s->lossPkts++;
    s->newest = count > s->newest ? count : s->newest;
    if (now - s->lossAt >= 2000ull) {
        const uint64_t went = s->newest - s->lossTop;
        s->lossPct = s->lossAt == 0 || went < 20 || s->lossPkts >= went ? 0 : (int)(100 - s->lossPkts * 100ull / went);
        s->lossTop = s->newest;
        s->lossPkts = 0;
        s->lossAt = now;
    }
    switch (plain[0]) {
        case K_MSGS:
            at = 1;
            while (m - at >= 5) {
                const uint32_t len = get32(plain + at);
                if (len == 0 || len > m - at - 4) {
                    s->pktBad++;
                    break;
                }
                if (!message(s, plain + at, len + 4, count)) {
                    return;
                }
                at += 4 + len;
            }
            break;
        case K_LESS:
            if (!lessIn(s, plain, m, count, now, waited)) {
                return;
            }
            break;
        case K_FRAG:
            fragIn(s, plain, m, count, now);
            break;
        case K_PROBE:
            probeIn(s, plain, m, now, waited);
            break;
        default:
            s->pktBad++;
            break;
    }
}

/* ---- tries ---- */

static void sigWord(int link, int op, int yes, uint32_t ask) {
    PortIceSig h;
    memset(&h, 0, sizeof(h));
    h.gen = ask;
    h.op = (uint8_t)op;
    h.spare[0] = (uint8_t)(yes != 0);
    if (I.hooks.signal != NULL) {
        I.hooks.signal(link, &h, sizeof(h));
    }
}

/* Both players' yes to a direct way, for the room as it is at this moment. The host: its own choice, and that player's
   yes to the very word that says what the room is now. One who hasn't said (its word is on its way, or its game never
   says) is no yes. A player: its own choice (the host's yes is its offer; by the host's word on this link, not one from
   before it: a host that never says one has no friends' room). */
static int bothSay(const Slot* s) {
    if (!portIceWanted()) {
        return 0;
    }
    return I.host ? s->peerSays == 2 && s->saidRoom == portDirectRoomPrivate() + 1 : s->hostSaid || !portDirectRoomPrivate();
}

/* ... and this direct try began with it: not under an earlier word of the room */
static int directStands(const Slot* s) {
    return s->askTry == s->ask && bothSay(s);
}

int portIceMayGo(int link, const uint8_t* p, size_t n) {
    const Slot* s = slotAt(link);
    PortIceSig h;
    if (n <= sizeof(h)) {
        return 1; /* (a word alone: no address, nothing of a try's) */
    }
    memcpy(&h, p, sizeof(h));
    if (s == NULL || s->phase == IDLE || h.gen != s->gen) {
        return 0;
    }
    return s->hidden ? 1 : directStands(s) ? 2 : 0;
}

int portIceTakenBack(int link) {
    const Slot* s = slotAt(link);
    if (!portIceWanted()) {
        return 1;
    }
    /* (a yes not known any more, a link made anew, wasn't taken back) */
    return I.host ? s != NULL && (s->peerSays == 1 || (s->saidRoom != 0 && s->saidRoom != portDirectRoomPrivate() + 1)) : 0;
}

static int sSoon; /* endTry's: made again at once, and the other game told so */

static void sig(int link, int op, uint32_t gen, const char* text) {
    uint8_t buf[sizeof(PortIceSig) + JUICE_MAX_SDP_STRING_LEN];
    PortIceSig h;
    const size_t n = text != NULL ? strlen(text) : 0;
    const Slot* s = &I.slot[link];
    if (I.hooks.signal == NULL || n > JUICE_MAX_SDP_STRING_LEN) {
        return;
    }
    /* Every line of a try is made here, on both sides: one of a direct try (its candidates are this computer's
       addresses) only while both yeses stand. It is kept until acknowledged, so whether it goes is asked anew each time
       it does: portIceMayGo. The try itself is ended by the next portIceTick. */
    if (!s->hidden && op != PORT_ICE_NO && op != PORT_ICE_DOWN && !directStands(s)) {
        return;
    }
    memset(&h, 0, sizeof(h));
    h.op = (uint8_t)op;
    h.gen = gen;
    if (op == PORT_ICE_OFFER || op == PORT_ICE_NO || op == PORT_ICE_DOWN) {
        h.spare[0] = (uint8_t)(s->hidden != 0);
        h.spare[1] = (uint8_t)(sSoon != 0);
    }
    memcpy(buf, &h, sizeof(h));
    if (n > 0) {
        memcpy(buf + sizeof(h), text, n);
    }
    I.hooks.signal(link, buf, sizeof(h) + n);
}

/* ---- the slow steps, on a thread of their own, in the order asked: so an agent is let go only after its start ---- */

typedef struct Job {
    juice_agent_t* agent;
    Slot* slot; /* START_RUNS there: its sockets opened; NULL: let go */
    struct Job* next;
} Job;
static Job *sJobs, **sJobsEnd = &sJobs; /* (under the lock) */
static int sWorker;                     /* 1 it runs */

static void jobDo(Job* j) {
    if (j->slot == NULL) {
        juice_destroy(j->agent);
    } else {
        const int ok = juice_gather_candidates(j->agent) == JUICE_ERR_SUCCESS;
        LOCK();
        if (j->slot->live == j->agent) {
            j->slot->starting = ok ? STARTED : START_FAILED;
        }
        UNLOCK();
    }
    free(j);
}

static void workerLoop(void) {
    for (;;) {
        Job* j;
        LOCK();
        while (sJobs == NULL) {
            WAIT();
        }
        j = sJobs;
        sJobs = j->next;
        if (sJobs == NULL) {
            sJobsEnd = &sJobs;
        }
        UNLOCK();
        jobDo(j);
    }
}

#ifdef _WIN32
static DWORD WINAPI workerMain(LPVOID arg) {
    (void)arg;
    workerLoop();
    return 0;
}
#else
static void* workerMain(void* arg) {
    (void)arg;
    workerLoop();
    return NULL;
}
#endif

static void job(juice_agent_t* agent, Slot* slot) {
    Job* j = (Job*)malloc(sizeof(*j));
    if (j == NULL) {
        return; /* (no memory: the agent stays as it is) */
    }
    j->agent = agent;
    j->slot = slot;
    j->next = NULL;
    if (!sWorker) {
#ifdef _WIN32
        HANDLE t = CreateThread(NULL, 0, workerMain, NULL, 0, NULL);
        if (t != NULL) {
            CloseHandle(t);
            sWorker = 1;
        }
#else
        pthread_t t;
        if (pthread_create(&t, NULL, workerMain, NULL) == 0) {
            pthread_detach(t);
            sWorker = 1;
        }
#endif
    }
    if (!sWorker) {
        jobDo(j); /* (no thread to be had: here) */
        return;
    }
    LOCK();
    *sJobsEnd = j;
    sJobsEnd = &j->next;
    WAKE();
    UNLOCK();
}

static int startOf(Slot* s) {
    int r;
    LOCK();
    r = s->starting;
    UNLOCK();
    return r;
}

/* the agent let go; its callbacks count no more from here on */
static void dropAgent(Slot* s) {
    juice_agent_t* a = s->agent;
    s->agent = NULL;
    s->epoch++;
    LOCK();
    s->live = NULL;
    s->starting = STARTED;
    s->ringN = s->ringHead = 0;
    s->candN = s->gathered = s->jstate = 0;
    UNLOCK();
    if (a != NULL) {
        job(a, NULL);
    }
    s->earlyWaits = 0;
    free(s->earlySdp);
    s->earlySdp = NULL;
    s->phase = IDLE;
    if (I.hooks.over != NULL) {
        I.hooks.over(linkOfSlot(s));
    }
    s->remoteSet = s->doneSent = s->heard = 0;
    s->txLen = 0;
    s->delayedN = 0;
    if (s->frag != NULL) {
        int i;
        for (i = 0; i < FRAG_SLOTS; i++) {
            s->frag[i].id = 0;
        }
    }
}

static int makeAgent(Slot* s, int hidden) {
    juice_config_t c;
    juice_turn_server_t turn;
    PortTurnServer server;
    if (hidden && !portTurnGet(&server)) {
        return 0;
    }
    if (s->ring == NULL) {
        s->ring = (Dgram*)malloc(sizeof(Dgram) * RING);
        s->frag = (Frag*)calloc(FRAG_SLOTS, sizeof(Frag));
        s->delayed = (Delayed*)malloc(sizeof(Delayed) * DELAYED);
        if (s->ring == NULL || s->frag == NULL || s->delayed == NULL) {
            free(s->ring);
            free(s->frag);
            free(s->delayed);
            s->ring = NULL;
            s->frag = NULL;
            s->delayed = NULL;
            return 0;
        }
    }
    memset(&c, 0, sizeof(c));
    c.concurrency_mode = JUICE_CONCURRENCY_MODE_POLL;
    c.stun_server_host = I.stunAddr[0] != '\0' ? I.stunAddr : NULL; /* (a number: portNameLookStart) */
    c.stun_server_port = I.stunPort;
    c.bind_address = I.bind[0] != '\0' ? I.bind : NULL;
    if (hidden) {
        memset(&turn, 0, sizeof(turn));
        turn.host = server.addr;
        turn.port = server.port;
        turn.username = server.user;
        turn.password = server.pass;
        c.turn_servers = &turn;
        c.turn_servers_count = 1;
        c.stun_server_host = NULL;
    }
    c.cb_state_changed = onState;
    c.cb_candidate = onCandidate;
    c.cb_gathering_done = onGathered;
    c.cb_recv = onRecv;
    c.user_ptr = s;
    LOCK();
    s->ringN = s->ringHead = 0;
    s->candN = s->gathered = s->jstate = 0;
    UNLOCK();
    s->agent = juice_create(&c);
    s->epoch++;
    if (hidden && s->agent != NULL && juice_set_relay_only(s->agent) != JUICE_ERR_SUCCESS) {
        juice_destroy(s->agent); /* (never one that would show this computer's address) */
        s->agent = NULL;
    }
    s->hidden = hidden;
    s->cred = hidden ? server.serial : 0;
    s->port = hidden ? server.port : 0;
    s->own = 0;
    portLineFullReset(&s->full);
    s->lossTop = s->newest;
    s->lossPkts = 0;
    s->lossAt = 0;
    s->lossPct = 0;
    s->lossThere = 100; /* (not told yet) */
    s->heard = s->remoteSet = s->doneSent = 0;
    s->hasRtt = 0;
    s->peerT = 0;
    s->peerRxAge = 0;
    s->peerRxAgeAt = 0;
    return s->agent != NULL;
}

static const char* wayName(const Slot* s) {
    return s->hidden ? "hidden route" : "direct connection";
}

static unsigned long long backoff(int fails) {
    return fails <= 1 ? 20000ull : fails == 2 ? 60000ull : fails == 3 ? 120000ull : 300000ull;
}

/* the next hidden try, after one that didn't come up (or went) */
static unsigned long long hiddenWait(int fails) {
    return fails <= 1 ? 2000ull : fails == 2 ? 10000ull : fails == 3 ? 30000ull : 120000ull;
}

/* this try over: the relay's again (what wasn't acknowledged sent there, when the way was in use) */
static void endTry(Slot* s, const char* why, int tell, unsigned long long now) {
    const int link = linkOfSlot(s);
    const int wasUp = s->phase == UP, hidden = s->hidden, soon = sSoon;
    const uint32_t gen = s->gen;
    if (s->phase == IDLE) {
        sSoon = 0;
        return;
    }
    dropAgent(s); /* (first: what goes from here on goes by the relay, the DOWN too) */
    s->quietSaid = 0;
    if (wasUp) {
        s->fallbacks++;
        s->upMs += now - s->upAt;
        if (now - s->upAt > GOOD_WHILE_MS) {
            s->fails = 0; /* (it worked a good while: the next try soon) */
            s->hiddenFails = 0;
        }
        say("net: the %s to player %d went (%s): back on the relay, nothing lost", wayName(s), s->player, why);
        if (I.hooks.fellBack != NULL) {
            I.hooks.fellBack(link);
        }
    } else {
        say("net: no %s to player %d (%s): the relay carries the game", wayName(s), s->player, why);
    }
    if (tell) {
        sig(link, PORT_ICE_DOWN, gen, NULL);
    }
    sSoon = 0;
    if (hidden) {
        if (!soon) {
            portTurnAgain(); /* (the relay asked before the next one) */
        }
        s->hiddenFails += !soon;
        s->nextHidden = now + (soon ? AGAIN_MS : hiddenWait(s->hiddenFails));
        if (s->nextTry < now + LOST_AGAIN_MS) {
            s->nextTry = now + LOST_AGAIN_MS;
        }
        return;
    }
    s->nextHidden = now; /* (direct didn't do: the hidden one) */
    s->fails++;
    s->nextTry = now + (wasUp && s->fails == 1 ? LOST_AGAIN_MS : backoff(s->fails));
}

/* the candidates libjuice found since the last pump, to the other game */
static void sendFound(Slot* s, int link) {
    char found[CANDS][JUICE_MAX_CANDIDATE_SDP_STRING_LEN];
    int n, i, done;
    LOCK();
    n = s->candN;
    memcpy(found, s->cand, sizeof(found[0]) * (size_t)n);
    s->candN = 0;
    done = s->gathered && !s->doneSent;
    UNLOCK();
    for (i = 0; i < n; i++) {
        if (s->hidden) {
            if (strstr(found[i], " typ relay") == NULL) {
                say("net: the hidden route: a candidate that isn't the server's, kept here");
                continue; /* (libjuice gives none: juice_relay_only.h. Never past here either) */
            }
            s->own++;
        }
        sig(link, PORT_ICE_CAND, s->gen, found[i]);
    }
    if (done) {
        s->doneSent = 1;
        sig(link, PORT_ICE_DONE, s->gen, NULL);
    }
}

/* a candidate line's type ("host", "srflx", "prflx", "relay"), for the log (never the address) */
static void typeOf(const char* line, char* out, size_t cap) {
    const char* t = strstr(line, " typ ");
    size_t n = 0;
    if (t == NULL) {
        snprintf(out, cap, "?");
        return;
    }
    t += 5;
    while (t[n] != '\0' && t[n] != ' ' && t[n] != '\r' && t[n] != '\n' && n + 1 < cap) {
        n++;
    }
    snprintf(out, cap, "%.*s", (int)n, t);
}

/* that one couldn't even begin */
static void noTry(Slot* s, int hidden, unsigned long long now) {
    if (hidden) {
        s->hiddenFails++;
        s->nextHidden = now + hiddenWait(s->hiddenFails);
    } else {
        s->fails++;
        s->nextTry = now + backoff(s->fails);
    }
}

/* its sockets opened, on the worker's thread: until that is through nothing else may touch the agent (startGoes) */
static void gather(Slot* s) {
    LOCK();
    s->live = s->agent;
    s->starting = START_RUNS;
    UNLOCK();
    job(s->agent, s);
}

/* each tick: 0 while the start runs, or when it failed; what came for the agent meanwhile is given to it first */
static int startGoes(Slot* s, unsigned long long now) {
    const int start = startOf(s);
    int i;
    if (start == START_FAILED) {
        endTry(s, "no way out of this network", 1, now);
    }
    if (start != STARTED) {
        return 0;
    }
    if (!s->earlyWaits) {
        return 1;
    }
    s->earlyWaits = 0;
    if (s->earlySdp != NULL) {
        const int ok = juice_set_remote_description(s->agent, s->earlySdp) == JUICE_ERR_SUCCESS;
        free(s->earlySdp);
        s->earlySdp = NULL;
        if (!ok) {
            endTry(s, "the player's answer didn't read", 1, now);
            return 0;
        }
    }
    for (i = 0; i < s->earlyN && !I.noCand; i++) {
        juice_add_remote_candidate(s->agent, s->early[i]);
    }
    if (s->earlyDone) {
        juice_set_remote_gathering_done(s->agent);
    }
    s->earlyN = s->earlyDone = 0;
    return 1;
}

static void startTry(Slot* s, int link, int hidden, unsigned long long now) {
    char sdp[JUICE_MAX_SDP_STRING_LEN];
    if (!makeAgent(s, hidden)) {
        noTry(s, hidden, now);
        return;
    }
    s->gen++;
    if (s->gen == 0) {
        s->gen = 1;
    }
    s->tries++;
    s->askTry = s->ask;
    if (juice_get_local_description(s->agent, sdp, sizeof(sdp)) != JUICE_ERR_SUCCESS) {
        dropAgent(s);
        noTry(s, hidden, now);
        return;
    }
    s->phase = TRYING;
    s->startedAt = now;
    say("net: trying a %s to player %d (try %u)", wayName(s), s->player, s->tries);
    sig(link, PORT_ICE_OFFER, s->gen, sdp);
    s->earlyN = s->earlyDone = 0;
    gather(s);
}

/* a player's game: the host's offer taken, answered */
static void answer(Slot* s, int link, uint32_t gen, const char* text, int hidden, unsigned long long now) {
    char sdp[JUICE_MAX_SDP_STRING_LEN];
    s->gen = gen;
    s->askTry = s->ask;
    s->tries++;
    if (!makeAgent(s, hidden) || juice_set_remote_description(s->agent, text) != JUICE_ERR_SUCCESS ||
        juice_get_local_description(s->agent, sdp, sizeof(sdp)) != JUICE_ERR_SUCCESS) {
        dropAgent(s);
        s->hidden = hidden;
        sig(link, PORT_ICE_DOWN, gen, NULL);
        return;
    }
    s->remoteSet = 1;
    s->phase = TRYING;
    s->startedAt = now;
    say("net: trying the %s the host offers (try %u)", wayName(s), s->tries);
    sig(link, PORT_ICE_ANSWER, gen, sdp);
    gather(s);
}

/* the host's hidden offer, kept until this game's own credential is here */
static void offerKept(Slot* s, int link, unsigned long long now) {
    const int ready = !I.route ? -1 : s->able ? portTurnReady() : 0; /* (able: known a moment after the host's hello) */
    if (s->offerAt == 0) {
        return;
    }
    if (ready == 1) {
        s->offerAt = 0;
        answer(s, link, s->offerGen, s->offer, 1, now);
        s->earlyWaits = s->agent != NULL;
    } else if (ready < 0 || now > s->offerAt + ASKED_MS) {
        s->offerAt = 0;
        s->hidden = 1;
        say("net: the host offers the hidden route: this game has none now (the relay it is)");
        sig(link, PORT_ICE_NO, s->offerGen, NULL);
    }
}

/* each tick of a hidden try or way: its server, its credential. 0: over */
static int hiddenGoes(Slot* s, int gathered, unsigned long long now) {
    const int good = portTurnGood(s->cred, now);
    if (good == 0) {
        endTry(s, "its credential is over", 1, now);
        return 0;
    }
    if (s->phase == TRYING && s->own == 0) {
        if (gathered) {
            const unsigned cred = s->cred;
            sSoon = 1;
            endTry(s, "the server refused it", 1, now);
            portTurnRefused(cred);
            return 0;
        }
        if (now - s->startedAt > OWN_MS) {
            const unsigned cred = s->cred;
            const uint16_t port = s->port;
            sSoon = s->hiddenFails == 0; /* (the other port at once; neither: later and later) */
            endTry(s, "the server doesn't answer", 1, now);
            s->hiddenFails += s->hiddenFails == 0;
            portTurnSilent(cred, port);
            return 0;
        }
    }
    if (s->phase == UP && good >= 2 && portTurnReady() == 1 &&
        (good == 3 || I.hooks.calm == NULL || I.hooks.calm())) {
        sSoon = 1;
        endTry(s, "a new credential: made again", 1, now);
        return 0;
    }
    return 1;
}

/* at most one lookup in ten seconds */
static void stunLook(void) {
    const unsigned long long now = ssNetMs();
    if (I.look == NULL && I.stunHost[0] != '\0' && (I.lookAt == 0 || now > I.lookAt + 10000ull)) {
        I.look = portNameLookStart(I.stunHost);
        I.lookAt = now;
    }
}

void portIceBegin(int host, int sealed, const PortIceHooks* hooks) {
    const char* stun = getenv("TTYD_SYNC_STUN");
    const char* bind = getenv("TTYD_SYNC_UDP_BIND");
    const char* seed = getenv("TTYD_SYNC_UDP_SEED");
    int i;
    if (I.on) {
        portIceEnd();
    }
    LOCK(); /* (an agent of the last session may still be calling) */
    memset(&I, 0, sizeof(I));
    UNLOCK();
    I.on = 1;
    I.host = host;
    I.sealed = sealed;
    I.rules = portOnl(PORT_ONL_NET);
    I.route = portOnl(PORT_ONL_ROUTE);
    if (hooks != NULL) {
        I.hooks = *hooks;
    }
    /* Cloudflare's public STUN (free and unlimited, by its terms: its Realtime TURN FAQ); the hidden route has its own
       server (port/online_turn.h) */
    snprintf(I.stunHost, sizeof(I.stunHost), "%s", "stun.cloudflare.com");
    I.stunPort = 3478;
    if (stun != NULL && *stun != '\0') {
        const char* colon = strrchr(stun, ':');
        if (strcmp(stun, "none") == 0) {
            I.stunHost[0] = '\0';
        } else if (colon != NULL) {
            snprintf(I.stunHost, sizeof(I.stunHost), "%.*s", (int)(colon - stun), stun);
            I.stunPort = (uint16_t)atoi(colon + 1);
        } else {
            snprintf(I.stunHost, sizeof(I.stunHost), "%s", stun);
        }
    }
    snprintf(I.bind, sizeof(I.bind), "%s", bind != NULL ? bind : "");
    I.rng = (seed != NULL ? strtoull(seed, NULL, 10) : 0x9E3779B97F4A7C15ull) ^ (host ? 0x51ull : 0xA7ull);
    if (I.rng == 0) {
        I.rng = 1;
    }
    for (i = 0; i < PORT_ICE_LINKS; i++) {
        I.slot[i].player = i + 2;
    }
    stunLook();
    readFaults();
    juice_set_log_handler(juiceLog);
    juice_set_log_level(JUICE_LOG_LEVEL_WARN);
    if (portIceWanted()) {
        say("net: direct connections: on (%s; STUN %s)", host ? "offered to each player" : "taken when offered",
            I.stunHost[0] != '\0' ? I.stunHost : "none");
    }
}

void portIceEnd(void) {
    int i;
    if (!I.on) {
        return;
    }
    portBytesRun(I.frame, ssNetMs(), 1, say);
    for (i = 0; i < PORT_ICE_LINKS; i++) {
        Slot* s = &I.slot[i];
        if (s->tries > 0 || s->ups > 0 || s->pktIn > 0) {
            say("net: direct with player %d: %u tries, up %u times, %u fallbacks, packets %u out %u in %u bad "
                "%u dropped, round trip %d ms; %u late ones let go, %u kept that another player's or kind's newer one "
                "would have thrown away",
                s->player, s->tries, s->ups, s->fallbacks, s->pktOut, s->pktIn, s->pktBad, s->ringDropped,
                s->hasRtt ? (int)s->srtt : -1, s->late, s->lateOuter);
            say("net: direct with player %d: %llu KB out, %llu KB in, up for %llu s", s->player, s->bytesOut / 1000,
                s->bytesIn / 1000, (s->upMs + (s->phase == UP ? I.now - s->upAt : 0)) / 1000);
        }
        dropAgent(s);
        free(s->ring);
        free(s->frag);
        free(s->delayed);
        free(s->offer);
        portDeltaFree(s->delta);
        s->delta = NULL;
        s->deltaOn = 0;
        s->ring = NULL;
        s->frag = NULL;
        s->delayed = NULL;
        s->offer = NULL;
    }
    portNameLookFree(I.look);
    I.look = NULL;
    I.on = 0;
}

void portIceStop(int link) {
    Slot* s = slotAt(link);
    if (s == NULL) {
        return;
    }
    if (s->phase != IDLE) {
        say("net: the %s to player %d closed with its relay link (the key again)", wayName(s), s->player);
        if (s->phase == UP) {
            s->again = 1; /* (it works: made again as soon as the link is back) */
            s->upMs += I.now - s->upAt;
        }
        dropAgent(s);
    }
    s->saidRoom = s->hostSaid = s->wasWanted = s->peerSays = 0;
    s->offerAt = 0;
    s->able = 0;
    /* (a new key: the packets' counts start again, both ways) */
    s->txCount = s->rxTop = s->rxSeen = s->newest = s->lossTop = 0;
    s->cameTop = s->cameSeen = 0;
    s->missed = s->peerMissed = 0;
    s->txMarks = 0;
    s->deltaOn = 0;
    portDeltaReset(s->delta);
    memset(s->typeNewest, 0, sizeof(s->typeNewest));
    memset(s->outerNewest, 0, sizeof(s->outerNewest));
}

/* the room's word is another now: a direct try or way of before ends at once (no failure of the line's: with both yeses
   to the new word the next one comes right after them) */
static void wordChanged(Slot* s, unsigned long long now) {
    if (s->phase != IDLE && !s->hidden) {
        const int fails = s->phase == UP ? 0 : s->fails;
        endTry(s, "the room's word changed: both are asked again", 1, now);
        s->fails = fails;
    }
}

void portIceHiddenTo(int link, int able) {
    Slot* s = slotAt(link);
    if (s != NULL) {
        s->able = able && I.route;
    }
}

void portIceDeltaTo(int link, int able) {
    Slot* s = slotAt(link);
    if (s != NULL) {
        if (able && s->delta == NULL) {
            s->delta = portDeltaNew();
        }
        s->deltaOn = able && s->delta != NULL;
    }
}

void portIceTick(int link, int player, int linked, unsigned frame, unsigned long long now) {
    Slot* s = slotAt(link);
    int jstate, gathered;
    if (s == NULL) {
        return;
    }
    if (I.look != NULL && portNameLookDone(I.look, I.stunAddr, sizeof(I.stunAddr)) >= 0) {
        portNameLookFree(I.look);
        I.look = NULL;
    }
    I.frame = frame;
    I.now = now;
    s->player = player;
    portBytesRun(frame, now, 0, say);
    if (linked && I.line.start == 0) {
        I.line.start = now; /* (as the relay's shaper counts: from the connection's first moment) */
    }
    if (s->lastTick != 0 && now - s->lastTick > OWN_STALL_MS) {
        /* (this game's own standstill: what the other sent meanwhile is only read now, and its quiet is counted from
           where this game left off) */
        const unsigned long long gap = now - s->lastTick;
        s->lastRx = s->lastRx + gap < now ? s->lastRx + gap : now; /* (one just read, one just begun: now) */
        s->startedAt = s->startedAt + gap < now ? s->startedAt + gap : now;
    }
    s->lastTick = now;
    if (linked && !s->linked) {
        s->linkedAt = now;
        stunLook();
        if (s->again) {
            s->again = 0;
            s->fails = s->hiddenFails = 0;
            s->nextTry = s->nextHidden = now + AGAIN_MS;
        } else {
            /* (with the hidden route's part on, a way is looked for at once and used when the join's burst is through) */
            const unsigned long long first = now + (I.route ? 0 : FIRST_TRY_MS);
            s->nextTry = s->nextTry < first ? first : s->nextTry;
            s->nextHidden = now;
            s->hiddenFails = 0;
        }
    }
    s->linked = linked;
    if (!linked) {
        if (s->phase != IDLE) {
            if (s->phase == UP) {
                s->again = 1;
                s->upMs += now - s->upAt;
            }
            dropAgent(s);
        }
        s->saidRoom = s->wasWanted = s->peerSays = 0; /* (hostSaid stays: the host says it anew only with a new key) */
        s->offerAt = 0;
        return;
    }
    if (I.host) {
        /* (each player told whether this is a friends' room, port/online_direct.h: what their own game asks and
           allows goes by it; an older game passes it by) */
        const int word = portDirectRoomPrivate() + 1;
        if (s->saidRoom != word) {
            wordChanged(s, now);
            s->saidRoom = word;
            s->askedAt = now;
            s->ask += (uint32_t)now | 1u;
            s->peerSays = 0; /* (their yes was to the room as it was, or to a link before this one) */
            sigWord(link, PORT_ICE_ROOM, word - 1, s->ask);
        }
    } else if (s->hostSaid && portIceWanted() + 1 != s->wasWanted) { /* (Friends' rooms goes by the host's word) */
        s->wasWanted = portIceWanted() + 1;
        sigWord(link, PORT_ICE_WANT, s->wasWanted - 1, s->ask);
    }
    if (s->phase != IDLE && !s->hidden && !directStands(s)) {
        endTry(s, "not wanted by both now", 1, now);
    }
    /* the packets in */
    for (int iter = 0; iter < RING; iter++) {
        Dgram d;
        int got = 0;
        const unsigned epoch = s->epoch;
        LOCK();
        if (s->ringN > 0 && s->ring != NULL) {
            const Dgram* q = &s->ring[s->ringHead];
            d.len = q->len;
            d.at = q->at;
            memcpy(d.d, q->d, q->len);
            s->ringHead = (s->ringHead + 1) % RING;
            s->ringN--;
            got = 1;
        }
        UNLOCK();
        if (!got) {
            break;
        }
        packetIn(s, d.d, d.len, now, now > d.at ? (unsigned)(now - d.at) : 0);
        if (s->epoch != epoch) {
            return; /* (a message ended this link meanwhile) */
        }
    }
    if (s->delayed != NULL) {
        delayedOut(s, now);
    }
    /* the host's try */
    if (s->phase == IDLE && portIceWanted() && I.stunAddr[0] == '\0') {
        stunLook();
    }
    if (I.host && s->phase == IDLE && bothSay(s) && now >= s->nextTry &&
        (I.look == NULL || now >= I.lookAt + FIRST_TRY_MS)) { /* (the STUN server's name still looked up) */
        s->peerOff = 0;
        startTry(s, link, 0, now);
    } else if (I.host && s->phase == IDLE && s->able && now >= s->nextHidden && portTurnReady() == 1 &&
               !(portIceWanted() && s->fails == 0 &&
                 s->peerSays != 1 && now < s->askedAt + FIRST_TRY_MS)) {
        /* (a direct one first, where both want it: the player's word is a round trip away) */
        startTry(s, link, 1, now);
    } else if (!I.host) {
        offerKept(s, link, now);
    }
    if (s->phase == IDLE) {
        return;
    }
    if (!startGoes(s, now)) {
        return;
    }
    sendFound(s, link);
    LOCK();
    jstate = s->jstate;
    gathered = s->gathered && s->candN == 0;
    UNLOCK();
    if (s->hidden && !hiddenGoes(s, gathered, now)) {
        return;
    }
    if (jstate == JUICE_STATE_FAILED) {
        endTry(s, s->phase == UP ? "ICE lost the way" : "ICE found no way through", 1, now);
        return;
    }
    if (jstate == JUICE_STATE_CONNECTED || jstate == JUICE_STATE_COMPLETED) {
        if (now - s->lastProbe >= (s->phase == UP ? PROBE_UP_MS : PROBE_TRYING_MS)) {
            probe(s, now); /* (on its own: the messages wait for their batch's pace) */
        }
        if (s->phase == TRYING && s->heard &&
            (!I.route || now >= s->linkedAt + SETTLE_MS || I.hooks.settled == NULL || I.hooks.settled(link))) {
            char local[JUICE_MAX_CANDIDATE_SDP_STRING_LEN], remote[JUICE_MAX_CANDIDATE_SDP_STRING_LEN];
            char lt[16] = "?", rt[16] = "?";
            s->phase = UP;
            s->upAt = now;
            s->there = now; /* (from here on) */
            if (I.firstUpAt == 0) {
                I.firstUpAt = now;
            }
            s->ups++;
            if (juice_get_selected_candidates(s->agent, local, sizeof(local), remote, sizeof(remote)) ==
                JUICE_ERR_SUCCESS) {
                typeOf(local, lt, sizeof(lt));
                typeOf(remote, rt, sizeof(rt));
            }
            if (s->hidden) {
                portTurnWorked(s->cred);
            }
            say("net: %s to player %d up (this side %s, theirs %s, after %llu ms, %llu ms from the link)", wayName(s),
                s->player, lt, rt, now - s->startedAt, now - s->linkedAt);
        }
    }
    if (s->phase == TRYING && now - s->startedAt > (s->hidden ? HIDDEN_TRY_MS : s->able ? DIRECT_FIRST_MS : TRY_MS)) {
        endTry(s, jstate == JUICE_STATE_CONNECTED || jstate == JUICE_STATE_COMPLETED
                      ? "ICE connected, but nothing came through"
                      : "no way through in time",
               1, now);
        return;
    }
    if (s->phase == UP && now > s->lastRx + QUIET_MS) {
        /* quiet: is it the way, or the other game? Everything goes by both ways since SHAKY_MS, asked for an answer:
           its words still come by the relay, the way is dead; nothing by either, that game stands still, and the way
           is there when it goes on (given up after 2 s before: every room's load of 2 s or more lost it, and it was
           tried again 20 s later) */
        const unsigned long long heard = I.hooks.relayHeard != NULL ? I.hooks.relayHeard(link) : now;
        if (heard > s->lastRx + RELAY_PAST_MS) {
            endTry(s, "nothing came for 2 s", 1, now);
        } else if (now > s->lastRx + STALL_MS) {
            endTry(s, "nothing came by either way for 20 s", 1, now);
        } else if (!s->quietSaid) {
            s->quietSaid = 1;
            say("net: player %d's game stands still: the %s kept", s->player, wayName(s));
        }
    } else if (s->quietSaid) {
        s->quietSaid = 0;
        if (s->phase == UP) {
            say("net: player %d's game goes on: the %s still there", s->player, wayName(s));
        }
    }
}

static void earlyIn(Slot* s, int op, const char* text) {
    if (op == PORT_ICE_DONE) {
        s->earlyDone = 1;
    } else if (s->earlyN < EARLY) {
        snprintf(s->early[s->earlyN++], sizeof(s->early[0]), "%.*s", (int)sizeof(s->early[0]) - 1, text);
    }
}

void portIceSignalIn(int link, const uint8_t* p, size_t n) {
    Slot* s = slotAt(link);
    PortIceSig h;
    char text[JUICE_MAX_SDP_STRING_LEN + 1];
    const unsigned long long now = ssNetMs();
    size_t len;
    if (s == NULL || n < sizeof(h)) {
        return;
    }
    memcpy(&h, p, sizeof(h));
    len = n - sizeof(h) < JUICE_MAX_SDP_STRING_LEN ? n - sizeof(h) : JUICE_MAX_SDP_STRING_LEN;
    memcpy(text, p + sizeof(h), len);
    text[len] = '\0';
    if (h.op == PORT_ICE_ROOM || h.op == PORT_ICE_WANT) {
        if (h.op == PORT_ICE_ROOM && !I.host) {
            wordChanged(s, now); /* (the host's offer was for the room as it was) */
            portDirectHostSays(h.spare[0] != 0);
            s->hostSaid = 1;
            s->ask = h.gen;
            s->wasWanted = 0; /* (answered, whatever was said before) */
        } else if (h.op == PORT_ICE_WANT && I.host && h.gen == s->ask) { /* (else an answer to an earlier word, sent again) */
            s->peerSays = h.spare[0] != 0 ? 2 : 1;
            if (h.spare[0] == 0) {
                if (portIceWanted()) {
                    say("net: player %d has Direct connection off (or doesn't want it here): not offered one", s->player);
                }
                if (s->phase != IDLE && !s->hidden) {
                    endTry(s, "the player doesn't want it now", 1, now); /* (no more addresses, from this moment) */
                }
                return;
            }
            s->peerOff = 0;
            if (s->phase == IDLE && s->nextTry > now + AGAIN_MS) {
                s->nextTry = now + AGAIN_MS;
            }
        }
        return;
    }
    if (!I.host) {
        if (h.op == PORT_ICE_OFFER) {
            const int hidden = h.spare[0] == 1; /* (never answered as a direct one: that would tell this address) */
            if (!hidden && !bothSay(s)) {
                s->hidden = 0;
                say("net: the host offers a direct connection: Direct connection is off here (the relay it is)");
                sig(link, PORT_ICE_NO, h.gen, NULL);
                return;
            }
            if (s->phase != IDLE) {
                sSoon = s->hidden;
                endTry(s, "the host started a new try", 0, now); /* (a newer try: the old one's over) */
            }
            s->offerAt = 0;
            if (!hidden) {
                s->earlyN = s->earlyDone = 0;
                answer(s, link, h.gen, text, 0, now);
                return;
            }
            if (s->offer == NULL) {
                s->offer = (char*)malloc(JUICE_MAX_SDP_STRING_LEN + 1);
            }
            if (s->offer != NULL) {
                memcpy(s->offer, text, len + 1);
                s->offerGen = h.gen;
                s->offerAt = now;
                s->earlyN = s->earlyDone = 0;
                offerKept(s, link, now);
            }
            return;
        }
    } else if (h.op == PORT_ICE_NO) {
        if (h.gen == s->gen && s->phase != IDLE) {
            dropAgent(s);
        }
        if (h.spare[0] == 1) {
            say("net: player %d has no hidden route now: the relay carries the game", s->player);
            s->nextHidden = now + 60000ull;
            return;
        }
        s->nextHidden = now;
        if (!s->peerOff) {
            say("net: player %d has Direct connection off: the relay carries the game", s->player);
        }
        s->peerOff = 1;
        s->nextTry = now + 120000ull; /* (asked again later: the setting may change) */
        return;
    } else if (h.op == PORT_ICE_ANSWER) {
        if (h.gen == s->gen && s->phase == TRYING && !s->remoteSet && s->agent != NULL) {
            if (startOf(s) != STARTED) {
                s->earlySdp = (char*)malloc(len + 1);
                if (s->earlySdp != NULL) {
                    memcpy(s->earlySdp, text, len + 1);
                    s->remoteSet = s->earlyWaits = 1;
                }
            } else if (juice_set_remote_description(s->agent, text) == JUICE_ERR_SUCCESS) {
                s->remoteSet = 1;
            } else {
                endTry(s, "the player's answer didn't read", 1, now);
            }
        }
        return;
    }
    if (h.op == PORT_ICE_DOWN && s->offerAt != 0 && h.gen == s->offerGen) {
        s->offerAt = 0; /* (the host didn't wait) */
        return;
    }
    if (s->offerAt != 0 && h.gen == s->offerGen && (h.op == PORT_ICE_CAND || h.op == PORT_ICE_DONE)) {
        earlyIn(s, h.op, text);
        return;
    }
    if (h.gen != s->gen || s->phase == IDLE || s->agent == NULL) {
        return; /* (an older try's) */
    }
    if ((h.op == PORT_ICE_CAND || h.op == PORT_ICE_DONE) && s->remoteSet && (s->earlyWaits || startOf(s) != STARTED)) {
        earlyIn(s, h.op, text);
        s->earlyWaits = 1;
        return;
    }
    if (!s->hidden && !directStands(s)) {
        return; /* (nothing goes to that address either: the try ends with the next tick) */
    }
    if (h.op == PORT_ICE_CAND) {
        if (s->remoteSet && !I.noCand) {
            juice_add_remote_candidate(s->agent, text);
        }
    } else if (h.op == PORT_ICE_DONE) {
        if (s->remoteSet) {
            juice_set_remote_gathering_done(s->agent);
        }
    } else if (h.op == PORT_ICE_DOWN) {
        sSoon = s->hidden && h.spare[1] == 1;
        endTry(s, "the other game ended it", 0, now);
    }
}

int portIceUp(int link) {
    const Slot* s = slotAt(link);
    return s != NULL && s->phase == UP && s->agent != NULL;
}

int portIceHidden(int link) {
    const Slot* s = slotAt(link);
    return s != NULL && s->phase == UP && s->hidden;
}

int portIceSlow(int link) {
    const Slot* s = slotAt(link);
    return s != NULL && s->phase == UP && I.route && s->full.full;
}

int portIceRoomy(int link) {
    const Slot* s = slotAt(link);
    return s != NULL && s->phase == UP && I.rules && !s->hidden && !s->full.full && s->lossThere < ROOMY_LOSS;
}

int portIceDual(int link) {
    const Slot* s = slotAt(link);
    unsigned long long now;
    if (s == NULL || s->phase != UP) {
        return 0;
    }
    now = ssNetMs();
    return now - s->lastRx > SHAKY_MS ||
           (s->peerRxAge > SHAKY_MS && s->peerRxAgeAt != 0 && now - s->peerRxAgeAt < 1000ull);
}

int portIceSend(int link, const void* msg, size_t len) {
    Slot* s = slotAt(link);
    const uint8_t* m = (const uint8_t*)msg;
    uint32_t id;
    uint16_t cnt, idx;
    uint64_t first = 0;
    int mark = 0;
    if (s == NULL || s->phase != UP || s->agent == NULL || len < 5 || len > PORT_ICE_BIG) {
        return 0;
    }
    {
        /* what changed in it, where the other game takes that */
        static uint8_t less[5 + PORT_DELTA_ROOM(PORT_DELTA_MOST)];
        const unsigned key = s->deltaOn ? portLineKey(m[4], m + 5, len - 5) : 0;
        size_t k = key != 0 && PORT_DELTA_ROOM(len) + 5 <= PORT_ICE_BIG
                       ? portDeltaPut(s->delta, key, m + 4, len - 4, ssNetMs(), less + 5, &mark)
                       : 0;
        if (mark == 0 && k + 1 >= len - 4) {
            k = 0; /* (all of it new, and nobody keeps it) */
        }
        portBytesMessage(s->player, 1, m, len, k != 0 ? k + 5 : len);
        if (k != 0) {
            put32(less, (uint32_t)(k + 1));
            less[4] = SS_MSG_DELTA;
            m = less;
            len = k + 5;
        }
    }
    if (len <= PORT_ICE_MTU - 1) {
        if (s->txLen + len > PORT_ICE_MTU || (mark != 0 && s->txMarks == 32)) {
            txFlush(s);
        }
        if (s->txLen == 0) {
            s->tx[0] = K_MSGS;
            s->txLen = 1;
        }
        memcpy(s->tx + s->txLen, m, len);
        s->txLen += len;
        if (mark != 0) {
            s->txMark[s->txMarks++] = mark;
        }
        return 1;
    }
    /* in pieces, after what's packed so far (in order) */
    txFlush(s);
    id = ++s->fragId;
    if (id == 0) {
        id = s->fragId = 1;
    }
    cnt = (uint16_t)((len + FRAG_DATA - 1) / FRAG_DATA);
    for (idx = 0; idx < cnt; idx++) {
        uint8_t b[PORT_ICE_MTU];
        const size_t at = (size_t)idx * FRAG_DATA;
        const size_t k = len - at < FRAG_DATA ? len - at : FRAG_DATA;
        b[0] = K_FRAG;
        put32(b + 1, id);
        memcpy(b + 5, &idx, 2);
        memcpy(b + 7, &cnt, 2);
        memcpy(b + 9, m + at, k);
        if (!wire(s, b, 9 + k)) {
            mark = 0;
        }
        first = idx == 0 ? s->wentCount : first;
    }
    portDeltaWent(s->delta, mark, first, s->wentCount);
    return 1;
}

void portIceFlush(void) {
    int i;
    if (!I.on) {
        return;
    }
    for (i = 0; i < PORT_ICE_LINKS; i++) {
        txFlush(&I.slot[i]);
    }
}

int portIcePending(int link) {
    const Slot* s = slotAt(link);
    return s != NULL && s->txLen > 1;
}

void portIceFlushLink(int link) {
    Slot* s = slotAt(link);
    if (s != NULL) {
        txFlush(s);
    }
}

int portIceRtoMs(int link) {
    const Slot* s = slotAt(link);
    double rto;
    if (s == NULL || !s->hasRtt) {
        return 1000; /* (RFC 6298's first wait, before a round trip is known) */
    }
    rto = 1.25 * s->srtt + 4.0 * s->rttvar;
    /* (80 ms only with the brakes on: statesync_line_pc.inc) */
    return rto < 200.0 && !I.rules ? 200 : rto < PORT_LINE_RTO_LEAST_MS ? PORT_LINE_RTO_LEAST_MS : rto > 2000.0 ? 2000 : (int)rto;
}

int portIceRtt(int link) {
    const Slot* s = slotAt(link);
    return s != NULL && s->hasRtt ? (int)(s->srtt + 0.5) : 300;
}

int portIceQuiet(int link, unsigned long long* there) {
    const Slot* s = slotAt(link);
    *there = s != NULL ? s->there : 0;
    return s != NULL && s->phase == UP &&
           ssNetMs() > s->there + THERE_MS + (s->hasRtt ? (unsigned)(s->srtt + 2.0 * s->rttvar) : 300u);
}

int portIceStats(int link, PortIceStats* out) {
    const Slot* s = slotAt(link);
    if (s == NULL || s->tries == 0) {
        return 0;
    }
    memset(out, 0, sizeof(*out));
    out->up = s->phase == UP;
    out->rttMs = s->hasRtt ? (int)(s->srtt + 0.5) : -1;
    out->jitterMs = s->hasRtt ? (int)(s->rttvar + 0.5) : -1;
    out->tries = s->tries;
    out->ups = s->ups;
    out->fallbacks = s->fallbacks;
    out->upSeconds = (unsigned)((s->upMs + (s->phase == UP && I.now > s->upAt ? I.now - s->upAt : 0)) / 1000ull);
    return 1;
}

#endif
