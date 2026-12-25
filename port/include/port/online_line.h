#ifndef PORT_ONLINE_LINE_H
#define PORT_ONLINE_LINE_H

/* The rules of online play's line itself (port/src/common/online_line_pc.c), without a socket or a game, so that
 * tests/port/online_line_test.c runs them alone. statesync_net_pc.c and online_ice_pc.c use them; the part's switch is
 * PORT_ONL_NET (port/online_switch.h).
 *
 * - Which news replaces which: a place, a list or a controller is only ever replaced by a newer one of the same player,
 *   kind and controller (or part of a list). By the message's outer type alone, player 3's place threw away player 2's.
 * - What waits on a stream that doesn't move: the newest of each, not all of them. Never where a player stops (it goes at
 *   once), and never half of what is said in one moment.
 * - A controller's presses: a message in which a button changed is never thrown away, whatever happens to the line.
 * - When a reliable message goes again by UDP, and how much of that at once.
 * Times are the game's own clock in ms (ssNetMs). */

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* ---- which news replaces which ---- */

#define PORT_LINE_KEYS 897
/* an unreliable message (its type, its payload): what it is news of, 1 to PORT_LINE_KEYS - 1; 0: never late, never
   replaced (the reliable layer's own, the pings) */
unsigned portLineKey(int type, const uint8_t* p, size_t n);
/* an NPC list with its owner's number after it (ListTail), also one passed on: who takes it puts the lists in order by
   that number, so none is late on the way */
int portLineNumbered(int type, const uint8_t* p, size_t n);
/* a message of that key that came in packet `count`: 1 when a newer one is in already (newest: PORT_LINE_KEYS counts) */
int portLineLate(uint64_t* newest, unsigned key, uint64_t count);

/* how long a body has stood, a byte of a place's (statesync_pc.c STANDS_MOST: frames, the place's + 16 * the direction's): it
   stands, and looks one way */
static inline int portLineStood(uint8_t stands) {
    return (stands & 15) != 0 && stands >> 4 != 0;
}
/* that message is a place (a player's or a guest's own character, also one passed on) at which somebody stopped just
   now or, standing there, finished turning, or everyone stands: whoever has it carries nobody on past it. Few of them go: a
   still place's wait is long. Who walks is never one of them, whichever way they look */
#define PORT_LINE_STOPPED 6 /* frames: "just now" */
int portLineStops(int type, const uint8_t* p, size_t n);

/* ---- what waits while a stream stands still ---- */

#define PORT_LINE_HELD 64
typedef struct PortLineHeld {
    uint8_t* data;
    size_t len, cap;
    unsigned key;
    uint64_t order;
    unsigned long long at; /* since when it waits */
} PortLineHeld;
typedef struct PortLineHold {
    PortLineHeld h[PORT_LINE_HELD];
    int n;
    uint64_t order;
    unsigned replaced; /* (for the log) */
} PortLineHold;
/* that message waits, in place of an older one of its key (of a place or an own character the last two wait: the other
   game carries a character on between places by the last two sent); 0: no memory */
int portLineHoldPut(PortLineHold* w, unsigned key, const void* msg, size_t len, unsigned long long now);
/* the longest waiting one, out of the hold (its bytes stand until the next Put); 0: none. One that waited longer than
   PORT_LINE_HELD_MS is let go: every hold lets its news out within a fifth of a second, so what is older was left behind
   by a way that went, and would throw a player back */
#define PORT_LINE_HELD_MS 1000
int portLineHoldTake(PortLineHold* w, const uint8_t** msg, size_t* len, unsigned long long now);
void portLineHoldDrop(PortLineHold* w, int release); /* all of it; release: the memory too */

/* Is the stream moving? What went when, and what the other side is known to have. A new place may go while the oldest
 * one not known to be there is younger than two round trips and PORT_LINE_SLACK_MS (more on a link whose answers ride
 * along seldom: the wait it usually takes), and at least one in PORT_LINE_LEAST_MS all the same. */
#define PORT_LINE_SLACK_MS 150
#define PORT_LINE_LEAST_MS 200
#define PORT_LINE_MOMENT_MS 5 /* what is said within so long of what just went goes with it */
#define PORT_LINE_RIDE_MS 350 /* the most a word of what came waits to ride along (statesync_net_pc.c waitFrames) */
#define PORT_LINE_SENDS 64
#define PORT_LINE_PLACES 96
typedef struct PortLineLag {
    unsigned long long send[PORT_LINE_SENDS]; /* when something went that isn't known to be there, oldest first */
    int sends;
    struct {
        uint32_t ms;
        int of;
        unsigned long long at;
    } place[PORT_LINE_PLACES]; /* the places among them: whose, by which clock */
    int placeAt;
    unsigned long long there, letAt; /* all sent up to then is there; when something last went */
    int rtt[4], rtts;
    int wait[4], waits; /* the last answers' waits */
} PortLineLag;
void portLineLagReset(PortLineLag* l);
void portLineSent(PortLineLag* l, int of, uint32_t ms, unsigned long long now); /* of: a place's player, 0 no place */
void portLineSeen(PortLineLag* l, int of, uint32_t ms, unsigned long long now); /* the other side has that place */
void portLineThere(PortLineLag* l, unsigned long long sentAt, unsigned long long now); /* ... all sent up to then */
void portLineRtt(PortLineLag* l, int rttMs);
int portLineMoves(const PortLineLag* l, unsigned long long now); /* the stream moves */
int portLineLeast(const PortLineLag* l, unsigned long long now); /* the one in PORT_LINE_LEAST_MS, and that moment's others */
int portLineMay(const PortLineLag* l, unsigned long long now);   /* a new place may go */

