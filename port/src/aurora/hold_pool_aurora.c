/* Work shared out while the game is held still (port/include/port/hold_pool.h). */
#include "port/hold_pool.h"
#include <SDL3/SDL.h>
#include <stdlib.h>

#define HELPERS_MAX 3 /* (with the caller four: a phone's big cores; more only wait for the memory) */

static SDL_Mutex* sLock;
static SDL_Condition *sWork, *sIdle;
static void (*sFn)(void*, int);
static void* sUser;
static int sCount;
static SDL_AtomicInt sNext;
static unsigned sTurn; /* the work's number: a helper takes part in each once */
static int sInside;    /* helpers at work */
static int sHelpers = -1;

static void take(void (*fn)(void*, int), void* user, int count) {
    int i;
    while ((i = SDL_AddAtomicInt(&sNext, 1)) < count) {
        fn(user, i);
    }
}

static int helper(void* arg) {
    unsigned seen = 0;
    (void)arg;
    SDL_LockMutex(sLock);
    for (;;) {
        void (*fn)(void*, int);
        void* user;
        int count;
        while (sFn == NULL || sTurn == seen) {
            SDL_WaitCondition(sWork, sLock);
        }
        seen = sTurn;
        fn = sFn;
        user = sUser;
        count = sCount;
        sInside++;
        SDL_UnlockMutex(sLock);
        take(fn, user, count);
        SDL_LockMutex(sLock);
        if (--sInside == 0) {
            SDL_SignalCondition(sIdle);
        }
    }
    return 0;
}

static void start(void) {
    const char* e = getenv("TTYD_HOLD_THREADS"); /* (tests: how many threads in all, 1 the caller alone) */
    int want = e != NULL && e[0] != '\0' ? atoi(e) - 1 : SDL_GetNumLogicalCPUCores() - 1;
    sHelpers = 0;
    want = want < 0 ? 0 : want > HELPERS_MAX ? HELPERS_MAX : want;
    if (want == 0 || (sLock = SDL_CreateMutex()) == NULL || (sWork = SDL_CreateCondition()) == NULL ||
        (sIdle = SDL_CreateCondition()) == NULL) {
        return;
    }
    while (sHelpers < want) {
        SDL_Thread* t = SDL_CreateThread(helper, "hold helper", NULL);
        if (t == NULL) {
            break;
        }
        SDL_DetachThread(t);
        sHelpers++;
    }
}

int portHoldThreads(void) {
    if (sHelpers < 0) {
        start();
    }
    return sHelpers + 1;
}

void portHoldEach(void (*fn)(void* user, int i), void* user, int count) {
    if (portHoldThreads() == 1 || count < 2) {
        int i;
        for (i = 0; i < count; i++) {
            fn(user, i);
        }
        return;
    }
    SDL_LockMutex(sLock);
    sFn = fn;
    sUser = user;
    sCount = count;
    SDL_SetAtomicInt(&sNext, 0);
    sTurn++;
    SDL_BroadcastCondition(sWork);
    SDL_UnlockMutex(sLock);
    take(fn, user, count);
    /* (a helper not awake by now finds no work set; one inside still has a piece in hand) */
    SDL_LockMutex(sLock);
    sFn = NULL;
    while (sInside > 0) {
        SDL_WaitCondition(sIdle, sLock);
    }
    SDL_UnlockMutex(sLock);
}
