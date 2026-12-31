/* Paper Mario 64: the dojo in Toad Town (pm64_boss.h; its place in the world: pm64_dojo_aurora.c). Five fights in
 * a fixed order, each stronger: Chan, Lee (who copies Mario's partner), then The Master three times.
 * Names in section 0x29: the Master 0x68, Chan 0x69, Lee 0x6A; Tattles in 0x1C: the Master 0x74 to 0x76 by round,
 * Chan 0x77, Lee 0x78; their lines in section 0x02. Music: the usual battle song for Chan and Lee, a song of his
 * own for The Master.
 * Rows. Chan (162): 0 still, 1 stands, 2 on his back, 3 walks, 4 runs, 5 spins in his shell, 6 hurt, 12 into the
 * shell, 13 out of it. Lee (163): 2 stands, 3 walks, 4 runs, 6 talks, 8 crouches, 9 in the air, 10 lands, 11
 * hurt. The Master (161): 2 stands, 3 stands glowing, 7 runs, 8 runs glowing, 9 talks, 10 talks glowing, 14 a
 * punch, 15 a kick, 16 and 17 winds up and holds, 18 strikes down, 19 palm out, 20 a punch upwards, 22 hurt
 * glowing, 23 hurt. Lee's copies: the partners' battle sprites, 8 to 15. */
#include "pm64_boss.h"

/* (Chan: his jump, his spinning up, his letting go) */
static const Pm64BossSounds kChanSfx = {.jump = "SOUND_SHORT_DROP", .hurt = "SOUND_FOE_OUCH",
                                        .death = "SOUND_FOE_BEATEN"};
/* (Lee: his steps and his leap, taking a shape, losing it) */
static const Pm64BossSounds kLeeSfx = {.step = {"SOUND_MIMIC_WALK", "SOUND_MIMIC_WALK"},
                                       .jump = "SOUND_MIMIC_LEAPS", .hurt = "SOUND_FOE_OUCH",
                                       .death = "SOUND_FOE_BEATEN", .power = "SOUND_MIMIC_CHANGES",
                                       .exit = "SOUND_SMOKE_PUFF"};
static const Pm64BossSounds kCopySfx = {.hurt = "SOUND_FOE_OUCH", .exit = "SOUND_SMOKE_PUFF"};
/* The Master, in all three fights: SOUND_DOJO_FAST_FEET as he runs, SOUND_DOJO_NEW_STANCE before the blow, SOUND_DOJO_PUNCH
   as it lands */
static const Pm64BossSounds kMasterSfx = {.step = {"SOUND_DOJO_FAST_FEET", "SOUND_DOJO_FAST_FEET"}, .stepDist = 60,
                                          .jump = "SOUND_DOJO_LEAP", .hurt = "SOUND_FOE_OUCH",
                                          .death = "SOUND_FOE_BEATEN"};

/* Lee's copies' power by the copied partner's rank */
static const signed char kHeadbonk[] = {1, 2, 3};
static const signed char kTwoThreeFive[] = {2, 3, 5};
static const signed char kThreeFourFive[] = {3, 4, 5};
static const signed char kSlap[] = {1, 1, 1};

