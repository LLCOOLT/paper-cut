/* $TTYD_SMOOTH_LOG=N (tests): what the eye sees, frame by frame. For N frames shown from game frame
 * $TTYD_SMOOTH_FROM (default 300), one line each: the real time the frame was handed to the screen (ns, the
 * host's clock, after the present), the time it was due, its place in its game frame (t; 1: the game's own frame),
 * the game camera's eye and target and Mario's position as that frame drew them (the blended values of an in-between
 * frame), and how long the present itself took. tools/port/smooth_check.py reads them: in a steady pan or walk
 * every frame shown moves the same step, and the frames are handed over at the display's even pace.
 *
 *   [smooth] r <retrace> k <kind> t <t> ns <shown> due <due> pres <present us> slack <us> cam <x y z> at <x y z>
 *            mario <x y z>
 *
 * slack: from when the frame was drawn (ready to be handed over) to when it was due; under 0, it came late
 *
 * kind: 0 the game's own frame, 1 an in-between frame, 2 an in-between frame standing in for an undrawn game frame */
#include <SDL3/SDL_timer.h>
#include <dolphin/vi.h>
#include <stdio.h>
#include <stdlib.h>
#include "driver/camdrv.h"
#include "driver/mapdrv.h"
#include "win/win_main.h"
#include <string.h>
#include "mario/mario.h"
#include "mario/mariost.h"
#include "port/aurora_pc.h"

static int sLeft = -1;
static unsigned sFrom;
static Vec sCam, sAt, sMario;
static int sHave;
/* $TTYD_SMOOTH_MAPOBJ=<map part>: also the point (100, 0, 0) of it in the world as each frame drew it, and its first
 * material's texture scroll (tx, ty); and at the first frame logged, the map's playing animations
 * ([smooth] map anim ...) to pick a part from */
static Vec sObj, sObjOwn;
static f32 sUv[2], sUvOwn[2];
static int sObjHave, sObjOwnHave;

static MapObject* mapObj(void) {
    static const char* sName = (const char*)1;
    if (sName == (const char*)1) {
        sName = getenv("TTYD_SMOOTH_MAPOBJ");
    }
    return sName != NULL && sName[0] != '\0' ? mapGetMapObj(sName) : NULL;
}

static int menuOn(void) {
    static int sOn = -1;
    if (sOn < 0) {
        const char* e = getenv("TTYD_SMOOTH_MENU");
        sOn = e != NULL && e[0] == '1';
    }
    return sOn;
}

/* $TTYD_SMOOTH_MENU=1: the pause menu instead: its five windows' places summed (x, y) and its help box's y; as uv
 * the Party wheel's turn and the item list's scroll */
static void menuSample(Vec* p, f32* uv, int* have) {
    WindowWork* w = winGetPtr();
    s32 i;
    *have = 0;
    if (w == NULL || !winCheck()) {
        return;
    }
    p->x = p->y = 0.0f;
    for (i = 0; i < 5; i++) {
        p->x += w->menu[i].x;
        p->y += w->menu[i].y;
    }
    p->z = w->helpY;
    uv[0] = w->party.angle;
    uv[1] = w->item.scroll[0];
    *have = 1;
}

void* portMapMaterialNamed(const char* name); /* mapdrv.c */

/* $TTYD_SMOOTH_MAPMAT=<material>: uv is its texture scrolls (every sampler's tx, ty summed) */
static int matSample(f32* uv) {
    static const char* sName = (const char*)1;
    MapMaterial* m;
    s32 i;
    if (sName == (const char*)1) {
        sName = getenv("TTYD_SMOOTH_MAPMAT");
    }
    m = sName != NULL && sName[0] != '\0' ? (MapMaterial*)portMapMaterialNamed(sName) : NULL;
    if (m == NULL && sName != NULL && sName[0] != '\0') {
        char buf[96]; /* (as mapMain: the name, else with _v, else _v_x) */
        snprintf(buf, sizeof(buf), "%s_v", sName);
        m = (MapMaterial*)portMapMaterialNamed(buf);
        if (m == NULL) {
            snprintf(buf, sizeof(buf), "%s_v_x", sName);
            m = (MapMaterial*)portMapMaterialNamed(buf);
        }
    }
    if (m == NULL) {
        return 0;
    }
    uv[0] = uv[1] = 0.0f;
    for (i = 0; i < 8; i++) {
        uv[0] += m->xforms[i].tx + m->xforms[i].sx;
        uv[1] += m->xforms[i].ty + m->xforms[i].rot;
    }
    return 1;
}

