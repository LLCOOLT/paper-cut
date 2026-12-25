/* Remake cameras, cutscene shots (port/include/port/remake_roadcam.h): where a GameCube script films a moment with
 * evt_cam3d_evt_set and the remake's script films the same moment with its own eye and look-at, the remake's are
 * used. Which GameCube call matches which remake call is a table of keys (remake_camshots.inc: the GameCube literal
 * eye/at in a room -> the remake module, function and call index); the remake's numbers are read from the player's
 * own script files when the room loads (port/remake_script.h) and moved into the GameCube room through the remake
 * room's row, as the camera road is. Calls with no entry, a remake shot that can't be worked out, or a room not drawn
 * as the remake's keep the GameCube's camera; the timing and easing always stay the GameCube's. */
#include "port/remake_roadcam.h"
#include "port/remake_cam_arc.h"
#include "port/remake_3d.h"
#include "mario/mariost.h"
#include "port/remake_elf.h"
#include "port/remake_script.h"
#include "port/remake_script_prep.h"
#include "port/remake_names.h"
#include "port/remake_npc_backs.h"
#include "../../settings/hd/remake_3d_internal.h"
#include "driver/camdrv.h"
#include "mario/mario.h"
#include "mario/mario_party.h"
#include "party.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

typedef struct ShotKey {
    const char* room;      /* the GameCube room (= the remake's MapId room) */
    short v[6];            /* the GameCube call's literal eye and look-at */
    const char* module;    /* the remake call: its module (a key + ".bin"), */
    const char* func;      /* function ("aaa_00::evt_prologue"; names are keys, port/remake_names.h) */
    int order;             /* and index among the function's camera calls */
    int kind;              /* SK_*: what the remake does at this moment (0, left out: the call above) */
    short fov[2];          /* SK_FOV: the remake's field of view before and after its zoom (degrees) */
    const char* afterMsg;  /* only right after this message key was printed (NULL: any time) */
} ShotKey;

/* key kinds (remake_camshots.inc's 8th field; module/func/order kept for the record):
 * SK_SHOT  the remake call module/func/order: its eye/at, worked out from the script; a call relative to a
 *          character (class 'c') uses the character's live position (player, partner)
 * SK_ROAD  no remake shot: the camera road's last eye/at in this room
 * SK_HOLD  no remake shot: the shot the camera is on stays (its current target)
 * SK_FOV   a field of view zoom (fov[0] -> fov[1]) where the GameCube dollies: the held shot,
 *          the eye moved along the line of sight so the framing matches (distance x tan(fov[1]/2) / tan(fov[0]/2)) */
enum { SK_SHOT, SK_ROAD, SK_HOLD, SK_FOV };

static const ShotKey kShots[] = {
#include "remake_camshots_msg.inc" /* message-anchored rows first: they win over a plain row of the same literal */
#include "remake_camshots.inc"
#include "remake_camshots_nz.inc" /* rooms N-Z: message-anchored and hand pairs, decided rows */
};

#define SHOT_KEYS ((int)(sizeof(kShots) / sizeof(kShots[0])))

static char sRoom[24];          /* the room whose shots are read */
static const RtCamShot* sShots; /* its remake shots (the reader's: valid until its next reset, under the lock) */
static int sShotNum;
static int sGen;          /* bumped by camHook after every (re)load of the scripts: under the script lock */
static int sReadGen = -1; /* sGen when sShots was read (-1: not read for this room) */
/* each key row's shot, worked out when the room's rows were read (remake units) */
enum { KEPT_NONE, KEPT_FIXED, KEPT_LIVE /* goes by where Mario or the partner stands: the rows each time */ };
typedef struct Kept {
    int is;
    float eye[3], at[3];
} Kept;
static Kept sKeptShot[SHOT_KEYS];
static int sKeptOn;  /* sKeptShot is this room's */
static int sWants;   /* the room has key rows and they aren't read yet */
/* a shot that was asked for while another reader had the scripts: put right when they are free (portRemakeShotsFrame) */
static struct {
    int on, key, frames;
    float pos[3], at[3]; /* as the script gave it */
} sLate;
#define LATE_FRAMES 30 /* later than this the change would show as a jump: it stays the GameCube's */
static char sLastMsg[48]; /* the last message key a script printed in this room ("": none yet) */

void portRemakeShotMsg(const char* key) {
    snprintf(sLastMsg, sizeof(sLastMsg), "%s", key != NULL ? key : "");
    portRemakeNpcBacksMsg(key);
}

