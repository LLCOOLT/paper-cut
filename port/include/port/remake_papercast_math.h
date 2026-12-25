#pragma once
// The paper-shaped shadows of the characters in a remake room (port/settings/features/room_papercast.inc): the pure
// maths, tested by tests/port/remake_papercast_test.inc. The room's own numbers (directions, darkness, fades, blur)
// come from the player's linked copy at run time; every constant in here is ours.
#include "port/remake_deferred_math.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace rpcm {
using rdm::V3;
using rdm::v3;

constexpr float kLeastUp = 0.05f;       // a light lower than this throws no paper shadow (its upward share)
constexpr float kLeastHalf = 0.05f;     // the least half side of a map, for a sheet seen edge-on
constexpr float kNearPad = 0.25f;       // room units between the light's side of the box and the near plane
constexpr float kReach = 60.0f;         // how far a shadow falls where the room gives no fade that ends it
constexpr float kContact[2] = {0.02f, 0.08f}; // behind the sheet by this much: no shadow yet, all of it
constexpr float kContactDark = 0.55f;   // the contact shadow about the feet: what it takes of the light
constexpr float kWideFollow = 0.15f;    // seconds its size takes to follow his width
constexpr float kSwing = 6.0f;          // the light's quickest turn after the camera (radians a second)
constexpr float kEndHold = 0.12f;       // how far past the middle (radians) before the other end of the view line is taken
constexpr float kShrinkAfter = 1.0f;    // seconds a smaller box must last before its map is fitted closer
constexpr float kKindFade = 0.25f;      // seconds from the round shadow to the paper one and back
constexpr int kTapsMax = 16;            // the blur's taps on one side, the middle one too
constexpr int kSideMin = 128;           // the smallest map's side
constexpr int kCastersMax = 48;         // the most paper shadows at once
constexpr int kCastersLight = 16;       // the same with Lighting on Lighter
constexpr float kNearer = 0.9f;         // a caster without a map takes a chosen one's place when this much nearer

// ---- the light ----
struct Swing {
  bool on = false;
  float az = 0.0f;  // radians, as last used
  int end = 0;      // the end of the view line it was last turned to: 0 ahead, 1 behind
};
inline float wrapPi(float a) { return std::remainder(a, 6.2831853f); }
// the way toward the light turned about the vertical until it is within `limit` degrees of the view's line (either
// end counts), its height kept; view: the way the camera looks. s, dt: the shadow follows a sudden change of the end
// it turns to over a moment; dt < 0: at once (the first picture, a camera cut)
inline V3 turnToView(V3 toward, V3 view, float limitDeg, Swing* s = nullptr, float dt = -1.0f) {
  const float hl = std::sqrt(toward.x * toward.x + toward.z * toward.z);
  const float hv = std::sqrt(view.x * view.x + view.z * view.z);
  if (hl < 1e-4f || hv < 1e-4f) {
    return toward;
  }
  constexpr float kPi = 3.14159265f;
  const float az = std::atan2(toward.x, toward.z), cam = std::atan2(view.x, view.z);
  const float lim = std::clamp(limitDeg, 0.0f, 90.0f) * kPi / 180.0f;
  const float d0 = wrapPi(az - cam);
  int end = std::fabs(d0) > 0.5f * kPi ? 1 : 0;
  const bool cont = s != nullptr && s->on && dt >= 0.0f;
  if (cont && end != s->end && std::fabs(std::fabs(d0) - 0.5f * kPi) < kEndHold) {
    end = s->end;
  }
  const float base = end ? cam + kPi : cam;
  float want = base + std::clamp(wrapPi(az - base), -lim, lim);
  if (cont) {
    want = s->az + std::clamp(wrapPi(want - s->az), -kSwing * dt, kSwing * dt);
  }
  if (s != nullptr) {
    s->on = true, s->az = want, s->end = end;
  }
  return v3(hl * std::sin(want), toward.y, hl * std::cos(want));
}

// the light's axes, right-handed: z along its travel, x level, y square to both and upward
struct Axes {
  V3 x, y, z;
};
inline Axes axesOf(V3 toward) {
  Axes a;
  a.z = rdm::norm(toward * -1.0f);
  V3 up = v3(0, 1, 0);
  if (std::fabs(a.z.y) > 0.9995f) {
    up = v3(0, 0, -1); // (straight down: any level way will do, always the same one)
  }
  a.y = rdm::norm(up - a.z * rdm::dot(up, a.z));
  a.x = rdm::cross(a.y, a.z);
  return a;
}
inline V3 toLight(const Axes& a, V3 p) { return v3(rdm::dot(a.x, p), rdm::dot(a.y, p), rdm::dot(a.z, p)); }
inline V3 fromLight(const Axes& a, V3 q) { return a.x * q.x + a.y * q.y + a.z * q.z; }

