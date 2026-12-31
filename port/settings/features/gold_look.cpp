// Gold, the Journal's reward look (port/include/port/gold_look.h): the recipe that repaints a character's own paper
// as metallic gold. cosmetics.cpp hands it each texture of the pick's model as the disc has it (decoded, RGBA8) and
// gives Aurora the result by the texels' address, as it does a Wardrobe colour; remake_tint.cpp hands it the remake's
// own textures when the remake look draws him. Nothing is kept on disk, and no picture is in the repository: every
// texel comes from the player's own textures.
//
// The look (ours, after the look of the remake's gold emblem: a gold statue of paper, still a drawing):
// - each texel's brightness goes through a ramp from deep bronze through gold to a pale glint, so the drawing's
//   shading, folds and paper grain stay, now as the shading of metal; that shading deepened round its local mean
//   (metal's contrast);
// - the ink lines stay the darkest, a deep bronze, so every part keeps its outline;
// - the cool parts (the overalls) a deeper, older gold than the warm ones (the cap), and the saturated parts a step
//   deeper than the pale ones (the face, the gloves), so they still read apart under one metal;
// - the paper's edges bevelled: a blur of the drawing's inside (not its ink) gives each part a rounded height, lit
//   from the top left (a thin bright rim there, a darker one opposite), as stamped foil is;
// - a gentle band in the ramp (a reflection's horizon), so flat areas don't read as a flat yellow tint.
#include "port/gold_look.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

namespace {

struct Stop {
  float at;
  float r, g, b;
};
// deep bronze .. gold .. a pale glint (sRGB, 0..255)
constexpr Stop kRamp[] = {
    {0.00f, 0x2A, 0x1A, 0x06}, {0.13f, 0x5C, 0x3B, 0x0C}, {0.36f, 0xAE, 0x78, 0x18}, {0.55f, 0xDF, 0xA6, 0x2A},
    {0.70f, 0xF3, 0xC9, 0x48}, {0.82f, 0xFC, 0xDF, 0x7A}, {0.93f, 0xFF, 0xF0, 0xB4}, {1.00f, 0xFF, 0xFA, 0xE6},
};
// a texel's brightness (half its lightness, half its brightest channel: the ink's dark brown stays apart from the
// cap's red and the hair's brown) to its place on the ramp: the ink the darkest bronze, the cap and overalls gold, the
// face and gloves pale gold
constexpr float kPlace[][2] = {{0.00f, 0.00f}, {0.20f, 0.04f}, {0.36f, 0.14f}, {0.46f, 0.33f},
                               {0.60f, 0.56f}, {0.75f, 0.68f}, {0.88f, 0.78f}, {1.00f, 0.90f}};

float place(float b) {
  const int n = int(sizeof(kPlace) / sizeof(kPlace[0]));
  if (b <= kPlace[0][0]) {
    return kPlace[0][1];
  }
  for (int i = 1; i < n; i++) {
    if (b <= kPlace[i][0]) {
      const float f = (b - kPlace[i - 1][0]) / (kPlace[i][0] - kPlace[i - 1][0]);
      return kPlace[i - 1][1] + (kPlace[i][1] - kPlace[i - 1][1]) * f;
    }
  }
  return kPlace[n - 1][1];
}

void ramp(float t, float* out) {
  t = std::clamp(t, 0.f, 1.f);
  const int n = int(sizeof(kRamp) / sizeof(kRamp[0]));
  for (int i = 1; i < n; i++) {
    if (t <= kRamp[i].at || i == n - 1) {
      const Stop& a = kRamp[i - 1];
      const Stop& b = kRamp[i];
      const float f = std::clamp((t - a.at) / (b.at - a.at), 0.f, 1.f);
      out[0] = a.r + (b.r - a.r) * f;
      out[1] = a.g + (b.g - a.g) * f;
      out[2] = a.b + (b.b - a.b) * f;
      return;
    }
  }
}

float smooth(float e0, float e1, float x) {
  const float t = std::clamp((x - e0) / (e1 - e0), 0.f, 1.f);
  return t * t * (3.f - 2.f * t);
}

// a box blur of radius r, rows then columns (twice over: near a Gaussian), by running sums (as fast at any radius: the
// remake's textures are large); outside the texture counts as empty, so its edge is an edge
void blurLine(const float* in, float* out, int len, int stride, int r) {
  const float inv = 1.f / float(2 * r + 1);
  float sum = 0.f;
  for (int k = 0; k <= r && k < len; k++) {
    sum += in[size_t(k) * size_t(stride)];
  }
  for (int i = 0; i < len; i++) {
    out[size_t(i) * size_t(stride)] = sum * inv;
    const int add = i + r + 1, drop = i - r;
    if (add < len) {
      sum += in[size_t(add) * size_t(stride)];
    }
    if (drop >= 0) {
      sum -= in[size_t(drop) * size_t(stride)];
    }
  }
}

void blur(std::vector<float>& v, int w, int h, int r) {
  std::vector<float> tmp(v.size());
  for (int pass = 0; pass < 2; pass++) {
    for (int y = 0; y < h; y++) {
      blurLine(&v[size_t(y) * size_t(w)], &tmp[size_t(y) * size_t(w)], w, 1, r);
    }
    for (int x = 0; x < w; x++) {
      blurLine(&tmp[size_t(x)], &v[size_t(x)], h, w, r);
    }
  }
}

} // namespace

