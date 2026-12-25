/* The Switch remake's rule changes and the players' rule wishes
 * (port/include/port/rules.h): every one its own setting, off by default.
 * Where the remake's exact numbers aren't published, the values here are
 * judged to its feel and noted. */
#include <ctype.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include "port/legend_mode.h"
#include "port/rules.h"
#include "port/port_text.h"
#include "port/battle_rules_data.h"
#include "port/battle_rules_math.h"
#include "port/dark_boo.h"
#include "port/save_words.h"
#include "port/open_world.h"
#include "port/ap_native.h"
#include "port/ui_kit.h"
#include "port/labs.h"
#include "port/crowd.h"
#include "port/run_rules.h"
#include <dolphin/pad.h>
#include "port/gameplus.h"
#include "port/settings.h"
#include "port/practice_more.h"
#include "port/practice_jump.h"
#include "port/mode_lending.h"
#include "port/tutorials.h"
#include "mario/mario_pouch.h"
#include "data/item_data.h"
#include "driver/seqdrv.h"
#include "driver/swdrv.h"
#include "evt/evt_story.h"
#include "evt/evt_badgeshop.h"
#include "battle/battle.h"
#include "battle/battle_unit.h"
#include "battle/battle_item_data.h"
#include "battle/battle_database_common.h"
#include "driver/npcdrv.h"
#include <string.h>
#include "battle/battle_seq_command.h"
#include "battle/battle_mario.h"
#include "statuswindow.h"
#include "pmario_sound.h"
#include <dolphin/vi.h>
#include "battle/battle_sub.h"
#include "battle/battle_audience.h"
#include "battle/battle_disp.h"
#include "battle/battle_status_effect.h"
#include "driver/dispdrv.h"
#include "manager/fontmgr.h"
#include "manager/evtmgr_cmd.h"
#include "port/platform.h"
#include "system.h"
#include "driver/animdrv.h"
#include <dolphin/mtx.h>
#include "battle/battle_information.h"
#include "driver/camdrv.h"
#include "mario/mario.h"
#include "mario/mariost.h"
#include "evt/evt_cmd.h"
#include "eff/eff_small_star.h"
#include "eff/n64/eff_coin_n64.h"
#include "battle/battle_stage.h"
#include "battle/battle_stage_object.h"
#include "port/statesync.h"
#include "port/master_quest.h"
#include "port/versus.h"
#include "port/toggles.h"
#include "port/tr.h"
#include "port/battle_order.h"
#include "port/remake_elf.h"
#include "port/remake_names.h"
#include "port/calm.h"

static const struct {
    const char* key;
    int def, min, max;
} kRules[] = {
    /* the remake's item and badge data */
    {"rules_sleepy_sheep", 0, 0, 1},  /* Sleepy Sheep: 3 turns of sleep (was 5) */
    {"rules_power_lift", 0, 0, 1},    /* Power Lift: 4 arrows a point (was 5) */
    {"rules_sweet_treat", 0, 0, 1},   /* Sweet Treat: 2 Poison Mushrooms (was 3) */
    {"rules_mystery_box", 0, 0, 1},   /* Mystery: the remake's pool, better after chapter 4 */
    {"rules_lottery", 0, 0, 1},       /* the lottery's first prizes swapped (Lucky Day first) */
    {"rules_pit_shop", 0, 0, 1},      /* Charlieton in the Pit: Ultra Shroom and Jammin' Jelly too */
    {"rules_trouble_coins", 0, 0, 1}, /* a Trouble's 20-coin reward is 30 */
    {"rules_boss_coins", 0, 0, 1},    /* bosses pay 50/100/200 coins (Bonetail 999) */
    {"rules_flee_coins", 0, 0, 1},    /* running away drops no coins */
    {"rules_hazard_pierce", 0, 0, 1}, /* stage hazards go through defense */
    {"rules_deep_sleep", 0, 0, 1},    /* a hit seldom wakes a sleeper, Mario's side's own never (was 50 %) */
    /* the remake's enemy rules */
    {"rules_bomb_no_sp", 0, 0, 1},       /* a Bob-omb that blows up (not knocked out) gives no Star Points */
    {"rules_buzzy_blast", 0, 0, 1},      /* Buzzies and Spike Tops are immune to explosions */
    {"rules_flower_fuzzy", 0, 0, 1},     /* Flower Fuzzies go for Mario (his FP) only */
    {"rules_bandit_returns", 0, 0, 1},   /* what a Bandit stole comes back when the battle ends */
    {"rules_spider_strike", 0, 0, 1},    /* Piders and Arantulas easier to First Strike */
    {"rules_swoopula_swoop", 0, 0, 1},   /* Swoopulas also Swoop: a plain hit, no drain */
    {"rules_chomp_still", 0, 0, 1},      /* Chain Chomps stop hopping while a jump is aimed at them */
    /* the battle screen's information (output only) */
    {"battle_fp_preview", 0, 0, 1},  /* the FP gauge blinks over a move that costs FP */
    {"battle_sp_grey", 0, 0, 1},     /* Special greyed when no Special is affordable */
    {"spring_jump_cue", 0, 0, 1},    /* a sound as Spring Jump's timing window opens */
    {"battle_immune_cross", 0, 0, 1}, /* statuses the target can't take crossed out over it */
    {"rules_audience_pause", 0, 0, 1}, /* the battle menu waits while the audience throws */
    {"rules_sp_fill_wait", 0, 0, 1},   /* the enemy turn waits for the Star Power fill */
    {"rules_doopliss", 0, 0, 1},       /* Doopliss: a full Run Away gauge while he can't be hurt, up again in the second fight until Vivian has joined */
    {"rules_doopliss_shed", 0, 0, 1},  /* Doopliss's surprise attack in the Twilight Trail shed takes 1 HP */
    {"rules_glitz_conditions", 0, 0, 1}, /* Glitz Pit: Iron Adonises want a partner move, Rawk Hawk nothing, no SP from the cake */
    {"rules_tremor_stagehand", 0, 0, 1}, /* a stagehand carries a helpless partner away from a quake */
    {"less_flashing", 0, 0, 1},        /* flash effects at a quarter of their strength */
    /* bosses */
    {"rules_retattle", 0, 0, 1}, /* a boss's second fight hides its HP until tattled again */
    /* 0.7.1's */
    {"rules_glitz_pay", 0, 0, 1},        /* Glitz Pit: paid by the team beaten, a bonus for the condition kept */
    {"rules_hurt_mercy", 0, 0, 1},       /* the theatre goes easier on a hurt Mario */
    {"rules_audience_gifts", 0, 0, 1},   /* the audience throws less often, and better things */
    {"rules_status_turns", 0, 0, 1},     /* shorter poison, sleep and stop from enemies */
    {"rules_run_streak", 0, 0, 1},       /* running away in a row gets harder */
    {"rules_glitz_clear_head", 0, 0, 1}, /* Glitz Pit: no confusion in a match with a condition */
    {"rules_merlee_99", 0, 0, 1},        /* Merlee gives no Star Points at level 99 */
    {"rules_enemy_levels", 0, 0, 1},     /* some enemies at the linked remake's levels */
    {"rules_badge_prices", 0, 0, 1},     /* badges at the linked remake's prices */
    /* players' wishes */
    {"balanced_badges", 0, 0, 1},    /* one Power Rush / Mega Rush counts, Charge to +5, Power Lift to +3 */
    {"no_stage_hazards", 0, 0, 1},   /* attacks never bring the scenery down or set off the stage's jets */
    {"no_audience_throws", 0, 0, 1}, /* the audience never throws anything */
    {"less_shake", 0, 0, 1},         /* screen shakes at a third of their size */
    {"spring_jump_standing", 0, 0, 1}, /* the Spring Jump only from standing, not out of a landing */
    {"auto_win_weak", 0, 0, 1},      /* touching a field enemy 10 levels below Mario wins at once */
    {"story_mode", 0, 0, 2},         /* battles play themselves (2: ordinary field fights won at once too) */
};

static int sDeclared;

void portRulesDeclare(void) {
    size_t i;
    if (sDeclared) {
        return;
    }
    sDeclared = 1;
    for (i = 0; i < sizeof(kRules) / sizeof(kRules[0]); i++) {
        portSettingsDeclare(kRules[i].key, kRules[i].def, kRules[i].min, kRules[i].max);
    }
}

static int on(const char* key) {
    return portGameplus(key) != 0;
}

/* a rule 0.7.0 hadn't: on, and nobody in the session plays 0.7.0 (the game's own rule then, on every side) */
static int on071(const char* key) {
    return on(key) && portStateSyncRules071() != 0;
}

/* tests ($TTYD_RULE_TRACE=1): port/include/port/rules.h */
int portRuleTracing(void) {
    static int sTrace = -1;
    if (sTrace < 0) {
        const char* v = getenv("TTYD_RULE_TRACE");
        sTrace = v != NULL && v[0] == '1';
    }
    return sTrace;
}

static int sTraceHeld;

void portRuleTraceHold(int hold) {
    sTraceHeld = hold != 0;
}

void portRuleTrace(const char* key, int isOn, const char* fmt, ...) {
    static struct {
        const char* key;
        int told[2];
    } sKeys[160];
    static int sKeyCount;
    char what[160];
    va_list ap;
    int i;
    if (!portRuleTracing() || key == NULL || sTraceHeld) {
        return;
    }
    isOn = isOn != 0;
    for (i = 0; i < sKeyCount && strcmp(sKeys[i].key, key) != 0; i++) {
    }
    if (i == sKeyCount) {
        if (sKeyCount == (int)(sizeof(sKeys) / sizeof(sKeys[0]))) {
            return;
        }
        sKeys[sKeyCount].key = key; /* (the callers' string literals) */
        sKeys[sKeyCount].told[0] = sKeys[sKeyCount].told[1] = 0;
        sKeyCount++;
    }
    if (sKeys[i].told[isOn] >= 4) {
        return;
    }
    sKeys[i].told[isOn]++;
    va_start(ap, fmt);
    vsnprintf(what, sizeof(what), fmt, ap);
    va_end(ap);
    printf("[rule] %s %s: %s\n", key, isOn ? "on" : "off", what);
    fflush(stdout);
}

/* a battle a mode lent the game (a refight, a rush, a trial): it pays the file nothing and leaves nothing on it */
static int lentBattle(void) {
#ifdef TTYD_BACKEND_AURORA
    return portModeLending() != 0;
#else
    return 0;
#endif
}

static int crystalStars(void) {
    int i, n = 0;
    if (pouchGetPtr() == NULL) {
        return 0;
    }
    for (i = ITEM_DIAMOND_STAR; i <= ITEM_CRYSTAL_STAR; i++) {
        n += pouchCheckItem(i) != 0;
    }
    return n;
}

/* --- Remake item and badge data --- */

float portRulesPowerLiftStep(float step) {
    const int r = on("rules_power_lift");
    portRuleTrace("rules_power_lift", r, "a Power Lift arrow worth %.2f of a point", r ? 0.25f : step);
    return r ? 0.25f : step;
}

int portRulesSweetTreatPoisons(int count) {
    const int r = on("rules_sweet_treat");
    portRuleTrace("rules_sweet_treat", r, "Sweet Treat throws %d Poison Mushrooms", r && count > 2 ? 2 : count);
    return r && count > 2 ? 2 : count;
}

/* Mystery's roulette: no Dried Shroom; Thunder Bolt, Fire Flower and the
 * stronger attack items in; after the fourth Crystal Star the healing ones
 * grow (Ultra Shroom, Jammin' Jelly) and Thunder Bolt is Thunder Rage. Only
 * items Mystery's own script plays (battle_item_data.c ItemEvent_Naniga_Okorukana). */
static const int kMysteryEarly[] = {
    ITEM_MUSHROOM, ITEM_HONEY_SYRUP, ITEM_THUNDER_BOLT, ITEM_FIRE_FLOWER, ITEM_THUNDER_RAGE, ITEM_SHOOTING_STAR,
    ITEM_VOLT_SHROOM, ITEM_REPEL_CAPE, ITEM_STOPWATCH, ITEM_SLOW_SHROOM, ITEM_GRADUAL_SYRUP, ITEM_MUSHROOM, 0,
};
static const int kMysteryLate[] = {
    ITEM_ULTRA_SHROOM, ITEM_JAMMIN_JELLY, ITEM_THUNDER_RAGE, ITEM_FIRE_FLOWER, ITEM_THUNDER_RAGE, ITEM_SHOOTING_STAR,
    ITEM_VOLT_SHROOM, ITEM_REPEL_CAPE, ITEM_STOPWATCH, ITEM_SLOW_SHROOM, ITEM_GRADUAL_SYRUP, ITEM_SHOOTING_STAR, 0,
};

static int mysteryPlays(int item) {
    int i;
    for (i = 0; kMysteryEarly[i] != 0 && kMysteryEarly[i] != item; i++) {
    }
    if (kMysteryEarly[i] == 0) {
        for (i = 0; kMysteryLate[i] != 0 && kMysteryLate[i] != item; i++) {
        }
        return kMysteryLate[i] != 0;
    }
    return 1;
}

/* the linked remake's lists, if it has them (the change from the one to the other stays ours: the fourth star) */
static const int* mysteryLinked(const int** weights) {
    return on("rules_mystery_box") ? portRulesDataMystery(crystalStars() >= 4, weights, mysteryPlays) : NULL;
}

int portRulesMysteryPick(const int* table) {
    const int* weights = NULL;
    int n = 0, sum = 0, pick;
    const int linked = table == mysteryLinked(&weights);
    while (table[n] != 0) {
        sum += linked ? weights[n] : 0;
        n++;
    }
    pick = linked ? pbrPick(weights, n, irand(sum)) : irand(n);
    portRuleTrace("rules_mystery_box, stops", on("rules_mystery_box"), "on item 0x%X", (unsigned)table[pick]);
    return table[pick];
}

const int* portRulesMysteryTable(const int* original) {
    const int *weights, *linked;
    if (!on("rules_mystery_box")) {
        portRuleTrace("rules_mystery_box", 0, "Mystery's own roulette");
        return original;
    }
    if ((linked = mysteryLinked(&weights)) != NULL) {
        portRuleTrace("rules_mystery_box", 1, "the linked remake's roulette (%s)", crystalStars() >= 4 ? "late" : "early");
        return linked;
    }
    portRuleTrace("rules_mystery_box", 1, "the remake's roulette (%s)", crystalStars() >= 4 ? "late" : "early");
    return crystalStars() >= 4 ? kMysteryLate : kMysteryEarly;
}

int portRulesLotteryPrize(int rank, int item) {
    if (!on("rules_lottery")) {
        portRuleTrace("rules_lottery", 0, "rank %d's prize item %d", rank, item);
        return item;
    }
    portRuleTrace("rules_lottery", 1, "rank %d's prize item %d", rank,
                  item == ITEM_POWER_PLUS && rank == 0   ? ITEM_LUCKY_DAY
                  : item == ITEM_LUCKY_DAY && rank == 1 ? ITEM_POWER_PLUS
                                                         : item);
    if (item == ITEM_POWER_PLUS && rank == 0) {
        return ITEM_LUCKY_DAY;
    }
    if (item == ITEM_LUCKY_DAY && rank == 1) {
        return ITEM_POWER_PLUS;
    }
    return item;
}

int portRulesHazardPierces(struct BattleUnit* attacker) {
    if (attacker == NULL || attacker->currentKind != UNIT_SYSTEM) {
        return 0;
    }
    portRuleTrace("rules_hazard_pierce", on("rules_hazard_pierce"), "a stage hazard's hit %s defense",
                  on("rules_hazard_pierce") ? "goes through" : "meets");
    return on("rules_hazard_pierce");
}

