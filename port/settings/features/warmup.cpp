// "Preparing graphics": before the game starts, wait until Aurora has built
// every pipeline it knows of (the bundled seed, data/initial_pipeline_cache.db,
// tools/port/pipeline_cache.py; and the player's own cache), on a stage in the
// launcher's style with how far it has got. Without it, a model drawn for the
// first time before its pipeline is ready is skipped, and a scene waiting on a
// character it can't see stalls (the guards in Rogueport's square, on a fresh
// install). Built once: later starts find them in the cache and go straight on.
//
// The log says how long it took and how many it built ("[warmup] ..."), and
// Aurora logs each pipeline a draw still has to build afterwards ("Pipeline
// built on demand", port/patches/aurora/0081): one the seed misses. The
// custom draws' pipelines (the remake look's light, characters and filters:
// worker_pipelines.cpp, their own seed) build ahead on their own thread, started
// just before this wait, and the wait counts them too (12-06: a fresh install's
// first room built 37 of them in its first frame, 16 s).
// A room's fade held closed for its graphics (fadedrv.c portFadeHeld: those pipelines, a remake room's cover) is
// plain black: past 2 s a small sign in this look says why (holdSign, below).
// TTYD_WARMUP=1 waits in scripted runs too (tests/port/testpass/
// gfx_seed_no_on_demand.json; a run's own empty cache, TTYD_CACHE_DIR).
#include "../launcher_look.h"
#include "../launcher_shot.h"
#include "../launcher_style.h"
#include "../settings_ui.h"
#include "port/aurora_pc.h"
#include "port/button_markup.h"
#include "port/gpu_start.h"
#include "port/layout.h"
#include "port/link_wait.h"
#include "port/menu_buttons.h"
#include "port/menu_tap.h"
#include "port/quit.h"
#include "port/remake_3d.h"
#include "port/remake_movie.h"
#include "port/remake_music.h"
#include "port/screen_live.h"
#include "port/settings.h"
#include "port/spm.h"
#include "port/sticker_star.h"
#include "port/tr.h"
#include "port/worker_pipelines.h"

#include <SDL3/SDL.h>
#include <aurora/aurora.h>
#include <aurora/gfx.h>
#include <dolphin/gx/GXAurora.h> // AuroraRequestNormalBuffer, AuroraSetPipelineWarmupBoost
#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <atomic>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <thread>

extern "C" void portWatchdogFrame(void); // crash_pc.c (port/platform.h, C only)
extern "C" void portInterpReplayForget(void); // interp_replay_aurora.c (port/interp_replay.h)
extern "C" void portShotRequest(const char* name); // shot_aurora.c (port/platform.h, C only)

