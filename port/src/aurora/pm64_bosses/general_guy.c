/* Paper Mario 64: General Guy and his troops (pm64_boss.h).
 *
 * The General stays shut in his Toy Tank while his troops come in waves: the Shy Squad, two Stilt Guys, two Shy
 * Stacks; once they are beaten the tank itself fights, with the Light Bulb above it. Here each wave hands over to
 * the next (spawn1) as it falls (.phaseAt = -1): the Shy Squad runs off (or once it's been hit on two turns,
 * .leaveHits), the Stilt Guys and the Shy Stacks come in pairs (a twin: .with1 itself, .revive = 2) and the next
 * wave waits for the second of a pair (.exit = EXIT_BEATEN); the last is the General in his tank, whose fall ends
 * the fight. The Light Bulb is a target of its own: it comes in with the General (his with1), and his Lightning
 * plays only while it stands. Not here: the tank itself (a model). */
#include "pm64_boss.h"

/* their Paper Mario sounds: all cry out alike when hurt; the Stilt Guys and the Stacks have steps of their own */
/* (the tank falls apart, then blows up) */
static const Pm64BossSounds kGeneralSfx = {.hurt = "SOUND_FOE_OUCH", .death = "SOUND_TANK_BANG"};
/* (the squad's many feet as it runs, its cries as it panics) */
static const Pm64BossSounds kSquadSfx = {.step = {"SOUND_TROOP_MARCH", NULL}, .stepDist = 90,
                                         .hurt = "SOUND_FOE_OUCH", .death = "SOUND_FOE_BEATEN",
                                         .exit = "SOUND_TROOP_CRIES"};
/* (up with a small hop, down on his stilts; the stilts as he falls) */
static const Pm64BossSounds kStiltSfx = {.step = {"SOUND_STILTS_WALK", "SOUND_STILTS_WALK"},
                                         .jump = "SOUND_FOE_SMALL_JUMP", .land = "SOUND_STILTS_WALK",
                                         .hurt = "SOUND_FOE_OUCH", .death = "SOUND_STILTS_TOPPLE"};
static const Pm64BossSounds kStackSfx = {.step = {"SOUND_FOE_WALK_1", "SOUND_FOE_WALK_2"}, .stepDist = 10,
                                         .hurt = "SOUND_FOE_OUCH", .death = "SOUND_FOE_BEATEN"};
static const Pm64BossSounds kBulbSfx = {.hurt = "SOUND_FOE_OUCH", .death = "SOUND_TANK_LAMP_BREAKS"};

