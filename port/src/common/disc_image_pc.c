/* Where a disc image must reach, by its own tables (port/include/port/disc_image.h). */
#include "port/disc_image.h"
#include <string.h>

typedef unsigned long long U64;

static U64 be(const unsigned char* p, int n) {
    U64 v = 0;
    int i;
    for (i = 0; i < n; i++) {
        v = v << 8 | p[i];
    }
    return v;
}

static U64 le(const unsigned char* p, int n) {
    U64 v = 0;
    while (n-- > 0) {
        v = v << 8 | p[n];
    }
    return v;
}

/* a plain image: the end of the last file in the disc's list (0x424: where the list is, 0x428: its size; entry 0's
 * length is how many entries it has; an entry: kind and name, offset on the disc, length) */
static U64 plainEnd(PortDiscImageRead read, void* user) {
    unsigned char head[8], part[12 * 256];
    U64 at, size, count, i, end;
    if (!read(user, 0x424, head, sizeof(head))) {
        return 0;
    }
    at = be(head, 4);
    size = be(head + 4, 4);
    if (at < 0x440 || size < 12 || !read(user, at, part, 12)) {
        return 0;
    }
    count = be(part + 8, 4);
    if (part[0] != 1 || count * 12 > size) {
        return 0;
    }
    end = at + size;
    for (i = 1; i < count; i++) {
        const U64 k = (i - 1) % 256;
        const unsigned char* e = part + k * 12;
        if (k == 0) {
            const U64 left = count - i;
            if (!read(user, at + i * 12, part, (unsigned)((left < 256 ? left : 256) * 12))) {
                return end; /* (the list itself is cut) */
            }
        }
        if (e[0] == 0 && be(e + 8, 4) != 0 && be(e + 4, 4) + be(e + 8, 4) > end) {
            end = be(e + 4, 4) + be(e + 8, 4);
        }
    }
    return end;
}

/* .gcz (Dolphin's): its header, where each block starts (the top bit: stored as it is), their checksums, the blocks */
static U64 gczEnd(PortDiscImageRead read, void* user, const unsigned char* head) {
    const U64 packed = le(head + 8, 8), block = le(head + 0x18, 4), count = le(head + 0x1C, 4);
    const U64 data = 0x20 + count * 12;
    unsigned char last[8];
    U64 from;
    if (count == 0 || block == 0) {
        return 0;
    }
    if (!read(user, 0x20 + (count - 1) * 8, last, sizeof(last))) {
        return data;
    }
    from = le(last, 8) & ~(1ull << 63);
    /* (the header's packed size is where the last block ends; one that can't be: where it starts is all that's known) */
    return data + (packed > from && packed - from <= block ? packed : from + 1);
}

U64 portDiscImageEnd(PortDiscImageRead read, void* user) {
    unsigned char head[0x40];
    if (!read(user, 0, head, sizeof(head))) {
        return 0;
    }
    if (memcmp(head, "RVZ\x01", 4) == 0 || memcmp(head, "WIA\x01", 4) == 0) {
        return be(head + 0x2C, 8);
    }
    if (le(head, 4) == 0xB10BC001u) {
        return gczEnd(read, user, head);
    }
    if (be(head + 0x1C, 4) == 0xC2339F3Du) {
        return plainEnd(read, user);
    }
    return 0;
}
