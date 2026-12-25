// The footprints' models (prints.h; drawn by remake_3d_prints.inc).
#include "prints.h"

int portRemake3dPrintsReady(void) {
  return portRemake3dRoomActive() != 0 && printsLoaded() ? 1 : 0;
}
