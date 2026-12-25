/* Remake cameras, the field camera's follow (port/include/port/remake_roadcam.h): in a room drawn as the Switch
 * remake's, the eye, look-at point and field of view the GameCube road hands the camera driver are worked out from
 * the remake's own camera road (map/field/<room>.cam.zst, read by port/remake_cam.h from the player's files).
 * The GameCube road keeps running underneath; only its output pose is replaced.
 *
 * Written for Paper Cut from a behaviour spec, the public format notes of
 * the road file and the GameCube game's own camera road (src/cam_road.c: the same model of a curve, floor shapes
 * that pick it and an eye placed by distance, elevation and turn). Every constant below is ours, set by eye
 * against the remake_cam test rows.
 *
 * The road file's curve record (0x10C bytes, port/remake_cam.h) is read here by these meanings, worked out from
 * the files themselves (the values seen across the 251 rooms and how the rooms look with them). How a change of
 * curve blends (when it follows at once, how long it runs, how a quicker one joins a running one), the player-volume
 * shapes that hold a curve and the reset's floor search follow our behaviour notes on the remake's road camera:
 * those numbers are the remake's, the rest ours.
 *   0x00  name (up to 0x40 bytes; the parser's copy stops at 0x20)
 *   0x40  four flag bytes: pivot height from the curve (0: the target's), that height on the floor (0: fixed),
 *         the fixed direction (1: the road taken as running along world +X, not its own direction), the target's
 *         height plus the value when the first is 0
 *   0x44  the height value; 0x48 the blend speed factor
 *   0x4C  the stored switch (1 off; 0 in every shipped curve); 0x50 the base heading (degrees; the room script's
 *         heading call rewrites it)
 *   0x6C/0x78/0x84  distance, elevation, look-at turn, each followed by an animation curve index and its switch
 *   0x94  unused; 0x95 side limits on (they also hold the pivot at the usable stretch's ends), 0x96 height ceiling
 *         on, 0x97 floor on
 *   0x9C  the limit box's bottom (the floor of a curve without floor shapes)
 *   0xCC  the heading offset (degrees, taken off the base heading), followed by an animation index and switch, then
 *         the same pair for side limit A (0x5C) and side limit B (0x60)
 *   0xE8/0xEC  height ceiling and floor */
#include "port/remake_roadcam.h"
#include "port/bg_write.h" /* (portLogFlushSoon: the log's lines out at most every 50 ms) */
#include "port/remake_cam.h"
#include "port/remake_3d.h"
#include "port/remake_bridge.h"
#include "port/remake_elf.h"
#include "port/remake_look.h"
#include "port/remake_names.h"
#include "port/remake_script.h"
#include "port/remake_script_prep.h"
#include "port/remake_zoom.h"
#include "port/practice.h"
#include "port/widescreen.h"
#include "../../settings/hd/remake_3d_internal.h"
#include "cam_road.h"
#include "driver/camdrv.h"
#include "driver/seqdrv.h"
#include "driver/swdrv.h"
#include "evt/evt_story.h" /* GSWF_AJI13_CARD_KEY_TAKEN */
#include "manager/evtmgr.h"
#include "manager/evtmgr_cmd.h"
#include "mario/mario.h"
#include "mario/mario_motion.h"
#include "mario/mario_party.h"
#include "mario/mariost.h"
#include "party.h"
#include "port/host_jobs.h"
#include "system.h"

#include <float.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FOLLOW_PI 3.14159265f
#define DEG(x) ((x) * (FOLLOW_PI / 180.0f))

/* ---- tuning (ours, by eye) ---- */
#define MAX_LAYERS 16
#define MAX_CURVES 96
#define STEP_FRAMES_MAX 3.5f   /* a hitch advances blends by at most this many 60 fps frames */
#define FLOOR_STEP 0.2f         /* a curve-height pivot whose height moves more than this blends (a stair) */
/* the floor probe is the GameCube driver's (a tenth of a remake unit over the floor Mario stands on), as the
 * remake's works out to be. One probe, no retries.
 * PORT ADAPTATION (not the remake's): Mario stands on the GameCube's collision, which sits up to about a tenth of a
 * unit under the remake's camera floors in places (tik_01's sewer floor 0.03 over his feet; an upstairs shop floor 0.1),
 * so the probe the curve search uses is raised this much more; the remake, standing on its own floors, needs none */
#define PORT_PROBE_FIT 0.15f
/* PORT ADAPTATION too: with no curve at all yet (the room's first frames, or after a fresh setup), a probe that finds
 * nothing is tried again this much higher before the GameCube's camera stands in (eki_02's car floor is 0.68 over the
 * GameCube's there). The remake always has its curve under the player; once one is held, nothing found keeps it */
#define PORT_PROBE_FIRST 2.0f
/* a blend's length in frames: the largest of 2 x the eye's arc for the heading change, 10 x for the elevation and the
 * look-at turn (the arc: the new distance x the angle in radians), 3 x the distance change and 7 x the pivot's move
 * across and up; never under BLEND_MIN, at most 90 frames, then over the curve's speed factor */
#define BLEND_HEAD 2.0f
#define BLEND_ELEV 10.0f
#define BLEND_TURN 10.0f
#define BLEND_DIST 3.0f
#define BLEND_PIVOT 7.0f
#define BLEND_CAP 90.0f
#define BLEND_MIN 15.0f        /* (port: our own choice, a quarter second) */
/* it follows at once (no blend) when the weighted swing is under 0.01, the pivot moves under 0.8 across and under 0.3 up */
#define SNAP_SWING 0.01f
#define SNAP_ACROSS 0.8f
#define SNAP_UP 0.3f
/* a blend that would end before the running one: its rate is 0.1 its own plus 0.9 the running one's rest's */
#define CHAIN_OWN 0.1f
#define CHAIN_RUN 0.9f
/* a reset searches nothing, a script's camera reset too (they all reset the camera's target): it keeps the bottom
 * layer's curve and floor */
#define DIAGONAL 0.7072f
/* a blend over the bottom layer leaving a play model flagged "hold blend" (stairs, slopes, a spiral) runs only while
 * Mario walks farther from where it started than he has been: each such frame its step times his move that frame
 * (remake units, across) times this, at most 1. Stepping back stalls it; back on a flagged model it starts counting
 * from there again, keeping how far it got */
#define HOLD_PER_UNIT 2.3f
#define PLAY_HOLD 0x68         /* the play-model record's hold-blend flag byte */
#define REST_TOO_HIGH 14.0f    /* a placeholder room's resting shot looking this far above Mario: the GameCube's */
#define FIT_MAX 1.45f          /* the 4:3 fit moves the eye back at most to this times its distance */
#define CLAMP_ROUNDS 10

/* ---- curve record fields (the header comment) ---- */
enum {
    R_NAME = 0x00,
    R_FLAGS_A = 0x40,
    R_FIXED_DIR = 0x42,
    R_HEIGHT = 0x44,
    R_SPEED = 0x48,
    R_IS_OFF = 0x4C,
    R_ROT_Y = 0x50,
    R_END_A = 0x54,
    R_END_B = 0x58,
    R_LIM_A = 0x5C,
    R_LIM_B = 0x60,
    R_DIST = 0x6C,
    R_ANGLE = 0x78,
    R_TURN = 0x84,
    R_SHIFT = 0x90,
    R_SIDE_LIMITS = 0x95,
    R_CEILING_ON = 0x96,
    R_FLOOR_ON = 0x97,
    R_BOX_BOTTOM = 0x9C,
    R_HEADING = 0xCC,
    R_LIM_A_ANIM = 0xD8,
    R_LIM_B_ANIM = 0xE0,
    R_CEILING = 0xE8,
    R_FLOOR = 0xEC,
};

static float recF(const PortRemakeCamCurve* c, int at) {
    float v;
    memcpy(&v, c->raw + at, sizeof(v));
    return isfinite(v) ? v : 0.0f;
}

static int recI(const PortRemakeCamCurve* c, int at) {
    int v;
    memcpy(&v, c->raw + at, sizeof(v));
    return v;
}

/* a value with its animation hook (index, switch) right after it, sampled at t */
static float hooked(const PortRemakeCam* cam, const PortRemakeCamCurve* c, int valueAt, int hookAt, float t) {
    const float v = recF(c, valueAt);
    if (recI(c, hookAt + 4) == 0) {
        return v;
    }
    return portRemakeCamAnimAt(cam, recI(c, hookAt), t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t, v);
}

/* pivot height modes, in the frame log's digit order */
static int heightFromCurve(const PortRemakeCamCurve* c) {
    return c->raw[R_FLAGS_A] != 0;
}
static int heightOnFloor(const PortRemakeCamCurve* c) {
    return c->raw[R_FLAGS_A + 1] != 0;
}
static int startsOff(const PortRemakeCamCurve* c) {
    return c->raw[R_IS_OFF] != 0;
}
static int targetPlus(const PortRemakeCamCurve* c) {
    return c->raw[R_FLAGS_A + 3] != 0;
}
static int sideLimited(const PortRemakeCamCurve* c) {
    return c->raw[R_SIDE_LIMITS] != 0;
}
static int fixedDirection(const PortRemakeCamCurve* c) {
    return c->raw[R_FIXED_DIR] != 0;
}
static int floorPivot(const PortRemakeCamCurve* c) {
    return heightFromCurve(c) && heightOnFloor(c);
}

/* ---- the room ---- */

typedef struct Pose {
    float piv[3];  /* remake units */
    float head;    /* the camera's direction from the pivot, radians (x = cos, z = sin) */
    float dist, elev, turn; /* elev and turn in degrees */
    int seg;       /* the road segment the pivot is on */
    int stiff;     /* the pivot is held (a road's end, a side limit), takes the curve's height or may shift: a blend
                      from or to it moves the pivot too */
} Pose;

typedef struct Layer {
    int curve;
    float floorY;
    float p, frames;   /* progress 0..1 over frames */
    int blendPos;      /* its blend moves the pivot (asked once, when the blend starts) */
    float stepY;       /* the height the pivot had to go when the layer over it started (0: none did, or no step) */
    Pose pose;
    int posed;
    int hold;          /* left a hold-blend play model: advances only as Mario walks away from `from` */
    float from[2], away, last[2]; /* where it counts from, the farthest he has been, where he was last frame */
} Layer;

/* a room-script row that is looked at again while Mario is in the room (liveRooms): one curve on or off, under the
 * story window and flags it had */
#define LIVE_ROWS 8
#define LIVE_TERMS 4
#define LIVE_PARTS 4
typedef struct LiveTerm {
    int lo, hi, excl[LIVE_PARTS], nExcl; /* the GameCube's story values */
    int flag[LIVE_PARTS], want[LIVE_PARTS], nFlags;
} LiveTerm; /* (a part the GameCube can't answer is left out: taken when the rest holds) */
typedef struct LiveRow {
    int curve, on, taken, nTerms;
    LiveTerm term[LIVE_TERMS];
} LiveRow;

static struct {
    char map[16], room[16];
    float place[5];
    PortRemakeCam* cam;
    int tried;           /* the room's road was looked for */
    char name[MAX_CURVES][0x41];
    unsigned char on[MAX_CURVES];
    unsigned char saved[MAX_CURVES], flipped[MAX_CURVES];
    unsigned char named[MAX_CURVES]; /* "on curve" logged */
    float rotY[MAX_CURVES]; /* each curve's base heading (0x50), as the room script left it */
    int scriptsDone;     /* 1 the room script's switches were applied (or there are none to read) */
    int back;            /* the alley flip: 1 the back set is on */
    int flipRoom;        /* the room has front and back sets */
    int shotsLate;       /* the reader wasn't ready at the room's load: its shots asked for again when it is */
    LiveRow live[LIVE_ROWS];
    int lives;
    int hintBox;         /* gon_05's box: 0 not read, 1 read, -1 none */
    float hintMid[3], hintHalf[3];
    int picked;          /* a curve was under Mario once in this room */
    int waitLogged;
    int rest;            /* placeholder room: 0 not asked, 1 shot kept, -1 none (the GameCube's) */
    float restOff[3], restRise;
    Layer layer[MAX_LAYERS];
    int layers;
    int lastPlay;        /* the play model under the probe last frame, plus 1 (0 none) */
    OSTime time;
    int haveTime;
} R;

static void composite(Pose* out); /* (below) */
static int sSnap = 1;
static int sFresh = 1;   /* the room's road set up anew: nothing kept */
static int sActive;
static int sHaveLast;
static float sLastEye[3], sLastAt[3];
static int sHaveFog;
static float sFogEye[3];
/* a cutscene shot fitted to a frame narrower than 16:9 (portRemakeShotFit): its remake eye's offset from the eye
   shown (GameCube units), the fog's while the shot is on */
static int sShotFit;
static float sShotFogOff[3];
static int sMapsWere = -1;

/* What the follow keeps from frame to frame besides the road's own layers (R): all of it, in one place. It starts over
 * (followReset) with the room, a warp or a road reset, and when the remake's cameras are turned on */
