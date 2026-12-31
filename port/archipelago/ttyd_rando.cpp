// The built-in randomizer (port/archipelago/ttyd_rando.h): its settings, the
// seed generated at start, the spoiler log.
#include "ttyd_rando.h"
#include "daily_day.h"
#include "rando_defaults.h"
#include "rando_link.h"
#include "rando_gen.h"
#include "rando_options.h"
#include "rando_plan_block.h"

#include "port/battlex.h"
#include "port/cardsave_pc.h"
#include "port/json.h"
#include "port/mods.h"
#include "port/online.h"
#include "port/open_world.h"
#include "port/party.h"
#include "port/pm64.h"
#include "port/rando_seeds.h"
#include "port/replay.h"
#include "port/sound_shuffle.h"
#include "port/spm.h"
#include "port/sticker_star.h"
#include "port/tr.h"

#include <SDL3/SDL.h>
#include "../settings/file_util.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <iterator>
#include <map>
#include <string>

using port_json::Json;

namespace {

constexpr PortRandoSettings kDefaults = ttyd_rando::defaultSettings();

// What makes the game, as bits (a permalink's and a preset's): badges 0, items
// 1, Star Pieces 2, Shine Sprites 3, key items 4, open world 5, goal 6-8, logic
// level 9-10, tricks 11-18, shops 19, troubles 20, mystery 21, music 22,
// sounds 23, gates 24, room doors 25, ways between areas 26, rides 27, Paper Mario 64 partners 28, the Shine
// Sprite hunt 29-31 (its steps of PORT_RANDO_SHINES_PER_STEP), partner moves 32 (a ninth digit), more finds
// 33-42 (rando_gen.h's Find bits) and the badge maker's slots among them 43-50 (up to a thirteenth).
// With none of a new kind on, the code is the one it always was.
unsigned designsNow() {
  unsigned mask = 0;
  for (int i = 0; i < PORT_BADGE_CUSTOM_COUNT; i++) {
    short grants[PORT_BADGE_GRANTS];
    int icon = 0;
    if (portBadgeMakerGet(i, grants, &icon)) mask |= 1u << i;
  }
  return mask;
}
unsigned designsOf(const PortRandoSettings& s) {
  if (!(unsigned(s.finds) & ttyd_rando::kFindDesigns)) return 0;
  return (s.designs & PORT_RANDO_DESIGNS_SET) ? unsigned(s.designs) & 0xFFu : designsNow();
}
uint64_t codeOf(const PortRandoSettings& s) {
  return uint64_t(s.badges != 0) | uint64_t(s.items != 0) << 1 | uint64_t(s.starPieces != 0) << 2 |
         uint64_t(s.shineSprites != 0) << 3 | uint64_t(s.keyItems != 0) << 4 | uint64_t(s.openWorld != 0) << 5 |
         uint64_t(s.openGoal & 7) << 6 | uint64_t(s.logicLevel & 3) << 9 | uint64_t(s.tricks & 0xFF) << 11 |
         uint64_t(s.shops != 0) << 19 | uint64_t(s.troubles != 0) << 20 | uint64_t(s.mystery != 0) << 21 |
         uint64_t(s.music != 0) << 22 | uint64_t(s.sounds != 0) << 23 | uint64_t(s.gates != 0) << 24 |
         uint64_t(s.rooms != 0) << 25 | uint64_t(s.mixWays != 0) << 26 | uint64_t(s.transports != 0) << 27 |
         uint64_t(s.pm64 != 0) << 28 | uint64_t(s.shineGoal & 7) << 29 | uint64_t(s.moves != 0) << 32 |
         uint64_t(unsigned(s.finds) & ttyd_rando::kFindAll) << 33 | uint64_t(designsOf(s)) << 43 |
         (s.commonBlocks == 1 && !s.openWorld ? ttyd_rando::kLinkCommon : 0);
}
// a preset's: the same, and the common blocks turned off by the player told from a preset from before them
constexpr uint64_t kPresetNoCommon = uint64_t(1) << 52;
uint64_t presetCodeOf(const PortRandoSettings& s) {
  return codeOf(s) | (s.commonBlocks == 0 && !s.openWorld ? kPresetNoCommon : 0);
}

void applyCode(PortRandoSettings& s, uint64_t c) {
  s.badges = c & 1;
  s.items = c >> 1 & 1;
  s.starPieces = c >> 2 & 1;
  s.shineSprites = c >> 3 & 1;
  s.keyItems = c >> 4 & 1;
  s.openWorld = c >> 5 & 1;
  s.openGoal = c >> 6 & 7;
  s.logicLevel = (c >> 9 & 3) > 2 ? 0 : c >> 9 & 3;
  s.tricks = c >> 11 & 0xFF;
  s.shops = c >> 19 & 1;
  s.troubles = c >> 20 & 1;
  s.mystery = c >> 21 & 1;
  s.music = c >> 22 & 1;
  s.sounds = c >> 23 & 1;
  s.gates = c >> 24 & 1;
  s.rooms = c >> 25 & 1;
  s.mixWays = c >> 26 & 1;
  s.transports = c >> 27 & 1;
  s.pm64 = c >> 28 & 1;
  s.shineGoal = int(c >> 29 & 7);
  s.moves = int(c >> 32 & 1);
  s.finds = int(c >> 33 & ttyd_rando::kFindAll);
  s.designs = (s.finds & int(ttyd_rando::kFindDesigns)) ? PORT_RANDO_DESIGNS_SET | int(c >> 43 & 0xFF) : 0;
  // (the open world has them always, so its code says nothing: on, for when it's turned off)
  s.commonBlocks = s.openWorld || (c & ttyd_rando::kLinkCommon) ? 1 : (c & kPresetNoCommon) ? 0 : PORT_RANDO_COMMON_OLD;
}

// the settings and their seed as a permalink (rando_link.h)
std::string linkOf(const PortRandoSettings& s) { return ttyd_rando::linkText(s.logic, codeOf(s), s.seed); }

// The built-in presets: a name, a line, and their settings as above
struct Preset {
  std::string name, note;
  uint64_t code;
  bool builtIn;
};
const Preset kBuiltIn[] = {
    {"Casual", "The game's own story: badges, items, Star Pieces and Shine Sprites move.", 0x0F | ttyd_rando::kLinkCommon,
     true},
    {"Open world", "Paper Cut's open world, every chapter in any order, all seven stars, glitchless.", 0x0F | 1u << 5,
     true},
    {"Short open world", "Paper Cut's open world with a goal of three Crystal Stars.", 0x0F | 1u << 5 | 3u << 6, true},
    {"Shine Sprite hunt", "Paper Cut's open world with a goal of 20 Shine Sprites instead of Crystal Stars.",
     0x0F | 1u << 5 | 4u << 29, true},
    {"Speedrunner", "The open world with every trick counted on and shops shuffled.",
     0x0F | 1u << 5 | 1u << 9 | 0xFFu << 11 | 1u << 19, true},
    {"Chaos", "The open world with no logic, its pipes shuffled, shops and troubles too, mystery items, the music "
              "and sounds shuffled.",
     0x0F | 1u << 5 | 2u << 9 | 1u << 19 | 1u << 20 | 1u << 21 | 1u << 22 | 1u << 23 | 1u << 24, true},
};
std::vector<Preset> sPresets; // the player's (randomizer.json's "presets")
std::string sPermalink;

// The sound editor's replacements (<user>/sound_editor.json: {"music": {from: to}, "sounds": {...}})
std::vector<std::pair<std::string, std::string>> sEdits[2];
bool sEditsRead = false;

void applySound(); // (below: the shuffle from the settings, the editor's choices)
PortRandoSettings sSettings = kDefaults;
std::string sUserPath;
bool sRead = false;
std::string sActive; // this run's
std::string sCheck;
bool sForRun = false; // the session's settings (online, a replay): never saved
bool sBooted = false; // portApInit has run: the classic randomizer applied (or not)
std::string sRunText; // the settings it applied at start-up, as text ("" none)
bool sRunMystery = false; // this run's places show their items as a Mystery
// a save file's own randomizer for this start (portRandoFileRun): what the run applies, over randomizer.json, which
// stays the player's (the Randomizer page, new files, files from before)
bool sFileRun = false;
PortRandoSettings sFileRunSettings = kDefaults;

std::string settingsFile() { return sUserPath + "/randomizer.json"; }

// Plan your own (rando_gen.h's plans): <user>/randomizer/plans/<id>.txt, a plan's text, kept by its id, so a seed
// that names one ("<text>~<id>": the settings', an open-world file's stamp, a session's) finds it again
std::string planFile(const std::string& id) { return sUserPath + "/randomizer/plans/" + id + ".txt"; }

std::map<std::string, ttyd_rando::Plan> sPlans; // (those kept since the start: a full disk doesn't lose them now)

bool planLookup(const std::string& id, ttyd_rando::Plan& out) {
  if (const auto at = sPlans.find(id); at != sPlans.end()) {
    out = at->second;
    return true;
  }
  if (sUserPath.empty()) return false;
  size_t size = 0;
  void* data = SDL_LoadFile(planFile(id).c_str(), &size);
  if (data == nullptr) return false;
  std::string text(static_cast<char*>(data), size);
  SDL_free(data);
  while (!text.empty() && std::isspace(static_cast<unsigned char>(text.back()))) text.pop_back();
  return ttyd_rando::planFromText(text, out) && !out.empty() && ttyd_rando::planId(out) == id;
}

void planKeep(const ttyd_rando::Plan& plan) {
  if (plan.empty()) return;
  sPlans[ttyd_rando::planId(plan)] = plan;
  ttyd_rando::gPlansKept++;
  if (sUserPath.empty()) return;
  SDL_CreateDirectory((sUserPath + "/randomizer/plans").c_str());
  const std::string text = ttyd_rando::planText(plan) + "\n";
  portfile::writeAll(planFile(ttyd_rando::planId(plan)), text.data(), text.size());
}

const bool sPlanLookupSet = [] {
  ttyd_rando::setPlanLookup(planLookup);
  return true;
}();

// run: a session's or a replay's settings, to be played as they were made
void parseSettings(const std::vector<uint8_t>& bytes, const std::string& from, bool run) {
  Json j;
  std::string why;
  if (!port_json::parseJson(bytes, j, why)) {
    SDL_Log("randomizer: %s: %s", from.c_str(), why.c_str());
    return;
  }
  auto flag = [&](const char* key, int& out) {
    if (const Json* v = j.get(key)) out = v->type == Json::Bool ? int(v->b) : v->type == Json::Number ? int(v->n != 0) : out;
  };
  flag("enabled", sSettings.enabled);
  flag("badges", sSettings.badges);
  flag("items", sSettings.items);
  flag("star_pieces", sSettings.starPieces);
  flag("shine_sprites", sSettings.shineSprites);
  flag("key_items", sSettings.keyItems);
  flag("spoiler", sSettings.spoiler);
  flag("open_world", sSettings.openWorld);
  if (const Json* v = j.get("open_goal")) {
    if (v->type == Json::Number && v->n >= 0 && v->n <= 7) sSettings.openGoal = int(v->n);
  }
  if (const Json* v = j.get("shine_goal")) {
    if (v->type == Json::Number && v->n >= 0 && v->n <= PORT_RANDO_SHINE_STEPS) sSettings.shineGoal = int(v->n);
  }
  if (const Json* v = j.get("logic_level")) {
    if (v->type == Json::Number && v->n >= 0 && v->n <= 2) sSettings.logicLevel = int(v->n);
  }
  if (const Json* v = j.get("tricks")) {
    if (v->type == Json::Number && v->n >= 0 && v->n <= 255) sSettings.tricks = int(v->n);
  }
  flag("shops", sSettings.shops);
  flag("troubles", sSettings.troubles);
  flag("mystery", sSettings.mystery);
  flag("music", sSettings.music);
  flag("sounds", sSettings.sounds);
  flag("gates", sSettings.gates);
  flag("rooms", sSettings.rooms);
  flag("mix_ways", sSettings.mixWays);
  flag("transports", sSettings.transports);
  flag("pm64_partners", sSettings.pm64);
  flag("partner_moves", sSettings.moves);
  if (const Json* v = j.get("finds")) {
    if (v->type == Json::Number && v->n >= 0 && v->n <= double(unsigned(ttyd_rando::kFindAll))) sSettings.finds = int(v->n);
  }
  if (const Json* v = j.get("designs")) {
    if (v->type == Json::Number && v->n >= 0 && v->n < 2 * PORT_RANDO_DESIGNS_SET) sSettings.designs = int(v->n);
  }
  std::snprintf(sSettings.seed, sizeof(sSettings.seed), "%s", j.str("seed").c_str());
  // the seed's logic: none named is 0.7.0's or older (that version's randomizer.json, replay or session), its open
  // world's places kept as then
  if (const Json* v = j.get("logic")) {
    if (v->type == Json::Number) sSettings.logic = ttyd_rando::settingsLogic(v->n, run);
  } else if (sSettings.openWorld && sSettings.seed[0] != '\0') {
    sSettings.logic = ttyd_rando::kLinkOldLogic;
  }
  // the common blocks: not named is from before 0.7.2 (or such a seed kept since): its places stay as they were made
  if (j.get("common_blocks") != nullptr) {
    flag("common_blocks", sSettings.commonBlocks);
  } else if (!sSettings.openWorld && sSettings.seed[0] != '\0') {
    sSettings.commonBlocks = PORT_RANDO_COMMON_OLD;
  }
  // a plan the settings carry (a session's, a replay's: its text with them): kept here, so the seed finds it
  ttyd_rando::Plan plan;
  const std::string planText = j.str("plan");
  if (!planText.empty() && ttyd_rando::planFromText(planText, plan) && !plan.empty() &&
      ttyd_rando::planId(plan) == ttyd_rando::planSeedId(sSettings.seed)) {
    planKeep(plan);
  }
}

// the player's presets in randomizer.json ({"presets": {name: settings bits}})
void parsePresets(const std::vector<uint8_t>& bytes) {
  Json j;
  std::string why;
  if (!port_json::parseJson(bytes, j, why)) return;
  const Json* p = j.get("presets");
  if (p == nullptr || p->type != Json::Object) return;
  for (const auto& [name, v] : p->fields) {
    if (v.type != Json::Number || name.empty()) continue;
    const Preset his{name, "", uint64_t(v.n) & (ttyd_rando::kLinkCodeBits | kPresetNoCommon), false};
    const auto named = [&](const std::string& n) {
      return std::find_if(sPresets.begin(), sPresets.end(), [&](const Preset& p) { return p.name == n; });
    };
    if (const auto mine = named(name); mine != sPresets.end()) {
      if (mine->code == his.code) continue;
      std::string free = name; // (made meanwhile under the name of one in the file: both stay)
      for (int k = 2; named(free) != sPresets.end(); k++) free = name + " " + std::to_string(k);
      mine->name = free;
    }
    sPresets.push_back(his);
  }
}

std::string fileTextOf(const PortRandoSettings& s);

std::string sKeptBad[2]; // randomizer.json's and sound_editor.json's as they were, damaged: what they are called now

// text parses? If not (a hand edit gone wrong), it is kept beside the file, and the page says so: the defaults go over it
bool wellFormed(const std::string& path, const std::string& text, Json& j, int which) {
  std::string why;
  if (port_json::parseJson(std::vector<uint8_t>(text.begin(), text.end()), j, why)) return true;
  sKeptBad[which] = portfile::keepBad(path, text);
  SDL_Log("randomizer: %s: %s; kept as %s", path.c_str(), why.c_str(),
          sKeptBad[which].empty() ? "nothing" : sKeptBad[which].c_str());
  if (!sKeptBad[which].empty()) SDL_RemovePath(path.c_str()); // (told once)
  return false;
}

// (one that is there and can't be read now, held by another program, is asked for again, and nothing goes over it until
// then: the settings are the defaults meanwhile. A preset made meanwhile stays)
void readSettings() {
  if (sRead || sUserPath.empty()) return;
  const bool held = portKeptHeld(settingsFile().c_str()) != 0;
  const std::string text = portfile::readKept(settingsFile(), sRead);
  if (!sRead || text.empty()) return;
  const std::vector<uint8_t> bytes(text.begin(), text.end());
  if (!held) sPresets.clear(); // (read again after a session or a replay: the file's own, and nothing to write)
  const bool late = !sPresets.empty();
  if (Json j; wellFormed(settingsFile(), text, j, 0)) {
    parseSettings(bytes, settingsFile(), false);
    parsePresets(bytes);
  }
  if (late && !sForRun) {
    const std::string now = fileTextOf(sSettings);
    portfile::writeAll(settingsFile(), now.data(), now.size());
  }
}

Json jsonOf(const PortRandoSettings& s) {
  Json j = port_json::object({{"enabled", port_json::boolean(s.enabled != 0)},
                                    {"seed", port_json::string(s.seed)},
                                    {"logic", port_json::number(s.logic)},
                                    {"badges", port_json::boolean(s.badges != 0)},
                                    {"items", port_json::boolean(s.items != 0)},
                                    {"star_pieces", port_json::boolean(s.starPieces != 0)},
                                    {"shine_sprites", port_json::boolean(s.shineSprites != 0)},
                                    {"key_items", port_json::boolean(s.keyItems != 0)},
                                    {"spoiler", port_json::boolean(s.spoiler != 0)},
                                    {"open_world", port_json::boolean(s.openWorld != 0)},
                                    {"open_goal", port_json::number(s.openGoal)},
                                    {"shine_goal", port_json::number(s.shineGoal)},
                                    {"logic_level", port_json::number(s.logicLevel)},
                                    {"tricks", port_json::number(s.tricks)},
                                    {"shops", port_json::boolean(s.shops != 0)},
                                    {"troubles", port_json::boolean(s.troubles != 0)},
                                    {"mystery", port_json::boolean(s.mystery != 0)},
                                    {"music", port_json::boolean(s.music != 0)},
                                    {"sounds", port_json::boolean(s.sounds != 0)},
                                    {"gates", port_json::boolean(s.gates != 0)},
                                    {"rooms", port_json::boolean(s.rooms != 0)},
                                    {"mix_ways", port_json::boolean(s.mixWays != 0)},
                                    {"transports", port_json::boolean(s.transports != 0)},
                                    {"pm64_partners", port_json::boolean(s.pm64 != 0)},
                                    {"partner_moves", port_json::boolean(s.moves != 0)},
                                    {"finds", port_json::number(s.finds)},
                                    {"designs", port_json::number(s.designs)}});
  if (s.commonBlocks != PORT_RANDO_COMMON_OLD) j.fields.push_back({"common_blocks", port_json::boolean(s.commonBlocks != 0)});
  return j;
}

// (online's setup and a replay's: the settings that make the game, no presets; a planned seed's plan with them,
// so the other side and the playback have it)
std::string textOf(PortRandoSettings s) {
  // (the badge designs as they are here: the other side's own badge maker is another)
  if (s.finds & int(ttyd_rando::kFindDesigns)) s.designs = PORT_RANDO_DESIGNS_SET | int(designsOf(s));
  Json j = jsonOf(s);
  ttyd_rando::Plan plan;
  const std::string id = ttyd_rando::planSeedId(s.seed);
  if (!id.empty() && planLookup(id, plan)) j.fields.push_back({"plan", port_json::string(ttyd_rando::planText(plan))});
  return port_json::dump(j);
}

// randomizer.json: the settings and the player's presets
std::string fileTextOf(const PortRandoSettings& s) {
  Json j = jsonOf(s);
  std::vector<port_json::JsonField> presets;
  for (const Preset& p : sPresets) presets.push_back({p.name, port_json::number(double(p.code))});
  j.fields.push_back({"presets", port_json::object(presets)});
  return port_json::dump(j);
}

ttyd_rando::Options optionsOf(const PortRandoSettings& s) {
  return ttyd_rando::optionsFor(s, designsOf(s), portRandoApWorldSupported() != 0);
}

std::string lower(std::string s) {
  for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
  return s;
}

// <user>/randomizer/spoiler_<seed>.txt
std::string writeSpoiler(const std::string& seed, const std::string& text) {
  const std::string dir = sUserPath + "/randomizer";
  SDL_CreateDirectory(dir.c_str());
  std::string safe;
  for (char c : seed) safe += std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_' ? c : '_';
  const std::string path = dir + "/spoiler_" + (safe.empty() ? "seed" : safe) + ".txt";
  std::string out = "Permalink: " + std::string(portRandoPermalink()) + "\n" + text;
  out += "\nGame: " + std::string(PORT_GAME_ID) + "\n";
  if (!portfile::writeAll(path, out)) {
    SDL_Log("randomizer: can't write %s: %s", path.c_str(), SDL_GetError());
    return "";
  }
  return path;
}

std::string editsFile() { return sUserPath + "/sound_editor.json"; }

void saveEdits();

// (as readSettings: what was set meanwhile stays)
void readEdits() {
  if (sEditsRead || sUserPath.empty()) return;
  const std::string text = portfile::readKept(editsFile(), sEditsRead);
  if (!sEditsRead || text.empty()) return;
  const bool late = !sEdits[0].empty() || !sEdits[1].empty();
  Json j;
  if (!wellFormed(editsFile(), text, j, 1)) j = Json(); // (nothing of its: what was set meanwhile is written all the same)
  const char* const keys[2] = {"music", "sounds"};
  for (int k = 0; k < 2; k++) {
    const Json* m = j.get(keys[k]);
    if (m == nullptr || m->type != Json::Object) continue;
    for (const auto& [from, to] : m->fields) {
      const auto same = [&from = from](const auto& mine) { return mine.first == from; };
      if (to.type == Json::String && !from.empty() && !to.s.empty() &&
          (!late || std::none_of(sEdits[k].begin(), sEdits[k].end(), same)))
        sEdits[k].emplace_back(from, to.s);
    }
  }
  if (late) saveEdits();
}

void saveEdits() {
  if (sUserPath.empty()) return;
  const char* const keys[2] = {"music", "sounds"};
  std::vector<port_json::JsonField> top;
  for (int k = 0; k < 2; k++) {
    std::vector<port_json::JsonField> m;
    for (const auto& [from, to] : sEdits[k]) m.push_back({from, port_json::string(to)});
    top.push_back({keys[k], port_json::object(m)});
  }
  const std::string text = port_json::dump(port_json::object(top));
  if (!portfile::writeAll(editsFile(), text.data(), text.size())) {
    SDL_Log("randomizer: can't write %s: %s", editsFile().c_str(), SDL_GetError());
  }
}

// The music and sound shuffle (the settings': cosmetic, so as they are now,
// never the session's) and the editor's replacements, into the game's tables
void applySound() {
  readEdits();
  const PortRandoSettings& s = sSettings;
  const bool on = s.enabled && (s.music || s.sounds);
  portSoundShuffleSet(on ? ttyd_rando::seedHash(s.seed[0] != '\0' ? s.seed : "sound") | 1ull : 0ull, on && s.music,
                      on && s.sounds);
  portSoundEditorClear();
  for (int k = 0; k < 2; k++) {
    for (const auto& [from, to] : sEdits[k]) portSoundEditorSet(k, from.c_str(), to.c_str());
  }
}

} // namespace

