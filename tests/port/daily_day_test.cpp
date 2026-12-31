// daily_day_test: the daily seed's day (port/archipelago/daily_day.h) on the host, without the game: whatever one of
// the randomizer's settings is changed to, the day isn't in place any more, a file begun so isn't the day's by its
// stamp, and the player's own come back.
//
//   clang++ -std=c++20 -Iport/include tests/port/daily_day_test.cpp -o daily_day_test
#include "../../port/archipelago/daily_day.h"

#include <cstdio>
#include <string>

using namespace ttyd_rando;

namespace {

int sFailures = 0;

void check(bool ok, const std::string& what) {
  if (!ok) {
    std::printf("FAIL: %s\n", what.c_str());
    sFailures++;
  }
}

// a new open-world file's stamp from the settings, as open_world_pc.c's portOpenNewFile writes it
bool stampIs(const Day& d, const PortRandoSettings& s, unsigned designs = 0) {
  const Options o = optionsFor(s, designs, false);
  PortOpenRules r = {};
  r.level = unsigned(o.logicLevel);
  r.tricks = o.tricks;
  r.extra = o.extra;
  r.entrances = o.entrances;
  r.finds = o.finds;
  r.designs = o.designs;
  r.logic = unsigned(o.pcLogic);
  return dayStampIs(d, o.pools, stampGoal(s, o), r);
}

// a player's settings with nothing as the day has it (n: which other value)
PortRandoSettings ownSettings(const Day& d, int n) {
  PortRandoSettings s = defaultSettings();
  for (const DayField& f : kDayFields) s.*f.field = dayValue(d, f) == 0 ? 1 + n % 2 : 0;
  s.logic = kLinkOldLogic;
  std::snprintf(s.seed, sizeof(s.seed), "%s", n % 2 ? "MY OWN SEED" : "");
  return s;
}

bool same(const PortRandoSettings& a, const PortRandoSettings& b) {
  for (const DayField& f : kDayFields) {
    if (a.*f.field != b.*f.field) {
      std::printf("  %s: %d, not %d\n", f.name, a.*f.field, b.*f.field);
      return false;
    }
  }
  return std::string(a.seed) == b.seed;
}

} // namespace

