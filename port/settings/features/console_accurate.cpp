// Console-accurate mode (port/include/port/toggles.h): one switch that puts
// the game back as the GameCube plays it. Turned on, every setting marked
// "changes play" (each feature's, and Run speed), and the ones that change the
// game's timing without being marked (Text speed, Faster text outside battle,
// Menu speed, Rewind), and the fun toggles, go back to the original game's value, and the page
// locks them while it is on. Their values as they were are kept in
// <user>/console_accurate.txt, and come back when it is turned off. The
// speedrun glitches are the game's own (Paper Cut never patches them out), so
// they are all there. Races and leaderboards ask portConsoleAccurate().
//
// Online, the host's settings travel as a whole: a guest gets its values and
// its switch together, and keeps none of them in console_accurate.txt. Online
// and in replays the once-a-second check doesn't run (it goes by the clock, so
// each game would put a setting back on another frame), and a save file's own
// settings (save_files.cpp) leave the locked ones alone, on every side alike.
#include "port/presets.h"
#include "port/replay.h"
#include "port/save_files.h"
#include "port/settings.h"
#include "port/statesync.h"
#include "port/toggles.h"
#include "port/tr.h"
#include <SDL3/SDL.h>
#include "../file_util.h"
#include <imgui.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

extern "C" int portSettingsPlayKeys(const char** keys, int max); // settings_ui.cpp
extern "C" void portSaveStateNotice(const char* text);           // port/include/port/savestate.h

