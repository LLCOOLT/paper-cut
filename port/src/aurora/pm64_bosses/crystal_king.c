/* Paper Mario 64: the Crystal King, his Crystal Bits and his clones (pm64_boss.h), at the sprites' own size. The
 * King floats in the middle with three Bits, a cube, a ball and a prism, around him.
 *
 * What he does in Paper Mario: he heals 20 HP, at most twice in the fight: always below 25% of his HP, 30 times
 * in 100 below 40%, 10 in 100 below 55%; his turns' order waits meanwhile. Above half his HP he spits his Bits
 * and calls new ones by turns; with none left to spit it is the Ice Bolt, or the Icy Breath if Mario is frozen.
 * At half or less: the Ice Bolt once, then two clones of himself, then the breath of all three every turn while a
 * clone is left; once Mario hits the real one the clones are gone and he makes them again.
 *
 * Here: phase 1 is above half: Spit Bits while he has any (.cond = C_MATES; .hits = BOSS_HITS_MATES: one hit a
 * Bit, each used up), then Summon Bits (the missing ones come back to their places, .with1 and their .at);
 * without Bits the Ice Bolt (or the Icy Breath: .cond = C_NOT_FROZEN, .else1). A follow-up of phase 1 is dropped
 * for a move of phase 2 once he has crossed half. Phase 2: the Ice Bolt once (.uses), Make Clones (unit 5 twice;
 * a hit on the real one ends them), the Clone Breath while one stands (.cond = C_CLONES), else Make Clones again.
 * The Recover first every turn by his share of HP (.pre, .chance), twice at most (.uses). For spits and breaths
 * he draws breath (19), blows (28) and closes his mouth once it has hit (21, .post).
 *
 * Rows of sprite 126: 0 still, 9 floats, 10 the cube, 11 the ball, 12 the prism, 14 moves, 19 draws breath, 21
 * after a breath, 25 hurt, 28 blows, 29 arms up, 30 arms forward, 31 reaches up. */
#include "pm64_boss.h"

/* the Recover's odds by his share of HP: below 25% always, below 40% 30 in 100, below 55% 10 */
static const signed char kRecover[] = {25, 100, 40, 30, 55, 10, 0};
/* his Paper Mario sounds: calling the Bits, making the clones and their gliding apart, healing; the Bits' as one
 * drops */
static const Pm64BossSounds kKingSfx = {.summon = "SOUND_ICE_KING_CALLS_BITS",
                                        .clones = {"SOUND_ICE_KING_CALLS_DOUBLES", "SOUND_ICE_KING_RISES"},
                                        .heal = "SOUND_FOE_HP_BACK"};
static const Pm64BossSounds kBitSfx = {.death = "SOUND_SHORT_DROP"};
/* (his breaths: one sound as the sparkles gather, the wind as he blows) */
#define CK_BREATH .wind = "SOUND_FOE_HP_BACK", .go = "SOUND_STORM_WIND_LOOP"
#define CK_BOLT .wind = "SOUND_FOE_HP_BACK", .go = "SOUND_ICE_KING_BOLT"

