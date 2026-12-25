/* remake_names_pc.c's scan before play: which of the player's remake files are read for names (folders of its RomFS;
 * tools/port/remake_names.py's PREP is the same list). Model, map and object files are not read here (thousands
 * of them): their readers hand the names they meet to rtNameSeen when they load one, as the sound archive's reader
 * does with its sound names. */
#include "port/remake_music.h"

static const char* const kScanDirs[] = {"data/", "script/", "sound/data/", "effect/", "msg/US_English_Final/", "ui/"};
static const char* const kScanSkip[] = {"ui/gallery/", "ui/demo/"};

typedef struct RnScan {
    int listed;
    int failed;
    int files;
} RnScan;

static void rnScanFile(const char* rel, void* user) {
    RnScan* sc = (RnScan*)user;
    size_t i, n = 0;
    int want = 0;
    void* d;
    for (i = 0; i < sizeof(kScanDirs) / sizeof(kScanDirs[0]); i++) {
        want |= strncmp(rel, kScanDirs[i], strlen(kScanDirs[i])) == 0;
    }
    for (i = 0; i < sizeof(kScanSkip) / sizeof(kScanSkip[0]); i++) {
        want &= strncmp(rel, kScanSkip[i], strlen(kScanSkip[i])) != 0;
    }
    sc->listed++;
    lockTake();
    scanBytes((const unsigned char*)rel, strlen(rel)); /* (every file's path: its folders' and its own names) */
    lockGive();
    if (!want) {
        return;
    }
    d = rtRemakeReadFile(rel, &n);
    if (d == NULL) {
        sc->failed++; /* (listed, but it couldn't be opened, read or unpacked: not the same as not there) */
        return;
    }
    lockTake();
    scanBytes((const unsigned char*)d, n);
    lockGive();
    free(d);
    sc->files++;
}

static void rnCountFile(const char* rel, void* user) {
    (void)rel;
    ++*(int*)user;
}

/* the files the linked folder has now */
static int rnCountAll(void) {
    int n = 0;
    const int held = rtRemakeHoldLinkedRoot(1);
    portRemakeFolderEach(rtRemakeRootDir(), rnCountFile, &n);
    if (held) {
        rtRemakeHoldLinkedRoot(0);
    }
    return n;
}

/* every file of the scan list; how many were read (*listed: how many the folder has, *failed: how many
 * couldn't be read) */
static int rnScanAll(int* listed, int* failed) {
    RnScan sc = {0, 0, 0};
    lockTake();
    slotsInit();
    lockGive();
    portRemakeFolderEach(rtRemakeRootDir(), rnScanFile, &sc);
    *listed = sc.listed;
    *failed = sc.failed;
    return sc.files;
}
