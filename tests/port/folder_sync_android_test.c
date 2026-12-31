/* folder_sync_android_test: Android's save sync through a folder (port/android/native/folder_sync_android.c with
 * port/src/aurora/save_sync_aurora.c, the real files), its document provider made up here over a folder: one that keeps
 * no source's time, cuts a write short, touches a copy's time. What a phone's save meets there is never written over
 * without a question, and no save here waits for good.
 * usage: folder_sync_android_test <a folder for its files> */
#include <SDL3/SDL.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/types.h>
#include <time.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <sys/utime.h>
#include <windows.h>
#else
#include <sys/stat.h>
#include <utime.h>
#endif
#include <jni.h>
#include "port/gci_check.h"

static int sAsked, sAnswer; /* the question's times, and its answer: 1 the folder's, 0 here */
static bool testBox(const SDL_MessageBoxData* box, int* button) {
    (void)box;
    sAsked++;
    *button = sAnswer;
    return true;
}
#define SDL_ShowMessageBox(box, button) testBox(box, button)
void* SDL_GetAndroidJNIEnv(void);
void* SDL_GetAndroidActivity(void);
#include "../../port/src/aurora/save_sync_aurora.c"
#ifndef __ANDROID__
#define __ANDROID__ 1
#endif
#include "../../port/android/native/folder_sync_android.c"

#define CARD "01-G8ME-mariost_save_file.gci"
#define WHOLE (PORT_GCI_HEADER + 2 * PORT_GCI_BLOCK)
static char sRoot[600], sUser[700], sHere[900], sThere[900];
static char sPick[900]; /* a folder picked, not taken yet */
static int sBad, sOn, sCutWrites;
static long long sClock; /* the provider's time of the next copy written, in s */

int portOffscreen(void) { return 0; }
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

/* --- TtydActivity's methods: a tree URI is "content://" and a folder's path --- */
static const char* at(const char* uri) { return uri + strlen("content://"); }
static void touch(const char* file, long long s) {
    struct utimbuf t;
    t.actime = t.modtime = (time_t)s;
    utime(file, &t);
}
static char* syncList(const char* tree, const char* dir) {
    char folder[1200];
    char** names;
    static char out[8000];
    size_t n = 0;
    int i, count = 0;
    snprintf(folder, sizeof(folder), "%s/%s", at(tree), dir);
    SDL_CreateDirectory(folder);
    out[0] = '\0';
    names = SDL_GlobDirectory(folder, "*", 0, &count);
    for (i = 0; names != NULL && i < count; i++) {
        SDL_PathInfo info;
        char file[1500];
        snprintf(file, sizeof(file), "%s/%s", folder, names[i]);
        SDL_GetPathInfo(file, &info);
        n += (size_t)snprintf(out + n, sizeof(out) - n, "%s\tcontent://%s\t%lld\t%lld\n", names[i], file,
                              (long long)(info.modify_time / 1000000), (long long)info.size);
    }
    SDL_free(names);
    return out;
}
static long long syncWrite(const char* tree, const char* dir, const char* name, const char* from) {
    char file[1500];
    size_t n = 0;
    void* data = SDL_LoadFile(from, &n);
    snprintf(file, sizeof(file), "%s/%s/%s", at(tree), dir, name);
    SDL_SaveFile(file, data, sCutWrites ? n / 2 : n);
    SDL_free(data);
    touch(file, ++sClock);
    return sCutWrites ? -1 : sClock * 1000; /* (its size asked for after the write: TtydActivity.syncWrite) */
}

static int sJniClass;
static jclass jClass(JNIEnv* e, jobject o) { (void)e, (void)o; return &sJniClass; }
static void jDelete(JNIEnv* e, jobject o) { (void)e, (void)o; }
static const char* jChars(JNIEnv* e, jstring s, void* copy) { (void)e, (void)copy; return (const char*)s; }
static void jRelease(JNIEnv* e, jstring s, const char* c) { (void)e, (void)s, (void)c; }
static jmethodID jMethod(JNIEnv* e, jclass c, const char* name, const char* sig) { (void)e, (void)c, (void)sig; return (void*)name; }
static unsigned char jCheck(JNIEnv* e) { (void)e; return 0; }
static void jClear(JNIEnv* e) { (void)e; }
static jstring jNew(JNIEnv* e, const char* s) { (void)e; return (void*)s; }
static jobject jObject(JNIEnv* e, jclass c, jmethodID m, ...) {
    static char picked[900];
    va_list a;
    const char *tree, *dir;
    (void)e, (void)c;
    if (strcmp((const char*)m, "pickedSyncTree") == 0) {
        snprintf(picked, sizeof(picked), "%s", sPick);
        sPick[0] = '\0';
        return picked[0] != '\0' ? picked : NULL;
    }
    va_start(a, m);
    tree = va_arg(a, const char*);
    dir = va_arg(a, const char*);
    va_end(a);
    return syncList(tree, dir);
}
static int jInt(JNIEnv* e, jclass c, jmethodID m, ...) {
    va_list a;
    const char *uri, *to;
    (void)e, (void)c;
    va_start(a, m);
    uri = va_arg(a, const char*);
    to = va_arg(a, const char*);
    va_end(a);
    return strcmp((const char*)m, "syncRead") == 0 && SDL_CopyFile(at(uri), to);
}
static long long jLong(JNIEnv* e, jclass c, jmethodID m, ...) {
    va_list a;
    const char* s[4];
    int i;
    (void)e, (void)c, (void)m;
    va_start(a, m);
    for (i = 0; i < 4; i++) {
        s[i] = va_arg(a, const char*);
    }
    va_end(a);
    return syncWrite(s[0], s[1], s[2], s[3]);
}
static const struct TestJni kJni = {jClass, jDelete, jChars, jRelease, jMethod, jCheck, jClear, jNew, jObject, jInt, jLong};
static JNIEnv sEnv = &kJni;
void* SDL_GetAndroidJNIEnv(void) { return &sEnv; }
void* SDL_GetAndroidActivity(void) { return &sEnv; }