extern "C" {

// Every version: the apworld's places are the US disc's, and ttyd_ap_data.h has
// the JP and PAL discs' too (the few that differ there are left out).
int portRandoSupported(void) { return 1; }

// The TTYD AP mod's open world: the mod and its messages are the US version's.
int portRandoApWorldSupported(void) { return std::strcmp(PORT_GAME_ID, "G8ME01") == 0; }

PortRandoSettings* portRandoSettings(const char* userPath) {
  if (sUserPath.empty() && userPath != nullptr) sUserPath = userPath;
  readSettings();
  return &sSettings;
}

const char* portRandoKeptBad(int edits) { return sKeptBad[edits != 0].c_str(); }

int portRandoSettingsUnread(void) {
  readSettings();
  return !sRead && !sUserPath.empty();
}

int portRandoSaveSettings(void) {
  if (sUserPath.empty() || sForRun) return 1; // (the session's settings: never this player's file)
  const std::string text = fileTextOf(sSettings);
  const bool written = portfile::writeAll(settingsFile(), text.data(), text.size());
  if (!written) {
    SDL_Log("randomizer: can't write %s: %s", settingsFile().c_str(), SDL_GetError());
  }
  if (sBooted) applySound(); // (cosmetic: at once)
  return written ? 1 : 0;
}

void portRandoNewSeed(void) {
  if (sForRun) return; // (the session's seed is the host's: a new one here would differ from the other side's)
  const uint64_t entropy = SDL_GetTicksNS() ^ (uint64_t(std::time(nullptr)) << 20) ^ uint64_t(uintptr_t(&sSettings));
  std::snprintf(sSettings.seed, sizeof(sSettings.seed), "%s", ttyd_rando::seedText(entropy).c_str());
  sSettings.designs = 0; // (a seed of this device's: its own badge designs again, not a permalink's)
  ttyd_rando::seedIsNew(sSettings);
  portRandoSaveSettings();
}

int portRandoSeedOld(void) {
  return sSettings.openWorld && sSettings.seed[0] != '\0' && sSettings.logic < ttyd_rando::Options::kPcLogicVersion;
}

const char* portRandoCheck(void) {
  const ttyd_rando::Result r = ttyd_rando::generate(optionsOf(sSettings));
  if (!r.ok) {
    sCheck = "Can't: " + r.error;
  } else {
    sCheck = std::to_string(r.shuffled) + " locations take part, " + std::to_string(r.moved) + " items moved";
    if (r.attempts > 1) sCheck += " (" + std::to_string(r.attempts) + " tries)";
    if (r.finds > 0) sCheck += ", " + std::to_string(r.finds) + " more finds";
    if (r.findsLeft > 0) sCheck += " (" + std::to_string(r.findsLeft) + " had no place left)";
  }
  return sCheck.c_str();
}

const char* portRandoMissing(void) {
  static std::string sMissing;
  const unsigned finds = unsigned(sSettings.finds);
  sMissing.clear();
  const auto add = [](const char* name) { sMissing += (sMissing.empty() ? "" : ", ") + std::string(name); };
  if ((sSettings.pm64 || (finds & (ttyd_rando::kFindPm64 | ttyd_rando::kFindPm64Badges))) && portPm64Linked() == PM64_NONE)
    add("Paper Mario 64");
  if ((finds & ttyd_rando::kFindPixls) && !portSpmLinked()) add("Super Paper Mario");
  if ((finds & ttyd_rando::kFindKersti) && !portSsLinked()) add("Paper Mario: Sticker Star");
  if (designsOf(sSettings) & ~designsNow()) add(portTr("Your badges"));
  return sMissing.empty() ? nullptr : sMissing.c_str();
}

const char* portRandoActive(void) { return sActive.c_str(); }

const char* portRandoPermalink(void) {
  sPermalink = linkOf(sSettings);
  return sPermalink.c_str();
}

const char* portRandoApplyPermalink(const char* text) {
  std::string t = text != nullptr ? text : "";
  while (!t.empty() && std::isspace(static_cast<unsigned char>(t.back()))) t.pop_back();
  while (!t.empty() && std::isspace(static_cast<unsigned char>(t.front()))) t.erase(t.begin());
  ttyd_rando::Link link;
  if (const char* why = ttyd_rando::linkParse(t, link)) return why;
  if (ttyd_rando::linkInSeed(link.seed)) return "Those are two permalinks: paste one of them alone.";
  if (link.seed.size() >= sizeof(sSettings.seed)) return "Not a permalink: its seed is too long.";
  if (sForRun) return "The session's settings can't be changed here.";
  applyCode(sSettings, link.code);
  sSettings.logic = link.logic;
  std::snprintf(sSettings.seed, sizeof(sSettings.seed), "%s", link.seed.c_str());
  sCheck.clear();
  portRandoSaveSettings();
  return nullptr;
}

const char* portRandoPlanCode(void) {
  static std::string sCode;
  ttyd_rando::Plan plan;
  const std::string id = ttyd_rando::planSeedId(sSettings.seed);
  sCode = !id.empty() && planLookup(id, plan) ? std::string(portRandoPermalink()) + "|" + ttyd_rando::planText(plan)
                                               : std::string();
  return sCode.c_str();
}

// A save file's plan, in its block (port/include/port/open_world.h; written and read in cardsave_pc.c)
static std::string planNamed(const char* seed) { // (a seed's text, or a permalink; to its line's end)
  std::string t = seed != nullptr ? seed : "";
  t = t.substr(0, t.find_first_of("\r\n"));
  ttyd_rando::Link link;
  return ttyd_rando::planSeedId(ttyd_rando::linkParse(t, link) == nullptr ? link.seed : t);
}

int portRandoPlanHere(const char* seed) {
  ttyd_rando::Plan plan;
  const std::string id = planNamed(seed);
  return id.empty() || planLookup(id, plan);
}

// (gPortCardPlanSave: a copy's is the plan of the file it came from; one last saved by an older version has none in its
// block, but this device may have it)
static void planSave(char* block, int cap, const char* old, int copy, int from) {
  const std::string text = block;
  const char* run = std::strstr(copy && old != nullptr ? old : block, "\nrun.rando=");
  const std::string id = planNamed(copy && from >= 0 ? portOpenSlotSeed(from)
                                   : !copy && portOpenOn() ? portOpenFileSeed()
                                   : run != nullptr ? run + 11 : "");
  ttyd_rando::Plan plan;
  const bool had = ttyd_rando::planOfBlock(old != nullptr ? old : "", plan);
  if (text.empty() || text.back() != '\n' ||
      !((had && (copy || ttyd_rando::planId(plan) == id)) || (!id.empty() && planLookup(id, plan)))) {
    return;
  }
  const std::string line = ttyd_rando::planBlockLine(plan);
  if (text.size() + line.size() < size_t(cap)) {
    std::memcpy(block + text.size(), line.c_str(), line.size() + 1);
  } else {
    std::printf("[rando] the file's plan (%zu places) has no room in its save: another device asks for its plan code\n",
                plan.size());
    std::fflush(stdout);
  }
}

void portRandoPlanTake(const char* block) {
  ttyd_rando::Plan plan, here;
  if (block == nullptr || !ttyd_rando::planOfBlock(block, plan)) return;
  const std::string id = ttyd_rando::planId(plan);
  if (planLookup(id, here)) return;
  planKeep(plan);
  std::printf("[rando] the file's plan %s (%zu places) taken from its save\n", id.c_str(), plan.size());
  std::fflush(stdout);
}

static const bool sCardPlan = [] {
  gPortCardPlanSave = planSave;
  gPortCardPlanLoaded = portRandoPlanTake;
  return true;
}();

const char* portRandoApplyPlanCode(const char* text) {
  std::string t = text != nullptr ? text : "";
  while (!t.empty() && std::isspace(static_cast<unsigned char>(t.back()))) t.pop_back();
  while (!t.empty() && std::isspace(static_cast<unsigned char>(t.front()))) t.erase(t.begin());
  const size_t bar = t.find('|');
  ttyd_rando::Plan plan;
  if (bar == std::string::npos || !ttyd_rando::planFromText(t.substr(bar + 1), plan) || plan.empty()) {
    return "Not a plan code (a permalink, a |, then the plan).";
  }
  if (ttyd_rando::planSeedId(t.substr(0, bar)) != ttyd_rando::planId(plan)) {
    return "Not a plan code: its seed and its plan don't belong together.";
  }
  if (sForRun) return "The session's settings can't be changed here.";
  const std::string id = ttyd_rando::planId(plan);
  if (!portRandoPlanHere(("~" + id).c_str())) {
    for (int slot = -1; slot < 4; slot++) {
      if (planNamed(slot < 0 ? portOpenFileSeed() : portOpenSlotSeed(slot)) != id) continue;
      // (the plan a file waited for, the one in play (a co-op guest's: the host's file) or one on the card, which the
      // game asks for: that alone. The settings for new files stay the player's; the same code pasted again takes its
      // seed and settings too)
      planKeep(plan);
      std::printf("[rando] a file's plan %s taken from its code (file %d); the settings stay\n", id.c_str(), slot + 1);
      std::fflush(stdout);
      return nullptr;
    }
  }
  planKeep(plan);
  return portRandoApplyPermalink(t.substr(0, bar).c_str());
}

int portRandoPresetCount(void) { return int(std::size(kBuiltIn) + sPresets.size()); }

static const Preset* presetAt(int i) {
  if (i < 0) return nullptr;
  if (size_t(i) < std::size(kBuiltIn)) return &kBuiltIn[i];
  i -= int(std::size(kBuiltIn));
  return size_t(i) < sPresets.size() ? &sPresets[size_t(i)] : nullptr;
}

const char* portRandoPresetName(int i) {
  const Preset* p = presetAt(i);
  return p != nullptr ? p->name.c_str() : "";
}

const char* portRandoPresetNote(int i) {
  const Preset* p = presetAt(i);
  return p != nullptr ? p->note.c_str() : "";
}

int portRandoPresetBuiltIn(int i) {
  const Preset* p = presetAt(i);
  return p != nullptr && p->builtIn ? 1 : 0;
}

void portRandoApplyPreset(int i) {
  const Preset* p = presetAt(i);
  if (p == nullptr || sForRun) return;
  applyCode(sSettings, p->code);
  sSettings.logic = ttyd_rando::Options::kPcLogicVersion;
  if (sSettings.seed[0] == '\0') ttyd_rando::seedIsNew(sSettings); // (else the seed kept is as it was)
  sCheck.clear();
  portRandoSaveSettings();
}

void portRandoSavePreset(const char* name) {
  if (name == nullptr || name[0] == '\0') return;
  const uint64_t code = presetCodeOf(sSettings);
  for (Preset& p : sPresets) {
    if (p.name == name) {
      p.code = code;
      portRandoSaveSettings();
      return;
    }
  }
  sPresets.push_back({name, "", code, false});
  portRandoSaveSettings();
}

void portRandoDeletePreset(int i) {
  const int k = i - int(std::size(kBuiltIn));
  if (k < 0 || size_t(k) >= sPresets.size()) return;
  sPresets.erase(sPresets.begin() + k);
  portRandoSaveSettings();
}

int portRandoRunMystery(void) { return sRunMystery ? 1 : 0; }

// The new open-world file's rules (port/open_world.h), as the settings have them
void portOpenArmRules(PortOpenRules* out) {
  const ttyd_rando::Options o = optionsOf(sSettings);
  out->level = unsigned(o.logicLevel);
  out->tricks = o.tricks;
  out->extra = o.extra;
  out->entrances = o.entrances;
  out->finds = o.finds;
  out->designs = o.designs;
  out->logic = unsigned(o.pcLogic);
}

// A new file, with Paper Cut's open world on: the file takes the settings'
// seed (a new one when it is empty, kept), checked and its spoiler written.
int portOpenArmNewFile(char* seed, int seedMax, unsigned* pools, int* goal) {
  const PortRandoSettings& s = sSettings;
  if (!sRead || !s.enabled || !s.openWorld || !portRandoSupported()) return 0;
  if (portReplayActive() && !sForRun) {
    // this player's own randomizer.json, which the replay doesn't have (a replay from before
    // replays kept the settings): a new file there is the game's own
    SDL_Log("randomizer: open world: a new file in a replay without the run's settings: not stamped");
    return 0;
  }
  if (s.seed[0] == '\0') portRandoNewSeed();
  const ttyd_rando::Options o = optionsOf(s);
  const ttyd_rando::Result r = ttyd_rando::generate(o);
  if (!r.ok) {
    SDL_Log("randomizer: open world: seed %s: %s", s.seed, r.error.c_str());
    sActive = std::string("seed ") + s.seed + " could not be made: " + r.error;
    return -1;
  }
  std::snprintf(seed, size_t(seedMax), "%s", s.seed);
  *pools = o.pools;
  *goal = ttyd_rando::stampGoal(s, o);
  sActive = std::string("the new file: seed ") + seed + ", Paper Cut's open world (" + ttyd_rando::poolsText(o.pools | ttyd_rando::kKeyItems) +
            "), " + std::to_string(r.moved) + " items moved";
  if (s.spoiler) {
    const std::string path = writeSpoiler(seed, r.spoiler);
    if (!path.empty()) sActive += "; spoiler log: " + path;
  }
  SDL_Log("randomizer: %s", sActive.c_str());
  return 1;
}

// The daily seed's file (daily_day.h)
int portDailySeedDate(const char* seed) { return ttyd_rando::daySeedDate(seed != nullptr ? seed : ""); }

int portDailyStampIs(int date, unsigned pools, int goal, const PortOpenRules* rules) {
  return ttyd_rando::dayStampIs(ttyd_rando::dayOf(date), pools, goal, *rules) ? 1 : 0;
}

int portOpenArmOtherDay(void) {
  const int date = ttyd_rando::daySeedDate(sSettings.seed);
  if (date == 0) return 0;
  const char* other = ttyd_rando::dayOther(ttyd_rando::dayOf(date), sSettings, true);
  if (other == nullptr) other = portDailyRulesOther(date);
  if (other == nullptr) return 0;
  SDL_Log("randomizer: %s: %s isn't as the day has it, so the file doesn't count for it", sSettings.seed, other);
  return 1;
}

int portRandoShared(void) { return sForRun ? 1 : 0; }

void portRandoBoot(void) { sBooted = true; }

void portRandoApplySound(const char* userPath) {
  portRandoSettings(userPath);
  applySound();
}

int portRandoSoundEditCount(int sfx) {
  readEdits();
  return int(sEdits[sfx != 0].size());
}

const char* portRandoSoundEditFrom(int sfx, int i) {
  const auto& e = sEdits[sfx != 0];
  return i >= 0 && size_t(i) < e.size() ? e[size_t(i)].first.c_str() : "";
}

const char* portRandoSoundEditTo(int sfx, int i) {
  const auto& e = sEdits[sfx != 0];
  return i >= 0 && size_t(i) < e.size() ? e[size_t(i)].second.c_str() : "";
}

void portRandoSoundEditSet(int sfx, const char* from, const char* to) {
  readEdits();
  if (from == nullptr || from[0] == '\0') return;
  auto& e = sEdits[sfx != 0];
  e.erase(std::remove_if(e.begin(), e.end(), [&](const auto& p) { return p.first == from; }), e.end());
  if (to != nullptr && to[0] != '\0') e.emplace_back(from, to);
  saveEdits();
  applySound();
}

int portRandoApModFound(void) {
  for (int i = 0; i < portModsCount(); i++) {
    const PortModInfo* m = portModsGet(i);
    if (m == nullptr || !m->enabled || m->code == PORT_MOD_CODE_NONE) continue;
    const std::string id = lower(m->id ? m->id : "") + " " + lower(m->name ? m->name : "");
    if (id.find("ttydap") != std::string::npos || id.find("ttyd-ap") != std::string::npos ||
        id.find("ttyd_ap") != std::string::npos || id.find("archipelago") != std::string::npos) {
      return 1;
    }
  }
  return 0;
}

} // extern "C"

