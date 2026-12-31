// The graphics gone while the game runs (port/include/port/gpu_lost.h): the game kept, and the program started again.
#include "port/gpu_lost.h"
#include "port/bg_write.h"  // portLogPipeSettle
#include "port/boot_fail.h" // portCrashBooting
#include "port/flight.h"
#include "port/hd_textures.h"
#include "port/offscreen.h"
#include "port/playmodes.h" // portGhostRacing
#include "port/quit.h"
#include "port/replay.h"
#include "port/restart.h"
#include "port/resume.h"
#include "port/savestate.h" // portSaveStateNotice
#include "port/settings.h"
#include "port/soft_crash.h" // portSettingsChangesQuiet
#include "port/tr.h"

#include "../settings_ui.h" // gPortLauncherShown, portLauncherUp

#include <SDL3/SDL.h>
#include <aurora/aurora.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <mutex>
#include <string>

extern "C" void portPause(void);  // pause_pc.c
extern "C" int cardIsExec(void);  // cardmgr.c: a card operation is under way
extern "C" void cardMain(void);   // ... and its next step, one a frame in the game
extern "C" int seqGetSeq(void);   // seqdrv.c (1 the title, 2 the field)
extern "C" void portFreezeWatchNext(void (*fn)(int secs, int watchSecs)); // crash_pc.c (port/platform.h, C only)
extern "C" void portCrashEndStuck(void);                                  // ... this program ended at once
extern "C" bool aurora_render_worker_busy(uint32_t* done, uint32_t* making); // aurora.h (its patches 0145, 0160)

