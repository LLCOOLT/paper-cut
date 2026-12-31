/* save_sync_test: save sync through a folder (port/src/aurora/folder_sync_aurora.c, save_sync_aurora.c: the real files,
 * the picker and the question answered here), over the ways two devices' saves can meet: no save of another device is
 * ever replaced without a question or without a kept copy where Saves > Restore a backup lists it.
 * usage: save_sync_test <a folder for its files> */
#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
static HANDLE sHand;
/* another program has it open for itself */
static void hold(const char* path) { sHand = CreateFileA(path, GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL); }
static void letGo(const char* path) {
    (void)path;
    CloseHandle(sHand);
}
#else
#include <sys/stat.h>
static void hold(const char* path) { chmod(path, 0); }
static void letGo(const char* path) { chmod(path, 0600); }
#endif

static int sAsked, sAnswer; /* the question's times, and its answer: 1 the folder's, 0 here, -1 closed */
static char sPick[1024];
static bool testBox(const SDL_MessageBoxData* box, int* button) {
    (void)box;
    sAsked++;
    *button = sAnswer;
    return true;
}
static void testFolderDialog(SDL_DialogFileCallback callback, void* userdata) {
    const char* files[2] = {sPick, NULL};
    callback(userdata, files, -1);
}
#include "port/gci_check.h"
#define SDL_ShowMessageBox(box, button) testBox(box, button)
#define SDL_ShowOpenFolderDialog(cb, data, window, at, many) testFolderDialog(cb, data)
#include "../../port/src/aurora/save_sync_aurora.c"
#include "../../port/src/aurora/folder_sync_aurora.c"

#define CARD "01-G8ME-mariost_save_file.gci"
#define STEM "01-G8ME-mariost_save_file"
static char sRoot[600], sUser[700];
static int sBad, sOn;

int portOffscreen(void) { return 0; }
int portPickerOurs(int kind, SDL_DialogFileCallback* callback, void** userdata, const SDL_DialogFileFilter* filters,
                   int nfilters, const char* start, bool allow_many) {
    (void)kind, (void)callback, (void)userdata, (void)filters, (void)nfilters, (void)start, (void)allow_many;
    return 0;
}
int portPickerOursFirst(void) { return 0; }
void portPickerSystemFailed(void) {}
unsigned long long portGameWaitBegin(void) { return 0; }
void portGameWaitEnd(unsigned long long begun, int kind, const char* what) { (void)begun, (void)kind, (void)what; }
/* (what file_write_pc.c and file_pc.c call, never here) */
void portFreezeWatchHold(int on) { (void)on; }
int portCrashBootStage(int stage) { return stage; }
void portBgReplaceSynced(const char* path, const char* data, size_t n) { (void)path, (void)data, (void)n; }
const char* portTr(const char* english) { return english; }
const char* portSettingsUserPath(void) { return sUser; }
void portSettingsCloudPush(int wait) {
    (void)wait;
    if (sOn) {
        portCloudSync(sUser, "USA", 0);
    }
}

