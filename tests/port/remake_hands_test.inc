// The finale's hands (port/include/port/remake_hands_math.h). #included by remake_deferred_test.cpp, which calls
// test_hands() and owns the check helpers (near, yes). The numbers are our own.
#include "port/remake_hands_math.h"

static void test_hands() {
  using namespace rhand;
  // they come one way only, and what they have reached never lights up again
  bool on = true;
  float was = 0.0f;
  for (int i = 0; i <= 100; i++) {
    const float s = figure(behind(float(i) * 0.05f, 1.0f, 2.0f, 1.0f, 0));
    on = on && s >= was;
    was = s;
  }
  yes("hands: a figure only darkens", on);
  near("hands: to the end", was, 1.0, 1e-6);
  yes("hands: not there yet", shade(behind(1.0f, 2.0f, 1.0f, 1.0f, 0), 0.0f) == 0.0f);
  near("hands: a finger is dark", shade(0.5f, 0.0f), 1.0, 0.0);
  near("hands: light between them", shade(0.5f, 1.0f), 0.0, 0.0);
  near("hands: closed once they have passed", shade(1.0f + kClose, 1.0f), 1.0, 1e-6);
  yes("hands: a later row is later", behind(3.0f, 1.0f, 2.0f, 1.0f, 1) < behind(3.0f, 1.0f, 2.0f, 1.0f, 0));
  yes("hands: rows between the two speeds", speed(0.8f, 1.2f, 1) > 0.8f && speed(0.8f, 1.2f, 1) < 1.2f);
  yes("hands: frames go round", frameAt(0.0f, 30.0f, 0) == 0 && frameAt(29.9f, 30.0f, 0) == kFrames - 1 &&
                                    frameAt(30.0f, 30.0f, 0) == 0);
}
