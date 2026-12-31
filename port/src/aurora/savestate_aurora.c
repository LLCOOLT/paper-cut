/* Save states (port/include/port/savestate.h): the whole game, as it is at a
 * frame boundary, kept in memory (compressed) and put back on load.
 *
 * What makes up the game:
 * - MEM1 (its heaps), ARAM (MusyX's samples, allocated once at start);
 * - the game's data and bss: its own sections, __ttyd_snapd/__ttyd_snapb
 *   (port_prefix.h), MusyX's and the port's decoders' state with them;
 *   each REL's sections, and which REL is linked;
 * - the save-state heap (port/src/common/snapheap_pc.c): what the decoders
 *   made, which the game's data points into;
 * - the game clock, its random numbers' state; the disc files open (their handles are Aurora's, made
 *   again on load: aurora_dvd_reopen_files).
 * Taken at the end of a frame (VIWaitForRetrace), on the main thread, in the
 * field or a battle, with no card access going on; the game is paused, the
 * audio callback held off and the disc reads and ARAM transfers finished
 * first. A load also drops Aurora's texture caches and the in-between frames'
 * last picture.
 *
 * A save holds the game only for a copy of that memory (its pages that aren't
 * all zero, on several threads: port/hold_pool.h), the sound playing on; the
 * copy is packed afterwards on a thread of its own. Packed on the main thread
 * it held the game 0.3 s on a phone, the sound cut off, at every battle's
 * start and end with a retry on (playtest 2). One copy at a time: a save asked
 * for while the last is packed waits for the next frames; a load doesn't wait,
 * it takes what isn't packed yet from the copy.
 *
 * States hold host addresses (the image, the heaps), so they are good only
 * for the run that made them. */
#include "port/savestate.h"
#include "port/file_in_play.h"
#include "port/ap_native.h"
#include "port/battle_aids.h"
#include "port/file_in_play.h"
#include "port/lua_mods.h"
#include "port/field_windows.h"
#include "port/mode_holds.h"
#include "port/playmodes.h"
#include "port/replay.h"
#include "port/statesync.h"
#include "port/battlex.h"
#include "port/postgame.h"
#include "port/versus.h"
#include "port/dungeon_master.h"
#include "port/directors_cut.h"
#include "port/remake_icons.h"
#include "port/ac_cue.h"
#include "port/toggles.h"
#include "port/practice_states.h"
#include "port/quick_states.h"
#include "port/turn_replay.h"
#include "port/tr.h"
#include "port/hold_pool.h"
#include "port/mem_guard.h"
#include "port/game_wait.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static char sLabels[PORT_SAVE_STATE_SLOTS][32];

const char* portSaveStateLabel(int slot) {
    return slot >= 0 && slot < PORT_SAVE_STATE_SLOTS ? sLabels[slot] : "";
}

void portSaveStateSetLabel(int slot, const char* label) {
    if (slot >= 0 && slot < PORT_SAVE_STATE_SLOTS) {
        snprintf(sLabels[slot], sizeof(sLabels[slot]), "%s", label);
    }
}

#if defined(TTYD_SAVE_STATES)
#include <SDL3/SDL.h>
#include <aurora/dvd.h>
#if defined(__APPLE__)
#include <compression.h>
#endif
#include <dolphin/ar.h>
#include <dolphin/gx.h>
#include <dolphin/gx/GXAurora.h>
#include <dolphin/os.h>
#include <dolphin/vi.h>
#include <stdlib.h>
#include <time.h>
#include "port/platform.h"
#include "port/rel_pc.h"
#include "port/snapheap.h"
#include "driver/seqdrv.h"
#include "manager/cardmgr.h"
#include "manager/dvdmgr.h"
#include "mario/mariost.h"

/* The game's data and bss (port_prefix.h, snapshot_bounds_pc.c) */
#if defined(__APPLE__)
extern char sSnapDataStart __asm("section$start$__DATA$__ttyd_snapd");
extern char sSnapDataEnd __asm("section$end$__DATA$__ttyd_snapd");
extern char sSnapBssStart __asm("section$start$__DATA$__ttyd_snapb");
extern char sSnapBssEnd __asm("section$end$__DATA$__ttyd_snapb");
#elif defined(_WIN32)
extern char portSnapDataStart, portSnapDataEnd, portSnapBssStart, portSnapBssEnd;
#define sSnapDataStart portSnapDataStart
#define sSnapDataEnd portSnapDataEnd
#define sSnapBssStart portSnapBssStart
#define sSnapBssEnd portSnapBssEnd
#else
extern char __start_ttyd_snapd[] __attribute__((visibility("hidden")));
extern char __stop_ttyd_snapd[] __attribute__((visibility("hidden")));
extern char __start_ttyd_snapb[] __attribute__((visibility("hidden")));
extern char __stop_ttyd_snapb[] __attribute__((visibility("hidden")));
#define sSnapDataStart (*__start_ttyd_snapd)
#define sSnapDataEnd (*__stop_ttyd_snapd)
#define sSnapBssStart (*__start_ttyd_snapb)
#define sSnapBssEnd (*__stop_ttyd_snapb)
#endif

const void* portRelCurrent(void);      /* rel_pc.c */
size_t portCompanionBlock(int which, char** start); /* snapshot_bounds_pc.c */
void portRelSetCurrent(const void* rel);
void portInterpInvalidate(void);       /* interp_aurora.c */

#define CHUNK (1u << 20)

typedef PortSnapRegion Region;

/* A chunk of a state (at most CHUNK bytes of one region) */
typedef struct Piece {
    uint32_t raw;    /* its size */
    uint32_t packed; /* data's size; raw: data as it is; 0: no data (all zero, or still in the copy) */
    uint8_t* data;
} Piece;

typedef struct Slot {
    int used;
    PortFilePlay whose; /* the file played */
    Piece* pieces; /* the regions' chunks in order */
    int count;
    PortSnapMeta meta;
    char info[96];
    PortPlayMark mark; /* what it was made in: it goes back only into the same (port/play_mark.h) */
} Slot;

