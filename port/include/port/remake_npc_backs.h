#ifndef PORT_REMAKE_NPC_BACKS_H
#define PORT_REMAKE_NPC_BACKS_H
/* When a townsperson shows his back (the remake look, a linked copy): the remake draws every NPC from the front alone
 * but for the moments its scripts say otherwise, by name. Those calls are read from the player's own scripts into a
 * table (port/src/common/remake_npc_backs_read.c, on the scripts' prep thread, kept in the user folder), and matched
 * here with the GameCube's scene: the same NPC names, the same message labels (port/src/common/remake_npc_backs_pc.c).
 * Drawing alone: nobody is turned by it. $TTYD_REMAKE_NPC_BACKS=0: off;
 * 2 (tests): every moment of a room runs all the time. */
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

struct NpcEntry;

/* one moment (names in UTF-8 as the scripts have them) */
typedef struct RtNpcBack {
    char place[16];  /* a room's name, or an area's three letters */
    char who[64];    /* the NPC's name; "@player", "@party": his back taken away meanwhile (off) */
    char from[40];   /* live once this message has been printed ("": from the scene's start) */
    char to[40];     /* and until this one is ("": until the room is left) */
    char model[64];  /* his kind in the model tables ("": not found) */
    char func[80];   /* the script function, for the log */
    int placed;      /* 1: he stands so from the room's load, at the story steps below; 0: a scene's */
    int off;         /* 1: backs taken away, not given */
    int nSeq;        /* the GameCube story steps (GSW 0) it holds in, windows; 0 any */
    short seq[4][2];
} RtNpcBack;

/* reads the table from the remake's scripts (the prep thread, the lock held; about as long as the scripts' own first
 * reading; yields the lock between modules through `yield`, may be NULL). *out malloc'd; the count, -1 no files.
 * skipped: calls whose NPC can't be told */
int rtNpcBacksRead(RtNpcBack** out, int* skipped, void (*yield)(void));

/* evt_msg.c's message labels as they are printed (through portRemakeShotMsg) */
void portRemakeNpcBacksMsg(const char* label);
/* the NPC about to be drawn: his back model ("character/..."), or NULL when the room has no such moment for him;
 * *live: 1 while one runs */
const char* portRemakeNpcBackFor(const struct NpcEntry* npc, int* live);
/* whether a scene has taken the player's (0) or the partner's (1) back away just now */
int portRemakeNpcBacksOff(int party);
/* his back was on screen (the log: moments that end without one) */
void portRemakeNpcBackShown(const struct NpcEntry* npc);

#ifdef __cplusplus
}
#endif
#endif
