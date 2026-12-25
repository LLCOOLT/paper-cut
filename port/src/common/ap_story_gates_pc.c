/* Archipelago: the game's own story gates that keep out a place the TTYD apworld counts as open
 * (port/include/port/ap_story_gates.h). */
#include "port/ap_story_gates.h"
#include "port/ap_native.h"
#include "port/open_world.h"
#include "evt/evt_cmd.h"
#include "evt/evt_story.h"
#include "manager/evtmgr_cmd.h"
#include "mario/mariost.h"
#include <stdio.h>

/* an Archipelago play: a session's game side built in, or an Archipelago file's open world */
static int apPlay(void) {
    return portApNativeOn() || portOpenApFile();
}

USER_FUNC(portEvtApOfficeOpen) {
    /* (an open-world file: chapter 3's own story, as the guard's room reads it; gsw0 is Rogueport's there) */
    const int story = gp == NULL ? 0 : portOpenOn() ? portOpenStoryNow(3) : (int)gp->gsw0;
    /* after the first fight (the apworld's "found in his office after your first battle") up to the new champion's
       scenes (the air duct, Grubba's plans: the story's own, which opens the office again itself) */
    /* (not between the locked room and Rawk Hawk: leaving the office cancels the booked title match, and booking it again
       would lead back to the locked room for good; open_world_pc.c's titleFrame lets files out that are there) */
    const int open = apPlay() && story > STORY_STG3_06_1ST_MATCH && story < STORY_STG3_30_NEW_CHAMPION &&
                     story != STORY_STG3_21_1ST_MATCH_WITH_RAWK_HAWK;
    (void)isFirstCall;
    if (open) {
        printf("[ap] Grubba's office: open for the Archipelago play (story %d)\n", story);
        fflush(stdout);
    }
    evtSetValue(event, event->args[0], open);
    return EVT_RETURN_DONE;
}