static Slot sSlots[PORT_SAVE_STATE_ALL]; /* the player's, the retry slot, then the practice library's */
static int sQuiet; /* the retry slot's saves: no message on screen */
static int sDone;  /* the last save or load went through (the practice library's are told: practice_states.h) */
static int sRequestSlot = -1;
/* a room's retry point waiting for the window that holds the field to close (its lock would be in it): apart from
 * sRequestSlot, so what the player asks for meanwhile is answered and doesn't take its place */
static int sRetryWaits;
static int sRequestLoad;
static char sStatus[256];
static char sStatusEnglish[256]; /* the same in English (the game's font where it can't show the menu language) */
static Uint64 sStatusTime;

#if defined(__APPLE__)
/* the compressor's work buffer: each thread that packs has its own */
static size_t packWorkSize(void) {
    return compression_encode_scratch_buffer_size(COMPRESSION_LZ4);
}

/* Apple's LZ4: 0 if the chunk does not get smaller */
static size_t packChunk(uint8_t* dst, size_t cap, const uint8_t* src, size_t n, void* work) {
    return compression_encode_buffer(dst, cap, src, n, (uint8_t*)work, COMPRESSION_LZ4);
}

static void unpackChunk(uint8_t* dst, size_t n, const uint8_t* src, size_t packed) {
    compression_decode_buffer(dst, n, src, packed, NULL, COMPRESSION_LZ4);
}
#else
/* Elsewhere, a small LZ77 codec in LZ4's block style (game memory is mostly
 * zero runs and repeats): sequences of a token (literal count in its high
 * nibble, match length - 4 in its low one; 15 continues in bytes of up to
 * 255), the literals, then a 2-byte offset and the match. The last sequence
 * is literals only. Returns 0 if the chunk does not fit in cap. */
#define LZ_HASH_BITS 14

static int lzLength(uint8_t* dst, size_t cap, size_t* op, size_t len) {
    while (len >= 255) {
        if (*op >= cap) {
            return 0;
        }
        dst[(*op)++] = 255;
        len -= 255;
    }
    if (*op >= cap) {
        return 0;
    }
    dst[(*op)++] = (uint8_t)len;
    return 1;
}

/* a sequence: lit literals at src, then (if ml != 0) a match of ml at offset */
static int lzSequence(uint8_t* dst, size_t cap, size_t* op, const uint8_t* lits, size_t lit, size_t ml, size_t offset) {
    const size_t mcode = ml != 0 ? ml - 4 : 0;
    if (*op >= cap) {
        return 0;
    }
    dst[(*op)++] = (uint8_t)((lit < 15 ? lit : 15) << 4 | (mcode < 15 ? mcode : 15));
    if (lit >= 15 && !lzLength(dst, cap, op, lit - 15)) {
        return 0;
    }
    if (*op + lit > cap) {
        return 0;
    }
    memcpy(dst + *op, lits, lit);
    *op += lit;
    if (ml == 0) {
        return 1;
    }
    if (*op + 2 > cap) {
        return 0;
    }
    dst[(*op)++] = (uint8_t)offset;
    dst[(*op)++] = (uint8_t)(offset >> 8);
    return mcode < 15 || lzLength(dst, cap, op, mcode - 15);
}

/* the compressor's work buffer (its table): each thread that packs has its own */
static size_t packWorkSize(void) {
    return sizeof(uint32_t) << LZ_HASH_BITS;
}

static size_t packChunk(uint8_t* dst, size_t cap, const uint8_t* src, size_t n, void* work) {
    uint32_t* const table = (uint32_t*)work;
    size_t ip = 0, anchor = 0, op = 0;
    memset(table, 0xFF, packWorkSize());
    while (ip + 8 <= n) {
        uint32_t seq, h, ref;
        memcpy(&seq, src + ip, 4);
        h = (seq * 2654435761u) >> (32 - LZ_HASH_BITS);
        ref = table[h];
        table[h] = (uint32_t)ip;
        if (ref != 0xFFFFFFFFu && ip - ref <= 0xFFFF && memcmp(src + ref, src + ip, 4) == 0) {
            size_t ml = 4;
            while (ip + ml < n && src[ref + ml] == src[ip + ml]) {
                ml++;
            }
            if (!lzSequence(dst, cap, &op, src + anchor, ip - anchor, ml, ip - ref)) {
                return 0;
            }
            ip += ml;
            anchor = ip;
        } else {
            ip++;
        }
    }
    if (!lzSequence(dst, cap, &op, src + anchor, n - anchor, 0, 0)) {
        return 0;
    }
    return op;
}

static void unpackChunk(uint8_t* dst, size_t n, const uint8_t* src, size_t packed) {
    size_t ip = 0, op = 0;
    while (ip < packed) {
        const uint8_t t = src[ip++];
        size_t lit = t >> 4, ml = (size_t)(t & 15) + 4, offset;
        uint8_t b;
        if (lit == 15) {
            do {
                b = src[ip++];
                lit += b;
            } while (b == 255 && ip < packed);
        }
        if (op + lit > n || ip + lit > packed) {
            return; /* corrupt: stop */
        }
        memcpy(dst + op, src + ip, lit);
        op += lit;
        ip += lit;
        if (ip >= packed) {
            break; /* the last sequence */
        }
        offset = (size_t)src[ip] | (size_t)src[ip + 1] << 8;
        ip += 2;
        if ((t & 15) == 15) {
            do {
                b = src[ip++];
                ml += b;
            } while (b == 255 && ip < packed);
        }
        if (offset == 0 || offset > op || op + ml > n) {
            return;
        }
        for (; ml != 0; ml--, op++) { /* may overlap: byte by byte */
            dst[op] = dst[op - offset];
        }
    }
}
#endif

/* english: a format, the log's in English, the one shown in the menu language (port/tr.h) */
/* the notice the player sees leaves out the size and time ("Saved state 1 (19 MiB, 141 ms)": the log keeps
 * them): a closing "(... ms)" dropped, in any language (the Japanese one's full-width brackets too) */
static void dropTechnical(char* text) {
    size_t n = strlen(text);
    char* open = NULL;
    char* p;
    if (n >= 3 && strcmp(text + n - 3, "ms)") == 0) {
        open = strrchr(text, '(');
    } else if (n >= 5 && strcmp(text + n - 5, "ms\xEF\xBC\x89") == 0) { /* "ms" and a full-width ")" */
        for (p = text; (p = strstr(p, "\xEF\xBC\x88")) != NULL; p++) { /* the last full-width "(" */
            open = p;
        }
    }
    if (open != NULL && open > text) {
        while (open > text && open[-1] == ' ') {
            open--;
        }
        *open = '\0';
    }
}

