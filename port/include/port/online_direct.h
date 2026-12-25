#ifndef PORT_ONLINE_DIRECT_H
#define PORT_ONLINE_DIRECT_H
/* Direct connection as the player's choice (port/src/common/online_direct_pc.c, its connection port/online_ice.h):
 * Off, Friends' rooms or All rooms, each player's own. The other game sees this one's internet address, so nothing
 * goes direct that its player didn't say yes to, on both sides.
 *
 * Two settings, one row (Multiplayer, Direct connection: online_direct.cpp): online_direct (0.5.1's switch: every
 * room) and online_direct_friends (0 never chosen, 1 yes, 2 no: friends' rooms).
 *
 * A friends' room is one joined by its code alone. The host's game knows: never in the room list (nor the raid
 * board's), never shown on the network. It tells its players' games (PORT_ICE_ROOM; an older host says nothing, and
 * its room is no friends' room), and a room found in a list is none whatever its host says. One that a stranger
 * could have found once isn't one again: for its code, on this computer (online_public.txt: rooms' public halves).
 *
 * Nobody is asked about it: a player who never chose is Off (online_direct_friends 0). 0.7.1's test builds asked in a
 * friends' room; what was answered there (1 or 2) counts on. */

#ifdef __cplusplus
extern "C" {
#endif

enum { PORT_DIRECT_OFF, PORT_DIRECT_FRIENDS, PORT_DIRECT_ALL };

int portDirectMode(void); /* the player's choice (declares its settings) */
void portDirectModeSet(int mode);

/* statesync_net_pc.c: a room's session begins, by that code */
void portDirectRoomBegin(int host, const char* code);
/* a room about to be joined by that code was found in a list (the room list, the raid board, this network) */
void portDirectFoundListed(const char* code);
/* a player's game: its host's word of the room (online_ice_pc.c) */
void portDirectHostSays(int isPrivate);
/* this room is a friends' room, as far as this game knows */
int portDirectRoomPrivate(void);
/* strangers may be in this room: 1 it's listed, shown on a network or was found in a list; -1 a 0.7.1 host that hasn't
   said yet; 0 no (or no room, or an older host, which never says) */
int portDirectStrangers(void);

/* each game frame (online_status_pc.c's) */
void portDirectFrame(void);

#ifdef __cplusplus
}
#endif
#endif
