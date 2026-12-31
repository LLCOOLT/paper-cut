// gpu_lost_next_test: what the program started after lost graphics knows (port/settings/features/gpu_lost.cpp, the file
// itself, with settings_extra.c's settings and settings_aurora.c's settings.txt): how many losses in a row, what to say, and
// a pressed Safe graphics, also when settings.txt was held (a shared online battle, a replay) or couldn't be read. Each
// "start" here reads settings.txt anew and gets the environment the one before left; the restart itself is made up. Then the
// driver that never comes back, told by the freeze watch's thread: it applies no setting, as the main thread may be stuck in
// one; and the question after HD textures' loss (hd_textures.cpp), which goes to the next start the same way.
//   gpu_lost_next_test <scratch folder>
#include "../../port/settings/features/gpu_lost.cpp"

#include <fstream>
#include <setjmp.h>
#include <sstream>

extern "C" {
void testSettingsAt(const char* folder);  // gpu_lost_next_settings.c: settings.txt's folder,
void testSettingsRead(void);              // ... read as a start reads it (the declared settings alone),
void testSettingsForget(void);            // ... and what this run had in memory gone
void portSettingsHoldSavesFor(int who, int hold);
extern int gApplied; // (how often the settings were applied)
}

static int sFailed, sStarts;
static bool sCanStart = true;
static jmp_buf sNextStart;
static std::string sFile;
static void check(bool ok, const char* what) {
  sFailed += !ok;
  std::printf("%s: %s\n", ok ? "ok" : "FAIL", what);
}

// ---- the program around it ----
bool gPortLauncherShown;
int portLauncherUp() { return 0; }
extern "C" {
const char* portTr(const char* text) { return text; }
int portRestartSupported(void) { return 1; }
int portReplayApart(void) { return 0; }
int portResumeKeepNow(void) { return 1; }
int portResumeFrom(char*, size_t, int*) { return 0; }
void portResumePath(char* path, size_t, const char*, int) { path[0] = '\0'; }
void portSettingsChangesQuiet(int) {}
void portSettingsAddOverlay(void (*)(int), int (*)(const void*)) {}
int portOffscreen(void) { return 1; }
void portFreezeWatchHold(int) {}
int portCrashBootStage(int) { return 0; }
int portCrashBooting(void) { return 0; }
SDL_Window* aurora_get_window() { return nullptr; }
void portRestartAfterLoss(int, int) { // restart.cpp's restartNow: the settings, then the program, given the environment
  if (!sCanStart) {
    return;
  }
  portSettingsSave();
  sStarts++;
  longjmp(sNextStart, 1);
}
void portQuitNow(const char*) { longjmp(sNextStart, 2); }
bool aurora_render_worker_busy(uint32_t* done, uint32_t* making) { // (its driver never comes back)
  *done = 7, *making = 0;
  return true;
}
int portResumeEndWords(void) { return 1; }
void portFlightMark(const char*, ...) {}
void portLogPipeSettle(unsigned) {}
void portCrashEndStuck(void) { longjmp(sNextStart, 3); }
}

static int* safe() { return portSettingsFind("safe_graphics"); }
static std::string text() {
  std::ifstream f(sFile, std::ios::binary);
  std::stringstream s;
  s << f.rdbuf();
  return s.str();
}
static bool has(const char* line) { return ("\n" + text()).find(std::string("\n") + line + "\n") != std::string::npos; }

// the next start: settings.txt read, then what the run before handed over (portSafeGraphicsStart)
static void start() {
  portSettingsHoldSavesFor(PORT_HOLD_SAVES_BATTLE, 0);
  testSettingsForget();
  testSettingsRead();
  portGpuLostTaken();
}
// the graphics go: 1 the program started again, 2 it ended
static int lose(const char* press) {
  SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "TTYD_GPU_LOST_PRESS", press, true);
  const int how = setjmp(sNextStart);
  if (how == 0) {
    act();
  }
  return how;
}

