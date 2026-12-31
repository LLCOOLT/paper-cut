/* rando_plan_file_test.cpp's hold on the game's side: the file in play, the card's four files, the clock. */
#include "data/item_data.h"
#include "manager/cardmgr.h"
#include "mario/mariost.h"
#include "port/open_world.h"
#include "rando_plan_file_test.h"

#include <stdio.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#endif

/* one of the test's files is held by another program ("" none), and known to be until it has been read */
static char sHeld[512], sKnown[512];
void testHold(const char* path) {
    snprintf(sHeld, sizeof(sHeld), "%s", path);
}
FILE* portKeptOpen(const char* path, const char* mode, int* read) {
    *read = sHeld[0] == '\0' || strcmp(path, sHeld) != 0;
    if (!*read || strcmp(path, sKnown) == 0) {
        snprintf(sKnown, sizeof(sKnown), "%s", *read ? "" : path);
    }
    return *read ? fopen(path, mode) : NULL;
}
int portKeptHeld(const char* path) {
    return sKnown[0] != '\0' && strcmp(path, sKnown) == 0;
}

static GlobalWork sWork;
GlobalWork* gp = &sWork;
ItemData itemDataTable[0x400]; /* (its partners' items named as a file is stamped) */
static CardData sCard;
static unsigned sFrame = 1000;

CardData* cardGetFilePtr(void) {
    return &sCard;
}

u32 VIGetRetraceCount(void) {
    return sFrame;
}

int portReplayActive(void) {
    return 0;
}

const char* portTr(const char* english) {
    return english;
}

/* the file's flags */
static u8 sFlags[0x800];

void swSet(s32 id) {
    sFlags[id >> 3] |= 1 << (id & 7);
}

void swClear(s32 id) {
    sFlags[id >> 3] &= ~(1 << (id & 7));
}

BOOL swGet(s32 id) {
    return (sFlags[id >> 3] >> (id & 7)) & 1;
}

/* what the randomizer asks the rest of the game, of which the test has nothing: no linked game, no made badge, no
 * session */
int portBadgeMakerGet(int slot, short* grants, int* icon) {
    return 0;
}

int portPm64Linked(void) {
    return 0;
}

int portSpmLinked(void) {
    return 0;
}

int portSsLinked(void) {
    return 0;
}

int portApNativeOn(void) {
    return 0;
}

int portApNativeOpenArm(char* seed, int seedMax, int* doorStars) {
    return 0;
}

int portDailyRulesOther(void) {
    return 0;
}

void portApFileChanged(int loaded) {
}

void testNewFile(void) {
    memset(&sWork, 0, sizeof(sWork));
    memset(sFlags, 0, sizeof(sFlags));
    portOpenNewFile();
}

int testFile(unsigned char* bytes, int put) {
    if (put) {
        memcpy(sWork.gsw, bytes, sizeof(sWork.gsw));
        memcpy(sFlags, bytes + sizeof(sWork.gsw), sizeof(sFlags));
    } else {
        memcpy(bytes, sWork.gsw, sizeof(sWork.gsw));
        memcpy(bytes + sizeof(sWork.gsw), sFlags, sizeof(sFlags));
    }
    return (int)(sizeof(sWork.gsw) + sizeof(sFlags));
}

void testSlotFile(int slot, const char* seed, int ap) {
    u8* gsw = sCard.saves[slot].data.global.gsw;
    memset(&sCard.saves[slot], 0, sizeof(sCard.saves[slot]));
    if (seed[0] != '\0') {
        memcpy(&gsw[PORT_OPEN_MAGIC], "PCOW", 4);
        strcpy((char*)&gsw[PORT_OPEN_SEED], seed);
        gsw[PORT_OPEN_FLAGS] = ap ? PORT_OPEN_FLAG_AP : 0;
    }
}

void testFrames(int n) {
    sFrame += n;
}

void testMakeFolder(const char* path) {
#ifdef _WIN32
    _mkdir(path);
#else
    mkdir(path, 0755);
#endif
}

int testStamp(void) {
    return (int)(time(NULL) & 0xFFFFFF);
}

/* the sound editor's choices put into the game's tables (sound_shuffle_pc.c): heard by nobody here */
void portSoundShuffleSet(unsigned long long seed, int music, int sfx) {}
void portSoundEditorClear(void) {}
void portSoundEditorSet(int sfx, const char* from, const char* to) {}
