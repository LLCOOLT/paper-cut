/* The story's one-way stretches (port/include/port/story_line.h). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "port/ap_native.h"
#include "port/area_maps.h"
#include "port/fast_travel.h"
#include "port/mod_host.h"
#include "port/mode_leave.h"
#include "port/modes.h"
#include "port/open_world.h"
#include "port/playmodes.h"
#include "port/postgame_extra.h"
#include "port/replay.h"
#include "port/screening.h"
#include "port/special_places.h"
#include "port/statesync.h"
#include "port/story_line.h"
#include "port/story_line_rule.h"
#include "port/superluigi_lang.h" /* portSlSetMessage */
#include "port/tr.h"
#include "driver/itemdrv.h"
#include "driver/seqdrv.h"
#include "driver/swdrv.h"
#include "evt/evt_cmd.h"
#include "evt/evt_item.h"
#include "evt/evt_mario.h"
#include "evt/evt_mobj.h"
#include "evt/evt_msg.h"
#include "evt/evt_story.h"
#include "manager/evtmgr.h"
#include "manager/evtmgr_cmd.h"
#include "mario/mario.h"
#include "mario/mario_pouch.h"
#include "mario/mariost.h"

void portCoopNotice(const char* english); /* second_player_pc.c */
const char* portApRunSeed(void);          /* port/archipelago/ttyd_ap.h: the randomizer's seed file, "" none */

static int story(void) {
    return swByteGet(GSW_STORY_PROGRESS);
}

/* a file's own story played by Mario: not the open world, a special place's visit or a screening */
static int ours(void) {
    return gp != NULL && pouchGetPtr() != NULL && !portOpenOn() && portSpecialVisiting() < 0 &&
           portScreeningActive() < 0;
}

static int in(const char* map, const char* area) {
    return map != NULL && strncmp(map, area, strlen(area)) == 0;
}

/* --- chapter 6's train --------------------------------------------------------------------------------------- */

/* the game's own ways this file has open */
static PortStoryWays fileWays(void) {
    PortStoryWays w;
    w.keelhaulPipe = swGet(GSWF_TIK17_PIPE_MUJ_OPEN) != 0;
    w.poshleyPipe = swGet(GSWF_TIK17_PIPE_PIK_OPEN) != 0;
    w.moonDoor = swGet(GSWF_TIK00_STG7_DOOR_OPENED) != 0;
    w.moonHome = swGet(GSWF_TIK00_TELEPORTER_ARRIVAL) != 0 || swGet(GSWF_TIK00_TELEPORT_RETURN_COMMENT) != 0;
    return w;
}

void portStoryLineMapChange(const char** map, const char** bero, int byGame) {
    static char sTo[16]; /* (seqSetSeq keeps its own copy) */
    const char* from = gp != NULL ? gp->currentMapName : NULL;
    const char* to = map != NULL ? *map : NULL;
    PortStoryWays ways;
    int s;
    if (!byGame || to == NULL || from == NULL || !ours()) {
        return;
    }
    s = story();
    ways = fileWays();
    switch (portStoryRuleChange(s, from, to, bero != NULL ? *bero : NULL, &ways)) {
        case PORT_STORY_CHANGE_TRAIN:
            portStoryRuleTrain(s, sTo, (int)sizeof(sTo), bero);
            break;
        case PORT_STORY_CHANGE_CAR_B:
            snprintf(sTo, sizeof(sTo), "%.7sb", to);
            if (strcmp(portAreaRoomMapName(sTo, sTo, (int)sizeof(sTo)), "") == 0) {
                return; /* (a car with one part: the baggage car) */
            }
            break;
        default:
            return;
    }
    if (strcmp(sTo, to) == 0) {
        return;
    }
    printf("[storyline] %s to %s at story %d: %s %s instead\n", from, to, s, sTo,
           bero != NULL && *bero != NULL ? *bero : "-");
    fflush(stdout);
    *map = sTo;
}

int portStoryLineKeeps(int value) {
#ifdef TTYD_BACKEND_AURORA
    /* (only in the field: a new game or another file loaded sets its own story) */
    if (value >= gp->gsw0 || portChapterActive() == 0 || portReplayActive() || seqGetSeq() != SEQ_GAME ||
        !portStoryRuleReplayKeeps(gp->gsw0, value, gp->currentMapName)) {
        return 0;
    }
    printf("[storyline] chapter played again: story %d kept (not %d: a step taken late, %s)\n", (int)gp->gsw0, value,
           gp->currentMapName);
    fflush(stdout);
    return 1;
#else
    (void)value;
    return 0;
#endif
}

/* --- the Ultra Boots a file went past -------------------------------------------------------------------------- */

/* eki_05's own chest and its giving, without the story step (the story is past it, never put back) */
static EVT_BEGIN(boots_get)
    CALL(evt_mario_key_onoff, 0)
    CALL(evt_mobj_get_position, STRING("tbox"), LW(0), LW(1), LW(2))
    CALL(evt_item_entry, STRING("boots"), ITEM_ULTRA_BOOTS, LW(0), LW(1), LW(2), ITEM_ENTRY_FIXED_NO_TOUCH, -1, 0)
    CALL(evt_mobj_wait_animation_end, STRING("tbox"))
    CALL(evt_item_get_important_item, STRING("boots"))
    CALL(evt_item_get_item, STRING("boots"))
    CALL(evt_item_get_item_end_wait, STRING("boots"))
    CALL(evt_mario_key_onoff, 1)
    RETURN
EVT_END()

