/* Online play's direct connection (port/src/common/online_ice_pc.c): a room's two games (the host and
 * one of its players) reach each other over UDP when their networks let them, found with ICE (libjuice,
 * its STUN at Cloudflare, no TURN), the relay carrying the offer, the answer and the candidates (sealed
 * reliable messages, SS_R_DIRECT) and staying open, quiet, as the way back. Every packet is sealed with the
 * pair's key (online_seal_pc.c's PORT_SEAL_PACKET channel: its own count, replays dropped). The messages
 * (statesync_net_pc.c's [u32 length][u8 type][payload]) ride in packets of up to PORT_ICE_MTU bytes,
 * several to a packet, a long one in pieces (up to PORT_ICE_BIG); a bigger one goes by the relay. The
 * reliable ones stay statesync_net_pc.c's (numbered, acknowledged, sent again after the measured
 * round trip: portIceRtoMs); a late unreliable one (older than one of its player, kind and controller already
 * taken: port/online_line.h) is dropped.
 * The hidden route (0.7.1, part PORT_ONL_ROUTE, with a game that takes it too): the same, but each side's libjuice talks
 * to a TURN server only (port/online_turn.h, juice_relay_only.h) and tells the other nothing but its address there, so
 * nobody is asked. Direct, where both players chose it, is tried first. Either is looked for as soon as the players
 * meet, and used once the join's burst is through (3 s at most).
 * Two seconds with nothing from the other game though its words come by the relay: back on the relay at once
 * (what wasn't acknowledged goes again there), and tried again later; nothing by either way, the other game
 * stands still and the way is kept (20 s). From 0.6 s quiet the messages go both ways meanwhile.
 *
 * Each player's own choice (port/online_direct.h: Off, Friends' rooms, All rooms; off until they say yes: the
 * other game would see this one's internet address, which the relay never shows), wanted in both games.
 * $TTYD_SYNC_DIRECT=force|off (tests) overrides it;
 * $TTYD_SYNC_STUN=<host>:<port>|none another STUN server or none; $TTYD_SYNC_UDP_FAULTS (tests):
 * drop:<percent>, dup:<percent>, delay:<min>-<max> (ms, so packets reorder), blackhole_at:<frame>[-<frame>]
 * (nothing passes either way: the stall), blackhole_up:<ms>-<ms> (the same by the clock, from the first way up),
 * nocand (the other's candidates ignored: ICE fails, as across
 * two strict NATs), and a line in tools/port/netshape.py's words (port/online_faults.h PortNetLine: lat, jitter, loss,
 * burst, stall, stall_every, bw, seed, line:far...; its clock from the first link to the other game), comma-separated. Not in the browser (no UDP): every call does nothing there. */
#ifndef PORT_ONLINE_ICE_H
#define PORT_ONLINE_ICE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PORT_ICE_LINKS 3   /* online_link.h's PORT_SEAL_LINKS: the host's three players, a player's host */
#define PORT_ICE_MTU 1150  /* a packet's messages at most (sealed: + 8 count + 16 tag + 1 kind) */
#define PORT_ICE_BIG 32768 /* a message longer than this goes by the relay */

typedef struct PortIceHooks {
    /* a reliable SS_R_DIRECT message (offer, answer, candidates...) to that link's game, over the relay */
    void (*signal)(int link, const void* p, size_t n);
    /* a whole message that came direct, as from the relay ([u32 length][u8 type] taken off) */
    void (*deliver)(int link, int type, const uint8_t* p, size_t n);
    /* the direct way went (quiet, or the other side said so): what wasn't acknowledged again, by the relay */
    void (*fellBack)(int link);
    void (*log)(const char* line);
    /* when (ssNetMs) that link's game was last heard by the relay, 0 never */
    unsigned long long (*relayHeard)(int link);
    /* the reliable messages so far to that link's game are all there (the join's burst is through) */
    int (*settled)(int link);
    /* a moment nobody minds a second or two by the relay */
    int (*calm)(void);
    /* that link's try is over: its lines not acknowledged yet are kept without their text from here on */
    void (*over)(int link);
} PortIceHooks;

/* a room's session (host: this game offers; sealed: 0 for the tests' stand-in relay, unsealed) */
void portIceBegin(int host, int sealed, const PortIceHooks* hooks);
void portIceEnd(void);
/* each pump, each link: its player, whether the relay's link to it is up with the hellos in (else
   the direct way stops), the frame (the faults' clock) */
