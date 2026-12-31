/* A record that is there but can't be read for a moment (another program holds it) is never taken for none and written
 * over (port/file_write.h's portKeptOpen, port/record_file.h). Windows: a file opened by another handle that shares
 * nothing; elsewhere: chmod 000 (not as root). Run in a folder of its own:
 *   clang -Iport/include tests/port/kept_file_test.c port/src/common/file_pc.c port/src/common/file_write_pc.c \
 *         port/src/common/record_file_pc.c port/src/common/results_pc.c -o kept_file_test
 *   ./kept_file_test <empty folder>
 * The results screen's bests (results_pc.c) stand for every table read so: what was won while its file was held stays. */
#include "port/bg_write.h"
#include "port/file_pc.h"
#include "port/file_write.h"
#include "port/game_wait.h"
#include "port/record_file.h"
#include "port/results.h"
#include "port/results_data.h"
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <sys/stat.h>
#endif

/* (what file_write_pc.c asks of the rest of the port) */
unsigned long long portGameWaitBegin(void) { return 0; }
void portGameWaitEnd(unsigned long long begun, int kind, const char* what) { (void)begun, (void)kind, (void)what; }
void portBgReplaceSynced(const char* path, const char* data, size_t n) { portFileWriteAll(path, data, n); }

/* (and results_pc.c) */
static const char* sUser;
const char* portPracticeUserDir(void) { return sUser; }
int portReplayActive(void) { return 0; }

static int sFailed;
static void ok(int is, const char* what) {
    printf("%s: %s\n", is ? "ok" : "FAILED", what);
    sFailed += !is;
}

#ifdef _WIN32
static HANDLE sHand;
static void hold(const char* path) { sHand = CreateFileA(path, GENERIC_READ, 0, NULL, OPEN_EXISTING, 0, NULL); }
static void letGo(const char* path) { (void)path; CloseHandle(sHand); }
/* it opens, and nothing of it can be read */
static void lockBytes(const char* path) {
    OVERLAPPED o = {0};
    sHand = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
    LockFileEx(sHand, LOCKFILE_EXCLUSIVE_LOCK, 0, 0xFFFFFFFF, 0, &o);
}
#else
static void hold(const char* path) { chmod(path, 0); }
static void letGo(const char* path) { chmod(path, 0600); }
#endif

static void put(const char* path, const char* text) {
    FILE* f = portFopen(path, "wb");
    fwrite(text, 1, strlen(text), f);
    fclose(f);
}
static int has(const char* path, const char* text) {
    char all[512];
    FILE* f = portFopen(path, "rb");
    size_t n = f != NULL ? fread(all, 1, sizeof(all) - 1, f) : 0;
    if (f != NULL) {
        fclose(f);
    }
    all[n] = '\0';
    return strstr(all, text) != NULL;
}

/* a plain one, as courses.txt: read once, written whole from memory */
static char sPath[512];
static int sRead, sBest;
static void readBest(void) {
    FILE* f;
    if (sRead) {
        return;
    }
    if ((f = portKeptOpen(sPath, "r", &sRead)) != NULL) {
        if (fscanf(f, "best %d", &sBest) != 1) {
            sBest = 0;
        }
        fclose(f);
    }
}
static int writeBest(void) {
    FILE* f = portFileWriteOpen(sPath, "w");
    fprintf(f, "best %d\n", sBest);
    return portFileWriteClose(f, sPath);
}

/* a save file's, as the stats: read as the file is loaded, written as it is played */
static char sRecord[512];
static int sCount, sAgain;
static void add(FILE* f) {
    char line[64];
    int n;
    while (fgets(line, sizeof(line), f) != NULL) {
        if (sscanf(line, "count %d", &n) == 1) {
            sCount += n;
        }
    }
}
static void again(FILE* f, const char* path) {
    ok(strcmp(path, sRecord) == 0, "asked for again under its own name");
    add(f);
    sAgain++;
}
static int writeRecord(void) {
    FILE* f = portFileWriteOpen(sRecord, "w");
    fprintf(f, "name=Mario\ncount %d\n", sCount);
    return portRecordWriteClose(f, sRecord, 1);
}
static void loadRecord(void) {
    FILE* f;
    sCount = 0;
    if ((f = portRecordOpen(sRecord, "Mario", "test", NULL, 0, again)) != NULL) {
        add(f);
        fclose(f);
    }
}
static void aSecond(void) {
    int i;
    for (i = 0; i < 24; i++) {
        portFileWait(50);
        portRecordFrame();
    }
}

/* a run of mode finished in ms, with n coins; the best before it (0 none) */
static unsigned long long run(const char* mode, unsigned long long ms, int n) {
    portResultsBegin(mode, mode, PORT_RESULTS_WON, 0);
    portResultsTime(ms, PORT_RESULTS_AUTO);
    portResultsStatInt("Coins", n, 1);
    portResultsShow(PORT_RESULTS_IN_FIELD);
    return gPortResults.bestMs;
}

