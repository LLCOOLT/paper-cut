#ifndef PORT_PM64_MOD_FOES_H
#define PORT_PM64_MOD_FOES_H

/* Mods asking for Paper Mario 64 enemies (port/src/common/pm64_mod_foes_pc.c; docs/LUA_MODDING.md "Paper Mario 64
 * enemies", docs/MOD_SDK.md). A Lua mod sets the rules "pm64_enemies" (1 a quarter of the fights, 2 half, 3 three
 * quarters, 4 all) and "pm64_only" (1: a fight's enemies with no Paper Mario 64 cousin swapped for ones of the area
 * that have one), and clears them where it wants none (its own scope: rules.set on map_load); a native mod asks
 * through the game table's setPm64Enemies, for the rooms whose name starts with a prefix. While a mod asks, the
 * fights there are the modes' PM64 fights (port/include/port/pm64_enemy.h) at its share, whatever the settings say;
 * in the story's areas the story's (port/include/port/pm64_foes.h), the field enemies wandering as their cousins.
 *
 * Only with the player's PM64 ROM linked; online, only when every player has one (the PM64 partners' session token)
 * and the mods are the same (Lua: portLuaRule answers only then). Without, the usual enemies fight and a notice says
 * so, once a room (pm64_mod_foes.txt's text). */

#ifdef __cplusplus
extern "C" {
#endif

/* A mod asks for PM64 enemies in this room: 1, its share in percent (25..100) and whether only PM64's; 0 none. */
int portPm64ModAsk(int* share, int* only);
/* They can come: a ROM linked, and online every player's. */
int portPm64ModReady(void);
/* Both: a mod asks here and they can come. */
int portPm64ModActive(void);
/* A native mod's ask (mod_api.cpp's setPm64Enemies): rooms whose name starts with prefix ("" every room), share in
 * percent (0 or less: this mod's ask taken back), only. Lua's ask first, then the mods' in the order they asked.
 * 0, or -1 if refused (no room left for another mod's ask). */
int portPm64ModSet(const char* modId, const char* prefix, int share, int only);
/* "pm64_only" asked and active here */
int portPm64ModOnlyNow(void);
/* Master Quest's formation step (master_quest_aurora.c): each of units[count] with no PM64 cousin swapped for a kind
 * of kinds[kindCount] (the area's) that has one, nearest the room's depth, the same kind for the same kind in a
 * fight; h: the fight's hash. 1 if any changed. */
int portPm64ModOnly(short* units, int count, const short* kinds, int kindCount, unsigned h);
/* The depth (a story chapter 0..8) of the room now: the Pit's floor, the story's chapter, else 4. */
int portPm64ModDepth(void);
/* The chapter PM64 first puts enemy i in (1..8; pm64_foes_pc.c's table). */
int portPm64FoeHome(int i);
/* By its English name ("Dry Bones", any case): PM64 enemy i, -1 none; and the unit kind it fights as (-1). */
int portPm64EnemyByName(const char* name);
int portPm64EnemyHost(int i);
/* Once at start (pm64_media_aurora.c): the frame's notice. */
void portPm64ModFoesInit(void);

#ifdef __cplusplus
}
#endif

#endif
