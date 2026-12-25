// Who bends the grass (grass.h): the discs remake_3d_grass.inc's grassStep presses in.
#include "grass.h"

int portRemakeGrassOn(void) {
  return grassWho() && portRemake3dRoomActive() != 0 && sToRemakeOk && !sTufts.empty() && houseInside() == nullptr ? 1
                                                                                                                 : 0;
}

void portRemakeGrassDisc(int who, float x, float y, float z, float reach, int steps) {
  if (portRemakeGrassOn() != 0) {
    sGrassDiscs.set(rgrs::Disc{{x, y, z}, reach, who, steps, sStatFrame});
  }
}

float portRemakeGrassReach(int member) {
  return member >= 0 && member < 8 ? sGrassMap.reach[member] : kGrassReach;
}

int portRemakeGrassOwn(void) {
  return sGrassMap.own ? 1 : 0;
}

void portRemakeGrassBlown(int on) {
  sGrassBlown = on != 0;
}