namespace {

// any key, click, tap or button this frame
bool skipPressed() {
  bool skip = ImGui::IsMouseClicked(ImGuiMouseButton_Left);
  for (int k = ImGuiKey_NamedKey_BEGIN; k < ImGuiKey_NamedKey_END && !skip; k++) {
    skip = ImGui::IsKeyPressed(static_cast<ImGuiKey>(k), false);
  }
  return skip;
}

// a ring of paper dots, the gold one going round (the bar's colours)
void paperRing(ImDrawList* dl, ImVec2 c, float ring, float dot, float shadow, float seconds) {
  const int lit = static_cast<int>(seconds * 10.f) % 8;
  for (int i = 0; i < 8; i++) {
    const float a = 6.2831853f * static_cast<float>(i) / 8.f - 1.5707963f;
    const ImVec2 p(c.x + std::cos(a) * ring, c.y + std::sin(a) * ring);
    const int behind = (lit - i + 8) % 8; // (0: the gold one; the three before it fading)
    dl->AddCircleFilled(ImVec2(p.x + 1.5f * shadow, p.y + 2.f * shadow), dot, IM_COL32(20, 10, 30, 110));
    dl->AddCircleFilled(p, dot, behind == 0 ? kGold : behind < 3 ? IM_COL32(250, 222, 150, 255) : kPaper);
  }
}

// the stage, into the open frame: head; line (a percent or a count, in gold; nullptr none); a paper bar fraction
// full (< 0: none), or a spinner in its place (spin); the note. The stage's foot (below the note) in *bottom.
void drawStageOf(float seconds, const char* head, const char* line, float fraction, bool spin, const char* note,
                 float* bottom = nullptr) {
  const float scale = launcherUiScale(1.f);
  launcherStyleInit(scale);
  ImVec2 stageMin, stageMax;
  launcherBackdrop(seconds, scale, &stageMin, &stageMax);
  ImDrawList* dl = ImGui::GetForegroundDrawList();
  const float fontScale = ImGui::GetIO().FontGlobalScale;
  const float cx = (stageMin.x + stageMax.x) * 0.5f;
  const float cy = (stageMin.y + stageMax.y) * 0.5f;
  const float headSize = gLauncherFonts.title->FontSize * fontScale * 1.25f;
  const float bodySize = gLauncherFonts.heading->FontSize * fontScale * 1.2f;
  const bool bar = fraction >= 0.f;
  const ImVec2 hs = gLauncherFonts.title->CalcTextSizeA(headSize, FLT_MAX, 0.f, head);
  const ImVec2 ls =
      line != nullptr ? gLauncherFonts.heading->CalcTextSizeA(bodySize * 1.4f, FLT_MAX, 0.f, line) : ImVec2(0.f, 0.f);
  const ImVec2 ns = gLauncherFonts.heading->CalcTextSizeA(bodySize * 0.8f, FLT_MAX, 0.f, note);
  const float barH = 14.f * scale;
  const float spinR = 13.f * scale;
  const float block = bar ? barH + 12.f * scale : spin ? spinR * 2.f + 12.f * scale : 0.f;
  float y = cy - (hs.y + ls.y + ns.y + 6.f * scale + (line != nullptr ? 8.f * scale : 0.f) + block +
                  (line == nullptr && block == 0.f ? 6.f * scale : 0.f)) *
                     0.5f;
  launcherOutlinedText(dl, gLauncherFonts.title, headSize, ImVec2(cx - hs.x * 0.5f, y), head, kPaper, kCurtain,
                       4.f * scale);
  y += hs.y + 6.f * scale;
  if (line != nullptr) {
    launcherOutlinedText(dl, gLauncherFonts.heading, bodySize * 1.4f, ImVec2(cx - ls.x * 0.5f, y), line, kGold,
                         IM_COL32(60, 20, 30, 255), 3.f * scale);
    y += ls.y + 8.f * scale;
  }
  if (bar) {
    // a paper progress bar: cream track, gold fill
    const float barW = std::min(stageMax.x - stageMin.x - 40.f * scale, 420.f * scale);
    const ImVec2 b0(cx - barW * 0.5f, y), b1(cx + barW * 0.5f, y + barH);
    dl->AddRectFilled(ImVec2(b0.x + 3.f * scale, b0.y + 4.f * scale), ImVec2(b1.x + 3.f * scale, b1.y + 4.f * scale),
                      IM_COL32(20, 10, 30, 110), barH * 0.5f);
    dl->AddRectFilled(b0, b1, kPaper, barH * 0.5f);
    if (fraction > 0.f) {
      dl->AddRectFilled(ImVec2(b0.x + 2.f * scale, b0.y + 2.f * scale),
                        ImVec2(b0.x + 2.f * scale + (barW - 4.f * scale) * std::min(fraction, 1.f), b1.y - 2.f * scale),
                        kGold, barH * 0.5f);
    }
    y += barH + 12.f * scale;
  } else if (spin) {
    // no count to show
    paperRing(dl, ImVec2(cx, y + spinR), spinR, 3.2f * scale, scale, seconds);
    y += spinR * 2.f + 12.f * scale;
  }
  launcherOutlinedText(dl, gLauncherFonts.heading, bodySize * 0.8f, ImVec2(cx - ns.x * 0.5f, y), note, kPaper,
                       IM_COL32(60, 20, 30, 255), 2.f * scale);
  if (bottom != nullptr) {
    *bottom = y + ns.y;
  }
  launcherStyleEnd();
}

// "Preparing graphics", how far (percent < 0: no count and no bar), the note
void drawStage(float seconds, int percent) {
  char line[64];
  std::snprintf(line, sizeof(line), "%d%%", percent);
  drawStageOf(seconds, portTr("Preparing graphics"), percent >= 0 ? line : nullptr,
              percent >= 0 ? static_cast<float>(percent) / 100.f : -1.f, false,
              portTr("Only the first time. Press any button to start now."));
}

// --- A link's stage (port/include/port/link_wait.h): the same stage, while a game or a folder is read ---

std::thread::id sFrameThread; // (the thread that begins the frames: the only one the stage is presented from)
bool sLinkPresenting = false;

// the back button (a controller's own, the keyboard's Escape, Android's back) or the mouse's right button
bool linkBackPressed() {
  return portMenuUiPressed(PORT_MENU_BACK) || ImGui::IsKeyPressed(ImGuiKey_Escape, false) ||
         ImGui::IsKeyPressed(ImGuiKey_AppBack, false) || ImGui::IsMouseClicked(ImGuiMouseButton_Right);
}

// the link's stage for this frame; true when Cancel was pressed (by its button, a tap, a click, or back)
bool drawLinkStage(float seconds, const PortLinkState& st) {
  char line[96] = "";
  float fraction = -1.f;
  if (st.total > 0) {
    std::snprintf(line, sizeof(line), portTr(st.countFormat != nullptr ? st.countFormat : "%d of %d files"),
                  std::min(st.done, st.total), st.total);
    fraction = static_cast<float>(st.done) / static_cast<float>(st.total);
  } else if (st.done > 0) {
    std::snprintf(line, sizeof(line), portTr("%d files read"), st.done);
  } else if (st.listed > 0) {
    std::snprintf(line, sizeof(line), portTr("%d files found"), st.listed);
  }
  const char* note = st.cancelled      ? portTr("Cancelling...")
                     : st.note != nullptr ? portTr(st.note)
                                         : portTr("Reading your own files, on this device only. A large folder takes a while.");
  float bottom = 0.f;
  drawStageOf(seconds, portTr(st.what), line[0] != '\0' ? line : nullptr, fraction, fraction < 0.f, note, &bottom);
  if (!st.cancellable || st.cancelled) {
    return false;
  }
  if (st.anyPressStops) {
    return skipPressed() || linkBackPressed(); // (its note says so: no button of its own)
  }
  // Cancel: a paper button under the note, focused, so a tap, a click, a controller's confirm or Enter presses it
  const float scale = launcherUiScale(1.f);
  launcherStyleInit(scale);
  ImGui::PushFont(gLauncherFonts.body);
  const char* label = portButtonsUi(portTr("{B} Cancel"));
  const ImVec2 size(ImGui::CalcTextSize(label).x + 48.f * scale, ImGui::GetFrameHeight() + 12.f * scale);
  const ImVec2 display = ImGui::GetIO().DisplaySize;
  ImGui::SetNextWindowPos(ImVec2(display.x * 0.5f, bottom + 18.f * scale), ImGuiCond_Always, ImVec2(0.5f, 0.f));
  ImGui::SetNextWindowSize(ImVec2(size.x + 24.f * scale, size.y + 24.f * scale), ImGuiCond_Always);
  ImGui::SetNextWindowFocus();
  bool pressed = false;
  if (ImGui::Begin("##link_cancel", nullptr,
                   ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoMove |
                       ImGuiWindowFlags_NoSavedSettings)) {
    pressed = launcherButton(label, size, scale);
    ImGui::SetItemDefaultFocus();
  }
  ImGui::End();
  ImGui::PopFont();
  launcherStyleEnd();
  return pressed || linkBackPressed();
}

// portLinkRun's presenter: work on a thread of its own, the stage presented frame by frame until it is done (shown
// only past a quarter of a second). Only between frames on the frame's thread, no window of a page open.
int presentLink(void (*work)(void*), void* user) {
  ImGuiContext* g = ImGui::GetCurrentContext();
  if (sLinkPresenting || g == nullptr || !g->WithinFrameScope || g->CurrentWindowStack.Size > 1 ||
      std::this_thread::get_id() != sFrameThread) {
    return 0;
  }
  sLinkPresenting = true;
  std::atomic<bool> finished{false};
  std::thread worker([&] {
    work(user);
    finished.store(true);
  });
  const Uint64 start = SDL_GetTicks();
  while (!finished.load() && SDL_GetTicks() - start < 250) {
    SDL_Delay(2);
  }
  if (!finished.load()) {
    PortLinkState st{};
    portLinkState(&st);
    std::printf("[link] %s: shown after %llu ms\n", st.what, static_cast<unsigned long long>(SDL_GetTicks() - start));
    std::fflush(stdout);
    portInterpReplayForget(); // (the frame being recorded for the in-between frames is cut by these)
    const bool launcherWas = gPortLauncherShown;
    gPortLauncherShown = true; // a tap reaches Dear ImGui here as on the launcher (settings_ui.cpp)
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
    portQuitFramesPause(1);
    int frames = 0;
    while (!finished.load()) {
      portMenuUiFrame(); // every controller, each with its own confirm and back
      portLinkState(&st);
      if (drawLinkStage(static_cast<float>(SDL_GetTicks() - start) / 1000.f, st)) {
        portLinkCancel();
      }
      portAuroraEndFrame();
      // (the graphics API draws: without this a disc read for a minute got the "window hasn't opened" box over it, and
      // a start ended meanwhile had its API passed over for a month: port/include/port/gpu_start.h)
      portGpuStartFrame();
      launcherShotFrame(static_cast<float>(SDL_GetTicks() - start) / 1000.f); // tests: $TTYD_LAUNCHER_SHOT
      portAuroraBeginFrame(); // exits the program if the window is closed
      portWatchdogFrame();    // a frame drawn ($TTYD_WATCHDOG: the wait is no hang)
      frames++;
    }
    portQuitFramesPause(0);
    gPortLauncherShown = launcherWas;
    if (!launcherWas) {
      portUiReleaseInput(); // the game gets the keyboard and controller
    }
    std::printf("[link] %s: stage shown %d frames\n", st.what, frames);
    std::fflush(stdout);
  }
  worker.join();
  sLinkPresenting = false;
  return 1;
}

[[maybe_unused]] const bool sLinkPresenter = [] {
  portLinkSetPresenter(presentLink);
  return true;
}();

// --- A room's fade held closed for its graphics (fadedrv.c): the sign ---

constexpr double kSignAfterMs = 2000.0; // (shorter holds: nothing)
constexpr double kSignInMs = 400.0;     // (faded in: a hold ending just after never flashes it)

// An overlay (Dear ImGui's pipeline is made at its start: this needs none that could be held too), on the black, in
// the middle of the picture: the stage's ring and heading, small. Gone with the hold's last frame, before the room
// shows. The log: "[loadsign] shown ..." / "gone ...". $TTYD_LOADSIGN_SHOT: one capture, "loadsign", fully in.
void holdSign(int pageOpen) {
  static Uint64 sSince = 0;     // (the hold's first presented frame; 0: none)
  static double sUpFrom = -1.0; // (the hold's ms when it came up; -1: not up)
  static double sHeld = 0.0;
  if (!portFadeHeld()) {
    sSince = 0;
  } else if (sSince == 0) {
    sSince = SDL_GetTicks();
  }
  const double held = sSince != 0 ? static_cast<double>(SDL_GetTicks() - sSince) : -1.0;
  PortLayout layout;
  const bool show = held >= kSignAfterMs && !pageOpen && !gPortLauncherShown && !portMenuOpen() &&
                    portScreenHidden() && !portRemakeMovieCoversNow() && portLayoutGet(&layout) && layout.picH > 0.f;
  if (!show) {
    if (sUpFrom >= 0.0) {
      std::printf("[loadsign] gone, up %.0f ms\n", sHeld - sUpFrom);
      std::fflush(stdout);
      sUpFrom = -1.0;
    }
    return;
  }
  portUiInit(); // (the launcher's fonts, when no page has made them this run)
  ImFont* font = gLauncherFonts.title;
  if (font == nullptr) {
    return;
  }
  sHeld = held;
  // window points per unit of the picture's height; a phone held upright has a small picture: not below the window's
  // short side / 500 (13 pt lettering otherwise), and lower in the picture, under the touch controls' first-run tip
  const ImVec2 display = ImGui::GetIO().DisplaySize;
  const bool upright = display.y > display.x;
  const float u = std::max(layout.picH / 480.f, std::min(display.x, display.y) / 500.f);
  const char* text = portTr("Preparing graphics");
  float size = 26.f * u;
  ImVec2 extent = font->CalcTextSizeA(size, FLT_MAX, 0.f, text);
  if (extent.x > layout.picW * 0.9f) {
    size *= layout.picW * 0.9f / extent.x;
    extent = font->CalcTextSizeA(size, FLT_MAX, 0.f, text);
  }
  const float cx = layout.picX + layout.picW * 0.5f, cy = layout.picY + layout.picH * (upright ? 0.68f : 0.5f);
  const float ring = 13.f * u, gap = 14.f * u;
  const float top = cy - (ring * 2.f + gap + extent.y) * 0.5f;
  ImDrawList* dl = ImGui::GetForegroundDrawList();
  const int first = dl->VtxBuffer.Size;
  paperRing(dl, ImVec2(cx, top + ring), ring, 3.2f * u, u, static_cast<float>(held / 1000.0));
  launcherOutlinedText(dl, font, size, ImVec2(cx - extent.x * 0.5f, top + ring * 2.f + gap), text, kPaper, kCurtain,
                       2.5f * u);
  // (the whole sign faded as one, its shadows too)
  const float alpha = static_cast<float>(std::min((held - kSignAfterMs) / kSignInMs, 1.0));
  for (int i = first; i < dl->VtxBuffer.Size; i++) {
    ImU32& col = dl->VtxBuffer[i].col;
    const ImU32 a = static_cast<ImU32>(static_cast<float>((col >> IM_COL32_A_SHIFT) & 0xFF) * alpha);
    col = (col & ~IM_COL32_A_MASK) | (a << IM_COL32_A_SHIFT);
  }
  if (sUpFrom < 0.0) {
    sUpFrom = held;
    std::printf("[loadsign] shown after %.0f ms: %s (at %.0f, %.0f in the picture %.0f, %.0f %.0f x %.0f)\n", held,
                text, cx, cy, layout.picX, layout.picY, layout.picW, layout.picH);
    std::fflush(stdout);
  }
  static bool sShot = false;
  if (!sShot && alpha >= 1.f && SDL_getenv("TTYD_LOADSIGN_SHOT") != nullptr) {
    sShot = true;
    portShotRequest("loadsign");
  }
}

[[maybe_unused]] const bool sHoldSign = [] {
  portSettingsAddOverlay(holdSign, nullptr);
  return true;
}();

} // namespace

