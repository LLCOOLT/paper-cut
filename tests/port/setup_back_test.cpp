// setup_back_test: a setup code put in place and "Put mine back" (port/settings/features/presets.cpp, the file itself, with
// console_accurate.cpp's mode) over the settings as they are kept: settings_extra.c's values and settings_aurora.c's
// settings.txt. Whatever the disk does, and in a friend's room or a shared battle, the player's own settings are in
// settings.txt or still in setup_before.txt. Each "start" here reads settings.txt anew.
//   setup_back_test <scratch folder>
#include "../../port/settings/features/presets.cpp"

#include <fstream>
#include <sstream>

extern "C" {
void testSettingsAt(const char* folder); // gpu_lost_next_settings.c: settings.txt's folder,
void testSettingsRead(void);             // ... read as a start reads it (the declared settings alone)
void portSettingsHoldSavesFor(int who, int hold);
void portSettingsExtraForce(const char* key, const char* value);
void portSettingsExtraSaveAs(const char* key, int as, int value);
int portConsoleAccurateKept(const char* key, int* value); // console_accurate.cpp
}

static int sFailed;
static std::string sFolder;
static void check(bool ok, const char* what) {
  sFailed += !ok;
  std::printf("%s: %s\n", ok ? "ok" : "FAIL", what);
}

// ---- the program around it ----
static std::vector<void (*)(int)>& frames() { // (drawn each frame: the mode's own look, once a second)
  static std::vector<void (*)(int)> all;
  return all;
}
// (a guest in a friend's room: what the player has himself of a rule its host has in place, statesync_battle_pc.c's sRule)
static std::map<std::string, int> sRules;
extern "C" {
const char* portTr(const char* text) { return text; }
const char* portTrf(const char* text, ...) { return text; }
void portSettingsAddOverlay(void (*draw)(int), int (*)(const void*)) { frames().push_back(draw); }
void portSettingsAddSection(const char*, const char*, const char*, unsigned, void (*)(int), const char*) {}
void portPauseAddForm(const PortPauseForm*) {}
int portSettingsPlayKeys(const char** keys, int) {
  return keys[0] = "test_rule", keys[1] = "crowd_control", keys[2] = "settings_per_file", 3;
}
int portSetupClassicValues(const char**, int*, int) { return 0; }
const char* portSaveFilesSettingsOf(void) { return ""; }
int portReplayActive(void) { return 0; }
int portReplayApart(void) { return 0; }
int portStateSyncOn(void) { return !sRules.empty(); }
int portStateSyncRuleOwn(const char* key, int* own) {
  const auto at = sRules.find(key);
  return at != sRules.end() ? (*own = at->second, 1) : 0;
}
int portStateSyncRuleSetOwn(const char* key, int value) {
  const auto at = sRules.find(key);
  if (at == sRules.end()) {
    return 0;
  }
  at->second = value;
  portSettingsExtraSaveAs(key, 1, value);
  return 1;
}
}

static int& set(const char* key) { return *portSettingsFind(key); }
static std::string read(const char* name) {
  std::ifstream f(sFolder + "/" + name, std::ios::binary);
  std::stringstream s;
  s << f.rdbuf();
  return s.str();
}
static bool has(const char* line) { // (in settings.txt)
  return ("\n" + read("settings.txt")).find(std::string("\n") + line + "\n") != std::string::npos;
}
static void start() {
  for (const char* key : {"test_rule", "test_look", "console_accurate", "crowd_control"}) {
    set(key) = 0;
  }
  set("settings_per_file") = 1;
  testSettingsRead();
  sHaveBefore = -1;
}
// settings.txt can't be written: a folder where its .tmp goes, with something in it (an empty one is cleaned away)
static void stick(bool on) {
  const std::string tmp = sFolder + "/settings.txt.tmp", in = tmp + "/x";
  if (on) {
    SDL_CreateDirectory(tmp.c_str());
    std::ofstream(in) << "x";
  } else {
    SDL_RemovePath(in.c_str());
    SDL_RemovePath(tmp.c_str());
  }
}
static void second() {
  SDL_Delay(1050);
  for (void (*draw)(int) : frames()) {
    draw(0);
  }
}
static void joins(const char* key, int host) {
  sRules[key] = set(key);
  portSettingsExtraForce(key, std::to_string(host).c_str());
  portSettingsExtraSaveAs(key, 1, sRules[key]);
}
static void leaves() {
  for (const auto& [key, own] : sRules) {
    portSettingsExtraSaveAs(key.c_str(), 0, 0);
    portSettingsExtraForce(key.c_str(), std::to_string(own).c_str());
  }
  sRules.clear();
  portSettingsSave();
}

