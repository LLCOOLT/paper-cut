/* The freeze watch (port/include/port/platform.h, crash_pc.c): a main thread that draws no frame for a while leaves
 * every thread's stack in the report's file, runs on untouched, and the file is then only a note (freeze_report.txt):
 * a crash's report is still written over a clean place, and nothing is said of a pause or a box waiting for the player.
 * A freeze the player quits after is a note too, one that ends in a crash leaves the crash's report beside the note, and
 * RecompLauncher's setup step, which draws nothing, is never watched.
 * The real crash_pc.c and crash_thread_pc.c; the test's own process, $TTYD_FREEZE_WATCH at one second. */
#include "port/platform.h"
#include "port/file_pc.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <pthread.h>
#include <unistd.h>
#endif

#define REPORT "freeze_watch_test_crash.txt"

static int sPaused;
static volatile int sWorkerOn;

/* what crash_pc.c asks of the rest of the program */
int gPortLowAddresses;
const char* portBuildVersion(void) {
    return "test";
}
BOOL portIsPaused(void) {
    return sPaused;
}
int portLowAddressesAslrOff(void) {
    return 0;
}
unsigned long long portLowAddressesReservedMiB(void) {
    return 0;
}
void portLogPipeDrain(int ms) {
    (void)ms;
}
void portLogPipeSettle(int ms) {
    (void)ms;
}
void portTestFlush(void) {}
int portEmulateIntDivide(unsigned long long* rax, unsigned long long* rdx, unsigned long long* rip, int overflow) {
    (void)rax, (void)rdx, (void)rip, (void)overflow;
    return 0;
}
unsigned long long ssNetMs(void) {
#ifdef _WIN32
    return GetTickCount64();
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (unsigned long long)ts.tv_sec * 1000 + (unsigned long long)ts.tv_nsec / 1000000;
#endif
}

static void nap(int ms) {
#ifdef _WIN32
    Sleep((DWORD)ms);
#else
    struct timespec ts = {ms / 1000, (long)(ms % 1000) * 1000000};
    nanosleep(&ts, NULL);
#endif
}

#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            printf("freeze_watch_test: line %d: %s\n", __LINE__, #c);                                                  \
            exit(1);                                                                                                   \
        }                                                                                                              \
    } while (0)

static char* fileText(const char* path) {
    static char text[1 << 20];
    FILE* f = fopen(path, "rb");
    size_t n;
    if (f == NULL) {
        return NULL;
    }
    n = fread(text, 1, sizeof(text) - 1, f);
    fclose(f);
    text[n] = '\0';
    return text;
}

/* the main thread stuck, at work, until the report is written (a minute at most: a busy machine); its stack must be whole
 * after it was held and read */
__attribute__((noinline)) static unsigned stuckHere(void) {
    volatile unsigned long long sum = 0;
    unsigned block[512];
    const unsigned long long from = ssNetMs();
    unsigned long long look = from + 3000;
    unsigned i, bad = 0;
    for (i = 0; i < 512; i++) {
        block[i] = i * 2654435761u;
    }
    for (;;) {
        char* p = (char*)malloc(64); /* (in and out of the heap's lock all the while) */
        sum += (uintptr_t)p;
        free(p);
        if (ssNetMs() >= look) {
            const char* text = fileText(REPORT);
            look = ssNetMs() + 500;
            if ((text != NULL && strstr(text, "thread") != NULL && strstr(text, "\n\nlast log") != NULL) ||
                look > from + 60000) {
                break;
            }
        }
    }
    for (i = 0; i < 512; i++) {
        bad += block[i] != i * 2654435761u;
    }
    return bad;
}

__attribute__((noinline)) static void otherThreadHere(void) {
    sWorkerOn = 1;
    while (sWorkerOn) {
        nap(20);
    }
}

#ifdef _WIN32
static DWORD WINAPI worker(void* arg) {
    (void)arg;
    portCrashThreadInit();
    otherThreadHere();
    return 0;
}
#else
static void* worker(void* arg) {
    (void)arg;
    portCrashThreadInit();
    otherThreadHere();
    return NULL;
}
#endif

static void frames(int n) {
    while (n-- > 0) {
        portWatchdogFrame();
        nap(50);
    }
}

static void setEnv(const char* name, const char* value) {
#ifdef _WIN32
    _putenv_s(name, value); /* ("": gone) */
#else
    if (value[0] != '\0') {
        setenv(name, value, 1);
    } else {
        unsetenv(name);
    }
#endif
}

/* the watch's next question (gpu_lost.h: a graphics driver that never comes back): each second from its report on */
static volatile int sAsked, sEndIt;
static void asked(int secs, int watchSecs) {
    sAsked++;
    if (sEndIt && secs >= 3 * watchSecs) {
        portCrashEndStuck();
    }
}

/* this program again, frozen, and then "quit" or "crash", or ended by the watch ("hung"; a run of its own: all end it) */
static int endsWith(const char* how) {
    portCrashSetReportPath("./" REPORT);
    portCrashInit();
    portWatchdogFrame();
    portCrashLogLine("a line of the log");
    if (stuckHere() != 0) {
        return 1;
    }
    nap(300); /* (the report's file closed) */
    if (strcmp(how, "hung") == 0) {
        sEndIt = 1;
        portFreezeWatchNext(asked);
        nap(20000); /* (no frame any more) */
        return 1;
    }
    if (strcmp(how, "crash") == 0) {
#ifdef _WIN32
        _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#endif
        abort();
    }
    portCrashQuitStarted();
    return 0;
}