extern "C" void portPreparingStageDraw(float seconds, const char* line, int percent) {
  drawStageOf(seconds, portTr("Preparing graphics"), line, percent >= 0 ? static_cast<float>(percent) / 100.f : -1.f,
              percent < 0, portTr("Only the first time. Press any button to start now."));
}

extern "C" int portPreparingSkipPressed(void) { return skipPressed() ? 1 : 0; }

extern "C" void portPreparingWork(int done, int total) {
  static Uint64 sSince, sLast;
  static int sFrames;
  static bool sOff;
  if (done == 0) {
    // (scripted runs go straight on, as for the pipelines: portPipelineWarmupWait; the setup step has no window)
    const char* forced = SDL_getenv("TTYD_WARMUP");
    sOff = SDL_getenv("TTYD_PREPARE") != nullptr ||
           ((forced == nullptr || std::strcmp(forced, "1") != 0) &&
            (SDL_getenv("TTYD_FAST") != nullptr || SDL_getenv("TTYD_INPUT") != nullptr ||
             SDL_getenv("TTYD_MAP") != nullptr));
    sSince = SDL_GetTicks();
    sLast = 0;
    sFrames = 0;
  }
  if (sOff || total <= 0) {
    return;
  }
  const Uint64 now = SDL_GetTicks();
  if (done < total) {
    if (now - sSince < 250 || (sFrames > 0 && now - sLast < 100)) {
      return;
    }
    if (sFrames == 0) {
      gPortLauncherShown = true; // (no page or game key takes a press meanwhile, as at the stages after this one)
      portQuitFramesPause(1);
    }
    portAuroraBeginFrame(); // exits the program if the window is closed
    portWatchdogFrame();    // a frame drawn ($TTYD_WATCHDOG: the wait is no hang)
    char line[32];
    std::snprintf(line, sizeof(line), "%d / %d", done, total);
    drawStageOf(static_cast<float>(now - sSince) / 1000.f, portTr("Preparing graphics"), line,
                static_cast<float>(done) / static_cast<float>(total), false, portTr("Only the first time."));
    portAuroraEndFrame();
    portGpuStartFrame(); // the first frame drawn: the graphics API started (port/include/port/gpu_start.h)
    sLast = SDL_GetTicks();
    sFrames++;
  } else if (sFrames > 0) {
    portQuitFramesPause(0);
    gPortLauncherShown = false;
    portUiReleaseInput(); // the game gets the keyboard and controller
    std::printf("[warmup] the disc's pictures: the stage shown %d frames in %llu ms\n", sFrames,
                static_cast<unsigned long long>(now - sSince));
    std::fflush(stdout);
  }
}

