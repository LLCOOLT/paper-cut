#ifndef PORT_REMAKE_CAM_ARC_H
#define PORT_REMAKE_CAM_ARC_H
/* The remake's way from one camera to another (remake_camshots_pc.c), the sums alone so that a small native program can
 * check them (tools/port/remake_cam_arc_test.c): the look-at, the turn and the distance each go their own way, so the
 * eye runs along an arc at its distance instead of cutting the corner. */
#include <math.h>

#define ARC_PI 3.14159265f
#define ARC_NO_TURN 1000.0f /* *turn before a move's first frame */

/* a camera's distance and the way from its look-at to its eye: 0 none to speak of, or straight up or down */
static inline int arcAngles(const float eye[3], const float at[3], float* dist, float* yaw, float* pitch) {
    const float x = eye[0] - at[0], y = eye[1] - at[1], z = eye[2] - at[2];
    const float flat = sqrtf(x * x + z * z);
    *dist = sqrtf(flat * flat + y * y);
    if (*dist < 1.0f || flat < 0.01f * *dist) {
        return 0;
    }
    *yaw = atan2f(x, z);
    *pitch = atan2f(y, flat);
    return 1;
}

/* w of the old camera (oEye, oAt), the rest of the new one: 1 and eye, at; 0 when either has no turn (the straight
 * lines then). *turn: the old camera's turn from the new one's, kept from frame to frame of one move so that it never
 * changes sides; at first within half a turn, exactly half a turn always the same way round */
static inline int arcBlend(const float nEye[3], const float nAt[3], const float oEye[3], const float oAt[3], float w,
                           float* turn, float eye[3], float at[3]) {
    float dn, yn, pn, dold, yo, po, t, yaw, pitch, a[3], d;
    int i;
    if (!arcAngles(nEye, nAt, &dn, &yn, &pn) || !arcAngles(oEye, oAt, &dold, &yo, &po)) {
        return 0;
    }
    t = yo - yn;
    if (*turn == ARC_NO_TURN) {
        while (t > ARC_PI - 1e-3f) {
            t -= 2.0f * ARC_PI;
        }
        while (t < -ARC_PI - 1e-3f) {
            t += 2.0f * ARC_PI;
        }
    } else {
        while (t - *turn > ARC_PI) {
            t -= 2.0f * ARC_PI;
        }
        while (t - *turn < -ARC_PI) {
            t += 2.0f * ARC_PI;
        }
    }
    *turn = t;
    yaw = yn + t * w;
    pitch = pn + (po - pn) * w;
    d = dn + (dold - dn) * w;
    for (i = 0; i < 3; i++) { /* the new look-at measured with the old distance, then the look-at between the two */
        const float n = nEye[i] + (nAt[i] - nEye[i]) * dold / dn;
        a[i] = n + (oAt[i] - n) * w;
    }
    eye[0] = a[0] + dold * cosf(pitch) * sinf(yaw);
    eye[1] = a[1] + dold * sinf(pitch);
    eye[2] = a[2] + dold * cosf(pitch) * cosf(yaw);
    for (i = 0; i < 3; i++) {
        at[i] = eye[i] + (a[i] - eye[i]) * d / dold;
    }
    return 1;
}
#endif