static int roomHasKeys(const char* room) {
    int i;
    for (i = 0; i < SHOT_KEYS; i++) {
        if (strcmp(kShots[i].room, room) == 0) {
            return 1;
        }
    }
    return 0;
}

/* on the prep thread, under the lock, after every load: the shots read before are gone with the old rows */
static void camHook(void) {
    sGen++;
}

int portRemakeCamScriptTake(void) {
    static int hooked;
    if (!hooked) {
        /* the remake models' folder (remake_3d gives the same one when it starts the thread first) */
        const char* dir = portRemake3dRootDir();
        if (dir != NULL && dir[0] != 0) {
            portRemakeScriptSetRoot(dir);
        }
        portRemakeScriptAddHook(camHook);
        hooked = 1;
    }
    portRemakeScriptPrepStart();
    if (portRemakeScriptReady() != 1 || !portRemakeScriptTryLock()) {
        return 0;
    }
    if (portRemakeScriptReady() != 1) { /* (a restart between the two: the rows may be gone) */
        portRemakeScriptUnlock();
        return 0;
    }
    return 1;
}

/* this room's remake shots, read again after a (re)load of the scripts; the script lock held */
static const RtCamShot* findShot(const ShotKey* k);
static void shotsRead(void) {
    const clock_t start = clock();
    int i;
    if (sReadGen == sGen) {
        return;
    }
    sShots = NULL;
    sShotNum = rtScriptCamShots(sRoom, &sShots);
    if (sShotNum < 0) {
        sShotNum = 0;
        sShots = NULL;
    }
    sReadGen = sGen;
    /* what the room's rows come to, kept: a scene's shot then needs neither the rows nor their lock */
    for (i = 0; i < SHOT_KEYS; i++) {
        const ShotKey* k = &kShots[i];
        const RtCamShot* s;
        Kept* c = &sKeptShot[i];
        c->is = KEPT_NONE;
        if (k->kind != SK_SHOT || strcmp(k->room, sRoom) != 0 || k->module == NULL || k->module[0] == '\0' ||
            (s = findShot(k)) == NULL) {
            continue;
        }
        if (s->evalClass == 'c') {
            c->is = KEPT_LIVE;
        } else if (rtScriptCamShotEval(s, NULL, NULL, c->eye, c->at) && !isnan(c->eye[0]) && !isnan(c->at[0])) {
            c->is = KEPT_FIXED;
        }
    }
    sKeptOn = 1;
    printf("[remake-cam] %s: %d remake camera calls read for its cutscene shots (%.1f ms)\n", sRoom, sShotNum,
           1000.0 * (double)(clock() - start) / CLOCKS_PER_SEC);
    fflush(stdout);
}

void portRemakeShotsRoom(const char* map) {
    if (map == NULL || strcmp(map, sRoom) == 0) {
        return;
    }
    snprintf(sRoom, sizeof(sRoom), "%s", map);
    sLastMsg[0] = '\0';
    sShots = NULL;
    sShotNum = 0;
    sReadGen = -1;
    sKeptOn = sWants = sLate.on = 0;
    if (!roomHasKeys(map)) {
        return;
    }
    sWants = 1;
    if (portRemakeCamScriptTake()) { /* (now when the reader is free, else portRemakeShotsFrame) */
        shotsRead();
        sWants = 0;
        portRemakeScriptUnlock();
    }
}

int portRemakeShotRest(const float tgt[3], float eye[3], float at[3]) {
    float best = 1e30f;
    int i, found = 0;
    if (sRoom[0] == '\0' || !portRemakeCamScriptTake()) {
        return -1;
    }
    shotsRead();
    /* the room's own modules first ("tou_20.bin", "aaa_00_<scene>.bin"): a shared area module's shots ("tou.bin")
     * film other rooms in their own places; those only when the room's own have none */
    for (i = 0; i < 2 * sShotNum && !(i == sShotNum && found); i++) {
        const RtCamShot* s = &sShots[i % sShotNum];
        const int own = s->module != NULL && strncmp(s->module, sRoom, strlen(sRoom)) == 0;
        float d;
        if ((i < sShotNum) != own) {
            continue;
        }
        if ((!rtNameEq("#h7c6455fcf81cbaee", s->kind) && !rtNameEq("Evt::#h7c6455fcf81cbaee", s->kind) &&
             !rtNameEq("#h6388814d2695bf09", s->kind)) ||
            (s->evalClass != 'a' && s->evalClass != 'b') || s->relative || isnan(s->eye[0]) || isnan(s->eye[1]) ||
            isnan(s->eye[2]) || isnan(s->at[0]) || isnan(s->at[1]) || isnan(s->at[2])) {
            continue;
        }
        d = (s->at[0] - tgt[0]) * (s->at[0] - tgt[0]) + (s->at[1] - tgt[1]) * (s->at[1] - tgt[1]) +
            (s->at[2] - tgt[2]) * (s->at[2] - tgt[2]);
        if (d < best) {
            best = d;
            memcpy(eye, s->eye, sizeof(float) * 3);
            memcpy(at, s->at, sizeof(float) * 3);
            found = 1;
        }
    }
    portRemakeScriptUnlock();
    return found;
}