extern "C" int portPreparingGraphicsWait(int (*ready)(int ms), int limitMs, int showAfterMs,
                                         PortPreparingWaitStats* out) {
  // (called inside a game frame, its Aurora frame open: the stage is drawn into it and presented, and a new one
  // begun for each next look, so the window keeps drawing and answering; the game's frame goes on in the last one)
  PortPreparingWaitStats st{};
  const Uint64 start = SDL_GetTicks();
  int got = ready(showAfterMs > 0 ? std::min(showAfterMs, limitMs) : 0);
  bool shown = false, launcherWas = false;
  Uint64 lastPresent = 0;
  while (got == 0) {
    const Uint64 now = SDL_GetTicks();
    if (now - start >= static_cast<Uint64>(limitMs)) {
      st.result = 0;
      break;
    }
    if (!shown) {
      shown = true;
      // (the frame being recorded for the in-between frames is cut by these: none replayed for it)
      portInterpReplayForget();
      launcherWas = gPortLauncherShown;
      gPortLauncherShown = true; // a tap reaches ImGui here as on the launcher (settings_ui.cpp)
      lastPresent = now;
    }
    drawStage(static_cast<float>(now - start) / 1000.f, -1);
    portAuroraEndFrame();
    const Uint64 at = SDL_GetTicks();
    if (st.frames == 0) {
      st.firstMs = static_cast<int>(at - lastPresent); // (the stage's first: its textures made)
    } else {
      st.longestGapMs = std::max(st.longestGapMs, static_cast<int>(at - lastPresent));
    }
    lastPresent = at;
    st.frames++;
    launcherShotFrame(static_cast<float>(at - start) / 1000.f); // tests: $TTYD_LAUNCHER_SHOT, its captures
    portAuroraBeginFrame(); // exits the program if the window is closed
    portWatchdogFrame();    // a frame drawn ($TTYD_WATCHDOG: the wait is no hang)
    static const bool scripted = SDL_getenv("TTYD_INPUT") != nullptr; // (a script's presses are the game's)
    if (!scripted && skipPressed()) {
      st.result = 2;
      break;
    }
    got = ready(8);
  }
  if (got != 0) {
    st.result = got;
  }
  if (shown) {
    gPortLauncherShown = launcherWas;
    portUiReleaseInput(); // the game gets the keyboard and controller
  }
  st.waitedMs = static_cast<int>(SDL_GetTicks() - start);
  if (out != nullptr) {
    *out = st;
  }
  return st.result;
}

