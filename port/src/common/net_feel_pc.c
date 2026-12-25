/* How online play feels, recorded: the file and its switch (port/include/port/net_feel.h). The numbers are
 * net_feel_core_pc.c's, what they are taken from statesync_feel_pc.inc's. */
#include "port/net_feel.h"
#include "port/build_id.h"
#include "port/online_switch.h"
#include "port/settings.h"
#include "port/statesync.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#ifdef _WIN32
#include <windows.h>
#else
#include <dirent.h>
#include <pthread.h>
#endif
#include "port/bg_write.h"
#include "port/file_pc.h"

#define FEEL_FOLDER "online_recordings"
#define FEEL_KEEP 10
#define FEEL_NAME 40
#define FEEL_LIST 256

static PortNetFeel sFeel;
static char sPath[1100]; /* the file under way, "" none. Its bytes go through the writer thread (port/bg_write.h): the
                            game's own never waits for the disk because of it */
static volatile int sAny = -1; /* there is a recording: -1 not looked yet, -2 being looked for */
static int sSelf, sHost;

int portNetFeelDefault(void) {
    return strstr(portBuildVersion(), "playtest") != NULL;
}

/* the version as a number: 0.7.1 is 701 */
static int buildNumber(void) {
    int a = 0, b = 0, c = 0;
    if (sscanf(portBuildVersion(), "%d.%d.%d", &a, &b, &c) < 2 || a < 0 || a > 99 || b < 0 || b > 99 || c < 0 || c > 99) {
        return 0;
    }
    return a * 10000 + b * 100 + c;
}

const char* portNetFeelFolder(void) {
    static char sFolder[1024];
    const char* user = portSettingsUserPath();
    const size_t n = user != NULL ? strlen(user) : 0;
    const char* slash = n > 0 && (user[n - 1] == '/' || user[n - 1] == '\\') ? "" : "/";
    snprintf(sFolder, sizeof(sFolder), "%s%s%s", n > 0 ? user : ".", slash, FEEL_FOLDER);
    return sFolder; /* (made by the writer with the first file) */
}

/* one of ours: <8 digits>-<6 digits>-p<digit>.txt (nothing else in the folder is ever touched) */
static int oursName(const char* n) {
    int i;
    if (strlen(n) != 22 || n[8] != '-' || strncmp(n + 15, "-p", 2) != 0 || !isdigit((unsigned char)n[17]) ||
        strcmp(n + 18, ".txt") != 0) {
        return 0;
    }
    for (i = 0; i < 15; i++) {
        if (i != 8 && !isdigit((unsigned char)n[i])) {
            return 0;
        }
    }
    return 1;
}

static int byName(const void* a, const void* b) {
    return strcmp((const char*)a, (const char*)b);
}

/* our files there, the oldest first (the name begins with the time) */
static int listFiles(const char* folder, char (*out)[FEEL_NAME]) {
    int n = 0;
#ifdef _WIN32
    /* (the wide calls: an account named "José" is in the path) */
    char find[1100], name[FEEL_NAME];
    wchar_t w[1100];
    WIN32_FIND_DATAW d;
    HANDLE h;
    snprintf(find, sizeof(find), "%s/*.txt", folder);
    if (MultiByteToWideChar(CP_UTF8, 0, find, -1, w, 1100) > 0 && (h = FindFirstFileW(w, &d)) != INVALID_HANDLE_VALUE) {
        do {
            if (n < FEEL_LIST && WideCharToMultiByte(CP_UTF8, 0, d.cFileName, -1, name, sizeof(name), NULL, NULL) > 0 &&
                oursName(name)) {
                snprintf(out[n++], FEEL_NAME, "%s", name);
            }
        } while (FindNextFileW(h, &d));
        FindClose(h);
    }
#else
    DIR* dir = opendir(folder);
    struct dirent* e;
    while (dir != NULL && (e = readdir(dir)) != NULL) {
        if (n < FEEL_LIST && oursName(e->d_name)) {
            snprintf(out[n++], FEEL_NAME, "%s", e->d_name);
        }
    }
    if (dir != NULL) {
        closedir(dir);
    }
#endif
    qsort(out, (size_t)n, FEEL_NAME, byName);
    return n;
}

