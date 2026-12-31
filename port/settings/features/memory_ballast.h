#pragma once

// No memory left (std::bad_alloc: an "operator new" that gets none ends a game that doesn't catch it, and most of what
// asks for memory can't go on without it). Windows gives a program no more than what is left of memory and page file
// together, and a remake room's vertices are one block of 100 MB and more. So some of it is kept aside, asked for and
// never touched (it takes from what is left, not from the memory itself): the first allocation that fails lets it go
// and is tried again, and the game steps its graphics down at its next frame (mem_guard.cpp). Only one that fails with
// nothing aside is given up: the last words first (the game's place written, the crash report's reason), then
// std::bad_alloc, for whoever catches it. Elsewhere (Linux, a Mac, phones) the system hands out more than it has and
// ends a program itself: nothing is kept aside there, the last words are the same.
//
// tests/port/memory_ballast_test.cpp runs it under a limit of its own.

#include <atomic>
#include <cstddef>
#include <new>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace portmem {

constexpr size_t kAside = size_t(128) << 20;

inline std::atomic<void*> sAside{nullptr};
inline void (*sFreed)() = nullptr; // what was aside is let go: any thread, no memory to speak of
inline void (*sLast)() = nullptr;  // nothing more to let go: likewise

// kept aside (again); false where there is none to keep, or it isn't needed
inline bool putAside() {
#ifdef _WIN32
  if (sAside.load() != nullptr) {
    return false;
  }
  void* p = VirtualAlloc(nullptr, kAside, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
  void* none = nullptr;
  if (p != nullptr && !sAside.compare_exchange_strong(none, p)) {
    VirtualFree(p, 0, MEM_RELEASE); // (another thread's is there)
    return false;
  }
  return p != nullptr;
#else
  return false;
#endif
}

inline bool letGo() {
#ifdef _WIN32
  void* p = sAside.exchange(nullptr);
  return p != nullptr && VirtualFree(p, 0, MEM_RELEASE) != 0;
#else
  return false;
#endif
}

// std::set_new_handler's: returning has the allocation tried again
inline void onNoMemory() {
  static thread_local bool sIn;
  if (sIn) {
    throw std::bad_alloc(); // (the last words' own)
  }
  if (letGo()) {
    if (sFreed != nullptr) {
      sFreed();
    }
    return;
  }
  sIn = true;
  try {
    if (sLast != nullptr) {
      sLast();
    }
  } catch (...) {
    // (what they asked for themselves: they end there, and the next failure on this thread has its own again)
  }
  sIn = false;
  throw std::bad_alloc();
}

inline void start(void (*freed)(), void (*last)()) {
  sFreed = freed;
  sLast = last;
  std::set_new_handler(onNoMemory);
  putAside();
}

} // namespace portmem
