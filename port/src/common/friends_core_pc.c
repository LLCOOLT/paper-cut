/* Friends in online play: the core (port/include/port/friends_core.h says what it does, what feeds it and what it
 * protects against). The cryptography is the rooms' (online_seal_pc.c): Mbed TLS's HKDF and HMAC with SHA-256, and its
 * CTR_DRBG for randomness. */
#include "port/friends_core.h"
#include "port/file_pc.h"
#include "port/file_write.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <sys/stat.h>
#endif

#define CODE_CHARS "23456789ABCDEFGHJKMNPQRSTUVWXYZ" /* PORT_ONLINE_CODE_CHARS */
#define FILE_CAP 32768
#define PROOF_MS 10000u
#define NONCE_AGAIN_MS 3000u
#define SAVE_AGAIN_MS 5000u
#define PLAYED_S 600         /* "last played" is kept to this many seconds */
#define NAME_SAVE_MS 600000u /* a name that keeps changing (theirs to change) is written this often at most */
#define MET_MS 15000u        /* their number is in and their tags don't come: no longer waited for */
#define HOLD_TRIES 3         /* our yes said this often to an unfinished friend before their new ask is a question */
#define STEP_MS 500u /* the most one frame counts for: a clock that jumps or a phone put away ends nothing */
#define TAG_MSGS (FC_MAX / 2)
#define HEARD_MAX 400

/* ---- cryptography ---- */

#if (defined(__EMSCRIPTEN__) && !defined(PORT_WEB_ONLINE)) || !defined(PORT_ONLINE_WS)

static void wipe(void* p, size_t n) {
    volatile unsigned char* v = (volatile unsigned char*)p;
    while (n-- > 0) {
        *v++ = 0;
    }
}
static int randomBytes(uint8_t* out, size_t n) {
    (void)out;
    (void)n;
    return 0;
}
static int hkdf(const uint8_t* in, size_t inLen, const char* label, uint8_t* out, size_t n) {
    (void)in;
    (void)inLen;
    (void)label;
    memset(out, 0, n);
    return 0;
}
static int hmac16(const uint8_t key[32], const uint8_t* in, size_t n, uint8_t out[16]) {
    (void)key;
    (void)in;
    (void)n;
    memset(out, 0, 16);
    return 0;
}

#else

#include <mbedtls/ctr_drbg.h>
#include <mbedtls/entropy.h>
#include <mbedtls/hkdf.h>
#include <mbedtls/md.h>
#include <mbedtls/platform_util.h>

static void wipe(void* p, size_t n) {
    mbedtls_platform_zeroize(p, n);
}

/* (one of its own: online_seal_pc.c's is behind its lock and its links) */
static int randomBytes(uint8_t* out, size_t n) {
    static mbedtls_entropy_context sEntropy;
    static mbedtls_ctr_drbg_context sDrbg;
    static int sReady;
    if (!sReady) {
        mbedtls_entropy_init(&sEntropy);
        mbedtls_ctr_drbg_init(&sDrbg);
        if (mbedtls_ctr_drbg_seed(&sDrbg, mbedtls_entropy_func, &sEntropy, (const unsigned char*)"pcfriends", 9) != 0) {
            mbedtls_ctr_drbg_free(&sDrbg);
            mbedtls_entropy_free(&sEntropy);
            return 0;
        }
        sReady = 1;
    }
    return mbedtls_ctr_drbg_random(&sDrbg, out, n) == 0;
}

static int hkdf(const uint8_t* in, size_t inLen, const char* label, uint8_t* out, size_t n) {
    return mbedtls_hkdf(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), (const unsigned char*)"Paper Cut friends 1", 19, in,
                        inLen, (const unsigned char*)label, strlen(label), out, n) == 0;
}

static int hmac16(const uint8_t key[32], const uint8_t* in, size_t n, uint8_t out[16]) {
    unsigned char whole[32];
    const int ok = mbedtls_md_hmac(mbedtls_md_info_from_type(MBEDTLS_MD_SHA256), key, 32, in, n, whole) == 0;
    memcpy(out, whole, 16);
    wipe(whole, sizeof(whole));
    return ok;
}

#endif

/* (in the same time whatever differs) */
static int same16(const uint8_t* a, const uint8_t* b) {
    volatile uint8_t d = 0;
    int i;
    for (i = 0; i < FC_HALF; i++) {
        d |= (uint8_t)(a[i] ^ b[i]);
    }
    return d == 0;
}

static int zero(const uint8_t* p, size_t n) {
    uint8_t d = 0;
    while (n-- > 0) {
        d |= *p++;
    }
    return d == 0;
}

/* a pair's secret, the same at both ends whoever asked: the halves in order of their bytes */
static int pairSecret(const uint8_t* mine, const uint8_t* theirs, uint8_t out[32]) {
    uint8_t in[2 * FC_HALF];
    const int first = memcmp(mine, theirs, FC_HALF) < 0;
    int ok;
    memcpy(in, first ? mine : theirs, FC_HALF);
    memcpy(in + FC_HALF, first ? theirs : mine, FC_HALF);
    ok = hkdf(in, sizeof(in), "pair", out, 32);
    wipe(in, sizeof(in));
    return ok;
}

/* the check of one meeting: what it's for, who sends it, both fresh numbers, the link and the room */
static int meetingMac(const FcLink* L, const uint8_t key[32], const char* what, int fromHost, uint8_t out[16]) {
    uint8_t in[8 + 1 + 2 * FC_HALF + FC_BINDING + FC_CODE];
    memset(in, 0, sizeof(in));
    memcpy(in, what, strlen(what) < 8 ? strlen(what) : 8);
    in[8] = fromHost ? 1 : 2;
    memcpy(in + 9, L->host ? L->nonce : L->theirNonce, FC_HALF);
    memcpy(in + 9 + FC_HALF, L->host ? L->theirNonce : L->nonce, FC_HALF);
    memcpy(in + 9 + 2 * FC_HALF, L->binding, FC_BINDING);
    memcpy(in + 9 + 2 * FC_HALF + FC_BINDING, L->room, FC_CODE);
    return hmac16(key, in, sizeof(in), out);
}

/* a tag under one half; a yes or done under the pair's secret */
static int tagOf(const FcLink* L, const uint8_t* half, int fromHost, uint8_t out[16]) {
    uint8_t key[32];
    const int ok = hkdf(half, FC_HALF, "know again", key, sizeof(key)) && meetingMac(L, key, "tag", fromHost, out);
    wipe(key, sizeof(key));
    return ok;
}

static int checkOf(const FcLink* L, const uint8_t* mine, const uint8_t* theirs, const char* what, int fromHost,
                   uint8_t out[16]) {
    uint8_t secret[32], key[32];
    const int ok = pairSecret(mine, theirs, secret) && hkdf(secret, sizeof(secret), "agree", key, sizeof(key)) &&
                   meetingMac(L, key, what, fromHost, out);
    wipe(secret, sizeof(secret));
    wipe(key, sizeof(key));
    return ok;
}

/* ---- names ---- */