// ---- a caster's box, in the light's axes ----
struct Box {
  V3 lo = v3(3e38f), hi = v3(-3e38f);
  bool any() const { return hi.x >= lo.x; }
  void add(V3 q) {
    lo = v3(std::min(lo.x, q.x), std::min(lo.y, q.y), std::min(lo.z, q.z));
    hi = v3(std::max(hi.x, q.x), std::max(hi.y, q.y), std::max(hi.z, q.z));
  }
};
// what is kept of a caster from picture to picture so that its map's grid stands still
// a battle's stage: the far end of a caster's box pulled in, so that what hangs below the stage casts nothing. The
// level line through the stage's middle along the room's x axis, at height `y`, where it enters and leaves the box as
// the light sees it: the end nearer the light. It misses the box: the box as it is
inline float cutFar(const Axes& a, const Box& b, float y) {
  const V3 at = toLight(a, v3(0.0f, y, 0.0f)), way = toLight(a, v3(1.0f, 0.0f, 0.0f));
  const float p[3] = {at.x, at.y, at.z}, d[3] = {way.x, way.y, way.z};
  const float lo[3] = {b.lo.x, b.lo.y, b.lo.z}, hi[3] = {b.hi.x, b.hi.y, b.hi.z};
  float in = -3e38f, out = 3e38f;
  for (int k = 0; k < 3; k++) {
    if (std::fabs(d[k]) < 1e-6f) {
      if (p[k] < lo[k] || p[k] > hi[k]) {
        return b.hi.z;
      }
      continue;
    }
    const float s = (lo[k] - p[k]) / d[k], t = (hi[k] - p[k]) / d[k];
    in = std::max(in, std::min(s, t));
    out = std::min(out, std::max(s, t));
  }
  return in > out ? b.hi.z : std::min(p[2] + d[2] * in, p[2] + d[2] * out);
}

struct Held {
  float h[2] = {0, 0}; // the half sides in use
  float small = 0.0f;  // seconds a smaller one would have done
};
inline float stepUp(float h) { return std::exp2(std::ceil(std::log2(std::max(h, kLeastHalf)) * 4.0f - 1e-4f) * 0.25f); }
// the half sides for a box that needs (hx, hy): one of a few fixed sizes, larger at once, smaller after a while
inline void hold(Held& s, float hx, float hy, bool square, float dt) {
  if (square) {
    hx = hy = std::max(hx, hy);
  }
  const float want[2] = {stepUp(hx), stepUp(hy)};
  if (want[0] > s.h[0] || want[1] > s.h[1]) {
    s.h[0] = std::max(s.h[0], want[0]);
    s.h[1] = std::max(s.h[1], want[1]);
    s.small = 0.0f;
  } else if (want[0] < s.h[0] * 0.8f || want[1] < s.h[1] * 0.8f) {
    s.small += std::max(dt, 0.0f);
    if (s.small >= kShrinkAfter) {
      s.h[0] = want[0], s.h[1] = want[1];
      s.small = 0.0f;
    }
  } else {
    s.small = 0.0f;
  }
}
// a middle on whole texels counted from the caster's own origin: the grid goes with him
inline float snapTo(float c, float origin, float texel) {
  return origin + std::round((c - origin) / texel) * texel;
}
// a map's side for a half side h: texels a room unit as asked, a power of two
inline int sideFor(float h, float perUnit, int cap) {
  int s = kSideMin;
  while (s < cap && float(s) < 2.0f * h * perUnit) {
    s *= 2;
  }
  return s;
}

