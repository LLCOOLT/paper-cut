// Paper Cut's own file browser (features/file_browser.cpp), for a system whose file picker can't open or that a
// controller can't use; the callers ask for it through port/include/port/offscreen.h's pickers. While it is up it has
// the frame to itself: the launcher draws its stage and the browser, the game its picture and the browser, and nothing
// else of Dear ImGui's.
#pragma once

#include <imgui.h>

// Once a frame, before the launcher's or the settings page's windows: 1 while the browser has the frame (draw it with
// portFileBrowserDraw and nothing else); the frame after it closed, the pop-ups and focus it covered are back.
bool portFileBrowserFrame();
// up, or asked for and up at the next frame (the events are its)
bool portFileBrowserShown();
// An event the browser keeps from everything else (Paper Cut's keys, the page's B): its keys, buttons and touches
bool portFileBrowserKeeps(const void* sdlEvent);
// In the rectangle min..max. pad: a controller is in hand (its buttons named along the bottom). placed: called inside
// the window (settings_ui.cpp's noteWindow), or nullptr.
void portFileBrowserDraw(ImVec2 min, ImVec2 max, float scale, bool pad, void (*placed)());

// What a controller's buttons do, in a row centred in min..max (launcher_ui.cpp: the launcher's own glyphs).
enum class PortPrompt { Confirm, Back, Third, Top, Start, Shoulders };
struct PortPromptText {
  PortPrompt button;
  const char* text;
};
void portLauncherPromptRow(const PortPromptText* prompts, int count, ImVec2 min, ImVec2 max, float scale, ImU32 ink);
