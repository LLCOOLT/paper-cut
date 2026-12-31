/* port/include/port/offscreen.h for makers_test.cpp: no window, so no picker opens. */
#pragma once
#include <SDL3/SDL.h>
struct SDL_Window;
typedef struct SDL_DialogFileFilter {
    const char* name;
    const char* pattern;
} SDL_DialogFileFilter;
typedef void (*SDL_DialogFileCallback)(void* userdata, const char* const* files, int filter);
static inline int portOffscreen(void) { return 1; }
static inline SDL_Window* SDL_GetKeyboardFocus(void) { return NULL; }
static inline void portShowSaveFileDialog(SDL_DialogFileCallback, void*, SDL_Window*, const SDL_DialogFileFilter*, int,
                                          const char*) {}
static inline void portShowOpenFileDialog(SDL_DialogFileCallback, void*, SDL_Window*, const SDL_DialogFileFilter*, int,
                                          const char*, bool) {}
static inline const char* portPickerError(char* out, size_t, const char*) { return out; }
