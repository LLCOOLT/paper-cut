/* Ogg Opus files (port/include/port/ogg_opus.h): RFC 3533's pages and RFC 7845's headers read here, into one buffer
 * of the stream's audio packets that the Switch Opus reader (nx_opus_pc.c) decodes, seeks and loops as its own. */
#include "port/ogg_opus.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define MAX_FILE (96u << 20)
#define MAX_PACKET (1u << 17) /* (an Opus packet is at most a few kB a stream; more is a damaged file. Not OpusTags:
                                 a cover picture in it is any size, up to the file's) */

static void say(char* why, size_t whySize, const char* text) {
    if (why != NULL && whySize > 0) {
        snprintf(why, whySize, "%s", text);
    }
}

static unsigned rd16(const unsigned char* p) {
    return p[0] | (p[1] << 8);
}

static unsigned rd32(const unsigned char* p) {
    return p[0] | (p[1] << 8) | (p[2] << 16) | ((unsigned)p[3] << 24);
}

int portOggOpusProbe(const unsigned char* head, size_t size) {
    return head != NULL && size >= 4 && memcmp(head, "OggS", 4) == 0;
}

typedef struct Reader {
    unsigned char* out;  /* the audio packets, one after another */
    size_t outSize;
    unsigned* offsets;
    unsigned* sizes;
    unsigned count, cap;
    unsigned char* packet; /* the packet being put together (it may span pages), within the file's own bytes: the
                              pieces moved up to its first, over the page headers between, already read */
    size_t packetSize;
    unsigned seen;         /* packets finished (0: OpusHead, 1: OpusTags, then audio) */
} Reader;

/* OpusTags: the vendor, then count comments, each a length and its text */
static int readTags(const unsigned char* p, size_t n, void (*tag)(void*, const char*, int), void* user) {
    size_t at = 8;
    unsigned count, i, len;
    if (n < 16) {
        return 0;
    }
    len = rd32(p + at);
    if (len > n - at - 4) {
        return 0;
    }
    at += 4 + len;
    if (at + 4 > n) {
        return 0;
    }
    count = rd32(p + at);
    at += 4;
    for (i = 0; i < count; i++) {
        if (at + 4 > n) {
            return 0;
        }
        len = rd32(p + at);
        at += 4;
        if (len > n - at) {
            return 0;
        }
        if (tag != NULL && len < 256) {
            tag(user, (const char*)p + at, (int)len);
        }
        at += len;
    }
    return 1;
}

