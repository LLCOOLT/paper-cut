/* 0.7.1's online parts and their switches: port/include/port/online_switch.h */
#include "port/online_switch.h"
#include "port/net_feel.h"
#include "port/settings.h"
#include "port/statesync.h"

#include <stdio.h>
#include <stdlib.h>

/* def: 0 until the part's code is in and its rows pass, then 1 (its own package's last step) */
static const struct {
    const char* name; /* $TTYD_ONL_<name> */
    const char* key;  /* the hidden setting: no row, each player's own (port/online_local.h "onl_") */
    int def;
    uint32_t abil;
} kParts[] = {
    [PORT_ONL_NET] = {"NET", "onl_net", 1, SS_ABIL_PIECES | SS_ABIL_SEEN | SS_ABIL_DELTA},
    [PORT_ONL_ROUTE] = {"ROUTE", "onl_route", 1, SS_ABIL_TURN},
    [PORT_ONL_NPC] = {"NPC", "onl_npc", 1, SS_ABIL_PARTS},
    [PORT_ONL_HOLD] = {"HOLD", "onl_hold", 1, 0},
    [PORT_ONL_PACE] = {"PACE", "onl_pace", 1, 0},
    [PORT_ONL_BATTLE] = {"BATTLE", "onl_battle", 1, 0},
    [PORT_ONL_SEE] = {"SEE", "onl_see", 0, 0},
    [PORT_ONL_FRIEND] = {"FRIEND", "onl_friend", 1, SS_ABIL_FRIEND},
    [PORT_ONL_APART] = {"APART", "onl_apart", 0, SS_ABIL_APART},
    [PORT_ONL_CALL] = {"CALL", "onl_call", 1, SS_ABIL_CALL},
    [PORT_ONL_MARIO] = {"MARIO", "onl_mario", 1, SS_ABIL_MARIO},
    [PORT_ONL_PAGES] = {"PAGES", "onl_pages", 1, 0},
};
_Static_assert(sizeof(kParts) / sizeof(kParts[0]) == PORT_ONL_COUNT, "a row a part");

/* $name: 0 or 1, -1 not said */
static int envOf(const char* name) {
    const char* v = getenv(name);
    return v == NULL || (v[0] != '0' && v[0] != '1') || v[1] != '\0' ? -1 : v[0] == '1';
}

/* (the recorder's goes by the build: on in a playtest's) */
static int defOf(PortOnlPart part) {
    return part == PORT_ONL_SEE ? portNetFeelDefault() : kParts[part].def;
}

int portOnl(PortOnlPart part) {
    static int sRead[PORT_ONL_COUNT], sForced[PORT_ONL_COUNT];
    static int* sSet[PORT_ONL_COUNT];
    if ((int)part < 0 || part >= PORT_ONL_COUNT) {
        return 0;
    }
    if (!sRead[part]) {
        char env[40];
        sRead[part] = 1;
        snprintf(env, sizeof(env), "TTYD_ONL_%s", kParts[part].name);
        sForced[part] = envOf(env);
        if (sForced[part] < 0) {
            sForced[part] = envOf("TTYD_ONL_ALL");
        }
        sSet[part] = portSettingsDeclare(kParts[part].key, defOf(part), 0, 1);
    }
    return sForced[part] >= 0 ? sForced[part] : sSet[part] != NULL ? *sSet[part] != 0 : defOf(part);
}

uint32_t portOnlAbil(void) {
    uint32_t abil = 0;
    int i;
    for (i = 0; i < PORT_ONL_COUNT; i++) {
        if (portOnl((PortOnlPart)i)) {
            abil |= kParts[i].abil;
        }
    }
    return abil;
}

unsigned portOnlMarioGroups(unsigned def) {
    const char* v = getenv("TTYD_ONL_MARIO_GROUPS");
    return v != NULL && *v != '\0' ? (unsigned)strtoul(v, NULL, 0) : def;
}