/* ---- a controller's presses ---- */

/* PadMsg's two spare bytes (0 from 0.7.0, which never reads them) say how many button changes there were up to its newest
   frame, so the side that takes it sees when an older press is still missing and lets that one go first. */
#define PORT_LINE_PAD_REC 8 /* a message's frames, the newest first: PadMsg, statesync_coop_pc.inc */
#define PORT_LINE_PAD_LEN (8 + PORT_LINE_PAD_REC * 16)
#define PORT_LINE_PADS 160
typedef struct PortLinePad {
    uint8_t m[PORT_LINE_PAD_LEN];
    uint32_t frame, first;       /* its newest frame; the first frame it is needed for */
    unsigned long long born, made, at; /* when its oldest press was made, when it was; when it last went (0 not yet) */
    int left;                    /* UDP: how often it goes again by itself */
} PortLinePad;
typedef struct PortLinePads {
    PortLinePad* q; /* those in which a button changed, oldest first; none that a later one holds whole */
    int n;
    PortLinePad last; /* the newest message */
    int have;
    uint32_t changes; /* all so far */
    int quiet;
    unsigned long long from, tryAt;
    unsigned thrown; /* past PORT_LINE_PADS: nothing a line that is still up can reach */
} PortLinePads;
typedef struct PortLineWay {
    int udp;   /* packets, which may be lost; else a stream */
    int may;   /* a stream: it moves (portLineMay) */
    int quiet; /* UDP: nothing of ours known to come through lately */
    unsigned long long there; /* all sent up to then has come (UDP: some of it) */
} PortLineWay;
typedef void (*PortLinePadOut)(void* user, const uint8_t* m, size_t n);
/* a message of the controller's to send. says: the other game reads the count. 0: not one, or no memory */
int portLinePadsTake(PortLinePads* w, const uint8_t* m, size_t n, int says, unsigned long long now);
void portLinePadsRun(PortLinePads* w, const PortLineWay* way, unsigned long long now, PortLinePadOut out, void* user);
/* the line was made again: what went since then goes again */
void portLinePadsAgain(PortLinePads* w, unsigned long long since);
void portLinePadsDrop(PortLinePads* w);

/* the side that takes them: in their order, one that shows an older press missing waiting for it a while */
#define PORT_LINE_PAD_WAITS 64
#define PORT_LINE_PAD_WAIT_MS 400  /* ... so long, counted only while something of that player's comes and this game runs */
#define PORT_LINE_PAD_MOST_MS 3000 /* ... and never longer than this */
#define PORT_LINE_PAD_STEP_MS 50   /* a frame that took longer counts as this */
#define PORT_LINE_PAD_HEARD_MS 250
typedef struct PortLinePadIn {
    int have, n;
    uint32_t frame;
    uint16_t count;
    uint8_t rec[16]; /* the newest frame taken */
    struct {
        uint8_t m[PORT_LINE_PAD_LEN];
        uint32_t frame;
        unsigned long long at; /* when it came */
        unsigned waited;       /* what counts of the time since */
    } q[PORT_LINE_PAD_WAITS];  /* by frame */
    unsigned long long ran;
    unsigned waited, givenUp, changes, missing; /* (for the log: button changes taken, and never seen) */
} PortLinePadIn;
void portLinePadIn(PortLinePadIn* w, const uint8_t* m, size_t n, unsigned long long now, PortLinePadOut out, void* user);
/* each frame. heard: when anything of that player's last came */
void portLinePadInRun(PortLinePadIn* w, unsigned long long now, unsigned long long heard, PortLinePadOut out, void* user);

/* ---- a reliable message again, by UDP ---- */

#define PORT_LINE_RTO_LEAST_MS 80
#define PORT_LINE_RTO_MOST_MS 2000
#define PORT_LINE_AGAIN_MOST (16u << 10) /* bytes sent again in one round trip */
/* the wait before it goes the next time, having gone `tries` times again already: twice as long each time */
int portLineAgainMs(int rtoMs, int tries);
typedef struct PortLineBrake {
    unsigned long long from;
    size_t bytes;
    size_t most; /* the most in one round trip so far (for the log) */
} PortLineBrake;
int portLineBrake(PortLineBrake* b, unsigned long long now, int rttMs, size_t len); /* 1: these bytes may go */

/* ---- a way that fills up ---- */

/* Sending slows when the round trip rises (80 ms over its best of the last minute, for a second), or rises a little and
   packets get lost too. Never for loss alone: bad Wi-Fi loses packets without being full, and fewer places would only
   make it jumpier. */
#define PORT_LINE_SLOW_MS 80 /* a player's newest places go this far apart then */
typedef struct PortLineFull {
    int full;
    double rtt;
    int best[2]; /* the least of this half minute and the one before */
    unsigned long long half, since;
} PortLineFull;
void portLineFullReset(PortLineFull* f);
void portLineFullRtt(PortLineFull* f, int rttMs, int lossPct, unsigned long long now); /* each round trip measured */

#ifdef __cplusplus
}
#endif

#endif
