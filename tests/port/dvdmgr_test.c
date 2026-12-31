/* A read of the disc that fails (port/include/port/disc_error.h): the real DVD manager (src/manager/dvdmgr.c) and the
 * question's shared part (disc_error_pc.c) over a drive that fails on demand. What waits for a file gets it once the
 * drive answers, whole and in its place, or the player is asked again; nobody waits for ever. The sound samples' read, of
 * its own, too, but a piece that never comes is done without. */
#include "manager/dvdmgr.h"
#include "port/disc_error.h"
#include <dolphin/os.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SIZE 0x90000 /* three reads: 256 KB at a time */

static int sFails, sReads, sHolds, sYields, sCalled;
static s32 sResult;
static u8 sFile[SIZE], sTo[SIZE];

#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            printf("dvdmgr_test: line %d: %s\n", __LINE__, #c);                                                        \
            exit(1);                                                                                                   \
        }                                                                                                              \
    } while (0)

/* the drive */
s32 DVDConvertPathToEntrynum(const char* path) {
    (void)path;
    return 1;
}
BOOL DVDOpen(const char* path, DVDFileInfo* info) {
    (void)path;
    memset(info, 0, sizeof(*info));
    info->length = SIZE;
    return TRUE;
}
BOOL DVDClose(DVDFileInfo* info) {
    (void)info;
    return TRUE;
}
s32 DVDReadPrio(DVDFileInfo* info, void* addr, s32 length, s32 offset, s32 prio) {
    (void)info;
    (void)prio;
    sReads++;
    if (sReads > 1 && sFails != 0) { /* (the first piece comes, then it is away) */
        sFails -= sFails > 0;
        memset(addr, 0xEE, 64); /* (what a failed read leaves) */
        return DVD_RESULT_FATAL_ERROR;
    }
    memcpy(addr, sFile + offset, (size_t)length);
    return length;
}

/* the game's side: the main thread only, the manager's pass at each yield */
BOOL OSCreateThread(OSThread* thread, void* (*func)(void*), void* param, void* stack, u32 size, s32 prio, u16 attr) {
    (void)thread, (void)func, (void)param, (void)stack, (void)size, (void)prio, (void)attr;
    return TRUE;
}
s32 OSResumeThread(OSThread* thread) {
    (void)thread;
    return 0;
}
void OSCancelThread(OSThread* thread) {
    (void)thread;
}
void OSYieldThread(void) {
    if (++sYields > 1000) {
        printf("dvdmgr_test: a file is waited for for ever\n");
        exit(1);
    }
    DVDMgrMain();
    portDiscErrorYield();
}
BOOL portThreadIsMain(void) {
    return TRUE;
}
void portDiscErrorHold(void) {
    CHECK(portDiscErrorUp() && strcmp(portDiscErrorFile(), "/m/gor_01/d") == 0);
    {
        const int before = sReads;
        DVDMgrMain();
        CHECK(sReads == before); /* (nothing is read while the player is asked) */
    }
    sHolds++;
    portDiscErrorAgain();
}
void* __memAlloc(s32 heap, u32 size) {
    (void)heap;
    return calloc(1, size);
}
const char* portModsPathAlias(const char* path) {
    return path;
}
void qqsort(void* base, u32 num, u32 size, s32 (*cmp)(const void*, const void*)) {
    qsort(base, num, size, (int (*)(const void*, const void*))cmp);
}

static void done(s32 result, DVDFileInfo* info) {
    (void)info;
    sCalled++;
    sResult = result;
}

static void start(int fails) {
    sFails = fails;
    sReads = sHolds = sYields = sCalled = 0;
    memset(sTo, 0, sizeof(sTo));
}

int main(void) {
    DVDEntry* entry;
    int i;
    for (i = 0; i < SIZE; i++) {
        sFile[i] = (u8)(i * 7 + (i >> 9));
    }
    DVDMgrInit();
    /* waited for: as before with a drive that answers */
    start(0);
    entry = DVDMgrOpen("/m/gor_01/d", 2, 0);
    CHECK(DVDMgrRead(entry, sTo, SIZE, 0) == SIZE);
    CHECK(sHolds == 0 && sReads == 3 && memcmp(sTo, sFile, SIZE) == 0);
    /* away for a while: asked twice, then the file is there whole */
    start(2);
    CHECK(DVDMgrRead(entry, sTo, SIZE, 0) == SIZE);
    CHECK(sHolds == 2 && sReads == 5 && memcmp(sTo, sFile, SIZE) == 0);
    /* read behind the game's back: its callback comes, once, with the file */
    start(1);
    DVDMgrReadAsync(entry, sTo, SIZE, 0, done);
    while (!sCalled) {
        OSYieldThread();
    }
    CHECK(sHolds == 1 && sCalled == 1 && sResult >= 0 && memcmp(sTo, sFile, SIZE) == 0);
    /* let go of while the player is asked: freed, and nothing is read after */
    start(-1);
    DVDMgrReadAsync(entry, sTo, SIZE, 0, done);
    DVDMgrMain();
    DVDMgrMain();
    CHECK(portDiscErrorUp());
    DVDMgrClose(entry);
    DVDMgrMain();
    CHECK(entry->status == 0);
    portDiscErrorAgain();
    i = sReads;
    DVDMgrMain();
    CHECK(sReads == i && !sCalled && !portDiscErrorUp());
    /* a read of its own (the samples): asked about too, there whole once the drive is back */
    {
        DVDFileInfo info;
        DVDOpen("/m/gor_01/d", &info);
        start(2);
        sReads = 1;
        CHECK(portDiscReadAsking("/m/gor_01/d", &info, sTo, SIZE, 0, 3) == SIZE);
        CHECK(sHolds == 2 && memcmp(sTo, sFile, SIZE) == 0);
        /* damaged for good: asked about three times, then the game goes on without it */
        start(-1);
        sReads = 1;
        CHECK(portDiscReadAsking("/m/gor_01/d", &info, sTo, SIZE, 0, 3) < 0);
        CHECK(sHolds == 3 && !portDiscErrorUp());
    }
    printf("dvdmgr_test: ok\n");
    return 0;
}