static const Pm64Boss kUnits[] = {
    /* 1: the Crystal King: 70 HP, defence 2 (fire 0, ice immune), 56 x 56.
     * 1 Spit Bits: his mouth open for 20 frames, the Bits are sucked in on a curve for 30, he holds them for 30,
     * then spits one after another at Mario, 4 damage each, ice, no contact. Then (next1) Summon Bits.
     * 2 Summon Bits: arms forward for 20 frames, up, then the prism, the ball and the cube rise from him to their
     * places, 10 and 24 frames apart. Then (next1) Spit Bits.
     * 3 Ice Bolt: he draws breath for 40 frames as sparkles gather, a white and blue bolt, 6 damage, ice, may
     * freeze for 2 turns. At half HP or less; then (next1) Make Clones.
     * 4 Make Clones: two copies with his HP; the three glide to new places in 60 frames. Then (next1) Clone
     * Breath.
     * 5 Clone Breath: all three draw breath for 40 frames and blow for 60, 8 damage, ice (one hit, from the
     * King). Then (next1) Make Clones (in Paper Mario the breath again while a clone is left). */
    {"Crystal King", 0x57, 0x5D, 126, -1, 1.0f, UNIT_UNUSED_MECHA_KAME, 70, 2, 40, 60, 9, 14, 19, 25,
     {/* 1 Spit Bits */
      {MV_SHOT, 4, 19, 1, 1, NULL, 2, .release = 28, .windup = 50, .post = 21, .element = EL_ICE,
       .hits = BOSS_HITS_MATES, .cond = C_MATES, .else1 = 3,
       /* (one sound as he sucks the Bits in, one for each Bit spat) */
       .wind = "SOUND_ICE_KING_DRAWS_BREATH", .go = "SOUND_ICE_KING_BIT_OFF", .fx = FX_SPIT_BITS},
      /* 2 Summon Bits (phase 1: weight 0, a follow-up only) */
      {MV_SUMMON, 0, 31, 0, 1, NULL, 1},
      /* 3 Ice Bolt, with no Bits to spit; then Summon Bits */
      {MV_SHOT, 6, 19, 0, 3, NULL, 2, .release = 28, .windup = 40, .post = 21, .element = EL_ICE,
       .status = ST_FREEZE, .statusTurns = 2, .cond = C_NOT_FROZEN, .else1 = 7, CK_BOLT, .fx = FX_ICE_BOLT},
      /* 4 Ice Bolt, phase 2's first, once; then Make Clones */
      {MV_SHOT, 6, 19, 1, 2, NULL, 5, .release = 28, .windup = 40, .post = 21, .element = EL_ICE,
       .status = ST_FREEZE, .statusTurns = 2, .uses = 1, .cond = C_NOT_FROZEN, .else1 = 7, CK_BOLT, .fx = FX_ICE_BOLT},
      /* 5 Make Clones (with none standing); then the Clone Breath */
      {MV_CLONES, 0, 9, 1, 2, NULL, 6, .unit1 = 5, .count = 2, .cond = C_NO_CLONES},
      /* 6 Clone Breath, while a clone stands, again; else Make Clones */
      {MV_SHOT, 8, 19, 1, 2, NULL, 6, .release = 28, .windup = 40, .post = 21, .element = EL_ICE,
       .cond = C_CLONES, .else1 = 5, CK_BREATH, .fx = FX_ICY_BREATH},
      /* 7 Icy Breath (Mario frozen, in the Ice Bolt's place): 8 damage, ice; then Summon Bits (phase 1) */
      {MV_SHOT, 8, 19, 0, 3, NULL, 2, .release = 28, .windup = 40, .post = 21, .element = EL_ICE, CK_BREATH, .fx = FX_ICY_BREATH},
      /* 8 Recover: 20 HP of PM64's 70 (50 of the post-game 175), his arms up */
      {MV_HEAL, 50, 29, 0, 0, NULL, .pre = 1, .chance = kRecover, .uses = 2}},
     0, 0, 0, 0, {2, 3, 4}, .immune = IM_ICE, .sounds = &kKingSfx, .song = 0x0F},
    /* 2-4: the Crystal Bits: 1 HP, defence 0 (ice immune), they float and never attack, 18 x 15. One that falls
     * drops to the ground in 15 frames, bounces three times (30, 20 and 10 apart) and fades in 20 frames. When
     * the King falls, or is hit asleep, dizzy, stopped or shrunk on a turn with Bits, they fall with him. Their
     * places from the King's: cube -60,35,-10; ball 42,52,-10; prism -28,85,-15 (.at), floating (.fly); called
     * back, each appears in its place in a puff (.enter). */
    {"Crystal Bit", 0x58, 0x5F, 126, -1, 1.0f, UNIT_UNUSED_ZESS_T, 1, 0, 16, 16, 10, 10, 10, 10, {{-1}},
     .at = {-60, 35, -10}, .enter = ENTER_PLACE, .immune = IM_ICE, .fly = 35, .sounds = &kBitSfx},
    {"Crystal Bit", 0x58, 0x5F, 126, -1, 1.0f, UNIT_UNUSED_MASTER, 1, 0, 16, 16, 11, 11, 11, 11, {{-1}},
     .at = {42, 52, -10}, .enter = ENTER_PLACE, .immune = IM_ICE, .fly = 52, .sounds = &kBitSfx},
    {"Crystal Bit", 0x58, 0x5F, 126, -1, 1.0f, UNIT_UNUSED_REPORTER, 1, 0, 16, 16, 12, 12, 12, 12, {{-1}},
     .at = {-28, 85, -15}, .enter = ENTER_PLACE, .immune = IM_ICE, .fly = 85, .sounds = &kBitSfx},
    /* 5: a clone: his HP and defence, his ailments and boosts, no turns, no shadow, not real; while clones are up
     * the three pulse between half and full sight (20 frames). Its own Tattle (0x5E). */
    {"Crystal King", 0x57, 0x5E, 126, -1, 1.0f, UNIT_UNUSED_HOTDOG_MASTER, 70, 2, 40, 60, 9, 14, 19, 25, {{-1}},
     .immune = IM_ICE, .illusory = 1},
};

const Pm64BossSet kPm64Boss_crystal_king = {"crystal_king", kUnits, (int)(sizeof(kUnits) / sizeof(kUnits[0])), 1};
