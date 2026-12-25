// The moving sea of the remake look, and the sway of what lies under it: our own arithmetic, tested on its own
// (tests/port/remake_sea_test.inc). The numbers are the player's own settings files'; none are kept here. The surface is
// the textbook sum of Gerstner waves, the sway a plain sine across the picture: how the remake draws either isn't known
// to us, so the looks are ours.
#pragma once

#include <algorithm>
#include <cmath>

namespace rsea {

constexpr float kTwoPi = 6.2831853f;

struct Wave {
  float amp = 0.0f, freq = 0.0f, steep = 0.0f, speed = 0.0f, dirX = 0.0f, dirZ = 0.0f, weight = 0.0f;
};

// how far the still point (x, z) has moved at `seconds`, and the surface's normal there. A crest leans by its steepness,
// shared out over the waves, so the surface never folds over itself while no wave asks for more than 1
inline void surface(const Wave* w, int n, float x, float z, double seconds, float move[3], float normal[3]) {
  move[0] = move[1] = move[2] = 0.0f;
  float nx = 0.0f, ny = 1.0f, nz = 0.0f;
  for (int i = 0; i < n; i++) {
    const float len = std::sqrt(w[i].dirX * w[i].dirX + w[i].dirZ * w[i].dirZ);
    const float a = w[i].amp * w[i].weight, k = w[i].freq;
    if (len < 1e-6f || a == 0.0f || k <= 0.0f) {
      continue;
    }
    const float dx = w[i].dirX / len, dz = w[i].dirZ / len;
    const float turn = float(std::fmod(double(w[i].speed) * seconds, 6.283185307179586));
    const float ph = k * (dx * x + dz * z) + turn;
    const float s = std::sin(ph), c = std::cos(ph);
    const float lean = std::clamp(w[i].steep, 0.0f, 1.0f) / (k * float(n)); // (the crest's reach along its way)
    move[0] += lean * dx * c;
    move[1] += a * s;
    move[2] += lean * dz * c;
    nx -= dx * k * a * c;
    ny -= lean * k * s;
    nz -= dz * k * a * c;
  }
  const float l = std::sqrt(nx * nx + ny * ny + nz * nz);
  normal[0] = nx / l, normal[1] = ny / l, normal[2] = nz / l;
}

// the share of the haze at a height: whole at `start` and under it, none at `end`
inline float haze(float height, float start, float end, float power, float strength) {
  const float span = std::fabs(end - start) < 1.0f ? 1.0f : end - start;
  return std::pow(std::clamp((end - height) / span, 0.0f, 1.0f), power) * strength;
}
// a strength past 1 is a percentage (ours: the files hold both kinds)
inline float hazeStrength(float v) { return std::clamp(v > 1.0f ? v / 100.0f : v, 0.0f, 1.0f); }

// ---- the sway ----
struct Sway {
  bool on = false;
  float amp = 0.0f, speed = 0.0f, angle = 0.0f; // (a share of the picture's height, radians a second, degrees)
  float across = 0.0f, down = 0.0f;             // waves over the picture's width and height
  bool clip = false;
  float clipY = 0.0f, clipZ = 0.0f;             // only what is under the one and behind the other
  float baseZ = 0.0f, maxZ = 0.0f, ampMax = 0.0f;
};
inline bool draws(const Sway& s) { return s.on && std::fabs(s.amp) >= 1e-6f; }
// how strongly a point of the room sways (0: not at all)
inline float strength(const Sway& s, float y, float z) {
  if (s.clip && (y > s.clipY || z > s.clipZ)) {
    return 0.0f;
  }
  if (s.baseZ == s.maxZ) {
    return s.amp;
  }
  return s.amp + (s.ampMax - s.amp) * std::clamp((z - s.baseZ) / (s.maxZ - s.baseZ), 0.0f, 1.0f);
}
// where the picture is read for (u, v), v down, by a point of strength k (aspect: width over height)
inline void read(const Sway& s, float u, float v, double seconds, float k, float aspect, float out[2]) {
  const float turn = float(std::fmod(double(s.speed) * seconds, 6.283185307179586));
  const float w = std::sin(kTwoPi * (u * s.across + v * s.down) + turn) * k;
  const float a = s.angle * kTwoPi / 360.0f;
  out[0] = u + w * std::cos(a) / aspect;
  out[1] = v - w * std::sin(a);
}

} // namespace rsea
