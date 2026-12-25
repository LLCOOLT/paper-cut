// The finale's hands of shadow, of our own (port/settings/features/room_hands.inc draws them with the same sums;
// tests/port/remake_hands_test.inc). Rows of raised hands creep over the view: how far they have come, how large they
// are and in how many rows is in the player's own settings files, the hands themselves in their picture file. How rows,
// pictures and distances are put together isn't known to us: that look is ours.
#pragma once

#include <algorithm>
#include <cmath>

namespace rhand {

constexpr int kFrames = 16;       // (ours) every second picture of each of the two moving hands
constexpr float kRowLag = 0.14f;  // (ours) how far a row trails the one before, in hands' lengths
constexpr float kCloseAt = 0.5f;  // (ours) from here on, the arms, the gaps between them close,
constexpr float kClose = 0.45f;   // over this much more of a length: no strip of light is left when the hands stop
constexpr float kFigure = 1.7f;   // (ours) a figure is all dark when they are this far past him

inline float smooth(float a, float b, float x) {
  const float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f);
  return t * t * (3.0f - 2.0f * t);
}
// a row's speed between the slowest and the fastest
inline float speed(float lo, float hi, int row) {
  const float h = float(row) * 0.618034f;
  return lo + (hi - lo) * (h - std::floor(h));
}
// how far (in hands' lengths) a point `along` the way is behind the tips: under 0 not reached, 0..1 on the hands,
// more: the arms have passed it
inline float behind(float progress, float along, float length, float rowSpeed, int row) {
  return (progress * rowSpeed - along) / std::max(length, 1e-3f) - float(row) * kRowLag;
}
// the shadow there (1 whole): picture is the hands' at that place (1 light, 0 hand)
inline float shade(float t, float picture) {
  if (t <= 0.0f) {
    return 0.0f;
  }
  return 1.0f - picture * (1.0f - smooth(kCloseAt, kCloseAt + kClose, t));
}
// on a figure: no hands across a face, all of him evenly as they come over the place he stands at
inline float figure(float t) { return smooth(0.0f, kFigure, t); }
// how long the far hands are, of the picture's height, by the set's size (ours)
inline float farLength(float size) { return std::clamp(size * 0.2f, 0.45f, 1.0f); }
// which of the moving picture's frames, by the counter: round once in `steps`
inline int frameAt(float counter, float steps, int row) {
  const float u = steps > 0.0f ? counter / steps : 0.0f;
  return (int((u - std::floor(u)) * float(kFrames)) + row * 5) % kFrames;
}

} // namespace rhand
