/* Paper Mario 64: the story's Paper Mario 64 enemies with no cousin (pm64_boss.h). */
#include "pm64_boss.h"

/* their Paper Mario sounds: steps, jumps, cries and a few moves' own */
#define FOE_STEPS .step = {"SOUND_FOE_WALK_1", "SOUND_FOE_WALK_2"}, .hurt = "SOUND_FOE_OUCH"
static const Pm64BossSounds kFuzzySfx = {.jump = "SOUND_FUZZY_UP", .hurt = "SOUND_FOE_OUCH"};
static const Pm64BossSounds kHyperGoombaSfx = {.step = {"SOUND_GOOMBA_WALK", "SOUND_GOOMBA_WALK"},
                                               .jump = "SOUND_FOE_BIG_JUMP", .hurt = "SOUND_FOE_OUCH",
                                               .power = "SOUND_FOE_STRONGER"};
static const Pm64BossSounds kHyperParagoombaSfx = {.step = {"SOUND_WINGED_FOE_FLAP", "SOUND_WINGED_FOE_FLAP"},
                                                   .jump = "SOUND_WINGED_FOE_SWOOP", .hurt = "SOUND_FOE_OUCH",
                                                   .power = "SOUND_FOE_STRONGER"};
static const Pm64BossSounds kShyGuySfx = {FOE_STEPS, .jump = "SOUND_FOE_SMALL_JUMP"};
static const Pm64BossSounds kGuySfx = {FOE_STEPS};
static const Pm64BossSounds kMediGuySfx = {.hurt = "SOUND_FOE_OUCH", .heal = "SOUND_FOE_HP_BACK"};
static const Pm64BossSounds kClubbaSfx = {.step = {"SOUND_CLUB_FOE_WALK", "SOUND_CLUB_FOE_WALK"},
                                          .hurt = "SOUND_FOE_OUCH"};
static const Pm64BossSounds kDuplighostSfx = {.step = {"SOUND_MIMIC_WALK", "SOUND_MIMIC_WALK"},
                                              .jump = "SOUND_MIMIC_LEAPS", .hurt = "SOUND_FOE_OUCH"};

