/* Paper Mario 64: Jr. Troopa (pm64_boss.h).
 *
 * The refight is his last and fullest one (60 HP, defence 2, Tattle 0x1C 0x6B): one fight in three forms,
 * himself, below 65% of his HP winged and spiked, below 35% a mage. His earlier fights are each one of these
 * forms on its own, so the last one covers them all. His FIRST fight (5 HP, a Leap for 1) is unit 4, the story
 * meeting's and a refight's "first fight" (.early1).
 *
 * Here each form is a unit and the next takes its place in a puff where it stood (spawn1, .exit = EXIT_TRANSFORM,
 * .enter = ENTER_PLACE) as the hit that would fell it lands (.phaseAt = -1). The 60 HP split where he changes: 21
 * as himself, 18 winged, 21 as the mage. Sprites: 32 himself, 34 winged and spiked, 35 the mage. */
#include "pm64_boss.h"

/* his Paper Mario sounds: his steps, his leap, each form giving way, his dive, his healing, his end */
static const Pm64BossSounds kJrSfx = {.step = {"SOUND_JUNIOR_WALK", "SOUND_JUNIOR_WALK"},
                                      .jump = "SOUND_JUNIOR_LEAPS", .hurt = "SOUND_FOE_OUCH",
                                      .exit = "SOUND_JUNIOR_NEW_FORM"};
static const Pm64BossSounds kJrFlyingSfx = {.jump = "SOUND_WINGED_FOE_SWOOP", .hurt = "SOUND_FOE_OUCH",
                                            .exit = "SOUND_JUNIOR_NEW_FORM"};
static const Pm64BossSounds kJrMageSfx = {.step = {"SOUND_JUNIOR_WALK", "SOUND_JUNIOR_WALK"},
                                          .hurt = "SOUND_FOE_OUCH", .heal = "SOUND_FOE_HP_BACK",
                                          .death = "SOUND_FOE_BEATEN"};

/* his first fight's: the leap, his end */
static const Pm64BossSounds kJrFirstSfx = {.step = {"SOUND_JUNIOR_WALK", "SOUND_JUNIOR_WALK"},
                                           .jump = "SOUND_JUNIOR_LEAPS", .hurt = "SOUND_FOE_OUCH",
                                           .death = "SOUND_FOE_BEATEN"};
/* his powered-up Leap: at 1 HP of 5 (below 21%), always */
static const signed char kJrPoweredUp[] = {21, 100, 0};

