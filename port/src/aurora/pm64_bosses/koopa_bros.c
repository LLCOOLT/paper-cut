/* Paper Mario 64: the Koopa Bros. (pm64_boss.h). The four Ninjakoopas: 5 HP each, defence 1, 0 while on their
 * backs, 38 x 42; a jump flips them. (In Paper Mario they come out of a Bowser costume first; that is a model of
 * the room and not here.) They stand 40 apart, Green in front, then Yellow, Black and Red, so unit 1 here is
 * Green and the rest come in behind him.
 *
 * What they do in Paper Mario, all four in one turn:
 * 1. A tower that tips steadies itself.
 * 2. One on his back stays there his first turn and gets up with a hop the second; he fights again from the turn
 * after.
 * 3. Two or more on their feet build a tower: the one in front points, they run and leap on each other, the top
 * one speaks the first time. Later ones leap onto a standing tower. One alone attacks alone.
 * 4. The tower's spin: a line the first time, the top one tucks in, spins for 60 frames and shoots at Mario for
 * as much damage as the tower is high (2 to 4), then back on top; the ones below spin out and back too, without
 * damage. Alone: he runs up, spins for 30 frames and hits for 1.
 * The tower takes no damage. One hit makes it tip, with a line; a second in the same round, or one of shock or
 * blast, topples it: each falls off and lies on his back for 2 turns at defence 0, with his own HP. One who
 * stands alone is flipped by a jump, for 2 turns as well.
 *
 * Rows of sprite 101, palettes 0 black, 1 red, 2 yellow, 3 green: 3 runs, 4 stands, 5 carries another, 7 spins, 8
 * and 9 into and out of the shell on top, 10 and 11 hurt, 12 on his back, 13 tips, 16 leaps, 17 in the air, 18
 * lands, 20 talks, 24 dizzy, 27 points, 31 and 32 into and out of the shell, 34 dizzy on his back.
 *
 * Here each Ninjakoopa is his own unit (.tower = 1) and the engine runs the tower (pm64_bosses_aurora.c): with
 * two or more standing, the first to act builds it (the others leap on, he on top) and spins for its height; the
 * ones below wait. A hit tips it (13 on top, 5 below), it steadies on the top one's next turn, a second hit
 * topples it: each falls off, 12 for 2 turns at defence 0, then gets up with a hop. The spin shows 7 for its 60
 * frames, then off at Mario, 9 once it lands (.post). One on his own flips when jumped on (a jump or a quake:
 * TTYD's shell-flipping weapons). One back on his feet beside a standing tower leaps onto it and it spins for its
 * new height; it spins once a round, whoever is on top. The top one speaks as the tower tips (once each time) and
 * the first time it stands, pointing (.talkRow 27). */
#include "pm64_boss.h"

/* the spin, alone or as a tower */
/* (its sounds: spinning up alone, then shooting off; the tower's spin-up by its height is the engine's) */
#define KB_SPIN                                                                                                    \
    {MV_RUSH, 1, 7, 1, 0, "SFX_ENM_NOKO_SHELL1", .windup = 60, .post = 9, .wind = "SOUND_BROTHERS_START_TURNING",       \
     .go = "SOUND_FOE_SHELL_OFF", .fx = FX_SHELL_FLARE}
/* the brothers' rows of sprite 101: 13 tips, 12 on his back, 5 carries another, 27 points; their lines as the
 * tower tips and as it first stands */
#define KB_TOWER .tower = 1, .tipRow = 13, .downRow = 12, .crouchRow = 5, .talkRow = 27,                            \
                 .tipMsg = PM64_MSG(0x0C, 0x109), .buildMsg = PM64_MSG(0x0C, 0x10A), .sounds = &kBrosSfx
/* their Paper Mario sounds: steps, jumps, and one as each lands on the tower */
static const Pm64BossSounds kBrosSfx = {.step = {"SOUND_FOE_WALK_1", "SOUND_FOE_WALK_2"},
                                        .jump = "SOUND_FOE_BIG_JUMP", .land = "SOUND_BROTHERS_ON_GROUND"};

static const Pm64Boss kUnits[] = {
    /* 1: Green Ninjakoopa, in front, on top when all four stand: sleep 70, dizzy 45, stop 75. He speaks before
     * the first spin. */
    {"Koopa Bros.", 0x11, 0x11, 101, 3, 1.0f, UNIT_UNUSED_BELDAM2, 5, 1, 38, 42, 4, 3, 16, 11, {KB_SPIN, {-1}},
     0, 0, 0, 0, {2, 3, 4}, 0, 0, 0, 0, 0, 1, PM64_MSG(0x0C, 0x108), 0, KB_TOWER,
     .song = 0x08},
    /* 2: Yellow Ninjakoopa: sleep 60, dizzy 75, stop 75 */
    {"Yellow Ninjakoopa", 0x10, 0x10, 101, 2, 1.0f, UNIT_UNUSED_ZESS_T, 5, 1, 38, 42, 4, 3, 16, 11, {KB_SPIN, {-1}},
     KB_TOWER},
    /* 3: Black Ninjakoopa: sleep 40, dizzy 30, stop 60 */
    {"Black Ninjakoopa", 0x0F, 0x0F, 101, 0, 1.0f, UNIT_UNUSED_REPORTER, 5, 1, 38, 42, 4, 3, 16, 11, {KB_SPIN, {-1}},
     KB_TOWER},
    /* 4: Red Ninjakoopa, at the back, the Bros.' leader: sleep 30, dizzy 60, stop 60 */
    {"Red Ninjakoopa", 0x0E, 0x0E, 101, 1, 1.0f, UNIT_UNUSED_HOTDOG_MASTER, 5, 1, 38, 42, 4, 3, 16, 11,
     {KB_SPIN, {-1}}, KB_TOWER},
};

const Pm64BossSet kPm64Boss_koopa_bros = {"koopa_bros", kUnits, (int)(sizeof(kUnits) / sizeof(kUnits[0])), 1};
