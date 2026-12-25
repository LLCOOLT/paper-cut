/* Mods asking for Paper Mario 64 enemies (port/include/port/pm64_mod_foes.h, docs/LUA_MODDING.md, docs/MOD_SDK.md).
 *
 * The ask: a Lua mod's rules ("pm64_enemies" 1..4, "pm64_only"), else a native mod's (setPm64Enemies: a room
 * prefix, a share, only). pm64_enemy_pc.c's portPm64EnemiesActive / portPm64ModeFoesMix and pm64_foes_pc.c's
 * portPm64FoesActive / portPm64FoesPicks take it over the settings while it holds; master_quest_aurora.c's
 * formation step asks portPm64ModOnly for "only". Everything here is read from the room's name, the save's words
 * and the fight's hash, so every player's game decides the same. */
#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include "port/pm64_mod_foes.h"
#include "port/hook_list.h"
#include "port/lua_mods.h"
#include "port/mod_host.h"
#include "port/pm64.h"
#include "port/pm64_enemy.h"
#include "port/pm64_foes.h"
#include "port/statesync.h"
#include "driver/seqdrv.h"
#include "driver/swdrv.h"
#include "evt/evt_story.h"
#include "mario/mariost.h"

#define PORT_HOOK(index, name) static const int kSlot_##name = index;
PORT_HOOK_LIST
#undef PORT_HOOK

void portCoopNotice(const char* english); /* (second_player_pc.c: a notice over the picture, translated) */

#define NATIVE 8
static struct {
    char mod[64];
    char prefix[16];
    int share, only;
} sNative[NATIVE];

int portPm64ModSet(const char* modId, const char* prefix, int share, int only) {
    int i, free = -1;
    if (modId == NULL) {
        return -1;
    }
    for (i = 0; i < NATIVE; i++) {
        if (sNative[i].mod[0] != '\0' && strcmp(sNative[i].mod, modId) == 0) {
            sNative[i].mod[0] = '\0'; /* (its ask before: replaced) */
        }
    }
    if (share <= 0) {
        printf("[pm64] mod %s: no Paper Mario 64 enemies asked\n", modId);
        fflush(stdout);
        return 0;
    }
    for (i = 0; i < NATIVE && free < 0; i++) {
        if (sNative[i].mod[0] == '\0') {
            free = i;
        }
    }
    if (free < 0) {
        return -1;
    }
    snprintf(sNative[free].mod, sizeof(sNative[free].mod), "%s", modId);
    snprintf(sNative[free].prefix, sizeof(sNative[free].prefix), "%s", prefix != NULL ? prefix : "");
    sNative[free].share = share > 100 ? 100 : share;
    sNative[free].only = only != 0;
    printf("[pm64] mod %s: Paper Mario 64 enemies in rooms \"%s*\", %d%% of the fights%s\n", modId,
           sNative[free].prefix, sNative[free].share, only ? ", only theirs" : "");
    fflush(stdout);
    return 0;
}

int portPm64ModAsk(int* share, int* only) {
    int v = 0, o = 0, i;
    if (share != NULL) {
        *share = 0;
    }
    if (only != NULL) {
        *only = 0;
    }
    if (gp == NULL) {
        return 0;
    }
    if (portLuaRule("pm64_enemies", &v) && v > 0) {
        if (!portLuaRule("pm64_only", &o)) {
            o = 0;
        }
        if (share != NULL) {
            *share = 25 * (v > 4 ? 4 : v);
        }
        if (only != NULL) {
            *only = o != 0;
        }
        return 1;
    }
    for (i = 0; i < NATIVE; i++) {
        if (sNative[i].mod[0] != '\0' &&
            strncmp(gp->currentMapName, sNative[i].prefix, strlen(sNative[i].prefix)) == 0) {
            if (share != NULL) {
                *share = sNative[i].share;
            }
            if (only != NULL) {
                *only = sNative[i].only;
            }
            return 1;
        }
    }
    return 0;
}

int portPm64ModReady(void) {
    return portPm64Linked() != PM64_NONE && (!portStateSyncOn() || portPm64OnlineToken()[0] != '\0');
}

int portPm64ModActive(void) {
    return portPm64ModAsk(NULL, NULL) && portPm64ModReady();
}

int portPm64ModOnlyNow(void) {
    int only = 0;
    return portPm64ModAsk(NULL, &only) && only && portPm64ModReady();
}