static struct {
    float shiftRate; /* how far the newest curve lets the view lead Mario, % of half the picture's width */
    /* Flurrie's gust: a lead of its own beside Mario's (gustStep) */
    float gust, gustGoal, gustWait, gustSpeed, gustPart;
    int gustSide;    /* the way she blew when it last built up: -1, 1, 0 none */
    /* the point the camera follows (leashStep): how far it lags behind Mario, remake units across */
    int leashOn;     /* it was placed */
    float leash[2];  /* the point */
    float lag[2];    /* the point less Mario; eased out while something else decides the target */
} S;
/* What this visit to the room and this stay in the area remember for the curves the remake switches in play
 * (roomTriggers): not in the save, kept when the look is turned off and on */
static struct {
    signed char asked[PORT_ROAD_EVENTS]; /* what the room's own script said last (portEvtRoadCurve), plus 1; 0 nothing yet */
    char area[4];    /* the area hintSeen is of */
    int hintSeen;    /* gon_05: Mario found the hidden pipe */
} V;
static int sBlowing; /* reported since the last frame (portRemakeRoadGust): -1 or 1 the way she faces, 0 she doesn't blow */

static void followReset(void) {
    memset(&S, 0, sizeof(S));
    portRemakeZoomReset(0);
}

/* the row's placement: GameCube = T + Ry(s * remake) (the renderer's) */
static void toGc(const float* v, float* o) {
    const float r = DEG(R.place[4]), c = cosf(r), s = sinf(r);
    const float x = v[0] * R.place[0], y = v[1] * R.place[0], z = v[2] * R.place[0];
    o[0] = c * x + s * z + R.place[1];
    o[1] = y + R.place[2];
    o[2] = -s * x + c * z + R.place[3];
}

static void toRemake(const float* g, float* o) {
    const float r = DEG(R.place[4]), c = cosf(r), s = sinf(r);
    const float x = g[0] - R.place[1], y = g[1] - R.place[2], z = g[2] - R.place[3];
    o[0] = (c * x - s * z) / R.place[0];
    o[1] = y / R.place[0];
    o[2] = (s * x + c * z) / R.place[0];
}

static int envOff(const char* k) {
    const char* v = getenv(k);
    return v != NULL && v[0] == '0';
}

static int frameLog(void) {
    static int on = -1;
    if (on < 0) {
        const char* v = getenv("TTYD_CAM_FRAMELOG");
        on = v != NULL && v[0] == '1';
    }
    return on;
}

int portRemakeRoadOn(void) {
    static int env = -1;
    if (env < 0) {
        env = envOff("TTYD_REMAKE_CAM") ? 0 : 1;
    }
    return env && portRemakeLookPart(PORT_RM_CAMERAS);
}

void portRemakeRoadReset(void) {
    sSnap = 1;
}

static int sKeyAtLoad; /* aji_13's Card Key was taken before this visit (planeRoads) */
void portRemakeRoadSetup(void) {
    portRemakeZoomReset(1);
    sKeyAtLoad = swGet(GSWF_AJI13_CARD_KEY_TAKEN) ? 1 : 0;
    sSnap = 1;
    sFresh = 1;
    /* a new visit, to the same room too: its start script's switches are read again */
    R.tried = 0;
    memset(V.asked, 0, sizeof(V.asked));
    if (seqGetPrevSeq() == SEQ_LOAD || seqGetPrevSeq() == SEQ_TITLE || strncmp(V.area, gp->currentMapName, 3) != 0) {
        V.area[0] = 0; /* (another file, or out of the area) */
    }
}

/* CALL(portEvtRoadCurve, PORT_ROAD_x, on) */
int portEvtRoadCurve(EventEntry* event, int isFirstCall) {
    const int which = (int)evtGetValue(event, event->args[0]);
    (void)isFirstCall;
    if (which >= 0 && which < PORT_ROAD_EVENTS) {
        V.asked[which] = evtGetValue(event, event->args[1]) != 0 ? 2 : 1;
    }
    return EVT_RETURN_DONE;
}

/* (tests) $TTYD_REMAKE_CAM_TRIGGERS=0: the room script's switches at the load alone, as before */
static int triggersOn(void) {
    static int on = -1;
    if (on < 0) {
        on = !envOff("TTYD_REMAKE_CAM_TRIGGERS");
    }
    return on;
}

/* the per-frame search's probe radius: 0 (one probe) unless $TTYD_REMAKE_CAM_PROBE_R sets one. REMAKE_GAP(9.2):
 * nothing in the game is known to set it, so 0 is most likely; the nine-probe search is kept behind it */
static float probeRadius(void) {
    static float r = -1.0f;
    if (r < 0.0f) {
        const char* v = getenv("TTYD_REMAKE_CAM_PROBE_R");
        r = v != NULL ? (float)atof(v) : 0.0f;
        r = r > 0.0f && isfinite(r) ? r : 0.0f;
    }
    return r;
}

int portRemakeRoadShiftXRate(float* rate) {
    if (!sActive) {
        return 0;
    }
    *rate = S.shiftRate;
    return 1;
}

/* (tests) $TTYD_REMAKE_CAM_LEAD=0: the view's lead as it was, one length for every layer along last frame's heading */
static int leadNew(void) {
    static int on = -1;
    if (on < 0) {
        on = !envOff("TTYD_REMAKE_CAM_LEAD");
    }
    return on;
}

int portRemakeRoadLeadLimit(float* limit) {
    return leadNew() && portRemakeRoadShiftXRate(limit);
}

/* (tests) $TTYD_REMAKE_CAM_GUST=0: Flurrie's gust moves the camera's target as on the GameCube */
int portRemakeRoadGust(int side) {
    static int on = -1;
    if (on < 0) {
        on = !envOff("TTYD_REMAKE_CAM_GUST");
    }
    if (!on || !sActive) {
        return 0;
    }
    sBlowing = side < 0 ? -1 : side > 0;
    return 1;
}

int portRemakeRoadLast(float pos[3], float at[3]) {
    if (!sHaveLast) {
        return 0;
    }
    memcpy(pos, sLastEye, sizeof(sLastEye));
    memcpy(at, sLastAt, sizeof(sLastAt));
    return 1;
}

/* (tests: the parity dump) the road's pose now: the top layer's curve name and the blended distance, elevation
 * and look-at turn (remake units, degrees) with the file's field of view, near and far. 0 when the road isn't in
 * charge */
int portRemakeRoadPose(char* curve, int n, float* dist, float* elev, float* turn, float* fov, float* nearZ,
                       float* farZ) {
    Pose now;
    if (!sActive || R.cam == NULL || R.layers <= 0) {
        return 0;
    }
    composite(&now);
    if (curve != NULL && n > 0) {
        snprintf(curve, (size_t)n, "%s", R.name[R.layer[R.layers - 1].curve]);
    }
    *dist = now.dist, *elev = now.elev, *turn = now.turn;
    *fov = R.cam->fovY, *nearZ = R.cam->nearZ, *farZ = R.cam->farZ;
    return 1;
}

/* slower than the GameCube's, a share of its own pace (on a long fall too). $TTYD_REMAKE_CAM_HEIGHTEASE=0: the GameCube's */
#define HEIGHT_PACE 0.6f /* (port: our own choice) */
float portRemakeRoadHeightRate(float gc) {
    static int on = -1;
    if (on < 0) {
        on = !envOff("TTYD_REMAKE_CAM_HEIGHTEASE");
    }
    if (!on || !sActive || gc <= 0.0f || gc >= 1.0f) {
        return gc;
    }
    return HEIGHT_PACE * gc;
}

int portRemakeRoadFogEye(float eye[3]) {
    const CameraEntry* cam = camGetPtr(CAMERA_3D);
    if (cam != NULL && cam->stateA == 3 && portRemakeShotActive()) {
        /* a script's shot: the fitted one's remake eye, carried with the eye shown (its blend from the last view
           included); an unfitted one's is the eye shown */
        int j;
        if (!sShotFit) {
            return 0;
        }
        eye[0] = cam->cameraPos.x, eye[1] = cam->cameraPos.y, eye[2] = cam->cameraPos.z;
        for (j = 0; j < 3; j++) {
            eye[j] += sShotFogOff[j];
        }
        return 1;
    }
    if (!sActive || !sHaveFog) {
        return 0;
    }
    memcpy(eye, sFogEye, sizeof(sFogEye));
    return 1;
}

int portRemakeRoadActive(void) {
    return sActive;
}

void portRemakeRoadDepth(CameraEntry* cam) {
    static int on = -1;
    static float own, set; /* the camera's own, and ours as last put in (0: never) */
    float nearZ;
    if (on < 0) {
        on = !envOff("TTYD_REMAKE_CAM_DEPTH");
    }
    /* (ours out first, so what is kept is always the camera's own; also when a turn's end put ours back late) */
    if (set > 0.0f && cam->near == set) {
        cam->near = own;
    }
    if (!on || gp->inBattle || cam->mode != 1 || R.cam == NULL || !portRemakeMapsChosen() || !portRemakeShotActive()) {
        return;
    }
    nearZ = R.cam->nearZ * R.place[0];
    if (!(nearZ > cam->near) || nearZ > 0.01f * cam->far) { /* (a file that names none to speak of, or nonsense) */
        return;
    }
    own = cam->near;
    cam->near = set = nearZ;
}

static void dropRoom(void) {
    portRemakeCamFree(R.cam);
    memset(&R, 0, sizeof(R));
    followReset();
    sHaveLast = 0;
    sHaveFog = 0;
    sSnap = 1;
    sFresh = 1;
}

/* (tests) $TTYD_REMAKE_CAM_KEEPFLOOR=0: a curve kept because the found one takes no target gets the found one's floor */
static int keepFloor(void) {
    static int on = -1;
    if (on < 0) {
        on = !envOff("TTYD_REMAKE_CAM_KEEPFLOOR");
    }
    return on;
}

static const PortRemakeCamCurve* curveAt(int i) {
    return R.cam != NULL && i >= 0 && i < R.cam->curveNum && i < MAX_CURVES ? &R.cam->curves[i] : NULL;
}

static int curveCount(void) {
    return R.cam == NULL ? 0 : R.cam->curveNum < MAX_CURVES ? R.cam->curveNum : MAX_CURVES;
}

static int findCurve(const char* name) {
    int i;
    for (i = 0; i < curveCount(); i++) {
        if (strcmp(R.name[i], name) == 0) {
            return i;
        }
    }
    return -1;
}

/* an event curve: its name's last part, by key (the remake's names are keys here: port/remake_names.h) */
static int isEvent(int i) {
    return rtNameEndsWith(R.name[i], "#h27505442f52dd9a3");
}
static int isFrontSet(int i) {
    return isEvent(i) && rtNamePrefixIs(R.name[i], "#p4121ceed9d33d13d", 12);
}
/* the alley set: the back event curves that look the other way from the street's (a back curve facing the street,
 * Rogueport East's side camera, is not part of it) */
static int isBackSet(int i) {
    int k;
    if (!isEvent(i) || !rtNamePrefixIs(R.name[i], "#p4ea3ea158d2cad39", 11)) {
        return 0;
    }
    for (k = 0; k < curveCount(); k++) {
        if (isFrontSet(k)) {
            float d = recF(curveAt(i), R_HEADING) - recF(curveAt(k), R_HEADING);
            while (d > 180.0f) {
                d -= 360.0f;
            }
            while (d < -180.0f) {
                d += 360.0f;
            }
            return fabsf(d) > 90.0f;
        }
    }
    return 1;
}

/* the load states before the room script is read: the event curves off but the street set of the alley rooms
 * (front); the paper-airplane curve off (planeRoads has it on while he flies). As the remake's, every curve starts on
 * (event curves too) and only the room script's curve on / off calls change that: as soon as the reader has the rows, the event curves
 * go on and the script's switches decide. The alley rooms' back set stays with the alley flip.
 * $TTYD_REMAKE_CAM_SCRIPTED=0: the old list (each curve's own stored off byte 0x4C, the event curves off) until the script */
static int isFlight(int i) {
    return strstr(R.name[i], rtNameOf("#hc15c9f3c688fea0f")) != NULL;
}
static int isPlaneRoom(int i) { /* aji_13's, to the panel */
    return strstr(R.name[i], rtNameOf("#hd0f61e8c40228c9e")) != NULL;
}

/* (tests) $TTYD_REMAKE_CAM_PLANE=0: both of them always off, and the GameCube's lead in flight */
static int planeRoadsOn(void) {
    static int on = -1;
    if (on < 0) {
        on = !envOff("TTYD_REMAKE_CAM_PLANE");
    }
    return on;
}

/* a curve the room script's rows leave alone */
static int isPlane(int i) {
    return isFlight(i) || (isPlaneRoom(i) && !planeRoadsOn());
}

int portRemakeRoadPlane(void) {
    return planeRoadsOn() && sActive;
}

/* The flight curve is on exactly while Mario is the plane (the folding counts, the fall once he is himself again
 * doesn't); aji_13's other one from every load until the Card Key is picked up in that visit */
