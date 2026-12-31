/* ctr_rom_test: the Sticker Star link's readers (port/include/port/ctr_rom.h, ctr_cgfx.h, ss_model_make.h) on the
 * tester's own decrypted dump ($PAPERCUT_SS_DISC: a .3ds/.cci/.cia or a RomFS folder; skipped, passing, without
 * one; $PAPERCUT_SS_PACK=<file>, with $PAPERCUT_SS_PACK_KB a frame's size: the dump compressed there as a .zcci
 * first, and that one read). Nothing from the game is in this file: only names the game's files have, and what the readers must make of
 * them. Without a dump, the compression and the encrypted refusal are checked on bytes made up here. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef PORT_HAVE_ZSTD
#include <zstd.h>
#endif

#include "cpu_time.h"
#include "damage.h"
#include "port/anim_check.h"
#include "port/ctr_cgfx.h"
#include "port/ctr_rom.h"
#include "port/nx_audio.h"
#include "port/ss_model_make.h"

static int sFails;

#define CHECK(cond, ...)                                                                                              \
    do {                                                                                                              \
        if (!(cond)) {                                                                                                \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                                               \
            printf(__VA_ARGS__);                                                                                      \
            printf("\n");                                                                                             \
            sFails++;                                                                                                 \
        }                                                                                                             \
    } while (0)

static int strictAll(const char* n, void* u) {
    (void)n;
    (void)u;
    return 1;
}

/* LZ11 of a made-up run: a literal block, then a back reference */
static void testPacking(void) {
    /* "ABCDABCDABCD": 4 literals, then a reference 8 long, 4 back */
    static const unsigned char kLz11[] = {0x11, 12, 0, 0, 0x08, 'A', 'B', 'C', 'D', 0x70, 0x03};
    size_t out = 0;
    unsigned char buf[16];
    CHECK(ctrPackOf(kLz11, sizeof(kLz11), 64, &out) == CTR_PACK_LZ11 && out == 12, "LZ11 not seen (%zu)", out);
    CHECK(ctrUnpack(CTR_PACK_LZ11, kLz11, sizeof(kLz11), buf, 12) && memcmp(buf, "ABCDABCDABCD", 12) == 0,
          "LZ11 not unpacked");
}

/* an NCSD whose partition's NCCH says nothing of NoCrypto and has no plain RomFS: refused as encrypted */
static void testEncrypted(void) {
    const char* path = "ctr_rom_test_enc.3ds";
    unsigned char* d = (unsigned char*)calloc(1, 0x8000);
    FILE* f;
    int err = -1;
    CtrRom* r;
    memcpy(d + 0x100, "NCSD", 4);
    d[0x104] = 0x40; /* (its size in media units) */
    d[0x120] = 0x10; /* partition 0 at 0x2000 */
    d[0x124] = 0x30;
    memcpy(d + 0x2000 + 0x100, "NCCH", 4);
    memcpy(d + 0x2000 + 0x150, "CTR-P-TEST", 10);
    d[0x2000 + 0x1B0] = 0x8; /* its RomFS at 0x1000 in, encrypted (no IVFC there) */
    d[0x2000 + 0x1B4] = 0x8;
    f = fopen(path, "wb");
    if (f == NULL) {
        return;
    }
    fwrite(d, 1, 0x8000, f);
    fclose(f);
    free(d);
    r = ctrRomOpen(path, &err);
    CHECK(r == NULL && err == CTR_ROM_ENCRYPTED, "an encrypted NCSD read (%d)", err);
    ctrRomClose(r);
    remove(path);
}

/* ---- Azahar's compressed files ("Z3DS"), on a made-up game ---- */
#ifdef PORT_HAVE_ZSTD
static void put32(unsigned char* p, unsigned v) {
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)(v >> 8);
    p[2] = (unsigned char)(v >> 16);
    p[3] = (unsigned char)(v >> 24);
}

static int seek64(FILE* f, unsigned long long off, int from) {
#ifdef _WIN32
    return _fseeki64(f, (long long)off, from);
#else
    return fseeko(f, (off_t)off, from);
#endif
}

static unsigned long long tell64(FILE* f) {
#ifdef _WIN32
    return (unsigned long long)_ftelli64(f);
#else
    return (unsigned long long)ftello(f);
#endif
}

