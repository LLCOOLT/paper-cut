/* Paper Mario 64: Huff N. Puff (pm64_boss.h). */
#include "pm64_boss.h"

/* his twelve turns, over and over (the numbers are the moves' below): the inhale (7) with Tuff Puffs out, else
 * (.else1) the Body Slam (1); Breath; again; Charge; Ground Lightning; again; Breath; Charge; Direct Lightning;
 * again; Charge; Ground Lightning */
static const signed char kTurns[] = {7, 2, 7, 3, 4, 7, 2, 6, 5, 7, 3, 4, 0};
/* every row is three in a row: the body, then its face and arms over it */
static const signed char kParts[] = {1,  2,  3,  4,  5,  6,  7,  8,  9,  11, 12, 13, 14, 15, 16, 17, 18, 19, 20,
                                     21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 37, 38, 39,
                                     40, 44, 45, 46, 47, 48, 49, -1};
/* the Group Slam: every turn from 5 HP of 60 */
static const signed char kLastStand[] = {9, 100, 0};
/* their Paper Mario sounds: his floating over, his jump and his landings, his drawing breath and healing, the
 * thunder as he charges; the Tuff Puffs' as each flies in */
static const Pm64BossSounds kHuffSfx = {.step = {"SOUND_STORM_CLOUD_MOVES", NULL}, .stepDist = 80,
                                        .jump = "SOUND_GIANT_JUMPS", .land = "SOUND_GIANT_LANDS",
                                        .power = "SOUND_STORM_THUNDER_BUILDS", .heal = "SOUND_FOE_HP_BACK",
                                        .inhale = "SOUND_STORM_CLOUD_DRAWS_BREATH"};
static const Pm64BossSounds kTuffSfx = {.jump = "SOUND_CLOUDLET_MOVES"};