static void status(const char* english, ...) {
    char text[256];
    va_list args, again;
    va_start(args, english);
    va_copy(again, args);
    vsnprintf(text, sizeof(text), english, args);
    va_end(args);
    fprintf(stdout, "[savestate] %s\n", text);
    if (!sQuiet) {
        vsnprintf(sStatus, sizeof(sStatus), portTr(english), again);
        snprintf(sStatusEnglish, sizeof(sStatusEnglish), "%s", text);
        dropTechnical(sStatus);
        dropTechnical(sStatusEnglish);
        sStatusTime = SDL_GetTicks();
    }
    va_end(again);
}

/* the regions in a fixed order; heapSize: the save-state heap's used part
 * to take (save: now; load: as saved) */
static int regions(Region* out, int max, size_t heapSize) {
    int n = 0, i;
    void* heap;
    size_t heapNow;
    out[n++] = (Region){&sSnapDataStart, (size_t)(&sSnapDataEnd - &sSnapDataStart)};
    out[n++] = (Region){&sSnapBssStart, (size_t)(&sSnapBssEnd - &sSnapBssStart)};
#if !defined(_WIN32)
    /* the second screen's menu's blocks, sections of their own here (on
     * Windows inside the ones above): port/companion_section.h */
    for (i = 0; i < 4; i++) {
        char* lo;
        const size_t size = portCompanionBlock(i, &lo);
        if (size > 0) {
            out[n++] = (Region){lo, size};
        }
    }
#endif
    for (i = 0; i < portRelStaticCount && n + 2 <= max - 3; i++) {
        const PortRelStatic* r = &portRelStaticTable[i];
        out[n++] = (Region){r->dataStart, (size_t)(r->dataEnd - r->dataStart)};
        out[n++] = (Region){r->bssStart, (size_t)(r->bssEnd - r->bssStart)};
    }
    out[n++] = (Region){(void*)OSBaseAddress, OSGetPhysicalMemSize()};
    out[n++] = (Region){ARGetStorageAddress(), ARGetSize()};
    portSnapHeapExtent(&heap, &heapNow);
    out[n++] = (Region){heap, heapSize};
    return n;
}

/* p is in one of those regions (port/include/port/snapheap.h). The launcher's stage decodes a model before there is a
 * game: none of it is the game's then */
int portSnapOwns(const void* p) {
    const char* const at = (const char*)p;
    void* heap;
    size_t heapNow;
    int i;
#define IN(lo, size) (at >= (const char*)(lo) && at < (const char*)(lo) + (size))
    if (p == NULL || OSBaseAddress == 0) {
        return 0;
    }
    if (IN((void*)OSBaseAddress, OSGetPhysicalMemSize())) {
        return 1;
    }
    portSnapHeapExtent(&heap, &heapNow);
    if (IN(heap, heapNow) || IN(&sSnapDataStart, &sSnapDataEnd - &sSnapDataStart) ||
        IN(&sSnapBssStart, &sSnapBssEnd - &sSnapBssStart)) {
        return 1;
    }
#if !defined(_WIN32)
    for (i = 0; i < 4; i++) {
        char* lo;
        const size_t size = portCompanionBlock(i, &lo);
        if (size > 0 && IN(lo, size)) {
            return 1;
        }
    }
#endif
    for (i = 0; i < portRelStaticCount; i++) {
        const PortRelStatic* r = &portRelStaticTable[i];
        if (IN(r->dataStart, r->dataEnd - r->dataStart) || IN(r->bssStart, r->bssEnd - r->bssStart)) {
            return 1;
        }
    }
    return ARGetStorageAddress() != NULL && IN(ARGetStorageAddress(), ARGetSize());
#undef IN
}

extern DVDEntry* dvdq; /* dvdmgr.c: its queue */

int portSnapDiscBusy(void) {
    int i;
    if (dvdq == NULL) {
        return 0;
    }
    for (i = 0; i < DVDEntryCount; i++) {
        if ((dvdq[i].status & DVDMGR_INUSE) && (dvdq[i].status & DVDMGR_READING) &&
            !(dvdq[i].status & DVDMGR_UNK_ERROR2)) {
            return 1;
        }
    }
    return 0;
}

int portSnapRegions(PortSnapRegion* out, int max, size_t heapSize) {
    return regions(out, max, heapSize);
}

size_t portSnapPack(uint8_t* dst, size_t cap, const uint8_t* src, size_t n) {
    static void* sWork; /* (the main thread's: rewind, a turn replay kept) */
    if (sWork == NULL && (sWork = malloc(packWorkSize())) == NULL) {
        return 0; /* (stored as it is) */
    }
    return packChunk(dst, cap, src, n, sWork);
}

void portSnapUnpack(uint8_t* dst, size_t n, const uint8_t* src, size_t packed) {
    unpackChunk(dst, n, src, packed);
}

int portSnapMetaTake(PortSnapMeta* m) {
    void* heap;
    portSnapHeapExtent(&heap, &m->heapTop);
    m->gameTime = (OSTime)portGameClockPeek(); /* (not moving it: a snapshot is this game's alone) */
    m->fastClock = portFastClockGet();
    m->rand = portRandState();
    m->rel = portRelCurrent();
    m->fileCount = aurora_dvd_open_files(m->files, PORT_SNAP_MAX_FILES);
    m->lua = portLuaSnapTake(); /* the Lua mods' ttyd.keep (put back by the callers: load, rewind's sync) */
    m->retrace = VIGetRetraceCount();
    m->audioDue = salPcPumpDue();
    portMemberSceneHoldGet(&m->sceneHold);
    return m->fileCount <= PORT_SNAP_MAX_FILES;
}