void portIceHiddenTo(int link, int able); /* before it: that game takes the hidden route (SS_ABIL_TURN, both) */
void portIceTick(int link, int player, int linked, unsigned frame, unsigned long long now);
/* an SS_R_DIRECT message from that link's game */
void portIceSignalIn(int link, const uint8_t* p, size_t n);
/* asked as each SS_R_DIRECT message (its payload) goes, the first time or again: 0 its text may not leave this computer
   now (a try that is over, or a direct one without both yeses at this moment: it goes empty, its number kept); 1 it may;
   2 it may, and it is a direct try's (this computer's addresses): on its way at once, waiting nowhere */
int portIceMayGo(int link, const uint8_t* p, size_t n);
/* a yes to a direct connection was taken back, this player's or theirs: what holds an address and hasn't left yet mustn't */
int portIceTakenBack(int link);
/* the link's key gone (it's agreed again): the direct way too */
void portIceStop(int link);
int portIceUp(int link);   /* messages to that game go direct */
int portIceHidden(int link); /* ... by the hidden route (port/online_turn.h): neither game sees the other's address */
/* the way there fills up (its round trip rises, or rises with loss; never loss alone): fewer places go */
int portIceSlow(int link);
/* the direct line has room for a moving player's place every frame: no queue on it, less than one packet in eight lost,
   both told by the other game; never the hidden route, whose relay carries every byte */
int portIceRoomy(int link);
int portIceDual(int link); /* ...and by the relay as well (the direct way looks shaky) */
/* one message [u32 length][u8 type][payload] direct: 1 taken, 0 not (too big: the relay's) */
int portIceSend(int link, const void* msg, size_t len);
void portIceFlush(void);    /* the messages so far onto the wire (every link's) */
/* that link's messages waiting to go, and onto the wire: at the link's pace, with its relay batch
   (statesync_net_pc.c flushPeer: the same pace either way) */
int portIcePending(int link);
void portIceFlushLink(int link);
int portIceRtt(int link);   /* the round trip that way, smoothed, ms (300 before one is known) */
/* 1: nothing of this game's is known to have come there lately; *there: when what last came went (0 not known) */
int portIceQuiet(int link, unsigned long long* there);
/* that player's game takes messages as what changed in them (SS_ABIL_DELTA) */
void portIceDeltaTo(int link, int able);
int portIceRtoMs(int link); /* a reliable message's wait before it's sent again on the direct way */
/* the setting, or the tests' $TTYD_SYNC_DIRECT: this game takes direct connections */
int portIceWanted(void);
int portIceAvailable(void); /* this build has it (not the browser's) */

/* for the reports: how that link's direct way does (no address, ever); 0: never tried */
typedef struct PortIceStats {
    int up, rttMs, jitterMs; /* (-1: not measured) */
    unsigned tries, ups, fallbacks, upSeconds;
} PortIceStats;
int portIceStats(int link, PortIceStats* out);

/* the reliable signalling message (SS_R_DIRECT): this head, then the text (no terminating 0) */
typedef struct PortIceSig {
    uint8_t op; /* PORT_ICE_* below */
    uint8_t spare[3]; /* ROOM: [0] 1 a friends' room, 0 one strangers can find; WANT: [0] 1 yes, 0 no;
                         OFFER, NO, DOWN: [0] 1 the hidden route (only to a game with SS_ABIL_TURN); DOWN: [1] 1 made
                         again at once */
    uint32_t gen; /* the host's try it belongs to (an older try's are let go); ROOM, WANT: which word of the room */
} PortIceSig;
enum {
    PORT_ICE_OFFER = 1,  /* host: its description (ICE ufrag, password, options) */
    PORT_ICE_ANSWER = 2, /* player: its own */
    PORT_ICE_CAND = 3,   /* either: one candidate line */
    PORT_ICE_DONE = 4,   /* either: no more candidates */
    PORT_ICE_NO = 5,     /* player: not wanted here (its setting off), or no UDP */
    PORT_ICE_DOWN = 6,   /* either: this try is over (failed, or quiet): the relay again */
    /* 0.7.1 (0.7.0 passes them by): */
    PORT_ICE_ROOM = 7, /* host: a friends' room or not (port/online_direct.h), as the link is made and as it changes */
    PORT_ICE_WANT = 8, /* player: whether direct is wanted here, in answer to each ROOM (its gen) and as it changes:
                          no offer (the host's addresses follow it) goes to one who hasn't said yes */
};

#ifdef __cplusplus
}
#endif

#endif
