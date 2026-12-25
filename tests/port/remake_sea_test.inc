// The moving sea and the sway under it (port/include/port/remake_sea_math.h). #included by remake_deferred_test.cpp,
// which calls test_sea() and owns the check helpers (near, yes). The numbers are our own.
#include "port/remake_sea_math.h"

static void test_sea() {
  using namespace rsea;
  Wave w[2];
  w[0] = {0.5f, 0.6f, 0.4f, 2.0f, 3.0f, 0.0f, 1.0f};
  float m[3], n[3];
  // one wave along x: up and down by its height, as long as its count says, its way's length no matter
  surface(w, 1, 0.0f, 7.0f, 0.0, m, n);
  near("sea: level where the wave crosses", m[1], 0.0, 1e-6);
  near("sea: the slope there", n[0] / n[1], -0.3, 1e-5);
  surface(w, 1, 1.5707963f / 0.6f, 0.0f, 0.0, m, n);
  near("sea: the crest's height", m[1], 0.5, 1e-5);
  near("sea: level on the crest", n[0], 0.0, 1e-5);
  float a[3], b[3], na[3];
  surface(w, 1, 1.0f, 0.0f, 3.0, a, na);
  surface(w, 1, 1.0f, 0.0f, 3.0 + 6.283185307179586 / 2.0 * 100000.0, b, na);
  near("sea: hours later the same place in the wave", a[1], b[1], 1e-4);
  // the normal is the surface's own: against two points beside it
  w[1] = {0.3f, 0.9f, 0.3f, 1.0f, -1.0f, 2.0f, 0.5f};
  {
    const float x = 2.3f, z = -4.1f, e = 0.01f;
    float p0[3], px[3], pz[3], q[3];
    surface(w, 2, x, z, 5.0, p0, n);
    surface(w, 2, x + e, z, 5.0, px, q);
    surface(w, 2, x, z + e, 5.0, pz, q);
    const float tx[3] = {e + px[0] - p0[0], px[1] - p0[1], px[2] - p0[2]};
    const float tz[3] = {pz[0] - p0[0], pz[1] - p0[1], e + pz[2] - p0[2]};
    near("sea: the normal stands on the surface", (n[0] * tx[0] + n[1] * tx[1] + n[2] * tx[2]) / e, 0.0, 0.02);
    near("sea: both ways", (n[0] * tz[0] + n[1] * tz[1] + n[2] * tz[2]) / e, 0.0, 0.02);
  }
  // no two points pass each other, even as steep as asked
  {
    w[0].steep = w[1].steep = 1.0f;
    float was = -1e9f;
    bool order = true;
    for (int i = 0; i < 400; i++) {
      surface(w, 2, float(i) * 0.05f, 0.0f, 1.0, m, n);
      order = order && float(i) * 0.05f + m[0] > was;
      was = float(i) * 0.05f + m[0];
    }
    yes("sea: the surface never folds", order);
  }
  Wave none[1];
  surface(none, 1, 1.0f, 1.0f, 1.0, m, n);
  yes("sea: no wave, still", m[0] == 0.0f && m[1] == 0.0f && n[1] == 1.0f);
  // the haze
  near("sea: haze low", haze(10.0f, 20.0f, 40.0f, 2.0f, 0.5f), 0.5, 1e-6);
  near("sea: haze between", haze(30.0f, 20.0f, 40.0f, 2.0f, 0.5f), 0.125, 1e-6);
  near("sea: haze high", haze(50.0f, 20.0f, 40.0f, 2.0f, 0.5f), 0.0, 0.0);
  near("sea: strength as a percentage", hazeStrength(40.0f), 0.4, 1e-6);
  near("sea: strength as a share", hazeStrength(0.4f), 0.4, 1e-6);
  // the sway: only under the one and behind the other, growing to the far end
  Sway s;
  s.on = s.clip = true;
  s.amp = 0.01f, s.ampMax = 0.03f, s.clipY = 5.0f, s.clipZ = -10.0f, s.baseZ = -10.0f, s.maxZ = -30.0f;
  s.across = 2.0f, s.down = 1.0f, s.speed = 1.0f, s.angle = 90.0f;
  yes("sway: in front, none", strength(s, 0.0f, 0.0f) == 0.0f);
  yes("sway: above, none", strength(s, 6.0f, -20.0f) == 0.0f);
  near("sway: at the near end", strength(s, 0.0f, -10.0f), 0.01, 1e-7);
  near("sway: half way", strength(s, 0.0f, -20.0f), 0.02, 1e-7);
  near("sway: held past the end", strength(s, 0.0f, -99.0f), 0.03, 1e-7);
  s.maxZ = s.baseZ;
  near("sway: no span, its own", strength(s, 0.0f, -99.0f), 0.01, 1e-7);
  float r[2];
  read(s, 0.125f, 0.0f, 0.0, 0.02f, 2.0f, r);
  near("sway: straight up at 90 degrees", r[0], 0.125, 1e-6);
  near("sway: by its whole strength at the crest", r[1], -0.02, 1e-6);
  s.angle = 0.0f;
  read(s, 0.125f, 0.0f, 0.0, 0.02f, 2.0f, r);
  near("sway: across, a share of the height", r[0], 0.135, 1e-6);
  yes("sway: off or none", !draws(Sway{}) && draws(s));
}
