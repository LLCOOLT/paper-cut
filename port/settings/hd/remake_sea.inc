// The moving sea of the remake look (Bowser's underwater level, the one room whose set has waves): the model's own "wave"
// materials are posed as the textbook sum of Gerstner waves with the linked copy's numbers (port/remake_sea_math.h), and
// where a mesh's bone has a haze by height, that colour is laid into it. The surface moves whole; a standing sheet
// (its side) moves at its top edge and rests at its foot, so the two stay joined. The sea still follows the GameCube's
// own part: only its shape moves, inside its place. The looks are ours.
// REMAKE_GAP: the haze by the water's own thickness isn't drawn (what it measures isn't known).
// What it costs a frame, on a phone too: about 3,600 vertices posed and sent again (some 260 KB), no pass, no texture;
// nothing in any other room. No waves in the copy, no copy, or $TTYD_REMAKE_SEAWAVES=0: the still sea as before.
// Included by remake_3d.cpp in its anonymous namespace, before the model drawer.
#include "port/remake_sea_math.h"

// the four waves' numbers in the settings file, by its own keys: height, length, steepness, speed, its way, its weight
constexpr uint32_t kSeaKeys[4][7] = {
    {0x92ed87c5u, 0xa3844f7fu, 0xe1dbe628u, 0x7463a502u, 0xa373c146u, 0xd474f1d0u, 0x86eccdddu},
    {0xaf8dae75u, 0x68d89cdau, 0x47aced9cu, 0xd214aeb6u, 0x0504caf2u, 0x7203fa64u, 0x209bc669u},
    {0xe82dd4a5u, 0xee4cee74u, 0x7644f701u, 0xe3fcb42bu, 0x34ecd06fu, 0x43ebe0f9u, 0x1173dcf4u},
    {0xd54dfd15u, 0x25103dd1u, 0xd033fcb5u, 0x458bbf9fu, 0x929bdbdbu, 0xe59ceb4du, 0xb704d740u},
};

float sSeaFrames = 0.0f;   // the sea's clock in game frames (it stands while the game is paused)
bool sSeaStepped = false;  // (it moved with this game frame)
void seaTick(bool paused) {
  sSeaStepped = !paused;
  sSeaFrames = paused ? sSeaFrames : sSeaFrames + 1.0f;
  if (sSeaFrames > 8640000.0f) {
    sSeaFrames = 0.0f; // (40 hours)
  }
}
double seaSeconds() {
  const float back = sSeaStepped ? float(sStatFrame) - statFrameF() : 0.0f; // (an in-between frame)
  return double(sSeaFrames - back) / 60.0;
}

// the room's waves (none: 0), read once a room
int seaWaves(const rsea::Wave*& out) {
  static std::string of;
  static rsea::Wave w[4];
  static int n = 0;
  out = w;
  const std::string now = sRoomName + "|" + root(); // (a copy linked or left while the room is up)
  if (of == now) {
    return n;
  }
  of = now;
  n = 0;
  std::fill(w, w + 4, rsea::Wave{});
  static const bool off = envOff("TTYD_REMAKE_SEAWAVES");
  const rset::Entries* e = off || sRoomName.empty() ? nullptr : rset::raw(root(), rset::Src::Wave, rset::crc(sRoomName.c_str()));
  if (e == nullptr) {
    return 0;
  }
  for (const auto& [k, v] : *e) {
    for (int i = 0; i < 4; i++) {
      float* const f[7] = {&w[i].amp, &w[i].freq, &w[i].steep, &w[i].speed, &w[i].dirX, &w[i].dirZ, &w[i].weight};
      for (int q = 0; q < 7; q++) {
        if (k == kSeaKeys[i][q]) {
          *f[q] = rset::value(v);
        }
      }
    }
  }
  for (const rsea::Wave& x : w) {
    n = x.amp != 0.0f && x.weight != 0.0f ? 4 : n;
  }
  RLOG("sea %s: %s", sRoomName.c_str(), n > 0 ? "its waves read" : "no waves");
  return n;
}