/* --- the saves: card files with a text in them --- */
static const char* file(const char* dir) {
    static char out[2][1500];
    static int k;
    k ^= 1;
    snprintf(out[k], sizeof(out[k]), "%s/%s", dir, CARD);
    return out[k];
}
static void put(const char* dir, const char* text) {
    static char data[WHOLE];
    memset(data, 0, sizeof(data));
    memcpy(data, "G8ME01", 6);
    memcpy(data + 8, "mariost_save_file", 17);
    data[0x39] = 2;
    snprintf(data + PORT_GCI_HEADER, 200, "%s", text);
    SDL_SaveFile(file(dir), data, sizeof(data));
    touch(file(dir), ++sClock);
}
static const char* get(const char* dir) {
    static char out[2][200];
    static int k;
    size_t n = 0;
    char* text = (char*)SDL_LoadFile(file(dir), &n);
    k ^= 1;
    snprintf(out[k], sizeof(out[k]), "%s%s", text == NULL ? "(none)" : n > PORT_GCI_HEADER ? text + PORT_GCI_HEADER : "",
             text != NULL && n != WHOLE ? " (cut)" : "");
    SDL_free(text);
    return out[k];
}
static int kept(void) {
    char dir[900];
    int n = 0;
    snprintf(dir, sizeof(dir), "%s/Backups/USA", sUser);
    SDL_free(SDL_GlobDirectory(dir, "* (sync folder) *.gci", 0, &n));
    return n;
}
static void check(const char* what, const char* here, const char* there, int asked, int keptAll) {
    if (strcmp(get(sHere), here) != 0 || strcmp(get(sThere), there) != 0 || sAsked != asked || kept() != keptAll) {
        printf("FAILED %s: here '%s' (should be '%s'), folder '%s' ('%s'), asked %d (%d), kept %d (%d)\n", what, get(sHere),
               here, get(sThere), there, sAsked, asked, kept(), keptAll);
        sBad++;
    } else {
        printf("well: %s\n", what);
    }
    sAsked = 0;
}
/* the save here can be read and not replaced (hold 1), or neither (2); 0 let go */
static void hold(int how) {
#ifdef _WIN32
    static HANDLE h = INVALID_HANDLE_VALUE;
    if (h != INVALID_HANDLE_VALUE) {
        CloseHandle(h);
        h = INVALID_HANDLE_VALUE;
    }
    if (how) {
        h = CreateFileA(file(sHere), GENERIC_READ, how == 1 ? FILE_SHARE_READ : 0, NULL, OPEN_EXISTING, 0, NULL);
    }
#else
    chmod(sHere, how == 1 ? 0500 : 0700);
    chmod(file(sHere), how == 2 ? 0 : 0600);
#endif
}
/* a phone with the save here, a folder of its own picked: both have it */
static void fresh(const char* name, const char* here) {
    char folder[800];
    snprintf(sUser, sizeof(sUser), "%s/%s/user", sRoot, name);
    snprintf(sHere, sizeof(sHere), "%s/USA/Card A", sUser);
    snprintf(folder, sizeof(folder), "%s/%s/sync", sRoot, name);
    snprintf(sThere, sizeof(sThere), "%s/USA/Card A", folder);
    SDL_CreateDirectory(sHere);
    SDL_CreateDirectory(sThere);
    sTree[0] = sStatus[0] = '\0';
    sRead = 1;
    sOn = 1;
    sStateCount = sAsked = sCutWrites = 0;
    sAnswer = 1;
    put(sHere, here);
    snprintf(sPick, sizeof(sPick), "content://%s", folder);
    portCloudStatus(); /* (the page's next frame takes the answer) */
}
static void startOver(void) {
    portCloudSync(sUser, "USA", 1);
    portSettingsCloudPush(0);
}
static void save(const char* text) {
    put(sHere, text);
    portSettingsCloudPush(0);
}