static const RtCamShot* findShot(const ShotKey* k) {
    int i;
    for (i = 0; i < sShotNum; i++) {
        const RtCamShot* s = &sShots[i];
        if (s->order == k->order && s->func != NULL && s->module != NULL && rtNameEq(k->func, s->func) &&
            rtNameEq(k->module, s->module)) {
            return s;
        }
    }
    return NULL;
}

/* remake units -> the GameCube room (GameCube = T + Ry(s * remake)) */
static void toGc(const float place[5], const float* v, float* o) {
    const float ry = place[4] * 3.14159265f / 180.0f, c = cosf(ry), s = sinf(ry);
    const float x = v[0] * place[0], y = v[1] * place[0], z = v[2] * place[0];
    o[0] = c * x + s * z + place[1];
    o[1] = y + place[2];
    o[2] = -s * x + c * z + place[3];
}

/* the GameCube room -> remake units (toGc's inverse) */
static void toRemake(const float place[5], const float* g, float* o) {
    const float ry = place[4] * 3.14159265f / 180.0f, c = cosf(ry), s = sinf(ry);
    const float x = g[0] - place[1], y = g[1] - place[2], z = g[2] - place[3];
    o[0] = (c * x - s * z) / place[0];
    o[1] = y / place[0];
    o[2] = (s * x + c * z) / place[0];
}

/* a character's live position in remake units for a class 'c' shot (port/remake_script.h's RtCamResolve): Mario and
 * the partner out; NPCs and records by the remake's names are not known here yet (0: the GameCube's shot) */
static int resolveChr(void* user, const char* kind, const char* name, int what, float out[3]) {
    const float* place = (const float*)user;
    float g[3];
    (void)name;
    if (what != 0) {
        return 0;
    }
    if (strcmp(kind, "player") == 0) {
        const MarioWork* m = marioGetPtr();
        if (m == NULL) {
            return 0;
        }
        g[0] = m->position.x, g[1] = m->position.y, g[2] = m->position.z;
    } else if (strcmp(kind, "party") == 0) {
        const PartyEntry* p = marioGetPartyId() >= 0 ? partyGetPtr(marioGetPartyId()) : NULL;
        if (p == NULL) {
            return 0;
        }
        g[0] = p->position.x, g[1] = p->position.y, g[2] = p->position.z;
    } else {
        return 0;
    }
    toRemake(place, g, out);
    return 1;
}

/* the shot the camera holds, GameCube units: the event shot it is on or moving to, else where it looks now */
static void heldShot(float pos[3], float at[3]) {
    const CameraEntry* cam = camGetPtr(CAMERA_3D);
    if (cam->stateA == 3) {
        pos[0] = cam->storedPos.x, pos[1] = cam->storedPos.y, pos[2] = cam->storedPos.z;
        at[0] = cam->storedAt.x, at[1] = cam->storedAt.y, at[2] = cam->storedAt.z;
    } else {
        pos[0] = cam->cameraPos.x, pos[1] = cam->cameraPos.y, pos[2] = cam->cameraPos.z;
        at[0] = cam->cameraAt.x, at[1] = cam->cameraAt.y, at[2] = cam->cameraAt.z;
    }
}

static int keyMap(const ShotKey* k, const float place[5], float pos[3], float at[3]) {
    float eye[3], look[3];
    int i;
    switch (k->kind) {
        case SK_ROAD:
            return portRemakeRoadLast(pos, at);
        case SK_HOLD:
            heldShot(pos, at);
            return 1;
        case SK_FOV: {
            const float f0 = tanf(k->fov[0] * 0.5f * 3.14159265f / 180.0f);
            const float f1 = tanf(k->fov[1] * 0.5f * 3.14159265f / 180.0f);
            if (k->fov[0] <= 0 || k->fov[1] <= 0 || k->fov[0] >= 180 || k->fov[1] >= 180 || f0 <= 0.0f) {
                return 0;
            }
            heldShot(eye, look);
            for (i = 0; i < 3; i++) { /* the same framing as the zoom: the eye along the line of sight */
                pos[i] = look[i] + (eye[i] - look[i]) * (f1 / f0);
                at[i] = look[i];
            }
            return 1;
        }
        default: {
            const RtCamShot* s;
            if (k->module == NULL || k->module[0] == '\0') {
                return 0; /* decided: the remake has no counterpart; the GameCube's shot stays */
            }
            s = findShot(k);
            if (s == NULL || !rtScriptCamShotEval(s, resolveChr, (void*)place, eye, look) || isnan(eye[0]) ||
                isnan(look[0])) {
                return 0;
            }
            toGc(place, eye, pos);
            toGc(place, look, at);
            return 1;
        }
    }
}

