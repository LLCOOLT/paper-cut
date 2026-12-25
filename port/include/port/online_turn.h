#ifndef PORT_ONLINE_TURN_H
#define PORT_ONLINE_TURN_H

/* The hidden route's credential (online_turn_pc.c; docs/ONLINE_RELAY.md, "The faster route"): asked of the relay in one
 * word ("turn"), kept in memory only, never in a log, in whole or in part. The route itself is online_ice_pc.c's: UDP
 * through a TURN server, each game showing the other only the server's address. Nothing depends on it: without a
 * credential the relay's WebSocket carries the game.
 *
 * And a name looked up on a thread of its own: libjuice is only ever given numbers, as ending one of its connections
 * waits for its own lookup, seconds on a dead network. */

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct PortTurnServer {
    char addr[64];    /* a number */
    uint16_t port;
    const char* user; /* (the module's: read at once, never kept, never logged) */
    const char* pass;
    unsigned serial;  /* which credential: portTurnGood */
} PortTurnServer;

void portTurnBegin(int host);
void portTurnEnd(void);
/* each frame; up: the relay's connection is there (a new one: its answers of before don't count); need: a player is here
   whose game takes the hidden route too. 1: the word "turn" to the relay now */
int portTurnFrame(int up, int need, unsigned long long nowMs);
void portTurnPeer(void);    /* another player came in */
/* the relay's word after "turn " ("<seconds> <server> <user> <password>", "no <why> <seconds>", "stop <why>"):
   untrusted, a secret */
void portTurnWord(const char* text);
/* a route may be made: 1 now, 0 perhaps soon (asked, or its server's name is looked up), -1 not */
int portTurnReady(void);
int portTurnGet(PortTurnServer* out); /* 0 none */
/* how a route made with it went */
void portTurnRefused(unsigned serial);  /* the server didn't take it: asked once more, then none for a minute */
void portTurnSilent(unsigned serial, uint16_t port); /* the server never answered at that port: the other one next (once,
                                                        however many routes tried it) */
void portTurnWorked(unsigned serial);
void portTurnAgain(void);               /* a route ended: the relay is asked before the next one */
/* a route made with that credential: 0 to be closed now (ended, or told to stop), 1 good, 2 a newer one is here: make it
   again at a calm moment, 3 the same, within a minute and a half */
int portTurnGood(unsigned serial, unsigned long long nowMs);

/* a name's number, off the game's thread: IPv4 when there is one */
typedef struct PortNameLook PortNameLook;
PortNameLook* portNameLookStart(const char* host);               /* NULL: no memory */
int portNameLookDone(PortNameLook* l, char* out, size_t cap);    /* 1 found, 0 no such name, -1 under way */
void portNameLookFree(PortNameLook* l);                          /* (one under way frees itself) */

#ifdef __cplusplus
}
#endif

#endif
