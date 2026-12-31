/* The few SDL calls port/src/aurora/practice_states_aurora.c makes, for its native test (practice_states_test.c), which
 * has one thread and no SDL. */
#ifndef FAKE_SDL_H
#define FAKE_SDL_H
#include <stdint.h>
typedef uint64_t Uint64;
typedef int SDL_SpinLock;
typedef struct SDL_AtomicInt {
    int value;
} SDL_AtomicInt;
#define SDL_LockSpinlock(l) ((void)(l))
#define SDL_UnlockSpinlock(l) ((void)(l))
#define SDL_AddAtomicInt(a, v) (((a)->value += (v)) - (v)) /* (what it was before) */
#define SDL_GetAtomicInt(a) ((a)->value)
#define SDL_SetAtomicInt(a, v) ((a)->value = (v))
static inline Uint64 SDL_GetTicksNS(void) {
    static Uint64 sNow;
    return sNow += 1000000;
}
static inline Uint64 SDL_GetTicks(void) {
    return SDL_GetTicksNS() / 1000000;
}
static inline Uint64 SDL_GetPerformanceCounter(void) {
    return SDL_GetTicksNS();
}
#ifndef SDL_arraysize
#define SDL_arraysize(array) (sizeof(array) / sizeof(array[0]))
#endif
#endif
