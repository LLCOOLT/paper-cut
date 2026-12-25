/* Online co-op's network trouble on purpose, for tests (port/include/port/online_faults.h).
 * Only $TTYD_NET_FAULTS turns it on; without it every call passes by. The
 * host's own headers only, no game ones. */
#include "port/online_faults.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    unsigned long long release;
    size_t len;
    unsigned char* data;
} Held;

/* ---- a line in netshape.py's words (port/online_faults.h PortNetLine) ---- */

static double lineRandom(PortNetLine* l) {
    uint64_t z = (l->rng += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return (double)((z ^ (z >> 31)) >> 11) * (1.0 / 9007199254740992.0);
}

int portNetLineRule(PortNetLine* l, const char* rule) {
    static const struct {
        const char* name;
        const char* rules[4];
    } kLines[] = {{"good", {"lat:20"}},
                  {"far", {"lat:65", "jitter:20", "loss:5"}},
                  {"stall", {"lat:65", "jitter:20", "loss:5", "stall_every:30+2"}}};
    const char* v = strchr(rule, ':');
    const size_t k = v != NULL ? (size_t)(v - rule) : 0;
    char* end;
    double a, b;
    size_t i;
    if (v == NULL) {
        return 0;
    }
    v++;
#define RULE(word) (k == sizeof(word) - 1 && strncmp(rule, word, k) == 0)
    if (RULE("line")) {
        for (i = 0; i < sizeof(kLines) / sizeof(kLines[0]); i++) {
            if (strcmp(v, kLines[i].name) == 0) {
                int r;
                for (r = 0; r < 4 && kLines[i].rules[r] != NULL; r++) {
                    portNetLineRule(l, kLines[i].rules[r]);
                }
                return 1;
            }
        }
        return 0;
    }
    if (RULE("seed")) {
        l->rng = strtoull(v, NULL, 0) * 0x9E3779B97F4A7C15ull + 0x632BE59BD9B4E019ull;
        l->seeded = 1;
        return 1;
    }
    a = strtod(v, &end);
    if (end == v || a < 0) {
        return 0;
    }
    if (RULE("lat")) {
        b = *end == '-' ? strtod(end + 1, NULL) : a;
        l->latLo = a;
        l->latHi = b > a ? b : a;
    } else if (RULE("jitter")) {
        l->jitter = a;
    } else if (RULE("loss")) {
        l->loss = a;
    } else if (RULE("dup2")) {
        l->dup = a;
    } else if (RULE("bw")) {
        l->bw = a;
    } else if (RULE("burst")) {
        double len, loss;
        if (*end != '/') {
            return 0;
        }
        len = strtod(end + 1, &end);
        if (*end != '/') {
            return 0;
        }
        loss = strtod(end + 1, NULL);
        l->burstEvery = a;
        l->burstLen = len;
        l->burstLoss = loss;
    } else if (RULE("stall_every")) {
        b = *end == '+' ? strtod(end + 1, NULL) : 0;
        if (!(a > b) || b < 0) {
            return 0; /* (longer apart than it lasts) */
        }
        l->everyS = a * 1000.0;
        l->everyD = b * 1000.0;
    } else if (RULE("stall")) {
        l->stalls = 0;
        while (*end == '+' && l->stalls < (int)(sizeof(l->stallAt) / sizeof(l->stallAt[0]))) {
            b = strtod(end + 1, &end);
            l->stallAt[l->stalls] = a * 1000.0;
            l->stallFor[l->stalls++] = b * 1000.0;
            if (*end != '/') {
                break;
            }
            a = strtod(end + 1, &end);
        }
        if (l->stalls == 0) {
            return 0;
        }
    } else {
        return 0;
    }
#undef RULE
    l->rules++;
    return 1;
}

unsigned long long portNetLineStall(const PortNetLine* l, unsigned long long at) {
    double t, end = -1;
    int i;
    if (l->start == 0 || at < l->start) {
        return 0;
    }
    t = (double)(at - l->start);
    for (i = 0; i < l->stalls; i++) {
        if (t >= l->stallAt[i] && t < l->stallAt[i] + l->stallFor[i] && l->stallAt[i] + l->stallFor[i] > end) {
            end = l->stallAt[i] + l->stallFor[i];
        }
    }
    if (l->everyS > 0 && t >= l->everyS) {
        const double since = t - l->everyS * (double)(unsigned long long)(t / l->everyS);
        if (since < l->everyD && t - since + l->everyD > end) {
            end = t - since + l->everyD;
        }
    }
    return end > t ? l->start + (unsigned long long)(end + 0.999) : 0;
}

int portNetLinePacket(PortNetLine* l, unsigned long long now, size_t len, unsigned long long due[2]) {
    double loss = l->loss, base = (double)now;
    int copies, c, n = 0;
    if (l->start == 0) {
        l->start = now;
    }
    l->packets++;
    if (l->burstEvery > 0 && l->burstLoss > loss) {
        const double t = (double)(now - l->start);
        if (t - l->burstEvery * (double)(unsigned long long)(t / l->burstEvery) < l->burstLen) {
            loss = l->burstLoss;
        }
    }
    if (loss > 0 && lineRandom(l) * 100.0 < loss) {
        l->lost++;
        return 0;
    }
    if (l->bw > 0) {
        l->busy = (l->busy > base ? l->busy : base) + (double)len / l->bw;
        base = l->busy;
    }
    copies = l->dup > 0 && lineRandom(l) * 100.0 < l->dup ? 2 : 1;
    for (c = 0; c < copies; c++) {
        const double t = base + l->latLo + (l->latHi > l->latLo ? (l->latHi - l->latLo) * lineRandom(l) : 0) +
                         (l->jitter > 0 ? l->jitter * lineRandom(l) : 0);
        if (portNetLineStall(l, (unsigned long long)t) != 0) {
            l->stalled++; /* (as the shaper's: what would come in a stall doesn't come) */
            continue;
        }
        due[n++] = (unsigned long long)t;
    }
    return n;
}

/* ---- $TTYD_NET_FAULTS ---- */

static PortNetLine sLine; /* (stall_every alone) */
static int sRead, sOn;
static double sDrop, sDup, sReorder; /* percent */
static int sDelayLo, sDelayHi, sQuiet;
static unsigned sEvery;
static unsigned sAt[32];
static unsigned sOffFrom, sOffTo; /* offline:F-G */
static unsigned sOffMs;           /* offline_ms:F-D: from frame F for D milliseconds */
static unsigned sOffStep;         /* offline_battle:S-D: from a shared battle's step S for D milliseconds */
static unsigned long long sOffSince;
static unsigned sBlackFrom = 0xFFFFFFFFu, sBlackMs; /* blackout_ms:F-D */
static unsigned long long sBlackSince;
static unsigned sNetAt[8]; /* netchange_at:F[/F...] */
static int sNetAtCount;
static unsigned sNetChanges, sNetLast = ~0u;
static int sAtCount;
static unsigned long long sSeed, sRand;
static int sSide = -1;
static Held* sQueue;
static size_t sQueueLen, sQueueCap;
static int sPolling;      /* a pass over the queue runs (portNetFaultsPoll) */
static size_t sDroppedTo; /* the queue's messages before this one were dropped during the pass: it frees them unsent */
static unsigned long long sLastRelease;
static Held sHeld; /* a message to go after the next (reorder) */
static int sHaveHeld;
static unsigned long long sHeldAt;
static unsigned sLastDisconnect = ~0u;
static unsigned long long sDropped, sDuplicated, sReordered, sDelayed, sDisconnects, sMessages;

static void printSummary(void) {
    printf("[netfaults] %s\n", portNetFaultsSummary());
    fflush(stdout);
}

static void readRules(void) {
    const char* env;
    char rules[1024];
    char* tok;
    if (sRead) {
        return;
    }
    sRead = 1;
    env = getenv("TTYD_NET_FAULTS");
    if (env == NULL || env[0] == '\0') {
        return;
    }
    sOn = 1;
    atexit(printSummary);
    sSeed = getenv("TTYD_NET_FAULTS_SEED") != NULL ? strtoull(getenv("TTYD_NET_FAULTS_SEED"), NULL, 0) : 1;
    snprintf(rules, sizeof(rules), "%s", env);
    for (tok = strtok(rules, ","); tok != NULL; tok = strtok(NULL, ",")) {
        char* colon = strchr(tok, ':');
        const char* v;
        if (colon == NULL) {
            continue;
        }
        *colon = '\0';
        v = colon + 1;
        if (strcmp(tok, "drop") == 0) {
            sDrop = atof(v);
        } else if (strcmp(tok, "dup") == 0) {
            sDup = atof(v);
        } else if (strcmp(tok, "reorder") == 0) {
            sReorder = atof(v);
        } else if (strcmp(tok, "delay") == 0) {
            const char* dash = strchr(v, '-');
            sDelayLo = atoi(v);
            sDelayHi = dash != NULL ? atoi(dash + 1) : sDelayLo;
            if (sDelayHi < sDelayLo) {
                sDelayHi = sDelayLo;
            }
        } else if (strcmp(tok, "disconnect_at") == 0) {
            const char* p = v;
            while (*p != '\0' && sAtCount < (int)(sizeof(sAt) / sizeof(sAt[0]))) {
                sAt[sAtCount++] = (unsigned)strtoul(p, NULL, 10);
                p = strchr(p, '/');
                if (p == NULL) {
                    break;
                }
                p++;
            }
        } else if (strcmp(tok, "offline") == 0) {
            const char* dash = strchr(v, '-');
            sOffFrom = (unsigned)strtoul(v, NULL, 10);
            sOffTo = dash != NULL ? (unsigned)strtoul(dash + 1, NULL, 10) : sOffFrom;
        } else if (strcmp(tok, "offline_ms") == 0) {
            const char* dash = strchr(v, '-');
            sOffFrom = (unsigned)strtoul(v, NULL, 10);
            sOffMs = dash != NULL ? (unsigned)strtoul(dash + 1, NULL, 10) : 0;
            sOffTo = sOffMs > 0 ? 0xFFFFFFFFu : 0;
        } else if (strcmp(tok, "offline_battle") == 0) {
            const char* dash = strchr(v, '-');
            sOffStep = (unsigned)strtoul(v, NULL, 10);
            sOffMs = dash != NULL ? (unsigned)strtoul(dash + 1, NULL, 10) : 0;
            sOffFrom = 0xFFFFFFFFu; /* (from the battle's step: portNetFaultsBattleStep) */
            sOffTo = sOffMs > 0 && sOffStep > 0 ? 0xFFFFFFFFu : 0;
        } else if (strcmp(tok, "blackout_ms") == 0) {
            const char* dash = strchr(v, '-');
            sBlackFrom = (unsigned)strtoul(v, NULL, 10);
            sBlackMs = dash != NULL ? (unsigned)strtoul(dash + 1, NULL, 10) : 0;
        } else if (strcmp(tok, "netchange_at") == 0) {
            const char* p = v;
            while (*p != '\0' && sNetAtCount < (int)(sizeof(sNetAt) / sizeof(sNetAt[0]))) {
                sNetAt[sNetAtCount++] = (unsigned)strtoul(p, NULL, 10);
                p = strchr(p, '/');
                if (p == NULL) {
                    break;
                }
                p++;
            }
        } else if (strcmp(tok, "stall_every") == 0) {
            char rule[64];
            snprintf(rule, sizeof(rule), "stall_every:%s", v);
            portNetLineRule(&sLine, rule);
        } else if (strcmp(tok, "disconnect_every") == 0) {
            sEvery = (unsigned)strtoul(v, NULL, 10);
        } else if (strcmp(tok, "quiet") == 0) {
            sQuiet = atoi(v);
        } else if (strcmp(tok, "seed") == 0) {
            sSeed = strtoull(v, NULL, 0);
        }
    }
    printf("[netfaults] on: drop %.3g%% dup %.3g%% reorder %.3g%% delay %d-%d ms, disconnects at %d frames%s, every %u, "
           "quiet %d ms, seed %llu\n",
           sDrop, sDup, sReorder, sDelayLo, sDelayHi, sAtCount, sAtCount > 0 ? " given" : "", sEvery, sQuiet,
           (unsigned long long)sSeed);
    fflush(stdout);
}

int portNetFaultsOn(void) {
    readRules();
    return sOn;
}

void portNetFaultsSide(int host) {
    readRules();
    if (sSide != (host ? 1 : 0)) {
        sSide = host ? 1 : 0;
        sRand = (sSeed * 2 + (unsigned long long)sSide) * 0x9E3779B97F4A7C15ull + 0x632BE59BD9B4E019ull;
        if (sRand == 0) {
            sRand = 1;
        }
    }
}

/* splitmix64: the decisions' own random numbers */
static unsigned long long next(void) {
    unsigned long long z;
    if (sSide < 0) {
        portNetFaultsSide(0);
    }
    z = (sRand += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}

/* true P percent of the time */
static int chance(double percent) {
    if (percent <= 0) {
        return 0;
    }
    return (double)(next() >> 11) * (100.0 / 9007199254740992.0) < percent;
}

static void queue(const void* data, size_t len, unsigned long long release) {
    Held* h;
    if (sQueueLen == sQueueCap) {
        sQueueCap = sQueueCap * 2 + 64;
        Held* grown = (Held*)realloc(sQueue, sQueueCap * sizeof(Held));
        if (grown == NULL) {
            abort(); /* out of memory */
        }
        sQueue = grown;
    }
    h = &sQueue[sQueueLen++];
    h->release = release;
    h->len = len;
    h->data = (unsigned char*)malloc(len > 0 ? len : 1);
    if (h->data == NULL) {
        sQueueLen--;
        return;
    }
    memcpy(h->data, data, len);
}

/* in order behind what's held already: a stream's bytes never pass each other */
static void enqueue(const void* data, size_t len, unsigned long long nowMs) {
    unsigned long long release = nowMs;
    if (sDelayHi > 0) {
        const unsigned span = (unsigned)(sDelayHi - sDelayLo) + 1u;
        release += (unsigned long long)sDelayLo + next() % span;
        sDelayed++;
    }
    if (sLine.rules > 0) {
        unsigned long long end;
        if (sLine.start == 0) {
            sLine.start = nowMs;
        }
        end = portNetLineStall(&sLine, release);
        release = end > release ? end : release;
    }
    if (release < sLastRelease) {
        release = sLastRelease;
    }
    sLastRelease = release;
    queue(data, len, release);
}

int portNetFaultsPoll(unsigned long long nowMs, PortNetFaultsWrite write) {
    size_t i = 0, k;
    int ok = 1;
    if (!sOn) {
        return 1;
    }
    if (sPolling) {
        /* write() has sent something of its own (the controller's messages as a line opens again): queued by
           portNetFaultsSend, and the pass under way writes it. A pass of its own here freed the queue under that one. */
        return 1;
    }
    sPolling = 1;
    if (sHaveHeld && nowMs - sHeldAt > 40) { /* nothing came after it for a while: it goes */
        sHaveHeld = 0;
        enqueue(sHeld.data, sHeld.len, nowMs);
        free(sHeld.data);
    }
    while (i < sQueueLen && (i < sDroppedTo || sQueue[i].release <= nowMs)) {
        if (ok && i >= sDroppedTo && !write(sQueue[i].data, sQueue[i].len)) {
            ok = 0;
        }
        free(sQueue[i].data);
        i++;
    }
    if (i > 0) {
        for (k = i; k < sQueueLen; k++) {
            sQueue[k - i] = sQueue[k];
        }
        sQueueLen -= i;
    }
    sDroppedTo = 0;
    sPolling = 0;
    return ok;
}

int portNetFaultsSend(const void* message, size_t len, int droppable, unsigned long long nowMs,
                      PortNetFaultsWrite write) {
    if (!portNetFaultsOn()) {
        return 0;
    }
    sMessages++;
    if (droppable) {
        if (chance(sDrop)) {
            sDropped++;
            return 1;
        }
        if (!sHaveHeld && chance(sReorder)) {
            sHeld.data = (unsigned char*)malloc(len > 0 ? len : 1);
            if (sHeld.data == NULL) {
                return 0;
            }
            sHaveHeld = 1;
            sHeldAt = nowMs;
            sHeld.len = len;
            memcpy(sHeld.data, message, len);
            sReordered++;
            return 1;
        }
        enqueue(message, len, nowMs);
        if (chance(sDup)) {
            sDuplicated++;
            enqueue(message, len, nowMs);
        }
        if (sHaveHeld) { /* the one held goes after this one */
            sHaveHeld = 0;
            enqueue(sHeld.data, sHeld.len, nowMs);
            free(sHeld.data);
        }
    } else {
        enqueue(message, len, nowMs);
    }
    portNetFaultsPoll(nowMs, write);
    return 1;
}

void portNetFaultsReset(void) {
    size_t i;
    if (!sOn) {
        return;
    }
    if (sPolling) {
        /* (write() has closed the line: the pass still holds the queue, the message being written too) */
        sDroppedTo = sQueueLen;
    } else {
        for (i = 0; i < sQueueLen; i++) {
            free(sQueue[i].data);
        }
        sQueueLen = 0;
    }
    sLastRelease = 0;
    if (sHaveHeld) {
        sHaveHeld = 0;
        free(sHeld.data);
    }
}

int portNetFaultsDisconnectAt(unsigned frame) {
    int i, hit = 0;
    if (!portNetFaultsOn() || frame == sLastDisconnect || frame == 0) {
        return 0;
    }
    for (i = 0; i < sAtCount; i++) {
        if (sAt[i] == frame) {
            hit = 1;
        }
    }
    if (sEvery > 0 && frame % sEvery == 0) {
        hit = 1;
    }
    if (hit) {
        sLastDisconnect = frame;
        sDisconnects++;
        printf("[netfaults] the connection dropped at frame %u\n", frame);
        fflush(stdout);
    }
    return hit;
}

int portNetFaultsQuietMs(int usual) {
    return portNetFaultsOn() && sQuiet > 0 ? sQuiet : usual;
}

const char* portNetFaultsSummary(void) {
    static char s[256];
    snprintf(s, sizeof(s), "messages %llu, dropped %llu, duplicated %llu, reordered %llu, delayed %llu, disconnects %llu",
             sMessages, sDropped, sDuplicated, sReordered, sDelayed, sDisconnects);
    return s;
}

/* offline:F-G: from session frame F to G the connections stay down (none made again meanwhile);
   offline_ms:F-D: from frame F for D milliseconds (a fast test run's frames aren't time) */
void portNetFaultsBattleStep(unsigned step) {
    if (sOffStep > 0 && step >= sOffStep && sOffFrom == 0xFFFFFFFFu) {
        sOffFrom = 0; /* (offline from now, for its milliseconds) */
    }
}

int portNetFaultsOffline(unsigned frame, unsigned long long nowMs) {
    static int sSaid;
    int off = portNetFaultsOn() && sOffTo > 0 && frame >= sOffFrom && frame < sOffTo;
    if (off && sOffMs > 0) {
        if (sOffSince == 0) {
            sOffSince = nowMs != 0 ? nowMs : 1;
        } else if (nowMs - sOffSince >= sOffMs) {
            sOffTo = 0; /* (once) */
            off = 0;
        }
    }
    if (off != sSaid) {
        sSaid = off;
        printf("[netfaults] %s at frame %u\n", off ? "offline" : "online again", frame);
        fflush(stdout);
    }
    return off;
}

/* blackout_ms:F-D: from frame F for D milliseconds nothing is read or sent, the connections kept (a tunnel, a
   lift: the bytes wait in the buffers, nothing is lost) */
int portNetFaultsBlackout(unsigned frame, unsigned long long nowMs) {
    static int sSaid;
    int black = 0;
    if (portNetFaultsOn() && sBlackMs > 0 && frame >= sBlackFrom) {
        if (sBlackSince == 0) {
            sBlackSince = nowMs != 0 ? nowMs : 1;
        }
        black = nowMs - sBlackSince < sBlackMs;
        if (!black) {
            sBlackMs = 0; /* (once) */
        }
    }
    if (black != sSaid) {
        sSaid = black;
        printf("[netfaults] %s at frame %u\n", black ? "blackout: nothing in or out" : "blackout over", frame);
        fflush(stdout);
    }
    return black;
}

/* netchange_at:F[/F...]: the system says the network changed at those frames (a Wi-Fi to cellular move): the
   count of such news so far, as the phone's own (portNetFaultsNetChanges) */
unsigned portNetFaultsNetChanges(unsigned frame) {
    int i;
    if (!portNetFaultsOn() || frame == sNetLast || frame == 0 || frame == 0xFFFFFFFFu) {
        return sNetChanges;
    }
    sNetLast = frame;
    for (i = 0; i < sNetAtCount; i++) {
        if (sNetAt[i] == frame) {
            sNetChanges++;
            printf("[netfaults] the network changed at frame %u\n", frame);
            fflush(stdout);
        }
    }
    return sNetChanges;
}
