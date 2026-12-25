/* Direct connection as the player's choice: port/include/port/online_direct.h */
#include "port/online_direct.h"
#include "port/lan_find.h"
#include "port/file_pc.h"
#include "port/online.h"
#include "port/online_ice.h"
#include "port/settings.h"
#include "port/statesync.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- the choice ---- */

static int* allRooms(void) {
    static int* sV;
    if (sV == NULL) {
        sV = portSettingsDeclare("online_direct", 0, 0, 1);
    }
    return sV;
}

static int* friendsRooms(void) {
    static int* sV;
    if (sV == NULL) {
        sV = portSettingsDeclare("online_direct_friends", 0, 0, 2);
    }
    return sV;
}

/* (friends 0, a player who never chose, is Off: nobody's address is shown before their own yes) */
int portDirectMode(void) {
    const int *all = allRooms(), *friends = friendsRooms();
    return all != NULL && *all != 0 ? PORT_DIRECT_ALL
           : friends != NULL && *friends == 1 ? PORT_DIRECT_FRIENDS
                                              : PORT_DIRECT_OFF;
}

void portDirectModeSet(int mode) {
    int *all = allRooms(), *friends = friendsRooms();
    if (all == NULL || friends == NULL) {
        return;
    }
    *all = mode == PORT_DIRECT_ALL;
    *friends = mode == PORT_DIRECT_OFF ? 2 : 1;
}

/* ---- the room ---- */

#define KEPT 64
static struct {
    int on, host;
    int isPublic;  /* a stranger can find it, or could */
    int hostSaid;  /* a player's: the host's word, 0 none yet, 1 a friends' room, 2 not */
    char half[PORT_ONLINE_ROOM_HALF + 1];
} R;
/* rooms a stranger could find, by their public half: the newest last; this computer's file of them */
static char sPublic[KEPT][PORT_ONLINE_ROOM_HALF + 1];
static int sPublicN = -1;

static void publicPath(char* out, size_t size) {
    const char* user = portSettingsUserPath();
    snprintf(out, size, "%s/online_public.txt", user != NULL ? user : ".");
}

static void publicKeep(const char* half) {
    if (sPublicN == KEPT) {
        memmove(sPublic[0], sPublic[1], sizeof(sPublic[0]) * (KEPT - 1));
        sPublicN--;
    }
    snprintf(sPublic[sPublicN++], sizeof(sPublic[0]), "%s", half);
}

static int publicKnown(const char* half) {
    int i;
    if (sPublicN < 0) {
        char path[1024], line[32];
        FILE* f;
        sPublicN = 0;
        publicPath(path, sizeof(path));
        f = portFopen(path, "r");
        while (f != NULL && fgets(line, sizeof(line), f) != NULL) {
            line[strcspn(line, "\r\n")] = '\0';
            if (strlen(line) == PORT_ONLINE_ROOM_HALF && line[0] != '#') {
                publicKeep(line);
            }
        }
        if (f != NULL) {
            fclose(f);
        }
    }
    for (i = 0; i < sPublicN; i++) {
        if (strcmp(sPublic[i], half) == 0) {
            return 1;
        }
    }
    return 0;
}

static void publicAdd(const char* half) {
    char path[1024];
    FILE* f;
    int i;
    if (half[0] == '\0' || publicKnown(half)) {
        return;
    }
    publicKeep(half);
    publicPath(path, sizeof(path));
    f = portFopen(path, "w");
    if (f == NULL) {
        return;
    }
    fprintf(f, "# Paper Cut: rooms strangers could find (this computer only): Direct connection's Friends' rooms doesn't go for them\n");
    for (i = 0; i < sPublicN; i++) {
        fprintf(f, "%s\n", sPublic[i]);
    }
    fclose(f);
}

/* a code's public half: letters and digits, big */
static void halfOf(const char* code, char out[PORT_ONLINE_ROOM_HALF + 1]) {
    int n = 0;
    for (; code != NULL && *code != '\0' && n < PORT_ONLINE_ROOM_HALF; code++) {
        const char c = *code >= 'a' && *code <= 'z' ? (char)(*code - 'a' + 'A') : *code;
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) {
            out[n++] = c;
        }
    }
    out[n] = '\0';
}

static void nowPublic(const char* why) {
    if (R.isPublic) {
        return;
    }
    R.isPublic = 1;
    publicAdd(R.half);
    ssLog("net: direct: a room strangers can find (%s): Friends' rooms doesn't go for it", why);
}

void portDirectRoomBegin(int host, const char* code) {
    /* (the room passed on to this game, its host an older one that never said whether strangers could find it) */
    char was[PORT_ONLINE_ROOM_HALF + 1] = "", now[PORT_ONLINE_ROOM_HALF + 1];
    halfOf(code, now);
    if (host && !R.host && R.hostSaid != 1) {
        memcpy(was, R.half, sizeof(was));
    }
    memset(&R, 0, sizeof(R));
    R.on = 1;
    R.host = host;
    halfOf(code, R.half);
    if (publicKnown(R.half)) {
        nowPublic("listed before");
    } else if (was[0] != '\0' && strcmp(was, now) == 0) {
        nowPublic("its host before never said");
    }
}

void portDirectFoundListed(const char* code) {
    char half[PORT_ONLINE_ROOM_HALF + 1];
    if (code == NULL || strchr(code, '.') != NULL || strchr(code, ':') != NULL) {
        return; /* (by address: no room) */
    }
    halfOf(code, half);
    publicAdd(half);
}

void portDirectHostSays(int isPrivate) {
    if (!R.on || R.host) {
        return;
    }
    if (!isPrivate) {
        nowPublic("its host says");
    }
    if (R.hostSaid == 0) {
        ssLog("net: direct: the host says this is %s", isPrivate ? "a friends' room" : "a room strangers can find");
    }
    R.hostSaid = isPrivate ? 1 : 2;
}

int portDirectRoomPrivate(void) {
    return R.on && ssNetRoom() && !R.isPublic && (R.host || R.hostSaid == 1);
}

int portDirectStrangers(void) {
    if (!R.on || !ssNetRoom()) {
        return 0;
    }
    if (R.isPublic) {
        return 1;
    }
    return !R.host && R.hostSaid == 0 && ssNetAbil(1) != 0 && portIceAvailable() ? -1 : 0;
}

/* each game frame: a host's room that strangers can find now */
void portDirectFrame(void) {
    if (!portStateSyncOn() || !ssNetRoom()) {
        R.on = 0;
        return;
    }
    if (R.host && !R.isPublic) {
        if (ssNetListName()[0] != '\0') {
            nowPublic("listed");
        } else if (portLanFindShowMine()) {
            nowPublic("shown on this network");
        }
    }
}
