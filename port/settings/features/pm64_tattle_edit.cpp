// Tools > Edit the file > PM64 Tattle Log (owner, 12-20): the Tattle Log's Paper Mario 64 page to edit, as the
// Practice tab's other editors (Stats, Items, the Lottery editor). Each of its pages, the enemies, the newcomers with
// no TTYD cousin (port/include/port/pm64_enemy.h: portPm64Newcomer*) and the bosses' own entries (port/include/port/
// pm64_foes.h: portPm64BossEntry*), marked met (tattled, for a boss) or cleared, one by one or all at once. The Log
// is kept on this PC, not in a save file (pm64_tattles.txt, pm64_boss_tattles.txt), so it works at the title too; an
// enemy marked by hand is met on the page and for the cards, but counts for the achievements only once it is met in a
// fight. Not online or in a replay. Buttons ("##tlog_e_N", "##tlog_n_N", "##tlog_b_N", "##tlog_all", "##tlog_none")
// are portui::buttons: a click, a tap, the keys and a controller press them, and a test's ui_click.
#include "../settings_ui.h"
#include "port/pm64.h"
#include "port/pm64_enemy.h"
#include "port/pm64_foes.h"
#include "port/practice_tools.h"
#include "port/settings.h"
#include "port/tr.h"
#include <imgui.h>
#include <algorithm>
#include <cstdio>

namespace {

enum Kind { kEnemy, kNewcomer, kBoss };

int count(Kind k) {
  return k == kEnemy ? portPm64EnemyCount() : k == kNewcomer ? portPm64NewcomerCount() : portPm64BossEntryCount();
}

bool met(Kind k, int i) {
  return k == kEnemy ? portPm64EnemySeen(i) != 0
         : k == kNewcomer ? portPm64NewcomerSeen(i) != 0
                          : portPm64BossEntryTattled(i) != 0;
}

void setMet(Kind k, int i, bool on) {
  if (k == kEnemy) {
    portPm64EnemySetSeen(i, on ? 1 : 0);
  } else if (k == kNewcomer) {
    portPm64NewcomerSetSeen(i, on ? 1 : 0);
  } else {
    portPm64BossEntrySetTattled(i, on ? 1 : 0);
  }
}

const char* name(Kind k, int i, char* out, int size) {
  return k == kEnemy ? portPm64EnemyName(i, out, size)
         : k == kNewcomer ? portPm64NewcomerName(i, out, size)
                          : portPm64BossEntryName(i, out, size);
}

void setAll(bool on) {
  for (int k = kEnemy; k <= kBoss; k++) {
    for (int i = 0; i < count(static_cast<Kind>(k)); i++) {
      setMet(static_cast<Kind>(k), i, on);
    }
  }
  std::printf("[pm64] tattle log edit: all %s\n", on ? "marked" : "cleared");
  std::fflush(stdout);
}

void rows(Kind k, int* no) {
  static const char kTag[] = {'e', 'n', 'b'};
  char text[96], label[96];
  for (int i = 0; i < count(k); i++) {
    const bool on = met(k, i);
    ImGui::PushID(k * 1000 + i);
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("%d", ++*no);
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(name(k, i, text, sizeof(text)));
    ImGui::TableNextColumn();
    ImGui::AlignTextToFramePadding();
    if (on) {
      ImGui::TextColored(ImVec4(0.55f, 0.95f, 0.55f, 1.f), "%s", portTr(k == kBoss ? "Tattled" : "Met"));
    } else {
      ImGui::TextDisabled("%s", portTr(k == kBoss ? "Not tattled" : "Not met"));
    }
    ImGui::TableNextColumn();
    std::snprintf(label, sizeof(label), "%s##tlog_%c_%d", portTr(on ? "Clear" : k == kBoss ? "Mark tattled" : "Mark met"),
                  kTag[k], i);
    if (portui::button(label, true)) {
      setMet(k, i, !on);
    }
    ImGui::PopID();
  }
}

void tattleEditSection(int) {
  if (const char* why = portPracticeEditRefusal()) { // online, a replay (port/include/port/practice_tools.h)
    ImGui::TextDisabled("%s", portTr(why));
    return;
  }
  if (portPm64Linked() == PM64_NONE) {
    ImGui::TextWrapped("%s", portTr("Link your Paper Mario ROM (Games and mods > Paper Mario 64) to see these."));
    return;
  }
  int total = 0, done = 0;
  for (int k = kEnemy; k <= kBoss; k++) {
    for (int i = 0; i < count(static_cast<Kind>(k)); i++) {
      total++;
      done += met(static_cast<Kind>(k), i) ? 1 : 0;
    }
  }
  ImGui::AlignTextToFramePadding();
  ImGui::TextUnformatted(portTrf("%d of %d pages filled in", done, total));
  static bool sAsking = false; // Clear all asks once more
  const char* const allLabel = portTrLabel("Mark all##tlog_all");
  portui::sameLineOrButton(allLabel);
  if (portui::button(allLabel)) {
    setAll(true);
    sAsking = false;
  }
  const char* const noneLabel = portTrLabel(sAsking ? "Sure?##tlog_none" : "Clear all##tlog_none");
  portui::sameLineOrButton(noneLabel);
  if (portui::button(noneLabel)) {
    if (sAsking) {
      setAll(false);
    }
    sAsking = !sAsking;
  }
  const float rowH = ImGui::GetFrameHeightWithSpacing();
  if (ImGui::BeginTable("tlog", 4, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp,
                        ImVec2(0.f, rowH * static_cast<float>(std::min(total, 10)) + 4.f))) {
    ImGui::TableSetupColumn("no", ImGuiTableColumnFlags_WidthFixed, ImGui::GetFontSize() * 2.f);
    ImGui::TableSetupColumn("name", ImGuiTableColumnFlags_WidthStretch, 3.f);
    ImGui::TableSetupColumn("state", ImGuiTableColumnFlags_WidthStretch, 1.5f);
    ImGui::TableSetupColumn("do", ImGuiTableColumnFlags_WidthStretch, 1.5f);
    int no = 0; // (the page's number in the Journal's book)
    rows(kEnemy, &no);
    rows(kNewcomer, &no);
    rows(kBoss, &no);
    ImGui::EndTable();
  }
  portui::hint("Kept on this PC, not in a save file. An enemy marked by hand counts for achievements only once it is "
               "met in a fight.");
}

struct Register {
  Register() {
    portSettingsAddSection("Practice", "PM64 Tattle Log",
                           "The Tattle Log's Paper Mario 64 page: mark its enemies and bosses met, or clear them.", 0,
                           tattleEditSection,
                           "paper mario 64 pm64 tattle log journal enemies bosses met tattled mark clear edit practice "
                           "goombario newcomers");
  }
} sRegister;

} // namespace
