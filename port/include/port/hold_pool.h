/* Work shared out while the game is held still (port/src/aurora/hold_pool_aurora.c): the save states' copy of the
 * game's memory, some 150 MB to read, takes the main thread alone tens of ms on a phone. A few helper threads,
 * asleep otherwise, take pieces of it with the caller. */
#ifndef PORT_HOLD_POOL_H
#define PORT_HOLD_POOL_H

#ifdef __cplusplus
extern "C" {
#endif

/* fn(user, i) for every i below count, on this thread and the helpers, each i once and in no order; all done when it
 * returns. One caller at a time (the main thread's). Without threads: here, one after another. */
void portHoldEach(void (*fn)(void* user, int i), void* user, int count);
/* how many threads share the work, the caller's among them */
int portHoldThreads(void);

#ifdef __cplusplus
}
#endif

#endif
