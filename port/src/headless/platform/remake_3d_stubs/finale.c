/* The headless build: no remake rooms, so the finale's scenes are the GameCube's
 * (port/settings/hd/remake_3d_api/sublight_finale.h) */
#include "../../../../settings/hd/remake_3d_api/sublight_finale.h"

void portRemake3dFinaleMark(int what) { (void)what; }
void portRemake3dFinaleLoad(void) {}
void portRemake3dFinaleTick(void) {}
int portRemake3dFinaleFigures(void) { return 0; }