static EVT_BEGIN(boots_chest)
    CALL(evt_mobj_itembox, STRING("tbox"), -85, 295, 0, 1, 0, PTR(boots_get), GSWF(GSWF_EKI05_ULTRA_BOOTS_CHEST_OPENED))
    RETURN
EVT_END()

void portStoryLineRoom(void) {
    /* the room makes the chest only before its step (eki_05.c); opening it is what sets that step, so a later story
       with the chest unopened went past it. (A randomizer's places are its own.) */
    if (!ours() || !in(gp->currentMapName, "eki_05") || story() < STORY_STG6_36_SPRING_JUMP ||
        swGet(GSWF_EKI05_ULTRA_BOOTS_CHEST_OPENED) || pouchCheckItem(ITEM_ULTRA_BOOTS) != 0 || portApSessionOn() ||
        portApRunSeed()[0] != '\0') {
        return;
    }
    printf("[storyline] eki_05: the Ultra Boots were passed by (story %d): their chest set again\n", story());
    fflush(stdout);
    evtEntry(boots_chest, 0, 0);
}

/* --- the way back in ------------------------------------------------------------------------------------------- */

static void setMessage(const char* tag, const char* text) {
#ifdef PORT_MODS
    portModsSetMessage(tag, text);
#else
    portSlSetMessage(tag, text);
#endif
}

static int sGo;      /* the way back asked for: taken on the first free frame */
static int sAsking;  /* the question is up */

static USER_FUNC(evt_sl_answer) {
    const int row = evtGetValue(event, event->args[0]);
    (void)isFirstCall;
    sAsking = 0;
    sGo = row == 0;
    printf("[storyline] asked back: %s\n", sGo ? "yes" : "no");
    fflush(stdout);
    return EVT_RETURN_DONE;
}

static EVT_BEGIN(ask_back)
    CALL(evt_mario_key_onoff, 0)
    CALL(evt_msg_print, 0, STRING("pc_sl_ask"), 0, 0)
    CALL(evt_msg_select, 0, STRING("pc_sl_rows"))
    CALL(evt_msg_continue)
    CALL(evt_sl_answer, LW(0))
    CALL(evt_mario_key_onoff, 1)
    RETURN
EVT_END()

static void goBack(const PortStoryStretch* t) {
    static char sMap[16];
    const char* bero = t->bero;
    if (t->map != NULL) {
        snprintf(sMap, sizeof(sMap), "%s", t->map);
    } else {
        portStoryRuleTrain(story(), sMap, (int)sizeof(sMap), &bero);
    }
    printf("[storyline] back from %s to %s %s (story %d)\n", gp->currentMapName, sMap, bero, story());
    fflush(stdout);
    portAreaMapsJumped();
    marioStSystemLevel(0);
    seqSetSeq(SEQ_MAP_CHANGE, sMap, bero);
}

void portStoryLineFrame(void) {
    static char sArea[4]; /* the area last asked in: once each time Mario comes into one */
    static int sFree;
    const PortStoryStretch* t;
    PortStoryWays ways;
    int rule;
    char text[200];
    if (gp == NULL || seqGetSeq() != SEQ_GAME) {
        sFree = 0;
        if (gp == NULL || seqGetSeq() == SEQ_TITLE || seqGetSeq() == SEQ_LOAD) {
            sArea[0] = '\0';
            sAsking = sGo = 0;
        }
        return;
    }
    if (strncmp(sArea, gp->currentMapName, 3) != 0) {
        sArea[0] = '\0';
    }
    if (gp->inBattle || seqCheckSeq() || marioStGetSystemLevel() != 0 || !marioChkKey() || !marioChkCtrl() ||
        marioGetPtr() == NULL || marioGetPtr()->characterId != 0) {
        sFree = 0;
        return;
    }
    if (++sFree < 30 || sAsking || !ours()) {
        return;
    }
    ways = fileWays();
    rule = portStoryRule(story(), gp->currentMapName, &ways, &t);
    if (rule == PORT_STORY_LEAVE) {
        return;
    }
    if (portReplayActive() || portStateSyncOn() || portTravelPending() || portAreaRoomFind(gp->currentMapName) < 0) {
        sGo = 0;
        return;
    }
#ifdef TTYD_BACKEND_AURORA
    if (portModeLending() != 0 || portModeLeaveName() != NULL) {
        return; /* (a mode's own rooms and its trip) */
    }
#endif
    if (sGo || rule == PORT_STORY_THROW) {
        /* (in Poshley Heights too early nothing is Mario's to do, and its notice would end the chapter here) */
        if (!sGo) {
            portCoopNotice(t->ask);
        }
        sGo = 0;
        goBack(t);
        return;
    }
    if (sArea[0] != '\0' || portTravelOn()) {
        return; /* (asked here already; fast travel on: he came by it and goes back by it) */
    }
    snprintf(sArea, sizeof(sArea), "%.3s", gp->currentMapName);
#ifdef PORT_MODS
    snprintf(text, sizeof(text), "%s<o>", portGameLayout(portTrMessage(t->ask), 30, 3));
#else
    snprintf(text, sizeof(text), "%s<o>", portTrMessage(t->ask));
#endif
    setMessage("pc_sl_ask", text);
    snprintf(text, sizeof(text), "<select 0 1 200 70>\n%s\n%s", portTrMessage("Yes"), portTrMessage("No"));
    setMessage("pc_sl_rows", text);
    printf("[storyline] asked back in %s (story %d)\n", gp->currentMapName, story());
    fflush(stdout);
    if (evtEntry(ask_back, 10, 0) != NULL) {
        sAsking = 1;
    }
}