/* inPath compressed as Azahar's format is described: frames of frameSize, meta bytes of metadata, sums: a checksum
 * beside each frame in the list */
static int packFile(const char* inPath, const char* outPath, size_t frameSize, unsigned meta, int sums) {
    FILE* in = fopen(inPath, "rb");
    FILE* out = fopen(outPath, "wb");
    const size_t cap = ZSTD_compressBound(frameSize);
    unsigned char *plain = (unsigned char*)malloc(frameSize), *packed = (unsigned char*)malloc(cap), *list = NULL;
    unsigned char h[0x20] = {'Z', '3', 'D', 'S', 'N', 'C', 'S', 'D', 1, 0, 0x20, 0}, b[9];
    const unsigned each = sums ? 12 : 8;
    unsigned long long total = 0, stored = 0;
    unsigned n = 0, i;
    size_t got;
    int ok = in != NULL && out != NULL && plain != NULL && packed != NULL;
    if (ok) {
        fwrite(h, 1, sizeof(h), out);
        for (i = 0; i < meta; i++) {
            fputc(i == 0, out);
        }
        while ((got = fread(plain, 1, frameSize, in)) > 0) {
            const size_t c = ZSTD_compress(packed, cap, plain, got, 1);
            list = (unsigned char*)realloc(list, (size_t)(n + 1) * 12);
            if (ZSTD_isError(c) || list == NULL || fwrite(packed, 1, c, out) != c) {
                ok = 0;
                break;
            }
            put32(list + n * each, (unsigned)c);
            put32(list + n * each + 4, (unsigned)got);
            if (sums) {
                put32(list + n * each + 8, 0x12345678u); /* (not looked at) */
            }
            n++;
            total += got;
            stored += c;
        }
        put32(b, 0x184D2A5Eu);
        put32(b + 4, n * each + 9);
        fwrite(b, 1, 8, out);
        fwrite(list, 1, (size_t)n * each, out);
        put32(b, n);
        b[4] = sums ? 0x80 : 0;
        put32(b + 5, 0x8F92EAB1u);
        fwrite(b, 1, 9, out);
        stored += 8 + (unsigned long long)n * each + 9;
        put32(h + 0xC, meta);
        put32(h + 0x10, (unsigned)stored);
        put32(h + 0x14, (unsigned)(stored >> 32));
        put32(h + 0x18, (unsigned)total);
        put32(h + 0x1C, (unsigned)(total >> 32));
        seek64(out, 0, SEEK_SET);
        ok = ok && fwrite(h, 1, sizeof(h), out) == sizeof(h);
    }
    free(plain);
    free(packed);
    free(list);
    if (in != NULL) {
        fclose(in);
    }
    if (out != NULL && fclose(out) != 0) {
        ok = 0;
    }
    return ok;
}

static unsigned char* readWhole(const char* path, size_t* n) {
    FILE* f = fopen(path, "rb");
    unsigned char* d;
    *n = 0;
    if (f == NULL) {
        return NULL;
    }
    seek64(f, 0, SEEK_END);
    *n = (size_t)tell64(f);
    seek64(f, 0, SEEK_SET);
    d = (unsigned char*)malloc(*n + 1);
    *n = d != NULL ? fread(d, 1, *n, f) : 0;
    fclose(f);
    return d;
}

static void writeWhole(const char* path, const unsigned char* d, size_t n) {
    FILE* f = fopen(path, "wb");
    if (f != NULL) {
        fwrite(d, 1, n, f);
        fclose(f);
    }
}

#define FAKE_FILES 3
#define FAKE_SIZE 70000u /* (each file's) */
static unsigned char fakeByte(unsigned file, unsigned i) {
    const unsigned x = (i / 7 + 1) * 2654435761u + file * 40503u;
    return (unsigned char)(x >> 24);
}