int portPm64ModDepth(void) {
    int c;
    if (gp == NULL) {
        return 4;
    }
    if (strncmp(gp->currentMapName, "jon_", 4) == 0) {
        /* the Pit of 100 Trials: floors 1-100, chapter 1 to 8 (as pm64_media_aurora.c's portPm64ModeNow) */
        const int floor = swByteGet(GSW_JON_FLOOR) + 1;
        return 1 + (floor < 1 ? 1 : floor > 100 ? 100 : floor) * 7 / 100;
    }
    c = portPm64FoesChapter(gp->currentMapName);
    return c >= 0 ? c : 4;
}

int portPm64EnemyByName(const char* name) {
    int i, k;
    if (name == NULL) {
        return -1;
    }
    for (i = 0; i < portPm64EnemyCount(); i++) {
        const char* e = portPm64EnemyInfo(i)->english;
        for (k = 0; e[k] != '\0' && tolower((unsigned char)e[k]) == tolower((unsigned char)name[k]); k++) {
        }
        if (e[k] == '\0' && name[k] == '\0') {
            return i;
        }
    }
    return -1;
}

int portPm64EnemyHost(int i) {
    const Pm64EnemyInfo* e = portPm64EnemyInfo(i);
    return e != NULL ? e->host : -1;
}

static unsigned mix(unsigned h) {
    h ^= h >> 16;
    h *= 0x7FEB352Du;
    h ^= h >> 15;
    h *= 0x846CA68Bu;
    h ^= h >> 16;
    return h;
}

int portPm64ModOnly(short* units, int count, const short* kinds, int kindCount, unsigned h) {
    const int depth = portPm64ModDepth();
    int i, k, changed = 0;
    short with[128];
    int withHome[128], n = 0;
    for (k = 0; k < kindCount && n < 128; k++) {
        const int c = portPm64CousinOf(kinds[k], 1, 0);
        if (c >= 0) {
            with[n] = kinds[k];
            withHome[n++] = portPm64FoeHome(c);
        }
    }
    if (n == 0) {
        printf("[pm64] mod: only Paper Mario 64 enemies asked, but %s's fights have none with a cousin\n",
               gp != NULL ? gp->currentMapName : "?");
        fflush(stdout);
        return 0;
    }
    for (i = 0; i < count; i++) {
        int best = 99, pick, options = 0;
        const int was = units[i];
        if (portPm64CousinOf(was, 1, 0) >= 0) {
            continue;
        }
        /* the nearest home chapter to the depth, then any within one more of it */
        for (k = 0; k < n; k++) {
            const int d = withHome[k] > depth ? withHome[k] - depth : depth - withHome[k];
            best = d < best ? d : best;
        }
        for (k = 0; k < n; k++) {
            const int d = withHome[k] > depth ? withHome[k] - depth : depth - withHome[k];
            options += d <= best + 1;
        }
        pick = (int)(mix(h ^ (unsigned)was * 2654435761u) % (unsigned)options);
        for (k = 0; k < n; k++) {
            const int d = withHome[k] > depth ? withHome[k] - depth : depth - withHome[k];
            if (d <= best + 1 && pick-- == 0) {
                units[i] = with[k];
                break;
            }
        }
        changed = 1;
    }
    if (changed) {
        printf("[pm64] mod: only Paper Mario 64 enemies in %s (depth %d):", gp != NULL ? gp->currentMapName : "?",
               depth);
        for (i = 0; i < count; i++) {
            printf(" %s", portPm64EnemyInfo(portPm64CousinOf(units[i], 1, 0))->english);
        }
        printf("\n");
        fflush(stdout);
    }
    return changed;
}

/* --- the notice: a mod asks here, and they can't come --- */

static char sToldMap[sizeof(gp->currentMapName)];

static void frameHook(void) {
    const char* why;
    if (gp == NULL || gp->inBattle || seqGetSeq() != SEQ_GAME || gp->currentMapName[0] == '\0' ||
        strcmp(sToldMap, gp->currentMapName) == 0 || !portPm64ModAsk(NULL, NULL) || portPm64ModReady()) {
        return;
    }
    snprintf(sToldMap, sizeof(sToldMap), "%s", gp->currentMapName);
    why = portPm64Linked() == PM64_NONE
              ? "A mod asks for Paper Mario 64 enemies here. Link your Paper Mario ROM (Settings, Games and mods, "
                "Your games); until then the usual enemies fight."
              : "A mod asks for Paper Mario 64 enemies here, but not every player has a Paper Mario ROM linked: the "
                "usual enemies fight.";
    printf("[pm64] mod: Paper Mario 64 enemies asked in %s, %s: the usual enemies fight\n", gp->currentMapName,
           portPm64Linked() == PM64_NONE ? "no ROM linked" : "not every player has a ROM");
    fflush(stdout);
    portCoopNotice(why);
}

void portPm64ModFoesInit(void) {
    portModHostAddHook(1, kSlot_marioStMain, (void*)frameHook);
}