void portFcCleanName(const char* in, char* out, size_t cap) {
    const unsigned char* s = (const unsigned char*)(in != NULL ? in : "");
    size_t n = 0;
    if (cap == 0) {
        return;
    }
    while (*s != '\0') {
        uint32_t u = *s;
        int len = 1, i, ok = 1;
        if (u >= 0xC2 && u <= 0xDF) {
            len = 2;
            u &= 0x1F;
        } else if (u >= 0xE0 && u <= 0xEF) {
            len = 3;
            u &= 0x0F;
        } else if (u >= 0xF0 && u <= 0xF4) {
            len = 4;
            u &= 0x07;
        } else if (u >= 0x80) {
            ok = 0;
        }
        for (i = 1; ok && i < len; i++) {
            if ((s[i] & 0xC0) != 0x80) { /* (the text's end too) */
                ok = 0;
            } else {
                u = u << 6 | (s[i] & 0x3Fu);
            }
        }
        if (!ok || (len == 3 && u < 0x800) || (len == 4 && (u < 0x10000 || u > 0x10FFFF)) ||
            (u >= 0xD800 && u <= 0xDFFF)) {
            s++; /* (not UTF-8: this byte out) */
            continue;
        }
        if (u < 0x20 || (u >= 0x7F && u < 0xA0) || u == '<' || u == '>' || u == '{' || u == '}' || u == 0xAD ||
            u == 0x061C || (u >= 0x200B && u <= 0x200F) || (u >= 0x2028 && u <= 0x202E) ||
            (u >= 0x2060 && u <= 0x206F) || u == 0xFEFF || (u >= 0xFFF0 && u <= 0xFFFB) || u >= 0xE0000) {
            s += len; /* (what isn't seen, turns text round, or is markup) */
            continue;
        }
        if (n + (size_t)len >= cap) {
            break;
        }
        memcpy(out + n, s, (size_t)len);
        n += (size_t)len;
        s += len;
    }
    while (n > 0 && out[n - 1] == ' ') {
        n--;
    }
    out[n] = '\0';
    if (out[strspn(out, " ")] == '\0') {
        snprintf(out, cap, "%s", "Player");
    }
}

int portFcMadeUpName(char* out, size_t cap) {
    static const char* const kFirst[32] = {"Merry", "Sunny", "Swift", "Quiet", "Lucky", "Brave", "Clever", "Gentle",
                                           "Jolly", "Breezy", "Cosy", "Dapper", "Eager", "Fancy", "Golden", "Handy",
                                           "Bright", "Kindly", "Lively", "Mellow", "Neat", "Perky", "Plucky", "Rosy",
                                           "Silver", "Snowy", "Sturdy", "Tidy", "Velvet", "Windy", "Zesty", "Crisp"};
    static const char* const kSecond[32] = {"Kite", "Lantern", "Teapot", "Pebble", "Acorn", "Button", "Comet", "Drum",
                                            "Feather", "Garden", "Harbor", "Island", "Jigsaw", "Ladder", "Maple", "Notebook",
                                            "Orchard", "Paper", "Quill", "Ribbon", "Sail", "Ticket", "Umbrella", "Violin",
                                            "Wagon", "Anchor", "Biscuit", "Candle", "Daisy", "Envelope", "Fiddle", "Clover"};
    uint8_t r[2];
    if (!randomBytes(r, sizeof(r))) {
        snprintf(out, cap, "%s", "Player");
        return 0;
    }
    snprintf(out, cap, "%s %s", kFirst[r[0] & 31], kSecond[r[1] & 31]);
    return 1;
}

/* ---- the list ---- */

static FcRow* rowOf(FcCore* c, uint32_t id) {
    int i;
    for (i = 0; id != 0 && i < c->rows; i++) {
        if (c->row[i].id == id) {
            return &c->row[i];
        }
    }
    return NULL;
}

const FcRow* portFcGet(const FcCore* c, uint32_t id) {
    return rowOf((FcCore*)c, id);
}

const FcRow* portFcAt(const FcCore* c, int i) {
    int k, m;
    for (k = 0; i >= 0 && k < c->rows; k++) {
        int later = 0;
        for (m = 0; m < c->rows; m++) {
            later += c->row[m].seq > c->row[k].seq;
        }
        if (later == i) {
            return &c->row[k];
        }
    }
    return NULL;
}

uint32_t portFcSameName(const FcCore* c, const char* name, uint32_t except) {
    char clean[FC_NAME];
    const FcRow* r;
    int i;
    portFcCleanName(name, clean, sizeof(clean));
    for (i = 0; (r = portFcAt(c, i)) != NULL; i++) {
        if (r->state >= FC_PENDING && r->id != except && !strcmp(r->name, clean)) {
            return r->id;
        }
    }
    return 0;
}

static void dropAt(FcCore* c, int i) {
    const uint32_t id = c->row[i].id;
    int k;
    c->rows--;
    if (i != c->rows) {
        c->row[i] = c->row[c->rows];
    }
    wipe(&c->row[c->rows], sizeof(FcRow));
    for (k = 0; k < c->rows; k++) {
        if (c->row[k].replaces == id) {
            c->row[k].replaces = 0;
        }
    }
    for (k = 0; k < FC_LINKS; k++) {
        FcLink* L = &c->link[k];
        if (id != 0 && (L->proved == id || L->askId == id || L->yesId == id)) {
            L->dropped = 1; /* (what they still say about it is no fault of theirs) */
        }
        if (L->proved == id) {
            L->proved = 0;
        }
        if (L->askId == id) {
            L->askId = 0;
            L->needAsk = 0;
        }
        if (L->yesId == id) {
            L->yesId = 0;
            L->needYes = L->needDone = 0;
        }
    }
    c->gen++;
}

static void dropId(FcCore* c, uint32_t id) {
    int i;
    for (i = 0; id != 0 && i < c->rows; i++) {
        if (c->row[i].id == id) {
            dropAt(c, i);
            return;
        }
    }
}

/* session numbers (0: none) */
static int sessionAt(const uint64_t* list, uint64_t session) {
    int i;
    for (i = 0; session != 0 && i < FC_SESSIONS; i++) {
        if (list[i] == session) {
            return i;
        }
    }
    return -1;
}

static void sessionPut(uint64_t* list, int* at, uint64_t session) {
    if (session != 0 && sessionAt(list, session) < 0) {
        list[*at] = session;
        *at = (*at + 1) % FC_SESSIONS;
    }
}

static void sessionDrop(uint64_t* list, uint64_t session) {
    const int i = sessionAt(list, session);
    if (i >= 0) {
        list[i] = 0;
    }
}

/* let in: the latest known. Visitors never push out someone who plays here now (FC_LINKS is far below FC_SESSIONS) */
static void knownPut(FcCore* c, uint64_t session) {
    int k;
    sessionDrop(c->known, session);
    for (k = 0; k < FC_LINKS; k++) {
        if (c->link[k].open && c->link[k].session != 0 && c->link[k].session == c->known[c->knownAt]) {
            c->knownAt = (c->knownAt + 1) % FC_SESSIONS;
            k = -1; /* (the next place may be another's who plays) */
        }
    }
    sessionPut(c->known, &c->knownAt, session);
}

/* ---- the file ----
 * Text: a heading with its version and its check (every later version keeps that line's form), a line an entry, each with its own check (damage, not an attacker: whoever can
 * write here can read here), and an end line, so one cut short is known. */

static uint32_t crc(const char* p, size_t n) {
    uint32_t h = 0xFFFFFFFFu;
    int i;
    while (n-- > 0) {
        h ^= (unsigned char)*p++;
        for (i = 0; i < 8; i++) {
            h = h >> 1 ^ (0xEDB88320u & (0u - (h & 1u)));
        }
    }
    return ~h;
}

static void pathOf(const FcCore* c, const char* ext, char* out, size_t cap) {
    snprintf(out, cap, "%s/friends.txt%s", c->dir, ext);
}

static void hexOut(const uint8_t* in, char* out) {
    int i;
    for (i = 0; i < FC_HALF; i++) {
        snprintf(out + 2 * i, 3, "%02x", in[i]);
    }
}

static int hexVal(char ch) {
    return ch >= '0' && ch <= '9' ? ch - '0' : ch >= 'a' && ch <= 'f' ? ch - 'a' + 10
                                           : ch >= 'A' && ch <= 'F'   ? ch - 'A' + 10
                                                                      : -1;
}

