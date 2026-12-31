/* The SDL calls the makers' pages make, for makers_test.cpp: the headless build's stand-in for files, and a clipboard
 * and a clock the test sets. */
#pragma once
#define SDL_GetTicks fakeUnusedTicks
#include "../../../../port/src/headless/ap_sdl/SDL3/SDL.h"
#undef SDL_GetTicks

#include <filesystem>
#include <string>
#include <vector>

typedef int64_t Sint64;
typedef uint8_t Uint8;
extern std::string gClip;
extern Uint64 gTicks;
inline Uint64 SDL_GetTicks() { return gTicks; }
inline bool SDL_SetClipboardText(const char* t) { gClip = t; return true; }
inline bool SDL_HasClipboardText() { return !gClip.empty(); }
inline char* SDL_GetClipboardText() { return strdup(gClip.c_str()); }
inline const char* SDL_getenv(const char* name) { return getenv(name); }

typedef int64_t SDL_Time;
struct SDL_PathInfo { SDL_Time modify_time; };
inline bool SDL_GetPathInfo(const char* path, SDL_PathInfo* info) {
  std::error_code none;
  if (info != nullptr) *info = {};
  return std::filesystem::exists(path, none);
}
// ("*.<what>" alone; freed whole, as SDL's)
inline char** SDL_GlobDirectory(const char* dir, const char* pattern, int, int* count) {
  std::vector<std::string> found;
  std::error_code none;
  for (const auto& e : std::filesystem::directory_iterator(dir, none)) {
    if (e.path().extension() == pattern + 1) found.push_back(e.path().filename().string());
  }
  size_t size = sizeof(char*) * (found.size() + 1);
  for (const std::string& f : found) size += f.size() + 1;
  char** all = static_cast<char**>(malloc(size));
  char* at = reinterpret_cast<char*>(all + found.size() + 1);
  for (size_t i = 0; i < found.size(); i++) {
    all[i] = strcpy(at, found[i].c_str());
    at += found[i].size() + 1;
  }
  all[found.size()] = nullptr;
  *count = int(found.size());
  return all;
}