namespace {
ttyd_rando::Options sRunOptions; // what this run applied (the tracker's)
std::vector<ttyd_rando::Placement> sRunPlacements;
bool sRunMade = false;
} // namespace

bool portRandoPlanOf(std::vector<std::pair<int64_t, int64_t>>& out) {
  out.clear();
  const std::string id = ttyd_rando::planSeedId(sSettings.seed);
  return !id.empty() && planLookup(id, out);
}

const char* portRandoSetPlan(const std::vector<std::pair<int64_t, int64_t>>& plan) {
  if (sForRun) return "The session's settings can't be changed here.";
  std::string base = ttyd_rando::planSeedBase(sSettings.seed);
  if (!plan.empty()) {
    if (base.empty()) { // (a new seed)
      base = ttyd_rando::seedText(SDL_GetTicksNS() ^ uint64_t(std::time(nullptr)) << 20);
      ttyd_rando::seedIsNew(sSettings);
    }
    base = base.substr(0, sizeof(sSettings.seed) - 10); // (room for "~<id>")
    planKeep(plan);
    std::snprintf(sSettings.seed, sizeof(sSettings.seed), "%s~%s", base.c_str(), ttyd_rando::planId(plan).c_str());
  } else {
    std::snprintf(sSettings.seed, sizeof(sSettings.seed), "%s", base.c_str());
  }
  sCheck.clear();
  portRandoSaveSettings();
  std::printf("[rando] plan: %zu places, seed %s\n", plan.size(), sSettings.seed);
  std::fflush(stdout);
  return nullptr;
}