int main(int argc, char** argv) {
  const std::string folder = std::string(argc > 1 ? argv[1] : ".") + "/gpu_lost_next_test_user";
  SDL_CreateDirectory(folder.c_str());
  sFile = folder + "/settings.txt";
  portSettingsDeclare("safe_graphics", 0, 0, 1);
  int* music = portSettingsDeclare("test_music", 5, 0, 10); // (the player's, which a shared battle has as the host's)
  int* lost = portSettingsDeclare("hd_lost", 0, 0, 9); // (hd_textures.cpp's)
  int* question = portSettingsDeclare("hd_lost_ask", 0, 0, 1);
  testSettingsAt(folder.c_str());
  SDL_Environment* env = SDL_GetEnvironment();
  const std::string file = "test_music=3\nquick_resume=1\n";
  const auto fresh = [&] {
    std::ofstream(sFile, std::ios::binary) << file;
    start();
    *sCount = *sAt = *sSay = 0;
  };

  // nothing held: as before
  fresh();
  check(lose("again") == 1 && has("gpu_lost=1") && has("gpu_lost_say=1"), "a first loss: started again, counted in settings.txt");
  start();
  check(*sCount == 1 && *sSay == 1, "... and the next start knows it");
  check(SDL_GetEnvironmentVariable(env, "TTYD_GPU_LOST_NEXT") == nullptr, "... which hands nothing on to a later restart");

  // a guest's shared battle holds settings.txt, the host's values in memory
  fresh();
  portSettingsHoldSavesFor(PORT_HOLD_SAVES_BATTLE, 1);
  *music = 9;
  check(lose("again") == 1 && text() == file, "in a shared battle: settings.txt isn't the host's");
  start();
  check(*sCount == 1 && *sSay == 1 && has("gpu_lost=1"), "... the next start says why, and counts it");
  check(*music == 3, "... on the player's own settings");
  portSettingsHoldSavesFor(PORT_HOLD_SAVES_BATTLE, 1);
  *music = 9;
  check(lose("safe") == 1, "the second within minutes: asked, Safe graphics pressed");
  check(std::string(SDL_GetEnvironmentVariable(env, "TTYD_SAFE_GRAPHICS") != nullptr
                        ? SDL_GetEnvironmentVariable(env, "TTYD_SAFE_GRAPHICS") : "") == "1",
        "... on as the next start opens the graphics card");
  start();
  check(*safe() == 1 && has("safe_graphics=1") && *sCount == 2, "... and its setting on from then on");
  check(SDL_GetEnvironmentVariable(env, "TTYD_SAFE_GRAPHICS") == nullptr, "... no longer the variable's");
  check(has("test_music=3") && !has("test_music=9"), "... the player's own settings as they were");

  // the program can't start (or a phone's app): what the next start needs is in settings.txt past the hold
  *safe() = 0;
  sSafePressed = false;
  fresh();
  portSettingsHoldSavesFor(PORT_HOLD_SAVES_BATTLE, 1);
  *music = 9;
  sCanStart = false;
  check(lose("again") == 2, "no program could be started: said, and closed");
  check(SDL_GetEnvironmentVariable(env, "TTYD_GPU_LOST_NEXT") == nullptr, "... nothing left in this one's environment");
  check(has("gpu_lost=1") && has("gpu_lost_say=2") && has("test_music=3") && has("quick_resume=1"),
        "... the loss in settings.txt, the rest of it as it was");
  sCanStart = true;

  // settings.txt can't be read for the whole run, start after start: the count goes from one to the next
  fresh();
  portSettingsHoldSavesFor(PORT_HOLD_SAVES_UNREAD, 1);
  check(lose("again") == 1 && text() == file, "settings.txt unread: not written over");
  start();
  check(*sCount == 1, "... the loss counted all the same");
  sStarts = 0;
  check(lose("close") == 2 && sStarts == 0, "... so the next one asks, never round and round");
  portSettingsHoldSavesFor(PORT_HOLD_SAVES_UNREAD, 0);

  // the driver never comes back, and the main thread with it: the player had just changed a setting, whose applying may
  // be what it is stuck in
  fresh();
  *music = 8;
  gApplied = 0;
  int secs = 30;
  const int ended = setjmp(sNextStart);
  while (ended == 0 && secs < 300) {
    hangWatch(secs++, 30);
  }
  check(ended == 3 && gApplied == 0, "a driver that never comes back: ended by the watch, no setting applied from its thread");
  check(has("gpu_lost=1") && has("gpu_lost_say=2") && has("test_music=3") && has("quick_resume=1"),
        "... the loss in settings.txt, the rest of it as it was");
  start();
  check(*sCount == 1 && *sSay == 2, "... and the next start says so");

  // lost while HD textures are made: the question waits for the next start, however settings.txt is
  static const char* const kHd[] = {"hd_lost", "hd_lost_ask"};
  for (const int hold : {0, int(PORT_HOLD_SAVES_BATTLE), int(PORT_HOLD_SAVES_UNREAD)}) {
    fresh();
    *lost = *question = 0;
    if (hold != 0) {
      portSettingsHoldSavesFor(hold, 1);
    }
    *lost = 2, *question = 1;
    portGpuLostKeep(kHd, 2);
    check((hold == PORT_HOLD_SAVES_UNREAD) == (text() == file), "lost while HD textures are made: a file that can't be read isn't written over");
    portSettingsHoldSavesFor(PORT_HOLD_SAVES_UNREAD, 0);
    start();
    check(*lost == 2 && *question == 1 && has("hd_lost_ask=1") && has("test_music=3"),
          hold == 0 ? "... asked at the next start" : hold == PORT_HOLD_SAVES_BATTLE ? "... from a shared battle too" : "... and from a file that couldn't be read");
    check(SDL_GetEnvironmentVariable(env, "TTYD_GPU_LOST_KEEP") == nullptr, "... handed on once");
  }

  // a setup code's look at the player's settings (presets.cpp): his, whatever the file or the memory has, and whether
  // settings.txt has them
  const auto mine = [](int* held) {
    char* lines = portSettingsText(held);
    const std::string all = lines != nullptr ? std::string("\n") + lines : "";
    SDL_free(lines);
    return all;
  };
  int held = -1;
  fresh();
  portSettingsSave();
  *music = 4;
  check(portSettingsSaved() == 0 && mine(&held).find("\ntest_music=4\n") != std::string::npos && held == 0,
        "a setting just changed: known, and not in settings.txt yet");
  const std::string stuck = sFile + ".tmp";
  SDL_CreateDirectory(stuck.c_str());
  portSettingsSave();
  check(portSettingsSaved() == 0 && has("test_music=3") && mine(&held).find("\ntest_music=4\n") != std::string::npos,
        "settings.txt can't be written: as it was, and the new value is the one told");
  SDL_RemovePath(stuck.c_str());
  portSettingsSave();
  check(portSettingsSaved() == 1 && has("test_music=4"), "... and once it can be, it has them");
  portSettingsHoldSavesFor(PORT_HOLD_SAVES_BATTLE, 1);
  *music = 9;
  check(mine(&held).find("\ntest_music=4\n") != std::string::npos && held == 1 && portSettingsSaved() == 0,
        "in a shared battle: the file's, not the host's");
  portSettingsHoldSavesFor(PORT_HOLD_SAVES_BATTLE, 0);
  *music = 4;
  portSettingsHoldSavesFor(PORT_HOLD_SAVES_UNREAD, 1);
  SDL_RemovePath(sFile.c_str());
  check(mine(&held).find("\ntest_music=4\n") != std::string::npos && held == 1 && portSettingsSaved() == 0,
        "settings.txt unread: what this run has");
  portSettingsHoldSavesFor(PORT_HOLD_SAVES_UNREAD, 0);

  int c = 0, a = 0, w = 0, p = 0;
  check(!portGpuLostHanded("2:5", &c, &a, &w, &p) && !portGpuLostHanded("12:5:1:0", &c, &a, &w, &p) &&
            !portGpuLostHanded(nullptr, &c, &a, &w, &p) && portGpuLostHanded("2:5:1:1", &c, &a, &w, &p) && c == 2 && a == 5 && w == 1 && p == 1,
        "one that isn't whole is left alone");
  std::printf("gpu_lost_next_test: %s\n", sFailed ? "FAILED" : "ok");
  return sFailed != 0;
}
