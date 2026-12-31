/* (SDL.h) A native test has one thread: no lock to wait for */
#ifndef FAKE_SDL_MUTEX_H
#define FAKE_SDL_MUTEX_H
typedef struct SDL_Mutex {
    int none;
} SDL_Mutex;
#define SDL_CreateMutex() ((SDL_Mutex*)0)
#define SDL_LockMutex(m) ((void)(m))
#define SDL_UnlockMutex(m) ((void)(m))
#endif
