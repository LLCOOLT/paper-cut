/* Which way round a paper form shows the picture on it (port/paper_side.h) */
#include "port/paper_side.h"
#include "port/paper_side_math.h"
#include "port/remake_3d.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mario/mariost.h"

int gPortPaperSide;

#define FORMS 16
static struct {
    int pose; /* (+ 1; 0 free) */
    int side;
    OSTime at;
} sForm[FORMS];
static int sNow = -1;
static PaperSide sSheet; /* the form being drawn: its passes' triangles */
static int sSheetPose = -1;
static OSTime sSheetAt;

static int on(void) {
    static int v = -1;
    if (v < 0) {
        const char* e = getenv("TTYD_REMAKE_PAPERSIDE");
        v = e == NULL || e[0] != '0';
    }
    return v;
}

static int stale(OSTime at) {
    const OSTime d = gp->renderTime - at;
    return d < 0 || d > OS_TIMER_CLOCK / 6; /* (ten frames) */
}

void portPaperSideBegin(int poseId) {
    int i, slot = 0;
    sNow = -1;
    gPortPaperSide = 0;
    if (!on() || !portRemakeModelsOn()) {
        return;
    }
    for (i = 0; i < FORMS; i++) {
        if (sForm[i].pose == poseId + 1) {
            slot = i;
            break;
        }
        if (sForm[i].at < sForm[slot].at) {
            slot = i;
        }
    }
    if (i == FORMS) {
        memset(&sForm[slot], 0, sizeof(sForm[slot]));
        sForm[slot].pose = poseId + 1;
        sForm[slot].side = -1;
    }
    if (sForm[slot].side >= 0 && stale(sForm[slot].at)) {
        sForm[slot].side = -1;
    }
    if (sSheetPose != poseId || sSheetAt != gp->renderTime) { /* (a frame's passes add up) */
        sSheet.n = 0;
        sSheetPose = poseId;
        sSheetAt = gp->renderTime;
    }
    sNow = slot;
    gPortPaperSide = 1;
}

void portPaperSideFan(MtxPtr posMtx, int n, const Vec* pos, const f32 (*uv)[2], const f32 (*tex)[4], int cull) {
    float eye[3][3], st[3][2];
    int k, c;
    if (sNow < 0 || cull == GX_CULL_ALL) {
        return;
    }
    for (k = 2; k < n; k++) {
        const int at[3] = {0, k - 1, k};
        for (c = 0; c < 3; c++) {
            Vec v;
            PSMTXMultVec(posMtx, &pos[at[c]], &v);
            eye[c][0] = v.x;
            eye[c][1] = v.y;
            eye[c][2] = v.z;
            st[c][0] = tex[0][0] * uv[at[c]][0] + tex[0][1] * uv[at[c]][1] + tex[0][2] + tex[0][3];
            st[c][1] = tex[1][0] * uv[at[c]][0] + tex[1][1] * uv[at[c]][1] + tex[1][2] + tex[1][3];
        }
        paperSideTri(&sSheet, (const float(*)[3])eye, (const float(*)[2])st,
                     cull == GX_CULL_BACK ? 1 : cull == GX_CULL_FRONT ? 2 : 0);
    }
}

void portPaperSideEnd(void) {
    gPortPaperSide = 0;
    if (sNow >= 0) {
        const int was = sForm[sNow].side, now = paperSideOf(&sSheet, was);
        static int log = -1;
        if (log < 0) {
            const char* e = getenv("TTYD_REMAKE_TURN_LOG");
            log = e != NULL && e[0] != '\0' && e[0] != '0';
        }
        if (now >= 0) {
            sForm[sNow].side = now;
            sForm[sNow].at = gp->renderTime;
        }
        if (log && now != was && now >= 0) {
            printf("[paperside] pose %d shows its picture %s\n", sForm[sNow].pose - 1, now ? "mirrored" : "as taken");
            fflush(stdout);
        }
        sNow = -1;
    }
}

int portPaperSide(int poseId) {
    int i;
    for (i = 0; on() && i < FORMS; i++) {
        if (sForm[i].pose == poseId + 1 && !stale(sForm[i].at)) {
            return sForm[i].side;
        }
    }
    return -1;
}