void portSnapMetaPut(const PortSnapMeta* m) {
    portSnapHeapRestored();
    portClockSetGame(m->gameTime);
    portFastClockSet(m->fastClock);
    portRandSetState(m->rand);
    /* the console's retrace count too: the game takes gp->retraceCount from it each frame (mariost.c),
     * and plays by it (blinks, a Special move's stars, the stage's effects) */
    portVISetRetraceCount(m->retrace);
    salPcSetPumpDue(m->audioDue); /* MusyX steps on the same frames as the first time */
    portRelSetCurrent(m->rel);
    aurora_dvd_reopen_files(m->files, m->fileCount);
    AuroraFlushTextureCaches();
    portInterpInvalidate();
    /* what lives outside the state but follows the game's: put back to match it */
    portDmStateLoaded();         /* the dungeon master's turn (its held call, options) */
    portDirectorsCutStateLoaded(); /* the item table as the setting says */
    portRemakeIconPicksStateLoaded(); /* and its icons as the remake's set is */
    portApNativeStateLoaded();   /* a seed's costs and items, its session over */
    portAcCueStateLoaded();      /* the battle units the cue follows */
    portPageTurnStateLoaded();   /* a page turned leaving a room */
    portMemberSceneHoldSet(&m->sceneHold); /* a partner's joining scene: who stands in the place */
}

/* what a slot is for (port/play_mark.h) */
static int kindOf(int slot) {
    return slot == PORT_SAVE_STATE_RETRY   ? PORT_STATE_RETRY
           : slot >= PORT_SAVE_STATE_COURSE ? PORT_STATE_OWN
                                            : PORT_STATE_PLAYER;
}

/* overLoad: a load the Game Over screen allows too */
static int allowed(const char** why, int overLoad, int kind) {
    const s32 seq = (s32)seqGetSeq();
    if (!portThreadIsMain()) {
        *why = "not on the main thread";
        return 0;
    }
    if (seq != SEQ_GAME && seq != SEQ_BATTLE && !(overLoad && seq == SEQ_GAME_OVER)) {
        *why = "only in the field or a battle";
        return 0;
    }
    if (cardIsExec()) {
        *why = "not while the memory card is in use";
        return 0;
    }
    if (portStateSyncOn() || portStateSyncHostWorld()) {
        /* (a request made just before the session began, or rewind's: see portSaveStateRequest) */
        *why = "not while playing online or in the host's adventure";
        return 0;
    }
    /* what runs now (a mode, a trial, a level) and keeps its own notes outside the save-state sections: a state taken
     * or loaded meanwhile would leave them behind (port/include/port/mode_holds.h has the one table). Rewind alike. */
    if (!portModeHoldsMay(kind, why)) {
        return 0;
    }
    return 1;
}

/* No other thread touches the game: paused, audio held, disc reads and
 * ARAM transfers (and their callbacks, which may queue more) finished.
 * Without pause (rewind's states, taken often): the clock and the audio
 * device run on, only the audio callback held off while the memory is read. */
static void drainIo(void) {
    int i;
    for (i = 0; i < 1000; i++) {
        aurora_dvd_wait_idle();
        portARQPoll();
        if (portARQPendingCount() == 0) {
            aurora_dvd_wait_idle();
            break;
        }
        SDL_Delay(1);
    }
}

/* (the disc and ARAM drained first without the audio lock, so the device thread isn't blocked through a
 * pending read; then again under it, normally at once, for what the audio callback queued meanwhile) */
void portSnapQuiesce(int pause) {
    if (pause) {
        portPause();
    }
    drainIo();
    salPcLock();
    drainIo();
    if (pause) {
        GXDrawDone(); /* the GPU done reading what a load writes over */
    }
}

void portSnapResume(int pause) {
    salPcUnlock();
    if (pause) {
        portResume();
    }
}

/* Any state put back in an Archipelago session (port/include/port/ap_native.h portApSessionOn): the server keeps the
 * checks sent and the items received since, so the game going back would give items twice or lose them. Every load
 * and rewind asks here, whatever asked for it (quick states, a retry, the practice library, a time trial) */
static int apRefused(const char** why) {
    if (portApSessionOn()) {
        *why = "not in an Archipelago game: items sent and received can't go back";
        return 1;
    }
    return 0;
}

/* A state of the player's made while a window of the port's holds the field (port/include/port/field_windows.h): it would
 * bring the lock back without the window. Only as one is made, and not a mode's own: a load under a window is harmless,
 * and a trial starts from a free field (its own test) */
static int windowRefused(int kind, const char** why) {
    if (kind == PORT_STATE_PLAYER && portFieldWindowHolds()) {
        *why = "not while a window is open";
        return 1;
    }
    return 0;
}

int portSnapAllowed(int restore, int kind, const char** why) {
    if (restore ? apRefused(why) : windowRefused(kind, why)) {
        return 0;
    }
    return allowed(why, restore, kind);
}

int portSaveStateFits(int slot, const char** why) {
    PortPlayMark now;
    const char* no = NULL;
    if (slot < 0 || slot >= PORT_SAVE_STATE_ALL || !sSlots[slot].used) {
        no = "That slot is empty";
    } else if (portModeHoldsMay(kindOf(slot), &no)) {
        now = portModeMark();
        switch (portPlayMarkFits(&sSlots[slot].mark, &now)) {
        case PORT_MARK_FITS:
            break;
        case PORT_MARK_FILE:
            no = "That state is from another file.";
            break;
        default:
            no = "That state doesn't fit the game any more.";
            break;
        }
    }
    if (why != NULL) {
        *why = no;
    }
    return no == NULL;
}

/* --- The copy, and its packing --- */

#define COPY_PAGE 4096u
#define PIECE_PAGES (CHUNK / COPY_PAGE)
#define PIECES_MAX 1024 /* (a gigabyte: the state is some 150 MB) */

/* The one copy under way: the pages that aren't all zero, one after another in bytes, each piece's from its place on */
static struct {
    uint8_t* bytes; /* kept from one copy to the next (some 35 MB; not on a device short of memory): new memory
                       costs the game's thread a fault a page */
    size_t cap;
    Slot* slot; /* whose pieces it holds; NULL: none being packed */
    int done;   /* pieces below it are packed (the packing thread's) */
    int at;     /* the slot's number, for the log */
    size_t size;
    size_t start[PIECES_MAX];
    uint64_t mask[PIECES_MAX][PIECE_PAGES / 64]; /* the pages in it */
    const uint8_t* from[PIECES_MAX]; /* the game's memory (only while it is held) */
} sCopy;
static SDL_Mutex* sPackLock; /* the slot's pieces and sCopy, while one is packed */
static SDL_Condition* sPackWork;
static int sPackThread; /* 1 there, -1 can't be made: packed on this thread */