static const Pm64Boss kUnits[] = {
    /* Huff N. Puff: 60 HP, defence 0, proof against shock, floating, 125 x 95. In Paper Mario his turns are the
     * fixed round of twelve above (here kTurns, .order):
     * - With Tuff Puffs out he inhales them all in 40 frames, brags, and heals 1 HP for a small one and 2 for a
     *   large one, growing back as well; with none out (or half the time when it would heal 2 or less) the Body
     *   Slam: he flies over Mario in 40 frames, waits 10, drops on him in 20, 5 damage, bounces back and flies
     *   home. A miss sends him off in four ever smaller bounces.
     * - The Hurricane Breath: he draws breath for 90 frames and swells by a quarter, holds it for 60, and blows
     *   for 200 while Mario spins and the player mashes: 7 damage down to 2, no contact. Here 5, the middle, as a
     *   shot from where he floats.
     * - The Charge: sparks run over him, he shakes for 60 frames, and from then on he is electric to the touch.
     * - The Ground Lightning: the sky darkens for 60 frames, 20 more, ten bolts strike the ground, a hard shake;
     *   12 damage through defence, no contact.
     * - The Direct Lightning: he flies over Mario, the sky darkens for 40 frames, 30 more, a bolt straight down:
     *   10 damage through defence, shock, no contact.
     * - The Group Slam, from his first turn at 5 HP or less while not charged: a line the first time, he swells
     *   and trembles, then he and every Tuff Puff slam down on Mario: 5 damage and 1 for each Tuff Puff.
     * - Each hit breaks Tuff Puffs off him, one for each point of damage (up to 4, up to 8 on a good hit, half of
     *   those large), and he shrinks by 1% for each, down to half.
     * - While Tuff Puffs are out they come first: they surround Mario and squeeze him, 1 damage each a beat,
     *   until he shakes them off.
     * Here: he floats 80 up (.fly), shock can't hurt him (.immune), he is drawn in three parts (.layers), smaller
     * as his HP goes down to half (.shrink 50) and wobbling as he waits (.wobble); each hit breaks a Tuff Puff
     * off him (.shed1, up to 6 out); charged he has palette 1 (.chargedPal) and is electric to the touch (.hazard
     * = HZ_SHOCK); both lightnings darken the stage first (.darken); the Hurricane Breath swells him by a quarter
     * (.swell) through the 90 frames and the hold's 60 (.windup 150).
     * Rows of sprite 123, each three parts one after another (body, face, arms): 1 floats, 4 sad, 7 hurt, 11
     * jumps, 14 lets the lightning loose, 17 charged, 20 braces, 23 brags, 26 draws breath, 29 holds it, 32
     * blows, 35 panics, 38 frowns, 44 talks. */
    {"Huff N. Puff", 0x45, 0x4A, 123, -1, 1.0f, UNIT_UNUSED_MECHA_KURI, 60, 0, 80, 72, 1, 1, 11, 7,
     {/* 1: Body Slam: 5 damage */
      {MV_SLAM, 5, 11, 1, 0, "SOUND_GIANT_LANDS|SFX_ENM_WAN_LANDING1"},
      /* 2: Hurricane Breath: 5 damage (2 to 7 in Paper Mario, by the mashing) */
      /* (SOUND_STORM_CLOUD_DRAWS_BREATH, then SOUND_STORM_WIND_LOOP as he blows) */
      {MV_SHOT, 5, 26, 0, 0, "SFX_BTL_CLAUD_BREATH1", .release = 32, .windup = 150, .swell = 25,
       .wind = "SOUND_STORM_CLOUD_DRAWS_BREATH", .go = "SOUND_STORM_WIND_LOOP", .fx = FX_HURRICANE},
      /* 3: Charge: electric to the touch */
      {MV_WARN, 0, 17, 0, 0, NULL, .hazard = HZ_SHOCK},
      /* 4: Ground Lightning: the sky darkens for 60 frames, 20 more, 12 damage */
      {MV_ALL, 12, 17, 0, 0, "SOUND_STORM_THUNDER_HITS|SFX_ITEM_ICE_THUNDER_FALL1", .release = 14,
       .windup = 20, .darken = 60, .fx = FX_GROUND_BOLTS},
      /* 5: Direct Lightning: the sky darkens for 40 frames, 30 more, a bolt onto Mario, 10 damage */
      {MV_SHOT, 10, 17, 0, 0, "SFX_BTL_THUNDERS_ATTACK1", .release = 14, .windup = 30, .element = EL_SHOCK,
       .darken = 40, .go = "SOUND_STORM_THUNDER_OFF", .fx = FX_SKY_BOLT},
      /* 6: Charge: as 3 */
      {MV_WARN, 0, 17, 0, 0, NULL, .hazard = HZ_SHOCK},
      /* 7: he breathes in: the Tuff Puffs drawn in, 2 HP each here (1 of PM64's 60, x 2.5),
         he brags after; none out: the Body Slam */
      {MV_SWALLOW, 2, 26, 0, 0, NULL, .cond = C_MATES, .else1 = 1, .post = 23},
      /* 8: the Group Slam (from 5 HP: .pre, kLastStand): a line the first time, 5 damage and 1 for each Tuff Puff
       * (.perMate) */
      {MV_SLAM, 5, 11, 0, 0, "SOUND_GIANT_LANDS|SFX_ENM_WAN_LANDING1", .pre = 1, .chance = kLastStand,
       .perMate = 1,
       .msg = PM64_MSG(0x11, 0xD5)}},
     0, 0, 0, 0, {0}, 17, 0, 0, 0, 0, 3, PM64_MSG(0x11, 0xD1), 0, .immune = IM_SHOCK, .fly = 80, .shrink = 50,
     .wobble = 4, .shed1 = 2, .shedMax = 6, .chargedPal = 2, .order = kTurns, .layers = kParts, .sounds = &kHuffSfx,
     .song = 0x0E},
    /* 2: a Tuff Puff: 1 HP, defence 0, proof against shock, floating, 24 x 32; it breaks off Huff N. Puff as he
     * is hit, squeezes Mario with the others, and is inhaled to heal him. Rows of sprite 75: 2 floats, 6 flies
     * fast, 12 hurt (the large ones 3, 7, 13). Here they have a turn: the first one to act takes every Tuff Puff
     * at Mario, a squeeze of 1 each (.hits = BOSS_HITS_MATES, .gang), with a line the first time; the rest sit
     * that round out. They fly (.fly 40) and shrug off shock. */
    {"Tuff Puff", 0x46, 0x4B, 75, -1, 1.0f, UNIT_UNUSED_MINI_BZZAP, 1, 0, 20, 24, 2, 6, 2, 12,
     /* (as they squeeze) */
     {{MV_RUSH, 1, 6, 1, 0, "SOUND_GIANT_PRESSED|", .hits = BOSS_HITS_MATES, .gang = 1,
       .msg = PM64_MSG(0x11, 0xCF)}, {-1}},
     0, 0, 0, 0, {0}, 0, 0, 0, 0, 0, 0, 0, 0, .immune = IM_SHOCK, .fly = 40, .sounds = &kTuffSfx},
};

const Pm64BossSet kPm64Boss_huff_n_puff = {"huff_n_puff", kUnits, (int)(sizeof(kUnits) / sizeof(kUnits[0])), 1};