static void planeRoads(void) {
    const MarioWork* mario = marioGetPtr();
    /* (mot_plane.c: from sub-motion 80 on he falls unfolded) */
    const int flies = mario->currMotionId == MARIO_MOTION_PLANE && (s32)mario->currSubMotionId < 80;
    int i;
    for (i = 0; planeRoadsOn() && i < curveCount(); i++) {
        int want = R.on[i];
        if (isFlight(i)) {
            want = flies;
        } else if (isPlaneRoom(i) && !sKeyAtLoad && swGet(GSWF_AJI13_CARD_KEY_TAKEN)) {
            want = 0;
        }
        if (want != R.on[i]) {
            char key[20];
            R.on[i] = (unsigned char)want;
            printf("[remake-cam] %s: curve %s %s (%s)\n", R.map, rtNameKey(R.name[i], key), want ? "on" : "off",
                   isFlight(i) ? "the plane" : "the key taken");
            portLogFlushSoon();
        }
    }
}

static int scriptedStates(void) {
    return !envOff("TTYD_REMAKE_CAM_SCRIPTED");
}

static void startStates(void) {
    int i;
    for (i = 0; i < curveCount(); i++) {
        R.on[i] = (scriptedStates() || !startsOff(curveAt(i))) && !isPlane(i) &&
                  (R.flipRoom ? !isBackSet(i) : !isEvent(i) || isFrontSet(i));
    }
}

/* ---- the room script's switches ---- */

static int flagNamed(const char* gc, int* id) {
    int k;
    for (k = 0; k < portGswfNamesCount; k++) {
        if (strcmp(portGswfNames[k].name, gc) == 0) {
            *id = portGswfNames[k].value;
            return 1;
        }
    }
    return 0;
}

/* 1 true, 0 false, -1 can't say */
static int literalHolds(const char* lit) {
    const int neg = lit[0] == '!';
    const char* gc;
    int id;
    if (triggersOn() && rtNameEq("player::#h3ac913d3b95cf0b8()", lit + neg)) {
        return (marioGetPtr()->characterId == 2) != neg; /* (Bowser is played) */
    }
    if (strncmp(lit + neg, "GSWF_", 5) != 0 || strchr(lit, ' ') != NULL) {
        return -1;
    }
    gc = portRemakeBridgeFlagToGc(lit + neg);
    if (gc == NULL || strchr(gc, '+') != NULL || !flagNamed(gc, &id)) {
        return -1;
    }
    return (swGet(id) ? 1 : 0) != neg;
}

static int termHolds(const RtTerm* t, int seq) {
    int i, unsure = 0;
    if (seq < t->gcLo || seq > t->gcHi) {
        return 0;
    }
    for (i = 0; i < t->nExcl; i++) {
        const int gc = t->excl[i] + (t->excl[i] >= 186 ? 1 : 0); /* (port/remake_script.h's step numbering) */
        if (gc == seq) {
            return 0;
        }
    }
    for (i = 0; i < t->nLits; i++) {
        const int h = literalHolds(t->lits[i]);
        if (h == 0) {
            return 0;
        }
        if (h < 0) {
            unsure = 1;
        }
    }
    return unsure ? -1 : 1;
}

static int guardHolds(const RtStmt* s, int seq) {
    int i, unsure = 0;
    for (i = 0; i < s->nTerms; i++) {
        const int h = termHolds(&s->terms[i], seq);
        if (h == 1) {
            return 1;
        }
        if (h < 0) {
            unsure = 1;
        }
    }
    return unsure ? -1 : 0;
}

/* the rooms whose load rows are looked at again as the story moves: there the remake's later switch, in the middle of
 * the visit, says what the row says once the story step or flag it reads is written. Every other room's are judged once
 * a visit, as the remake's */
static const char* const kLiveRooms[] = {"hei_00", "mri_00", "mri_16", "muj_05"};

static int liveRoom(void) {
    size_t k;
    for (k = 0; k < sizeof(kLiveRooms) / sizeof(kLiveRooms[0]); k++) {
        if (strcmp(R.map, kLiveRooms[k]) == 0) {
            return triggersOn();
        }
    }
    return 0;
}

static int liveHolds(const LiveRow* w, int seq) {
    int i, k;
    for (i = 0; i < w->nTerms; i++) {
        const LiveTerm* t = &w->term[i];
        int holds = seq >= t->lo && seq <= t->hi;
        for (k = 0; k < t->nExcl; k++) {
            holds = holds && seq != t->excl[k];
        }
        for (k = 0; k < t->nFlags; k++) {
            holds = holds && (swGet(t->flag[k]) ? 1 : 0) == t->want[k];
        }
        if (holds) {
            return 1;
        }
    }
    return 0;
}

/* row s (curve c on or off) kept past the script lock: its values, not the script's texts */
static void liveKeep(const RtStmt* s, int c, int on, int seq) {
    LiveRow w;
    int i, k;
    memset(&w, 0, sizeof(w));
    w.curve = c;
    w.on = on;
    w.nTerms = s->nTerms;
    for (i = 0; i < s->nTerms && i < LIVE_TERMS && s->terms[i].nExcl <= LIVE_PARTS; i++) {
    }
    if (R.lives >= LIVE_ROWS || i < s->nTerms) {
        printf("[remake-cam] %s: a curve switch too long to watch\n", R.room);
        return;
    }
    for (i = 0; i < s->nTerms; i++) {
        const RtTerm* from = &s->terms[i];
        LiveTerm* t = &w.term[i];
        t->lo = from->gcLo;
        t->hi = from->gcHi;
        for (k = 0; k < from->nExcl && t->nExcl < LIVE_PARTS; k++) {
            t->excl[t->nExcl++] = rtScriptSeqToGc(from->excl[k]);
        }
        for (k = 0; k < from->nLits; k++) {
            const char* lit = from->lits[k];
            const int neg = lit[0] == '!';
            const char* gc = strncmp(lit + neg, "GSWF_", 5) == 0 ? portRemakeBridgeFlagToGc(lit + neg) : NULL;
            if (gc != NULL && t->nFlags < LIVE_PARTS && flagNamed(gc, &t->flag[t->nFlags])) {
                t->want[t->nFlags++] = !neg;
            }
        }
    }
    w.taken = liveHolds(&w, seq);
    R.live[R.lives++] = w;
}

/* the kept rows again when one of their values moved. The usual blend runs: the remake starts mri_00's road over inside
 * its scene, unseen, but here the switch comes once the GameCube's scene has already eased the view back to the road,
 * and starting over then was a cut of 170 units in one frame */
static void liveSwitches(void) {
    const int seq = swStoryPeek();
    int i, moved = 0;
    for (i = 0; i < R.lives; i++) {
        const int now = liveHolds(&R.live[i], seq);
        moved |= now != R.live[i].taken;
        R.live[i].taken = now;
    }
    if (!moved) {
        return;
    }
    for (i = 0; i < R.lives; i++) {
        const LiveRow* w = &R.live[i];
        int k, last = 1;
        for (k = i + 1; k < R.lives; k++) {
            last = last && !(R.live[k].curve == w->curve && R.live[k].taken);
        }
        if (w->taken && last && R.on[w->curve] != w->on) {
            char key[20];
            R.on[w->curve] = (unsigned char)w->on;
            printf("[remake-cam] %s: curve %s %s (the story moved on)\n", R.map, rtNameKey(R.name[w->curve], key),
                   w->on ? "on" : "off");
        }
    }
    portLogFlushSoon();
}

/* a quoted literal argument into out: 1, or 0 for a value the script works out */
static int literalArg(const RtStmt* s, int k, char* out, size_t n) {
    const size_t len = s->nArgs > k ? strlen(s->args[k]) : 0;
    if (len < 2 || s->args[k][0] != '"' || s->args[k][len - 1] != '"' || len - 2 >= n) {
        return 0;
    }
    memcpy(out, s->args[k] + 1, len - 2);
    out[len - 2] = 0;
    return 1;
}

/* ---- the curves the remake switches in the middle of a visit ---- */

/* gon_04: while Koops's shell is out. Where the curve then takes over is its own floor's say, in the camera file */
static int wantsShell(void) {
    const PartyEntry* party = partyGetPtr(marioGetPartyId());
    return party != NULL && party->currentMemberId == PARTY_MEMBER_KOOPS &&
           (party->flags & PARTY_FLAG_IS_BEING_USED) != 0 && !portFieldHostStateMasked(party);
}

/* gon_05's box, from the player's own map file (data/map/<room>: rows of 0x50 bytes, name +0x08, middle +0x10, half
 * its size +0x2C, remake units) */
static void readHintBox(void) {
    char rel[64];
    const char* dir = portRemake3dRootDir();
    char was[1024];
    RtElf* e;
    const RtSym* s;
    uint64_t at;
    int k;
    R.hintBox = -1;
    snprintf(rel, sizeof(rel), "data/map/%s/%s.elf.zst", R.room, rtNameOf("#h2c99a9a55805e239"));
    snprintf(was, sizeof(was), "%s", rtRemakeRootDir());
    if (dir != NULL && dir[0] != 0) {
        rtRemakeSetRoot(dir);
    }
    e = rtElfLoad(rel);
    rtRemakeSetRoot(was[0] != 0 ? was : NULL);
    s = e != NULL ? rtElfSymSuffix(e, "s_dataE") : NULL;
    for (at = 0; s != NULL && at + 0x50 <= s->size; at += 0x50) {
        const char* name = rtElfStr(e, s, at + 8);
        if (name == NULL || !rtNameEq("#h333dac9b176f5a85", name)) {
            continue;
        }
        for (k = 0; k < 3; k++) {
            R.hintMid[k] = rtElfF32(e, s, at + 0x10 + 4 * (uint64_t)k);
            R.hintHalf[k] = rtElfF32(e, s, at + 0x2C + 4 * (uint64_t)k);
        }
        R.hintBox = 1;
        break;
    }
    if (e != NULL) {
        rtElfFree(e);
    }
    printf("[remake-cam] %s: the hidden pipe's box %s\n", R.map, R.hintBox == 1 ? "read" : "not found");
}

/* gon_05: two curves that point at the hidden pipe, while the orange switch's block is where it starts and until his
 * feet were in the pipe's box once; then not again before he leaves the castle */
static int wantsHint(void) {
    const MarioWork* mario = marioGetPtr();
    if (strncmp(V.area, R.map, 3) != 0) {
        snprintf(V.area, sizeof(V.area), "%.3s", R.map); /* (portRemakeRoadSetup let go of it on the way in) */
        V.hintSeen = 0;
    }
    if (R.hintBox == 0) {
        readHintBox();
    }
    if (!V.hintSeen && R.hintBox == 1 && mario->hitobjStandOn != NULL) {
        const float gc[3] = {mario->position.x, mario->position.y, mario->position.z};
        float p[3];
        toRemake(gc, p);
        V.hintSeen = fabsf(p[0] - R.hintMid[0]) <= R.hintHalf[0] && fabsf(p[1] - R.hintMid[1]) <= R.hintHalf[1] &&
                     fabsf(p[2] - R.hintMid[2]) <= R.hintHalf[2];
    }
    return !V.hintSeen && !_swGet(4);
}

/* hei_10: while he comes out of the pipe he arrived by (mot_dokan.c's ways out: 0, 1 and 4) */
static int wantsPipe(void) {
    const MarioWork* mario = marioGetPtr();
    return mario->currMotionId == MARIO_MOTION_DOKAN &&
           (mario->dokanType == 0 || mario->dokanType == 1 || mario->dokanType == 4);
}

/* what the room's script said (portEvtRoadCurve), before that how the curve starts */
static int wantsEgg(void) {
    return V.asked[PORT_ROAD_EGG] != 1; /* tou_01: on but for the egg's run round the plaza */
}
static int wantsSpy(void) {
    return V.asked[PORT_ROAD_SPY] == 2; /* tou_12: on while someone listens at the door */
}

static const struct {
    const char* room;
    const char* curve; /* its key */
    int (*wants)(void);
} kTriggers[] = {
    {"gon_04", "#h5a12a75c0527f0f0", wantsShell}, {"gon_05", "#h713a10d9887dbb86", wantsHint},
    {"gon_05", "#hbabbb31d6cc820c2", wantsHint},  {"hei_10", "#h99d403d7e09ac73b", wantsPipe},
    {"tou_01", "#hf7aab1aba1d51bf9", wantsEgg},   {"tou_12", "#h01ec54e32e49484a", wantsSpy},
};
#define TRIGGERS ((int)(sizeof(kTriggers) / sizeof(kTriggers[0])))

/* curve i is switched here: the script's load rows leave it alone */
static int triggerOwns(int i) {
    int k;
    for (k = 0; triggersOn() && k < TRIGGERS; k++) {
        if (strcmp(kTriggers[k].room, R.map) == 0 && rtNameEq(kTriggers[k].curve, R.name[i])) {
            return 1;
        }
    }
    return 0;
}

/* each frame the road runs (never during a script's own shot: a switch then waits for the road to come back). A switch
 * cuts nothing: the next search picks another curve and the usual blend runs */
