/* The room light (port/include/port/room_light.h) at the 3D scene's passes: over the 3D scene, under the HUD, before
 * the soft light and bloom (dispdrv.c portSceneDepthPasses / portScenePasses, replayed at its place in the
 * in-between frames). Here the game's side: the 3D camera's projection and viewport loaded again (Aurora's view of
 * them is the camera's, whatever drew last) and its view handed to the remake rooms' pass
 * (remake_3d_api/room_light.inc). One view only: split screen and stereoscopic 3D leave it out. Draw-only. */
#include <dolphin/gx.h>
#include <dolphin/mtx.h>
#include "driver/camdrv.h"
#include "port/split_screen.h"
#include "port/stereo.h"

#include <stdlib.h>

int portRemake3dLightPass(float (*view)[4]);
int portRemake3dLightWanted(void);

int portRoomLightReadsDepth(void) {
    return portRemake3dLightWanted() && portStereoMode() == PORT_STEREO_OFF && !portSplitScreenActive();
}

void portRoomLightApply(void) {
    CameraEntry* cam;
    if (portStereoMode() != PORT_STEREO_OFF || portSplitScreenActive()) {
        return;
    }
    cam = camGetPtr(CAMERA_3D);
    if (cam == NULL || (cam->flags & CAM_FLAG_HIDDEN)) {
        return;
    }
    /* (Bowser's side-scrolling levels look through a flat, orthographic camera: they were left out, so they drew
       unlit, without the picture's own passes after the light, and their fade waited for a light that never came.
       $TTYD_RMLIGHT_FLATCAM=0: as before) */
    if (cam->projType != GX_PERSPECTIVE) {
        static int sFlat = -1;
        if (sFlat < 0) {
            const char* e = getenv("TTYD_RMLIGHT_FLATCAM");
            sFlat = e == NULL || e[0] != '0';
        }
        if (!sFlat) {
            return;
        }
    }
    GXSetViewport(cam->viewport[0], cam->viewport[1], cam->viewport[2], cam->viewport[3], cam->viewport[4],
                  cam->viewport[5]);
    GXSetScissor(cam->scissor[0], cam->scissor[1], cam->scissor[2], cam->scissor[3]);
    GXSetProjection(cam->projection, cam->projType);
    portRemake3dLightPass(cam->view);
}
