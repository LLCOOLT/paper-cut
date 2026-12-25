#ifndef PORT_REMAKE_NEARFADE_MATH_H
#define PORT_REMAKE_NEARFADE_MATH_H
// A remake room's object that fades while the camera is near it (port/settings/hd/remake_nearfade.inc), as plain C++
// (header only; tests/port/remake_nearfade_test.inc): one object's fade from game frame to game frame, and the
// guards of our own that keep what the player has to see. The fade itself is the characters' (rchm::Fade). Which
// objects fade, and how near, is read from the player's copy.
#include "port/remake_chars_math.h"

#include <algorithm>
#include <cmath>

namespace rnear {

struct State {
  rchm::Fade s;
  bool out = false;  // going, or gone
  bool seen = false; // (its first frame has been)
};

// `frames` game frames on, the camera near it or not. cut: at once at the end (a room just come in, behind its cover)
inline void step(State& st, bool isNear, int frames, bool cut) {
  if (!st.seen || cut) {
    st = State{};
    st.seen = true;
    st.out = isNear;
    st.s.nearHide = isNear;
    st.s.f = isNear ? 0.0f : 1.0f;
    return;
  }
  if (frames <= 0) {
    return; // (another picture of the same game frame)
  }
  if (isNear != st.out) {
    st.out = isNear;
    rchm::fadeStart(st.s, isNear ? 2 : 1);
  }
  for (int i = 0; i < std::min(frames, 30); i++) {
    rchm::fadeCalc(st.s, 1.0f);
  }
}
// how much of it is seen: 1 all, 0 not drawn at all
inline float visible(const State& st) { return st.seen ? st.s.f : 1.0f; }

// flat distance (x and z alone) from the eye under `d`
inline bool within(const float eye[3], const float at[3], float d) {
  const float dx = eye[0] - at[0], dz = eye[2] - at[2];
  return d > 0.0f && dx * dx + dz * dz < d * d;
}

// ---- the guards (ours; boxes and points in the GameCube's world units)
// he stands on it, or just jumped off it: over its floor plan, and his feet above its foot. A flat piece (a bridge's
// boards) counts from its underside; a tall one (a ship) from a quarter of its height, so that someone at a lamp
// post's foot or in front of a house isn't on it
inline bool standsOn(const float lo[3], const float hi[3], const float feet[3]) {
  if (feet[0] < lo[0] || feet[0] > hi[0] || feet[2] < lo[2] || feet[2] > hi[2]) {
    return false;
  }
  const float h = hi[1] - lo[1], wide = std::max(hi[0] - lo[0], hi[2] - lo[2]);
  const float from = h < 0.3f * wide ? lo[1] - 5.0f : lo[1] + 0.25f * h;
  return feet[1] >= from && feet[1] <= hi[1] + 100.0f;
}
// some of it is nearer the camera than he is (what lies wholly beyond him is what the player looks at)
inline bool before(const float lo[3], const float hi[3], const float eye[3], const float him[3]) {
  float d2 = 0.0f, m2 = 0.0f;
  for (int k = 0; k < 3; k += 2) {
    const float p = std::clamp(eye[k], lo[k], hi[k]) - eye[k], q = him[k] - eye[k];
    d2 += p * p;
    m2 += q * q;
  }
  return d2 < m2;
}
// it stands in the way from the eye to him
inline bool between(const float lo[3], const float hi[3], const float eye[3], const float him[3]) {
  float t0 = 0.0f, t1 = 1.0f;
  for (int k = 0; k < 3; k++) {
    const float d = him[k] - eye[k];
    if (std::fabs(d) < 1e-6f) {
      if (eye[k] < lo[k] || eye[k] > hi[k]) {
        return false;
      }
      continue;
    }
    const float a = (lo[k] - eye[k]) / d, b = (hi[k] - eye[k]) / d;
    t0 = std::max(t0, std::min(a, b));
    t1 = std::min(t1, std::max(a, b));
  }
  return t0 <= t1;
}

} // namespace rnear

#endif