float portRemakeIdleProbe(void); /* remake_3d.cpp */
int portInterpDrawClockTake(float* v); /* interp_aurora.c */

static void objSample(Vec* p, f32* uv, int* have) {
    MapObject* o;
    Vec v = {100.0f, 100.0f, 100.0f};
    static int sRemake = -1;
    if (sRemake < 0) {
        const char* e = getenv("TTYD_SMOOTH_REMAKE");
        sRemake = e != NULL && e[0] == '1';
    }
    {
        /* $TTYD_SMOOTH_DRAWCLOCK=1: the frame count the effects' and menus' draws moved by (PORT_RETRACE_F,
         * port/interp_clock.h) as this frame drew it (x) */
        static int sClock = -1;
        f32 c;
        if (sClock < 0) {
            const char* e = getenv("TTYD_SMOOTH_DRAWCLOCK");
            sClock = e != NULL && e[0] == '1';
        }
        if (sClock) {
            *have = portInterpDrawClockTake(&c);
            p->x = c;
            p->y = p->z = 0.0f;
            uv[0] = uv[1] = 0.0f;
            return;
        }
    }
    if (sRemake) {
        /* $TTYD_SMOOTH_REMAKE=1: a remake room's idle loops' frame as the last object drew it (x; a loop's wrap
         * a step back) */
        const f32 f = portRemakeIdleProbe();
        *have = f >= 0.0f;
        p->x = f;
        p->y = p->z = 0.0f;
        uv[0] = uv[1] = 0.0f;
        return;
    }
    if (menuOn()) {
        menuSample(p, uv, have);
        return;
    }
    o = mapObj();
    *have = 0;
    if (o == NULL) {
        if (matSample(uv)) {
            p->x = p->y = p->z = 0.0f;
            *have = 1;
        }
        return;
    }
    PSMTXMultVec(o->modelWorldMtx, &v, p);
    uv[0] = uv[1] = 0.0f;
    if (o->joints != NULL && o->joints->partCount > 0 && o->joints->parts[0].material != NULL) {
        uv[0] = o->joints->parts[0].material->xforms[0].tx;
        uv[1] = o->joints->parts[0].material->xforms[0].ty;
    }
    *have = 1;
    if (matSample(uv)) {
        return;
    }
}

/* the game's own frame's draw is done (mariost.c, after camDraw): the map as it drew it */
void portSmoothSampleOwnDraw(void) {
    if (portSmoothLogOn() && gp != NULL && VIGetRetraceCount() + 2 >= sFrom) {
        objSample(&sObjOwn, sUvOwn, &sObjOwnHave);
    }
}

/* an in-between frame's map, blended (interp_aurora.c drawScene) */
void portSmoothSampleMap(void) {
    if (portSmoothLogOn() && gp != NULL && VIGetRetraceCount() + 1 >= sFrom) {
        objSample(&sObj, sUv, &sObjHave);
    }
}

