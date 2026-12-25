/* headless stub of port/settings/hd/remake_3d_api/ground.inc (no remake models headless) */
#include "../../../../settings/hd/remake_3d_api/ground.h"

int portRemake3dGroundReady(void) {
    return 0;
}

int portRemake3dGroundAt(int water, float x, float z, float y0, float y1, PortGroundHit* out) {
    (void)water;
    (void)x;
    (void)z;
    (void)y0;
    (void)y1;
    (void)out;
    return 0;
}

float portRemake3dGroundUnit(void) {
    return 0.0f;
}