static int shotOf(int i, const float place[5], float p[3], float a[3]);
static int sShotOn; /* the last evt_cam3d_evt_set took the remake's shot (or its road/held/zoom answer) */

static int shotMap(float pos[3], float at[3]);

static float sEnd[6]; /* the last shot of the remake's own handed out, as the camera stores it */
static int sEndOn;

static void shotGiven(const float pos[3], const float at[3]) {
    memcpy(sEnd, pos, 3 * sizeof(float));
    memcpy(sEnd + 3, at, 3 * sizeof(float));
    sEndOn = sShotOn = 1;
}

/* key row i's shot in GameCube units: 1; 0 none (the GameCube's stays); -1 not now, the scripts are being read */
static int shotOf(int i, const float place[5], float p[3], float a[3]) {
    const ShotKey* k = &kShots[i];
    int ok;
    if (k->module == NULL || k->module[0] == '\0') {
        return 0; /* (decided) */
    }
    if (sKeptOn && sKeptShot[i].is != KEPT_LIVE) {
        if (sKeptShot[i].is == KEPT_FIXED) {
            toGc(place, sKeptShot[i].eye, p);
            toGc(place, sKeptShot[i].at, a);
        }
        return sKeptShot[i].is == KEPT_FIXED;
    }
    if (!portRemakeCamScriptTake()) {
        return portRemakeScriptReady() < 0 ? 0 : -1;
    }
    shotsRead();
    sWants = 0;
    ok = sShotNum > 0 && keyMap(k, place, p, a);
    portRemakeScriptUnlock();
    return ok;
}

void portRemakeShotsFrame(CameraEntry* cam) {
    const char *map, *remake;
    float place[5], p[3], a[3];
    int got;
    if (sWants && portRemakeCamScriptTake()) { /* (asking makes the reader that has them give way) */
        shotsRead();
        sWants = 0;
        portRemakeScriptUnlock();
    }
    if (!sLate.on) {
        return;
    }
    if (++sLate.frames > LATE_FRAMES || cam->mode != 1 || (cam->stateA != 3 && cam->progressA != 1.0f) ||
        memcmp(&cam->storedPos, sLate.pos, sizeof(sLate.pos)) != 0 ||
        memcmp(&cam->storedAt, sLate.at, sizeof(sLate.at)) != 0 || !portRemake3dRoomPlace(&map, &remake, place) ||
        place[0] == 0.0f || strcmp(map, sRoom) != 0) {
        sLate.on = 0;
        printf("[remake-cam] %s: a shot stayed the GameCube's, the scripts were being read\n", sRoom);
        return;
    }
    if ((got = shotOf(sLate.key, place, p, a)) < 0) {
        return;
    }
    sLate.on = 0;
    if (got) {
        portRemakeShotFit(p, a, 0);
        cam->storedPos = (Vec){p[0], p[1], p[2]};
        cam->storedAt = (Vec){a[0], a[1], a[2]};
        shotGiven(p, a);
        printf("[remake-cam] %s: a shot %d frames late, the scripts were being read\n", sRoom, sLate.frames);
    }
}

int portRemakeShotMap(float pos[3], float at[3]) {
    sLate.on = 0; /* (a new shot: the last one's no longer matters) */
    sShotOn = shotMap(pos, at);
    if (sShotOn) {
        shotGiven(pos, at);
    }
    return sShotOn;
}

