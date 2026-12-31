/* online_kept_test: one side of a room, the game's own link (statesync_net_pc.c) and direct connection (online_ice_pc.c) as
 * they are. online_kept_side.c is compiled twice, the player's names apart (online_kept_check.py). */
#ifndef ONLINE_KEPT_H
#define ONLINE_KEPT_H
#include <stddef.h>
#include <stdint.h>

typedef struct KeptSide {
    int (*begin)(const char* code);
    void (*stop)(void);
    void (*frame)(unsigned frame);
    void (*rel)(uint32_t number, int bytes); /* one of the game's own reliable messages */
    void (*backlog)(void);                   /* the direct way went: what wasn't acknowledged goes again, a few each pump */
    int (*queued)(void);                     /* messages still to go for the first time, or again */
    int (*kept)(void);   /* the direct connection's lines still kept with their text */
    int (*named)(void);  /* ... those with a candidate, this computer's address */
    int (*way)(void);    /* 0 not linked, 1 the relay, 2 the hidden route, 3 direct */
    void (*protocol)(int n);         /* before begin (or before hello): this side plays another protocol */
    void (*hello)(void);             /* its hello once more, on the link as it is */
    const char* (*refused)(void);    /* why no session, as this side says it; "" none */
    int *mode, *isPrivate; /* the choice (port/online_direct.h); a friends' room, as this side knows */
    void (*background)(int close); /* the app goes to the background (1: its connections closed, iOS) */
    void (*away)(int player, int seconds); /* the host: that player said they step away for so long */
    int (*keyed)(void);  /* the other side's key is agreed on this link */
} KeptSide;
const KeptSide* keptSide(void);
const KeptSide* B_keptSide(void);

/* the relay between them (online_kept_test.c) */
int relayOpen(int side);
int relayState(int side);
void relaySend(int side, const void* p, size_t n);
size_t relayRead(int side, void* out, size_t cap);
int relayText(int side, char* out, size_t cap);
void relayClose(int side, int away);
size_t relayBacklog(int side);
/* the game's: a reliable message came; a sealed packet of the direct way goes */
void gameRel(int side, const uint8_t* p, size_t n);
void packetGoes(int side, const uint8_t* p, size_t n);
#define KEPT_TAG 16 /* PORT_SEAL_TAG */
#endif