static int hexIn(const char* in, uint8_t* out) {
    int i;
    if (strlen(in) != 2 * FC_HALF) {
        return 0;
    }
    for (i = 0; i < FC_HALF; i++) {
        const int hi = hexVal(in[2 * i]), lo = hexVal(in[2 * i + 1]);
        if (hi < 0 || lo < 0) {
            return 0;
        }
        out[i] = (uint8_t)(hi << 4 | lo);
    }
    return 1;
}

#define HEADING "paper-cut-friends 1"

/* the version the first line says, 0 when that line is damaged (a flipped digit isn't a newer version) */
static int versionOf(const char* text) {
    int version = 0, end = 0;
    unsigned sum = 0;
    if (sscanf(text, "paper-cut-friends %9d%n %8x", &version, &end, &sum) != 2 || version < 1) {
        return 0;
    }
    return sum == crc(text, (size_t)end) ? version : 0;
}

static int textOf(const FcCore* c, char* out, size_t cap) {
    size_t n = 0;
    int i, k;
    n += (size_t)snprintf(out + n, cap - n, "%s %08x\n# Private: whoever has this file can pass for you. Never send it to anyone.\n",
                          HEADING, (unsigned)crc(HEADING, strlen(HEADING)));
    for (i = 0; i < c->rows; i++) {
        const FcRow* r = &c->row[i];
        char line[320], mine[2 * FC_HALF + 1], theirs[2 * FC_HALF + 1], name[3 * FC_NAME + 1];
        size_t m = 0;
        for (k = 0; r->name[k] != '\0'; k++) {
            m += (size_t)snprintf(name + m, sizeof(name) - m, "%02x", (unsigned char)r->name[k]);
        }
        hexOut(r->mine, mine);
        hexOut(r->theirs, theirs);
        snprintf(line, sizeof(line), "f %u %u %u %u %lld %u %s %s %s", (unsigned)r->id, (unsigned)r->state,
                 (unsigned)r->muted, (unsigned)r->seq, (long long)r->last, (unsigned)r->replaces, mine, theirs, name);
        n += (size_t)snprintf(out + n, cap - n, "%s %08x\n", line, (unsigned)crc(line, strlen(line)));
        wipe(line, sizeof(line));
        wipe(mine, sizeof(mine));
        wipe(theirs, sizeof(theirs));
    }
    n += (size_t)snprintf(out + n, cap - n, "end %d %08x\n", c->rows, (unsigned)crc(out, n));
    return (int)n;
}

/* the list written, then its copy. 0: the file on the disk is still the last whole one */
static int save(FcCore* c) {
    char path[FC_PATH + 32], prev[FC_PATH + 32];
    static char text[FILE_CAP];
    int n, ok;
    c->dirty = 1;
    if (!c->opened || c->file == FC_FILE_BLOCKED || c->file == FC_FILE_NEWER) {
        return 0; /* (saveAge goes on: a player who presses again and again mustn't put off the next look at the file) */
    }
    c->saveAge = 0;
    if (portPathKind(c->dir) != 2) {
        if (portMkdir(c->dir) != 0) {
            return 0;
        }
    }
#ifndef _WIN32
    chmod(c->dir, 0700); /* (a computer with more than one account: this one's only) */
#endif
    pathOf(c, "", path, sizeof(path));
    pathOf(c, ".prev", prev, sizeof(prev));
    n = textOf(c, text, sizeof(text));
    ok = portFileWriteAll(path, text, (size_t)n);
    if (ok) {
        c->dirty = c->nameLate = 0;
        if (!portFileWriteAll(prev, text, (size_t)n)) {
            portRemove(prev); /* (an old copy could bring a removed friend back) */
        }
    }
    wipe(text, sizeof(text));
    return ok;
}

/* one line into the list; 0 not an entry that can be one */
static int lineIn(FcCore* c, char* line, size_t len) {
    unsigned id, state, muted, seq, replaces, sum;
    long long last;
    char mine[40], theirs[40], name[3 * FC_NAME + 1], plain[FC_NAME];
    char* tail = len > 9 && len < 320 ? line + len - 9 : NULL;
    FcRow r;
    size_t i, n;
    int k, ok = 0, twice = 0; /* (twice: the copy's, in already) */
    if (tail == NULL || tail[0] != ' ' || sscanf(tail + 1, "%8x", &sum) != 1 || sum != crc(line, len - 9)) {
        return 0;
    }
    memset(&r, 0, sizeof(r));
    *tail = '\0';
    if (sscanf(line, "f %10u %1u %1u %10u %20lld %10u %39s %39s %96s", &id, &state, &muted, &seq, &last, &replaces, mine,
               theirs, name) == 9 &&
        state >= FC_ASKED && state <= FC_FRIEND && hexIn(mine, r.mine) && hexIn(theirs, r.theirs) &&
        !zero(r.mine, FC_HALF) && zero(r.theirs, FC_HALF) == (state == FC_ASKED) && !same16(r.mine, r.theirs)) {
        ok = 1;
    }
    n = ok ? strlen(name) : 0;
    ok = ok && n % 2 == 0 && n / 2 < sizeof(plain);
    for (i = 0; ok && i < n / 2; i++) {
        const int hi = hexVal(name[2 * i]), lo = hexVal(name[2 * i + 1]);
        ok = hi >= 0 && lo >= 0;
        plain[i] = (char)(hi << 4 | (lo & 15));
    }
    for (k = 0; ok && !twice && k < c->rows; k++) {
        twice = same16(c->row[k].mine, r.mine) || (state != FC_ASKED && same16(c->row[k].theirs, r.theirs));
    }
    ok = ok && (twice || c->rows < FC_MAX);
    if (ok && !twice) {
        plain[n / 2] = '\0';
        portFcCleanName(plain, r.name, sizeof(r.name));
        r.id = id;
        r.state = (uint8_t)state;
        r.muted = muted != 0;
        r.seq = seq;
        r.last = last > 0 && last < (1ll << 40) ? last : 0;
        r.replaces = replaces;
        c->row[c->rows++] = r;
    }
    wipe(&r, sizeof(r));
    wipe(mine, sizeof(mine));
    wipe(theirs, sizeof(theirs));
    return ok;
}

enum { READ_NONE,
       READ_WHOLE,
       READ_PARTS,
       READ_CANT,
       READ_NEWER };

/* the entries of one file added to the list */
static int readFile(FcCore* c, const char* path) {
    static char text[FILE_CAP + 1];
    FILE* f;
    size_t n, at;
    int entries = 0, bad = 0, version, ended = 0, state;
    if (portPathKind(path) == 0) {
        return READ_NONE;
    }
    f = portFopen(path, "rb");
    if (f == NULL) {
        return READ_CANT;
    }
    n = fread(text, 1, FILE_CAP, f);
    if (ferror(f)) {
        fclose(f);
        wipe(text, sizeof(text));
        return READ_CANT;
    }
    fclose(f);
    text[n] = '\0';
    version = versionOf(text);
    if (version > 1) {
        wipe(text, sizeof(text));
        return READ_NEWER;
    }
    for (at = 0; at < n;) {
        char* line = text + at;
        char* nl = (char*)memchr(line, '\n', n - at);
        const size_t len = nl != NULL ? (size_t)(nl - line) : n - at;
        if (nl == NULL) {
            bad++;
        }
        if (len > 4 && !memcmp(line, "end ", 4)) {
            int count = -1;
            unsigned sum = 0;
            /* (an entry's line has its last space cut to an end mark by lineIn: put back there) */
            ended = nl != NULL && sscanf(line, "end %9d %8x", &count, &sum) == 2 && count == entries && at + len + 1 == n &&
                    sum == crc(text, at);
            break;
        }
        if (len > 2 && line[0] == 'f' && line[1] == ' ') {
            if (lineIn(c, line, len)) {
                entries++;
            } else {
                bad++;
            }
            if (len > 9 && line[len - 9] == '\0') {
                line[len - 9] = ' ';
            }
        }
        at += len + 1;
    }
    state = version == 1 && ended && bad == 0 ? READ_WHOLE : READ_PARTS;
    wipe(text, sizeof(text));
    return state;
}

