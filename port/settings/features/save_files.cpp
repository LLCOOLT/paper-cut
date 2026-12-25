// Unlimited save files and settings per save file (port/include/port/save_files.h).
//
// The library: every save the game writes into one of the memory card's four
// files is also kept here, as that slot's GameCube image, under the save
// file's own id:
//   <user>/Save files/<JAP|USA|EUR>/<id>/save.bin   the slot (0x4000 bytes)
//                                       /info.txt   name=<the player's name for it>
//                                       /thumb.bmp  where it was saved
// The id lives in the slot itself, in Paper Cut's block (cardsave_pc.h), so it
// travels with the card: a file loaded and saved again updates its own entry;
// a copy (the file select's Copy) is a new file. Any entry goes back into one
// of the card's files (the save there kept in the library first), the card
// staying a .gci Dolphin reads; Dolphin and the GameCube ignore the block.
//
// Settings per save file: the difficulty, the Enhancements (Gameplay+) and
// the challenge rules are written into the same block at each save and set
// again when that file is loaded (cardCopy2Main), so each file plays by its own
// rules; display, sound and controls stay global. The block is part of the
// card's bytes, which online's setup sends to the guest, and both games load
// the file in the same frame: the same settings on both sides.
//
// Since 0.6.0 the file also keeps its hero (Play as), Mirror mode,
// Director's Cut and the remake's rules (one packed line), and the run it plays in: the built-in randomizer's game
// and the Archipelago seed file, stamped at a new file's first save. Loading a file whose run is not this start's
// starts the game again into it. A file saved before (no line for a setting) takes the device's value at its first
// load and keeps it from its next save; a file from before with no run follows the Randomizer switch as it did.
#include "port/adventure_setup.h"
#include "port/area_maps.h"
#include "port/cardsave_pc.h"
#include "port/coop_partners.h"
#include "port/file_in_play.h"
#include "port/hint_log.h" // (Merluvlee's hint log: its line in the block)
#include "port/mod_notes.h"
#include "port/play_together.h" // (Relay playthrough: its lines in the block)
#include "port/legend_mode.h" // (the Legend difficulty: its mark in the block)
#include "../mod_sets.h"
#include "port/pause_forms.h"
#include "port/restart.h"
#include "port/resume.h"
#include "port/save_convert.h"
#include "port/save_files.h"
#include "port/save_transfer.h"
#include "port/settings.h"
#include "port/toggles.h" // (portConsoleAccurate)
#include "port/statesync.h"
#include "port/together.h"
#include "port/tr.h"
#include "port/ui_click.h"
#include "../settings_ui.h" // portui::button
extern "C" {
#include "port/dojo.h"
#include "port/gameplus.h"
#include "port/party.h"
#include "port/replay.h"
#include "port/luigi.h"
int seqCheckSeq(void); // (a change to another asked for, not done yet)
int seqGetSeq(void);  // seqdrv.c (0 the logos, 1 the title, 2 the field, 3 a map change, 4 a battle, 5 a game over)
void portSaveStateNotice(const char* text); // port/include/port/savestate.h
const char* portApRunSeed(void);            // port/archipelago/ttyd_ap.h
void portSettingsOpenAt(const char* tab);   // port/settings/settings_ui.cpp: the full page on "Tab/Page"
}
#include "../file_util.h"
#include "../launcher_shot.h"
#include "settings_new071.h" // (0.7.1's steps for a file's own settings)
#include "../../archipelago/ttyd_rando.h" // (Adventure setup: the randomizer's settings against this run's)
#include <SDL3/SDL.h>
#include <aurora/imgui.h>
#include <aurora/picture.h>
#include <imgui.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace {

constexpr size_t kSlot = PORT_CARD_SLOT_SIZE, kGciHeader = 0x40, kMeta = PORT_CARD_META_SIZE;

// the settings that belong to each save file: the Enhancements (gameplus_pc.c,
// gameplus2_pc.c; Play as Luigi stays the player's), difficulty and the
// challenge rules (challenge_pc.c, the Challenges tab's rules)
const char* const kPerFile[] = {
    "quick_swap", "bigger_bag", "partner_revive", "levelup_dpad", "heal_all_partners", "shared_partner_hp", "save_no_prompt",
    "difficulty", "difficulty_enemy_hp", "difficulty_enemy_attack", "ac_attack_assist", "ac_guard_assist",
    "remake_balance", "fast_battle_menus", "gameover_retry", "skip_scenes", "fast_travel", "new_game_plus",
    "pit_plus", "glitz_pit_kind", "battle_popups", "free_tattle", "new_game_plus_from", "badge_loadouts",
    "storage_anywhere", "walk_boost", "walk_boost_speed", "coin_multiplier", "exp_multiplier",
    "collectible_tracker", "fast_field_text", "sell_helper", "challenge_ohko", "challenge_guard",
    "challenge_commands", "challenge_no_battle_items", "remix_enemies", "remix_badge_draft", "remix_seed",
    "coin_cap", "full_bag_use", "levelup_heal_party", // (qol_pc.c)
    "stat_caps", // (gameplus_pc.c, 0.6.0)
    "remix2_fights", "remix2_traits", "remix2_bosses", // (remix2.cpp, 0.6.0)
    // (Adventure setup's step 2, 0.6.0: the hero, the world turned round, the cut content put back. Play as's key
    // is still playable_luigi: gameplus.cpp)
    "playable_luigi", "mirror_mode", "directors_cut",
    "luigi_partners", // (luigi_partners.cpp, 0.7.0: on the Adventure tab, so the file's)
};

// the remake's rules (remake_rules.inc, Settings > Remake rules), per file since 0.6.0: too many for a line each in
// the block's 2032 bytes, so one line holds them all, a digit each in the list's order (kRemakeLine, below)
const char* const kRemakeKeys[] = {
#define REMAKE_RULE(key, value) key,
#define REMAKE_RULE_DIGIT_ONLY(key) key,
#include "remake_rules.inc"
#undef REMAKE_RULE_DIGIT_ONLY
#undef REMAKE_RULE
};
// one of the list that is no file's (REMAKE_RULE_DIGIT_ONLY): its digit is written "-" and never read
bool digitOnly(const char* key) { return std::strcmp(key, kPlaceNames) == 0; }
constexpr int kRemakeCount = static_cast<int>(sizeof(kRemakeKeys) / sizeof(kRemakeKeys[0]));
constexpr int kRules070 = 63; // 0.6.0's and 0.7.0's list: its first ones

bool inPerFile(const char* key) {
  for (const char* k : kPerFile) {
    if (std::strcmp(k, key) == 0) {
      return true;
    }
  }
  return false;
}

// every setting kept per file: kPerFile's (a line each), then the remake's rules not among them (the packed line)
const std::vector<const char*>& allKeys() {
  static const std::vector<const char*> keys = [] {
    std::vector<const char*> v(std::begin(kPerFile), std::end(kPerFile));
    for (const char* k : kRemakeKeys) {
      if (!digitOnly(k) && !inPerFile(k) && std::find_if(v.begin(), v.end(), [&](const char* o) { return !std::strcmp(o, k); }) == v.end()) {
        v.push_back(k);
      }
    }
    return v;
  }();
  return keys;
}

// The packed line: "s.remake_rules_060=<hash>:<digits>", a digit for each of remake_rules.inc's first n keys (n the
// digits' count; "-" for one with no value to keep), hash naming those n keys (FNV-1a of their names), so a list
// that changed order or names is never read with the wrong keys: then the device's values stay. The list only grows
// at its end, so a file written by an older list still reads its own first n.
constexpr const char* kRemakeLine = "s.remake_rules_060";

uint32_t remakeHash(int n) {
  uint32_t h = 2166136261u;
  for (int i = 0; i < n && i < kRemakeCount; i++) {
    for (const char* p = kRemakeKeys[i]; *p != '\0'; p++) {
      h = (h ^ static_cast<unsigned char>(*p)) * 16777619u;
    }
    h = (h ^ '\n') * 16777619u;
  }
  return h;
}

// The mark of a block 0.7.1 saved, among its settings (a copy keeps it, or its absence): a block without it is an older
// release's, upgraded when it is loaded (upgradeFile). Settings.txt's own steps never reach the other files' blocks.
constexpr const char* kSaved071 = "saved_071";

// the per-file settings added since 0.5.0: a file saved before has none of their lines, and played on what they are
// by default
bool addedLater(const char* key) {
  return !std::strcmp(key, "coin_cap") || !std::strcmp(key, "full_bag_use") || !std::strcmp(key, "levelup_heal_party") ||
         !std::strcmp(key, "stat_caps") || // (0.6.0's: a file saved before has the original caps)
         !std::strncmp(key, "remix2_", 7) || // (0.6.0's Remix: a file saved before played without its parts)
         !std::strcmp(key, "shared_partner_hp") || // (0.6.0's)
         !std::strcmp(key, "luigi_partners");      // (0.7.0's)
}

int* sLibrary; // keep every save in the library
int* sPerFile; // settings per save file

const char* regionDir() {
  const char r = PORT_GAME_ID[3];
  return r == 'J' ? "JAP" : r == 'P' ? "EUR" : "USA";
}

std::string libraryDir() { return std::string(portSettingsUserPath()) + "/Save files/" + regionDir(); }
std::string entryDir(const std::string& id) { return libraryDir() + "/" + id; }

// The files 0.7.1 has saved (<library>/saved_071.txt: a file's id and its Remake rules' digits, a line each). A player
// who goes back to 0.7.0 and saves there loses the block's mark and the rules 0.7.0 hadn't: back here, the file is known
// by its id, so it isn't upgraded a second time over what the player chose here since the first.
std::string saved071Path() { return libraryDir() + "/saved_071.txt"; }

std::map<std::string, std::string>& saved071() {
  static std::map<std::string, std::string> files;
  static bool read = false;
  if (!read) {
    read = true;
    size_t size = 0;
    if (char* data = static_cast<char*>(SDL_LoadFile(saved071Path().c_str(), &size))) {
      std::string line;
      for (const char ch : std::string(data, size) + "\n") {
        if (ch != '\n') {
          line += ch == '\r' ? "" : std::string(1, ch);
          continue;
        }
        const size_t gap = line.find(' ');
        if (gap != std::string::npos && line[0] != '#') {
          files[line.substr(0, gap)] = line.substr(gap + 1);
        }
        line.clear();
      }
      SDL_free(data);
    }
  }
  return files;
}

void saved071Add(const std::string& id, const std::string& digits) {
  std::string& now = saved071()[id];
  if (now == digits) {
    return;
  }
  now = digits;
  std::string text = "# Paper Cut: save files 0.7.1 has saved, and their Remake rules\n";
  for (const auto& file : saved071()) {
    text += file.first + " " + file.second + "\n";
  }
  SDL_CreateDirectory(libraryDir().c_str());
  if (!portfile::writeAll(saved071Path(), text.data(), text.size())) {
    saved071().erase(id); // (written with its next save)
  }
}

std::string cardPath() {
  char name[64];
  portSaveFileName(PORT_GAME_ID[3], name, sizeof(name));
  return portSavesCardDir(PORT_GAME_ID[3]) + "/" + name;
}

using portfile::readAll;

using portfile::writeAll;

// --- the block's lines ---

std::string lineOf(const std::string& text, const std::string& key) {
  const std::string at = "\n" + key + "=";
  const size_t p = text.find(at);
  if (p == std::string::npos) {
    return {};
  }
  const size_t from = p + at.size(), end = text.find('\n', from);
  return text.substr(from, end == std::string::npos ? std::string::npos : end - from);
}

// how many of the Remake rules, from the first, a block's packed line holds (0: none, or another list's)
int remakeHeld(const std::string& block) {
  const std::string line = lineOf(block, kRemakeLine);
  const size_t colon = line.find(':');
  const int n = colon == std::string::npos ? 0 : static_cast<int>(line.size() - colon - 1);
  char want[16];
  std::snprintf(want, sizeof(want), "%08x", static_cast<unsigned>(remakeHash(n)));
  return n > kRemakeCount || line.compare(0, colon, want) != 0 ? 0 : n;
}

std::string remakeValue(const std::string& block, const char* key) {
  const std::string line = lineOf(block, kRemakeLine);
  const size_t colon = line.find(':');
  if (colon == std::string::npos) {
    return {};
  }
  const std::string digits = line.substr(colon + 1);
  const int n = static_cast<int>(digits.size());
  char want[16];
  std::snprintf(want, sizeof(want), "%08x", static_cast<unsigned>(remakeHash(n)));
  if (n > kRemakeCount || line.compare(0, colon, want) != 0) {
    return {}; // (another list's: its keys aren't known here)
  }
  for (int i = 0; i < n; i++) {
    if (std::strcmp(kRemakeKeys[i], key) == 0) {
      return digits[i] >= '0' && digits[i] <= '9' ? std::string(1, digits[i]) : std::string();
    }
  }
  return {};
}

// a per-file setting's value as a file's block has it ("" none): its own line, or the remake rules' packed line
std::string fileValue(const std::string& block, const char* key) {
  const std::string v = lineOf(block, std::string("s.") + key);
  return !v.empty() || inPerFile(key) ? v : remakeValue(block, key);
}

std::string newId() {
  SDL_Time now = 0;
  SDL_GetCurrentTime(&now);
  char id[32];
  std::snprintf(id, sizeof(id), "%012llx%04x", static_cast<unsigned long long>(now / 1000000) & 0xFFFFFFFFFFFFull,
                static_cast<unsigned>(SDL_rand_bits() & 0xFFFF));
  return id;
}

// (a save warp's play, until it is saved: what is changed in it is no other file's, though the save it was made of has
// the same id. The warp of a file changed that file's own settings at its next load)
std::string playedAs(const std::string& id) {
  return portFileCopyLoading() != 0 && id.size() <= 22 ? "c0" + id : id; // (a new id's first digits are its time: "01")
}

