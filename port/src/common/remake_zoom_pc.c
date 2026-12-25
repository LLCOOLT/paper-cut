/* The remake look's zoom of the paper moves (port/include/port/remake_zoom.h). How far and how fast is the GameCube's:
 * its own live zoom (camZoomWeight, camZoom), which the moves drive as ever. The boat and paper-thin, which have none
 * there, get the tube's and the first hammer level's. What differs is the picture: it closes in on Mario inside what was
 * shown, and less where he stands large already (remake_zoom_math.h). */
#include "port/remake_zoom.h"
#include "port/remake_zoom_math.h"
#include "port/coop_camera.h"
#include "port/remake_3d.h"
#include "port/remake_roadcam.h"
#include "port/spectate.h"
#include "port/split_screen.h"
#include "port/p2_window.h"
#include "port/statesync.h"
#include "port/view.h"
#include "port/widescreen.h"
#include "driver/camdrv.h"
#include "mario/mario.h"
#include "mario/mariost.h"
#include "system.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FRAMES_MAX 3.5f /* a hitch counts as this many frames at most */
#define BODY 40.0f      /* Mario's height, and the point the zoom closes in on: the GameCube's (camZoomOfs) */
/* the moves without a zoom of their own on the GameCube: weight, zoom, and the weight's step a frame */
#define BOAT_WEIGHT 0.4f /* the tube's (mot_roll.c) */
#define BOAT_ZOOM 2.0f
#define THIN_WEIGHT 0.2f /* the hammer's first level (mot_hammer.c) */
#define THIN_ZOOM 1.5f
#define OWN_STEP 0.01f

static struct {
    float own, ownZoom; /* the boat's or paper-thin's weight now, and its zoom */
    float y;            /* the height closed in on, following Mario's */
    int haveY;
    ZoomWindow road;    /* the road view's own window, last worked out */
    ZoomWindow shown;   /* this frame's */
    ZoomWindow held;    /* as a script's shot began */
    int inShot;
    s64 shotStart;
    s64 time;
    int haveTime;
} Z;

static const ZoomWindow kWhole = {0.0f, 0.0f, 1.0f};

/* A camera whose driver is held (camCtrlOff) keeps last frame's projection, the zoom in it: it is taken out again */
static struct {
    int on;
    Mtx44 plain, zoomed;
} sKept[CAMERA_MAX];

static int zoomOn(void) {
    static int on = -1;
    if (on < 0) {
        const char* v = getenv("TTYD_REMAKE_ZOOM");
        on = v == NULL || v[0] != '0';
    }
    return on;
}

static int zoomLog(void) {
    static int on = -1;
    if (on < 0) {
        const char* v = getenv("TTYD_CAM_FRAMELOG");
        on = v != NULL && v[0] == '1';
    }
    return on;
}

void portRemakeZoomReset(int visit) {
    Z.haveY = 0;
    if (visit) {
        memset(&Z, 0, sizeof(Z));
        Z.road = Z.shown = Z.held = kWhole;
    }
}

/* the boat's and paper-thin's zoom, from Mario's motion and its step (mot_ship.c, mot_slit.c) */
static void ownZoom(float frames) {
    const MarioWork* m = marioGetPtr();
    const int sub = (int)m->currSubMotionId;
    float goal = 0.0f;
    if (m->trigFlags & MARIO_TRIG_FLAG_IS_STARTING_NEW_MOTION) {
        return; /* (chosen, not begun: the step is the last motion's) */
    }
    if (m->currMotionId == MARIO_MOTION_SHIP && !(m->trigFlags & MARIO_TRIG_FLAG_SHIP_PLANE_EVT_ON) &&
        (sub <= 11 || (sub >= 50 && Z.own > 0.0f && Z.ownZoom == BOAT_ZOOM && m->baseSpeed == 0.0f))) {
        goal = BOAT_WEIGHT; /* 0-11 into the boat and onto the water; 50 and 52 afloat: until it first sails */
        Z.ownZoom = BOAT_ZOOM;
    } else if (m->currMotionId == MARIO_MOTION_SLIT && m->slitState >= 0x50 && m->slitState <= 0x5e) {
        goal = THIN_WEIGHT; /* through bars or a crack in the floor */
        Z.ownZoom = THIN_ZOOM;
    }
    if (Z.own < goal) {
        Z.own = fminf(Z.own + OWN_STEP * frames, goal);
    } else {
        Z.own = fmaxf(Z.own - OWN_STEP * frames, goal);
    }
}

/* the picture isn't Mario's alone: two views of it, or somebody else's place in the room */
static int othersView(void) {
    return portSplitScreenActive() || portP2WindowActive() || portViewEditorActive() || portSpectateFollowed() != 1 ||
           (portCoopCameraFit() && portStateSyncCoopGuest());
}

/* how much the frame squeezes the game's x (widescreen_aurora.c's scale for the 3D camera, without mirror mode's
 * minus) */
static float wideScale(const CameraEntry* cam) {
    return portWidescreenWide() ? cam->aspect / portWidescreenAspect() : 1.0f;
}