static int zeroPage(const uint8_t* p, size_t n) {
    size_t i = 0;
    for (; i + 64 <= n; i += 64) {
        uint64_t w[8];
        memcpy(w, p + i, sizeof(w));
        if ((w[0] | w[1] | w[2] | w[3] | w[4] | w[5] | w[6] | w[7]) != 0) {
            return 0;
        }
    }
    for (; i < n; i++) {
        if (p[i] != 0) {
            return 0;
        }
    }
    return 1;
}

static size_t pieceLen(const Piece* p, uint32_t page) {
    const size_t off = (size_t)page * COPY_PAGE;
    return p->raw - off < COPY_PAGE ? p->raw - off : COPY_PAGE;
}

/* (portHoldEach) which of a piece's pages have anything in them */
static void copyLook(void* user, int k) {
    const Piece* p = (const Piece*)user + k;
    uint32_t i;
    memset(sCopy.mask[k], 0, sizeof(sCopy.mask[k]));
    for (i = 0; i * COPY_PAGE < p->raw; i++) {
        if (!zeroPage(sCopy.from[k] + i * COPY_PAGE, pieceLen(p, i))) {
            sCopy.mask[k][i / 64] |= (uint64_t)1 << (i % 64);
        }
    }
}

/* (portHoldEach) and those copied */
static void copyTake(void* user, int k) {
    const Piece* p = (const Piece*)user + k;
    uint8_t* out = sCopy.bytes + sCopy.start[k];
    uint32_t i;
    for (i = 0; i * COPY_PAGE < p->raw; i++) {
        if (sCopy.mask[k][i / 64] >> (i % 64) & 1) {
            memcpy(out, sCopy.from[k] + i * COPY_PAGE, pieceLen(p, i));
            out += COPY_PAGE;
        }
    }
}

/* a piece put together again from the copy */
static void copyOut(const Piece* p, int k, uint8_t* dst) {
    const uint8_t* in = sCopy.bytes + sCopy.start[k];
    uint32_t i;
    for (i = 0; i * COPY_PAGE < p->raw; i++) {
        if (sCopy.mask[k][i / 64] >> (i % 64) & 1) {
            memcpy(dst + i * COPY_PAGE, in, pieceLen(p, i));
            in += COPY_PAGE;
        } else {
            memset(dst + i * COPY_PAGE, 0, pieceLen(p, i));
        }
    }
}

static int copyEmpty(int k) {
    uint32_t i;
    for (i = 0; i < PIECE_PAGES / 64; i++) {
        if (sCopy.mask[k][i] != 0) {
            return 0;
        }
    }
    return 1;
}

/* The copy packed, a piece at a time; the lock is held but for the packing itself, so a load comes in between two.
 * (On the packing thread; with none, on the main one.) */
static void packAll(int threaded) {
    static uint8_t *raw, *out; /* (one packs at a time) */
    static void* work;
    const Uint64 t0 = SDL_GetTicks();
    Slot* const s = sCopy.slot;
    size_t total = 0;
    if (raw == NULL) {
        raw = (uint8_t*)malloc(CHUNK);
    }
    if (out == NULL) {
        out = (uint8_t*)malloc(CHUNK);
    }
    if (work == NULL) {
        work = malloc(packWorkSize());
    }
    for (; sCopy.done < s->count; sCopy.done++) {
        Piece* const p = &s->pieces[sCopy.done];
        const int k = sCopy.done;
        const uint8_t* from;
        uint8_t* data;
        size_t n;
        if (copyEmpty(k)) {
            continue; /* (all zero: no data) */
        }
        while (raw == NULL || out == NULL || work == NULL || (data = (uint8_t*)malloc(p->raw)) == NULL) {
            /* no memory left to pack in: the copy stays as the state, good to load, until there is */
            SDL_UnlockMutex(sPackLock);
            SDL_Delay(500);
            SDL_LockMutex(sPackLock);
            raw = raw != NULL ? raw : (uint8_t*)malloc(CHUNK);
            out = out != NULL ? out : (uint8_t*)malloc(CHUNK);
            work = work != NULL ? work : malloc(packWorkSize());
        }
        SDL_UnlockMutex(sPackLock);
        copyOut(p, k, raw); /* (the copy is only read now, by a load too) */
        n = packChunk(out, p->raw, raw, p->raw, work);
        from = n == 0 || n >= p->raw ? raw : out;
        n = from == raw ? p->raw : n;
        memcpy(data, from, n);
        {
            uint8_t* shrunk = (uint8_t*)realloc(data, n); /* the unused tail back */
            data = shrunk != NULL ? shrunk : data;
        }
        SDL_LockMutex(sPackLock);
        p->data = data;
        p->packed = (uint32_t)n;
        total += n;
    }
    if (portMemGuardLow()) {
        free(sCopy.bytes);
        sCopy.bytes = NULL;
        sCopy.cap = 0;
    }
    sCopy.slot = NULL;
    printf("[savestate] state %d packed %s: %zu MiB of %zu, %llu ms\n", sCopy.at + 1,
           threaded ? "off the game's thread" : "on the game's thread", total >> 20, sCopy.size >> 20,
           (unsigned long long)(SDL_GetTicks() - t0));
    fflush(stdout);
}

static int packThread(void* arg) {
    (void)arg;
    SDL_SetCurrentThreadPriority(SDL_THREAD_PRIORITY_LOW); /* (a battle's loads come first) */
    SDL_LockMutex(sPackLock);
    for (;;) {
        while (sCopy.slot == NULL) {
            SDL_WaitCondition(sPackWork, sPackLock);
        }
        packAll(1);
    }
    return 0;
}

static void packInit(void) {
    SDL_Thread* t;
    if (sPackLock != NULL) {
        return;
    }
    sPackLock = SDL_CreateMutex(); /* (NULL: SDL's lock calls do nothing) */
    sPackWork = SDL_CreateCondition();
    t = sPackLock != NULL && sPackWork != NULL ? SDL_CreateThread(packThread, "save state packing", NULL) : NULL;
    if (t != NULL) {
        SDL_DetachThread(t);
    }
    sPackThread = t != NULL ? 1 : -1;
}

