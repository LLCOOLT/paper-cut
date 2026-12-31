/* A file asked for while its own preload is still being read (src/manager/filemgr.c): the read is made by the game's disc
 * thread, which runs only when the asker yields, so the wait has to. The JP release's filemgr.c, whose loop didn't (the
 * console's read ended in an interrupt); the US and PAL ones always did. */
#include "manager/filemgr.h"
#include "manager/dvdmgr.h"
#include "mario/mariost.h"
#include "memory.h"
#include <dolphin/os.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static GlobalWork sWork;
GlobalWork* gp = &sWork;
OSThread dvdmgr_thread;

#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            printf("file_wait_test: line %d: %s\n", __LINE__, #c);                                                     \
            exit(1);                                                                                                   \
        }                                                                                                              \
    } while (0)

/* the disc: one read at a time, there at the third yield */
static DVDEntry sEntry;
static DVDCallback sDone;
static void* sTo;
static int sYields;

DVDEntry* DVDMgrOpen(const char* path, u8 priority, u16 unknown) {
    (void)path, (void)priority, (void)unknown;
    return &sEntry;
}
u32 DVDMgrGetLength(DVDEntry* entry) {
    (void)entry;
    return 64;
}
void DVDMgrClose(DVDEntry* entry) {
    (void)entry;
}
void DVDMgrReadAsync(DVDEntry* entry, void* address, u32 size, s32 offset, DVDCallback callback) {
    (void)entry, (void)size, (void)offset;
    sTo = address;
    sDone = callback;
}
s32 DVDMgrRead(DVDEntry* entry, void* address, u32 size, s32 offset) {
    (void)entry, (void)address, (void)size, (void)offset;
    printf("file_wait_test: the preloaded file was read once more\n");
    exit(1);
}
void OSYieldThread(void) {
    if (++sYields == 3 && sDone != NULL) {
        strcpy((char*)sTo, "the file");
        sDone(64, &sEntry.info);
        sDone = NULL;
    }
}
OSThread* OSGetCurrentThread(void) {
    return NULL;
}

/* the rest of the game */
smartEntry* smartAlloc(u32 size, u8 type) {
    static smartEntry sBlock;
    (void)type;
    sBlock.address = calloc(1, size);
    sBlock.size = size;
    return &sBlock;
}
void smartFree(smartEntry* block) {
    (void)block;
}
void* __memAlloc(HEAP_TYPE heap, u32 size) {
    (void)heap;
    return calloc(1, size);
}

int main(void) {
    FileEntry* file;
    fileInit();
    CHECK(fileAsync("/a/a_mario", 0, NULL) == NULL && sDone != NULL); /* (under way) */
    file = fileAlloc("/a/a_mario", 0);
    CHECK(sYields == 3 && file != NULL && file->state == 1 && file->references == 1);
    CHECK(strcmp((const char*)*file->data, "the file") == 0);
    printf("file_wait_test: ok\n");
    return 0;
}