/* ids and order made sound again, whatever the file said */
static void tidy(FcCore* c) {
    uint32_t old[FC_MAX], rank[FC_MAX];
    int i, k;
    for (;;) { /* (a damaged file and its copy together can hold more unanswered asks than are kept) */
        int asked = 0, oldest = -1;
        for (i = 0; i < c->rows; i++) {
            if (c->row[i].state == FC_ASKED) {
                asked++;
                oldest = oldest < 0 || c->row[i].seq < c->row[oldest].seq ? i : oldest;
            }
        }
        if (asked <= FC_ASKED_MAX) {
            break;
        }
        dropAt(c, oldest);
    }
    for (i = 0; i < c->rows; i++) {
        old[i] = c->row[i].id;
        rank[i] = 1;
        for (k = 0; k < c->rows; k++) {
            rank[i] += c->row[k].seq < c->row[i].seq || (c->row[k].seq == c->row[i].seq && k < i);
        }
    }
    for (i = 0; i < c->rows; i++) {
        uint32_t replaces = 0;
        for (k = 0; k < c->rows; k++) {
            if (k != i && c->row[i].replaces != 0 && old[k] == c->row[i].replaces) {
                replaces = (uint32_t)k + 1;
            }
        }
        c->row[i].replaces = replaces;
    }
    for (i = 0; i < c->rows; i++) {
        c->row[i].id = (uint32_t)i + 1;
        c->row[i].seq = rank[i];
    }
    c->nextId = c->nextSeq = (uint32_t)c->rows + 1;
    c->gen++;
}

static void keepAside(const char* path, const char* aside) {
    static char text[FILE_CAP];
    FILE* f = portFopen(path, "rb");
    if (f != NULL) {
        const size_t n = fread(text, 1, sizeof(text), f);
        fclose(f);
        portFileWriteAll(aside, text, n);
        wipe(text, sizeof(text));
    }
}

static void load(FcCore* c) {
    char path[FC_PATH + 32], prev[FC_PATH + 32], aside[FC_PATH + 32];
    int a, b;
    pathOf(c, "", path, sizeof(path));
    pathOf(c, ".prev", prev, sizeof(prev));
    wipe(c->row, sizeof(c->row));
    c->rows = 0;
    a = readFile(c, path);
    if (a == READ_WHOLE) {
        c->file = FC_FILE_WHOLE;
    } else if (a == READ_NEWER || a == READ_CANT) {
        c->file = a == READ_NEWER ? FC_FILE_NEWER : FC_FILE_BLOCKED;
    } else {
        /* (gone or damaged: what its good lines say, and the copy) */
        b = readFile(c, prev);
        if (b == READ_NEWER || b == READ_CANT) {
            wipe(c->row, sizeof(c->row));
            c->rows = 0;
            c->file = b == READ_NEWER ? FC_FILE_NEWER : FC_FILE_BLOCKED;
        } else if (a == READ_NONE && b == READ_NONE) {
            c->file = FC_FILE_NEW;
        } else {
            c->file = b == READ_WHOLE ? FC_FILE_COPY : FC_FILE_PARTS;
        }
    }
    tidy(c);
    if (a == READ_PARTS && c->file != FC_FILE_BLOCKED && c->file != FC_FILE_NEWER) {
        pathOf(c, ".damaged", aside, sizeof(aside));
        keepAside(path, aside); /* (the file itself stays until the new one is over it) */
    }
    if (c->file == FC_FILE_COPY || c->file == FC_FILE_PARTS) {
        save(c);
    }
    printf("[friends] list: %d entries (%s)\n", c->rows,
           c->file == FC_FILE_NEW       ? "no file yet"
           : c->file == FC_FILE_WHOLE   ? "whole"
           : c->file == FC_FILE_COPY    ? "the file was damaged or gone: from its copy"
           : c->file == FC_FILE_PARTS   ? "damaged: what could be read"
           : c->file == FC_FILE_BLOCKED ? "can't be read now: left alone, tried again"
                                        : "a newer Paper Cut's: left alone");
    fflush(stdout);
}

int portFcOpen(FcCore* c, const char* userDir) {
    memset(c, 0, sizeof(*c));
    c->nextId = c->nextSeq = 1;
    c->nameAge = NAME_SAVE_MS;
    if (snprintf(c->dir, sizeof(c->dir), "%s/%s", userDir != NULL ? userDir : ".", FC_DIR) >= (int)sizeof(c->dir)) {
        c->file = FC_FILE_BLOCKED;
        return c->file;
    }
    c->opened = 1;
    load(c);
    return c->file;
}

void portFcClose(FcCore* c) {
    if (c->opened && (c->dirty || c->nameLate)) {
        save(c);
    }
    wipe(c, sizeof(*c));
}

int portFcSaved(const FcCore* c) {
    return !c->dirty;
}

int portFcPrivatePath(const char* path) {
    const size_t n = strlen(FC_DIR);
    const char* p = path;
    while (p != NULL && *p != '\0') {
        size_t len = strcspn(p, "/\\"), i;
        if (len == n) {
            for (i = 0; i < n && ((p[i] >= 'A' && p[i] <= 'Z') ? p[i] + 32 : p[i]) == FC_DIR[i]; i++) {
            }
            if (i == n) {
                return 1;
            }
        }
        p += len;
        p += *p != '\0';
    }
    return 0;
}

int portFcRemove(FcCore* c, uint32_t id) {
    char aside[FC_PATH + 32];
    if (rowOf(c, id) == NULL) {
        return FC_E_NONE;
    }
    dropId(c, id);
    pathOf(c, ".damaged", aside, sizeof(aside));
    if (portPathKind(aside) == 1) {
        portRemove(aside); /* (it could hold their secret still) */
    }
    printf("[friends] entry %u removed\n", (unsigned)id);
    fflush(stdout);
    return save(c) ? FC_OK : FC_E_FILE;
}

/* ---- a link ---- */

static FcLink* linkOf(const FcCore* c, int link) {
    return link >= 0 && link < FC_LINKS && c->link[link].open ? (FcLink*)&c->link[link] : NULL;
}

/* (friends can be made and proved on it) */
static int linkWorks(const FcLink* L) {
    return L != NULL && L->able && L->sealed && !L->deaf;
}

void portFcLinkClose(FcCore* c, int link) {
    if (link >= 0 && link < FC_LINKS) {
        const uint64_t session = c->link[link].open ? c->link[link].session : 0;
        wipe(&c->link[link], sizeof(FcLink));
        if (sessionAt(c->known, session) >= 0) {
            knownPut(c, session); /* (a line that dropped: the last to be forgotten) */
        }
    }
}

int portFcLinkOpen(FcCore* c, int link, const FcLinkInfo* info) {
    FcLink* L;
    size_t i;
    if (link < 0 || link >= FC_LINKS || info == NULL) {
        return 0;
    }
    portFcLinkClose(c, link);
    L = &c->link[link];
    L->open = 1;
    L->host = info->host != 0;
    L->able = info->able != 0;
    L->session = info->session;
    L->pair = info->pair;
    portFcCleanName(info->name, L->name, sizeof(L->name));
    if (info->room != NULL && strlen(info->room) == FC_CODE) {
        L->sealed = 1;
        for (i = 0; i < FC_CODE; i++) {
            L->room[i] = info->room[i];
            L->sealed = L->sealed && strchr(CODE_CHARS, info->room[i]) != NULL;
        }
    }
    L->sealed = L->sealed && info->binding != NULL && !zero(info->binding, FC_BINDING);
    if (L->sealed) {
        memcpy(L->binding, info->binding, FC_BINDING);
        L->sealed = randomBytes(L->nonce, FC_HALF) && randomBytes(L->padKey, FC_HALF) && !zero(L->nonce, FC_HALF);
    }
    return linkWorks(L);
}

