/* Host unit test: a linked game's folder that can't be read on a phone stays that game's state, whatever else is tried
 * after (a disc list looked through, a refused pick). The links' own code (spm_pc.c, sticker_star_pc.c, remake_tree_pc.c)
 * is built as for Android; the content provider, the folders and the disc readers are made up here (no game data). */
#include "port/android_pc.h"
#include "port/bg_write.h"
#include "port/ctr_rom.h"
#include "port/game_wait.h"
#include "port/gameplus.h"
#include "port/labs.h"
#include "port/nx_audio.h"
#include "port/place_music.h"
#include "port/practice.h"
#include "port/remake_tree.h"
#include "port/settings.h"
#include "port/spm.h"
#include "port/statesync.h"
#include "port/sticker_star.h"
#include "port/wii_disc.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#define mkdir(path, mode) _mkdir(path)
#else
#include <sys/stat.h>
#endif

static int sFailures, sChecks;
static const char* sGame = "";
#define CHECK(c)                                                                               \
    do {                                                                                       \
        sChecks++;                                                                             \
        if (!(c)) {                                                                            \
            sFailures++;                                                                       \
            fprintf(stderr, "%s:%d: %s: CHECK failed: %s\n", __FILE__, __LINE__, sGame, #c); \
        }                                                                                      \
    } while (0)

#define USER "linked_tree_test_user"
#define LOST "content://made.up/tree/lost"
#define OTHER "content://made.up/tree/other"
#define PART "content://made.up/tree/part"
#define GAME "content://made.up/tree/game"

/* ---- The provider ---- */

static PortTreeNote sSaid;
static int sGameGives = 100; /* the files of GAME's 100 that a listing has */

char* portAndroidListTree(const char* tree) {
    char* s;
    size_t at = 0;
    int i, n;
    memset(&sSaid, 0, sizeof(sSaid));
    if (strcmp(tree, LOST) == 0) {
        sSaid.reason = 5; /* (refused: its access lost) */
        sSaid.missed = 1;
        return NULL;
    }
    n = strcmp(tree, GAME) == 0 ? sGameGives : strcmp(tree, PART) == 0 ? 30 : 7;
    if (strcmp(tree, PART) == 0) {
        sSaid.missed = 2;
        sSaid.reason = 4;
    }
    sSaid.files = n;
    s = malloc((size_t)n * 80 + 1);
    for (i = 0; i < n; i++) {
        at += (size_t)sprintf(s + at, "%s%d\t%s/%d\tdir/f%d\n", strcmp(tree, GAME) == 0 ? "game" : "f", i, tree, i, i);
    }
    return s;
}
void portAndroidListTreeNote(PortTreeNote* out) { *out = sSaid; }
int portAndroidOpenFd(const char* uri) { /* (GAME's files are all there, also those a listing lacked) */
    FILE* f = strncmp(uri, GAME, strlen(GAME)) == 0 ? fopen(USER "/there", "wb") : NULL;
    int fd = -1;
    if (f != NULL) {
        fd = dup(fileno(f));
        fclose(f);
    }
    return fd;
}

/* ---- The disc readers: a folder whose files are named game*, or the file game.bin ---- */

static int sGameDisc, sOtherDisc;
static int* discOf(const char* const* names, int count) {
    return count > 0 && strncmp(names[0], "game", 4) == 0 ? &sGameDisc : &sOtherDisc;
}
void wiiDiscSetOpener(WiiDiscOpenFn open) { (void)open; }
WiiDisc* wiiDiscOpen(const char* path, int* err) {
    const int ok = strcmp(path, "game.bin") == 0;
    *err = ok ? WII_DISC_OK : WII_DISC_NOT_WII;
    return ok ? (WiiDisc*)&sGameDisc : NULL;
}
WiiDisc* wiiDiscOpenList(const char* const* names, const char* const* docs, int count) {
    (void)docs;
    return (WiiDisc*)discOf(names, count);
}
void wiiDiscClose(WiiDisc* d) { (void)d; }
int wiiDiscKind(const WiiDisc* d) { return d != NULL ? WII_DISC_LIST : 0; }
const char* wiiDiscGameId(const WiiDisc* d) { return d == (const WiiDisc*)&sGameDisc ? "R8PE01" : "XXXX01"; }
int wiiDiscVersion(const WiiDisc* d) { return d == NULL; }
int wiiDiscCount(const WiiDisc* d) { (void)d; return 0; }
const char* wiiDiscPath(const WiiDisc* d, int i) { (void)d; (void)i; return ""; }
int wiiDiscFind(const WiiDisc* d, const char* path) { (void)d; (void)path; return -1; }
size_t wiiDiscRead(WiiDisc* d, int i, uint64_t off, void* buf, size_t n) {
    (void)d; (void)i; (void)off; (void)buf; (void)n;
    return 0;
}
void* wiiDiscLoad(WiiDisc* d, const char* path, size_t max, size_t* size) {
    (void)d; (void)path; (void)max; (void)size;
    return NULL;
}
int wiiLzIs(const void* data, size_t size, size_t max, size_t* outSize) {
    (void)data; (void)size; (void)max; (void)outSize;
    return 0;
}
int wiiLzDecompress(const void* data, size_t size, void* out, size_t outSize) {
    (void)data; (void)size; (void)out; (void)outSize;
    return 0;
}
const char* wiiDiscError(int err) { (void)err; return "no"; }

void ctrRomSetOpener(CtrRomOpenFn open) { (void)open; }
CtrRom* ctrRomOpen(const char* path, int* err) {
    const int ok = strcmp(path, "game.bin") == 0;
    *err = ok ? CTR_ROM_OK : CTR_ROM_NOT_3DS;
    return ok ? (CtrRom*)&sGameDisc : NULL;
}
CtrRom* ctrRomOpenList(const char* const* paths, const char* const* docs, int count) {
    int* d = &sOtherDisc;
    int i;
    (void)docs;
    for (i = 0; i < count; i++) { /* (by their paths there, all "dir/f...": GAME by its count) */
        d = strcmp(paths[i], "dir/f99") == 0 ? &sGameDisc : d;
    }
    return (CtrRom*)d;
}
void ctrRomClose(CtrRom* r) { (void)r; }
int ctrRomKind(const CtrRom* r) { return r != NULL ? CTR_ROM_LIST : 0; }
uint64_t ctrRomTitleId(const CtrRom* r) { (void)r; return 0; }
const char* ctrRomProductCode(const CtrRom* r) { return r == (const CtrRom*)&sGameDisc ? "CTR-P-AG5E" : "CTR-P-XXXX"; }
int ctrRomVersion(const CtrRom* r) { (void)r; return 0; }
int ctrRomCount(const CtrRom* r) { (void)r; return 0; }
const char* ctrRomPath(const CtrRom* r, int i) { (void)r; (void)i; return ""; }
uint64_t ctrRomSize(const CtrRom* r, int i) { (void)r; (void)i; return 0; }
int ctrRomFind(const CtrRom* r, const char* path) { (void)r; (void)path; return -1; }
size_t ctrRomRead(CtrRom* r, int i, uint64_t off, void* buf, size_t n) {
    (void)r; (void)i; (void)off; (void)buf; (void)n;
    return 0;
}
void* ctrUnpackOwned(void* data, size_t* size, size_t max) { (void)size; (void)max; return data; }
CtrMsbt* ctrMsbtOpen(const void* data, size_t size) { (void)data; (void)size; return NULL; }
void ctrMsbtClose(CtrMsbt* m) { (void)m; }
int ctrMsbtCount(const CtrMsbt* m) { (void)m; return 0; }
const char* ctrMsbtLabel(const CtrMsbt* m, int i) { (void)m; (void)i; return ""; }
int ctrMsbtFind(const CtrMsbt* m, const char* label) { (void)m; (void)label; return -1; }
const char* ctrMsbtText(const CtrMsbt* m, int i) { (void)m; (void)i; return ""; }

/* ---- The rest of the port the links ask ---- */

int portBgmCount(void) { return 0; }
const char* portBgmName(int id) { (void)id; return ""; }
const char* portPlaceMusicPicked(int game, const char* track) { (void)game; (void)track; return ""; }
int portLabOn(const char* id) { (void)id; return 1; }
int portLabStashed(const char* id) { (void)id; return 0; }
int* portSettingsDeclare(const char* key, int def, int min, int max) {
    static int sOff;
    (void)key; (void)def; (void)min; (void)max;
    return &sOff;
}
int portStateSyncOn(void) { return 0; }
void portJukeboxPlay(int id) { (void)id; }
int portJukeboxPlaying(void) { return 0; }
unsigned long long portGameWaitBegin(void) { return 0; }
void portGameWaitEnd(unsigned long long begun, int kind, const char* what) { (void)begun, (void)kind, (void)what; }
void portBgReplaceSynced(const char* path, const char* data, size_t n) { (void)path, (void)data, (void)n; }
void portNxAudioClose(NxAudio* a) { (void)a; }
NxAudio* portNxAudioOpenMem(unsigned char* data, size_t size, NxAudioInfo* info, char* why, size_t whySize) {
    (void)data; (void)size; (void)info; (void)why; (void)whySize;
    return NULL;
}
int portNxAudioRead(NxAudio* a, short* out, int frames) { (void)a; (void)out; (void)frames; return 0; }
int portNxAudioSeek(NxAudio* a, unsigned frame) { (void)a; (void)frame; return 0; }
const char* portPracticeUserDir(void) { return USER; }

/* ---- The links ---- */

typedef struct Link {
    const char* name;
    int tree;
    const char* source; /* where its link is kept */
    int (*linked)(void);
    const char* (*kept)(void);
    int (*link)(const char* path, char* why, size_t whySize);
    int (*candidate)(const char* path);
    void (*unlink)(void);
} Link;

/* the folder kept from before still is what can't be read, as the row and the launcher's question ask it */
static void stillLost(const Link* l) {
    int missed = 0, reason = 0;
    CHECK(!l->linked() && strcmp(l->kept(), LOST) == 0);
    CHECK(portTreeLost(l->tree) == 1);
    CHECK(portTreeCode(l->tree, &missed, &reason)[0] != '\0' && missed == 1 && reason == 5);
}

static void links(const Link* l) {
    char why[256];
    FILE* f = fopen(l->source, "wb");
    sGame = l->name;
    CHECK(f != NULL);
    if (f == NULL) {
        return;
    }
    fputs(LOST, f);
    fclose(f);
    stillLost(l); /* (read back at the first ask) */
    CHECK(!l->candidate("unknown.iso")); /* the launcher's disc list, an image it doesn't know */
    stillLost(l);
    CHECK(!l->candidate(OTHER)); /* Add a game looks at a folder */
    stillLost(l);
    CHECK(l->candidate(GAME));
    stillLost(l);
    l->link("unknown.iso", why, sizeof(why)); /* refused picks */
    stillLost(l);
    l->link(OTHER, why, sizeof(why));
    stillLost(l);
    l->link(PART, why, sizeof(why));
    stillLost(l);
    l->link(LOST, why, sizeof(why)); /* the same one again */
    stillLost(l);

    l->link(GAME, why, sizeof(why)); /* picked again: whole */
    CHECK(l->linked() && strcmp(l->kept(), GAME) == 0);
    CHECK(portTreeLost(l->tree) == 0 && !portTreePart(l->tree, NULL) && portTreeFiles(l->tree) == 100);
    l->link(PART, why, sizeof(why)); /* a refused one says nothing of it */
    l->candidate("unknown.iso");
    l->link(LOST, why, sizeof(why));
    CHECK(l->linked() && strcmp(l->kept(), GAME) == 0);
    CHECK(portTreeLost(l->tree) == 0 && !portTreePart(l->tree, NULL) && portTreeFiles(l->tree) == 100);
    sGameGives = 40; /* a listing cut short: its last whole one is still kept, not the refused one's */
    CHECK(l->candidate(GAME));
    CHECK(!portTreePart(l->tree, NULL) && portTreeFiles(l->tree) == 100);
    sGameGives = 100;

    l->link("game.bin", why, sizeof(why)); /* a file: no folder to speak of */
    CHECK(l->linked() && strcmp(l->kept(), "game.bin") == 0);
    CHECK(portTreeCode(l->tree, NULL, NULL)[0] == '\0' && portTreeLost(l->tree) == 0 && portTreeFiles(l->tree) == 0);
    l->candidate(PART);
    CHECK(portTreeCode(l->tree, NULL, NULL)[0] == '\0' && !portTreePart(l->tree, NULL));
    l->unlink();
    l->candidate(LOST);
    CHECK(portTreeCode(l->tree, NULL, NULL)[0] == '\0' && portTreeLost(l->tree) == 0);
}

/* the remake's (remake_music_pc.c lists and links in the same two steps) */
static void remake(void) {
    sGame = "remake";
    portTreeStored(PORT_TREE_REMAKE, LOST);
    CHECK(portTreeLost(PORT_TREE_REMAKE) == 0); /* (not read yet: nothing said) */
    free(portTreeListGame(PORT_TREE_REMAKE, LOST, NULL));
    CHECK(portTreeLost(PORT_TREE_REMAKE) == 1);
    free(portTreeListGame(PORT_TREE_REMAKE, GAME, portAndroidListTree(GAME))); /* Add a game's look */
    CHECK(portTreeLost(PORT_TREE_REMAKE) == 1);
    portTreeStored(PORT_TREE_REMAKE, GAME);
    CHECK(portTreeLost(PORT_TREE_REMAKE) == 0 && portTreeFiles(PORT_TREE_REMAKE) == 100);
    portTreeStored(PORT_TREE_REMAKE, "C:/a folder");
    CHECK(portTreeCode(PORT_TREE_REMAKE, NULL, NULL)[0] == '\0' && portTreeFiles(PORT_TREE_REMAKE) == 0);
}

int main(void) {
    static const Link kSpm = {"Super Paper Mario", PORT_TREE_SPM, USER "/spm/source.txt", portSpmLinked,
                              portSpmSource, portSpmLinkPath, portSpmIsCandidate, portSpmUnlink};
    static const Link kSs = {"Sticker Star", PORT_TREE_SS, USER "/sticker_star/source.txt", portSsLinked,
                             portSsSource, portSsLinkPath, portSsIsCandidate, portSsUnlink};
    static const char* const kLists[] = {"remake", "spm", "ss"};
    int i;
    mkdir(USER, 0755);
    mkdir(USER "/spm", 0755);
    mkdir(USER "/sticker_star", 0755);
    for (i = 0; i < 3; i++) { /* (from a run that was stopped) */
        char s[200];
        snprintf(s, sizeof(s), USER "/%s_folder_list.txt", kLists[i]);
        remove(s);
        snprintf(s, sizeof(s), USER "/%s_folder_list.txt.tried", kLists[i]);
        remove(s);
    }
    links(&kSpm);
    links(&kSs);
    remake();
    printf("linked_tree_test: %d checks, %d failed\n", sChecks, sFailures);
    return sFailures != 0;
}
