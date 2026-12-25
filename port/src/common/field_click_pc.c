/* Click or tap to talk and check (port/include/port/field_click.h): a click on a friendly NPC or on a spot A checks
 * walks Mario up to it, and A is pressed once he is there (the game's own talk and check then, as a controller's A).
 *
 * The walk is the stick in port 0's pad read, steered each frame by the field camera, towards the NPC (wherever it
 * goes) or the spot. It ends when it has arrived (the NPC is the one A talks to now, fbatNpcTalkCheck; the spot is
 * the wall in front of Mario, casedrv.c's hitobjFront), when the player moves the stick or presses a button, when
 * Mario loses control (a scene, a door, a battle), when he is stuck (after a few steps aside, around an NPC in the
 * way), and after a few seconds at most. */
#include "port/field_click.h"
#include "port/menu_tap.h"
#include "port/prompt_check.h"
#include "port/replay.h"
#include "port/who_speaks.h"
#include "port/world_npc_clear.h"
#include "driver/camdrv.h"
#include "driver/casedrv.h"
#include "driver/hitdrv.h"
#include "driver/npcdrv.h"
#include "driver/seqdrv.h"
#include "mario/mario.h"
#include "mario/mariost.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    WALK_NONE = 0,
    WALK_NPC = 1,
    WALK_CHECK = 2,
    WALK_MAX_FRAMES = 420, /* (7 s: across any room Mario can see) */
    WALK_DETOUR_FRAMES = 30, /* (a step aside, about 35 units: past an NPC's width) */
    WALK_DETOURS = 4,
};

static struct {
    int kind;           /* WALK_* */
    NpcEntry* npc;      /* WALK_NPC: the NPC */
    char hit[0x40];     /* WALK_CHECK: the spot's hit object */
    char map[16];       /* the room the walk began in */
    int frames, stuck, close;
    int detour, detours; /* a step aside's frames left (around someone in the way), and how many were taken */
    float sideX, sideZ;  /* its way */
    Vec prev;
} sWalk;

static int logOn(void) {
    return getenv("TTYD_INPUT") != NULL; /* scripted runs (tests) */
}

/* Mario free to walk: the field, his keys and control his own */
static int marioFree(void) {
    return gp != NULL && !gp->inBattle && gp->currentMapName[0] != '\0' && seqGetSeq() == SEQ_GAME &&
           marioGetPtr() != NULL && marioChkKey() && marioChkCtrl() && !portMenuOpen() && !portMenuBackOpen();
}

/* a friendly NPC A could talk to (npcdrv.c's own test: active, no enemy, a talk event), drawn */
static int npcTalkable(const NpcEntry* npc) {
    return (npc->flags & NPC_FLAG_USED) && (npc->flags & NPC_FLAG_ACTIVE) && !(npc->flags & NPC_FLAG_ENEMY) &&
           npc->talkEvt != NULL && !(npc->flags & (NPC_FLAG_HIDDEN | NPC_FLAG_NO_DISPLAY));
}

/* the NPC's box on the picture: its middle's x, its feet's and top's y (the game's 2D units) */
static int npcBox(const NpcEntry* npc, float* x, float* feet, float* top) {
    Vec at = npc->position;
    float tx;
    if (!portFieldProjectPoint(&at, x, feet)) {
        return 0;
    }
    at.y += (npc->height > 20.0f ? npc->height : 20.0f) * 1.2f;
    return portFieldProjectPoint(&at, &tx, top);
}

/* the click's distance from the box's middle when it is on it (by menu_tap_pc.c's own test of a box), else -1 */
static float onBox(float gx, float gy, float x, float feet, float top) {
    float half = (top - feet) * 0.5f;
    if (half < 22.0f) {
        half = 22.0f;
    }
    if (fabsf(gx - x) > half || gy < feet - 10.0f || gy > top + 10.0f) {
        return -1.0f;
    }
    return fabsf(gx - x) + fabsf(gy - (feet + top) * 0.5f);
}

/* the NPC as the log names it: its index and, where known, its name (who_speaks_pc.c), never the description's
   Japanese bytes (the game's internal names are Shift-JIS: the log printed them as garbage) */
