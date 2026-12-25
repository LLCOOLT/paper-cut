#ifndef PORT_REMAKE_SHAFT_MATH_H
#define PORT_REMAKE_SHAFT_MATH_H
// The remake look's light shafts (port/settings/hd/remake_fx.cpp): their textures slide as the camera travels. Six
// running offsets grow by the travel times the emitter's own rates, and six followers trail them by its follow factor;
// the followers are what is drawn. Rates and factor are read from the player's files. Header only, no other state.
#include <algorithm>
#include <cmath>

namespace rshaft {

constexpr int kSlots = 6; // u and v of three textures

struct Slide {
  float off[kSlots] = {}, fol[kSlots] = {}, eye[3] = {};
  bool seen = false;
};

// the follow factor of one remake frame over dt of them
inline float followOver(float perFrame, float dt) {
  return 1.0f - std::pow(1.0f - std::clamp(perFrame, 0.0f, 1.0f), std::max(dt, 0.0f));
}

// one frame: the eye now (remake units), dt remake frames. A jump past `jump` units (a warp, a cut) counts as none, as
// does the first look
inline void step(Slide& s, const float rate[kSlots], float follow, const float eye[3], float dt, float jump) {
  const float dx = eye[0] - s.eye[0], dy = eye[1] - s.eye[1], dz = eye[2] - s.eye[2];
  float d = s.seen ? std::sqrt(dx * dx + dy * dy + dz * dz) : 0.0f;
  if (!(d <= jump)) {
    d = 0.0f;
  }
  if (dx < 0.0f) {
    d = -d;
  }
  std::copy(eye, eye + 3, s.eye);
  s.seen = true;
  const float k = followOver(follow, dt);
  for (int i = 0; i < kSlots; i++) {
    s.off[i] += rate[i] * d;
    s.fol[i] += (s.off[i] - s.fol[i]) * k;
    // both back by the same whole number, so the gap between them stays (the textures repeat: no seam)
    const float whole = std::floor(s.fol[i]);
    s.off[i] -= whole;
    s.fol[i] -= whole;
  }
}

} // namespace rshaft
#endif
