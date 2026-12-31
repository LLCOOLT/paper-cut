// What a player makes, and what a friend sends, through the makers' own pages: the Master Quest sets, the challenges,
// the battles, the enemies, the Troubles and the setup codes (port/settings/features/*.cpp and the C files behind them,
// as they are), with a stand-in for Dear ImGui and SDL beside this file. Nothing made is lost to another of the same
// name, to a file line this version can't use or to a list read before it changed; a code that was cut short is refused
// at every length, and the whole one and an older version's (which has no check) still read.
//
//   makers_test <an empty folder it may write in>
#include "SDL3/SDL.h"
#include "imgui.h"

#include "../../../port/settings/creations.h"
#include "../../../port/settings/file_util.h"
#include "../../../port/settings/mod_sets.h"
#include "port/levels.h"
#include "port/place_music.h"
#include "port/battle_maker.h"
#include "port/battlex.h"
#include "port/companion_menu.h"
#include "port/enemy_variant.h"
#include "port/gameplus.h"
#include "port/master_quest.h"
#include "port/mods.h"
#include "port/pause_forms.h"
#include "port/player_trouble.h"
#include "port/playmodes.h"
#include "port/pm64.h"
#include "port/pm64_enemy.h"
#include "port/practice_tools.h"
#include "port/remix2.h"
#include "port/settings.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

