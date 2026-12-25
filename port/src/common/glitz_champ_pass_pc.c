/* The champion's pass: the Glitz Pit's rooms open to the champion after chapter 3
 * (port/include/port/glitz_champ_pass.h). The guards' and doors' scripts are tou_04.c's, tou_09.c's and tou_11.c's
 * (TARGET_PC blocks); the terminals' check is tou.c's evt_tou_match_make_default. */
#include "port/glitz_champ_pass.h"
#include "port/discover.h"
#include "port/replay.h"
#include "port/settings.h"
#include "port/statesync.h"
#ifdef TTYD_BACKEND_AURORA
#include "port/glitz_career.h"
#include "port/modes.h"
#include "port/tr.h"
#endif
#include "driver/swdrv.h"
#include "evt/evt_story.h"
#include "manager/evtmgr_cmd.h"
#include "mario/mariost.h"
#include <stdio.h>
#include <string.h>

static int settingOn(void) {
    static int* sOn;
    if (sOn == NULL) {
        sOn = portSettingsDeclare("glitz_champ_pass", 1, 0, 1);
    }
    return sOn != NULL && *sOn != 0;
}

/* a booking, a guard's or Jolene's escort, or the title match's shut-in scenes under way: the game's own scenes */
static int sceneUnderWay(void) {
    static const int kFlags[] = {
        GSWF_TOU_MATCH_RESERVED,          GSWF_TOU_TITLE_MATCH_RESERVED,     GSWF_TOU04_GUARD_ESCORT_MINORS,
        GSWF_TOU04_GUARD_ESCORT_MAJORS,   GSWF_TOU04_GUARD_ESCORT_TITLE_ROOM, GSWF_TOU04_GUARD_ESCORT_CHAMP_ROOM,
        GSWF_TOU_GRUBBA_ESCORT_PENDING,   GSWF_TOU_JOLENE_ESCORT_1_PENDING,  GSWF_TOU_JOLENE_ESCORT_MAJORS_PENDING,
        GSWF_TOU_JOLENE_ESCORT_CHAMP_PENDING,
    };
    size_t i;
    for (i = 0; i < sizeof(kFlags) / sizeof(kFlags[0]); i++) {
        if (swGet(kFlags[i])) {
            return 1;
        }
    }
    return 0;
}

static int passOn(void) {
    int story;
    if (gp == NULL || !settingOn() || portStateSyncOn() || portReplayActive()) {
        return 0;
    }
    /* (an open-world file: Glitzville's own chapter's story, as the rooms' scripts read it: swdrv.c) */
    story = swByteGet(0);
    /* after chapter 3, Mario the champion (from the story's leaving Glitzville); not at the ending's scene in the
       major-league room */
    if (story < STORY_STG3_34_RETURN_TO_ROGUEPORT || story == STORY_STG8_END_AFTER_THE_BATTLE) {
        return 0;
    }
#ifdef TTYD_BACKEND_AURORA
    {
        const PortModeStatus* m = portModeStatus();
        if (portGlitzCareerActive() || (m != NULL && m->mode != PORT_MODE_NONE && !m->finished)) {
            return 0;
        }
    }
#endif
    return !sceneUnderWay();
}

USER_FUNC(portEvtGlitzPass) {
    (void)isFirstCall;
    evtSetValue(event, event->args[0], passOn());
    return EVT_RETURN_DONE;
}

USER_FUNC(portEvtGlitzPassLog) {
    const char* what = (const char*)evtGetValue(event, event->args[0]);
    (void)isFirstCall;
    printf("[glitzpass] %s: %s open for the champion (story %d)\n", gp != NULL ? gp->currentMapName : "?",
           what != NULL ? what : "?", swByteGet(0));
    fflush(stdout);
    portDiscoverUsed("champ_pass");
    return EVT_RETURN_DONE;
}

USER_FUNC(portEvtGlitzPassTerminal) {
    const int rank = (int)evtGetValue(event, event->args[0]);
    const int room = (int)evtGetValue(event, event->args[1]);
    /* the game's own room for Mario's rank (tou_04.c's doors): the champion's room at 0, the majors' to 10 */
    const int own = rank <= 0 ? 2 : rank <= 10 ? 1 : 0;
    int say = 0;
    (void)isFirstCall;
    if (passOn()) {
        if (swGet(GSWF_TOU_LEFT_AS_CHAMPION) && !swGet(GSWF_TOU_REENTERED_LEAGUE)) {
            say = 3; /* (his rank was reset as he left: a fighter again only once Jolene has signed him up) */
        } else if (room != own) {
            say = room == 0 && own == 1 ? 1 : 2;
        }
    }
    if (say != 0) {
        printf("[glitzpass] terminal: rank %d in room %d (own %d): not booked here (%d)\n", rank, room, own, say);
        fflush(stdout);
    }
    evtSetValue(event, event->args[2], say);
    return EVT_RETURN_DONE;
}

static const char* trGame(const char* english) {
#ifdef TTYD_BACKEND_AURORA
    return portTrGame(english);
#else
    return english; /* the headless build has no translations */
#endif
}

const char* portGlitzPassMsg(const char* tag) {
    if (tag == NULL || strncmp(tag, "pc_gcp_", 7) != 0) {
        return NULL;
    }
    /* the terminals' announcer, in the game's own manner (stg3_tou_104_01_1) */
    if (strcmp(tag, "pc_gcp_term_league") == 0) {
        return trGame("<housou>\nThis terminal is not for your\nleague.<wait 250> Please use the one\nin your own "
                      "locker room.\n<k>");
    }
    if (strcmp(tag, "pc_gcp_term_signup") == 0) {
        return trGame("<housou>\nYou are not signed up as a\nfighter.<wait 250> Please see Ms. Jolene\nin her office "
                      "first.\n<k>");
    }
    return NULL;
}
