/* Peach's mails owed on the way back (port/include/port/owed_mail.h). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "port/owed_mail.h"
#include "port/area_maps.h"
#include "port/open_world.h"
#include "port/special_places.h"
#include "pmario_sound.h"
#include "driver/seqdrv.h"
#include "driver/swdrv.h"
#include "evt/evt_cmd.h"
#include "evt/evt_mario.h"
#include "evt/evt_party.h"
#include "evt/evt_pouch.h"
#include "evt/evt_snd.h"
#include "evt/evt_story.h"
#include "manager/evtmgr.h"
#include "manager/evtmgr_cmd.h"
#include "mario/mario.h"
#include "mario/mario_pouch.h"
#include "mario/mariost.h"

/* Each mail: the story value its room's init waits on, the value and mail it gives (each room's peach_mail), its
 * room, and the rooms of Rogueport and the sewers the walk back comes through before it (map prefixes). Read from
 * the rooms' scripts: hei_01.c, win_01.c, gor_03.c, tik_07.c, gor_00.c, gor_04.c. */
static const struct {
    int waits;
    int gives;
    int mail;
    const char* room;
    const char* before[3];
    const char* only; /* a step with no mail (mail -1): caught up only coming into this room, its first need */
} kMails[] = {
    /* chapter 1: west of x = 200 in hei_01, on the way from Petalburg to the meadows' pipe */
    {STORY_STG1_20_KOOPS_LEAVES, STORY_STG1_21_A_MAIL_FROM_PEACH, 0, "hei_01", {NULL}},
    /* chapter 2: win_01's path, out of the Great Tree */
    {STORY_STG2_26_PRAISE_FROM_THE_PUNI, STORY_STG2_27_A_MAIL_FROM_PEACH, 1, "win_01", {NULL}},
    /* chapter 3: south of z = -300 in gor_03, off the blimp at the station (gor_04) */
    {STORY_STG3_34_RETURN_TO_ROGUEPORT, STORY_STG3_35_A_MAIL_FROM_PEACH, 2, "gor_03", {"gor_04", NULL}},
    /* chapter 4: coming into tik_07 from Twilight Town's pipe (tik_08) */
    {STORY_STG4_16_LEAVING_TWILIGHT_TOWN, STORY_STG4_17_A_MAIL_FROM_PEACH, 3, "tik_07", {"tik_08", NULL}},
    /* chapter 5: on Rogueport's dock (gor_00), off Cortez's ship */
    {STORY_STG5_59_ROGUEPORT_DOCK, STORY_STG5_59_01_A_MAIL_FROM_PEACH, 4, "gor_00", {NULL}},
    /* chapter 6: east of x = -275 in gor_04, off the train */
    {STORY_STG6_56_ROGUEPORT_STATION, STORY_STG6_57_A_MAIL_FROM_PEACH, 5, "gor_04", {NULL}},
    /* chapter 2's start: the Puni's second glimpse as Mario comes into tik_04 (tik_04.c, at STORY_STG1_31); the
       Punies' meetings in tik_03 start from the value it gives (tik_03.c), so a way into tik_03 not through tik_04
       (a trip) gives it there; the glimpse is only the Puni running off */
    {STORY_STG1_31_FRANKLYS_HOUSE, STORY_STG1_32_PUNI_ENCOUNTER_2, -1, "tik_04", {NULL}, "tik_03"},
};
#define MAILS ((int)(sizeof(kMails) / sizeof(kMails[0])))

static int sMail = -1; /* the mail the scene below opens */

static int rulesOn(void) {
    const char* v = getenv("TTYD_TRAVEL_NO_RULES");
    return v == NULL || atoi(v) == 0;
}

/* (out): 1 once Mario has control in the field (the way in walked), else 0 */
static USER_FUNC(evt_owed_mail_ready) {
    (void)isFirstCall;
    evtSetValue(event, event->args[0], seqGetSeq() == SEQ_GAME && marioChkKey() ? 1 : 0);
    return EVT_RETURN_DONE;
}

/* (out): the mail to open */
static USER_FUNC(evt_owed_mail_id) {
    (void)isFirstCall;
    evtSetValue(event, event->args[0], sMail >= 0 ? sMail : 0);
    printf("[owedmail] read: mail %d\n", sMail);
    fflush(stdout);
    return EVT_RETURN_DONE;
}

/* the rooms' own mail scene, as far as it is the game's in any room: the jingle, Mario holding the letter up, the
 * mail read (the partner's lines are the mail room's own text, not loaded here) */
static EVT_BEGIN(owed_mail_evt)
    LABEL(0)
    WAIT_FRAMES(1)
    CALL(evt_owed_mail_ready, LW(0))
    IF_INT_EQUAL(LW(0), 0)
        GOTO(0)
    END_IF
    CALL(evt_mario_key_onoff, 0)
    CALL(evt_mario_normalize)
    CALL(evt_party_stop, 0)
    CALL(evt_snd_bgmoff, PSND_FADE_HOLD)
    CALL(evt_snd_bgmon, PSND_CH(1), STRING("BGM_FF_MAIL_RECEPTION1"))
    CALL(evt_mario_get_pos, 0, LW(0), LW(1), LW(2))
    CALL(evt_snd_sfxon_3d, STRING("SFX_VOICE_MARIO_FIND1_2"), LW(0), LW(1), LW(2), 0)
    WAIT_MS(1000)
    CALL(evt_mario_set_pose, STRING("M_N_9"))
    WAIT_MS(500)
    CALL(evt_mario_get_pos, 0, LW(0), LW(1), LW(2))
    CALL(evt_snd_sfxon_3d, STRING("SFX_MAIL_RECEPTION2"), LW(0), LW(1), LW(2), 0)
    CALL(evt_mario_set_pose, STRING("M_N_10"))
    WAIT_MS(500)
    CALL(evt_snd_bgmoff, PSND_FADE_OUT | PSND_CH(1))
    CALL(evt_snd_bgmon, PSND_FADE_RESUME | PSND_FADE_IN, 0)
    CALL(evt_owed_mail_id, LW(3))
    CALL(evt_pouch_open_mail, LW(3))
    CALL(evt_mario_set_pose, STRING("M_S_1"))
    CALL(evt_mario_key_onoff, 1)
    CALL(evt_party_run, 0)
    RETURN