static const Pm64Boss kUnits[] = {
    /* 1: Jr. Troopa himself. Rows of sprite 32: 3 stands, 9 runs, 14 crouches, 15 rises, 16 falls, 17 hurt. His
     * one move as himself, the Leap: he runs to 50 in front of Mario, crouches for 2 frames and lands on him 15
     * frames later, 8 damage; three hops back (10, 8, 6 frames), 8 frames, and home. His opening line is his
     * first turn's (.startMsg, .talkRow 26); the one as he gives way his fleeMsg, spoken by every exit, then the
     * puff. The Leap shows 14, 15 on the way up, 16 on the way down (.release). */
    {"Jr. Troopa", 0x13, 0x6B, 32, -1, 1.0f, UNIT_UNUSED_CRUMP2, 21, 2, 24, 32, 3, 9, 14, 17,
     {{MV_JUMP, 8, 15, 1, 0, NULL, .release = 16}, {-1}},
     0, 2, 0, 0, {0}, 0, 0, 0, 0, 0, 0, 0, PM64_MSG(0x13, 0x5E), .phaseAt = -1, .exit = EXIT_TRANSFORM,
     .startMsg = PM64_MSG(0x13, 0x5D), .talkRow = 26, .sounds = &kJrSfx,
     .song = 0x04, .early1 = 4 /* his first fight (below) */},
    /* 2: winged and spiked. Rows of sprite 34: 3 stands, 5 in his egg, 7 flies fast, 8 dives, 9 hurt, 17 into the
     * egg, 18 out of it. As often one as the other: the Swoop (he flies to 50 in front of Mario, 10 frames, a hop
     * up, a dive into him, 8 damage, on past him and home) and the Spike Dive (20 frames, into his egg, 10 more,
     * an arc down onto Mario spines first in 20 frames, 9 damage, out of the egg and home). A line as he gives
     * way. Here: he hovers 60 up (.fly), spiked on top (.hazard = HZ_SPIKE: a jump on him hurts); the Swoop is a
     * rush, 7 for the wait and 8 for the charge; the Spike Dive a jump, 17 the crouch, 5 through the arc, 18 once
     * it lands (.post). */
    {"Jr. Troopa", 0x13, 0x6B, 34, -1, 1.0f, UNIT_UNUSED_RED_SPIKY_PARABUZZY, 18, 2, 32, 38, 3, 7, 17, 9,
     /* (as he hops up, then as he dives) */
     {{MV_RUSH, 8, 7, 50, 0, NULL, .release = 8, .windup = 10, .wind = "SOUND_WINGED_FOE_READY",
       .go = "SOUND_WINGED_FOE_SWOOP"},
      {MV_JUMP, 9, 5, 50, 0, NULL, .post = 18}, {-1}},
     0, 3, 0, 0, {0}, 0, 0, 0, 0, 0, 0, 0, PM64_MSG(0x13, 0x5F), .phaseAt = -1, .exit = EXIT_TRANSFORM,
     .enter = ENTER_PLACE, .hazard = HZ_SPIKE, .fly = 60, .sounds = &kJrFlyingSfx},
    /* 3: the mage, on the ground again. Rows of sprite 35: 2 stands, 4 walks, 6 raises the staff, 7 swings it, 9
     * hurt. 60 in 100 the Magic Spell, 20 the Lightning Bolt, else he heals himself (when hurt, five times at
     * most; otherwise the Magic Spell). The Magic Spell: the staff up for 8 frames, light gathers for 30, a
     * swing, the spell flies at Mario for 15 frames, 8 magic damage, no contact. The Lightning Bolt: the same
     * start, the sky darkens for 60 frames, a bolt onto Mario 14 frames later, 9 shock damage (5 in the Japanese
     * game). Healing: 30 frames, the same start, sparkles, 17% of his full HP: 10 of Paper Mario's 60, here 25 (x
     * 2.5, the post-game HP). A line at his first turn under 15 HP of 60: here under 15 of the mage's 21 (.lowAt
     * 71), in row 14. Here both spells show 6 for the 38 frames (.windup 38) and 7 as they fly (.release); the
     * bolt is shock (EL_SHOCK) with the stage darkening first (.darken); he heals at most 5 times (.uses), only
     * when he's hurt. */
    {"Jr. Troopa", 0x13, 0x6B, 35, -1, 1.0f, UNIT_UNUSED_ZESS_T, 21, 2, 24, 32, 2, 4, 6, 9,
     /* (the staff raised, then the spell flying; for the bolt the staff, the power, the thunder) */
     {{MV_SHOT, 8, 6, 60, 0, NULL, .release = 7, .windup = 38, .wind = "SOUND_FOE_SPELL_1",
       .go = "SOUND_FOE_SPELL_2", .fx = FX_SPELL},
      {MV_SHOT, 9, 6, 20, 0, "SOUND_JUNIOR_THUNDER|SFX_BTL_THUNDERS_ATTACK1", .release = 7, .windup = 38,
       .element = EL_SHOCK, .darken = 60, .wind = "SOUND_FOE_SPELL_1", .go = "SOUND_JUNIOR_GROWS_STRONG", .fx = FX_STAFF_BOLT},
      {MV_HEAL, 25, 6, 20, 0, NULL, .uses = 5}, {-1}},
     0, 0, 0, 0, {0}, 0, 0, 0, 0, 0, 0, 0, 0, .enter = ENTER_PLACE, .lowAt = 71, .lowMsg = PM64_MSG(0x13, 0x60),
     .talkRow = 14, .sounds = &kJrMageSfx},
    /* 4: his FIRST fight, the prologue's: plain Jr. Troopa, 5 HP, defence 0, no Tattle, no other forms. The story
     * meeting in Rogueport fights this one (unit 1's .early1), and refights may ask for it ("first fight"). Every
     * turn the Leap for 1 damage. A line when he has lost 3 HP; at 1 HP or less another, his arms up as pink
     * light gathers, and from then on the Leap does 2. Here: move 1 the Leap for 1; move 2 the one for 2, looked
     * at first (.pre) below 21% of his HP (1 HP of 5: .chance), the line before it the first time (.msg); the
     * 3-HP line is his low line (.lowAt 41: 2 HP of 5). */
    {"Jr. Troopa", 0x13, -1, 32, -1, 1.0f, UNIT_UNUSED_CRUMP2, 5, 0, 24, 32, 3, 9, 14, 17,
     {{MV_JUMP, 1, 15, 1, 0, NULL, .release = 16},
      {MV_JUMP, 2, 15, 0, 0, NULL, .release = 16, .pre = 1, .chance = kJrPoweredUp, .msg = PM64_MSG(0x0B, 0xB3)},
      {-1}},
     0, 0, 0, 0, {0}, 0, 0, 0, 0, 0, 0, 0, 0, .lowAt = 41, .lowMsg = PM64_MSG(0x0B, 0xB1), .talkRow = 26,
     .sounds = &kJrFirstSfx, .song = 0x04},
};

const Pm64BossSet kPm64Boss_jr_troopa = {"jr_troopa", kUnits, (int)(sizeof(kUnits) / sizeof(kUnits[0])), 1};