int main(int argc, char** argv) {
  sFolder = std::string(argc > 1 ? argv[1] : ".") + "/setup_back_test_user";
  SDL_CreateDirectory(sFolder.c_str());
  stick(false);
  for (const char* f : {"/setup_before.txt", "/console_accurate.txt"}) {
    SDL_RemovePath((sFolder + f).c_str());
  }
  portSettingsDeclare("test_rule", 0, 0, 9);
  portSettingsDeclare("test_look", 0, 0, 9);
  portSettingsDeclare("crowd_control", 0, 0, 1);
  portSettingsDeclare("settings_per_file", 1, 0, 1);
  testSettingsAt(sFolder.c_str());
  std::ofstream(sFolder + "/settings.txt", std::ios::binary)
      << "test_rule=7\ntest_look=2\n";
  start();
  const std::string friends = makeCode();
  set("test_look") = 0, set("console_accurate") = 1;
  const std::string console = makeCode();
  set("console_accurate") = 0;

  std::ofstream(sFolder + "/settings.txt", std::ios::binary)
      << "test_rule=3\ncrowd_control=1\nsettings_per_file=0\n";
  start();
  const auto mineIn = [] { return has("test_rule=3") && !has("test_look=2") && has("crowd_control=1") && has("settings_per_file=0"); };
  const auto mine = [&] { return set("test_rule") == 3 && set("test_look") == 0 && set("crowd_control") == 1 && set("settings_per_file") == 0; };
  check(!friends.empty() && mine(), "the player's own settings");

  // settings.txt can't be written as they come back, and the program ends there
  check(applyShared(friends) == 2 && has("test_rule=7") && has("test_look=2"), "a friend's code: in settings.txt");
  stick(true);
  check(putBack() == -3 && mine() && has("test_rule=7") && haveBefore(), "mine back, not in settings.txt: kept for another try");
  start();
  check(set("test_rule") == 7 && haveBefore(), "... the next start still has the friend's, and the way back");
  stick(false);
  check(putBack() == 2 && mine() && mineIn() && read("setup_before.txt").empty(), "... and once it can be written, mine are there");

  // settings.txt gone or stuck as the code comes in: mine are kept from what the game has
  stick(true);
  SDL_RemovePath((sFolder + "/settings.txt").c_str());
  check(applyShared(friends) == 2, "a code with settings.txt not to be had");
  stick(false);
  portSettingsSave();
  check(has("test_rule=7") && putBack() == 2 && mine() && mineIn(), "... mine back all the same");

  // a shared battle has the host's settings in memory: no code then, and settings.txt as it was
  const std::string file = read("settings.txt");
  portSettingsHoldSavesFor(PORT_HOLD_SAVES_BATTLE, 1);
  set("test_rule") = 9;
  check(applyShared(friends) == -5 && set("test_rule") == 9 && read("settings.txt") == file && !haveBefore(),
        "in a shared battle: nothing put in place");
  set("test_rule") = 3;
  portSettingsHoldSavesFor(PORT_HOLD_SAVES_BATTLE, 0);

  // a friend's room: the code before it, the way back in it
  check(applyShared(friends) == 2, "a code, then into a friend's room");
  joins("test_rule", 5);
  stick(true);
  check(putBack() == -3 && haveBefore() && has("test_rule=7"), "back there, not in settings.txt: kept for another try");
  stick(false);
  check(putBack() >= 0 && mineIn() && set("test_rule") == 5 && !haveBefore(), "mine in settings.txt, the host's rule in play");
  leaves();
  check(mine() && mineIn(), "... and mine once he has left it");

  // a code with Console-accurate mode: what it puts back of this device's own is no part of any code
  check(applyShared(console) >= 0 && set("console_accurate") == 1, "a code with Console-accurate mode");
  second();
  portSettingsSave(); // (the program's own look for a change does)
  check(set("crowd_control") == 0 && set("settings_per_file") == 1 && !read("console_accurate.txt").empty(), "... the original's");
  stick(true);
  check(putBack() == -3 && !read("console_accurate.txt").empty(), "back, not in settings.txt: what it kept stays too");
  start();
  check(set("console_accurate") == 1 && set("crowd_control") == 0, "... the next start as the code left it");
  stick(false);
  check(putBack() >= 0 && mine() && mineIn() && !has("console_accurate=1") && read("console_accurate.txt").empty(),
        "... and all of mine back");
  start();
  int was = 0;
  check(mine() && portConsoleAccurateKept("test_rule", &was) == 0, "... at the next start too");
  std::printf("setup_back_test: %s\n", sFailed ? "FAILED" : "ok");
  return sFailed != 0;
}
