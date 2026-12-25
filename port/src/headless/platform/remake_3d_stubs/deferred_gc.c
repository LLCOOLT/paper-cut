/* headless stubs: port/settings/hd/remake_3d_deferred.inc's kept GameCube parts in the remake room (mapdrv.c), the
   remake item picture (remake_3d.cpp) and GXSetDstAlpha (Aurora's GX): the headless build draws nothing, so none
   of them has anything to do (Begin 0: drawn as before) */
#include <dolphin/gx.h>

#include "port/remake_3d.h"

int portRemakeDeferredGcBegin(void) {
    return 0;
}

void portRemakeDeferredGcPart(void) {
}

void portRemakeDeferredGcEnd(void) {
}

int portRemakeDeferredCharBegin(void) {
    return 0;
}

void portRemakeDeferredCharLight(int materialLightFlag) {
    (void)materialLightFlag;
}

void portRemakeDeferredCharEnd(void) {
}

int portRemakeDeferredRoomActive(void) {
    return 0;
}

int portRemakeCharShadow(float (*view)[4], float (*mtx)[4], const float owner[3], float size, float sizeY,
                         float strength, int placedByRay) {
    (void)view;
    (void)mtx;
    (void)owner;
    (void)size;
    (void)sizeY;
    (void)strength;
    (void)placedByRay;
    return 0;
}

void portRemake3dItemPicture(const struct PortTexInfo* tex) {
    (void)tex;
}

void GXSetDstAlpha(GXBool enable, u8 alpha) {
    (void)enable;
    (void)alpha;
}

void portRemakeFighterDraw(int key, float mul) {
    (void)key;
    (void)mul;
}

void portRemakeFighterRound(int key, float x, float z) {
    (void)key;
    (void)x;
    (void)z;
}