EVT_END()

static int isBefore(int i, const char* map) {
    int k;
    for (k = 0; k < 3 && kMails[i].before[k] != NULL; k++) {
        if (strncmp(map, kMails[i].before[k], strlen(kMails[i].before[k])) == 0) {
            return 1;
        }
    }
    return 0;
}

void portOwedMailRoom(struct EventEntry* event) {
    const char* map = gp != NULL ? gp->currentMapName : NULL;
    int story, i;
    (void)event;
    if (map == NULL || pouchGetPtr() == NULL || !rulesOn() || portOpenOn() || portSpecialVisiting() >= 0) {
        return;
    }
    /* Rogueport and its sewers: every way to the pedestal comes through them */
    if (strncmp(map, "gor_", 4) != 0 && strncmp(map, "tik_", 4) != 0) {
        return;
    }
    story = swByteGet(GSW_STORY_PROGRESS);
    for (i = 0; i < MAILS; i++) {
        if (story != kMails[i].waits) {
            continue;
        }
        if (strncmp(map, kMails[i].room, 6) == 0 || isBefore(i, map) ||
            (kMails[i].only != NULL && strncmp(map, kMails[i].only, 6) != 0)) {
            return; /* (the room's own scene plays, or is still ahead) */
        }
        /* as the room's scene leaves it, before this room's init reads the story */
        swByteSet(GSW_STORY_PROGRESS, kMails[i].gives);
        if (kMails[i].mail < 0) {
            printf("[owedmail] %s: the step in %s was owed (story %d): story %d\n", map, kMails[i].room, story,
                   kMails[i].gives);
            fflush(stdout);
            return;
        }
        pouchReceiveMail(kMails[i].mail);
        sMail = kMails[i].mail;
        printf("[owedmail] %s: Peach's mail %d was owed (its room %s missed, story %d): played here, story %d\n", map,
               kMails[i].mail, kMails[i].room, story, kMails[i].gives);
        fflush(stdout);
        evtEntry(owed_mail_evt, 0, 0);
        return;
    }
}

/* Chapter 7's end, the steps a way out of the X-Naut Fortress or the sewers' teleporter house can miss (the
 * fortress's teleporter in aji_07, a mode's or a special place's way home, a pipe): each is the game's own scene, so
 * the way goes there instead, or (Frankly's lines by the door) the story is set as the scene leaves it. */
void portOwedMapChange(const char** map, const char** bero) {
    int story;
    if (map == NULL || *map == NULL || pouchGetPtr() == NULL || gp == NULL || !rulesOn() || portOpenOn() ||
        portSpecialVisiting() >= 0 || portAreaRoomFind(*map) < 0) {
        return; /* (not a room of the story's world: a title, a scene map, a mode's own) */
    }
    story = swByteGet(GSW_STORY_PROGRESS);
    if (story == STORY_STG7_25_00_1_BOWSER_POSHLEY_SANCTUM && strncmp(*map, "aji_", 4) != 0 &&
        strncmp(*map, "moo_", 4) != 0) {
        /* TEC's farewell and the last mail: TEC's room plays them as Mario comes in, any way (aji_17.c) */
        printf("[owedmail] %s: TEC's farewell was owed (story %d): to aji_17 w_bero first\n", *map, story);
        fflush(stdout);
        *map = "aji_17";
        *bero = "w_bero";
    } else if (story == STORY_STG7_25_THE_LAST_MAIL && strncmp(*map, "aji_", 4) != 0 &&
               strncmp(*map, "moo_", 4) != 0) {
        /* the hideout's explosion: the teleporter's ride at this value (aji_07.c tensou_ride, moo_04.c), which sets
         * STORY_STG7_26 and sets Mario down in the sewers' teleporter house */
        printf("[owedmail] %s: the hideout's explosion was owed (story %d): the ride by moo_04\n", *map, story);
        fflush(stdout);
        *map = "moo_04";
        *bero = NULL;
    } else if (story == STORY_STG7_26_THE_HIDEOUT_EXPLODES && strncmp(*map, "tik_00", 6) != 0) {
        /* away from the teleporter house not by its door (tik_00.c evt_door_04_close, kurihakase_event): Professor
         * Frankly's lines are missed, and the story is where they leave it, him at the pedestal */
        swByteSet(GSW_STORY_PROGRESS, STORY_STG7_50_A_WAITING_PROF_FRANKLY);
        printf("[owedmail] %s: Frankly's scene by the door was owed (story %d): story %d\n", *map, story,
               STORY_STG7_50_A_WAITING_PROF_FRANKLY);
        fflush(stdout);
    }
}
