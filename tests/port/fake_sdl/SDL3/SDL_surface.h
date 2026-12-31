/* (SDL.h) a picture to and from a PNG, as port/src/aurora/scrapbook_aurora.c does it (lent_story_test plays them) */
#ifndef FAKE_SDL_SURFACE_H
#define FAKE_SDL_SURFACE_H
#include <stdbool.h>
#include <stdlib.h>
typedef struct SDL_Surface {
    int w, h, pitch;
    void* pixels;
} SDL_Surface;
enum { SDL_PIXELFORMAT_RGB24, SDL_PIXELFORMAT_RGBA32 };
SDL_Surface* SDL_CreateSurfaceFrom(int w, int h, int format, void* pixels, int pitch);
SDL_Surface* SDL_ConvertSurface(SDL_Surface* s, int format);
SDL_Surface* SDL_LoadPNG(const char* path);
bool SDL_SavePNG(SDL_Surface* s, const char* path);
void SDL_DestroySurface(SDL_Surface* s);
void* SDL_aligned_alloc(size_t align, size_t size);
void SDL_aligned_free(void* p);
#endif
