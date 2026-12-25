/* The relay's connection (port/src/common/online_ws_pc.c, as it is) to a server on this computer that stops reading for a
 * while, as a network that stands still: what still leaves once it goes on. Run by tests/port/online_ws_check.py.
 *
 *   online_ws_test away|held|leave
 *
 * away: a link given up drops the games' messages still queued (one may hold a player's address), and still says its words
 * to the relay and "going away". held (the app goes to the background) and leave: every last word goes, in order, then the close. */
#include "../../port/src/common/online_ws_pc.c"

void portCrashThreadInit(void) {}
int portOnlinePsaInit(void) {
    return psa_crypto_init() == PSA_SUCCESS;
}
const char* portOnlineRelayAnswer(int code, const char* why, int* kind) {
    (void)code, (void)kind;
    return why;
}
void portOnlineRelayText(const char* head, const char* line, char* out, size_t cap) {
    (void)head;
    snprintf(out, cap, "%s", line);
}

#define PIECE 60000
#define FIRST 400 /* more than the system's buffers take */
#define THEN 9

static int readN(Socket s, unsigned char* p, size_t n) {
    while (n > 0) {
        const int got = (int)recv(s, (char*)p, (int)n, 0);
        if (got <= 0) {
            return 0;
        }
        p += got;
        n -= (size_t)got;
    }
    return 1;
}

static int fails(const char* what) {
    printf("FAILED: %s\n", what);
    return 1;
}

int main(int argc, char** argv) {
    static unsigned char piece[PIECE], in[MAX_FRAME];
    const char* name = argc > 1 ? argv[1] : "";
    const int away = strcmp(name, "away") == 0, leave = strcmp(name, "leave") == 0;
    struct sockaddr_in a;
    socklen_t aLen = sizeof(a);
    char url[64], req[2048], concat[128];
    unsigned char digest[20], accept64[64];
    size_t n = 0, i;
    int small = 16384, whole = 0, then = 0, said = 0, code = 0, next = 0;
    char* key;
    Socket l, s;
    onlineNetStart();
    l = socket(AF_INET, SOCK_STREAM, 0);
    setsockopt(l, SOL_SOCKET, SO_RCVBUF, (const char*)&small, sizeof(small));
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(l, (struct sockaddr*)&a, sizeof(a)) != 0 || listen(l, 1) != 0 ||
        getsockname(l, (struct sockaddr*)&a, &aLen) != 0) {
        return fails("no server");
    }
    snprintf(url, sizeof(url), "ws://127.0.0.1:%d/room", ntohs(a.sin_port));
    if (!portWsOpen(url) || (s = accept(l, NULL, NULL)) == BAD_SOCKET) {
        return fails("no connection");
    }
    while (n < sizeof(req) - 1 && readN(s, (unsigned char*)req + n, 1)) {
        req[++n] = '\0';
        if (strstr(req, "\r\n\r\n") != NULL) {
            break;
        }
    }
    key = strstr(req, "Sec-WebSocket-Key: ");
    if (key == NULL) {
        return fails("no upgrade");
    }
    snprintf(concat, sizeof(concat), "%.24s258EAFA5-E914-47DA-95CA-C5AB0DC85B11", key + 19);
    mbedtls_sha1((const unsigned char*)concat, strlen(concat), digest);
    mbedtls_base64_encode(accept64, sizeof(accept64), &n, digest, sizeof(digest));
    snprintf(req, sizeof(req), "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
             "Sec-WebSocket-Accept: %.*s\r\n\r\n", (int)n, accept64);
    send(s, req, (int)strlen(req), 0);
    for (i = 0; i < 500 && portWsState() != PORT_WS_OPEN; i++) {
        SDL_Delay(10);
    }
    if (portWsState() != PORT_WS_OPEN) {
        return fails("never open");
    }
    /* the network stands still with much of it on its way (held in the thread's send); then more is queued behind */
    memset(piece, 'x', sizeof(piece));
    for (i = 0; i < FIRST; i++) {
        portWsSend(piece, sizeof(piece));
        if (i % 20 == 19) {
            SDL_Delay(10); /* (in parts: Windows takes one send whole, however big, while any room is left) */
        }
    }
    SDL_Delay(500);
    n = portWsBacklog();
    if (n == 0) {
        return fails("nothing waited");
    }
    for (i = 0; i < THEN; i++) { /* (a frame of each length's kind) */
        const size_t len = i % 3 == 0 ? 40 : i % 3 == 1 ? 400 : 70000;
        memset(in, 'a', len);
        in[0] = (unsigned char)('0' + i);
        portWsSend(in, len);
        if (i == 4) {
            portWsSendText("drop guest");
        }
    }
    if (leave) {
        portWsClose();
    } else {
        portWsCloseAway(!away);
    }
    SDL_Delay(300);
    /* it goes on */
    for (;;) {
        unsigned char h[14];
        size_t len, head = 0;
        if (!readN(s, h, 2)) {
            break;
        }
        len = h[1] & 0x7F;
        head = len == 126 ? 2 : len == 127 ? 8 : 0;
        if (!readN(s, h + 2, head + 4)) {
            return fails("cut inside a frame");
        }
        for (i = 0, len = head > 0 ? 0 : len; i < head; i++) {
            len = len << 8 | h[2 + i];
        }
        if (len > sizeof(in) || !readN(s, in, len)) {
            return fails("cut inside a frame");
        }
        for (i = 0; i < len; i++) {
            in[i] ^= h[2 + head + (i & 3)];
        }
        if ((h[0] & 15) == 2 && in[0] == 'x') {
            whole++;
        } else if ((h[0] & 15) == 2) {
            then += in[0] == '0' + next++;
        } else if ((h[0] & 15) == 1) {
            said += len == 10 && memcmp(in, "drop guest", 10) == 0 && (away || then == 5);
        } else if ((h[0] & 15) == 8) {
            code = in[0] << 8 | in[1];
            break;
        }
    }
    printf("%s: %d of %d on their way came, then %d of %d queued behind them, the words to the relay %d, closed %d\n",
           name, whole, FIRST, then, THEN, said, code);
    /* (away: what the thread hadn't begun to write yet is dropped with the rest) */
    if ((away ? whole == 0 : whole != FIRST) || said != 1 || then != (away ? 0 : THEN) || code != (leave ? 1000 : 1001)) {
        return fails(away ? "a link given up says more than it may, or not its words" : "the last words didn't all go");
    }
    return 0;
}
