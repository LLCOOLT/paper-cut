#ifndef PORT_BATTLE_RULES_DATA_H
#define PORT_BATTLE_RULES_DATA_H

/* The numbers of the Remake rules' battle rows that the player's own linked remake gives
 * (port/src/common/battle_rules_data_pc.c). Without one, and online (the players' copies may differ), each rule goes by
 * Paper Cut's own numbers instead (port/src/common/rules_pc.c, port/battle_rules_math.h). */

#ifdef __cplusplus
extern "C" {
#endif

#define PORT_AUDIENCE_KINDS 13 /* AudienceMemberType */

/* what an audience member of this type throws on a stage of this size (0 small, 1 middle, 2 large): {item, weight}
 * pairs ended by item 0, as the game's own tables; NULL without a linked remake */
const int* portRulesDataAudience(int type, int size);
/* the weights of none, one, two and three throws an enemy turn; 0 without a linked remake */
int portRulesDataThrows(int weights[4]);

/* how many battles run from in a row count at most ("rules_run_streak"); 0 without a linked remake */
int portRulesDataRunStreak(void);
/* what a match against the team of this place (0 the champion to 19, -1 a team with none) pays, and what for its condition kept;
 * after: past chapter 3. 0 (nothing changed) when the linked remake doesn't say, or without one */
int portRulesDataGlitzPay(int place, int won, int after, int* pay, int* bonus);
/* the bounty of a battle ("rules_boss_coins") by its area and its name there (or that name's key); -1 without a linked
 * remake or when it has no such battle */
int portRulesDataBounty(const char* area, const char* group);
/* an enemy's level by its kind ("rules_enemy_levels"); 0 without a linked remake or when it names none */
int portRulesDataLevel(int kind);
/* the fewest and the most turns the attack of an enemy of this kind puts to sleep (type 1), stops (2) or poisons (4) for
 * ("rules_status_turns"); 0 without a linked remake or when it names none */
int portRulesDataTurns(int kind, int type, int* low, int* high);
/* the percent chance that a hit wakes a sleeper ("rules_deep_sleep"), by the item's weapon, else by what of the stage or
 * the audience it is (PORT_WAKE_*, -1 neither), else by the enemy's kind and the weapon's element; -1 without a linked
 * remake or when it names none */
enum {
    PORT_WAKE_THROWN = 0, /* + 0 can, 1 rock, 2 bone, 3 hammer */
    PORT_WAKE_FRAME = 4,  /* + Mario's rank */
    PORT_WAKE_FALL = 8,   /* + 9 * Mario's rank + what falls */
    PORT_WAKE_NOZZLE = 44, /* + the nozzles' type */
    PORT_WAKE_WALLS = 48, /* + 0 for all, 1 for Mario's side, 2 for the enemies */
    PORT_WAKE_OTHERS = 51
};
struct BattleWeapon;
int portRulesDataWake(const struct BattleWeapon* weapon, int other, int kind);
/* the items Mystery may stop on early (late 0) or late, ended by 0, and the weight of each ("rules_mystery_box"); NULL
 * without a linked remake. playable: the items its script can play */
const int* portRulesDataMystery(int late, const int** weights, int (*playable)(int item));
/* how a Swoopula's roll weighs its swoop and its drink ("rules_swoopula_swoop"); 0 without a linked remake */
int portRulesDataSwoop(int weights[2]);
/* Hammer Throw's power words, a failed and a good throw for each hammer ("remake_balance"); 0 without a linked remake */
int portRulesDataHammerThrow(int words[6]);
/* the i-th badge with a price in the linked remake ("rules_badge_prices"): the item, and what it costs, costs at a sale
 * and sells for, 0 where the copy names none; 0 past the last, and without a linked remake */
int portRulesDataPrice(int i, int* item, int price[3]);
/* Star Power from a move ("remake_balance"): what its command and its Stylish count for (each by its weapon; a guest's of
 * Paper Cut's by the partners' plainest), its chance of a BINGO point, and what multiplies them; 0 without a linked
 * remake or when a number is missing */
typedef struct PortStarPower {
    float command, stylish;
    int bingoChance;
    float done[3];                    /* both done, the command alone, the Stylish alone */
    float mario[2], partner[2];       /* in Danger, in Peril */
    float bingo[4];                   /* the boost's, by the row's card */
    float crowd[PORT_AUDIENCE_KINDS]; /* what one of each kind weighs */
} PortStarPower;
int portRulesDataStarPower(const struct BattleWeapon* command, const struct BattleWeapon* stylish, PortStarPower* out);
/* where Run Away's gauge starts in the Doopliss fight he can't be hurt in ("rules_doopliss"); 0 without a linked remake */
int portRulesDataDooplissRun(void);
/* the mercies' percent ("rules_hurt_mercy"): two steps of Mario's HP percent and the percent at each (the fork's and the
 * water's in percent[0], at any HP); 0 without a linked remake */
enum {
    PORT_MERCY_HEART,  /* a heart in place of a gift */
    PORT_MERCY_THROW,  /* a harmful throw held back */
    PORT_MERCY_NOZZLE, /* the nozzles held back */
    PORT_MERCY_WALLS,  /* the walls stay up */
    PORT_MERCY_COINS,  /* coins in place of what falls */
    PORT_MERCY_FORK,   /* a fork on a sleeping Mario */
    PORT_MERCY_WATER,  /* water on an ailing Mario */
};
int portRulesDataMercy(int what, int step[2], int percent[2]);

#ifdef __cplusplus
}
#endif
#endif
