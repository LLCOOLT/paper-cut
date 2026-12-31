/* A disc image that wasn't fully copied (port/include/port/disc_image.h), on small images made here (none of the
 * game's): whole ones reach where their tables say, and one cut anywhere past its file list is told as such. */
#include "port/disc_image.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned char sImage[0x40000];
static size_t sSize;
static int sFailed;

static int readImage(void* user, unsigned long long at, void* out, unsigned size) {
    (void)user;
    if (at + size > sSize) {
        return 0;
    }
    memcpy(out, sImage + at, size);
    return 1;
}

static void be32(size_t at, unsigned v) {
    sImage[at] = (unsigned char)(v >> 24), sImage[at + 1] = (unsigned char)(v >> 16);
    sImage[at + 2] = (unsigned char)(v >> 8), sImage[at + 3] = (unsigned char)v;
}
static void le32(size_t at, unsigned v) {
    sImage[at + 3] = (unsigned char)(v >> 24), sImage[at + 2] = (unsigned char)(v >> 16);
    sImage[at + 1] = (unsigned char)(v >> 8), sImage[at] = (unsigned char)v;
}

static void entry(size_t list, int i, int folder, unsigned at, unsigned size) {
    be32(list + (size_t)i * 12, (unsigned)folder << 24);
    be32(list + (size_t)i * 12 + 4, at);
    be32(list + (size_t)i * 12 + 8, size);
}

/* disc_aurora.c's question */
static int cutShort(void) {
    const unsigned long long end = portDiscImageEnd(readImage, NULL);
    return end != 0 && sSize < end;
}

static void expect(int is, int want, const char* what) {
    if (is != want) {
        printf("FAIL: %s\n", what);
        sFailed++;
    }
}

/* from whole down to right after the tables, every cut is told; whole, and longer (padded), is fine */
static void cuts(const char* kind, size_t whole, size_t tables) {
    char what[96];
    size_t n;
    snprintf(what, sizeof(what), "%s: whole, taken for cut", kind);
    sSize = whole;
    expect(cutShort(), 0, what);
    sSize = whole + 0x100;
    expect(cutShort(), 0, what);
    snprintf(what, sizeof(what), "%s: cut, taken for whole", kind);
    for (n = whole - 1; n >= tables; n = n > tables + 0x333 ? n - 0x333 : n - 1) {
        sSize = n;
        expect(cutShort(), 1, what);
    }
}

int main(void) {
    int i;
    /* a plain image: 700 files in a folder, more than one piece of the list; the last on the disc isn't the last in
       the list, and one is empty with a place past the end (as the game's own msg/hom_10.txt may be) */
    memset(sImage, 0, sizeof(sImage));
    memcpy(sImage, "GTST01", 6);
    be32(0x1C, 0xC2339F3Du);
    be32(0x424, 0x2000);
    be32(0x428, 702 * 12 + 40);
    entry(0x2000, 0, 1, 0, 702);
    entry(0x2000, 1, 1, 0, 702);
    for (i = 2; i < 702; i++) {
        entry(0x2000, i, 0, 0x8000u + (unsigned)i * 64, 50);
    }
    entry(0x2000, 300, 0, 0x30000, 0x1234);
    entry(0x2000, 400, 0, 0x3FFFF0, 0);
    cuts(".iso", 0x31234, 0x2000 + 702 * 12 + 40);
    sSize = 0x2000 + 400 * 12; /* (in the middle of the list) */
    expect(cutShort(), 1, ".iso cut in its file list");
    be32(0x2008, 0x7FFFFFFF); /* a list that makes no sense: not for this to say */
    sSize = 0x31234;
    expect(cutShort(), 0, ".iso with a list that makes no sense");

    /* .rvz: its own length in its header */
    memset(sImage, 0, sizeof(sImage));
    memcpy(sImage, "RVZ\x01", 4);
    be32(0x30, 0x20000);
    cuts(".rvz", 0x20000, 0x40);
    memcpy(sImage, "WIA\x01", 4);
    cuts(".wia", 0x20000, 0x40);

    /* .gcz: four blocks of 0x4000 at most, the third stored as it is */
    memset(sImage, 0, sizeof(sImage));
    le32(0, 0xB10BC001u);
    le32(8, 0x9000);
    le32(0x18, 0x4000);
    le32(0x1C, 4);
    le32(0x20, 0), le32(0x28, 0x2000), le32(0x30, 0x4000), le32(0x34, 0x80000000u), le32(0x38, 0x8000);
    cuts(".gcz", 0x20 + 4 * 12 + 0x9000, 0x20 + 4 * 12);
    le32(8, 0x7000000); /* a packed size that can't be: only where the last block starts counts */
    sSize = 0x20 + 4 * 12 + 0x9000;
    expect(cutShort(), 0, ".gcz with a wrong packed size, whole");
    sSize = 0x20 + 4 * 12 + 0x7000;
    expect(cutShort(), 1, ".gcz with a wrong packed size, cut");

    /* anything else: not known here */
    memset(sImage, 0, sizeof(sImage));
    memcpy(sImage, "CISO", 4);
    sSize = 0x8000;
    expect(cutShort(), 0, ".ciso");
    sSize = 0x10;
    expect(cutShort(), 0, "a file of 16 bytes");

    printf("disc_image_test: %s\n", sFailed ? "FAIL" : "ok");
    return sFailed != 0;
}