namespace {
// Remake rooms on (GitHub #138, 0.7.0: battles dropping to a few frames a second, the game freezing for a second at
// a time): the rooms' light reads the scene's normal buffer, and the first frame that has one draws every pipeline at
// a new layout. Asked for only once the game drew (remake_3d.cpp portRemake3dFrame), the boot's warmup had been built
// at the layout before it, and every known configuration (5200 of them) was queued again at the rooms' layout behind
// the title, then built on the compile threads all through play: on a cache the build didn't fill yet (a first start
// on a new release or driver) for minutes, and each draw that needed one waited behind them, up to Aurora's budget of
// a second a frame, in the battle's first turns most of all (its stage, HUD and effects all new). Asked for here, the
// layout changes before the count below: Preparing graphics builds the pipelines the rooms draw with, behind its
// stage, and an earlier run's are found in Dawn's cache (seconds). $TTYD_REMAKE_NORMALAHEAD=0: as before.
void normalBufferAhead(const AuroraStats* stats) {
  const char* off = SDL_getenv("TTYD_REMAKE_NORMALAHEAD");
  if ((off != nullptr && off[0] == '0') || portRemakeMapsChosen() == 0) {
    return;
  }
  const uint32_t before = stats->queuedPipelines;
  AuroraRequestNormalBuffer();
  // (taken at the next frame's start, where the scene's new layout queues the known pipelines again; nothing drawn)
  portAuroraBeginFrame();
  portAuroraEndFrame();
  std::printf("[warmup] remake rooms: the normal buffer asked for before Preparing graphics (pipelines queued %u, "
              "were %u)\n",
              stats->queuedPipelines, before);
  std::fflush(stdout);
}
} // namespace

