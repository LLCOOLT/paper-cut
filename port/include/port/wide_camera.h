/* wide_camera.h: how much of the widened frame's width the game's own 4:3 picture takes, camera by camera
 * (portWidescreenCamera, port/src/aurora/widescreen_aurora.c). */
#ifndef PORT_WIDE_CAMERA_H
#define PORT_WIDE_CAMERA_H

#include "driver/camdrv.h"

#define PORT_GAME_ASPECT (608.0f / 480.0f)

/* aspect: the frame's, 0 the game's own; view3d: a 3D view inside a picture (portWideView3DStretch), 0 none */
static inline float portWideCameraScale(int cameraId, float aspect, float view3d) {
    if (!(aspect > 0.0f)) {
        return 1.0f;
    }
    switch (cameraId) {
    case CAMERA_BACKGROUND: /* full-screen background pictures */
    case CAMERA_FADE:       /* full-screen fades */
    case CAMERA_FADE2:
        return 1.0f;
    case CAMERA_OFFSCREEN:
    case CAMERA_SHADOW:
        /* pictures drawn to be copied out of the frame, one after the other (a paper form's, the crowds'; Earth
           Tremor's floor, a turning panel's): the copy's 608 units are the whole frame, so they are drawn over all of
           it too. Squeezed, a character folding or gone see-through, and every Fuzzy of a horde, was 0.71 as wide at
           16:9 */
        return 1.0f;
    case CAMERA_3D:
        return view3d > 0.0f ? 1.0f / view3d : PORT_GAME_ASPECT / aspect;
    default: return PORT_GAME_ASPECT / aspect;
    }
}

#endif