static const Pm64Boss kUnits[] = {
    /* --- the story's Paper Mario 64 enemies that have no Thousand-Year Door cousin (port/include/port/pm64_foes.h):
       PM64's HP and attack, scaled by chapter as the cousins are; rows 1 idle, 2 walk, the rest from the sheets */
    /* (rows by what they show; moves, odds and damage are the game's) */
    /* 0: 6 HP; it drinks 1 HP through defence. (In Paper Mario it can also double itself: a fight's new units are
     * the formation's here) */
    /* 0 */ {"Forest Fuzzy", 0x20, 0x20, 42, 1, 1.0f, UNIT_UNUSED_WANAWANA, 6, 0, 24, 26, 1, 3, 5, 8,
              {{MV_JUMP, 1, 4, 1, 0, "SOUND_FOE_DRINKS_HP|", .fx = FX_LEECH}, {-1}}, 0, 0, 1, 3, .sounds = &kFuzzySfx},
    /* 1: 7 HP; half the time (three in four on its first turn) it charges, and its next turn's Headbonk does 8;
     * else a Headbonk for 1 */
    /* 1 */ {"Hyper Goomba", 0x21, 0x21, 37, 2, 1.0f, UNIT_UNUSED_MINARAI_KAMEC, 7, 0, 24, 24, 1, 2, 11, 5,
              {{MV_JUMP, 1, 4, 1, 0, NULL}, {MV_WARN, 0, 11, 1, 0, NULL, 3}, {MV_JUMP, 8, 4, 0, 3, NULL, 0}, {-1}}, 0, 0, 0, 3,
              .sounds = &kHyperGoombaSfx},
    /* 2: 7 HP; as the Hyper Goomba, from the air: a dive for 1 or, charged, for 8 */
    /* 2 */ {"Hyper Paragoomba", 0x22, 0x22, 39, 2, 1.0f, UNIT_UNUSED_UFO, 7, 0, 26, 30, 1, 3, 1, 6,
              {{MV_JUMP, 1, 5, 1, 0, NULL}, {MV_WARN, 0, 1, 1, 0, NULL, 3}, {MV_JUMP, 8, 5, 0, 3, NULL, 0}, {-1}}, 0, 0, 0, 3,
              .sounds = &kHyperParagoombaSfx},
    /* 3: 7 HP; a tackle for 2 or a leap for 3, as often */
    /* 3 */ {"Shy Guy", 0x27, 0x29, 58, 0, 1.0f, UNIT_UNUSED_SHY_GUY, 7, 0, 24, 30, 1, 2, 9, 12,
              {{MV_RUSH, 2, 5, 1, 0, NULL}, {MV_JUMP, 3, 10, 1, 0, NULL}, {-1}}, 0, 0, 0, 4, .sounds = &kShyGuySfx},
    /* 4: 7 HP; a tackle for 2, or a spin that makes Mario dizzy (no damage; here a weak spin at everyone until
     * the engine has a status move); the friends it calls aren't here */
    /* 4 */ {"Groove Guy", 0x28, 0x2A, 59, 0, 1.0f, UNIT_UNUSED_GROOVE_GUY, 7, 0, 24, 30, 1, 3, 5, 8,
              /* (the spin, then its slowing down) */
              {{MV_RUSH, 2, 4, 3, 0, NULL},
               {MV_ALL, 1, 10, 1, 0, "SOUND_DANCER_SLOWS|", .wind = "SOUND_DANCER_TURNS"}, {-1}},
              0, 0, 0, 4, .sounds = &kGuySfx},
    /* 5: 7 HP; its slingshot (2, no contact) or its mallet (2), whichever it holds */
    /* 5 */ {"Spy Guy", 0x29, 0x2B, 62, 0, 1.0f, UNIT_UNUSED_SPY_GUY, 7, 0, 24, 30, 2, 4, 23, 11,
              {{MV_SHOT, 2, 22, 2, 0, NULL, .wind = "SOUND_SLING_PULLED", .go = "SOUND_SLING_LET_GO"},
               {MV_RUSH, 2, 7, 1, 0, NULL, .go = "SOUND_FOE_MALLET", .fx = FX_MALLET}, {-1}}, 0, 0, 0, 4, .sounds = &kGuySfx},
    /* 6: 7 HP; a tackle on fire, 4 damage */
    /* 6 */ {"Pyro Guy", 0x2A, 0x2C, 61, 0, 1.0f, UNIT_UNUSED_PYRO_GUY, 7, 0, 24, 30, 1, 2, 1, 6,
              {{MV_RUSH, 4, 5, 1, 0, "SFX_BTL_DAMAGE_FIRE1"}, {-1}}, 0, 0, 0, 5, .sounds = &kShyGuySfx},
    /* 7: 7 HP; when someone is hurt it heals them 60 times in 100, else it swoops for 1. (Here it heals itself,
     * once below half) */
    /* 7 */ {"Medi Guy", 0x2C, 0x2E, 63, 0, 1.0f, UNIT_UNUSED_BZZAP, 7, 0, 24, 30, 1, 2, 1, 6,
              {{MV_RUSH, 1, 3, 2, 0, NULL, .wind = "SOUND_FOE_DRAWS_POWER", .go = "SOUND_FOE_THROWS"},
               {MV_HEAL, 5, 5, 3, 2, NULL}, {-1}}, 0, 0, 0, 4, .sounds = &kMediGuySfx},
    /* 8: 8 HP; a swing of its club, 3 damage, no contact */
    /* 8 */ {"Clubba", 0x24, 0x24, 56, 0, 1.0f, UNIT_UNUSED_PENNINGTON, 8, 0, 40, 44, 2, 3, 2, 12,
              {{MV_RUSH, 3, 18, 1, 0, "SFX_ENM_WAN_LANDING1", .go = "SOUND_CLUB_FOE_HIT"}, {-1}}, 0, 0, 0, 3,
              .sounds = &kClubbaSfx},
    /* 9: (chapters 7 and 8) 15 HP, defence 0, 36 x 36; 60 times in 100 it turns into Mario's partner (not here: a
     * fight's units are the formation's), else a flying tackle: it crouches for 20 frames and leaps onto the
     * target in 12, 4 damage. Rows of sprite 77: 2 stands, 4 runs, 7 crouches, 8 leaps, 10 hurt */
    /* 9 */ {"Duplighost", 0x4C, 0x52, 77, 0, 1.0f, UNIT_UNUSED_MECHA_KURI, 15, 0, 36, 36, 2, 4, 7, 10,
              {{MV_JUMP, 4, 8, 1, 0, NULL}, {-1}}, 0, 0, 0, 7, .sounds = &kDuplighostSfx},
    /* 10: (chapter 5) 7 HP, defence 0, 24 x 24; it runs up, stops for 5 frames, draws its spear back for 15 and
     * stabs: 3 damage, no contact. (It can also call others, who throw theirs: not here.) Rows of sprite 65: 4
     * stands, 6 runs, 26 draws back, 27 stabs, 8 hurt */
    /* 10 */ {"Spear Guy", 0x36, 0x38, 65, 0, 1.0f, UNIT_UNUSED_MECHA_KAME, 7, 0, 24, 30, 4, 6, 26, 8,
               {{MV_RUSH, 3, 27, 1, 0, NULL, .go = "SOUND_SPEAR_HIT"}, {-1}}, 0, 0, 0, 5, .sounds = &kGuySfx},
};

const Pm64BossSet kPm64Boss_story_foes = {"story_foes", kUnits, (int)(sizeof(kUnits) / sizeof(kUnits[0])), 0};