/* a decrypted NCSD with a RomFS of three files, /a.bin /b.bin /c.bin */
static void writeFake(const char* path) {
    const size_t size = 0x48000;
    unsigned char* d = (unsigned char*)calloc(1, size);
    unsigned char *ncch = d + 0x2000, *rom = ncch + 0x1000, *l3 = rom + 0x1000;
    unsigned f, i;
    memcpy(d + 0x100, "NCSD", 4);
    put32(d + 0x120, 0x10);
    memcpy(ncch + 0x100, "NCCH", 4);
    memcpy(ncch + 0x150, "CTR-P-TEST", 10);
    ncch[0x18F] = 4; /* NoCrypto */
    put32(ncch + 0x1B0, 0x8);
    put32(ncch + 0x1B4, (unsigned)(size - 0x3000) / 0x200);
    memcpy(rom, "IVFC", 4);
    put32(rom + 4, 0x10000);
    put32(rom + 0x4C, 12);
    put32(l3, 0x28);
    put32(l3 + 0xC, 0x40);  /* directories */
    put32(l3 + 0x10, 0x18);
    put32(l3 + 0x1C, 0x80); /* files, 0x2C each */
    put32(l3 + 0x20, FAKE_FILES * 0x2C);
    put32(l3 + 0x24, 0x200);
    put32(l3 + 0x40 + 0x4, 0xFFFFFFFFu);
    put32(l3 + 0x40 + 0x8, 0xFFFFFFFFu);
    for (f = 0; f < FAKE_FILES; f++) {
        unsigned char* e = l3 + 0x80 + f * 0x2C;
        put32(e + 4, f + 1 < FAKE_FILES ? (f + 1) * 0x2C : 0xFFFFFFFFu);
        put32(e + 8, f * FAKE_SIZE);
        put32(e + 0x10, FAKE_SIZE);
        put32(e + 0x1C, 10);
        e[0x20] = (unsigned char)('a' + f);
        memcpy(e + 0x22, ".\0b\0i\0n", 7);
        for (i = 0; i < FAKE_SIZE; i++) {
            l3[0x200 + f * FAKE_SIZE + i] = fakeByte(f, i);
        }
    }
    writeWhole(path, d, size);
    free(d);
}

static int openErr(const char* path) {
    int err = -1;
    CtrRom* r = ctrRomOpen(path, &err);
    CHECK((r != NULL) == (err == CTR_ROM_OK), "%s: a handle and the error %d", path, err);
    ctrRomClose(r);
    return err;
}

/* every byte of the made-up game as it was made, read whole and in odd pieces out of order */
static void checkFake(const char* path, const char* what) {
    int err = -1, bad = 0;
    CtrRom* r = ctrRomOpen(path, &err);
    unsigned f, i, k;
    CHECK(r != NULL, "%s: not opened (%d)", what, err);
    if (r == NULL) {
        return;
    }
    CHECK(ctrRomKind(r) == CTR_ROM_NCSD && ctrRomCount(r) == FAKE_FILES &&
              strcmp(ctrRomProductCode(r), "CTR-P-TEST") == 0,
          "%s: kind %d, %d files, %s", what, ctrRomKind(r), ctrRomCount(r), ctrRomProductCode(r));
    for (f = 0; f < FAKE_FILES; f++) {
        char name[16];
        size_t n = 0;
        unsigned char* d;
        snprintf(name, sizeof(name), "/%c.bin", 'a' + (int)f);
        d = (unsigned char*)ctrRomLoad(r, name, 1u << 20, &n);
        CHECK(d != NULL && n == FAKE_SIZE, "%s: %s not read", what, name);
        for (i = 0; d != NULL && i < n; i++) {
            bad += d[i] != fakeByte(f, i);
        }
        free(d);
    }
    for (k = 0; k < 3000; k++) {
        const unsigned off = (k * 7919u) % (FAKE_SIZE + 50), want = k * 31u % 9000;
        const unsigned left = off < FAKE_SIZE ? FAKE_SIZE - off : 0;
        unsigned char buf[9000];
        char name[16];
        int at;
        size_t got;
        snprintf(name, sizeof(name), "/%c.bin", 'a' + (int)(k % FAKE_FILES));
        at = ctrRomFind(r, name);
        got = ctrRomRead(r, at, off, buf, want);
        bad += got != (want < left ? want : left);
        for (i = 0; i < got; i++) {
            bad += buf[i] != fakeByte(k % FAKE_FILES, off + i);
        }
    }
    CHECK(bad == 0, "%s: %d wrong bytes or lengths", what, bad);
    ctrRomClose(r);
}

