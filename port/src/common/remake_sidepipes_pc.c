/* Hooktail Castle's two side pipes (port/include/port/remake_maps.h, "remake_shortcut_pipes"; 0.7.1): the remake's
 * stair hall (gon_05) has them in its walls, one over the other, leading to each other. The GameCube's hall has
 * neither, so they work only while the linked remake's room is drawn, and only once chapter 1's castle is done
 * (nothing in it can be skipped). Then Paper Cut's own pipe on the lower ledge isn't there.
 *
 * Which they are, where, and which way they open is read from the linked copy: the room's links name them, the first
 * small boxes of its collision file are they. The upper one's ledge isn't in the GameCube's collision: the linked
 * file's own floor before that mouth is added to it (remake_collision_pc.c). West of it Mario drops to the hall's
 * floors below. A script watches for Mario pushing into a mouth (one look at his place a frame). */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "driver/fadedrv.h"
#include "driver/mapdrv.h"
#include "driver/swdrv.h"
#include "evt/evt_cam.h"
#include "evt/evt_cmd.h"
#include "evt/evt_fade.h"
#include "evt/evt_mario.h"
#include "evt/evt_party.h"
#include "evt/evt_snd.h"
#include "evt/evt_story.h"
#include "manager/evtmgr.h"
#include "manager/evtmgr_cmd.h"
#include "mario/mario.h"
#include "mario/mario_motion.h"
#include "mario/mariost.h"
#include "port/bg_write.h"
#include "port/map_edits.h"
#include "port/remake_collision.h"
#include "port/remake_elf.h"
#include "port/remake_maps.h"
#include "port/remake_names.h"
#include "port/remake_theatre.h"
#include "system.h"

#define HALL "gon_05"
#define LINK_SIZE 0xC8
#define BOX_SIZE 0x20
#define BOXES_MAX 64
#define NEAR_MOUTH 45.0f  /* he pushes into it from this near, */
#define BESIDE_MOUTH 18.0f /* this far off its middle at most */
#define TUCKED 20.0f      /* in the wall, out of sight */
#define TRIP_FRAMES 40

typedef struct Mouth {
    float x, y, z;   /* its middle, y the floor before it */
    float inX, inZ;  /* the way in */
    int dir;         /* the same, as Mario's facing (90: +x) */
} Mouth;
static Mouth sMouth[2]; /* the lower, the upper */
static signed char sState; /* for the room load now: 0 not asked, 1 there, -1 not */
static s32 sLoad;
static char sFrom[2][64]; /* the links' locators */
static int sAngle[2];

/* the room's two links to itself: their locators and ways in */
static int links(void) {
    static const char rel[] = "data/map/" HALL "/data_MapLink.elf.zst";
    RtElf* e = rtElfLoad(rel);
    const RtSym *s, *nodes;
    uint64_t into = 0, i;
    uint32_t n;
    int found = 0;
    if (e == NULL) {
        return 0;
    }
    s = rtElfSymSuffix(e, "9s_mapLinkE");
    n = s != NULL ? rtElfU32(e, s, 8) : 0;
    nodes = s != NULL ? rtElfPtr(e, s, 0x10, &into) : NULL;
    if (nodes != NULL && into + (uint64_t)n * LINK_SIZE > nodes->size) {
        rtRemakeUnsupported(rel, nodes->name, "not whole 0xC8-byte link records");
        nodes = NULL;
    }
    for (i = 0; nodes != NULL && i < n; i++) {
        const uint64_t b = into + i * LINK_SIZE;
        const char* to = rtElfStr(e, nodes, b + 0x10);
        const char* at = rtElfStr(e, nodes, b + 0x38);
        if (to == NULL || at == NULL || strcmp(to, HALL) != 0) {
            continue;
        }
        if (found < 2) {
            snprintf(sFrom[found], sizeof(sFrom[0]), "%s", at);
            sAngle[found] = (int)lroundf(rtElfF32(e, nodes, b + 0x40));
        }
        found++;
    }
    rtElfFree(e);
    return found == 2;
}

/* where the file names it (its names stand in the boxes' order); 0 nowhere */
static size_t namedAt(const unsigned char* d, size_t size, const char* name) {
    const size_t n = strlen(name) + 1;
    size_t i;
    for (i = 0; n > 1 && i + n <= size; i++) {
        if (d[i] == (unsigned char)name[0] && memcmp(d + i, name, n) == 0) {
            return i;
        }
    }
    return 0;
}

static float f32At(const unsigned char* p) {
    float v;
    memcpy(&v, p, 4);
    return v;
}

