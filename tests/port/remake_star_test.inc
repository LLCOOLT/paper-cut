// The star tiles' glow (port/include/port/remake_star_math.h). #included by remake_deferred_test.cpp, which calls
// test_star() and owns the check helpers (near, yes). The loop here is our own.
#include "port/remake_star_math.h"

static void test_star() {
  using namespace rstar;
  std::vector<float> e(120);
  double mean = 0.0;
  for (size_t i = 0; i < e.size(); i++) {
    e[i] = 1.0f + 2.0f * std::sin(float(i) * 6.2831853f / 120.0f);
    const double u = (double(e[i]) + 1.0) / 4.0;
    mean += u * u * (3.0 - 2.0 * u) / 120.0;
  }
  float p[kPoints], q[kPoints / 2];
  points(e, -1.0f, 3.0f, p);
  for (int i = 0; i < kPoints / 2; i++) {
    q[i] = pack(p[i * 2], p[i * 2 + 1]);
  }
  bool same = true;
  for (int i = 0; i < kPoints; i++) {
    same = same && std::fabs(point(q, i) - p[i]) < 2e-4f;
  }
  yes("star: sixteen points in eight numbers", same);
  near("star: the loop's top", glow(q, 0.25f), 1.0, 1e-3);
  near("star: and its foot", glow(q, 0.75f), 0.0, 1e-3);
  near("star: it closes", glow(q, 0.99999f), glow(q, 0.0f), 1e-3);
  double m = 0.0;
  for (int i = 0; i < 1000; i++) {
    m += double(glow(q, float(i) / 1000.0f)) / 1000.0;
  }
  near("star: the loop's mean is kept", m, mean, 0.01);
  // each of the picture's kinds runs in its own time, and so does the same star one tile on
  yes("star: neighbours differ", std::fabs(shift(0.2f, 0.5f, 0.5f) - shift(0.45f, 0.5f, 0.5f)) > 0.05f &&
                                     std::fabs(shift(0.2f, 0.5f, 0.5f) - shift(0.2f, 1.5f, 0.5f)) > 0.05f);
  yes("star: one star is one", shift(0.2f, 0.1f, 0.9f) == shift(0.2f, 0.8f, 0.2f));
  points(std::vector<float>(10, 2.0f), 2.0f, 2.0f, p);
  yes("star: a loop that doesn't move, no glow", p[0] == 0.0f && p[9] == 0.0f);
}
