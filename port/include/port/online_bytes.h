#ifndef PORT_ONLINE_BYTES_H
#define PORT_ONLINE_BYTES_H
#include <stddef.h>
#include <stdint.h>

/* Where a direct connection's bytes go, for the tests ($TTYD_ONL_BYTES=seconds between two reports, online_bytes_pc.c;
   without it nothing is counted). out: 1 sent, 0 came. m: a message whole (u32 length, u8 kind, payload); sent: the bytes
   it went as (port/online_delta.h) */
void portBytesMessage(int player, int out, const uint8_t* m, size_t n, size_t sent);
/* a packet, and what is in it that no message is (seal, IPv4's and UDP's heads) */
void portBytesPacket(int player, int out, size_t n);
/* each frame; end: the last report */
void portBytesRun(unsigned frame, unsigned long long now, int end, void (*say)(const char* fmt, ...));
#endif
