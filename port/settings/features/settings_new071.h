// The settings the presets, the setups or the Remake rules name that 0.7.0 hadn't: a settings file from before finds
// each at its default, whatever its preset or setup has. ONE list, for every upgrade step that judges an older file
// (enhancement_presets.cpp: 0.4.1's presets, Enhanced into Story, 0.7.0's setups, console-accurate mode's kept
// settings; remake_rules_merge.cpp: Remake rules On): a setting left out of one of the lists it once had made every
// file of that kind read as Custom. A new one goes here, nowhere else (the checks: setup_update_070,
// upgrade_presets_replay, upgrade_reused_keys).
#pragma once

#include <cstring>
#include <map>
#include <string>

// the first build a settings file can come from that had the setting
enum class NewIn {
  kPlaytest2, // 0.7.1's playtests: their files have marks of 0.7.1's own, and these settings
  kRelease,   // 0.7.1 itself: a playtest's file hasn't them either (or its setups didn't name them)
  k072,       // 0.7.2: 0.7.1's own files haven't them
};
inline constexpr char kPlaceNames[] = "remake_place_names";
struct NewSetting {
  const char* key;
  NewIn in;
  bool rule; // one of the Remake rules
};
inline constexpr NewSetting kNew071[] = {
    {"glitz_champ_pass", NewIn::kPlaytest2, false},
    {"remake_great_tree_music", NewIn::kPlaytest2, true},
    {"rules_hints_once", NewIn::kPlaytest2, true},
    {"remake_ledge_drops", NewIn::kPlaytest2, true},
    {"remake_spring_ceiling", NewIn::kPlaytest2, true},
    // (the playtests had these, on in every setup, Classic too, which leaves every extra off)
    {"shop_ledger", NewIn::kRelease, false},
    {"tattle_counts", NewIn::kRelease, false},
    {"area_banner_more", NewIn::kRelease, false},
    {"star_finder", NewIn::kRelease, false},
    // (rules.cpp's kRemake071)
    {"rules_glitz_pay", NewIn::kRelease, true},
    {"rules_hurt_mercy", NewIn::kRelease, true},
    {"rules_audience_gifts", NewIn::kRelease, true},
    {"rules_status_turns", NewIn::kRelease, true},
    {"rules_run_streak", NewIn::kRelease, true},
    {"rules_glitz_clear_head", NewIn::kRelease, true},
    {"rules_merlee_99", NewIn::kRelease, true},
    {"rules_enemy_levels", NewIn::kRelease, true},
    // (a row of its own, off for every file: not one of the Remake rules)
    {"rules_badge_prices", NewIn::kRelease, false},
    // (0.7.2's: the side bars' counters, on by default, and the tracker's reach they share)
    {"side_bar_counters", NewIn::k072, false},
    {"collectible_tracker_scope", NewIn::k072, false},
    {"mute_mario_ch4", NewIn::k072, false}, // (off after an update, whatever the setup: enhancement_presets.cpp kPutOnly)
};

// the build an older settings file was last written by, for the steps from it
enum class From {
  kNow,       // this one: every setting counts
  k070,       // 0.7.0 or older: it hadn't any of them
  kPlaytest2, // a 0.7.1 playtest: it hadn't the release's
  k071,       // 0.7.1 (or 0.7.2's first playtest, which has no mark of its own): it hadn't 0.7.2's
};
inline bool newSince(const char* key, From from) {
  for (const NewSetting& n : kNew071) {
    if (std::strcmp(n.key, key) == 0) {
      return from == From::k070 || (from == From::kPlaytest2 && n.in != NewIn::kPlaytest2) ||
             (from == From::k071 && n.in == NewIn::k072);
    }
  }
  return false;
}

// written by the first start of 0.7.1 itself (a playtest's file hasn't it)
inline constexpr char kMark071[] = "new_settings_071";
// written by the first start of 0.7.2 (from its second playtest on)
inline constexpr char kMark072[] = "new_settings_072";

// remake_rules_merge.cpp: in each category of the Remake rules with every other one on, the ones new since on too;
// false when none was, or they already were
bool portRemakeRulesAddNew();
// remake_look.cpp: Remake place names (on by default, a setting of its own since 0.7.1) off, for a file that didn't show
// them: until then they were a part of Remake menus, linked or not (off with the menus off, or by Custom's Place names)
void portRemakeNamesAsShown();
// enhancement_presets.cpp, for a save file's own settings just set (save_files.cpp upgradeFile): Faster text outside
// battle off when they are 0.7.0's Classic+; Story's when they are 0.5.1's Enhanced (own: the ones the file has) and the
// rest is Story's already. True when any changed.
bool portSetupFieldTextBack();
bool portSetupFileEnhanced(const std::map<std::string, int>& own);