int portRulesWakeChance(int percent, int attackerId, const BattleWeapon* weapon, const BattleUnit* target, int hurt) {
    const int r = on("rules_deep_sleep");
    int now = percent, hit = PBR_HIT_OTHER, linked = -1;
    const char* who = "a hit";
    if (r) {
        /* the remake's chance is the weapon's: Mario's and the partners' own attacks never wake a sleeper, one
         * charged up first always does, and what is no attack (poison, a burn) never does. The rest by the linked
         * remake's weapons, else by how hard it hits (pbrWake) */
        BattleUnit* u = attackerId != -5 ? BattleGetUnitPtr(_battleWorkPointer, attackerId) : NULL;
        const int mario = u != NULL && (u->currentKind == UNIT_MARIO || (u->currentKind >= TYPE_PARTNER_MIN &&
                                                                         u->currentKind < TYPE_PARTNER_MAX));
        /* (what the targets were picked for) */
        const BattleWeapon* w = weapon != NULL ? weapon : mario ? _battleWorkPointer->weaponTargets.weapon : NULL;
        if (u == NULL) {
            hit = PBR_HIT_NONE;
            who = "damage that is no attack";
        } else if (u->currentKind != UNIT_SYSTEM && BtlUnit_CheckStatus(u, STATUS_CHARGE)) {
            hit = PBR_HIT_CHARGED;
            who = "a charged attack";
        } else if (mario && !(w != NULL && w->itemId >= ITEM_GOLD_BAR && w->itemId < ITEM_POWER_JUMP)) {
            hit = PBR_HIT_OURS;
            who = "Mario's side's attack";
        } else {
            int other = -1;
            if (u->currentKind == UNIT_SYSTEM && w != NULL) {
                other = w->itemId >= ITEM_AUDIENCE_CAN && w->itemId <= ITEM_AUDIENCE_HAMMER
                            ? PORT_WAKE_THROWN + w->itemId - ITEM_AUDIENCE_CAN
                            : portStageWakeId(w, target->alliance);
            }
            linked = portRulesDataWake(w, other, u->currentKind);
            who = mario                             ? "Mario's side's item"
                  : u->currentKind != UNIT_SYSTEM   ? "an enemy's attack"
                  : other >= 0 && other < PORT_WAKE_FRAME ? "a throw from the audience"
                                                    : "the stage";
            portRuleTrace("rules_deep_sleep, by", 1, "%s", linked >= 0 ? "the linked remake's weapon" : "how hard it hits");
        }
        now = pbrWakeChance(r, percent, hit, linked, hurt);
    }
    portRuleTrace("rules_deep_sleep", r, "%s wakes a sleeper %d%% of the time", who, now);
    return now;
}

/* --- Status turns ("rules_status_turns") --- */

int portRulesStatusTurns(const struct BattleUnit* attacker, int type, int time, int chance) {
    const int kind = attacker != NULL ? attacker->currentKind : UNIT_NULL;
    int now = time, low, high;
    /* the game's own enemies only: Paper Cut's guests from other games (on the unused kinds past Bonetail) have
     * turns of their own */
    if (chance <= 0 || time <= 0 || attacker == NULL || attacker->alliance != 1 || kind < UNIT_GOOMBA ||
        kind > UNIT_BONETAIL) {
        return time;
    }
    if (type != 4 && !(type == 1 && (kind == UNIT_CRAZEE_DAYZEE || kind == UNIT_AMAZY_DAYZEE || kind == UNIT_BONETAIL)) &&
        !(type == 2 && kind == UNIT_X_YUX)) {
        return time;
    }
    if (on("rules_status_turns")) {
        const int linked = portRulesDataTurns(kind, type, &low, &high);
        /* one roll a hit that carries it, whether it then takes or not */
        now = pbrStatusTurns(1, time, linked, linked ? low : 0, linked ? high : 0,
                             linked && high > low ? irand(high - low + 1) : 0);
    }
    portRuleTrace("rules_status_turns", on("rules_status_turns"), "%s from enemy kind 0x%X: %d turns, %s the game's",
                  type == 4 ? "poison" : type == 1 ? "sleep" : "a stop", (unsigned)kind, now,
                  now < time ? "fewer than" : now > time ? "more than" : "as");
    return now;
}

/* --- Enemy levels ("rules_enemy_levels") --- */

int portRulesEnemyLevel(int kind, int level) {
    int now, r;
    if (level <= 0 || kind <= UNIT_NULL || kind > UNIT_BONETAIL) {
        return level; /* (Mario's side, the stage, and Paper Cut's guests from other games) */
    }
    r = on("rules_enemy_levels");
    now = pbrLevel(r, level, r ? portRulesDataLevel(kind) : 0);
    portRuleTrace("rules_enemy_levels", now != level, "enemy kind 0x%X: %s level %d", (unsigned)kind,
                  now != level ? "the linked remake's" : "the game's", now);
    return now;
}

/* --- No confusion in a Glitz Pit match with a condition ("rules_glitz_clear_head") --- */

int portRulesClearHead(const struct BattleUnit* target, int type, int time) {
    BattleWork* wp = _battleWorkPointer;
    if (type != 5 || time <= 0 || target == NULL || wp == NULL || wp->fbatInfo == NULL || wp->fbatInfo->ruleType == 0 ||
        !(target->currentKind == UNIT_MARIO ||
          (target->currentKind >= TYPE_PARTNER_MIN && target->currentKind < TYPE_PARTNER_MAX))) {
        return 0; /* (the arena's match script alone sets a condition) */
    }
    portRuleTrace("rules_glitz_clear_head", on("rules_glitz_clear_head"),
                  "confusion on Mario's side in a match with condition 0x%X: %s", (unsigned)wp->fbatInfo->ruleType,
                  on("rules_glitz_clear_head") ? "it misses" : "as the game rolls it");
    return on("rules_glitz_clear_head");
}

/* --- Merlee at level 99 ("rules_merlee_99") --- */

int portRulesMerleeRange(int range, int starShare, int level) {
    /* the game's own shares, but the one for Star Points, which do nothing for him any more */
    const int now = pbrMerlee(on("rules_merlee_99"), level, range, starShare);
    if (level >= 99) {
        portRuleTrace("rules_merlee_99", now != range, "Merlee's charm at level %d: Star Points %s", level,
                      now != range ? "left out" : "among them");
    }
    return now;
}

/* --- What the audience throws ("rules_audience_gifts") --- */

/* a session (each game its own copy, or none) and an unlinked game go by Paper Cut's own numbers, below */
#define THROW_TABLE_MAX 24 /* the longest of the game's lists and the end */

int portRulesThrowMax(int now) {
    int weights[4], n;
    if (!on("rules_audience_gifts")) {
        portRuleTrace("rules_audience_gifts", 0, "the crowd may throw %d", now);
        return now;
    }
    if (portRulesDataThrows(weights)) {
        n = pbrThrows(1, now, weights, irand(weights[0] + weights[1] + weights[2] + weights[3]));
    } else {
        n = pbrThrows(1, now, NULL, irand(PBR_THROW_ONE_IN));
    }
    portRuleTrace("rules_audience_gifts", 1, "the crowd may throw %d", n);
    return n;
}

int portRulesThrowRuled(void) {
    return on("rules_audience_gifts");
}

/* ours: the game's own lists, with stronger healing items from the third stage on and fewer rocks and cans; Luigi
 * never throws a rock */
static const int* ownGifts(int type, int rank, const int* table) {
    static int sTable[THROW_TABLE_MAX * 2];
    int i;
    for (i = 0; table[i * 2] != 0 && i < THROW_TABLE_MAX - 1; i++) {
        int item = table[i * 2], weight = table[i * 2 + 1];
        if (rank >= 2) {
            item = item == ITEM_MUSHROOM ? ITEM_SUPER_SHROOM : item == ITEM_HONEY_SYRUP ? ITEM_MAPLE_SYRUP : item;
        }
        if (item == ITEM_AUDIENCE_ROCK || item == ITEM_AUDIENCE_CAN) {
            weight = pbrJunk(weight, type == AUDIENCE_LUIGI);
        }
        sTable[i * 2] = item;
        sTable[i * 2 + 1] = weight;
    }
    sTable[i * 2] = sTable[i * 2 + 1] = 0;
    return sTable;
}

const int* portRulesThrowTable(int type, const int* table) {
    const int rank = pouchGetPtr()->rank;
    const int* linked;
    if (!on("rules_audience_gifts")) {
        return table;
    }
    linked = portRulesDataAudience(type, rank - 1);
    portRuleTrace("rules_audience_gifts", 1, "a throw of audience type %d on stage %d: %s list", type, rank,
                  linked != NULL ? "the linked remake's" : "Paper Cut's");
    return linked != NULL ? linked : ownGifts(type, rank, table);
}

/* a gift nobody has a use for now isn't thrown: a Life Shroom while a partner is down, a bag item without a free place
 * (one a living thief holds is kept for what it stole) */
int portRulesThrowDropped(int item) {
    BattleWork* wp = _battleWorkPointer;
    PouchData* pouch = pouchGetPtr();
    const char* why = NULL;
    int i;
    if (!on("rules_audience_gifts")) {
        return 0;
    }
    if (item == ITEM_LIFE_SHROOM) {
        const BattleUnit* partner = BattleGetPartyPtr(wp);
        if (partner != NULL && partner->currentHp < 1) {
            why = "the partner is down";
        }
        for (i = 1; i < 8; i++) {
            if ((pouch->partyData[i].flags & 1) && pouch->partyData[i].currentHP < 1) {
                why = "a partner is down";
            }
        }
    }
    if (item >= ITEM_THUNDER_BOLT && item < ITEM_AUDIENCE_CAN) {
        if (pouchGetEmptyHaveItemCnt() <= 0) {
            why = "the bag is full";
        }
        for (i = 0; i < BATTLE_UNIT_MAX; i++) {
            const BattleUnit* u = wp->units[i];
            if (u != NULL && u->alliance == 1 && u->currentHp > 0 && u->heldItem >= ITEM_THUNDER_BOLT &&
                u->heldItem < ITEM_AUDIENCE_CAN && (u->flags & UNIT_FLAG_HOLDING_STOLEN_ITEM)) {
                why = "a thief holds an item";
            }
        }
    }
    portRuleTrace("rules_audience_gifts", 1, "item 0x%X picked%s%s", (unsigned)item, why != NULL ? ", not thrown: " : "",
                  why != NULL ? why : "");
    return why != NULL;
}

/* --- Mercy for a hurt Mario ("rules_hurt_mercy") --- */

#define MERCY_STATUS 25 /* percent, unlinked and online: a sleeping or ailing Mario's fork or water */
#define MERCY_COINS 5   /* what falls on him in place of the scenery */

/* the percent of a mercy (PORT_MERCY_*) now: the linked remake's, else ours by his HP */
static int mercyPercent(int what) {
    const BattleUnit* mario = BattleGetMarioPtr(_battleWorkPointer);
    int step[2], percent[2];
    if (mario == NULL) {
        return 0;
    }
    if (what == PORT_MERCY_FORK || what == PORT_MERCY_WATER) {
        return portRulesDataMercy(what, step, percent) ? percent[0] : MERCY_STATUS;
    }
    return pbrMercyChance(1, portRulesDataMercy(what, step, percent), mario->currentHp, mario->maxHp, step, percent);
}

static int mercyRoll(int what, const char* name) {
    int percent, took;
    if (!on("rules_hurt_mercy")) {
        portRuleTrace("rules_hurt_mercy", 0, "%s: as the game has it", name);
        return 0;
    }
    percent = mercyPercent(what);
    took = percent > 0 && irand(100) < percent;
    portRuleTrace("rules_hurt_mercy", 1, "%s: %d%%, %s", name, percent, took ? "taken" : "not taken");
    return took;
}

int portRulesMercyThrow(int type, int item) {
    BattleWork* wp = _battleWorkPointer;
    const int gives = type == AUDIENCE_TOAD || type == AUDIENCE_LUIGI;
    if (!on("rules_hurt_mercy") || (wp->flags & (BATTLE_FLAG_LECTURE_LOCK_ALL | BATTLE_FLAG_LECTURE_JUMP |
                                                   BATTLE_FLAG_LECTURE_HAMMER | BATTLE_FLAG_LECTURE_SPECIAL |
                                                   BATTLE_FLAG_LECTURE_MENU | BATTLE_FLAG_LECTURE_STEP2))) {
        return item; /* (Frankly's lessons throw what they teach with) */
    }
    if (gives) {
        /* (no gift before the first one's lesson has been seen: BattleAudienceItemOn) */
        return swGet(GSWF_ITEM_TUTORIAL_SEEN) && mercyRoll(PORT_MERCY_HEART, "a heart for Mario") ? ITEM_HEART : item;
    }
    return mercyRoll(PORT_MERCY_THROW, "a throw held back") ? -1 : item;
}

/* TRUE when a falling wall's weapon can hit Mario */
static int hitsMario(const BattleWeapon* w) {
    return w->hpDamageFn != NULL && !(w->targetClassFlags & (TARGET_CLASS_NO_MARIO | TARGET_CLASS_NO_OPPOSING_ALLIANCE));
}

void portRulesMercyWalls(int* a1, int* a2, int* b) {
    BattleWork* wp = _battleWorkPointer;
    const BattleStageData* stage = wp->fbatInfo->setup->stageData;
    const int front = *a1 && hitsMario(&stage->bgAWeapon);
    const int back = *b && hitsMario(&stage->bgBWeapon);
    if ((front || back) && mercyRoll(PORT_MERCY_WALLS, "falling walls")) {
        /* (the harmless middle layer stays up with the one it was to fall with) */
        *a1 = front ? 0 : *a1;
        *b = back ? 0 : *b;
        *a2 = 0;
    }
}

int portRulesMercyNozzle(void) {
    return portStageNozzleAtMario() && mercyRoll(PORT_MERCY_NOZZLE, "the nozzles");
}

int portRulesMercyFall(const struct BattleUnit* target, int hasFork, int hasWater) {
    static const s32 kBad[] = {STATUS_STOP, STATUS_DIZZY, STATUS_POISON, STATUS_CONFUSE, STATUS_BURN, STATUS_FREEZE,
                               STATUS_TINY, STATUS_ATTACK_DOWN, STATUS_DEFENSE_DOWN, STATUS_FLIPPED, STATUS_SLOW,
                               STATUS_FRIGHT, STATUS_ELECTRIC};
    BattleUnit* mario = BattleGetMarioPtr(_battleWorkPointer);
    unsigned i;
    if (target == NULL || target != mario) {
        return PORT_MERCY_FALL_NONE;
    }
    if (BtlUnit_CheckStatus(mario, STATUS_SLEEP)) {
        return hasFork && mercyRoll(PORT_MERCY_FORK, "something falls on a sleeping Mario") ? PORT_MERCY_FALL_FORK
                                                                                            : PORT_MERCY_FALL_NONE;
    }
    for (i = 0; i < sizeof(kBad) / sizeof(kBad[0]); i++) {
        if (BtlUnit_CheckStatus(mario, kBad[i])) {
            return hasWater && mercyRoll(PORT_MERCY_WATER, "something falls on an ailing Mario") ? PORT_MERCY_FALL_WATER
                                                                                                 : PORT_MERCY_FALL_NONE;
        }
    }
    return mercyRoll(PORT_MERCY_COINS, "something falls on Mario") ? PORT_MERCY_FALL_COINS : PORT_MERCY_FALL_NONE;
}