static int sFailures, sChecks;
#define CHECK(c)                                                                                                       \
  do {                                                                                                                 \
    sChecks++;                                                                                                         \
    if (!(c)) {                                                                                                        \
      sFailures++;                                                                                                     \
      std::printf("%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c);                                                \
    }                                                                                                                  \
  } while (0)

std::string gClip;
Uint64 gTicks = 5000;
int gUiDisabled;
static std::string sDir;

// --- the page and the test's hand on it ---

// (the pages register themselves before main, in any order: made when first asked for)
static std::map<std::string, void (*)(int)>& pages() {
  static std::map<std::string, void (*)(int)> all;
  return all;
}
static std::map<std::string, const PortPauseForm*>& forms() {
  static std::map<std::string, const PortPauseForm*> all;
  return all;
}
static std::string sWant, sTypedText, sSaid;
static int sNth;
static bool sDid, sTyping;
static int sSlide;

static std::string plain(const char* label) {
  const std::string s = label;
  const size_t at = s.find("##");
  return at == 0 || at == std::string::npos ? s : s.substr(0, at);
}
bool uiPressed(const char* label) {
  if (sDid || sTyping || sWant.empty() || gUiDisabled > 0 || plain(label) != sWant || sNth-- > 0) {
    return false;
  }
  return sDid = true;
}
bool uiTyped(const char* label, char* buf, size_t size) {
  if (sDid || !sTyping || plain(label) != sWant) {
    return false;
  }
  std::snprintf(buf, size, "%s", sTypedText.c_str());
  return sDid = true;
}
bool uiSlid(const char* label, int* v) {
  if (sDid || !sTyping || plain(label) != sWant) {
    return false;
  }
  *v = sSlide;
  return sDid = true;
}
void uiSaid(const char* text) { sSaid += std::string(text) + "\n"; }

static void draw(const char* page) {
  sSaid.clear();
  CHECK(pages().count(page) == 1);
  pages()[page](0);
}
// the button of that name pressed (the nth of them, a list's row), then a frame more for what it says
static bool press(const char* page, const char* label, int nth = 0) {
  sWant = label, sNth = nth, sDid = sTyping = false;
  draw(page);
  const bool did = sDid;
  sWant.clear();
  draw(page);
  return did;
}
static bool type(const char* page, const char* label, const std::string& text, int number = 0) {
  sWant = label, sTypedText = text, sSlide = number, sDid = false, sTyping = true;
  draw(page);
  sWant.clear(), sTyping = false;
  return sDid;
}

static std::string fileOf(const std::string& name) {
  size_t n = 0;
  char* data = static_cast<char*>(SDL_LoadFile((sDir + "/" + name).c_str(), &n));
  const std::string s = data != nullptr ? std::string(data, n) : "";
  free(data);
  return s;
}
static void setFile(const std::string& name, const std::string& text) {
  CHECK(SDL_SaveFile((sDir + "/" + name).c_str(), text.data(), text.size()));
}
static bool has(const std::string& all, const std::string& part) { return all.find(part) != std::string::npos; }
static int count(const std::string& all, const std::string& part) {
  int n = 0;
  for (size_t at = 0; (at = all.find(part, at)) != std::string::npos; at += part.size()) {
    n++;
  }
  return n;
}

// --- the settings, kept as settings.txt has them: only what isn't at its default ---

struct Setting {
  int value, def;
};
static std::map<std::string, Setting>& settings() {
  static std::map<std::string, Setting> all;
  return all;
}
extern "C" {
int* portSettingsDeclare(const char* key, int def, int, int) {
  return &settings().emplace(key, Setting{def, def}).first->second.value;
}
int* portSettingsFind(const char* key) {
  const auto at = settings().find(key);
  return at != settings().end() ? &at->second.value : nullptr;
}
int portSettingsDefault(const char* key, int* v) {
  const auto at = settings().find(key);
  return at != settings().end() ? (*v = at->second.def, 1) : 0;
}
int portSettingsSetKey(const char* key, const char* v) {
  int* at = portSettingsFind(key);
  return at != nullptr ? (*at = atoi(v), 1) : 0;
}
// (in a friend's room: what the player has himself of the rules its host has in place)
static std::map<std::string, int> sRoomOwn;
static std::string settingsText() {
  std::string all;
  for (const auto& [key, s] : settings()) {
    const auto own = sRoomOwn.find(key);
    const int value = own != sRoomOwn.end() ? own->second : s.value;
    if (value != s.def) {
      all += key + "=" + std::to_string(value) + "\n";
    }
  }
  return all;
}
// (settings.txt can't be written: a full disk, another program has it. And a replay or a shared battle has it left alone)
static bool sSettingsStuck, sSettingsHeld;
void portSettingsSave(void) {
  if (!sSettingsStuck && !sSettingsHeld) {
    setFile("settings.txt", settingsText());
  }
}
char* portSettingsText(int* held) {
  *held = sSettingsHeld;
  if (!sSettingsHeld) {
    return strdup(settingsText().c_str());
  }
  return static_cast<char*>(SDL_LoadFile((sDir + "/settings.txt").c_str(), nullptr));
}
int portSettingsSaved(void) { return !sSettingsHeld && fileOf("settings.txt") == settingsText(); }
void portSettingsApply(void) {}
// Console-accurate mode's (console_accurate.cpp): what it locks, and whose the settings are
PortSettings* portSettings(void) {
  static PortSettings none;
  return &none;
}
int portSettingsPlayKeys(const char** keys, int) {
  static const char* const kKeys[] = {"battle_speed", "zz_last", "crowd_control", "settings_per_file"};
  std::copy(std::begin(kKeys), std::end(kKeys), keys);
  return int(std::size(kKeys));
}
int portSetupClassicValues(const char**, int*, int) { return 0; }
void portSetupKeptBack(int (*)(const char*)) {}
int portSettingsFileHad(const char*) { return 1; }
const char* portSaveFilesSettingsOf(void) { return ""; }
int portSaveFilesPutBackBegin(const char*, int) { return 1; }
int portSaveFilesPutBackEnd(void) { return portSettingsSaved(); }
int portSaveFilesPerFile(const char*) { return 0; }
int portStateSyncRuleOwn(const char* key, int* own) {
  const auto at = sRoomOwn.find(key);
  return at != sRoomOwn.end() ? (*own = at->second, 1) : 0;
}
int portStateSyncRuleSetOwn(const char* key, int value) {
  const auto at = sRoomOwn.find(key);
  return at != sRoomOwn.end() ? (at->second = value, 1) : 0;
}
int portReplayActive(void) { return 0; }
int portConsoleAccurateKept(const char* key, int* value);
const char* portSettingsUserPath(void) { return sDir.c_str(); }
const char* portPracticeUserDir(void) { return sDir.c_str(); }
void portSettingsAddSection(const char*, const char* label, const char*, unsigned, void (*draw)(int), const char*) {
  pages()[label] = draw;
}
void portSettingsAddToggle(const char*, const char*, const char*, unsigned, const char*, const char*) {}
void portSettingsAddChoice(const char*, const char*, const char*, unsigned, const char*, const char* const*, int,
                           const char*) {}
static std::vector<void (*)(int)>& overlays() { // (drawn each frame)
  static std::vector<void (*)(int)> all;
  return all;
}
void portSettingsAddOverlay(void (*draw)(int), int (*)(const void*)) { overlays().push_back(draw); }
void portPauseAddForm(const PortPauseForm* f) { forms()[f->section != nullptr ? f->section : ""] = f; }
int portLabOn(const char*) { return 1; }
const char* portTr(const char* t) { return t; }
const char* portTrLabel(const char* t) { return t; }
const char* portTrf(const char* f, ...) {
  static char out[1024];
  va_list ap;
  va_start(ap, f);
  std::vsnprintf(out, sizeof(out), f, ap);
  va_end(ap);
  return out;
}
static std::string sHeldByAnother; // a file another program has open for itself: there, and not to be read
FILE* portFopen(const char* path, const char* mode) {
  return !sHeldByAnother.empty() && sDir + "/" + sHeldByAnother == path ? nullptr : std::fopen(path, mode);
}
int portPathKind(const char* path) { return SDL_GetPathInfo(path, nullptr); }
FILE* portFileWriteOpen(const char* path, const char* mode) { return std::fopen((std::string(path) + ".new").c_str(), mode); }
int portFileWriteClose(FILE* f, const char* path) {
  return std::fclose(f) == 0 && SDL_RenamePath((std::string(path) + ".new").c_str(), path);
}

// the Start menu's typing page: what it opened with, how long it may be, and what a Done hands on
static std::string sTextStart;
static int sTextMax;
static void (*sTextDone)(const char*);
void portPauseTextOpen(const char*, const char* start, int max, const char*, void (*done)(const char*)) {
  sTextStart = start, sTextMax = max, sTextDone = done;
}

// the game's text: whether it is loaded, and which items it names (every one, once it is)
static bool sTextLoaded;
int portPracticeItemListed(int) { return sTextLoaded; }

// what the pages ask of the rest of the game
int gPortCompanionMenu;
int portPuzzleActive(int*, int*, int*) { return -1; }
int portPuzzleActiveMaster(void) { return -1; }
int portPuzzleMadeIndex(void) { return -2; }
int portPracticeItemFirst(int) { return 0; }
int portPracticeItemEnd(int) { return 0; }
const char* portPracticeItemName(int id, char* out, int size) { return std::snprintf(out, size, "item %d", id), out; }
const char* portBattlexEnemyName(int k, char* out, int size) { return std::snprintf(out, size, "enemy %d", k), out; }
const char* portPm64VariantName(const PortEnemyVariant* v, char* out, int size) {
  return std::snprintf(out, size, "%s", v->name), out;
}
int portPm64VariantOwnTattle(const PortEnemyVariant*) { return 1; }
void portBattlexSetUserVariants(const PortEnemyVariant*, int) {}
int portRemix2Fights(void) { return 0; }
int portRemix2Traits(void) { return 0; }
void portChallengeDeclare(void) {}
void portGameplusDeclare(void) {}
void portRemixDeclare(void) {}
void portSettingsSetInside(const char*, const char*) {}
int portModsCount(void);
int portExperimental(const char*) { return 0; }
static int sApart; // (a replay's own game, its settings in place)
int portReplayApart(void) { return sApart; }
int ssNetIsHost(void) { return 0; }
int portStateSyncOn(void) { return !sRoomOwn.empty(); }
void portDiscoverUsed(const char*) {}
void portTextForGame(const char* t, char* out, size_t size) { std::snprintf(out, size, "%s", t); }
}
namespace portui {
void hint(const char* t) { uiSaid(t); }
void notePlaceHere(const char*) {}
void sameLineOrButton(const char*) {}
void sameLineOrSmallButton(const char*) {}
bool button(const char*, bool) { return false; }
} // namespace portui
namespace portfile {
bool isLink(const std::string&) { return false; }
bool readPicked(const std::string&, uint64_t, std::vector<uint8_t>&) { return false; }
} // namespace portfile
namespace codecard {
void button(const char*, const std::function<std::string()>&, bool) {}
void openPage(const char*, const std::string&) {}
} // namespace codecard
extern "C" int makersTextLoaded(int on); // (stand_ins.c: the game's message table, there or not)

// --- a cut code, at every length: nothing of it is taken ---

static void cutCodes(const char* page, const char* field, const char* add, const std::string& code,
                     int (*listed)(), const char* what) {
  const size_t colon = code.find(':');
  CHECK(colon != std::string::npos && code.size() > colon + 8);
  const int before = listed();
  int taken = 0;
  for (size_t n = colon + 1; n < code.size(); n++) {
    CHECK(type(page, field, code.substr(0, n)));
    press(page, add);
    taken += listed() != before + taken ? 1 : 0;
  }
  if (taken > 0) {
    std::printf("%s: %d of %d cut codes taken as whole ones\n", what, taken, int(code.size() - colon - 1));
  }
  CHECK(taken == 0);
  CHECK(type(page, field, code)); // the whole one
  CHECK(press(page, add));
  CHECK(listed() == before + taken + 1);
}

// --- Master Quest sets ---

static void masterQuest() {
  const char* const page = "Master Quest sets";
  setFile("master_quest_sets.txt", "# mine\nPCMQ9:another-version's\n");
  const auto make = [&](const std::string& more) {
    CHECK(press(page, "Start an empty set"));
    CHECK(type(page, "##mqtext", "name My Master Quest\n" + more));
    CHECK(press(page, "Save to your sets"));
  };
  make("enemy * goomba hp+1\n");
  make("enemy * goomba hp+2\n"); // the same name: the first one stays
  CHECK(portMasterQuestCustomCount() == 2);
  char* friends = portMasterQuestCode("name My Master Quest\nenemy * goomba hp+3\n"); // (as an older version copies it)
  CHECK(type(page, "##mqcode", friends) && press(page, "Add from the code"));
  std::free(friends);
  CHECK(portMasterQuestCustomCount() == 3);

  // an edit of the first goes in its own place, and it stays the one in play
  int* const set = portSettingsFind("master_quest_set");
  const std::string first = portMasterQuestCustomText(0) != nullptr ? portMasterQuestCustomText(0) : "";
  CHECK(press(page, "Play this set", 0) && unsigned(*set) == portMasterQuestHash(first.c_str()));
  CHECK(press(page, "Edit", 0) && type(page, "##mqtext", "name My Master Quest\nenemy * goomba hp+9\n"));
  CHECK(press(page, "Save to your sets"));
  CHECK(portMasterQuestCustomCount() == 3 && has(portMasterQuestCustomText(0), "hp+9"));
  CHECK(unsigned(*set) == portMasterQuestHash(portMasterQuestCustomText(0)));
  CHECK(has(fileOf("master_quest_sets.txt"), "PCMQ9:another-version's"));

  CHECK(press(page, "Copy the code", 0));
  const std::string code = gClip;
  // what an older version keeps of that code (it looks for the code's own beginning, and has no check) is the set's own
  // text: the same set there and after an update, by the id a file names it with, and still one when it was edited there
  char* there = portMasterQuestFromCode(std::strstr(code.c_str(), "PCMQ1:"));
  CHECK(there != nullptr && std::strcmp(there, portMasterQuestCustomText(0)) == 0);
  std::free(there);
  CHECK(press(page, "Remove", 0) && portMasterQuestCustomCount() == 2);
  cutCodes(page, "##mqcode", "Add from the code", code, portMasterQuestCustomCount, "Master Quest");
  CHECK(press(page, "Start an empty set") && press(page, "Cancel"));
}

// a list another version wrote, whose texts start with notes that look like a code's check: each is a set as it stands,
// known by its whole text (master_quest_sets.txt is read once a run: a part of its own, tried on its own)
static void masterQuestList() {
  const std::string texts[] = {"#zz=1;\nname Mine\nenemy * goomba hp+1\n", "#zz\nname Two\nenemy * goomba hp+2\n",
                               "zz=5;\n", "#zz=99;\nname Three\nenemy * goomba hp+3\n"};
  std::string file = "# sets\n";
  for (const std::string& t : texts) {
    char* code = portMasterQuestCode(t.c_str());
    file += std::string(code) + "\n";
    std::free(code);
  }
  setFile("master_quest_sets.txt", file);
  CHECK(portMasterQuestCustomCount() == 3); // (the third is no set: kept in the file)
  int* const set = portSettingsDeclare("master_quest_set", 0, 0, 0xFFFFFF);
  for (int i = 0; i < portMasterQuestCustomCount(); i++) {
    const std::string& t = texts[i < 2 ? i : 3];
    CHECK(t == portMasterQuestCustomText(i));
    *set = int(portMasterQuestHash(t.c_str())); // (as "Play this set" there put it)
    CHECK(t == portMasterQuestSelectedText());
  }
  CHECK(press("Master Quest sets", "Remove", 0));
  CHECK(portMasterQuestCustomCount() == 2 && count(fileOf("master_quest_sets.txt"), "PCMQ1:") == 3);
}

// --- challenges ---

static int challengesListed() { return count(fileOf("challenges.txt"), "PCRULE1:"); }

static void challenges() {
  const char* const page = "Your challenges";
  setFile("challenges.txt", "# mine\nPCRULE9:another-version's\n");
  // two made one after the other, both with the name the page gives them
  CHECK(press(page, "New, from the settings now") && press(page, "Save to your challenges"));
  CHECK(press(page, "New, from the settings now") && press(page, "Save to your challenges"));
  CHECK(challengesListed() == 2);
  // a friend's of the same name, then an edit of one's own: only that one changes
  draw(page);
  CHECK(press(page, "Copy the code", 0));
  CHECK(type(page, "##rulecode", gClip) && press(page, "Add from the code"));
  CHECK(challengesListed() == 3);
  CHECK(press(page, "Edit", 0) && type(page, "Name", "Mine | hard") && press(page, "Save to your challenges"));
  CHECK(challengesListed() == 3);
  CHECK(has(fileOf("challenges.txt"), "PCRULE9:another-version's"));
  // one from the settings now, its code cut short; and a name with the mark the code itself uses keeps every rule
  *portSettingsDeclare("difficulty_enemy_hp", 100, 25, 300) = 150;
  *portSettingsDeclare("challenge_no_items", 0, 0, 1) = 1;
  *portSettingsDeclare("challenge_ohko", 0, 0, 1) = 1;
  *portSettingsDeclare("remix_seed", 0, 0, 99999) = 12345;
  CHECK(press(page, "New, from the settings now") && type(page, "Name", "One | two") &&
        press(page, "Save to your challenges"));
  CHECK(press(page, "Copy the code", 3));
  const std::string code = gClip;
  cutCodes(page, "##rulecode", "Add from the code", code, challengesListed, "challenge");
  *portSettingsFind("challenge_ohko") = 0;
  *portSettingsFind("remix_seed") = 1;
  CHECK(press(page, "Put in place", challengesListed() - 1));
  CHECK(*portSettingsFind("challenge_ohko") == 1 && *portSettingsFind("remix_seed") == 12345 &&
        *portSettingsFind("difficulty_enemy_hp") == 150);
  // an older version's own code, its name with that mark and no check
  CHECK(type(page, "##rulecode", "PCRULE1:QSB8IEJ8Y2hhbGxlbmdlX29oa289MTtyZW1peF9zZWVkPTc") && press(page, "Add from the code"));
  CHECK(press(page, "Put in place", challengesListed() - 1)); // A | B|challenge_ohko=1;remix_seed=7
  CHECK(*portSettingsFind("challenge_ohko") == 1 && *portSettingsFind("remix_seed") == 7);
}

// --- battles ---

static int battlesListed() { return count(fileOf("battles.txt"), "PCBATTLE1:"); }

static std::string battleCode(const PortMadeBattle& b) {
  static char out[PORT_MADE_CODE_MAX];
  return portMadeEncode(&b, out, sizeof(out)) > 0 ? out : "";
}

static void battles() {
  const char* const page = "Battle maker";
  PortMadeBattle b;
  sTextLoaded = makersTextLoaded(1); // (the game running: each is made there)
  portMadeInit(&b);
  std::snprintf(b.name, sizeof(b.name), "Badge fight");
  b.won = 1;
  for (b.badges[0] = 200; portMadeCheck(&b) != nullptr && b.badges[0] < 500; b.badges[0]++) {
  }
  for (b.items[0] = 100; portMadeCheck(&b) != nullptr && b.items[0] < 500; b.items[0]++) {
  }
  CHECK(portMadeCheck(&b) == nullptr);
  const std::string badge = battleCode(b);
  portMadeInit(&b);
  std::snprintf(b.name, sizeof(b.name), "Plain fight");
  const std::string bare = battleCode(b);
  CHECK(!badge.empty() && !bare.empty());
  setFile("battles.txt", "# mine\n" + badge + "\n" + bare + "\nPCBATTLE9:another-version's\n");

  sTextLoaded = makersTextLoaded(0); // the launcher: the game's text isn't loaded
  draw(page);
  CHECK(has(sSaid, "Badge fight") && has(sSaid, "Plain fight"));
  CHECK(press(page, "Remove", 1)); // (the file is written)
  CHECK(has(fileOf("battles.txt"), badge) && !has(fileOf("battles.txt"), bare));
  CHECK(has(fileOf("battles.txt"), "PCBATTLE9:another-version's"));
  sTextLoaded = makersTextLoaded(1);

  CHECK(press(page, "Copy the code", 0));
  cutCodes(page, "##bmcode", "Add from the code", std::string(gClip), battlesListed, "battle");
  CHECK(type(page, "##bmcode", bare) && press(page, "Add from the code") && has(fileOf("battles.txt"), bare));
}

// lists that can't be written: each page says so instead of "Saved." and "Added.", and what was made goes in as soon as it can
static std::vector<void (*)()> sOwed;
extern "C" void portRecordOwedDevice(void (*again)(void)) { sOwed.push_back(again); } // (asked at the title too: record_file_pc.c)
static void fullDisk() {
  const struct {
    const char *page, *file, *typed, *said;
  } kPages[] = {{"Battle maker", "battles.txt", "##bmcode", "Added."},
                {"Enemy maker", "enemies.txt", "##foecode", "Added."}};
  for (const auto& p : kPages) {
    std::string code;
    if (std::strcmp(p.page, "Battle maker") == 0) {
      PortMadeBattle b;
      portMadeInit(&b);
      std::snprintf(b.name, sizeof(b.name), "On a full disk");
      code = battleCode(b);
    } else {
      PortEnemyVariant v;
      char text[2048];
      portEnemyVariantInit(&v, 1);
      std::snprintf(v.name, sizeof(v.name), "On a full disk");
      code = portEnemyVariantCode(&v, text, sizeof(text)) > 0 ? text : "";
    }
    sOwed.clear();
    SDL_CreateDirectory((sDir + "/" + p.file + ".tmp").c_str()); // (in the way of the file written whole)
    const std::string before = fileOf(p.file);
    press(p.page, "Remove"); // (a full list has no room)
    CHECK(type(p.page, p.typed, code) && press(p.page, "Add from the code"));
    CHECK(has(sSaid, "The file couldn't be written.") && !has(sSaid, p.said));
    CHECK(fileOf(p.file) == before && !sOwed.empty());
    std::filesystem::remove(sDir + "/" + p.file + ".tmp");
    for (auto again : sOwed) {
      again();
    }
    CHECK(fileOf(p.file) != before && count(fileOf(p.file), code) == 1);
  }
}

// --- enemies ---

static int foesListed() { return count(fileOf("enemies.txt"), "PCFOE1:"); }

static void enemies() {
  const char* const page = "Enemy maker";
  std::string all = "# mine\n", ninth;
  for (int i = 0; i < 9; i++) { // (the game's eight, and one a file from elsewhere has besides)
    PortEnemyVariant v;
    char out[2048];
    portEnemyVariantInit(&v, 1);
    v.hpPercent = 150 + i;
    v.coins = 10 + i;
    std::snprintf(v.name, sizeof(v.name), "Foe %d", i);
    CHECK(portEnemyVariantCode(&v, out, sizeof(out)) > 0);
    all += ninth = std::string(out) + "\n";
  }
  setFile("enemies.txt", all + "PCFOE9:another-version's\n");
  CHECK(press(page, "Copy the code", 0));
  const std::string code = gClip;
  CHECK(press(page, "Remove", 0));
  CHECK(foesListed() == 8 && has(fileOf("enemies.txt"), ninth) && has(fileOf("enemies.txt"), "PCFOE9:another-version's"));
  CHECK(press(page, "Remove", 0) && press(page, "Remove", 0));
  cutCodes(page, "##foecode", "Add from the code", code, foesListed, "enemy");
}

// --- Troubles ---

static PortTrouble trouble(int coins) {
  PortTrouble t{};
  t.goal = PORT_TROUBLE_REACH;
  t.target = 1;
  t.reward = PORT_TROUBLE_COINS;
  t.value = coins;
  return t;
}
static std::string troubleCode(int coins) {
  const PortTrouble t = trouble(coins);
  char out[64];
  return portTroubleEncode(&t, out, sizeof(out)) > 0 ? out : "";
}
// what the Trouble Center's board does as a request is written there
static void boardWrites(int coins) {
  PortTrouble list[64];
  int n = portTroubleFileRead(list, 64);
  list[n++] = trouble(coins);
  CHECK(portTroubleFileWrite(list, n));
}
static int row(const PortPauseForm* f, const char* label) {
  PortPauseRow rows[16];
  const int n = f->rows(rows, 16);
  for (int i = 0; i < n; i++) {
    if (std::strcmp(rows[i].label, label) == 0) {
      return rows[i].id;
    }
  }
  return -1;
}

static void troubles() {
  const char* const page = "Your Troubles";
  const auto file = [] { return fileOf("troubles.txt"); };
  setFile("troubles.txt", "# mine\n" + troubleCode(20) + "\n" + troubleCode(30) + "\nPCTROUBLE9:another-version's\n");
  draw(page); // (the page looked at once)
  boardWrites(40);
  gTicks += 50; // (at once: the page hasn't looked again)
  CHECK(press(page, "New Trouble") && press(page, "Save to your Troubles"));
  CHECK(has(file(), troubleCode(20)) && has(file(), troubleCode(30)) && has(file(), troubleCode(40)));
  CHECK(count(file(), "PCTROUBLE1:") == 4 && has(file(), "PCTROUBLE9:another-version's"));
  // the file held by another program for a moment, as the page saves: nothing in it is lost, and the next try has it
  const std::string before = file();
  sHeldByAnother = "troubles.txt";
  CHECK(press(page, "New Trouble") && type(page, "Coins", "", 25) && press(page, "Save to your Troubles"));
  CHECK(has(sSaid, "couldn't be written") && file() == before);
  sHeldByAnother.clear();
  CHECK(press(page, "Save to your Troubles") && count(file(), "PCTROUBLE1:") == 5 && has(file(), troubleCode(40)));
  setFile("troubles.txt", before);
  // one being edited while another goes: the edit is that one's still
  gTicks += 2000;
  CHECK(press(page, "Edit", 1)); // (30)
  PortTrouble two[2] = {trouble(30), trouble(40)};
  CHECK(portTroubleFileWrite(two, 2));
  CHECK(type(page, "Coins", "", 35) && press(page, "Save to your Troubles"));
  CHECK(has(file(), troubleCode(35)) && has(file(), troubleCode(40)) && !has(file(), troubleCode(30)));
  // zeros a power cut left in the file: read within the line, and the lines around them stay
  setFile("troubles.txt", troubleCode(60) + "\n" + std::string(700, '\0') + "\nPCTROUBLE9:another-version's\n");
  gTicks += 2000;
  CHECK(press(page, "New Trouble") && press(page, "Save to your Troubles"));
  CHECK(has(file(), troubleCode(60)) && count(file(), "PCTROUBLE9:another-version's") == 1);
  // a code typed or pasted in the Start menu: alone, after the page's own prefix, and copied without its prefix
  const PortPauseForm* const form = forms()["Your Troubles"];
  int coins = 50;
  const std::string prefix = "PCTROUBLE1:";
  for (const std::string& before : {std::string(), prefix, std::string("-")}) {
    const std::string code = troubleCode(coins);
    form->act(row(form, "Add from a code"), 0);
    CHECK(sTextStart == prefix);
    const std::string typed = before == "-" ? code.substr(prefix.size()) : before + code;
    CHECK(int(typed.size()) <= sTextMax);
    sTextDone(typed.substr(0, size_t(sTextMax)).c_str());
    CHECK(has(file(), code));
    coins++;
  }
}

// --- setup codes ---

static void setups() {
  const char* const page = "Setup codes";
  int* const heads = portSettingsDeclare("fun_big_heads", 0, 0, 1);
  int* const speed = portSettingsDeclare("battle_speed", 100, 50, 300);
  int* const hard = portSettingsDeclare("zz_last", 0, 0, 1000); // (at the code's end)
  int* const badge = portSettingsDeclare("badge_maker_0_fx", 0, 0, 1 << 20);
  int* const confirm = portSettingsDeclare("menu_confirm_pad", 0, 0, 31);
  int* const language = portSettingsDeclare("text_language", 0, 0, 20);
  portSettingsDeclare("wheel_on_l", 0, 0, 1);
  // a friend's setup
  *heads = 1, *speed = 150, *hard = 123;
  CHECK(press(page, "Copy this setup's code"));
  const std::string code = gClip;
  // mine
  *heads = 0, *speed = 200, *hard = 7, *badge = 4321, *confirm = 3, *language = 2;
  int taken = 0;
  for (size_t n = code.find(':') + 1; n < code.size(); n++) {
    CHECK(type(page, "A preset's code", code.substr(0, n)));
    press(page, "Put in place");
    taken += *heads != 0 || *speed != 200 || *hard != 7;
    *heads = 0, *speed = 200, *hard = 7, *badge = 4321, *confirm = 3, *language = 2;
  }
  if (taken > 0) {
    std::printf("setup: %d of %d cut codes taken as whole ones\n", taken, int(code.size() - code.find(':') - 1));
  }
  CHECK(taken == 0);
  // his own setup can't be kept (setup_before.txt can't be written): the friend's isn't left in its place
  const std::string blocked = sDir + "/setup_before.txt.tmp";
  SDL_CreateDirectory(blocked.c_str());
  CHECK(type(page, "A preset's code", code) && press(page, "Put in place"));
  CHECK(*heads == 0 && *speed == 200 && *hard == 7 && *badge == 4321);
  std::error_code none;
  CHECK(std::filesystem::remove(blocked, none));
  CHECK(type(page, "A preset's code", code) && press(page, "Put in place"));
  CHECK(*heads == 1 && *speed == 150 && *hard == 123);
  CHECK(*badge == 4321 && *confirm == 3 && *language == 2); // the player's own stay
  // another on top of it, an older version's (no check), then back to mine
  CHECK(type(page, "A preset's code", "PCSET1:ZnVuX2JpZ19oZWFkcz0xO2JhdHRsZV9zcGVlZD03NTtiYWRnZV9tYWtlcl8wX2Z4PTk") &&
        press(page, "Put in place")); // fun_big_heads=1;battle_speed=75;badge_maker_0_fx=9
  CHECK(*heads == 1 && *speed == 75 && *hard == 0 && *badge == 4321);
  CHECK(press(page, "Put mine back"));
  CHECK(*heads == 0 && *speed == 200 && *hard == 7 && *badge == 4321);
  CHECK(!press(page, "Put mine back")); // (once: there's nothing more to put back)

  // nothing can be written, settings.txt neither: the friend's setup is no longer in place after "couldn't be written"
  const auto put = [&] { return type(page, "A preset's code", code) && press(page, "Put in place"); };
  const auto mine = [&] { return *heads == 0 && *speed == 200 && *hard == 7; };
  const auto his = [&] { return *heads == 1 && *speed == 150 && *hard == 123; };
  sSettingsStuck = true;
  SDL_CreateDirectory(blocked.c_str());
  CHECK(put() && has(sSaid, "couldn't be written") && mine());
  CHECK(std::filesystem::remove(blocked, none) && fileOf("setup_before.txt").empty());
  // settings.txt alone can't: put in place, then back
  CHECK(put() && his() && press(page, "Put mine back") && mine());
  // ... and back with the friend's in settings.txt: what was kept stays until his own are there
  sSettingsStuck = false;
  CHECK(put() && has(fileOf("settings.txt"), "battle_speed=150"));
  sSettingsStuck = true;
  CHECK(press(page, "Put mine back") && mine() && has(sSaid, "couldn't be saved") && !fileOf("setup_before.txt").empty());
  sSettingsStuck = false;
  CHECK(press(page, "Put mine back") && mine() && fileOf("setup_before.txt").empty());
  CHECK(has(fileOf("settings.txt"), "battle_speed=200"));
  // settings.txt can't be read as the code is put in place: his own are kept all the same
  sSettingsStuck = true;
  SDL_RemovePath((sDir + "/settings.txt").c_str());
  CHECK(put());
  sSettingsStuck = false;
  portSettingsSave();
  CHECK(his() && press(page, "Put mine back") && mine());
  // a replay's or a shared battle's settings in place: the code is the player's, and none is put in
  *heads = 1, *speed = 300;
  sSettingsHeld = true;
  CHECK(put() && has(sSaid, "Can't do that right now") && *heads == 1 && *speed == 300 && *hard == 7);
  CHECK(press(page, "Copy this setup's code"));
  sSettingsHeld = false;
  *heads = 0, *speed = 200;
  const std::string copied = gClip;
  CHECK(press(page, "Copy this setup's code") && gClip == copied);

  // back to mine in a friend's room, whose host's rules are in place: they stay, and mine are in settings.txt for after it
  CHECK(put() && his());
  sRoomOwn = {{"zz_last", *hard}}, *hard = 50;
  sSettingsStuck = true;
  CHECK(press(page, "Put mine back") && has(sSaid, "couldn't be saved") && !fileOf("setup_before.txt").empty());
  sSettingsStuck = false;
  CHECK(press(page, "Put mine back") && *hard == 50 && sRoomOwn["zz_last"] == 7 && *heads == 0 && *speed == 200);
  CHECK(has(fileOf("settings.txt"), "zz_last=7") && fileOf("setup_before.txt").empty());
  // ... and a friend's put in place there: the same
  CHECK(put() && *hard == 50 && sRoomOwn["zz_last"] == 123 && *speed == 150 && has(fileOf("settings.txt"), "zz_last=123"));
  CHECK(press(page, "Put mine back") && *hard == 50 && sRoomOwn["zz_last"] == 7);
  *hard = sRoomOwn["zz_last"];
  sRoomOwn.clear();
  CHECK(mine());
}

// a setup code with Console-accurate mode on, and one without it over the player's own: what that mode keeps
// (console_accurate.txt) is the player's alone, for a daily seed and for the next time it is turned on
static void setupsConsole() {
  const char* const page = "Setup codes";
  int* const speed = portSettingsFind("battle_speed");
  int* const hard = portSettingsFind("zz_last");
  int* const on = portSettingsFind("console_accurate");
  // (this device's own: that mode puts them back to the original's too, a code never has them)
  int* const chat = portSettingsDeclare("crowd_control", 0, 0, 1);
  int* const perFile = portSettingsDeclare("settings_per_file", 1, 0, 1);
  const auto second = [] { // (and a little more: the mode looks once a second)
    gTicks += 1100;
    for (void (*draw)(int) : overlays()) {
      draw(0);
    }
  };
  const auto put = [&](const std::string& code) {
    return type(page, "A preset's code", code) && press(page, "Put in place");
  };
  const auto kept = [](const char* key) {
    int v = -1;
    return portConsoleAccurateKept(key, &v) == 1 ? v : -1;
  };
  *on = 1, *speed = 100, *hard = 0; // (a friend's)
  CHECK(press(page, "Copy this setup's code"));
  const std::string console = gClip;
  *on = 0, *speed = 150;
  CHECK(press(page, "Copy this setup's code"));
  const std::string plainOne = gClip;

  *speed = 200, *hard = 7, *chat = 1, *perFile = 0; // mine
  const auto device = [&] { return *chat == 1 && *perFile == 0; };
  const auto original = [&] { return *chat == 0 && *perFile == 1; };
  for (int again = 0; again < 2; again++) {
    CHECK(put(console) && *on == 1 && device());
    second();
    CHECK(kept("battle_speed") == 100 && *speed == 100 && original());
    CHECK(press(page, "Put mine back") && *on == 0 && *speed == 200 && *hard == 7 && device());
    CHECK(has(fileOf("settings.txt"), "crowd_control=1") && has(fileOf("settings.txt"), "settings_per_file=0"));
    CHECK(kept("battle_speed") == -1 && fileOf("console_accurate.txt").empty());
    second();
  }
  // what it keeps can't be read as they are to come back, or settings.txt can't be written: nothing of it is lost
  CHECK(put(console));
  second();
  sHeldByAnother = "console_accurate.txt";
  CHECK(press(page, "Put mine back") && has(sSaid, "couldn't be read") && *on == 1 && original());
  sHeldByAnother.clear();
  sSettingsStuck = true;
  CHECK(press(page, "Put mine back") && has(sSaid, "couldn't be saved") && !fileOf("console_accurate.txt").empty());
  sSettingsStuck = false;
  CHECK(press(page, "Put mine back") && *on == 0 && device() && fileOf("console_accurate.txt").empty());
  second();
  // another code over that one, without the mode: they are back with it, and one changed since stays as it is
  CHECK(put(console));
  second();
  CHECK(original() && put(plainOne) && *on == 0 && device());
  *chat = 0;
  CHECK(press(page, "Put mine back") && *on == 0 && *speed == 200 && *hard == 7 && *chat == 0 && *perFile == 0);
  second();
  *chat = 1;
  // a code that can't stay (his own couldn't be kept) changes none of them, whatever that file still has
  setFile("console_accurate.txt", "crowd_control=0\nsettings_per_file=1\n");
  SDL_CreateDirectory((sDir + "/setup_before.txt.tmp").c_str());
  CHECK(put(console) && has(sSaid, "couldn't be written") && *on == 0 && device());
  std::error_code none;
  CHECK(std::filesystem::remove(sDir + "/setup_before.txt.tmp", none) && std::filesystem::remove(sDir + "/console_accurate.txt", none));
  second();
  // in a friend's room whose host has it off: the player's own is on, and goes off for after it
  CHECK(put(console));
  second();
  sRoomOwn = {{"console_accurate", 1}}, *on = 0;
  CHECK(press(page, "Put mine back") && sRoomOwn["console_accurate"] == 0 && *on == 0 && device());
  CHECK(fileOf("console_accurate.txt").empty() && !has(fileOf("settings.txt"), "console_accurate"));
  sRoomOwn.clear();
  second();
  CHECK(*speed == 200 && *hard == 7 && device());
  // turned on by something else, then off by its switch: mine again
  *on = 1;
  second();
  CHECK(*speed == 100 && *hard == 0 && kept("battle_speed") == 200);
  CHECK(press("Console-accurate mode", "Console-accurate mode") && *on == 0 && *speed == 200 && *hard == 7);
  CHECK(fileOf("console_accurate.txt").empty());

  // his own mode on, a code without it over it: his settings are in that file alone
  CHECK(press("Console-accurate mode", "Console-accurate mode") && *on == 1 && *speed == 100);
  second();
  CHECK(original() && put(plainOne) && *on == 0 && *speed == 150 && device());
  second();
  CHECK(kept("battle_speed") == -1 && has(fileOf("console_accurate.txt"), "battle_speed=200"));
  CHECK(press(page, "Put mine back") && *on == 1 && *speed == 100);
  second();
  CHECK(kept("battle_speed") == 200 && original());
  // ... in a friend's room whose host has it off: the switch there would keep the host's settings in the place of his
  const std::string own = fileOf("console_accurate.txt");
  sRoomOwn = {{"console_accurate", 1}, {"battle_speed", 100}}, *on = 0, *speed = 300;
  second();
  CHECK(!press("Console-accurate mode", "Console-accurate mode") && *on == 0 && fileOf("console_accurate.txt") == own);
  sRoomOwn.clear(), *on = 1, *speed = 100;
  second();
  // ... and in a replay's own game, played to its end, with the mode off outside it
  CHECK(fileOf("console_accurate.txt") == own && SDL_RemovePath((sDir + "/console_accurate.txt").c_str()));
  sApart = 1, *on = 0;
  second();
  *on = 1;
  second();
  CHECK(!press("Console-accurate mode", "Console-accurate mode") && fileOf("console_accurate.txt").empty());
  sApart = 0;
  setFile("console_accurate.txt", own);
  CHECK(press("Console-accurate mode", "Console-accurate mode") && *on == 0 && *speed == 200 && *hard == 7 && device());
}

// a level made after one was removed is a level of its own: no best time of that one's, no mark as someone else's
static void levels() {
  const std::string dir = sDir + "/levels";
  SDL_CreateDirectory(dir.c_str());
  for (const char* f : {"my-level.pclevel", "my-level-2.pclevel", "my-level-3.pclevel", "best.txt", "added.txt"}) {
    SDL_RemovePath((dir + "/" + f).c_str());
  }
  CHECK(portLevelNewId("My level") == "my-level");
  setFile("levels/my-level.pclevel", "PCLEVEL1:x\n");
  CHECK(portLevelNewId("My level") == "my-level-2");
  setFile("levels/best.txt", "cave 1200\nmy-level 300\n"); // (won in five seconds)
  CHECK(portLevelRemove("my-level"));
  CHECK(portLevelNewId("My level") == "my-level-2");
  setFile("levels/added.txt", "my-level-2\r\nfriend"); // (a friend's, removed too)
  CHECK(portLevelNewId("My level") == "my-level-3");
  CHECK(portLevelNewId("friend") == "friend-2" && portLevelNewId("Cave") == "cave-2" && portLevelNewId("Cav") == "cav");
}

namespace modmgr {
void listChanged(unsigned) {}
} // namespace modmgr
// a friend's creations mod turned on, played as the mods folder has it: its lists join the player's own, nothing of the
// player's changed or there twice, and what couldn't be written comes in at the next start
static std::map<std::string, std::string> sModFiles;
static PortModInfo sMod;
static std::string sModPath, sJoinedSaid;
extern "C" {
// (more of them, for the sets: a list whose order another program kept from being read)
static std::vector<PortModInfo> sModList;
static int sListAgain;               // (portModsListAgain's answer, once)
static void (*sAtSetEnabled)();      // (what the next change of the list brings)
int portModsCount(void) { return !sModList.empty() ? int(sModList.size()) : sModFiles.empty() ? 0 : 1; }
const PortModInfo* portModsGet(int i) { return !sModList.empty() ? &sModList[size_t(i)] : &sMod; }
int portModsListAgain(void) { return std::exchange(sListAgain, 0); }
void portModsSetEnabled(int i, int on) {
  const std::string id = sModList[size_t(i)].id;
  if (sAtSetEnabled != nullptr) {
    std::exchange(sAtSetEnabled, nullptr)();
  }
  for (PortModInfo& m : sModList) {
    m.enabled = m.id == id ? on : m.enabled;
  }
}
const char* portModsPath(int) { return sModPath.c_str(); }
const char* portModsDir(void) { return sDir.c_str(); }
void portModsReload(void) {}
void portSaveStateNoticeMade(const char* shown, const char*) { sJoinedSaid = shown; }
void portDiscoverReady(const char*) {}
}
std::vector<std::string> portModsFiles(int, const std::string& dir) {
  std::vector<std::string> out;
  for (const auto& [name, text] : sModFiles) {
    if (name.compare(0, dir.size(), dir) == 0) out.push_back(name);
  }
  return out;
}
bool portModsReadFile(int, const std::string& rel, std::vector<uint8_t>& out) {
  const auto at = sModFiles.find(rel);
  if (at == sModFiles.end()) return false;
  out.assign(at->second.begin(), at->second.end());
  return true;
}
namespace hd {
struct Image;
std::vector<uint8_t> encodePng(const Image&) { return {}; }
} // namespace hd

static std::string foeCode(int coins, bool share) {
  PortEnemyVariant v;
  char out[2048];
  portEnemyVariantInit(&v, 1);
  v.coins = coins;
  std::snprintf(v.name, sizeof(v.name), "Foe %d", coins);
  return (share ? portEnemyVariantShareCode(&v, out, sizeof(out)) : portEnemyVariantCode(&v, out, sizeof(out))) > 0 ? out : "";
}
static std::string fightCode(const char* name, bool share) {
  static char out[PORT_MADE_CODE_MAX];
  PortMadeBattle b;
  portMadeInit(&b);
  std::snprintf(b.name, sizeof(b.name), "%s", name);
  return (share ? portMadeShareCode(&b, out, sizeof(out)) : portMadeEncode(&b, out, sizeof(out))) > 0 ? out : "";
}

static void creationsMod() {
  const auto start = [](const char* path) { // (the mods read again: what a start or a change of the list does)
    sModPath = path;
    sJoinedSaid.clear();
    for (int i = 0; i < 30; i++) creations::tick();
  };
  const std::string blocked = sDir + "/battles.txt.tmp";
  SDL_CreateDirectory((sDir + "/levels").c_str());
  for (const char* f : {"creations_joined.txt", "levels/my-level.pclevel", "levels/my-level-2.pclevel", "levels/my-level-3.pclevel"}) {
    SDL_RemovePath((sDir + "/" + f).c_str());
  }
  sTextLoaded = makersTextLoaded(1);
  // the player's: a level removed whose best time is still there, one added from a code since removed too, and a list each
  setFile("levels/best.txt", "my-level 300\n");
  setFile("levels/added.txt", "my-level-2\n");
  setFile("troubles.txt", "# mine\n" + troubleCode(20) + "\n");
  setFile("battles.txt", "# mine\n" + fightCode("Mine", false) + "\nPCBATTLE9:another-version's\n");
  setFile("enemies.txt", "# mine\n" + foeCode(5, false) + "\n");
  // the friend's: a level of the same name; the player's own battle and enemy back again, copied with "Copy the code"
  sMod.id = "a.friend", sMod.name = "A friend's";
  sMod.enabled = 1, sMod.kinds = PORT_MOD_KIND_CREATIONS;
  sModFiles = {{"creations/levels/my-level.pclevel", "PCLEVEL1:theirs\n"},
               {"creations/troubles.txt", "# theirs\n" + troubleCode(20) + "\n" + troubleCode(45) + "\n"},
               {"creations/battles.txt", fightCode("Mine", true) + "\n" + fightCode("Theirs", true) + "\n"},
               {"creations/enemies.txt", foeCode(5, true) + "\n" + foeCode(6, false) + "\n"}};
  SDL_CreateDirectory(blocked.c_str()); // (battles.txt can't be written: a full disk, a folder kept from it)
  start("first");
  CHECK(fileOf("levels/my-level-3.pclevel") == "PCLEVEL1:theirs\n"); // (none of the two ids that have a line still)
  CHECK(fileOf("levels/my-level.pclevel").empty() && fileOf("levels/my-level-2.pclevel").empty());
  CHECK(count(fileOf("troubles.txt"), "PCTROUBLE1:") == 2 && has(fileOf("troubles.txt"), troubleCode(45)));
  CHECK(count(fileOf("enemies.txt"), "PCFOE1:") == 2 && has(fileOf("enemies.txt"), foeCode(6, false)));
  CHECK(battlesListed() == 1 && !has(fileOf("creations_joined.txt"), "a.friend"));
  CHECK(has(sJoinedSaid, "1 levels, 1 Troubles, 0 battles and 1 enemies"));
  std::error_code none;
  CHECK(std::filesystem::remove(blocked, none));
  start("second"); // (the rest of it, and nothing a second time)
  const std::string all = fileOf("battles.txt");
  CHECK(battlesListed() == 2 && has(all, fightCode("Mine", false)) && has(all, fightCode("Theirs", false)));
  CHECK(has(all, "# mine\n") && has(all, "PCBATTLE9:another-version's"));
  CHECK(has(fileOf("creations_joined.txt"), "a.friend") && has(sJoinedSaid, "0 levels, 0 Troubles, 1 battles and 0 enemies"));
  CHECK(press("Battle maker", "Remove", 1) && battlesListed() == 1); // (deleted by the player: it stays away)
  start("third");
  CHECK(battlesListed() == 1 && sJoinedSaid.empty() && count(fileOf("creations_joined.txt"), "a.friend") == 1);
  CHECK(count(fileOf("troubles.txt"), "PCTROUBLE1:") == 2 && count(fileOf("enemies.txt"), "PCFOE1:") == 2);
  CHECK(fileOf("levels/my-level-4.pclevel").empty() && fileOf("levels/best.txt") == "my-level 300\n");
  // another friend's, with more enemies than there is room for: said, and they come in as room is made. What the player
  // removed of the first ones stays away
  sMod.id = "b.friend", sMod.name = "B friend's";
  std::string many;
  for (int i = 0; i < 8; i++) {
    many += foeCode(20 + i, false) + "\n";
  }
  sModFiles = {{"creations/enemies.txt", many}};
  start("fourth");
  CHECK(foesListed() == 8 && has(sJoinedSaid, "0 battles and 6 enemies") && has(sJoinedSaid, "B friend's: no room for 2."));
  CHECK(!has(fileOf("enemies.txt"), foeCode(26, false)) && count(fileOf("creations_joined.txt"), "room ") == 2);
  start("fifth"); // (no room still: nothing said again)
  CHECK(foesListed() == 8 && sJoinedSaid.empty());
  CHECK(press("Enemy maker", "Remove", 3) && press("Enemy maker", "Remove", 3) && press("Enemy maker", "Remove", 3) && foesListed() == 5);
  start("sixth");
  const std::string foes = fileOf("enemies.txt");
  CHECK(foesListed() == 7 && has(foes, foeCode(26, false)) && has(foes, foeCode(27, false)) && !has(foes, foeCode(21, false)));
  CHECK(has(sJoinedSaid, "0 battles and 2 enemies") && count(fileOf("creations_joined.txt"), "room ") == 0);
  start("seventh");
  CHECK(foesListed() == 7 && sJoinedSaid.empty());
  sModFiles.clear();
}

// a mod set's list under the name of one of the player's own: both are there after it
void ImGui::SetClipboardText(const char* text) { gClip = text; }
static void modSets() {
  const char* const page = "Mod sets";
  setFile("mod_sets.txt", "set\tMy mods\tone,two\nfile\t0123\tMy mods\n");
  gClip = "Paper Cut mod set: My mods\n- Three 1.0 [three]\n";
  CHECK(press(page, "Paste a list"));
  const std::string both = "set\tMy mods\tone,two\nset\tMy mods 2\tthree\nfile\t0123\tMy mods\n";
  CHECK(fileOf("mod_sets.txt") == both);
  CHECK(press(page, "Paste a list") && fileOf("mod_sets.txt") == both); // (the same once more: there already)
}

// medals and bests with a line spoilt by hand: the others are all read, and the file as it was stays beside it
static void spoiltLines() {
  const std::string mine = "boss.1 7 100 3\nboss.2 o 90 4\n\nboss.3 1 80 5\r\n";
  setFile("medals.txt", mine);
  std::string all, kept;
  bool read = false;
  const auto take = [&](const char* line) {
    char key[48];
    unsigned long long a, b, c;
    if (std::sscanf(line, "%47s %llu %llu %llu", key, &a, &b, &c) != 4) {
      return false;
    }
    all += std::string(key) + " ";
    return true;
  };
  CHECK(portfile::readLines(sDir + "/medals.txt", read, kept, take) && read && all == "boss.1 boss.3 ");
  CHECK(kept == "medals.txt.bad" && fileOf("medals.txt.bad") == mine);
  setFile("medals.txt", "boss.1 7 100 3\n");
  CHECK(portfile::readLines(sDir + "/medals.txt", read, kept, take) && kept.empty());
  CHECK(!portfile::readLines(sDir + "/none.txt", read, kept, take) && read && kept.empty());
  setFile("medals.txt", "?\n"); // (another one: the first kept stays)
  portfile::readLines(sDir + "/medals.txt", read, kept, take);
  CHECK(kept == "medals.txt.bad2" && fileOf("medals.txt.bad") == mine && fileOf(kept) == "?\n");
}

// a set put to use while mods.txt is first read (it was held as the mods were): the list has another order and others on
// from the first change on. Every mod is as the set has it, none is passed over
static void modSetUsed() {
  setFile("mod_sets.txt", "set\tMy mods\tone,two\n");
  for (int late = 0; late < 2; late++) {
    const auto mod = [](const char* id, int on) {
      PortModInfo m{};
      m.id = m.name = m.folder = id, m.enabled = on, m.kinds = PORT_MOD_KIND_FILES;
      return m;
    };
    sModList = {mod("four", 1), mod("one", 0), mod("three", 1), mod("two", 1)};
    static const auto read = [] { // (mods.txt's own)
      std::swap(sModList[0], sModList[3]);
      std::swap(sModList[1], sModList[2]);
      sModList[0].enabled = 0; // (two; three, one, four)
      sModList[1].enabled = 1;
      sListAgain = 1;
    };
    sAtSetEnabled = late ? +read : nullptr;
    if (!late) {
      read();
    }
    CHECK(late || press("Mod sets", "My mods  (2)"));
    CHECK(press("Mod sets", "Use"));
    for (const PortModInfo& m : sModList) {
      const std::string id = m.id;
      CHECK((m.enabled != 0) == (id == "one" || id == "two"));
    }
  }
  sModList.clear();
}

// each list held by another program as the page first asks for it, one more made meanwhile: nothing goes over the file,
// and once it can be read it has both (each is read once a run: a part of its own)
static void lateLists() {
  sTextLoaded = makersTextLoaded(1);
  // other: a line of another version's, which stays too
  const auto late = [](const char* file, const char* page, const std::string& old, const char* other,
                       const std::function<bool()>& make, const char* mark) {
    setFile(file, old + "\n" + other + "\n");
    const std::string before = fileOf(file);
    sHeldByAnother = file;
    draw(page);
    const bool made = make();
    CHECK(made && fileOf(file) == before);
    sHeldByAnother.clear();
    gTicks += 2000;
    draw(page);
    const std::string all = fileOf(file);
    CHECK(count(all, mark) == 2 && has(all, old) && has(all, other));
    draw(page);
    CHECK(fileOf(file) == all);
    if (count(all, mark) != 2 || !has(all, old)) {
      std::printf("%s is:\n%s", file, all.c_str());
    }
  };
  late("challenges.txt", "Your challenges", "PCRULE1:QSAvIEJ8Y2hhbGxlbmdlX29oa289MTtyZW1peF9zZWVkPTc", "PCRULE9:other", [] {
    return press("Your challenges", "New, from the settings now") && press("Your challenges", "Save to your challenges");
  }, "PCRULE1:");
  late("battles.txt", "Battle maker", fightCode("Old", false), "PCBATTLE9:other", [] {
    return type("Battle maker", "##bmcode", fightCode("New", true)) && press("Battle maker", "Add from the code");
  }, "PCBATTLE1:");
  late("enemies.txt", "Enemy maker", foeCode(5, false), "PCFOE9:other", [] {
    return type("Enemy maker", "##foecode", foeCode(6, true)) && press("Enemy maker", "Add from the code");
  }, "PCFOE1:");
  // (another of the same name: both stay, and the save files' notes go by the older one)
  late("mod_sets.txt", "Mod sets", "set\tMy mods\tone,two", "file\t0123\tMy mods", [] {
    gClip = "Paper Cut mod set: My mods\n- Three 1.0 [three]\n";
    return press("Mod sets", "Paste a list");
  }, "set\t");
  CHECK(has(fileOf("mod_sets.txt"), "set\tMy mods 2\tthree\n"));
}

// a Places' music code cut short leaves the player's picks alone
static void places() {
  char code[4096];
  const int game = PORT_PLACE_MUSIC_PM64;
  portPlaceMusicSet(game, "BGM_STG0_GOR1", "12");
  portPlaceMusicSet(game, "BGM_STG1_HEI1", "=");
  portPlaceMusicSet(game, "BGM_STG8_LST3", "140");
  CHECK(portPlaceMusicCode(game, code, sizeof(code)) == int(std::strlen(code)));
  const std::string whole = code;
  portPlaceMusicClear(game);
  portPlaceMusicSet(game, "BGM_STG1_NOK1", "7");
  int taken = 0;
  for (size_t n = 0; n < whole.size(); n++) {
    portPlaceMusicFromCode(whole.substr(0, n).c_str(), nullptr);
    if (portPlaceMusicPicks(game) != 1 || portPlaceMusicPicked(game, "BGM_STG1_NOK1") == nullptr) {
      taken++;
      portPlaceMusicClear(game);
      portPlaceMusicSet(game, "BGM_STG1_NOK1", "7");
    }
  }
  if (taken > 0) {
    std::printf("places: %d of %d cut codes taken as whole ones\n", taken, int(whole.size()));
  }
  CHECK(taken == 0);
  CHECK(portPlaceMusicFromCode((whole + "\r\n").c_str(), nullptr) == 3 && portPlaceMusicPicks(game) == 3);
  const char* last = portPlaceMusicPicked(game, "BGM_STG8_LST3");
  CHECK(last != nullptr && std::strcmp(last, "140") == 0);
  // an older version's code
  CHECK(portPlaceMusicFromCode("PCPLACES1 pm64 STG0_GOR1=5|STG1_HEI1==", nullptr) == 2 && portPlaceMusicPicks(game) == 2);
}

int main(int argc, char** argv) {
  if (argc < 2) {
    return 2;
  }
  sDir = argv[1];
  SDL_CreateDirectory(sDir.c_str());
  for (const char* f : {"setup_before.txt", "settings.txt", "place_music.txt", "console_accurate.txt", "medals.txt.bad",
                        "medals.txt.bad2"}) {
    SDL_RemovePath((sDir + "/" + f).c_str());
  }
  const struct {
    const char* name;
    void (*run)();
  } kTests[] = {{"master quest list", masterQuestList}, {"master quest", masterQuest}, {"challenges", challenges},
                {"battles", battles},                   {"enemies", enemies},          {"troubles", troubles},
                {"setups", setups},                     {"setups, console", setupsConsole}, {"levels", levels},
                {"creations", creationsMod},
                {"mod sets", modSets},                  {"mod set used", modSetUsed},  {"spoilt lines", spoiltLines},
                {"full disk", fullDisk},                {"places", places},            {"late lists", lateLists}};
  for (const auto& t : kTests) {
    const int before = sFailures;
    if (argc > 2 ? std::strcmp(argv[2], t.name) != 0 : t.run == masterQuestList || t.run == lateLists || t.run == modSetUsed) {
      continue;
    }
    t.run();
    std::printf("%s: %s\n", t.name, sFailures == before ? "ok" : "FAILED");
  }
  std::printf("makers_test: %d checks, %d failed\n", sChecks, sFailures);
  return sFailures != 0;
}
