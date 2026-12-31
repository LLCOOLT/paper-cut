// The remake's one-time work before the game starts (port/include/port/remake_icons.h portRemakePrepareFirst).
//
// With the player's own remake linked, a first start (or the first after an update or a new link) made the remake's
// names, the sound tables (with the remake's music on), the 2D sets (icons, Tattle pictures, menus and windows:
// remake_art_auto.cpp) and, with Remake rooms on, the
// bridge table and the room scripts while the game booted and played its first rooms: the corner line "Getting the
// remake's art ready", work on several threads beside the game's loading, and the sets swapped in at a quiet frame
// later (a player on Linux: "a little hitch ... load AND build the remake graphics at the same time"). Here the same
// work is done first, between the launcher's Play and the game's first frame, behind the "Preparing graphics" stage
// (warmup.cpp's look: a bar, any button, key, click or tap starts the game at once), so the game's first frame
// already has every set registered (port/mods/mods.cpp's start) and nothing is swapped on screen. What a press or
// the time limit leaves is made while the game runs, as before. Every part is kept in the user folder (names
// remake_names.tsv, the bridge remake_bridge.tsv, the scripts' cache, the sets' ready.txt), so a later start finds
// nothing to do: no stage, one log line. RecompLauncher's setup step (--prepare, main_aurora.c) runs it windowless.
//
// The log: "[remake prepare] started: ...", "[remake prepare] done in N ms: ..." (or "stopped ...", "skipped by the
// player ..."), "[remake prepare] nothing to prepare: ..." on a later start.
#include "../settings_ui.h"
#include "remake_art_auto.h"

#include "port/aurora_pc.h"
#include "port/gpu_start.h"
#include "port/labs.h"
#include "port/practice.h"
#include "port/quit.h"
#include "port/remake_3d.h"
#include "port/remake_bridge.h"
#include "port/remake_elf.h"
#include "port/remake_icons.h"
#include "port/remake_music.h"
#include "port/remake_names.h"
#include "port/remake_script_prep.h"
#include "port/tr.h"

#include <SDL3/SDL.h>
#include <aurora/aurora.h>
#include <imgui.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

extern "C" void portWatchdogFrame(void);       // crash_pc.c (port/platform.h, C only)
extern "C" int portRemake3dStatesStart(void); // remake_3d.cpp: the room scripts' thread
extern "C" int rvDataLoad(void);              // remake_sound_tables_pc.c: the sound tables (made once, cached)
extern "C" int rvDataBusy(void);

