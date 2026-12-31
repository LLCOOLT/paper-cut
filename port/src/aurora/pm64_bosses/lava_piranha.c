/* Paper Mario 64: Lava Piranha, her two Lava Buds, and the fiery second phase (pm64_boss.h). In Paper Mario she
 * stands on a vine with a Bud on a vine at each side; each phase is a unit here, the second taking the first's
 * place (spawn1), the Buds beside her (with1). Planted: none of them walks or hops; every move is from where they
 * stand. All four shrug off fire (IM_FIRE, fire 99); the fiery ones burn whoever jumps on them (HZ_FIRE). Her
 * first fall: she sinks and comes back on fire in a puff (.phaseAt = -1, .exit = EXIT_TRANSFORM, .enter =
 * ENTER_PLACE), and her withered Buds are replaced by fiery ones (.revive = 1). */
#include "pm64_boss.h"

/* their Paper Mario sounds: as she is hit, as she sinks the first and the second time; the Buds' as they wilt and
 * as a fiery one spits out its Petit Piranha */
static const Pm64BossSounds kPiranhaSfx = {.hurt = "SOUND_FIRE_PLANT_WILTS", .exit = "SOUND_FIRE_PLANT_BEATEN"};
static const Pm64BossSounds kFieryPiranhaSfx = {.hurt = "SOUND_FIRE_PLANT_WILTS",
                                                .death = "SOUND_FIRE_PLANT_SINKS"};
static const Pm64BossSounds kBudSfx = {.hurt = "SOUND_FIRE_BUD_WILTS", .death = "SOUND_FIRE_BUD_WILTS"};
static const Pm64BossSounds kFieryBudSfx = {.hurt = "SOUND_FIRE_BUD_WILTS", .death = "SOUND_FIRE_BUD_WILTS",
                                            .power = "SOUND_FIRE_BUD_SPITS"};

/* each on its vine (Paper Mario draws it from many pieces, the head at its top): Lava Piranha's (sprite 120) rows
 * 1 and 2, her head 61 up; a Bud's (122) rows 0 and 1, 57 up. Without the vine the head sank under the floor. */
#define PIRANHA_VINE .vineA = 2, .vineB = 3, .vine = 61
#define BUD_VINE .vineA = 1, .vineB = 2, .vine = 57

static const Pm64Boss kUnits[] = {
    /* 1: Lava Piranha: 40 HP, defence 0, 50 x 50. Every turn she spits fire: she leans back for 14 frames, opens
     * for 10, draws breath for 45, and a ball of fire flies at Mario for 19: 5 fire damage. Her first fall isn't
     * the end: the victory tune plays, but she rises again on fire with full HP, the Buds too: here she takes her
     * fiery self's place (spawn1 = 2). Rows of sprite 120: 3 stands, 4 wags her tongue, 5 and 6 for the fireball,
     * 7 and 8 for the flames, 9 hurt, 10 asleep, 13 plays dead, 14 talks. */
    {"Lava Piranha", 0x3A, 0x3C, 120, -1, 1.0f, UNIT_UNUSED_MARILYN3, 40, 0, 50, 50, 3, 3, 3, 9,
     /* (she draws breath, then the ball of fire) */
     {{MV_SHOT, 5, 5, 1, 0, "SFX_BTL_DAMAGE_FIRE1", .release = 6, .windup = 55, .element = EL_FIRE,
       .wind = "SOUND_FIRE_PLANT_DRAWS_BREATH", .go = "SOUND_FIRE_PLANT_FIREBALL", .fx = FX_SPIT_FIRE}, {-1}},
     0, 2, 0, 0, {3, 3}, .phaseAt = -1, .exit = EXIT_TRANSFORM, .immune = IM_FIRE, .sounds = &kPiranhaSfx, PIRANHA_VINE,
     .song = 0x0D},
    /* 2: Lava Piranha on fire, her second phase: full HP again, her own Tattle (0x3D). Every turn the Fire
     * Breath: she leans back for 14 frames, 10 more, draws breath for 45, breathes a stream of fire for 15: 7
     * fire damage, 20 frames, closes her mouth for 19. She waits in row 4 and is hurt in row 10. Her Buds rise on
     * fire with her (with1 = the fiery Buds). */
    {"Lava Piranha", 0x3A, 0x3D, 120, -1, 1.0f, UNIT_UNUSED_REPORTER, 40, 0, 50, 50, 4, 4, 4, 10,
     /* (she draws breath, then the flames) */
     {{MV_SHOT, 7, 7, 1, 0, "SFX_BTL_DAMAGE_FIRE1", .release = 8, .windup = 55, .post = 7, .element = EL_FIRE,
       .wind = "SOUND_FIRE_PLANT_DRAWS_BREATH", .go = "SOUND_FIRE_PLANT_FLAMES", .fx = FX_FIRE_STREAM},
      {-1}},
     0, 0, 0, 0, {4, 4}, .enter = ENTER_PLACE, .revive = 1, .immune = IM_FIRE, .hazard = HZ_FIRE,
     .sounds = &kFieryPiranhaSfx, PIRANHA_VINE},
    /* 3: Lava Bud: 8 HP, defence 0, 30 x 30, two beside her. Every turn it swells for 39 frames and spits a Petit
     * Piranha, which arcs up and dives onto Mario: 4 fire damage. Beaten in the first phase it withers. Rows of
     * sprite 122: 3 stands, 5 and 6 for the spit, 9 hurt; on fire 4, 7, 8 and 11; 13 plays dead, 15 withered. */
    {"Lava Bud", 0x3B, 0x3E, 122, -1, 1.0f, UNIT_UNUSED_HOTDOG_MASTER, 8, 0, 30, 30, 3, 3, 3, 9,
     /* (as the Petit dives) */
     {{MV_SHOT, 4, 5, 1, 0, "SFX_BTL_DAMAGE_FIRE1", .release = 6, .windup = 39, .element = EL_FIRE,
       .go = "SOUND_FIRE_SPROUT_SWOOP", .fx = FX_PETIT}, {-1}},
     .immune = IM_FIRE, .sounds = &kBudSfx, BUD_VINE},
    /* 4: Lava Bud on fire, the second phase (Tattle 0x3F). By turns it spits out a Petit Piranha of 1 HP, which
     * stays beside it, and rests while that one strains for 20 frames, curls up and dives onto Mario in a burst
     * of flame: 6 fire damage, and it is gone. Here: the spitting is a warning, the Petit's dive its follow-up
     * (next1). Frozen, its fire goes out and it's stuck for 2 turns (.douse); it rises in place (.enter =
     * ENTER_PLACE). */
    {"Lava Bud", 0x3B, 0x3F, 122, -1, 1.0f, UNIT_UNUSED_ZESS_T, 8, 0, 30, 30, 4, 4, 4, 11,
     {{MV_WARN, 0, 7, 1, 0, NULL, 2},
      /* (the Petit's dive) */
      {MV_SHOT, 6, 7, 0, 3, "SFX_BTL_DAMAGE_FIRE1", .release = 8, .windup = 20, .element = EL_FIRE,
       .go = "SOUND_FIRE_SPROUT_SWOOP", .fx = FX_PETIT}, {-1}},
     .enter = ENTER_PLACE, .immune = IM_FIRE, .hazard = HZ_FIRE, .douse = 2, .sounds = &kFieryBudSfx, BUD_VINE},
};

const Pm64BossSet kPm64Boss_lava_piranha = {"lava_piranha", kUnits, (int)(sizeof(kUnits) / sizeof(kUnits[0])), 1};