static void listAnims(void) {
    static int sDone;
    MapWork* wp = mapGetWork();
    s32 e, i;
    if (sDone || wp == NULL) {
        return;
    }
    for (e = 0; e < wp->entries[0].count && e < 2; e++) {
        MapEntry* entry = &wp->entries[e];
        for (i = 0; i < entry->numAnims; i++) {
            MapEntryAnimData* a = &entry->animData[i];
            MapAnimHeader* h = a->anim;
            if (h == NULL || !(a->flags & MAP_ANIM_FLAG_PLAYING)) {
                continue;
            }
            sDone = 1; /* (once the map has some playing) */
            {
                s32 j;
                for (j = 0; h->jointAnims != NULL && j < h->jointAnims->count; j++) {
                    printf("[smooth] map anim %s joint %s\n", h->name, (const char*)h->jointAnims->items[j]->name);
                }
            }
            printf("[smooth] map anim %s: flags 0x%x, %d joints (first %s), %d material tracks (first %s)\n",
                   h->name != NULL ? h->name : "?", (unsigned)a->flags, h->jointAnims ? (int)h->jointAnims->count : 0,
                   h->jointAnims && h->jointAnims->count > 0 ? (const char*)h->jointAnims->items[0]->name : "-",
                   h->materialAnims ? (int)h->materialAnims->count : 0,
                   h->materialAnims && h->materialAnims->count > 0 ? (const char*)h->materialAnims->items[0]->name
                                                                    : "-");
        }
    }
}

int portSmoothLogOn(void) {
    if (sLeft < 0) {
        const char* v = getenv("TTYD_SMOOTH_LOG");
        const char* f = getenv("TTYD_SMOOTH_FROM");
        sLeft = v != NULL ? atoi(v) : 0;
        sFrom = f != NULL ? (unsigned)atoi(f) : 300u;
        if (sLeft > 0) {
            printf("[smooth] logging %d frames shown from game frame %u\n", sLeft, sFrom);
            fflush(stdout);
        }
    }
    return sLeft > 0;
}

/* the state the frame about to be shown draws with: an in-between frame's blended state (interp_aurora.c, after the
 * blend), or the game's own frame's, which is the snapshot (interp_aurora.c: at the retrace the game has already run
 * the next frame's logic, so the live state is a game frame ahead of the picture) */
void portSmoothSampleAt(const Vec* cam, const Vec* at, const Vec* mario) {
    if (!portSmoothLogOn() || VIGetRetraceCount() + 1 < sFrom) {
        return;
    }
    sCam = *cam;
    sAt = *at;
    sMario = *mario;
    sHave = 1;
}

void portSmoothSample(void) {
    CameraEntry* c;
    if (!portSmoothLogOn() || gp == NULL || VIGetRetraceCount() + 1 < sFrom) {
        return;
    }
    c = camGetPtr(CAMERA_3D);
    if (c == NULL || marioGetPtr() == NULL) {
        return;
    }
    portSmoothSampleAt(&c->cameraPos, &c->cameraAt, &marioGetPtr()->position);
}

/* the frame was just handed to the screen (vi_aurora.c, after endFrame) */
void portSmoothShown(unsigned retrace, int kind, float t, long long dueNs, long long presentNs, long long slackUs) {
    if (!portSmoothLogOn() || retrace < sFrom || !sHave) {
        return;
    }
    sLeft--;
    listAnims();
    if (kind == 0) {
        sObj = sObjOwn;
        sUv[0] = sUvOwn[0];
        sUv[1] = sUvOwn[1];
        sObjHave = sObjOwnHave;
    }
    printf("[smooth] r %u k %d t %.4f ns %lld due %lld pres %lld slack %lld cam %.3f %.3f %.3f at %.3f %.3f %.3f mario %.3f %.3f "
           "%.3f\n",
           retrace, kind, (double)t, (long long)SDL_GetTicksNS(), dueNs, presentNs / 1000, slackUs, (double)sCam.x,
           (double)sCam.y, (double)sCam.z, (double)sAt.x, (double)sAt.y, (double)sAt.z, (double)sMario.x,
           (double)sMario.y, (double)sMario.z);
    if (sObjHave) {
        printf("[smooth] obj %.3f %.3f %.3f uv %.5f %.5f\n", (double)sObj.x, (double)sObj.y, (double)sObj.z,
               (double)sUv[0], (double)sUv[1]);
    }
    sObjHave = 0;
    if (sLeft == 0) {
        puts("[smooth] done");
    }
    fflush(stdout);
    sHave = 0;
}
