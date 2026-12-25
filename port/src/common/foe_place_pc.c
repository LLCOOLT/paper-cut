/* Where an enemy starts on the battle stage: an enemy that hangs from the ceiling does so only on a stage that has
 * one (port/include/port/foe_place.h). */
#include "port/foe_place.h"

#include "battle/battle_database_common.h"
#include "battle/battle_stage.h"
#include "battle/battle_unit.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The stages the game's own fights hang an enemy on (every BattleUnitSetup of the battle databases: a Swooper,
   Swoopula or Swampire with unit work 0 left 0): the Creepy Steeple's hall, the Palace of Shadow's two halls. */
static const char* const kCeilingStages[] = {"stg_04_3", "stg_08_0", "stg_08_2"};

int portFoePlaceCeilingStage(const BattleStageData* stage) {
    size_t i;
    if (stage == NULL || stage->specificStageDataDir == NULL) {
        return 1; /* (no stage known: the set-up as it is) */
    }
    for (i = 0; i < sizeof(kCeilingStages) / sizeof(kCeilingStages[0]); i++) {
        if (strcmp(stage->specificStageDataDir, kCeilingStages[i]) == 0) {
            return 1;
        }
    }
    return 0;
}

/* The bats: unit work 0 is 1 to start in flight (their init events' ceil_sky_event), anything else hangs. */
static int bat(int type) {
    return type == UNIT_SWOOPER || type == UNIT_SWOOPULA || type == UNIT_SWAMPIRE;
}

/* The Buzzy Beetle family: unit work 0 non-zero clings to the ceiling, 0 on the floor (the winged ones in the air
   at 40, as every Parabuzzy and Spiky Parabuzzy of the game's fights). 1 walks, 2 flies, 0 neither. */
static int buzzy(int type) {
    switch (type) {
        case UNIT_BUZZY_BEETLE:
        case UNIT_SPIKE_TOP:
        case UNIT_RED_SPIKY_BUZZY:
        case UNIT_UNUSED_RED_BUZZY:
            return 1;
        case UNIT_PARABUZZY:
        case UNIT_SPIKY_PARABUZZY:
        case UNIT_UNUSED_RED_PARABUZZY:
        case UNIT_UNUSED_RED_SPIKY_PARABUZZY:
            return 2;
        default:
            return 0;
    }
}

static int logOn(void) {
    static int sLog = -1;
    if (sLog < 0) {
        const char* e = getenv("TTYD_FOE_PLACE_LOG");
        sLog = e != NULL && e[0] != '\0' && e[0] != '0';
    }
    return sLog;
}

BattleUnitSetup* portFoePlaceEntry(BattleUnitSetup* setup, const BattleStageData* stage, BattleUnitSetup* scratch) {
    const char* stageName = stage != NULL && stage->specificStageDataDir != NULL ? stage->specificStageDataDir : "?";
    const char* name;
    int type, family, hangs;
    if (setup == NULL || setup->unitKindParams == NULL || setup->alliance != 1 || scratch == NULL) {
        return setup;
    }
    type = (int)setup->unitKindParams->unitType;
    name = setup->unitKindParams->name != NULL ? setup->unitKindParams->name : "?";
    family = buzzy(type);
    hangs = bat(type) ? setup->unitWork[0] != 1 : family != 0 ? setup->unitWork[0] != 0 : 0;
    if (!hangs || portFoePlaceCeilingStage(stage)) {
        if (logOn() && (bat(type) || family != 0)) {
            printf("[foeplace] %s on %s: %s, as set up (y %.0f)\n", name, stageName,
                   hangs ? "hangs from the ceiling" : bat(type) ? "in flight" : "on its own place", setup->position.y);
            fflush(stdout);
        }
        return setup;
    }
    *scratch = *setup;
    if (bat(type)) {
        scratch->unitWork[0] = 1; /* (in flight from the start, as on the Pit's and the Glitz Pit's stages) */
    } else {
        scratch->unitWork[0] = 0;
        scratch->position.y = family == 2 ? 40.0f : 0.0f;
    }
    printf("[foeplace] %s on %s: no ceiling to hang from; %s (y %.0f)\n", name, stageName,
           bat(type) ? "starts in flight" : family == 2 ? "flies at its height" : "stands on the floor",
           scratch->position.y);
    fflush(stdout);
    return scratch;
}