static void testCompressed(void) {
    static const size_t kFrames[] = {1000, 4096, 65536, 262144, 2u << 20};
    const char *plain = "ctr_rom_test_z.3ds", *z = "ctr_rom_test_z.zcci", *cut = "ctr_rom_test_z2.zcci";
    unsigned char* d;
    size_t n = 0, i;
    unsigned k;
    writeFake(plain);
    checkFake(plain, "plain");
    for (k = 0; k < sizeof(kFrames) / sizeof(kFrames[0]); k++) {
        char what[64];
        snprintf(what, sizeof(what), "frames of %u", (unsigned)kFrames[k]);
        CHECK(packFile(plain, z, kFrames[k], k * 16, k & 1), "%s: not packed", what);
        checkFake(z, what);
    }
    /* cut short, or damaged: refused, or a short read; never a crash or wrong bytes taken for right ones */
    packFile(plain, z, 65536, 32, 0);
    d = readWhole(z, &n);
    CHECK(d != NULL && n > 1000, "the packed file not read back");
    if (d != NULL && n > 1000) {
        unsigned char* e = (unsigned char*)malloc(n);
        for (i = 4; i < n; i += i < 64 ? 1 : n / 40) {
            writeWhole(cut, d, i);
            CHECK(openErr(cut) != CTR_ROM_OK, "cut at %u of %u: opened", (unsigned)i, (unsigned)n);
        }
        for (i = 0; i < n; i += i < 0x60 || i + 80 > n ? 1 : n / 300) { /* (header, frames, list) */
            int err = -1, f;
            CtrRom* r;
            memcpy(e, d, n);
            e[i] ^= 0xFF;
            writeWhole(cut, e, n);
            r = ctrRomOpen(cut, &err);
            for (f = 0; f < ctrRomCount(r); f++) {
                static unsigned char buf[FAKE_SIZE];
                CHECK(ctrRomRead(r, f, 0, buf, sizeof(buf)) <= sizeof(buf), "byte %u", (unsigned)i);
            }
            ctrRomClose(r);
        }
        memcpy(e, d, n);
        e[8] = 2;
        writeWhole(cut, e, n);
        CHECK(openErr(cut) == CTR_ROM_UNREADABLE, "a later version of the format");
        free(e);
    }
    free(d);
    /* an encrypted game compressed is still refused as encrypted */
    d = readWhole(plain, &n);
    if (d != NULL) {
        d[0x2000 + 0x18F] = 0;
        memset(d + 0x3000, 0x5A, 0x2000);
        writeWhole(cut, d, n);
        packFile(cut, z, 65536, 0, 0);
        CHECK(openErr(z) == CTR_ROM_ENCRYPTED, "an encrypted game inside");
        free(d);
    }
    remove(plain);
    remove(z);
    remove(cut);
}
#endif

/* ---- made-up files, whole and then damaged (run with -fsanitize=address to see a read past their memory) ---- */

static void w16(unsigned char* p, unsigned v) {
    p[0] = (unsigned char)v, p[1] = (unsigned char)(v >> 8);
}

static void w32(unsigned char* p, unsigned v) {
    w16(p, v & 0xFFFF), w16(p + 2, v >> 16);
}

static unsigned name16(unsigned char* p, const char* s) {
    unsigned n = 0;
    for (; *s != '\0'; s++, n += 2) {
        w16(p + n, (unsigned char)*s);
    }
    return n;
}

#define MSBT_SIZE 0x90
/* two messages, "one" and "two" */
static void makeMsbt(unsigned char* d) {
    static const char kLabels[] = "\3one\0\0\0\0\3two\1\0\0";
    memset(d, 0, MSBT_SIZE);
    memcpy(d, "MsgStdBn\xFF\xFE\0\0\1\3", 14);
    w16(d + 0xE, 2);
    memcpy(d + 0x20, "LBL1", 4);
    w32(d + 0x24, 0x20);
    w32(d + 0x30, 1); /* a slot: two labels at 0xC */
    w32(d + 0x34, 2);
    w32(d + 0x38, 0xC);
    memcpy(d + 0x3C, kLabels, 16);
    memcpy(d + 0x50, "TXT2", 4);
    w32(d + 0x54, 0x30);
    w32(d + 0x60, 2);
    w32(d + 0x64, 0xC);
    w32(d + 0x68, 0x18);
    name16(d + 0x6C, "Hello");
    w16(d + 0x78, 0x0E); /* a tag with two bytes of its own, then text */
    w16(d + 0x7E, 2);
    name16(d + 0x82, "Bye");
}