// ---- the maps' places in the shared picture: cells of `cell` texels in rows of `cols`; sides powers of two, given
// largest first, each at most a cell ----
struct Place {
  int x = 0, y = 0;
};
inline int packCells(const std::vector<int>& sides, int cell, int cols, std::vector<Place>& out) {
  out.clear();
  const long long whole = (long long)(cell) * cell;
  long long at = 0;
  for (int s : sides) {
    const long long rest = at % whole / ((long long)(kSideMin) * kSideMin);
    Place p;
    for (int b = 0; b < 8; b++) {
      p.x |= int(rest >> (2 * b) & 1) << b;
      p.y |= int(rest >> (2 * b + 1) & 1) << b;
    }
    const int c = int(at / whole);
    p.x = p.x * kSideMin + c % cols * cell;
    p.y = p.y * kSideMin + c / cols * cell;
    out.push_back(p);
    at += (long long)(s) * s;
  }
  return int((at + whole - 1) / whole);
}

// ---- the blur: a bell's weights for the middle tap and those beside it (one side), all together 1; the count ----
inline int blurWeights(float taps, float spread, bool half, float w[kTapsMax]) {
  std::fill(w, w + kTapsMax, 0.0f);
  const int n = std::clamp(int(taps), 1, kTapsMax), step = half && n > 3 ? 2 : 1;
  float sum = 0.0f;
  int k = 0;
  for (int i = 0; i < n; i += step, k++) {
    w[k] = spread > 1e-4f ? std::exp(-float(i * i) / (2.0f * spread)) : i == 0 ? 1.0f : 0.0f;
    sum += i == 0 ? w[k] : 2.0f * w[k];
  }
  for (int i = 0; i < k; i++) {
    w[i] /= sum;
  }
  return k;
}
// room units between two of the room's taps (as the older pass has it since 0.7.0)
inline float blurStep(float intensity, float taps) {
  return taps < 2.0f ? 0.0f : std::max(intensity, 0.0f) / (std::floor(taps) - 1.0f) * std::sqrt(12.0f) / 128.0f;
}

// ---- the fades with the distance d from the sheet that blocks to what is shaded ----
struct Fade {
  bool on = false;
  float from = 0.0f, to = 0.0f;
};
inline float darkAt(const Fade& f, float d) { // how much of the darkness is gone
  if (!f.on) {
    return 0.0f;
  }
  const float a = rdm::ddClampT0(f.from, f.to), b = std::max(f.to, a + 0.001f);
  return rdm::sat((d - a) / (b - a));
}
inline float blurAt(const Fade& f, float d) { // 0 the sharp map, 1 the blurred one
  if (!f.on) {
    return 1.0f;
  }
  return f.to > f.from ? rdm::sat((d - f.from) / (f.to - f.from)) : d >= f.from ? 1.0f : 0.0f;
}
inline float reachOf(const Fade& dark) { return dark.on ? std::clamp(dark.to, 0.1f, kReach) : kReach; }
// the contact shadow: its half width for a character so wide, and how much of it at (across, up) from his feet
inline float contactHalf(float wide) { return std::clamp(wide * 0.4f, 0.35f, 3.0f); }
inline float contactAt(float half, float across, float up) {
  const float h = across * across / (half * half);
  const auto step = [](float a, float b, float x) {
    const float t = rdm::sat((x - a) / (b - a));
    return t * t * (3.0f - 2.0f * t);
  };
  return h >= 1.0f ? 0.0f : (1.0f - h) * (1.0f - h) * (1.0f - step(0.1f, 1.5f, -up)) * (1.0f - step(0.1f, 0.5f, up));
}
// one caster's light left at a point: c its cover there, strength its darkness (0 to 1)
inline float leftOf(float sharp, float blurred, const Fade& dark, const Fade& blur, float strength, float d) {
  const float c = rdm::mix(sharp, blurred, blurAt(blur, d));
  const float near = rdm::sat((d - kContact[0]) / (kContact[1] - kContact[0]));
  return 1.0f - c * strength * near * (1.0f - darkAt(dark, d));
}

// ---- who has a map: the nearest `cap`, one already chosen kept until another is clearly nearer. dist and had in the
// scene's order; the result by index ----
inline void choose(const std::vector<float>& dist, const std::vector<bool>& had, size_t cap, std::vector<bool>& out) {
  std::vector<size_t> by(dist.size());
  for (size_t i = 0; i < by.size(); i++) {
    by[i] = i;
  }
  const auto key = [&](size_t i) { return dist[i] * (had[i] ? kNearer : 1.0f); };
  std::stable_sort(by.begin(), by.end(), [&](size_t a, size_t b) { return key(a) < key(b); });
  out.assign(dist.size(), false);
  for (size_t k = 0; k < by.size() && k < cap; k++) {
    out[by[k]] = true;
  }
}
} // namespace rpcm
