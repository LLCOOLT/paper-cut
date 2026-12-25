/* The remake characters' turns and moves on the headless build (port/remake_charmove.h): no remake model is drawn */
#include "port/remake_charmove.h"

#include <stddef.h>

void portRemake3dCharMove(const RemakeCharMove* mv) { (void)mv; }
int portRemake3dCharKind(const char* file, const char* anim) {
    (void)file; (void)anim;
    return 0;
}
void portRemake3dCharAhead(const char* model) { (void)model; }
int portRemake3dCharHasBack(const char* file, const char* anim, const char* backFile) {
    (void)file; (void)anim; (void)backFile;
    return 0;
}
float portRemake3dNearNpc(const char* name) {
    (void)name;
    return 1.0f;
}
