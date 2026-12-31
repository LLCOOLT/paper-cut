/* Paper Mario 64: Tutankoopa and his Chomp (pm64_boss.h). */
#include "pm64_boss.h"

/* their Paper Mario sounds: his steps, the Chomp coming out; the Chomp's each time it lands, and its end */
static const Pm64BossSounds kTutankoopaSfx = {.step = {"SOUND_FOE_WALK_1", "SOUND_FOE_WALK_2"},
                                              .summon = "SOUND_CHOMP_SNAP"};
static const Pm64BossSounds kChompSfx = {.land = "SOUND_CHOMP_LANDS", .death = "SOUND_FOE_BEATEN"};

static const Pm64Boss kUnits[] = {
    /* Tutankoopa: 30 HP, defence 0, 56 x 45; three Buzzy Beetle shells beside him. With no Chomp out he calls
     * one; otherwise he throws a shell and lets the ceiling crumble by turns, and once the shells are gone it is
     * the ceiling every turn.
     * - Throw Shell: he runs to the next shell, 10 frames, lifts it over his head in 15 and tosses it: it flies
     *   at Mario for 30 frames, 3 damage, no contact; he runs home. Then Drop Debris (move 2).
     * - Drop Debris: a line the first time; he shouts among glowing signs for 30 frames, dust falls, and some 70
     *   frames later rocks come down on Mario and his partner, 2 each, no contact. Then Throw Shell (move 1) or,
     *   once the three shells are gone, this one for good (move 3).
     * - Summon Chomp: whenever no Chomp is out, before anything else (.pre, .cond = C_NO_MATES): a shout, a line
     *   the first time (.msg), the Chomp comes in (.unit1, .count 1).
     * Here: the shell three times at most (.uses), 4 while he lifts it, 5 as it flies (.release); the rocks on
     * the partner too, for 2 (.partner). Rows of sprite 103: 1 stands, 2 runs, 3 shouts, 4 lifts, 5 tosses, 6
     * hurt, 7 falls, 8 floats, 10 dizzy, 11 talks, 22 a rock, 23 a rock breaking. */
    {"Tutankoopa", 0x1C, 0x1C, 103, -1, 1.0f, UNIT_UNUSED_MARILYN2, 30, 0, 56, 45, 1, 2, 4, 6,
     /* (sounds: the shell flying; his shout, then the rocks) */
     {{MV_SHOT, 3, 4, 1, 0, "SFX_ENM_NOKO_SHELL1", 2, .release = 5, .windup = 15, .uses = 3, .else1 = 3,
       .go = "SOUND_FOE_THROWS"},
      {MV_ALL, 2, 3, 0, 3, "SOUND_DESERT_ROCKS_FALL|", 1, 3, 3, .partner = 2, .wind = "SOUND_DESERT_SPELL", .fx = FX_DEBRIS},
      {MV_ALL, 2, 3, 0, 3, "SOUND_DESERT_ROCKS_FALL|", 3, .partner = 2, .wind = "SOUND_DESERT_SPELL", .fx = FX_DEBRIS},
      {MV_SUMMON, 0, 3, 0, 0, NULL, .unit1 = 2, .count = 1, .cond = C_NO_MATES, .pre = 1,
       .msg = PM64_MSG(0x0D, 0xE6)},
      {-1}},
     0, 0, 0, 0, {0}, 0, 0, 0, 0, 0, 2, PM64_MSG(0x0D, 0xE5), 0, .sounds = &kTutankoopaSfx,
     .song = 0x0A},
    /* 2: the Chomp: 4 HP, defence 3 (fire, ice and magic 99), 56 x 40; it gets about by hops. In Paper Mario it
     * comes out of a gate that opens for 60 frames, with a line; here he calls it whenever none is out (his move
     * 4), and it comes in from the back. Its turn: a hop 45 forward, 15 frames of slow biting, then a leap onto
     * Mario and the bite, 3 damage; it hops back home. Rows of sprite 104: 1 stands, 2 its chain, 3 to 5 bites
     * (fast, plain, slow), 6 hurt, 8 dizzy. */
    {"Chomp", 0x1D, 0x1D, 104, -1, 1.0f, UNIT_UNUSED_REPORTER, 4, 3, 56, 40, 1, 5, 5, 6,
     {{MV_JUMP, 3, 4, 1, 0, NULL}, {-1}},
     0, 0, 1, 0, {0}, 0, .sounds = &kChompSfx},
};

const Pm64BossSet kPm64Boss_tutankoopa = {"tutankoopa", kUnits, (int)(sizeof(kUnits) / sizeof(kUnits[0])), 1};
