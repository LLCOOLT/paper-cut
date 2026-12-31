/* wide_camera_test: each camera's part of the widened frame's width (port/include/port/wide_camera.h). */
#include "port/wide_camera.h"

#include <math.h>
#include <stdio.h>

static int sFailed;

static void expect(const char* what, float is, float wanted) {
    const int ok = fabsf(is - wanted) < 0.001f;
    sFailed += !ok;
    printf("%s: %s: %.3f, wanted %.3f\n", ok ? "ok" : "FAIL", what, is, wanted);
}

int main(void) {
    static const float kAspects[] = {16.0f / 9.0f, 21.0f / 9.0f};
    int i, c;
    for (c = 0; c < CAMERA_MAX; c++) {
        expect("the game's own frame", portWideCameraScale(c, 0.0f, 0.0f), 1.0f);
    }
    for (i = 0; i < 2; i++) {
        const float a = kAspects[i], game = 608.0f / 480.0f / a;
        expect("pictures copied out of the frame", portWideCameraScale(CAMERA_OFFSCREEN, a, 0.0f), 1.0f);
        expect("a floor or panel copied out of it", portWideCameraScale(CAMERA_SHADOW, a, 0.0f), 1.0f);
        expect("backgrounds", portWideCameraScale(CAMERA_BACKGROUND, a, 0.0f), 1.0f);
        expect("fades", portWideCameraScale(CAMERA_FADE, a, 0.0f), 1.0f);
        expect("fades 2", portWideCameraScale(CAMERA_FADE2, a, 0.0f), 1.0f);
        expect("the room", portWideCameraScale(CAMERA_3D, a, 0.0f), game);
        expect("the room in a storybook's picture", portWideCameraScale(CAMERA_3D, a, 1.25f), 0.8f);
        expect("see-through objects and shadows, copied as the room stands", portWideCameraScale(CAMERA_OFFSCREEN2, a, 0.0f),
               game);
        expect("menus", portWideCameraScale(CAMERA_2D, a, 0.0f), game);
    }
    printf("%s\n", sFailed == 0 ? "wide_camera_test: ok" : "wide_camera_test: FAILED");
    return sFailed != 0;
}