static void roomTriggers(void) {
    int i, k;
    for (k = 0; triggersOn() && k < TRIGGERS; k++) {
        if (strcmp(kTriggers[k].room, R.map) != 0) {
            continue;
        }
        for (i = 0; i < curveCount(); i++) {
            int want;
            if (!rtNameEq(kTriggers[k].curve, R.name[i])) {
                continue;
            }
            want = kTriggers[k].wants();
            if (R.on[i] != want) {
                char key[20];
                R.on[i] = (unsigned char)want;
                printf("[remake-cam] %s: curve %s %s (in the room)\n", R.map, rtNameKey(R.name[i], key),
                       want ? "on" : "off");
                portLogFlushSoon();
            }
        }
    }
}

/* the room script's road calls, as the remake's road data does (rtNameOf's keys below):
 *   on / off (name): the first curve of that name switched;
 *   "start with only" (prefix): every curve whose name starts with it on, every other off;
 *   "not start with only" (prefix): every curve whose name starts with it off, every other on;
 *   heading (name, degrees): the first curve of that name gets that base heading;
 *   play model off / on (name): REMAKE_GAP: which model the name picks is not settled; no shipped room script calls
 *   these two, so only the count is logged and nothing is hidden.
 * Kinds: 0 on, 1 off, 2 start with only, 3 not start with only, 4 heading, 5 play model off, 6 on; -1 none */
static int roadCall(const char* action) {
    static const char* const kCalls[7] = {
        "::#he3636877ebcd4a73", "::#h2f5088c5aded4137", "::#h0eb58f623ec6e718", "::#h4ac187a6303ecf6b",
        "::#h2d939fa01bd9a61a", "::#h68392171da9f2c83", "::#hd48842da024493ff",
    };
    int k;
    for (k = 0; k < 7; k++) {
        if (rtNameEndsWith(action, kCalls[k])) {
            return k;
        }
    }
    return -1;
}

/* once the reader and the flag bridge are ready (tried each frame until then; never waits) */
static void scriptSwitches(void) {
    const RtStmt* st = NULL;
    int n, i, taken = 0, unsure = 0, plays = 0, seq;
    if (R.scriptsDone) {
        return;
    }
    if (portRemakeScriptReady() < 0) {
        R.scriptsDone = 1; /* (no readable scripts: the list stands. REMAKE_GAP(9.3): the remake has them on) */
        return;
    }
    if (!portRemakeBridgeReady() || !portRemakeCamScriptTake()) {
        return;
    }
    if (scriptedStates() && !R.flipRoom) {
        for (i = 0; i < curveCount(); i++) {
            R.on[i] = !isPlane(i);
        }
    }
    n = rtScriptRoom(R.room, &st);
    seq = swStoryPeek();
    for (i = 0; i < n; i++) {
        const RtStmt* s = &st[i];
        char name[0x41];
        const int kind = roadCall(s->action);
        int c, h;
        if (kind < 0) {
            continue;
        }
        if (!literalArg(s, 0, name, sizeof(name)) &&
            !(triggersOn() && s->nArgs > 0 && rtScriptRoomText(R.room, s->args[0], name, sizeof(name)))) {
            unsure++; /* (a name the script works out) */
            continue;
        }
        if (kind >= 5) {
            plays++;
            continue;
        }
        if (kind < 2 && liveRoom() && (c = findCurve(name)) >= 0) {
            liveKeep(s, c, kind == 0, seq);
        }
        h = guardHolds(s, seq);
        if (h == 0) {
            continue;
        }
        if (h < 0) {
            /* a guard with parts the GameCube can't answer (a character shown, a local word, the entrance): taken
             * when the parts it can answer (the story window, the flags) hold, the way the remake's rooms are
             * set up for that part of the story */
            unsure++;
        }
        if (kind == 2 || kind == 3) {
            const size_t len = strlen(name);
            for (c = 0; c < curveCount(); c++) {
                const int match = strncmp(R.name[c], name, len) == 0;
                if (!isPlane(c)) {
                    R.on[c] = (unsigned char)(kind == 2 ? match : !match);
                }
            }
            taken++;
            continue;
        }
        if ((c = findCurve(name)) < 0) {
            continue;
        }
        if (kind == 4) {
            char* end = NULL;
            const double deg = s->nArgs > 1 ? strtod(s->args[1], &end) : 0.0;
            if (s->nArgs < 2 || end == s->args[1] || !isfinite(deg)) {
                unsure++;
                continue;
            }
            R.rotY[c] = (float)deg;
            taken++;
            continue;
        }
        if (triggerOwns(c)) {
            continue;
        }
        if (!isPlane(c)) {
            R.on[c] = (unsigned char)(kind == 0);
            taken++;
        }
    }
    portRemakeScriptUnlock();
    R.scriptsDone = 1;
    printf("[remake-cam] %s: %d curve switches from the room script (%d undecided)\n", R.room, taken, unsure);
    if (plays > 0) {
        printf("[remake-cam] %s: %d play-model calls in the room script, not applied\n", R.room, plays);
    }
    portLogFlushSoon();
}

/* ---- the front/back alley flip ---- */

static const char* gcCurveName(const CamRoadState* s) {
    const char* n;
    const char* bar;
    if (!s->on || s->cam == NULL) {
        return NULL;
    }
    n = s->cam->name;
    bar = strrchr(n, '|');
    return bar != NULL ? bar + 1 : n;
}

/* 1 a back curve, 0 a front one, -1 neither (gor_01 C_mae / C_oku, gor_02 C_ground_ma / C_ground_ok) */
static int gcSide(const char* n) {
    char part[16];
    int side = -1;
    size_t k;
    if (n == NULL) {
        return -1;
    }
    /* by the name's parts ("C", "ground", "ok"); a house's curve ("C_ie03_oku") is neither */
    while (*n != 0) {
        for (k = 0; n[k] != 0 && n[k] != '_'; k++) {
        }
        snprintf(part, sizeof(part), "%.*s", (int)(k < sizeof(part) - 1 ? k : sizeof(part) - 1), n);
        if (strncmp(part, "ie", 2) == 0) {
            return -1;
        }
        if (strcmp(part, "oku") == 0 || strcmp(part, "ok") == 0) {
            side = 1;
        } else if (strcmp(part, "mae") == 0 || strcmp(part, "ma") == 0) {
            side = 0;
        }
        n += k + (n[k] == '_');
    }
    return side;
}

static void alleyFlip(void) {
    const CamRoadWork* w = camRoadGetWorkPtr();
    const char* gc;
    int side, i;
    if (!R.flipRoom || !R.scriptsDone || envOff("TTYD_REMAKE_CAM_ALLEY")) {
        return;
    }
    gc = gcCurveName(&w->next);
    if (gc == NULL) {
        gc = gcCurveName(&w->cur);
    }
    side = gcSide(gc);
    if (side < 0 || side == R.back) {
        return;
    }
    for (i = 0; i < curveCount(); i++) {
        if (!isFrontSet(i) && !isBackSet(i)) {
            continue;
        }
        if (side == 1) {
            R.saved[i] = R.on[i];
            R.flipped[i] = 1;
            R.on[i] = isBackSet(i);
        } else if (R.flipped[i]) {
            R.on[i] = R.saved[i];
            R.flipped[i] = 0;
        }
    }
    R.back = side;
    printf("[remake-cam] %s: %s set (the GameCube road on %s)\n", R.room, side ? "back" : "front", gc);
    portLogFlushSoon();
}

/* ---- loading ---- */

static int outline(const PortRemakeCamShape* a, float (*xz)[2], int max); /* (below) */

static void loadRoom(const char* map, const char* room) {
    int i, off = 0, front = 0, back = 0;
    const char* dir = portRemake3dRootDir();
    snprintf(R.map, sizeof(R.map), "%s", map);
    snprintf(R.room, sizeof(R.room), "%s", room);
    R.tried = 1;
    R.cam = dir != NULL && dir[0] != 0 ? portRemakeCamLoadIn(dir, room) : NULL;
    if (R.cam == NULL) {
        R.cam = portRemakeCamLoad(room);
    }
    portRemakeShotsRoom(map);
    R.shotsLate = portRemakeScriptReady() != 1;
    if (R.cam == NULL || R.cam->curveNum <= 0) {
        printf("[remake-cam] %s (%s): no remake camera road; the GameCube's\n", map, room);
        portLogFlushSoon();
        return;
    }
    for (i = 0; i < curveCount(); i++) {
        memcpy(R.name[i], R.cam->curves[i].raw + R_NAME, 0x40);
        R.name[i][0x40] = 0;
        R.rotY[i] = recF(&R.cam->curves[i], R_ROT_Y);
        front += isFrontSet(i);
        back += isBackSet(i);
    }
    R.flipRoom = front > 0 && back > 0;
    startStates();
    for (i = 0; i < curveCount(); i++) {
        off += !R.on[i];
    }
    printf("[remake-cam] %s (%s): %d curves (%d off), fov %g\n", map, room, R.cam->curveNum, off, R.cam->fovY);
    if (frameLog()) {
        /* each curve as read: its key, state, pivot flags, eye placement, box and road points (remake units) */
        printf("[rcamcurve] %s place %.4f %.3f %.3f %.3f %.2f\n", room, R.place[0], R.place[1], R.place[2], R.place[3],
               R.place[4]);
        for (i = 0; i < curveCount(); i++) {
            const PortRemakeCamCurve* c = curveAt(i);
            char key[20];
            int k;
            printf("[rcamcurve] %d %s on %d flagsA %d%d%d%d height %.2f dist %.2f elev %.2f turn %.2f heads %.2f/%.2f "
                   "sides %d ceil %d floor %d box %.1f %.1f %.1f .. %.1f %.1f %.1f shapes %d points %d:",
                   i, rtNameKey(R.name[i], key), R.on[i], c->raw[R_FLAGS_A], c->raw[R_FLAGS_A + 1], c->raw[R_FLAGS_A + 2],
                   c->raw[R_FLAGS_A + 3], recF(c, R_HEIGHT), recF(c, R_DIST), recF(c, R_ANGLE), recF(c, R_TURN),
                   R.rotY[i], recF(c, R_HEADING), c->raw[R_SIDE_LIMITS], c->raw[R_CEILING_ON], c->raw[R_FLOOR_ON],
                   c->boxMin[0], c->boxMin[1], c->boxMin[2], c->boxMax[0],
                   c->boxMax[1], c->boxMax[2], c->shapeNum, c->vtxNum / 2);
            for (k = 0; k < c->vtxNum / 2 && k < 24; k++) {
                float pos[3], dir[3];
                if (portRemakeCamCurvePoint(R.cam, c, k, pos, dir)) {
                    printf(" (%.1f %.1f %.1f t%.3f n%.2f,%.2f)", pos[0], pos[1], pos[2], dir[1], dir[0], dir[2]);
                }
            }
            printf("\n[rcamcurve] %d ends %d %d limits %.2f %.2f fracs %.3f %.3f speed %.2f areas %d", i,
                   recI(c, R_END_A), recI(c, R_END_B), recF(c, R_LIM_A), recF(c, R_LIM_B), c->fracA, c->fracB,
                   recF(c, R_SPEED), c->areaNum);
            for (k = c->areaOfs; k < c->areaOfs + c->areaNum && k >= 0 && k < R.cam->areaNum; k++) {
                float xz[32][2];
                const int n = outline(&R.cam->areas[k], xz, 32);
                int v;
                printf(" [");
                for (v = 0; v < n; v++) {
                    printf(" (%.1f %.1f)", xz[v][0], xz[v][1]);
                }
                printf(" ]");
            }
            printf("\n");
        }
    }
    portLogFlushSoon();
}

/* ---- the floor under the probe ---- */

/* the height of triangle abc straight below (x, z), 1 when (x, z) is inside it */
static int triBelow(const float* a, const float* b, const float* c, float x, float z, float* y) {
    const float d = (b[2] - c[2]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[2] - c[2]);
    float u, v, w;
    if (fabsf(d) < 1e-9f) {
        return 0;
    }
    u = ((b[2] - c[2]) * (x - c[0]) + (c[0] - b[0]) * (z - c[2])) / d;
    v = ((c[2] - a[2]) * (x - c[0]) + (a[0] - c[0]) * (z - c[2])) / d;
    w = 1.0f - u - v;
    if (u < -1e-5f || v < -1e-5f || w < -1e-5f) {
        return 0;
    }
    *y = u * a[1] + v * b[1] + w * c[1];
    return 1;
}

/* the triangle fans of a shape (a floor shape or a play model) straight under p: the highest at or above *best and
 * not above p goes into *best; 1 when one did */
