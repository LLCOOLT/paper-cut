#ifndef PORT_ONLINE_DELTA_H
#define PORT_ONLINE_DELTA_H
#include <stddef.h>
#include <stdint.h>

/* The direct connection's messages, as what changed in them (SS_MSG_DELTA): a room's list of enemies is 2.6 KB, 20 times a
   second, and all but some hundred bytes of it is what the last one said. A message goes as the bytes that differ from an
   earlier one of its key (online_line.h portLineKey) that the other game is known to have, or from nothing (zeros) while
   none is known. What comes out at the other end is the same message, byte for byte, or nothing (its earlier one isn't
   held, a wrong check): as if the packet were lost. No message waits for another. online_ice_pc.c is its only user.

   u8 the key's place (0 to 47) | 128: the other side keeps this one, by its number | 64: as long as the earlier one
   u16 this one's number (the next to be kept, when it isn't)
   u8 how many numbers back the earlier one is, 0 none
   u16 a check of the message; u16 its length, not with 64
   then, until all that is new is said: u8 (how many bytes are as before << 4 | how many are new), 15 in either: more bytes
   of that count follow, each 255 one more; the new bytes. What comes after the last is as before */
#define PORT_DELTA_KEYS 48
#define PORT_DELTA_KEEPS 32   /* the kept ones the other side holds, per key */
#define PORT_DELTA_BACK 22    /* a base is one of the newest so many: the rest is time for a late packet (half a second) */
#define PORT_DELTA_MOST 8192  /* a longer message goes as it is */
#define PORT_DELTA_HEAD 8     /* at most: 6 with 64 */
#define PORT_DELTA_ROOM(n) (PORT_DELTA_HEAD + (n) + ((n) / 255 + 2) * 4 + (n) / 2)
#define PORT_DELTA_KEEP_MS 50 /* a key's messages are kept this far apart */

typedef struct PortDelta PortDelta; /* one connection, both ways */
PortDelta* portDeltaNew(void);
void portDeltaFree(PortDelta* d);
/* a new connection: nothing is known of what the other side has, and what this side holds is nobody's */
void portDeltaReset(PortDelta* d);

/* m (kind and payload) to out (PORT_DELTA_ROOM(n) at least): its length, 0 it goes as it is. *mark: 0, or say in which
   packets it went (portDeltaWent) */
size_t portDeltaPut(PortDelta* d, unsigned key, const uint8_t* m, size_t n, unsigned long long now, uint8_t* out, int* mark);
void portDeltaWent(PortDelta* d, int mark, uint64_t firstPacket, uint64_t lastPacket);
/* the other side has packet top, and top - 1 - i for each bit i of seen */
void portDeltaThere(PortDelta* d, uint64_t top, uint64_t seen);

/* the other side missed one's earlier message (its count of those moved): every message whole until new ones are there.
   What is told within `soon` ms of the last time was sent before it, and is let go */
void portDeltaForget(PortDelta* d, unsigned long long now, unsigned soon);

/* what came, to out: the message's length, 0 it can't be made (*missed: its earlier one isn't held, or isn't the right
   one: the other side is told, portDeltaForget) */
size_t portDeltaTake(PortDelta* d, const uint8_t* p, size_t n, uint8_t* out, size_t cap, int* missed);
#endif