namespace {

constexpr const char* kLabel = "Console-accurate mode";

// timing settings not marked "changes play", and the original game's value
// where it isn't the setting's default
struct Forced {
  const char* key;
  int original; // -1: the default
};
constexpr Forced kForced[] = {
    {"text_speed", 0},
    {"fast_field_text", 0},
    {"skip_any_scene", 0}, // (scene_skip.cpp)
    {"text_hold_skip", 0},
    {"menu_speed", 0}, // (its default is Fast)
    {"luigi_high_jump", 0}, // (on by default: it acts only while Luigi is the pick)
    {"easy_first_strike", 0},
    {"field_trials", 0},
    {"rewind", 0},
    {"text_fixes", 0}, // (on by default: the original English text as it shipped; text_fixes.cpp)
    {"remake_place_names", 0}, // (on by default: the game's own names)
    {"grodus_reply_fix", 0}, // (on by default: the original's swapped replies take each other's time; grodus_reply.cpp)
    // the fun toggles that only change the picture or the sound (moon gravity is marked)
    {"fun_big_heads", 0},
    {"fun_spin", 0},
    {"fun_cool", 0},
};

// The remake's look and sound: its models and effects, rooms, battle stages, lighting and post
// look, 2D sets and soundtrack. While it is on they are held off as the live toggle's GameCube look holds them
// (portRemakeLookHeld, remake_toggle_pc.c), not put back: their values never change (online a guest's are never
// kept, so a put-back one would be lost), and its rows are locked with their own reason. A remake part added later
// (its sound effects, its movies) reads portRemakeLookHeld and goes here.
constexpr const char* kRemakeLook[] = {"remake_look", "remake_menus", "remake_rooms", "remake_models_on",  "remake_maps_on",        "texture_remake_icons",
                                       "texture_remake_ui", "texture_remake_hud",    "texture_remake_battle",
                                       "texture_remake_tattle", "remake_music"};
constexpr const char* kRemakeNote = "Console-accurate mode is on: the GameCube's look and sound, no remake.";

bool remakeKey(const char* key) {
  for (const char* k : kRemakeLook) {
    if (key != nullptr && std::strcmp(key, k) == 0) {
      return true;
    }
  }
  return false;
}

int* sOn;

// the mode as the player himself has it: in a room sOn is the host's
bool ownOn() {
  int own = 0;
  const int held = portStateSyncRuleOwn("console_accurate", &own); // (2: he has none of his own, its default then)
  return held != 0 ? held == 1 && own != 0 : sOn != nullptr && *sOn != 0;
}

std::string savedFile() { return std::string(portSettingsUserPath()) + "/console_accurate.txt"; }

std::vector<std::string> lockedKeys() {
  const char* keys[256];
  const int n = portSettingsPlayKeys(keys, 256);
  std::vector<std::string> out;
  for (int i = 0; i < n; i++) {
    if (std::strcmp(keys[i], "console_accurate") != 0) {
      out.push_back(keys[i]);
    }
  }
  for (const Forced& f : kForced) {
    out.push_back(f.key);
  }
  // and every key a setup puts in place (0.7.0): Console-accurate mode is Classic, locked (the original game's values:
  // Classic's, never a helper's default)
  static const char* cKeys[1024];
  static int cValues[1024];
  const int c = portSetupClassicValues(cKeys, cValues, 1024);
  for (int i = 0; i < c; i++) {
    if (std::find(out.begin(), out.end(), cKeys[i]) == out.end()) {
      out.push_back(cKeys[i]);
    }
  }
  return out;
}

// a setting's value now, by key (a declared one, or one of the fixed fields here)
bool valueOf(const std::string& key, int* v) {
  if (const int* p = portSettingsFind(key.c_str())) {
    *v = *p;
    return true;
  }
  PortSettings* s = portSettings();
  if (key == "text_speed") {
    *v = s->textSpeed;
  } else if (key == "run_speed") {
    *v = s->runSpeed;
  } else {
    return false;
  }
  return true;
}

int originalOf(const std::string& key, const std::map<std::string, int>& classic) {
  for (const Forced& f : kForced) {
    if (key == f.key && f.original >= 0) {
      return f.original;
    }
  }
  // Classic's value where a setup names the key (a helper on by default, quick moves, side jobs: off on the console)
  const auto it = classic.find(key);
  if (it != classic.end()) {
    return it->second;
  }
  int v = 0;
  if (!portSettingsDefault(key.c_str(), &v)) {
    v = 0;
  }
  return v;
}

std::map<std::string, int> classicValues() {
  static const char* keys[1024];
  static int values[1024];
  std::map<std::string, int> classic;
  const int c = portSetupClassicValues(keys, values, 1024);
  for (int i = 0; i < c; i++) {
    classic[keys[i]] = values[i];
  }
  return classic;
}

// the locked settings at the original's values; returns how many were changed
int putBack() {
  int changed = 0;
  const std::map<std::string, int> classic = classicValues();
  for (const std::string& key : lockedKeys()) {
    int now = 0;
    const int want = originalOf(key, classic);
    if (valueOf(key, &now) && now != want) {
      portSettingsSetKey(key.c_str(), std::to_string(want).c_str());
      changed++;
      // which one (GitHub #86: a value something keeps changing back would apply the settings each second; the
      // log then names it): each key the first time a run, however many the mode holds, and 20 more after that
      static std::map<std::string, int> sTold;
      static int sAgain;
      int& told = sTold[key];
      if (told == 0 || sAgain < 20) {
        if (told != 0) {
          sAgain++;
        }
        told = 1;
        std::printf("[console] put back %s=%d (was %d)\n", key.c_str(), want, now);
        std::fflush(stdout);
      }
    }
  }
  return changed;
}

constexpr const char* kOf = "# of="; // (whose they are, a save file's id: a comment to an older version)

// what is kept, as a text ("" nothing), read once: a save asks for each setting (only this file writes it: keptChanged).
// False: it is there and can't be read now (asked again), and text is as it was last read
std::string sKeptText;
bool sKeptRead = false;
void keptChanged() { sKeptRead = false; }
bool keptText(std::string& text) {
  if (!sKeptRead) {
    if (const std::string now = portfile::readKept(savedFile(), sKeptRead); sKeptRead) {
      sKeptText = now;
    }
  }
  text = sKeptText;
  return sKeptRead;
}

// the values console-accurate mode is about to put back, kept for turning it off
// (false: the file is there and can't be read now, or couldn't be written. An "off" that couldn't put them back left the
// mode on, so what it has may be all there is of them)
bool keepValues() {
  std::string text = "# Paper Cut: the settings console-accurate mode put back, restored when it is turned off\n";
  text += std::string(kOf) + portSaveFilesSettingsOf() + "\n";
  for (const std::string& key : lockedKeys()) {
    int v = 0;
    if (valueOf(key, &v)) {
      text += key + "=" + std::to_string(v) + "\n";
    }
  }
  keptChanged();
  return portfile::writeAll(savedFile(), text.data(), text.size());
}

// the mode on since an older release, which didn't lock a setting this one does: the player's own value of it (away from
// its default) kept with the others before it is put back. False: not now (keptText, a full disk), to be asked again
bool keepNewlyLocked() {
  std::string text;
  if (!keptText(text)) {
    return false;
  }
  text = "\n" + text;
  int added = 0;
  for (const std::string& key : lockedKeys()) {
    int v = 0, def = 0;
    if (text.find("\n" + key + "=") == std::string::npos && portSettingsFileHad(key.c_str()) && valueOf(key, &v) &&
        portSettingsDefault(key.c_str(), &def) && v != def) {
      text += (text.back() == '\n' ? "" : "\n") + key + "=" + std::to_string(v) + "\n";
      added++;
    }
  }
  if (added > 0) {
    std::printf("[console] %d setting(s) locked since an update kept too\n", added);
    keptChanged();
    return portfile::writeAll(savedFile(), text.data() + 1, text.size() - 1);
  }
  return true;
}

// false: his settings couldn't be kept (a full disk): it stays off, for they would be gone with it
bool turnOn() {
  if (!keepValues()) {
    std::printf("[console] console-accurate mode not on: the settings couldn't be kept\n");
    std::fflush(stdout);
    return false;
  }
  const int changed = putBack();
  *sOn = 1;
  std::printf("[console] console-accurate mode on: %d settings back at the original's, %d locked\n", changed,
              (int)lockedKeys().size());
  std::fflush(stdout);
  portSettingsApply();
  portSettingsSave();
  return true;
}

// a line of what is kept: false when it is no setting's
bool lineOf(const std::string& text, size_t& at, std::string& key, std::string& value) {
  const size_t end = std::min(text.find('\n', at), text.size());
  std::string line = text.substr(at, end - at);
  at = end + 1;
  if (!line.empty() && line.back() == '\r') {
    line.pop_back();
  }
  const size_t eq = line.find('=');
  if (line.empty() || line[0] == '#' || eq == std::string::npos) {
    return false;
  }
  key = line.substr(0, eq);
  value = line.substr(eq + 1);
  return true;
}

// false: the player's own can't be read now, and nothing is changed (turned off without them, the next "on" kept the
// original's in their place)
bool turnOff() {
  std::string text;
  if (!keptText(text)) {
    return false;
  }
  const bool any = !text.empty();
  static std::map<std::string, int> sKept; // (what the file has, for portSetupKeptBack)
  sKept.clear();
  bool known = false;
  *sOn = 0;
  std::printf("[console] console-accurate mode off: %s\n", any ? "the kept settings back" : "nothing kept");
  std::fflush(stdout);
  if (any) {
    // (not in one kept by 0.7.1 or older: all set, and taken for changes of the file played, as there)
    const size_t whose = text.find(std::string("\n") + kOf);
    std::string of = whose == std::string::npos ? std::string() : text.substr(whose + 1 + std::strlen(kOf));
    of.resize(std::min(of.size(), of.find_first_of("\r\n")));
    known = whose != std::string::npos;
    const bool all = !known || portSaveFilesPutBackBegin(of.c_str(), 0) != 0;
    std::string key, value;
    for (size_t at = 0; at < text.size();) {
      if (!lineOf(text, at, key, value)) {
        continue;
      }
      if (all || !portSaveFilesPerFile(key.c_str())) {
        portSettingsSetKey(key.c_str(), value.c_str());
      }
      sKept[key] = 1;
    }
    portSetupKeptBack([](const char* key) { return sKept.count(key) != 0 ? 1 : 0; });
  }
  portSettingsApply();
  portSettingsSave();
  if (!known || portSaveFilesPutBackEnd()) {
    SDL_RemovePath(savedFile().c_str()); // (once settings.txt has them)
    keptChanged();
  }
  return true;
}

std::string sNotKept; // (on, but nothing is put back: the player's own settings couldn't be kept. Why: tick)

void section(int) {
  static bool sUnread = false;
  static std::string sWhy;
  bool on = *sOn != 0;
  // (a guest's settings are the host's while the session lasts, a replay's the recording's: kept as the player's own, they
  // would be in console_accurate.txt's place)
  const bool session = (portStateSyncOn() && !ssNetIsHost()) || portReplayApart();
  ImGui::BeginDisabled(session);
  if (ImGui::Checkbox(portTrLabel("Console-accurate mode##console_accurate"), &on)) {
    sUnread = false;
    sWhy.clear();
    if (on) {
      sWhy = turnOn() ? "" : portTr("Your settings couldn't be saved, so this mode stays off.");
    } else {
      sUnread = !turnOff();
    }
  }
  ImGui::EndDisabled();
  if (session) {
    ImGui::TextWrapped("%s", portTr("The session's settings can't be changed here."));
  }
  if (sUnread) {
    ImGui::TextWrapped("%s", portTr("Your settings from before couldn't be read."));
  }
  if (const std::string& why = on && sWhy.empty() ? sNotKept : sWhy; !why.empty()) {
    ImGui::TextWrapped("%s", why.c_str());
  }
  ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
  ImGui::TextWrapped("%s", portTr("The game as the GameCube plays it: every setting that changes play goes back to the "
                                  "original and is locked, with Text speed, Menu speed and Rewind. The speedrun "
                                  "glitches are the game's own and all still there. Turned off, your settings come "
                                  "back as they were. Races and leaderboards can require it."));
  ImGui::PopStyleColor();
}

// once a second while it is on: anything that changed a locked setting since
// (a preset, a mode's own change) is put back
void tick(int) {
  static Uint64 sNext;
  static bool sKept = false;
  if (sOn != nullptr && *sOn == 0) {
    sKept = false; // (turned on again by a code, its values are kept again)
  }
  // (online, as the header says: a guest's values are the host's, never kept in
  // console_accurate.txt, and nothing is put back by this game's own clock)
  // (nor in a replay's own game once it has played: its settings are in place until the program ends)
  if (sOn == nullptr || *sOn == 0 || SDL_GetTicks() < sNext || portReplayActive() || portReplayApart() ||
      portStateSyncOn()) {
    return;
  }
  sNext = SDL_GetTicks() + 1000;
  // turned on some other way than its switch (settings.txt, a preset or a
  // challenge code, TTYD_SET_): the values are kept first, as the switch keeps
  // them, so turning it off brings them back.
  if (!sKept) {
    sKept = !SDL_GetPathInfo(savedFile().c_str(), nullptr) ? keepValues() : keepNewlyLocked();
    sNotKept = sKept                                        ? std::string()
               : portKeptHeld(savedFile().c_str()) != 0     ? portTr("Your settings from before couldn't be read.")
                                                            : portTrf("Could not write it: %s", SDL_GetError());
    if (!sKept) {
      return; // (nothing is put back that isn't kept: again in a second)
    }
  }
  if (putBack() > 0) {
    portSettingsApply();
  }
}

const bool sAdded = [] {
  sOn = portSettingsDeclare("console_accurate", 0, 0, 1);
  portSettingsAddSection("Gameplay", kLabel, nullptr, PORT_SETTING_CHANGES_PLAY, section,
                         "console accurate original gamecube vanilla speedrun glitches race leaderboard authentic");
  portSettingsAddOverlay(tick, nullptr);
  return true;
}();

bool forcedKey(const char* key) {
  for (const Forced& f : kForced) {
    if (std::strcmp(key, f.key) == 0) {
      return true;
    }
  }
  // (and Classic's keys: a setup's content switches not marked "changes play", locked too. Read again now and then)
  static std::map<std::string, int> sClassic;
  static Uint64 sAt;
  if (sClassic.empty() || SDL_GetTicks() - sAt > 2000) {
    static const char* keys[1024];
    static int values[1024];
    const int c = portSetupClassicValues(keys, values, 1024);
    sClassic.clear();
    for (int i = 0; i < c; i++) {
      sClassic[keys[i]] = values[i];
    }
    sAt = SDL_GetTicks();
  }
  return sClassic.count(key) != 0 || std::strcmp(key, "run_speed") == 0;
}

} // namespace