/* the bests of the results screen, their file held as they are first asked for */
static void bests(const char* dir) {
    char path[600];
    sUser = dir;
    snprintf(path, sizeof(path), "%s/Results", dir);
    portMkdir(path);
    snprintf(path, sizeof(path), "%s/Results/%s", dir, PORT_GAME_ID);
    portMkdir(path);
    snprintf(path, sizeof(path), "%s/Results/%s/bests.txt", dir, PORT_GAME_ID);
    put(path, "a|time=5000\na|stat:Coins=9\nb|time=5000\nc|time=700\n");
    hold(path);
    ok(run("a", 4000, 3) == 0 && run("b", 6000, 3) == 0 && run("d", 100, 1) == 0, "three runs while the bests are held");
    portFileWait(1100);
    ok(run("a", 9000, 1) == 4000, "asked for again, still held: the first run's time stands");
    letGo(path);
    portFileWait(1100);
    ok(run("a", 9000, 1) == 4000 && run("b", 9000, 1) == 5000 && run("c", 9000, 1) == 700 && run("d", 9000, 1) == 100,
       "read then: the better of both, and the others");
    ok(has(path, "a|time=4000") && has(path, "a|stat:Coins=9") && has(path, "b|time=5000") && has(path, "c|time=700") &&
           has(path, "d|time=100"),
       "and written so");
}

/* what couldn't be written: a save file's own as long as that file is played, the device's until it is written */
static int sFull, sFileAsked, sDeviceAsked;
static void fileOwes(void) {
    sFileAsked++;
    if (sFull) {
        portRecordOwed(fileOwes);
    }
}
static void deviceOwes(void) {
    sDeviceAsked++;
    if (sFull) {
        portRecordOwedDevice(deviceOwes);
    }
}
static void second(int file) {
    int i;
    for (i = 0; i < 60; i++) {
        portRecordOwedFrame(file);
    }
}
static void owed(void) {
    sFull = 1;
    portRecordOwed(fileOwes);
    portRecordOwedDevice(deviceOwes);
    second(1);
    ok(sFileAsked == 1 && sDeviceAsked == 1, "both asked again as a file is played");
    second(0);
    ok(sFileAsked == 1 && sDeviceAsked == 2, "at the title the device's alone");
    second(1);
    ok(sFileAsked == 2 && sDeviceAsked == 3, "and the file's isn't forgotten there");
    portRecordOwedLast();
    ok(sFileAsked == 3 && sDeviceAsked == 4, "another file loaded: both once more");
    second(1);
    ok(sFileAsked == 3 && sDeviceAsked == 5, "then the device's only: the file's never goes into the next one's");
    sFull = 0;
    portRecordOwedNow();
    second(1);
    ok(sFileAsked == 3 && sDeviceAsked == 6, "written as the game ends, and nothing owed any more");
}

int main(int argc, char** argv) {
    const char* dir = argc > 1 ? argv[1] : ".";
    char prev[600], damaged[600];
    FILE* f;
    int read, way;
    snprintf(sPath, sizeof(sPath), "%s/best.txt", dir);
    snprintf(sRecord, sizeof(sRecord), "%s/file1.txt", dir);
    snprintf(prev, sizeof(prev), "%s.prev", sRecord);
    snprintf(damaged, sizeof(damaged), "%s.damaged", sRecord);

    portRemove(sPath); /* (the last run's) */
    portRemove(sRecord);
    portRemove(prev);
    f = portKeptOpen(sPath, "r", &read);
    ok(f == NULL && read, "none there: read, and it may be begun");
    sBest = 5;
    ok(writeBest(), "begun");
    for (way = 0; way < (
#ifdef _WIN32
                            2
#else
                            1
#endif
                            );
         way++) {
        sRead = sBest = 0;
#ifdef _WIN32
        if (way == 1) {
            lockBytes(sPath);
        } else
#endif
        {
            hold(sPath);
        }
        readBest();
        ok(!sRead && sBest == 0, way ? "opened, but nothing of it to be read: not read" : "held: not read");
        letGo(sPath);
        sBest = 1;
        ok(!writeBest() && has(sPath, "best 5"), "let go before it was read again: not written over");
        portFileWait(1100);
        readBest();
        ok(sRead && sBest == 5, "read again, with what it had");
        ok(writeBest() && has(sPath, "best 5"), "and written as ever");
    }

    put(sRecord, "name=Mario\ncount 40\n");
    put(prev, "name=Mario\ncount 30\n");
    hold(sRecord);
    loadRecord();
    ok(sCount == 0 && portRecordHeld(sRecord), "a record held as its file is loaded: known to be there");
    letGo(sRecord);
    sCount += 2;
    ok(!writeRecord() && has(sRecord, "count 40") && has(prev, "count 30"), "neither it nor its backup written over");
    aSecond();
    ok(sAgain == 1 && sCount == 42, "read once it can be, with what was counted meanwhile");
    ok(writeRecord() && has(sRecord, "count 42") && has(prev, "count 40"), "written, the one before is its backup");
    ok(portPathKind(damaged) == 0, "never taken for a damaged one");

    portRemove(sRecord);
    hold(prev);
    loadRecord();
    ok(sCount == 0 && !writeRecord(), "gone, and its backup held: no new one begun");
    letGo(prev);
    aSecond();
    ok(sAgain == 2 && sCount == 40, "its backup read then");

    put(sRecord, "name=Mario\ncount 40\n");
    hold(sRecord);
    loadRecord();
    letGo(sRecord);
    portRecordSetAside(sRecord, "test"); /* (another new game in the slot) */
    sCount = 1;
    ok(writeRecord() && has(sRecord, "count 1"), "a new game's record begins all the same");
    aSecond();
    ok(sAgain == 2 && sCount == 1, "and never gets the old game's");
    bests(dir);
    owed();
    printf("kept_file_test: %d failed\n", sFailed);
    return sFailed != 0;
}
