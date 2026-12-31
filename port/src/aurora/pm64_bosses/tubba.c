/* Paper Mario 64: Tubba Blubba and his Heart (pm64_boss.h). */
#include "pm64_boss.h"

/* their Paper Mario sounds: Tubba's steps and leap; the Heart's beat at every hop, its charge, and the Dark Swarm
 * gathering, flying out, on Mario twice, and gone */
static const Pm64BossSounds kTubbaSfx = {.step = {"SOUND_GIANT_WALK_2", "SOUND_GIANT_WALK_2"},
                                         .jump = "SOUND_GIANT_JUMPS"};
static const Pm64BossSounds kHeartSfx = {.jump = "SOUND_HEART_FOE_BEAT",
                                         .power = "SOUND_HEART_FOE_POWER",
                                         .swarm = {"SOUND_FOE_SPELL_1", "SOUND_HEART_FOE_GHOSTS_OUT",
                                                   "SOUND_GIANT_PRESSED", "SOUND_HEART_FOE_GHOSTS_AWAY"}};

static const Pm64Boss kUnits[] = {
    /* Tubba Blubba, reunited with his Heart: 10 HP, defence 0. 60 times in 100 he runs up, tenses his arms for 8
     * frames, raises them for 20 and brings them down, 4 damage, dust, a shockwave and a hard shake; else he runs
     * up, leans for 8 frames, jumps and lands on Mario, 6 damage, a shockwave and smoke. His fight starts with
     * his Heart (below). Rows of sprite 106: 1 stands, 6 runs, 10 leans, 11 jumps, 12 falls, 13 lands, 20 hurt,
     * 21-23 the arms. */
    {"Tubba Blubba", 0x25, 0x27, 106, -1, 1.0f, UNIT_UNUSED_VIVIAN2, 10, 0, 64, 76, 1, 6, 10, 20,
     /* (the arms coming down, then the blow; the landing) */
     {{MV_POUND, 4, 21, 60, 0, "SOUND_GIANT_LANDS|SFX_ENM_WAN_LANDING1", .go = "SOUND_GIANT_CLAWS"},
      {MV_SLAM, 6, 11, 40, 0, "SOUND_GIANT_LANDS|SFX_ENM_WAN_LANDING1"}, {-1}},
     2, 0, 0, 0, {0}, 0, 11, 12, 13, 1, /* (its fight starts with its Heart, unit 2 here) */
     .sounds = &kTubbaSfx, .song = 0x0B},
    /* 2: Tubba's Heart: 50 HP, defence 0, gets about by hops. Its turns: Charge, Dark Swarm, Charge, Dark Swarm,
     * then a Leap after every Swarm. The Charge: it speaks angrily, power gathers for 60 frames, a hop, and it
     * stays charged. The Dark Swarm: power gathers for 60 frames, a hop, a swarm of ghosts over Mario, 12 damage.
     * The Leap: it hops up to Mario, squeezes together for 5 frames, leaps onto him, 6 damage, and bounces back.
     * At 5 HP or less it flees: here into Tubba Blubba, who fights on. Rows of sprite 107: 1 stands, 3 runs, 11
     * speaks angrily, 12 enraged, 13 dizzy, 14 hurt, 21 leaps, 22 squeezes. A line before its first Charge, one
     * as it flees. */
    {"Tubba's Heart", 0x26, 0x26, 107, -1, 1.0f, UNIT_UNUSED_TUYONARL, 50, 0, 32, 32, 1, 3, 22, 14,
     {{MV_WARN, 0, 11, 1, 0, NULL, 2}, {MV_SWARM, 12, 12, 0, 3, NULL, 1, 3, 2}, {MV_JUMP, 6, 21, 0, 3, NULL, 1},
      {-1}},
     0, 1, 1, 0, {0}, 11, 0, 0, 0, 0, 1, PM64_MSG(0x0E, 0xC5), PM64_MSG(0x0E, 0xC6), .sounds = &kHeartSfx},
};

const Pm64BossSet kPm64Boss_tubba = {"tubba", kUnits, (int)(sizeof(kUnits) / sizeof(kUnits[0])), 1};