#define ROM_SIZE 0x4000
#define L3 0x1C00 /* (the partition at 0x400, its RomFS 0x1000 in, the level 3 a block after) */
static void makeRom(unsigned char* d) {
    unsigned char *dirs = d + L3 + 0x40, *files = d + L3 + 0x100;
    unsigned n;
    memset(d, 0, ROM_SIZE);
    memcpy(d + 0x100, "NCSD", 4);
    w32(d + 0x120, 2);
    w32(d + 0x124, (ROM_SIZE - 0x400) / 0x200);
    memcpy(d + 0x400 + 0x100, "NCCH", 4);
    memcpy(d + 0x400 + 0x150, "CTR-P-TEST", 10);
    d[0x400 + 0x18F] = 4;
    w32(d + 0x400 + 0x1B0, 8);
    w32(d + 0x400 + 0x1B4, (ROM_SIZE - 0x1400) / 0x200);
    memcpy(d + 0x1400, "IVFC", 4);
    w32(d + 0x1404, 0x10000);
    w32(d + 0x1408, 0x20);
    w32(d + 0x144C, 11);
    /* the level 3: the root with "two.msbt" and the folder "a" with "one.bin" */
    w32(d + L3, 0x28);
    w32(d + L3 + 0xC, 0x40);
    w32(d + L3 + 0x10, 0x18 + 0x1C);
    w32(d + L3 + 0x1C, 0x100);
    w32(d + L3 + 0x20, 0x30 + 0x30);
    w32(d + L3 + 0x24, 0x200);
    w32(dirs + 4, 0xFFFFFFFFu), w32(dirs + 8, 0x18), w32(dirs + 0xC, 0);
    w32(dirs + 0x18 + 4, 0xFFFFFFFFu), w32(dirs + 0x18 + 8, 0xFFFFFFFFu), w32(dirs + 0x18 + 0xC, 0x30);
    w32(dirs + 0x18 + 0x14, name16(dirs + 0x18 + 0x18, "a"));
    n = name16(files + 0x20, "two.msbt");
    w32(files + 4, 0xFFFFFFFFu), w32(files + 8, 0x100), w32(files + 0x10, MSBT_SIZE), w32(files + 0x1C, n);
    n = name16(files + 0x30 + 0x20, "one.bin");
    w32(files + 0x34, 0xFFFFFFFFu), w32(files + 0x38, 0), w32(files + 0x40, 0x80), w32(files + 0x4C, n);
    memset(d + L3 + 0x200, 'x', 0x80);
    makeMsbt(d + L3 + 0x300);
}

static void msbtRead(const unsigned char* d, size_t n) {
    CtrMsbt* m = ctrMsbtOpen(d, n);
    int i;
    for (i = 0; i < ctrMsbtCount(m) && i < 100; i++) {
        (void)strlen(ctrMsbtLabel(m, i));
        (void)strlen(ctrMsbtText(m, i));
    }
    ctrMsbtClose(m);
}