NxOpus* portOggOpusOpen(FILE* f, NxOpusInfo* info, void (*tag)(void* user, const char* text, int len), void* user,
                        char* why, size_t whySize) {
    unsigned char* file = NULL;
    long size = 0;
    size_t at = 0;
    unsigned serial = 0, lastGranule = 0;
    int haveSerial = 0, ended = 0;
    Reader r;
    NxOpusLayout layout;
    NxOpus* o;
    memset(&r, 0, sizeof(r));
    memset(&layout, 0, sizeof(layout));
    say(why, whySize, "");
    if (f == NULL) {
        say(why, whySize, "it can't be opened");
        return NULL;
    }
    if (fseek(f, 0, SEEK_END) != 0 || (size = ftell(f)) < 64 || (unsigned long)size > MAX_FILE ||
        fseek(f, 0, SEEK_SET) != 0 || (file = malloc((size_t)size)) == NULL ||
        fread(file, 1, (size_t)size, f) != (size_t)size) {
        fclose(f);
        free(file);
        say(why, whySize, "it is too small or too large to be music (96 MB at most), or can't be read");
        return NULL;
    }
    fclose(f);
    while (!ended && at + 27 <= (size_t)size) {
        unsigned char h[27 + 255]; /* (this page's header, copied: a packet put together may go over it) */
        unsigned segs, i, body = 0, pageSerial;
        unsigned long long granule;
        size_t data;
        memcpy(h, file + at, (size_t)size - at < sizeof(h) ? (size_t)size - at : sizeof(h));
        if (memcmp(h, "OggS", 4) != 0 || h[4] != 0) {
            say(why, whySize, at == 0 ? "it isn't an Ogg file" : "a page in it is damaged");
            goto fail;
        }
        segs = h[26];
        if (at + 27 + segs > (size_t)size) {
            say(why, whySize, "it is cut short");
            goto fail;
        }
        for (i = 0; i < segs; i++) {
            body += h[27 + i];
        }
        data = at + 27 + segs;
        if (data + body > (size_t)size) {
            say(why, whySize, "it is cut short");
            goto fail;
        }
        granule = (unsigned long long)rd32(h + 6) | ((unsigned long long)rd32(h + 10) << 32);
        pageSerial = rd32(h + 14);
        if (!haveSerial) {
            if (!(h[5] & 2)) {
                say(why, whySize, "it doesn't begin as an Ogg stream does");
                goto fail;
            }
            serial = pageSerial;
            haveSerial = 1;
        }
        if (pageSerial == serial) {
            unsigned char* seg = file + data;
            if (!(h[5] & 1)) {
                r.packetSize = 0; /* (a page that doesn't carry a packet on: a packet left open before is dropped) */
            }
            for (i = 0; i < segs; i++) {
                const unsigned lace = h[27 + i];
                if (r.seen != 1 && r.packetSize + lace > MAX_PACKET) {
                    say(why, whySize, "a packet in it is too large");
                    goto fail;
                }
                if (r.packetSize == 0) {
                    r.packet = seg;
                }
                memmove(r.packet + r.packetSize, seg, lace);
                r.packetSize += lace;
                seg += lace;
                if (lace == 255) {
                    continue; /* (the packet goes on) */
                }
                if (r.seen == 0) {
                    /* OpusHead: version 0.x, the channels, the pre-skip, the gain, the mapping */
                    const unsigned char* p = r.packet;
                    int family;
                    if (r.packetSize < 19 || memcmp(p, "OpusHead", 8) != 0 || (p[8] & 0xF0) != 0 || p[9] == 0) {
                        say(why, whySize, "it isn't Ogg Opus");
                        goto fail;
                    }
                    layout.channels = p[9];
                    layout.skip = rd16(p + 10);
                    {
                        const int g = (int)(short)rd16(p + 16); /* (Q7.8 dB) */
                        layout.gain = g != 0 ? (float)pow(10.0, g / (20.0 * 256.0)) : 1.f;
                    }
                    family = p[18];
                    if (family == 0) {
                        if (layout.channels > 2) {
                            say(why, whySize, "its channel layout isn't one this reads");
                            goto fail;
                        }
                        layout.streams = 1;
                        layout.coupled = layout.channels == 2;
                        layout.mapping[0] = 0;
                        layout.mapping[1] = 1;
                    } else if (family == 1 && layout.channels <= 8 && r.packetSize >= 21u + layout.channels) {
                        layout.streams = p[19];
                        layout.coupled = p[20];
                        memcpy(layout.mapping, p + 21, (size_t)layout.channels);
                    } else {
                        say(why, whySize, "its channel layout isn't one this reads");
                        goto fail;
                    }
                } else if (r.seen == 1) {
                    if (r.packetSize < 8 || memcmp(r.packet, "OpusTags", 8) != 0 ||
                        !readTags(r.packet, r.packetSize, tag, user)) {
                        say(why, whySize, "its OpusTags header is damaged");
                        goto fail;
                    }
                } else if (r.packetSize > 0) {
                    if (r.count == r.cap) {
                        unsigned* a;
                        unsigned* b;
                        r.cap = r.cap != 0 ? r.cap * 2 : 1024;
                        a = realloc(r.offsets, r.cap * sizeof(unsigned));
                        if (a != NULL) {
                            r.offsets = a;
                        }
                        b = realloc(r.sizes, r.cap * sizeof(unsigned));
                        if (b != NULL) {
                            r.sizes = b;
                        }
                        if (a == NULL || b == NULL) {
                            say(why, whySize, "out of memory");
                            goto fail;
                        }
                    }
                    if (r.outSize + r.packetSize > MAX_FILE) {
                        say(why, whySize, "it is too large");
                        goto fail;
                    }
                    if (r.out == NULL) {
                        r.out = malloc((size_t)size); /* (the packets never take more than the file) */
                        if (r.out == NULL) {
                            say(why, whySize, "out of memory");
                            goto fail;
                        }
                    }
                    if (r.outSize + r.packetSize > (size_t)size) {
                        say(why, whySize, "a page in it is damaged");
                        goto fail;
                    }
                    memcpy(r.out + r.outSize, r.packet, r.packetSize);
                    r.offsets[r.count] = (unsigned)r.outSize;
                    r.sizes[r.count] = (unsigned)r.packetSize;
                    r.outSize += r.packetSize;
                    r.count++;
                }
                r.seen++;
                r.packetSize = 0;
            }
            if (granule != ~0ull && r.seen > 2) {
                lastGranule = granule > 0xF0000000ull ? 0xF0000000u : (unsigned)granule;
            }
            if (h[5] & 4) {
                ended = 1; /* (the stream's last page) */
            }
        }
        at = data + body;
    }
    if (r.seen < 2) {
        say(why, whySize, r.seen == 0 ? "it isn't Ogg Opus" : "its OpusTags header is missing");
        goto fail;
    }
    if (r.count == 0) {
        say(why, whySize, "it holds no Opus packets");
        goto fail;
    }
    layout.end = lastGranule;
    free(file);
    o = portNxOpusFromPackets(r.out, r.outSize, r.offsets, r.sizes, r.count, &layout, info, why, whySize);
    free(r.offsets);
    free(r.sizes);
    return o;
fail:
    free(file);
    free(r.out);
    free(r.offsets);
    free(r.sizes);
    return NULL;
}
