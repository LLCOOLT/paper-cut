// The randomizer's more finds (port/archipelago/rando_pool.h, port/include/port/rando_pool.h) on the Randomizer tab:
// two pages, More finds (Crystal Stars, badges, the shops', the Pit's and Dazzle's places) and More partners (Paper
// Mario 64's, the Pixls, Luigi's, Kersti), each choice its own switch, on the launcher's page and in the Start menu.
// All off: the seeds are the ones they always were. Common blocks (0.7.2) is the one that starts on, for new seeds. The choices are the seed's (the permalink carries them), so they
// live in <user>/randomizer.json with the others (ttyd_rando.h's finds).
#include "port/pause_forms.h"
#include "port/pm64.h"
#include "port/settings.h"
#include "port/spm.h"
#include "port/sticker_star.h"
#include "port/tr.h"
#include "../../archipelago/rando_gen.h"
#include "../../archipelago/ttyd_ap.h"
#include "../../archipelago/ttyd_rando.h"
#include "../settings_ui.h"

#include <imgui.h>

#include <cstdio>
#include <cstring>

namespace {

constexpr const char* kTab = "Randomizer";
constexpr unsigned kCommon = 1u << 31; // (not a Find bit: ttyd_rando.h's commonBlocks)

int linked64() { return portPm64Linked() != PM64_NONE; }

struct Find {
  int page; // 0 More finds, 1 More partners
  unsigned bit;
  const char* label;
  const char* note;
  int (*linked)();     // the game it needs linked here to be turned on, or nullptr
  const char* unlinked; // what A says while it isn't
};
const Find kFinds[] = {
    {0, kCommon, "Common blocks",
     "Blocks and other places with coins or common items take part too. Turning it on or off moves this seed's items.",
     nullptr, nullptr},
    {0, ttyd_rando::kFindStars, "Crystal Stars",
     "A Crystal Star can be anywhere, and a chapter's end gives something else. Only in Paper Cut's open world.",
     nullptr, nullptr},
    {0, ttyd_rando::kFindBadges, "Paper Cut badges", "The badges Paper Cut adds can be found anywhere.", nullptr,
     nullptr},
    {0, ttyd_rando::kFindDesigns, "Your badges", "The badges you made in the badge maker can be found anywhere.",
     nullptr, nullptr},
    {0, ttyd_rando::kFindPm64Badges, "PM64 badges", "Paper Mario 64's badges can be found anywhere.", linked64,
     "Link your Paper Mario 64 first: Settings, Games and mods."},
    {0, ttyd_rando::kFindShops, "Shop finds",
     "A shop's shelf can hold any find, sold once. What you need to finish costs nothing there.", nullptr, nullptr},
    {0, ttyd_rando::kFindPit, "Pit and Dazzle",
     "The Pit of 100 Trials' and Dazzle's rewards take part, never with anything you need to finish.", nullptr,
     nullptr},
    {1, ttyd_rando::kFindPm64, "PM64 partners", "Each Paper Mario 64 partner waits somewhere, and joins once found.",
     linked64, "Link your Paper Mario 64 first: Settings, Games and mods."},
    {1, ttyd_rando::kFindPixls, "Pixls", "Each Pixl waits somewhere, and joins once found.", portSpmLinked,
     "Link your Super Paper Mario first: Settings, Games and mods."},
    {1, ttyd_rando::kFindLuigi, "Luigi's partners",
     "Each of Luigi's partners waits somewhere, and joins Luigi once found.", nullptr, nullptr},
    {1, ttyd_rando::kFindKersti, "Kersti", "Kersti waits somewhere, and joins once found.", portSsLinked,
     "Link your Paper Mario: Sticker Star first: Settings, Games and mods."},
};
constexpr int kCount = int(sizeof(kFinds) / sizeof(kFinds[0]));

PortRandoSettings* settings() { return portRandoSettings(portSettingsUserPath()); }

bool isOn(const PortRandoSettings& s, const Find& f) {
  if (f.bit == kCommon) return s.openWorld || s.commonBlocks == 1; // (the open world has them always)
  // (the classic seeds' eight Paper Mario 64 partners, 0.7.0's own switch, are the same choice)
  return (unsigned(s.finds) & f.bit) != 0 || (f.bit == ttyd_rando::kFindPm64 && s.pm64 != 0);
}

bool offered(const PortRandoSettings& s, const Find& f) {
  if (f.bit == kCommon) return !s.openWorld;
  if (isOn(s, f)) return true; // (can always be turned off)
  if (f.bit == ttyd_rando::kFindStars && !s.openWorld) return false;
  return f.linked == nullptr || f.linked() != 0;
}

// turned round, or why not
const char* toggle(const Find& f) {
  PortRandoSettings* s = settings();
  if (portRandoShared()) return "The session's settings can't be changed here.";
  if (f.bit == kCommon && s->openWorld) return "The open world always has these.";
  if (!offered(*s, f)) {
    return f.linked != nullptr ? f.unlinked : "Turn on Paper Cut's open world first.";
  }
  if (f.bit == kCommon) {
    s->commonBlocks = isOn(*s, f) ? 0 : 1;
  } else if (isOn(*s, f)) {
    s->finds &= ~int(f.bit);
    if (f.bit == ttyd_rando::kFindPm64) s->pm64 = 0;
  } else {
    s->finds |= int(f.bit);
    s->logic = ttyd_rando::Options::kPcLogicVersion; // (no older version had finds to keep places for)
    if (f.bit == ttyd_rando::kFindDesigns) s->designs = 0; // (the badges designed now)
  }
  portRandoSaveSettings();
  return "Changes apply the next time the game starts.";
}

int rowsOf(int page, const char* heading, PortPauseRow* out, int max) {
  int n = 0;
  const PortRandoSettings& s = *settings();
  if (max < 2) return 0;
  out[n++] = portPauseRow(heading, nullptr, nullptr, 0, PORT_PAUSE_ROW_HEADING);
  for (int i = 0; i < kCount && n < max; i++) {
    const Find& f = kFinds[i];
    if (f.page != page) continue;
    out[n++] = portPauseRow(f.label, f.note, isOn(s, f) ? "On" : "Off", 1 + i,
                            offered(s, f) ? 0u : unsigned(PORT_PAUSE_ROW_DIM));
  }
  const char* missing = portRandoMissing();
  if (missing != nullptr && n < max) {
    static char sNote[320];
    std::snprintf(sNote, sizeof(sNote), "%s",
                  portTrf("This seed holds things from %s, not on this device. They show as Mysteries and are kept; the "
                          "seed can be finished without them.",
                          missing));
    out[n++] = portPauseRow("Not on this device", sNote, nullptr, 100, PORT_PAUSE_ROW_NOTE_MADE | PORT_PAUSE_ROW_DIM);
  }
  return n;
}

int rowsFinds(PortPauseRow* out, int max) { return rowsOf(0, "More finds", out, max); }
int rowsPartners(PortPauseRow* out, int max) { return rowsOf(1, "More partners", out, max); }

const char* act(int id, int) {
  return id >= 1 && id <= kCount ? toggle(kFinds[id - 1]) : nullptr;
}

void section(int page) {
  static const char* sSaid = nullptr;
  const PortRandoSettings& s = *settings();
  ImGui::BeginDisabled(portRandoShared() != 0);
  for (const Find& f : kFinds) {
    if (f.page != page) continue;
    bool on = isOn(s, f);
    ImGui::BeginDisabled(!offered(s, f));
    if (ImGui::Checkbox(portTrLabel(f.label), &on)) sSaid = toggle(f);
    ImGui::EndDisabled();
    portui::hint(f.note);
    if (!offered(s, f)) {
      portui::hint(f.bit == kCommon ? "The open world always has these."
                   : f.linked != nullptr ? f.unlinked : "Turn on Paper Cut's open world first.");
    }
  }
  ImGui::EndDisabled();
  if (const char* missing = portRandoMissing()) {
    ImGui::TextWrapped("%s", portTrf("This seed holds things from %s, not on this device. They show as Mysteries and are "
                                     "kept; the seed can be finished without them.",
                                     missing));
  }
  if (sSaid != nullptr) ImGui::TextWrapped("%s", portTr(sSaid));
}

const PortPauseForm kFormFinds = {kTab, "More finds", rowsFinds, act, PORT_PAUSE_FORM_OWN};
const PortPauseForm kFormPartners = {kTab, "More partners", rowsPartners, act, PORT_PAUSE_FORM_OWN};

const bool sAdded = [] {
  portSettingsAddSection(kTab, "More finds", "More things the randomizer hides, and more places for them.",
                         PORT_SETTING_NEXT_START | PORT_SETTING_CHANGES_PLAY, [](int) { section(0); },
                         "randomizer more finds crystal stars badges badge maker shop pit dazzle paper mario 64");
  portSettingsAddSection(kTab, "More partners", "Partners to find around the world.",
                         PORT_SETTING_NEXT_START | PORT_SETTING_CHANGES_PLAY, [](int) { section(1); },
                         "randomizer more partners paper mario 64 pixls luigi kersti sticker star");
  portPauseAddForm(&kFormFinds);
  portPauseAddForm(&kFormPartners);
  return true;
}();

} // namespace
