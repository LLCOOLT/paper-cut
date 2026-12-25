/* Lua mods' "pm64" library (docs/LUA_MODDING.md, "Paper Mario 64 enemies"): what a mod needs to ask for Paper Mario
 * 64 enemies (rules "pm64_enemies", "pm64_only": port/include/port/pm64_mod_foes.h) and to build fights of its own
 * from them (the formation event takes their English names: lua_game_aurora.c). Read only: nothing here changes the
 * game, so it answers online and with changes off alike. */
#include "port/pm64.h"
#include "port/pm64_enemy.h"
#include "port/pm64_mod_foes.h"

#include "lauxlib.h"
#include "lua.h"

/* pm64.linked(): this computer has a Paper Mario ROM linked */
static int lLinked(lua_State* L) {
    lua_pushboolean(L, portPm64Linked() != PM64_NONE);
    return 1;
}

/* pm64.ready(): PM64 enemies can come (linked; online, every player's) */
static int lReady(lua_State* L) {
    lua_pushboolean(L, portPm64ModReady());
    return 1;
}

/* pm64.active(): a mod asks for them in this room and they can come */
static int lActive(lua_State* L) {
    lua_pushboolean(L, portPm64ModActive());
    return 1;
}

/* pm64.depth(): the room's depth as a story chapter (0..8): the Pit's floor, the story's chapter */
static int lDepth(lua_State* L) {
    lua_pushinteger(L, portPm64ModDepth());
    return 1;
}

/* pm64.enemies(): every PM64 enemy's English name, in PM64's order */
static int lEnemies(lua_State* L) {
    int i;
    lua_createtable(L, portPm64EnemyCount(), 0);
    for (i = 0; i < portPm64EnemyCount(); i++) {
        lua_pushstring(L, portPm64EnemyInfo(i)->english);
        lua_rawseti(L, -2, i + 1);
    }
    return 1;
}

/* pm64.cousin(kind): the PM64 enemy a unit kind fights as when they come ("Dry Bones"), or nil */
static int lCousin(lua_State* L) {
    const int c = portPm64CousinOf((int)luaL_checkinteger(L, 1), 1, 0);
    if (c >= 0) {
        lua_pushstring(L, portPm64EnemyInfo(c)->english);
    } else {
        lua_pushnil(L);
    }
    return 1;
}

/* pm64.kind(name): the unit kind a PM64 enemy fights as (its cousin here), or nil */
static int lKind(lua_State* L) {
    const int i = portPm64EnemyByName(luaL_checkstring(L, 1));
    if (i >= 0) {
        lua_pushinteger(L, portPm64EnemyHost(i));
    } else {
        lua_pushnil(L);
    }
    return 1;
}

/* pm64.home(name): the chapter PM64 first puts it in (1..8), or nil */
static int lHome(lua_State* L) {
    const int i = portPm64EnemyByName(luaL_checkstring(L, 1));
    if (i >= 0) {
        lua_pushinteger(L, portPm64FoeHome(i));
    } else {
        lua_pushnil(L);
    }
    return 1;
}

/* a formation entry given as a PM64 enemy's name: its unit kind, 0 none (lua_game_aurora.c's formationRead) */
int portLuaPm64KindOf(const char* name) {
    const int i = portPm64EnemyByName(name);
    return i >= 0 ? portPm64EnemyHost(i) : 0;
}

void portLuaPm64Open(lua_State* L) {
    static const luaL_Reg pm64[] = {
        {"linked", lLinked}, {"ready", lReady}, {"active", lActive}, {"depth", lDepth}, {"enemies", lEnemies},
        {"cousin", lCousin}, {"kind", lKind},   {"home", lHome},     {NULL, NULL},
    };
    lua_newtable(L);
    luaL_setfuncs(L, pm64, 0);
    lua_setglobal(L, "pm64");
}
