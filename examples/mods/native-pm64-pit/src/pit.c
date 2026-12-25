/* The Paper Mario 64 Pit as a native mod (docs/MOD_SDK.md, "Paper Mario 64 enemies and map edits"): the same as
 * examples/mods/lua-pm64-pit, in C on the stable mod API (papercut_mod_api.h, API 3).
 *
 *  - setPm64Enemies: the Pit's rooms ("jon_") get Paper Mario 64 enemies, only theirs.
 *  - mapPlace: Star Haven's pipe down to the Pit, placed by code as Mario enters the room (a mod's maps/ folder
 *    does the same without code: this mod's maps/jon_03..06.json send the Pit's way out back to Star Haven).
 *  - the formation event: floor 45's fight a lineup of the mod's own, Paper Mario 64 enemies by name. */
#include "papercut_mod_api.h"

#include <string.h>

static const PcModHost* host;
static int floorWord = -1;

static void mapLoad(void* user, const char* map) {
    (void)user;
    if (strcmp(map, "tik_hv") == 0) {
        const int placed = host->game->mapPlace(
            host, "{\"type\": \"pipe\", \"id\": \"pm64pit_pipe\", \"pos\": [0, 0, 140], \"to\": \"jon_00\", "
                  "\"entrance\": \"dokan_2\", \"uses\": {\"gsw\": \"GSW_JON_FLOOR\", \"value\": 0}}");
        host->core->log(host, "Star Haven: the Pit's pipe %s", placed ? "placed" : "NOT placed");
    } else if (strncmp(map, "jon_", 4) == 0 && !host->game->pm64Ready(host)) {
        host->core->log(host, "the Pit without a Paper Mario ROM: its usual enemies fight");
    }
}

static int formation(void* user, const char* area, const char* map, int* units, int count) {
    (void)user;
    (void)area;
    if (strncmp(map, "jon_", 4) != 0 || host->game->word(host, floorWord) + 1 != 45) {
        return count;
    }
    units[0] = host->game->pm64Kind(host, "Dry Bones");
    units[1] = host->game->pm64Kind(host, "Bony Beetle");
    units[2] = host->game->pm64Kind(host, "Dry Bones");
    host->core->log(host, "floor 45: Dry Bones, Bony Beetle, Dry Bones");
    return 3;
}

PCMOD_ENTRY(h) {
    PcModEvents ev = {sizeof(PcModEvents)};
    host = h;
    if (!PCMOD_HAS(PcModGameApi, host->game, mapRemove)) {
        return 1; /* (built for API 3: an older Paper Cut refuses it before this) */
    }
    floorWord = host->game->wordId(host, "GSW_JON_FLOOR");
    /* the choice 0..3: a quarter .. all; 1: only Paper Mario 64 enemies */
    host->game->setPm64Enemies(host, "jon_", 25 * (host->settings->get(host, "share", 3) + 1), 1);
    host->core->log(host, "Paper Mario 64 Pit: %s", host->game->pm64Ready(host) ? "ROM linked" : "no ROM linked");
    ev.mapLoad = mapLoad;
    ev.formation = formation;
    return host->core->setEvents(host, &ev);
}
