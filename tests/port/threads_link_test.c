/* The relay's connection (port/src/common/online_ws_pc.c, as it is) under the thread checker (tests/port/threads_check.py),
 * to a server on this computer that sends back what comes: the game's thread queues and takes while the connection's own
 * thread writes and reads; links given up while they connect, while they are full and after the server's end, the next one
 * begun at once each time, as the game does after a dropped line.
 *   threads_link_test     "0 failed"; the checker's own reports come from clang's -fsanitize=thread */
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

static int sFailed;
static void check(int ok, const char* what) {
    if (!ok) {
        printf("  FAIL: %s\n", what);
        sFailed++;
    }
}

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

/* one player's connection at the server: the upgrade, then each binary message back as it came and "hello" before the first */
static int serve(void* at) {
    static const unsigned char kHello[] = {0x81, 5, 'h', 'e', 'l', 'l', 'o'};
    const Socket s = *(Socket*)at;
    unsigned char* in = (unsigned char*)malloc(MAX_FRAME + 10);
    char req[2048], concat[128];
    unsigned char digest[20], accept64[64];
    size_t n = 0;
    char* key;
    free(at);
    while (n < sizeof(req) - 1 && readN(s, (unsigned char*)req + n, 1)) {
        req[++n] = '\0';
        if (strstr(req, "\r\n\r\n") != NULL || (unsigned char)req[0] == 0x16) { /* (0x16: a TLS hello, which it doesn't speak) */
            break;
        }
    }
    key = strstr(req, "Sec-WebSocket-Key: ");
    if (n > 0 && key != NULL) {
        snprintf(concat, sizeof(concat), "%.24s258EAFA5-E914-47DA-95CA-C5AB0DC85B11", key + 19);
        mbedtls_sha1((const unsigned char*)concat, strlen(concat), digest);
        mbedtls_base64_encode(accept64, sizeof(accept64), &n, digest, sizeof(digest));
        snprintf(req, sizeof(req), "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                 "Sec-WebSocket-Accept: %.*s\r\n\r\n", (int)n, accept64);
        send(s, req, (int)strlen(req), 0);
        send(s, (const char*)kHello, sizeof(kHello), 0);
        for (;;) {
            unsigned char h[14], out[10];
            size_t len, head, i, o = 2;
            if (!readN(s, h, 2)) {
                break;
            }
            len = h[1] & 0x7F;
            head = len == 126 ? 2 : len == 127 ? 8 : 0;
            if (!readN(s, h + 2, head + 4)) {
                break;
            }
            for (i = 0, len = head > 0 ? 0 : len; i < head; i++) {
                len = len << 8 | h[2 + i];
            }
            if (len > MAX_FRAME || !readN(s, in, len) || (h[0] & 15) == 8) {
                break;
            }
            for (i = 0; i < len; i++) {
                in[i] ^= h[2 + head + (i & 3)];
            }
            if ((h[0] & 15) != 2) {
                continue;
            }
            out[0] = 0x82;
            if (len < 126) {
                out[1] = (unsigned char)len;
            } else {
                out[1] = 126;
                out[2] = (unsigned char)(len >> 8);
                out[3] = (unsigned char)len;
                o = 4;
            }
            if (send(s, (const char*)out, (int)o, 0) <= 0 || send(s, (const char*)in, (int)len, 0) <= 0) {
                break;
            }
            if (len > 0 && in[0] == 'Q') { /* (the server's end: closed without a word) */
                break;
            }
        }
    }
    free(in);
    closeSocket(s);
    return 0;
}

static int listenMain(void* at) {
    const Socket l = *(Socket*)at;
    for (;;) {
        Socket* s = (Socket*)malloc(sizeof(Socket));
        *s = accept(l, NULL, NULL);
        if (*s == BAD_SOCKET) {
            free(s);
            return 0;
        }
        SDL_DetachThread(SDL_CreateThread(serve, "a player at the server", s));
    }
}

int main(void) {
    static Socket l;
    static unsigned char out[5000], in[70000];
    struct sockaddr_in a;
    socklen_t aLen = sizeof(a);
    char url[2][64], text[600];
    int round;
    onlineNetStart();
    l = socket(AF_INET, SOCK_STREAM, 0);
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(l, (struct sockaddr*)&a, sizeof(a)) != 0 || listen(l, 16) != 0 ||
        getsockname(l, (struct sockaddr*)&a, &aLen) != 0) {
        printf("FAILED: no server\n");
        return 1;
    }
    SDL_DetachThread(SDL_CreateThread(listenMain, "the server", &l));
    snprintf(url[0], sizeof(url[0]), "ws://127.0.0.1:%d/room", ntohs(a.sin_port));
    snprintf(url[1], sizeof(url[1]), "wss://127.0.0.1:%d/room", ntohs(a.sin_port)); /* (its handshake fails: TLS once a link) */
    for (round = 0; round < 24; round++) {
        const int kind = round % 6;
        size_t sent = 0, came = 0, i;
        int k, hello = 0, right = 1;
        check(portWsOpen(url[kind == 5]), "a link begun");
        if (kind == 0) {
            continue; /* (given up at once: the next one's open closes it) */
        }
        for (k = 0; k < 1000 && portWsState() == PORT_WS_OPENING; k++) {
            portWsBacklog();
            SDL_Delay(5);
        }
        if (kind == 5) {
            check(portWsState() == PORT_WS_CLOSED && portWsError()[0] != '\0', "a server without TLS is an error");
            continue;
        }
        check(portWsState() == PORT_WS_OPEN, "the link is open");
        for (k = 0; k < 2000 && (k < 200 || came < sent); k++) {
            if (k < 200) {
                const size_t len = 1 + (size_t)(k * 37 + round * 11) % (sizeof(out) - 1);
                for (i = 0; i < len; i++) {
                    out[i] = (unsigned char)((sent + i) % 60); /* (never a 'Q') */
                }
                portWsSend(out, len);
                sent += len;
                if (k % 50 == 9) {
                    portWsSendText("list");
                }
            } else {
                SDL_Delay(2);
            }
            for (;;) {
                const size_t n = portWsRead(in, sizeof(in));
                for (i = 0; i < n; i++) {
                    right &= in[i] == (unsigned char)((came + i) % 60);
                }
                came += n;
                if (n == 0) {
                    break;
                }
            }
            hello += portWsText(text, sizeof(text));
            if (kind == 1 && k == 120) {
                break; /* (left while it is full) */
            }
            if (kind == 2 && k == 120) {
                portWsSend("Q", 1);
                break;
            }
        }
        check(right, "what comes back is what went, in order");
        if (kind >= 3) {
            check(came == sent && hello == 1, "all of it, and the server's word once");
        }
        if (kind == 2) {
            for (k = 0; k < 1000 && portWsState() == PORT_WS_OPEN; k++) {
                portWsRead(in, sizeof(in));
                portWsBacklog();
                SDL_Delay(5);
            }
            check(portWsState() == PORT_WS_CLOSED, "the server's end ends the link");
        }
        if (kind == 3) {
            portWsCloseAway(0);
        } else if (kind == 4) {
            portWsClose();
            check(portWsState() == PORT_WS_IDLE, "closed: idle");
        }
    }
    portWsClose();
    SDL_Delay(1500); /* (the last threads' ends are looked at too) */
    printf("threads_link_test: %d failed\n", sFailed);
    fflush(stdout);
    _Exit(sFailed != 0);
}
