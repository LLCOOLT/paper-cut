// The Palace of Shadow's star tiles, our own arithmetic (tests/port/remake_star_test.inc): the tiles' loop glow as
// sixteen points of a circle, two to a number, and each star's own place in it. The loop, the picture that tells the
// stars apart and the tiles are the player's own files'; how far one star runs before another isn't known to us, so
// that is ours. room_deferred.cpp's G-buffer shader does the same sums.
#pragma once

#include <algorithm>
#include <cmath>
#include <vector>

namespace rstar {

constexpr int kPoints = 16;
// (ours) how strongly a star at its brightest shines, in its tile's own colour: chosen so a floor's mean stays as it was
constexpr float kStrength = 0.7f;

// a loop's values, one a frame, as sixteen points of 0..1 between the least and the most, eased
inline void points(const std::vector<float>& e, float lo, float hi, float out[kPoints]) {
  for (int i = 0; i < kPoints; i++) {
    if (e.empty() || hi - lo <= 1e-6f) {
      out[i] = 0.0f;
      continue;
    }
    const float at = float(i) * float(e.size()) / float(kPoints);
    const size_t a = size_t(at) % e.size(), b = (a + 1) % e.size();
    const float v = e[a] + (e[b] - e[a]) * (at - std::floor(at));
    const float u = std::clamp((v - lo) / (hi - lo), 0.0f, 1.0f);
    out[i] = u * u * (3.0f - 2.0f * u);
  }
}
// two of them in one number (twelve bits each: whole in a float)
inline float pack(float a, float b) {
  const float x = std::floor(std::clamp(a, 0.0f, 1.0f) * 4095.0f + 0.5f);
  const float y = std::floor(std::clamp(b, 0.0f, 1.0f) * 4095.0f + 0.5f);
  return x * 4096.0f + y;
}
inline float point(const float packed[kPoints / 2], int i) {
  const float v = packed[(i & (kPoints - 1)) >> 1], x = std::floor(v / 4096.0f);
  return ((i & 1) == 0 ? x : v - x * 4096.0f) / 4095.0f;
}
// a star's own place in the loop (0..1): by its value in the star picture and by which repeat of the picture it is in
inline float shift(float value, float u, float v) {
  const float s = value * 9.0f + std::floor(u) * 0.371f + std::floor(v) * 0.613f;
  return s - std::floor(s);
}
// the glow that far (0..1) into the loop
inline float glow(const float packed[kPoints / 2], float phase) {
  const float at = (phase - std::floor(phase)) * float(kPoints);
  const int i = int(at);
  return point(packed, i) + (point(packed, i + 1) - point(packed, i)) * (at - std::floor(at));
}
// a star's brightness by its value
inline float bright(float value) { return 0.55f + 0.45f * std::clamp(value * 2.2f, 0.0f, 1.0f); }

} // namespace rstar