/* a point in the picture as it is without the zoom: 0 behind the eye */
static int onScreen(const CameraEntry* cam, float x, float y, float z, float wide, float* sx, float* sy) {
    const float vx = cam->view[0][0] * x + cam->view[0][1] * y + cam->view[0][2] * z + cam->view[0][3];
    const float vy = cam->view[1][0] * x + cam->view[1][1] * y + cam->view[1][2] * z + cam->view[1][3];
    const float vz = cam->view[2][0] * x + cam->view[2][1] * y + cam->view[2][2] * z + cam->view[2][3];
    if (vz > -1.0f) {
        return 0;
    }
    *sx = cam->projection[0][0] * wide * vx / -vz;
    *sy = cam->projection[1][1] * vy / -vz;
    return 1;
}

static void apply(int cameraId, CameraEntry* cam) {
    if (cam->projType != GX_PERSPECTIVE || Z.shown.half > 0.9999f) {
        return;
    }
    memcpy(sKept[cameraId].plain, cam->projection, sizeof(Mtx44));
    zoomProjection(cam->projection, Z.shown, wideScale(cam));
    memcpy(sKept[cameraId].zoomed, cam->projection, sizeof(Mtx44));
    sKept[cameraId].on = 1;
}

int portRemakeZoomView(const CameraEntry* cam, float (*view)[4], float (*out)[4]) {
    static const int kIds[] = {CAMERA_3D, CAMERA_3D_EFFECTA, CAMERA_3D_EFFECTB};
    int i;
    for (i = 0; i < 3; i++) {
        if (sKept[kIds[i]].on && cam == camGetPtr((CameraId)kIds[i])) {
            zoomView(sKept[kIds[i]].plain, sKept[kIds[i]].zoomed, view, out);
            return 1;
        }
    }
    if (out != view) {
        memcpy(out, view, sizeof(Mtx));
    }
    return 0;
}

int portRemakeZoomCamera(int cameraId) {
    CameraEntry* cam = camGetPtr((CameraId)cameraId);
    const MarioWork* mario = marioGetPtr();
    float frames = 1.0f, share, wide, fx, fy, hx, hy;
    if (cameraId != CAMERA_3D && cameraId != CAMERA_3D_EFFECTA && cameraId != CAMERA_3D_EFFECTB) {
        return 0;
    }
    if (sKept[cameraId].on) {
        sKept[cameraId].on = 0;
        if (memcmp(cam->projection, sKept[cameraId].zoomed, sizeof(Mtx44)) == 0) {
            memcpy(cam->projection, sKept[cameraId].plain, sizeof(Mtx44));
        }
    }
    if (cameraId != CAMERA_3D) {
        if (Z.haveTime) {
            apply(cameraId, cam);
        }
        return 0;
    }
    if (!zoomOn() || gp->inBattle || cam->mode != 1 || !(cam->flags & CAM_FLAG_ROAD_LOADED) || !portRemakeRoadOn() ||
        !portRemakeMapsChosen() || !portRemakeRoadActive()) {
        if (Z.haveTime) {
            portRemakeZoomReset(1);
        }
        return 0;
    }
    if (Z.haveTime) {
        frames = getV60FPS(1.0f, Z.time, gp->renderFieldTime);
        frames = frames < 0.0f ? 0.0f : frames > FRAMES_MAX ? FRAMES_MAX : frames;
    } else {
        portRemakeZoomReset(1);
    }
    Z.time = gp->renderFieldTime;
    Z.haveTime = 1;
    ownZoom(frames);
    if (othersView() || cam->projType != GX_PERSPECTIVE) {
        Z.road = Z.shown = Z.held = kWhole;
        Z.haveY = 0;
        return 1;
    }
    wide = wideScale(cam);
    if (onScreen(cam, mario->position.x, mario->position.y, mario->position.z, wide, &fx, &fy) &&
        onScreen(cam, mario->position.x, mario->position.y + BODY, mario->position.z, wide, &hx, &hy)) {
        const float scale = fmaxf(zoomScale(mario->camZoomWeight, mario->camZoom), zoomScale(Z.own, Z.ownZoom));
        /* (all the time, so that nothing jumps as a zoom begins) */
        Z.y = Z.haveY ? Z.y + (hy - Z.y) * (1.0f - powf(1.0f - ZOOM_FOLLOW, frames)) : hy;
        Z.haveY = 1;
        Z.road = zoomWindow(zoomHeld(scale, 0.5f * (hy - fy)), hx, Z.y);
    }
    /* a script's shot has no zoom: what was shown as it began goes with the last view's share, and the road's own comes
     * back with the road's (camdrv.c's cam3dMain: the same share) */
    share = intplGetValue(cam->curveA, 0.0f, 1.0f, (s32)(100000.0f * (1.0f - cam->progressA)), 100000);
    share = share < 0.0f ? 0.0f : share > 1.0f ? 1.0f : share;
    if (cam->stateA == 3) {
        if (!Z.inShot || Z.shotStart != cam->startTimeA) {
            Z.inShot = 1;
            Z.shotStart = cam->startTimeA;
            Z.held = Z.shown;
        }
        Z.shown = zoomBlend(Z.held, share);
    } else {
        Z.inShot = 0;
        Z.shown = zoomBlend(Z.road, share);
    }
    if (zoomLog() && Z.shown.half < 0.9999f) {
        printf("[rcamzoom] motion %d weight %.4f own %.4f share %.3f window %.4f %.4f scale %.4f\n", (int)mario->currMotionId,
               mario->camZoomWeight, Z.own, share, Z.shown.x, Z.shown.y, 1.0f / Z.shown.half);
    }
    apply(cameraId, cam);
    return 1;
}
