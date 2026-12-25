// Multiplayer > Connection icon and Online diagnostics (port/include/port/online_status.h,
// port/src/common/online_status_pc.c): the corner icon for an online game's connection (Always, When it's bad:
// the default, fair or poor or reconnecting; Never), and Copy diagnostics, the same short text for a report as
// the Multiplayer page's (the build, the protocol, the connection, the join's steps, the last online lines;
// names and the code's secret half left out) to the clipboard. Nothing is sent anywhere.
#include "port/net_feel.h"
#include "port/offscreen.h"
#include "port/online_status.h"
#include "port/settings.h"
#include "port/tr.h"
#include "../settings_ui.h"

#include <cstdio>
#include <imgui.h>

namespace {

const char* kChoices[] = {"Always", "When it's bad", "Never"};
const char* sAnswer; // the last copy's answer (English)
#if !defined(__ANDROID__) && !(defined(__APPLE__) && TARGET_OS_IPHONE)
#define RECORDINGS_FOLDER 1 // (a phone has no folder to open: Report a problem's zip has the newest recording)
char sFolderSaid[1200];
#endif

void section(int inGame) {
  (void)inGame;
  if (ImGui::Button(portTrLabel("Copy diagnostics##online_diag")) || portui::testPress("online_diag")) {
    const int ok = portOnlineCopyDiagnostics(); // (the one copy: the Multiplayer page's and the join's window's)
    std::printf("[online] diagnostics %s from Settings, Multiplayer\n", ok ? "copied" : "not copied");
    std::fflush(stdout);
    sAnswer = ok ? "Copied: paste it into your report. Nothing was sent anywhere." : "Couldn't copy it.";
  }
  if (sAnswer != nullptr) {
    ImGui::SameLine();
    ImGui::TextDisabled("%s", portTr(sAnswer));
  }
#ifdef RECORDINGS_FOLDER
  if (portNetFeelAny() &&
      (ImGui::Button(portTrLabel("Open the recordings folder##online_feel")) || portui::testPress("online_feel"))) {
    sFolderSaid[0] = '\0';
    if (!portOpenFolder(portNetFeelFolder())) {
      portOpenError(sFolderSaid, sizeof(sFolderSaid), portNetFeelFolder(), true);
    }
  }
  if (sFolderSaid[0] != '\0') {
    ImGui::TextWrapped("%s", sFolderSaid);
  }
#endif
}

const bool sAdded = [] {
  portSettingsDeclare("online_quality_icon", 1, 0, 2);
  portSettingsAddChoice("Multiplayer", "Connection icon",
                        "Online, a small icon in the field and in battle: three bars for your connection (green good, "
                        "yellow fair, red poor) and Reconnecting... while it's down. When it's bad: only then.",
                        0, "online_quality_icon", kChoices, 3,
                        "online connection icon ping lag latency quality bars signal reconnecting network");
  portSettingsAddSection("Multiplayer", "Online diagnostics",
                         "Copy diagnostics: a short text about your online connection for a report (your build, the "
                         "connection, the join's steps and the last online lines; no names, no room code). It only "
                         "goes to the clipboard.",
                         0, section, "online diagnostics copy report log bug black screen join connection relay");
  return true;
}();

} // namespace