static void bad(FcLink* L, const char* what) {
    if (L->bad == 0) {
        printf("[friends] a message that doesn't fit was dropped (%s)\n", what); /* (once a link) */
        fflush(stdout);
    }
    if (++L->bad >= FC_BAD_MAX) {
        L->deaf = 1;
        L->question = 0;
    }
}

/* what this link's other side would send for each entry */
static void expectTags(FcCore* c, FcLink* L) {
    int i;
    if (L->expectGen == c->gen) {
        return;
    }
    memset(L->expect, 0, sizeof(L->expect));
    for (i = 0; i < c->rows; i++) {
        if (c->row[i].state >= FC_PENDING && !tagOf(L, c->row[i].theirs, !L->host, L->expect[i])) {
            memset(L->expect[i], 0, FC_HALF);
        }
    }
    L->expectGen = c->gen;
}

/* the last step said again: harmless when it had arrived, and what finishes an add that was cut */
static void sayYesFor(FcLink* L, uint32_t id) {
    L->yesId = id;
    L->needYes = 1;
    L->yesAge = 0;
}

/* (rows can move) */
static void provedNow(FcCore* c, FcLink* L, uint32_t id) {
    if (L->proved == id) {
        return;
    }
    L->proved = id;
    L->met = 1;
    L->question = 0;
    if (L->askId != 0 && L->askId != id) {
        dropId(c, L->askId); /* (asked before they were known: there's an entry already, and one is enough) */
        c->dirty = 1;
    }
    printf("[friends] entry %u is here (%s)\n", (unsigned)id, rowOf(c, id)->state == FC_FRIEND ? "friend" : "not finished");
    fflush(stdout);
}

static void hearTags(FcCore* c, FcLink* L, const FcMsg* m) {
    int i, k;
    if (L->proved != 0 || L->tagsSeen >= TAG_MSGS) {
        return;
    }
    for (i = 0; i < L->tagsSeen; i++) {
        if (same16(L->seen[i], m->a)) {
            return;
        }
    }
    expectTags(c, L);
    for (k = 0; k < 2; k++) {
        const uint8_t* tag = k ? m->b : m->a;
        for (i = 0; i < c->rows; i++) {
            if (!zero(L->expect[i], FC_HALF) && same16(L->expect[i], tag)) {
                const uint32_t id = c->row[i].id;
                provedNow(c, L, id);
                sayYesFor(L, id);
                return;
            }
        }
    }
    memcpy(L->seen[L->tagsSeen++], m->a, FC_HALF);
    if (L->tagsSeen >= TAG_MSGS) {
        L->met = 1; /* (all 32: nobody we know) */
    }
}

/* entry i is a friend from now on, kept on the disk first; 0 it couldn't be (their next yes tries again) */
static int befriend(FcCore* c, FcLink* L, FcRow* r, const uint8_t* theirs) {
    const FcRow was = *r;
    const uint32_t id = r->id;
    const uint32_t replaces = r->replaces;
    const int dirty = c->dirty;
    int i;
    if (r->state == FC_FRIEND) {
        provedNow(c, L, id);
        return 1;
    }
    memmove(r->theirs, theirs, FC_HALF);
    r->state = FC_FRIEND;
    r->seq = c->nextSeq++;
    c->gen++;
    if (!save(c)) {
        *r = was;
        c->gen++;
        c->dirty = dirty; /* (this change isn't one to try again) */
        return 0;
    }
    printf("[friends] entry %u is a friend now\n", (unsigned)id);
    fflush(stdout);
    if (L->askId == id) {
        L->askId = 0;
        L->needAsk = 0;
    }
    provedNow(c, L, id); /* (r isn't valid past here: entries move) */
    if (replaces != 0) {
        dropId(c, replaces);
        c->dirty = 1;
    }
    for (i = c->rows - 1; i >= 0; i--) { /* (asks to the same player over a link that dropped) */
        if (L->session != 0 && c->row[i].state == FC_ASKED && c->row[i].asked == L->session) {
            dropAt(c, i);
            c->dirty = 1;
        }
    }
    r = rowOf(c, id);
    if (r != NULL) {
        r->replaces = 0;
    }
    if (c->dirty) {
        save(c);
    }
    return 1;
}

static void hearYes(FcCore* c, FcLink* L, const FcMsg* m) {
    uint8_t want[FC_HALF];
    int i;
    for (i = 0; i < c->rows; i++) {
        FcRow* r = &c->row[i];
        /* (an unfinished one takes another half than the one it has: they took an ask back, then said yes to ours. Only the
           player our half was sent to can make the check) */
        const int fixed = r->state == FC_FRIEND;
        if ((fixed && !same16(r->theirs, m->a)) || same16(r->mine, m->a) ||
            !checkOf(L, r->mine, m->a, "yes", !L->host, want) || !same16(want, m->b)) {
            continue;
        }
        {
            const uint32_t id = r->id;
            if (befriend(c, L, r, m->a) && L->doneTries < 8) {
                L->yesId = id;
                L->needDone = 1;
                L->doneTries++;
            }
        }
        return;
    }
    if (!L->dropped) { /* (else to an ask taken back) */
        bad(L, "a yes to nothing asked");
    }
}

static void hearDone(FcCore* c, FcLink* L, const FcMsg* m) {
    FcRow* r = rowOf(c, L->yesId);
    uint8_t want[FC_HALF];
    int finishes;
    if (r == NULL || r->state < FC_PENDING || !checkOf(L, r->mine, r->theirs, "done", !L->host, want) ||
        !same16(want, m->a)) {
        if (!L->dropped) {
            bad(L, "a done to nothing");
        }
        return;
    }
    finishes = r->state == FC_PENDING;
    if (befriend(c, L, r, r->theirs)) {
        if (finishes) {
            L->question = 0; /* (their ask went out before our yes was in: answered by it) */
        }
        L->needYes = 0;
        L->yesTries = 255; /* (heard: no more of them) */
    }
}

/* both said yes: an entry with both halves, on the disk before the yes goes out */
static int agree(FcCore* c, FcLink* L, uint32_t replaces) {
    FcRow* r = rowOf(c, L->askId);
    const int fresh = r == NULL, dirty = c->dirty;
    FcRow was;
    if (fresh) {
        int i;
        if (c->rows >= FC_MAX) {
            /* (an ask nobody answered makes room; a friend never does) */
            int oldest = -1;
            for (i = 0; i < c->rows; i++) {
                if (c->row[i].state == FC_ASKED && (oldest < 0 || c->row[i].seq < c->row[oldest].seq)) {
                    oldest = i;
                }
            }
            if (oldest < 0) {
                return FC_E_FULL;
            }
            dropAt(c, oldest);
        }
        r = &c->row[c->rows];
        memset(r, 0, sizeof(*r));
        if (!randomBytes(r->mine, FC_HALF)) {
            return FC_E_CRYPTO;
        }
        r->id = c->nextId++;
        snprintf(r->name, sizeof(r->name), "%s", L->name);
        c->rows++;
    }
    was = *r;
    memcpy(r->theirs, L->theirAsk, FC_HALF);
    r->state = FC_PENDING;
    r->seq = c->nextSeq++;
    if (L->proved != 0 && L->proved != r->id) {
        replaces = L->proved;
    }
    r->replaces = replaces != r->id && rowOf(c, replaces) != NULL ? replaces : r->replaces;
    c->gen++;
    if (!save(c)) {
        c->dirty = dirty;
        if (fresh) {
            dropAt(c, c->rows - 1);
        } else {
            *r = was;
        }
        return FC_E_FILE;
    }
    L->question = L->refused = 0;
    L->askId = 0;
    L->needAsk = 0;
    L->yesTries = 0;
    sessionDrop(c->declined, L->session);
    printf("[friends] entry %u: both said yes\n", (unsigned)r->id);
    fflush(stdout);
    sayYesFor(L, r->id);
    return FC_OK;
}

