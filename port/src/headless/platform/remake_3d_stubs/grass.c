/* headless stub of port/settings/hd/remake_3d_api/grass.inc (no remake models headless) */
#include "../../../../settings/hd/remake_3d_api/grass.h"

int portRemakeGrassOn(void) {
    return 0;
}

void portRemakeGrassDisc(int who, float x, float y, float z, float reach, int steps) {
    (void)who;
    (void)x;
    (void)y;
    (void)z;
    (void)reach;
    (void)steps;
}

float portRemakeGrassReach(int member) {
    (void)member;
    return 0.0f;
}

int portRemakeGrassOwn(void) {
    return 0;
}

void portRemakeGrassBlown(int on) {
    (void)on;
}