void portRulesMercyCoins(float x, float y, float z) {
    int i;
    for (i = 0; i < MERCY_COINS; i++) {
        effCoinN64Entry(0, 0, x + (float)(i - MERCY_COINS / 2) * 12.0f, y + (float)(i & 1) * 10.0f, z, 1.0f);
    }
    psndSFXOn("SFX_COIN_GET1");
    /* a mode's battle pays the file nothing; in a shared one player 1's game counts the coins for all */
    if (!lentBattle() && (!portStateSyncSharedBattle() || portStateSyncBattleSelf() == 0)) {
        pouchAddCoin(MERCY_COINS);
    }
}

/* --- Appeal's Star Power ("remake_balance") --- */

/* the base Appeal's Star Power is counted from in the player's own remake (its battle parameters, read once for each
 * linked folder); the game's 25 with none linked. The row's name is a key: port/remake_names.h */
int portRulesAppealOwn(void) {
    static int sBase = 25;
    static int sReadFor = -2;
    const int version = rtRemakeVersion();
    static const char kRel[] = "data/battle/data_Parameter.elf.zst";
    RtElf* e;
    if (version == sReadFor) {
        return sBase;
    }
    sReadFor = version;
    sBase = 25;
    if (version != RT_REMAKE_SUPPORTED || (e = rtElfLoad(kRel)) == NULL) {
        return sBase;
    }
    {
        const RtSym* s = rtElfSymSuffix(e, "6s_DataE");
        const long n = rtElfNum(e, "DataNumE");
        long i;
        if (s != NULL && n > 0 && rtElfCheckTable(kRel, s, 24, n)) {
            for (i = 0; i < n; i++) {
                const char* name = rtElfStr(e, s, (uint64_t)i * 24);
                if (name != NULL && rtNameEq("#he43c467f6a9dcd7d", name)) {
                    const float v = rtElfF32(e, s, (uint64_t)i * 24 + 8);
                    if (v >= 1.0f && v <= 100.0f) {
                        sBase = (int)v;
                    }
                    break;
                }
            }
        }
    }
    rtElfFree(e);
    portRuleTrace("remake_balance", portGameplus("remake_balance"), "Appeal's base read from the linked remake");
    return sBase;
}

int portRulesAppealBase(int base) {
    const int r = portGameplus("remake_balance") != 0;
    const int own = r ? portStateSyncRules071() : 0;
    const int now = pbrAppeal(r, base, own);
    portRuleTrace("remake_balance, Appeal", r, "Appeal counts from %s", now > base ? "the remake's base" : "the game's base");
    return now;
}

/* --- A move's Star Power ("remake_balance"), with the remake linked; without, and online, gameplus_pc.c's
 * portStarPowerRemake --- */

BreakSlotReel* BattleBreakSlotReelGetPtr(s32 no);    /* battle_break_slot.c */
s32 BattleAudience_GetPPAudienceNumKind(s32 type); /* battle_audience.c */

static const BattleWeapon* sStylishMove; /* the move whose Stylish counts next */
static int sBingoCard;                   /* the card of the row the boost that runs came from */

void portStarPowerStylish(const BattleWeapon* weapon) {
    sStylishMove = weapon;
}

static int inDanger(const BattleUnit* unit) { /* 0 Danger, 1 Peril, -1 neither */
    return unit == NULL                                ? -1
           : (unit->statusFlags & STATUS_FLAG_PERIL)   ? 1
           : (unit->statusFlags & STATUS_FLAG_DANGER) ? 0
                                                       : -1;
}

int portStarPowerLinked(const struct StarPowerInfo* info, int* gain, int* bingoChance) {
    const BattleWeapon* stylish = sStylishMove != NULL ? sStylishMove : info->weapon;
    const int mario = inDanger(BattleGetMarioPtr(_battleWorkPointer));
    const int partner = inDanger(BattleGetPartyPtr(_battleWorkPointer));
    PortStarPower p;
    float crowd = 0.0f, more = 1.0f;
    int i, members = 0;
    sStylishMove = NULL;
    if (!on071("remake_balance") || !portRulesDataStarPower(info->weapon, stylish, &p)) {
        return 0;
    }
    for (i = 0; i < PORT_AUDIENCE_KINDS; i++) {
        const int n = BattleAudience_GetPPAudienceNumKind(i);
        crowd += p.crowd[i] * (float)n;
        members += n;
    }
    more *= mario >= 0 ? p.mario[mario] : 1.0f;
    more *= partner >= 0 ? p.partner[partner] : 1.0f;
    more *= BattleBreakSlot_GetBreakTurn() >= 1 ? p.bingo[sBingoCard] : 1.0f;
    *gain = pbrStarPower(sqrtf(crowd), info->spAcSuccessMultiplier > 0.0f ? p.command * info->spAcSuccessMultiplier : 0.0f,
                         info->stylishCommandMultiplier != 0 ? p.stylish : 0.0f, p.done, more);
    *bingoChance = info->bingoSlotChance != 0 ? p.bingoChance : 0;
    portRuleTrace(info->spAcSuccessMultiplier > 0.0f     ? "remake_balance, Star Power, command"
                  : info->stylishCommandMultiplier != 0 ? "remake_balance, Star Power, Stylish alone"
                                                         : "remake_balance, Star Power, neither",
                  1, "%d hundredths from %d of the crowd (command %d%%, Stylish %d, Mario %d, partner %d, boost %d)", *gain,
                  members, (int)(info->spAcSuccessMultiplier * 100.0f), info->stylishCommandMultiplier != 0, mario, partner,
                  (int)BattleBreakSlot_GetBreakTurn());
    return 1;
}

/* the boost's card: read as the boost starts (the reels go on to other cards while it runs) */
static void starPowerFrame(void) {
    static int sTurns;
    static int sIn;
    const int in = seqGetSeq() == SEQ_BATTLE && _battleWorkPointer != NULL && BattleAudienceBaseGetPtr() != NULL;
    int turns;
    if (!in) {
        sTurns = sIn = 0;
        sStylishMove = NULL;
        return;
    }
    if (!sIn) {
        PortStarPower p;
        sIn = 1;
        if (on071("remake_balance")) {
            portRulesDataStarPower(NULL, NULL, &p); /* (read as the battle opens) */
        }
    }
    turns = BattleBreakSlot_GetBreakTurn();
    if (turns > sTurns) {
        const int card = BattleBreakSlotReelGetPtr(0)->item;
        sBingoCard = card >= 0 && card < 4 ? card : 0;
    }
    sTurns = turns;
}

/* --- The linked remake's prices of badges ("rules_badge_prices"): in the item table itself, so shelves, sales, the
 * shops' books and the Journal agree. Out again when it is off, in every online session (each game's prices are the
 * GameCube's there) and in a file whose seed counts on the game's prices (the open world's, Archipelago's) --- */

static int sShopPricesIn; /* a shop's own selling prices are in the table (evt_shop.c) */

void portRulesShopPrices(int in) {
    sShopPricesIn = in;
}

#define PRICED (BADGE_MAX - ITEM_GOLD_BAR_X3) /* items from the three Gold Bars to the last badge */
static u16 sGamePrice[PRICED][3]; /* as the game has them, taken on the first frame */
static u16 sMinePrice[PRICED][3]; /* the linked remake's, 0 none; kept: it is unlinked, or online, when they go out */

static u16* priceOf(int i, int which) {
    ItemData* d = &itemDataTable[ITEM_GOLD_BAR_X3 + i];
    return which == 0 ? &d->buy_price : which == 1 ? &d->discount_price : &d->sell_price;
}

static void badgePrices(void) {
    static int sKept, sRead, sWas = -1;
    int i, n, item, price[3], changed = 0, wrong = 0, others = 0;
    const int rule = on071("rules_badge_prices");
    const int want = pbrPricesWanted(rule, rule && portRulesDataPrice(0, &item, price), portStateSyncOn(),
                                     portOpenOn() || portOpenApFile() || portApNativeOn() || portApSessionOn() || portPcApFile());
    if (!sKept) {
        for (i = 0; i < PRICED * 3; i++) {
            sGamePrice[i / 3][i % 3] = *priceOf(i / 3, i % 3);
        }
        sKept = 1;
    }
    if (seqGetSeq() != SEQ_GAME) {
        sShopPricesIn = 0; /* (a shop left without its close) */
    }
    if (sShopPricesIn) {
        return;
    }
    for (i = 0; !want && !sRead && i < PRICED * 3; i++) {
        others |= *priceOf(i / 3, i % 3) != sGamePrice[i / 3][i % 3]; /* (a resumed game with them in) */
    }
    if (want ? sWas != 1 : others) {
        for (i = 0; portRulesDataPrice(i, &item, price); i++) {
            for (n = 0; n < 3 && item >= ITEM_GOLD_BAR_X3 && item < ITEM_GOLD_BAR_X3 + PRICED; n++) {
                sMinePrice[item - ITEM_GOLD_BAR_X3][n] = (u16)price[n];
            }
            sRead = 1;
        }
    }
    if (!sRead) {
        if (sWas != want) {
            portRuleTrace("rules_badge_prices", want, "no remake linked: the game's prices");
        }
        sWas = want;
        return;
    }
    for (i = 0; i < PRICED; i++) {
        for (n = 0; n < 3; n++) {
            /* only from the game's own price to the remake's and back: another feature's price stays */
            const u16 mine = sMinePrice[i][n], game = sGamePrice[i][n];
            u16* at = priceOf(i, n);
            const u16 next = (u16)pbrPriceNext(*at, game, mine, want);
            changed += next != *at;
            *at = next;
        }
        if (sMinePrice[i][0] > 0) {
            wrong += *priceOf(i, 2) >= *priceOf(i, 1) || *priceOf(i, 1) >= *priceOf(i, 0);
        }
    }
    if (sWas != want) {
        portRuleTrace("rules_badge_prices", want, "%d prices %s, %d items out of order; Power Jump %d, %d, %d", changed,
                      want ? "from the linked remake" : "back to the game's", wrong, itemDataTable[ITEM_POWER_JUMP].buy_price,
                      itemDataTable[ITEM_POWER_JUMP].discount_price, itemDataTable[ITEM_POWER_JUMP].sell_price);
    }
    sWas = want;
}

/* the data tables the rules change, kept as the game had them */
static void sleepySheep(int want) {
    static int sApplied, sSaid = -1;
    static s8 sTime;
    if (want != sSaid) { /* (tests: the first frame's, and each change) */
        sSaid = want;
        portRuleTrace("rules_sleepy_sheep", want, "Sleepy Sheep puts foes to sleep for %d turns",
                      want ? 3 : (sApplied ? sTime : ItemWeaponData_Nemure_Yoikoyo.sleepTime));
    }
    if (want == sApplied) {
        return;
    }
    if (want) {
        sTime = ItemWeaponData_Nemure_Yoikoyo.sleepTime;
        ItemWeaponData_Nemure_Yoikoyo.sleepTime = 3;
    } else {
        ItemWeaponData_Nemure_Yoikoyo.sleepTime = sTime;
    }
    sApplied = want;
}

/* --- Charlieton in the Pit ("rules_pit_shop") ---
 * With a remake linked, its shop: the goods, which of them have a fixed price, what the floor adds to the others'
 * and the most he asks are read from the player's files; online the host's for everyone. Without one (or with a
 * 0.7.0 friend) 0.7.0's: the game's goods and prices, with Ultra Shroom and Jammin' Jelly too. */
#define PIT_GOODS 8 /* (the table has nine places, the last its end: evt_badgeshop.c) */
typedef struct PitShop {
    int n;    /* 0: not the remake's */
    int add;  /* an item costs its price x (floor + add) / 10 */
    int most; /* 0 none */
    int good[PIT_GOODS]; /* item | its fixed price (0 none) << 12 */
} PitShop;

/* our item by the remake's name for it: both name an item alike after their own first words ("in_...") */
static int itemOfRemake(const char* name) {
    const char* tail = strchr(name, '_');
    int i, k;
    tail = tail != NULL ? strchr(tail + 1, '_') : NULL;
    for (i = 1; tail != NULL && i < ITEM_TYPE_MAX; i++) {
        const char* own = itemDataTable[i].name;
        if (own == NULL || strncmp(own, "in_", 3) != 0) {
            continue;
        }
        for (k = 0; own[3 + k] != '\0' && tolower((unsigned char)own[3 + k]) == tolower((unsigned char)tail[1 + k]); k++) {
        }
        if (own[3 + k] == '\0' && tail[1 + k] == '\0') {
            return i;
        }
    }
    return 0;
}

static int pitRead(PitShop* p) {
    static const char kUi[] = "data/data_ui.elf.zst", kField[] = "data/param/data_param_field.elf.zst";
    RtElf* e = rtElfLoad(kUi);
    const RtSym* s = e != NULL ? rtElfSymSuffix(e, "12s_UIShopDataE") : NULL;
    long i, count = s != NULL ? (long)(s->size / 24) : 0;
    int in = 0;
    memset(p, 0, sizeof(*p));
    /* rows of 24 bytes: the shop's name on its first good's, the item, its fixed price */
    for (i = 0; i < count; i++) {
        const char* shop = rtElfStr(e, s, (uint64_t)i * 24);
        const char* item = rtElfStr(e, s, (uint64_t)i * 24 + 8);
        const unsigned price = rtElfU32(e, s, (uint64_t)i * 24 + 16);
        if (shop != NULL) {
            in = strcmp(shop, "badge_bottakuru100_table") == 0;
        }
        if (in && item != NULL) {
            const int own = itemOfRemake(item);
            if (own == 0 || price > 999 || p->n >= PIT_GOODS) {
                rtElfFree(e);
                return 0;
            }
            p->good[p->n++] = own | (int)price << 12;
        }
    }
    if (e != NULL) {
        rtElfFree(e);
    }
    if (p->n == 0 || (e = rtElfLoad(kField)) == NULL) {
        return 0;
    }
    /* the parameters, as Appeal's (portRulesAppealOwn): a name and its number */
    s = rtElfSymSuffix(e, "6s_dataE");
    count = s != NULL ? (long)(s->size / 24) : 0;
    for (i = 0; i < count; i++) {
        const char* name = rtElfStr(e, s, (uint64_t)i * 24);
        const float v = rtElfF32(e, s, (uint64_t)i * 24 + 8);
        if (name != NULL && v >= 1.0f && v <= 9999.0f) {
            if (rtNameEq("#hb1069c88d38fe1a5", name)) {
                p->add = (int)v;
            } else if (rtNameEq("#ha694125ab0b6f8d2", name)) {
                p->most = (int)v;
            }
        }
    }
    rtElfFree(e);
    return p->add > 0 && p->most > 0;
}

/* this game's own: read once for a linked remake, when the rule first asks */
static const PitShop* pitOwn(void) {
    static PitShop sShop;
    static int sReadFor = -2;
    const int version = rtRemakeVersion();
    if (version != sReadFor) {
        sReadFor = version;
        if (version != RT_REMAKE_SUPPORTED || !pitRead(&sShop)) {
            memset(&sShop, 0, sizeof(sShop));
        }
        portRuleTrace("rules_pit_shop", on("rules_pit_shop"), "the Pit's shop is %s",
                      sShop.n > 0 ? "the linked remake's" : "our own");
    }
    return &sShop;
}

size_t portRulesPitShare(char* out, size_t cap) {
    const PitShop* p;
    size_t n = 0;
    int i;
    if (!on("rules_pit_shop") || !portStateSyncRules071() || (p = pitOwn())->n == 0 || cap < 40 * (PIT_GOODS + 3)) {
        return 0;
    }
    n += (size_t)snprintf(out + n, cap - n, "rules071_pit=%d\nrules071_pit_add=%d\nrules071_pit_most=%d\n", p->n, p->add,
                          p->most);
    for (i = 0; i < p->n; i++) {
        n += (size_t)snprintf(out + n, cap - n, "rules071_pit_%d=%d\n", i, p->good[i]);
    }
    return n;
}