extern "C" void portPipelineWarmupWait(void) {
  // scripted runs (tests, sweeps) have fresh caches each time: no waiting there, unless TTYD_WARMUP=1 asks
  const char* forced = SDL_getenv("TTYD_WARMUP");
  if ((forced == nullptr || std::strcmp(forced, "1") != 0) &&
      (SDL_getenv("TTYD_FAST") != nullptr || SDL_getenv("TTYD_INPUT") != nullptr ||
       SDL_getenv("TTYD_MAP") != nullptr)) {
    return;
  }
  const AuroraStats* stats = aurora_get_stats();
  if (stats == nullptr) {
    return;
  }
  normalBufferAhead(stats);
  // (Aurora's queue and the custom draws' built ahead, those new to this build, GPU or driver only: an earlier run's
  // are in Dawn's cache and build behind the title, 12-11)
  const auto left = [stats] { return stats->queuedPipelines + portWorkerPipelinesAheadFreshLeft(); };
  if (left() == 0) {
    std::printf("[warmup] nothing to prepare: %u pipelines built, %u on demand so far; the custom draws': %u known, "
                "building in the background\n",
                stats->createdPipelines, stats->onDemandPipelines, portWorkerPipelinesAheadLeft());
    std::fflush(stdout);
    return;
  }
  uint32_t total = left();
  const uint32_t customAtStart = portWorkerPipelinesAheadFreshLeft();
  const uint32_t customDoneBefore = portWorkerPipelinesAheadDone();
  const uint32_t createdBefore = stats->createdPipelines;
  const Uint64 start = SDL_GetTicks();
  const char* how = "done";
  gPortLauncherShown = true; // a tap reaches ImGui here as on the launcher (settings_ui.cpp)
  // at most a minute and a half ($TTYD_WARMUP_SECONDS: a test timing the whole
  // warmup), and any key, click, tap or button starts the game at once: Aurora
  // goes on building in the background either way
  const char* limitEnv = SDL_getenv("TTYD_WARMUP_SECONDS");
  const int limitS = limitEnv != nullptr && SDL_atoi(limitEnv) > 0 ? SDL_atoi(limitEnv) : 90;
  portQuitFramesPause(1);
  // (the cores the game would use, idle while it waits: more compile threads on the warmup's queue meanwhile, Aurora's
  // AuroraSetPipelineWarmupBoost. A first start with the remake rooms queued 10000 at 3 threads and ran out of time,
  // the rest built through play, GitHub #138. $TTYD_WARMUP_BOOST=<n>: at most n, 0 none)
  const char* boostEnv = SDL_getenv("TTYD_WARMUP_BOOST");
  const uint32_t boost = AuroraSetPipelineWarmupBoost(boostEnv != nullptr ? static_cast<u32>(SDL_atoi(boostEnv)) : 16u);
  const char* skipEnv = SDL_getenv("TTYD_WARMUP_SKIP_AT"); // tests: a button pressed at that frame of the stage
  int pressIn = skipEnv != nullptr ? SDL_atoi(skipEnv) : 0;
  while (left() > 0) {
    if (SDL_GetTicks() - start >= static_cast<Uint64>(limitS) * 1000) {
      how = "stopped at its time limit";
      break;
    }
    portAuroraBeginFrame(); // exits the program if the window is closed
    portWatchdogFrame();    // a frame drawn ($TTYD_WATCHDOG: the wait is no hang)
    const bool skip = skipPressed() || (pressIn > 0 && --pressIn == 0);
    const uint32_t now = left();
    total = std::max(total, now);
    drawStage(static_cast<float>(SDL_GetTicks() - start) / 1000.f,
              static_cast<int>(100.f * static_cast<float>(total - now) / total));
    portAuroraEndFrame(); // (the frame ended on a skip too: the next one begun is the game's)
    portGpuStartFrame(); // the first frame drawn: the graphics API started (port/include/port/gpu_start.h)
    if (skip) {
      how = "skipped by the player";
      break;
    }
  }
  portQuitFramesPause(0);
  AuroraSetPipelineWarmupBoost(0);
  gPortLauncherShown = false;
  portUiReleaseInput(); // the game gets the keyboard and controller
  // (a line the tests and a player's log both read: how long the first start's wait was, and what it built)
  // (the count is both kinds: Aurora's own counted alone said "0 pipelines built" over the custom draws' 143, 12-11)
  const uint32_t auroraBuilt = stats->createdPipelines - createdBefore;
  const uint32_t customBuilt = portWorkerPipelinesAheadDone() - customDoneBefore;
  std::printf("[warmup] Preparing graphics %s: %u pipelines built in %llu ms (%u Aurora's, %u the custom draws'; %u "
              "queued at the start, %u left, %u on demand so far; the custom draws': %u to build ahead at the start, "
              "%u left; %u more compile threads meanwhile)\n",
              how, auroraBuilt + customBuilt, static_cast<unsigned long long>(SDL_GetTicks() - start), auroraBuilt,
              customBuilt, total, stats->queuedPipelines + portWorkerPipelinesAheadFreshLeft(),
              stats->onDemandPipelines, customAtStart, portWorkerPipelinesAheadFreshLeft(), boost);
  std::fflush(stdout);
}

namespace {
// Android, at the first frame: the games linked before read back behind the link's stage (a folder Android's picker
// gave is listed whole through the content resolver: the remake's romfs took long enough to leave the window black
// on an AYN Thor), so nothing lists one later on the frame's thread
[[maybe_unused]] void primeWork(void*) {
  portRemakeFolderPrime();
  portSpmInit();
  portSsInit();
}
} // namespace

extern "C" void portLinkUiFrame(void) {
  sFrameThread = std::this_thread::get_id();
#ifdef __ANDROID__
  static bool sPrimed = false;
  if (!sPrimed) {
    sPrimed = true;
    portLinkLater("Reading your linked games", primeWork, nullptr, nullptr, 0);
  }
#endif
  portLinkFrame();
}