static int read(void) {
    const char* map = NULL;
    unsigned char* d = NULL;
    size_t size = 0, at[2];
    float fit[5], c, s;
    uint32_t boxes = 0;
    int i, ok = 0;
    if (rtRemakeVersion() != RT_REMAKE_SUPPORTED || !portRemake3dRoomCollision(&map, fit, &d, &size)) {
        free(d);
        return 0;
    }
    if (map != NULL && strcmp(map, HALL) == 0 && size > 4) {
        memcpy(&boxes, d, 4);
    }
    /* (two boxes, as many as the links: which is which by their names' order) */
    if (boxes == 2 && size > 4 + boxes * BOX_SIZE && links()) {
        at[0] = namedAt(d, size, sFrom[0]);
        at[1] = namedAt(d, size, sFrom[1]);
        ok = at[0] != 0 && at[1] != 0 && at[0] != at[1];
    }
    c = cosf(fit[4] * 3.14159265f / 180.0f);
    s = sinf(fit[4] * 3.14159265f / 180.0f);
    for (i = 0; ok && i < 2; i++) {
        const unsigned char* b = d + 4 + (size_t)((at[i] < at[1 - i]) ? 0 : 1) * BOX_SIZE;
        const float x = f32At(b + 4) * fit[0], z = f32At(b + 12) * fit[0], turn = (float)sAngle[i] * 3.14159265f / 180.0f;
        Mouth* m = &sMouth[i];
        m->x = fit[1] + c * x + s * z;
        m->z = fit[3] - s * x + c * z;
        m->y = fit[2] + (f32At(b + 8) - f32At(b + 28)) * fit[0]; /* (the pipe's round: its floor is a radius down) */
        m->inX = sinf(turn);
        m->inZ = -cosf(turn);
        m->dir = sAngle[i];
        ok = isfinite(m->x) && isfinite(m->y) && isfinite(m->z) && fabsf(m->inZ) < 0.1f;
    }
    if (ok && sMouth[0].y > sMouth[1].y) {
        const Mouth t = sMouth[0];
        sMouth[0] = sMouth[1];
        sMouth[1] = t;
    }
    /* (floors for both: the lower's is the GameCube's own ledge, the upper's the linked file's) */
    for (i = 0; ok && i < 2; i++) {
        float p[3];
        p[0] = sMouth[i].x - sMouth[i].inX * NEAR_MOUTH;
        p[1] = sMouth[i].y;
        p[2] = sMouth[i].z;
        if (!portMapEditsFloor(p) || fabsf(p[1] - sMouth[i].y) > 15.0f) {
            float mouth[3];
            mouth[0] = sMouth[i].x;
            mouth[1] = sMouth[i].y;
            mouth[2] = sMouth[i].z;
            ok = portRemakeColLedge(HALL, d, size, fit, mouth) > 0;
        } else {
            sMouth[i].y = p[1];
        }
    }
    free(d);
    return ok;
}

int portRemakeSidePipes(void) {
    int on;
    if (gp == NULL || strcmp(gp->currentMapName, HALL) != 0) {
        return 0;
    }
    if (gp->mapEventId != 0 && gp->mapEventId != sLoad) {
        sLoad = gp->mapEventId;
        sState = 0;
    }
    on = portRemakeMap(PORT_RM_SHORTCUT_PIPES) && portRemakeMapRule(PORT_RM_RULE_SIDE) && portRemake3dRoomActive() &&
         swByteGet(GSW_STORY_PROGRESS) >= STORY_STG1_20_KOOPS_LEAVES;
    if (!on) {
        return 0;
    }
    if (sState == 0) {
        sState = read() ? 1 : -1;
        printf("[remake] " HALL ": the side pipes %s\n", sState > 0 ? "lead to each other" : "can't be used here");
        portLogFlushSoon();
    }
    return sState > 0;
}

float portRemakeSideFloor(float x, float y, float z) {
    static const float kDown[3] = {0.0f, -1.0f, 0.0f};
    float from[3], hit[3];
    if (sState <= 0 || gp == NULL || strcmp(gp->currentMapName, HALL) != 0 || fabsf(y - sMouth[1].y) > 3.0f) {
        return y;
    }
    from[0] = x;
    from[1] = sMouth[1].y - 5.0f; /* (under the ledge added) */
    from[2] = z;
    return portMapEditsCast(from, kDown, 3000.0f, hit) ? hit[1] : y;
}

/* (out): 0 the lower, 1 the upper */
static USER_FUNC(evt_rm_side_watch) {
    const MarioWork* m = marioGetPtr();
    int i;
    (void)isFirstCall;
    if (!portRemakeSidePipes() || !portRemakeSceneFree()) {
        return EVT_RETURN_BLOCK;
    }
    for (i = 0; i < 2; i++) {
        const Mouth* p = &sMouth[i];
        const float into = (p->x - m->position.x) * p->inX;
        /* (the stick pushed the way in: he walks at the wall there) */
        if (into > -40.0f && into < NEAR_MOUTH && fabsf(m->position.z - p->z) < BESIDE_MOUTH &&
            fabsf(m->position.y - p->y) < 10.0f && (float)keyGetStickX(0) * p->inX > 40.0f) {
            printf("[remake] " HALL ": into the %s side pipe\n", i == 0 ? "lower" : "upper");
            portLogFlushSoon();
            evtSetValue(event, event->args[0], i);
            return EVT_RETURN_DONE;
        }
    }
    return EVT_RETURN_BLOCK;
}