/* the session's shop now; n 0: 0.7.0's */
static PitShop pitNow(void) {
    const PitShop* own = pitOwn();
    PitShop p = {0};
    char key[24];
    int i;
    p.n = portStateSyncRuleValue("rules071_pit", own->n);
    p.add = portStateSyncRuleValue("rules071_pit_add", own->add);
    p.most = portStateSyncRuleValue("rules071_pit_most", own->most);
    if (p.n < 0 || p.n > PIT_GOODS || p.add <= 0 || p.most <= 0) {
        p.n = 0;
    }
    for (i = 0; i < p.n; i++) {
        snprintf(key, sizeof(key), "rules071_pit_%d", i);
        p.good[i] = portStateSyncRuleValue(key, own->good[i]);
        if ((p.good[i] & 0xFFF) == 0 || (p.good[i] & 0xFFF) >= ITEM_TYPE_MAX) {
            p.n = 0;
        }
    }
    return p;
}

static void pitShop(int want) {
    static int sApplied, sSaid = -1;
    static s32 sOwn[PIT_GOODS + 1];
    int n = 0;
    PitShop shop = {0};
    if (want != sSaid) {
        sSaid = want;
        portRuleTrace("rules_pit_shop", want, "the Pit's Charlieton %s Ultra Shrooms and Jammin' Jellies",
                      want ? "sells" : "has no");
    }
    if (want) {
        shop = pitNow();
        want = shop.n > 0 ? 2 : 1;
    }
    if (want == sApplied) {
        return;
    }
    if (sApplied == 0) {
        memcpy(sOwn, badge_bottakuru100_table, sizeof(sOwn));
    } else {
        memcpy(badge_bottakuru100_table, sOwn, sizeof(sOwn));
    }
    if (want == 2) {
        for (n = 0; n < shop.n; n++) {
            badge_bottakuru100_table[n] = shop.good[n] & 0xFFF;
        }
        badge_bottakuru100_table[n] = 0;
    } else if (want == 1) {
        while (badge_bottakuru100_table[n] != 0) {
            n++;
        }
        badge_bottakuru100_table[n] = ITEM_ULTRA_SHROOM;
        badge_bottakuru100_table[n + 1] = ITEM_JAMMIN_JELLY;
        badge_bottakuru100_table[n + 2] = 0;
    }
    sApplied = want;
    if (portRuleTracing()) { /* (tests: what he sells, and for how much on floors 10, 50 and 90) */
        for (n = 0; badge_bottakuru100_table[n] != 0; n++) {
            const int item = badge_bottakuru100_table[n], buy = itemDataTable[item].buy_price;
            printf("[rule] pit shop good %d: item 0x%X, %d / %d / %d coins\n", n + 1, item, portRulesPitPrice(item, buy, 9),
                   portRulesPitPrice(item, buy, 49), portRulesPitPrice(item, buy, 89));
        }
    }
}

/* What the Pit's Charlieton asks on floor GSW_JON_FLOOR: the game's price (its buy_price x (floor + 11) / 10), or the
 * linked remake's */
int portRulesPitPrice(int item, int buy, int floor) {
    int price = (floor + 11) * buy / 10;
    if (on("rules_pit_shop")) {
        const PitShop shop = pitNow();
        int i;
        if (shop.n > 0) {
            price = (floor + shop.add) * buy / 10;
            for (i = 0; i < shop.n; i++) {
                if ((shop.good[i] & 0xFFF) == item && shop.good[i] >> 12 > 0) {
                    price = shop.good[i] >> 12;
                }
            }
            price = price > shop.most ? shop.most : price;
        }
    }
    portRuleTrace("rules_pit_shop", on("rules_pit_shop"), "floor %d: item 0x%X costs %d", floor, item, price);
    return price;
}

/* A Trouble's reward of 20 coins becomes 30. The rewards are paid by evt_sub_get_coin (evt_sub.c, its
 * "iraiCoin" window: the Trouble Center's own, used by nothing else), which asks here as it starts, so the
 * window shows the 30 too. Before, a 20-coin gain within 10 s of any Trouble solved paid 10 more (an item
 * reward, then a sale for 20), and a real one was missed with the coins near the cap. */
int portRulesTroubleCoins(int coins) {
    if (coins == 20) {
        portRuleTrace("rules_trouble_coins", on("rules_trouble_coins"), "a Trouble's reward of %d coins",
                      on("rules_trouble_coins") ? 30 : 20);
    }
    return coins == 20 && on("rules_trouble_coins") ? 30 : coins; /* (asked on each of the window's frames) */
}

/* the coins a boss pays (chapter 1-2 bosses 50, 3-5 100, 6-8 200) */
static int bossCoins(int kind) {
    switch (kind) {
        case UNIT_BLOOPER:
        case UNIT_GOLD_FUZZY:
        case UNIT_HOOKTAIL:
        case UNIT_MAGNUS:
        case UNIT_BELDAM_CHAPTER2:
            return 50;
        case UNIT_MACHO_GRUBBA:
        case UNIT_RAWK_HAWK:
        case UNIT_DOOPLISS_CHAPTER4_FIGHT2:
        case UNIT_CORTEZ:
        case UNIT_LORD_CRUMP_CHAPTER5:
            return 100;
        case UNIT_SMORG:
        case UNIT_MAGNUS2_0:
        case UNIT_GLOOMTAIL:
        case UNIT_BELDAM_CHAPTER8:
        case UNIT_DOOPLISS_CHAPTER8:
        case UNIT_BOWSER_CHAPTER8:
        case UNIT_GRODUS:
            return 200;
        case UNIT_BONETAIL:
            return 999;
    }
    return 0;
}

/* --- Running again ("rules_run_streak") --- */

static int sRunRate = 100; /* this battle's own rate, before the streak */

static int runStreak(void) {
    return (swGet(PORT_GSWF_RUN_STREAK_FIRST) ? 1 : 0) + (swGet(PORT_GSWF_RUN_STREAK_LAST) ? 2 : 0);
}

static void runStreakSet(int streak) {
    int i;
    for (i = 0; i < 2; i++) {
        if (streak & (1 << i)) {
            swSet(PORT_GSWF_RUN_STREAK_FIRST + i);
        } else {
            swClear(PORT_GSWF_RUN_STREAK_FIRST + i);
        }
    }
}

/* how many battles run from count at most: the linked remake's number, else ours */
static int runStreakMost(void) {
    return pbrStreakMost(portRulesDataRunStreak());
}

/* the file's streak counts here: the rule on, the file's own battle, and in a shared battle only player 1's game writes
 * (the others get it with the story's flags) */
static int runStreakCounts(int writing) {
    if (!on("rules_run_streak") || lentBattle()) {
        return 0;
    }
    return !writing || !portStateSyncSharedBattle() || portStateSyncBattleSelf() == 0;
}

static int runStreakRate(int rate) {
    int now = rate;
    sRunRate = rate;
    if (rate >= 100) {
        return rate;
    }
    if (runStreakCounts(0)) {
        const int most = runStreakMost();
        now = pbrRunStart(1, rate, runStreak(), most);
        portRuleTrace("rules_run_streak", 1, "ran away %d times in a row (%d count): the gauge starts at %d, not %d",
                      runStreak(), most, now, rate);
    } else {
        portRuleTrace("rules_run_streak", 0, "the gauge starts at %d", rate);
    }
    return now;
}

void portRulesRanAway(int away) {
    if (runStreakCounts(1)) {
        const int was = runStreak(), now = pbrRunStreakNext(was, sRunRate, away, runStreakMost());
        if (now != was) {
            runStreakSet(now);
        }
        portRuleTrace("rules_run_streak", 1, "%s: the streak %d, was %d", away ? "got away" : "the try failed", now, was);
    }
}

static void runStreakWon(void) {
    if (runStreakCounts(1) && runStreak() != 0) {
        portRuleTrace("rules_run_streak", 1, "a battle won: the streak 0, was %d", runStreak());
        runStreakSet(0);
    }
}

/* 0.7.1's bounties: the battle whose bounty a boss's is in the linked remake (its area's file and the name there), and
 * Paper Cut's own amount without one: 0.7.0's by chapter, and the same steps for the bosses it had left out. The names
 * are keys (port/remake_names.h) */
static const struct {
    short kind;
    short own; /* -1: she pays nothing yet (her battle's file is read as it opens) */
    const char* area;
    const char* group;
} kBounties[] = {
    {UNIT_BLOOPER, 50, "tik", "#hb09db68c91f09903"},
    {UNIT_GOLD_FUZZY, 50, "hei", "#h727d18a59d064a99"},
    {UNIT_HOOKTAIL, 50, "gon", "#h525263f2ed1e9922"},
    {UNIT_MAGNUS, 50, "mri", "#hcf9ea0079ac328f1"},
    {UNIT_BELDAM_CHAPTER2, 50, "win", "#h3803c541b9a8a489"},
    {UNIT_MACHO_GRUBBA, 100, "tou", "#h7869f0bccdcb786d"},
    {UNIT_RAWK_HAWK, 100, "tou", "#h5a128ccf2ec9ae87"},
    {UNIT_DOOPLISS_CHAPTER4_FIGHT1, 100, "jin", "#h0c33d030c4d6ff4f"},
    {UNIT_DOOPLISS_CHAPTER4_FIGHT2, 100, "jin", "#h081b24f00997b041"},
    {UNIT_ATOMIC_BOO, 100, "jin", "#h0e010eceb0d719ab"},
    {UNIT_CORTEZ, 100, "muj", "#hbca916d94e1fbd4b"},
    {UNIT_LORD_CRUMP_CHAPTER5, 100, "muj", "#h624dda38bf1b4f5f"},
    {UNIT_SMORG, 200, "rsh", "#h4dd2768c02fc7953"},
    {UNIT_MAGNUS2_0, 200, "aji", "#hf76e6c1d9705ecfb"},
    {UNIT_GLOOMTAIL, 200, "las", "#h22ca53dae1f2fbc9"},
    {UNIT_BELDAM_CHAPTER8, 200, "las", "#h9ce382f0ecd24e93"},
    {UNIT_DOOPLISS_CHAPTER8, 200, "las", "#h9ce382f0ecd24e93"},
    {UNIT_BOWSER_CHAPTER8, 200, "las", "#h1427612062e765bd"},
    {UNIT_GRODUS, 200, "las", "#hb7b7131a461699c7"},
    {UNIT_SHADOW_QUEEN_PEACH, -1, "las", "#hb286e861ca5afd1a"},
    {UNIT_SHADOW_QUEEN_DEMON, 200, "las", "#hb286e861ca5afd1a"},
    {UNIT_BONETAIL, 999, "jon", "#hd73d1df6d012f144"},
};

static int sBossCoins; /* the most a boss in this battle pays */
static int sBossCoinsPaid; /* what the last battle won paid (the results screen shows it) */

/* what this battle pays by 0.7.1's rule: a boss's battle or a floor of the Pit; 0 any other */
static int bountyNow(const BattleWork* wp) {
    const BattleGroupSetup* group = wp->fbatInfo != NULL && wp->fbatInfo->setup != NULL ? wp->fbatInfo->setup->groupSetup : NULL;
    const char* pit = portJonGroupName(group);
    int i, most = 0, linked;
    if (portDarkBooFighting()) {
        return 0; /* (Paper Cut's own, to be fought again and again) */
    }
    for (i = 0; i < BATTLE_UNIT_MAX; i++) {
        const BattleUnit* u = wp->units[i];
        unsigned k;
        for (k = 0; u != NULL && u->alliance == 1 && k < sizeof(kBounties) / sizeof(kBounties[0]); k++) {
            if (kBounties[k].kind != u->currentKind) {
                continue;
            }
            linked = portRulesDataBounty(kBounties[k].area, kBounties[k].group);
            linked = pbrBounty(1, kBounties[k].own, linked);
            most = linked > most ? linked : most;
            pit = NULL; /* (Bonetail's floor) */
        }
    }
    if (pit != NULL) {
        most = pbrBounty(1, pbrPitBounty(swByteGet(GSW_JON_FLOOR)), portRulesDataBounty("jon", pit));
    }
    return most;
}

static void bossSeen(void) {
    BattleWork* wp = _battleWorkPointer;
    int i;
    if (seqGetSeq() != SEQ_BATTLE || wp == NULL) {
        sBossCoins = 0;
        return;
    }
    if (on071("rules_boss_coins")) {
        const int now = bountyNow(wp);
        sBossCoins = now > sBossCoins ? now : sBossCoins;
        return;
    }
    for (i = 0; i < BATTLE_UNIT_MAX; i++) {
        BattleUnit* u = wp->units[i];
        if (u != NULL && u->alliance == 1 && bossCoins(u->currentKind) > sBossCoins) {
            sBossCoins = bossCoins(u->currentKind);
        }
    }
}

void portRulesBattleWon(struct BattleWork* wp) {
    runStreakWon();
    sBossCoinsPaid = 0;
    bossSeen();
#ifdef TTYD_BACKEND_AURORA
    if (portModeLending() != 0) {
        /* a boss refight, a rush step (or any mode's battle): the bounty is the story's, once a boss; paid on every
           refight, Macho Grubba, Smorg and Grodus at will were a coin farm the remake's one-time bounty isn't */
        sBossCoins = 0;
        return;
    }
#endif
    if (sBossCoins > 0) {
        portRuleTrace("rules_boss_coins", on("rules_boss_coins"), "a boss beaten: %d coins of bounty",
                      pbrBounty(on("rules_boss_coins"), sBossCoins, -1));
    }
    if (sBossCoins > 0 && on("rules_boss_coins")) {
        printf("[rules] boss coins: %d\n", sBossCoins);
        fflush(stdout);
        if (portStateSyncRules071()) {
            portBountyWon(wp, sBossCoins); /* (paid as the coins begin to fall: portBountyShower) */
        } else {
            pouchAddCoin(sBossCoins);
            sBossCoinsPaid = sBossCoins;
        }
    }
    sBossCoins = 0;
}

int portRulesBossCoinsPaid(void) {
    return sBossCoinsPaid;
}

/* --- The remake's enemy rules --- */

int portRulesExp(struct BattleUnit* unit, int exp) {
    if (unit == NULL) {
        return exp;
    }
    switch (unit->currentKind) {
        case UNIT_BOB_OMB:
        case UNIT_BULKY_BOB_OMB:
        case UNIT_BOB_ULK:
            if (unit->currentHp > 0) { /* blew up (its own blast or a chain), not knocked out */
                portRuleTrace("rules_bomb_no_sp", on("rules_bomb_no_sp"), "a Bob-omb kind %d blew up: %d Star Points",
                              (int)unit->currentKind, on("rules_bomb_no_sp") ? 0 : exp);
                return on("rules_bomb_no_sp") ? 0 : exp;
            }
    }
    return exp;
}

int portRulesDefenseAttr(struct BattleUnit* target, int element, int attr) {
    if (target == NULL || element != ELEMENT_EXPLOSION) {
        return attr;
    }
    switch (target->currentKind) {
        case UNIT_BUZZY_BEETLE:
        case UNIT_SPIKE_TOP:
        case UNIT_PARABUZZY:
        case UNIT_SPIKY_PARABUZZY:
        case UNIT_RED_SPIKY_BUZZY:
            portRuleTrace("rules_buzzy_blast", on("rules_buzzy_blast"), "a blast on a Buzzy kind %d: %s",
                          (int)target->currentKind, on("rules_buzzy_blast") ? "immune" : "as the game has it");
            return on("rules_buzzy_blast") ? 2 : attr; /* immune */
    }
    return attr;
}