static int stripsUnder(const PortRemakeCamShape* sh, const float* p, float* best) {
    const PortRemakeCam* m = R.cam;
    int f, k, found = 0;
    for (f = sh->faceOfs; f < sh->faceOfs + sh->faceNum && f >= 0 && f < m->faceNum; f++) {
        const PortRemakeCamFace* fc = &m->faces[f];
        int v0;
        if (fc->num < 3 || fc->idxOfs < 0 || fc->idxOfs + fc->num > m->vtxIdxNum) {
            continue;
        }
        v0 = sh->vtxOfs + m->vtxIdx[fc->idxOfs];
        for (k = 1; k + 1 < fc->num; k++) { /* (a fan round the first vertex) */
            const int v1 = sh->vtxOfs + m->vtxIdx[fc->idxOfs + k], v2 = sh->vtxOfs + m->vtxIdx[fc->idxOfs + k + 1];
            float h;
            if (v0 < 0 || v1 < 0 || v2 < 0 || v0 >= m->vtxNum || v1 >= m->vtxNum || v2 >= m->vtxNum) {
                continue;
            }
            /* (port: a 1e-4 tolerance on the probe's height for float rounding, not the remake's; and the remake stops
             * each strip at its first hit, this takes the strip's highest: the same unless a strip's fan overlaps) */
            if (triBelow(m->vtx[v0], m->vtx[v1], m->vtx[v2], p[0], p[2], &h) && h <= p[1] + 1e-4f && h >= *best) {
                *best = h;
                found = 1;
            }
        }
    }
    return found;
}

/* the highest floor of curve i under p and at or above `from` (a curve without floor shapes: its box's bottom, when
 * that is above `from` and not above p): 1 and *y */
static int floorUnder(int i, const float* p, float from, float* y) {
    const PortRemakeCam* m = R.cam;
    const PortRemakeCamCurve* c = curveAt(i);
    int s, found = 0;
    float best = from;
    if (c->shapeNum <= 0) {
        const float bottom = recF(c, R_BOX_BOTTOM);
        if (bottom > p[1] || bottom <= from) {
            return 0;
        }
        *y = bottom;
        return 1;
    }
    for (s = c->shapeOfs; s < c->shapeOfs + c->shapeNum && s >= 0 && s < m->shapeNum; s++) {
        const PortRemakeCamShape* sh = &m->shapes[s];
        if (p[0] < sh->boxMin[0] - 1e-2f || p[0] > sh->boxMax[0] + 1e-2f || p[2] < sh->boxMin[2] - 1e-2f ||
            p[2] > sh->boxMax[2] + 1e-2f || sh->boxMin[1] > p[1]) { /* (port: a quick skip by the shape's box) */
            continue;
        }
        found |= stripsUnder(sh, p, &best);
    }
    if (found) {
        *y = best;
    }
    return found;
}

/* the switched-on curve whose floor under p (at or above `from`) is highest: its index or -1 */
static int pickAt(const float* p, float from, float* floorY) {
    int i, best = -1;
    float top = from;
    for (i = 0; i < curveCount(); i++) {
        float y;
        if (!R.on[i]) {
            continue;
        }
        if (floorUnder(i, p, top, &y)) { /* (at or above the best so far: a later curve wins a tie) */
            top = y;
            best = i;
        }
    }
    *floorY = top;
    return best;
}

/* the play model (player-volume shape) under the probe: the one whose triangles straight under it are highest, its
 * index (and that height in *y), or -1. The exact triangles, the highest wins */
static int playAt(const float* p, float* y) {
    const PortRemakeCam* m = R.cam;
    float best = -FLT_MAX;
    int i, hit = -1;
    if (envOff("TTYD_REMAKE_CAM_PLAY")) {
        return -1;
    }
    for (i = 0; i < m->playNum; i++) {
        if (stripsUnder(&m->plays[i], p, &best)) {
            hit = i;
        }
    }
    *y = best;
    return hit;
}

/* play model i holds the blends that leave it ($TTYD_REMAKE_CAM_HOLD=0: none does) */
static int playHolds(int i) {
    return i >= 0 && i < R.cam->playNum && R.cam->plays[i].raw[PLAY_HOLD] != 0 && !envOff("TTYD_REMAKE_CAM_HOLD");
}

static const float kRound[9][2] = {{0, 0}, {1, 0}, {-1, 0}, {0, 1}, {0, -1},
                                   {DIAGONAL, DIAGONAL}, {DIAGONAL, -DIAGONAL}, {-DIAGONAL, DIAGONAL}, {-DIAGONAL, -DIAGONAL}};

/* the per-frame search with a probe radius r: the probe and the eight points r round it, the highest floor */
static int pickNine(const float* probe, float r, float from, float* floorY) {
    int i, best = -1;
    float top = from;
    for (i = 0; i < 9; i++) {
        const float p[3] = {probe[0] + kRound[i][0] * r, probe[1], probe[2] + kRound[i][1] * r};
        float y;
        const int c = pickAt(p, from, &y);
        if (c >= 0 && (best < 0 || y > top)) {
            top = y;
            best = c;
        }
    }
    *floorY = top;
    return best;
}

/* standing on a play model (play >= 0, its height playY), a floor-height curve reads its floor again from the model's
 * height (only from floor shapes: a shapeless curve keeps its floor) */
static void floorOnModel(int i, const float* probe, int play, float playY, float* floorY) {
    float y;
    if (play >= 0 && floorPivot(curveAt(i)) && curveAt(i)->shapeNum > 0 && floorUnder(i, probe, playY, &y)) {
        *floorY = y;
    }
}

/* Mario brought back after a fall or spikes (mot_damage.c and mario_motion.c's pit: he drops in over the place he returns
 * to and lands): once, on the frame he lands, the search looks wider, at the probe and eight points round it, from a
 * little under the play model below him, each from the best height so far. What it finds becomes the curve and floor
 * held, then the frame's own search runs: only a place at the very edge of a road's floor, which the one probe misses,
 * comes out different. $TTYD_REMAKE_CAM_WIDE=0: never */
#define WIDE_RADIUS 0.9f       /* (port: our own choice, about half Mario's width, remake units) */
#define WIDE_BELOW 0.5f        /* (port: our own choice) */
static int landedBack(void) {
    static int on = -1, was;
    const MarioWork* mario = marioGetPtr();
    const int sub = (s32)mario->currSubMotionId;
    const int landed = ((mario->currMotionId == MARIO_MOTION_DAMAGE || mario->currMotionId == MARIO_MOTION_DAMAGE_TOGE) &&
                        sub >= 30) ||
                       (mario->currMotionId == MARIO_MOTION_BOTTOMLESS && sub >= 10);
    const int now = landed && !was;
    if (on < 0) {
        on = !envOff("TTYD_REMAKE_CAM_WIDE");
    }
    was = landed;
    return on && now;
}

static int pickWide(const float* probe, int play, float playY, float* floorY) {
    float top = play >= 0 ? playY - WIDE_BELOW : -FLT_MAX;
    int i, best = -1;
    for (i = 0; i < 9; i++) {
        const float p[3] = {probe[0] + kRound[i][0] * WIDE_RADIUS, probe[1], probe[2] + kRound[i][1] * WIDE_RADIUS};
        float y;
        const int c = pickAt(p, top, &y);
        if (c >= 0) {
            top = y;
            best = c;
        }
    }
    *floorY = top;
    return best;
}

/* the curve for this frame (the bottom layer searching): every switched-on curve, the highest
 * floor under the probe wins. Standing on a play model (play >= 0, its height playY) the search only takes floors at
 * or above the model, and finding none keeps the current curve; a floor-height current curve then reads its floor
 * again from the model's height. Nothing found keeps the current curve and its floor (*floorY = curFloor). -1: no
 * curve yet */
static int pick(const float* probe, int current, float curFloor, int play, float playY, float* floorY) {
    const float from = current >= 0 && play >= 0 ? playY : -FLT_MAX;
    float y;
    int c;
    *floorY = curFloor;
    if (current >= 0) {
        floorOnModel(current, probe, play, playY, floorY);
    }
    c = probeRadius() > 0.0f ? pickNine(probe, probeRadius(), from, &y) : pickAt(probe, from, &y);
    if (c < 0) {
        return current;
    }
    *floorY = y;
    return c;
}

/* ---- following a curve ---- */

typedef struct Foot {
    float pos[2];  /* the pivot, horizontally */
    float tan[2];  /* the road's direction there */
    float t;
    int seg;       /* the segment (its first point's index) */
    int held;
} Foot;

static float len2(float x, float z) {
    return sqrtf(x * x + z * z);
}

static void unit(float* v) {
    const float l = len2(v[0], v[1]);
    if (l > 1e-9f) {
        v[0] /= l;
        v[1] /= l;
    }
}

/* the side offset s along the road's left (-tz, tx), held to the limits */
static float sideHeld(const PortRemakeCam* m, const PortRemakeCamCurve* c, float s, float t, int* held) {
    float a, b;
    if (!sideLimited(c)) {
        return s;
    }
    a = hooked(m, c, R_LIM_A, R_LIM_A_ANIM, t);
    b = hooked(m, c, R_LIM_B, R_LIM_B_ANIM, t);
    if (s > b) {
        *held = 1;
        return b;
    }
    if (s < -a) {
        *held = 1;
        return -a;
    }
    return s;
}

/* q (x, z) onto curve i: 1 and *out */
static int project(int i, const float* q, Foot* out) {
    const PortRemakeCam* m = R.cam;
    const PortRemakeCamCurve* c = curveAt(i);
    const int half = c->vtxNum / 2;
    float best = FLT_MAX;
    float tA, tB, pa[3], da[3];
    int k, found = 0;
    if (half < 2 || c->vtxOfs < 0 || c->vtxOfs + c->vtxNum > m->pointNum) {
        return 0;
    }
    for (k = 0; k + 1 < half; k++) {
        const float* p0 = m->points[c->vtxOfs + k];
        const float* p1 = m->points[c->vtxOfs + k + 1];
        const float* d0 = m->points[c->vtxOfs + half + k];
        const float* d1 = m->points[c->vtxOfs + half + k + 1];
        float t0[2] = {d0[0], d0[2]}, t1[2] = {d1[0], d1[2]};
        float foot[2], tan[2], s, side, r;
        if (fabsf(d1[1] - d0[1]) < 1e-6f) {
            continue; /* (a corner joint with no length) */
        }
        unit(t0);
        unit(t1);
        if (t0[0] * (q[0] - p0[0]) + t0[1] * (q[1] - p0[2]) < 0.0f ||
            t1[0] * (q[0] - p1[0]) + t1[1] * (q[1] - p1[2]) > 0.0f) {
            continue; /* (not in front of both ends) */
        }
        if (fabsf(t0[0] * t1[1] - t0[1] * t1[0]) < 1e-3f) {
            const float ex = p1[0] - p0[0], ez = p1[2] - p0[2], el = ex * ex + ez * ez;
            if (el < 1e-12f) {
                continue;
            }
            s = ((q[0] - p0[0]) * ex + (q[1] - p0[2]) * ez) / el;
            foot[0] = p0[0] + s * ex;
            foot[1] = p0[2] + s * ez;
            tan[0] = t0[0] + s * (t1[0] - t0[0]);
            tan[1] = t0[1] + s * (t1[1] - t0[1]);
            unit(tan);
        } else {
            /* a bend: an arc round where the two ends' sideways lines meet */
            const float n0[2] = {-t0[1], t0[0]}, n1[2] = {-t1[1], t1[0]};
            const float det = n0[0] * (-n1[1]) - n0[1] * (-n1[0]);
            float a, cx, cz, r0, r1, rq, w0, w1, rx, rz;
            if (fabsf(det) < 1e-9f) {
                continue;
            }
            a = ((p1[0] - p0[0]) * (-n1[1]) - (p1[2] - p0[2]) * (-n1[0])) / det;
            cx = p0[0] + a * n0[0];
            cz = p0[2] + a * n0[1];
            r0 = len2(p0[0] - cx, p0[2] - cz);
            r1 = len2(p1[0] - cx, p1[2] - cz);
            rq = len2(q[0] - cx, q[1] - cz);
            if (rq < 1e-6f || r0 < 1e-6f || r1 < 1e-6f) {
                continue;
            }
            rx = (q[0] - cx) / rq;
            rz = (q[1] - cz) / rq;
            w0 = acosf(fmaxf(-1.0f, fminf(1.0f, ((p0[0] - cx) * rx + (p0[2] - cz) * rz) / r0)));
            w1 = acosf(fmaxf(-1.0f, fminf(1.0f, ((p1[0] - cx) * rx + (p1[2] - cz) * rz) / r1)));
            s = w0 + w1 > 1e-9f ? w0 / (w0 + w1) : 0.0f;
            r = r0 + s * (r1 - r0);
            foot[0] = cx + rx * r;
            foot[1] = cz + rz * r;
            tan[0] = -rz;
            tan[1] = rx;
            if (tan[0] * (t0[0] + t1[0]) + tan[1] * (t0[1] + t1[1]) < 0.0f) {
                tan[0] = -tan[0];
                tan[1] = -tan[1];
            }
        }
        side = (q[0] - foot[0]) * -tan[1] + (q[1] - foot[1]) * tan[0];
        if (fabsf(side) >= best) {
            continue;
        }
        best = fabsf(side);
        found = 1;
        out->t = d0[1] + s * (d1[1] - d0[1]);
        out->seg = k;
        out->held = 0;
        side = sideHeld(m, c, side, out->t, &out->held);
        out->pos[0] = foot[0] - tan[1] * side;
        out->pos[1] = foot[1] + tan[0] * side;
        out->tan[0] = tan[0];
        out->tan[1] = tan[1];
    }
    if (!found) {
        return 0;
    }
    /* past the usable stretch: held at its end point. Only with side limits on (the ends
     * and the sides are one switch) */
    if (sideLimited(c) && portRemakeCamCurvePoint(m, c, recI(c, R_END_A), pa, da)) {
        tA = da[1];
        if (out->t < tA) {
            float t2[2] = {da[0], da[2]};
            float side;
            unit(t2);
            side = (q[0] - pa[0]) * -t2[1] + (q[1] - pa[2]) * t2[0];
            out->held = 1;
            side = sideHeld(m, c, side, tA, &out->held);
            out->t = tA;
            out->seg = recI(c, R_END_A);
            out->pos[0] = pa[0] - t2[1] * side;
            out->pos[1] = pa[2] + t2[0] * side;
            out->tan[0] = t2[0];
            out->tan[1] = t2[1];
        }
    }
    if (sideLimited(c) && portRemakeCamCurvePoint(m, c, recI(c, R_END_B), pa, da)) {
        tB = da[1];
        if (out->t > tB) {
            float t2[2] = {da[0], da[2]};
            float side;
            unit(t2);
            side = (q[0] - pa[0]) * -t2[1] + (q[1] - pa[2]) * t2[0];
            out->held = 1;
            side = sideHeld(m, c, side, tB, &out->held);
            out->t = tB;
            out->seg = recI(c, R_END_B);
            out->pos[0] = pa[0] - t2[1] * side;
            out->pos[1] = pa[2] + t2[0] * side;
            out->tan[0] = t2[0];
            out->tan[1] = t2[1];
        }
    }
    return 1;
}

