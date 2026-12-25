/* save_sync_test: save sync through a folder (port/src/aurora/folder_sync_aurora.c, save_sync_aurora.c: the real files,
 * the picker and the question answered here), over the ways two devices' saves can meet: no save of another device is
 * ever replaced without a question or without a kept copy where Saves > Restore a backup lists it.
 * usage: save_sync_test <a folder for its files> */
#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>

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
const char* portTr(const char* english) { return english; }
const char* portSettingsUserPath(void) { return sUser; }
void portSettingsCloudPush(int wait) {
    (void)wait;
    if (sOn) {
        portCloudSync(sUser, "USA", 0);
    }
}

static void put(const char* dir, const char* name, const char* text, int minutes) {
    char file[1500];
    struct utimbuf t;
    snprintf(file, sizeof(file), "%s/%s", dir, name);
    SDL_SaveFile(file, text, strlen(text));
    t.actime = t.modtime = 1700000000 + minutes * 60;
    utime(file, &t);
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
    snprintf(out[at], sizeof(out[at]), "%s", text != NULL ? text : "(none)");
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
    put(sThere, CARD, "", 20); /* (a sync service still writing it) */
    startOver();
    check("a file not whole there yet", "one", "", 0, 0, NULL);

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