std::vector<ttyd_rando::Plannable> portRandoPlannable(std::string* why) {
  return ttyd_rando::plannable(optionsOf(sSettings), why);
}

bool portRandoRunSeed(ttyd_rando::Options& options, std::vector<ttyd_rando::Placement>& placements) {
  if (!sRunMade) return false;
  options = sRunOptions;
  placements = sRunPlacements;
  return true;
}

bool portRandoStartRun(const char* userPath, PortRandoRun& out) {
  portRandoSettings(userPath);
  // (a save file's own, when this start is for it: save_files.cpp; never with a session's settings)
  const PortRandoSettings& s = sFileRun && !sForRun ? sFileRunSettings : sSettings;
  if (!s.enabled || s.openWorld) return false; // (Paper Cut's open world is a file's, not a run's: portOpenArmNewFile)
  if (!portRandoSupported()) {
    SDL_Log("randomizer: on in the settings, but its location data is the US version's (this is %s)", PORT_GAME_ID);
    return false;
  }
  if (s.seed[0] == '\0') portRandoNewSeed(); // on with no seed: one now, kept (the player's own only: a file's has one)
  if (&s == &sSettings && (s.finds & int(ttyd_rando::kFindDesigns)) && !(s.designs & PORT_RANDO_DESIGNS_SET)) {
    // (this seed's places are made again at each start: a badge designed later mustn't move them)
    sSettings.designs = PORT_RANDO_DESIGNS_SET | int(designsNow());
    portRandoSaveSettings();
  }
  const ttyd_rando::Options o = optionsOf(s);
  const ttyd_rando::Result r = ttyd_rando::generate(o);
  if (!r.ok) {
    SDL_Log("randomizer: seed %s: %s", s.seed, r.error.c_str());
    sActive = std::string("seed ") + s.seed + " could not be made: " + r.error;
    return false;
  }
  out.seed = s.seed;
  sRunText = textOf(s);
  out.openWorld = o.logic == ttyd_rando::kOpenWorld;
  for (const ttyd_rando::Placement& p : r.placements) out.placements.emplace_back(p.location, p.item);
  out.pm64 = r.pm64;
  out.moves = r.moves;
  out.stock = r.stock;
  out.finds = o.finds;
  sRunOptions = o;
  sRunPlacements = r.placements;
  sRunMade = true;
  sRunMystery = s.mystery != 0;
  sActive = std::string("seed ") + s.seed + ": " + ttyd_rando::poolsText(o.pools | (out.openWorld ? ttyd_rando::kKeyItems : 0u)) +
            (out.openWorld ? " (open world)" : "") + ", " + std::to_string(r.moved) + " items moved";
  std::string spoiler;
  if (s.spoiler) {
    spoiler = writeSpoiler(s.seed, r.spoiler);
    if (!spoiler.empty()) sActive += "; spoiler log: " + spoiler;
  }
  SDL_Log("randomizer: %s", sActive.c_str());
  return true;
}

