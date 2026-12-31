// Saves > Save before sleep (Linux: a Steam Deck above all, docs/STEAM_DECK.md).
// A Deck put to sleep with the power button can run flat in its sleep, and the
// game in memory goes with it. Before the system sleeps, Paper Cut writes
// quick resume's save (where the player is, port/include/port/resume.h) and
// the settings, so the next start comes back to the same place.
//
// How it hears of the sleep: logind's PrepareForSleep signal, read from
// `gdbus monitor` on the system bus; and so that the system waits for the
// write, a delay lock taken with `systemd-inhibit --mode=delay` (logind waits
// up to its InhibitDelayMaxSec, 5 seconds by default, for the lock to go). The
// lock's process is ended once the save is written; it is taken again on
// waking. Without systemd-inhibit (inside a Flatpak) the save is made all the
// same, without the lock: the system may sleep before it is written. Where no
// word of the sleep comes at all (no gdbus, no logind), the page says so.
// In somebody's room it listens with the setting off too: the others are told
// that this player steps away, and nothing is saved.
#include "port/detach.h"
#include "port/resume.h"
#include "port/settings.h"
#include "port/statesync.h"
#include "port/tr.h"

#include <SDL3/SDL.h>
#include <imgui.h>

#include <atomic>
#include <cstring>

namespace {

#if defined(__linux__) && !defined(__ANDROID__)

int* sOn;
SDL_Process* sMonitor;
SDL_Process* sLock;
std::atomic<int> sSleeping{0}; // 1: the system is about to sleep; 2: woke up
std::atomic<bool> sDeaf{false}; // the watch has ended (gdbus gone): no lock held for a sleep it can't hear of
SDL_Thread* sReader;

void takeLock() {
  static bool sNoInhibit; // (no systemd-inhibit: not tried again each frame)
  if (sLock != nullptr || sNoInhibit) {
    return;
  }
  const char* args[] = {"systemd-inhibit", "--what=sleep", "--mode=delay", "--who=Paper Cut",
                        "--why=Saving where you are", "cat", nullptr};
  // (cat on a pipe from here: if Paper Cut ends, its input ends, and the lock with it)
  sLock = SDL_CreateProcess(args, true);
  sNoInhibit = sLock == nullptr;
}

void dropLock() {
  if (sLock != nullptr) {
    SDL_KillProcess(sLock, false);
    SDL_WaitProcess(sLock, true, nullptr);
    SDL_DestroyProcess(sLock);
    sLock = nullptr;
  }
}

// gdbus's lines, on a thread of their own: "...PrepareForSleep (true,)" before sleeping, "(false,)" after
int readMonitor(void*) {
  portCrashThreadInit(); // (a stack overflow here reported too)
  SDL_IOStream* out = SDL_GetProcessOutput(sMonitor);
  char line[512];
  size_t n = 0;
  char c;
  while (out != nullptr) {
    if (SDL_ReadIO(out, &c, 1) != 1) {
      // (the pipe never waits: nothing to read yet is not its end. Taken for it, the watch ended as it began)
      if (SDL_GetIOStatus(out) != SDL_IO_STATUS_NOT_READY) {
        break;
      }
      SDL_Delay(100);
      continue;
    }
    if (c != '\n' && n + 1 < sizeof(line)) {
      line[n++] = c;
      continue;
    }
    line[n] = '\0';
    n = 0;
    if (std::strstr(line, "PrepareForSleep") != nullptr) {
      sSleeping = std::strstr(line, "true") != nullptr ? 1 : 2;
    }
  }
  SDL_Log("save before sleep: this system says nothing of its sleep (no gdbus, or no login1 on the system bus): no save then");
  sDeaf = true;
  return 0;
}

// (gdbus doesn't end with the game by itself, and one more stayed behind for each run, where Steam may take it for the
// game still running. The shell ends it once its own input ends, as the lock's cat: a quit, a restart, a crash or a
// kill. Its own output let go, so gdbus's end is still the end of what is read here)
constexpr char kWatch[] = "gdbus monitor --system --dest org.freedesktop.login1 --object-path /org/freedesktop/login1 & "
                          "exec >/dev/null 2>&1; cat; kill $!";

void start() {
  const char* args[] = {"sh", "-c", kWatch, nullptr};
  sMonitor = SDL_CreateProcess(args, true);
  if (sMonitor == nullptr) {
    SDL_Log("save before sleep: no watch (%s)", SDL_GetError());
    sDeaf = true;
    return;
  }
  sReader = SDL_CreateThread(readMonitor, "sleep watch", nullptr);
  takeLock();
}

// a sleep is of interest: to the save, or to the others in the room this game is a guest in
bool wanted() { return *sOn || (portStateSyncOn() && !ssNetIsHost()); }

// each presented frame (the game's thread): turned on or off while playing, the watch starts or the lock goes
// at once (the watch, once started, stays: off, a sleep it hears of is let by without a save)
void tick(int) {
  static bool sTried, sGoingToSleep;
  if (!sTried && wanted()) {
    sTried = true; // (once: no gdbus here is said once, not each frame)
    start();
    return;
  }
  const int state = sSleeping.exchange(0);
  if (state == 1) {
    sGoingToSleep = true;
    if (*sOn) {
      portResumeFlush(); // where the player is
      portSettingsSave();
      SDL_Log("save before sleep: saved");
    }
    if (portStateSyncOn() && !ssNetIsHost()) {
      // the others are told: this player's place is kept, and a shared battle goes on without waiting for them. (A
      // host's isn't said: a guest takes the room over then, sooner than its "stepped away" would run out)
      portStateSyncBackground(PORT_SYNC_APP_AWAY);
    }
    dropLock(); // the system may sleep now
  } else if (state == 2) {
    sGoingToSleep = false;
    portStateSyncBackground(PORT_SYNC_APP_BACK); // (connected again at once, when that was said)
  }
  if (sDeaf || !wanted()) {
    dropLock();
  } else if (sMonitor != nullptr && !sGoingToSleep) {
    takeLock(); // (on again, or awake again: nothing when it is held)
  }
}

// under the switch
void below(int) {
  if (*sOn && sDeaf) {
    ImGui::TextWrapped("%s", portTr("This system doesn't tell Paper Cut when it goes to sleep: nothing is saved then."));
  }
}

const bool sAdded = [] {
  sOn = portSettingsDeclare("save_before_sleep", 1, 0, 1);
  portSettingsAddToggle("Saves", "Save before sleep",
                        "Linux and the Steam Deck: before the system sleeps, where you are is saved for quick "
                        "resume, so a battery that runs out in its sleep loses nothing.",
                        0, "save_before_sleep",
                        "steam deck suspend sleep battery power button save resume");
  portSettingsSetBelow("save_before_sleep", below);
  portSettingsAddOverlay(tick, nullptr);
  return true;
}();

#endif

} // namespace