/* the outline of area a (its first half of points, repeats dropped): the vertex count into xz (up to max) */
static int outline(const PortRemakeCamShape* a, float (*xz)[2], int max) {
    const PortRemakeCam* m = R.cam;
    const int half = a->vtxNum / 2;
    int k, n = 0;
    if (a->vtxOfs < 0 || a->vtxOfs + a->vtxNum > m->pointNum) {
        return 0;
    }
    for (k = 0; k < half && n < max; k++) {
        const float* p = m->points[a->vtxOfs + k];
        if (n > 0 && fabsf(p[0] - xz[n - 1][0]) < 1e-4f && fabsf(p[2] - xz[n - 1][1]) < 1e-4f) {
            continue;
        }
        xz[n][0] = p[0];
        xz[n][1] = p[2];
        n++;
    }
    if (n > 1 && fabsf(xz[0][0] - xz[n - 1][0]) < 1e-4f && fabsf(xz[0][1] - xz[n - 1][1]) < 1e-4f) {
        n--;
    }
    return n;
}

/* p into curve i's clamp outlines: 1 when it was moved */
static int clampInto(int i, float* p) {
    const PortRemakeCam* m = R.cam;
    const PortRemakeCamCurve* c = curveAt(i);
    float bestD = FLT_MAX, best[2] = {p[0], p[1]};
    int a, k, have = 0;
    for (a = c->areaOfs; a < c->areaOfs + c->areaNum && a >= 0 && a < m->areaNum; a++) {
        float xz[128][2];
        const int n = outline(&m->areas[a], xz, 128);
        int inside = 0;
        if (n < 3) {
            continue;
        }
        have = 1;
        for (k = 0; k < n; k++) { /* (even-odd) */
            const float* u = xz[k];
            const float* v = xz[(k + 1) % n];
            if ((u[1] > p[1]) != (v[1] > p[1]) && p[0] < u[0] + (p[1] - u[1]) * (v[0] - u[0]) / (v[1] - u[1])) {
                inside = !inside;
            }
        }
        if (inside) {
            return 0;
        }
        for (k = 0; k < n; k++) {
            const float* u = xz[k];
            const float* v = xz[(k + 1) % n];
            const float ex = v[0] - u[0], ez = v[1] - u[1], el = ex * ex + ez * ez;
            float s = el > 1e-12f ? ((p[0] - u[0]) * ex + (p[1] - u[1]) * ez) / el : 0.0f;
            float x, z, d;
            s = s < 0.0f ? 0.0f : s > 1.0f ? 1.0f : s;
            x = u[0] + s * ex;
            z = u[1] + s * ez;
            d = (x - p[0]) * (x - p[0]) + (z - p[1]) * (z - p[1]);
            if (d < bestD) {
                bestD = d;
                best[0] = x;
                best[1] = z;
            }
        }
    }
    if (!have) {
        return 0;
    }
    p[0] = best[0];
    p[1] = best[1];
    return 1;
}

/* (tests) $TTYD_REMAKE_CAM_BLENDONCE=0: whether a blend moves the pivot is asked every frame, a clamp counting as held */
static int blendOnce(void) {
    static int on = -1;
    if (on < 0) {
        on = !envOff("TTYD_REMAKE_CAM_BLENDONCE");
    }
    return on;
}

/* q (x, z) onto curve i and into its clamp outlines: 1 and *f (*clamped: an outline pulled it), 0 nowhere on it */
static int placeOn(int i, const float* q, Foot* f, int* clamped) {
    int round;
    *clamped = 0;
    if (!project(i, q, f)) {
        return 0;
    }
    for (round = 0; round < CLAMP_ROUNDS; round++) {
        float p[2] = {f->pos[0], f->pos[1]};
        Foot g;
        if (!clampInto(i, p) || (fabsf(p[0] - f->pos[0]) < 1e-4f && fabsf(p[1] - f->pos[1]) < 1e-4f)) {
            break;
        }
        *clamped = 1;
        if (!project(i, p, &g)) {
            f->pos[0] = p[0];
            f->pos[1] = p[1];
            break;
        }
        g.held |= f->held; /* (a road's end or a side limit it was held at before the pull still counts) */
        *f = g;
    }
    return 1;
}

/* the picture's width over its height for the view's lead: the real one, a frame narrower than 16:9 counted as 16:9
 * (fitAspect shows the 16:9 width there) */
static float leadAspect(void) {
    const float aspect = portWidescreenAspect(), wide = 16.0f / 9.0f;
    return aspect > wide ? aspect : wide;
}

/* one curve's pose for target tgt (remake units), its floor floorY. shift: how far the view leads him, % of half the
 * picture's width at this curve's own distance (0 none): distance, pitch, turn and heading are the unshifted target's,
 * then the target moved along that heading's sideways axis gives the pivot's place. oldHead (tests, else NULL): the
 * old lead, shift a length along that heading. 0: the target projects nowhere on it */
static int poseOn(int i, const float* tgt, float floorY, float shift, const float* oldHead, Pose* o) {
    const PortRemakeCam* m = R.cam;
    const PortRemakeCamCurve* c = curveAt(i);
    float q[2] = {tgt[0], tgt[2]}, n[2], y, turnTo, a;
    Foot f;
    int clamped;
    if (oldHead != NULL) {
        q[0] += shift * sinf(*oldHead);
        q[1] -= shift * cosf(*oldHead);
    }
    if (!placeOn(i, q, &f, &clamped)) {
        return 0;
    }
    /* the height */
    if (!heightFromCurve(c)) {
        y = tgt[1] + (targetPlus(c) ? recF(c, R_HEIGHT) : 0.0f);
    } else if (heightOnFloor(c)) {
        y = floorY + recF(c, R_HEIGHT);
    } else {
        y = recF(c, R_HEIGHT);
    }
    if (c->raw[R_CEILING_ON] && y > recF(c, R_CEILING)) {
        y = recF(c, R_CEILING);
    }
    if (c->raw[R_FLOOR_ON] && y < recF(c, R_FLOOR)) {
        y = recF(c, R_FLOOR);
    }
    /* the direction: the road's left (with the fixed direction, the left of a road running along world +X), turned
     * by the base heading less the offset. The side was settled by comparing frames */
    if (fixedDirection(c)) {
        f.tan[0] = 1.0f;
        f.tan[1] = 0.0f;
    }
    n[0] = -f.tan[1];
    n[1] = f.tan[0];
    turnTo = DEG(R.rotY[i] - hooked(m, c, R_HEADING, R_HEADING + 4, f.t));
    a = atan2f(n[1], n[0]) + turnTo;
    o->head = a;
    o->dist = hooked(m, c, R_DIST, R_DIST + 4, f.t);
    if (oldHead == NULL && shift != 0.0f) {
        const float move = shift / 100.0f * o->dist * tanf(DEG(0.5f * m->fovY)) * leadAspect();
        Foot led;
        int pulled;
        q[0] += move * sinf(a);
        q[1] -= move * cosf(a);
        if (placeOn(i, q, &led, &pulled)) { /* (only the place and whether it's held) */
            f.pos[0] = led.pos[0];
            f.pos[1] = led.pos[1];
            f.held = led.held;
            clamped = pulled;
        } else {
            f.held = 0;
            clamped = 0;
        }
    }
    o->piv[0] = f.pos[0];
    o->piv[1] = y;
    o->piv[2] = f.pos[1];
    o->elev = hooked(m, c, R_ANGLE, R_ANGLE + 4, f.t);
    o->turn = hooked(m, c, R_TURN, R_TURN + 4, f.t);
    o->seg = f.seg;
    /* the pivot blends with a hold (an end, a side limit), a curve height or a sideways shift, or once a clamp outline
     * pulled it off Mario; the target's own height raised does not count */
    o->stiff = f.held || clamped || heightFromCurve(c) || recF(c, R_SHIFT) != 0.0f;
    return 1;
}

static float wrapAngle(float a) {
    while (a > FOLLOW_PI) {
        a -= 2.0f * FOLLOW_PI;
    }
    while (a < -FOLLOW_PI) {
        a += 2.0f * FOLLOW_PI;
    }
    return a;
}

static float ease(float p) {
    return 0.5f - 0.5f * cosf(FOLLOW_PI * (p < 0.0f ? 0.0f : p > 1.0f ? 1.0f : p));
}

/* b over a, w of the way; blendPos: the pivot too (else it is b's at once) */
static void mix(Pose* a, const Pose* b, float w, int blendPos) {
    int k;
    if (blendPos) {
        for (k = 0; k < 3; k++) {
            a->piv[k] += (b->piv[k] - a->piv[k]) * w;
        }
    } else {
        memcpy(a->piv, b->piv, sizeof(a->piv));
    }
    a->head += wrapAngle(b->head - a->head) * w;
    a->dist += (b->dist - a->dist) * w;
    a->elev += (b->elev - a->elev) * w;
    a->turn += (b->turn - a->turn) * w;
    a->stiff = a->stiff || b->stiff;
}

/* how long a blend from a to b runs (60 fps frames); 0 follows at once (never with noSnap: leaving a hold-blend play
 * model). The weighted parts, the largest, held between BLEND_MIN and BLEND_CAP, over the curve's speed */
static float blendFrames(const Pose* a, const Pose* b, int curve, int noSnap) {
    const float d = b->dist; /* (the eye's arc is along the new distance) */
    const float arcHead = d * fabsf(wrapAngle(b->head - a->head));
    const float arcElev = d * fabsf(DEG(b->elev - a->elev));
    const float arcTurn = d * fabsf(DEG(b->turn - a->turn));
    const float across = len2(b->piv[0] - a->piv[0], b->piv[2] - a->piv[2]);
    const float up = fabsf(b->piv[1] - a->piv[1]);
    float f, speed;
    f = BLEND_HEAD * arcHead;
    f = fmaxf(f, BLEND_ELEV * arcElev);
    f = fmaxf(f, BLEND_TURN * arcTurn);
    f = fmaxf(f, BLEND_DIST * fabsf(b->dist - a->dist));
    if (!noSnap && f < SNAP_SWING && across < SNAP_ACROSS && up < SNAP_UP) {
        return 0.0f;
    }
    f = fmaxf(f, BLEND_PIVOT * across);
    f = fmaxf(f, BLEND_PIVOT * up);
    f = f > BLEND_CAP ? BLEND_CAP : f < BLEND_MIN ? BLEND_MIN : f;
    speed = recF(curveAt(curve), R_SPEED);
    return f / (speed > 0.0f ? speed : 1.0f);
}

/* the target height an older layer l poses with under the newer one: Mario's own, but not past the height the newer
 * curve sets, so that leaving a curve that follows his height for one that doesn't has no overshoot. Not for a curve
 * that adds to the target's height ($TTYD_REMAKE_CAM_HEIGHTSTOP=0: never) */
static float heightStop(const Layer* l, const Layer* newer, float y) {
    static int on = -1;
    if (on < 0) {
        on = !envOff("TTYD_REMAKE_CAM_HEIGHTSTOP");
    }
    if (!on || l->stepY == 0.0f || !heightFromCurve(curveAt(newer->curve)) || targetPlus(curveAt(l->curve))) {
        return y;
    }
    return l->stepY < 0.0f ? fmaxf(y, newer->pose.piv[1]) : fminf(y, newer->pose.piv[1]);
}

/* Flurrie's gust moves the view the way she faces, on every curve: it waits and closes in as Mario's lead does
 * (cam_shift.c), a step a frame, and goes back as a lead past its limit does (cam_shift.c's remakeLead). A share of half
 * the picture's width in percent, as the lead is. The amounts are the port's own choice */