std::string portRandoSessionText(const char* userPath) {
  portRandoSettings(userPath);
  if (sFileRun && !sForRun && (sFileRunSettings.enabled || !sSettings.openWorld)) {
    return textOf(sFileRunSettings); // (as portRandoStartRun: this start is a save file's. The open world is a new file's)
  }
  if (sSettings.enabled && sSettings.seed[0] == '\0' && !sForRun) {
    portRandoNewSeed(); // (made here once, and kept: every side plays the same seed)
  }
  return textOf(sSettings);
}

std::string portRandoRunText(bool* booted) {
  *booted = sBooted;
  return sRunText;
}

std::string portRandoRunTextOf(const std::string& settingsText) {
  const PortRandoSettings mine = sSettings;
  sSettings = kDefaults;
  parseSettings(std::vector<uint8_t>(settingsText.begin(), settingsText.end()), "the session's settings", true);
  const PortRandoSettings theirs = sSettings;
  sSettings = mine;
  // (as portRandoStartRun: on, not the open world's, on the US version)
  return theirs.enabled && !theirs.openWorld && portRandoSupported() ? textOf(theirs) : std::string();
}

std::string portRandoPermalinkOf(const std::string& settingsText) {
  if (settingsText.empty()) return {};
  const PortRandoSettings mine = sSettings;
  sSettings = kDefaults;
  parseSettings(std::vector<uint8_t>(settingsText.begin(), settingsText.end()), "a run's settings", true);
  const PortRandoSettings theirs = sSettings;
  sSettings = mine;
  if (!theirs.enabled || theirs.openWorld || theirs.seed[0] == '\0') return {};
  return linkOf(theirs);
}