static void stagehandTargets(BattleWorkWeaponTargets* d); /* the stagehand, below */

void portRulesTargets(BattleWorkWeaponTargets* d) {
    BattleWork* wp = _battleWorkPointer;
    BattleUnit* attacker;
    int i, n = 0, mario = 0;
    stagehandTargets(d);
    if (wp == NULL || d->numTargets <= 0) {
        return;
    }
    attacker = BattleGetUnitPtr(wp, d->unitId);
    if (attacker == NULL || attacker->currentKind != UNIT_FLOWER_FUZZY || attacker->alliance != 1) {
        return;
    }
    for (i = 0; i < d->numTargets; i++) {
        BattleUnit* u = BattleGetUnitPtr(wp, d->targets[d->targetIndices[i]].unitIdx);
        mario += u != NULL && u->currentKind == UNIT_MARIO;
    }
    if (!mario) {
        return; /* Mario out of reach: as the game had it */
    }
    if (d->weapon != NULL && (d->weapon->targetClassFlags & TARGET_CLASS_MULTIPLE)) {
        /* its magic attack is on both of them, as in the remake: only the two that drain FP are Mario's */
        portRuleTrace("rules_flower_fuzzy", on("rules_flower_fuzzy"), "a Flower Fuzzy's magic: all %d targets",
                      d->numTargets);
        return;
    }
    portRuleTrace("rules_flower_fuzzy", on("rules_flower_fuzzy"), "a Flower Fuzzy's targets: %s",
                  on("rules_flower_fuzzy") ? "Mario only" : "Mario and the partner");
    if (!on("rules_flower_fuzzy")) {
        return;
    }
    for (i = 0; i < d->numTargets; i++) {
        BattleUnit* u = BattleGetUnitPtr(wp, d->targets[d->targetIndices[i]].unitIdx);
        if (u != NULL && u->currentKind == UNIT_MARIO) {
            d->targetIndices[n++] = d->targetIndices[i];
        }
    }
    d->numTargets = (s8)n;
}

int portRulesStolenBack(struct BattleUnit* unit) {
    BattleWork* wp = _battleWorkPointer;
    NpcBattleInfo* info;
    int i;
    if (unit == NULL || unit->heldItem == 0 || wp == NULL || wp->fbatInfo == NULL) {
        return 0;
    }
    portRuleTrace("rules_bandit_returns", on("rules_bandit_returns"), "a thief leaves with item %d: %s",
                  (int)unit->heldItem, on("rules_bandit_returns") ? "given back" : "kept");
    if (!on("rules_bandit_returns")) {
        return 0;
    }
    if (unit->heldItem == ITEM_COIN) {
        pouchAddCoin(unit->stolenCoins > 0 ? unit->stolenCoins : 1);
        printf("[rules] Bandit: %d coins back\n", unit->stolenCoins);
    } else {
        info = wp->fbatInfo->setup;
        for (i = 0; i < 8 && info->recoveredItems[i] != 0; i++) {
        }
        if (i == 8) {
            return 0; /* no room: kept as the game keeps it */
        }
        info->recoveredItems[i] = unit->heldItem;
        printf("[rules] Bandit: item %d back\n", unit->heldItem);
    }
    fflush(stdout);
    unit->heldItem = 0;
    unit->stolenCoins = 0;
    return 1;
}

float portRulesFirstStrikeReach(struct NpcEntry* npc, float r) {
    if (npc == NULL || npc->tribe == NULL || npc->tribe->modelName == NULL ||
        strncmp(npc->tribe->modelName, "c_paid", 6) != 0) {
        return r;
    }
    /* Pider (c_paid) and Arantula (c_paid_b): they hang high, so a wider reach */
    portRuleTrace("rules_spider_strike", on("rules_spider_strike"), "a hit's reach on %s: %.0f",
                  npc->tribe->modelName, on("rules_spider_strike") ? r + 20.0f : r);
    return on("rules_spider_strike") ? r + 20.0f : r;
}

static int sDrinks, sDrinksTurn; /* the Swoopulas that drank in this round of this battle (dataFrame) */

/* TRUE when the Swoopula that has reached its target swoops past it: by who is hurt and how many drank this round (pbrSwoop) */
static int swoopNow(EventEntry* event) {
    BattleWork* wp = _battleWorkPointer;
    const BattleUnit* self = BattleGetUnitPtr(wp, BattleTransID(event, BTL_UNIT_SELF));
    BattleUnit* mario = BattleGetMarioPtr(wp);
    const BattleUnit* partner = mario != NULL ? BattleGetPartnerPtr(wp, mario) : NULL;
    int weights[2] = {1, 1}, swoop;
    if (self == NULL || mario == NULL) {
        return irand(100) < 50;
    }
    if (sDrinksTurn != wp->turnCount) {
        sDrinksTurn = wp->turnCount;
        sDrinks = 0;
    }
    /* (a partner who is down still counts with the HP he could have) */
    swoop = pbrSwoop(self->currentHp, self->maxHp, mario->currentHp + (partner != NULL ? partner->currentHp : 0),
                     mario->maxHp + (partner != NULL ? partner->maxHp : 0), sDrinks);
    portRuleTrace("rules_swoopula_swoop, why", 1, "%s", swoop > 0    ? "enough of them drank this round"
                                                       : swoop == 0 ? "it is hurt"
                                                                    : "a roll");
    if (swoop < 0) {
        portRulesDataSwoop(weights);
        swoop = irand(weights[0] + weights[1]) < weights[0];
    }
    sDrinks += !swoop;
    return swoop;
}

/* the remake's Swoop: the bite's own data, without piercing (its power as
 * the bite's; a plain hit, so nothing is drained) */
int portEvtRuleSwoop(EventEntry* event, int isFirstCall) {
    static BattleWeapon sSwoop;
    const BattleWeapon* bite = (const BattleWeapon*)evtGetValue(event, event->args[0]);
    BattleWeapon* out = NULL;
    (void)isFirstCall;
    if (bite != NULL && on("rules_swoopula_swoop") && swoopNow(event)) {
        sSwoop = *bite;
        sSwoop.special &= ~SPECIAL_PIERCES_DEFENSE;
        out = &sSwoop;
        printf("[rules] Swoopula: Swoop\n");
        fflush(stdout);
        portRuleTrace("rules_swoopula_swoop", 1, "a Swoop instead of the bite");
    } else if (bite != NULL) {
        portRuleTrace("rules_swoopula_swoop", on("rules_swoopula_swoop"), "the bite (its drain)");
    }
    evtSetValue(event, event->args[1], (EvtWord)out);
    return EVT_RETURN_DONE;
}

int portEvtRuleChompHold(EventEntry* event, int isFirstCall) {
    BattleWork* wp = _battleWorkPointer;
    int hold = 0;
    (void)isFirstCall;
    if (wp != NULL) {
        BattleWorkWeaponTargets* d = &wp->weaponTargets;
        BattleUnit* actor = BattleGetUnitPtr(wp, wp->activeUnitId);
        int self = BattleTransID(event, evtGetValue(event, event->args[0]));
        if (actor != NULL && actor->alliance == 0 && d->unitId == wp->activeUnitId && d->weapon != NULL &&
            (d->weapon->targetPropertyFlags & TARGET_PROP_JUMPLIKE) && d->numTargets > 0 && d->currentTarget >= 0 &&
            d->currentTarget < d->numTargets && d->targets[d->targetIndices[d->currentTarget]].unitIdx == self) {
            hold = on("rules_chomp_still");
            portRuleTrace("rules_chomp_still", hold, "a jump aimed at a Chain Chomp: it %s",
                          hold ? "holds still" : "hops on");
        }
    }
    evtSetValue(event, event->args[1], hold);
    return EVT_RETURN_DONE;
}

/* the prologue's fight with Lord Crump is at STORY_STG0_05_1000_X_NAUTS_BEFORE (gor_00); after it, or in a mode's
   fight with him, Goombella's first-battle lessons aren't said again; nor with Skip the tutorials on
   (port/include/port/tutorials.h) */
int portEvtCrumpTutorialDone(EventEntry* event, int isFirstCall) {
    int done = swStoryPeek() >= STORY_STG0_06_1000_X_NAUTS_AFTER;
    (void)isFirstCall;
    if (!done && portTutorialsSkipped()) {
        static unsigned sTold;
        done = 1;
        if (sTold++ == 0) { /* (asked at each of the fight's lesson points: said once) */
            portTutorialsSkip("Goombella's lessons in the fight with Lord Crump");
        }
    }
#ifdef TTYD_BACKEND_AURORA
    if (!done && portModeLending() != 0) {
        static unsigned sSaid;
        done = 1;
        if (sSaid++ < 4) {
            /* (the tests' proof: a mode's Crump fight says none of the prologue's lessons) */
            printf("[rules] Lord Crump in a mode's fight: Goombella's prologue lessons left out\n");
            fflush(stdout);
        }
    }
#endif
    evtSetValue(event, event->args[0], done);
    return EVT_RETURN_DONE;
}

/* --- Bosses --- */

int portRulesRetattle(int kind) {
    switch (kind) {
        case UNIT_DOOPLISS_CHAPTER4_FIGHT2:
        case UNIT_DOOPLISS_CHAPTER8:
        case UNIT_BELDAM_CHAPTER8:
        case UNIT_MARILYN_CHAPTER8:
        case UNIT_BOWSER_CHAPTER8:
        case UNIT_SHADOW_QUEEN_DEMON:
            portRuleTrace("rules_retattle", on("rules_retattle"), "boss kind %d's HP %s", kind,
                          on("rules_retattle") ? "hidden until tattled again" : "shown from the first fight's Tattle");
            return on("rules_retattle");
    }
    return 0;
}

/* --- Players' wishes --- */

int portRulesBadgeStack(int count) {
    if (count > 1) {
        portRuleTrace("balanced_badges", on("balanced_badges"), "%d Power Rush or Mega Rush badges count as %d", count,
                      on("balanced_badges") ? 1 : count);
    }
    return on("balanced_badges") && count > 1 ? 1 : count;
}

int portRulesChargeCap(int strength) {
    if (strength > 5) {
        portRuleTrace("balanced_badges", on("balanced_badges"), "a Charge of %d hits for %d", strength,
                      on("balanced_badges") ? 5 : strength);
    }
    return on("balanced_badges") && strength > 5 ? 5 : strength;
}

float portRulesPowerLiftMax(float max) {
    return on("balanced_badges") ? 3.0f : max;
}

int portRulesNoStageHazards(void) {
    static int told;
    portRuleTrace("no_stage_hazards", on("no_stage_hazards"), "an attack's aftereffect on the stage %s",
                  on("no_stage_hazards") ? "skipped" : "played");
    if (!on("no_stage_hazards")) {
        return 0;
    }
    if (told < 3) { /* (the first few: the test pass's signal) */
        told++;
        printf("[rules] no stage hazards: an attack's aftereffect skipped\n");
        fflush(stdout);
    }
    return 1;
}

int portRulesNoAudienceThrows(void) {
    BattleWork* wp = _battleWorkPointer;
    /* a shared online battle: the crowd's throws are off on every screen. Each game's crowd rolls its own
     * throws, every frame of a command menu (battle_audience.c), and each game spends a different time in
     * the menu, so a mushroom or a rock landed on one screen only: player 1's snapshot then corrected
     * the HP on the others (a versus fight's 23 -> 25). */
    if (!on("no_audience_throws") && !portStateSyncSharedBattle()) {
        portRuleTrace("no_audience_throws", 0, "the audience may throw");
        return 0;
    }
    portRuleTrace("no_audience_throws", on("no_audience_throws"), "a throw held back");
    /* Frankly's lessons still throw what they teach with */
    if (wp != NULL && (wp->flags & (BATTLE_FLAG_LECTURE_LOCK_ALL | BATTLE_FLAG_LECTURE_JUMP |
                                    BATTLE_FLAG_LECTURE_HAMMER | BATTLE_FLAG_LECTURE_SPECIAL |
                                    BATTLE_FLAG_LECTURE_MENU | BATTLE_FLAG_LECTURE_STEP2))) {
        return 0;
    }
    {
        static int told;
        if (told < 3) { /* (the first few: the test pass's signal) */
            told++;
            printf("[rules] no audience throws: a throw held back%s\n",
                   on("no_audience_throws") ? "" : " (shared battle)");
            fflush(stdout);
        }
    }
    return 1;
}

int portRulesNoAudienceStageActs(int reaction) {
    /* a shared online battle: the crowd's acts on the battle itself are off on every screen, as its throws are.
     * Each game's crowd is its own (who sits where, who comes and goes, its rolls every frame), so a Boo turning
     * a unit invisible or a Shy Guy running on to drop a stage prop or fire the nozzles (their decisions and
     * their picks the crowd's) came on one screen only, or on another unit. The crowd's own shows (the Koopas'
     * shells, the Punies, a Dayzee's song, a Bulky Bob-omb, a Piranha Plant) stay: they touch only the crowd */
    if (!portStateSyncSharedBattle()) {
        return 0;
    }
    {
        static int told;
        if (told < 3) {
            told++;
            printf("[rules] shared battle: the crowd's %s left out\n", reaction == 4 ? "Boo" : "Shy Guy run");
            fflush(stdout);
        }
    }
    return 1;
}

float portRulesShakeScale(void) {
    return on("less_shake") ? 0.33f : 1.0f;
}

/* The Ultra Boots' quick Spring Jump: A held and the stick turned as Mario comes down from a jump
 * springs him up the moment he lands (marioFall). With this setting on he lands as from any jump
 * and springs only from standing: A held and a full turn of the stick. */
int portRulesSpringStanding(void) {
    return on("spring_jump_standing");
}

/* tests: TTYD_JUMP_LOG=1 also logs each Spin Jump and Spring Jump the field starts (luigi_jump_pc.c logs
 * the plain jumps' tops) */
void portRulesJumpLog(const char* what) {
    static int sLog = -1;
    if (sLog < 0) {
        const char* v = getenv("TTYD_JUMP_LOG");
        sLog = v != NULL && v[0] == '1';
    }
    if (sLog) {
        printf("[jump] %s\n", what);
        fflush(stdout);
    }
}

int portRulesSpringLanding(void) {
    const int standing = portRulesSpringStanding();
    portRulesJumpLog(standing ? "no Spring Jump out of the landing (from standing only)"
                              : "a Spring Jump out of the landing");
    return !standing;
}

/* --- Battle screen information --- */

int portRulesSpecialsShort(void) {
    PouchData* pouch = pouchGetPtr();
    int j;
    if (pouch == NULL) {
        return 0;
    }
    for (j = 0; j < 16; j++) {
        if ((pouch->starPowersObtained & (1 << j)) && superActionTable[j] != NULL &&
            pouch->currentSP >= superActionTable[j]->baseSpCost * 100) {
            return 0;
        }
    }
    portRuleTrace("battle_sp_grey", on("battle_sp_grey"), "no Special affordable: the command %s",
                  on("battle_sp_grey") ? "greyed" : "as ever");
    return on("battle_sp_grey");
}

void portRulesAcWindow(void* unit, int kind, int toJudge, int window) {
    static unsigned sCuedAt;
    BattleWork* wp = _battleWorkPointer;
    if (kind != 1 || toJudge < 0 || toJudge > window || wp == NULL) {
        return;
    }
    if (unit != (void*)BattleGetMarioPtr(wp) || wp->weaponTargets.weapon != &marioWeapon_JyabaraJump) {
        return;
    }
    if (VIGetRetraceCount() - sCuedAt < 30) {
        return; /* once a window */
    }
    sCuedAt = VIGetRetraceCount();
    portRuleTrace("spring_jump_cue", on("spring_jump_cue"), "Spring Jump's window opens: %s",
                  on("spring_jump_cue") ? "the cue played" : "no cue");
    if (!on("spring_jump_cue")) {
        return;
    }
    psndSFXOn("SFX_BTL_CURSOR_OK1");
}