bool validId(const std::string& id) {
  return !id.empty() && id.size() <= 24 &&
         std::all_of(id.begin(), id.end(), [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
}

std::string sNotUpgraded; // the file loaded whose block is an older release's still (upgradeFile not run on it)
int sNotUpgradedRules = 0; // and how many Remake rules its line has: saved so again, still that release's to a later load
std::string sLoadedId; // the save file being played (loaded or saved in play; cleared at the title)

// Whose settings settings.txt holds: the file last loaded or first saved (<user>/settings_of.txt, its id; one for every
// region, as settings.txt is). Written before a load sets them: a program ended between the two has the settings of
// neither to go by, and Continue sets its file's again. "" from a version before 0.7.1: not known.
std::string settingsOfPath() { return std::string(portSettingsUserPath()) + "/settings_of.txt"; }

bool isFile(const std::string& path);
const char* const kSettingsOfAnother = "0"; // (no file's id: whose couldn't be written, the note from before is .old)
std::string& settingsOf() {
  static std::string sId;
  static bool sRead = false;
  if (!sRead && portSettingsUserPath() != nullptr && portSettingsUserPath()[0] != '\0') {
    sRead = true;
    const std::vector<uint8_t> bytes = readAll(settingsOfPath());
    const std::string id = lineOf("\n" + std::string(bytes.begin(), bytes.end()), "id");
    sId = validId(id) ? id : isFile(settingsOfPath() + ".old") ? kSettingsOfAnother : std::string();
  }
  return sId;
}

void settingsOfSet(const std::string& id) {
  if (!validId(id) || settingsOf() == id || portReplayActive()) {
    return; // (a save with no id yet: the settings stay the last file's, its changes are the next file's)
  }
  settingsOf() = id;
  const std::string text = "id=" + id + "\n";
  if (!writeAll(settingsOfPath(), text.data(), text.size())) {
    // (a full disk, or a file held: never the note of the file before left for these. Tried again with the next load
    // or save)
    if (isFile(settingsOfPath()) && SDL_RenamePath(settingsOfPath().c_str(), (settingsOfPath() + ".old").c_str())) {
      settingsOf() = kSettingsOfAnother;
    } else {
      settingsOf().clear();
    }
  } else if (isFile(settingsOfPath() + ".old")) {
    SDL_RemovePath((settingsOfPath() + ".old").c_str());
  }
}

// a game frame in play (the field, a map change, a battle, a game over): the file loaded is the one played
bool inPlay() {
  const int seq = seqGetSeq();
  return seq >= 2 && seq <= 5;
}

// the title (or the logos) with nothing else asked for. Continue loads its file with the title still up, till the next
// game frame: a picture drawn between the two, on a display faster than the game, isn't the title again
bool atTitle() {
  const int seq = seqGetSeq();
  return (seq == 0 || seq == 1) && !seqCheckSeq();
}

std::map<std::string, std::map<std::string, int>>& since(); // (a file's settings changed since its last save, below)
// (since()'s name for the changes made with no file played: below)
constexpr const char* kMenuId = "menu";
void sinceWrite();
bool sOwnersUnwritten = false; // (whose records each slot's are, below: not written, tried again)
bool ownersWrite();

// --- Adventure setup's record (port/include/port/adventure_setup.h) ---
// What a file was started with (the page's choices: adv_style, adv_hero, adv_twists, adv_diff), lines of the file's
// own block: the page hands them over at Begin (portAdventureRecord), the new file's first save writes them, every
// later save and a copy keep them. Never in settings.txt.
std::string sAdvPending[4]; // a slot's record waiting for its new file's first save

// a block's adv_ lines, each with its line end
std::string advLines(const std::string& block) {
  std::string lines;
  size_t at = block.find('\n');
  while (at != std::string::npos && at + 1 < block.size()) {
    const size_t end = block.find('\n', at + 1);
    const std::string line = block.substr(at + 1, end == std::string::npos ? std::string::npos : end - at - 1);
    if (line.rfind("adv_", 0) == 0) {
      lines += line + "\n";
    }
    at = end;
  }
  return lines;
}

// --- the file's run: the randomizer and the Archipelago seed it plays in (Adventure setup, step 2) ---
// Two lines of the block, "run.rando=<the built-in randomizer's permalink, or ->" and "run.ap=<the Archipelago seed
// file, or ->", stamped by a new file's first save with what this start applied and kept as they are by every later
// save and a copy: a file plays in one run all its life. Both apply only at a start, so loading a file whose run is
// not this start's writes <library>/next_run.txt and starts the game again (or, where it can't, asks for the app to
// be closed and opened again): the next start reads it before either applies, plays that run instead of the
// player's (randomizer.json and archipelago.json stay as they are) and loads the file by itself.
// A file with no run lines (saved before 0.6.0, in Dolphin, or online) follows the Randomizer switch as it did,
// until the one question is answered (decision 5): which file from before is the randomizer file. That file then
// plays the randomizer the switch had; the others play without it.
int sLoadedSlot = -1;           // the card file last loaded (0-3): its saves are never a new file's first
std::string sRunForId;          // this start was made for that file (next_run.txt): no second start for it
bool sRunMade = false;          // ... it was (the id "": a save from Dolphin or before 0.4.1, with none yet)
std::string sRunAp;             // ... and its Archipelago seed file ("" none), when sRunApSet
bool sRunApSet = false;

std::string nextRunPath() { return libraryDir() + "/next_run.txt"; }
std::string nextRunGci() { return libraryDir() + "/next_run.gci"; } // (made and read by the same start: runSource)
std::string legacyPath() { return libraryDir() + "/randomizer_files.txt"; }

// the run this start applied
std::string runRandoNow() {
  bool booted = false;
  const std::string link = portRandoPermalinkOf(portRandoRunText(&booted));
  return link.empty() ? std::string("-") : link;
}
std::string runApNow() {
  const char* seed = portApRunSeed();
  return seed != nullptr && seed[0] != '\0' ? std::string(seed) : std::string("-");
}

// a session's or a recording's run, not the player's: nothing stamped nor checked
bool runShared() {
  return portRandoShared() || portReplayActive() || portStateSyncLinked() || portDojoActive() ||
         portDailyRulesInPlace();
}

// the one question's state (randomizer_files.txt): asked (answered, or nothing to ask), and the file it named
struct Legacy {
  bool asked = false;
  std::string id, link;
};
Legacy legacyRead() {
  Legacy l;
  const std::vector<uint8_t> bytes = readAll(legacyPath());
  const std::string text = "\n" + std::string(bytes.begin(), bytes.end());
  l.asked = text.find("\nasked") != std::string::npos;
  const std::string file = lineOf(text, "file");
  const size_t space = file.find(' ');
  if (space != std::string::npos && validId(file.substr(0, space))) {
    l.id = file.substr(0, space);
    l.link = file.substr(space + 1);
  }
  return l;
}
void legacyWrite(const std::string& id, const std::string& link) {
  std::string text = "# Paper Cut: which save file from before 0.6.0 is the randomizer file (asked once)\nasked\n";
  if (validId(id) && !link.empty()) {
    text += "file=" + id + " " + link + "\n";
  }
  SDL_CreateDirectory(libraryDir().c_str());
  writeAll(legacyPath(), text.data(), text.size());
}

// the player's own randomizer (randomizer.json): its permalink, "-" when off or Paper Cut's open world
std::string deviceRando() {
  const PortRandoSettings* s = portRandoSettings(portSettingsUserPath());
  return s != nullptr && s->enabled && !s->openWorld && s->seed[0] != '\0' ? std::string(portRandoPermalink())
                                                                          : std::string("-");
}

// a save's run lines: the file's own (kept), a new file's first save (this start's), the file from before the one
// question named (its randomizer), or none
std::string runLinesFor(const std::string& old, bool newFile) {
  const std::string rando = lineOf(old, "run.rando"), ap = lineOf(old, "run.ap");
  if (!rando.empty() || !ap.empty()) {
    // (as they are: a file from before that the question named has no run.ap, and its seed file stays the switch's)
    return (rando.empty() ? std::string() : "run.rando=" + rando + "\n") + (ap.empty() ? std::string() : "run.ap=" + ap + "\n");
  }
  if (!*sPerFile || runShared()) {
    return {}; // (Settings per save file off: the run is the switch's, as before)
  }
  if (newFile) {
    const std::string seed = runApNow();
    return "run.rando=" + runRandoNow() + "\nrun.ap=" + (seed.size() <= 200 ? seed : std::string("-")) + "\n";
  }
  const Legacy l = legacyRead();
  if (l.asked && !l.id.empty() && l.id == lineOf(old, "id")) {
    return "run.rando=" + l.link + "\n"; // (its seed file, if any, as the switch has it: no run.ap line)
  }
  return {};
}

bool perFileValue(const char* key, int* value); // (below)

// piece (whole lines) onto a block when it fits whole: the block's end must never cut a line
void appendWhole(std::string& text, const std::string& piece, int cap) {
  if (text.size() + piece.size() < static_cast<size_t>(cap)) {
    text += piece;
  } else {
    std::printf("[s5] block full: %d bytes left, %d not kept\n", cap - static_cast<int>(text.size()),
                static_cast<int>(piece.size()));
  }
}

struct {
  std::string id;
  std::map<std::string, int> changed;
} sSaving; // the save being written: its file, and its changes since the last one, which its block has

// gPortCardExtraSaved: that save is on the card whole. Before, the changes were forgotten as it began: with the disk
// full, or the power gone before it was there, the file came back on its last save's settings
void extraSaved(int) {
  const auto own = since().find(sSaving.id);
  if (own != since().end()) {
    for (const auto& kv : sSaving.changed) {
      const auto now = own->second.find(kv.first);
      if (now != own->second.end() && now->second == kv.second) { // (not one changed again meanwhile)
        own->second.erase(now);
      }
    }
    if (own->second.empty()) {
      since().erase(own);
    }
    sinceWrite();
  }
  sSaving = {};
}

std::vector<std::string> cardIds(const std::vector<uint8_t>& gci); // (below)
// another of the card's files than file has id
bool onCardToo(const std::vector<std::string>& ids, const std::string& id, int file) {
  for (int k = 0; k < 4; k++) {
    if (k != file && ids[k] == id) {
      return true;
    }
  }
  return false;
}

// gPortCardExtraForSave: the block for a save (or a copy) into slot
void extraForSave(int slot, const char* oldText, int copy, char* out, int cap) {
  const std::string old = oldText != nullptr ? oldText : "";
  std::string id = lineOf(old, "id"), was;
  // (a save warp's first save, of a file that is on the card too: a file of its own from here on, as a copy is. The two
  // had one id, so one library entry, and one's save put over the other's in it was gone)
  const bool parted = !copy && validId(id) && inPlay() && slot == sLoadedSlot && sLoadedId == "c0" + id &&
                      onCardToo(cardIds(readAll(cardPath())), id, slot);
  if (copy || parted || !validId(id)) {
    id = newId();
    was = copy || parted ? "" : portFilePlayName();
  } else {
    was = lineOf(old, "was");
  }
  std::string text = PORT_CARD_EXTRA_MAGIC;
  text += "id=" + id + "\n";
  if (!was.empty()) {
    text += "was=" + was + "\n"; // (the file's name before it had an id: what was made of it then is known by it)
  }
  if (copy) {
    // the copy plays as the file it came from
    size_t at = old.find('\n');
    while (at != std::string::npos && at + 1 < old.size()) {
      const size_t end = old.find('\n', at + 1);
      const std::string line = old.substr(at + 1, end == std::string::npos ? std::string::npos : end - at - 1);
      if (line.rfind("s.", 0) == 0 || line.rfind("char=", 0) == 0 || line.rfind("adv_", 0) == 0 ||
          line.rfind("run.", 0) == 0 || line.rfind("coop.", 0) == 0 || line.rfind("relay.", 0) == 0 ||
          line.rfind("legend=", 0) == 0 || portHintLogBlockLine(line.c_str())) {
        // (and what it was started with: Adventure setup's record, the run it plays in, co-op players' own levels,
        // a relay's record, Merluvlee's hints told)
        text += line + "\n";
      }
      at = end;
    }
    // and its settings changed since its last save, as it is played now
    const auto from = since().find(lineOf(old, "id"));
    if (from != since().end()) {
      const std::map<std::string, int> changed = from->second;
      since()[id] = changed;
      sinceWrite();
    }
    portModNotesCopied(lineOf(old, "id").c_str(), id.c_str()); // (the mods it was played with: mod_notes.h)
  } else {
    // who was played (Play as)
    static const char* const kChar[] = {"mario", "luigi", "peach", "bowser"};
    const int pick = portPlayAs(); // (luigi_pc.c: none while Brothers mode is on)
    const int count = static_cast<int>(sizeof(kChar) / sizeof(kChar[0]));
    text += std::string("char=") + kChar[pick > 0 && pick < count ? pick : 0] + "\n";
    if (*sPerFile) {
      for (const char* key : kPerFile) {
        int own = 0;
        const int held = portStateSyncRuleOwn(key, &own);
        if (held == 2) {
          continue; // (a session's rule the player has no value of: never the host's into the player's save)
        }
        if (const int* v = portSettingsFind(key)) {
          text += std::string("s.") + key + "=" + std::to_string(held == 1 ? own : *v) + "\n";
        }
      }
      // the remake's rules, one digit each (kRemakeLine)
      std::string digits;
      for (const char* key : kRemakeKeys) {
        int own = 0, v = 0;
        const int held = portStateSyncRuleOwn(key, &own);
        const bool has = digitOnly(key) ? false : held == 1 ? (v = own, true) : held == 0 && perFileValue(key, &v);
        digits += has && v >= 0 && v <= 9 ? static_cast<char>('0' + v) : '-';
      }
      if (parted && lineOf(old, "id") == sNotUpgraded) {
        sNotUpgraded = id;
      }
      if (id == sNotUpgraded) {
        digits.resize(static_cast<size_t>(sNotUpgradedRules));
      }
      char hash[16];
      std::snprintf(hash, sizeof(hash), "%08x", static_cast<unsigned>(remakeHash(static_cast<int>(digits.size()))));
      if (!digits.empty()) {
        appendWhole(text, std::string(kRemakeLine) + "=" + hash + ":" + digits + "\n", cap);
      }
      if (id != sNotUpgraded) {
        appendWhole(text, std::string("s.") + kSaved071 + "=1\n", cap);
        saved071Add(id, digits);
      }
    }
    // the run it plays in: the randomizer and the Archipelago seed (a new file's first save stamps this start's)
    // (a new file: a slot with no block before, not the file loaded: a GameCube or Dolphin save has no block either)
    const bool newFile = !copy && !validId(lineOf(old, "id")) && slot != sLoadedSlot; // (saved at its name entry)
    {
      // the Legend difficulty's mark (port/include/port/legend_mode.h): played on it from the new game, or the story
      // finished so; whatever Settings per save file is (the file's card shows it)
      const int mark = portLegendModeMark(newFile ? 1 : 0, std::atoi(lineOf(old, "legend").c_str()));
      if (mark > 0) {
        appendWhole(text, "legend=" + std::to_string(mark) + "\n", cap);
      }
    }
    const std::string run = runLinesFor(old, newFile);
    if (!run.empty()) {
      appendWhole(text, run, cap);
      if (lineOf(old, "run.rando").empty() && lineOf(old, "run.ap").empty()) {
        std::printf("[s5] file %s: its run stamped (%s): rando %s, ap %s\n", id.c_str(),
                    newFile ? "a new file" : "the question's file", lineOf("\n" + run, "run.rando").c_str(),
                    lineOf("\n" + run, "run.ap").c_str());
      }
    }
    {
      // what the file was started with (Adventure setup): a new file's record with its first save, then kept as
      // it is. After the settings, and only whole: the block's end must never cut a per-file setting for it
      std::string adv;
      if (slot >= 0 && slot < 4 && !sAdvPending[slot].empty()) {
        adv = sAdvPending[slot];
        sAdvPending[slot].clear();
        std::printf("[s3] adventure: file %d's record written with its first save\n", slot + 1);
      } else {
        adv = advLines(old);
      }
      if (!adv.empty() && text.size() + adv.size() < static_cast<size_t>(cap)) {
        text += adv;
      }
    }
    {
      // co-op players' own levels and stats (port/coop_partners.h): last, whole lines (a build before them ignores them)
      char coop[256];
      if (portCoopPartnersSaveLines(coop, static_cast<int>(sizeof(coop))) > 0) {
        appendWhole(text, coop, cap);
      }
    }
    {
      // a relay's record (port/play_together.h): who played each part of each chapter; whole lines, last
      char relay[1024];
      if (portRelaySaveLines(old.c_str(), parted ? lineOf(old, "id").c_str() : id.c_str(), relay, static_cast<int>(sizeof(relay))) > 0) {
        appendWhole(text, relay, cap);
      }
      if (parted) {
        portRelayFileLoaded(slot, text.c_str()); // (the record goes on under the new id)
      }
    }
    {
      // Merluvlee's hints told on this file (port/hint_log.h): one whole line
      char hints[128];
      if (portHintLogSaveLines(id.c_str(), hints, static_cast<int>(sizeof(hints))) > 0) {
        appendWhole(text, hints, cap);
      }
    }
    std::printf("[savefiles] file %s saved %s\n", id.c_str(),
                *sPerFile ? "with its own settings" : "without settings (settings per file off)");
    portModNotesSaved(id.c_str()); // (the mods on now: mod_notes.h)
    portModSetsSaved(id.c_str());  // (the mod set in use: mod_sets.h)
    // (its block has its changes since its last save now, and a new file's first save the ones made with no file played;
    // but they stay noted till the card is written: extraSaved. One not upgraded yet keeps them: a later load upgrades
    // it, and they go over that)
    sSaving = {};
    if (*sPerFile && id != sNotUpgraded) {
      // (a save warp's own, never those of the file it was made of)
      const std::string whose = sLoadedId.rfind("c0", 0) == 0 && inPlay() ? sLoadedId : id;
      if (const auto menu = since().find(kMenuId); menu != since().end()) {
        const std::map<std::string, int> changed = menu->second;
        since().erase(kMenuId);
        for (const auto& kv : changed) {
          since()[whose][kv.first] = kv.second;
        }
        sinceWrite();
      }
      if (const auto own = since().find(whose); own != since().end()) {
        sSaving = {whose, own->second};
      }
    }
    if (inPlay() || newFile) {
      // (the game played is this file now: a new file's first save, at its name entry on the file select, or another
      // slot's. Without the first, a setting changed before its next save went to the next file loaded)
      sLoadedId = id;
      settingsOfSet(id);
    }
  }
  if (static_cast<int>(text.size()) >= cap) {
    text.resize(static_cast<size_t>(cap - 1));
  }
  std::printf("[s5] block for file %s: %d of %d bytes, %s\n", id.c_str(), static_cast<int>(text.size()), cap,
              text.find("\nrun.") != std::string::npos ? "with its run" : "no run (the switch's)");
  std::memcpy(out, text.c_str(), text.size() + 1);
}


// --- a file's settings changed since its last save ---
// Its block holds the settings as the file was last saved, and loading it sets them again. Before 0.6.0 a per-file
// setting changed while the file was played, with no save since (the game saves only at Save Blocks, and quitting
// after a change is common), came back as the file had it at the next load: "my settings change between starts".
// The changes made while a file is played are now kept by its id in <library>/settings_since_save.txt until its next
// save, and a load sets them over the block's.
std::map<std::string, std::map<std::string, int>> sSince; // file id -> key -> value
bool sSinceRead = false;
std::map<std::string, int> sSeen; // the per-file settings as last looked at (a load's, a settings write's)
bool sApplying = false;           // a load setting its file's own (not the player's change)

std::string sincePath() { return libraryDir() + "/settings_since_save.txt"; }

// the changes made with no file played (the launcher's Settings tab, the title screen, the file select): kept
// under this name instead of a file's id, set over the block of the next file loaded, then kept for that file
// until its next save. Before, a per-file setting changed in the launcher was set back by the first file loaded
// (its block's value won): "I change a setting on the launcher, then the game doesn't take it". (kMenuId, above)

// a per-file setting's value now: declared, or only read from settings.txt so far
bool perFileValue(const char* key, int* value) {
  if (const int* v = portSettingsFind(key)) {
    *value = *v;
    return true;
  }
  return portSettingsExtraRaw(key, value) != 0;
}

std::map<std::string, std::map<std::string, int>>& since() {
  // (read once the user folder is known: settings.txt loaded)
  if (!sSinceRead && portSettingsUserPath() != nullptr && portSettingsUserPath()[0] != '\0') {
    sSinceRead = true;
    size_t size = 0;
    if (char* data = static_cast<char*>(SDL_LoadFile(sincePath().c_str(), &size))) {
      const std::string text(data, size);
      SDL_free(data);
      size_t at = 0;
      while (at < text.size()) {
        size_t end = text.find('\n', at);
        end = end == std::string::npos ? text.size() : end;
        char id[32], key[64];
        int v = 0;
        const std::string line = text.substr(at, end - at);
        if (line[0] != '#' && std::sscanf(line.c_str(), "%31s %63s %d", id, key, &v) == 3 &&
            (validId(id) || std::strcmp(id, kMenuId) == 0)) {
          sSince[id][key] = v;
        }
        at = end + 1;
      }
    }
  }
  return sSince;
}

bool sSinceUnwritten = false; // the last write couldn't be made: tried again (watchTitle)
void sinceWrite() {
  std::string text = "# Paper Cut: settings per save file changed since that file's last save (file id, key, value)\n";
  bool any = false;
  for (const auto& file : since()) {
    for (const auto& kv : file.second) {
      text += file.first + " " + kv.first + " " + std::to_string(kv.second) + "\n";
      any = true;
    }
  }
  if (!any) {
    SDL_RemovePath(sincePath().c_str());
    sSinceUnwritten = SDL_GetPathInfo(sincePath().c_str(), nullptr);
    return;
  }
  SDL_CreateDirectory(libraryDir().c_str());
  sSinceUnwritten = !writeAll(sincePath(), text.data(), text.size());
}

void seeNow() {
  for (const char* key : allKeys()) {
    // (a session's rule: the player's own, never the host's, else leaving looked like the player changing it back)
    int v = 0, own = 0;
    const int held = portStateSyncRuleOwn(key, &own);
    if (held != 2 && perFileValue(key, &v)) {
      sSeen[key] = held == 1 ? own : v;
    }
  }
}

// the changes made with no file played, now the loaded file's (kept for it until its next save): true when any
bool menuChangesTaken() {
  const auto menu = since().find(kMenuId);
  if (menu == since().end()) {
    return false;
  }
  const std::map<std::string, int> changed = menu->second;
  since().erase(kMenuId);
  if (validId(sLoadedId)) {
    for (const auto& kv : changed) {
      since()[sLoadedId][kv.first] = kv.second;
    }
  }
  sinceWrite();
  return true;
}

// the randomizer's settings as a new file would be stamped with them: off, or on with its permalink
std::string advRandoNow() {
  const PortRandoSettings* s = portRandoSettings(portSettingsUserPath());
  return s != nullptr && s->enabled ? std::string("1") + portRandoPermalink() : std::string("0");
}
std::string sAdvRandoAtStart; // advRandoNow() as the game reached its title: what this run started with
bool sAdvRandoKnown = false;

// the title (or the logos): no file is being played
void watchTitle(int) {
  const int seq = seqGetSeq();
  static Uint64 sTried = 0; // (what a full disk or another program kept from being written)
  if ((sSinceUnwritten || sOwnersUnwritten) && SDL_GetTicks() - sTried >= 1000) {
    sTried = SDL_GetTicks();
    if (sSinceUnwritten) {
      sinceWrite();
    }
    if (sOwnersUnwritten) {
      ownersWrite();
    }
  }
  // (Continue loads its file with the title still the sequence till the next game frame: a picture drawn in between,
  // on a display faster than the game, isn't the title again)
  if (atTitle()) {
    sLoadedId.clear();
    // (nor is a slot the loaded file's: erased at the file select, a new game there is a new file, whose first save
    // stamps its run)
    sLoadedSlot = -1;
    for (std::string& pending : sAdvPending) {
      pending.clear(); // (Adventure setup: a new file that never had its first save)
    }
  }
  if (!sAdvRandoKnown && seq >= 1 && portSettingsUserPath() != nullptr && portSettingsUserPath()[0] != '\0') {
    sAdvRandoKnown = true; // (the game has started: the randomizer applied what it had then)
    sAdvRandoAtStart = advRandoNow();
  }
}

extern "C" int portConsoleAccurateCovers(const char* key); // console_accurate.cpp

// A file loaded (slot 0-3, its block): the run it plays in against this start's. When they differ, the next start
// is made for it (next_run.txt) and asked for now: a restart where this program can start itself again, else the
// player is asked to close and open the app again (the file then loads by itself).
void runCheck(int slot, const std::string& text) {
  if (!*sPerFile || runShared() || slot < 0 || slot > 3) {
    return;
  }
  const std::string id = lineOf(text, "id");
  std::string wantRando = lineOf(text, "run.rando"), wantAp = lineOf(text, "run.ap");
  const char* whose = "its own";
  if (wantRando.empty() && wantAp.empty()) {
    // a file from before 0.6.0 (or Dolphin's): the one question's answer, else the switch as before
    const Legacy l = legacyRead();
    if (!l.asked) {
      std::printf("[s5] file %d: from before, follows the Randomizer switch as before (not asked yet)\n", slot + 1);
      std::fflush(stdout);
      static bool sTold = false;
      if (!sTold && runRandoNow() != "-") {
        sTold = true;
        portSaveStateNotice(portTr("Which file is your randomizer file? Settings, Saves, Save files asks once."));
      }
      return;
    }
    wantRando = !l.id.empty() && l.id == id ? l.link : std::string("-");
    whose = !l.id.empty() && l.id == id ? "the question's" : "from before, none";
  }
  const std::string haveRando = runRandoNow(), haveAp = runApNow();
  const bool randoOk = wantRando.empty() || wantRando == haveRando, apOk = wantAp.empty() || wantAp == haveAp;
  if (randoOk && apOk) {
    std::printf("[s5] file %d: its run is this start's (randomizer %s, seed file %s)\n", slot + 1, haveRando.c_str(),
                haveAp.c_str());
    std::fflush(stdout);
    SDL_RemovePath(nextRunPath().c_str()); // (a start asked for another file before, never made: not this one's now)
    SDL_RemovePath(nextRunGci().c_str());  // (and the file it would have loaded: read by now)
    return;
  }
  if (sRunMade && id == sRunForId) {
    // this start was made for it and still differs (its seed can't be made, its seed file is gone): played as it is
    std::printf("[s5] file %d: its run (%s) could not be made at this start: played in this one (%s)\n", slot + 1,
                wantRando.c_str(), haveRando.c_str());
    std::fflush(stdout);
    portSaveStateNotice(portTr("This file's randomizer could not be started: it plays without it now."));
    return;
  }
  std::string next = "# Paper Cut: the next start is made for this save file (save_files.cpp), then this is deleted\n";
  next += "id=" + id + "\nslot=" + std::to_string(slot) + "\n";
  if (!wantRando.empty()) {
    next += "rando=" + wantRando + "\n";
  }
  if (!wantAp.empty()) {
    next += "ap=" + wantAp + "\n";
  }
  // The save this load came from, when it wasn't the card's own (Continue, a snapshot: newer than the card's; a save
  // warp), and the save the card has now. No copy of the card's: where the app can't restart itself the player plays
  // on, and a copy from now came back over it at the next start (runSource looks at that start what is newest)
  int own = 1;
  const char* load = portWarpLoading(&own);
  if (load != nullptr && nextRunGci() != load) {
    next += "load=" + std::string(load) + "\n" + (own ? "" : "warp=1\n");
  }
  char stamp[PORT_SAVE_STAMP_MAX];
  portSaveCardStamp(PORT_GAME_ID, slot, stamp);
  next += "card=" + std::string(stamp) + "\n";
  SDL_CreateDirectory(libraryDir().c_str());
  if (!writeAll(nextRunPath(), next.data(), next.size())) {
    std::printf("[s5] file %d: next_run.txt could not be written: played in this start's run\n", slot + 1);
    return;
  }
  std::printf("[s5] file %d plays in %s run (randomizer %s, seed file %s), this start's is %s, %s: %s\n", slot + 1,
              whose, wantRando.empty() ? "as the switch" : wantRando.c_str(), wantAp.empty() ? "as set" : wantAp.c_str(),
              haveRando.c_str(), haveAp.c_str(), portRestartSupported() ? "starting again" : "the app to be reopened");
  std::fflush(stdout);
  if (portRestartSupported()) {
    portSaveStateNotice(portTr("This file has its own randomizer: starting the game again for it."));
    portRestartRequest(PORT_RESTART_KEEP);
  } else {
    portSaveStateNotice(portTr("This file has its own randomizer: close the app and open it again to play it."));
  }
}

// gPortCardExtraPlaying: a file loaded with the settings kept as they are (quick resume's Continue, a warp): the
// file being played, for the changes made while it is
void extraApply(int slot, const char* textC); // (below)
void extraPlaying(int slot, const char* textC) {
  static bool sRunFileLoaded = false;
  portCoopPartnersLoadBlock(textC); // (co-op players' own levels: the slot's, level 1 when it has none)
  portRelayFileLoaded(slot, textC);  // (a relay's record: the file's)
  portHintLogFileLoaded(slot, textC); // (Merluvlee's hints: the file's)
  if (!sRunFileLoaded && !sRunForId.empty() && lineOf(textC != nullptr ? textC : "", "id") == sRunForId) {
    // the file this start was made for, loaded by its warp: its own settings set, as the file select's load does
    sRunFileLoaded = true;
    extraApply(slot, textC);
    return;
  }
  const std::string id = lineOf(textC != nullptr ? textC : "", "id");
  sLoadedId = playedAs(id);
  sLoadedSlot = slot;
  sNotUpgraded.clear(); // (the settings are settings.txt's, upgraded)
  portModNotesLoaded(id.c_str()); // (a mod it was played with missing or changed: said once)
  portModSetsLoaded(id.c_str());  // (made with another mod set: said once, mod_sets.h)
  settingsOfSet(sLoadedId);
  menuChangesTaken(); // (in effect already: the settings are kept as they are)
  seeNow();
  runCheck(slot, textC != nullptr ? textC : "");
}

// gPortCardExtraContinue: quick resume's Continue. The settings are its file's, as it was the last one played; but a file
// played since that made no quick resume save (closed in the opening, the program ended) left its own there
void extraContinue(int slot, const char* textC) {
  const std::string id = playedAs(lineOf(textC != nullptr ? textC : "", "id")), whose = settingsOf();
  if (*sPerFile && validId(id) && !whose.empty() && whose != id) {
    std::printf("[savefiles] Continue: the settings are file %s's, played since: file %s's own set again\n",
                whose.c_str(), id.c_str());
    extraApply(slot, textC);
    return;
  }
  extraPlaying(slot, textC);
}

// what a load set, for the tests (the 0.6.0 per-file settings as they are now)
void loadedSay(int slot) {
  int hero = 0, mirror = 0, cut = 0, rules = 0, have = 0;
  perFileValue("playable_luigi", &hero);
  perFileValue("mirror_mode", &mirror);
  perFileValue("directors_cut", &cut);
  for (const char* key : kRemakeKeys) {
    if (digitOnly(key)) {
      continue;
    }
    int v = 0;
    have += perFileValue(key, &v) ? 1 : 0;
    rules += v != 0 ? 1 : 0;
  }
  std::printf("[s5] file %d loaded: hero %d, mirror %d, director's cut %d, remake rules %d of %d on\n", slot + 1, hero,
              mirror, cut, rules, have);
  std::fflush(stdout);
}

// An older release's block just set: what 0.7.1's update changed in settings.txt, for this file's own settings, judged
// on them (the player's changes since its last save are set again after: extraApply). Once: its next save has the mark.
// True when any changed.
// wasHere: 0.7.1 has saved the file before (then an older release did); rulesKept: with its rules as they were here.
bool upgradeFile(const std::string& text, bool wasHere, bool rulesKept) {
  const int rules = remakeHeld(text);
  bool changed = false;
  if (rules == 0) {
    // (0.5.0 and 0.5.1, no packed line: Enhanced, in Story since 0.6.0)
    std::map<std::string, int> own;
    for (const char* key : kPerFile) {
      const std::string v = lineOf(text, std::string("s.") + key);
      if (!v.empty()) {
        own[key] = std::atoi(v.c_str());
      }
    }
    changed = portSetupFileEnhanced(own);
  } else if (rules < kRemakeCount && !rulesKept) {
    // (the rules it hadn't are at their defaults now: on where every other one is)
    changed = portRemakeRulesAddNew();
  }
  // 0.7.0's Classic+ (#136): its own block only, told by its list of rules and Luigi's partners. (A playtest's holds
  // what the player had after the step, or the old value back from another file: not told apart, so left)
  if (!wasHere && rules == kRules070 && !lineOf(text, "s.luigi_partners").empty() && portSetupFieldTextBack()) {
    changed = true;
  }
  return changed;
}

// gPortCardExtraApply: a file loaded; its own settings set again
void extraApply(int slot, const char* textC) {
  const std::string text = textC != nullptr ? textC : "";
  portCoopPartnersLoadBlock(text.c_str()); // (co-op players' own levels: the file's, level 1 when it has none)
  portRelayFileLoaded(slot, text.c_str());  // (a relay's record: the file's)
  portHintLogFileLoaded(slot, text.c_str()); // (Merluvlee's hints: the file's)
  const std::string id = lineOf(text, "id");
  sLoadedId = playedAs(id);
  sLoadedSlot = slot;
  sNotUpgraded.clear();
  portModNotesLoaded(id.c_str()); // (a mod it was played with missing or changed: said once)
  portModSetsLoaded(id.c_str());  // (made with another mod set: said once, mod_sets.h)
  settingsOfSet(sLoadedId);
  int own = 1;
  if (portWarpLoading(&own) != nullptr && !own && sLoadedId.rfind("c0", 0) == 0 && since().erase(sLoadedId) != 0) {
    sinceWrite(); // (a warp begins with its save's own settings: not what an earlier one of it was changed to)
  }
  if (!*sPerFile || text.find("\ns.") == std::string::npos) {
    menuChangesTaken(); // (in effect already)
    seeNow();
    loadedSay(slot);
    runCheck(slot, text);
    return; // a file saved before this (or elsewhere): the settings as they are
  }
  const auto menu = since().find(kMenuId);
  const std::map<std::string, int> changedInMenu = menu != since().end() ? menu->second : std::map<std::string, int>{};
  const auto found = since().find(sLoadedId);
  std::map<std::string, int> changedSince = found != since().end() ? found->second : std::map<std::string, int>{};
  for (const auto& kv : changedInMenu) {
    changedSince[kv.first] = kv.second; // (the launcher's or the title's, the newest: over the file's own)
  }
  bool changed = false, session = false;
  const int rulesHeld = remakeHeld(text);
  int rule = 0; // (the list's order)
  std::map<std::string, bool> laterRule; // the rules added since the file's list
  // (saved here before, then by an older release: the rules it hadn't as they were here, its own ones the same still)
  const auto back = lineOf(text, std::string("s.") + kSaved071).empty() ? saved071().find(id) : saved071().end();
  const bool wasHere = back != saved071().end();
  const std::string line = lineOf(text, kRemakeLine), digits = line.substr(std::min(line.size(), line.find(':') + 1));
  const bool sameRules = wasHere && rulesHeld > 0 && back->second.size() == static_cast<size_t>(kRemakeCount) &&
                         back->second.compare(0, digits.size(), digits) == 0;
  std::map<std::string, std::string> kept;
  for (const char* key : kRemakeKeys) {
    if (sameRules && rule >= rulesHeld && back->second[static_cast<size_t>(rule)] != '-') {
      kept[key] = std::string(1, back->second[static_cast<size_t>(rule)]);
    }
    laterRule[key] = rulesHeld > 0 && rule++ >= rulesHeld;
  }
  for (const char* key : allKeys()) {
    std::string v = fileValue(text, key);
    if (std::strcmp(key, "playable_luigi") == 0 && std::atoi(v.c_str()) >= PORT_PLAY_AS_COUNT) {
      v = "0"; // (a pick an older build saved that no build offers now: Mario)
    }
    int* now = portSettingsFind(key);
    const auto mine = changedSince.find(key);
    if (mine != changedSince.end()) {
      v = std::to_string(mine->second); // (changed while it was played, not saved since)
      std::printf("[savefiles] file %s: %s=%s, as changed since its last save\n", sLoadedId.c_str(), key, v.c_str());
    }
    if (v.empty() && kept.count(key) != 0) {
      v = kept[key];
    }
    const auto later = laterRule.find(key);
    if (v.empty() && (addedLater(key) || (later != laterRule.end() && later->second))) {
      // a file with per-file settings saved before these were added played on what they were then (their
      // defaults): not the last file's or a session's left in memory
      int def = 0;
      if (portSettingsExtraDefault(key, &def)) {
        v = std::to_string(def);
      }
    }
    if (v.empty() || now == nullptr || portConsoleAccurateCovers(key)) {
      continue; // (console-accurate mode's locked ones stay its originals: console_accurate.cpp)
    }
    if (portStateSyncRuleSetOwn(key, std::atoi(v.c_str()))) {
      changed = session = true; // (a session's rule: the file's value is the player's own after it, the host's now)
      continue;
    }
    if (std::to_string(*now) == v) {
      continue;
    }
    portSettingsSetKey(key, v.c_str());
    changed = true;
  }
  if (lineOf(text, std::string("s.") + kSaved071).empty()) {
    if (session || portStateSyncOn() || portConsoleAccurate() != 0) {
      sNotUpgradedRules = rulesHeld;
      sNotUpgraded = id; // (not its own settings in place: at a later load)
    } else if (upgradeFile(text, wasHere, sameRules)) {
      changed = true;
      for (const auto& kv : changedSince) {
        int* now = portSettingsFind(kv.first.c_str());
        if (now != nullptr && *now != kv.second) {
          portSettingsSetKey(kv.first.c_str(), std::to_string(kv.second).c_str()); // (the player's: over the steps')
        }
      }
      std::printf("[savefiles] file %s: an older release's, its settings upgraded\n", sLoadedId.c_str());
    }
  }
  if (!changedInMenu.empty()) {
    std::printf("[savefiles] file %s: %d setting(s) changed with no file played set over its own\n",
                sLoadedId.c_str(), static_cast<int>(changedInMenu.size()));
    menuChangesTaken();
  }
  if (changed) {
    sApplying = true;
    portSettingsSave();
    sApplying = false;
  }
  seeNow();
  loadedSay(slot);
  runCheck(slot, text);
}

// a settings write (settings_aurora.c's portSettingsSave): the per-file settings changed while a loaded file is
// played are kept for it until its next save. Not a load's own, not a session's rules (the host's, online), not
// a replay's or the daily's or the dojo's settings for their run, not console-accurate mode's originals.
// The per-file settings as settings.txt had them when the game last wrote it (<user>/settings_per_file_seen.txt,
// "key=value" lines): a start that finds settings.txt saying otherwise was changed outside the game, by
// RecompLauncher's settings page (recomplauncher.json: Difficulty), and under it that change is taken as one made in
// the launcher with no file played (kMenuId below), so the next file loaded plays with it rather than its block's.
std::string seenPath() { return std::string(portSettingsUserPath()) + "/settings_per_file_seen.txt"; }

// "key=value" lines of a file, the per-file settings' only
std::map<std::string, int> perFileLines(const std::string& path) {
  std::map<std::string, int> out;
  const std::vector<uint8_t> bytes = readAll(path);
  const std::string text(bytes.begin(), bytes.end());
  size_t at = 0;
  while (at < text.size()) {
    const size_t end = std::min(text.find('\n', at), text.size());
    std::string line = text.substr(at, end - at);
    if (!line.empty() && line.back() == '\r') {
      line.pop_back();
    }
    const size_t eq = line.find('=');
    if (!line.empty() && line[0] != '#' && eq != std::string::npos) {
      const std::string key = line.substr(0, eq);
      for (const char* k : allKeys()) {
        if (key == k) {
          out[key] = std::atoi(line.c_str() + eq + 1);
          break;
        }
      }
    }
    at = end + 1;
  }
  return out;
}

std::map<std::string, int> settingsFileLines() {
  return perFileLines(std::string(portSettingsUserPath()) + "/settings.txt");
}

void seenWrite(const std::map<std::string, int>& seen) {
  std::string text = "# Paper Cut: the per-file settings as settings.txt had them at the game's last write\n";
  for (const auto& kv : seen) {
    text += kv.first + "=" + std::to_string(kv.second) + "\n";
  }
  writeAll(seenPath(), text.data(), text.size(), portfile::kNoSync);
}

// at the load (settings.txt just read, nothing written yet): changes made outside the game since its last write,
// under RecompLauncher, kept for the next file loaded
void outsideChanges(const std::map<std::string, int>& file) {
  const char* launcher = SDL_getenv("RECOMPLAUNCHER");
  if (launcher == nullptr || std::strcmp(launcher, "1") != 0 || !*sPerFile || portReplayActive()) {
    return;
  }
  const std::map<std::string, int> written = perFileLines(seenPath());
  if (written.empty()) {
    return; // (no write seen yet: nothing to tell a change against)
  }
  bool any = false;
  for (const auto& kv : file) {
    const auto before = written.find(kv.first);
    if (before != written.end() && before->second == kv.second) {
      continue;
    }
    since()[kMenuId][kv.first] = kv.second;
    std::printf("[savefiles] settings.txt changed outside the game (RecompLauncher): %s=%d kept for the next file "
                "loaded\n",
                kv.first.c_str(), kv.second);
    any = true;
  }
  if (any) {
    std::fflush(stdout);
    sinceWrite();
  }
}

// settings.txt as the game has it now, against what it had at the game's last write
void fileSeen() {
  static bool sLooked = false;
  static std::map<std::string, int> sFile;
  const std::map<std::string, int> file = settingsFileLines();
  if (!sLooked) {
    sLooked = true;
    outsideChanges(file);
    sFile = perFileLines(seenPath());
  }
  if (file != sFile) {
    sFile = file;
    seenWrite(file);
  }
}

void settingsWritten() {
  std::map<std::string, int> was = sSeen;
  seeNow();
  fileSeen(); // (RecompLauncher's changes to settings.txt: outsideChanges)
  if (sApplying || !*sPerFile || portReplayActive() || portDojoActive() || portDailyRulesInPlace()) {
    return;
  }
  // no file played (the launcher, the title, the file select): kept for the next file loaded
  // (Continue's file, between its load and its first game frame, is the one played already: atTitle)
  const bool played = inPlay() || (seqGetSeq() <= 1 && !atTitle());
  const std::string id = !validId(sLoadedId) || !played ? std::string(kMenuId) : sLoadedId;
  bool any = false;
  for (const char* key : allKeys()) {
    const auto now = sSeen.find(key), before = was.find(key);
    int own = 0;
    if (now == sSeen.end() || before == was.end() || now->second == before->second ||
        portStateSyncRuleOwn(key, &own) != 0 || portConsoleAccurateCovers(key)) {
      continue;
    }
    since()[id][key] = now->second;
    if (id == kMenuId) {
      std::printf("[savefiles] no file played: %s=%d kept for the next file loaded\n", key, now->second);
    } else {
      std::printf("[savefiles] file %s: %s=%d kept for it until its next save\n", id.c_str(), key, now->second);
    }
    any = true;
  }
  if (any) {
    std::fflush(stdout);
    sinceWrite();
  }
}

// --- the library ---

bool sDirty = true; // the list to read again

// the thumbnail: the picture as shown when the game saved, made small on the
// capture's thread and written there
struct ThumbJob {
  std::string path;
};

void SDLCALL thumbRead(void* user, const unsigned char* rgba, unsigned int w, unsigned int h) {
  ThumbJob* job = static_cast<ThumbJob*>(user);
  if (rgba != nullptr && w > 0 && h > 0) {
    const int tw = 192, th = std::max(1, std::min(144, static_cast<int>(192ull * h / w)));
    SDL_Surface* s = SDL_CreateSurface(tw, th, SDL_PIXELFORMAT_RGB24);
    if (s != nullptr) {
      for (int y = 0; y < th; y++) {
        uint8_t* row = static_cast<uint8_t*>(s->pixels) + static_cast<size_t>(y) * s->pitch;
        for (int x = 0; x < tw; x++) {
          // a box filter over the source pixels under this one
          const unsigned x0 = x * w / tw, x1 = std::max(x0 + 1, (x + 1) * w / tw);
          const unsigned y0 = y * h / th, y1 = std::max(y0 + 1, (y + 1) * h / th);
          unsigned sum[3] = {0, 0, 0}, n = 0;
          for (unsigned sy = y0; sy < y1; sy += 2) {
            for (unsigned sx = x0; sx < x1; sx += 2) {
              const unsigned char* p = rgba + (static_cast<size_t>(sy) * w + sx) * 4;
              sum[0] += p[0];
              sum[1] += p[1];
              sum[2] += p[2];
              n++;
            }
          }
          for (int c = 0; c < 3; c++) {
            row[x * 3 + c] = static_cast<uint8_t>(sum[c] / std::max(n, 1u));
          }
        }
      }
      SDL_SaveBMP(s, job->path.c_str());
      SDL_DestroySurface(s);
      sDirty = true;
    }
  }
  delete job;
}

bool keepImage(const std::string& id, const uint8_t* image) {
  const std::string dir = entryDir(id);
  SDL_CreateDirectory(dir.c_str());
  if (!writeAll(dir + "/save.bin", image, kSlot)) {
    std::fprintf(stderr, "save files: can't write %s: %s\n", dir.c_str(), SDL_GetError());
    return false;
  }
  sDirty = true;
  return true;
}

std::vector<std::string>& owners(); // (whose records each slot's are: below)
bool ownerSet(int slot, const std::string& id, bool nobody = true);
int movingSlot();
std::string movingText();
bool movingDone();
void movingClean();
void unstage(int file);
void recordsAway(const std::string& out, int file);
std::string unnamedId(const uint8_t* image);
void copyKept(const std::string& from, const std::string& to);

// gPortCardSlotWritten: a save into the card's file slot, kept in the library
void slotWritten(int slot, const uint8_t* image) {
  if (!portReplayPlaying() && inPlay() && portFileOwn() && portFileSlot() == slot && slot >= 0 && slot < 4) {
    // the file in play saved: the slot's records are this save's, whatever its id was at its load (a new file's first
    // save gives it one)
    const char* block = portCardImageExtra(image);
    const std::string own = block != nullptr ? lineOf(block, "id") : std::string();
    if (validId(own) && movingSlot() != slot) { // (else another file's are there still)
      ownerSet(slot, own);
    }
  }
  if (!*sLibrary || portReplayPlaying()) {
    if (!*sLibrary) {
      std::printf("[savefiles] slot %d: not kept (Keep every save file is off)\n", slot);
    }
    return; // a playback writes nothing of its own
  }
  PortSaveInfo info;
  const char* extra = portCardImageExtra(image);
  const std::string id = extra != nullptr ? lineOf(extra, "id") : std::string();
  if (!validId(id) || !portSaveImageInfo(image, &info)) {
    return; // an erase, or a copy's empty slot
  }
  if (!keepImage(id, image)) {
    return;
  }
  std::printf("[savefiles] slot %d: file %s kept in the library\n", slot, id.c_str());
  ThumbJob* job = new ThumbJob{entryDir(id) + "/thumb.bmp"};
  if (!aurora_capture_picture(thumbRead, job)) {
    delete job; // a screenshot is being taken: the thumbnail from before stays
  }
}

struct Entry {
  std::string id, name;
  PortSaveInfo info;
  std::string character;
  SDL_Time modified = 0;
  int cardFile = -1; // in the card's File 1-4 (0-3) now
};

std::vector<Entry> sEntries;
std::string sStatus;

std::string infoName(const std::string& id) {
  const std::vector<uint8_t> bytes = readAll(entryDir(id) + "/info.txt");
  const std::string text = "\n" + std::string(bytes.begin(), bytes.end());
  std::string name = lineOf(text, "name");
  if (!name.empty() && name.back() == '\r') {
    name.pop_back();
  }
  return name;
}

// the card's four files' ids (empty where none or not a save)
std::vector<std::string> cardIds(const std::vector<uint8_t>& gci) {
  std::vector<std::string> ids(4);
  for (int i = 0; i < 4; i++) {
    const size_t at = kGciHeader + kMeta + i * kSlot;
    if (gci.size() >= at + kSlot) {
      if (const char* extra = portCardImageExtra(gci.data() + at)) {
        ids[i] = lineOf(extra, "id");
      }
    }
  }
  return ids;
}

void readList() {
  sDirty = false;
  sEntries.clear();
  const std::string dir = libraryDir();
  const std::vector<std::string> ids = cardIds(readAll(cardPath()));
  int count = 0;
  char** found = SDL_GlobDirectory(dir.c_str(), "*", 0, &count);
  for (int i = 0; found != nullptr && i < count; i++) {
    const std::string id = found[i];
    SDL_PathInfo pi;
    if (!validId(id) || !SDL_GetPathInfo((dir + "/" + id + "/save.bin").c_str(), &pi)) {
      continue;
    }
    const std::vector<uint8_t> image = readAll(dir + "/" + id + "/save.bin");
    Entry e;
    e.id = id;
    e.modified = pi.modify_time;
    if (image.size() != kSlot || !portSaveImageInfo(image.data(), &e.info)) {
      continue;
    }
    const char* extra = portCardImageExtra(image.data());
    e.character = extra != nullptr ? lineOf(extra, "char") : std::string();
    e.name = infoName(id);
    for (int k = 0; k < 4; k++) {
      if (ids[k] == id) {
        e.cardFile = k;
      }
    }
    sEntries.push_back(e);
  }
  SDL_free(found);
  std::sort(sEntries.begin(), sEntries.end(), [](const Entry& a, const Entry& b) { return a.modified > b.modified; });
}

// a card slot's save not in the library yet, kept there with a new id
// (written into the image's block), or newer than the library's copy of
// its id, kept over it; returns the id ("" for none). lost: true when it couldn't be kept there
std::string adopt(std::vector<uint8_t>& gci, int file, bool* lost = nullptr) {
  const size_t at = kGciHeader + kMeta + file * kSlot;
  PortSaveInfo info;
  if (gci.size() < at + kSlot || !portSaveImageInfo(gci.data() + at, &info)) {
    return {};
  }
  const char* extra = portCardImageExtra(gci.data() + at);
  std::string id = extra != nullptr ? lineOf(extra, "id") : std::string();
  std::string text = extra != nullptr ? std::string(extra) : std::string(PORT_CARD_EXTRA_MAGIC);
  SDL_PathInfo pi;
  if (validId(id) && onCardToo(cardIds(gci), id, file)) {
    // (two of the card's files with one id, a save warp's from before 0.7.1: the entry is one's, this may be the other)
    const std::vector<uint8_t> kept = readAll(entryDir(id) + "/save.bin");
    if (kept.size() == kSlot && std::memcmp(kept.data(), gci.data() + at, kSlot) != 0) {
      const size_t line = text.find("\nid=") + 1;
      text.erase(line, text.find('\n', line) - line + 1);
      id.clear();
    }
  }
  if (validId(id) && SDL_GetPathInfo((entryDir(id) + "/save.bin").c_str(), &pi)) {
    // there already; but the card's may be the newer (saved while Keep every save file was off, or its
    // keep failed): then the library takes it, so nothing put over the card brings back the older one
    const std::vector<uint8_t> kept = readAll(entryDir(id) + "/save.bin");
    PortSaveInfo old;
    const bool unreadable = kept.size() != kSlot || !portSaveImageInfo(kept.data(), &old);
    const bool newer = unreadable || (info.saveCount != old.saveCount ? info.saveCount > old.saveCount
                                                                      : info.saveTime > old.saveTime);
    if (newer && (kept.size() != kSlot || std::memcmp(kept.data(), gci.data() + at, kSlot) != 0)) {
      if (!keepImage(id, gci.data() + at)) {
        if (lost != nullptr) {
          *lost = true;
        }
        return id;
      }
      std::printf("[savefiles] file %d: the card's newer save kept over the library's (id %s)\n", file + 1,
                  id.c_str());
      std::fflush(stdout);
    }
    return id;
  }
  if (!validId(id)) {
    char stamp[PORT_SAVE_STAMP_MAX];
    portSaveStamp(gci.data() + at, stamp); // (its name until now: port/play_mark.h)
    id = newId();
    if (!owners()[file].empty()) {
      copyKept(unnamedId(gci.data() + at), id); // (put aside while a save warp was played in its place, and still is)
    }
    text = PORT_CARD_EXTRA_MAGIC + ("id=" + id + "\nwas=" + stamp + "\n") +
           text.substr(sizeof(PORT_CARD_EXTRA_MAGIC) - 1);
  }
  std::vector<uint8_t> image(gci.begin() + long(at), gci.begin() + long(at + kSlot));
  std::memset(image.data() + PORT_CARD_EXTRA_AT, 0, PORT_CARD_EXTRA_SIZE);
  std::memcpy(image.data() + PORT_CARD_EXTRA_AT, text.c_str(), std::min(text.size(), size_t(PORT_CARD_EXTRA_SIZE - 1)));
  // the card's copy carries the id too (main and backup), so its next save updates this entry
  std::memcpy(gci.data() + at, image.data(), kSlot);
  if (gci.size() >= at + 4 * kSlot + kSlot) {
    std::memcpy(gci.data() + at + 4 * kSlot, image.data(), kSlot);
  }
  if (keepImage(id, image.data())) {
    return id;
  }
  if (lost != nullptr) {
    *lost = true;
  }
  return {};
}

// the card's saves the library hasn't got, added
int adoptAll() {
  std::vector<uint8_t> gci = readAll(cardPath());
  const std::vector<std::string> before = cardIds(gci);
  int added = 0;
  for (int k = 0; k < 4; k++) {
    SDL_PathInfo pi;
    const bool had = validId(before[k]) && SDL_GetPathInfo((entryDir(before[k]) + "/save.bin").c_str(), &pi);
    if (!had && !adopt(gci, k).empty()) {
      added++;
    }
  }
  return added;
}

// The library's file id put into the card's file (0-3): what waits for the
// card when the game runs (written once it isn't writing, then a restart)
struct Placing {
  std::string id;
  int file = 0;
} sPlacing;

// The records kept beside the card by its file's number (achievements, stats, area maps and
// their copy as of the card's save, stickers, Paper Mario dishes cooked, the Enhancements' loadouts and tracks heard, a chapter replay's kept state): they
// leave the card with the save that goes to the library, in its entry's slot/ folder, and come
// back with it, so a file put in place never takes over (or resets) the records of the one it
// replaces. In the user folder, then their names in the entry.
struct SlotRecord {
  std::string path, kept;
  bool folder = false; // (its files, no folders in it)
};
std::vector<SlotRecord> slotRecords(int file) {
  const std::string user = portSettingsUserPath(), game = PORT_GAME_ID, n = std::to_string(file + 1);
  const char r = PORT_GAME_ID[3];
  const std::string v = r == 'J' ? "jp" : r == 'P' ? "eu" : "us";
  return {
      {user + "/Achievements/" + game + "/file" + n + ".txt", "achievements.txt"},       // achievements_pc.c
      {user + "/Stats/" + game + "/file" + n + ".txt", "stats.txt"},                     // stats_pc.c
      {user + "/AreaMaps/" + game + "/file" + n + ".txt", "area_maps.txt"},              // area_maps_pc.c
      {user + "/AreaMaps/" + game + "/file" + n + ".saved.txt", "area_maps.saved.txt"},  // (as of the card's save)
      {user + "/Stickers/" + game + "/file" + n + ".txt", "stickers.txt"},               // sticker_pc.c
      {user + "/Recipes/" + game + "/file" + n + ".txt", "recipes.txt"},                 // pm64_food_pc.c
      {user + "/gameplus_" + v + "_file" + n + ".txt", "gameplus.txt"},                  // gameplus2_pc.c
      {user + "/journal_" + v + "_file" + n + ".txt", "journal.txt"},                    // journal_quests_aurora.c
      {user + "/chapter_replay_" + std::to_string(file) + ".bin", "chapter_replay.bin"}, // chapters_aurora.c
      {user + "/Album/" + game + "/file" + n + ".txt", "album.txt"},                     // album_aurora.c
      {user + "/Seals/" + game + "/file" + n + ".txt", "seals.txt"},                     // seals_aurora.c
      {user + "/TattleCounts/" + game + "/file" + n + ".txt", "tattle_counts.txt"},      // tlog_counts_pc.c
      {user + "/ShopLedger/" + game + "/file" + n + ".txt", "shop_ledger.txt"},          // shop_ledger_pc.c
      {user + "/Recap/" + game + "/file" + n + ".txt", "recap.txt"},                     // story_recap_aurora.c
      {user + "/Scrapbook/" + game + "/file" + n, "scrapbook", true},                    // scrapbook_aurora.c
      // (the one the card's save needs, while a newer one is in its place)
      {user + "/chapter_replay_" + std::to_string(file) + ".other.bin", "chapter_replay.other.bin"},
  };
}

bool isFile(const std::string& path) {
  SDL_PathInfo pi;
  return SDL_GetPathInfo(path.c_str(), &pi) && pi.type == SDL_PATHTYPE_FILE;
}

// A record set aside (recordsAway): "<record>.<whose>.out" beside itself, then ".out2"... False for any other name
bool asideName(const std::string& name, std::string* record = nullptr, std::string* whose = nullptr) {
  const size_t end = name.rfind(".out"), dot = end == std::string::npos || end == 0 ? end : name.rfind('.', end - 1);
  if (end == std::string::npos || dot == std::string::npos || dot == 0 ||
      name.find_first_not_of("0123456789", end + 4) != std::string::npos) {
    return false;
  }
  const std::string id = name.substr(dot + 1, end - dot - 1);
  if (id != "none" && !validId(id)) {
    return false;
  }
  if (record != nullptr) {
    *record = name.substr(0, dot);
    *whose = id == "none" ? std::string() : id;
  }
  return true;
}

// the names of the files in a folder (none when it isn't there), but what is set aside there
std::vector<std::string> filesIn(const std::string& dir) {
  std::vector<std::string> names;
  int count = 0;
  char** found = SDL_GlobDirectory(dir.c_str(), "*", 0, &count);
  for (int i = 0; found != nullptr && i < count; i++) {
    if (!asideName(found[i]) && isFile(dir + "/" + found[i])) {
      names.push_back(found[i]);
    }
  }
  SDL_free(found);
  return names;
}

bool isEmpty(const std::string& path) {
  SDL_PathInfo pi;
  return SDL_GetPathInfo(path.c_str(), &pi) && pi.size == 0;
}

// a file copied whole and on the disk, or not at all (one that can't be read is no empty one)
bool copyRecord(const std::string& from, const std::string& to) {
  const std::vector<uint8_t> bytes = readAll(from);
  SDL_PathInfo pi;
  if (!SDL_GetPathInfo(from.c_str(), &pi) || pi.size != bytes.size()) {
    return false;
  }
  return writeAll(to, bytes.data(), bytes.size());
}

void makeDirs(const std::string& dir) {
  SDL_CreateDirectory(dir.c_str()); // (its parents too)
}

// every file of from into to, over the ones there; false when one couldn't be
bool copyFolder(const std::string& from, const std::string& to) {
  bool ok = true;
  makeDirs(to);
  for (const std::string& name : filesIn(from)) {
    ok = copyRecord(from + "/" + name, to + "/" + name) && ok;
  }
  return ok;
}

void emptyFolder(const std::string& dir) {
  for (const std::string& name : filesIn(dir)) {
    SDL_RemovePath((dir + "/" + name).c_str());
  }
}

// --- whose records a slot's files are (port/include/port/file_in_play.h) ---

// The records are named by the slot, the save in it by its id: which id each slot's records belong to, so a card
// swapped or put back outside the game, an erased file or a copy never takes another file's over.
std::string ownersPath() { return libraryDir() + "/record_owners.txt"; }

// (a slot can be known to have nobody's: its save's are in their entry, after an erase or a Copy cut short. Not the same
// as never looked at, a file from before 0.7.1: there they are the save's on the card)
bool* nobodys() {
  static bool none[4];
  return none;
}

std::vector<std::string>& owners() {
  static std::vector<std::string> ids;
  if (ids.empty()) {
    ids.resize(4);
    const std::vector<uint8_t> bytes = readAll(ownersPath());
    const std::string text = "\n" + std::string(bytes.begin(), bytes.end()), none = lineOf(text, "nobody");
    for (int k = 0; k < 4; k++) {
      const std::string id = lineOf(text, ("file" + std::to_string(k + 1)).c_str());
      ids[k] = validId(id) ? id : std::string();
      nobodys()[k] = ids[k].empty() && none.find(static_cast<char>('1' + k)) != std::string::npos;
    }
  }
  return ids;
}

std::string ownersText(int slot, const std::string& id, bool nobody) {
  std::string text, none;
  for (int k = 0; k < 4; k++) {
    text += "file" + std::to_string(k + 1) + "=" + (k == slot ? id : owners()[k]) + "\n";
    none += (k == slot ? nobody : nobodys()[k]) ? std::string(1, static_cast<char>('1' + k)) : std::string();
  }
  return text + (none.empty() ? none : "nobody=" + none + "\n");
}

bool ownersWrite() {
  const std::string text = ownersText(-1, {}, false);
  makeDirs(libraryDir());
  if (!writeAll(ownersPath(), text.data(), text.size())) {
    // (a full disk: a move's own text of it, written before)
    const std::vector<uint8_t> ready = readAll(ownersPath() + ".in");
    sOwnersUnwritten = std::string(ready.begin(), ready.end()) != text ||
                       !SDL_RenamePath((ownersPath() + ".in").c_str(), ownersPath().c_str());
  } else {
    sOwnersUnwritten = false;
  }
  return !sOwnersUnwritten;
}

// false when it couldn't be written (tried again: watchTitle)
bool ownerSet(int slot, const std::string& id, bool nobody) {
  nobody = nobody && id.empty();
  if (slot < 0 || slot > 3 || (owners()[slot] == id && nobodys()[slot] == nobody && !sOwnersUnwritten)) {
    return true;
  }
  owners()[slot] = id;
  nobodys()[slot] = nobody;
  return ownersWrite();
}

// What this version writes into an entry's records is never left newer than the note (ownersAfterOlder goes by that).
// Said on the disk first: a program ended before the note's turn had it taken for an older release's.
std::string keepingPath() { return libraryDir() + "/keeping.txt"; }
void ownersAfterOlder();
void keepingBegin() {
  ownersAfterOlder(); // (what one left is looked at first: the note is newer after this)
  makeDirs(libraryDir());
  writeAll(keepingPath(), "1\n", 2);
}
void keepingEnd() {
  if (ownersWrite()) {
    SDL_RemovePath(keepingPath().c_str());
  }
}
struct Keeping {
  Keeping() { keepingBegin(); }
  ~Keeping() { keepingEnd(); }
  Keeping(const Keeping&) = delete;
  Keeping& operator=(const Keeping&) = delete;
};

bool recordsThere(int slot) {
  for (const SlotRecord& r : slotRecords(slot)) {
    if (r.folder ? !filesIn(r.path).empty() : isFile(r.path)) {
      return true;
    }
  }
  return false;
}

bool recordsKept(const std::string& id) {
  for (const SlotRecord& r : slotRecords(0)) {
    const std::string kept = entryDir(id) + "/slot/" + r.kept;
    if (r.folder ? !filesIn(kept).empty() : isFile(kept)) {
      return true;
    }
  }
  return false;
}

// the file a record is read from: itself, or its backup when it is gone or was emptied ("" neither)
std::string recordAt(const std::string& path) {
  const std::string backup = path + ".prev";
  return isFile(path) && !(isEmpty(path) && isFile(backup)) ? path : isFile(backup) ? backup : std::string();
}

// slot's records also in id's entry, where they are too (nothing in the entry goes: only written over)
bool keepRecords(int slot, const std::string& id) {
  const Keeping keeping;
  bool ok = true;
  for (const SlotRecord& r : slotRecords(slot)) {
    const std::string kept = entryDir(id) + "/slot/" + r.kept;
    makeDirs(entryDir(id) + "/slot");
    if (r.folder) {
      ok = (filesIn(r.path).empty() || copyFolder(r.path, kept)) && ok;
    } else if (const std::string now = recordAt(r.path); !now.empty()) {
      ok = copyRecord(now, kept) && ok;
    }
  }
  return ok;
}

// the player's name the slot's records are under ("" when none says)
std::string recordsName(int slot) {
  for (const SlotRecord& r : slotRecords(slot)) {
    if (r.kept == "stats.txt" || r.kept == "stickers.txt" || r.kept == "achievements.txt") {
      const std::vector<uint8_t> bytes = readAll(r.path);
      std::string name = lineOf("\n" + std::string(bytes.begin(), bytes.end()), "name");
      while (!name.empty() && name.back() == '\r') {
        name.pop_back();
      }
      if (!name.empty()) {
        return name;
      }
    }
  }
  return std::string();
}

// the slot's records are under another player's name than name ("" not known: no telling)
bool recordsOfAnother(int slot, const std::string& name) {
  const std::string theirs = recordsName(slot);
  const bool plain = std::all_of(theirs.begin(), theirs.end(), [](char c) { return c >= ' ' && c <= '~'; });
  return plain && !theirs.empty() && !name.empty() && theirs != name; // (another alphabet: the game's own encoding)
}

// What a save with no id (from a GameCube or Dolphin, not saved here yet) is known by while a save warp is played in its
// place: made from the save itself, so its records put aside are found again as long as the card's is that save (a new
// id's first digits are its time: "01")
std::string unnamedId(const uint8_t* image) {
  uint64_t h = 14695981039346656037ull;
  for (size_t i = 0; i < kSlot; i++) {
    h = (h ^ image[i]) * 1099511628211ull;
  }
  char id[32];
  std::snprintf(id, sizeof(id), "f0%016llx", static_cast<unsigned long long>(h));
  return id;
}

// the same of the card's file in slot ("": none there, or it has an id)
std::string unnamedIn(int slot) {
  std::vector<uint8_t> image(kSlot);
  if (portSaveCardImage(slot, image.data()) != 1) {
    return {};
  }
  const char* extra = portCardImageExtra(image.data());
  return extra != nullptr && validId(lineOf(extra, "id")) ? std::string() : unnamedId(image.data());
}

// the records in from's entry copied into to's
void copyKept(const std::string& from, const std::string& to) {
  if (!recordsKept(from)) {
    return;
  }
  const Keeping keeping;
  const std::string out = entryDir(from) + "/slot/", in = entryDir(to) + "/slot/";
  makeDirs(in);
  for (const SlotRecord& r : slotRecords(0)) {
    if (r.folder) {
      if (!filesIn(out + r.kept).empty()) {
        copyFolder(out + r.kept, in + r.kept);
      }
    } else if (const std::string now = recordAt(out + r.kept); !now.empty()) {
      copyRecord(now, in + r.kept);
    }
  }
}

bool swapSlotRecords(const std::string& out, const std::string& in, int file);
bool recordsMoveOn();
bool asidesMoveOn(int slot = -1);

// The id a slot's records go under as its save leaves: out, the id of the save on the card there now, or the owner's
// when they are another file's. The two differ when the save got its id after the last load (an older version's
// autosave gave it another each time): the records are that save's then. name: its player's ("" not known).
std::string recordsLeaveAs(int slot, const std::string& out, const std::string& name) {
  const std::string was = owners()[slot];
  if (was.empty() && nobodys()[slot] && !out.empty() && recordsKept(out)) {
    return std::string(); // (that save's are in its entry already: whatever is here isn't its)
  }
  if (was.empty() || out.empty() || was == out) {
    return was.empty() ? out : was;
  }
  if (recordsKept(out)) {
    return was; // (that save's are in its entry already, since a save warp was played in its place)
  }
  if (recordsOfAnother(slot, name)) {
    return was;
  }
  if (!recordsKept(was)) {
    keepRecords(slot, was); // (and under the id before, in case they were its own)
  }
  return out;
}

// (the save loaded from slot gets its own records there; recordsLoad below)
int recordsLoadIn(int slot) {
  recordsMoveOn();
  if (movingSlot() == slot && lineOf(movingText(), "in").empty() && lineOf(movingText(), "step") < "3") {
    // (a new game's, about to write its own there: the leaving file's go now, one held aside for later)
    recordsAway(lineOf(movingText(), "out"), slot);
    if (movingDone()) {
      ownerSet(slot, "");
      unstage(slot);
      movingClean();
      asidesMoveOn();
    }
  }
  if (movingSlot() == slot) {
    return 0; // (another file's are here still: a full disk, or a file held by another program)
  }
  char idC[32];
  portCardSlotId(slot, idC, static_cast<int>(sizeof(idC)));
  std::string id = validId(idC) ? idC : "", was = owners()[slot];
  const bool story = portFileStory() != 0;
  int own = 1;
  const bool warped = portWarpLoading(&own) != nullptr && !own, copy = portFileCopy() != 0; // (or its Continue)
  if (copy && was.empty()) {
    // (not known yet, a release before 0.7.1's: the records are the card's file's)
    was = cardIds(readAll(cardPath()))[slot];
    was = validId(was) ? was : unnamedIn(slot);
  }
  if (id.empty() && portFileCopy() == PORT_FILE_BORROWS) {
    // (a save from a GameCube or Dolphin in a real file's place: known apart from it from now, not from its first save)
    id = newId();
    sLoadedId = "c0" + id; // (playedAs)
    settingsOfSet(sLoadedId);
    portCardSlotExtraSet(slot, (std::string(PORT_CARD_EXTRA_MAGIC) + "id=" + id + "\n").c_str());
  }
  if (!id.empty() && id == was) {
    ownerSet(slot, id);
    return 1;
  }
  std::vector<uint8_t> image(kSlot);
  PortSaveInfo real;
  if (copy && !owners()[slot].empty() && portSaveCardImage(slot, image.data()) == 1 && portSaveImageInfo(image.data(), &real)) {
    // (the card's file's, whose id an older release may have changed since: put aside under the one it has now, or it
    // comes back to a slot with the warp's and nothing kept for it)
    const char* block = portCardImageExtra(image.data());
    was = recordsLeaveAs(slot, block != nullptr ? lineOf(block, "id") : std::string(), real.name);
  }
  char name[20];
  portFilePlayer(name, static_cast<int>(sizeof(name)));
  const std::string theirs = recordsName(slot);
  const bool same = !copy && (theirs.empty() || theirs == name);
  if (id.empty()) {
    // a new game not saved yet, or a save from a GameCube or Dolphin: another file's records are kept under their id
    const std::string aside = !was.empty() && !copy && story ? unnamedIn(slot) : std::string();
    if (!aside.empty() && recordsKept(aside)) {
      // (its own, put aside while a save warp was played in its place)
      if (!swapSlotRecords(was, aside, slot)) {
        return 0;
      }
    } else if (!was.empty() && (!story || !same)) {
      if (!swapSlotRecords(was, "", slot)) {
        return 0;
      }
    } else if (!was.empty()) {
      keepRecords(slot, was); // (the same player's: they stay for this save too, and as they are now for that one)
    }
    ownerSet(slot, "");
    return 0; // (its first save here gives it an id: slotWritten)
  }
  // the same save in another slot too (a card from elsewhere, a save warp): it starts with what that one has
  int twin = -1;
  for (int k = 0; k < 4; k++) {
    twin = k != slot && owners()[k] == id ? k : twin;
  }
  if (warped && twin >= 0) {
    portFileRecordsFlush();
    keepRecords(twin, id);
  }
  if (recordsKept(id)) {
    if (was.empty() && !nobodys()[slot] && recordsThere(slot) && same) {
      ownerSet(slot, id); // (the first look at a slot with records of the file's name: the newest there are)
      return 0;
    }
    if (!swapSlotRecords(was, id, slot)) {
      return 0;
    }
    ownerSet(slot, id);
    return 1; // (its own, from its entry: a file saved before its story began is no new game either)
  } else if (!was.empty() && !same) {
    if (twin >= 0) {
      keepRecords(twin, id);
    }
    if (!swapSlotRecords(was, id, slot)) {
      return 0;
    }
  } else if (!was.empty()) {
    // another id, the same name and nothing kept for it: the same file whose id an older version's autosave changed,
    // most likely. Its records stay, and a copy of them under the id before in case it isn't
    keepRecords(slot, was);
  }
  if (!was.empty()) {
    std::printf("[savefiles] file %d's records: were file %s's, now %s's\n", slot + 1, was.c_str(), id.c_str());
    std::fflush(stdout);
  }
  ownerSet(slot, id);
  return 0;
}

// gPortSlotRecordsLoad: the save loaded from slot (its block's id) gets its own records there, one of them still set
// aside too (a disk that is still full)
int recordsLoad(int slot) {
  const int known = recordsLoadIn(slot);
  return movingSlot() != slot && asidesMoveOn(slot) ? 1 : known;
}

// the records of save has, in the card's file slot under name, copied into id's entry: the slot's, or from its own
// entry when the slot has another's (a new game over it that a full disk kept off the card: put right as the file is
// next loaded). A slot never looked at, after an update, has its save's own: older ones may be in the entry
bool keepRecordsOf(int slot, const std::string& has, const std::string& name, const std::string& id) {
  const bool moving = movingSlot() == slot;
  const bool unknown = owners()[slot].empty() && !nobodys()[slot] && recordsThere(slot) && !recordsOfAnother(slot, name);
  if (!moving && (has.empty() || owners()[slot] == has || unknown || !recordsKept(has))) {
    return keepRecords(slot, id);
  }
  const Keeping keeping;
  const std::string text = movingText();
  // (a slot whose move isn't finished has some of each: moving.txt below)
  const auto source = [&](const std::string& here, const std::string& coming, const std::string& kept, bool begun) {
    if (moving && !has.empty() && has == lineOf(text, "in")) {
      return isFile(coming) ? coming : isFile(kept) ? kept : begun ? here : std::string();
    }
    return moving && !has.empty() && has == lineOf(text, "out") && isFile(here) ? here : kept;
  };
  bool ok = true;
  for (const SlotRecord& r : slotRecords(slot)) {
    const std::string kept = entryDir(has) + "/slot/" + r.kept, to = entryDir(id) + "/slot/" + r.kept;
    const std::string coming = r.path + ".in";
    const bool begun = isFile(r.path + ".gone");
    std::vector<std::string> parts = {""};
    if (r.folder) {
      parts.clear();
      for (const std::string& dir : {r.path, coming, kept}) {
        for (const std::string& file : filesIn(dir)) {
          if (std::find(parts.begin(), parts.end(), "/" + file) == parts.end()) {
            parts.push_back("/" + file);
          }
        }
      }
    }
    for (const std::string& part : parts) {
      const std::string here = r.folder ? r.path + part : recordAt(r.path);
      const std::string from = source(here, coming + part, kept + part, begun);
      if (!from.empty() && isFile(from)) {
        makeDirs(r.folder ? to : entryDir(id) + "/slot");
        ok = copyRecord(from, to + part) && ok;
      }
    }
  }
  return ok;
}

// the player's name of the card's save in that file ("" none)
std::string cardName(const std::vector<uint8_t>& gci, int file) {
  const size_t at = kGciHeader + kMeta + static_cast<size_t>(file) * kSlot;
  PortSaveInfo info;
  return gci.size() >= at + kSlot && portSaveImageInfo(gci.data() + at, &info) ? std::string(info.name) : std::string();
}

// gPortSlotRecordsCopy: the file select's Copy, Erase and an adopted save (port/include/port/file_in_play.h)
void recordsCopy(int from, int to) {
  if (to < 0 || to > 3) {
    return;
  }
  char idC[32];
  portCardSlotId(to, idC, static_cast<int>(sizeof(idC)));
  const std::string id = validId(idC) ? idC : "";
  recordsMoveOn(); // (whose the slot's are, known first)
  if (from < 0) {
    if (movingSlot() != to) {
      swapSlotRecords(recordsLeaveAs(to, id, ""), "", to);
    }
    return;
  }
  if (from > 3 || id.empty()) {
    return;
  }
  // into the copy's own entry first, then from there as any file's come: noted as they move (moving.txt). Copied straight
  // into the slot, a program ended halfway left some there that no one's id was on, and the save still on the card
  // took them for its own
  portFileRecordsFlush();
  portCardSlotId(from, idC, static_cast<int>(sizeof(idC)));
  keepRecordsOf(from, validId(idC) ? idC : "", cardName(readAll(cardPath()), from), id);
  if (movingSlot() != to) { // (else once the ones there have gone, as the copy is loaded: a file held by another program)
    swapSlotRecords("", id, to);
  }
}

// --- a slot's records swapped: a file's put in its entry, another's taken out of its own ---

// The move under way (<library>/moving.txt: the slot, whose records leave and whose come, the step). The leaving file's
// records are copied into its entry, the coming one's beside the slot's (<record>.in), then renamed into place. A step
// that can't be done (a file another program holds) leaves moving.txt there: gone on with at the next load or start
// (recordsMoveOn), as after a program ended in the middle. A full disk doesn't stop it: the steps' texts are
// written before anything moves (moving.txt.1, .2, .4), and what can't be copied is renamed.
//   step 1: the leaving file's records into its entry
//   step 2: they are there; the coming ones beside the slot's
//   step 3: both ready, and the card not written yet (a save put in from Save files): goes on when the card has it
//   step 4: ready: the renames into place
// (0: an earlier build's 3, with nothing ready)
std::string movingPath() { return libraryDir() + "/moving.txt"; }

std::string sMove; // the move under way as moving.txt has it, or should (it couldn't be written); "" none

std::string movingText() {
  if (sMove.empty()) {
    const std::vector<uint8_t> bytes = readAll(movingPath());
    if (!bytes.empty()) {
      sMove = "\n" + std::string(bytes.begin(), bytes.end());
    }
  }
  return sMove;
}

// the slot whose records are on the way (-1 none): what is there now isn't the file's in it
int movingSlot() {
  const std::string file = lineOf(movingText(), "file");
  return file.size() == 1 && file[0] >= '1' && file[0] <= '4' ? file[0] - '1' : -1;
}

std::string movingLines(const std::string& out, const std::string& in, int file, int step) {
  return "file=" + std::to_string(file + 1) + "\nout=" + out + "\nin=" + in + "\nstep=" + std::to_string(step) + "\n";
}

bool movingWrite(const std::string& out, const std::string& in, int file, int step) {
  const std::string text = movingLines(out, in, file, step);
  makeDirs(libraryDir());
  if (!writeAll(movingPath(), text.data(), text.size())) {
    std::fprintf(stderr, "save files: can't write %s: %s\n", movingPath().c_str(), SDL_GetError());
    if (step == 1) {
      sMove = "\n" + text; // (known for this run at least: the slot's records are still the other file's)
    }
    return false;
  }
  sMove = "\n" + text;
  return true;
}

// (a file another program holds for a moment, an antivirus say, on Windows: a few tries)
bool renamed(const std::string& from, const std::string& to) {
  for (int k = 0; k < 5; k++) {
    if (SDL_RenamePath(from.c_str(), to.c_str())) {
      return true;
    }
    SDL_Delay(20);
  }
  std::fprintf(stderr, "save files: can't put %s in place: %s\n", to.c_str(), SDL_GetError());
  return false;
}
bool removed(const std::string& path) {
  for (int k = 0; k < 5; k++) {
    SDL_RemovePath(path.c_str());
    if (!isFile(path)) {
      return true;
    }
    SDL_Delay(20);
  }
  std::fprintf(stderr, "save files: can't remove %s: %s\n", path.c_str(), SDL_GetError());
  return false;
}

// (what is beside the slot stays when it can't be removed: the move is then gone through again, with nothing to do)
bool movingDone() {
  if (!removed(movingPath())) {
    return false;
  }
  sMove.clear();
  return true;
}

// the steps' texts, written while there is nothing to go back on yet
bool movingPrepare(const std::string& out, const std::string& in, int file) {
  makeDirs(libraryDir());
  for (const int step : {1, 2, 4}) {
    const std::string text = movingLines(out, in, file, step);
    if (!writeAll(movingPath() + "." + std::to_string(step), text.data(), text.size())) {
      return false;
    }
  }
  const std::string owned = ownersText(file, in, in.empty());
  return writeAll(ownersPath() + ".in", owned.data(), owned.size());
}
bool movingAdvance(const std::string& out, const std::string& in, int file, int step) {
  const std::string ready = movingPath() + "." + std::to_string(step), text = movingLines(out, in, file, step);
  const std::vector<uint8_t> bytes = readAll(ready);
  if (std::string(bytes.begin(), bytes.end()) != text || !renamed(ready, movingPath())) {
    return movingWrite(out, in, file, step);
  }
  sMove = "\n" + text;
  return true;
}
void movingClean() {
  for (const char* next : {".1", ".2", ".4"}) {
    SDL_RemovePath((movingPath() + next).c_str());
  }
  SDL_RemovePath((ownersPath() + ".in").c_str());
}

// from's place taken by a copy, or with the disk full by from itself
bool copiedOrMoved(const std::string& from, const std::string& to) {
  return copyRecord(from, to) || renamed(from, to);
}

// file's records copied into out's entry ("": beside, as none could be kept); false when one couldn't be. full: moved
// there when there is no room for a copy. again: a move gone on with, so one not in the slot may be in the entry already
bool recordsOut(const std::string& out, int file, bool full, bool again) {
  // (the slot's are out's for certain: what isn't there now is gone from its entry too. Else, say after a Copy cut
  // short, the entry may have the only ones)
  const bool own = !again && !out.empty() && owners()[file] == out;
  const auto put = full ? copiedOrMoved : copyRecord;
  for (const SlotRecord& r : slotRecords(file)) {
    const std::string dir = entryDir(out) + "/slot", kept = out.empty() ? r.path + ".bak" : dir + "/" + r.kept;
    if (r.folder) {
      for (const std::string& name : filesIn(r.path)) {
        makeDirs(kept);
        if (!put(r.path + "/" + name, kept + "/" + name)) {
          std::fprintf(stderr, "save files: can't keep %s: %s\n", r.path.c_str(), SDL_GetError());
          return false;
        }
      }
      continue;
    }
    // (a record's backup, "<record>.prev" (achievements_pc.c): read in its place when the record itself is gone,
    // so it goes with the save leaving too, and never stays to be read back into the save put there)
    const std::string backup = r.path + ".prev";
    const bool here = isFile(r.path);
    if (here || isFile(backup)) {
      if (!out.empty()) {
        makeDirs(dir);
      }
      // (an emptied record: its backup is the one kept)
      if (!put(here && (!isEmpty(r.path) || !isFile(backup)) ? r.path : backup, kept)) {
        std::fprintf(stderr, "save files: can't keep %s: %s\n", r.path.c_str(), SDL_GetError());
        return false;
      }
    } else if (own) {
      SDL_RemovePath(kept.c_str()); // none now: none kept from before either
    }
  }
  return true;
}

std::string comingPath(const SlotRecord& r) { return r.path + ".in"; }
std::string gonePath(const SlotRecord& r) { return r.path + ".gone"; }

void unstage(int file) {
  for (const SlotRecord& r : slotRecords(file)) {
    if (r.folder) {
      emptyFolder(comingPath(r));
    }
    SDL_RemovePath(comingPath(r).c_str());
    SDL_RemovePath(gonePath(r).c_str());
  }
}

// in's records beside file's ("": none, a file with no records yet starts its own); false when one couldn't be. full: as
// recordsOut's
bool recordsStage(const std::string& in, int file, bool full) {
  if (in.empty()) {
    return true;
  }
  const auto put = full ? copiedOrMoved : copyRecord;
  for (const SlotRecord& r : slotRecords(file)) {
    const std::string from = entryDir(in) + "/slot/" + r.kept, coming = comingPath(r);
    bool ok = true;
    if (r.folder) {
      for (const std::string& name : filesIn(from)) {
        makeDirs(coming);
        ok = (isFile(coming + "/" + name) || put(from + "/" + name, coming + "/" + name)) && ok;
      }
    } else if (isFile(from) && !isFile(coming)) {
      makeDirs(r.path.substr(0, r.path.find_last_of('/')));
      ok = put(from, coming);
    }
    if (!ok) {
      std::fprintf(stderr, "save files: can't bring %s: %s\n", from.c_str(), SDL_GetError());
      return false;
    }
  }
  return true;
}

// the coming records in the slot's places. Each can be done again: one with no .in left is in place already when the
// entry has it (a copy came) or there is a .gone (it was the entry's own, or the slot's only went)
bool recordsCommit(const std::string& in, int file) {
  bool ok = true;
  for (const SlotRecord& r : slotRecords(file)) {
    const std::string from = in.empty() ? std::string() : entryDir(in) + "/slot/" + r.kept, coming = comingPath(r);
    const std::string gone = gonePath(r);
    const auto kept = [&](const std::string& path) { return !in.empty() && isFile(path); };
    if (r.folder) {
      const std::vector<std::string> names = filesIn(coming);
      bool moved = false, went = true;
      for (const std::string& name : names) {
        moved = moved || !kept(from + "/" + name);
      }
      if (!isFile(gone)) {
        for (const std::string& name : filesIn(r.path)) {
          if (!kept(from + "/" + name) && std::find(names.begin(), names.end(), name) == names.end()) {
            went = removed(r.path + "/" + name) && went;
          }
        }
        ok = ok && went;
        if (!went || (moved && !writeAll(gone, "", 0))) {
          ok = false;
          continue;
        }
      }
      if (!names.empty()) {
        makeDirs(r.path);
      }
      for (const std::string& name : names) {
        ok = renamed(coming + "/" + name, r.path + "/" + name) && ok;
      }
      SDL_RemovePath(coming.c_str());
      continue;
    }
    const bool comes = isFile(coming);
    if (!comes && (kept(from) || isFile(gone))) {
      continue; // (done)
    }
    // (the backup of the one leaving first: the save put there writes its own with its next change)
    if (!removed(r.path + ".prev")) {
      ok = false;
    } else if (!comes || !kept(from)) {
      if (!isFile(gone) && (isFile(r.path) || comes)) {
        if (!(isFile(r.path) ? renamed(r.path, gone) : writeAll(gone, "", 0))) {
          ok = false;
          continue;
        }
      }
      ok = (!comes || renamed(coming, r.path)) && ok;
    } else {
      ok = renamed(coming, r.path) && ok;
    }
  }
  return ok;
}

// the last of a move that is ready; false: moving.txt stays, for later
bool recordsFinish(const std::string& in, int file) {
  if (!recordsCommit(in, file) || !ownerSet(file, in) || !movingDone()) {
    std::printf("[savefiles] file %d's records: not all in place yet, gone on with later\n", file + 1);
    std::fflush(stdout);
    return false;
  }
  unstage(file);
  movingClean();
  return true;
}

// (from step 2 on)
bool recordsCome(const std::string& out, const std::string& in, int file) {
  const std::string was = owners()[file];
  const bool nobody = nobodys()[file];
  if (!recordsStage(in, file, true)) {
    return false;
  }
  if (!ownerSet(file, in) || !movingAdvance(out, in, file, 4)) {
    ownerSet(file, was, nobody);
    return false;
  }
  return recordsFinish(in, file);
}

// Records that leave a slot without a copy (no room for one, or their place in the entry is held by another program) are
// set aside first, each beside itself under its file's id: "<record>.<id>.out". That takes no room and no folder, and
// needs no note of whose they are. Once the slot is known not to be theirs they go into the entry; until then
// (a program ended halfway, or a disk too full to write even that) they are the slot's still, and go back there.
struct Aside {
  std::string path, id, name; // (name: the file's in a record that is a folder)
  int file;
  size_t record;
};
std::vector<Aside> asides() {
  std::vector<Aside> found;
  std::map<std::string, std::vector<std::string>> looked; // (each folder once; never into the ones in it)
  for (int file = 0; file < 4; file++) {
    const std::vector<SlotRecord> records = slotRecords(file);
    for (size_t i = 0; i < records.size(); i++) {
      const SlotRecord& r = records[i];
      const size_t bar = r.path.find_last_of('/');
      const std::string dir = r.folder ? r.path : r.path.substr(0, bar);
      if (!looked.count(dir)) {
        std::vector<std::string>& names = looked[dir];
        SDL_EnumerateDirectory(
            dir.c_str(),
            [](void* out, const char*, const char* name) {
              if (asideName(name)) {
                static_cast<std::vector<std::string>*>(out)->push_back(name);
              }
              return SDL_ENUM_CONTINUE;
            },
            &names);
        std::sort(names.begin(), names.end(), [](const std::string& a, const std::string& b) {
          return a.size() != b.size() ? a.size() < b.size() : a < b;
        });
      }
      for (const std::string& name : looked[dir]) {
        std::string record, id;
        asideName(name, &record, &id);
        if (r.folder || record == r.path.substr(bar + 1)) {
          found.push_back({dir + "/" + name, id, r.folder ? "/" + record : std::string(), file, i});
        }
      }
    }
  }
  return found;
}

// slot: a file loaded there just now (-1 none). True when one of its own came back to it
bool asidesMoveOn(int slot) {
  const std::vector<Aside> all = asides();
  if (all.empty()) {
    return false;
  }
  if (sOwnersUnwritten) {
    ownersWrite();
  }
  bool came = false;
  for (const Aside& a : all) {
    int home = -1; // (the slot that is its file's)
    for (int k = 0; k < 4; k++) {
      home = !a.id.empty() && owners()[k] == a.id && (home < 0 || k == a.file) ? k : home;
    }
    if (home >= 0 && (!sOwnersUnwritten || home == a.file || home == slot)) {
      const std::string to = slotRecords(home)[a.record].path + a.name;
      if (!isFile(to) || isEmpty(to)) {
        makeDirs(to.substr(0, to.find_last_of('/')));
        came = (SDL_RenamePath(a.path.c_str(), to.c_str()) && home == slot) || came;
      }
    } else if (home < 0 && !sOwnersUnwritten) {
      const SlotRecord r = slotRecords(a.file)[a.record];
      const std::string to = (a.id.empty() ? r.path + ".bak" : entryDir(a.id) + "/slot/" + r.kept) + a.name;
      makeDirs(to.substr(0, to.find_last_of('/')));
      SDL_RenamePath(a.path.c_str(), to.c_str());
    }
  }
  return came;
}

bool setAside(const std::string& path, const std::string& id) {
  const std::string first = path + "." + (id.empty() ? "none" : id) + ".out";
  std::string aside = first;
  for (int k = 2; isFile(aside); k++) {
    aside = first + std::to_string(k);
  }
  return renamed(path, aside);
}

// file's records set aside as out's ("": nobody's, kept beside); one that can't be stays. Then the slot's owner is to be
// written, and asidesMoveOn
void recordsAway(const std::string& out, int file) {
  for (const SlotRecord& r : slotRecords(file)) {
    const std::string backup = r.path + ".prev";
    if (r.folder) {
      for (const std::string& name : filesIn(r.path)) {
        setAside(r.path + "/" + name, out);
      }
    } else if (isFile(r.path) && !(isEmpty(r.path) && isFile(backup))) {
      if (setAside(r.path, out)) {
        removed(backup);
      }
    } else if (isFile(backup) && setAside(backup, out)) {
      removed(r.path);
    }
  }
}

bool recordsMove(const std::string& out, const std::string& in, int file, bool again) {
  if (!again) {
    unstage(file);
    if (!movingPrepare(out, in, file) && in.empty()) {
      // no room for even that: the leaving file's go all the same, by renames alone
      recordsAway(out, file);
      ownerSet(file, "");
      movingClean();
      asidesMoveOn();
      return true;
    }
  }
  return movingAdvance(out, in, file, 1) && recordsOut(out, file, true, again) && movingAdvance(out, in, file, 2) && recordsCome(out, in, file);
}

// file's records: out's (the save leaving; "" when none could be kept) into its entry, in's
// (the save put there) from its entry. False: file's stay as they were (for now)
bool swapSlotRecords(const std::string& out, const std::string& in, int file) {
  if (out == in && !out.empty()) {
    return true;
  }
  if (!recordsMoveOn()) { // (never a new move's moving.txt over an unfinished one's)
    return false;
  }
  portFileRecordsFlush(); // (what the game holds in memory of them, into the files that move)
  return recordsMove(out, in, file, false);
}

// Releases up to 0.7.0 move a slot's records themselves (the first kMovedByOlder kinds) and know nothing of
// record_owners.txt. After going back to one and updating again, a slot's records can be the save's on the card there,
// though the note still has the file that was there before: moved by it, they would go over that one's own, and the
// save would get back its old ones. That release wrote the records of the file it took out into an entry after the
// note was last written, which this version never leaves behind (but cut off as it kept some: keepingPath).
constexpr size_t kMovedByOlder = 9;
void ownersAfterOlder() {
  static bool sLooked = false; // (once a run: another release has its own)
  if (sLooked) {
    return;
  }
  sLooked = true;
  SDL_PathInfo note, pi;
  if (!movingText().empty() || !SDL_GetPathInfo(ownersPath().c_str(), &note)) {
    return;
  }
  // (what it wrote in that moment is its own; what came later may still be an older release's)
  const bool cut = SDL_GetPathInfo(keepingPath().c_str(), &pi);
  const SDL_Time ours = cut ? std::max(note.modify_time, pi.modify_time + SDL_Time(SDL_SECONDS_TO_NS(120))) : note.modify_time;
  const std::vector<uint8_t> gci = readAll(cardPath());
  const std::vector<std::string> card = cardIds(gci);
  for (int k = 0; k < 4; k++) {
    const std::string was = owners()[k], id = card[k];
    if (was.empty() || !validId(id) || was == id || !recordsThere(k) || recordsOfAnother(k, cardName(gci, k))) {
      continue;
    }
    const std::vector<SlotRecord> records = slotRecords(k);
    const auto after = [&](const std::string& path) {
      return SDL_GetPathInfo(path.c_str(), &pi) && pi.type == SDL_PATHTYPE_FILE && pi.modify_time > ours;
    };
    const auto takenOut = [&](const std::string& entry) {
      for (size_t i = 0; i < kMovedByOlder; i++) {
        if (after(entryDir(entry) + "/slot/" + records[i].kept)) {
          return true;
        }
      }
      return false;
    };
    // (that release's autosave gave a file another id: the entry is then the newest one it wrote)
    std::string left = takenOut(was) ? was : std::string();
    if (left.empty() && recordsKept(id)) {
      SDL_Time newest = 0;
      int count = 0;
      char** found = SDL_GlobDirectory(libraryDir().c_str(), "*", 0, &count);
      for (int i = 0; found != nullptr && i < count; i++) {
        if (validId(found[i]) && found[i] != id && takenOut(found[i]) && pi.modify_time > newest) {
          newest = pi.modify_time;
          left = found[i];
        }
      }
      SDL_free(found);
    }
    if (left.empty()) {
      continue;
    }
    std::printf("[savefiles] file %d's records: moved by an older release: %s's now, were %s's\n", k + 1, id.c_str(),
                was.c_str());
    std::fflush(stdout);
    // the kinds it left in the slot are the file's it took out; the save there gets its own back
    for (size_t i = kMovedByOlder; i < records.size(); i++) {
      const SlotRecord& r = records[i];
      const std::string to = entryDir(left) + "/slot/" + r.kept, own = entryDir(id) + "/slot/" + r.kept;
      if (r.folder) {
        const std::vector<std::string> done = filesIn(to);
        const bool there = std::any_of(done.begin(), done.end(), [&](const std::string& f) { return after(to + "/" + f); });
        if (!filesIn(r.path).empty() && (there || copyFolder(r.path, to)) && !filesIn(own).empty()) {
          emptyFolder(r.path);
          copyFolder(own, r.path);
        }
      } else if (isFile(r.path) && (after(to) || copyRecord(r.path, to)) && isFile(own)) {
        SDL_RemovePath((r.path + ".prev").c_str());
        copyRecord(own, r.path);
      }
    }
    ownerSet(k, id);
  }
  const std::vector<uint8_t> text = readAll(ownersPath());
  if (cut && !sOwnersUnwritten && !text.empty() && writeAll(ownersPath(), text.data(), text.size())) {
    SDL_RemovePath(keepingPath().c_str());
  }
}

// at a start, before anything reads a record, and before another move: one that isn't finished. False: it still isn't
bool recordsMoveOn() {
  ownersAfterOlder();
  asidesMoveOn();
  const std::string text = movingText();
  if (text.empty()) {
    return true;
  }
  const std::string out = lineOf(text, "out"), in = lineOf(text, "in"), step = lineOf(text, "step");
  const int file = movingSlot();
  if (file < 0 || step.size() != 1 || step[0] < '0' || step[0] > '4' || (!out.empty() && !validId(out)) ||
      (!in.empty() && !validId(in))) {
    return movingDone();
  }
  if (step == "0" || step == "3") {
    const std::vector<uint8_t> card = readAll(cardPath());
    if (card.empty() && isFile(cardPath())) {
      return false; // (another program has it)
    }
    if (cardIds(card)[file] != in) {
      if (!movingDone()) { // (the card was never written: nothing moved)
        return false;
      }
      unstage(file);
      return true;
    }
  }
  std::printf("[savefiles] file %d's records: a move not finished (step %s): gone on with\n", file + 1, step.c_str());
  std::fflush(stdout);
  return step == "3" || step == "4" ? recordsFinish(in, file)
         : step == "2"              ? recordsCome(out, in, file)
                                    : recordsMove(out, in, file, true);
}

// a save put into the card's file with its records: made ready before the card is written (not ready: the card is left
// as it is), done after it (or not)
struct RecordsPut {
  std::string in;
  int file;
  bool move, ready;
  RecordsPut(const std::string& out, const std::string& coming, int slot)
      : in(coming), file(slot), move(out != coming || out.empty()), ready(true) {
    if (move) {
      portFileRecordsFlush(); // (what the game holds in memory of them, into the files that move)
      unstage(file);
      keepingBegin();
      // (never moved out of an entry before the card is written: refused instead)
      ready = recordsOut(out, file, false, false) && recordsStage(in, file, false) && movingWrite(out, in, file, 3);
      if (!ready) {
        const std::string why = SDL_GetError();
        undone();
        SDL_SetError("%s", why.c_str());
      }
    }
  }
  void done() const {
    if (move) {
      recordsFinish(in, file);
      keepingEnd();
    } else {
      ownerSet(file, in);
    }
  }
  void undone() const {
    if (move) {
      movingDone();
      unstage(file);
      keepingEnd();
    }
  }
};

// Continue of the file about to be replaced: dropped before the card is written (a program ended between the two
// brought the replaced file back over the new one), and put back when the card then couldn't be
struct ContinueDropped {
  std::string gci, txt;
  std::vector<uint8_t> gciBytes, txtBytes;
  explicit ContinueDropped(int file) {
    char path[1200];
    portResumePath(path, sizeof(path), PORT_GAME_ID, 0);
    gci = path;
    portResumePath(path, sizeof(path), PORT_GAME_ID, 1);
    txt = path;
    gciBytes = readAll(gci);
    txtBytes = readAll(txt);
    portResumeForget(PORT_GAME_ID, file);
  }
  void back() const {
    if (!txtBytes.empty() && !gciBytes.empty() && !isFile(gci) && !isFile(txt)) {
      writeAll(txt, txtBytes.data(), txtBytes.size()); // (whose it is first)
      writeAll(gci, gciBytes.data(), gciBytes.size());
    }
  }
};

bool removeEntry(const std::string& id);

bool place(const std::string& id, int file) {
  if (!recordsMoveOn()) { // (from the launcher this comes before the game's start, which does it else)
    sStatus = portTrf("Could not write the memory card: %s", SDL_GetError());
    return false;
  }
  std::vector<uint8_t> gci = readAll(cardPath());
  const size_t at = kGciHeader + kMeta + file * kSlot;
  if (gci.size() < at + 4 * kSlot + kSlot) {
    sStatus = "The memory card has no save file yet: start a game and save once first.";
    return false;
  }
  // An id is one save file's: one already in another of the card's files goes in as a copy with an id of
  // its own (as the file select's Copy makes one), so the two files never save over one library entry.
  // The copy starts with the records that file has now (achievements, stats, maps, stickers).
  int otherFile = -1;
  {
    const std::vector<std::string> ids = cardIds(gci);
    for (int k = 0; k < 4; k++) {
      if (k != file && ids[k] == id) {
        otherFile = k;
      }
    }
  }
  if (otherFile >= 0) {
    bool lost = false;
    adopt(gci, otherFile, &lost); // (as that file is now, when the library couldn't keep its last save)
    if (lost) {
      sStatus = "Could not keep it in Save files.";
      return false;
    }
  }
  const std::vector<uint8_t> image = readAll(entryDir(id) + "/save.bin");
  if (image.size() != kSlot) {
    sStatus = "That save file can't be read.";
    return false;
  }
  std::string placed = id;
  std::vector<uint8_t> copy = image;
  if (otherFile >= 0) {
    char block[PORT_CARD_EXTRA_SIZE];
    const char* old = portCardImageExtra(image.data());
    block[0] = '\0';
    extraForSave(file, old != nullptr ? old : "", 1, block, static_cast<int>(sizeof(block)));
    std::memset(copy.data() + PORT_CARD_EXTRA_AT, 0, PORT_CARD_EXTRA_SIZE);
    std::memcpy(copy.data() + PORT_CARD_EXTRA_AT, block,
                std::min(std::strlen(block), static_cast<size_t>(PORT_CARD_EXTRA_SIZE - 1)));
    placed = lineOf(block, "id");
    // (its records first: a program ended in between leaves no save in the list that lacks them)
    if (!validId(placed) || placed == id ||
        !keepRecordsOf(otherFile, id, cardName(gci, otherFile), placed) || !keepImage(placed, copy.data())) {
      if (validId(placed) && placed != id) {
        removeEntry(placed);
      }
      sStatus = "Could not keep it in Save files.";
      return false;
    }
    for (const char* f : {"/info.txt", "/thumb.bmp"}) {
      const std::vector<uint8_t> bytes = readAll(entryDir(id) + f);
      if (!bytes.empty()) {
        writeAll(entryDir(placed) + f, bytes.data(), bytes.size());
      }
    }
  }
  bool lost = false;
  const std::string out = adopt(gci, file, &lost); // the save there now stays in the library
  if (lost) { // (never written over: it is nowhere else)
    if (placed != id) {
      removeEntry(placed);
    }
    sStatus = "Could not keep it in Save files.";
    return false;
  }
  if (out == id && otherFile < 0) {
    // the same save file back into its own file: the library's copy as adopt left it (the card's, when
    // that was the newer), never an older one over newer progress
    const std::vector<uint8_t> now = readAll(entryDir(id) + "/save.bin");
    if (now.size() == kSlot) {
      copy = now;
    }
  }
  const std::vector<uint8_t> left(gci.begin() + at, gci.begin() + at + kSlot);
  std::memcpy(gci.data() + at, copy.data(), kSlot);
  std::memcpy(gci.data() + at + 4 * kSlot, copy.data(), kSlot);
  std::string why;
  char name[64];
  portSaveFileName(PORT_GAME_ID[3], name, sizeof(name));
  PortSaveInfo leaving;
  const bool known = portSaveImageInfo(left.data(), &leaving);
  const RecordsPut records(recordsLeaveAs(file, out, known ? leaving.name : ""), placed, file); // (by the file's number)
  if (!records.ready) {
    sStatus = portTrf("Could not write the memory card: %s", SDL_GetError());
    if (placed != id) {
      removeEntry(placed);
    }
    return false;
  }
  const ContinueDropped dropped(file);
  if (!portSavesWriteFile(PORT_GAME_ID[3], name, gci, why)) {
    records.undone();
    dropped.back();
    sStatus = portTrf("Could not write the memory card: %s", why.c_str());
    if (placed != id) {
      removeEntry(placed);
    }
    return false;
  }
  records.done();
  char text[160];
  if (placed != id) {
    std::snprintf(text, sizeof(text),
                  portTr("Put a copy in File %d (it is in File %d too: each file now saves on its own)."), file + 1,
                  otherFile + 1);
    std::printf("[save files] id %s is in File %d: a copy (id %s) put in File %d\n", id.c_str(), otherFile + 1,
                placed.c_str(), file + 1);
    std::fflush(stdout);
  } else {
    std::snprintf(text, sizeof(text), portTr("Put in File %d."), file + 1);
  }
  std::printf("[savefiles] file %s put in File %d of the card\n", id.c_str(), file + 1);
  std::fflush(stdout);
  sStatus = text;
  sDirty = true;
  return true;
}

// true once its folder is gone (the page says when it isn't)
bool removeEntry(const std::string& id) {
  const std::string dir = entryDir(id);
  for (const char* f : {"/save.bin", "/info.txt", "/thumb.bmp"}) {
    SDL_RemovePath((dir + f).c_str());
  }
  // (the card's file with this id whose place a save warp is played in has its records here alone: they stay for it)
  const std::vector<std::string> onCard = cardIds(readAll(cardPath()));
  bool away = false;
  for (int k = 0; k < 4; k++) {
    away = away || (onCard[k] == id && !owners()[k].empty() && owners()[k] != id);
  }
  for (const SlotRecord& r : slotRecords(0)) {
    if (away) {
      break;
    }
    if (r.folder) {
      emptyFolder(dir + "/slot/" + r.kept);
    }
    SDL_RemovePath((dir + "/slot/" + r.kept).c_str());
  }
  SDL_RemovePath((dir + "/slot").c_str());
  SDL_RemovePath(dir.c_str());
  sDirty = true;
  return !SDL_GetPathInfo(away ? (dir + "/save.bin").c_str() : dir.c_str(), nullptr);
}

// --- thumbnails for the page ---

struct Thumb {
  SDL_Time modified = -1;
  ImTextureID tex{};
  int w = 0, h = 0;
  Uint64 looked = 0; // (when its file was last looked at: every entry's, every frame, was a disk stat each)
  bool there = false;
};
std::map<std::string, Thumb> sThumbs;

const Thumb* thumbOf(const std::string& id) {
  Thumb& t = sThumbs[id];
  const Uint64 now = SDL_GetTicks();
  if (t.looked != 0 && now - t.looked < 2000) {
    return t.there && t.w > 0 ? &t : nullptr;
  }
  t.looked = now;
  const std::string path = entryDir(id) + "/thumb.bmp";
  SDL_PathInfo pi;
  t.there = SDL_GetPathInfo(path.c_str(), &pi);
  if (!t.there) {
    return nullptr;
  }
  if (t.modified != pi.modify_time) {
    t.modified = pi.modify_time; // (Aurora keeps a texture for the run: one per change)
    SDL_Surface* s = SDL_LoadBMP(path.c_str());
    SDL_Surface* rgba = s != nullptr ? SDL_ConvertSurface(s, SDL_PIXELFORMAT_RGBA32) : nullptr;
    if (rgba != nullptr && rgba->pitch == rgba->w * 4) {
      t.tex = aurora_imgui_add_texture(static_cast<uint32_t>(rgba->w), static_cast<uint32_t>(rgba->h), rgba->pixels);
      launcherShotTexture(t.tex, rgba->w, rgba->h, rgba->pixels); // (so the UI captures draw it too)
      t.w = rgba->w;
      t.h = rgba->h;
    }
    SDL_DestroySurface(rgba);
    SDL_DestroySurface(s);
  }
  return t.w > 0 ? &t : nullptr;
}

std::string playTime(long long seconds) {
  char text[32];
  std::snprintf(text, sizeof(text), "%lld:%02lld", seconds / 3600, (seconds / 60) % 60);
  return text;
}

std::string savedDate(long long gcSeconds) {
  // OSTime counts from 2000-01-01; SDL_Time from 1970-01-01
  const SDL_Time t = static_cast<SDL_Time>(gcSeconds + 946684800ll) * 1000000000ll;
  SDL_DateTime dt;
  if (gcSeconds <= 0 || !SDL_TimeToDateTime(t, &dt, false)) {
    return {};
  }
  char text[40];
  std::snprintf(text, sizeof(text), "%04d-%02d-%02d %02d:%02d", dt.year, dt.month, dt.day, dt.hour, dt.minute);
  return text;
}

const char* chapterName(int chapter) {
  static const char* const kNames[] = {"Prologue",  "Chapter 1", "Chapter 2", "Chapter 3", "Chapter 4",
                                       "Chapter 5", "Chapter 6", "Chapter 7", "Chapter 8", "The end"};
  return portTr(kNames[std::clamp(chapter, 0, 9)]);
}

// The one question (decision 5), at the top of Saves > Save files while it waits: which of the card's files from
// before 0.6.0 is the randomizer file. Each file with an id and no run of its own has a button, and None of them.
// the card's file i (0-3) can be named by the one question: a file from before with an id and no run of its own
// (the running game's card, or before it has read it the card file, gci)
bool randoFileEligible(int i, const std::vector<uint8_t>& gci) {
  const char* live = portCardSlotExtra(i);
  std::string block = live != nullptr ? std::string(live) : std::string();
  if (block.empty()) {
    const size_t at = kGciHeader + kMeta + static_cast<size_t>(i) * kSlot;
    const char* extra = gci.size() >= at + kSlot ? portCardImageExtra(gci.data() + at) : nullptr;
    block = extra != nullptr ? std::string(extra) : std::string();
  }
  return validId(lineOf(block, "id")) && lineOf(block, "run.rando").empty() && lineOf(block, "run.ap").empty();
}

void randoQuestion() {
  if (!portSaveFilesRandoAsking()) {
    return;
  }
  ImGui::TextWrapped("%s", portTr("The randomizer now stays with the file it was started with. Which file is your "
                                  "randomizer file? The others play without it."));
  const std::vector<uint8_t> gci = readAll(cardPath());
  bool any = false;
  for (int i = 0; i < 4; i++) {
    if (!randoFileEligible(i, gci)) {
      continue; // (no file from before there, or one with a run of its own)
    }
    char label[48];
    std::snprintf(label, sizeof(label), "%s##rando_file%d", portTr(i == 0 ? "File 1" : i == 1 ? "File 2" : i == 2 ? "File 3" : "File 4"), i);
    if (any) {
      portui::sameLineOrButton(label);
    }
    any = true;
    if (portui::button(label)) {
      portSaveFilesRandoAnswer(i);
    }
  }
  const char* none = portTrLabel("None of them##rando_file_none");
  if (any) {
    portui::sameLineOrButton(none);
  }
  if (portui::button(none)) {
    portSaveFilesRandoAnswer(-1);
  }
  ImGui::Separator();
}

void librarySection(int inGame) {
  static Uint64 sRead;
  static std::string sConfirm, sRenaming;
  static char sName[64];
  static int sFile = 0;
  if (sDirty || SDL_GetTicks() - sRead > 5000) {
    readList();
    sRead = SDL_GetTicks();
  }
  randoQuestion();
  if (portui::button(portTrLabel("Add the card's saves to the library##library_add"))) {
    const int added = adoptAll();
    char text[96];
    std::snprintf(text, sizeof(text), portTr("%d added."), added);
    sStatus = text;
    // (the card's own copy gets its id at its next save)
  }
  ImGui::SetNextItemWidth(ImGui::GetFontSize() * 7);
  const char* files[] = {"File 1", "File 2", "File 3", "File 4"};
  const char* filesTr[4];
  for (int i = 0; i < 4; i++) {
    filesTr[i] = portTr(files[i]);
  }
  ImGui::SameLine();
  ImGui::Combo(portTrLabel("Play in"), &sFile, filesTr, 4);
  const bool locked = inGame && !portRestartSupported();
  if (sEntries.empty()) {
    ImGui::TextDisabled("%s", portTr("No save files yet: each save the game writes is kept here."));
  }
  const float thumbH = ImGui::GetFontSize() * 4.5f;
  for (const Entry& e : sEntries) {
    ImGui::PushID(e.id.c_str());
    ImGui::Separator();
    if (const Thumb* t = thumbOf(e.id)) {
      ImGui::Image(t->tex, ImVec2(thumbH * t->w / t->h, thumbH));
    } else {
      ImGui::Dummy(ImVec2(thumbH * 4 / 3, thumbH));
    }
    ImGui::SameLine();
    ImGui::BeginGroup();
    const std::string title = !e.name.empty() ? e.name : e.info.name;
    ImGui::TextUnformatted(title.c_str());
    ImGui::TextDisabled("%s  ·  %s %d  ·  %s  ·  %s", chapterName(e.info.chapter), portTr("Level"), e.info.level,
                        playTime(e.info.seconds).c_str(),
                        portTr(e.character == "luigi"    ? "Luigi"
                               : e.character == "peach"  ? "Peach"
                               : e.character == "bowser" ? "Bowser"
                                                         : "Mario"));
    const std::string date = savedDate(e.info.saveTime);
    if (e.cardFile >= 0) {
      ImGui::TextDisabled(portTr("Saved %s on %s · in File %d"), date.c_str(), e.info.map, e.cardFile + 1);
    } else {
      ImGui::TextDisabled(portTr("Saved %s on %s"), date.c_str(), e.info.map);
    }
    ImGui::BeginDisabled(locked || portRestartWaiting());
    const bool confirmPlace = sConfirm == "p" + e.id;
    char label[96];
    std::snprintf(label, sizeof(label), "%s##place",
                  portTr(confirmPlace ? (inGame ? "Replace that file and restart" : "Replace that file")
                                      : (inGame ? "Play in that file and restart" : "Play in that file")));
    if (portui::button(label, true)) {
      if (!confirmPlace) {
        sConfirm = "p" + e.id;
      } else {
        sConfirm.clear();
        std::printf("[savefiles] file %s: Play in File %d%s\n", e.id.c_str(), sFile + 1, inGame ? " (and restart)" : "");
        if (inGame) {
          sPlacing = Placing{e.id, sFile};
          portRestartRequestWith(0, [] { return place(sPlacing.id, sPlacing.file) ? 1 : 0; });
        } else {
          place(e.id, sFile);
        }
      }
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (portui::button(portTrLabel("Rename"), true)) {
      sRenaming = e.id;
      std::snprintf(sName, sizeof(sName), "%s", title.c_str());
    }
    ImGui::SameLine();
    const bool confirmDelete = sConfirm == "d" + e.id;
    if (portui::button(portTrLabel(confirmDelete ? "Delete it for good" : "Delete"), true)) {
      if (!confirmDelete) {
        sConfirm = "d" + e.id;
      } else {
        sConfirm.clear();
        sStatus = removeEntry(e.id) ? "Deleted." : "It couldn't be deleted: is the folder open elsewhere?";
        std::printf("[savefiles] file %s: %s\n", e.id.c_str(), sStatus.c_str());
      }
    }
    if (confirmDelete && e.cardFile >= 0) {
      ImGui::TextDisabled(portTr("It stays in File %d of the memory card."), e.cardFile + 1);
    }
    if (sRenaming == e.id) {
      ImGui::SetNextItemWidth(ImGui::GetFontSize() * 12);
      const bool enter = ImGui::InputText("##name", sName, sizeof(sName), ImGuiInputTextFlags_EnterReturnsTrue);
      ImGui::SameLine();
      if (portui::button(portTrLabel("Save##name"), true) || enter) {
        if (portUiClickValue()[0] != '\0') { // (a test's click: the name typed)
          std::snprintf(sName, sizeof(sName), "%s", portUiClickValue());
        }
        const std::string text = std::string("name=") + sName + "\n";
        sStatus = writeAll(entryDir(e.id) + "/info.txt", text.data(), text.size()) ? "Renamed."
                                                                                     : "The name couldn't be saved.";
        std::printf("[savefiles] file %s named \"%s\": %s\n", e.id.c_str(), sName, sStatus.c_str());
        sRenaming.clear();
        sDirty = true;
      }
    }
    ImGui::EndGroup();
    ImGui::PopID();
  }
  if (locked) {
    ImGui::TextDisabled("%s", portTr("Put a file in the memory card from the launcher, before the game starts."));
  } else if (portRestartWaiting()) {
    ImGui::TextDisabled("%s", portTr("Restarting when the game has finished saving..."));
  }
  if (!sStatus.empty()) {
    ImGui::TextUnformatted(portTr(sStatus.c_str()));
  }
}

// gPortCardKeepGame: a game played as slot that is in memory alone, into the library as a file of its own, under a name
// that says where it is from. The records of that game are the slot's still, or in its file's entry
int keepGame(int slot, const uint8_t* src) {
  PortSaveInfo info;
  if (portReplayPlaying() || slot < 0 || slot > 3 || !portSaveImageInfo(src, &info)) {
    return 0;
  }
  const char* extra = portCardImageExtra(src);
  const std::string old = extra != nullptr ? extra : "", was = lineOf(old, "id");
  char block[PORT_CARD_EXTRA_SIZE] = "";
  extraForSave(slot, old.c_str(), 1, block, static_cast<int>(sizeof(block)));
  std::vector<uint8_t> image(src, src + kSlot);
  std::memset(image.data() + PORT_CARD_EXTRA_AT, 0, PORT_CARD_EXTRA_SIZE);
  std::memcpy(image.data() + PORT_CARD_EXTRA_AT, block,
              std::min(std::strlen(block), static_cast<size_t>(PORT_CARD_EXTRA_SIZE - 1)));
  const std::string id = lineOf(block, "id");
  if (!validId(id) || !keepImage(id, image.data())) {
    return 0;
  }
  portFileRecordsFlush();
  const std::string& owner = owners()[slot];
  if (validId(was) ? owner == was || owner == "c0" + was : owner.empty() && !recordsOfAnother(slot, info.name)) {
    keepRecords(slot, id);
  } else if (validId(was)) {
    copyKept(was, id);
  }
  char name[128];
  std::snprintf(name, sizeof(name), portTr("%s, before online play"), info.name);
  const std::string text = std::string("name=") + name + "\n";
  writeAll(entryDir(id) + "/info.txt", text.data(), text.size());
  std::printf("[savefiles] the game left as file %d to play online kept in the library as %s\n", slot + 1, id.c_str());
  std::fflush(stdout);
  return 1;
}

// Co-op copies (port/include/port/statesync.h portCoopCopyList): the copies of a host's adventure kept while
// playing together online, <user>/coop. Each: the host, the room, when it was last kept, where its story is;
// Keep as a file (into an empty file of the card, as the launcher's offer does: a file of its own, also kept
// in the library) and Delete (asked first). The card is written itself, so not while the game runs it.
void coopSection(int inGame) {
  static Uint64 sRead;
  static std::vector<PortCoopCopyInfo> sCopies;
  static std::vector<PortSaveInfo> sInfo;
  static std::string sConfirm, sSaid;
  static bool sTested;
  if (!sTested) {
    // tests: $TTYD_COOP_COPY (a slot image or a .gci) kept as a copy from $TTYD_COOP_COPY_HOST, once
    sTested = true;
    if (const char* path = SDL_getenv("TTYD_COOP_COPY")) {
      std::vector<uint8_t> data = readAll(path);
      const size_t at = data.size() > kSlot ? kGciHeader + kMeta : 0;
      const char* host = SDL_getenv("TTYD_COOP_COPY_HOST");
      if (data.size() >= at + kSlot) {
        std::printf("[together] test co-op copy for Save files: %s\n",
                    portCoopCopyWrite(host != nullptr ? host : "Host", "TEST", data.data() + at, kSlot) ? "kept"
                                                                                                         : "not a save");
        std::fflush(stdout);
      }
    }
  }
  // the card's empty files (a copy goes into one, never over a save): read with the copies, not every frame (the
  // whole card each time, 136 KB)
  static int sFreeFile = -1;
  static bool sCard;
  if (sRead == 0 || SDL_GetTicks() - sRead > 3000) {
    sRead = SDL_GetTicks();
    {
      const std::vector<uint8_t> gci = readAll(cardPath());
      sCard = gci.size() >= kGciHeader + kMeta + 4 * kSlot;
      sFreeFile = -1;
      for (int f = 0; f < 4 && sFreeFile < 0; f++) {
        const size_t at = kGciHeader + kMeta + static_cast<size_t>(f) * kSlot;
        PortSaveInfo info;
        if (gci.size() >= at + kSlot && !portSaveImageInfo(gci.data() + at, &info)) {
          sFreeFile = f;
        }
      }
    }
    sCopies.assign(32, PortCoopCopyInfo{});
    sCopies.resize(static_cast<size_t>(std::max(0, portCoopCopyList(sCopies.data(), 32))));
    sInfo.assign(sCopies.size(), PortSaveInfo{});
    std::vector<uint8_t> image(kSlot);
    for (size_t i = 0; i < sCopies.size(); i++) {
      if (portCoopCopyRead(sCopies[i].file, image.data())) {
        portSaveImageInfo(image.data(), &sInfo[i]);
      }
    }
    static bool sLogged;
    if (!sLogged && !sCopies.empty()) {
      sLogged = true;
      std::printf("[together] Save files: %d co-op copies listed (the newest from %s)\n",
                  static_cast<int>(sCopies.size()), sCopies[0].host);
      std::fflush(stdout);
    }
  }
  if (sCopies.empty()) {
    ImGui::TextDisabled("%s", portTr("None yet: playing together online as a guest keeps a copy of the host's "
                                     "adventure here."));
  }
  const int freeFile = sFreeFile;
  const bool card = sCard;
  for (size_t i = 0; i < sCopies.size(); i++) {
    const PortCoopCopyInfo& c = sCopies[i];
    const PortSaveInfo& info = sInfo[i];
    ImGui::PushID(c.file);
    ImGui::Separator();
    char text[200];
    if (c.mine) { // (its room's name says nothing to tell it from the friend's own by)
      std::snprintf(text, sizeof(text), portTr("With %s, hosted on by you"), c.host);
    } else {
      std::snprintf(text, sizeof(text), portTr("With %s, room %s"), c.host, c.room);
    }
    ImGui::TextUnformatted(text);
    const SDL_Time t = static_cast<SDL_Time>(c.mtime) * 1000000000ll;
    SDL_DateTime dt;
    char when[40] = "";
    if (c.mtime > 0 && SDL_TimeToDateTime(t, &dt, true)) {
      std::snprintf(when, sizeof(when), "%04d-%02d-%02d %02d:%02d", dt.year, dt.month, dt.day, dt.hour, dt.minute);
    }
    if (info.valid) {
      ImGui::TextDisabled("%s  ·  %s %d  ·  %s  ·  %s", chapterName(info.chapter), portTr("Level"), info.level,
                          portAreaPlaceName(info.map), when);
    } else {
      ImGui::TextDisabled("%s", when);
    }
    if (c.taken) {
      ImGui::SameLine();
      ImGui::TextDisabled("%s", portTr("(kept in a file already)"));
    }
    ImGui::BeginDisabled(inGame || freeFile < 0 || !info.valid);
    if (ImGui::SmallButton(portTrLabel("Keep as a file"))) {
      std::vector<uint8_t> image(kSlot);
      char why[192];
      if (portCoopCopyRead(c.file, image.data()) && portSaveFilesPutImage(image.data(), freeFile, why, sizeof(why))) {
        portCoopCopyMarkTaken(c.file);
        std::snprintf(text, sizeof(text), portTr("Kept in File %d."), freeFile + 1);
        sSaid = text;
        sRead = 0;
      } else {
        sSaid = portTr("That save file can't be read.");
      }
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    const bool confirm = sConfirm == c.file;
    if (ImGui::SmallButton(portTrLabel(confirm ? "Delete it for good" : "Delete"))) {
      if (!confirm) {
        sConfirm = c.file;
      } else {
        sConfirm.clear();
        const bool gone = portCoopCopyDelete(c.file) != 0;
        sSaid = portTr(gone ? "Deleted." : "It couldn't be deleted: is the folder open elsewhere?");
        std::printf("[together] Save files: the co-op copy %s %s\n", c.file, gone ? "deleted" : "not deleted");
        std::fflush(stdout);
        sRead = 0;
      }
    }
    ImGui::PopID();
  }
  if (!sCopies.empty() && inGame) {
    ImGui::TextDisabled("%s", portTr("Keep one as a file from the launcher, before the game starts."));
  } else if (!sCopies.empty() && !card) {
    ImGui::TextDisabled("%s", portTr("The memory card has no save file yet: start a game and save once first."));
  } else if (!sCopies.empty() && freeFile < 0) {
    ImGui::TextDisabled("%s", portTr("No empty file on the memory card: delete one first."));
  }
  if (!sSaid.empty()) {
    ImGui::TextUnformatted(sSaid.c_str());
  }
}

// The Start menu's Save files (Saves > Saving): the one question while it waits, by the game's own rows (controller,
// keys, mouse and touch alike), then its row that opens the whole library on the full page, as before
enum { kAskNone = 4, kAskLibrary = 5 };
const char* const kFileNames[] = {"File 1", "File 2", "File 3", "File 4"};

int askRows(PortPauseRow* out, int max) {
  int n = 0;
  if (portSaveFilesRandoAsking() && max > 6) {
    out[n++] = PortPauseRow{"Which file is your randomizer file?",
                            "The randomizer now stays with the file it was started with. Which file is your "
                            "randomizer file? The others play without it.",
                            {}, {}, nullptr, -1, PORT_PAUSE_ROW_HEADING};
    const std::vector<uint8_t> gci = readAll(cardPath());
    for (int i = 0; i < 4; i++) {
      if (randoFileEligible(i, gci)) {
        out[n++] = PortPauseRow{kFileNames[i], "That file keeps the randomizer; the switch turns off for new files.",
                                {}, {}, "Pick", i, PORT_PAUSE_ROW_CONFIRM};
      }
    }
    out[n++] = PortPauseRow{"None of them", "Every file from before plays without the randomizer.", {}, {}, "Pick",
                            kAskNone, PORT_PAUSE_ROW_CONFIRM};
  }
  if (n < max) {
    out[n++] = PortPauseRow{"Save files",
                            "Opens Paper Cut's full settings page on this category: this one isn't in the Start menu.",
                            {}, {}, nullptr, kAskLibrary, 0};
  }
  return n;
}

const char* askAct(int id, int dir) {
  if (dir != 0) {
    return nullptr;
  }
  if (id == kAskLibrary) {
    portSettingsOpenAt("Saves/Saving");
    return nullptr;
  }
  if (runShared()) {
    return "Not during online play or a replay";
  }
  if (id < 0 || id > kAskNone || !portSaveFilesRandoAsking()) {
    return nullptr;
  }
  std::printf("[s5] the question answered in the Start menu: %s\n", id == kAskNone ? "none of them" : kFileNames[id]);
  if (!portSaveFilesRandoAnswer(id == kAskNone ? -1 : id)) {
    return "That file has no Paper Cut id yet: save it once, then pick it.";
  }
  return id == kAskNone ? "Every file from before plays without the randomizer." : "That file keeps the randomizer.";
}

const PortPauseForm kAskForm = {"Saves", "Save files", askRows, askAct, 0};

struct SaveFiles {
  SaveFiles() {
    portPauseAddForm(&kAskForm);
    sLibrary = portSettingsDeclare("save_library", 1, 0, 1);
    sPerFile = portSettingsDeclare("settings_per_file", 1, 0, 1);
    gPortCardExtraForSave = extraForSave;
    gPortCardExtraSaved = extraSaved;
    gPortCardExtraApply = extraApply;
    gPortCardExtraPlaying = extraPlaying;
    gPortCardExtraContinue = extraContinue;
    gPortCardSlotWritten = slotWritten;
    gPortCardKeepGame = keepGame;
    gPortSlotRecordsLoad = recordsLoad;
    gPortSlotRecordsCopy = recordsCopy;
    portSettingsAddOverlay(watchTitle, nullptr);
    portSettingsAddToggle("Saves", "Keep every save file",
                          "Each save the game writes is also kept in the library below, with a picture of where it "
                          "was made, so there is no limit of four files.",
                          0, "save_library", "unlimited save files library slots named thumbnail");
    portSettingsAddToggle("Saves", "Settings per save file",
                          "The difficulty, the helpers and the challenge rules are saved with each file and come "
                          "back when it is loaded. Display, sound and controls stay the same for every file.",
                          PORT_SETTING_CHANGES_PLAY, "settings_per_file",
                          "per file save difficulty challenge enhancements gameplay+");
    portSettingsAddSection("Saves", "Save files", nullptr, 0, librarySection,
                           "unlimited save files library slots named thumbnail chapter play time");
    portSettingsAddSection("Saves", "Co-op copies", nullptr, 0, coopSection,
                           "co-op copies online together host guest adventure copy keep delete");
  }
} sSaveFiles;

} // namespace

extern "C" const char* portSaveFilesPerFileKeyAt(int i) {
  if (sPerFile == nullptr || *sPerFile == 0) {
    return nullptr; // (Settings per save file off: none follows the file)
  }
  return i >= 0 && i < static_cast<int>(allKeys().size()) ? allKeys()[static_cast<size_t>(i)] : nullptr;
}

// --- Adventure setup (port/include/port/adventure_setup.h): the record, the chips, the randomizer's restart ---

extern "C" void portAdventureRecord(int slot, const char* lines) {
  if (slot < 0 || slot > 3) {
    return;
  }
  sAdvPending[slot].clear();
  if (lines == nullptr || lines[0] == '\0') {
    return;
  }
  // (its own lines only, whole, and short: the block has 2032 bytes for the id, the settings and this)
  const std::string kept = advLines(std::string("\n") + lines);
  if (kept.size() <= 240) {
    sAdvPending[slot] = kept;
  }
}

extern "C" int portAdventureRandoPending(void) {
  if (portRandoShared()) {
    return 0; // (a session's settings are the host's: nothing of this player's to restart for)
  }
  if (!sRunForId.empty()) {
    return deviceRando() != runRandoNow() ? 1 : 0; // (a start made for a file's own: a new file starts in the player's)
  }
  if (!sAdvRandoKnown) {
    return 0;
  }
  return advRandoNow() != sAdvRandoAtStart ? 1 : 0;
}

namespace {

struct AdvChips {
  std::string shown[4], name[4], rest[4];
  std::string disk; // the card file's block, before the game runs the card
  Uint64 read = 0;
  bool diskRead = false;
};
AdvChips sAdvChips[4];

// slot's block: the running game's card, or before the game starts (the launcher) the card file itself, looked at
// every two seconds
std::string advBlock(int slot) {
  const char* live = portCardSlotExtra(slot);
  if (live != nullptr && live[0] != '\0') {
    return live;
  }
  if (seqGetSeq() != 0) {
    return {}; // (the game has read its card: an empty file, or a save with no block)
  }
  AdvChips& c = sAdvChips[slot];
  const Uint64 now = SDL_GetTicks();
  if (!c.diskRead || now - c.read > 2000) {
    c.diskRead = true;
    c.read = now;
    c.disk.clear();
    const std::vector<uint8_t> gci = readAll(cardPath());
    const size_t at = kGciHeader + kMeta + static_cast<size_t>(slot) * kSlot;
    PortSaveInfo info;
    if (gci.size() >= at + kSlot && portSaveImageInfo(gci.data() + at, &info)) {
      if (const char* extra = portCardImageExtra(gci.data() + at)) {
        c.disk = extra;
      }
    }
  }
  return c.disk;
}

} // namespace

extern "C" int portAdventureChipParts(int slot, const char** shown, const char** names, const char** rests, int max) {
  if (slot < 0 || slot > 3 || max <= 0) {
    return 0;
  }
  const std::string block = advBlock(slot);
  // (a mod the file was played with missing or changed: its warning first, before the file is loaded; mod_notes.h)
  const char* modChip = block.empty() ? nullptr : portModNotesChip(lineOf(block, "id").c_str());
  if (block.empty() || (block.find("\nadv_") == std::string::npos && modChip == nullptr)) {
    return 0; // (a file not started through the page: no chips)
  }
  AdvChips& c = sAdvChips[slot];
  int n = 0;
  // a chip: its name in the menu language (a hero's name as it is, whoever is played now), then what follows it
  // as it is (a seed)
  auto add = [&](const std::string& name, const std::string& rest) {
    if (name.empty() || n >= 4 || n >= max) {
      return;
    }
    c.name[n] = name;
    c.rest[n] = rest;
    c.shown[n] = std::string(portTrNoPlayAs(name.c_str())) + (rest.empty() ? std::string() : " " + rest);
    n++;
  };
  if (modChip != nullptr) {
    add(modChip, std::string());
  }
  const std::string hero = lineOf(block, "adv_hero");
  if (hero != "Mario") {
    add(hero, std::string());
  }
  add(lineOf(block, "adv_style"), std::string());
  const std::string twists = lineOf(block, "adv_twists");
  size_t at = 0;
  while (at < twists.size()) {
    size_t end = twists.find(',', at);
    end = end == std::string::npos ? twists.size() : end;
    const std::string twist = twists.substr(at, end - at);
    const size_t colon = twist.find(':');
    add(twist.substr(0, colon), colon == std::string::npos ? std::string() : twist.substr(colon + 1));
    at = end + 1;
  }
  for (int i = 0; i < n; i++) {
    if (shown != nullptr) {
      shown[i] = c.shown[i].c_str();
    }
    if (names != nullptr) {
      names[i] = c.name[i].c_str();
    }
    if (rests != nullptr) {
      rests[i] = c.rest[i].c_str();
    }
  }
  return n;
}

extern "C" int portSaveFilesFurthest(int* story, unsigned* partners, int* luigiTalk) {
  *story = 0;
  *partners = 0;
  *luigiTalk = 0;
  const std::vector<uint8_t> gci = readAll(cardPath());
  int found = 0;
  for (int slot = 0; slot < 4; slot++) {
    const size_t at = kGciHeader + kMeta + static_cast<size_t>(slot) * kSlot;
    PortSaveInfo info;
    if (gci.size() < at + kSlot || !portSaveImageInfo(gci.data() + at, &info)) {
      continue;
    }
    found = 1;
    *story = std::max(*story, info.story);
    *partners |= info.partners;
    *luigiTalk |= info.luigiTalk;
  }
  return found;
}

extern "C" int portSaveFilesLatest(PortSaveInfo* out) {
  std::memset(out, 0, sizeof(*out));
  const std::vector<uint8_t> gci = readAll(cardPath());
  int found = -1;
  for (int slot = 0; slot < 4; slot++) {
    const size_t at = kGciHeader + kMeta + static_cast<size_t>(slot) * kSlot;
    PortSaveInfo info;
    if (gci.size() < at + kSlot || !portSaveImageInfo(gci.data() + at, &info)) {
      continue;
    }
    if (found < 0 || info.saveTime > out->saveTime) {
      *out = info;
      found = slot;
    }
  }
  return found;
}

extern "C" const char* portSaveFilesSlotId(int slot) {
  static std::string sIds[4];
  if (slot < 0 || slot > 3) {
    return "";
  }
  sIds[slot] = lineOf(advBlock(slot), "id");
  if (sIds[slot].empty()) {
    // (in play with no file loaded yet, a warp's start: the card file itself, read every two seconds at most)
    static std::string sDisk[4];
    static Uint64 sRead[4];
    const Uint64 now = SDL_GetTicks();
    if (sRead[slot] == 0 || now - sRead[slot] > 2000) {
      sRead[slot] = now;
      sDisk[slot].clear();
      const std::vector<uint8_t> gci = readAll(cardPath());
      const size_t at = kGciHeader + kMeta + static_cast<size_t>(slot) * kSlot;
      PortSaveInfo info;
      if (gci.size() >= at + kSlot && portSaveImageInfo(gci.data() + at, &info)) {
        if (const char* extra = portCardImageExtra(gci.data() + at)) {
          sDisk[slot] = lineOf(extra, "id");
        }
      }
    }
    sIds[slot] = sDisk[slot];
  }
  return sIds[slot].c_str();
}

extern "C" int portSaveFilesLegendMark(int slot) {
  if (slot < 0 || slot > 3) {
    return 0;
  }
  const int mark = std::atoi(lineOf(advBlock(slot), "legend").c_str());
  return mark >= 1 && mark <= 2 ? mark : 0;
}

extern "C" int portAdventureChips(int slot, const char** out, int max) {
  return portAdventureChipParts(slot, out, nullptr, nullptr, max);
}

// The guest's co-op save copy (port/include/port/together.h), from the launcher: the image into the card's
// file as a file of its own (a new id, the copy's own settings, as the file select's Copy makes one), kept in
// the library too; the save there before kept in the library first, and the records by the file's number go
// with it (place's). Writes the card file itself: the game isn't running it yet.
extern "C" int portSaveFilesPutImage(const unsigned char* src, int file, char* why, int cap) {
  auto fail = [&](const char* text) {
    std::snprintf(why, static_cast<size_t>(cap), "%s", text);
    return 0;
  };
  PortSaveInfo info;
  if (src == nullptr || file < 0 || file > 3 || !portSaveImageInfo(src, &info)) {
    return fail("That save file can't be read.");
  }
  if (!recordsMoveOn()) { // (as place)
    return fail("Could not write the memory card.");
  }
  std::vector<uint8_t> gci = readAll(cardPath());
  const size_t at = kGciHeader + kMeta + static_cast<size_t>(file) * kSlot;
  if (gci.size() < at + 4 * kSlot + kSlot) {
    return fail("The memory card has no save file yet: start a game and save once first.");
  }
  std::vector<uint8_t> image(src, src + kSlot);
  char block[PORT_CARD_EXTRA_SIZE];
  const char* old = portCardImageExtra(src);
  block[0] = '\0';
  extraForSave(file, old != nullptr ? old : "", 1, block, static_cast<int>(sizeof(block)));
  std::memset(image.data() + PORT_CARD_EXTRA_AT, 0, PORT_CARD_EXTRA_SIZE);
  std::memcpy(image.data() + PORT_CARD_EXTRA_AT, block,
              std::min(std::strlen(block), static_cast<size_t>(PORT_CARD_EXTRA_SIZE - 1)));
  const std::string id = lineOf(block, "id");
  if (!validId(id) || !keepImage(id, image.data())) {
    return fail("Could not keep it in Save files.");
  }
  bool lost = false;
  const std::string out = adopt(gci, file, &lost); // the save there now stays in the library
  if (lost) {
    removeEntry(id);
    return fail("Could not keep it in Save files.");
  }
  const std::vector<uint8_t> left(gci.begin() + at, gci.begin() + at + kSlot);
  std::memcpy(gci.data() + at, image.data(), kSlot);
  std::memcpy(gci.data() + at + 4 * kSlot, image.data(), kSlot);
  std::string problem;
  char name[64];
  portSaveFileName(PORT_GAME_ID[3], name, sizeof(name));
  PortSaveInfo leaving;
  const bool known = portSaveImageInfo(left.data(), &leaving);
  const RecordsPut records(recordsLeaveAs(file, out, known ? leaving.name : ""), id, file); // (by the file's number)
  if (!records.ready) {
    removeEntry(id);
    return fail("Could not write the memory card.");
  }
  const ContinueDropped dropped(file);
  if (!portSavesWriteFile(PORT_GAME_ID[3], name, gci, problem)) {
    records.undone();
    dropped.back();
    return fail("Could not write the memory card.");
  }
  records.done();
  std::printf("[together] co-op copy put into file %d (save files id %s)\n", file + 1, id.c_str());
  std::fflush(stdout);
  return 1;
}

// --- which save a slot holds (port/include/port/save_files.h) ---

extern "C" void portSaveStamp(const uint8_t* image, char* out) {
  PortSaveInfo info;
  if (!portSaveImageInfo(image, &info)) {
    std::snprintf(out, PORT_SAVE_STAMP_MAX, "0:0");
    return;
  }
  std::snprintf(out, PORT_SAVE_STAMP_MAX, "%lld:%d", info.saveTime, info.saveCount);
}

extern "C" void portSaveCardStamp(const char* gameId, int slot, char* out) {
  char name[64];
  std::snprintf(out, PORT_SAVE_STAMP_MAX, "0:0");
  if (slot < 0 || slot > 3 || std::strlen(gameId) < 4) {
    return;
  }
  portSaveFileName(gameId[3], name, sizeof(name));
  const std::vector<uint8_t> gci = readAll(portSavesCardDir(gameId[3]) + "/" + name);
  for (const int at : {slot, slot + 4}) { // (the backup when the file itself is damaged, as the game reads them)
    const size_t from = kGciHeader + kMeta + at * kSlot;
    if (gci.size() >= from + kSlot && std::strcmp(out, "0:0") == 0) {
      portSaveStamp(gci.data() + from, out);
    }
  }
}

extern "C" int portSaveCardSameFile(const char* gameId, int slot, const char* resume) {
  char name[64];
  if (slot < 0 || slot > 3 || std::strlen(gameId) < 4) {
    return 1;
  }
  portSaveFileName(gameId[3], name, sizeof(name));
  const std::vector<std::string> card = cardIds(readAll(portSavesCardDir(gameId[3]) + "/" + name)),
                                 kept = cardIds(readAll(resume)); // (its one slot, after the card file's header)
  return !validId(card[static_cast<size_t>(slot)]) || !validId(kept[0]) || card[static_cast<size_t>(slot)] == kept[0];
}

extern "C" int portSaveCardImage(int slot, uint8_t* image) {
  const std::vector<uint8_t> gci = readAll(cardPath());
  if (gci.empty() || slot < 0 || slot > 3) {
    return isFile(cardPath()) ? -1 : 0;
  }
  for (const int at : {slot, slot + 4}) { // (as portSaveCardStamp)
    const size_t from = kGciHeader + kMeta + at * kSlot;
    PortSaveInfo info;
    if (gci.size() >= from + kSlot && portSaveImageInfo(gci.data() + from, &info)) {
      std::memcpy(image, gci.data() + from, kSlot);
      return 1;
    }
  }
  return 0;
}

extern "C" int portSaveKeptRecords(const char* name, int (*look)(void* me, const char* path), void* me) {
  int count = 0, found = 0;
  char** entries = SDL_GlobDirectory(libraryDir().c_str(), "*", 0, &count);
  for (int i = 0; entries != nullptr && i < count && !found; i++) {
    const std::string path = entryDir(entries[i]) + "/slot/" + name;
    found = validId(entries[i]) && isFile(path) && look(me, path.c_str());
  }
  SDL_free(entries);
  return found;
}

// settings_aurora.c's portSettingsSave, after each write (port/include/port/save_files.h)
extern "C" void portSaveFilesSettingsWritten(void) {
  settingsWritten();
}

// (an upgrade step's changes to settings.txt: not the player's, so not kept for the next file loaded, whatever its
// settings; each file has its own step, upgradeFile)
extern "C" void portSaveFilesUpgrading(int on) {
  sApplying = on != 0;
}

// --- a save file's own run at start, and the one question (port/include/port/save_files.h) ---

namespace {
// the id of the save in a .gci of one save (quick resume's, a snapshot's), "" none; known false: no save there
std::string idIn(const std::string& path, bool* known) {
  const std::vector<uint8_t> gci = readAll(path);
  PortSaveInfo info;
  *known = gci.size() >= kGciHeader + kMeta + kSlot && portSaveImageInfo(gci.data() + kGciHeader + kMeta, &info);
  return *known ? cardIds(gci)[0] : std::string();
}

SDL_Time modifiedAt(const std::string& path) {
  SDL_PathInfo info;
  return SDL_GetPathInfo(path.c_str(), &info) ? info.modify_time : 0;
}

// What the start made for file id in slot loads: the file's newest play there is now, never a copy of the card from
// when next_run.txt was written (asked: at that time). gone: the slot has another file now, or none
struct RunSource {
  std::string path; // "" none: the player picks the file
  bool warp = false, gone = false;
};
RunSource runSource(const std::string& text, const std::string& id, int slot, SDL_Time asked) {
  RunSource out;
  const std::vector<uint8_t> gci = readAll(cardPath());
  const size_t main = kGciHeader + kMeta + static_cast<size_t>(slot) * kSlot;
  const uint8_t* image = nullptr;
  for (const size_t at : {main, main + 4 * kSlot}) { // (the backup when the file itself is damaged, as the game does)
    PortSaveInfo info;
    if (image == nullptr && gci.size() >= at + kSlot && portSaveImageInfo(gci.data() + at, &info)) {
      image = gci.data() + at;
    }
  }
  const char* block = image != nullptr ? portCardImageExtra(image) : nullptr;
  const bool there = image != nullptr && (block != nullptr ? lineOf(block, "id") : std::string()) == id;
  char stamp[PORT_SAVE_STAMP_MAX], resume[1200], sidecar[1200];
  portSaveCardStamp(PORT_GAME_ID, slot, stamp);
  const bool unmoved = lineOf(text, "card") == stamp; // (the card's save is still the one from then)
  const bool warp = lineOf(text, "warp") == "1";
  std::string load = lineOf(text, "load");
  bool known = false;
  if (load == nextRunGci() || (!load.empty() && (idIn(load, &known) != id || !known))) {
    load.clear(); // (0.7.0's copy of the card; or another file's by now)
  }
  portResumePath(resume, sizeof(resume), PORT_GAME_ID, 0);
  portResumePath(sidecar, sizeof(sidecar), PORT_GAME_ID, 1);
  const std::vector<uint8_t> side = readAll(sidecar);
  const std::string lines = "\n" + std::string(side.begin(), side.end());
  if (!warp && lines.size() > 1 && lines[1] == '0' + slot && modifiedAt(resume) > asked && idIn(resume, &known) == id && known) {
    // played on since, where the app can't restart itself: quick resume has that play. The card's file played on
    // elsewhere meanwhile, or a quick resume that can't tell: not decided here (the launcher's Continue asks)
    int of = 0;
    if (!lineOf(lines, "card").empty() && !portResumeCardChanged(PORT_GAME_ID, &of)) {
      out.path = resume;
    }
    return out;
  }
  if (!load.empty() && (unmoved || (warp && !there))) {
    out.path = load;
    out.warp = warp;
  } else if (there) {
    // the card's save as it is now, alone in a card file of its own for the save warp: the card isn't read yet at
    // the title
    std::vector<uint8_t> one(gci.begin(), gci.begin() + static_cast<long>(kGciHeader + kMeta));
    one.insert(one.end(), image, image + kSlot);
    if (writeAll(nextRunGci(), one.data(), one.size())) {
      out.path = nextRunGci();
    }
  } else {
    out.gone = true;
  }
  return out;
}
} // namespace

extern "C" void portSaveFilesRunBoot(void) {
  static bool sDone = false;
  if (sDone || portSettingsUserPath() == nullptr || portSettingsUserPath()[0] == '\0') {
    return;
  }
  sDone = true;
  recordsMoveOn();
  if (sSeen.empty()) {
    seeNow(); // (the settings this start has: a change before the first settings write is a change too)
  }
  if (portReplayActive() || portRandoShared()) {
    return; // (a recording's or a session's start: their own run, and the question waits for the player's own)
  }
  // tests: $TTYD_SAVE_PUT=<id>:<file 1-4>, the library's file put into the card's, as the page's button does
  if (const char* put = SDL_getenv("TTYD_SAVE_PUT"); put != nullptr && std::strchr(put, ':') != nullptr) {
    const std::string which(put, std::strchr(put, ':'));
    const int file = std::atoi(std::strchr(put, ':') + 1) - 1;
    const bool done = validId(which) && file >= 0 && file < 4 && place(which, file);
    std::printf("[savefiles] test: put %s: %s\n", put, done ? "done" : sStatus.c_str());
    std::fflush(stdout);
  }
  // the one question, at the first start after 0.6.0: nothing to ask with the randomizer off
  SDL_PathInfo info;
  if (!SDL_GetPathInfo(legacyPath().c_str(), &info)) {
    if (deviceRando() == "-") {
      legacyWrite({}, {});
      std::printf("[s5] the randomizer is off: files from before play without it (nothing to ask)\n");
    } else {
      std::printf("[s5] the randomizer is on: which file from before is the randomizer file is asked (Saves)\n");
    }
  }
  const std::vector<uint8_t> bytes = readAll(nextRunPath());
  const SDL_Time asked = modifiedAt(nextRunPath());
  SDL_RemovePath(nextRunGci().c_str()); // (an earlier start's)
  if (bytes.empty()) {
    return;
  }
  SDL_RemovePath(nextRunPath().c_str()); // (once: a start after this one is the player's own again)
  const std::string text = "\n" + std::string(bytes.begin(), bytes.end());
  const std::string id = lineOf(text, "id"), slotText = lineOf(text, "slot"), rando = lineOf(text, "rando"),
                    ap = lineOf(text, "ap");
  const int slot = slotText.size() == 1 && slotText[0] >= '0' && slotText[0] <= '3' ? slotText[0] - '0' : -1;
  if (slot < 0 || (!id.empty() && !validId(id))) {
    std::printf("[s5] next_run.txt is not one: dropped\n");
    return;
  }
  // the save this start loads already: the launcher's Continue, or $TTYD_LOAD_SAVE. It stays, with its file's run
  char pending[1200];
  const char* load = SDL_getenv("TTYD_LOAD_SAVE");
  const bool chosen = load != nullptr && load[0] != '\0';
  if (chosen) {
    std::snprintf(pending, sizeof(pending), "%s", load);
  }
  RunSource from;
  if (chosen || portWarpPending(pending, sizeof(pending))) {
    bool known = false;
    if (idIn(pending, &known) != id || !known) {
      std::printf("[s5] next_run.txt dropped: this start loads another file's save\n");
      return;
    }
  } else {
    from = runSource(text, id, slot, asked);
    if (from.gone) {
      std::printf("[s5] next_run.txt dropped: file %d is another one now\n", slot + 1);
      return;
    }
  }
  if (!rando.empty() && !portRandoFileRun(rando)) {
    std::printf("[s5] next_run.txt: '%s' is not a permalink: the randomizer as the switch has it\n", rando.c_str());
  }
  if (!ap.empty()) {
    sRunAp = ap == "-" ? std::string() : ap;
    sRunApSet = true;
  }
  sRunForId = id;
  sRunMade = true;
  if (from.warp) {
    portWarpRequestSave(from.path.c_str());
  } else if (!from.path.empty()) {
    portWarpRequestResume(from.path.c_str(), slot);
  }
  std::printf("[s5] this start is file %d's (randomizer %s, seed file %s): %s\n", slot + 1,
              rando.empty() ? "as the switch" : rando.c_str(), ap.empty() ? "as set" : ap.c_str(),
              !from.path.empty() ? "it loads at the title"
              : pending[0] != '\0' ? "the save chosen loads"
                                    : "it is picked from the file select");
  std::fflush(stdout);
}

extern "C" const char* portSaveFilesRunApSeed(void) {
  return sRunApSet ? sRunAp.c_str() : nullptr;
}

extern "C" int portSaveFilesRandoAsking(void) {
  return portSettingsUserPath() != nullptr && portSettingsUserPath()[0] != '\0' && !legacyRead().asked &&
                 deviceRando() != "-"
             ? 1
             : 0;
}

extern "C" int portSaveFilesRandoAnswer(int file) {
  std::string id;
  if (file >= 0 && file <= 3) {
    // (the running game's card, or before it has read it the card file itself)
    const char* live = portCardSlotExtra(file);
    id = live != nullptr && live[0] != '\0' ? lineOf(live, "id") : cardIds(readAll(cardPath()))[static_cast<size_t>(file)];
    if (!validId(id)) {
      return 0; // (no file from before there: it gets its id at its next save)
    }
  }
  const std::string link = deviceRando();
  legacyWrite(id, link);
  if (PortRandoSettings* s = portRandoSettings(portSettingsUserPath()); s != nullptr && link != "-") {
    s->enabled = 0; // (the switch is for new files now: the file named keeps the randomizer it had)
    portRandoSaveSettings();
  }
  std::printf("[s5] the randomizer file from before: %s (%s); the Randomizer switch is off for new files\n",
              id.empty() ? "none" : id.c_str(), link.c_str());
  std::fflush(stdout);
  return 1;
}
