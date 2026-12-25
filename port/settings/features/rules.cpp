// Remake rules and the players' rule wishes (port/include/port/rules.h): the
// settings page's toggles, each its own setting and off by default, all
// marked "changes play" (Console-accurate mode locks them).
#include "port/gameplus.h"
#include "port/rules.h"
#include "port/settings.h"

namespace {

constexpr unsigned kPlay = PORT_SETTING_CHANGES_PLAY;
constexpr const char* kTab = "Enhancements";

struct Toggle {
  const char* label;
  const char* note;
  const char* key;
  const char* keywords;
};

// the remake's item and badge data
constexpr Toggle kRemakeData[] = {
    {"Remake: Sleepy Sheep", "Sleepy Sheep's sleep lasts 3 turns (was 5).", "rules_sleepy_sheep",
     "remake sleepy sheep sleep turns item"},
    {"Remake: Power Lift", "Power Lift raises Attack or Defense by 1 for every 4 arrows hit (was 5).",
     "rules_power_lift", "remake power lift special star arrows"},
    {"Remake: Sweet Treat", "Sweet Treat drops 2 Poison Mushrooms (was 3).", "rules_sweet_treat",
     "remake sweet treat poison mushroom special"},
    {"Remake: Mystery", "Mystery picks from a better pool: no Dried Shroom, more attack items, and stronger ones "
                        "after the fourth Crystal Star. With the remake linked, the items are its own.",
     "rules_mystery_box", "remake mystery box item pool roulette"},
    {"Remake: lottery prizes", "The lottery's top prize is Lucky Day and the second Power Plus (swapped).",
     "rules_lottery", "remake lottery prize lucky day power plus"},
    {"Remake: Pit shop", "Charlieton in the Pit of 100 Trials also sells Ultra Shrooms and Jammin' Jelly. With "
                         "a linked remake, his goods and prices are the remake's.",
     "rules_pit_shop", "remake charlieton pit 100 trials shop ultra shroom jammin jelly"},
    {"Remake: Trouble rewards", "A Trouble that pays 20 coins pays 30.", "rules_trouble_coins",
     "remake trouble center reward coins"},
    {"Remake: boss coins", "Bosses and every fight in the Pit of 100 Trials pay a bounty of coins. With the remake "
                           "linked, the amounts are its own.",
     "rules_boss_coins", "remake boss coins reward bounty pit 100 trials"},
    {"Remake: keep coins when fleeing", "Running away from a battle drops no coins.", "rules_flee_coins",
     "remake flee run away escape coins lose"},
    {"Remake: hazards pierce", "Stage hazards (fire jets, falling scenery, fog and the like) ignore defense.",
     "rules_hazard_pierce", "remake stage hazard defense pierce"},
    {"Remake: deep sleep", "Mario's and a partner's attacks never wake a sleeping enemy, and a charged attacker's "
                           "always do. Other hits mostly wake it less often, by the kind of hit.",
     "rules_deep_sleep", "remake sleep wake hit chance"},
    // the remake's enemy rules
    {"Remake: Bob-omb blasts", "A Bob-omb that blows up, on its own or in a chain, gives no Star Points (knocked "
                               "out, it still does).",
     "rules_bomb_no_sp", "remake bob-omb bomb chain explode star points exp"},
    {"Remake: Buzzies resist blasts", "Buzzy Beetles, Spike Tops and their kin are immune to explosions.",
     "rules_buzzy_blast", "remake buzzy beetle spike top explosion bobbery immune"},
    {"Remake: Flower Fuzzies", "Flower Fuzzies drain Mario's FP only, never the partner. Their magic still hits both.",
     "rules_flower_fuzzy", "remake flower fuzzy fp drain target"},
    {"Remake: Bandit loot", "What a Bandit stole comes back to Mario when it runs off or the battle ends.",
     "rules_bandit_returns", "remake bandit steal item coins return"},
    {"Remake: First Strike on spiders", "Piders and Arantulas are easier to hit first in the field.",
     "rules_spider_strike", "remake pider arantula first strike field"},
    {"Remake: Swoopula Swoop", "Swoopulas sometimes Swoop: a plain hit that drains nothing.", "rules_swoopula_swoop",
     "remake swoopula swoop drain bite"},
    {"Remake: still Chain Chomps", "Chain Chomps stop hopping while a jump is aimed at them.", "rules_chomp_still",
     "remake chain chomp bounce hop jump timing"},
    {"Remake: retattle second fights", "A boss fought a second time hides its HP until Goombella tattles it "
                                       "again in that battle.",
     "rules_retattle", "remake boss second fight hp tattle hidden"},
    // the remake's battle pacing
    {"Remake: menu waits for throws", "The battle menu takes no presses while something the audience threw is "
                                      "in the air.",
     "rules_audience_pause", "remake audience throw menu input pause wait"},
    {"Remake: wait for Star Power", "The enemies' turn starts only once the Star Power sparkles reach the gauge.",
     "rules_sp_fill_wait", "remake star power sp gauge fill enemy turn wait"},
    {"Remake: Doopliss", "Run Away starts with a full gauge in the fight where Doopliss can't be hurt. In his "
                         "second fight he gets up again until Vivian has joined Mario.",
     "rules_doopliss", "remake doopliss run away flee escape life shroom revive"},
    {"Remake: Doopliss's surprise attack", "In the Twilight Trail shed, Doopliss's surprise attack takes 1 HP from "
                                           "Mario before the fight.",
     "rules_doopliss_shed", "remake doopliss shed twilight trail surprise attack damage"},
    {"Remake: Glitz Pit conditions", "The Iron Adonises ask for a partner's move in the minor league only, Rawk "
                                     "Hawk's match has no condition, the last conditions don't come back soon, and "
                                     "the first cake in the locker room gives no Star Power.",
     "rules_glitz_conditions", "remake glitz pit grubba condition iron adonis armored harriers rawk hawk cake"},
    {"Remake: stagehands", "When an enemy's quake would hit a partner who can't move (asleep, stopped, frozen or "
                           "flipped), a stagehand carries them off-stage until Mario's next turn.",
     "rules_tremor_stagehand", "remake stagehand quake earthquake partner asleep flipped carry"},
};

// 0.7.1's: declared here, their rules in rules_pc.c, battle_*.c and tou.c
constexpr Toggle kRemake071[] = {
    {"Remake: Glitz Pit pay", "A Glitz Pit match pays by the team Mario beat, with a bonus for keeping to its condition.",
     "rules_glitz_pay", "remake glitz pit arena match prize coins bonus condition"},
    {"Remake: mercy for a hurt Mario", "When he is low on HP, the audience throws Mario more hearts and less that "
                                       "hurts, and the stage's jets and falling scenery spare him more often.",
     "rules_hurt_mercy", "remake audience hearts low hp danger peril stage hazard mercy"},
    {"Remake: audience gifts", "The audience throws something less often, but better things.",
     "rules_audience_gifts", "remake audience throw item gift mushroom rocks"},
    {"Remake: status turns", "Poison from an enemy, sleep from a Dayzee or Bonetail and the stop from X-Yux's rings "
                             "last fewer turns.",
     "rules_status_turns", "remake poison sleep stop turns status dayzee bonetail x-yux"},
    {"Remake: running again", "Each battle run away from makes the next one harder to leave, up to a limit. A failed "
                              "try makes it easier again, and a battle won clears it.",
     "rules_run_streak", "remake run away flee escape streak gauge harder"},
    {"Remake: no Glitz Pit confusion", "In a Glitz Pit match with a condition, Mario and his partner can't be confused.",
     "rules_glitz_clear_head", "remake glitz pit confused confusion status immune"},
    {"Remake: Merlee at level 99", "At level 99, Merlee's charm no longer picks the extra Star Points.",
     "rules_merlee_99", "remake merlee charm curse star points level 99"},
    {"Remake: enemy levels", "Works only with the remake linked: some strong enemies, such as Koopatrols and Chain "
                             "Chomps, have a higher level, so they give more Star Points.",
     "rules_enemy_levels", "remake enemy level star points koopatrol chain chomp x-naut"},
};

// the remake's prices of badges: a row of its own (Remake rules > Items and coins), in none of Remake rules' lists
// (remake_rules.inc), so On never sets it: off for every file until it is turned on.
constexpr Toggle kBadgePrices = {"Remake: badge prices",
                                 "Badges cost and sell for what they do in the remake. Needs the linked remake.",
                                 "rules_badge_prices", "remake badge price cost sell shop rowf linked"};

// the players' wishes that change play
constexpr Toggle kWishes[] = {
    {"Balanced badges", "Only one Power Rush and one Mega Rush count, Charge stacks to +5 at most, and Power Lift "
                        "raises Attack and Defense by 3 at most.",
     "balanced_badges", "balanced badges danger mario charge power rush mega rush power lift"},
    {"No stage hazards", "Attacks never knock the scenery down, drop the stage lights or set off the stage's jets.",
     "no_stage_hazards", "stage hazards scenery fall jets fog off"},
    {"No audience throws", "The audience never throws anything, good or bad (Frankly's lessons still do).",
     "no_audience_throws", "audience throw items rocks off"},
    {"Auto-win weak fights", "Touching a field enemy at least 10 levels below Mario wins at once, with the usual "
                             "coins and drops (never bosses, scripted fights, the Pit, Master Quest, challenges or "
                             "online).",
     "auto_win_weak", "auto win weak enemy skip battle level bump attack"},
    {"Spring Jump from standing only", "With the Ultra Boots, the Spring Jump starts only while Mario stands "
                                       "still: holding A and turning the stick as he comes down from a jump no "
                                       "longer springs him up the moment he lands.",
     "spring_jump_standing", "quick spring jump landing ultra boots super jump ultra jump hold a stand still"},
};

// what the battle screen shows and how it moves (nothing that changes play)
constexpr Toggle kDisplay[] = {
    {"FP cost preview", "The FP gauge blinks while the cursor is on a move that costs FP.", "battle_fp_preview",
     "fp cost preview drain battle menu"},
    {"Grey out Special", "The Special command is greyed when Mario hasn't the Star Power for any of them.",
     "battle_sp_grey", "special star power sp grey menu"},
    {"Spring Jump cue", "A sound as Spring Jump's timing window opens.", "spring_jump_cue",
     "spring jump cue sound timing ultra boots"},
    {"Immunity crossed out", "While picking a target, the statuses it can't take from the move show crossed out over "
                             "it.",
     "battle_immune_cross", "immune immunity status crossed out target tattle"},
    {"Less screen shake", "Screen shakes in and out of battle at a third of their size.", "less_shake",
     "screen shake camera motion accessibility"},
    {"Less flashing", "Flashes, lightning and bright bursts at a quarter of their strength. No curtains, page turns or "
                      "blinking in the launcher and menus.", // (its menus' side: port/include/port/calm.h)
     "less_flashing",
     "flash flashing lightning photosensitive accessibility bright calm motion animation curtain blink launcher"},
};

struct Register {
  Register() {
    portGameplusDeclare();
    for (const Toggle& t : kRemakeData) {
      portSettingsAddToggle(kTab, t.label, t.note, kPlay, t.key, t.keywords);
    }
    for (const Toggle& t : kRemake071) {
      portSettingsDeclare(t.key, 0, 0, 1);
      portSettingsAddToggle(kTab, t.label, t.note, kPlay, t.key, t.keywords);
    }
    portSettingsDeclare(kBadgePrices.key, 0, 0, 1);
    portSettingsAddToggle(kTab, kBadgePrices.label, kBadgePrices.note, kPlay, kBadgePrices.key, kBadgePrices.keywords);
    for (const Toggle& t : kWishes) {
      portSettingsAddToggle(kTab, t.label, t.note, kPlay, t.key, t.keywords);
    }
    for (const Toggle& t : kDisplay) {
      portSettingsAddToggle(kTab, t.label, t.note, 0, t.key, t.keywords);
    }
  }
} sRegister;

} // namespace
