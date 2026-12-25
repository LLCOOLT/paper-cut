// (included by remake_deferred_test.cpp) the paper-shaped shadows' maths (port/include/port/remake_papercast_math.h).
// Every number here is made up for the test.
#include "port/remake_papercast_math.h"

void paperTurn() {
  using namespace rpcm;
  constexpr float kDeg = 3.14159265f / 180.0f;
  const auto at = [&](float deg) { return v3(std::sin(deg * kDeg), 0.8f, std::cos(deg * kDeg)); };
  const auto azOf = [&](V3 v) { return std::atan2(v.x, v.z) / kDeg; };
  const V3 view = v3(0, -0.3f, 1);
  near("turn: inside the limit kept", azOf(turnToView(at(33), view, 35)), 33, 1e-3);
  near("turn: past it, by the excess", azOf(turnToView(at(37), view, 35)), 35, 1e-3);
  near("turn: square to the view", std::fabs(azOf(turnToView(at(89), view, 35))), 35, 1e-3);
  near("turn: to the far end", azOf(turnToView(at(120), view, 35)), 145, 1e-3);
  near("turn: limit 0, on the line", azOf(turnToView(at(-50), view, 0)), 0, 1e-3);
  near("turn: height kept", turnToView(at(70), view, 10).y, 0.8, 1e-6);
  near("turn: length kept", std::hypot(turnToView(at(70), view, 10).x, turnToView(at(70), view, 10).z), 1, 1e-5);
  // the camera goes round: the shadow never jumps
  Swing s;
  turnToView(at(0), view, 20, &s, -1.0f);
  float last = s.az, worst = 0.0f;
  for (int i = 0; i < 1440; i++) {
    const float c = float(i) * 0.25f * kDeg;
    turnToView(at(0), v3(std::sin(c), 0, std::cos(c)), 20, &s, 1.0f / 60.0f);
    worst = std::max(worst, std::fabs(wrapPi(s.az - last)));
    last = s.az;
  }
  yes("turn: no jump while the camera goes round", worst <= kSwing / 60.0f + 1e-5f);
}

void paperBox() {
  using namespace rpcm;
  const Axes a = axesOf(v3(0.4f, 1.0f, -0.6f));
  near("axes: x level", a.x.y, 0, 1e-6);
  yes("axes: y upward", a.y.y > 0);
  near("axes: right-handed", rdm::dot(rdm::cross(a.x, a.y), a.z), 1, 1e-5);
  const V3 p = v3(3, -2, 7), q = fromLight(a, toLight(a, p));
  near("axes: there and back", rdm::len(p - q), 0, 1e-5);
  near("axes: light overhead", rdm::len(axesOf(v3(0, 1, 0)).x), 1, 1e-6);
  Held h;
  hold(h, 1.0f, 2.0f, true, 0.0f);
  near("hold: square", h.h[0], h.h[1], 0);
  yes("hold: covers", h.h[0] >= 2.0f && h.h[0] <= 2.0f * 1.2f);
  const float was = h.h[0];
  hold(h, 1.0f, 1.0f, true, 0.5f);
  near("hold: not smaller at once", h.h[0], was, 0);
  hold(h, 1.0f, 1.0f, true, 0.6f);
  yes("hold: smaller after a while", h.h[0] < was && h.h[0] >= 1.0f);
  hold(h, 3.0f, 1.0f, false, 0.0f);
  yes("hold: larger at once", h.h[0] >= 3.0f);
  hold(h, 0.0f, 0.0f, false, 2.0f);
  yes("hold: never nothing", h.h[0] > 0 && h.h[1] > 0);
  near("side: least", sideFor(0.1f, 40, 512), kSideMin, 0);
  near("side: exactly full", sideFor(3.2f, 40, 512), 256, 0);
  near("side: just over", sideFor(3.21f, 40, 512), 512, 0);
  near("side: cap", sideFor(100, 40, 256), 256, 0);
  // his grid goes with him: the middle's place on it is the same wherever he stands
  near("snap", snapTo(5.13f + 2.7f, 2.7f, 0.1f) - 2.7f, snapTo(5.13f, 0.0f, 0.1f), 1e-5);
}

void paperPack() {
  using namespace rpcm;
  const std::vector<int> sides{512, 256, 256, 256, 128, 128, 128, 128, 128};
  std::vector<Place> at;
  near("pack: cells", packCells(sides, 512, 2, at), 3, 0);
  bool ok = true;
  for (size_t i = 0; i < sides.size(); i++) {
    ok = ok && at[i].x >= 0 && at[i].x + sides[i] <= 1024 && at[i].x / 512 == (at[i].x + sides[i] - 1) / 512 &&
         at[i].y / 512 == (at[i].y + sides[i] - 1) / 512;
    for (size_t j = 0; j < i; j++) {
      ok = ok && (at[i].x + sides[i] <= at[j].x || at[j].x + sides[j] <= at[i].x || at[i].y + sides[i] <= at[j].y ||
                  at[j].y + sides[j] <= at[i].y);
    }
  }
  yes("pack: apart, each inside a cell", ok);
}