static const char* npcLabel(NpcEntry* npc) {
    static char label[64];
    NpcWork* wp = npcGetWorkPtr();
    const char* name = portWhoSpeaksNpcName(npc);
    const int i = wp != NULL && wp->entries != NULL ? (int)(npc - wp->entries) : -1;
    int plain = name != NULL && name[0] != '\0';
    const char* c;
    for (c = name; plain && *c != '\0'; c++) {
        plain = (unsigned char)*c >= 0x20 && (unsigned char)*c < 0x7F;
    }
    if (plain) {
        snprintf(label, sizeof(label), "NPC %d (%s)", i, name);
    } else {
        snprintf(label, sizeof(label), "NPC %d", i);
    }
    return label;
}

static NpcEntry* npcAt(float nx, float ny) {
    NpcWork* wp = npcGetWorkPtr();
    NpcEntry* best = NULL;
    float gx, gy, bestD = 1e9f;
    s32 i;
    if (wp == NULL || wp->entries == NULL) {
        return NULL;
    }
    portFieldPictureToGame(nx, ny, &gx, &gy);
    for (i = 0; i < wp->total; i++) {
        NpcEntry* npc = &wp->entries[i];
        float x, feet, top, d;
        if (!npcTalkable(npc) || !npcBox(npc, &x, &feet, &top)) {
            continue;
        }
        d = onBox(gx, gy, x, feet, top);
        if (d >= 0.0f && d < bestD) {
            bestD = d;
            best = npc;
        }
    }
    return best;
}

/* the hit object's box in the world (its triangles' corners) */
static int hitBox(HitEntry* hit, Vec* lo, Vec* hi) {
    s32 k, n;
    lo->x = lo->y = lo->z = 1e9f;
    hi->x = hi->y = hi->z = -1e9f;
    for (k = 0; k < hit->vectorCount; k++) {
        const Vec* v[3] = {&hit->vectors[k].v0, &hit->vectors[k].v1, &hit->vectors[k].v2};
        for (n = 0; n < 3; n++) {
            lo->x = fminf(lo->x, v[n]->x), hi->x = fmaxf(hi->x, v[n]->x);
            lo->y = fminf(lo->y, v[n]->y), hi->y = fmaxf(hi->y, v[n]->y);
            lo->z = fminf(lo->z, v[n]->z), hi->z = fmaxf(hi->z, v[n]->z);
        }
    }
    return hit->vectorCount > 0;
}

/* the box on the picture (its eight corners through the camera): 0 when a corner is behind the camera */
static int boxOnPicture(const Vec* lo, const Vec* hi, float* x0, float* y0, float* x1, float* y1) {
    int c;
    *x0 = *y0 = 1e9f;
    *x1 = *y1 = -1e9f;
    for (c = 0; c < 8; c++) {
        Vec p;
        float gx, gy;
        p.x = (c & 1) ? hi->x : lo->x;
        p.y = (c & 2) ? hi->y : lo->y;
        p.z = (c & 4) ? hi->z : lo->z;
        if (!portFieldProjectPoint(&p, &gx, &gy)) {
            return 0;
        }
        *x0 = fminf(*x0, gx), *x1 = fmaxf(*x1, gx);
        *y0 = fminf(*y0, gy), *y1 = fmaxf(*y1, gy);
    }
    return 1;
}

/* a spot A checks (a case "in front, A": signs, doors, things on walls) that is there now, by its case */
static const CaseEntry* checkCase(s32 c, HitEntry** hitOut) {
    const CaseEntry* ce = caseIdToPtr(c);
    HitEntry* hit;
    if (ce == NULL || ce->conditionId != CASE_COND_FRONT_A || ce->hitObjName[0] == '\0' ||
        (hit = hitNameToPtr(ce->hitObjName)) == NULL || portPromptMissing(hit, ce) != NULL) {
        return NULL;
    }
    *hitOut = hit;
    return ce;
}

/* the wall in front of Mario is a spot A checks (the one clicked, or its other half: a double door's) */
static int frontChecks(HitEntry* front) {
    s32 c;
    for (c = 0; c < 64; c++) {
        HitEntry* hit;
        if (checkCase(c, &hit) != NULL && hit == front) {
            return 1;
        }
    }
    return 0;
}

