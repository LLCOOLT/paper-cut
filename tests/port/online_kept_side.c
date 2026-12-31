/* One side of online_kept_test: the link's own source, and what it asks of the rest of the game (online_kept.h).
 * SIDE: 0 the host, 1 the player. */
#include <stdlib.h>
static char sProtocol[8]; /* another than this source's: a game of another version */
static const char* sideEnv(const char* name) {
    return strcmp(name, "TTYD_ONLINE_PROTOCOL") == 0 && sProtocol[0] != '\0' ? sProtocol : getenv(name);
}
#define getenv(name) sideEnv(name)
#include "../../port/src/common/statesync_net_pc.c"
#undef getenv

#include "port/online_direct.h"
#include "online_kept.h"

static int sMode, sPrivate;
int portDirectMode(void) {
    return sMode;
}
int portDirectRoomPrivate(void) {
    return sPrivate;
}
void portDirectHostSays(int isPrivate) {
    if (SIDE != 0) {
        sPrivate = isPrivate;
    }
}

int portWsOpen(const char* url) {
    (void)url;
    return relayOpen(SIDE);
}
int portWsState(void) {
    return relayState(SIDE);
}
const char* portWsError(void) {
    return relayState(SIDE) == PORT_WS_CLOSED ? "The connection to the relay was lost." : "";
}
void portWsSend(const void* data, size_t len) {
    relaySend(SIDE, data, len);
}
void portWsSendText(const char* text) {
    (void)text;
}
size_t portWsBacklog(void) {
    return relayBacklog(SIDE);
}
size_t portWsRead(void* out, size_t cap) {
    return relayRead(SIDE, out, cap);
}
int portWsText(char* out, size_t cap) {
    return relayText(SIDE, out, cap);
}
void portWsClose(void) {
    relayClose(SIDE, 0);
}
void portWsCloseAway(int lastWords) {
    relayClose(SIDE, !lastWords);
}
void portWsLeave(int lastWords) {
    relayClose(SIDE, !lastWords);
}

/* the seal's shape without the seal: the test reads what goes */
static uint64_t sCount[PORT_SEAL_LINKS];
void portSealResetAt(int link) {
    sCount[link] = 0;
}
size_t portSealAt(int link, int channel, const unsigned char* in, size_t len, unsigned char* out) {
    size_t n = 0;
    if (channel == PORT_SEAL_PACKET) {
        packetGoes(SIDE, in, len);
        memcpy(out, &sCount[link], 8);
        sCount[link]++;
        n = 8;
    }
    memcpy(out + n, in, len);
    memset(out + n + len, 0, PORT_SEAL_TAG);
    return n + len + PORT_SEAL_TAG;
}
int portOpenAt(int link, int channel, const unsigned char* in, size_t len, unsigned char* out, size_t* outLen) {
    const size_t n = channel == PORT_SEAL_PACKET ? 8 : 0;
    (void)link;
    if (len < n + PORT_SEAL_TAG) {
        return 0;
    }
    *outLen = len - n - PORT_SEAL_TAG;
    memcpy(out, in + n, *outLen);
    return 1;
}

void ssOnRel(int from, int type, const uint8_t* p, size_t n) {
    (void)from;
    if (type == SS_R_DIGEST) {
        gameRel(SIDE, p, n);
    }
}

uint32_t portOnlAbil(void) {
    return SS_ABIL_TURN | SS_ABIL_SEEN | SS_ABIL_PIECES;
}

static int begin(const char* code) {
    return ssNetBegin(SIDE == 0, 1, code, 0);
}
static void frameOf(unsigned frame) {
    const uint8_t place[24] = {0};
    ssNetPump(frame);
    ssNetSend(SS_MSG_OWN, place, sizeof(place));
    ssNetFrameEnd();
}
static void rel(uint32_t number, int bytes) {
    static uint8_t m[4096];
    memcpy(m, &number, 4);
    ssNetSendRel(SS_R_DIGEST, m, (size_t)bytes);
}
static int queued(void) {
    return (int)(RP->txNext - RP->resendNext);
}
static int lines(int named) {
    uint32_t s;
    int n = 0;
    for (s = RP->txBase; s != RP->txNext; s++) {
        const Kept* k = &RP->log[s % LOG_CAP];
        uint32_t i;
        if (k->data == NULL || k->data[0] != SS_R_DIRECT || k->len <= 1 + sizeof(PortIceSig)) {
            continue;
        }
        for (i = 1; named && i + 5 <= k->len && memcmp(k->data + i, " typ ", 5) != 0; i++) {
        }
        n += !named || i + 5 <= k->len;
    }
#ifndef KEPT_NO_LINES
    {
        const HeldRel* h;
        for (h = RP->lines; h != NULL && !named; h = h->next) {
            n += h->n > sizeof(PortIceSig);
        }
    }
#endif
    return n;
}
static int kept(void) {
    return lines(0);
}
static int namedLines(void) {
    return lines(1);
}
static int way(void) {
    return ssNetWay(SIDE == 0 ? 2 : 1) == SS_WAY_DIRECT ? 3 : ssNetWay(SIDE == 0 ? 2 : 1) == SS_WAY_HIDDEN ? 2 : peerUp(RP);
}
static void protocol(int n) {
    snprintf(sProtocol, sizeof(sProtocol), "%d", n);
}
static void helloAgain(void) {
    sendHello(RP, 0);
    flushOut();
}
static const char* refused(void) {
    return S.refused;
}
static void fellBack(void) {
    directFellBack(0);
}
static void background(int close) {
    ssNetBackground(1, close);
}
static int keyed(void) {
    return RP->keyed;
}
static const KeptSide kSide = {begin, ssNetStop, frameOf,  rel,        fellBack, queued, kept,
                               namedLines, way, protocol, helloAgain, refused, &sMode, &sPrivate, background, ssNetPeerAway, keyed};
const KeptSide* keptSide(void) {
    return &kSide;
}
