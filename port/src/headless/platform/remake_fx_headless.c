/* Remake effects on the headless build: the C++ half (port/settings/hd/remake_fx.cpp) is Aurora's only, and Remake
 * models are off here (portRemakeModelsOn), so the game's C half (port/src/common/remake_fx_pc.c) never starts a
 * set; these only let it link. */
#include "../../../settings/hd/remake_fx.h"

int portRemakeFxSpawn(const char* func, int type, int inBattle, const char* area, float x, float y, float z,
                      float scale, const void* effect) {
    (void)func; (void)type; (void)inBattle; (void)area; (void)x; (void)y; (void)z; (void)scale; (void)effect;
    return 0;
}
void portRemakeFxNumber(const void* effect, int number) { (void)effect; (void)number; }
void portRemakeFxMove(const void* effect, float x, float y, float z) { (void)effect; (void)x; (void)y; (void)z; }
void portRemakeFxPlace(const void* effect, int nth, float x, float y, float z) {
    (void)effect; (void)nth; (void)x; (void)y; (void)z;
}
void portRemakeFxLevel(const void* effect, float level) { (void)effect; (void)level; }
void portRemakeFxPose(const void* effect, float yawDeg, float alpha, int showModel, int inWorld) {
    (void)effect; (void)yawDeg; (void)alpha; (void)showModel; (void)inWorld;
}
void portRemakeFxTurn(const void* effect, float yawDeg, int mirrorZ) {
    (void)effect; (void)yawDeg; (void)mirrorZ;
}
void portRemakeFxTurnTo(const void* effect, const float frame[9], int gcAxis) {
    (void)effect; (void)frame; (void)gcAxis;
}
void portRemakeFxStop(const void* effect) { (void)effect; }
int portRemakeFxTick(const char* area, int inBattle, int effectsOn, unsigned* ids, float* centres, int max) {
    (void)area; (void)inBattle; (void)ids; (void)centres; (void)max;
    return 0;
}
void portRemakeFxDraw(unsigned id, float (*view)[4]) { (void)id; (void)view; }
void portRemakeFxAmbient(int on) { (void)on; }
void portRemakeFxPropAnim(const void* effect, const char* anim, const char* then, int pin) {
    (void)effect; (void)anim; (void)then; (void)pin;
}
void portRemakeFxBackdrop(const void* effect, int cam, float alpha) { (void)effect; (void)cam; (void)alpha; }
int portRemakeFxIsModel(unsigned id) {
    (void)id;
    return 0;
}
int portRemakeFxParts(unsigned id) {
    (void)id;
    return 0;
}
void portRemakeFxPass(int parts) { (void)parts; }
int portRemakeFxCamOf(unsigned id) {
    (void)id;
    return 4; /* CAMERA_3D */
}
void portRemakeFxProj(float sx, float sy) { (void)sx; (void)sy; }
int portRemakeFxGround(int act, int painted, int surface, int style, const char* object, const char* room, float x,
                       float y, float z, float scale, const void* effect, unsigned* flags) {
    (void)act; (void)painted; (void)surface; (void)style; (void)object; (void)room; (void)x; (void)y; (void)z;
    (void)scale; (void)effect; (void)flags;
    return 0;
}
int portRemakeFxAlive(const void* effect) { (void)effect; return 0; }
void portRemakeFxSize(const void* effect, float scale) { (void)effect; (void)scale; }