static int endRun(const char* self, const char* how) {
    char line[1200];
    int code;
    snprintf(line, sizeof(line), "\"%s\" %s", self, how);
    fflush(stdout);
    code = system(line);
    if (code != 0 && strcmp(how, "quit") == 0) {
        printf("freeze_watch_test: its own run '%s' failed\n", how);
        exit(1);
    }
    return code > 255 ? code >> 8 : code; /* (system's: the status itself on Windows) */
}

int main(int argc, char** argv) {
    char* text;
    int named, tries;
    setvbuf(stdout, NULL, _IONBF, 0);
    if (argc > 1) {
        return endsWith(argv[1]);
    }
    setEnv("TTYD_FREEZE_WATCH", "1");
    setEnv("TTYD_WATCHDOG", "");
#ifdef _WIN32
    CloseHandle(CreateThread(NULL, 0, worker, NULL, 0, NULL));
#else
    {
        pthread_t thread;
        pthread_create(&thread, NULL, worker, NULL);
    }
#endif
    remove(REPORT);
    remove("freeze_report.txt");
    portCrashSetReportPath("./" REPORT);
    /* the setup step: no frame for as long as it works, and nothing to tell */
    setEnv("TTYD_PREPARE", "1");
    portCrashInit();
    nap(3500);
    CHECK(fileText(REPORT) == NULL);
    setEnv("TTYD_PREPARE", "");
    portCrashInit();
    while (!sWorkerOn) {
        nap(10);
    }
    portFreezeWatchNext(asked);
    /* frames, a pause and a question to the player: nothing */
    frames(30);
    sPaused = 1;
    nap(2500);
    sPaused = 0;
    frames(2);
    portFreezeWatchHold(1);
    nap(2500);
    portFreezeWatchHold(0);
    frames(2);
    portFreezeWatchAway(1);
    nap(2500);
    portFreezeWatchAway(0);
    frames(2);
    CHECK(fileText(REPORT) == NULL && sAsked == 0);
    /* stuck: said where, of each thread, and nothing is hurt */
    portCrashLogLine("a line of the log"); /* (the report's last part) */
    CHECK(stuckHere() == 0);
    text = fileText(REPORT);
    CHECK(text != NULL);
    CHECK(strstr(text, "*** freeze: no frame for") != NULL);
    for (tries = 0; tries < 50 && sAsked == 0; tries++) {
        nap(100);
    }
    CHECK(sAsked > 0); /* (what is stuck looked at from here on) */
    named = strstr(text, "+0x") != NULL && strstr(text, "main+0x") != NULL; /* (no symbols on this machine: offsets) */
    CHECK(!named || (strstr(text, "stuckHere") != NULL && strstr(text, "otherThreadHere") != NULL));
    /* on again: a note, no crash report for the next start */
    frames(40);
    CHECK(fileText(REPORT) == NULL);
    text = fileText("freeze_report.txt");
    CHECK(text != NULL && strstr(text, "main thread:") != NULL);
    /* and the next one is written too; a restart that is the way out of it (no frame came since): a note before the program
       started looks for a crash's */
    remove("freeze_report.txt");
    CHECK(stuckHere() == 0);
    CHECK(fileText(REPORT) != NULL);
    for (tries = 0; tries < 50 && fileText(REPORT) != NULL; tries++) {
        nap(100); /* (its last lines, on the watch's own thread) */
        portFreezeReportAside();
    }
    CHECK(fileText(REPORT) == NULL && fileText("freeze_report.txt") != NULL);
    frames(40);
    CHECK(fileText(REPORT) == NULL);
    remove("freeze_report.txt");
    /* quit as soon as it goes on: a note, and the next start says nothing of a crash */
    endRun(argv[0], "quit");
    CHECK(fileText(REPORT) == NULL);
    text = fileText("freeze_report.txt");
    CHECK(text != NULL && strstr(text, "*** freeze: no frame for") != NULL);
    remove("freeze_report.txt");
    /* it crashes after all: the crash's own report, the freeze's beside it */
    endRun(argv[0], "crash");
    text = fileText(REPORT);
    CHECK(text != NULL && strstr(text, "*** crash: abort()") != NULL && strstr(text, "*** freeze:") == NULL);
    text = fileText("freeze_report.txt");
    CHECK(text != NULL && strstr(text, "*** freeze: no frame for") != NULL);
    remove(REPORT);
    remove("freeze_report.txt");
    /* ended by the watch: at once, its status told, the freeze's stacks where the next start looks */
    CHECK(endRun(argv[0], "hung") == 4);
    text = fileText(REPORT);
    CHECK(text != NULL && strstr(text, "*** freeze: no frame for") != NULL && fileText("freeze_report.txt") == NULL);
    remove(REPORT);
    sWorkerOn = 0;
    printf("freeze_watch_test: ok%s\n", named ? "" : " (no symbols: offsets only)");
    return 0;
}