namespace {

enum { kNobody, kHdTextures, kGame }; // whose the loss is
std::atomic<int> sTaken{kNobody};
std::mutex sWhyMu;
std::string sWhy;

int* sCount; // gpu_lost
int* sAt;    // gpu_lost_at
int* sSay;   // gpu_lost_say
bool sSafePressed; // Safe graphics chosen in the box

constexpr const char* kNext = "TTYD_GPU_LOST_NEXT"; // for the program started again (portGpuLostHand)
constexpr const char* kKeep = "TTYD_GPU_LOST_KEEP"; // ... settings that couldn't be written (portGpuLostKeep)

bool onLost(const char* message) { // (any thread)
  if (portHdDeviceLostTake(message)) {
    sTaken = kHdTextures;
    return true;
  }
  if (portCrashBooting()) {
    return false; // (nothing drawn yet: a start that failed, with its own message)
  }
  {
    std::lock_guard lock(sWhyMu);
    sWhy = message != nullptr ? message : "";
  }
  sTaken = kGame;
  return true;
}

// a save under way on the card: its steps, one a frame in the game, go on here; true while there are more
bool cardFinishing() {
  static Uint64 sFrom;
  if (!cardIsExec()) {
    return false;
  }
  const Uint64 now = SDL_GetTicks();
  if (sFrom == 0) {
    sFrom = now;
    std::printf("[gpu lost] the memory card is busy: its save finished first\n");
    std::fflush(stdout);
  }
  if (now - sFrom > 15000) {
    return false; // (a card that never answers)
  }
  cardMain();
  SDL_Delay(1);
  return true;
}

// the window goes on answering while nothing is drawn
void waitMs(Uint64 ms) {
  const Uint64 until = SDL_GetTicks() + ms;
  while (SDL_GetTicks() < until) {
    SDL_PumpEvents();
    SDL_Delay(15);
  }
}

// what the next start says, on storage now: a box may be the last this program does (an app swiped away under it). Past a
// shared battle's or a replay's hold of settings.txt too: nothing here lets go of it before this run ends.
// here: on the game's thread. Not so, nothing is applied (the game's thread may be stuck in applying it)
void say(int what, bool here = true) {
  static const char* const kKeys[] = {"gpu_lost", "gpu_lost_at", "gpu_lost_say", "safe_graphics"};
  *sSay = what;
  portSettingsChangesQuiet(1); // (none of these is a change of the player's to offer back)
  (here ? portSettingsSaveThrough : portSettingsSaveKeys)(kKeys, sSafePressed ? 4 : 3);
  portSettingsChangesQuiet(0);
}

// the same for the program started again, which may read a settings.txt this run couldn't write: without it the losses
// were never counted (a card that failed soon after each start: started again and again, never asked), and a pressed
// Safe graphics wasn't on
void hand(bool on) {
  SDL_Environment* env = SDL_GetEnvironment();
  if (on) {
    char text[64];
    portGpuLostHand(text, sizeof(text), *sCount, *sAt, *sSay, sSafePressed);
    SDL_SetEnvironmentVariable(env, kNext, text, true);
  } else {
    SDL_UnsetEnvironmentVariable(env, kNext);
  }
  if (sSafePressed) { // (read before settings.txt is: safe_graphics_aurora.c)
    if (on) {
      SDL_SetEnvironmentVariable(env, "TTYD_SAFE_GRAPHICS", "1", true);
    } else {
      SDL_UnsetEnvironmentVariable(env, "TTYD_SAFE_GRAPHICS");
    }
  }
}

// a second loss within minutes: 1 Safe graphics, 2 start again, 3 close
int ask(bool kept) {
  if (const char* press = SDL_getenv("TTYD_GPU_LOST_PRESS"); press != nullptr && press[0] != '\0') {
    std::printf("[gpu lost] pressed (test): %s\n", press);
    return std::strcmp(press, "safe") == 0 ? 1 : std::strcmp(press, "again") == 0 ? 2 : 3;
  }
  const int* safe = portSettingsFind("safe_graphics");
  const bool safeOn = safe != nullptr && *safe != 0;
  std::string text = portTr("The graphics card stopped twice in a few minutes.");
  if (kept) {
    text += std::string("\n") + portTr("Where you were is kept.");
  }
  text += "\n\n";
  text += portTr(safeOn ? "Safe graphics is already on. Update the graphics driver (from the maker of your graphics "
                          "card or PC), then start Paper Cut again."
                        : "Try Safe graphics: the least the graphics card is asked for. Updating the graphics driver "
                          "(from the maker of your graphics card or PC) can help too.");
  const std::string labels[3] = {portTr("Try Safe graphics"), portTr("Restart now"), portTr("Close")};
  const SDL_MessageBoxButtonData buttons[] = {
      {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, labels[0].c_str()},
      {0, 2, labels[1].c_str()},
      {SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 3, labels[2].c_str()},
  };
  SDL_MessageBoxData box{};
  box.flags = SDL_MESSAGEBOX_WARNING | SDL_MESSAGEBOX_BUTTONS_LEFT_TO_RIGHT;
  box.window = aurora_get_window();
  box.title = "Paper Cut";
  box.message = text.c_str();
  box.buttons = safeOn ? buttons + 1 : buttons;
  box.numbuttons = safeOn ? 2 : 3;
  int button = 0;
  return portShowMessageBox(&box, &button) && button > 0 ? button : 3; // (no box here: closed, not a loop)
}

void act() {
  // where the player is, or was last (in a battle), written now, with Quick resume off too: nothing else of the run
  // is left. Not a replay's: someone else's game
  const bool kept = !portReplayApart() && portResumeKeepNow() != 0;
  // nothing made in this run yet: the save it was loading is where he goes on (portRestartAfterLoss)
  char from[1024], own[1024];
  int slot = 0;
  const bool loading = !kept && portResumeFrom(from, sizeof(from), &slot) != 0;
  portResumePath(own, sizeof(own), PORT_GAME_ID, 0);
  const bool there = kept || (loading && std::strcmp(from, own) == 0); // (the launcher's Continue has it)
  const int now = static_cast<int>(std::time(nullptr) / 60);
  *sCount = portGpuLostCount(*sCount, *sAt, now);
  *sAt = now;
  int plan = portGpuLostPlan(portRestartSupported(), *sCount);
  std::printf("[gpu lost] %d in a row, the game's place %s: %s\n", *sCount,
              kept      ? "kept"
              : loading ? "in the save it was loading"
                        : "not kept (no save yet)",
              plan == PORT_GPU_LOST_RESTART ? "starting again"
              : plan == PORT_GPU_LOST_ASK   ? "asking"
                                            : "this app closes");
  std::fflush(stdout);
  if (plan == PORT_GPU_LOST_ASK) {
    say(2);
    const int button = ask(there);
    if (button == 1) {
      if (int* safe = portSettingsFind("safe_graphics")) {
        *safe = 1;
      }
      sSafePressed = true;
      std::printf("[gpu lost] Safe graphics from the next start\n");
    } else if (button == 3) {
      std::printf("[gpu lost] closed\n");
      std::fflush(stdout);
      say(0);
      portQuitNow("the graphics device was lost");
    }
    plan = PORT_GPU_LOST_RESTART;
  }
  if (plan == PORT_GPU_LOST_RESTART) {
    *sSay = 1;
    waitMs(2000); // (a driver that reset, or is being updated, back up first)
    portSettingsChangesQuiet(1);
    hand(true);
    portRestartAfterLoss(portLauncherUp(), kept ? 1 : 0);
    hand(false);
    portSettingsChangesQuiet(0);
  }
  // a phone's app, or the program couldn't start again
  say(2);
  std::string text = portTr("The graphics card stopped, so Paper Cut has to close. Open it again to go on.");
  if (there) {
    text += std::string("\n") + portTr("Where you were is kept.");
  }
  portShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "Paper Cut", text.c_str(), aurora_get_window());
  portQuitNow("the graphics device was lost");
}

