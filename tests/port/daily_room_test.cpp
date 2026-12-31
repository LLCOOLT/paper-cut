// A daily seed's rules in a friend's room (port/settings/features/daily.cpp, the file itself): the host's rules are in
// place there while a guest plays on in his own file, and his are back once he leaves. What he has himself says whether the
// day's rules moved: before, a host on any other seed ended the guest's day for good. And today's seed set, or his settings
// put back, from inside a room: his own are what is kept and what changes, the room's stay the host's. And which of a host's
// rules make the day easier, in his own file or in a battle shared there.
#include "../../port/settings/features/daily.cpp"

#include <map>

namespace {
int sFailures;
#define CHECK(c)                                                                                                       \
  do {                                                                                                                 \
    if (!(c)) {                                                                                                        \
      sFailures++;                                                                                                     \
      std::printf("FAILED %d: %s\n", __LINE__, #c);                                                                    \
    }                                                                                                                  \
  } while (0)

// ---- the settings: in memory, with a room's hold as statesync_battle_pc.c has it (rulesTake, rulesBack) ----
std::map<std::string, int> sNow, sDefault, sHeld;
std::map<std::string, int> sBattle; // (the host's, of those a shared battle alone is fought on)
std::string sFile; // daily_before.txt
bool sRoom;
const char* const kPlay[] = {"difficulty",       "ac_attack_assist", "ac_guard_assist",    "gameover_retry",
                             "challenge_ohko",   "challenge_guard",  "challenge_commands", "challenge_no_battle_items",
                             "remix_enemies",    "remix_badge_draft", "remix_seed",        "hardcore_next",
                             "master_quest",     "coin_multiplier",  "exp_multiplier",     "partner_revive",
                             "battle_speed",     "run_speed",        "walk_boost"};
int now(const char* key) { return sNow[key]; }
void rulesTake(const char* key, int host) { // (a session's rule that differs)
  if (sNow[key] != host) {
    sHeld.emplace(key, sNow[key]);
    sNow[key] = host;
  }
}
void rulesBack() {
  for (const auto& kv : sHeld) {
    sNow[kv.first] = kv.second;
  }
  sHeld.clear();
  sRoom = false;
}
} // namespace

extern "C" int portStateSyncRuleOwn(const char* key, int* own) {
  const auto it = sHeld.find(key);
  if (it == sHeld.end()) {
    return 0;
  }
  *own = it->second;
  return 1;
}
extern "C" int portStateSyncRuleDiffs(void) { return sRoom ? int(sHeld.size() + sBattle.size()) : 0; }
extern "C" const char* portStateSyncRuleDiffAt(int i, int* own, int* host) {
  if (i < int(sHeld.size())) {
    const auto it = std::next(sHeld.begin(), i);
    *own = it->second, *host = sNow[it->first];
    return it->first.c_str();
  }
  const auto it = std::next(sBattle.begin(), i - int(sHeld.size()));
  *own = sNow[it->first], *host = it->second;
  return it->first.c_str();
}
extern "C" int portStateSyncRuleSetOwn(const char* key, int value) {
  const std::string k = key; // (the session's rules: online_local.h's, of those here)
  if (!sRoom || (k != "difficulty" && k.compare(0, 6, "remix_") != 0 && k != "master_quest" && k != "coin_multiplier" &&
                 k != "exp_multiplier" && k != "partner_revive")) {
    return 0;
  }
  sHeld[k] = value;
  return 1;
}
extern "C" int* portSettingsFind(const char* key) {
  const auto it = sNow.find(key);
  return it != sNow.end() ? &it->second : nullptr;
}
extern "C" int portSettingsDefault(const char* key, int* value) {
  *value = sDefault[key];
  return 1;
}
extern "C" int portSettingsSetKey(const char* key, const char* value) {
  sNow[key] = std::atoi(value);
  return 1;
}
extern "C" int portSettingsPlayKeys(const char** keys, int max) {
  int n = 0;
  for (const char* k : kPlay) {
    if (n < max) {
      keys[n++] = k;
    }
  }
  return n;
}
extern "C" const char* portSettingsUserPath(void) { return "daily_room_test_files"; }
extern "C" void portSettingsApply(void) {}
extern "C" void portSettingsSave(void) {}
extern "C" int portConsoleAccurateKept(const char*, int*) { return 0; }
extern "C" void portChallengeDeclare(void) {}
extern "C" void portRemixDeclare(void) {}
extern "C" void portMasterQuestDeclare(void) {}
extern "C" void portSettingsAddSection(const char*, const char*, const char*, unsigned, void (*)(int), const char*) {}
extern "C" void portPauseAddForm(const PortPauseForm*) {}
extern "C" const char* portSaveFilesSettingsOf(void) { return ""; }
extern "C" int portSaveFilesSettingsDay(void) { return 1; }
extern "C" int portSaveFilesPutBackBegin(const char*, int) { return 1; }
extern "C" int portSaveFilesPutBackEnd(void) { return 1; }
extern "C" int portSaveFilesPerFile(const char*) { return 0; }
PortRandoSettings* portRandoSettings(const char*) {
  static PortRandoSettings s = ttyd_rando::defaultSettings();
  return &s;
}
int portRandoSettingsUnread(void) { return 0; }
int portRandoSaveSettings(void) { return 1; }

// ---- daily_before.txt, on the disk ----
extern "C" int portPathKind(const char* path) {
  FILE* f = std::fopen(path, "rb");
  if (f != nullptr) {
    std::fclose(f);
  }
  return f != nullptr ? 1 : 0;
}
extern "C" int portKeptHeld(const char*) { return 0; }
extern "C" FILE* portKeptOpen(const char* path, const char* how, int* read) {
  *read = 1;
  return std::fopen(path, how);
}
extern "C" FILE* portFileWriteOpen(const char* path, const char* how) { return std::fopen(path, how); }
extern "C" int portFileWriteClose(FILE* f, const char*) { return std::fclose(f) == 0; }
extern "C" int portRemove(const char* path) { return std::remove(path); }

int main() {
#ifdef _WIN32
  std::system("if not exist daily_room_test_files mkdir daily_room_test_files");
#else
  std::system("mkdir -p daily_room_test_files");
#endif
  beforeRemove();
  for (const char* k : kPlay) {
    sNow[k] = sDefault[k] = 0;
  }
  for (const char* k : {"remix_seed", "coin_multiplier", "exp_multiplier"}) {
    sNow[k] = sDefault[k] = 1;
  }
  sNow["battle_speed"] = 2; // (the player's own)
  sNow["coin_multiplier"] = 3;
  const std::map<std::string, int> his = sNow;
  // a day that draws a rule which is a room's too, and one of the player's alone
  Day d = dayOf(20261224);
  while (std::strcmp(kDrawn[d.rule[0]].key, "difficulty") != 0 ||
         std::strcmp(kDrawn[d.rule[1]].key, "challenge_guard") != 0) {
    d = dayOf(d.date + (d.date % 100 < 28 ? 1 : 73));
  }
  const int seed = d.date % 100000;

  CHECK(playDay(d) && portDailyRuleMoved(d.date) == nullptr);
  CHECK(now("difficulty") == 2 && now("challenge_guard") == 1 && now("remix_seed") == seed && now("battle_speed") == 0);
  const std::map<std::string, int> day = sNow;

  // in a room whose host plays something else: nothing of his has changed, in his file or for a new one
  sRoom = true;
  for (const auto& [key, value] : std::map<std::string, int>{
           {"remix_seed", 1}, {"difficulty", 0}, {"coin_multiplier", 2}, {"exp_multiplier", 4}, {"partner_revive", 1}}) {
    rulesTake(key.c_str(), value);
  }
  CHECK(now("remix_seed") == 1 && now("difficulty") == 0);
  CHECK(portDailyRuleMoved(d.date) == nullptr);
  CHECK(portDailyRulesOther(d.date) == nullptr);
  // one of his own changed there counts all the same
  sNow["battle_speed"] = 1;
  CHECK(portDailyRuleMoved(d.date) != nullptr && std::strcmp(portDailyRuleMoved(d.date), "battle_speed") == 0);
  sNow["battle_speed"] = 0;
  rulesBack();
  CHECK(sNow == day && portDailyRuleMoved(d.date) == nullptr);

  // his settings put back in a room: his once he has left it, the host's till then
  sRoom = true;
  rulesTake("coin_multiplier", 2);
  rulesTake("remix_seed", 7);
  CHECK(putBack() == kBack && now("coin_multiplier") == 2 && now("remix_seed") == 7);
  CHECK(portDailyRuleMoved(d.date) != nullptr);
  rulesBack();
  CHECK(sNow == his && !haveBefore());

  // the day set in a room: his own are kept, not the host's; the day's are in place once he has left it
  sRoom = true;
  rulesTake("coin_multiplier", 2);
  rulesTake("difficulty", 1);
  CHECK(playDay(d) && dayInPlace(d));
  CHECK(now("coin_multiplier") == 2 && now("difficulty") == 1);
  rulesBack();
  CHECK(sNow == day && dayInPlace(d));
  CHECK(putBack() == kBack && sNow == his);

  // a host's rules against the day's: which make it easier
  CHECK(playDay(d));
  Day remix = dayOf(20261224); // a day with a remix
  while (valueFor(remix, "remix_enemies") == 0 || valueFor(remix, "difficulty") != 0) {
    remix = dayOf(remix.date + (remix.date % 100 < 28 ? 1 : 73));
  }
  Day commands = dayOf(20261224); // one with harder commands and a badge draft
  while (valueFor(commands, "challenge_commands") == 0 || valueFor(commands, "remix_badge_draft") == 0) {
    commands = dayOf(commands.date + (commands.date % 100 < 28 ? 1 : 73));
  }
  struct Host {
    const char* key;
    int value;
    const char *here, *shared; // (the rule, on that day; nullptr none)
  };
  const auto against = [&](const Day& day, std::initializer_list<Host> hosts) {
    for (const Host& h : hosts) {
      CHECK(playDay(day));
      sRoom = true;
      if (h.here != nullptr || (std::strncmp(h.key, "challenge", 9) != 0 && std::strcmp(h.key, "battle_speed") != 0 &&
                                std::strcmp(h.key, "run_speed") != 0 && std::strcmp(h.key, "walk_boost") != 0)) {
        rulesTake(h.key, h.value);
      } else {
        sBattle[h.key] = h.value; // (no room's rule: a shared battle's alone)
      }
      const char* got = portDailyRuleRoom(day.date, 0);
      const bool here = h.here == nullptr ? got == nullptr : got != nullptr && std::strcmp(got, h.here) == 0;
      got = portDailyRuleRoom(day.date, 1);
      const bool shared = h.shared == nullptr ? got == nullptr : got != nullptr && std::strcmp(got, h.shared) == 0;
      if (!here || !shared) {
        std::printf("  %s %d on %d: %s\n", h.key, h.value, day.date, got != nullptr ? got : "none");
      }
      CHECK(here && shared);
      sBattle.clear();
      rulesBack();
    }
  };
  against(d, {{"difficulty", 0, "difficulty", "difficulty"}, // (that day's is Hard)
              {"difficulty", 1, "difficulty", "difficulty"},
              {"difficulty", 4, nullptr, nullptr},
              {"exp_multiplier", 2, "exp_multiplier", "exp_multiplier"},
              {"partner_revive", 1, "partner_revive", "partner_revive"},
              {"master_quest", 1, nullptr, nullptr},
              {"remix_seed", 5, nullptr, nullptr}, // (nothing is drawn from it that day)
              {"challenge_guard", 0, nullptr, "challenge_guard"},
              {"challenge_guard", 2, nullptr, nullptr}, // (no guarding at all: harder than the day's Superguards only)
              {"challenge_commands", 1, nullptr, nullptr},
              {"remix_badge_draft", 1, "remix_badge_draft", "remix_badge_draft"}, // (badges the day doesn't give)
              {"battle_speed", 1, nullptr, nullptr}, // (never in a shared battle)
              {"run_speed", 200, nullptr, nullptr},
              {"walk_boost", 1, nullptr, nullptr}});
  against(commands, {{"challenge_commands", 0, nullptr, "challenge_commands"},
                     {"challenge_commands", 2, nullptr, nullptr}, // (the hardest)
                     {"remix_badge_draft", 0, nullptr, nullptr},  // (fewer badges than the day gives)
                     {"remix_seed", 5, "remix_seed", "remix_seed"}});
  // (its draft off, there is nothing of the day's to draw)
  CHECK(playDay(commands));
  sRoom = true;
  rulesTake("remix_badge_draft", 0);
  rulesTake("remix_seed", 5);
  CHECK(portDailyRuleRoom(commands.date, 1) == nullptr);
  rulesBack();
  against(remix, {{"difficulty", 0, nullptr, nullptr},
                  {"difficulty", 1, "difficulty", "difficulty"},
                  {"difficulty", 2, nullptr, nullptr},
                  {"remix_enemies", 0, "remix_enemies", "remix_enemies"},
                  {"remix_seed", 5, "remix_seed", "remix_seed"}});
  CHECK(portDailyRuleRoom(d.date, 1) == nullptr); // (no room)
  putBack();

  // alone, a rule of the day's changed is one
  CHECK(playDay(d));
  sNow["difficulty"] = 0;
  CHECK(portDailyRuleMoved(d.date) != nullptr && std::strcmp(portDailyRuleMoved(d.date), "difficulty") == 0);
  putBack();

  std::printf("daily_room_test: %s\n", sFailures ? "FAILED" : "ok");
  return sFailures ? 1 : 0;
}
