/* A read of the disc that gives fewer bytes than asked before the file's end (an image or a mod's file cut short): the
 * DVD manager (src/manager/dvdmgr.c) took it for the whole, and the game went on with whatever was in the rest of the
 * buffer. It is a read that failed now. A file's last read, which asks for up to 31 bytes more than there are, is as
 * before. */
#include "manager/dvdmgr.h"
#include <dolphin/os.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LENGTH 0x60005 /* two reads of 256 KB at most, the last asked for 27 bytes past the end */
#define ASKED 0x60020

static u8 sFile[ASKED], sTo[ASKED];
static u32 sHave; /* how much of the file the image really has */
static int sCalled, sSaid;

s32 DVDConvertPathToEntrynum(const char* path) {
    (void)path;
    return 1;
}
BOOL DVDOpen(const char* path, DVDFileInfo* info) {
    (void)path;
    memset(info, 0, sizeof(*info));
    info->length = LENGTH;
    return TRUE;
}
BOOL DVDClose(DVDFileInfo* info) {
    (void)info;
    return TRUE;
}
s32 DVDReadPrio(DVDFileInfo* info, void* addr, s32 length, s32 offset, s32 prio) {
    const u32 left = (u32)offset < sHave ? sHave - (u32)offset : 0;
    const u32 n = (u32)length < left ? (u32)length : left;
    (void)info, (void)prio;
    memcpy(addr, sFile + offset, n);
    return (s32)n; /* (as Aurora's dvd.cpp does for a plain image) */
}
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
void OSYieldThread(void) {}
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
/* (port/include/port/disc_error.h's, where the manager asks the player) */
void portDiscReadFailed(const char* file) {
    (void)file;
    sSaid++;
}
int portDiscErrorUp(void) {
    return sSaid > 0;
}
int portDiscFailTest(const char* file) {
    (void)file;
    return 0;
}

static void done(s32 result, DVDFileInfo* info) {
    (void)result, (void)info;
    sCalled++;
}

/* the file read with only have bytes of it there: how it went in a second's worth of passes */
static DVDEntry* readFile(u32 have) {
    DVDEntry* entry;
    int i;
    sHave = have;
    sCalled = sSaid = 0;
    memset(sTo, 0xEE, sizeof(sTo));
    entry = DVDMgrOpen("/m/gor_01/d", 2, 0);
    DVDMgrReadAsync(entry, sTo, ASKED, 0, done);
    for (i = 0; i < 60; i++) {
        DVDMgrMain();
    }
    return entry;
}

int main(void) {
    static const u32 kHave[] = {0, 0x20, 0x20000, 0x40000, 0x50000, LENGTH - 1};
    DVDEntry* entry;
    int i, failed = 0;
    for (i = 0; i < LENGTH; i++) {
        sFile[i] = (u8)(i * 7 + (i >> 9));
    }
    DVDMgrInit();
    entry = readFile(LENGTH);
    if (sCalled != 1 || sSaid != 0 || !(entry->status & DVDMGR_FINISHED) || memcmp(sTo, sFile, LENGTH) != 0) {
        printf("FAIL: a whole file isn't read as before\n");
        failed++;
    }
    DVDMgrClose(entry);
    DVDMgrMain();
    for (i = 0; i < (int)(sizeof(kHave) / sizeof(kHave[0])); i++) {
        entry = readFile(kHave[i]);
        if (sCalled != 0 || (entry->status & DVDMGR_FINISHED)) {
            printf("FAIL: %u of %u bytes there, and the file is given as whole\n", kHave[i], (unsigned)LENGTH);
            failed++;
        } else if (sSaid == 0 && !(entry->status & DVDMGR_UNK_ERROR2)) {
            printf("FAIL: %u of %u bytes there, and no error is kept\n", kHave[i], (unsigned)LENGTH);
            failed++;
        }
        sSaid = 0;
        memset(entry, 0, sizeof(*entry));
    }
    printf("dvd_short_read_test: %s\n", failed ? "FAIL" : "ok");
    return failed != 0;
}
