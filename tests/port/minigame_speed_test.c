/* The minigames' speeds slow the minigame alone (port/include/port/minigame_assist.h): Bowser's stages, not his castle's
 * rooms, and Peach's dance from its start to its last step, as the room's own script marks it (minigame_speed_dance.c) */
#include "port/minigame_assist.h"
#include "driver/seqdrv.h"
#include "manager/evtmgr_cmd.h"
#include "mario/mariost.h"

#include <stdio.h>

static GlobalWork sGame;
GlobalWork* gp = &sGame;
static int sSpeed = 1; /* (a choice other than 100 %) */
static SequenceType sSeq = SEQ_GAME;

void danceWalk(void (*seen)(int which));

SequenceType seqGetSeq(void) { return sSeq; }
int* portSettingsDeclare(const char* key, int def, int min, int max) {
    (void)key;
    (void)def;
    (void)min;
    (void)max;
    return &sSpeed;
}
int portStateSyncOn(void) { return 0; }
EvtWord evtGetValue(EventEntry* event, EvtWord index) { /* (the dance's cue: -1 its start, else a prompt's button) */
    (void)event;
    return index == -1 ? -1 : 1;
}
int portStateSyncLinked(void) { return 0; }

static int slowed(const char* map) {
    snprintf((char*)sGame.currentMapName, sizeof(sGame.currentMapName), "%s", map);
    return portMinigameSpeedPct() < 100;
}

static int sFailed;

static void check(int ok, const char* what) {
    if (!ok) {
        printf("minigame_speed_test: FAILED: %s\n", what);
        sFailed++;
    }
}

static int sPrompts, sEnds, sAgain;

static void danceStep(int which) {
    const int slow = slowed("aji_17");
    if (which == 'p') {
        sPrompts++;
        check(slow, "the dance: slowed before its first prompt");
    } else if (which == 'e') {
        sEnds++;
        check(!slow, "the dance: its music's end at the game's speed");
    } else {
        sAgain++;
        check(!slow, "the dance: TEC's results at the game's speed");
    }
}

int main(int argc, char** argv) {
    static const struct {
        const char* map;
        int slow;
    } kRooms[] = {{"kpa_00", 0}, {"kpa_01", 0}, {"kpa_02", 1}, {"kpa_04", 1}, {"kpa_06", 1},
                  {"kpa_07", 0}, {"yuu_00", 1}, {"gor_01", 0}, {"aji_17", 0}};
    unsigned i;
    (void)argc;
    (void)argv;
    for (i = 0; i < sizeof(kRooms) / sizeof(kRooms[0]); i++) {
        if (slowed(kRooms[i].map) != kRooms[i].slow) {
            printf("minigame_speed_test: FAILED: %s should %sbe slowed\n", kRooms[i].map, kRooms[i].slow ? "" : "not ");
            sFailed++;
        }
    }
    /* the waltz, and again as TEC asks for it (the script's jump back to its start) */
    danceWalk(danceStep);
    danceWalk(danceStep);
    check(sPrompts == 2 && sEnds == 2 && sAgain == 2, "the dance: its script has its prompt, its end and its retry");
    /* left for the title in mid-dance, and a save made in this very room loaded: the map's name never changed */
    portMinigameMark(PORT_MINIGAME_DANCE);
    check(slowed("aji_17") && slowed("aji_17"), "the dance is slowed");
    sSeq = SEQ_TITLE;
    (void)slowed("aji_17");
    sSeq = SEQ_GAME;
    check(!slowed("aji_17"), "the dance is over once the title has come up");
    printf(sFailed ? "minigame_speed_test: %d FAILED\n" : "minigame_speed_test: ok\n", sFailed);
    return sFailed != 0;
}
