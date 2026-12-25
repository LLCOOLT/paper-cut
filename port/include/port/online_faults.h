/* Online play's network trouble on purpose (tests only; online_faults_pc.c,
 * used by statesync_net_pc.c's connections to the other players).
 *
 * $TTYD_NET_FAULTS=<rule>,<rule>,... (none: nothing changes):
 *   drop:P          P percent of the session's droppable messages never
 *                   go: the other side's wait goes quiet and the
 *                   connection is made again, which must keep the games
 *                   identical (each side sends what the other is missing)
 *   dup:P           P percent of them go twice
 *   reorder:P       P percent of them go after the next one
 *   delay:A-B       every message held A to B milliseconds (in order, as a
 *                   slow line holds a stream: TCP's bytes never pass each other)
 *   disconnect_at:F[/F...]  the connection dropped at those session frames
 *   disconnect_every:N      ... and every N frames
 *   offline:F-G     no connection from session frame F to G (none made again meanwhile)
 *   offline_battle:S-D  no connection for D milliseconds from a shared battle's step S on (this game's)
 *   blackout_ms:F-D nothing read or sent for D milliseconds from frame F, the connections kept (a
 *                   tunnel: the bytes wait; a gap under the quiet time is no reconnect)
 *   netchange_at:F[/F...]  the system says the network changed at those frames (a Wi-Fi to
 *                   cellular move, as Android's and Apple's news): connected again at once
 *   quiet:MS       the other side quiet this long: reconnect (8000 otherwise),
 *                   so a dropped message costs a short wait in a soak
 *   seed:N          the decisions' random numbers' seed (or $TTYD_NET_FAULTS_SEED;
 *                   each side's own from it, host and guest apart)
 *   stall_every:S+D every S seconds nothing goes for D seconds, then all of it at once (netshape.py's word)
 * P may have decimals (drop:0.2). The decisions come from the seed and the
 * messages' order only, never the game's random numbers. */
#ifndef PORT_ONLINE_FAULTS_H
#define PORT_ONLINE_FAULTS_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* writes bytes to the connection; 0 when it closed */
typedef int (*PortNetFaultsWrite)(const void* data, size_t len);

/* A line for packets in tools/port/netshape.py's words, so that one description means the same line by the relay
 * (netshape.py) and by the direct way ($TTYD_SYNC_UDP_FAULTS, online_ice_pc.c). One way of it, times in ms unless said:
 *   lat:A[-B]  jitter:J  loss:P  dup2:P (its "dup"; $TTYD_SYNC_UDP_FAULTS has a dup of its own)
 *   burst:E/L/P      every E ms a burst L ms long in which the loss is P percent
 *   stall:S+D[/S+D]  S seconds after the start, nothing for D seconds
 *   stall_every:S+D  every S seconds, nothing for D seconds (the first after S)
 *   bw:K             K kilobytes a second at most
 *   seed:N           the random numbers' seed
 *   line:NAME        good, far or stall: the online table's lines, whole; rules after it win */
typedef struct PortNetLine {
    int rules; /* how many it was given (0: none, everything passes at once) */
    double latLo, latHi, jitter, loss, dup, bw;
    double burstEvery, burstLen, burstLoss;
    double stallAt[8], stallFor[8];
    int stalls;
    double everyS, everyD;
    int seeded;
    uint64_t rng;
    unsigned long long start; /* the clock's start (0: the first packet) */
    double busy;              /* bw: the line is taken until then */
    unsigned packets, lost, stalled;
} PortNetLine;
/* one rule ("loss:5") added: 1, or 0 not one of these (or one that makes no sense) */
int portNetLineRule(PortNetLine* l, const char* rule);
/* a packet put in now: how many of it come out (0 to 2), and when each does */
int portNetLinePacket(PortNetLine* l, unsigned long long now, size_t len, unsigned long long due[2]);
/* when the stall that `at` is in ends, 0 none */
unsigned long long portNetLineStall(const PortNetLine* l, unsigned long long at);

/* the rules read (once); 1 when any is on */
int portNetFaultsOn(void);
/* this side: the host or not (the seed's half), once known */
void portNetFaultsSide(int host);
/* one whole message (its length, type and payload) to send: 1 it was taken
 * (sent now, later, twice or never), 0 send it as usual. droppable: the
 * session's input-like messages */
int portNetFaultsSend(const void* message, size_t len, int droppable, unsigned long long nowMs,
                      PortNetFaultsWrite write);
/* the held messages whose time came, out (call it often); 0 when a write failed */
int portNetFaultsPoll(unsigned long long nowMs, PortNetFaultsWrite write);
/* the connection closed or made again: what was on its way is lost */
void portNetFaultsReset(void);
/* the connection to be dropped at this session frame (once per frame) */
int portNetFaultsDisconnectAt(unsigned frame);
/* offline:F-G (frames) or offline_ms:F-D (from frame F, D milliseconds): 1 while the connections stay down
   (tests: a player gone a while, then back) */
int portNetFaultsOffline(unsigned frame, unsigned long long nowMs);
/* offline_battle:S-D: a shared battle reached step S (statesync_battle_pc.c): offline from now for D ms */
void portNetFaultsBattleStep(unsigned step);
/* blackout_ms:F-D: 1 while nothing is to be read or sent (the connections kept) */
int portNetFaultsBlackout(unsigned frame, unsigned long long nowMs);
/* netchange_at: the system's network news so far (a count: each change one more), as of this frame */
unsigned portNetFaultsNetChanges(unsigned frame);
/* the wait for the other's input before reconnecting, milliseconds */
int portNetFaultsQuietMs(int usual);
/* what was done so far, for the log: "dropped 12, duplicated 3, ..." */
const char* portNetFaultsSummary(void);

#ifdef __cplusplus
}
#endif

#endif