namespace {

constexpr const char* kLab = "remake_icons"; // (remake_art_auto.cpp's: the 2D sets make themselves under it)

struct Set {
  const char* name;
  int (*state)(int* done, int* total);
  void (*start)(void);
  void (*step)(void);
};
const Set kSets[2] = {
    {"icons", portRemakeIconsPrepState, portRemakeIconsPrepare, portRemakeIconsStep},
    {"windows", portRemakeUiPrepState, portRemakeUiPrepare, portRemakeUiStep},
};

struct Work {
  bool names = false;   // the names wanted (any of the remake's is read through them)
  bool rooms = false;   // Remake rooms chosen: the bridge table and the room scripts too
  bool sets = false;    // the 2D sets make themselves (their Lab)
  // the remake's sound tables (with its music on): its music files' own volumes are in them. Made in the
  // game, a first start's first minute of remake music played at full until they came, then eased down (a 4 dB
  // drop on Twilight Town's): made here, the first song already has its volume
  bool sound = false, soundDone = false, soundAsked = false;
  bool namesDone = false, namesAsked = false, bridgeDone = false, scriptsDone = false, scriptsStarted = false;
  // the room scripts waited for: only on a start that shows the stage anyway (their cached read takes about a
  // second each start: alone, they go on behind the title as before, the first room waiting if it must)
  bool waitScripts = false;
  int setState[2] = {PORT_REMAKE_PREP_NO_FILES, PORT_REMAKE_PREP_NO_FILES};
  int setDone[2] = {0, 0}, setTotal[2] = {0, 0};
  bool setMade[2] = {false, false}; // started here (said in the last line)
  int percent = 0;
};

bool setBusy(int state) { return state == PORT_REMAKE_PREP_NOT_MADE || state == PORT_REMAKE_PREP_RUNNING; }

const char* stateName(int state) {
  switch (state) {
  case PORT_REMAKE_PREP_NO_FILES:
    return "no files";
  case PORT_REMAKE_PREP_NOT_MADE:
    return "not made";
  case PORT_REMAKE_PREP_RUNNING:
    return "being made";
  case PORT_REMAKE_PREP_READY:
    return "ready";
  default:
    return "failed";
  }
}

// one look and one step of each part (main thread; cheap: the work itself is on the parts' own threads). True once
// nothing is left
bool step(Work& w) {
  const char* user = portPracticeUserDir();
  if (w.names && !w.namesDone) {
    if (rtNamesReady() != 0) {
      w.namesDone = true;
    } else if (rtNamesBusy() == 0) {
      if (rtNamesLoad(user) != 0) {
        w.namesDone = true;
      } else {
        if (w.namesAsked) {
          w.namesDone = true; // (the scan ended without them: the files can't be read; the parts miss as before)
        } else {
          w.namesAsked = true;
          rtNamesBuildAsync(user);
        }
      }
    }
  }
  const bool namesKnown = !w.names || w.namesDone;
  // the bridge after the names (its stamp names the files by keys), the room scripts after the bridge (their states
  // look rows up in it): each on its own thread, as in the game
  if (w.rooms && namesKnown && !w.bridgeDone) {
    w.bridgeDone = portRemakeBridgeReady() != 0;
  }
  if (w.rooms && w.bridgeDone && !w.scriptsDone) {
    if (!w.scriptsStarted) {
      w.scriptsStarted = portRemake3dStatesStart() != 0;
      w.scriptsDone = !w.scriptsStarted; // (its thread can't start: nothing to wait for)
    }
    if (w.scriptsStarted && portRemakeScriptReady() != 0) {
      w.scriptsDone = true;
    }
  }
  if (w.sound && namesKnown && !w.soundDone) {
    // (its own thread: rvDataLoad starts it and says when the tables are there; not busy after asking: none to make)
    const bool asked = w.soundAsked;
    w.soundAsked = true;
    if (rvDataLoad() != 0) {
      w.soundDone = true;
      // (its own line: the stage's other lines keep their words. tests: remake_first_sound)
      std::printf("[remake prepare] sound tables ready (%s)\n", asked ? "made now" : "kept from before");
      std::fflush(stdout);
    } else if (asked && rvDataBusy() == 0) {
      w.soundDone = true;
      std::printf("[remake prepare] sound tables: none made (the remake's sound data can't be read)\n");
      std::fflush(stdout);
    }
  }
  bool setsLeft = false;
  if (w.sets) {
    // (the disc's files read through the game's open disc: a few a frame, as the sets' own steps take them)
    for (int k = 0; k < 4; k++) {
      for (const Set& s : kSets) {
        s.step();
      }
    }
    bool running = false;
    for (int i = 0; i < 2; i++) {
      w.setState[i] = kSets[i].state(&w.setDone[i], &w.setTotal[i]);
      running = running || w.setState[i] == PORT_REMAKE_PREP_RUNNING;
    }
    // one set at a time, icons first, once the names are known (remake_art_auto.cpp's order)
    for (int i = 0; i < 2 && !running && namesKnown; i++) {
      if (w.setState[i] == PORT_REMAKE_PREP_NOT_MADE) {
        std::printf("[remake art] %s: made by itself (%s)\n", kSets[i].name, rmauto::where());
        std::fflush(stdout);
        kSets[i].start();
        w.setMade[i] = true;
        w.setState[i] = kSets[i].state(&w.setDone[i], &w.setTotal[i]);
        break;
      }
    }
    setsLeft = setBusy(w.setState[0]) || setBusy(w.setState[1]);
  }
  // how far: the names a tenth, the bridge and scripts (rooms) a third, the sets the rest by their pieces
  float done = 0.f, all = 0.f;
  if (w.names) {
    all += 10.f;
    done += w.namesDone ? 10.f : 0.f;
  }
  if (w.sound) {
    all += 10.f;
    done += w.soundDone ? 10.f : 0.f;
  }
  if (w.rooms) {
    all += 35.f;
    done += (w.bridgeDone ? 20.f : 0.f) + (w.scriptsDone ? 15.f : 0.f);
  }
  if (w.sets) {
    for (int i = 0; i < 2; i++) {
      all += 30.f;
      done += !setBusy(w.setState[i]) ? 30.f
              : w.setState[i] == PORT_REMAKE_PREP_RUNNING && w.setTotal[i] > 0
                  ? 30.f * std::min(1.f, static_cast<float>(w.setDone[i]) / static_cast<float>(w.setTotal[i]))
                  : 0.f;
    }
  }
  w.percent = std::max(w.percent, all > 0.f ? std::min(99, static_cast<int>(done * 100.f / all)) : 0);
  return namesKnown && (!w.sound || w.soundDone) && (!w.rooms || (w.bridgeDone && (w.scriptsDone || !w.waitScripts))) &&
         !setsLeft;
}

// what is left, for the log
void describe(const Work& w, char* out, size_t size) {
  std::snprintf(out, size, "names %s; bridge and room scripts %s; icons %s%s, windows %s%s",
                !w.names ? "not wanted" : w.namesDone ? "ready" : "being made",
                !w.rooms ? "not wanted (Remake rooms off)"
                : !w.bridgeDone ? "being made"
                : w.scriptsDone ? "ready"
                                : "ready, the scripts read behind the title",
                !w.sets ? "not wanted" : stateName(w.setState[0]), w.setMade[0] ? " (made now)" : "",
                !w.sets ? "not wanted" : stateName(w.setState[1]), w.setMade[1] ? " (made now)" : "");
}

bool envOn(const char* k) {
  const char* v = SDL_getenv(k);
  return v != nullptr && v[0] != '\0' && std::strcmp(v, "0") != 0;
}

} // namespace