// a driver that never comes back (gpu_lost.h). On the freeze watch's thread, once a second from its report on, the main
// thread standing still all the while: so these writes meet no other
void hangWatch(int secs, int watchSecs) {
  static PortGpuHang sHang;
  uint32_t done = 0, making = 0;
  const bool busy = aurora_render_worker_busy(&done, &making);
  if (sTaken != kNobody || !portGpuHangTick(&sHang, busy, done, making != 0, watchSecs)) {
    return; // (a loss that was told: the main thread's, and its boxes)
  }
  const bool kept = !portReplayApart() && portResumeEndWords() != 0;
  std::printf("[gpu lost] no frame for %d s, the graphics driver never came back: this program ends, the game's place %s\n",
              secs, kept ? "kept" : "not kept");
  std::fflush(stdout);
  portFlightMark("the graphics driver never came back");
  const int now = static_cast<int>(std::time(nullptr) / 60);
  *sCount = portGpuLostCount(*sCount, *sAt, now);
  *sAt = now;
  say(2, false);
  portLogPipeSettle(500);
  portCrashEndStuck();
}

// tests: $TTYD_GPU_LOSE_AT=<when>[,<when>...], this program's and those of the ones started after it: frames of the field
// after the first snapshot; "battle": two seconds into the first fight after one; "save": as a save is being written;
// "load": as a save's room comes in, no snapshot made yet; "title": two seconds at the title
void testLose() {
  static const std::string sWhen = [] {
    const char* v = SDL_getenv("TTYD_GPU_LOSE_AT");
    const std::string all = v != nullptr ? v : "";
    return all.substr(0, all.find(','));
  }();
  static bool sDone = sWhen.empty();
  static int sFrames;
  if (sDone) {
    return;
  }
  const int seq = seqGetSeq();
  int slot = 0;
  size_t size = 0;
  char from[1024], pending[8];
  const bool snapshot = portResumeImage(&slot, &size) != nullptr;
  if (sWhen == "load") {
    if (snapshot || (seq != 2 && seq != 3) || portWarpPending(pending, sizeof(pending)) ||
        !portWarpFrom(from, sizeof(from), &slot)) {
      return;
    }
  } else if (sWhen == "title") {
    if (seq != 1 || ++sFrames < 120) {
      return;
    }
  } else if (sWhen == "battle") {
    if (!snapshot || seq != 4 || ++sFrames < 120) {
      return;
    }
  } else if (sWhen == "save") {
    if (!snapshot || seq != 2 || !cardIsExec()) {
      return;
    }
  } else if (!snapshot || seq != 2 || ++sFrames < std::atoi(sWhen.c_str())) {
    return;
  }
  sDone = true;
  const std::string all = SDL_getenv("TTYD_GPU_LOSE_AT");
  if (const size_t comma = all.find(','); comma != std::string::npos) {
    SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "TTYD_GPU_LOSE_AT", all.c_str() + comma + 1, true);
  } else {
    SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "TTYD_GPU_LOSE_AT");
  }
  std::printf("[gpu lost] test: the graphics device let go (%s)\n", sWhen.c_str());
  std::fflush(stdout);
  aurora_device_let_go();
}

// each frame of the game's: the last run's loss said once, in the field or at the title
void frame(int) {
  testLose();
  if (*sSay == 0 || gPortLauncherShown || aurora_device_lost()) {
    return;
  }
  static int sFrames;
  char pending[8];
  const int seq = seqGetSeq();
  if ((seq != 1 && seq != 2) || portWarpPending(pending, sizeof(pending))) {
    sFrames = 0;
    return;
  }
  if (++sFrames < 45) {
    return;
  }
  portSaveStateNotice(portTr(*sSay == 1 ? "The graphics card stopped, so Paper Cut started again."
                                        : "Last time the graphics card stopped, so Paper Cut closed. If it happens "
                                          "again, try Safe graphics."));
  portGpuLostSaid();
}

const bool sAdded = [] {
  sCount = portSettingsDeclare("gpu_lost", 0, 0, 9);
  sAt = portSettingsDeclare("gpu_lost_at", 0, 0, 0x7FFFFFFF);
  sSay = portSettingsDeclare("gpu_lost_say", 0, 0, 2);
  portSettingsAddOverlay(frame, nullptr);
  return true;
}();

} // namespace

