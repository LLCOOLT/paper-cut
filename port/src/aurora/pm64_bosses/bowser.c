/* Paper Mario 64: Kammy Koopa and Bowser (pm64_boss.h). PM64's last battle is Bowser
 * in two parts with Kammy Koopa's fight against Peach and Twink in
 * between; here they are two fights, Kammy's first, then Bowser alone (PM64 never puts Kammy in
 * Bowser's battle). */
#include "pm64_boss.h"

/* Bowser's Recover: 75 times in 100, and only while Mario's share of HP beats his by 25 (.lead) */
static const signed char kRecover[] = {101, 75, 0};
/* their Paper Mario sounds, each for the moment it is heard at in the game: the witch's fall; his heavy steps and
 * jumps, the four parts of the Star Rod's show one after another, his healing, his end */
static const Pm64BossSounds kKammySfx = {.death = "SOUND_FOE_CRUMPLES"};
static const Pm64BossSounds kBowserSfx = {.step = {"SOUND_GIANT_WALK_1", "SOUND_GIANT_WALK_2"},
                                          .jump = "SOUND_GIANT_JUMPS", .heal = "SOUND_BOWSER_HEALS",
                                          .cast = {"SOUND_ROD_LIGHT_COMES_IN", "SOUND_ROD_RAISED"},
                                          .barrier = {"SOUND_ROD_SHIELDS_HIM",
                                                      "SOUND_ROD_WAVE_OUT"},
                                          .death = "SOUND_BOWSER_GOES_DOWN"};