/* a copy is still being packed */
static int packBusy(void) {
    int busy;
    if (sPackLock == NULL) {
        return 0;
    }
    SDL_LockMutex(sPackLock);
    busy = sCopy.slot != NULL;
    SDL_UnlockMutex(sPackLock);
    return busy;
}

/* the packing kept from changing the pieces while a load reads them */
static void packHold(int on) {
    if (sPackLock == NULL) {
        return;
    }
    if (on) {
        SDL_LockMutex(sPackLock);
    } else {
        SDL_UnlockMutex(sPackLock);
    }
}

/* a piece of a state into dst (packHold on) */
static void pieceOut(const Slot* s, int k, uint8_t* dst) {
    const Piece* p = &s->pieces[k];
    if (p->data != NULL && p->packed < p->raw) {
        unpackChunk(dst, p->raw, p->data, p->packed);
    } else if (p->data != NULL) {
        memcpy(dst, p->data, p->raw);
    } else if (sCopy.slot == s) {
        copyOut(p, k, dst);
    } else {
        memset(dst, 0, p->raw);
    }
}

static void piecesFree(Slot* s) {
    int k;
    for (k = 0; k < s->count; k++) {
        free(s->pieces[k].data);
    }
    free(s->pieces);
    s->pieces = NULL;
    s->count = 0;
}

static Uint64 sCheckNs; /* the last save's check took this long: no part of what a player waits */

/* $TTYD_STATE_CHECK=1 (tests): the copy, whole, against the game's memory before it is let go: a thread that wrote
 * into it meanwhile shows here */
static void copyCheck(const Piece* pieces, int count) {
    const char* e = getenv("TTYD_STATE_CHECK");
    uint8_t* buf;
    int k, bad = 0;
    if (e == NULL || e[0] != '1' || (buf = (uint8_t*)malloc(CHUNK)) == NULL) {
        return;
    }
    for (k = 0; k < count; k++) {
        copyOut(&pieces[k], k, buf);
        bad += memcmp(buf, sCopy.from[k], pieces[k].raw) != 0;
    }
    free(buf);
    printf("[savestate] the copy is of one moment: %s (%d of %d pieces differ)\n", bad == 0 ? "yes" : "NO", bad, count);
}

/* the game held (portSnapQuiesce): its memory copied, the packing left to its thread. No packing under way (the
 * caller's look: packBusy) */
static void save(Slot* s) {
    Region r[512];
    void* heap;
    size_t heapSize, raw = 0, copied = 0;
    int n, i, k, count = 0;
    Piece* pieces;
    const Uint64 t0 = SDL_GetTicks();
    const Uint64 ns0 = SDL_GetTicksNS();
    Uint64 ns1;
    sDone = 0;
    packInit();
    portSnapHeapExtent(&heap, &heapSize);
    n = regions(r, 512, heapSize);
    for (i = 0; i < n; i++) {
        raw += r[i].size;
        count += (int)((r[i].size + CHUNK - 1) / CHUNK);
    }
    pieces = count <= PIECES_MAX ? (Piece*)calloc((size_t)count, sizeof(Piece)) : NULL;
    if (pieces == NULL) {
        status("Not enough memory for a save state");
        return;
    }
    for (i = 0, k = 0; i < n; i++) {
        size_t off;
        for (off = 0; off < r[i].size; off += CHUNK, k++) {
            pieces[k].raw = (uint32_t)(r[i].size - off < CHUNK ? r[i].size - off : CHUNK);
            sCopy.from[k] = (const uint8_t*)r[i].addr + off;
        }
    }
    portHoldEach(copyLook, pieces, count);
    for (k = 0; k < count; k++) {
        uint32_t w;
        sCopy.start[k] = copied;
        for (w = 0; w < PIECE_PAGES / 64; w++) {
            uint64_t m = sCopy.mask[k][w];
            for (; m != 0; m &= m - 1) {
                copied += COPY_PAGE;
            }
        }
    }
    ns1 = SDL_GetTicksNS();
    if (copied > sCopy.cap || sCopy.bytes == NULL) {
        const size_t cap = copied + (4u << 20); /* (a little over: the next room's is much the same) */
        free(sCopy.bytes);
        sCopy.bytes = (uint8_t*)malloc(cap);
        sCopy.cap = sCopy.bytes != NULL ? cap : 0;
    }
    if (sCopy.bytes == NULL) {
        free(pieces);
        status("Not enough memory for a save state"); /* (the slot's last one stays) */
        return;
    }
    portHoldEach(copyTake, pieces, count);
    printf("[savestate] state %d: %zu MiB copied of %zu, %.1f ms (looked at in %.1f), %d threads\n", (int)(s - sSlots) + 1,
           copied >> 20, raw >> 20, (double)(SDL_GetTicksNS() - ns0) / 1e6, (double)(ns1 - ns0) / 1e6,
           portHoldThreads());
    ns1 = SDL_GetTicksNS();
    copyCheck(pieces, count);
    sCheckNs = SDL_GetTicksNS() - ns1;
    piecesFree(s);
    s->pieces = pieces;
    s->count = count;
    SDL_LockMutex(sPackLock);
    sCopy.size = raw;
    sCopy.at = (int)(s - sSlots);
    sCopy.done = 0;
    sCopy.slot = s;
    if (sPackThread > 0) {
        SDL_SignalCondition(sPackWork);
    } else {
        packAll(0);
    }
    SDL_UnlockMutex(sPackLock);
    if (!portSnapMetaTake(&s->meta)) {
        s->used = 0;
        status("Too many open files for a save state");
        return;
    }
    portLuaSnapPin((int)(s - sSlots), s->meta.lua); /* kept while the slot holds it */
    {
        time_t now = time(NULL);
        struct tm tm;
        char when[16];
#if defined(_WIN32)
        localtime_s(&tm, &now);
#else
        localtime_r(&now, &tm);
#endif
        strftime(when, sizeof(when), "%H:%M:%S", &tm);
        snprintf(s->info, sizeof(s->info), "%s  %s%.16s", when, seqGetSeq() == SEQ_BATTLE ? "battle, " : "",
                 gp != NULL ? gp->currentMapName : "?");
    }
    s->mark = portModeMark();
    printf("[savestate] state %d made in: file %u, holder %d, run %u\n", (int)(s - sSlots) + 1, s->mark.file,
           s->mark.holder, s->mark.run);
    s->used = 1;
    portFilePlayTake(&s->whose);
    sDone = 1;
    if (s - sSlots >= PORT_SAVE_STATE_LIBRARY) {
        status("Practice state saved (%zu MiB, %llu ms)", copied >> 20, (unsigned long long)(SDL_GetTicks() - t0));
    } else {
        status("Saved state %d (%zu MiB, %llu ms)", (int)(s - sSlots) + 1, copied >> 20,
               (unsigned long long)(SDL_GetTicks() - t0));
    }
}