static const CaseEntry* checkAt(float nx, float ny, Vec* toOut) {
    const CaseEntry* best = NULL;
    float gx, gy, bestD = 1e9f;
    s32 c;
    portFieldPictureToGame(nx, ny, &gx, &gy);
    for (c = 0; c < 64; c++) {
        HitEntry* hit;
        const CaseEntry* ce = checkCase(c, &hit);
        Vec lo, hi;
        float x0, y0, x1, y1, d;
        if (ce == NULL || !hitBox(hit, &lo, &hi) || !boxOnPicture(&lo, &hi, &x0, &y0, &x1, &y1)) {
            continue;
        }
        /* (a spot drawn over much of the picture, a whole wall's case, is no spot a click points at) */
        if (x1 - x0 > 240.0f || y1 - y0 > 300.0f) {
            continue;
        }
        if (x1 - x0 < 40.0f) { /* (a thin sign seen edge on: a reach to click) */
            const float m = (x0 + x1) * 0.5f;
            x0 = m - 20.0f, x1 = m + 20.0f;
        }
        if (gx < x0 - 8.0f || gx > x1 + 8.0f || gy < y0 - 8.0f || gy > y1 + 8.0f) {
            continue;
        }
        d = fabsf(gx - (x0 + x1) * 0.5f) + fabsf(gy - (y0 + y1) * 0.5f);
        if (d < bestD) {
            bestD = d;
            best = ce;
            toOut->x = (lo.x + hi.x) * 0.5f;
            toOut->y = lo.y;
            toOut->z = (lo.z + hi.z) * 0.5f;
        }
    }
    return best;
}

int portFieldClickTargetAt(float nx, float ny) {
    Vec to;
    if (!marioFree() || portReplayActive()) {
        return 0;
    }
    return npcAt(nx, ny) != NULL || checkAt(nx, ny, &to) != NULL;
}

int portFieldClickWalking(void) {
    return sWalk.kind != WALK_NONE;
}

static void walkEnd(const char* why) {
    if (logOn() && why != NULL) {
        printf("[menu] the click's walk to %s stopped: %s\n",
               sWalk.kind == WALK_NPC && sWalk.npc != NULL ? npcLabel(sWalk.npc) : sWalk.hit, why);
        fflush(stdout);
    }
    sWalk.kind = WALK_NONE;
    sWalk.npc = NULL;
}

int portFieldClickWalkStart(float nx, float ny) {
    NpcEntry* npc;
    Vec to;
    const CaseEntry* ce;
    if (!marioFree() || portReplayActive()) {
        return 0;
    }
    memset(&sWalk, 0, sizeof(sWalk));
    snprintf(sWalk.map, sizeof(sWalk.map), "%s", gp->currentMapName);
    sWalk.prev = marioGetPtr()->position;
    if ((npc = npcAt(nx, ny)) != NULL) {
        sWalk.kind = WALK_NPC;
        sWalk.npc = npc;
        if (logOn()) {
            printf("[menu] a click on %s in the field: Mario walks up to talk (A there)\n", npcLabel(npc));
            fflush(stdout);
        }
        return 1;
    }
    if ((ce = checkAt(nx, ny, &to)) != NULL) {
        sWalk.kind = WALK_CHECK;
        snprintf(sWalk.hit, sizeof(sWalk.hit), "%s", ce->hitObjName);
        if (logOn()) {
            printf("[menu] a click on the spot %s in the field: Mario walks up to check it (A there)\n", sWalk.hit);
            fflush(stdout);
        }
        return 1;
    }
    return 0;
}

/* the stick for walking along world direction (dx, dz) at tilt, by the field camera's facing (input_pc.c's
 * walkStick: up is the camera's forward) */
static void walkStick(PADStatus* pad, float dx, float dz, float tilt) {
    const CameraEntry* cam = camGetPtr(CAMERA_3D);
    float fx = 0.0f, fz = -1.0f, fl;
    if (cam != NULL) {
        fx = cam->cameraAt.x - cam->cameraPos.x;
        fz = cam->cameraAt.z - cam->cameraPos.z;
    }
    fl = sqrtf(fx * fx + fz * fz);
    if (fl < 1e-3f) {
        fx = 0.0f, fz = -1.0f, fl = 1.0f;
    }
    fx /= fl;
    fz /= fl;
    pad->stickX = (s8)((dx * -fz + dz * fx) * tilt);
    pad->stickY = (s8)((dx * fx + dz * fz) * tilt);
}