int portRemakeShotArc(const float oEye[3], const float oAt[3], const float sEye[3], const float sAt[3], float t,
                      float eye[3], float at[3]) {
    static int how = -1;
    static int shownOk;  /* last frame's view came from the remake's own ends */
    static int beganOk;  /* so did the view this shot began from */
    static float turn, far_;
    static s64 start;
    static int state = -1;
    const CameraEntry* cam = camGetPtr(CAMERA_3D);
    int storedOk, oldOk, k, done;
    if (how < 0) {
        const char* v = getenv("TTYD_REMAKE_CAM_ARC");
        how = v == NULL ? 1 : v[0] == '0' ? 0 : v[0] == '2' ? 2 : 1;
    }
    if (how == 0 || gp->inBattle || !portRemakeRoadOn() || !portRemakeMapsChosen()) {
        shownOk = 0;
        state = -1;
        return 0;
    }
    storedOk = sEndOn && memcmp(sEnd, sEye, 3 * sizeof(float)) == 0 && memcmp(sEnd + 3, sAt, 3 * sizeof(float)) == 0;
    if (state != cam->stateA || start != cam->startTimeA) { /* a move begins, or the last one is over */
        if (far_ > 1.0f) {
            printf("[camarc] a move's eye ran up to %.0f units beside the straight line\n", far_);
        }
        far_ = 0.0f;
        turn = ARC_NO_TURN;
        if (cam->stateA == 3) {
            beganOk = shownOk;
        }
        state = cam->stateA;
        start = cam->startTimeA;
    }
    oldOk = cam->stateA == 3 ? beganOk : (cam->flags & CAM_FLAG_ROAD_LOADED) != 0 && portRemakeRoadActive();
    shownOk = t <= 0.0f ? storedOk : t >= 1.0f ? oldOk : oldOk && storedOk;
    if (t <= 0.0f || t >= 1.0f || (how == 1 && !(oldOk && storedOk))) {
        return 0;
    }
    /* to a shot: what is left of the view it began from; back to the road (state 1): what is left of the shot */
    done = cam->stateA == 1 ? arcBlend(oEye, oAt, sEye, sAt, 1.0f - t, &turn, eye, at)
                            : arcBlend(sEye, sAt, oEye, oAt, t, &turn, eye, at);
    if (done) {
        float d = 0.0f;
        for (k = 0; k < 3; k++) {
            const float off = eye[k] - (sEye[k] + (oEye[k] - sEye[k]) * t);
            d += off * off;
        }
        far_ = fmaxf(far_, sqrtf(d));
    }
    return done;
}

int portRemakeShotActive(void) {
    const CameraEntry* cam = camGetPtr(CAMERA_3D);
    if (cam == NULL || cam->mode != 1) {
        return 0;
    }
    if (cam->stateA <= 2) { /* (camdrv's road branch: camRoadMain ran this frame) */
        return (cam->flags & CAM_FLAG_ROAD_LOADED) != 0 && portRemakeRoadActive();
    }
    return cam->stateA == 3 && sShotOn; /* a script's shot: the one evt_cam3d_evt_set set last */
}

static int shotMap(float pos[3], float at[3]) {
    const char *map, *remake;
    float place[5], p[3], a[3];
    short v[6];
    int i;
    if (!portRemakeRoadOn() || !portRemake3dRoomPlace(&map, &remake, place) || place[0] == 0.0f) {
        return 0;
    }
    if (strcmp(map, sRoom) != 0) {
        portRemakeShotsRoom(map); /* (a scene before the road's first frame here: read now) */
    }
    for (i = 0; i < 3; i++) {
        v[i] = (short)lroundf(pos[i]);
        v[3 + i] = (short)lroundf(at[i]);
    }
    for (i = 0; i < SHOT_KEYS; i++) {
        const ShotKey* k = &kShots[i];
        if (memcmp(k->v, v, sizeof(v)) != 0 || strcmp(k->room, map) != 0 ||
            (k->afterMsg != NULL && strcmp(k->afterMsg, sLastMsg) != 0)) {
            continue;
        }
        if (k->kind == SK_SHOT) {
            /* the remake call's numbers: the rows only while the prep thread has them read and lets go of them */
            const int got = shotOf(i, place, p, a);
            if (got < 0) {
                sLate.on = 1;
                sLate.key = i;
                sLate.frames = 0;
                memcpy(sLate.pos, pos, sizeof(sLate.pos));
                memcpy(sLate.at, at, sizeof(sLate.at));
            }
            if (got <= 0) {
                return 0;
            }
        } else if (!keyMap(k, place, p, a)) {
            return 0;
        }
        if (k->kind == SK_SHOT || k->kind == SK_ROAD) {
            /* the remake's 16:9 framing kept on a narrower frame (the road's view is fitted already); a held or
               zoomed shot is the view's own, fitted as it was, and keeps the fog eye it had */
            portRemakeShotFit(p, a, k->kind == SK_ROAD);
        }
        memcpy(pos, p, sizeof(p));
        memcpy(at, a, sizeof(a));
        return 1;
    }
    return 0;
}
