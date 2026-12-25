// The remake rooms' objects that fade near the camera (port/include/port/remake_nearfade_math.h): the fade's length,
// a turn in the middle, and the guards. #included by remake_deferred_test.cpp, which calls test_nearfade() and owns
// the check helpers (near, yes).
#include "port/remake_nearfade_math.h"

static void test_nearfade() {
  using namespace rnear;
  // the first frame: as it is, no fade
  State a;
  step(a, true, 1, false);
  yes("near fade first frame near: gone at once", visible(a) == 0.0f);
  State s;
  step(s, false, 1, false);
  yes("near fade first frame far: whole", visible(s) == 1.0f);
  // out: slow, then quick, gone on the 8th frame
  float was = 1.0f, first = 0.0f, most = 0.0f;
  for (int f = 1; f <= 8; f++) {
    step(s, true, 1, false);
    const float v = visible(s);
    yes("near fade out: never back up", v < was);
    yes("near fade out: gone on the 8th frame alone", (v == 0.0f) == (f == 8));
    first = f == 1 ? was - v : first;
    most = std::fmax(most, was - v);
    was = v;
  }
  yes("near fade out: leaves slowly", first < 0.05f && first < most);
  step(s, true, 5, false);
  yes("near fade out: stays gone", visible(s) == 0.0f);
  // back: straight, whole on the 8th frame
  for (int f = 1; f <= 8; f++) {
    step(s, false, 1, false);
    yes("near fade in: whole on the 8th frame alone", (visible(s) == 1.0f) == (f == 8));
  }
  // to and fro on the line: it turns round from where it is, never a jump
  was = 1.0f;
  float jump = 0.0f;
  for (int f = 0; f < 60; f++) {
    step(s, (f / 3) % 2 == 0, 1, false);
    jump = std::fmax(jump, std::fabs(visible(s) - was));
    was = visible(s);
  }
  yes("near fade to and fro: no jump", jump < 0.45f && jump > 0.0f);
  // several game frames in one picture are the same as one by one; none are none
  State m, n;
  step(m, false, 1, false);
  step(n, false, 1, false);
  step(m, true, 4, false);
  for (int f = 0; f < 4; f++) {
    step(n, true, 1, false);
  }
  near("near fade four frames at once", visible(m), visible(n), 1e-6);
  step(m, true, 0, false);
  near("near fade another picture of the frame", visible(m), visible(n), 1e-6);
  step(m, false, 1, true);
  yes("near fade behind the cover: at once", visible(m) == 1.0f);

  // the distance is flat, and none of 0
  const float eye[3] = {0, 90, 0}, at[3] = {3, 0, 4};
  yes("near fade distance is flat", within(eye, at, 5.01f) && !within(eye, at, 5.0f) && !within(eye, at, 0.0f));
  // the guards
  const float deckLo[3] = {-200, 0, -10}, deckHi[3] = {200, 20, 10}, on[3] = {50, 12, 0}, off[3] = {50, 12, 40};
  yes("near fade stands on a bridge", standsOn(deckLo, deckHi, on) && !standsOn(deckLo, deckHi, off));
  const float postLo[3] = {-20, 0, -20}, postHi[3] = {20, 300, 20}, foot[3] = {5, 0, 5}, top[3] = {5, 300, 5};
  yes("near fade stands at a post's foot, not on it", !standsOn(postLo, postHi, foot) && standsOn(postLo, postHi, top));
  const float cam[3] = {0, 100, 500}, him[3] = {0, 0, 0};
  const float farLo[3] = {-20, 0, -80}, farHi[3] = {20, 200, -40}, nearLo[3] = {-20, 0, 200}, nearHi[3] = {20, 200, 240};
  yes("near fade: beyond him, before him", !before(farLo, farHi, cam, him) && before(nearLo, nearHi, cam, him));
  const float asideLo[3] = {100, 0, 200}, asideHi[3] = {140, 200, 240};
  yes("near fade: in the way", between(nearLo, nearHi, cam, him) && !between(asideLo, asideHi, cam, him) &&
                                   !between(farLo, farHi, cam, him));
}
