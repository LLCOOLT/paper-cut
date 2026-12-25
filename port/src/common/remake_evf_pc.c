/* The remake look's event screen filters (port/include/port/remake_evf.h): the game's side. The script commands and
 * the envdrv.c / eff_starstone.c hooks hand their moment to the core (port/settings/features/room_eventfilter.cpp),
 * which does nothing while the deferred path is off. None of them waits: the GameCube's timing is kept. */
#include "port/remake_evf.h"
#include "../../settings/hd/remake_3d_api/sublight_finale.h"

#include "driver/camdrv.h"
#include "evt/evt_cmd.h"
#include "manager/evtmgr_cmd.h"
#include "driver/animdrv.h"
#include "driver/npcdrv.h"
#include "mario/mario.h"
#include "port/anim_pc.h"
#include "port/luigi.h"
#include "port/practice.h"
#include "port/remake_3d.h"
#include "port/remake_charmove.h"
#include "port/remake_look.h"
#include "port/remake_movie.h"
#include "port/remake_names.h"
#include "port/remake_sfx.h"
#include "port/remake_theatre.h"
#include "port/replay.h"
#include "port/scene_skip.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "mario/mariost.h"
#include <dolphin/gx.h>

unsigned portRemakeEvfRetrace(void) {
    return gp != NULL ? (unsigned)gp->retraceCount : 0u;
}

int portEvtRemakeEvfStarWhite(struct EventEntry* event, int isFirstCall) {
    EvtWord* args = event->args;
    (void)isFirstCall;
    if (evtGetValue(event, args[0]) != 0) {
        portRemake3dFinaleMark(PORT_FINALE_STARS); /* (the same moment: the lamps come up with the stars) */
    }
    portRemakeEvfCmd(evtGetValue(event, args[0]) != 0 ? PORT_EVF_STAR_WHITE_ON : PORT_EVF_STAR_WHITE_OFF, 0.0f, 0.0f,
                     0.0f);
    return EVT_RETURN_DONE;
}

int portEvtRemakeFinale(struct EventEntry* event, int isFirstCall) {
    (void)isFirstCall;
    portRemake3dFinaleMark(evtGetValue(event, event->args[0]));
    return EVT_RETURN_DONE;
}

/* The photograph's pose of Mario (name NULL) or an NPC: the remake's own, by its key, in a string of that figure's own
 * (its pointer tells animdrv.c which GameCube animation stands under it). NULL: no such pose, or not the remake's
 * figure */
static const char* photoPose(int who, const char* name) {
    static char* sPose[4];
    const char* clip = rtNameOf("#h84317af4afa70db8");
    const char* under = "M_S_1";
    AnimationPoseData* pd;
    int poseId;
    if (name == NULL) {
        poseId = marioGetPtr()->paperAnimGroupId[marioAnimeId()];
    } else {
        NpcEntry* npc = npcNameToPtr_NoAssert(name);
        if (npc == NULL || npc->tribe == NULL || npc->tribe->stayAnim == NULL) {
            return NULL;
        }
        poseId = npc->poseId;
        under = npc->tribe->stayAnim;
    }
    pd = animPoseGetAnimBaseDataPtr(poseId);
    if (clip == NULL || clip[0] == '#' || clip[0] == '\0' || pd == NULL || pd->fileName == NULL ||
        portRemake3dCharKind(pd->fileName, under) != 1) {
        return NULL;
    }
    if (sPose[who] == NULL && (sPose[who] = malloc(strlen(clip) + 1)) != NULL) {
        strcpy(sPose[who], clip);
    }
    if (sPose[who] != NULL) {
        portAnimRemakeOnlyAdd(sPose[who], under);
    }
    return sPose[who];
}

int portEvtRemakePhotoShutter(struct EventEntry* event, int isFirstCall) {
    (void)event;
    (void)isFirstCall;
    if (portRemakeSfxActive()) { /* (the GameCube game has no camera: without the remake's sounds, silent) */
        const char* name = rtNameOf("#h1432b1b8d5364f99");
        if (name != NULL && name[0] != '#' && portRemakeSfxHas(name)) {
            portRemakeUiSfx("#h1432b1b8d5364f99", 0x20005);
        }
    }
    return EVT_RETURN_DONE;
}

