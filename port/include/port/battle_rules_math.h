#ifndef PORT_BATTLE_RULES_MATH_H
#define PORT_BATTLE_RULES_MATH_H

#include <stddef.h>

/* The plain arithmetic of the Remake rules' battle rows (port/src/common/rules_pc.c), with nothing of the game in it:
 * tests/port/battle_rules_test.c checks it on its own. */

/* a draw by weight: the place the roll (0 to the weights' sum - 1) falls on among n weights; n when it is past them */
static inline int pbrPick(const int* weights, int n, int roll) {
    int i;
    for (i = 0; i < n; i++) {
        if (weights[i] > 0 && (roll -= weights[i]) < 0) {
            return i;
        }
    }
    return n;
}

/* --- "rules_hurt_mercy", Paper Cut's own: the more hurt Mario is, the likelier a mercy, in percent: none from three
 * fifths of his HP up, then a percent for each percent under them, and never more than two in five --- */
#define PBR_MERCY_FROM 60
#define PBR_MERCY_MOST 40
static inline int pbrMercy(int hp, int max) {
    const int now = max > 0 ? hp * 100 / max : 100;
    const int mercy = PBR_MERCY_FROM - now;
    return mercy < 0 ? 0 : mercy > PBR_MERCY_MOST ? PBR_MERCY_MOST : mercy;
}

/* the linked remake's: two steps of HP percent, a number for each; the lower step he is under counts */
static inline int pbrMercyStep(int hp, int max, const int step[2], const int percent[2]) {
    const int now = max > 0 ? hp * 100 / max : 100;
    const int low = step[0] <= step[1] ? 0 : 1;
    return now <= step[low] ? percent[low] : now <= step[1 - low] ? percent[1 - low] : 0;
}

/* --- "rules_glitz_pay", Paper Cut's own: the game's pay, by the beaten team's place (0 the champion, 20 the lowest)
 * where the game goes by Mario's own, and half of it again for the condition kept --- */
#define PBR_ARENA_LOWEST 20
static inline int pbrArenaPay(int place) {
    if (place <= 0) {
        return 20;
    }
    place = place > PBR_ARENA_LOWEST ? PBR_ARENA_LOWEST : place;
    return (place > 10 ? 2 : 5) + (22 - place) / 2;
}
static inline int pbrArenaBonus(int pay) {
    return (pay + 1) / 2;
}

/* --- "rules_boss_coins", Paper Cut's own: a floor of the Pit pays a few coins, one more with every ten floors --- */
static inline int pbrPitBounty(int floor) {
    return floor < 0 ? 3 : floor > 99 ? 12 : 3 + floor / 10;
}

/* the coins of a bounty that falls over so many frames: how many of n have fallen after frame f (0 the first) */
static inline int pbrFallen(int n, int f, int frames) {
    return f + 1 >= frames ? n : n * (f + 1) / frames;
}

/* --- "rules_glitz_conditions": the last conditions aren't given again soon --- */
#define PBR_KEPT 10 /* how many are remembered (PORT_GLITZ_RULES_KEPT) */

/* TRUE when a condition (its code, 1 up) drawn now is taken, given the last ones, the newest first (0 none): the last
 * one never, an older one the likelier the longer ago it was; roll 0 to PBR_KEPT - 1 */
static inline int pbrConditionTaken(const int last[PBR_KEPT], int code, int roll) {
    int i;
    for (i = 0; i < PBR_KEPT; i++) {
        if (last[i] == code) {
            return i > 0 && roll <= i;
        }
    }
    return 1;
}

/* --- "rules_run_streak": a battle run from makes the next one harder to leave --- */
#define PBR_STREAK_MAX 3 /* the most the file holds */
#define PBR_STREAK_OWN 2 /* the most that count without a linked remake */

/* the Run Away gauge's start: a quarter off for each battle run from in a row; a full one stays full */
static inline int pbrRunRate(int rate, int streak) {
    int i;
    for (i = 0; rate < 100 && i < streak; i++) {
        rate -= rate / 4;
    }
    return rate;
}

/* the streak, most at most, after a try to run from enemies whose gauge starts at rate */
static inline int pbrRunStreakNext(int streak, int rate, int away, int most) {
    if (rate >= 100) {
        return streak;
    }
    streak += away ? 1 : -1;
    return streak < 0 ? 0 : streak > most ? most : streak;
}

/* --- "rules_status_turns", Paper Cut's own: a third off, rounded for the enemy --- */
static inline int pbrShorterTurns(int turns) {
    return turns - turns / 3;
}

/* --- "rules_deep_sleep", Paper Cut's own for what isn't Mario's side's attack: the harder a hit, the likelier it wakes
 * a sleeper, never more than the game's own chance --- */
static inline int pbrWake(int hurt, int most) {
    const int chance = hurt * 5 < 10 ? 10 : hurt * 5;
    return chance > most ? most : chance;
}

/* --- "rules_swoopula_swoop": a Swoopula swoops or drinks --- */
#define PBR_DRINKS_ROUND 1 /* ours: how many of them drink in one round */
#define PBR_WEARY 3        /* ours: Mario's side under a third of its HP is let off */

/* what it does: 1 swoop, 0 drink, -1 either (a roll). hp and most: its own; side and sideMost: Mario's and the partner's
 * together; drinks: of all of them this round */
static inline int pbrSwoop(int hp, int most, int side, int sideMost, int drinks) {
    if (drinks >= PBR_DRINKS_ROUND) {
        return 1;
    }
    return hp < most && side * PBR_WEARY >= sideMost ? 0 : -1;
}

/* what a battle pays with "rules_boss_coins" on or off: the linked copy's amount (below 0: none read), else our own; an
 * own amount below 0 pays nothing (a boss with another form to come) */