const char* portNetFeelNewest(void) {
    static char sNewest[1100], sNames[FEEL_LIST][FEEL_NAME];
    int n;
    portBgFlush();
    n = listFiles(portNetFeelFolder(), sNames);
    sNewest[0] = '\0';
    if (n > 0) {
        snprintf(sNewest, sizeof(sNewest), "%s/%s", portNetFeelFolder(), sNames[n - 1]);
    }
    return sNewest;
}

/* the folder looked through on a thread of its own, the oldest removed: the ones of keep, and any there at all */
typedef struct {
    int keep;
    char folder[1024];
} Tidy;

static void tidy(Tidy* t) {
    char(*names)[FEEL_NAME] = malloc(FEEL_LIST * sizeof(*names));
    if (names != NULL) {
        const int n = listFiles(t->folder, names);
        int i;
        for (i = 0; i < n - t->keep; i++) {
            char path[1100];
            snprintf(path, sizeof(path), "%s/%s", t->folder, names[i]);
            portRemove(path);
        }
        if (sAny != 1) {
            sAny = n > 0;
        }
    }
    free(names);
    free(t);
}

#ifdef _WIN32
static DWORD WINAPI tidyThread(void* t) {
    tidy((Tidy*)t);
    return 0;
}
#else
static void* tidyThread(void* t) {
    tidy((Tidy*)t);
    return NULL;
}
#endif

static void tidyStart(int keep) {
    Tidy* t = malloc(sizeof(*t));
    if (t == NULL) {
        return;
    }
    t->keep = keep;
    snprintf(t->folder, sizeof(t->folder), "%s", portNetFeelFolder());
    {
#ifdef _WIN32
        HANDLE h = CreateThread(NULL, 0, tidyThread, t, 0, NULL);
        if (h != NULL) {
            CloseHandle(h);
            return;
        }
#else
        pthread_t th;
        if (pthread_create(&th, NULL, tidyThread, t) == 0) {
            pthread_detach(th);
            return;
        }
#endif
    }
    free(t); /* (no thread to be had: the old ones stay a session longer) */
}

int portNetFeelAny(void) {
    if (sAny == -1) {
        sAny = -2;
        tidyStart(FEEL_LIST);
    }
    return sAny == 1;
}

static int feelWrite(void* user, const char* data, size_t len) {
    (void)user;
    portBgAppend(sPath, data, len);
    return 1;
}

static void feelAtExit(void) {
    portNetFeelEnd();
    portBgFlush();
}

PortNetFeel* portNetFeel(void) {
    return sPath[0] != '\0' && sFeel.on ? &sFeel : NULL;
}

void portNetFeelEnd(void) {
    if (sPath[0] != '\0') {
        portNetFeelStop(&sFeel, ssNetMs());
        sPath[0] = '\0';
        ssLog("feel: the recording is closed (%u lines)", (unsigned)sFeel.linesN);
    }
    sSelf = 0;
}

PortNetFeel* portNetFeelGo(int self, int host) {
    if (!portOnl(PORT_ONL_SEE)) {
        if (sPath[0] != '\0') {
            portNetFeelEnd(); /* (turned off under way) */
        }
        return NULL;
    }
    if (self < 1 || self > PORT_FEEL_PLAYERS) {
        return NULL;
    }
    if (sPath[0] != '\0' && (self != sSelf || (host != 0) != sHost)) {
        portNetFeelEnd(); /* (another number, or the room was handed on: another point of view) */
    }
    if (sPath[0] == '\0') {
        static int sAtExit;
        const time_t t = time(NULL);
        const struct tm* tm = localtime(&t);
        if (tm == NULL) {
            return NULL;
        }
        tidyStart(FEEL_KEEP - 1);
        snprintf(sPath, sizeof(sPath), "%s/%04d%02d%02d-%02d%02d%02d-p%d.txt", portNetFeelFolder(),
                 (tm->tm_year + 1900) % 10000, tm->tm_mon + 1, tm->tm_mday, tm->tm_hour, tm->tm_min, tm->tm_sec, self);
        sSelf = self;
        sHost = host != 0;
        sAny = 1;
        portNetFeelStart(&sFeel, ssNetMs(), self, host, buildNumber(), 0, feelWrite, NULL);
        if (!sAtExit) {
            sAtExit = 1;
            atexit(feelAtExit);
        }
        ssLog("feel: recording how this session feels (numbers only, on this device)");
    }
    return portNetFeel();
}

void portNetFeelDone(void) {
    portNetFeelTick(portNetFeel(), ssNetMs());
}