// The settings page's item (settings_ui.cpp drawItem): drawn disabled while on.
extern "C" int portConsoleAccurateLocked(unsigned flags, const char* key, const char* label) {
  if (sOn == nullptr || *sOn == 0 || (label != nullptr && std::strcmp(label, kLabel) == 0) ||
      (key != nullptr && std::strcmp(key, "console_accurate") == 0)) {
    return 0;
  }
  return (flags & PORT_SETTING_CHANGES_PLAY) != 0 || (key != nullptr && (forcedKey(key) || remakeKey(key)));
}

// Why a row it locks is off, in English for portTr / portTrGame: the remake look's rows say so (settings_ui.cpp by
// the row's key, pause_settings_aurora.c by its value's address; either may be NULL), the rest the general line.
extern "C" const char* portConsoleAccurateWhy(const char* key, const int* value) {
  bool remake = remakeKey(key);
  for (const char* k : kRemakeLook) {
    remake = remake || (value != nullptr && portSettingsFind(k) == value);
  }
  // the Soundtrack row (music.cpp's choice of the music settings, the remake's among them): locked too, so no
  // choice of it looks live while the game's own music plays
  remake = remake || (value != nullptr && portSettingsChoiceOfValue("soundtrack") == value);
  return remake && sOn != nullptr && *sOn != 0 ? kRemakeNote : nullptr;
}

