// Luigi's challenge (port/include/port/luigi_challenge.h): its row in the Rule sets' panel (Adventure > Challenges,
// at 8 rows already, as Challenge seals'), its starting BP under it, and the same on the Start menu.
#include "port/pause_forms.h"
#include "port/settings.h"
#include "port/tr.h"
#include "../settings_ui.h"

#include <imgui.h>

#include <cstdio>

extern "C" {
#include "port/gameplus.h"
#include "port/luigi_challenge.h"
}

namespace {

constexpr const char* kTab = "Challenges";
constexpr const char* kLabel = "Luigi's challenge";
constexpr const char* kBpLabel = "Starting BP";
constexpr const char* kBpNote = "Set once, when the challenge starts on a file: more BP than that is kept. Turned off, "
                                "BP and costs go back, and badges that no longer fit come off.";

int* value(const char* key) {
  portChallengeDeclare();
  return portSettingsFind(key);
}

bool on() {
  const int* v = value("challenge_luigi");
  return v != nullptr && *v != 0;
}

void setStep(int step) {
  if (int* v = value("challenge_luigi_bp"); v != nullptr && portLuigiChallengeStep(step) > 0) {
    *v = step;
    portSettingsSave();
  }
}

void below(int) {
  const int* v = value("challenge_luigi_bp");
  if (!on() || v == nullptr) {
    return;
  }
  char now[16];
  std::snprintf(now, sizeof(now), "%d", portLuigiChallengeStep(*v));
  ImGui::Indent();
  ImGui::SetNextItemWidth(ImGui::GetFontSize() * 8.f);
  if (ImGui::BeginCombo(portTrLabel(kBpLabel), now)) {
    for (int i = 0; portLuigiChallengeStep(i) > 0; i++) {
      std::snprintf(now, sizeof(now), "%d", portLuigiChallengeStep(i));
      if (ImGui::Selectable(now, i == *v)) {
        setStep(i);
      }
    }
    ImGui::EndCombo();
  }
  portui::hint(kBpNote);
  ImGui::Unindent();
}

int rows(PortPauseRow* out, int max) {
  const int* v = value("challenge_luigi_bp");
  if (!on() || v == nullptr || max < 1) {
    return 0;
  }
  out[0] = portPauseRow(kBpLabel, kBpNote, nullptr, 1);
  std::snprintf(out[0].value, sizeof(out[0].value), "%d", portLuigiChallengeStep(*v));
  return 1;
}

const char* act(int, int dir) {
  if (const int* v = value("challenge_luigi_bp")) {
    int count = 0;
    while (portLuigiChallengeStep(count) > 0) {
      count++;
    }
    setStep((*v + (dir < 0 ? count - 1 : 1)) % count);
  }
  return nullptr;
}

const PortPauseForm kForm = {kTab, kLabel, rows, act, 0};

const bool sAdded = [] {
  portChallengeDeclare();
  portSettingsAddToggle(kTab, kLabel,
                        "Mario never levels up. In return, every badge costs 1 BP and he starts with more BP. It "
                        "doesn't change who you play as.",
                        PORT_SETTING_CHANGES_PLAY, "challenge_luigi",
                        "luigi challenge no level ups star points badges 1 bp starting bp low level run");
  portSettingsSetBelow("challenge_luigi", below);
  portSettingsSetInside(kLabel, "Rule sets");
  portPauseAddForm(&kForm);
  return true;
}();

} // namespace