/* text as a card file's: its header (two blocks), the text at the start of the first; cut: only so many bytes of it */
static void putCut(const char* dir, const char* name, const char* text, int minutes, size_t cut) {
    static char data[PORT_GCI_HEADER + 2 * PORT_GCI_BLOCK];
    char file[1500];
    struct utimbuf t;
    snprintf(file, sizeof(file), "%s/%s", dir, name);
    memset(data, 0, sizeof(data));
    memcpy(data, "G8ME01", 6);
    memcpy(data + 8, "mariost_save_file", 17);
    data[0x39] = 2;
    snprintf(data + PORT_GCI_HEADER, 200, "%s", text);
    SDL_SaveFile(file, data, cut < sizeof(data) ? cut : sizeof(data));
    t.actime = t.modtime = 1700000000 + minutes * 60;
    utime(file, &t);
}
static void put(const char* dir, const char* name, const char* text, int minutes) {
    putCut(dir, name, text, minutes, (size_t)-1);
}
static const char* get(const char* dir, const char* name) {
    static char out[4][200];
    static int at;
    char file[1500];
    size_t n = 0;
    char* text;
    at = (at + 1) & 3;
    snprintf(file, sizeof(file), "%s/%s", dir, name);
    text = (char*)SDL_LoadFile(file, &n);
    snprintf(out[at], sizeof(out[at]), "%s%s", text == NULL ? "(none)" : n > PORT_GCI_HEADER ? text + PORT_GCI_HEADER : "",
             text != NULL && n > PORT_GCI_HEADER && n != PORT_GCI_HEADER + 2 * PORT_GCI_BLOCK ? " (cut)" : "");
    SDL_free(text);
    return out[at];
}
static char sHere[900], sThere[900], sKept[900], sFolders[2][800];
static int kept(const char* text) { /* how many kept copies hold text (NULL: all) */
    int n = 0, i, found = 0;
    char** names = SDL_GlobDirectory(sKept, STEM " (sync folder) *.gci", 0, &n);
    for (i = 0; names != NULL && i < n; i++) {
        found += text == NULL || strcmp(get(sKept, names[i]), text) == 0;
    }
    SDL_free(names);
    return found;
}
/* a program that held a file lets it go while the sync runs: after what both had was read, before it is written */
static char sHeldState[1200];
static long long timeLetGo(void* me, const char* name) {
    if (sHeldState[0] != '\0') {
        letGo(sHeldState);
        sHeldState[0] = '\0';
    }
    return folderTime(me, name);
}
static void check(const char* what, const char* here, const char* there, int asked, int keptAll, const char* keptOne) {
    char h[200], t[200];
    snprintf(h, sizeof(h), "%s", get(sHere, CARD));
    snprintf(t, sizeof(t), "%s", get(sThere, CARD));
    if (strcmp(h, here) != 0 || strcmp(t, there) != 0 || sAsked != asked || kept(NULL) != keptAll ||
        (keptOne != NULL && kept(keptOne) != 1)) {
        printf("FAILED %s: here '%s' (should be '%s'), folder '%s' ('%s'), asked %d (%d), kept %d (%d)\n", what, h, here,
               t, there, sAsked, asked, kept(NULL), keptAll);
        sBad++;
    } else {
        printf("well: %s\n", what);
    }
    sAsked = 0;
}
/* a device and two folders of its own for the next case */
static void fresh(const char* name) {
    int i;
    snprintf(sUser, sizeof(sUser), "%s/%s/user", sRoot, name);
    snprintf(sHere, sizeof(sHere), "%s/USA/Card A", sUser);
    snprintf(sKept, sizeof(sKept), "%s/Backups/USA", sUser);
    for (i = 0; i < 2; i++) {
        char dir[1000];
        snprintf(sFolders[i], sizeof(sFolders[i]), "%s/%s/sync%d", sRoot, name, i);
        snprintf(dir, sizeof(dir), "%s/USA/Card A", sFolders[i]);
        SDL_CreateDirectory(dir);
    }
    snprintf(sThere, sizeof(sThere), "%s/USA/Card A", sFolders[0]);
    SDL_CreateDirectory(sHere);
    sFolder[0] = sStatus[0] = '\0';
    sRead = 1;
    sOn = 1;
    sAnswer = -1;
    sAsked = 0;
    sStateCount = 0;
}
static const char* join(const char* dir, const char* name) {
    static char file[1500];
    snprintf(file, sizeof(file), "%s/%s", dir, name);
    return file;
}
/* the times the list has of the copies that aren't whole, so many minutes back */
static void minutesLater(int minutes) {
    int i;
    stateRead(sUser);
    for (i = 0; i < sStateCount; i++) {
        sState[i].time -= strncmp(sState[i].key, "cut ", 4) == 0 ? minutes * 60000LL : 0;
    }
    stateWrite(sUser);
}
static void pick(int i) {
    snprintf(sPick, sizeof(sPick), "%s", sFolders[i]);
    portCloudPickFolder();
    portCloudStatus(); /* (the page's next frame takes the answer) */
}
static void startOver(void) { portCloudSync(sUser, "USA", 1); portSettingsCloudPush(0); }
static int waits(void) { return strstr(sStatus, "this one waits") != NULL; }
static void expect(const char* what, int is) {
    if (!is) {
        printf("FAILED %s (status: %s)\n", what, sStatus);
        sBad++;
    }
}

/* a side whose file is listed but not here yet (iCloud) */
static int sWrites;
static int pendingName(void* me, int i, char* name, size_t size) { (void)me; return i == 0 && snprintf(name, size, CARD) > 0; }
static long long pendingTime(void* me, const char* name) { (void)me, (void)name; return -2; }
static void* pendingRead(void* me, const char* name, size_t* size) { (void)me, (void)name; *size = 0; return NULL; }
static int pendingWrite(void* me, const char* name, const void* data, size_t size, long long when) {
    (void)me, (void)name, (void)data, (void)size, (void)when;
    sWrites++;
    return 1;
}

