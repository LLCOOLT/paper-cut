/* Smorg's swarm as the remake's figures, the game's side (port/remake_swarm.h): the sprite driver's own list and
 * places, read each draw */
#include "port/remake_swarm.h"
#include "port/remake_3d.h"
#include "port/remake_look.h"

#include <stddef.h>

#include "driver/camdrv.h"
#include "driver/extdrv.h"

#define PICS 128
#define ONES 1024

static int swarm(float (*view)[4], int offscreen) {
    static RemakeSwarmPic pics[PICS];
    static RemakeSwarmOne ones[ONES];
    const ExtdrvTexInfo* list = portExtTexInfo();
    const ExtdrvPose* pose = extGetPosePtr();
    const int total = extGetPoseNum();
    int nPics = 0, n = 0, i, drawn;
    if (list == NULL || pose == NULL || !portRemakeModelsOn()) {
        return 0;
    }
    for (; list[nPics].group != NULL; nPics++) {
        if (nPics == PICS) {
            return 0;
        }
        pics[nPics].file = list[nPics].group;
        pics[nPics].anim = list[nPics].anim;
        pics[nPics].frame = list[nPics].frame;
    }
    if (total > ONES) {
        return 0;
    }
    for (i = 0; i < total; i++) {
        /* (-1000: where the game keeps the ones it has no place for) */
        if ((pose[i].flags & EXT_POSE_FLAG_ACTIVE) && (*pose[i].mtx)[1][3] > -900.0f && pose[i].texId >= 0 &&
            pose[i].texId < nPics) {
            ones[n].at = (const float (*)[4]) * pose[i].mtx;
            ones[n].pic = pose[i].texId;
            n++;
        }
    }
    portRemakeDrawAsEnemy(1);
    drawn = portRemake3dSwarm(pics, nPics, ones, n, view, offscreen);
    portRemakeDrawAsEnemy(0);
    return drawn;
}

void portRemakeSwarmLoad(void) { swarm(NULL, 0); }

int portRemakeSwarmDraw(int offscreen) { return swarm(camGetCurPtr()->view, offscreen); }
