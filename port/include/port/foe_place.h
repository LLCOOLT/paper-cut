#ifndef PORT_FOE_PLACE_H
#define PORT_FOE_PLACE_H

/* Where an enemy starts on the battle stage (port/src/common/foe_place_pc.c): an enemy that hangs from the
 * ceiling does so only on a stage that has one.
 *
 * The game's own fights hang their Swoopers, Swoopulas and Swampires (unit work 0 left 0) only on the stages
 * with a ceiling over them: the Creepy Steeple's hall (stg_04_3) and the Palace of Shadow's halls (stg_08_0,
 * stg_08_2). Everywhere else (the Pit, the Glitz Pit, the palace's open stage) their setups set unit work 0 to 1
 * and they start in flight. The Buzzy Beetle family's ceiling work (unit work 0 non-zero) is set by none of the
 * game's own fights. A fight whose enemies were swapped (Remix and Master Quest's formations, Archipelago's
 * enemy shuffle, the Battle Maker, a mod's formation) takes each kind's set-up from another fight, and so a
 * Swooper from the steeple's hall hung from the top of a stage the game never hangs one on (found in the sweep
 * after a player's report, whose Clubba took a Swooper's ceiling place: that one is
 * pm64_bosses_aurora.c's foeUnit, a newcomer at its own height). Here, as each enemy enters
 * (Btl_UnitSetup), a ceiling set-up on a stage without a ceiling becomes the one the game uses on open stages:
 * the bats start in flight, the Buzzy family on its feet (the winged ones at their flying height).
 *
 * Tests: $TTYD_FOE_PLACE_LOG=1 logs each enemy's start ("[foeplace] ..."). */

#ifdef __cplusplus
extern "C" {
#endif

struct BattleUnitSetup;
struct BattleStageData;

/* The set-up the enemy enters with: setup itself, or *scratch filled with its open-stage start. */
struct BattleUnitSetup* portFoePlaceEntry(struct BattleUnitSetup* setup, const struct BattleStageData* stage,
                                          struct BattleUnitSetup* scratch);
/* 1 if the stage (its specificStageDataDir) has a ceiling an enemy may hang from. */
int portFoePlaceCeilingStage(const struct BattleStageData* stage);

#ifdef __cplusplus
}
#endif

#endif