extern "C" void portGpuLostStart(void) {
  aurora_set_device_lost_handler(onLost);
  portFreezeWatchNext(hangWatch);
}

extern "C" void portGpuLostKeep(const char* const* keys, int count) {
  if (portSettingsSaveThrough(keys, count)) {
    return;
  }
  std::string all;
  for (int i = 0; i < count; i++) {
    if (const int* v = portSettingsFind(keys[i]); v != nullptr) {
      all += (all.empty() ? "" : ",") + std::string(keys[i]) + "=" + std::to_string(*v);
    }
  }
  SDL_SetEnvironmentVariable(SDL_GetEnvironment(), kKeep, all.c_str(), true);
}

// ... in the start after: these settings as they were left, whatever settings.txt has of them
static void keptTaken(SDL_Environment* env) {
  const char* given = SDL_GetEnvironmentVariable(env, kKeep);
  const std::string all = given != nullptr ? given : "";
  SDL_UnsetEnvironmentVariable(env, kKeep); // (this start's only)
  bool changed = false;
  for (size_t at = 0, end; at < all.size(); at = end + 1) {
    end = std::min(all.find(',', at), all.size());
    const std::string one = all.substr(at, end - at);
    const size_t eq = one.find('=');
    int* v = eq != std::string::npos ? portSettingsFind(one.substr(0, eq).c_str()) : nullptr;
    if (v != nullptr && *v != std::atoi(one.c_str() + eq + 1)) {
      portSettingsExtraForce(one.substr(0, eq).c_str(), one.c_str() + eq + 1);
      changed = true;
    }
  }
  if (changed) {
    std::printf("[gpu lost] from the run before: %s\n", all.c_str());
    std::fflush(stdout);
    portSettingsChangesQuiet(1);
    portSettingsSave();
    portSettingsChangesQuiet(0);
  }
}

extern "C" void portGpuLostTaken(void) {
  SDL_Environment* env = SDL_GetEnvironment();
  keptTaken(env);
  const char* given = SDL_GetEnvironmentVariable(env, kNext);
  int count = 0, at = 0, what = 0, pressed = 0;
  if (given == nullptr) {
    return;
  }
  const bool whole = portGpuLostHanded(given, &count, &at, &what, &pressed) != 0;
  SDL_UnsetEnvironmentVariable(env, kNext); // (this start's only: not a later restart's)
  if (!whole) {
    return;
  }
  bool changed = *sCount != count || *sAt != at || *sSay != what;
  *sCount = count;
  *sAt = at;
  *sSay = what;
  if (pressed) {
    SDL_UnsetEnvironmentVariable(env, "TTYD_SAFE_GRAPHICS"); // (from here on the setting's to say)
    if (int* safe = portSettingsFind("safe_graphics"); safe != nullptr && *safe == 0) {
      *safe = 1;
      changed = true;
    }
  }
  std::printf("[gpu lost] from the run before: %d in a row%s%s\n", count, pressed ? ", Safe graphics chosen" : "",
              changed ? " (settings.txt didn't have it)" : "");
  std::fflush(stdout);
  if (changed) {
    portSettingsChangesQuiet(1);
    portSettingsSave();
    portSettingsChangesQuiet(0);
  }
}

extern "C" int portGpuLostSay(void) { return *sSay; }

extern "C" void portGpuLostSaid(void) {
  if (*sSay == 0) {
    return;
  }
  std::printf("[gpu lost] said: %s\n", *sSay == 1 ? "started again" : "closed last time");
  std::fflush(stdout);
  *sSay = 0;
  portSettingsChangesQuiet(1);
  portSettingsSave();
  portSettingsChangesQuiet(0);
}

extern "C" void portGpuLostFrame(int paused) {
  static bool sTold;
  if (sTaken == kNobody) {
    SDL_Delay(4); // (the handler is being asked this moment, on another thread)
    return;
  }
  if (!sTold) {
    sTold = true;
    std::string why;
    {
      std::lock_guard lock(sWhyMu);
      why = sWhy;
    }
    if (sTaken == kGame) {
      std::printf("[gpu lost] nothing can be drawn any more: %s\n", why.c_str());
      std::fflush(stdout);
      portFlightMark("graphics lost: %.200s", why.c_str());
    }
    portPause(); // (the game's clock and its sound: the picture stands still)
  }
  if (cardFinishing()) {
    return;
  }
  if (paused && !portRestartSupported()) {
    // (an app put away shows no box: what is kept is on storage, the rest when it is in front again)
    portResumeFlush();
    SDL_Delay(50);
    return;
  }
  if (sTaken == kHdTextures) {
    portHdDeviceLostFrame();
    return;
  }
  act();
}