static inline int pbrBounty(int on, int own, int linked) {
    return !on || own < 0 ? 0 : linked >= 0 ? linked : own;
}

/* --- "rules_badge_prices" --- whether the remake's prices belong in the item table: only with a copy linked, never in
 * an online session (each game its own copy, or none) or in a file whose seed counts on the game's (the open world's,
 * Archipelago's) */
static inline int pbrPricesWanted(int on, int linked, int online, int seeded) {
    return on && linked && !online && !seeded;
}

/* a price in the table, now `at`: the game's becomes the remake's (0: it names none) or goes back; any other price,
 * another feature's, stays */
static inline int pbrPriceNext(int at, int game, int remake, int want) {
    return remake <= 0 || at != (want ? game : remake) ? at : want ? remake : game;
}

/* --- "rules_doopliss" --- Doopliss beaten in the second fight gets up again, until Vivian is with Mario */
static inline int pbrDooplissUp(int on, int vivian) {
    return on && !vivian;
}

/* --- "remake_balance": Star Power from a move, in hundredths --- crowd: the square root of the crowd's weight;
 * command, stylish: what each earned, 0 when it wasn't done; done: the multipliers for both, the command alone and
 * the Stylish alone; more: every other one */
static inline int pbrStarPower(float crowd, float command, float stylish, const float done[3], float more) {
    const float times = command > 0.0f ? (stylish > 0.0f ? done[0] : done[1]) : stylish > 0.0f ? done[2] : 0.0f;
    const float gain = crowd * (command + stylish) * times * more;
    return gain > 0.0f && gain < 100000.0f ? (int)gain : 0;
}

/* a share given as a number from a data file (a percentage, or a part of one) as a whole weight */
static inline int pbrWeight(float v, int parts) {
    return v <= 0.0f ? 0 : (int)(parts ? v * 1000.0f + 0.5f : v * 10.0f + 0.5f);
}

/* --- what each row gives, on or off, linked or not: the game's own number with the row off, the linked remake's when it
 * has one (its functions in rules_pc.c hand in what is true now, and `roll`, the die they throw) --- */

/* "rules_enemy_levels": linked 0 or below, nothing read */
static inline int pbrLevel(int on, int game, int linked) {
    return on && linked > 0 ? linked : game;
}

/* "rules_merlee_99": her charm for Star Points leaves the draw at level 99, never before */
static inline int pbrMerlee(int on, int level, int range, int starShare) {
    return on && level >= 99 ? range - starShare : range;
}

/* "rules_status_turns": linked, a roll from low to high; else a third off */
static inline int pbrStatusTurns(int on, int game, int linked, int low, int high, int roll) {
    return !on ? game : !linked ? pbrShorterTurns(game) : high > low ? low + roll % (high - low + 1) : low;
}

/* "rules_deep_sleep": who hits the sleeper */
enum { PBR_HIT_NONE, PBR_HIT_CHARGED, PBR_HIT_OURS, PBR_HIT_OTHER };
static inline int pbrWakeChance(int on, int game, int who, int linked, int hurt) {
    if (!on) {
        return game;
    }
    return who == PBR_HIT_CHARGED ? 100 : who != PBR_HIT_OTHER ? 0 : linked >= 0 ? linked : pbrWake(hurt, game);
}

/* "rules_audience_gifts": how many the crowd may throw (weights, linked: of none to three; roll: to their sum, or to
 * PBR_THROW_ONE_IN); and the weight of a rock or a can in the game's list, which Luigi never throws */
#define PBR_THROW_ONE_IN 8
#define PBR_JUNK_SHARE 2
static inline int pbrThrows(int on, int game, const int* weights, int roll) {
    int n;
    if (!on) {
        return game;
    }
    if (weights == NULL) {
        return roll == 0;
    }
    n = pbrPick(weights, 4, roll);
    return n > 3 ? 0 : n;
}
static inline int pbrJunk(int weight, int luigi) {
    return luigi ? 0 : (weight + PBR_JUNK_SHARE - 1) / PBR_JUNK_SHARE;
}

/* "rules_hurt_mercy", a chance by Mario's HP: linked, its two steps */
static inline int pbrMercyChance(int on, int linked, int hp, int max, const int step[2], const int percent[2]) {
    return !on ? 0 : linked ? pbrMercyStep(hp, max, step, percent) : pbrMercy(hp, max);
}

/* "rules_run_streak": how many battles run from count, and where the gauge starts */
static inline int pbrStreakMost(int linked) {
    return linked <= 0 ? PBR_STREAK_OWN : linked > PBR_STREAK_MAX ? PBR_STREAK_MAX : linked;
}
static inline int pbrRunStart(int on, int rate, int streak, int most) {
    return on ? pbrRunRate(rate, streak > most ? most : streak) : rate;
}

/* "rules_glitz_pay": what a match pays, *bonus of it for the condition. linked: base and extra are the remake's; else a
 * win is ours by the beaten team's place, a loss the game's */
static inline int pbrGlitzPay(int on, int game, int won, int kept, int place, int linked, int base, int extra, int* bonus) {
    *bonus = 0;
    if (!on) {
        return game;
    }
    if (!linked) {
        base = won ? pbrArenaPay(place) : game;
        extra = pbrArenaBonus(base);
    }
    *bonus = won && kept ? extra : 0;
    return base + *bonus;
}

/* "remake_balance": how Hammer Throw counts (0 the game's, 1 one more a badge with any hammer, 2 linked), and the base
 * Appeal's Star Power counts from (own 0 or below: none in this session) */
static inline int pbrThrowCount(int on, int linked) {
    return !on ? 0 : linked ? 2 : 1;
}
static inline int pbrAppeal(int on, int game, int own) {
    return on && own > 0 ? own : game;
}

#endif
