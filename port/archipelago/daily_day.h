// The daily seed's day (port/settings/features/daily.cpp, docs/MODES.md): everything it fixes in the randomizer's
// settings, in one table (kDayFields). Setting the day's, telling whether they are the day's still, the player's own
// kept and put back, and a file's stamp all go by it, so none can know a choice the others don't. A field added to
// PortRandoSettings doesn't compile until it has its line here.
#pragma once

#include "rando_defaults.h"
#include "rando_link.h"
#include "rando_options.h"

#include "port/party_rand.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <string>
#include <utility>
#include <vector>

namespace ttyd_rando {

constexpr int kDayRules = 6; // the challenge rules a day draws two of (daily.cpp's kDrawn)

struct Day {
  int date = 0;
  std::string seed;
  int rule[2] = {0, 1};
  bool shines = false;
};

inline Day dayOf(int date) {
  Day d;
  d.date = date;
  char seed[32];
  std::snprintf(seed, sizeof(seed), "DAILY-%08d", date);
  d.seed = seed;
  PortPartyRand r;
  r.s = portPartyRandHash(seed);
  d.rule[0] = portPartyRandBelow(&r, kDayRules);
  d.rule[1] = (d.rule[0] + 1 + portPartyRandBelow(&r, kDayRules - 1)) % kDayRules;
  d.shines = portPartyRandBelow(&r, 2) != 0;
  return d;
}

// a daily seed's text: its date (YYYYMMDD), else 0
inline int daySeedDate(const char* seed) {
  if (std::strncmp(seed, "DAILY-", 6) != 0 || std::strlen(seed) != 14 ||
      std::strspn(seed + 6, "0123456789") != 8) {
    return 0;
  }
  const int date = std::atoi(seed + 6);
  return date >= 20260101 ? date : 0;
}

// the Crystal Stars this build's open world has (chapter 8 gives none), and how many of them are the day's goal
constexpr int kDayStageStars = PORT_OPEN_STAGE >= 3 ? 7 : PORT_OPEN_STAGE == 2 ? 5 : 2;
constexpr int kDayGoalStars = kDayStageStars < 3 ? kDayStageStars : 3;

struct DayField {
  const char* name; // (the kept file's word for it: never changed)
  int PortRandoSettings::*field;
  enum Kind {
    kDefault, // the randomizer's own default
    kValue,   // the value here
    kShines,  // as the date draws it
    kOwn,     // the player's own: never touched by the day (only heard)
  } kind;
  int value;
};

constexpr DayField kDayFields[] = {
    {"enabled", &PortRandoSettings::enabled, DayField::kValue, 1},
    {"badges", &PortRandoSettings::badges, DayField::kValue, 1},
    {"items", &PortRandoSettings::items, DayField::kValue, 1},
    {"star_pieces", &PortRandoSettings::starPieces, DayField::kValue, 1},
    {"shine_sprites", &PortRandoSettings::shineSprites, DayField::kShines, 0},
    {"key_items", &PortRandoSettings::keyItems, DayField::kValue, 0},
    {"spoiler", &PortRandoSettings::spoiler, DayField::kValue, 0},
    {"open_world", &PortRandoSettings::openWorld, DayField::kValue, 1},
    {"open_goal", &PortRandoSettings::openGoal, DayField::kValue, kDayGoalStars},
    {"logic", &PortRandoSettings::logic, DayField::kDefault, 0},
    {"shine_goal", &PortRandoSettings::shineGoal, DayField::kDefault, 0},
    {"logic_level", &PortRandoSettings::logicLevel, DayField::kDefault, 0},
    {"tricks", &PortRandoSettings::tricks, DayField::kDefault, 0},
    {"shops", &PortRandoSettings::shops, DayField::kDefault, 0},
    {"troubles", &PortRandoSettings::troubles, DayField::kDefault, 0},
    {"mystery", &PortRandoSettings::mystery, DayField::kDefault, 0},
    {"gates", &PortRandoSettings::gates, DayField::kDefault, 0},
    {"rooms", &PortRandoSettings::rooms, DayField::kDefault, 0},
    {"mix_ways", &PortRandoSettings::mixWays, DayField::kDefault, 0},
    {"transports", &PortRandoSettings::transports, DayField::kDefault, 0},
    {"pm64_partners", &PortRandoSettings::pm64, DayField::kDefault, 0},
    {"partner_moves", &PortRandoSettings::moves, DayField::kDefault, 0},
    {"finds", &PortRandoSettings::finds, DayField::kDefault, 0},
    {"designs", &PortRandoSettings::designs, DayField::kDefault, 0},
    {"common_blocks", &PortRandoSettings::commonBlocks, DayField::kDefault, 0},
    {"music", &PortRandoSettings::music, DayField::kOwn, 0},
    {"sounds", &PortRandoSettings::sounds, DayField::kOwn, 0},
};
constexpr int kDayFieldCount = int(std::size(kDayFields));

constexpr bool dayFieldsOnce() {
  for (int i = 0; i < kDayFieldCount; i++) {
    for (int k = 0; k < i; k++) {
      if (kDayFields[i].field == kDayFields[k].field) return false;
    }
  }
  return true;
}
// (every field but the seed's text is an int)
static_assert(sizeof(PortRandoSettings) == sizeof(PortRandoSettings::seed) + sizeof(int) * size_t(kDayFieldCount) &&
                  dayFieldsOnce(),
              "each of the randomizer's settings has one line in kDayFields: what the day makes of it");

inline int dayValue(const Day& d, const DayField& f) {
  return f.kind == DayField::kShines ? int(d.shines) : f.kind == DayField::kDefault ? defaultSettings().*f.field : f.value;
}

inline void daySet(const Day& d, PortRandoSettings& s) {
  for (const DayField& f : kDayFields) {
    if (f.kind != DayField::kOwn) s.*f.field = dayValue(d, f);
  }
  std::snprintf(s.seed, sizeof(s.seed), "%s", d.seed.c_str());
}

// The day's rules and what makes them easier, which only the player moves: changed while a file of the day is played, it
// is another game (daily.cpp's portDailyRuleMoved). Not every setting that changes play: a mode writes its own seeds and
// players, the game's options for the next file are for the next one, and neither ends the day's
inline bool dayRulePlayed(const std::string& key) {
  static constexpr const char* kPlayed[] = {
      "difficulty",      "difficulty_enemy_hp",  "difficulty_enemy_attack", "ac_attack_assist",
      "ac_guard_assist", "gameover_retry",       "battle_retry",            "partner_revive",
      "challenge_ohko",  "challenge_guard",      "challenge_commands",      "challenge_no_battle_items",
      "remix_enemies",   "remix_badge_draft",    "remix_seed",              "master_quest",
      "run_speed",       "walk_boost",           "battle_speed",            "story_mode",
      "coin_multiplier", "exp_multiplier",
  };
  for (const char* k : kPlayed) {
    if (key == k) return true;
  }
  return false;
}

// What isn't as the day has it ("seed", or a field's name), nullptr: nothing. anyLogic: the logic's version may be an
// older one (set before an update: its places and its results board are its own, port/party.h's portDailyFileLogic)
inline const char* dayOther(const Day& d, const PortRandoSettings& s, bool anyLogic = false) {
  if (d.seed != s.seed) return "seed";
  for (const DayField& f : kDayFields) {
    if (f.kind == DayField::kOwn || (anyLogic && f.field == &PortRandoSettings::logic)) continue;
    if (s.*f.field != dayValue(d, f)) return f.name;
  }
  return nullptr;
}

// A file's stamp (port/open_world.h), its seed the day's: made with the day's choices? From what a new file of the
// day's own settings is stamped with, on the file's own logic
inline bool dayStampIs(const Day& d, unsigned pools, int goal, const PortOpenRules& rules) {
  PortRandoSettings s = defaultSettings();
  daySet(d, s);
  s.logic = int(rules.logic);
  const Options o = optionsFor(s, 0, false);
  // (0.4's stamps had the key items' bit too, as every open world moves them; the chosen tricks count at their own level
  // only, so a file from before the day set them may keep some)
  const unsigned known = kBadges | kItems | kStarPieces | kShineSprites;
  return (pools & known) == (o.pools & known) && goal == stampGoal(s, o) && rules.level == unsigned(o.logicLevel) &&
         rules.extra == o.extra && rules.entrances == o.entrances && rules.finds == o.finds && rules.designs == o.designs;
}

// The player's own, kept while the day's are in place (<user>/daily_before.txt)
struct DayKept {
  bool has[kDayFieldCount] = {};
  int value[kDayFieldCount] = {};
  bool hasSeed = false;
  std::string seed;
  bool hasOf = false; // (not in one kept by 0.7.1 or older)
  std::string of;     // which save file's settings they were (its id, "" not known)
  std::vector<std::pair<std::string, int>> settings; // the rules and every setting that changes play, by key

