// Saves > Portable mode (port/src/aurora/portable_aurora.c, docs/PORTABLE.md):
// where the settings and saves are, and a copy made portable from here: the
// user folder copied to User beside the program, portable.txt written there,
// then the game started again to use it. A User folder there from before is
// kept under another name (portable_copy.h). Leaving it takes portable.txt away;
// the folder beside the program is kept.
#include "port/restart.h"
#include "port/settings.h"
#include "port/tr.h"
#include "../settings_ui.h" // portui::button

#include <SDL3/SDL.h>
#ifdef __APPLE__
#include <TargetConditionals.h>
#endif
#include <imgui.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>

#include "../file_util.h"
#include "portable_copy.h"

extern "C" const char* portPortableDir(void); // portable_aurora.c
extern "C" int portPortableActive(void);

namespace {

#if !defined(__ANDROID__) && !(defined(__APPLE__) && TARGET_OS_IPHONE) && !defined(__EMSCRIPTEN__)

// The copy runs on a thread of its own (a big user folder takes minutes), which may still be at it as
// the program quits: what it shares is left allocated at exit, never destroyed under it
std::mutex& sLock = *new std::mutex;
std::string& sStatus = *new std::string; // (sLock)
std::atomic<bool> sCopying{false}; // (trivially destroyed)

std::string status() {
  std::lock_guard lock(sLock);
  return sStatus;
}

void setStatus(const std::string& text) {
  std::lock_guard lock(sLock);
  sStatus = text;
}

// (saves aren't held while it copies: nothing can hold the game's card writes, which would stall or drop
// a save for minutes, and portSettingsHoldSaves is a plain on/off that online play and replays set, which a
// copy's "off" would undo. Files written whole through a .tmp renamed over them (file_util.h writeAll) are
// skipped while being written, so each is copied as one whole version, from before a save made meanwhile
// or after it. The next start brings what changed since: portable_copy.h's catchUp)
void makePortable(std::string user, std::string dir, std::string marker) {
  const portable::Copied copied = portable::copyUserFolder(user, dir);
  const bool ok = copied.ok;
  std::string why = SDL_GetError();
  std::printf("[portable] %s copied to %sUser: %s\n", user.c_str(), dir.c_str(), ok ? "ok" : why.c_str());
  std::string keptLine; // (also when portable.txt can't be written: the folder has its new name by then)
  if (!copied.kept.empty()) {
    char line[1024];
    std::snprintf(line, sizeof(line), portTr("The User folder that was there is kept whole beside it: %s. To go back "
                                             "to it: close the game, rename User, then name that folder User."),
                  copied.kept.c_str());
    keptLine = std::string("\n") + line;
    std::printf("[portable] the User folder that was there is kept: %s%s\n", dir.c_str(), copied.kept.c_str());
  }
  if (!copied.left.empty()) {
    char line[1024];
    std::snprintf(line, sizeof(line), portTr("Not copied (links that can't be followed): %s"), copied.left.c_str());
    keptLine += std::string("\n") + line;
    std::printf("[portable] links left out: %s\n", copied.left.c_str());
  }
  static const char kText[] = "Paper Cut keeps its settings and saves in User beside this file.\n";
  const bool marked = ok && portfile::writeAll(marker, kText, sizeof(kText) - 1);
  if (ok && !marked) {
    why = SDL_GetError();
  }
  if (marked) {
    std::printf("[portable] %s written: portable from the next start\n", marker.c_str());
    setStatus(portTr("Done: it applies from the next start.") + keptLine);
  } else {
    setStatus(std::string(portTr("Could not write it: ")) + why + keptLine);
  }
  sCopying = false;
}

void section(int) {
  const std::string dir = portPortableDir(), marker = dir + "portable.txt";
  ImGui::TextWrapped(portTr("Settings and saves are in %s"), portSettingsUserPath());
  if (dir.empty()) {
    return;
  }
  // (the button's id is "###portable" whatever it says: with an id of its own for each text, a controller's focus was
  // gone after the first press and the second did nothing)
  static bool sConfirm, sOldUser; // (sOldUser: a User folder stands there from before)
  static int sShow;               // frames left to bring what a press added into view (it may lie below the page's end)
  if (portPortableActive()) {
    ImGui::TextWrapped("%s", portTr("This copy is portable: portable.txt beside the program keeps its settings, "
                                    "saves and mods in its own User folder."));
    if (portui::button(portTrLabel(sConfirm ? "Leave portable mode (User stays beside the program)###portable"
                                           : "Leave portable mode###portable"))) {
      if (!sConfirm) {
        sConfirm = true;
      } else {
        sConfirm = false;
        const bool removed = SDL_RemovePath(marker.c_str());
        std::printf("[portable] %s %s\n", marker.c_str(), removed ? "removed: the system's folder from the next start"
                                                                   : "NOT removed");
        setStatus(removed ? portTr("From the next start, the system's folder is used again.")
                          : std::string(portTr("Could not remove portable.txt: ")) + SDL_GetError());
      }
    }
  } else {
    ImGui::TextWrapped("%s", portTr("Portable mode keeps everything beside the program (a USB stick, a folder of "
                                    "its own): the settings, saves and mods are copied to User there."));
    if (sConfirm && sOldUser) {
      ImGui::TextWrapped("%s", portTr("There is a User folder beside the program already, with saves and settings of "
                                      "its own. It is kept whole, under a name with today's date. To use that one "
                                      "again instead: close the game and put an empty file named portable.txt beside "
                                      "the program."));
    }
    ImGui::BeginDisabled(sCopying);
    if (portui::button(portTrLabel(sConfirm ? "Copy everything and make this copy portable###portable"
                                           : "Make this copy portable###portable"))) {
      if (!sConfirm) {
        sConfirm = true;
        sOldUser = portable::standsThere(dir + "User");
        sShow = 2;
      } else {
        sConfirm = false;
        portSettingsSave(); // the settings as they are now, then copied
        sCopying = true;
        setStatus(portTr("Copying..."));
        std::thread(makePortable, std::string(portSettingsUserPath()), dir, marker).detach();
      }
    }
    ImGui::EndDisabled();
  }
  const std::string now = status();
  static std::string sLast;
  if (now != sLast) {
    sLast = now;
    sShow = 2;
  }
  if (!now.empty()) {
    // (the button stands beside the first line: beside a longer text it lay outside the page)
    const size_t line = std::min(now.find('\n'), now.size());
    ImGui::TextWrapped("%s", now.substr(0, line).c_str());
    if (!sCopying) {
      portRestartButton();
    }
    if (line < now.size()) {
      ImGui::TextWrapped("%s", now.c_str() + line + 1);
    }
  }
  if (sShow > 0) {
    sShow--;
    ImGui::SetScrollHereY(1.0f);
  }
}

const bool sAdded = [] {
  portSettingsAddSection("Saves", "Portable mode", nullptr, 0, section,
                         "portable usb stick folder beside the program user data where are my saves settings");
  return true;
}();

#endif

} // namespace

// (portable_aurora.c, as portable mode's folder is taken: before anything in it is read)
extern "C" void portPortableCatchUp(const char* user) { portable::catchUp(portfile::trimTrailing(user)); }