/* they're known, with a yes of ours that may be all that was missing: a new ask of theirs waits for that, a while */
static int finishing(const FcCore* c, const FcLink* L) {
    const FcRow* r = portFcGet(c, L->proved);
    return r != NULL && r->state == FC_PENDING && L->yesId == L->proved && L->yesTries < HOLD_TRIES;
}

/* their question is there to be answered */
static int asking(const FcCore* c, const FcLink* L) {
    return L->question && !finishing(c, L);
}

static void hearAsk(FcCore* c, FcLink* L, const FcMsg* m) {
    FcRow* r = rowOf(c, L->yesId);
    int i;
    if (!zero(m->b, FC_HALF)) {
        bad(L, "an ask with more in it");
        return;
    }
    if (!zero(L->theirAsk, FC_HALF)) {
        if (same16(L->theirAsk, m->a)) {
            if (r != NULL && L->yesTries < 5) {
                L->needYes = 1; /* (ours was lost) */
            }
            return;
        }
        /* (another half: they took the first ask back and ask again. The newest counts) */
        if (L->asks >= 8) {
            bad(L, "ask after ask");
            return;
        }
        L->asks++;
    }
    for (i = 0; i < c->rows; i++) {
        if (same16(c->row[i].mine, m->a) || (c->row[i].state >= FC_PENDING && same16(c->row[i].theirs, m->a))) {
            bad(L, "an ask with a half that's in use");
            return;
        }
    }
    if (r != NULL && r->state == FC_PENDING && !zero(L->theirAsk, FC_HALF) && same16(r->theirs, L->theirAsk)) {
        /* (our player's yes was to the ask taken back: it holds for the same player's next one, on this link only) */
        const int dirty = c->dirty;
        memcpy(r->theirs, m->a, FC_HALF);
        c->gen++;
        if (!save(c)) {
            memcpy(r->theirs, L->theirAsk, FC_HALF);
            c->gen++;
            c->dirty = dirty;
            return; /* (they say it again) */
        }
        memcpy(L->theirAsk, m->a, FC_HALF);
        L->yesTries = 0;
        sayYesFor(L, r->id);
        return;
    }
    memcpy(L->theirAsk, m->a, FC_HALF);
    /* (one proved who asks has no entry of ours any more: they removed us, so it's a question like any other, and a yes
       takes the old entry's place) */
    if (L->askId != 0) {
        /* (both pressed: both said yes. It can't be kept now: their question stays) */
        L->question = agree(c, L, 0) != FC_OK;
        return;
    }
    r = rowOf(c, L->proved);
    if (sessionAt(c->muted, L->session) >= 0 || (r != NULL && r->muted)) {
        return; /* (muted: never shown) */
    }
    if (L->refused || sessionAt(c->declined, L->session) >= 0) {
        L->refused = 1; /* ("Not now" already, before they came in again) */
        return;
    }
    L->question = 1;
}

void portFcHear(FcCore* c, int link, const FcMsg* m) {
    FcLink* L = linkOf(c, link);
    if (!linkWorks(L)) {
        return;
    }
    if (++L->heard > HEARD_MAX) {
        L->deaf = 1;
        return;
    }
    if (zero(m->a, FC_HALF)) {
        bad(L, "empty");
        return;
    }
    if (m->step == FC_PROOF && zero(m->b, FC_HALF)) {
        if (same16(m->a, L->nonce)) {
            bad(L, "our own number");
        } else if (!L->haveTheirs) {
            memcpy(L->theirNonce, m->a, FC_HALF);
            L->haveTheirs = 1;
            L->expectGen = c->gen - 1;
            L->needTags = 1;
        } else if (!same16(m->a, L->theirNonce)) {
            bad(L, "another number");
        } else if (L->tagSets < 4 && !L->needTags) {
            L->needTags = 1; /* (they miss some of ours) */
            L->tagAt = 0;
        }
        return;
    }
    if (!L->haveTheirs) {
        return; /* (out of order: they say it again) */
    }
    switch (m->step) {
        case FC_PROOF:
            hearTags(c, L, m);
            break;
        case FC_ASK:
            hearAsk(c, L, m);
            break;
        case FC_YES:
            hearYes(c, L, m);
            break;
        case FC_DONE:
            hearDone(c, L, m);
            break;
        default:
            bad(L, "no such step");
            break;
    }
}

/* the tags number n and n + 1: an entry's, or random-looking ones (the same if the set goes out again) */
static int tagsOut(FcCore* c, const FcLink* L, int n, FcMsg* m) {
    int k, ok = 1;
    for (k = 0; k < 2; k++) {
        uint8_t* out = k ? m->b : m->a;
        const int i = n + k;
        if (i < c->rows) {
            ok = ok && tagOf(L, c->row[i].mine, L->host, out);
        } else {
            uint8_t key[32], in[1];
            in[0] = (uint8_t)i;
            ok = ok && hkdf(L->padKey, FC_HALF, "filler", key, sizeof(key)) && hmac16(key, in, 1, out);
            wipe(key, sizeof(key));
        }
    }
    return ok;
}

int portFcNext(FcCore* c, int link, FcMsg* out) {
    FcLink* L = linkOf(c, link);
    FcRow* r;
    memset(out, 0, sizeof(*out));
    if (!linkWorks(L)) {
        return 0;
    }
    if (!L->sentNonce) {
        L->sentNonce = 1;
        L->nonceAge = 0;
        out->step = FC_PROOF;
        memcpy(out->a, L->nonce, FC_HALF);
        return 1;
    }
    if (!L->haveTheirs) {
        return 0;
    }
    if (L->needTags) {
        out->step = FC_PROOF;
        if (!tagsOut(c, L, 2 * L->tagAt, out)) {
            L->needTags = 0;
            return 0;
        }
        if (++L->tagAt >= TAG_MSGS) {
            L->needTags = 0;
            L->tagAt = 0;
            L->tagSets++;
        }
        return 1;
    }
    if (L->needDone) {
        L->needDone = 0;
        r = rowOf(c, L->yesId);
        out->step = FC_DONE;
        if (r != NULL && r->state == FC_FRIEND && checkOf(L, r->mine, r->theirs, "done", L->host, out->a)) {
            return 1;
        }
    }
    if (L->needYes) {
        L->needYes = 0;
        r = rowOf(c, L->yesId);
        out->step = FC_YES;
        if (r != NULL && r->state >= FC_PENDING && checkOf(L, r->mine, r->theirs, "yes", L->host, out->b)) {
            memcpy(out->a, r->mine, FC_HALF);
            L->yesAge = 0;
            if (L->yesTries < 255) {
                L->yesTries++;
            }
            return 1;
        }
    }
    if (L->needAsk && L->met) {
        L->needAsk = 0;
        r = rowOf(c, L->askId);
        if (r != NULL && r->state == FC_ASKED) {
            out->step = FC_ASK;
            memset(out->b, 0, FC_HALF);
            memcpy(out->a, r->mine, FC_HALF);
            L->askAge = 0;
            L->askTries++;
            return 1;
        }
    }
    memset(out, 0, sizeof(*out));
    return 0;
}

int portFcQuestion(const FcCore* c, int link) {
    const FcLink* L = linkOf(c, link);
    return linkWorks(L) && L->met && asking(c, L);
}

int portFcAnswer(FcCore* c, int link, int yes, uint32_t replaces) {
    FcLink* L = linkOf(c, link);
    if (!linkWorks(L) || !asking(c, L)) {
        return FC_E_NONE;
    }
    if (!yes) {
        L->question = 0;
        L->refused = 1;
        sessionPut(c->declined, &c->declinedAt, L->session);
        return FC_OK;
    }
    return agree(c, L, replaces);
}

