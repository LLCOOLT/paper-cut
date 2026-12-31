/* (SDL.h) the one call port/src/aurora/scrapbook_aurora.c makes (lent_story_test) */
#ifndef FAKE_SDL_FILESYSTEM_H
#define FAKE_SDL_FILESYSTEM_H
#include <stdbool.h>
bool SDL_CreateDirectory(const char* path);
#endif