/* the player's own input this read (a stick off its middle, a button): theirs, the walk ends */
static int playerInput(const PADStatus* pad) {
    const u16 buttons = PAD_BUTTON_A | PAD_BUTTON_B | PAD_BUTTON_X | PAD_BUTTON_Y | PAD_TRIGGER_Z | PAD_TRIGGER_L |
                        PAD_TRIGGER_R | PAD_BUTTON_START | PAD_BUTTON_UP | PAD_BUTTON_DOWN | PAD_BUTTON_LEFT |
                        PAD_BUTTON_RIGHT;
    return pad->err == PAD_ERR_NONE &&
           (abs(pad->stickX) > 20 || abs(pad->stickY) > 20 || (pad->button & buttons) != 0);
}

/* stuck on the way: a step aside, around whoever stands in it (an NPC between Mario and the one clicked, Rogueport's
   wanderers: the touch row's tap met one the mouse's click missed), away from them; with no one there, either side in
   turn. 0 when the steps aside are used up */
static int walkAside(const MarioWork* m, float dx, float dz, float len) {
    NpcWork* wp = npcGetWorkPtr();
    const float px = -dz / len, pz = dx / len; /* (the way's left) */
    float side = (sWalk.detours & 1) ? -1.0f : 1.0f, nearest = 70.0f * 70.0f;
    int who = -1;
    s32 i;
    if (sWalk.detours >= WALK_DETOURS) {
        return 0;
    }
    for (i = 0; wp != NULL && wp->entries != NULL && i < wp->total; i++) {
        const NpcEntry* npc = &wp->entries[i];
        const float bx = npc->position.x - m->position.x, bz = npc->position.z - m->position.z;
        const float d = bx * bx + bz * bz;
        if (npc == sWalk.npc || !(npc->flags & NPC_FLAG_USED) || (npc->flags & NPC_FLAG_NO_DISPLAY) ||
            bx * dx + bz * dz <= 0.0f || d >= nearest) {
            continue; /* (the one walked to, gone, or not ahead) */
        }
        nearest = d;
        who = (int)i;
        side = bx * px + bz * pz > 0.0f ? -1.0f : 1.0f; /* (to the side they are not) */
    }
    if (sWalk.detours > 0 && who >= 0) {
        side = sWalk.sideX * px + sWalk.sideZ * pz >= 0.0f ? 1.0f : -1.0f; /* (the same side again: further round) */
    }
    /* mostly aside, a little on */
    sWalk.sideX = px * side + 0.25f * dx / len;
    sWalk.sideZ = pz * side + 0.25f * dz / len;
    sWalk.detour = WALK_DETOUR_FRAMES;
    sWalk.detours++;
    sWalk.stuck = 0;
    if (logOn()) {
        if (who >= 0) {
            printf("[menu] the click's walk steps around NPC %d in the way (%s, try %d)\n", who,
                   side > 0.0f ? "left" : "right", sWalk.detours);
        } else {
            printf("[menu] the click's walk steps aside (%s, try %d)\n", side > 0.0f ? "left" : "right",
                   sWalk.detours);
        }
        fflush(stdout);
    }
    return 1;
}

