// A Steam Deck put to sleep, without one: port/settings/features/sleep_save.cpp itself (SLEEP_SOURCE), with its programs
// (gdbus, systemd-inhibit) and the online part played here. The others in the room are told that a guest steps away
// whether Save before sleep is on or not, and nothing is saved with it off. tests/port/online_files_check.py runs it
#include <atomic>
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <thread>
#include <type_traits>
#include <utility>

static int sFailed, sChecks;
static const char* sCell = "";
#define CHECK(c, ...)                                                                                                       \
  do {                                                                                                                      \
    sChecks++;                                                                                                              \
    if (!(c)) {                                                                                                             \
      sFailed++;                                                                                                            \
      std::printf("FAIL %s: ", sCell);                                                                                      \
      std::printf(__VA_ARGS__);                                                                                             \
      std::printf("\n");                                                                                                    \
    }                                                                                                                       \
  } while (0)

// --- SDL, as much of it as the source asks (its header is an empty one in this build) ---------------------------------------

struct SDL_Process {
  int lock;
};
struct SDL_IOStream;
struct SDL_Thread;
enum { SDL_IO_STATUS_NOT_READY = 3 };
static int sWatches, sLocks; // the programs running
static SDL_Process sPrograms[2];
static SDL_Process* SDL_CreateProcess(const char* const* args, bool) {
  const int lock = !std::strcmp(args[0], "systemd-inhibit");
  sPrograms[lock].lock = lock;
  (lock ? sLocks : sWatches)++;
  return &sPrograms[lock];
}
static bool SDL_KillProcess(SDL_Process* p, bool) {
  (p->lock ? sLocks : sWatches)--;
  return true;
}
static bool SDL_WaitProcess(SDL_Process*, bool, int*) { return true; }
static void SDL_DestroyProcess(SDL_Process*) {}
static SDL_IOStream* SDL_GetProcessOutput(SDL_Process*) { return nullptr; }
static size_t SDL_ReadIO(SDL_IOStream*, void*, size_t) { return 0; }
static int SDL_GetIOStatus(SDL_IOStream*) { return 0; }
static void SDL_Delay(unsigned) {}
static SDL_Thread* SDL_CreateThread(int (*)(void*), const char*, void*) { return nullptr; }
static void SDL_Log(const char*, ...) {}
static const char* SDL_GetError() { return ""; }

// (the settings page's one line: its header an empty one too)
namespace ImGui {
static void TextWrapped(const char*, ...) {}
} // namespace ImGui

#ifndef __linux__
#define __linux__ 1
#endif
#include SLEEP_SOURCE

// --- the game ---------------------------------------------------------------------------------------------------------------

static int sSetting, sOnline, sHost, sSaves, sTold = -1;
static void (*sTick)(int);
extern "C" {
int* portSettingsDeclare(const char*, int, int, int) { return &sSetting; }
void portSettingsAddToggle(const char*, const char*, const char*, unsigned, const char*, const char*) {}
void portSettingsAddOverlay(void (*draw)(int), int (*)(const void*)) { sTick = draw; }
void portSettingsSetBelow(const char*, void (*)(int)) {}
const char* portTr(const char* english) { return english; }
void portSettingsSave(void) {}
void portResumeFlush(void) { sSaves++; }
void portCrashThreadInit(void) {}
int portStateSyncOn(void) { return sOnline; }
int ssNetIsHost(void) { return sHost; }
void portStateSyncBackground(int state) { sTold = state; }
}

int main() {
  static const struct {
    const char* name;
    int setting, online, host, told;
  } kWalk[] = {
      {"off, playing alone", 0, 0, 0, 0},   {"off, the host of a room", 0, 1, 1, 0}, {"off, a guest in a room", 0, 1, 0, 1},
      {"off, out of the room", 0, 0, 0, 0}, {"on, playing alone", 1, 0, 0, 0},       {"on, a guest in a room", 1, 1, 0, 1},
  };
  for (const auto& w : kWalk) {
    sCell = w.name;
    sSetting = w.setting;
    sOnline = w.online;
    sHost = w.host;
    sSaves = 0;
    sTold = -1;
    for (int i = 0; i < 3; i++) {
      sTick(0);
    }
    const int listens = w.setting || w.told;
    CHECK(sLocks == listens, "the sleep %s for it", sLocks ? "waits" : "doesn't wait");
    CHECK(!listens || sWatches == 1, "nothing listens for the sleep (%d)", sWatches);
    if (sWatches != 0) { // (the system says that it goes to sleep, and later that it is awake)
      sSleeping = 1;
      sTick(0);
    }
    CHECK((sTold == PORT_SYNC_APP_AWAY) == w.told, "the others %s that this player steps away", w.told ? "aren't told" : "are told");
    CHECK(sSaves == w.setting, "saved %d times", sSaves);
    CHECK(sLocks == 0, "the sleep is held up");
    if (sWatches != 0) {
      sSleeping = 2;
      sTick(0);
      CHECK(!w.told || sTold == PORT_SYNC_APP_BACK, "the others aren't told that it is back");
    }
  }
  std::printf("online_sleep_test: %d checks, %d failed\n", sChecks, sFailed);
  return sFailed != 0;
}