/* (which, in): Mario moved into the mouth, or out of it to the floor before it */
static USER_FUNC(evt_rm_side_move) {
    const Mouth* p = &sMouth[evtGetValue(event, event->args[0]) != 0];
    const int in = (int)evtGetValue(event, event->args[1]);
    MarioWork* m = marioGetPtr();
    float t;
    if (isFirstCall) {
        event->userdata[0] = 0;
    }
    t = (float)++event->userdata[0] / TRIP_FRAMES;
    t = in ? t : 1.0f - t;
    m->flags |= MARIO_FLAG_FLOORS_DISABLED;
    m->position.x = p->x + p->inX * (TUCKED * t - NEAR_MOUTH * (1.0f - t));
    m->position.y = p->y;
    m->position.z = p->z;
    return event->userdata[0] < TRIP_FRAMES ? EVT_RETURN_BLOCK : EVT_RETURN_DONE;
}

/* (which, out x y z the floor before it, the ways in and out): the picture dark, Mario at the other mouth */
static USER_FUNC(evt_rm_side_other) {
    const Mouth* p = &sMouth[evtGetValue(event, event->args[0]) != 0];
    MarioWork* m = marioGetPtr();
    (void)isFirstCall;
    marioPaperOff();
    marioChgMot(MARIO_MOTION_STAY);
    m->flags |= MARIO_FLAG_FLOORS_DISABLED;
    m->position.x = p->x + p->inX * TUCKED;
    m->position.y = p->y;
    m->position.z = p->z;
    evtSetFloat(event, event->args[1], p->x - p->inX * NEAR_MOUTH);
    evtSetFloat(event, event->args[2], p->y);
    evtSetFloat(event, event->args[3], p->z);
    evtSetValue(event, event->args[4], p->dir == 90 ? 180 : 0);
    return EVT_RETURN_DONE;
}

/* (which, out): the way in, as Mario's shown facing */
static USER_FUNC(evt_rm_side_facing) {
    (void)isFirstCall;
    evtSetValue(event, event->args[1], sMouth[evtGetValue(event, event->args[0]) != 0].dir == 90 ? 0 : 180);
    return EVT_RETURN_DONE;
}

static EVT_BEGIN(rm_side_pipes)
    LABEL(0)
    WAIT_FRAMES(1)
    CALL(evt_rm_side_watch, LW(0))
    CALL(evt_mario_key_onoff, 0)
    CALL(evt_mario_cont_onoff, 0)
    CALL(evt_mario_cam_off)
    CALL(evt_mario_get_pos, 0, LW(1), LW(2), LW(3))
    CALL(evt_snd_sfxon_3d, STRING("SFX_MARIO_DOKAN1"), LW(1), LW(2), LW(3), 0)
    CALL(evt_rm_side_facing, LW(0), LW(4))
    CALL(evt_mario_set_dispdir, LW(4))
    CALL(evt_mario_paper_pose_dokan, 5)
    CALL(evt_rm_side_move, LW(0), 1)
    CALL(evt_fade_entry, FADE_OUT_BLACK, 200, 0, 0, 0)
    WAIT_MS(250)
    IF_INT_EQUAL(LW(0), 0)
        SET_VALUE(LW(0), 1)
    ELSE
        SET_VALUE(LW(0), 0)
    END_IF
    CALL(evt_rm_side_other, LW(0), LW(1), LW(2), LW(3), LW(4))
    CALL(evt_mario_dokan_prepare, 4)
    CALL(evt_cam_road_reset2, LW(1), LW(2), LW(3))
    WAIT_FRAMES(2)
    CALL(evt_fade_entry, FADE_IN_BLACK, 200, 0, 0, 0)
    CALL(evt_snd_sfxon_3d, STRING("SFX_MARIO_DOKAN1"), LW(1), LW(2), LW(3), 0)
    CALL(evt_mario_set_dispdir, LW(4))
    CALL(evt_mario_paper_pose_dokan, 4)
    CALL(evt_rm_side_move, LW(0), 0)
    CALL(evt_mario_dokan_end)
    CALL(evt_mario_cont_onoff, 1)
    CALL(evt_mario_cam_on)
    CALL(evt_mario_key_onoff, 1)
    WAIT_MS(300)
    GOTO(0)
    RETURN
EVT_END()

void portRemakeSidePipesRoom(void) {
    static s32 sFor;
    if (strcmp(gp->currentMapName, HALL) != 0 || !portRemakeMap(PORT_RM_SHORTCUT_PIPES) ||
        !portRemakeMapRule(PORT_RM_RULE_SIDE) || rtRemakeVersion() != RT_REMAKE_SUPPORTED ||
        (gp->mapEventId != 0 && gp->mapEventId == sFor)) {
        return;
    }
    sFor = gp->mapEventId;
    evtEntry(rm_side_pipes, 0, 0);
}