#define GUST_GOAL 25.0f        /* a quarter of the way to the picture's edge */
#define GUST_STEPS 1.0f
#define GUST_FADE 0.75f        /* what is left of the goal after a frame */
#define GUST_WAIT 300.0f       /* these four are cam_shift.c's */
#define GUST_FILL 25.0f
#define GUST_EASE 0.002f
#define GUST_MOST 3.0f
static void gustStep(int side, float frames) {
    float goal, back;
    if (side != 0) {
        if (side != S.gustSide) {
            S.gustWait = S.gustSpeed = S.gustPart = 0.0f;
        }
        S.gustSide = side;
        S.gustGoal = (float)side * GUST_GOAL;
        S.gustPart += GUST_STEPS * frames;
        while (S.gustPart >= 1.0f) {
            float move;
            S.gustPart -= 1.0f;
            if (S.gustWait < GUST_WAIT) {
                S.gustWait += GUST_FILL;
                continue;
            }
            S.gustSpeed = fminf(S.gustSpeed + GUST_EASE, 1.0f);
            move = S.gustSpeed * (S.gustGoal - S.gust);
            S.gust += fmaxf(-GUST_MOST, fminf(move, GUST_MOST));
        }
        return;
    }
    S.gustWait = S.gustSpeed = S.gustPart = 0.0f;
    S.gustSide = 0;
    S.gustGoal *= powf(GUST_FADE, frames);
    if (fabsf(S.gustGoal) < 0.01f) {
        S.gustGoal = 0.0f;
    }
    back = 1.0f - powf(1.0f - PORT_LEAD_BACK, frames);
    if (S.gust > 0.0f) {
        goal = fmaxf(S.gustGoal, 0.0f);
        if (S.gust > goal) {
            S.gust = fmaxf(S.gust + (goal - PORT_LEAD_PAST - S.gust) * back, goal);
        }
    } else if (S.gust < 0.0f) {
        goal = fminf(S.gustGoal, 0.0f);
        if (S.gust < goal) {
            S.gust = fminf(S.gust + (goal + PORT_LEAD_PAST - S.gust) * back, goal);
        }
    }
}

static void composite(Pose* out) {
    int i;
    *out = R.layer[0].pose;
    for (i = 1; i < R.layers; i++) {
        mix(out, &R.layer[i].pose, ease(R.layer[i].p),
            blendOnce() ? R.layer[i].blendPos : out->stiff || R.layer[i].pose.stiff);
    }
}

/* the eye and look-at of a pose (remake units) */
static void eyeOf(const Pose* p, float* eye, float* at) {
    const float dx = cosf(p->head), dz = sinf(p->head), e = DEG(p->elev), t = DEG(p->turn);
    const float off[3] = {dx * p->dist * cosf(e), p->dist * sinf(e), dz * p->dist * cosf(e)};
    const float k[3] = {-dz, 0.0f, dx}; /* the sideways axis */
    const float v[3] = {-off[0], -off[1], -off[2]};
    const float kv = k[0] * v[0] + k[2] * v[2];
    const float cr[3] = {k[1] * v[2] - k[2] * v[1], k[2] * v[0] - k[0] * v[2], k[0] * v[1] - k[1] * v[0]};
    int j;
    for (j = 0; j < 3; j++) {
        eye[j] = p->piv[j] + off[j];
        at[j] = eye[j] + v[j] * cosf(t) + cr[j] * sinf(t) + k[j] * kv * (1.0f - cosf(t));
    }
}

/* narrower than 16:9: the eye back along the line of sight until the frame at the look-at is as wide as 16:9's,
 * both raised so the frame's bottom edge stays (all the extra picture above). 1 when moved */
static int fitAspect(float* eye, float* at, float fovY) {
    const float aspect = portWidescreenAspect(), wide = 16.0f / 9.0f;
    float f[3], dist, k, up[3], right[3], lift, rl;
    int j;
    if (!(aspect > 0.21f) || aspect >= wide - 1e-2f || fovY <= 0.0f) {
        return 0;
    }
    for (j = 0; j < 3; j++) {
        f[j] = at[j] - eye[j];
    }
    dist = sqrtf(f[0] * f[0] + f[1] * f[1] + f[2] * f[2]);
    if (dist < 1e-4f) {
        return 0;
    }
    k = wide / aspect;
    k = k > FIT_MAX ? FIT_MAX : k;
    for (j = 0; j < 3; j++) {
        f[j] /= dist;
    }
    right[0] = -f[2];
    right[1] = 0.0f;
    right[2] = f[0];
    rl = len2(right[0], right[2]);
    if (rl < 1e-6f) {
        return 0;
    }
    right[0] /= rl;
    right[2] /= rl;
    up[0] = right[1] * f[2] - right[2] * f[1];
    up[1] = right[2] * f[0] - right[0] * f[2];
    up[2] = right[0] * f[1] - right[1] * f[0];
    if (up[1] < 0.0f) {
        for (j = 0; j < 3; j++) {
            up[j] = -up[j];
        }
    }
    lift = (k - 1.0f) * dist * tanf(DEG(0.5f * fovY));
    for (j = 0; j < 3; j++) {
        eye[j] = at[j] - f[j] * dist * k + up[j] * lift;
        at[j] += up[j] * lift;
    }
    return 1;
}

int portRemakeShotFit(float pos[3], float at[3], int road) {
    float eye[3], look[3], orig[3], g[3];
    int j;
    if (road) {
        /* (the road's last view: fitted already, its fog eye the road's) */
        sShotFit = sHaveFog;
        for (j = 0; j < 3; j++) {
            sShotFogOff[j] = sHaveFog ? sFogEye[j] - sLastEye[j] : 0.0f;
        }
        return 0;
    }
    sShotFit = 0;
    if (R.cam == NULL || R.place[0] == 0.0f) {
        return 0;
    }
    toRemake(pos, eye);
    toRemake(at, look);
    memcpy(orig, eye, sizeof(orig));
    if (!fitAspect(eye, look, R.cam->fovY)) {
        return 0;
    }
    toGc(eye, pos);
    toGc(look, at);
    toGc(orig, g);
    for (j = 0; j < 3; j++) {
        sShotFogOff[j] = g[j] - pos[j];
    }
    sShotFit = 1;
    return 1;
}

static void setOut(struct CameraParams* out, const float* eye, const float* at, const float* fogEye, float fov) {
    float g[3];
    toGc(eye, g);
    out->pos.x = g[0];
    out->pos.y = g[1];
    out->pos.z = g[2];
    memcpy(sLastEye, g, sizeof(g));
    toGc(at, g);
    out->at.x = g[0];
    out->at.y = g[1];
    out->at.z = g[2];
    memcpy(sLastAt, g, sizeof(g));
    sHaveLast = 1;
    sHaveFog = fogEye != NULL;
    if (fogEye != NULL) {
        toGc(fogEye, sFogEye);
    }
    if (fov > 0.0f) {
        out->fovY = fov;
    }
    sActive = 1;
}

/* a room whose road is only the placeholder curve, with $TTYD_REMAKE_CAM_RSERVE=0: the room's resting shot carried
 * with Mario (the old stand-in). 1 written */
static int restShot(struct CameraParams* out, const float* tgt, const float* probe) {
    float eye[3], at[3], orig[3];
    int r, fit;
    if (R.rest == 0) {
        r = portRemakeShotRest(tgt, eye, at);
        if (r < 0) {
            return 0; /* (the reader busy: asked again next frame) */
        }
        R.rest = -1;
        if (r == 1 && at[1] - probe[1] <= REST_TOO_HIGH) {
            int j;
            for (j = 0; j < 3; j++) {
                R.restOff[j] = eye[j] - at[j];
            }
            R.restRise = at[1] - probe[1] > 0.0f ? at[1] - probe[1] : 0.0f;
            R.rest = 1;
        }
        printf("[remake-cam] %s: placeholder road; %s\n", R.room,
               R.rest == 1 ? "the room's resting shot carried with Mario" : "no resting shot, the GameCube's");
        portLogFlushSoon();
    }
    if (R.rest != 1) {
        return 0;
    }
    at[0] = tgt[0];
    at[1] = probe[1] + R.restRise;
    at[2] = tgt[2];
    eye[0] = at[0] + R.restOff[0];
    eye[1] = at[1] + R.restOff[1];
    eye[2] = at[2] + R.restOff[2];
    memcpy(orig, eye, sizeof(orig));
    fit = fitAspect(eye, at, R.cam->fovY);
    setOut(out, eye, at, fit ? orig : NULL, R.cam->fovY);
    S.shiftRate = 0.0f;
    return 1;
}

static int placeholderOnly(void) {
    return curveCount() == 1 && rtNameEq("#h24572aed81e79813", R.name[0]);
}

/* The camera follows a point on a leash, not Mario himself: it stays while he is within LEASH of it, across,
 * and is pulled along behind him at that distance otherwise. tgt (remake units) takes its lag;
 * Mario's height and the floor probe stay his own. Only while the camera follows Mario: a script's anchor takes the
 * lag's share away as it takes his, and co-op's or a frozen target eases it out, so nothing jumps either way.
 * Only the camera's own frame does this, asked for gx, gz: a door or a script asking for a view elsewhere gets none.
 * $TTYD_REMAKE_CAM_LEASH=0: the target is Mario */
#define LEASH 0.8f             /* (port: our own choice, about four frames of Mario's walk, remake units) */
#define LEASH_WARP 12.0f       /* farther than this in one frame: he was put somewhere else */
#define LEASH_NEAR 30.0f       /* the target this near him (GameCube units) is still him: a platform, a small co-op pan */
#define LEASH_OUT 0.9f         /* the lag left after a frame while something else decides the target */
static void leashStep(const CameraEntry* cam, float gx, float gz, float frames, float* tgt) {
    static int on = -1;
    const MarioWork* mario = marioGetPtr();
    float gcM[3], m[3], dx, dz, d, share;
    if (on < 0) {
        on = !envOff("TTYD_REMAKE_CAM_LEASH");
    }
    if (!on || cam->mode != 1 || gx != cam->blendPos.x || gz != cam->blendPos.z) {
        return;
    }
    if (sSnap) {
        S.leashOn = 0; /* (a warp or a road reset: the point goes to him) */
    }
    gcM[0] = cam->marioPos.x, gcM[1] = cam->marioPos.y, gcM[2] = cam->marioPos.z;
    toRemake(gcM, m);
    /* (the target the camera driver took from marioUpdateCam: his place, and the GameCube's own lead where one is on) */
    d = LEASH_NEAR + fabsf(mario->camShiftX) + fabsf(mario->camShiftZ);
    if (S.leashOn && len2(gcM[0] - mario->position.x, gcM[2] - mario->position.z) > d) {
        S.lag[0] *= powf(LEASH_OUT, frames);
        S.lag[1] *= powf(LEASH_OUT, frames);
        S.leash[0] = m[0] + S.lag[0];
        S.leash[1] = m[2] + S.lag[1];
    } else {
        dx = S.leash[0] - m[0];
        dz = S.leash[1] - m[2];
        d = len2(dx, dz);
        if (!S.leashOn || d > LEASH_WARP) {
            dx = dz = 0.0f;
            S.leashOn = 1;
        } else if (d > LEASH) {
            dx *= LEASH / d;
            dz *= LEASH / d;
        }
        S.lag[0] = dx;
        S.lag[1] = dz;
        S.leash[0] = m[0] + dx;
        S.leash[1] = m[2] + dz;
    }
    /* (camdrv.c's cam3dMain: his share of a target blended with a script's anchor; none between two anchors) */
    share = cam->stateB == 3 ? 0.0f
                             : 1.0f - intplGetValue(cam->curveB, 0.0f, 1.0f, (s32)(100000.0f * cam->progressB), 100000);
    tgt[0] += S.lag[0] * share;
    tgt[2] += S.lag[1] * share;
}