static void load(Slot* s) {
    Region r[512];
    int n, i;
    int k = 0;
    PortFilePlay now;
    const Uint64 t0 = SDL_GetTicks();
    sDone = 0;
    if (!portSnapHeapCommit(s->meta.heapTop)) { /* before anything is written back */
        status("Not enough memory to load the state");
        return;
    }
    portFilePlayTake(&now);
    n = regions(r, 512, s->meta.heapTop);
    packHold(1); /* (one still being packed: what isn't yet comes from the copy) */
    for (i = 0; i < n; i++) {
        size_t off;
        for (off = 0; off < r[i].size && k < s->count; k++) {
            pieceOut(s, k, (uint8_t*)r[i].addr + off);
            off += s->pieces[k].raw;
        }
    }
    packHold(0);
    portSnapMetaPut(&s->meta);
    portLuaSnapPut(s->meta.lua, PORT_LUA_STATE_SLOT);
    sDone = 1;
    portFilePlayPut(&s->whose, &now); /* (which file is played lives outside the state) */
    if (s - sSlots == PORT_SAVE_STATE_RETRY) {
        /* the retry slot's load says nothing of its own: its caller's notice (a battle starting over, a Game Over
           retry, Bowser's stage again) stays, with no slot number (its time in the log only) */
        fprintf(stdout, "[savestate] retry state loaded (%llu ms)\n", (unsigned long long)(SDL_GetTicks() - t0));
    } else if (s - sSlots >= PORT_SAVE_STATE_LIBRARY) {
        status("Practice state loaded (%llu ms)", (unsigned long long)(SDL_GetTicks() - t0));
    } else {
        status("Loaded state %d (%llu ms)", (int)(s - sSlots) + 1, (unsigned long long)(SDL_GetTicks() - t0));
    }
    portFilePlayNumberKeep(s->mark.file);
}

void portSaveStateRequest(int slot, int load) {
    if (slot < 0 || slot >= PORT_SAVE_STATE_ALL) {
        return;
    }
    if (portStateSyncSharedBattle() || portReplayActive()) {
        /* a shared battle online, replays: one game alone can't jump (port/include/port/statesync.h); the
           player's own keys and buttons are told why (the retry slot's own saves at each room stay quiet) */
        if (slot != PORT_SAVE_STATE_RETRY || load) {
            status(portReplayActive() ? "Save states: not in a replay." : "Save states: not in a shared battle.");
        }
        return;
    }
    if (portTurnReplayPlaying()) {
        /* a turn's instant replay: the game it returns to is kept apart, and put back at its end */
        if (slot != PORT_SAVE_STATE_RETRY || load) {
            status("Save states: not while a turn replay plays.");
        }
        return;
    }
    if (portStateSyncOn() || portStateSyncHostWorld()) {
        /* online, or a co-op guest's game still holding the host's world after the session: a state taken
           in it, loaded later, would put the host's adventure back under the player's own file (0.4.1's rule) */
        status(portStateSyncOn() ? "Save states: not while playing online" : "Save states: not in the host's adventure");
        return;
    }
    if (load && portHardcoreActive()) {
        status("Not on a hardcore file"); /* one life (port/include/port/playmodes.h) */
        return;
    }
    if (load && !sSlots[slot].used) {
        status("That slot is empty");
        return;
    }
    sRequestSlot = slot;
    sRequestLoad = load;
    if (slot == PORT_SAVE_STATE_RETRY || load) {
        sRetryWaits = 0; /* (a newer point, or another place altogether) */
    }
}

/* a retry point that waited: taken as soon as the field is free, in the room it was asked in */
static void retryWaits(void) {
    if (portModeHeld() || portStateSyncOn() || portStateSyncHostWorld() ||
        (seqGetSeq() != SEQ_GAME && seqGetSeq() != SEQ_BATTLE)) {
        sRetryWaits = 0; /* (a mode's, another player's or no room: portRetryPoint makes none there, and the next room its own) */
    } else if (sRequestSlot < 0 && seqGetSeq() == SEQ_GAME && !portFieldWindowHolds()) {
        portSaveStateRequest(PORT_SAVE_STATE_RETRY, 0);
    }
}