int portEvtRemakePhoto(struct EventEntry* event, int isFirstCall) {
    static int off = -1;
    int show, i;
    (void)isFirstCall;
    if (off < 0) {
        /* off for now, the film straight away as before: a board of the room stands between this shot and the four and
           covers the picture's lower third (a near plane at 150 didn't take it away). =1: shown */
        const char* e = getenv("TTYD_REMAKE_PHOTO");
        off = e == NULL || e[0] != '1';
    }
    show = !off && portRemakeEvfDraws() && portRemake3dRoomActive() && portRemakeModelsOn() &&
           portRemakeLookPart(PORT_RM_PEOPLE) && portRemakeMovieAvailable("ending") && portPlayAs() == 0 &&
           portTimerState() != PORT_TIMER_RUNNING && !portReplayActive() && !portSceneSkipUndrawn();
    for (i = 0; i < 4 && show; i++) {
        const char* pose = photoPose(i, i == 0 ? NULL : (const char*)evtGetValue(event, event->args[i]));
        evtSetValue(event, event->args[4 + i], (EvtWord)pose);
        show = pose != NULL;
    }
    if (show) {
        printf("[remake] the ending's photograph: shown\n");
        fflush(stdout);
    }
    evtSetValue(event, event->args[0], show);
    return EVT_RETURN_DONE;
}

int portEvtRemakeSepia(struct EventEntry* event, int isFirstCall) {
    (void)isFirstCall;
    portRemakeEvfCmd(PORT_EVF_SEPIA, evtGetValue(event, event->args[0]) != 0 ? 1.0f : 0.0f, 0.0f, 0.0f);
    return EVT_RETURN_DONE;
}

int portEvtRemakeEvfBattleBlur(struct EventEntry* event, int isFirstCall) {
    (void)event;
    (void)isFirstCall;
    /* (#hc5c055889b650db7's defaults, as every pilot caller passes them) */
    portRemakeEvfCmd(PORT_EVF_BATTLE_BLUR, 0.5f, 0.5f, 0.7f);
    return EVT_RETURN_DONE;
}

int portEvtRemakeEvfBlurPulse(struct EventEntry* event, int isFirstCall) {
    (void)event;
    (void)isFirstCall;
    portRemakeEvfCmd(PORT_EVF_BLUR_PULSE, 0.0f, 0.0f, 0.0f);
    return EVT_RETURN_DONE;
}

int portEvtRemakeEvfFeedback(struct EventEntry* event, int isFirstCall) {
    EvtWord* args = event->args;
    (void)isFirstCall;
    if (gp != NULL && !gp->inBattle) {
        portRemakeEvfCmd(PORT_EVF_FEEDBACK_ON, (float)evtGetValue(event, args[0]),
                         evtGetValue(event, args[1]) != 0 ? 1.0f : 0.0f, 0.0f);
    }
    return EVT_RETURN_DONE;
}

void portRemakeEvfEnvBlurOn(int type, int msec) {
    /* (the field's only: a battle's stage has no remake room frame) */
    if (gp != NULL && !gp->inBattle) {
        portRemakeEvfCmd(PORT_EVF_FEEDBACK_ON, (float)msec, type != 0 ? 1.0f : 0.0f, 0.0f);
    }
}

void portRemakeEvfEnvBlurOff(void) {
    if (gp != NULL && !gp->inBattle) {
        portRemakeEvfCmd(PORT_EVF_FEEDBACK_OFF, 0.0f, 0.0f, 0.0f);
    }
}

int portRemakeEvfEnvBlurOwns(void) {
    return gp != NULL && !gp->inBattle && portRemakeEvfFeedbackOwns();
}

void portRemakeEvfReset(void) {
    portRemakeEvfCmd(PORT_EVF_RESET, 0.0f, 0.0f, 0.0f);
}

static int sStarMarking;

int portRemakeEvfStarstoneMarkBegin(void) {
    if (!portRemakeEvfMarkWanted(PORT_EVF_MARK_STARSTONE)) {
        return 0;
    }
    /* (the 3D cameras draw with alpha writes off: on for the mark, put back after, as the room light's marks) */
    GXSetAlphaUpdate(GX_TRUE);
    GXSetDstAlpha(GX_ENABLE, portRemakeEvfMaskAlpha());
    sStarMarking = 1;
    return 1;
}

void portRemakeEvfStarstoneMarkEnd(void) {
    int cam;
    if (!sStarMarking) {
        return;
    }
    sStarMarking = 0;
    GXSetDstAlpha(GX_DISABLE, 0);
    cam = camGetCurNo();
    GXSetAlphaUpdate(cam == CAMERA_3D || cam == CAMERA_3D_EFFECTA || cam == CAMERA_3D_EFFECTB ? GX_FALSE : GX_TRUE);
}