  bool hasSetting(const std::string& key) const {
    for (const auto& kv : settings) {
      if (kv.first == key) return true;
    }
    return false;
  }
  int* at(const char* name) {
    for (int i = 0; i < kDayFieldCount; i++) {
      if (std::strcmp(kDayFields[i].name, name) == 0 && kDayFields[i].kind != DayField::kOwn) {
        has[i] = true;
        return &value[i];
      }
    }
    return nullptr;
  }
};

// the lines up to 0.7.0 had, in their order: written still, so an older version puts back what it knows
constexpr const char* kDayOldFields[] = {"enabled",       "badges",    "items",   "star_pieces",
                                         "shine_sprites", "key_items", "spoiler", "open_world"};

// what the kept text doesn't name yet, from the settings now (an older version neither kept nor changed it)
inline void dayKeep(DayKept& k, const PortRandoSettings& s) {
  if (!k.hasSeed) {
    k.hasSeed = true;
    k.seed = s.seed;
  }
  for (int i = 0; i < kDayFieldCount; i++) {
    if (!k.has[i] && kDayFields[i].kind != DayField::kOwn) {
      k.has[i] = true;
      k.value[i] = s.*kDayFields[i].field;
    }
  }
}

inline void dayPutBack(const DayKept& k, PortRandoSettings& s) {
  if (k.hasSeed) std::snprintf(s.seed, sizeof(s.seed), "%s", k.seed.c_str());
  for (int i = 0; i < kDayFieldCount; i++) {
    if (k.has[i]) s.*kDayFields[i].field = k.value[i];
  }
}

inline std::string dayKeptText(DayKept k) {
  std::string t = "rando";
  for (const char* name : kDayOldFields) t += " " + std::to_string(*k.at(name));
  t += "\nseed " + (k.seed.empty() ? std::string("-") : k.seed) + "\ngoal " + std::to_string(*k.at("open_goal")) + "\n";
  for (int i = 0; i < kDayFieldCount; i++) {
    if (k.has[i]) t += std::string("own ") + kDayFields[i].name + " " + std::to_string(k.value[i]) + "\n";
  }
  if (k.hasOf) t += "of " + (k.of.empty() ? std::string("-") : k.of) + "\n";
  for (const auto& kv : k.settings) t += "set " + kv.first + " " + std::to_string(kv.second) + "\n";
  return t;
}

inline DayKept dayKeptOf(const std::string& text) {
  DayKept k;
  bool logic = false, common = false;
  for (size_t at = 0; at < text.size();) {
    size_t end = text.find('\n', at);
    if (end == std::string::npos) end = text.size();
    std::string line = text.substr(at, end - at);
    at = end + 1;
    if (!line.empty() && line.back() == '\r') line.pop_back();
    char word[64];
    int v = 0, a[8];
    if (std::sscanf(line.c_str(), "rando %d %d %d %d %d %d %d %d", &a[0], &a[1], &a[2], &a[3], &a[4], &a[5], &a[6],
                    &a[7]) == 8) {
      for (size_t i = 0; i < std::size(kDayOldFields); i++) *k.at(kDayOldFields[i]) = a[i];
    } else if (std::sscanf(line.c_str(), "goal %d", &v) == 1) {
      *k.at("open_goal") = v;
    } else if (line.compare(0, 5, "seed ") == 0) { // (a seed is any text, spaces too)
      k.hasSeed = true;
      k.seed = line.substr(5) == "-" ? "" : line.substr(5);
    } else if (std::sscanf(line.c_str(), "of %63s", word) == 1) {
      k.hasOf = true;
      k.of = std::strcmp(word, "-") == 0 ? "" : word;
    } else if (std::sscanf(line.c_str(), "logic %d", &v) == 1) { // (0.7.1's test builds)
      *k.at("logic") = v;
      logic = true;
    } else if (std::sscanf(line.c_str(), "own %63s %d", word, &v) == 2) {
      if (int* to = k.at(word)) *to = v;
      logic = logic || std::strcmp(word, "logic") == 0;
      common = common || std::strcmp(word, "common_blocks") == 0;
    } else if (std::sscanf(line.c_str(), "set %63s %d", word, &v) == 2) {
      if (!k.hasSetting(word)) k.settings.emplace_back(word, v);
    }
  }
  if (k.hasSeed && !common) {
    // (kept by 0.7.1 or older: a classic seed's places stay as they were made)
    PortRandoSettings s = defaultSettings();
    dayPutBack(k, s);
    const bool old = !s.openWorld && !k.seed.empty();
    *k.at("common_blocks") = old ? PORT_RANDO_COMMON_OLD : 1;
  }
  if (k.hasSeed && !logic) {
    // (kept by 0.7.0 or older, which had no versions: its seed's places are that logic's)
    PortRandoSettings s = defaultSettings();
    dayPutBack(k, s);
    const bool open = s.openWorld != 0;
    *k.at("logic") = open && !k.seed.empty() ? kLinkOldLogic : Options::kPcLogicVersion;
  } else if (logic) {
    *k.at("logic") = settingsLogic(*k.at("logic"), false);
  }
  return k;
}

} // namespace ttyd_rando