void portSaveStateFrame(void) {
    const char* why = "";
    int slot;
    portPracticeStatesFrame(); /* the practice library's saves and loads asked for (they ask here) */
    portQuickStatesFrame();    /* the Start menu's quick states, once it has closed (port/include/port/quick_states.h) */
    portTurnReplayFrame();     /* a stylish turn's instant replay: its start kept, its end, its playback */
    {
        /* $TTYD_STATE_TEST=<save frame>:<load frame> (tests): slot 1 saved,
         * then loaded, at those retrace counts */
        static int sTestSave = -2, sTestLoad = -1;
        u32 frame = VIGetRetraceCount();
        if (sTestSave == -2) {
            const char* v = getenv("TTYD_STATE_TEST");
            sTestSave = -1;
            if (v != NULL) {
                sscanf(v, "%d:%d", &sTestSave, &sTestLoad);
            }
        }
        if ((int)frame == sTestSave) {
            sTestSave = -1; /* (once each: a load takes the count back) */
            portSaveStateRequest(0, 0);
        } else if ((int)frame == sTestLoad) {
            sTestLoad = -1;
            portSaveStateRequest(0, 1);
        }
    }
    if (sRetryWaits) {
        retryWaits();
    }
    slot = sRequestSlot;
    if (slot < 0) {
        return;
    }
    {
        /* the game's disc thread mid-read (a room's files coming in): its
         * place in the read isn't in memory, so wait for it, up to 5 s */
        static int sWaited;
        if (portSnapDiscBusy() && sWaited++ < 300) {
            return;
        }
        sWaited = 0;
    }
    if (!sRequestLoad && packBusy()) {
        return; /* the last save's copy still being packed (some tenths of a second at most): never two at once */
    }
    sRequestSlot = -1;
    if (!sRequestLoad && slot == PORT_SAVE_STATE_RETRY && seqGetSeq() == SEQ_GAME && portFieldWindowHolds()) {
        sRetryWaits = 1;
        sDone = 0;
        return;
    }
    /* (the time trials' own slots are quiet too: their start and Try again say nothing over the course) */
    sQuiet = (slot == PORT_SAVE_STATE_RETRY && !sRequestLoad) || slot >= PORT_SAVE_STATE_COURSE;
    sDone = 0;
    if ((sRequestLoad ? apRefused(&why) : windowRefused(kindOf(slot), &why)) ||
        !allowed(&why, sRequestLoad && (slot == PORT_SAVE_STATE_RETRY || slot == PORT_SAVE_STATE_COURSE_BEFORE),
                 kindOf(slot)) ||
        (sRequestLoad && !portSaveStateFits(slot, &why))) {
        if (why[0] >= 'A' && why[0] <= 'Z') {
            status(why); /* (a sentence of its own) */
        } else {
            status("Save states: %s", portTr(why));
        }
        sQuiet = 0;
        if (slot >= PORT_SAVE_STATE_LIBRARY && slot < PORT_SAVE_STATE_COURSE) {
            portPracticeStateDone(slot - PORT_SAVE_STATE_LIBRARY, sRequestLoad, 0);
        }
        portQuickStateDone(slot, sRequestLoad, 0);
        return;
    }
    /* (a save only reads: the clock and the sound go on, as for rewind's states, the audio callback held off through
       the copy. The practice library writes its file with the game held: paused, as a load) */
    const int pause = sRequestLoad || (slot >= PORT_SAVE_STATE_LIBRARY && slot < PORT_SAVE_STATE_COURSE);
    const unsigned long long held = portGameWaitBegin();
    sCheckNs = 0;
    portSnapQuiesce(pause);
    if (sRequestLoad) {
        load(&sSlots[slot]);
    } else {
        save(&sSlots[slot]);
    }
    if (slot >= PORT_SAVE_STATE_LIBRARY && slot < PORT_SAVE_STATE_COURSE) {
        /* the library's file written with it (its portable part read now, the game still held) */
        portPracticeStateDone(slot - PORT_SAVE_STATE_LIBRARY, sRequestLoad, sDone);
    }
    if (sRequestLoad && sDone && slot != PORT_SAVE_STATE_RETRY) {
        portMemberSceneHoldStateLoaded(); /* (the saved pick stands in the place of the partner who joined there) */
    }
    portQuickStateDone(slot, sRequestLoad, sDone); /* (a quick state's load counts as practice) */
    if (sRequestLoad && sDone && slot == PORT_SAVE_STATE_RETRY) {
        portBattleRetryLoaded(); /* (what each battle keeps outside the state starts over with the retry) */
    }
    portSnapResume(pause);
    portGameWaitEnd(held + sCheckNs, sRequestLoad ? PORT_WAIT_STATE_LOAD : PORT_WAIT_STATE_SAVE, "a save state");
    sQuiet = 0;
}

int portSaveStatePending(void) {
    return sRequestSlot >= 0;
}

int portSaveStateLastDone(void) {
    return sDone;
}

int portSaveStateHas(int slot) {
    return slot >= 0 && slot < PORT_SAVE_STATE_ALL && sSlots[slot].used;
}

void portSaveStateNotice(const char* text) {
    snprintf(sStatus, sizeof(sStatus), "%s", text);
    snprintf(sStatusEnglish, sizeof(sStatusEnglish), "%s", text); /* (English, or already in the menu's) */
    sStatusTime = SDL_GetTicks();
}

void portSaveStateNoticeMade(const char* shown, const char* english) {
    snprintf(sStatus, sizeof(sStatus), "%s", shown);
    snprintf(sStatusEnglish, sizeof(sStatusEnglish), "%s", english);
    sStatusTime = SDL_GetTicks();
}

int portSaveStateSupported(void) {
    return !portStateSyncSharedBattle() && !portReplayActive() && !portStateSyncOn() && !portStateSyncHostWorld();
}

const char* portSaveStateInfo(int slot) {
    if (slot < 0 || slot >= PORT_SAVE_STATE_SLOTS || !sSlots[slot].used) {
        return NULL;
    }
    return sSlots[slot].info;
}

const char* portSaveStateStatus(void) {
    /* (3 s for a save's word; a sentence or two, the install's expiry, as long as reading it takes: about 15
       letters a second) */
    const size_t len = strlen(sStatus);
    const Uint64 life = len * 70u + 2000u > 3000u ? (Uint64)(len * 70u + 2000u) : 3000u;
    return sStatus[0] != '\0' && SDL_GetTicks() - sStatusTime < life ? sStatus : NULL;
}

const char* portSaveStateStatusEnglish(void) {
    return portSaveStateStatus() != NULL ? sStatusEnglish : NULL;
}

#else

void portSaveStateRequest(int slot, int load) {
    (void)slot;
    (void)load;
}

void portSaveStateFrame(void) {
    portPracticeStatesFrame(); /* (the library's portable states work without save states) */
}

int portSaveStateSupported(void) {
    return 0;
}

const char* portSaveStateInfo(int slot) {
    (void)slot;
    return NULL;
}

const char* portSaveStateStatus(void) {
    return NULL;
}

const char* portSaveStateStatusEnglish(void) {
    return NULL;
}

int portSaveStateHas(int slot) {
    (void)slot;
    return 0;
}

int portSaveStateFits(int slot, const char** why) {
    (void)slot;
    if (why != NULL) {
        *why = "Save states aren't available here.";
    }
    return 0;
}

void portSaveStateNotice(const char* text) {
    (void)text;
}

void portSaveStateNoticeMade(const char* shown, const char* english) {
    (void)shown;
    (void)english;
}

int portSaveStatePending(void) {
    return 0;
}

int portSaveStateLastDone(void) {
    return 0;
}

#endif
