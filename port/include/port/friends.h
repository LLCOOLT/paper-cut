#ifndef PORT_FRIENDS_H
#define PORT_FRIENDS_H

/* Friends (port/src/common/friends_pc.c): two players who both said yes in a room, and a room of their own. This file
 * joins the core (port/friends_core.h: the list, the secrets, the proofs) to the link, the menus and the rest of online
 * play. Its switch: PORT_ONL_FRIEND (port/online_switch.h), and Settings' Friends (labs.h "friends"); with either off
 * nothing here acts, as in 0.7.0.
 *
 * "pal" in a name: a friend of this list. online_social.h's portFriends*: 0.7.0's list of people met ("Played before"
 * on the page), which stays the letters' address book.
 *
 * Tests: $TTYD_FRIEND_AT=<frame>:<verb>[:<n>],...: add:<player>, mute:<player>, unmute:<player>, remove:<player>,
 * close:<player> (removed, and the room closed to new players), open (new players again), play:<i> (the list's i-th),
 * host / wait / stop (the answers to "isn't there yet"), leave, forget:<i>, keep:<i> and strange (its room
 * opened without being them), until:<n> (n friends), joined, out (no longer in a room), meet (the other game
 * came to its own as often: $TTYD_FRIEND_MEET), list (counts and states to the log); each waits until it can be done. $TTYD_FRIENDS_TEST=<n>: n made-up friends, for pictures. A question
 * asked of this player is answered by $TTYD_FIELD_ASK (port/field_ask.h). */

#include "port/statesync.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---- the link (statesync_*) ---- */

/* SS_R_FRIEND: between the host and one player, never passed on. The core's message (FcMsg) and the meeting it belongs
   to: what was sent before a line dropped is no part of the next meeting, whose key is another */
typedef struct FriendMsg {
    uint8_t step; /* FRIEND_*, the core's FC_* */
    uint8_t spare[3];
    uint32_t id;  /* the meeting: made from the link's key, the same at both ends */
    uint8_t a[16], b[16];
} FriendMsg;
enum { FRIEND_ASK = 1, FRIEND_YES, FRIEND_DONE, FRIEND_PROOF, FRIEND_STEPS };

/* the host: may this game come in as that player (session: its session id; known: it was in this session before)?
   0: turned away with the answer a removed player gets, which 0.7.0 knows too */
int portFriendsAdmit(int player, uint64_t session, int known);
/* both sides, once a new session with that player's game is agreed and before anything of it is taken or told: may it
   begin? 1 yes, 0 not yet (asked again each frame; only SS_R_FRIEND crosses meanwhile), -1 never (the link ends) */
int portFriendsProve(int player, uint64_t session);
void portFriendsRel(int from, const FriendMsg* m);
void portFriendsLinkFrame(void);
void portFriendsSession(int player, int fresh);
/* each frame, in a room or not (online_social_pc.c's portFriendsFrame) */
void portFriendsTick(void);

int portFriendsOn(void); /* the switch and the setting */
/* a room code (dash or not) of two friends' own room: never in a list, never shown on a network, never kept in a file
   others may read. 1 it is; out (16 bytes or NULL): the name its files go by instead */
int portFriendsNeverList(const char* code);
int portFriendsRoomName(const char* code, char* out, size_t size);

/* ---- the list ---- */

#define PORT_PALS_SHOWN 32 /* the core's FC_MAX */

typedef struct PortPal {
    uint32_t id; /* for this run */
    char name[32]; /* UTF-8, clean */
    int friendly;  /* 1 a friend; 0 not finished: both said yes, but it isn't known that it arrived */
    int muted;
    long long last; /* unix time last played with, 0 never */
    int player;     /* in this room now, proved: their player number, else 0 */
} PortPal;

int portPalCount(void);
int portPalAt(int i, PortPal* out); /* latest first; 0 past the last */
int portPalGet(uint32_t id, PortPal* out);
/* gone from this device with its secret: they can't come into your room as a friend, call you or write you letters any
   more, and aren't told. Works while they're away */
void portPalRemove(uint32_t id);
void portPalMute(uint32_t id, int on);
int portFriendsRoomPal(const char* code, PortPal* out); /* the friend whose own room that is: 1 */
int portPalMail(uint32_t id, char* out, size_t size); /* their letters address, 0 not known */

/* ---- a player in the room ---- */

enum {
    PORT_ADD_NONE,    /* nobody there, this player, or no friends in this build */
    PORT_ADD_CAN,
    PORT_ADD_ASKED,   /* asked: they haven't said yes (no answer and "Not now" look the same) */
    PORT_ADD_THEY,    /* they asked: adding is the yes */
    PORT_ADD_FRIENDS,
    PORT_ADD_OLD,     /* their Paper Cut can't (0.7.0, or friends off) */
    PORT_ADD_GUESTS,  /* neither of the two hosts: they add each other when one does */
    PORT_ADD_ADDRESS  /* by address: that link isn't sealed */
};
int portFriendsAddState(int player);
int portFriendsPlayerIs(int player, PortPal* out); /* the friend that player is (proved): 1 */
uint32_t portFriendsSameName(int player);          /* a friend of that player's name already, 0 none: ask if it's the same */
int portFriendsAdd(int player, uint32_t replaces, const char** why);

int portFriendsMuted(int player); /* their emotes, phrases, pings, letters and calls don't come in here */
void portFriendsMutePlayer(int player, int on);
int portFriendsLetterMuted(const char* address); /* letters_pc.c */
void portFriendsMailHeard(int player, const char* address);

/* the host's door: closed, only those who were in the room come in again */
int portFriendsDoorShut(void);
void portFriendsDoorSet(int shut);
int portFriendsRemoveClose(int player); /* removed, and the door closed. 1 told */

/* ---- "Play with <friend>" ---- */

enum {
    PORT_PLAY_IDLE,
    PORT_PLAY_TRYING,
    PORT_PLAY_NOBODY,  /* they aren't there: open the room, or wait */
    PORT_PLAY_WAIT,    /* asked again in a while */
    PORT_PLAY_STRANGER /* someone else has the room */
};
int portPalPlay(uint32_t id, const char** why); /* 0 and why (English) */
int portPalPlayState(PortPal* who, int* seconds); /* seconds: until it asks again (PORT_PLAY_WAIT) */
/* what went wrong when it wasn't just that nobody is there (English, or ""), as the room's note said it */
const char* portPalPlayWhy(void);
void portPalPlayOpen(void);
void portPalPlayWait(void);
void portPalPlayStop(void);
int portPalPlayHeld(void);  /* nobody there, and the relay still holds your room's code from the last time */
void portPalPlayDrop(void); /* another room goes on instead: nothing more is tried, and nothing is left */

#ifdef __cplusplus
}
#endif

#endif