static void testMadeUp(void) {
    static const unsigned char kLz11[] = {0x11, 12, 0, 0, 0x08, 'A', 'B', 'C', 'D', 0x70, 0x03};
    static const unsigned char kLz10[] = {0x10, 12, 0, 0, 0x08, 'A', 'B', 'C', 'D', 0x50, 0x03};
    static unsigned char good[ROM_SIZE], bad[ROM_SIZE], msbt[MSBT_SIZE];
    const char* path = "ctr_rom_test_bad.3ds";
    int err = -1, i, t, opened = 0;
    size_t n = 0;
    FILE* f;
    CtrRom* r;
    CtrMsbt* m;
    makeMsbt(msbt);
    m = ctrMsbtOpen(msbt, sizeof(msbt));
    CHECK(m != NULL && ctrMsbtCount(m) == 2 && strcmp(ctrMsbtText(m, ctrMsbtFind(m, "one")), "Hello") == 0 &&
              strcmp(ctrMsbtText(m, ctrMsbtFind(m, "two")), "Bye") == 0, "the made-up MSBT");
    ctrMsbtClose(m);
    makeRom(good);
    for (t = 0; t < 3000; t++) {
        const double from = cpuSeconds();
        memcpy(bad, good, ROM_SIZE);
        n = t == 0 ? ROM_SIZE : t < 40 ? (size_t)(t * ROM_SIZE / 40) : damage(bad, ROM_SIZE, 0);
        if (t >= 40 && t % 4 != 0) { /* (its headers and tables: a few hundred bytes of it) */
            memcpy(bad, good, ROM_SIZE);
            n = ROM_SIZE;
            damage(t % 4 == 1 ? bad + 0x400 + 0x100 : t % 4 == 2 ? bad + 0x1400 : bad + L3, t % 4 == 3 ? 0x160 : 0x100, 0);
        }
        f = fopen(path, "wb");
        CHECK(f != NULL && fwrite(bad, 1, n, f) == n, "the made-up image isn't written");
        if (f == NULL) {
            return;
        }
        fclose(f);
        r = ctrRomOpen(path, &err);
        CHECK(r != NULL ? err == CTR_ROM_OK : err != CTR_ROM_OK, "change %d: %s, but %d", t, r != NULL ? "open" : "refused", err);
        if (t == 0) {
            unsigned char* one = (unsigned char*)ctrRomLoad(r, "/a/one.bin", 1 << 20, &n);
            CHECK(ctrRomCount(r) == 2 && one != NULL && n == 0x80 && one[0x7F] == 'x', "the made-up image: %d files", ctrRomCount(r));
            free(one);
        }
        opened += r != NULL;
        for (i = 0; i < ctrRomCount(r) && i < 20; i++) {
            unsigned char* d = (unsigned char*)ctrRomLoad(r, ctrRomPath(r, i), 1 << 20, &n);
            if (d != NULL) {
                msbtRead(d, n);
            }
            free(d);
        }
        ctrRomClose(r);
        CHECK(cpuSeconds() - from < 3, "change %d took %.1f s", t, cpuSeconds() - from);
    }
    remove(path);
    for (t = 0; t < 40000; t++) { /* (each in a block of its own size) */
        const unsigned char* from = t % 3 == 0 ? msbt : t % 3 == 1 ? kLz10 : kLz11;
        const size_t size = t % 3 == 0 ? sizeof(msbt) : sizeof(kLz11);
        unsigned char* d = (unsigned char*)malloc(size);
        memcpy(d, from, size);
        n = damage(d, size, 0);
        if (t % 3 == 0) {
            unsigned char* exact = (unsigned char*)malloc(n > 0 ? n : 1);
            memcpy(exact, d, n);
            msbtRead(exact, n);
            free(exact);
            free(d);
        } else {
            free(ctrUnpackOwned(d, &n, 1 << 16));
        }
    }
    printf("ctr_rom_test: 3000 cut or changed copies of a made-up image, %d still opened\n", opened);
}

static CtrCgfx* loadModel(CtrRom* r, const char* path) {
    size_t n = 0;
    char why[256];
    void* d = ctrRomLoad(r, path, 16u << 20, &n);
    CtrCgfx* c;
    d = d != NULL ? ctrUnpackOwned(d, &n, 16u << 20) : NULL;
    c = d != NULL ? ctrCgfxOpen((uint8_t*)d, n, why, sizeof(why)) : NULL;
    CHECK(c != NULL, "%s: %s", path, d != NULL ? why : "not read");
    return c;
}