void portStatusWinFpPreview(void); /* port/hud.h */

/* the FP gauge blinks while the cursor is on a move that costs FP */
static void fpPreview(void) {
    BattleWork* wp = _battleWorkPointer;
    BattleSubMenu* menu;
    if (seqGetSeq() != SEQ_BATTLE || wp == NULL) {
        return;
    }
    menu = wp->commandMenu.subMenu;
    if (!(wp->commandMenu.flags & CMD_MENU_FLAG_WEAPON_SELECT) || menu == NULL || menu->weapons == NULL ||
        menu->cursor == NULL || menu->cursor->absPos < 0 || menu->cursor->absPos >= 21) {
        return;
    }
    {
        const BattleWeapon* w = menu->weapons[menu->cursor->absPos].weapon;
        if (w != NULL && w->baseFpCost > 0) {
            portRuleTrace("battle_fp_preview", on("battle_fp_preview"), "the cursor on a %d FP move: the gauge %s",
                          (int)w->baseFpCost, on("battle_fp_preview") ? "blinks" : "still");
            if (on("battle_fp_preview")) {
                portStatusWinFpPreview(); /* (the FP number alone, blinking: port/hud.h) */
            }
        }
    }
}

/* --- Immunity crossed out ("battle_immune_cross") --- */

s32 portStatusIconId(s32 statusType); /* battle_status_icon.c */

/* the statuses a move can give and the target can't take (its vulnerability
 * 0), as status types; their count */
static int immuneStatuses(const BattleWeapon* w, const BattleUnit* t, int* out) {
    const StatusVulnerability* v;
    int n = 0;
    if (w == NULL || t == NULL || t->kindParams == NULL || t->kindParams->statusVulnerability == NULL) {
        return 0;
    }
    v = t->kindParams->statusVulnerability;
/* (only the statuses with a status icon: Fright, Gale Force and instant KO have none, and
 * portStatusIconId's -1 read past the battle menu's TPL: Bow's Spook on a Fright-immune enemy) */
#define IMMUNE(chance, field, type)          \
    if ((chance) > 0 && v->field == 0 && n < 6 && portStatusIconId(type) >= 0) { \
        out[n++] = (type);                   \
    }
    IMMUNE(w->sleepChance, sleep, STATUS_SLEEP)
    IMMUNE(w->stopChance, stop, STATUS_STOP)
    IMMUNE(w->dizzyChance, dizzy, STATUS_DIZZY)
    IMMUNE(w->poisonChance, poison, STATUS_POISON)
    IMMUNE(w->confuseChance, confuse, STATUS_CONFUSE)
    IMMUNE(w->burnChance, burn, STATUS_BURN)
    IMMUNE(w->freezeChance, freeze, STATUS_FREEZE)
    IMMUNE(w->sizeChangeStrength < 0 ? w->sizeChangeChance : 0, tiny, STATUS_TINY)
    IMMUNE(w->atkChangeStrength < 0 ? w->atkChangeChance : 0, attackDown, STATUS_ATTACK_DOWN)
    IMMUNE(w->defChangeStrength < 0 ? w->defChangeChance : 0, defenseDown, STATUS_DEFENSE_DOWN)
    IMMUNE(w->ohkoChance, ohko, STATUS_INSTANT_KILL)
    IMMUNE(w->frightChance, fright, STATUS_FRIGHT)
    IMMUNE(w->galeForceChance, galeForce, STATUS_GALE_FORCE)
#undef IMMUNE
    return n;
}

/* the targets the cursor is on while Mario's side picks one: the current one, or
 * every one for a move that hits them all at once (as the game's own target
 * display, battle_seq_command.c BattleCommandDisplay_TargetSelectMenuDisp) */
static int cursorTargets(BattleWork* wp, BattleWorkTarget** out, int max) {
    BattleWorkWeaponTargets* d;
    BattleUnit* actor;
    int i, n = 0;
    if (wp == NULL || !(wp->commandMenu.flags & CMD_MENU_FLAG_TARGET_SELECT)) {
        return 0;
    }
    d = &wp->weaponTargets;
    actor = BattleGetUnitPtr(wp, wp->activeUnitId);
    if (actor == NULL || actor->alliance != 0 || d->weapon == NULL || d->numTargets <= 0 || d->currentTarget < 0 ||
        d->currentTarget >= d->numTargets) {
        return 0;
    }
    if (d->weapon->targetClassFlags & TARGET_CLASS_SINGLE) {
        out[n++] = &d->targets[d->targetIndices[d->currentTarget]];
        return n;
    }
    for (i = 0; i < d->numTargets && n < max; i++) {
        out[n++] = &d->targets[d->targetIndices[i]];
    }
    return n;
}

static void immuneDisp(CameraId camId, void* param) {
    BattleWork* wp = _battleWorkPointer;
    BattleWorkTarget* targets[BATTLE_UNIT_MAX];
    const int count = cursorTargets(wp, targets, BATTLE_UNIT_MAX);
    const u32 seed = portRandState(); /* the font's random numbers kept (popups do the same) */
    int k;
    (void)camId;
    (void)param;
    for (k = 0; k < count; k++) {
        BattleUnit* t = BattleGetUnitPtr(wp, targets[k]->unitIdx);
        int st[6], n, i;
        Vec at, screen;
        f32 y;
        if (t == NULL || (n = immuneStatuses(wp->weaponTargets.weapon, t, st)) == 0) {
            continue;
        }
        /* over the hand cursor (drawn at the target's point, pointing down at it; under
         * it for a unit on the ceiling, whose hand is flipped) */
        at.x = targets[k]->posX;
        at.y = targets[k]->posY;
        at.z = targets[k]->posZ;
        btlGetScreenPoint(&at, &screen);
        y = (t->attributeFlags & UNIT_ATTR_CEILING) ? screen.y - 58.0f : screen.y + 58.0f;
        for (i = 0; i < n; i++) {
            Mtx m;
            const f32 edge = portUiSafeHalfWidth() - 14.0f; /* (the icon's half width in, at any aspect) */
            f32 x = screen.x + (i - (n - 1) * 0.5f) * 26.0f;
            x = x > edge ? edge : x < -edge ? -edge : x;
            PSMTXScale(m, 0.7f, 0.7f, 1.0f);
            m[0][3] = x;
            m[1][3] = y;
            m[2][3] = 0.0f;
            btlDispTexPlane2(m, (u32)portStatusIconId(st[i]), (GXColor){0xFF, 0xFF, 0xFF, 0xC0}, 0);
            FontDrawStart_alpha(0xFF);
            FontDrawEdge();
            FontDrawColor((GXColor){0xFF, 0x30, 0x30, 0xFF});
            FontDrawScale(1.0f);
            FontDrawString(x - FontGetMessageWidth("X") * 0.5f, y + 10.0f, "X");
        }
    }
    portRandSetState(seed);
}

static void immuneCross(void) {
    BattleWorkTarget* t[1];
    if (seqGetSeq() == SEQ_BATTLE && cursorTargets(_battleWorkPointer, t, 1) > 0) {
        BattleWork* wp = _battleWorkPointer;
        BattleUnit* u = BattleGetUnitPtr(wp, t[0]->unitIdx);
        int st[6];
        if (immuneStatuses(wp->weaponTargets.weapon, u, st) > 0) {
            portRuleTrace("battle_immune_cross", on("battle_immune_cross"), "a target immune to the move's status: %s",
                          on("battle_immune_cross") ? "crossed out" : "nothing shown");
        }
        if (on("battle_immune_cross")) {
            dispEntry(CAMERA_2D, 903.0f, 1, immuneDisp, NULL);
        }
    }
}

/* --- Inputs paused while the audience throws ("rules_audience_pause") --- */

void portRulesCommandInputPre(void) {
    BattleWork* wp = _battleWorkPointer;
    BattleAudience* aud;
    int i;
    if (wp == NULL || (aud = BattleAudienceBaseGetPtr()) == NULL) {
        return;
    }
    for (i = 0; i < AUDIENCE_ITEM_MAX; i++) {
        if (aud->items[i].flags & AUDIENCE_ITEM_FLAG_ACTIVE) {
            portRuleTrace("rules_audience_pause", on("rules_audience_pause"), "a throw in the air: the menu %s",
                          on("rules_audience_pause") ? "waits" : "takes presses");
            if (!on("rules_audience_pause")) {
                return;
            }
            /* this frame's presses dropped: the menu waits for the throw; but X, while the thrower can still be
               stopped (the game's own way to stop a throw, BattleCommandAttackAudienceCheck: dropped too, it
               couldn't be stopped at all) */
            const u32 keep = portAudienceThrowPending() ? PAD_BUTTON_X : 0u;
            wp->padWork[0].buttonsPressedHistory[0] &= keep;
            wp->padWork[0].buttonsRepeatHistory[0] &= keep;
            return;
        }
    }
}

/* --- The enemy turn waits for the Star Power fill ("rules_sp_fill_wait") --- */

int portRulesWaitStarPower(void) {
    BattleAudience* aud;
    int i;
    if ((aud = BattleAudienceBaseGetPtr()) == NULL) {
        return 0;
    }
    /* (tests, $TTYD_RULE_TRACE: asked as every enemies' phase begins; the sparkles still in the air at that moment
       came in one fight of many, so the rows never met the rule, fin35 gm_sp_wait_*) */
    portRuleTrace("rules_sp_fill_wait", on("rules_sp_fill_wait"), "the enemies' phase begins: %s",
                  on("rules_sp_fill_wait") ? "after any Star Power still filling" : "at once");
    for (i = 0; i < AUDIENCE_ITEM_MAX; i++) {
        if (aud->starpower[i].flags & AUDIENCE_STAR_FLAG_ACTIVE) {
            portRuleTrace("rules_sp_fill_wait", on("rules_sp_fill_wait"), "Star Power still filling: the phase %s",
                          on("rules_sp_fill_wait") ? "waits" : "goes on");
            return on("rules_sp_fill_wait");
        }
    }
    return 0;
}

/* --- Doopliss ("rules_doopliss") --- */

static int isDoopliss(int kind) {
    return kind == UNIT_DOOPLISS_CHAPTER4_FIGHT1 || kind == UNIT_DOOPLISS_CHAPTER4_INVINCIBLE ||
           kind == UNIT_DOOPLISS_CHAPTER4_FIGHT2;
}

int portRulesEscapeRate(int rate) {
    BattleWork* wp = _battleWorkPointer;
    int i;
    if (wp == NULL) {
        return rate;
    }
    for (i = 0; i < BATTLE_UNIT_MAX; i++) {
        BattleUnit* u = wp->units[i];
        if (u != NULL && u->alliance == 1 && isDoopliss(u->currentKind)) {
            /* the remake's gauge starts full in the one fight that is there to be run from (he can't be hurt in it) */
            int now = rate;
            if (on("rules_doopliss") && u->currentKind == UNIT_DOOPLISS_CHAPTER4_INVINCIBLE) {
                now = portRulesDataDooplissRun();
                now = now > 0 ? now : 100;
            }
            portRuleTrace("rules_doopliss", on("rules_doopliss"), "Run Away from Doopliss kind 0x%X: the gauge starts at %d",
                          (unsigned)u->currentKind, now);
            return runStreakRate(now);
        }
    }
    return runStreakRate(rate);
}

/* Doopliss's second fight (unit_faker_mario.c), beaten before Vivian has joined Mario: 1, he gets up again. No item:
 * 0.7.0 gave him a Life Shroom, which came back whenever he was beaten once, and could be stolen */
int portEvtRuleDooplissUp(EventEntry* event, int isFirstCall) {
    const int vivian = evtGetValue(event, event->args[0]);
    const int up = pbrDooplissUp(on071("rules_doopliss"), vivian);
    (void)isFirstCall;
    evtSetValue(event, event->args[1], up);
    portRuleTrace("rules_doopliss", on071("rules_doopliss"), "Doopliss beaten, Vivian %s: %s", vivian ? "at Mario's side" : "not there yet",
                  up ? "he gets up again" : "he stays down");
    return EVT_RETURN_DONE;
}

/* with a 0.7.0 friend online, as 0.7.0: Doopliss's second fight holds a Life Shroom (the game's own enemy
 * revive), given once a battle */
static void dooplissShroom(void) {
    static int sGiven;
    BattleWork* wp = _battleWorkPointer;
    int i;
    if (seqGetSeq() != SEQ_BATTLE || wp == NULL) {
        sGiven = 0;
        return;
    }
    if (sGiven || portStateSyncRules071()) {
        return;
    }
    for (i = 0; i < BATTLE_UNIT_MAX; i++) {
        BattleUnit* u = wp->units[i];
        if (u != NULL && u->alliance == 1 && u->currentKind == UNIT_DOOPLISS_CHAPTER4_FIGHT2 && u->heldItem == 0 &&
            !on("rules_doopliss")) {
            portRuleTrace("rules_doopliss", 0, "Doopliss's second fight holds nothing");
        }
        if (u != NULL && u->alliance == 1 && u->currentKind == UNIT_DOOPLISS_CHAPTER4_FIGHT2 && u->heldItem == 0 &&
            on("rules_doopliss")) {
            portRuleTrace("rules_doopliss", 1, "Doopliss's second fight holds a Life Shroom");
            u->heldItem = ITEM_LIFE_SHROOM;
            sGiven = 1;
            printf("[rules] Doopliss holds a Life Shroom\n");
            fflush(stdout);
        }
    }
}

/* Doopliss's surprise attack in the Twilight Trail shed (gra_00.c) hurts:
 * 1 HP, never Mario's last, with the field's hit sound and stars */
int portEvtRuleShedHit(EventEntry* event, int isFirstCall) {
    MarioWork* mario = marioGetPtr();
    int hit = 0;
    (void)isFirstCall;
    portRuleTrace("rules_doopliss_shed", on("rules_doopliss_shed"), "Doopliss's surprise attack in the shed %s",
                  on("rules_doopliss_shed") ? "hurts" : "only startles");
    if (on("rules_doopliss_shed") && mario != NULL && pouchGetHP() > 1) {
        pouchAddHP(-1);
        psndSFXOn_3D("SFX_BTL_FLD_MARIO_DAMAGED1", &mario->position);
        effSmallStarEntry(3, 3, mario->position.x, mario->position.y + mario->wPlayerCollisionBox.y, mario->position.z,
                          0.0f, -1.0f, 0.0f);
        hit = 1;
        printf("[rules] Doopliss's surprise attack: 1 HP\n");
        fflush(stdout);
    }
    evtSetValue(event, event->args[0], hit);
    return EVT_RETURN_DONE;
}

static const char* trGame(const char* english) {
#ifdef TTYD_BACKEND_AURORA
    return portTrGame(english);
#else
    return english; /* the headless build has no translations */
#endif
}

/* --- The Glitz Pit ("rules_glitz_conditions") --- */

/* the fighters' ids (tou.c fighterDt) */
#define TOU_RAWK_HAWK 0
#define TOU_ARMORED_HARRIERS 10 /* the Iron Adonises, Red and Blue */
/* ACT_RECORD_COND_PARTNERS_USE_MOVES_MORE (battle_actrecord.h): the
 * partner's FP moves at least param times; no Glitz Pit table has it */
#define TOU_RULE_PARTNER_MOVE 0x35

