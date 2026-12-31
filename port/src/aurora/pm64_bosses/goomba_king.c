/* Paper Mario 64: the Goomba King with the Red and Blue Goombas (pm64_boss.h), the prologue's last fight, before his
 * fortress. The King: 10 HP, defence 0; the brothers, beaten once already, 2 HP each. He kicks (1 damage), or leaps
 * where he stands, and the ground's shake brings a Goomnut down on Mario (2 damage). The brothers headbonk for 1.
 * Beating the King alone doesn't end it: all three have to fall. (The Goomnut Tree that Mario or his partner can shake
 * in Paper Mario stands in that room and is not here.)
 *
 * His fight in the lists: number 11 (PM64_FIGHT_GOOMBA_KING, port/include/port/pm64.h), shown first, as he is met.
 *
 * Rows of sprite 98: 0 still, 1 stands, 2 and 3 talk, 4 walks, 5 swings a foot back and kicks (out 32 frames in), 6
 * hurt, 7 runs, 9 boasts, 11 crouches, 12 sits in the air, 13 dizzy. Of sprite 97 (palette 0 red, 1 blue): 2 stands, 4
 * walks, 6 runs, 8 in the air, 9 hurt, 10 shouts, 13 dizzy. Sprite 99: the Goomnut. */
#include "pm64_boss.h"

/* (heavy steps, his leap and his landing; the brothers' are a Goomba's) */
static const Pm64BossSounds kKingSfx = {.step = {"SOUND_GIANT_WALK_1", "SOUND_GIANT_WALK_2"},
                                        .jump = "SOUND_GIANT_JUMPS", .land = "SOUND_GIANT_LANDS",
                                        .hurt = "SOUND_FOE_OUCH", .death = "SOUND_FOE_BEATEN"};
static const Pm64BossSounds kGoombaBroSfx = {.step = {"SOUND_GOOMBA_WALK", "SOUND_GOOMBA_WALK"},
                                             .jump = "SOUND_FOE_SMALL_JUMP", .hurt = "SOUND_FOE_OUCH"};

static const Pm64Boss kUnits[] = {
    /* 1: the Goomba King, behind the brothers */
    {"Goomba King", 0x05, 0x05, 98, -1, 1.0f, UNIT_UNUSED_MARILYN2, 10, 0, 80, 90, 1, 4, 11, 6,
     {{MV_RUSH, 1, 5, 1, 0, NULL, .windup = 13, .go = "SOUND_DOJO_KICK"},
      {MV_QUAKE, 2, 12, 1, 0, NULL, .fx = FX_GOOMNUT},
      {-1}},
     0, 0, 0, 0, {2, 3}, .startMsg = PM64_MSG(0x0B, 0xCA), .talkRow = 9, .sounds = &kKingSfx, .song = 0x07,
     .ownTattle = "That's the Goomba King, the boss of Red Goomba and Blue Goomba.<p>Max HP is {HP}, Attack is {ATK}, "
                  "and Defense is {DEF}.<p>When he stomps, a Goomnut drops right on your head. He's big, but you're "
                  "way tougher, so go knock that crown off!<k>",
     .ownStart = "So you're here, Mario! The Goomba King will stomp you flat!<k>"},
    /* 2: Blue Goomba, in front */
    {"Blue Goomba", 0x04, 0x04, 97, 1, 1.0f, UNIT_UNUSED_REPORTER, 2, 0, 32, 36, 2, 6, 2, 9,
     {{MV_JUMP, 1, 8, 1, 0, NULL}, {-1}},
     .at = {-85, 0, 12}, .startMsg = PM64_MSG(0x0B, 0xCC), .talkRow = 10, .sounds = &kGoombaBroSfx,
     .ownTattle = "That's Blue Goomba, Red Goomba's little brother.<p>Max HP is {HP}, Attack is {ATK}, and Defense "
                  "is {DEF}.<p>He does whatever the Goomba King says. His headbonk is nothing special, so you've got "
                  "this!<k>",
     .ownStart = "We're right behind you, King!<k>"},
    /* 3: Red Goomba, between them */
    {"Red Goomba", 0x03, 0x03, 97, 0, 1.0f, UNIT_UNUSED_ZESS_T, 2, 0, 32, 36, 2, 6, 2, 9,
     {{MV_JUMP, 1, 8, 1, 0, NULL}, {-1}},
     .at = {-48, 0, 4}, .startMsg = PM64_MSG(0x0B, 0xCB), .talkRow = 10, .sounds = &kGoombaBroSfx,
     .ownTattle = "That's Red Goomba, the big brother of the Goomba Bros.<p>Max HP is {HP}, Attack is {ATK}, and "
                  "Defense is {DEF}.<p>He works for the Goomba King, and he headbonks like any other Goomba. No "
                  "sweat!<k>",
     .ownStart = "Get him, King!<k>"},
};

const Pm64BossSet kPm64Boss_goomba_king = {"goomba_king", kUnits, (int)(sizeof(kUnits) / sizeof(kUnits[0])), 1};
