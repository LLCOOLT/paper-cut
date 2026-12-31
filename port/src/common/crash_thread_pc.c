/* portCrashThreadInit (port/include/port/platform.h): the crash handler's
 * alternate signal stack for a thread the port starts. sigaltstack is per
 * thread and portCrashInit gives the main thread its own; without one, a
 * stack overflow on another thread (the game's OS threads, os_thread_pc.c;
 * work in portDetach's threads) ran the handler on the overflowed stack and
 * died with no report. Freed when the thread ends. Windows has no such
 * stack: a stack kept back for the handler instead (SetThreadStackGuarantee).
 * Elsewhere the same call puts the thread on a list, for as long as it runs: a
 * freeze's report asks each for its stack (crash_pc.c; Windows can list them). */
#include "port/platform.h"

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
/* Windows: the handler runs on the faulting thread's own stack; a stack overflow leaves it only the guard page
   unless the thread keeps some back, as the main thread does (crash_pc.c's portCrashInit): with none, the
   filter faulted again and the process ended with no report */
void portCrashThreadInit(void) {
    ULONG guarantee = 64 * 1024;
    SetThreadStackGuarantee(&guarantee);
}
#elif defined(__EMSCRIPTEN__)
void portCrashThreadInit(void) {
}
#else
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ALT_STACK_SIZE (128 * 1024)

#define THREADS 64
static pthread_mutex_t sListLock = PTHREAD_MUTEX_INITIALIZER;
static pthread_t sList[THREADS];
static int sListed[THREADS];

static void list(int on) {
    const pthread_t me = pthread_self();
    int i, at = -1;
    pthread_mutex_lock(&sListLock);
    for (i = 0; i < THREADS; i++) {
        if (sListed[i] && pthread_equal(sList[i], me)) {
            at = i;
            break;
        }
        if (!sListed[i] && at < 0) {
            at = i;
        }
    }
    if (at >= 0 && (on || i < THREADS)) {
        sList[at] = me;
        sListed[at] = on;
    }
    pthread_mutex_unlock(&sListLock);
}

/* (the lock is held over each: a thread that is ending waits until it is off the list) */
void portCrashThreadsEach(void (*each)(pthread_t thread, const char* name)) {
    int i;
    pthread_mutex_lock(&sListLock);
    for (i = 0; i < THREADS; i++) {
        if (sListed[i]) {
            char name[32];
            snprintf(name, sizeof(name), "\nthread %d", i + 1);
            each(sList[i], name);
        }
    }
    pthread_mutex_unlock(&sListLock);
}

static pthread_key_t sKey;
static pthread_once_t sOnce = PTHREAD_ONCE_INIT;
static int sKeyOk;

static void altStackDone(void* mem) {
    stack_t ss;
    list(0);
    memset(&ss, 0, sizeof(ss));
    ss.ss_flags = SS_DISABLE;
    sigaltstack(&ss, NULL);
    free(mem);
}

static void makeKey(void) {
    sKeyOk = pthread_key_create(&sKey, altStackDone) == 0;
}

void portCrashThreadInit(void) {
    stack_t cur, ss;
    if (getenv("TTYD_NO_CRASH_HANDLER") != NULL) {
        return;
    }
    pthread_once(&sOnce, makeKey);
    if (!sKeyOk || (sigaltstack(NULL, &cur) == 0 && (cur.ss_flags & SS_DISABLE) == 0)) {
        return; /* (one already: the main thread's, or this thread's) */
    }
    memset(&ss, 0, sizeof(ss));
    ss.ss_size = ALT_STACK_SIZE;
    ss.ss_sp = malloc(ss.ss_size);
    if (ss.ss_sp == NULL) {
        return;
    }
    if (sigaltstack(&ss, NULL) != 0) {
        free(ss.ss_sp);
    } else if (pthread_setspecific(sKey, ss.ss_sp) != 0) {
        altStackDone(ss.ss_sp);
    } else {
        list(1);
    }
}
#endif