/* the Star Haven bosses' models (ss_bosses_aurora.c): what was once read wrong */
static void testBosses(CtrRom* r) {
    CtrCgfx* c = loadModel(r, "/Graphics/enemy/e_koopa.bcrez");
    if (c != NULL) {
        /* a bone track's translation is in slots 7-9 (6 is the rotation's W): "all" stands 21.7 up, not forward */
        const int b = ctrCgfxBoneFind(c, "all"), a = ctrCgfxAnimFind(c, CTR_ANIM_SKELETAL, "KPA_S_1");
        CtrSrt* s = (CtrSrt*)calloc((size_t)ctrCgfxBoneCount(c) + 1, sizeof(CtrSrt));
        float* five = (float*)calloc((size_t)ctrCgfxMaterialCount(c) * 5 + 5, sizeof(float));
        int m;
        if (s != NULL && b >= 0 && a >= 0) {
            ctrCgfxSampleSkeleton(c, a, 0.0f, s);
            CHECK(s[b].translate[1] > 20.0f && fabsf(s[b].translate[2]) < 1.0f, "Bowser's all at %.1f %.1f %.1f",
                  s[b].translate[0], s[b].translate[1], s[b].translate[2]);
        }
        /* a material track ("Materials[\"body_mat\"].TextureCoordinators[0].Scale") reaches its material */
        for (m = 0; m < ctrCgfxMaterialCount(c) && strcmp(ctrCgfxMaterial(c, m)->name, "body_mat") != 0; m++) {
        }
        if (five != NULL && m < ctrCgfxMaterialCount(c)) {
            ctrCgfxSampleMaterials(c, ctrCgfxAnimFind(c, CTR_ANIM_MATERIAL, "KPA_S_1"), 0.0f, five, NULL);
            CHECK(fabsf(five[m * 5 + 3] - ctrCgfxMaterial(c, m)->uvScale[0]) > 0.01f, "Bowser's body_mat unmoved");
        }
        free(s);
        free(five);
        ctrCgfxClose(c);
    }
    c = loadModel(r, "/Graphics/enemy/e_dekasanbo_head.bcrez");
    if (c != NULL) {
        /* segment scale compensation is each bone's own flag: the eyes sit in the face, not 200 out */
        const int b = ctrCgfxBoneFind(c, "eye");
        CHECK(b >= 0 && fabsf(ctrCgfxBone(c, b)->world[0][3]) < 40.0f, "Pokey's eye at x %.1f",
              b >= 0 ? ctrCgfxBone(c, b)->world[0][3] : 0.0f);
        ctrCgfxClose(c);
    }
    c = loadModel(r, "/Graphics/enemy/e_dekasanbo_all.bcrez");
    if (c != NULL) {
        /* a model the file never shows (its game shows it by code): its textured meshes shown */
        int m, shown = 0;
        for (m = 0; m < ctrCgfxMeshCount(c); m++) {
            shown += ctrCgfxMesh(c, m)->visible != 0;
        }
        CHECK(shown > 30, "Tower Power Pokey: %d of %d meshes shown", shown, ctrCgfxMeshCount(c));
        ctrCgfxClose(c);
    }
}