int portFcAsk(FcCore* c, int link, uint32_t replaces) {
    FcLink* L = linkOf(c, link);
    FcRow *r, gone;
    const int dirty = c->dirty;
    uint32_t yesId = 0;
    int i, asked = 0, oldest = -1, stale = -1;
    if (L == NULL || !L->sealed || L->deaf) {
        return FC_E_LINK;
    }
    if (!L->able) {
        return FC_E_OLD;
    }
    r = rowOf(c, L->proved);
    if (r != NULL) {
        if (asking(c, L)) {
            return agree(c, L, replaces);
        }
        if (r->state == FC_FRIEND) {
            return FC_E_ALREADY;
        }
        if (!L->question) { /* (with one waiting behind it, the tries go on to their end) */
            L->yesTries = 0;
        }
        sayYesFor(L, r->id);
        return FC_OK;
    }
    if (L->question || (L->refused && L->yesId == 0)) {
        return agree(c, L, replaces); /* (they asked: this is the yes, a second thought too) */
    }
    r = rowOf(c, L->yesId);
    if (L->askId != 0 || (r != NULL && !(r->state == FC_PENDING && L->yesTries >= 5 && L->yesAge >= PROOF_MS))) {
        return FC_OK; /* (on its way) */
    }
    if (r != NULL) { /* (said five times to an ask they've taken back: ours takes its place) */
        stale = (int)(r - c->row);
        yesId = r->id;
        replaces = rowOf(c, replaces) != NULL && replaces != r->id ? replaces : r->replaces;
    }
    for (i = 0; i < c->rows; i++) {
        int k, live = 0;
        for (k = 0; k < FC_LINKS; k++) {
            live |= c->link[k].open && c->link[k].askId == c->row[i].id;
        }
        if (c->row[i].state != FC_ASKED || live) {
            continue;
        }
        asked++;
        if (oldest < 0 || c->row[i].seq < c->row[oldest].seq) {
            oldest = i;
        }
    }
    /* (an older ask to someone of this name stays: it may be another player's, whose yes is still to come) */
    if (stale < 0 && (asked >= FC_ASKED_MAX || c->rows >= FC_MAX)) {
        stale = oldest;
    }
    if (stale < 0 && c->rows >= FC_MAX) {
        return FC_E_FULL;
    }
    memset(&gone, 0, sizeof(gone));
    if (stale >= 0) {
        gone = c->row[stale];
        dropAt(c, stale);
    }
    r = &c->row[c->rows];
    memset(r, 0, sizeof(*r));
    if (!randomBytes(r->mine, FC_HALF)) {
        if (gone.id != 0) {
            c->row[c->rows++] = gone;
        }
        L->yesId = yesId;
        wipe(&gone, sizeof(gone));
        return FC_E_CRYPTO;
    }
    r->id = c->nextId++;
    r->state = FC_ASKED;
    r->asked = L->session;
    r->seq = c->nextSeq++;
    r->replaces = rowOf(c, replaces) != NULL ? replaces : 0;
    snprintf(r->name, sizeof(r->name), "%s", L->name);
    c->rows++;
    c->gen++;
    if (!save(c)) {
        dropAt(c, c->rows - 1);
        if (gone.id != 0) {
            c->row[c->rows++] = gone;
        }
        c->dirty = dirty;
        L->yesId = yesId;
        wipe(&gone, sizeof(gone));
        return FC_E_FILE;
    }
    wipe(&gone, sizeof(gone));
    L->askId = r->id;
    L->needAsk = 1;
    L->askTries = 0;
    return FC_OK;
}

uint32_t portFcWho(const FcCore* c, int link) {
    const FcLink* L = linkOf(c, link);
    return L != NULL ? L->proved : 0;
}

/* (called all the time while they play, for each of them: a write is the exception) */
void portFcPlayed(FcCore* c, int link, const char* name, int64_t unixTime) {
    FcLink* L = linkOf(c, link);
    FcRow* r = rowOf(c, portFcWho(c, link));
    char clean[FC_NAME];
    if (r == NULL || r->state != FC_FRIEND) {
        return;
    }
    portFcCleanName(name, clean, sizeof(clean));
    if (strcmp(r->name, clean) != 0) {
        snprintf(r->name, sizeof(r->name), "%s", clean);
        c->nameLate = 1;
    }
    if (L->played != r->id) { /* (once a meeting: two friends would take the first place from each other for ever) */
        L->played = r->id;
        if (r->seq + 1 != c->nextSeq) {
            r->seq = c->nextSeq++;
            c->dirty = 1;
        }
    }
    if (unixTime < r->last || unixTime - r->last >= PLAYED_S) {
        r->last = unixTime;
        c->dirty = 1;
    }
}

int portFcMayFollow(FcCore* c, int link) {
    FcLink* L = linkOf(c, link);
    if (L == NULL) {
        return 0;
    }
    if (L->pair == 0 || L->followed) {
        return 1;
    }
    if (L->proved != 0 && L->proved == L->pair) {
        L->followed = 1;
        return 1;
    }
    return !linkWorks(L) || L->met || L->age >= PROOF_MS || rowOf(c, L->pair) == NULL ? -1 : 0;
}

void portFcTick(FcCore* c, uint64_t nowMs) {
    const uint64_t passed = nowMs > c->clock && c->clock != 0 ? nowMs - c->clock : 0;
    const uint32_t dt = passed > STEP_MS ? STEP_MS : (uint32_t)passed;
    int i;
    c->clock = nowMs;
    for (i = 0; i < FC_LINKS; i++) {
        FcLink* L = &c->link[i];
        if (!linkWorks(L)) {
            if (L->open && L->age < PROOF_MS) {
                L->age += dt;
            }
            continue;
        }
        L->age += L->age < 0x7FFFFFFFu ? dt : 0;
        L->nonceAge += dt;
        L->askAge += dt;
        L->yesAge += dt;
        if (!L->met && L->sentNonce && L->nonceAge >= NONCE_AGAIN_MS && L->nonceTries < 4) {
            L->sentNonce = 0; /* (nothing, or not all of it, came back) */
            L->nonceTries++;
        }
        if (L->haveTheirs && !L->met) { /* (a line that stands still delays both: nothing was missed yet) */
            L->waited += dt;
            L->met = L->waited >= MET_MS;
        }
        if (L->askId != 0 && L->askTries > 0 && L->askTries < 9 && L->askAge >= 4000u + 3000u * L->askTries) {
            L->needAsk = 1;
        }
        if (L->yesId != 0 && L->yesTries > 0 && L->yesTries < 5 && L->yesAge >= (3000u << (L->yesTries - 1))) {
            L->needYes = 1;
        }
    }
    c->saveAge += c->saveAge < 0x7FFFFFFFu ? dt : 0;
    c->nameAge += c->nameAge < NAME_SAVE_MS ? dt : 0;
    if (c->nameLate && c->nameAge >= NAME_SAVE_MS) {
        c->nameAge = 0;
        c->dirty = 1;
    }
    if (c->opened && c->saveAge >= SAVE_AGAIN_MS) {
        c->saveAge = 0;
        if (c->file == FC_FILE_BLOCKED && c->rows == 0) {
            load(c);
        } else if (c->dirty) {
            save(c);
        }
    }
}

/* ---- the pair's room ---- */

int portFcRoomCode(const FcCore* c, uint32_t id, int alt, char* out) {
    const FcRow* r = portFcGet(c, id);
    const int chars = (int)strlen(CODE_CHARS), top = 256 - 256 % chars;
    uint8_t secret[32], bytes[64];
    int i, n = 0;
    out[0] = '\0';
    if (r == NULL || r->state != FC_FRIEND || !pairSecret(r->mine, r->theirs, secret)) {
        return 0;
    }
    if (hkdf(secret, sizeof(secret), alt ? "room 1" : "room 0", bytes, sizeof(bytes))) {
        for (i = 0; i < (int)sizeof(bytes) && n < FC_CODE; i++) {
            if (bytes[i] < top) { /* (each character as likely as another) */
                out[n++] = CODE_CHARS[bytes[i] % chars];
            }
        }
    }
    out[n] = '\0';
    wipe(secret, sizeof(secret));
    wipe(bytes, sizeof(bytes));
    if (n != FC_CODE) {
        out[0] = '\0';
    }
    return n == FC_CODE;
}