// Seeds you've played (port/include/port/rando_seeds.h): the seed in play as a permalink. An open-world file's
// own stamp and rules (its music and sounds aren't the file's: left off), else the classic randomizer's run.
const char* portRandoPlayedLink(int* open) {
  static std::string out;
  out.clear();
  if (open != nullptr) *open = 0;
  if (portReplayActive()) return out.c_str();
  if (portOpenOn() && !portOpenApFile()) {
    char seed[PORT_OPEN_SEED_MAX] = {};
    unsigned pools = 0;
    int goal = 0, logic = 0;
    PortOpenRules rules{};
    portOpenStampRead(seed, sizeof(seed), &pools, &goal, &logic);
    portOpenRulesRead(&rules);
    if (seed[0] == '\0') return out.c_str();
    PortRandoSettings s = kDefaults;
    s.enabled = 1;
    s.openWorld = 1;
    std::snprintf(s.seed, sizeof(s.seed), "%s", seed);
    s.badges = (pools & ttyd_rando::kBadges) != 0;
    s.items = (pools & ttyd_rando::kItems) != 0;
    s.starPieces = (pools & ttyd_rando::kStarPieces) != 0;
    s.shineSprites = (pools & ttyd_rando::kShineSprites) != 0;
    if (goal & PORT_OPEN_GOAL_SHINES) {
      s.shineGoal = (goal & 0x7F) / PORT_RANDO_SHINES_PER_STEP;
    } else {
      s.openGoal = goal & 7;
    }
    s.logicLevel = int(rules.level) <= 2 ? int(rules.level) : 0;
    s.tricks = int(rules.tricks & 0xFFu);
    s.shops = (rules.extra & PORT_OPEN_X_SHOPS) != 0;
    s.troubles = (rules.extra & PORT_OPEN_X_TROUBLES) != 0;
    s.mystery = (rules.extra & PORT_OPEN_X_MYSTERY) != 0;
    s.moves = (rules.extra & PORT_OPEN_X_MOVES) != 0; // (the partners' moves as items: the shared link keeps them)
    s.gates = (rules.entrances & PORT_OPEN_ENTRANCE_GATES) != 0;
    s.rooms = (rules.entrances & PORT_OPEN_ENTRANCE_ROOMS) != 0;
    s.mixWays = (rules.entrances & PORT_OPEN_ENTRANCE_MIX) != 0;
    s.transports = (rules.entrances & PORT_OPEN_ENTRANCE_TRANSPORTS) != 0;
    s.finds = int(rules.finds);
    s.designs = (rules.finds & ttyd_rando::kFindDesigns) ? PORT_RANDO_DESIGNS_SET | int(rules.designs & 0xFFu) : 0;
    s.logic = logic; // (0 and 1, from before 0.7.0: as 0.7.0's own link, which can't name them)
    out = linkOf(s);
    if (open != nullptr) *open = 1;
    return out.c_str();
  }
  out = portRandoPermalinkOf(sRunText);
  return out.c_str();
}