// A save file's own settings (save_files.cpp): a key it locks, left as it is while it is on
extern "C" int portConsoleAccurateCovers(const char* key) {
  if (sOn == nullptr || *sOn == 0 || key == nullptr) {
    return 0;
  }
  for (const std::string& k : lockedKeys()) {
    if (k == key) {
      return 1;
    }
  }
  return 0;
}

// ... and what the player had it at (while it is on): 1; 0 it isn't one of them; -1 not known: its file can't be read now.
// Off: 0, whatever the file has. One a setup code turned on leaves its file behind when the code is put back (what that
// code had, the original's), and so does an "off" whose settings couldn't be written
extern "C" int portConsoleAccurateKept(const char* key, int* value) {
  if (!ownOn()) {
    return 0;
  }
  std::string text;
  const bool read = keptText(text);
  text = "\n" + text;
  const std::string line = std::string("\n") + key + "=";
  const size_t at = text.find(line);
  if (at == std::string::npos) {
    return read || text.size() > 1 ? 0 : -1;
  }
  *value = std::atoi(text.c_str() + at + line.size());
  return 1;
}

// Setup codes (presets.cpp), about to turn the mode off without its switch: each setting it has put back, with what the
// player had it at. A code never holds this device's own (Settings per save file, the live chats...), and for those that
// file is all there is of them. 0: the mode is off, there are none; -1: the file can't be read now
extern "C" int portConsoleAccurateKeptEach(void (*each)(const char* key, const char* value, void* to), void* to) {
  if (!ownOn()) {
    return 0;
  }
  std::string text, key, value;
  if (!keptText(text)) {
    return -1;
  }
  const std::map<std::string, int> classic = classicValues();
  for (size_t at = 0; at < text.size();) {
    int now = 0;
    // (one that isn't at the original's was changed since: that is the player's)
    if (lineOf(text, at, key, value) && valueOf(key, &now) && now == originalOf(key, classic)) {
      each(key.c_str(), value.c_str(), to);
    }
  }
  return 1;
}

// "Put mine back" (presets.cpp) has the settings back as they were before a setup code, this mode off among them: what the
// code had it keep is given back where it was the player's (above), the rest is the code's, and the next code that turns
// the mode on would take it for his own. (Never as a code turns it off: that file is all there is of the player's settings
// then, for "Put mine back" to turn it on again)
extern "C" void portConsoleAccurateForget(void) {
  if (!ownOn()) {
    SDL_RemovePath(savedFile().c_str());
    keptChanged();
  }
}

// The Start menu's Settings tab (pause_settings_aurora.c): a control, by its value, can't change.
extern "C" int portConsoleAccurateLockedValue(unsigned flags, const int* value) {
  if (sOn == nullptr || *sOn == 0 || value == sOn) {
    return 0;
  }
  if (flags & PORT_SETTING_CHANGES_PLAY) {
    return 1;
  }
  for (const Forced& f : kForced) {
    if (portSettingsFind(f.key) == value) {
      return 1;
    }
  }
  if (portConsoleAccurateWhy(nullptr, value) != nullptr) {
    return 1; // (the remake look's rows: held off, their values kept)
  }
  return value == &portSettings()->textSpeed || value == &portSettings()->runSpeed;
}