static const Pm64Boss kUnits[] = {
    /* 1: General Guy in his Toy Tank: the tank's 30 HP and defence 2 are what's hit; the General's own 10 HP
     * never matter. Each turn, while the Light Bulb is up and the partner isn't KO'd, 60 times in 100 the
     * Lightning: the hatch opens, he points for 20 frames, the room darkens, sparks run over the bulb for 40
     * frames, a bolt at Mario, 5 damage, then one at the partner, 2. Else the Bomb Toss: the hatch opens, he
     * holds the bomb up for 35 frames, lights and tosses it, it flies 15 frames, a blast, 4 damage. He speaks as
     * the tank's turn comes: his first turn's line.
     * Here: the Bomb Toss holds row 11 for its 35 frames and shows row 10 as it flies (.release), a blast
     * (EL_BLAST); the Lightning points (3) for 20 frames, shock, the stage darkened first (.darken 20), the
     * partner hit for 2 (.partner), only while the Light Bulb (unit 5) stands and the partner isn't KO'd (.cond
     * C_UNIT_PARTNER), else the Bomb Toss (.else1). The Bulb comes in beside him (.with1, .revive 2). Rows of
     * sprite 117: 2 stands, 3 points, 5 hurt, 10 lights a bomb, 11 holds something up, 12 talks. */
    {"General Guy", 0x2F, 0x31, 117, -1, 1.0f, UNIT_UNUSED_BELDAM3, 30, 2, 30, 30, 2, 2, 2, 5,
     /* (the hatch, the throw, the blast; for the Lightning the hatch, the sparks on the bulb, a sound with each
      * bolt) */
     {{MV_SHOT, 4, 11, 40, 0, "SOUND_FOE_BOMB_BANG|SFX_ENM_BOMB_ATTACK2", .release = 10, .windup = 35,
       .element = EL_BLAST, .wind = "SOUND_TANK_LID", .go = "SOUND_FOE_THROWS", .fx = FX_BOMB},
      {MV_ALL, 5, 3, 60, 0, "SOUND_TANK_LAMP_SHOT|SFX_BTL_THUNDERS_ATTACK1", .windup = 20, .element = EL_SHOCK,
       .partner = 2, .darken = 20, .cond = C_UNIT_PARTNER, .unit1 = 5, .else1 = 1, .wind = "SOUND_SPARKS_ON_FOE", .fx = FX_BULB_BOLT},
      {-1}},
     2, 0, 0, 0, {5}, 0, 0, 0, 0, 0, 0, 0, 0, /* (his fight starts with the Shy Squad, unit 2) */
     .startMsg = PM64_MSG(0x0F, 0x71), .talkRow = 12, .revive = 2, .sounds = &kGeneralSfx,
     .song = 0x0C},
    /* 2: the Shy Squad: 15 HP (one Shy Guy each), defence 0. It runs up to Mario and piles on, 1 damage from each
     * Shy Guy still standing, 10 frames apart, then dashes home. It cheers as it arrives; once it has been
     * attacked on two turns it panics and runs, and the Stilt Guys take its place. Here: a hit for each Shy Guy
     * left (15 at full HP, fewer as it loses them: .hits 15, BY_HP_HITS); its cheer is its first turn's line; it
     * runs off once hit on two turns (.leaveHits) or beaten. Rows of sprite 109: 1 stands, 3 runs, 4 dashes, 10
     * jumps, 13 hurt. */
    {"Shy Squad", 0x30, 0x32, 109, -1, 1.0f, UNIT_UNUSED_MINI_BZZAP, 15, 0, 60, 30, 1, 3, 10, 13,
     {{MV_RUSH, 1, 4, 1, 0, NULL, .hits = 15, .byHp = BY_HP_HITS}, {-1}},
     0, 3, 0, 0, {0}, 0, 0, 0, 0, 0, 0, 0, PM64_MSG(0x0F, 0x66), .phaseAt = -1, .exit = EXIT_FLEE,
     .leaveHits = 2, .startMsg = PM64_MSG(0x0F, 0x65), .sounds = &kSquadSfx},
    /* 3: the Stilt Guys, two of them: 7 HP each, defence 0; a pair (.with1 itself, .revive = 2). Each turn: up to
     * 50 short of Mario, a crouch of 8 frames, a leap onto him in 15, 4 damage, and back. Their answer to the
     * General's order comes before the pair's first leap (once between them). Both beaten, the Shy Stacks come
     * on. Rows of sprite 111: 1 stands, 3 runs, 4 crouches or falls, 5 jumps, 6 hurt. */
    {"Stilt Guy", 0x32, 0x34, 111, -1, 1.0f, UNIT_UNUSED_FIGHTER, 7, 0, 30, 75, 1, 3, 4, 6,
     {{MV_JUMP, 4, 5, 1, 0, NULL}, {-1}},
     0, 4, 0, 0, {3}, 0, 0, 0, 0, 0, 1, PM64_MSG(0x0F, 0x6D), 0, .phaseAt = -1, .exit = EXIT_BEATEN,
     .revive = 2, .sounds = &kStiltSfx},
    /* 4: the Shy Stacks, two of them: 10 HP each, defence 0; a pair. Each turn the stack draws its slingshots for
     * 20 frames and fires: a rock from each Shy Guy left in it, one hit of 4 damage with all four (3, 2, 1 as
     * they're knocked off: BY_HP_POWER). Their answer to the General comes before the pair's first volley. Both
     * beaten, the General himself (unit 1). Rows of sprite 113 by the stack's height, 4 high to 1 high one after
     * another (.hpRows 4, .hpStep 1): 4 stands, 8 hurt, 27 draws, 31 fires. */
    {"Shy Stack", 0x31, 0x33, 113, -1, 1.0f, UNIT_UNUSED_MASTER, 10, 0, 30, 75, 4, 4, 4, 8,
     /* (the slingshots drawn, then fired) */
     {{MV_SHOT, 4, 27, 1, 0, NULL, .release = 31, .windup = 20, .byHp = BY_HP_POWER, .wind = "SOUND_SLING_PULLED",
       .go = "SOUND_SLING_LET_GO"}, {-1}},
     0, 1, 0, 0, {4}, 0, 0, 0, 0, 0, 1, PM64_MSG(0x0F, 0x70), 0, .phaseAt = -1, .exit = EXIT_BEATEN,
     .revive = 2, .hpRows = 4, .hpStep = 1, .sounds = &kStackSfx},
    /* 5: the Light Bulb: 8 HP, defence 1, 30 x 30, in the air above the tank (31 behind it, 70 up, so a hammer
     * can't reach it), no Tattle and no turns. Broken, the General's Lightning is over. It comes in with the
     * General, in a puff (.enter). Paper Mario draws it as a piece of the room's model with a glow: here the
     * round bomb of sprite 118 (row 0), grey (palette 1), glowing as a lit bulb (.lamp). */
    {"Light Bulb", 0x7A, -1, 118, 1, 1.0f, UNIT_UNUSED_ANTI_GUY, 8, 1, 30, 30, 0, 0, 0, 0,
     {{MV_REST, 0, 0, 1}}, 0, 0, 0, 0, {0}, 0, 0, 0, 0, 0, 0, 0, 0, .at = {31, 70, 0}, .fly = 70,
     .enter = ENTER_PLACE, .lamp = 1, .sounds = &kBulbSfx},
};

const Pm64BossSet kPm64Boss_general_guy = {"general_guy", kUnits, (int)(sizeof(kUnits) / sizeof(kUnits[0])), 1};