static void testDump(const char* path) {
    int err = -1, i;
    CtrRom* r = ctrRomOpen(path, &err);
    size_t n = 0;
    void* d;
    char why[256];
    CtrCgfx* c;
    CHECK(r != NULL, "the dump can't be opened (%s)", ctrRomError(err));
    if (r == NULL) {
        return;
    }
    if (ctrRomKind(r) != CTR_ROM_FOLDER) {
        CHECK(strstr(ctrRomProductCode(r), "AG5") != NULL, "product code %s", ctrRomProductCode(r));
    }
    CHECK(ctrRomCount(r) > 1000, "only %d files", ctrRomCount(r));
    CHECK(ctrRomFind(r, "sound/stream/STRM_BGM_TITLE.bcstm") >= 0, "no title music");
    /* text: the enemy names */
    d = ctrRomLoad(r, "/messages/US_English/Enemy.msbt", 1u << 20, &n);
    if (d != NULL) {
        CtrMsbt* m = ctrMsbtOpen(d, n);
        const int k = m != NULL ? ctrMsbtFind(m, "enemy_name_LUCIE") : -1;
        CHECK(m != NULL && ctrMsbtCount(m) > 10, "Enemy.msbt not read");
        CHECK(k >= 0 && strcmp(ctrMsbtText(m, k), "Kersti") == 0, "Kersti's name: %s", k >= 0 ? ctrMsbtText(m, k) : "-");
        ctrMsbtClose(m);
        free(d);
    }
    /* music: every stream plays to its end at its length, and a looping one seeks back to its loop */
    {
        int streams = 0, played = 0;
        for (i = 0; i < ctrRomCount(r); i++) {
            const char* p = ctrRomPath(r, i);
            NxAudioInfo info;
            NxAudio* a;
            static short buf[8192];
            unsigned total = 0;
            int got;
            if (strncmp(p, "/sound/stream/", 14) != 0) {
                continue;
            }
            streams++;
            d = ctrRomLoad(r, p, 64u << 20, &n);
            a = d != NULL ? portNxAudioOpenMem((unsigned char*)d, n, &info, why, sizeof(why)) : NULL;
            CHECK(a != NULL, "%s: %s", p, d != NULL ? why : "not read");
            if (a == NULL) {
                continue;
            }
            while ((got = portNxAudioRead(a, buf, 4096)) > 0) {
                total += (unsigned)got;
            }
            CHECK(total == info.length, "%s: %u frames of %u", p, total, info.length);
            CHECK(!info.hasLoop || portNxAudioSeek(a, info.loopStart), "%s: no seek to its loop", p);
            portNxAudioClose(a);
            played++;
        }
        CHECK(streams > 100 && played == streams, "%d of %d streams", played, streams);
    }
    /* a model: Kersti's, decoded and made into the game's */
    d = ctrRomLoad(r, "/Graphics/party/p_lucie02.bcrez", 16u << 20, &n);
    d = d != NULL ? ctrUnpackOwned(d, &n, 16u << 20) : NULL;
    c = d != NULL ? ctrCgfxOpen((uint8_t*)d, n, why, sizeof(why)) : NULL;
    CHECK(c != NULL, "Kersti's model: %s", d != NULL ? why : "not read");
    if (c != NULL) {
        SsMakeOptions o = {0.55f, 1.0f, 2, NULL, 0};
        uint8_t *m = NULL, *t = NULL;
        uint32_t ms = 0, ts = 0;
        int w = 0, h = 0;
        unsigned char* px;
        float b[6];
        CHECK(ctrCgfxBoneCount(c) > 10 && ctrCgfxMeshCount(c) > 3, "bones %d meshes %d", ctrCgfxBoneCount(c),
              ctrCgfxMeshCount(c));
        CHECK(ctrCgfxAnimFind(c, CTR_ANIM_SKELETAL, "p_lucie02_s") >= 0, "no stand animation");
        CHECK(ctrCgfxBounds(c, b) && b[4] - b[1] > 10.0f && b[4] - b[1] < 40.0f, "her height %.1f", b[4] - b[1]);
        px = ctrCgfxTextureDecode(c, 0, &w, &h);
        CHECK(px != NULL && w >= 8 && h >= 8, "her first texture");
        free(px);
        CHECK(ssModelMake(c, &o, "ss_test", &m, &ms, &t, &ts, why, sizeof(why)), "not made: %s", why);
        CHECK(m == NULL || portAnimCheckModel(m, ms, strictAll, NULL, why, sizeof(why)), "made, not right: %s", why);
        free(m);
        free(t);
        ctrCgfxClose(c);
    }
    testBosses(r);
    ctrRomClose(r);
}

int main(void) {
    const char* dump = getenv("PAPERCUT_SS_DISC");
    testPacking();
    testEncrypted();
#ifdef PORT_HAVE_ZSTD
    testCompressed();
#endif
    testMadeUp();
    if (dump == NULL || dump[0] == '\0') {
        printf("ctr_rom_test: no Sticker Star dump ($PAPERCUT_SS_DISC): its own checks skipped\n");
    } else {
#ifdef PORT_HAVE_ZSTD
        const char* pack = getenv("PAPERCUT_SS_PACK");
        if (pack != NULL) {
            const char* kb = getenv("PAPERCUT_SS_PACK_KB");
            CHECK(packFile(dump, pack, (size_t)(kb != NULL ? atoi(kb) : 256) << 10, 64, 0), "the dump not packed");
            dump = pack;
        }
#endif
        testDump(dump);
    }
    printf("ctr_rom_test: %s\n", sFails ? "FAILED" : "passed");
    return sFails ? 1 : 0;
}