extern "C" void portGoldPaintRows(unsigned char* rgba, int w, int h) {
  if (rgba == nullptr || w <= 0 || h <= 0) {
    return;
  }
  const size_t n = size_t(w) * size_t(h) * 4;
  std::vector<uint8_t> px(rgba, rgba + n);
  portGoldPaint(px, w, h);
  std::copy(px.begin(), px.end(), rgba);
}

extern "C" void portShadowPaintRows(unsigned char* rgba, int w, int h) {
  for (int i = 0; rgba != nullptr && i < w * h; i++) { // (evt_kagemario.c's colour, the paper's own shape kept)
    rgba[i * 4] = 77;
    rgba[i * 4 + 1] = 9;
    rgba[i * 4 + 2] = 82;
  }
}

void portShadowPaint(std::vector<uint8_t>& px, int w, int h) {
  if (w > 0 && h > 0 && px.size() >= size_t(w) * size_t(h) * 4) {
    portShadowPaintRows(px.data(), w, h);
  }
}

void portGoldPaint(std::vector<uint8_t>& px, int w, int h) {
  if (w <= 0 || h <= 0 || px.size() < size_t(w) * size_t(h) * 4) {
    return;
  }
  const size_t n = size_t(w) * size_t(h);
  std::vector<float> t(n, 0.f), alpha(n, 0.f), body(n, 0.f);
  for (size_t i = 0; i < n; i++) {
    const uint8_t* p = &px[i * 4];
    const float r = p[0] / 255.f, g = p[1] / 255.f, b = p[2] / 255.f;
    const float mx = std::max(r, std::max(g, b)), mn = std::min(r, std::min(g, b));
    const float lum = 0.299f * r + 0.587f * g + 0.114f * b;
    const float bright = 0.5f * lum + 0.5f * mx;
    const float sat = mx > 1e-4f ? (mx - mn) / mx : 0.f;
    alpha[i] = p[3] / 255.f;
    float v = place(bright);
    // the cool parts (the overalls' blue) a deeper, older gold than the warm ones (the cap's red): one metal, two tones
    const float d = std::max(mx - mn, 1e-5f);
    float hue = mx == r ? std::fmod((g - b) / d + 6.f, 6.f) : mx == g ? (b - r) / d + 2.f : (r - g) / d + 4.f;
    hue *= 60.f;
    const float cool = std::max(std::cos((hue - 225.f) * 0.0174533f), 0.f) * sat * smooth(0.1f, 0.3f, mx - mn);
    v -= 0.08f * cool;
    // the saturated parts a step deeper than the pale ones (the face, the gloves)
    v -= 0.05f * sat * smooth(0.3f, 0.6f, v);
    // a reflection's band
    v += 0.035f * std::sin(v * 6.2831853f * 1.15f);
    t[i] = v;
    // (the inside of the drawing: opaque and lighter than its ink)
    body[i] = alpha[i] * smooth(0.36f, 0.5f, bright);
  }
  const int radius = std::clamp(std::min(w, h) / 28, 1, 4);
  // the drawing's own shading deepened round its mean (metal's contrast), on the paper only
  std::vector<float> mean(n), cover = alpha;
  for (size_t i = 0; i < n; i++) {
    mean[i] = t[i] * alpha[i];
  }
  blur(mean, w, h, 2 * radius);
  blur(cover, w, h, 2 * radius);
  // the bevel: the drawing's inside blurred is its height; lit from the top left
  std::vector<float> height = body;
  blur(height, w, h, radius);
  const float gain = float(2 * radius + 1) * 0.5f; // (a full edge's slope to about 1)
  for (size_t i = 0; i < n; i++) {
    uint8_t* p = &px[i * 4];
    if (p[3] == 0) {
      continue;
    }
    const int x = int(i % size_t(w)), y = int(i / size_t(w));
    float v = t[i];
    v += 0.7f * (v - mean[i] / std::max(cover[i], 1e-3f)) * body[i];
    const float hl = height[size_t(y) * size_t(w) + size_t(std::max(x - 1, 0))];
    const float hr = height[size_t(y) * size_t(w) + size_t(std::min(x + 1, w - 1))];
    const float hu = height[size_t(std::max(y - 1, 0)) * size_t(w) + size_t(x)];
    const float hd = height[size_t(std::min(y + 1, h - 1)) * size_t(w) + size_t(x)];
    const float gx = (hr - hl) * 0.5f * gain, gy = (hd - hu) * 0.5f * gain;
    // (the surface faces away from where its height falls: at the top edge, up, toward the light)
    const float lit = std::clamp((gx + gy) * 0.7071f, -1.f, 1.f);
    v += (lit > 0.f ? 0.2f : 0.13f) * lit * body[i];
    float out[3];
    ramp(v, out);
    // a glint where the metal is brightest
    const float glint = smooth(0.88f, 1.0f, v) * 0.25f;
    for (int k = 0; k < 3; k++) {
      const float c = out[k] + (255.f - out[k]) * glint;
      p[k] = uint8_t(std::clamp(int(c + 0.5f), 0, 255));
    }
  }
}