int portRulesGlitzRule(int mode, int after, int minor, const char** speech, int* id, int* param, int* param2) {
    /* the Iron Adonises' own condition holds while Mario is in the minor league */
    const int adonises = mode == TOU_ARMORED_HARRIERS && !after && minor;
    /* tests: $TTYD_GLITZ_RULE=<id> books every match with that condition (an ACT_RECORD_COND_ id, 0 none:
     * always kept), so the climb doesn't hang on a random condition the auto battler ignores
     * (tests/port/full_run, chapter 3); read once */
    static int sForced = -2;
    if (sForced == -2) {
        const char* v = getenv("TTYD_GLITZ_RULE");
        sForced = v != NULL && *v ? atoi(v) : -1;
        if (sForced >= 0) {
            printf("[rules] TTYD_GLITZ_RULE: every Glitz Pit match booked with condition %d\n", sForced);
            fflush(stdout);
        }
    }
    if (sForced >= 0) {
        *speech = after ? "pc_rules_tou_test_re" : "pc_rules_tou_test";
        *id = sForced;
        *param = 1;
        *param2 = 255;
        return 1;
    }
    if (mode == TOU_RAWK_HAWK || adonises) {
        portRuleTrace("rules_glitz_conditions", on("rules_glitz_conditions"), "%s's match: %s",
                      mode == TOU_RAWK_HAWK ? "Rawk Hawk" : "the Iron Adonises",
                      !on("rules_glitz_conditions")  ? "the game's own condition"
                      : mode == TOU_RAWK_HAWK ? "no condition"
                                              : "a partner's move");
    }
    if (!on("rules_glitz_conditions")) {
        return 0;
    }
    if (mode == TOU_RAWK_HAWK) {
        *speech = after ? "pc_rules_tou_free_re" : "pc_rules_tou_free";
        *id = 0; /* ACT_RECORD_COND_NONE: always kept, no banner */
        *param = 0;
        *param2 = 0;
        return 1;
    }
    if (adonises) {
        *speech = after ? "pc_rules_tou_partner_re" : "pc_rules_tou_partner";
        *id = TOU_RULE_PARTNER_MOVE;
        *param = 1;
        *param2 = 255; /* no turn limit */
        return 1;
    }
    return 0;
}

/* what the condition counts: any attack or support move of the partner's, its free ones (Shell Toss) too, as the
 * remake's */
int portRulesPartnerMoves(int fpMoves, int attacks, int supports) {
    const int all = on("rules_glitz_conditions");
    portRuleTrace("rules_glitz_conditions", on("rules_glitz_conditions"), "the partner's moves counted: %d",
                  all ? attacks + supports : fpMoves);
    return all ? attacks + supports : fpMoves;
}

/* the conditions the game's three tables draw from: a condition's code on the file is its place here + 1 (never
 * reordered) */
static const unsigned char kConditions[14] = {0x12, 0x01, 0x03, 0x30, 0x05, 0x1A, 0x20,
                                              0x3B, 0x06, 0x0B, 0x2B, 0x41, 0x40, 0x3F};
#define CONDITIONS ((int)sizeof(kConditions))

static int conditionCode(int id) {
    int i;
    for (i = 0; i < CONDITIONS; i++) {
        if (kConditions[i] == id) {
            return i + 1;
        }
    }
    return 0;
}

static void conditionsLast(int last[PBR_KEPT]) {
    int i, b;
    for (i = 0; i < PBR_KEPT; i++) {
        last[i] = 0;
        for (b = 0; b < PORT_GLITZ_RULES_BITS; b++) {
            last[i] |= swGet(PORT_GSWF_GLITZ_RULES_FIRST + i * PORT_GLITZ_RULES_BITS + b) ? 1 << b : 0;
        }
        /* (two files' conditions may meet online in one entry: what no condition has counts as none) */
        last[i] = last[i] > CONDITIONS ? 0 : last[i];
    }
}

static void conditionsKeep(const int last[PBR_KEPT], int code) {
    int i, b;
    for (i = 0; i < PBR_KEPT; i++) {
        const int now = i > 0 ? last[i - 1] : code;
        for (b = 0; b < PORT_GLITZ_RULES_BITS; b++) {
            const int flag = PORT_GSWF_GLITZ_RULES_FIRST + i * PORT_GLITZ_RULES_BITS + b;
            if (now & (1 << b)) {
                swSet(flag);
            } else {
                swClear(flag);
            }
        }
    }
}

/* a condition this player can't meet, or can't break */
static int conditionIdle(int id) {
    const PouchData* pouch = pouchGetPtr();
    int i, partners = 0;
    for (i = 1; i < 8; i++) {
        partners += (pouch->partyData[i].flags & 1) != 0;
    }
    switch (id) {
        case 0x40: /* the partner doesn't attack */
        case 0x3F: /* Mario doesn't: the partner has to */
            return partners == 0;
        case 0x20: /* no other partner called in */
        case 0x2B: /* appeals */
            return partners < 2;
        case 0x30: /* no FP used */
            return pouch->maximumFP <= 0;
        case 0x06: /* a Special Move used */
            return pouch->starPowersObtained == 0;
    }
    return 0;
}

int portRulesGlitzDraw(const int* ids, int n, int (*draw)(void)) {
    int last[PBR_KEPT], open = 0, only = -1, i, tries;
    if (!on("rules_glitz_conditions") || n <= 0) {
        return -1;
    }
    for (i = 0; i < n; i++) {
        if (ids[i] >= 0 && !conditionIdle(ids[i])) {
            open++;
            only = i;
        }
    }
    if (open == 0) {
        return -1;
    }
    conditionsLast(last);
    for (tries = 0; open > 1 && tries < 100; tries++) {
        const int k = draw() % n;
        if (ids[k] < 0 || conditionIdle(ids[k])) {
            continue;
        }
        only = k;
        if (pbrConditionTaken(last, conditionCode(ids[k]), draw() % PBR_KEPT)) {
            break;
        }
    }
    portRuleTrace("rules_glitz_conditions", 1, "condition 0x%X drawn, the last ones were 0x%X, 0x%X, 0x%X", (unsigned)ids[only],
                  last[0] ? kConditions[last[0] - 1] : 0u, last[1] ? kConditions[last[1] - 1] : 0u,
                  last[2] ? kConditions[last[2] - 1] : 0u);
    /* (online the host's file keeps them; a guest has them from it) */
    if (!lentBattle() && !portStateSyncCoopGuest() && conditionCode(ids[only]) != 0) {
        conditionsKeep(last, conditionCode(ids[only]));
    }
    return only;
}

/* --- The Glitz Pit's pay ("rules_glitz_pay") --- */

static int sPayBonus; /* the part of the last pay that was for the condition */

int portRulesGlitzPay(int opponent, int won, int pay) {
    /* a team's fixed place: its id (tou.c fighterDt), the two late teams the lowest */
    const int place = opponent >= 0 && opponent < PBR_ARENA_LOWEST ? opponent : PBR_ARENA_LOWEST;
    const int kept = swGet(GSWF_TOU_LAST_RULE_MET) != 0;
    const int after = swStoryPeek() >= STORY_STG3_34_RETURN_TO_ROGUEPORT;
    int base = pay, bonus = 0, linked, all;
    sPayBonus = 0;
    if (!on("rules_glitz_pay") || lentBattle()) {
        portRuleTrace("rules_glitz_pay", 0, "%s against team %d pays %d", won ? "a win" : "a loss", opponent, pay);
        return pay;
    }
    linked = portRulesDataGlitzPay(opponent < PBR_ARENA_LOWEST ? place : -1, won, after, &base, &bonus);
    all = pbrGlitzPay(1, pay, won, kept, place, linked, base, bonus, &sPayBonus);
    portRuleTrace("rules_glitz_pay", 1, "%s against team %d, the condition %s: %d and %d", won ? "a win" : "a loss", opponent,
                  kept ? "kept" : "not kept", all - sPayBonus, sPayBonus);
    return all;
}

int portEvtRuleGlitzBonus(EventEntry* event, int isFirstCall) {
    static char sLine[256];
    (void)isFirstCall;
    if (sPayBonus > 0) {
        snprintf(sLine, sizeof(sLine), trGame("<p>\nThat's with a bonus for keeping\nthe condition. Coins: %d!\n<k>\n<o>"), sPayBonus);
    }
    evtSetValue(event, event->args[0], sPayBonus > 0 ? (EvtWord)portTextOwn(sLine) : 0);
    return EVT_RETURN_DONE;
}

const char* portRulesGlitzDesc(int id) {
    if (id == TOU_RULE_PARTNER_MOVE) {
        return "pc_rules_tou_cp_partner";
    }
    if (id == 0) {
        return "pc_rules_tou_cp_free";
    }
    return NULL;
}

int portEvtRuleCakeSp(EventEntry* event, int isFirstCall) {
    static int sAp = -1;
    (void)isFirstCall;
    if (evtGetValue(event, event->args[0]) == 0) {
        portRuleTrace("rules_glitz_conditions", on("rules_glitz_conditions"), "the cake %s Star Power",
                      on("rules_glitz_conditions") ? "gives no" : "gives");
        sAp = on("rules_glitz_conditions") ? pouchGetAP() : -1;
    } else if (sAp >= 0) {
        pouchSetAP((s16)sAp);
        sAp = -1;
    }
    return EVT_RETURN_DONE;
}

/* Grubba's and (after chapter 3) Jolene's lines for the remake's conditions,
 * in Paper Cut's own words, following their booking speech (stg3_tou_107_00 /
 * stg3_tou_re_361, which end with <o>); the short texts as the condition banner and the booking
 * notice show them ("The promoter asks that you [...]") */
const char* portRulesMsg(const char* tag) {
    if (tag == NULL || strncmp(tag, "pc_rules_", 9) != 0) {
        return NULL;
    }
    if (strcmp(tag, "pc_rules_tou_free") == 0) {
        return trGame("<p>\nIt's the title match, son!\nNo special conditions this\ntime. Just beat the champ!\n<k>\n"
                      "<p>\nNow go on out there an'\nbring the house down!\n<k>");
    }
    if (strcmp(tag, "pc_rules_tou_free_re") == 0) {
        return trGame("<p>\nThis is the title match, so\nthere are no special\nconditions. Just win!\n<k>\n"
                      "<p>\nNow go out there and bring\nthe house down, all right?\n<k>");
    }
    if (strcmp(tag, "pc_rules_tou_partner") == 0) {
        return trGame("<p>\nHere's the deal, son: this time\nI want your partner to attack\nor use a support move, OK?\n<k>\n"
                      "<p>\nThose iron boys don't feel a\nthing from your boots, so\nlet your buddy shine!\n<k>");
    }
    if (strcmp(tag, "pc_rules_tou_partner_re") == 0) {
        return trGame("<p>\nOne thing: for this battle,\nI'd like your partner to attack\nor use a support move, OK?\n<k>\n"
                      "<p>\nNow go out there and bring\nthe house down, all right?\n<k>");
    }
    if (strcmp(tag, "pc_rules_tou_cp_partner") == 0) {
        return trGame("Have your partner attack or\nuse a support move!");
    }
    if (strcmp(tag, "pc_rules_tou_cp_free") == 0) {
        return trGame("Just win the match!");
    }
    /* $TTYD_GLITZ_RULE (tests only): the booking speech, whatever the condition */
    if (strcmp(tag, "pc_rules_tou_test") == 0 || strcmp(tag, "pc_rules_tou_test_re") == 0) {
        return "<p>\nThe test's condition this time.\n<k>";
    }
    return NULL;
}

/* --- The stagehand ("rules_tremor_stagehand") ---
 * An enemy's quake (a move on every grounded unit of Mario's side: Gloomtail's
 * and Magnus 2.0's, any move like them) aimed at a partner who can't act
 * (asleep, stopped, frozen, flipped): a Toad stagehand runs on, carries the
 * partner off-stage before the shake lands (no target there for it or for
 * the rest of the enemies' phase) and carries them back as Mario's side's next
 * phase begins. The Toad is the game's own (c_kinopio, its run). */

enum { HAND_IDLE, HAND_OFF_IN, HAND_OFF_OUT, HAND_AWAY, HAND_BACK_IN, HAND_BACK_OUT };

#define HAND_EDGE (-460.0f)   /* where the stagehand comes on and goes off */
#define HAND_AWAY_X (-900.0f) /* the partner's place off-stage */
#define HAND_SPEED 10.0f      /* a run's step a frame */
#define HAND_LIFT 34.0f       /* the partner held over the Toad's head */

static struct {
    int state;
    BattleUnit* partner;
    int pose;
    char poseFile[64];
    float x, y, z;
    int facingRight;
} sHand = {HAND_IDLE, NULL, -1, "", 0.0f, 0.0f, 0.0f, 0};

/* the stagehand's running sound (the audience's run, a loop: nothing stops it by itself, so it is his to stop) */
static s32 sHandSfx = -1;

static void handSfxOff(void) {
    if (sHandSfx != -1 && psndSFXChk(sHandSfx) == 0) {
        psndSFXOff(sHandSfx);
    }
    sHandSfx = -1;
}

static int handPoseOurs(void) {
    const AnimationPose* p;
    if (sHand.pose < 0) {
        return 0;
    }
    p = animPoseGetAnimPosePtr(sHand.pose);
    return (p->flags & ANIM_POSE_FLAG_USED) && strcmp(animPoseGetAnimBaseDataPtr(sHand.pose)->fileName, sHand.poseFile) == 0;
}

static void handReset(void) {
    if (handPoseOurs()) {
        animPoseRelease(sHand.pose);
    }
    handSfxOff();
    sHand.state = HAND_IDLE;
    sHand.partner = NULL;
    sHand.pose = -1;
}

static int isQuake(const BattleWeapon* w) {
    return w != NULL && (w->targetClassFlags & TARGET_CLASS_MULTIPLE) &&
           (w->targetPropertyFlags & (TARGET_PROP_NO_FLOATING | TARGET_PROP_NO_FLOATING_2));
}

static int helpless(BattleUnit* u) {
    return u != NULL && u->currentHp > 0 && !BtlUnit_CanActStatus(u);
}

static void handRun(int right) {
    sHand.facingRight = right;
    if (handPoseOurs()) {
        animPoseSetAnim(sHand.pose, "KNP_R_1", TRUE);
    }
    handSfxOff();
    sHandSfx = psndSFXOn_3D("SFX_AUDIENCE_RUN1", &sHand.partner->position);
}

static void stagehandTargets(BattleWorkWeaponTargets* d) {
    BattleWork* wp = _battleWorkPointer;
    BattleUnit* attacker;
    BattleUnit* partner;
    int i, n = 0, aimed = 0;
    if (wp == NULL || d->numTargets <= 0) {
        return;
    }
    if (!on("rules_tremor_stagehand")) {
        attacker = BattleGetUnitPtr(wp, d->unitId);
        partner = BattleGetPartyPtr(wp);
        if (attacker != NULL && attacker->alliance == 1 && isQuake(d->weapon) && helpless(partner)) {
            portRuleTrace("rules_tremor_stagehand", 0, "a quake at a helpless partner: no stagehand");
        }
        return;
    }
    attacker = BattleGetUnitPtr(wp, d->unitId);
    partner = BattleGetPartyPtr(wp);
    if (attacker == NULL || attacker->alliance != 1 || partner == NULL) {
        return;
    }
    for (i = 0; i < d->numTargets; i++) {
        aimed |= BattleGetUnitPtr(wp, d->targets[d->targetIndices[i]].unitIdx) == partner;
    }
    if (!aimed) {
        return;
    }
    if (sHand.state == HAND_IDLE) {
        if (!isQuake(d->weapon) || !helpless(partner)) {
            return;
        }
        sHand.partner = partner;
        sHand.x = HAND_EDGE;
        sHand.y = partner->homePosition.y;
        sHand.z = partner->homePosition.z + 8.0f; /* in front of the partner */
        sHand.pose = animPoseEntry("c_kinopio", 1);
        if (sHand.pose >= 0) {
            snprintf(sHand.poseFile, sizeof(sHand.poseFile), "%s", animPoseGetAnimBaseDataPtr(sHand.pose)->fileName);
        }
        sHand.state = HAND_OFF_IN;
        handRun(1);
        printf("[rules] stagehand: the partner carried off before the quake\n");
        fflush(stdout);
        portRuleTrace("rules_tremor_stagehand", 1, "a quake at a helpless partner: the stagehand carries them off");
    } else if (sHand.partner != partner || sHand.state == HAND_BACK_OUT) {
        return;
    }
    /* off-stage (or on the way): nothing of the enemies' reaches them */
    for (i = 0; i < d->numTargets; i++) {
        if (BattleGetUnitPtr(wp, d->targets[d->targetIndices[i]].unitIdx) != partner) {
            d->targetIndices[n++] = d->targetIndices[i];
        }
    }
    d->numTargets = (s8)n;
}

