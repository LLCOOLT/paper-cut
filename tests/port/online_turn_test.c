/* The hidden route's credential (port/src/common/online_turn_pc.c) alone: the relay's words, good, bad and garbled; when
 * it is asked; that nothing of a credential is ever printed. Run by tests/port/online_turn_check.py. */
#include "port/online_turn.h"
#include "port/online_sock.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define nap() Sleep(1)
#else
#include <unistd.h>
#define nap() usleep(1000)
#endif

static unsigned long long sNow = 1000;
static int sFailed, sLeaks;
unsigned long long ssNetMs(void);
void ssLog(const char* fmt, ...);
unsigned long long ssNetMs(void) {
    return sNow;
}
void ssLog(const char* fmt, ...) {
    char line[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    sLeaks += strstr(line, "SECRET") != NULL || strstr(line, "127.0.0") != NULL;
}

#define CHECK(x)                                                                                                       \
    do {                                                                                                               \
        if (!(x)) {                                                                                                    \
            sFailed++;                                                                                                 \
            printf("%d: %s\n", __LINE__, #x);                                                                          \
        }                                                                                                              \
    } while (0)

#define GOOD "3600 127.0.0.1:3500 userSECRET passSECRET"

static int frames(unsigned long long ms) { /* that long, 60 frames a second: how often it asked */
    int asks = 0;
    const unsigned long long until = sNow + ms;
    while (sNow < until) {
        sNow += 16;
        asks += portTurnFrame(1, 1, sNow);
    }
    return asks;
}

static void found(void) { /* its number looked up */
    int i;
    for (i = 0; i < 3000 && portTurnReady() == 0; i++) {
        portTurnFrame(1, 1, sNow);
        nap();
    }
}

static void start(void) {
    sNow += 1000000;
    portTurnBegin(1);
    CHECK(portTurnFrame(1, 0, sNow) == 0 && portTurnReady() == 0); /* (nobody here yet) */
    CHECK(portTurnFrame(1, 1, sNow) == 1 && portTurnFrame(1, 1, sNow) == 0);
}

int main(void) {
    static const char* const kBad[] = {
        "", " ", "3600", "3600 h", "3600 h u", "3600 h u p x", "0 h u p", "-5 h u p", "99999 h u p", "3600  h u p", "x h u p",
        "3600 h:0 u p", "3600 h:70000 u p", "3600 h: u p", "3600 :35 u p", "3600 h_h u p", "3600 h/../ u p", "3600 h u \x01p",
        "3600 h\xC3\xA9 u p", "3600 h u p ", "123456 h u p", "3600 [::1]:5 u p"};
    PortTurnServer s;
    char big[600];
    int i, k;
    unsigned first;
    CHECK(onlineNetStart());
    /* a good one */
    start();
    portTurnWord(GOOD);
    found();
    CHECK(portTurnReady() == 1 && portTurnGet(&s) && strcmp(s.addr, "127.0.0.1") == 0 && s.port == 3500 &&
          strcmp(s.user, "userSECRET") == 0 && strcmp(s.pass, "passSECRET") == 0);
    first = s.serial;
    CHECK(frames(2000000) == 0); /* (nothing asked while it is good) */
    CHECK(portTurnGood(first, sNow) == 1);
    /* a fifth of it left: asked once; the same again, then a new one: the old route is made again */
    CHECK(frames(900000) == 1);
    portTurnWord("3600 127.0.0.1:3500 user2SECRET passSECRET");
    CHECK(portTurnGood(first, sNow) == 2);
    found();
    CHECK(portTurnGet(&s) && s.serial != first && portTurnGood(s.serial, sNow) == 1);
    frames(620000);
    CHECK(portTurnGood(first, sNow) == 3);
    frames(100000);
    CHECK(portTurnGood(first, sNow) == 0);
    /* a route gone: asked before the next */
    portTurnAgain();
    CHECK(portTurnReady() == 0 && frames(1000) == 1);
    /* told to stop: over at once, not asked for a minute */
    portTurnWord("stop busy");
    CHECK(portTurnGood(s.serial, sNow) == 0 && portTurnReady() == -1 && !portTurnGet(&s) && frames(59000) == 0 &&
          frames(3000) == 1);
    /* no */
    portTurnWord("no today 7200");
    CHECK(portTurnReady() == -1 && frames(7190000) == 0 && frames(20000) == 1);
    portTurnWord("no wait 5");
    CHECK(frames(29000) == 0 && frames(2000) == 1);
    portTurnWord("no alone 0");
    CHECK(frames(600000) == 0);
    portTurnPeer();
    CHECK(frames(1000) == 1);
    portTurnWord("no off 0");
    portTurnPeer();
    CHECK(frames(4000000) == 0 && portTurnReady() == -1);
    CHECK(portTurnFrame(0, 1, sNow) == 0 && frames(100) == 1); /* (another connection) */
    /* nobody answers (a relay from before) */
    CHECK(frames(4000000) == 0 && portTurnReady() == -1);
    /* a late one still is good */
    portTurnWord(GOOD);
    found();
    CHECK(portTurnReady() == 1);
    /* refused by its server: asked once more, then a minute's rest */
    CHECK(portTurnGet(&s));
    portTurnRefused(s.serial);
    CHECK(portTurnReady() == 0 && frames(1000) == 1);
    portTurnWord(GOOD);
    found();
    CHECK(portTurnGet(&s));
    portTurnRefused(s.serial);
    CHECK(portTurnReady() == -1 && frames(58000) == 0);
    /* no port named: 3478, then 443 */
    start();
    portTurnWord("3600 127.0.0.1 uSECRET pSECRET");
    found();
    CHECK(portTurnGet(&s) && s.port == 3478);
    portTurnSilent(s.serial, 3478);
    portTurnSilent(s.serial, 3478); /* (two players' routes tried it at once: one change of port, not two) */
    CHECK(portTurnGet(&s) && s.port == 443);
    portTurnSilent(s.serial, 443);
    CHECK(portTurnGet(&s) && s.port == 3478);
    /* never asked: not taken */
    portTurnBegin(0);
    portTurnFrame(1, 0, sNow);
    portTurnWord(GOOD);
    CHECK(portTurnReady() == 0 && !portTurnGet(&s));
    /* broken ones */
    for (i = 0; i < (int)(sizeof(kBad) / sizeof(kBad[0])); i++) {
        start();
        portTurnWord(kBad[i]);
        found();
        CHECK(portTurnReady() == -1 && !portTurnGet(&s));
        CHECK(frames(29000) == 0 && frames(2000) == 1);
    }
    start();
    memset(big, 'S', sizeof(big));
    memcpy(big, "3600 h ", 7);
    big[300] = ' ';
    big[505] = '\0';
    portTurnWord(big);
    CHECK(!portTurnGet(&s));
    srand(5);
    for (i = 0; i < 200000; i++) {
        char w[128];
        if (i % 500 == 0) {
            portTurnBegin(1);
            portTurnFrame(1, 1, sNow += 5000);
        }
        snprintf(w, sizeof(w), "%s", i % 3 == 0 ? "stop busy" : i % 3 == 1 ? "no wait 60" : GOOD);
        for (k = rand() % 4; k > 0; k--) {
            w[rand() % (int)strlen(w)] = (char)(1 + rand() % 255);
        }
        portTurnWord(w);
        portTurnGood((unsigned)(rand() % 5), sNow);
    }
    /* the name's thread: let go at once, many times; a name there isn't */
    for (i = 0; i < 200; i++) {
        portNameLookFree(portNameLookStart("127.0.0.1"));
    }
    portTurnEnd();
    CHECK(sLeaks == 0);
    nap();
    printf(sFailed ? "online_turn_test: %d FAILED\n" : "online_turn_test: ok\n", sFailed);
    return sFailed != 0;
}