void paperShade() {
  using namespace rpcm;
  for (float n : {0.0f, 1.0f, 5.0f, 9.0f, 40.0f}) {
    for (bool half : {false, true}) {
      float w[kTapsMax], sum = 0.0f;
      const int k = blurWeights(n, 7.0f, half, w);
      for (int i = 0; i < kTapsMax; i++) {
        sum += i == 0 ? w[i] : 2.0f * w[i];
      }
      near("blur: weights add up", sum, 1, 1e-5);
      yes("blur: count", k >= 1 && k <= kTapsMax && (k == kTapsMax || w[k] == 0.0f));
    }
  }
  near("blur: no taps, no step", blurStep(5, 1), 0, 0);
  const Fade d{true, 2, 6}, off{false, 2, 6}, same{true, 0, 0}, turned{true, 3, 1};
  near("dark: before", darkAt(d, 1), 0, 0);
  near("dark: halfway", darkAt(d, 4), 0.5, 1e-6);
  near("dark: after", darkAt(d, 9), 1, 0);
  near("dark: off", darkAt(off, 9), 0, 0);
  yes("dark: equal ends", std::isfinite(darkAt(same, 0.0f)) && darkAt(same, 1) == 1.0f);
  near("blur: off, the soft one", blurAt(off, 0), 1, 0);
  near("blur: ends turned round, below", blurAt(turned, 2.9f), 0, 0);
  near("blur: ends turned round, above", blurAt(turned, 3.0f), 1, 0);
  near("shade: under the feet none yet", leftOf(1, 1, d, off, 1, 0), 1, 0);
  near("shade: full", leftOf(1, 1, d, off, 0.7f, 1), 0.3, 1e-6);
  near("shade: gone", leftOf(1, 1, d, off, 0.7f, 6), 1, 1e-6);
  near("shade: no cover", leftOf(0, 0, d, off, 1, 1), 1, 0);
  // two overlapping: the smaller is kept, so the overlap is no darker than the darker one
  const float a = leftOf(1, 1, d, off, 0.5f, 1), b = leftOf(1, 1, d, off, 0.4f, 1);
  near("shade: overlap", std::min(a, b), 0.5, 1e-6);
  near("contact: whole at the feet", contactAt(1, 0, 0), 1, 0);
  near("contact: gone at its rim", contactAt(1, 1, 0), 0, 0);
  yes("contact: softer outward", contactAt(1, 0.3f, 0) > contactAt(1, 0.6f, 0) && contactAt(1, 0.6f, 0) > 0);
  near("contact: gone high over the ground", contactAt(1, 0, -1.5f), 0, 0);
  yes("contact: fades as he goes up", contactAt(1, 0, -0.5f) < 1 && contactAt(1, 0, -0.5f) > contactAt(1, 0, -1.0f));
  near("contact: none up a wall", contactAt(1, 0, 0.5f), 0, 0);
  yes("contact: sizes", contactHalf(0) > 0 && contactHalf(2.5f) == 1.0f && contactHalf(99) == 3.0f);
  // a battle's stage: nothing under the level line casts. Checked against the line walked in small steps
  const auto walked = [](const Axes& a, const Box& b, float y) {
    float z = 3e38f;
    for (float x = -60.0f; x <= 60.0f; x += 0.002f) {
      const V3 q = toLight(a, v3(x, y, 0.0f));
      if (q.x >= b.lo.x && q.x <= b.hi.x && q.y >= b.lo.y && q.y <= b.hi.y && q.z >= b.lo.z && q.z <= b.hi.z) {
        z = std::min(z, q.z);
      }
    }
    return z > 1e38f ? b.hi.z : z;
  };
  for (const V3 toward : {v3(0.02f, 1.0f, 0.01f), v3(0.7f, 1.0f, 0.2f), v3(-1.5f, 0.6f, 0.9f)}) {
    const Axes ax = axesOf(rdm::norm(toward));
    Box b;
    for (int i = 0; i < 8; i++) { // (a fighter 3 wide and 5 tall whose feet hang 2 under the stage)
      b.add(toLight(ax, v3((i & 1) ? 2.5f : -0.5f, (i & 2) ? 3.0f : -2.0f, (i & 4) ? 0.4f : -0.4f)));
    }
    near("cut: at the stage", cutFar(ax, b, 0.0f), walked(ax, b, 0.0f), 0.01);
    yes("cut: pulled in", cutFar(ax, b, 0.0f) < b.hi.z);
    near("cut: a line that misses him", cutFar(ax, b, -80.0f), b.hi.z, 0);
  }
  std::vector<bool> out;
  choose({5, 1, 9, 3}, {false, false, false, false}, 2, out);
  yes("choose: the nearest", !out[0] && out[1] && !out[2] && out[3]);
  choose({5.0f, 4.8f}, {true, false}, 1, out);
  yes("choose: kept while about as near", out[0] && !out[1]);
  choose({5.0f, 4.0f}, {true, false}, 1, out);
  yes("choose: given up to one clearly nearer", !out[0] && out[1]);
}
