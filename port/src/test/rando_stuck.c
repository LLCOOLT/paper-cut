/* Stuck on purpose, the game's side (port/include/port/rando_stuck.h). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "driver/seqdrv.h"
#include "driver/swdrv.h"
#include "mario/mario.h"
#include "mario/mario_party.h"
#include "mario/mario_pouch.h"
#include "mario/mariost.h"
#include "port/area_maps.h"
#include "port/fast_travel.h"
#include "port/open_world.h"
#include "port/rando_stuck.h"
#include "port/rando_walk.h"

static int fieldFree(void) {
    return gp != NULL && seqGetSeq() == SEQ_GAME && !seqCheckSeq() && !gp->inBattle && marioChkKey() && marioChkCtrl();
}

static void see(const char* what) {
    const PouchData* p = pouchGetPtr();
    const MarioWork* m = marioGetPtr();
    int i;
    printf("[rstuck] %s: map '%s', Mario at %.0f %.0f %.0f, story %d (raw %d; chapters", what, gp->currentMapName,
           m->position.x, m->position.y, m->position.z, swByteGet(0), gp->gsw0);
    for (i = 1; i <= 8; i++) printf(" %d", portOpenStoryNow(i));
    printf("), %d coins, HP %d, boots %d, hammer %d, party", p->coins, p->currentHP, p->jumpLevel, p->hammerLevel);
    for (i = 1; i < 8; i++) {
        if (p->partyData[i].flags & 1) printf(" %d", i);
    }
    printf(", stars %d, key items", portOpenStarsIn());
    for (i = 0; i < MAX_KEY_ITEMS; i++) {
        if (p->keyItems[i]) printf(" 0x%X", p->keyItems[i]);
    }
    printf("\n");
    fflush(stdout);
    if (gPortRandoWalk != NULL && gPortRandoWalk->note != NULL) gPortRandoWalk->note("rstuck", what, gp->currentMapName);
}

/* one of the names in a list that the map starts with */
static int among(const char* list, const char* map) {
    while (*list != '\0') {
        const size_t n = strcspn(list, ",");
        if (n > 0 && strncmp(list, map, n) == 0) return 1;
        list += n;
        if (*list == ',') list++;
    }
    return 0;
}

/* the k-th full room name of the list ("gor_" isn't one) */
static int heading(const char* list, int k, char* out, size_t max) {
    while (*list != '\0') {
        const size_t n = strcspn(list, ",");
        if (n >= 6 && k-- == 0) {
            snprintf(out, max, "%.*s", (int)n, list);
            return 1;
        }
        list += n;
        if (*list == ',') list++;
    }
    return 0;
}

static int sHeading, sSearching;

/* a player's other ways out, said */
static void others(void) {
    const int room = portAreaRoomFind("gor_01");
    const char* why = portTravelDepartRefusal();
    if (why == NULL && room >= 0) why = portTravelArriveRefusal(room);
    printf("[rstuck] other ways: fast travel to Rogueport %s%s; control %s\n", why == NULL ? "goes" : "refused: ",
           why == NULL ? "" : why, fieldFree() ? "yes (the menu, a save)" : "NO");
    fflush(stdout);
}

static int walkTo(const char* list, int seconds, int frame) {
    char room[32];
    int r;
    if (frame == 0) {
        sHeading = -1;
        sSearching = 0;
    }
    if (fieldFree() && among(list, gp->currentMapName)) {
        see("OUT");
        return 1;
    }
    if (frame > seconds * 60) {
        see("STUCK (time)");
        gPortRandoWalk->report(list);
        others();
        return 1;
    }
    if (!sSearching) {
        if (!fieldFree()) return 0;
        if (!heading(list, ++sHeading, room, sizeof(room))) {
            see("STUCK");
            others();
            return 1;
        }
        printf("[rstuck] from %s to %s on foot\n", gp->currentMapName, room);
        fflush(stdout);
        gPortRandoWalk->toRoom(room);
        sSearching = 1;
    }
    r = gPortRandoWalk->frame();
    if (r == PORT_RWALK_STUCK) {
        gPortRandoWalk->report(list);
        sSearching = 0;
    } else if (r == PORT_RWALK_THERE) {
        sSearching = 0;
        see("OUT");
        return 1;
    }
    return r == PORT_RWALK_LEG ? 2 : 0;
}

static int travel(const char* map, int frame) {
    static int sAsked;
    if (frame == 0) sAsked = 0;
    if (!sAsked) {
        const int room = portAreaRoomFind(map);
        const char* why;
        if (!fieldFree()) return 0;
        why = room < 0 ? "no such room" : portTravelRequest(portTravelFirstWay(room));
        if (why != NULL) {
            printf("[rstuck] REFUSED: fast travel from %s to %s: %s\n", gp->currentMapName, map, why);
            fflush(stdout);
            return 1;
        }
        sAsked = frame + 1;
        return 0;
    }
    if (strncmp(gp->currentMapName, map, 6) == 0 && fieldFree()) {
        see("TRAVELLED");
        return 1;
    }
    if (frame - sAsked > 7200) {
        see("STUCK (fast travel)");
        return 1;
    }
    return 0;
}

static int step(const char* args, int frame) {
    char verb[16] = "", what[256] = "";
    int seconds = 1800;
    const int n = sscanf(args, "%*s %15s %255s %d", verb, what, &seconds);
    if (strcmp(verb, "see") == 0) {
        see("see");
        return 1;
    }
    if (n < 2 || (strcmp(verb, "to") == 0 && gPortRandoWalk == NULL)) {
        printf("[rstuck] FAIL: %s\n", args);
        fflush(stdout);
        return 1;
    }
    if (strcmp(verb, "travel") == 0) return travel(what, frame);
    return walkTo(what, seconds, frame);
}

static unsigned pad(signed char* x, signed char* y) {
    *x = *y = 0;
    return sSearching ? gPortRandoWalk->pad(x, y) : 0;
}
static const char* leg(void) { return portRandoWalkReadable(gPortRandoWalk->leg()); }

static const PortRandoStuck kStuck = {step, pad, leg};
__attribute__((constructor)) static void rstuckInit(void) { gPortRandoStuck = &kStuck; }