int portRulesStagehandWait(int phase) {
    if (sHand.state == HAND_IDLE || phase == BATTLE_PHASE_ENEMY || phase == BATTLE_PHASE_AFTER_ENEMY) {
        return 0;
    }
    if (sHand.state == HAND_AWAY) {
        sHand.state = HAND_BACK_IN;
        sHand.x = HAND_EDGE;
        handRun(1);
    }
    return sHand.state != HAND_BACK_OUT;
}

static void handDisp(CameraId cam, void* param) {
    Mtx m, r;
    (void)cam;
    (void)param;
    if (!handPoseOurs()) {
        return;
    }
    MTXScale(m, 1.0f, 1.0f, 1.0f);
    MTXRotRad(r, 'y', sHand.facingRight ? 3.14159265f : 0.0f);
    MTXConcat(r, m, m);
    MTXTrans(r, sHand.x, sHand.y, sHand.z);
    MTXConcat(r, m, m);
    animPoseDrawMtx(sHand.pose, m, 1, 0.0f, 2.0f);
    animPoseDrawMtx(sHand.pose, m, 2, 0.0f, 2.0f);
    animPoseDrawMtx(sHand.pose, m, 3, 0.0f, 2.0f);
}

static void stagehandFrame(void) {
    BattleWork* wp = _battleWorkPointer;
    BattleUnit* partner;
    if (sHand.state == HAND_IDLE) {
        return;
    }
    if (seqGetSeq() != SEQ_BATTLE || wp == NULL || (partner = BattleGetPartyPtr(wp)) != sHand.partner) {
        /* the battle over (its poses already let go), or the partner gone or
         * changed: no one to carry */
        if (seqGetSeq() != SEQ_BATTLE) {
            sHand.pose = -1;
        }
        handReset();
        return;
    }
    switch (sHand.state) {
        case HAND_OFF_IN: /* runs on to the partner */
            sHand.x += HAND_SPEED;
            if (sHand.x >= partner->position.x) {
                sHand.x = partner->position.x;
                sHand.state = HAND_OFF_OUT;
                handRun(0);
            }
            break;
        case HAND_OFF_OUT: /* and off with them overhead */
            sHand.x -= HAND_SPEED;
            partner->position.x = sHand.x;
            partner->position.y = sHand.y + HAND_LIFT;
            if (sHand.x <= HAND_EDGE) {
                sHand.state = HAND_AWAY;
                handSfxOff(); /* (off stage: his run heard no more) */
            }
            break;
        case HAND_AWAY:
            partner->position.x = HAND_AWAY_X;
            partner->position.y = sHand.y;
            break;
        case HAND_BACK_IN: /* back on, carrying them home */
            sHand.x += HAND_SPEED;
            partner->position.x = sHand.x;
            partner->position.y = sHand.y + HAND_LIFT;
            if (sHand.x >= partner->homePosition.x) {
                partner->position = partner->homePosition;
                sHand.state = HAND_BACK_OUT;
                handRun(0);
            }
            break;
        case HAND_BACK_OUT:
            sHand.x -= HAND_SPEED;
            if (sHand.x <= HAND_EDGE) {
                handReset();
                return;
            }
            break;
    }
    if (sHand.state != HAND_AWAY && handPoseOurs()) {
        Vec pos = {sHand.x, sHand.y, sHand.z};
        animPoseMain(sHand.pose);
        dispEntry(CAMERA_3D, dispCalcZ(&pos), 1, handDisp, NULL);
    }
}

/* --- Auto-win much weaker fights ("auto_win_weak") --- */

/* Mario's level at least this far over the group's strongest: below it every
 * Star Point is 0 anyway (BtlUnit_GetExp), so the fight only cost time */
#define AUTO_WIN_GAP 10

static NpcEntry* sTouched;

void portRulesFieldTouch(NpcEntry* npc) {
    sTouched = npc;
}

/* the hearts, flowers and item a won fight leaves (battle_information.c
 * BattleInformationSetDropMaterial, from the pouch's HP and FP: there is no
 * battle Mario; Item Hog's own extra drop left out) */
static void autoWinDrops(NpcBattleInfo* setup) {
    BattleGroupSetup* group = setup->groupSetup;
    PointDropData* t;
    const int stat[2] = {pouchGetHP() * 100 / (pouchGetMaxHP() > 0 ? pouchGetMaxHP() : 1),
                         pouchGetFP() * 100 / (pouchGetMaxFP() > 0 ? pouchGetMaxFP() : 1)};
    int k, i, n, r, held, random, none, hog;
    for (k = 0; k < 2; k++) {
        int pct = stat[k] > 100 ? 100 : stat[k];
        int drops = 0;
        for (t = k == 0 ? group->hpDropTable : group->fpDropTable; t != NULL && t->maxStatPercent; t++) {
            if (pct <= t->maxStatPercent) {
                if (irand(100) < t->overallDropChance) {
                    for (n = t->numDrops; n != 0; n--) {
                        drops += irand(100) < t->dropChance;
                    }
                }
                break;
            }
        }
        if (k == 0) {
            setup->heartsDropped = drops;
        } else {
            setup->flowersDropped = drops;
        }
    }
    held = group->heldItemWeight;
    random = group->randomItemWeight;
    none = group->noItemWeight;
    hog = pouchEquipCheckBadge(ITEM_ITEM_HOG);
    if (hog >= 1) {
        held *= hog + 1;
        random *= hog + 1;
    }
    setup->itemDropped = 0;
    if (random + held + none <= 0) {
        return;
    }
    r = irand(random + held + none);
    if (r < random) {
        ItemDropData* d = group->enemyData->itemDropTable;
        ItemDropData* p;
        int sum = 0;
        for (p = d; p != NULL && (p->dropWeight > 0 || p->type != 0); p++) {
            sum += p->dropWeight;
        }
        if (sum > 0) {
            r = irand(sum);
            for (; d->dropWeight > 0 || d->type != 0; d++) {
                if ((r -= d->dropWeight) < 0) {
                    setup->itemDropped = d->type;
                    break;
                }
            }
        }
    } else if (r < random + held) {
        for (n = i = 0; i < 8; i++) {
            n += setup->heldItems[i] != 0;
        }
        if (n > 0) {
            r = irand(n);
            for (i = 0; i < 8; i++) {
                if (setup->heldItems[i] && --r < 0) {
                    setup->itemDropped = setup->heldItems[i];
                    break;
                }
            }
        }
    }
}

int portRulesAutoWin(NpcEntry* npc, FieldBattleInfo* info) {
    NpcEntry* touched = sTouched;
    PouchData* pouch = pouchGetPtr();
    MarioWork* mario = marioGetPtr();
    BattleGroupSetup* group;
    int i, top = 0, coins = 0, exp = 0, foes = 0;
    /* story mode's own (portStoryMode 2): any ordinary fight, with its Star Points */
    const int story = portStoryMode() == 2;
    sTouched = NULL;
    if (npc != NULL && npc == touched) { /* (tests, $TTYD_RULE_TRACE: the rule asked at a field enemy's touch) */
        portRuleTrace("auto_win_weak", on("auto_win_weak"), "a field enemy touched: %s",
                      on("auto_win_weak") ? "won at once when it is weak" : "the battle");
    }
    /* only a field enemy Mario ran into (no scripted fight), only Mario, and
     * never in the Pit, Master Quest, a challenge or online */
    if ((!on("auto_win_weak") && !story) || npc == NULL || npc != touched || pouch == NULL || mario == NULL ||
        mario->characterId != 0 || (group = npc->battleInfo.groupSetup) == NULL || group->enemyData == NULL) {
        return 0;
    }
    if (strncmp(gp->currentMapName, "jon", 3) == 0 || portMasterQuestOn() || portStateSyncOn() ||
        portChallenge("challenge_ohko") || portChallenge("challenge_guard") || portChallenge("challenge_commands") ||
        portChallenge("challenge_no_battle_items") || portLegendModeOn()) {
        return 0;
    }
    /* the fights the game itself won't let Bump Attack end, or never lets Mario run from */
    if (npc->battleInfo.battleFlags & (NPC_BATTLE_NO_BUMP_ATTACK | NPC_BATTLE_NO_ESCAPE)) {
        return 0;
    }
    for (i = 0; i < group->numEnemies; i++) {
        const BattleUnitSetup* u = &group->enemyData[i];
        if (u->unitKindParams == NULL || u->alliance != 1) {
            continue;
        }
        if (bossCoins(u->unitKindParams->unitType) != 0) {
            return 0; /* a boss */
        }
        top = u->unitKindParams->level > top ? u->unitKindParams->level : top;
        foes++;
    }
    if (story) {
        /* the Star Points the fight would give (BtlUnit_GetExp for each enemy: half the levels it is over
         * Mario's, by the group's size, and its kind's bonus); a fight that would level Mario up plays itself
         * instead, so the level-up comes as ever */
        const float scale = foes <= 2 ? 1.0f : foes == 3 ? 1.1f : foes == 4 ? 1.3f : 1.5f;
        for (i = 0; i < group->numEnemies; i++) {
            const BattleUnitKind* k = group->enemyData[i].unitKindParams;
            if (k == NULL || group->enemyData[i].alliance != 1) {
                continue;
            }
            /* (level sync's own floor too: port/toggles.h) */
            exp += portLevelSyncExp(
                pouch->level > k->level ? 0 : (int)(scale * (float)(k->level - pouch->level) / 2.0f) + k->bonusExp,
                k->bonusExp, group->numEnemies);
        }
        if (portRunRulesNoLevels()) {
            exp = 0; /* (the run rule No level-ups) */
        }
        if (pouch->starPoints + exp >= 100) {
            return 0;
        }
    } else if (top + AUTO_WIN_GAP > pouch->level || portLevelSyncOn()) {
        /* (level sync on: the enemies are raised to Mario's level and pay, so not much weaker) */
        return 0;
    }
    /* a won battle's coins (BtlUnit_GetCoin for each enemy; the field's
     * fbatBattleMode multiplies them as after a battle) and drops */
    for (i = 0; i < group->numEnemies; i++) {
        const BattleUnitKind* k = group->enemyData[i].unitKindParams;
        int b;
        if (k == NULL || group->enemyData[i].alliance != 1) {
            continue;
        }
        coins += k->baseCoin;
        for (b = 0; b < k->bonusCoin; b++) {
            coins += irand(100) < k->bonusCoinRate;
        }
    }
    if (npc->battleInfo.battleFlags & NPC_BATTLE_NO_COINS) {
        coins = 0;
    }
    BattleInfomationSetBattleSetupInfo(info, &npc->battleInfo);
    info->coins = (u32)coins;
    autoWinDrops(&npc->battleInfo);
    runStreakWon(); /* (a battle won all the same) */
    pouch->starPoints = (s16)(pouch->starPoints + exp);
    printf("[rules] auto-win%s: group level %d, Mario %d, %d coins, %d Star Points\n", story ? " (story mode)" : "",
           top, pouch->level, coins, exp);
    fflush(stdout);
    return 1;
}

/* --- Story mode ("story_mode", port/include/port/rules.h) --- */

int portStoryMode(void) {
    const int mode = portLabOn("story_mode") ? portGameplus("story_mode") : 0;
    if (mode == 0 || gp == NULL || portStateSyncOn() || portMasterQuestOn() ||
        strncmp(gp->currentMapName, "jon", 3) == 0 || portChallenge("challenge_ohko") ||
        portChallenge("challenge_guard") || portChallenge("challenge_commands") ||
        portChallenge("challenge_no_battle_items") || portLegendModeOn()) {
        return 0;
    }
    return mode;
}

int portStoryModeBattle(void) {
    return gp != NULL && gp->inBattle && _battleWorkPointer != NULL && !portVersusOn() && portStoryMode() != 0;
}

/* --- Less flashing ("less_flashing") --- */

int portRulesFlashAlpha(int alpha) {
    return on("less_flashing") ? alpha / 4 : alpha;
}

/* the menus' side of it (port/calm.h): the launcher, Settings and the Start menu change plainly */
int portCalm(void) {
    return on("less_flashing");
}

/* tests: $TTYD_BATTLE_RULE=<id> gives every battle a Glitz Pit condition's id (rules_glitz_clear_head); $TTYD_MERLEE=1
 * has Merlee's charm ready to be picked in every battle (rules_merlee_99) */
static void testFrame(void) {
    static int sRule = -1, sMerlee, sIn;
    if (sRule < 0) {
        const char* r = getenv("TTYD_BATTLE_RULE");
        const char* m = getenv("TTYD_MERLEE");
        sRule = r != NULL ? (int)strtol(r, NULL, 0) : 0;
        sMerlee = m != NULL && m[0] == '1';
    }
    if (sRule == 0 && !sMerlee) {
        return;
    }
    if (seqGetSeq() != SEQ_BATTLE || _battleWorkPointer == NULL || _battleWorkPointer->fbatInfo == NULL) {
        sIn = 0;
        return;
    }
    if (sRule != 0) {
        _battleWorkPointer->fbatInfo->ruleType = (u8)sRule;
    }
    if (sMerlee && !sIn) {
        PouchData* pouch = pouchGetPtr();
        pouch->merleeCurseUsesRemaining = 5;
        pouch->merleeNextCurseType = 0;
        pouch->turnsUntilMerleeActivation = 1;
    }
    sIn = 1;
}

/* the linked remake's battle tables read as a battle opens, not at its first hit */
static void dataFrame(void) {
    static int sIn;
    const int in = seqGetSeq() == SEQ_BATTLE;
    int a, b;
    if (in && !sIn) {
        sDrinks = 0;
        sDrinksTurn = -1;
        if (on("rules_status_turns")) {
            portRulesDataTurns(UNIT_NULL, 0, &a, &b);
        }
        if (on("rules_deep_sleep")) {
            portRulesDataWake(NULL, -1, UNIT_NULL);
        }
    }
    sIn = in;
}

void portRulesFrame(void) {
    testFrame();
    dataFrame();
    starPowerFrame();
    portRoomWarpFrame(); /* practice_more_pc.c: a warp asked for */
    portPracticeJumpFrame(); /* practice_jump_pc.c: a jump to a chapter asked for (and its question) */
    dooplissShroom();
    stagehandFrame();
    fpPreview();
    immuneCross();
    portBattleOrderFrame(); /* battle_order_pc.c: turn order and enemy intent */
    sleepySheep(on("rules_sleepy_sheep"));
    badgePrices();
    pitShop(on("rules_pit_shop"));
    bossSeen();
    portBountyFrame();
}