int main(int argc, char** argv) {
    if (argc < 2) {
        return 2;
    }
    sClock = (long long)time(NULL) - 100000;
    snprintf(sRoot, sizeof(sRoot), "%s/%lld", argv[1], (long long)time(NULL));

    fresh("two", "one");
    check("the folder picked gets this phone's save", "one", "one", 0, 0);
    save("two");
    check("... and the next", "two", "two", 0, 0);
    put(sThere, "three, elsewhere");
    startOver();
    check("another device's newer save: asked, then here", "three, elsewhere", "three, elsewhere", 1, 1);
    put(sThere, "four, elsewhere");
    sAnswer = 0;
    startOver();
    check("... or this phone's for both, the folder's kept", "three, elsewhere", "three, elsewhere", 1, 2);
    save("five");
    check("played on: goes there", "five", "five", 0, 2);

    fresh("not in place", "one");
    put(sThere, "two, elsewhere");
    hold(1);
    startOver();
    hold(0);
    check("the folder's save can't be put in place", "one", "two, elsewhere", 1, 1);
    save("one more");
    check("... the next save here goes over no newer one", "one more", "two, elsewhere", 0, 1);
    startOver();
    check("... and the next start asks again", "two, elsewhere", "two, elsewhere", 1, 2);

    fresh("time only", "one");
    touch(file(sThere), sClock += 50); /* (the provider synced it again) */
    save("two");
    if (strcmp(get(sThere), "two") != 0) {
        startOver();
        save("two");
    }
    check("only the folder copy's time changed: this phone's save goes there", "two", "two", 0, 0);

    fresh("unreadable", "one");
    put(sThere, "two, elsewhere");
    hold(2);
    startOver();
    hold(0);
    check("the save here can't be read: not taken for none", "one", "two, elsewhere", 0, 0);

    fresh("cut write", "one");
    sCutWrites = 1;
    save("two");
    check("a write cut short", "two", "two (cut)", 0, 0);
    sCutWrites = 0;
    save("three");
    check("... the next one is whole, not waiting for good", "three", "three", 0, 0);

    fresh("not to keep", "one");
    {
        char before[sizeof(sTree)], stored[1024] = "";
        char* text;
        size_t n = 0;
        snprintf(before, sizeof(before), "%s", sTree);
        snprintf(sPick, sizeof(sPick), "-"); /* (another folder picked, Android giving no lasting access to it) */
        portCloudStatus();
        snprintf(stored, sizeof(stored), "%s/sync_folder.txt", sUser);
        text = (char*)SDL_LoadFile(stored, &n);
        if (strcmp(sTree, before) != 0 || text == NULL || strcmp(text, before) != 0 ||
            strstr(portCloudStatus(), "choose another") == NULL || !portCloudPickRefused()) {
            printf("FAILED a folder that can't be kept: the folder is '%s', kept '%s', said '%s'\n", sTree,
                   text != NULL ? text : "(none)", portCloudStatus());
            sBad++;
        }
        SDL_free(text);
    }
    save("two");
    check("a folder that can't be kept isn't taken: the one there was goes on", "two", "two", 0, 0);

    fresh("cut there", "one");
    sCutWrites = 1;
    {
        char tree[900];
        put(sThere, "two, elsewhere");
        snprintf(tree, sizeof(tree), "%s/%s", sRoot, "cut there/sync");
        SDL_CopyFile(file(sThere), "folder_sync_cut.tmp");
        snprintf(sPick, sizeof(sPick), "content://%s", tree);
        syncWrite(sPick, "USA/Card A", CARD, "folder_sync_cut.tmp");
        SDL_RemovePath("folder_sync_cut.tmp");
        sPick[0] = '\0';
    }
    sCutWrites = 0;
    startOver();
    check("a save not all there yet isn't brought", "one", "two, elsewhere (cut)", 0, 0);

    fresh("another folder", "one");
    {
        char folder[900];
        snprintf(folder, sizeof(folder), "%s/another folder/sync2", sRoot);
        snprintf(sThere, sizeof(sThere), "%s/USA/Card A", folder);
        SDL_CreateDirectory(sThere);
        put(sThere, "somebody's");
        snprintf(sPick, sizeof(sPick), "content://%s", folder);
        portCloudStatus();
    }
    save("two");
    check("another folder's save is never written over", "two", "somebody's", 0, 0);
    sAnswer = 0;
    startOver();
    check("... the next start asks", "two", "two", 1, 1);
    printf(sBad ? "%d wrong\n" : "folder_sync_android_test: all well\n", sBad);
    return sBad != 0;
}