int main() {
  // the days' draws, as every version since 0.4.0 made them
  int shines = 0;
  for (int date = 20261201; date <= 20261231; date++) {
    const Day d = dayOf(date);
    check(d.rule[0] != d.rule[1] && d.rule[0] >= 0 && d.rule[0] < kDayRules && d.rule[1] >= 0 && d.rule[1] < kDayRules,
          "two rules on " + d.seed);
    shines += d.shines;
    for (int n = 0; n < 2; n++) {
      const PortRandoSettings own = ownSettings(d, n);
      PortRandoSettings s = own;
      check(dayOther(d, s) != nullptr, "a player's own aren't the day's");
      daySet(d, s);
      check(dayOther(d, s) == nullptr, "the day's set are the day's");
      check(stampIs(d, s), "a file begun on the day's is the day's: " + d.seed);
      check(s.music == own.music && s.sounds == own.sounds, "the sound shuffles stay the player's");

      // each choice changed afterwards
      for (const DayField& f : kDayFields) {
        PortRandoSettings t = s;
        t.*f.field = t.*f.field == 0 ? 1 : 0;
        const bool heard = f.kind == DayField::kOwn;
        check((dayOther(d, t) == nullptr) == heard, std::string(f.name) + " changed: seen");
        // (on or off, key items: not the stamp's; the spoiler log and the older logic: portOpenArmOtherDay's and the
        // board's own; the badge maker's slots count with their finds only, the tricks at their level only,
        // the common blocks in the classic randomizer only)
        const std::string name = f.name;
        if (!heard && name != "enabled" && name != "key_items" && name != "spoiler" && name != "open_world" &&
            name != "logic" && name != "designs" && name != "tricks" && name != "pm64_partners" &&
            name != "common_blocks") {
          check(!stampIs(d, t), name + " changed: not the day's file");
        }
        const bool logic = f.field == &PortRandoSettings::logic;
        check((dayOther(d, t, true) == nullptr) == (heard || logic), name + " changed: told as the file begins");
      }
      PortRandoSettings tricks = s;
      tricks.logicLevel = kTricks;
      tricks.tricks = 3;
      check(!stampIs(d, tricks), "tricks: not the day's file");
      PortRandoSettings old = s;
      old.logic = kLinkOldLogic;
      old.tricks = 3;
      check(stampIs(d, old), "0.7.0's day, on its own logic, is the day's (tricks chosen but not counted)");
      PortRandoSettings other = s;
      std::snprintf(other.seed, sizeof(other.seed), "%s", dayOf(date - 100).seed.c_str());
      check(dayOther(d, other) != nullptr, "another day's seed");

      // kept and put back
      DayKept kept = dayKeptOf("");
      dayKeep(kept, own);
      kept.settings.emplace_back("difficulty", 1);
      const std::string text = dayKeptText(kept);
      DayKept back = dayKeptOf(text);
      check(dayKeptText(back) == text, "the kept text reads as it was written");
      check(!back.hasOf, "0.7.1's says nothing of whose they were");
      for (const char* of : {"0197a3b4c5d6e7f8", ""}) {
        DayKept its = kept;
        its.hasOf = true;
        its.of = of;
        const DayKept read = dayKeptOf(dayKeptText(its));
        check(read.hasOf && read.of == of && read.settings == kept.settings && read.seed == kept.seed, "whose they were");
      }
      check(back.settings.size() == 1 && back.settings[0].first == "difficulty" && back.settings[0].second == 1,
            "a kept rule");
      PortRandoSettings t = s;
      t.music = own.music;
      t.sounds = own.sounds;
      dayPutBack(back, t);
      check(same(t, own), "every choice comes back as it was");
      // Play pressed again (the next day) keeps the first
      dayKeep(back, s);
      check(dayKeptText(back) == text, "the day's never kept over the player's");
    }
  }
  check(shines > 5 && shines < 26, "some days shuffle the Shine Sprites");
  check(dayOf(20261108).rule[0] == 3 && dayOf(20261108).rule[1] == 2 && !dayOf(20261108).shines,
        "2026-11-08's draw, as it was");

  // kept by 0.7.0: no version of the logic, and the choices it left alone are the player's still
  {
    const Day d = dayOf(20261201);
    PortRandoSettings now = defaultSettings();
    now.shops = 1;
    now.rooms = 1;
    now.seed[0] = 0;
    DayKept k = dayKeptOf("rando 1 0 1 0 1 0 1 1\r\nseed OLD SEED\r\ngoal 5\r\nset difficulty 2\r\n");
    dayKeep(k, now);
    PortRandoSettings s = now;
    daySet(d, s);
    dayPutBack(dayKeptOf(dayKeptText(k)), s);
    check(s.enabled == 1 && s.badges == 0 && s.items == 1 && s.starPieces == 0 && s.shineSprites == 1 && s.keyItems == 0 &&
              s.spoiler == 1 && s.openWorld == 1 && s.openGoal == 5 && s.shops == 1 && s.rooms == 1,
          "0.7.0's kept choices");
    check(std::string(s.seed) == "OLD SEED" && s.logic == kLinkOldLogic, "0.7.0's seed on 0.7.0's logic");
    check(dayKeptOf("rando 0 1 1 1 1 0 1 0\nseed -\ngoal 0\n").value[9] == Options::kPcLogicVersion,
          "no seed: the newest logic");
  }

  // the common blocks (0.7.2): a classic seed kept by an older version has none; a new one, and one kept with them, does
  {
    const auto keptCommon = [](const std::string& text) {
      PortRandoSettings s = defaultSettings();
      dayPutBack(dayKeptOf(text), s);
      return optionsFor(s, 0, false).common;
    };
    check(!keptCommon("rando 1 1 1 1 1 0 1 0\nseed OLD\ngoal 0\nown logic 3\n"), "0.7.1's classic seed has no common blocks");
    check(keptCommon("rando 1 1 1 1 1 0 1 0\nseed -\ngoal 0\nown logic 3\n"), "no seed: a new one has them");
    check(keptCommon("rando 1 1 1 1 1 0 1 0\nseed NEW\ngoal 0\nown logic 3\nown common_blocks 1\n"), "kept with them");
    PortRandoSettings s = defaultSettings();
    s.commonBlocks = PORT_RANDO_COMMON_OLD;
    seedIsNew(s);
    check(s.commonBlocks == 1, "the next new seed has them");
    s.commonBlocks = 0;
    seedIsNew(s);
    check(s.commonBlocks == 0, "turned off stays off");
  }

  // a rule moved while the day is played ends it; a mode's own seed and players, and the next file's options don't
  check(dayRulePlayed("difficulty") && dayRulePlayed("challenge_guard") && dayRulePlayed("remix_seed") &&
            dayRulePlayed("run_speed") && !dayRulePlayed("second_player") && !dayRulePlayed("rogue_seed") &&
            !dayRulePlayed("paper_tower_seed") && !dayRulePlayed("hardcore_next") && !dayRulePlayed("dev_view"),
        "what ends the day's game");

  check(daySeedDate("DAILY-20261224") == 20261224 && daySeedDate("DAILY-2026122") == 0 &&
            daySeedDate("DAILY-2026122x") == 0 && daySeedDate("DAILY-20261224~1") == 0 && daySeedDate("") == 0 &&
            daySeedDate("daily-20261224") == 0,
        "a daily seed's date");
  std::printf("daily_day_test: %s\n", sFailures ? "FAILED" : "ok");
  return sFailures ? 1 : 0;
}