int portRemakeRoadMain(struct CameraParams* out, float a, float b, float c, float d, float e, float f, float g) {
    const char* map = NULL;
    const char* room = NULL;
    const float gcT[3] = {a, b, c}, gcP[3] = {d, e, f};
    float tgt[3], probe[3], search[3], floorY = 0.0f, frames, eye[3], at[3], fogEye[3], shift = 0.0f, playY = 0.0f;
    float place[5];
    const int chosen = portRemakeMapsChosen();
    int curve, i, top, fit, play, playWas, snap, oldLead;
    Pose now, fresh;
    Layer nl;
    const int wasActive = sActive;
    sActive = 0;
    if (sMapsWere == 1 && !chosen) {
        /* Remake maps off: let go of the script rows and the room, so all of it is read again when it's back */
        dropRoom();
        portRemakeShotsRoom("");
        portRemakeScriptRestart();
    }
    sMapsWere = chosen;
    if (portRemakeRoadOn() && chosen && portRemakeCamScriptTake()) {
        portRemakeScriptUnlock(); /* (only started early: a room's opening shot needs the rows) */
    }
    if (!portRemakeRoadOn() || rtRemakeVersion() == RT_REMAKE_UNSUPPORTED || !portRemake3dRoomPlace(&map, &room, place) ||
        place[0] == 0.0f || map == NULL || room == NULL) {
        return 0;
    }
    if (!R.tried || strcmp(R.map, map) != 0 || strcmp(R.room, room) != 0) {
        dropRoom();
        memcpy(R.place, place, sizeof(place));
        loadRoom(map, room);
    }
    memcpy(R.place, place, sizeof(place));
    if (R.cam == NULL || curveCount() <= 0) {
        return 0;
    }
    if (!wasActive) {
        followReset(); /* (another camera's frame before this one: the look turned on, or a room without a curve yet) */
    }
    toRemake(gcT, tgt);
    toRemake(gcP, probe);
    memcpy(search, probe, sizeof(search));
    search[1] += PORT_PROBE_FIT;
    frames = 1.0f;
    if (R.haveTime) {
        frames = getV60FPS(1.0f, R.time, gp->renderFieldTime);
        frames = frames < 0.0f ? 0.0f : frames > STEP_FRAMES_MAX ? STEP_FRAMES_MAX : frames;
    }
    R.time = gp->renderFieldTime;
    R.haveTime = 1;
    leashStep(camGetPtr(CAMERA_3D), a, c, frames, tgt);
    if (R.shotsLate && portRemakeScriptReady() == 1) {
        R.shotsLate = 0;
        portRemakeShotsRoom("");
        portRemakeShotsRoom(R.map);
    }
    /* a room whose road is only the placeholder curve (13 rooms share one stock record: a line along world x at y 0,
     * z 0 from -100 to 100, distance 60, elevation 16, look-at turn -6, no floor shapes) rests on that curve like any
     * road: it follows Mario, no script places a resting shot. It is picked whenever the probe is at or above y 0;
     * below, the room's resting shot carried with Mario, else the GameCube's camera (the remake's fixed default shot,
     * the eye at (0, 100, 100) on the origin, let Mario walk out of the picture) */
    if (placeholderOnly() && (envOff("TTYD_REMAKE_CAM_RSERVE") || probe[1] < 0.0f)) {
        return restShot(out, tgt, probe);
    }
    scriptSwitches();
    liveSwitches();
    alleyFlip();
    roomTriggers();
    snap = sSnap;
    if (sSnap) {
        /* a reset: the layers and their blends go; the bottom layer's curve (found again by name) and floor stay,
         * unless the room's road was set up anew ($TTYD_REMAKE_CAM_KEEP=0: nothing stays, the probe picks afresh).
         * This frame takes its new state with no blend */
        const int keep = !sFresh && R.layers > 0 && !envOff("TTYD_REMAKE_CAM_KEEP");
        const int kept = keep ? findCurve(R.name[R.layer[0].curve]) : -1;
        const float keptFloor = keep ? R.layer[0].floorY : 0.0f;
        R.layers = 0;
        followReset();
        if (kept >= 0 && poseOn(kept, tgt, keptFloor, 0.0f, NULL, &fresh)) {
            memset(&R.layer[0], 0, sizeof(R.layer[0]));
            R.layer[0].curve = kept;
            R.layer[0].floorY = keptFloor;
            R.layer[0].p = 1.0f;
            R.layer[0].pose = fresh;
            R.layer[0].posed = 1;
            R.layers = 1;
        }
        sSnap = 0;
        sFresh = 0;
    }
    planeRoads();
    top = R.layers > 0 ? R.layer[R.layers - 1].curve : -1;
    play = playAt(search, &playY);
    playWas = R.lastPlay - 1;
    R.lastPlay = play + 1;
    floorY = top >= 0 ? R.layer[R.layers - 1].floorY : 0.0f;
    if (landedBack()) {
        float wideY;
        const int wide = pickWide(search, play, playY, &wideY);
        if (wide >= 0) {
            char key[20];
            printf("[remake-cam] %s: back after a fall, the wide search finds curve %s (held: %d, now %d)\n", R.map,
                   rtNameKey(R.name[wide], key), top, wide);
            portLogFlushSoon();
            top = wide;
            floorY = wideY;
        }
    }
    curve = pick(search, top, floorY, play, playY, &floorY);
    if (curve < 0) {
        search[1] = probe[1] + PORT_PROBE_FIRST;
        play = playAt(search, &playY);
        R.lastPlay = play + 1;
        curve = pick(search, -1, 0.0f, play, playY, &floorY);
    }
    if (curve < 0) {
        if (!R.waitLogged) {
            printf("[remake-cam] %s: no remake curve under Mario yet; the GameCube's\n", R.map);
            portLogFlushSoon();
            R.waitLogged = 1;
        }
        return 0;
    }
    if (!R.named[curve]) {
        R.named[curve] = 1;
        char key[20];
        printf("[remake-cam] %s: on curve %s\n", R.map, rtNameKey(R.name[curve], key)); /* (logs name it by its key) */
        portLogFlushSoon();
    }
    R.picked = 1;
    /* how far the view leads Mario the way he walks, the same share on every layer (cam_shift.c builds it up) */
    if (frames > 0.0f) { /* (once a frame: a door's second look at the road moves nothing) */
        gustStep(sBlowing, frames);
        sBlowing = 0;
    }
    shift = g + S.gust;
    oldLead = R.layers > 0 && !leadNew();
    if (oldLead) {
        /* (tests: one length for all, of the blended distance and a 4:3 picture, along last frame's heading) */
        composite(&now);
        shift = (g + S.gust) / 100.0f * now.dist * tanf(DEG(0.5f * R.cam->fovY)) * (4.0f / 3.0f);
    }
    /* the new state on the picked curve; a target that projects nowhere on it keeps the newest layer's curve */
    memset(&nl, 0, sizeof(nl));
    nl.curve = curve;
    nl.floorY = floorY;
    nl.p = 1.0f;
    if (!poseOn(curve, tgt, floorY, shift, oldLead ? &R.layer[R.layers - 1].pose.head : NULL, &nl.pose)) {
        if (R.layers == 0) {
            return 0;
        }
        nl.curve = R.layer[R.layers - 1].curve;
        if (keepFloor()) {
            /* (the kept curve keeps its own floor, as the remake's: the height found belongs to the other curve. Only
             * a play model under him reads it again) */
            nl.floorY = R.layer[R.layers - 1].floorY;
            floorOnModel(nl.curve, search, play, playY, &nl.floorY);
        }
        if (frameLog()) {
            printf("[rcamframe] kept the curve: the found one (%d, floor %.2f) takes no target; floor %.2f\n", curve,
                   floorY, nl.floorY);
        }
        if (!poseOn(nl.curve, tgt, nl.floorY, shift, oldLead ? &R.layer[R.layers - 1].pose.head : NULL, &nl.pose)) {
            nl.pose = R.layer[R.layers - 1].pose;
        }
    }
    nl.posed = 1;
    if (R.layers == 0) {
        R.layer[0] = nl;
        R.layers = 1;
    } else {
        /* compared with the newest layer's state of last frame. On the same curve it follows
         * at once while a curve-height pivot moves no more than 0.2 and the segment changes by at most one (or wraps
         * the whole curve); otherwise, or on another curve, a blend starts unless the change is tiny. Leaving a
         * hold-blend play model never follows at once */
        Layer* run = &R.layer[R.layers - 1];
        const PortRemakeCamCurve* nc = curveAt(nl.curve);
        int follow = snap, hold = 0, blendPos;
        float n = 0.0f;
        if (!follow && run->curve == nl.curve &&
            (!heightFromCurve(nc) || fabsf(nl.pose.piv[1] - run->pose.piv[1]) <= FLOOR_STEP)) {
            const int dseg = abs(nl.pose.seg - run->pose.seg);
            follow = dseg <= 1 || dseg >= recI(nc, R_END_B) - recI(nc, R_END_A) - 1;
        }
        if (!follow) {
            hold = playHolds(playWas) && !playHolds(play);
            n = blendFrames(&run->pose, &nl.pose, nl.curve, hold);
            follow = n <= 0.0f;
        }
        if (follow) {
            /* the newest layer takes the new state; its own blend (if any) runs on */
            run->curve = nl.curve;
            run->floorY = nl.floorY;
            run->pose = nl.pose;
            run->posed = 1;
        } else {
            /* a blend that would end before the running one: mostly the running one's pace */
            if (run->p < 1.0f) {
                const float rest = (1.0f - run->p) * run->frames;
                if (n < rest && rest > 0.0f) {
                    n = 1.0f / (CHAIN_OWN / n + CHAIN_RUN / rest);
                }
            }
            blendPos = run->pose.stiff || nl.pose.stiff; /* (last frame's state against the new one) */
            run->stepY = nl.pose.piv[1] - run->pose.piv[1];
            if (R.layers == MAX_LAYERS) {
                memmove(&R.layer[0], &R.layer[1], sizeof(Layer) * (MAX_LAYERS - 1));
                R.layers--;
                R.layer[0].p = 1.0f;
            }
            nl.p = 0.0f;
            nl.blendPos = blendPos;
            nl.frames = n;
            /* stepping off a hold-blend play model onto ground that doesn't hold: the blend runs as Mario walks */
            if (hold) {
                nl.hold = 1;
                nl.from[0] = nl.last[0] = tgt[0];
                nl.from[1] = nl.last[1] = tgt[2];
            }
            R.layer[R.layers++] = nl;
        }
    }
    /* the older layers follow Mario live on their own curves, each with its own floor (newest first: heightStop reads the
     * layer over each as it is this frame) */
    for (i = R.layers - 2; i >= 0; i--) {
        Layer* l = &R.layer[i];
        float live[3] = {tgt[0], tgt[1], tgt[2]};
        live[1] = heightStop(l, l + 1, tgt[1]);
        if (poseOn(l->curve, live, l->floorY, shift, oldLead ? &l->pose.head : NULL, &fresh)) {
            l->pose = fresh;
            l->posed = 1;
        }
    }
    /* the blends run; a finished one replaces everything under it */
    for (i = R.layers - 1; i >= 1; i--) {
        Layer* l = &R.layer[i];
        if (l->hold && i < R.layers - 1) {
            /* (a hold blend under a newer blend waits) */
        } else if (l->hold && playHolds(play)) {
            /* back on a hold-blend model: it counts from here again, keeping how far it got */
            l->from[0] = l->last[0] = tgt[0];
            l->from[1] = l->last[1] = tgt[2];
            l->away = 0.0f;
        } else if (l->hold && l->p < 1.0f) {
            /* his move this frame (x 2.3, at most 1), only while he is farther from the start than he has been */
            const float away = len2(tgt[0] - l->from[0], tgt[2] - l->from[1]);
            float k = fminf(len2(tgt[0] - l->last[0], tgt[2] - l->last[1]) * HOLD_PER_UNIT, 1.0f);
            if (away <= l->away) {
                k = 0.0f;
            } else {
                l->away = away;
            }
            l->last[0] = tgt[0];
            l->last[1] = tgt[2];
            l->p += l->frames > 0.0f ? k * frames / l->frames : k;
        } else if (l->p < 1.0f) {
            l->p += l->frames > 0.0f ? frames / l->frames : 1.0f;
        }
        if (l->p >= 1.0f) {
            l->p = 1.0f;
            memmove(&R.layer[0], &R.layer[i], sizeof(Layer) * (size_t)(R.layers - i));
            R.layers -= i;
            break;
        }
    }
    composite(&now);
    S.shiftRate = recF(curveAt(R.layer[R.layers - 1].curve), R_SHIFT); /* (the newest curve's own, at once) */
    eyeOf(&now, eye, at);
    memcpy(fogEye, eye, sizeof(fogEye));
    fit = fitAspect(eye, at, R.cam->fovY);
    if (frameLog()) {
        const PortRemakeCamCurve* tc = curveAt(R.layer[R.layers - 1].curve);
        char key[20];
        printf("[rcamframe] %s pivot %d%d%d floor %.2f height %.2f target %.2f probe %.2f layers %d top %.2f shift %.2f stiff %d "
               "frames %.1f seg %d play %d\n",
               rtNameKey(R.name[R.layer[R.layers - 1].curve], key), heightFromCurve(tc), heightOnFloor(tc), targetPlus(tc),
               R.layer[R.layers - 1].floorY, now.piv[1], tgt[1], probe[1], R.layers, R.layer[R.layers - 1].p, shift,
               blendOnce() ? R.layer[R.layers - 1].blendPos : now.stiff, R.layer[R.layers - 1].frames,
               R.layer[R.layers - 1].pose.seg, play);
        printf("[rcampose] eye %.2f %.2f %.2f at %.2f %.2f %.2f fov %.2f (remake) pivot %.2f %.2f %.2f head %.2f "
               "dist %.2f elev %.2f turn %.2f target %.2f %.2f %.2f fit %d\n",
               eye[0], eye[1], eye[2], at[0], at[1], at[2], R.cam->fovY, now.piv[0], now.piv[1], now.piv[2],
               now.head * (180.0f / FOLLOW_PI), now.dist, now.elev, now.turn, tgt[0], tgt[1], tgt[2], fit);
    }
    setOut(out, eye, at, fit ? fogEye : NULL, R.cam->fovY);
    return 1;
}
