/* The Journal's Paper Mario 64 Tattle Log: where each enemy not met yet turns up (port/include/port/pm64_enemy.h,
 * portPm64EnemyWhere). An enemy is met when it fights: as the cousin of a TTYD enemy of a mode's picked fight
 * (pm64_media_aurora.c), or joining one with its own moves (pm64_bosses_aurora.c's newcomers). The general line
 * named the Pit of 100 Trials and Master Quest for all of them, but several are only in some places: the Glitz Pit's
 * teams (the Big Bandit's Monty Mole, the Red Spike Top's Bony Beetle), chapter 4's Creepy Steeple (Spike Top)...
 * and a player looked for them in the Pit (12-18). Each enemy's line names its own place; the table is checked
 * against the battle tables by tools/port/pm64_tattle_reach.py --check, so every line is true and every enemy has
 * a place in normal play. */
#include "port/pm64_enemy.h"
#include "port/tr.h"

#include <stdio.h>
#include <string.h>

enum {
    WHERE_PIT_MQ,    /* the Pit of 100 Trials and Master Quest (the general line) */
    WHERE_PIT,       /* the Pit of 100 Trials alone: floors arg1 to arg9 (arg the tens) */
    WHERE_MQ,        /* Master Quest's fights in chapter arg */
    WHERE_MQ_SEWERS, /* Master Quest's fights in the sewers under Rogueport (their far rooms) */
    WHERE_GLITZ,     /* the endless Glitz Pit (and the story's Glitz Pit in Master Quest) */
    WHERE_GLITZ_PIT, /* the endless Glitz Pit, and from Lakitu's eggs in the Pit, floors arg1 to arg9 */
};

static const struct {
    const char* english; /* pm64_enemy_pc.c's kEnemies */
    int where, arg;
} kWhere[] = {
    {"Goomba", WHERE_MQ, 1},
    {"Spiked Goomba", WHERE_MQ, 1},
    {"Paragoomba", WHERE_MQ, 1},
    {"Koopa Troopa", WHERE_MQ, 1},
    {"Paratroopa", WHERE_MQ, 1},
    {"Fuzzy", WHERE_PIT_MQ, 0},
    {"Bob-omb", WHERE_PIT_MQ, 0},
    {"Bullet Bill", WHERE_MQ, 5},
    {"Bill Blaster", WHERE_MQ, 5},
    {"Monty Mole", WHERE_GLITZ, 0},
    {"Cleft", WHERE_PIT_MQ, 0},
    {"Pokey", WHERE_PIT_MQ, 0},
    {"Bandit", WHERE_PIT_MQ, 0},
    {"Pokey Mummy", WHERE_PIT_MQ, 0},
    {"Buzzy Beetle", WHERE_MQ, 4},
    {"Swooper", WHERE_MQ, 4},
    {"Stone Chomp", WHERE_PIT_MQ, 0},
    {"Forest Fuzzy", WHERE_PIT_MQ, 0},
    {"Hyper Goomba", WHERE_PIT_MQ, 0},
    {"Hyper Paragoomba", WHERE_PIT_MQ, 0},
    {"Hyper Cleft", WHERE_PIT_MQ, 0},
    {"Shy Guy", WHERE_PIT_MQ, 0},
    {"Jungle Fuzzy", WHERE_PIT_MQ, 0},
    {"Putrid Piranha", WHERE_MQ, 5},
    {"Lava Bubble", WHERE_PIT_MQ, 0},
    {"Spike Top", WHERE_MQ, 4},
    {"Lakitu", WHERE_PIT_MQ, 0},
    {"Spiny", WHERE_GLITZ_PIT, 2},
    {"Crazee Dayzee", WHERE_MQ, 4},
    {"Amazy Dayzee", WHERE_PIT_MQ, 0},
    {"Ruff Puff", WHERE_MQ, 6},
    {"Frost Piranha", WHERE_PIT_MQ, 0},
    {"Ember", WHERE_MQ, 5},
    {"Dry Bones", WHERE_PIT_MQ, 0},
    {"Bony Beetle", WHERE_GLITZ, 0},
    {"Magikoopa", WHERE_MQ_SEWERS, 0},
    {"Koopatrol", WHERE_MQ_SEWERS, 0},
    {"Hammer Bro", WHERE_GLITZ, 0},
    {"Gloomba", WHERE_PIT, 0},
    {"Paragloomba", WHERE_PIT, 1},
    {"Spiked Gloomba", WHERE_PIT, 2},
    {"Dark Koopa", WHERE_PIT, 3},
    {"Dark Paratroopa", WHERE_PIT, 4},
};

const char* portPm64EnemyWhere(int i, char* out, int size) {
    const Pm64EnemyInfo* e = portPm64EnemyInfo(i);
    int where = WHERE_PIT_MQ, arg = 0;
    size_t k;
    if (out == NULL || size <= 0) {
        return out;
    }
    for (k = 0; e != NULL && k < sizeof(kWhere) / sizeof(kWhere[0]); k++) {
        if (strcmp(kWhere[k].english, e->english) == 0) {
            where = kWhere[k].where;
            arg = kWhere[k].arg;
            break;
        }
    }
    switch (where) {
    case WHERE_PIT:
        snprintf(out, (size_t)size, portTrGame("Not met yet. It turns up in the Pit of 100 Trials, floors %d to %d."),
                 arg * 10 + 1, arg * 10 + 9);
        break;
    case WHERE_MQ:
        snprintf(out, (size_t)size, portTrGame("Not met yet. It turns up in Master Quest, in chapter %d's fights."), arg);
        break;
    case WHERE_MQ_SEWERS:
        snprintf(out, (size_t)size, "%s",
                 portTrGame("Not met yet. It turns up in Master Quest, in the far rooms of the sewers under Rogueport."));
        break;
    case WHERE_GLITZ:
        snprintf(out, (size_t)size, "%s",
                 portTrGame("Not met yet. It fights in the Glitz Pit's teams: in the endless Glitz Pit, and in "
                            "Master Quest's chapter 3."));
        break;
    case WHERE_GLITZ_PIT:
        snprintf(out, (size_t)size,
                 portTrGame("Not met yet. It fights in the endless Glitz Pit, and hatches from Lakitu's eggs in the "
                            "Pit of 100 Trials, floors %d to %d."),
                 arg * 10 + 1, arg * 10 + 9);
        break;
    default:
        snprintf(out, (size_t)size, "%s",
                 portTrGame("Not met yet. Paper Mario's enemies turn up in the Pit of 100 Trials and in Master Quest."));
        break;
    }
    return out;
}