const float* sSeaHeight = nullptr; // the last posed shape's heights (seaPose), for the draw that follows
const float* sSeaUv = nullptr;     // ...and its picture's coordinates
// (ours) the sheets made wider about their middle, the picture on them running on: as they are they end inside the
// view, more so on a wide screen
// (3.3 times as far each way: past a 32:9 screen; mostly by its outer columns, so the waves in the middle stay fine)
constexpr float kSeaWide = 3.3f;

// a shape of the sea in a room with waves: 0 none, 1 the surface, 2 a standing sheet
int seaShape(const Model& m, const Shape& s) {
  const Material& mt = m.mats[size_t(s.mat)];
  if (mt.sea == 0) {
    return 0;
  }
  const rsea::Wave* w;
  return seaWaves(w) > 0 ? mt.sea : 0;
}

// REMAKE_GAP: a bone without the haze's seven numbers has none (the remake has numbers of its own for it)
// the shape's vertices this moment, in model space (as a skinned one's), its normals, and a height for each (the haze's,
// in the second of the two spare UV sets the drawer has)
void seaPose(const Shape& s, const std::array<float, 12>& bone, int kind, std::vector<float>& pos, std::vector<float>& nrm,
             std::vector<float>& height, std::vector<float>& uv) {
  const rsea::Wave* w;
  const int n = seaWaves(w);
  const double t = seaSeconds();
  const size_t nv = s.pos.size() / 3;
  pos.resize(nv * 3);
  nrm.resize(s.nrm.size());
  height.resize(nv * 2);
  float lo = 1e30f, hi = -1e30f;
  size_t left = 0, right = 0;
  for (size_t v = 0; v < nv; v++) {
    lo = std::min(lo, s.pos[v * 3 + 1]);
    hi = std::max(hi, s.pos[v * 3 + 1]);
    left = s.pos[v * 3] < s.pos[left * 3] ? v : left;
    right = s.pos[v * 3] > s.pos[right * 3] ? v : right;
  }
  // (the picture runs evenly along the sheet)
  uv = s.uv;
  const float x0 = nv > 0 ? s.pos[left * 3] : 0.0f, wide = nv > 0 ? s.pos[right * 3] - x0 : 0.0f;
  const float middle = x0 + wide * 0.5f;
  const float per = wide > 0.0f && uv.size() >= nv * 2 ? (uv[right * 2] - uv[left * 2]) / wide : 0.0f;
  for (size_t v = 0; v < nv; v++) {
    const float d = s.pos[v * 3] - middle, r = wide > 0.0f ? d / (wide * 0.5f) : 0.0f;
    const float more = d * (kSeaWide - 1.0f) * r * r * r * r;
    const float q[3] = {s.pos[v * 3] + more, s.pos[v * 3 + 1], s.pos[v * 3 + 2]};
    if (per != 0.0f) {
      uv[v * 2] += more * per;
    }
    float p[3], mv[3], up[3];
    for (int r = 0; r < 3; r++) {
      p[r] = bone[size_t(r) * 4] * q[0] + bone[size_t(r) * 4 + 1] * q[1] + bone[size_t(r) * 4 + 2] * q[2] + bone[size_t(r) * 4 + 3];
    }
    rsea::surface(w, n, p[0], p[2], t, mv, up);
    const float share = kind == 1 ? 1.0f : hi > lo ? (q[1] - lo) / (hi - lo) : 1.0f;
    for (int r = 0; r < 3; r++) {
      pos[v * 3 + size_t(r)] = p[r] + mv[r] * share;
    }
    height[v * 2] = pos[v * 3 + 1];
    height[v * 2 + 1] = 0.0f;
    if (!s.nrm.empty()) {
      const float* o = &s.nrm[v * 3];
      if (kind == 1 && o[1] > 0.5f) {
        std::copy(up, up + 3, &nrm[v * 3]);
      } else {
        float d[3];
        for (int r = 0; r < 3; r++) {
          d[r] = bone[size_t(r) * 4] * o[0] + bone[size_t(r) * 4 + 1] * o[1] + bone[size_t(r) * 4 + 2] * o[2];
        }
        const float l = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        for (int r = 0; r < 3; r++) {
          nrm[v * 3 + size_t(r)] = l > 0.0f ? d[r] / l : d[r];
        }
      }
    }
  }
}