static const Pm64Boss kUnits[] = {
    /* Kammy Koopa: 10 HP, defence 0, flying. One move, every turn, the Block Drop: she speaks a spell while pink
     * light gathers (20 frames), a block grows on her rod for 60 frames and rises off the screen, she swings the
     * rod (10 frames) and the block falls onto the target in 20: 4 damage, magic, no contact, a hard shake. She
     * says her first line before the first of them. Here she flies 40 up (.fly). Rows of sprite 96: 5 floats, 7
     * speaks with the rod, 8 swings it, 13 hurt. */
    {"Kammy Koopa", 0x62, -1, 96, -1, 1.0f, UNIT_UNUSED_OKORL, 10, 0, 28, 36, 5, 5, 5, 13,
     {{MV_SHOT, 4, 7, 1, 0, NULL, .release = 8, .windup = 80, .wind = "SOUND_KAMMY_CONJURES",
       .go = "SOUND_KAMMY_SETS_DOWN", .fx = FX_BLOCK}, {-1}},
     0, 0, 0, 0, {0}, 0, 0, 0, 0, 0, 1, PM64_MSG(0x13, 0x93), 0, .fly = 40, .sounds = &kKammySfx,
     .song = 0x03 /* PM64's theme for special battles */},
    /* Bowser with the Star Rod, one and a half times his sprite's size: 99 HP, defence 2. Above half his HP he
     * fights as in the first of his two last battles, from half on as in the second. The Star Rod comes on his
     * second turn always, later 75 times in 100 once 4 turns have passed since it was broken: a light gathers in
     * the rod for 65 frames, rays shine for 30, and from then on nothing hurts him and his attacks do double,
     * until a Star Beam or Peach Beam. Otherwise the Body Slam (a quarter of the time) and the Claw Swipe (a
     * third of the rest), each with two turns between, else the Fire Breath; from turn 3 on now and then the
     * Draining Shockwave (two in three) or the Lightning Blast. The weights below are those odds folded together,
     * the spaces between are .cooldown. Rows of sprite 128: 2 stands, 3 walks, 13 hurt, 15 raises the rod, 17
     * crouches, 18 jumps, 19 lands, 21 swipes, 24 breathes fire. */
    {"Bowser", 0x61, 0x6E, 128, -1, 1.5f, UNIT_UNUSED_YOWARL, 99, 2, 80, 88, 2, 3, 17, 13,
     {/* the Star Rod: he raises it (15), then laughs (8, .post). The barrier: nothing gets through his defence of
         99, his attacks do double, his colours are the sprite's palette 1 (.barrierPal), here until a Star Power
         special hits him. Looked at first (.pre): on his second turn always, then by the turns since it broke: 1
         or 2 never, 3 15 in 100, 4 and more 75 in 100 (the engine's MV_BARRIER) */
      {MV_BARRIER, 0, 15, 0, 0, NULL, .pre = 1, .post = 8},
      /* the Fire Breath: he draws breath for 35 frames, holds it 10, breathes on Mario for 70 and rests 15; 10
       * damage, fire */
      {MV_SHOT, 10, 24, 40, 0, "SFX_BTL_DAMAGE_FIRE1", .windup = 45, .element = EL_FIRE,
       .go = "SOUND_BOWSER_FIRE_LOOP", .fx = FX_FIRE_BREATH},
      /* the Claw Swipe: he walks up, rears and mocks for 25 frames, swipes; 8 damage and poison for 3 turns */
      {MV_RUSH, 8, 21, 20, 0, NULL, .windup = 25, .status = ST_POISON, .statusTurns = 3, .cooldown = 1,
       .go = "SOUND_GIANT_CLAWS"},
      /* the Body Slam: he walks to 60 short of Mario, waits 15 frames, crouches, and lands on him 15 frames
       * later; 8 damage. In Paper Mario it can knock one of Mario's commands away */
      {MV_SLAM, 8, 18, 20, 0, "SOUND_GIANT_LANDS|SFX_BOSS_KOOPA_HIP_ATTACK1", .cooldown = 1},
      /* the Draining Shockwave: the rod up for 10 frames, rays of light for 25, a wave over everyone: 6 damage to
       * Mario, 3 to his partner, magic, and all of Mario's boosts are gone; no more than that under the Star Rod
       * (.flat) */
      {MV_ALL, 6, 15, 10, 0, "SOUND_ROD_TAKES_POWER|SFX_ENM_KAMEKU_MAGIC1", .windup = 35, .partner = 3,
       .cooldown = 2, .flat = 1, .wind = "SOUND_ROD_RAISED", .fx = FX_ROD_WAVE},
      /* the Lightning Blast: the rod up, light gathers for 50 frames, rays for 30, a bolt onto Mario: 10 damage,
       * shock, no contact */
      {MV_SHOT, 10, 15, 5, 0, NULL, .windup = 80, .element = EL_SHOCK, .cooldown = 2,
       .wind = "SOUND_BOWSER_THUNDER_BUILDS", .go = "SOUND_BOWSER_THUNDER", .fx = FX_ROD_BOLT},
      /* the Recover: the rod up, light gathers for 30 frames, he heals 31% of his full HP (30; 75 here, x 2.5), 3
       * times a fight, when Mario's share of HP beats his by 25, 75% of the time, ahead of his other moves (.pre,
       * .chance, .lead). It was below half his HP whatever Mario's: a Mario losing the fight still met all three
       * (87 HP back of 95 at level 25), and no level-25 party without god mode could win */
      {MV_HEAL, 75, 15, 0, 0, NULL, .pre = 1, .chance = kRecover, .uses = 3, .lead = 25}},
     0, 0, 0, 0, {0}, 0, 18, 18, 19, 0, 1, PM64_MSG(0x13, 0x84), 0,
     /* under the Star Rod: palette 1; an attack that bounces off: he mocks for 30 frames (7), the first time with
      * his taunt, and the engine's hint says that a Star Power special breaks it; broken, the first time his line
      * about the lost power */
     .barrierPal = 2, .mockRow = 7, .bounceMsg = PM64_MSG(0x13, 0x85), .breakMsg = PM64_MSG(0x13, 0xA7),
     .sounds = &kBowserSfx, .song = 0x05},
};

const Pm64BossSet kPm64Boss_bowser = {"bowser", kUnits, (int)(sizeof(kUnits) / sizeof(kUnits[0])), 2};