int main(int argc, char** argv) {
    int answer;
    if (argc < 2) {
        return 2;
    }
    snprintf(sRoot, sizeof(sRoot), "%s/%lld", argv[1], (long long)time(NULL));

    for (answer = -1; answer <= 1; answer++) {
        char name[20];
        snprintf(name, sizeof(name), "new-pc-%d", answer + 1);
        fresh(name);
        put(sHere, CARD, "five minutes", 900);
        put(sThere, CARD, "forty hours", 100);
        pick(0);
        check("sync turned on over another device's older-dated save: nothing replaced", "five minutes", "forty hours", 0, 0, NULL);
        expect("it says that it waits", waits());
        put(sHere, CARD, "ten minutes", 905);
        portSettingsCloudPush(0);
        check("... nor by the next save", "ten minutes", "forty hours", 0, 0, NULL);
        sAnswer = answer;
        startOver();
        if (answer == 1) {
            check("the next start asks: the folder's", "forty hours", "forty hours", 1, 1, "ten minutes");
        } else if (answer == 0) {
            check("the next start asks: this device's", "ten minutes", "ten minutes", 1, 1, "forty hours");
        } else {
            check("the next start asks: no answer", "ten minutes", "forty hours", 1, 0, NULL);
            expect("it still waits", waits());
            startOver();
            check("... and asks again", "ten minutes", "forty hours", 1, 0, NULL);
            continue;
        }
        put(sHere, CARD, "played on", 920);
        portSettingsCloudPush(0);
        startOver();
        check("played on after the answer: goes there, nothing asked", "played on", "played on", 0, 1, NULL);
    }

    fresh("two");
    put(sHere, CARD, "one", 10);
    pick(0);
    check("an empty folder gets this device's", "one", "one", 0, 0, NULL);
    put(sHere, CARD, "two", 5); /* (this device's clock is behind: the date says older) */
    portSettingsCloudPush(0);
    check("a save here goes there, whatever its date", "two", "two", 0, 0, NULL);
    put(sThere, CARD, "three, elsewhere", 6);
    portSettingsCloudPush(0);
    check("another device's save there is no news to push over", "two", "three, elsewhere", 0, 0, NULL);
    startOver();
    check("only the folder's changed: it comes, this one kept", "three, elsewhere", "three, elsewhere", 0, 1, "two");
    put(sThere, CARD, "four, elsewhere", 8);
    put(sHere, CARD, "four, here", 90);
    portSettingsCloudPush(0);
    check("both played: this one's newer date replaces nothing", "four, here", "four, elsewhere", 0, 1, NULL);
    expect("it says that it waits", waits());
    sAnswer = 0;
    startOver();
    check("the next start asks", "four, here", "four, here", 1, 2, "four, elsewhere");
    put(sFolders[1], "x", "", 0);
    {
        char other[1000];
        snprintf(other, sizeof(other), "%s/USA/Card A", sFolders[1]);
        put(other, CARD, "somebody's", 400);
        snprintf(sThere, sizeof(sThere), "%s", other);
    }
    pick(1);
    sAnswer = -1;
    startOver();
    check("another folder's save is asked about, not brought", "four, here", "somebody's", 1, 2, NULL);

    fresh("first");
    put(sThere, CARD, "forty hours", 100);
    pick(0);
    startOver();
    check("a new device with no save gets the folder's", "forty hours", "forty hours", 0, 0, NULL);

    fresh("before");
    put(sHere, CARD, "same", 100);
    put(sThere, CARD, "same", 100);
    snprintf(sFolder, sizeof(sFolder), "%s", sFolders[0]); /* (0.7.0's sync: matched, and no list of it) */
    startOver();
    put(sHere, CARD, "played on", 120);
    portSettingsCloudPush(0);
    check("synced by an older release: goes on without a question", "played on", "played on", 0, 0, NULL);

    fresh("no-copy");
    put(sHere, CARD, "one", 10);
    pick(0);
    put(sThere, CARD, "two, elsewhere", 20);
    {
        char dir[800];
        snprintf(dir, sizeof(dir), "%s/Backups", sUser);
        SDL_SaveFile(dir, "", 0); /* (no copy can be kept there) */
    }
    startOver();
    check("no copy can be kept: nothing replaced", "one", "two, elsewhere", 0, 0, NULL);
    put(sHere, CARD, "one more", 30);
    sAnswer = 0;
    startOver();
    check("... nor in the folder, whatever the answer", "one more", "two, elsewhere", 1, 0, NULL);

    fresh("empty-there");
    put(sHere, CARD, "one", 10);
    pick(0);
    putCut(sThere, CARD, "", 20, 0); /* (a sync service still writing it) */
    startOver();
    check("a file not whole there yet", "one", "", 0, 0, NULL);

    fresh("cut-there");
    put(sHere, CARD, "one", 10);
    pick(0);
    putCut(sThere, CARD, "two, elsewhere", 20, 5000); /* (still arriving, or cut off) */
    startOver();
    check("a save cut short there isn't brought", "one", "two, elsewhere (cut)", 0, 0, NULL);
    expect("it says so", strstr(sStatus, "isn't all there yet") != NULL);
    put(sHere, CARD, "one more", 30);
    portSettingsCloudPush(0);
    check("... nor written over while it may still be arriving", "one more", "two, elsewhere (cut)", 0, 0, NULL);
    put(sThere, CARD, "two, elsewhere", 21);
    sAnswer = 1;
    startOver();
    check("it is there whole: asked", "two, elsewhere", "two, elsewhere", 1, 1, "one more");
    putCut(sThere, CARD, "three, elsewhere", 40, 5000);
    startOver();
    minutesLater(11);
    startOver();
    check("cut for good: no older save goes over it", "two, elsewhere", "three, elsewhere (cut)", 0, 1, NULL);
    put(sHere, CARD, "four", 50);
    portSettingsCloudPush(0);
    check("... this device's next save does, not blocked for good, and the cut one is kept", "four", "four", 0, 2,
          "three, elsewhere (cut)");
    put(sHere, CARD, "five", 60);
    portSettingsCloudPush(0);
    check("... and the one after", "five", "five", 0, 2, NULL);

    fresh("cut-here");
    put(sHere, CARD, "one", 10);
    pick(0);
    putCut(sHere, CARD, "two", 20, 5000); /* (0.7.1 brought one so) */
    portSettingsCloudPush(0);
    check("a save cut short here isn't sent", "two (cut)", "one", 0, 0, NULL);
    startOver();
    check("... the folder's whole one takes its place", "one", "one", 0, 1, NULL);
    putCut(sThere, CARD, "three", 30, 5000);
    SDL_RemovePath(join(sHere, CARD));
    startOver();
    check("none here, a cut one there: not brought", "(none)", "three (cut)", 0, 1, NULL);

    fresh("extra-copy");
    put(sHere, CARD, "one", 10);
    pick(0);
    put(sThere, STEM ".sync-conflict-20261214-101010-ABCDEFG.gci", "two", 20);
    put(sThere, STEM " (1).gci", "three", 20);
    put(sHere, STEM " (2).gci", "four", 20);
    startOver();
    check("a sync app's extra copy goes neither way", "one", "one", 0, 0, NULL);
    expect("... nor does it come", strcmp(get(sHere, STEM " (1).gci"), "(none)") == 0 &&
                                       strcmp(get(sHere, STEM ".sync-conflict-20261214-101010-ABCDEFG.gci"), "(none)") == 0 &&
                                       strcmp(get(sThere, STEM " (2).gci"), "(none)") == 0);

    fresh("icloud");
    {
        const PortSyncSide side = {NULL, pendingName, pendingTime, pendingRead, pendingWrite};
        PortSyncDone done;
        put(sHere, CARD, "one", 10);
        portSyncRun(&side, sUser, "USA", 1);
        done = portSyncRun(&side, sUser, "USA", 0);
        expect("a file iCloud still brings is never written over", sWrites == 0 && done.waiting == 1);
        check("... and nothing here changes", "one", "(none)", 0, 0, NULL);
    }
    {
        char dir[800];
        snprintf(dir, sizeof(dir), "%s/Backups", sUser);
        SDL_CreateDirectory(dir);
        put(dir, CARD " (2026-11-30 10.20.30)", "kept by 0.7.0", 1);
        /* (sync is off, or no folder can be reached: no sync runs, only what portSettingsLoad does at any start) */
        portSyncOlderKept(sUser);
        expect("a save iCloud's sync kept before is put where Restore lists it",
               strcmp(get(sKept, STEM " (sync folder) 2026-11-30 10.20.30.gci"), "kept by 0.7.0") == 0);
    }

    /* what both had when they last matched stands in a file another program holds as a save is made */
    fresh("held");
    put(sHere, CARD, "one", 10);
    pick(0);
    {
        Folder f = {"", NULL, 0};
        const PortSyncSide side = {&f, folderName, timeLetGo, folderRead, folderWrite};
        snprintf(f.dir, sizeof(f.dir), "%s", sThere);
        statePath(sHeldState, sizeof(sHeldState), sUser);
        hold(sHeldState);
        put(sHere, CARD, "two", 20);
        portSyncRun(&side, sUser, "USA", 0);
        check("the list held: nothing goes over the folder's", "two", "one", 0, 0, NULL);
        SDL_Delay(1100); /* (asked for again once a second) */
        portSettingsCloudPush(0);
        check("... and it wasn't written over: the next save goes there unasked", "two", "two", 0, 0, NULL);
    }

    fresh("many");
    put(sHere, CARD, "0", 1);
    pick(0);
    for (answer = 1; answer <= 24; answer++) {
        char text[20];
        snprintf(text, sizeof(text), "%d", answer);
        put(sThere, CARD, text, answer * 2);
        startOver();
    }
    check("the newest twenty are kept", "24", "24", 0, 20, "23");
    expect("the oldest went", kept("0") == 0);
    printf(sBad ? "%d wrong\n" : "save_sync_test: all well\n", sBad);
    return sBad != 0;
}