int portFcNeverList(const FcCore* c, const char* code) {
    char plain[FC_CODE + 1], pair[FC_CODE + 1];
    int i, n = 0, alt;
    for (; code != NULL && *code != '\0'; code++) {
        if (*code == '-' || *code == ' ') {
            continue;
        }
        if (n >= FC_CODE) {
            return 0;
        }
        plain[n++] = (char)(*code >= 'a' && *code <= 'z' ? *code - 32 : *code);
    }
    plain[n] = '\0';
    for (i = 0; n == FC_CODE && i < c->rows; i++) {
        for (alt = 0; alt < 2; alt++) {
            if (portFcRoomCode(c, c->row[i].id, alt, pair) && !strcmp(pair, plain)) {
                return 1;
            }
        }
    }
    return 0;
}

/* ---- mute and the door ---- */

void portFcMute(FcCore* c, int link, uint64_t session, int on) {
    FcRow* r = rowOf(c, portFcWho(c, link));
    if (r != NULL && r->muted != (on != 0)) {
        r->muted = on != 0;
        save(c);
    }
    if (on) {
        FcLink* L = linkOf(c, link);
        sessionPut(c->muted, &c->mutedAt, session);
        if (L != NULL) {
            L->question = 0;
        }
    } else {
        sessionDrop(c->muted, session);
    }
}

int portFcMuted(const FcCore* c, int link, uint64_t session) {
    const FcRow* r = portFcGet(c, portFcWho(c, link));
    return (r != NULL && r->muted) || sessionAt(c->muted, session) >= 0;
}

void portFcDoorNew(FcCore* c) {
    c->doorShut = 0;
    memset(c->known, 0, sizeof(c->known));
    memset(c->removed, 0, sizeof(c->removed));
    c->knownAt = c->removedAt = 0;
}

void portFcDoorLetIn(FcCore* c, uint64_t session) {
    if (portFcDoorAdmit(c, session) == FC_DOOR_OPEN) {
        knownPut(c, session);
    }
}

void portFcDoorRemove(FcCore* c, uint64_t session, int shut) {
    sessionDrop(c->known, session);
    sessionPut(c->removed, &c->removedAt, session);
    c->doorShut |= shut != 0;
}

void portFcDoorShut(FcCore* c, int shut) {
    c->doorShut = shut != 0;
}

int portFcDoorAdmit(const FcCore* c, uint64_t session) {
    if (sessionAt(c->removed, session) >= 0) {
        return FC_DOOR_SHUT;
    }
    return c->doorShut && sessionAt(c->known, session) < 0 ? FC_DOOR_SHUT : FC_DOOR_OPEN;
}

/* ---- "Play with Kylie" ---- */

/* on to `state` with `todo`; leaving first when a room is open or being opened, or was and the caller wasn't told yet */
static void go(FcJoin* j, int state, int todo) {
    const int busy = j->state == FC_JOIN_RESUME || j->state == FC_JOIN_GUEST || j->state == FC_JOIN_HOST ||
                     j->state == FC_JOIN_PROOF || j->state == FC_JOIN_IN || j->todo == FC_DO_LEAVE;
    j->state = (uint8_t)state;
    j->age = 0;
    j->silent = 0;
    j->todo = (uint8_t)(busy ? FC_DO_LEAVE : todo);
    j->next = (uint8_t)(busy ? todo : FC_DO_NOTHING);
}

void portFcJoinBegin(FcJoin* j, int haveResume, uint64_t nowMs) {
    memset(j, 0, sizeof(*j));
    j->clock = nowMs;
    go(j, haveResume ? FC_JOIN_RESUME : FC_JOIN_GUEST, haveResume ? FC_DO_RESUME : FC_DO_JOIN);
}

void portFcJoinEvent(FcJoin* j, int ev) {
    const int trying = j->state == FC_JOIN_RESUME || j->state == FC_JOIN_GUEST || j->state == FC_JOIN_HOST;
    if (ev == FC_EV_PRESS_CANCEL) {
        go(j, FC_JOIN_IDLE, FC_DO_NOTHING);
        return;
    }
    if (ev == FC_EV_PRESS_OPEN || ev == FC_EV_PRESS_WAIT) {
        if (j->state == FC_JOIN_NOBODY || (j->state == FC_JOIN_WAIT && ev == FC_EV_PRESS_OPEN)) {
            j->taken = 0;
            go(j, ev == FC_EV_PRESS_OPEN ? FC_JOIN_HOST : FC_JOIN_WAIT,
               ev == FC_EV_PRESS_OPEN ? FC_DO_HOST : FC_DO_NOTHING);
        }
        return;
    }
    if (!trying && j->state != FC_JOIN_PROOF) {
        return; /* (late word of a try that's over) */
    }
    switch (ev) {
        case FC_EV_OPENED:
            if (j->state == FC_JOIN_HOST || j->state == FC_JOIN_RESUME) {
                j->state = FC_JOIN_IN;
            }
            break;
        case FC_EV_LINKED:
            if (j->state != FC_JOIN_HOST) {
                j->state = FC_JOIN_PROOF;
                j->age = 0;
            }
            break;
        case FC_EV_PROVED:
            if (j->state == FC_JOIN_PROOF) {
                j->state = FC_JOIN_IN;
            }
            break;
        case FC_EV_NOT_THEM:
            if (j->state == FC_JOIN_PROOF) {
                go(j, FC_JOIN_STRANGER, FC_DO_NOTHING);
            }
            break;
        case FC_EV_TAKEN:
            /* (they were faster, or hosted it themselves since this game was gone: in as their guest, once) */
            if ((j->state == FC_JOIN_HOST || j->state == FC_JOIN_RESUME) && !j->taken) {
                j->taken = 1;
                go(j, FC_JOIN_GUEST, FC_DO_JOIN);
            } else {
                go(j, FC_JOIN_NOBODY, FC_DO_NOTHING);
            }
            break;
        case FC_EV_KEY_SILENT:
            if (j->state == FC_JOIN_HOST) {
                break; /* (a guest who doesn't answer: the room goes on) */
            }
            if (++j->silent < 2) {
                j->age = 0;
                break;
            }
            /* fall through */
        default:
            if (j->state == FC_JOIN_RESUME) {
                go(j, FC_JOIN_GUEST, FC_DO_JOIN); /* (the old place is gone: as a guest) */
            } else {
                go(j, FC_JOIN_NOBODY, FC_DO_NOTHING);
            }
            break;
    }
}

int portFcJoinTick(FcJoin* j, uint64_t nowMs) {
    const uint64_t passed = nowMs > j->clock ? nowMs - j->clock : 0;
    int todo;
    j->clock = nowMs;
    j->age += passed > STEP_MS ? STEP_MS : (uint32_t)passed;
    if (j->state == FC_JOIN_WAIT && j->age >= FC_WAIT_MS) {
        go(j, FC_JOIN_GUEST, FC_DO_JOIN);
    } else if ((j->state == FC_JOIN_RESUME || j->state == FC_JOIN_GUEST || j->state == FC_JOIN_HOST ||
                j->state == FC_JOIN_PROOF) &&
               j->age >= FC_TRY_MS) {
        portFcJoinEvent(j, FC_EV_FAILED);
    }
    todo = j->todo;
    j->todo = j->next;
    j->next = FC_DO_NOTHING;
    return todo;
}