int portRandoLinkShines(const char* link) {
  std::string text = link != nullptr ? link : "";
  text = text.substr(0, text.find_first_of("\r\n"));
  ttyd_rando::Link read;
  if (ttyd_rando::linkParse(text, read) != nullptr) return 0;
  PortRandoSettings s = kDefaults;
  applyCode(s, read.code);
  return s.shineSprites != 0;
}

bool portRandoFileRun(const std::string& permalink) {
  PortRandoSettings s = kDefaults;
  s.enabled = 0;
  if (!permalink.empty() && permalink != "-") {
    // (as portRandoApplyPermalink reads one)
    ttyd_rando::Link link;
    if (ttyd_rando::linkParse(permalink, link) != nullptr || link.seed.empty() || link.seed.size() >= sizeof(s.seed)) {
      return false;
    }
    applyCode(s, link.code);
    s.logic = link.logic;
    std::snprintf(s.seed, sizeof(s.seed), "%s", link.seed.c_str());
    s.enabled = 1;
  }
  sFileRunSettings = s;
  sFileRun = true;
  return true;
}

void portRandoSettingsForRun(const std::string& text) {
  sSettings = kDefaults;
  if (text.empty()) {
    sForRun = false; // this player's own randomizer.json again
    sRead = false;
    readSettings();
    return;
  }
  sRead = true; // (never this player's file meanwhile)
  sForRun = true;
  parseSettings(std::vector<uint8_t>(text.begin(), text.end()), "the session's settings", true);
}