int portFieldClickWalkPad(PADStatus* pad) {
    MarioWork* m;
    Vec to;
    float dx, dz, len, reach;
    if (sWalk.kind == WALK_NONE) {
        return 0;
    }
    if (gp == NULL || strcmp(gp->currentMapName, sWalk.map) != 0) {
        walkEnd("the room changed");
        return 0;
    }
    if (!marioFree()) {
        walkEnd("Mario's control was taken (a scene, a menu)");
        return 0;
    }
    if (playerInput(&pad[0])) {
        walkEnd("the player's own input");
        return 0;
    }
    m = marioGetPtr();
    if (sWalk.kind == WALK_NPC) {
        NpcEntry* npc = sWalk.npc;
        if (!npcTalkable(npc)) {
            walkEnd("the NPC went away");
            return 0;
        }
        if (fbatNpcTalkCheck() == npc) {
            if (logOn()) {
                printf("[menu] the click's walk reached %s after %d frames: talk (A)\n", npcLabel(npc),
                       sWalk.frames);
                fflush(stdout);
            }
            sWalk.kind = WALK_NONE;
            return 1;
        }
        to = npc->position;
        reach = 0.5f * (m->wPlayerCollisionBox.x + npc->width) + 10.0f + portNpcTalkExtra(npc);
    } else {
        HitEntry* hit = hitNameToPtr(sWalk.hit);
        Vec lo, hi;
        if (hit == NULL || !hitBox(hit, &lo, &hi)) {
            walkEnd("the spot went away");
            return 0;
        }
        if (m->hitobjFront != NULL && frontChecks(m->hitobjFront)) {
            if (logOn()) {
                printf("[menu] the click's walk reached the spot %s after %d frames: check (A)\n",
                       hitGetName(m->hitobjFront), sWalk.frames);
                fflush(stdout);
            }
            sWalk.kind = WALK_NONE;
            return 1;
        }
        /* towards its middle (a door's: in front of it, not at its edge, where A finds the wall beside it) */
        to.x = (lo.x + hi.x) * 0.5f;
        to.z = (lo.z + hi.z) * 0.5f;
        to.y = lo.y;
        reach = 0.0f;
    }
    dx = to.x - m->position.x;
    dz = to.z - m->position.z;
    len = sqrtf(dx * dx + dz * dz);
    if (++sWalk.frames > WALK_MAX_FRAMES) {
        walkEnd("not reached in time");
        return 0;
    }
    if (sWalk.frames % 20 == 0) {
        const float moved = fabsf(m->position.x - sWalk.prev.x) + fabsf(m->position.z - sWalk.prev.z);
        sWalk.stuck = moved < 4.0f ? sWalk.stuck + 1 : 0;
        sWalk.prev = m->position;
        if (sWalk.stuck >= 2) {
            /* against it, or something between (a counter): A there, as a player would press it across */
            if (len < reach + 60.0f) {
                if (logOn()) {
                    printf("[menu] the click's walk stopped close by (%.0f units) after %d frames: A\n", len,
                           sWalk.frames);
                    fflush(stdout);
                }
                sWalk.kind = WALK_NONE;
                return 1;
            }
            if (!walkAside(m, dx, dz, len)) {
                walkEnd("stuck on the way");
                return 0;
            }
        }
    }
    pad[0].err = PAD_ERR_NONE;
    if (sWalk.detour > 0) {
        const float sl = sqrtf(sWalk.sideX * sWalk.sideX + sWalk.sideZ * sWalk.sideZ);
        sWalk.detour--;
        walkStick(&pad[0], sWalk.sideX / sl, sWalk.sideZ / sl, 100.0f);
    } else if (len > 1.0f) {
        /* a walk; slower close by, so Mario stops in front of it rather than past it */
        const float tilt = len < reach + 40.0f ? 45.0f : 100.0f;
        walkStick(&pad[0], dx / len, dz / len, tilt);
    }
    return 0;
}

int portFieldNpcScreen(const char* name, float* gx, float* gy) {
    NpcWork* wp = npcGetWorkPtr();
    NpcEntry* npc = NULL;
    float x, feet, top;
    if (name != NULL && name[0] >= '0' && name[0] <= '9') { /* (its index in the NPC table, as `where npcs` lists) */
        const int i = atoi(name);
        npc = wp != NULL && wp->entries != NULL && i < wp->total ? &wp->entries[i] : NULL;
    } else if (name != NULL) {
        npc = npcNameToPtr_NoAssert(name);
    }
    if (npc == NULL || !npcBox(npc, &x, &feet, &top)) {
        return 0;
    }
    *gx = x;
    *gy = (feet + top) * 0.5f;
    return 1;
}

int portFieldCheckScreen(const char* name, float* gx, float* gy) {
    HitEntry* hit = name != NULL ? hitNameToPtr(name) : NULL;
    Vec lo, hi;
    float x0, y0, x1, y1;
    if (hit == NULL || !hitBox(hit, &lo, &hi) || !boxOnPicture(&lo, &hi, &x0, &y0, &x1, &y1)) {
        return 0;
    }
    *gx = (x0 + x1) * 0.5f;
    *gy = (y0 + y1) * 0.5f;
    return 1;
}