static const Pm64Boss kUnits[] = {
    /* 1: Chan, a Buzzy Beetle: 15 HP, defence 2, 0 on his back. The Shell Toss every turn, 2 damage: he runs up,
     * tucks in, spins and shoots into Mario, comes out, goes home. A jump flips him: his next turn he only gets
     * up. A battle cry, and a line at half his HP. (In Paper Mario's caves one also drops from the ceiling, not
     * in the dojo.) */
    {"Chan", 0x69, 0x77, 162, -1, 1.0f, UNIT_UNUSED_FIGHTER, 15, 2, 22, 18, 1, 4, 0, 6,
     {{MV_RUSH, 2, 12, 1, 0, NULL, .release = 5, .windup = 30, .post = 13, .wind = "SOUND_DOJO_SHELL_TURNS",
       .go = "SOUND_DOJO_SHELL_THROWN"},
      {-1}},
     0, 0, 0, 0, {0}, .downRow = 2, .startMsg = PM64_MSG(0x02, 0x1F), .lowAt = 50, .lowMsg = PM64_MSG(0x02, 0x21),
     .sounds = &kChanSfx, .song = 0x02, .flips = 1},
    /* 2: Lee: 20 HP, defence 0. His turn: he takes the shape of Mario's partner, with a line and a sound. The
     * copy acts once, then loses its disguise in a puff, and Lee's Flying Tackle follows at once: a crouch, a
     * leap into Mario, 5 damage. A line at half his HP. */
    {"Lee", 0x6A, 0x78, 163, -1, 1.0f, UNIT_UNUSED_ANTI_GUY, 20, 0, 36, 36, 2, 4, 8, 11,
     {{MV_COPY, 0, 6, 1, 0, NULL, .unit1 = 6, .msg = PM64_MSG(0x02, 0x27)},
      {MV_RUSH, 5, 8, 0, 3, NULL, .release = 9, .windup = 10, .post = 10, .go = "SOUND_MIMIC_LEAPS"},
      {-1}},
     0, 0, 0, 0, {0}, .lowAt = 50, .lowMsg = PM64_MSG(0x02, 0x28), .talkRow = 6, .sounds = &kLeeSfx,
     .song = 0x02},
    /* 3: The Master, first round: 50 HP, defence 0. The Strike every turn, 6 damage: he runs up, winds up, holds,
     * strikes down, goes home. One line at his first turn, one at half his HP. */
    {"The Master", 0x68, 0x74, 161, -1, 1.0f, UNIT_UNUSED_MASTER, 50, 0, 30, 35, 2, 7, 17, 23,
     {{MV_POUND, 6, 16, 1, 0, NULL, .wind = "SOUND_DOJO_NEW_STANCE", .go = "SOUND_DOJO_PUNCH"}, {-1}},
     0, 0, 0, 0, {0}, .startMsg = PM64_MSG(0x02, 0x2E), .lowAt = 50, .lowMsg = PM64_MSG(0x02, 0x31), .talkRow = 9,
     .sounds = &kMasterSfx, .song = 0x2C},
    /* 4: The Master, second round: 75 HP, defence 0, glowing from the start. 20 times in 100 he strikes twice (5,
     * then 6), else once (8): he runs up, takes his stance, punches, kicks. A battle cry, and a line at half his
     * HP. */
    {"The Master", 0x68, 0x75, 161, -1, 1.0f, UNIT_UNUSED_REPORTER, 75, 0, 30, 35, 3, 8, 32, 22,
     {{MV_RUSH, 5, 14, 20, 0, NULL, .release = 15, .windup = 20, .hits = 2, .rise = 1,
       .wind = "SOUND_DOJO_NEW_STANCE", .go = "SOUND_DOJO_KICK"},
      {MV_RUSH, 8, 14, 80, 0, NULL, .release = 15, .windup = 20, .wind = "SOUND_DOJO_NEW_STANCE",
       .go = "SOUND_DOJO_PUNCH"},
      {-1}},
     0, 0, 0, 0, {0}, .startMsg = PM64_MSG(0x02, 0x33), .lowAt = 50, .lowMsg = PM64_MSG(0x02, 0x36), .talkRow = 10,
     .sounds = &kMasterSfx, .song = 0x2C},
    /* 5: The Master, third round: 99 HP, defence 1. While Mario has more than 20 HP: 30 in 100 three strikes (5,
     * 6, 7; the first time with a line before them), 20 in 100 two (6, 7), else one (10); at 20 or less two or
     * one, as often. Here "more than 20" is Mario's HP above 40% (20 of a late Paper Mario Mario's 50:
     * C_MARIO_HIGH), and three falls to two below it (30 + 20 against the one's 50). The palm and the punch
     * upwards for the single blow. A battle cry, and a line at half. */
    {"The Master", 0x68, 0x76, 161, -1, 1.0f, UNIT_UNUSED_MINI_BZZAP, 99, 1, 30, 35, 3, 8, 32, 22,
     {{MV_RUSH, 5, 14, 30, 0, NULL, .release = 15, .windup = 20, .hits = 3, .rise = 1, .cond = C_MARIO_HIGH,
       .else1 = 2, .msg = PM64_MSG(0x02, 0x3C), .wind = "SOUND_DOJO_NEW_STANCE", .go = "SOUND_DOJO_KICK"},
      {MV_RUSH, 6, 14, 20, 0, NULL, .release = 15, .windup = 20, .hits = 2, .rise = 1,
       .wind = "SOUND_DOJO_NEW_STANCE", .go = "SOUND_DOJO_KICK"},
      {MV_RUSH, 10, 19, 50, 0, NULL, .release = 20, .windup = 24, .wind = "SOUND_DOJO_NEW_STANCE",
       .go = "SOUND_DOJO_PUNCH"},
      {-1}},
     0, 0, 0, 0, {0}, .startMsg = PM64_MSG(0x02, 0x38), .lowAt = 50, .lowMsg = PM64_MSG(0x02, 0x3B), .talkRow = 10,
     .sounds = &kMasterSfx, .song = 0x2C},

    /* 6 to 13: Lee's copies, in port/pm64.h's order of the partners (Goombario first: Lee's MV_COPY unit1). Each
     * plays on Lee's HP for one turn (copyTurns), then Lee falls back and tackles. Each has its own Tattle in the
     * ROM (0x1C: 0x8A Watt, 0x8B Kooper, 0x8C Goombario, 0x8D Sushie, 0x8E Lakilester, 0x8F Parakarry, 0x90
     * Bombette, 0x91 Bow), said while Lee holds that shape (pm64_bosses_aurora.c formTattle); one Lee in the
     * Tattle Log (a copy's Tattle marks his). */
    /* 6: Goombario: the Headbonk, two hits of 1 / 2 / 3 by rank. (His Tattle turn, 40%, is left out: TTYD has no
     * Tattle for an enemy to use.) */
    {"Lee (Goombario)", 0x6A, 0x8C, 8, -1, 1.0f, UNIT_UNUSED_TEST, 20, 0, 24, 24, 1, 3, 4, 10,
     {{MV_JUMP, 1, 6, 1, 0, NULL, .ranks = kHeadbonk, .hits = 2, .go = "SOUND_GOOMBARIO_HEAD_HIT"}, {-1}},
     0, 0, 0, 0, {0}, .talkRow = 15, .sounds = &kCopySfx, .copyTurns = 1},
    /* 7: Kooper, defence 1: the Shell Toss, 2 / 3 / 5 */
    {"Lee (Kooper)", 0x6A, 0x8B, 9, -1, 1.0f, UNIT_UNUSED_HYPER_BOB_OMB, 20, 1, 26, 30, 4, 6, 14, 17,
     {{MV_RUSH, 2, 14, 1, 0, NULL, .release = 13, .windup = 20, .post = 15, .ranks = kTwoThreeFive,
       .wind = "SOUND_KOOPER_IN_SHELL", .go = "SOUND_KOOPER_SHELL_OFF"},
      {-1}},
     0, 0, 0, 0, {0}, .sounds = &kCopySfx, .copyTurns = 1},
    /* 8: Bombette: the Body Slam, 2 / 3 / 5 */
    {"Lee (Bombette)", 0x6A, 0x90, 10, -1, 1.0f, UNIT_UNUSED_ULTRA_BOB_OMB, 20, 0, 26, 24, 4, 8, 10, 18,
     {{MV_RUSH, 2, 15, 1, 0, NULL, .release = 16, .windup = 20, .ranks = kTwoThreeFive,
       .go = "SOUND_BOMBETTE_BUMP"},
      {-1}},
     0, 0, 0, 0, {0}, .sounds = &kCopySfx, .copyTurns = 1},
    /* 9: Parakarry, flying, defence 1: the Sky Dive, 2 / 3 / 5 */
    {"Lee (Parakarry)", 0x6A, 0x8F, 11, -1, 1.0f, UNIT_UNUSED_HOTDOG_MASTER, 20, 1, 34, 34, 1, 3, 4, 14,
     {{MV_RUSH, 2, 4, 1, 0, NULL, .release = 5, .windup = 16, .post = 6, .ranks = kTwoThreeFive,
       .wind = "SOUND_PARAKARRY_READY", .go = "SOUND_PARAKARRY_SWOOP"},
      {-1}},
     0, 0, 0, 0, {0}, .fly = 30, .sounds = &kCopySfx, .copyTurns = 1},
    /* 10: Watt, flying, electric to the touch, proof against shock: the Electro Dash, shock 3 / 4 / 5 through
     * defence */
    {"Lee (Watt)", 0x6A, 0x8A, 13, -1, 1.0f, UNIT_UNUSED_RED_BUZZY, 20, 0, 24, 24, 1, 3, 5, 12,
     {{MV_RUSH, 3, 5, 1, 0, NULL, .release = 7, .windup = 30, .element = EL_SHOCK, .ranks = kThreeFourFive,
       .pierce = 1, .wind = "SOUND_WATT_BUILDS", .go = "SOUND_WATT_DASH_SHOCK"},
      {-1}},
     0, 0, 0, 0, {0}, .immune = IM_SHOCK, .hazard = HZ_SHOCK, .fly = 30, .sounds = &kCopySfx, .copyTurns = 1},
    /* 11: Sushie: the Belly Flop, 3 / 4 / 5 */
    {"Lee (Sushie)", 0x6A, 0x8D, 14, -1, 1.0f, UNIT_UNUSED_RED_PARABUZZY, 20, 0, 34, 24, 1, 3, 5, 13,
     {{MV_JUMP, 3, 6, 1, 0, NULL, .post = 7, .ranks = kThreeFourFive, .go = "SOUND_SUSHIE_BELLY_DOWN"}, {-1}},
     0, 0, 0, 0, {0}, .sounds = &kCopySfx, .copyTurns = 1},
    /* 12: Lakilester, flying: the Spiny Flip, 3 / 4 / 5 */
    {"Lee (Lakilester)", 0x6A, 0x8E, 15, -1, 1.0f, UNIT_UNUSED_RED_SPIKY_PARABUZZY, 20, 0, 36, 38, 1, 3, 1, 10,
     {{MV_SHOT, 3, 15, 1, 0, NULL, .release = 18, .windup = 20, .ranks = kThreeFourFive,
       .go = "SOUND_LAKI_SPINY_OFF_1"},
      {-1}},
     0, 0, 0, 0, {0}, .fly = 30, .sounds = &kCopySfx, .copyTurns = 1},
    /* 13: Bow, flying: the Smack, 1 a slap, 4 / 5 / 6 slaps by rank */
    {"Lee (Bow)", 0x6A, 0x91, 12, -1, 1.0f, UNIT_UNUSED_ZESS_T, 20, 0, 28, 30, 1, 3, 5, 21,
     {{MV_RUSH, 1, 5, 1, 0, NULL, .release = 6, .windup = 10, .ranks = kSlap, .rankHits = 4, .go = "SOUND_BOW_SLAP"},
      {-1}},
     0, 0, 0, 0, {0}, .fly = 30, .sounds = &kCopySfx, .copyTurns = 1},
};

const Pm64BossSet kPm64Boss_dojo = {"dojo", kUnits, (int)(sizeof(kUnits) / sizeof(kUnits[0])), 5};