extern "C" int portRemakePrepareFirst(int windowless) {
  const char* first = SDL_getenv("TTYD_REMAKE_PREPARE_FIRST");
  if (first != nullptr && std::strcmp(first, "0") == 0) {
    return 0;
  }
  // scripted runs (tests, sweeps) keep the old order (the sets made while the game runs: the rmauto rows), unless
  // $TTYD_REMAKE_PREPARE_FIRST=1 asks; RecompLauncher's setup step always prepares
  if (!windowless && !envOn("TTYD_REMAKE_PREPARE_FIRST") &&
      (SDL_getenv("TTYD_FAST") != nullptr || SDL_getenv("TTYD_INPUT") != nullptr ||
       SDL_getenv("TTYD_MAP") != nullptr)) {
    return 0;
  }
  const char* folder = portRemakeMusicFolder();
  if (folder == nullptr || folder[0] == '\0' || rtRemakeVersion() != RT_REMAKE_SUPPORTED) {
    return 1; // (no remake linked, or another release of it: nothing of the remake's is read)
  }
  // the game's disc is open (portAuroraOpenDisc): the sets read it through the game's own, never open it again
  rmauto::gameDisc() = true;
  Work w;
  w.names = true;
  w.rooms = portRemakeMapsChosen() != 0;
  w.sets = portLabOn(kLab) != 0;
  w.sound = portRemakeMusicOn() != 0;
  const Uint64 start = SDL_GetTicks();
  if (step(w)) {
    char what[320];
    describe(w, what, sizeof(what));
    std::printf("[remake prepare] nothing to prepare: %s\n", what);
    std::fflush(stdout);
    portRemakeArtRefresh();
    return 1;
  }
  {
    char what[320];
    describe(w, what, sizeof(what));
    std::printf("[remake prepare] started (%s): %s\n", windowless ? "RecompLauncher's setup step" : "before the game",
                what);
    std::fflush(stdout);
  }
  rmauto::preparing() = true;
  w.waitScripts = true;
  const char* limitEnv = SDL_getenv("TTYD_REMAKE_PREPARE_SECONDS");
  // (a player's start: five minutes at most, then the game, the rest made while it runs; the setup step has no
  // game to start, so it waits longer: a slow phone-class CPU)
  const int limitS = limitEnv != nullptr && SDL_atoi(limitEnv) > 0 ? SDL_atoi(limitEnv) : windowless ? 1800 : 300;
  const char* how = "done";
  bool finished = false;
  if (windowless) {
    int said = -1;
    while (!(finished = step(w))) {
      if (SDL_GetTicks() - start >= static_cast<Uint64>(limitS) * 1000) {
        how = "stopped at its time limit";
        break;
      }
      if (w.percent / 5 != said) {
        said = w.percent / 5;
        // (RecompLauncher's progress line, after the disc's art: 0.95 to 0.99)
        std::printf("progress %.2f Getting the remake's art ready (%d%%)\n", 0.95 + 0.04 * w.percent / 100.0,
                    w.percent);
        std::fflush(stdout);
      }
      SDL_Delay(10);
    }
  } else {
    static const bool scripted = SDL_getenv("TTYD_INPUT") != nullptr; // (a script's presses are the game's)
    gPortLauncherShown = true; // a tap reaches Dear ImGui here as on the launcher (settings_ui.cpp)
    portQuitFramesPause(1);
    int frames = 0;
    while (!(finished = step(w))) {
      if (SDL_GetTicks() - start >= static_cast<Uint64>(limitS) * 1000) {
        how = "stopped at its time limit";
        break;
      }
      portAuroraBeginFrame(); // exits the program if the window is closed
      portWatchdogFrame();    // a frame drawn ($TTYD_WATCHDOG: the wait is no hang)
      const bool skip = !scripted && portPreparingSkipPressed() != 0;
      char line[96];
      std::snprintf(line, sizeof(line), portTr("Getting the remake's art ready: %d%%"), w.percent);
      portPreparingStageDraw(static_cast<float>(SDL_GetTicks() - start) / 1000.f, line, w.percent);
      portAuroraEndFrame(); // (the frame ended on a skip too: the next one begun is the game's or the warmup's)
      portGpuStartFrame(); // the first frame drawn: the graphics API started (port/include/port/gpu_start.h)
      frames++;
      if (skip) {
        how = "skipped by the player";
        break;
      }
    }
    portQuitFramesPause(0);
    gPortLauncherShown = false;
    portUiReleaseInput(); // the game gets the keyboard and controller
    std::printf("[remake prepare] the stage shown %d frames\n", frames);
  }
  rmauto::preparing() = false;
  portRemakeArtRefresh(); // (the game's registration, next, reads the sets as they are now)
  char what[320];
  describe(w, what, sizeof(what));
  std::printf("[remake prepare] %s in %llu ms: %s%s\n", how, static_cast<unsigned long long>(SDL_GetTicks() - start),
              what, finished ? "" : " (the rest made while the game runs)");
  std::fflush(stdout);
  return finished ? 1 : 0;
}
