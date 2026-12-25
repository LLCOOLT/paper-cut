/* ice_tool: one side of a libjuice connection, or libjuice's TURN server, driven by lines on standard input and answering
 * by lines on standard output. For tools/port/ice_hostile.py, which plays the hostile player, and for any test that wants
 * a TURN server on this computer. Built three ways (CMakeLists.txt); ICE_TOOL_STOCK is the one with libjuice's own agent.c.
 *
 *   ice_tool turn BIND PORT FIRST_RELAY_PORT LAST_RELAY_PORT USER PASSWORD   until standard input ends
 *   ice_tool player TURN_HOST TURN_PORT USER PASSWORD BIND PORT FLAGS        BIND "-": all addresses; FLAGS: "relay" for
 *                                                                            the relay-only mode, "noturn", "stun"
 *   ice_tool rules                                                           the address rule it was built with
 *
 * A player's commands: start (its description, then gather), remote TEXT ('|' for a new line), cand LINE, done, send TEXT,
 * quit. Its answers: sdp TEXT, cand LINE, gathered, state NAME, recv TEXT, ret COMMAND CODE. */
#include "juice/juice.h"
#ifndef ICE_TOOL_STOCK
#include "juice_relay_only.h"
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void line(const char* what, const char* text, size_t n) {
    char out[JUICE_MAX_SDP_STRING_LEN + 64];
    size_t i, at = (size_t)snprintf(out, sizeof(out), "%s ", what);
    for (i = 0; i < n && at + 2 < sizeof(out); i++) {
        if (text[i] != '\r') {
            out[at++] = text[i] == '\n' ? '|' : text[i];
        }
    }
    out[at++] = '\n';
    fwrite(out, 1, at, stdout); /* (one write: libjuice's thread prints too) */
    fflush(stdout);
}

static void ret(const char* what, int code) {
    char out[64];
    snprintf(out, sizeof(out), "%s %d", what, code);
    line("ret", out, strlen(out));
}

static void onState(juice_agent_t* a, juice_state_t state, void* user) {
    const char* s = juice_state_to_string(state);
    (void)a, (void)user;
    line("state", s, strlen(s));
}

static void onCandidate(juice_agent_t* a, const char* sdp, void* user) {
    (void)a, (void)user;
    line("cand", sdp, strlen(sdp));
}

static void onGathered(juice_agent_t* a, void* user) {
    (void)a, (void)user;
    line("gathered", "", 0);
}

static void onRecv(juice_agent_t* a, const char* data, size_t size, void* user) {
    (void)a, (void)user;
    line("recv", data, size);
}

static void onLog(juice_log_level_t level, const char* message) {
    (void)level;
    fprintf(stderr, "juice: %s\n", message);
}

static int turn(char** v) {
    juice_server_credentials_t who;
    juice_server_config_t c;
    juice_server_t* s;
    memset(&who, 0, sizeof(who));
    memset(&c, 0, sizeof(c));
    who.username = v[4];
    who.password = v[5];
    c.credentials = &who;
    c.credentials_count = 1;
    c.max_allocations = 200;
    c.max_peers = 32;
    c.bind_address = v[0];
    c.port = (uint16_t)atoi(v[1]);
    c.relay_port_range_begin = (uint16_t)atoi(v[2]);
    c.relay_port_range_end = (uint16_t)atoi(v[3]);
    c.realm = "papercut-test";
    s = juice_server_create(&c);
    if (s == NULL) {
        fprintf(stderr, "ice_tool: no TURN server on %s:%s\n", v[0], v[1]);
        return 1;
    }
    line("turn", v[1], strlen(v[1]));
    while (getchar() != EOF) {
    }
    juice_server_destroy(s);
    return 0;
}

static int player(char** v) {
    static char in[JUICE_MAX_SDP_STRING_LEN * 2], sdp[JUICE_MAX_SDP_STRING_LEN];
    juice_turn_server_t t;
    juice_config_t c;
    juice_agent_t* a;
    memset(&t, 0, sizeof(t));
    memset(&c, 0, sizeof(c));
    t.host = v[0];
    t.port = (uint16_t)atoi(v[1]);
    t.username = v[2];
    t.password = v[3];
    c.concurrency_mode = JUICE_CONCURRENCY_MODE_POLL;
    if (strstr(v[6], "noturn") == NULL) {
        c.turn_servers = &t;
        c.turn_servers_count = 1;
    }
    if (strstr(v[6], "stun") != NULL) {
        c.stun_server_host = v[0];
        c.stun_server_port = t.port;
    }
    c.bind_address = strcmp(v[4], "-") != 0 ? v[4] : NULL;
    c.local_port_range_begin = c.local_port_range_end = (uint16_t)atoi(v[5]);
    c.cb_state_changed = onState;
    c.cb_candidate = onCandidate;
    c.cb_gathering_done = onGathered;
    c.cb_recv = onRecv;
    a = juice_create(&c);
    if (a == NULL) {
        return 1;
    }
#ifndef ICE_TOOL_STOCK
    if (strstr(v[6], "relay") != NULL) {
        ret("relay_only", juice_set_relay_only(a));
    }
#endif
    while (fgets(in, sizeof(in), stdin) != NULL) {
        char* arg;
        char* p;
        in[strcspn(in, "\r\n")] = '\0';
        arg = strchr(in, ' ');
        if (arg != NULL) {
            *arg++ = '\0';
        } else {
            arg = in + strlen(in);
        }
        if (strcmp(in, "start") == 0) {
            if (juice_get_local_description(a, sdp, sizeof(sdp)) == JUICE_ERR_SUCCESS) {
                line("sdp", sdp, strlen(sdp));
            }
            ret("start", juice_gather_candidates(a));
        } else if (strcmp(in, "sdp") == 0) {
            if (juice_get_local_description(a, sdp, sizeof(sdp)) == JUICE_ERR_SUCCESS) {
                line("sdp", sdp, strlen(sdp));
            }
        } else if (strcmp(in, "remote") == 0) {
            for (p = arg; *p != '\0'; p++) {
                *p = *p == '|' ? '\n' : *p;
            }
            ret("remote", juice_set_remote_description(a, arg));
        } else if (strcmp(in, "cand") == 0) {
            ret("cand", juice_add_remote_candidate(a, arg));
        } else if (strcmp(in, "done") == 0) {
            ret("done", juice_set_remote_gathering_done(a));
        } else if (strcmp(in, "send") == 0) {
            ret("send", juice_send(a, arg, strlen(arg)));
#ifndef ICE_TOOL_STOCK
        } else if (strcmp(in, "relay_only") == 0) {
            ret("relay_only", juice_set_relay_only(a));
#endif
        } else if (strcmp(in, "quit") == 0) {
            break;
        }
    }
    juice_destroy(a);
    return 0;
}

int main(int argc, char** argv) {
    juice_set_log_handler(onLog);
    juice_set_log_level(getenv("ICE_TOOL_DEBUG") != NULL ? JUICE_LOG_LEVEL_DEBUG : JUICE_LOG_LEVEL_WARN);
    if (argc == 8 && strcmp(argv[1], "turn") == 0) {
        return turn(argv + 2);
    }
    if (argc == 9 && strcmp(argv[1], "player") == 0) {
        return player(argv + 2);
    }
    if (argc == 2 && strcmp(argv[1], "rules") == 0) {
#ifndef ICE_TOOL_STOCK
        printf("%s\n", juice_relay_only_rules());
#else
        printf("stock\n");
#endif
        return 0;
    }
    fprintf(stderr, "ice_tool: see tests/port/ice_tool.c\n");
    return 2;
}
