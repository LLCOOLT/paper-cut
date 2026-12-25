// (included by remake_3d.cpp) the rooms' grass tufts: placed, bent, drawn
} // namespace (the header's own; reopened below)
#include "port/remake_grass_math.h"
namespace {
// ------------------------------------------------------------------- dispos grass (shared item 6) ---
// The remake fills its grass at run time: a room holds boxes ("GrassDispos_<kind>", the grass box material, no
// textures) and its tuft table lists the tuft models (gobj/.../Gobj_<kind>); where the remake puts each tuft isn't in
// the files. So the boxes are filled here: a jittered grid over each box, each tuft dropped onto the room's own
// floor below it and kept only where that floor is ground (a material named *Grass*, *Weed*, *Ground*, *Lawn*,
// *Moss*, *Leaf* or *Soil*), a fixed seed per room, a random turn. $TTYD_REMAKE_GRASS="spacing cap" (default "4 500"; "0" off).
struct Tuft {
  int kind = 0; // into sTuftModels
  float pos[3]{};
  float yaw = 0, scale = 1;
  float bend = 1.0f, bendW = 1.0f; // (a placed blade: its bend strength and the bent position's weight, Q37b)
  int bank = -1; // a placed blade's sway bank, (its index & 3) | (phase % 4) x 4; -1 a box-fill tuft
  bool hasRot = false; // a placed blade: its record's 3x3 (rows) in place of the turn about y
  float rot[9]{};
};
std::vector<Tuft> sTufts;
std::vector<std::pair<std::string, std::string>> sTuftModels; // model path, texture sets (modelFor each frame:
                                                             // a model is freed when no room asks for it)

std::string sGrassRoom; // (the room the tufts were filled for: its influence map's own values, grassStep)

// The room's placed blades (the batched grass): the room archive (map/field/<room>.bfres) embeds an ELF module,
// <room>.grs, whose grass header starts with its version (3), then each table's count before its pointer:
// points +0x04/+0x08, dispos +0x10/+0x18, emitter +0x20/+0x28, groups +0x30/+0x38. Group g (0x18 bytes: its id at
// +0x00, #he58f0f636d269d6e's group number) points at +0x08 to its shape runs (count +0x10; a group may hold several);
// each run (0x20 bytes) holds at +0x14 its number of points and at +0x18 a pointer to them, a point 0x50 bytes (0x40 in version 2): a 3x3 at +0x00
// (the identity, or usu_00's ferns' half turn about y), the position at +0x24, then the variant, the sway phase and a size offset in
// percent (+0x30, +0x34, +0x38, words). Group g draws the blade model Gobj_GrassA<g+1>. The room's own GrassDispos_*
// boxes are the groups' authoring areas only, never drawn. Returns false when the room has no such module
struct GrsPoint {
  int group = 0; // the group entry's own id (+0x00): #he58f0f636d269d6e's group number
  float rot[9]{1, 0, 0, 0, 1, 0, 0, 0, 1}; // the record's 3x3 (rows)
  float pos[3]{};
  uint32_t variant = 0, phase = 0, percent = 0;
};
bool grsLoad(const std::string& room, std::vector<GrsPoint>& out) {
  out.clear();
  // the room's archive as its mesh's load just read it (sRoomModel->raw, kept with the model), else read here: read
  // again it was a second copy of the room's whole archive (46 to 59 MB unpacked: gor_03, gor_04) on top of the
  // first, and up to 1.2 s of the game thread, at every room load (12-05)
  std::vector<uint8_t> own;
  const bool loaded = sRoomModel && sRoomModel->file == room + ".bfres.zst" && !sRoomModel->raw.empty();
  if (!loaded && !rtex::readFile((fs::path(root()) / "map" / "field" / (room + ".bfres.zst")).string(), own)) {
    return false;
  }
  const std::vector<uint8_t>& raw = loaded ? sRoomModel->raw : own;
  for (size_t at = 0; at + 64 <= raw.size(); at++) {
    if (raw[at] != 0x7F || raw[at + 1] != 'E' || raw[at + 2] != 'L' || raw[at + 3] != 'F' || raw[at + 4] != 2) {
      continue;
    }
    const Rd h{raw.data() + at, raw.size() - at};
    const uint64_t end = h.u64(0x28) + uint64_t(h.u16(0x3A)) * h.u16(0x3C);
    if (end <= 64 || end > raw.size() - at) {
      continue;
    }
    const std::vector<uint8_t> elf(raw.begin() + std::ptrdiff_t(at), raw.begin() + std::ptrdiff_t(at + end));
    std::map<std::string, ElfSym> syms;
    std::map<uint64_t, uint64_t> rel;
    if (!elfSyms(elf, syms, &rel)) {
      continue;
    }
    const ElfSym* data = nullptr;
    for (const auto& [name, s] : syms) {
      const std::string tail = "3fld4data4dataE";
      if (name.size() >= tail.size() && name.compare(name.size() - tail.size(), tail.size(), tail) == 0) {
        data = &s;
      }
    }
    if (data == nullptr) {
      continue;
    }
    const Rd r{elf.data(), elf.size()};
    auto ptr = [&](uint64_t slot) {
      const auto it = rel.find(slot);
      return it != rel.end() ? it->second : uint64_t(0);
    };
    const uint32_t version = r.u32(data->off);
    const uint64_t groups = ptr(data->off + 0x38);
    const uint32_t ngroups = r.u32(data->off + 0x30); // (the count before the group pointer)
    const uint64_t stride = version == 2 ? 0x40 : 0x50;
    if (groups == 0 || ngroups > 15) {
      RLOG("grass: %s.grs version %u, %u groups: not read", room.c_str(), version, ngroups);
      return false;
    }
    for (uint32_t g = 0; g < ngroups; g++) {
      const uint64_t ge = groups + uint64_t(g) * 0x18, shapes = ptr(ge + 0x08);
      const uint32_t nshapes = r.u32(ge + 0x10);
      for (uint32_t k = 0; shapes != 0 && k < nshapes && k < 64; k++) {
        const uint64_t se = shapes + uint64_t(k) * 0x20, pts = ptr(se + 0x18);
        const uint32_t npts = r.u32(se + 0x14);
        for (uint32_t i = 0; pts != 0 && i < npts && i < 4096; i++) {
          const uint64_t p = pts + uint64_t(i) * stride;
          if (!r.ok(p, size_t(stride))) {
            break;
          }
          GrsPoint gp;
          gp.group = int(r.u32(ge));
          for (int c = 0; c < 9; c++) {
            gp.rot[c] = r.f32(p + uint64_t(c) * 4);
          }
          for (int c = 0; c < 3; c++) {
            gp.pos[c] = r.f32(p + 0x24 + uint64_t(c) * 4);
          }
          gp.variant = r.u32(p + 0x30);
          gp.phase = r.u32(p + 0x34);
          gp.percent = r.u32(p + 0x38);
          out.push_back(gp);
        }
      }
    }
    RLOG("grass: %s.grs version %u, %u groups, %zu blades", room.c_str(), version, ngroups, out.size());
    return true;
  }
  return false;
}

void grassLoad(const std::string& room) {
  sTufts.clear();
  sTuftModels.clear();
  sGrassRoom = room;
  if (!sRoomModel) {
    return;
  }
  // on by default since r60_r3dcaps3 G1 (green once the (179,0,0) mask colour was dropped); "0" turns it off
  float spacing = 4.0f, cap = 500.0f;
  if (const char* e = envGet("TTYD_REMAKE_GRASS"); e != nullptr) {
    std::sscanf(e, "%f %f", &spacing, &cap);
  }
  if (!(spacing > 0.5f) || cap < 1.0f) {
    return;
  }
  // the room's placed blades (grsLoad), when it has them: every record drawn as it stands, no fill. Group g's model:
  // the room's #he58f0f636d269d6e lists the group models in group order (nok_00: #h6f9f01783e723114..A7, group 0..6), else
  // Gobj_GrassA<g+1>. Drawn at its bind-pose size times the record's 3x3 (Q37b: no scale; A3..A6 stand 2.33). The
  // model's #h7361e9b8a689be6f (100% A1 and A2, 150% A3 to A7) less the record's percent, clamped at 0, is the bend
  // strength: it multiplies the influence-map bend angle only. $TTYD_REMAKE_GRS=0: the box fill below, as before;
  // $TTYD_REMAKE_GRASSSCALE=1: drawn at that value as a scale, as before Q37b
  static const bool grsOff = envOff("TTYD_REMAKE_GRS");
  if (std::vector<GrsPoint> pts; !grsOff && grsLoad(room, pts) && !pts.empty()) {
    const std::string& rt = root();
    const std::string area = room.substr(0, room.find('_'));
    std::map<int, std::string> res; // group number -> model name, from #he58f0f636d269d6e's records {map, model, group}
    {
      std::vector<uint8_t> raw;
      std::map<std::string, ElfSym> syms;
      if (rtex::readFile((fs::path(rt) / "data" / "map" / room / rtNameOf("#he58f0f636d269d6e.elf.zst")).string(), raw) &&
          elfSyms(raw, syms)) {
        const Rd rr{raw.data(), raw.size()};
        for (const auto& [name, s] : syms) {
          for (const auto& [o, str] : s.strs) {
            if (str.rfind("Gobj_", 0) == 0) {
              res[int(rr.u32(s.off + o + 8))] = str; // (0x18 a record: map +0x00, model +0x08, group +0x10)
            }
          }
        }
      }
    }
    // (each group and variant its own model: the variant picks the albedo arrays' layer, Q36d; "%L<n>", modelFor.
    // $TTYD_REMAKE_GRASSLAYER=0: layer 0 for every variant, as before)
    static const bool layerOff = envOff("TTYD_REMAKE_GRASSLAYER");
    std::map<int, int> groupKind; // group number x 256 + variant -> into sTuftModels (-1: no model)
    std::map<int, float> groupScale, groupW;
    static const bool asScale = envOn("TTYD_REMAKE_GRASSSCALE");
    for (const GrsPoint& p : pts) {
      const int variant = layerOff ? 0 : int(std::min<uint32_t>(p.variant, 255));
      const int gk = p.group * 256 + variant;
      if (groupKind.count(gk) == 0) {
        const int g = p.group;
        const auto rit = res.find(g);
        const std::string model = rit != res.end() ? rit->second : "Gobj_GrassA" + std::to_string(g + 1);
        std::string path;
        for (const std::string dir : {"gobj/" + area + "/", std::string("gobj/Common/"), std::string("gobj/common/")}) {
          std::error_code ec;
          if (path.empty() && rtex::exists((fs::path(rt) / (dir + model + ".bfres.zst")).string())) {
            path = dir + model;
          }
        }
        int kind = -1;
        float scale = 1.0f, w = 1.0f;
        int bmBehavior = -1;
        if (!path.empty()) {
          const std::string tex = path + ";" + path + ";graphics/textures/common/" + area +
                                  ";graphics/textures/common/default";
          const std::string mp = variant > 0 ? path + "%L" + std::to_string(variant) : path;
          if (Model* bm = modelFor(mp, tex.c_str(), true); bm != nullptr) {
            kind = int(sTuftModels.size());
            sTuftModels.emplace_back(mp, tex);
            scale = bm->gobjScale;
            bmBehavior = bm->gobjBehavior;
            if ((bm->gobjBehavior & 2) != 0) {
              w = bm->gobjRed; // (the bend weighted by vertex red, Q37b 4: A3..A7 0.702, A6 1.0)
            }
            // REMAKE_GAP(Q37b 4): A1 / A2 blend by y / 0.2 clamped per vertex; ours bends the whole blade (w 1)
          }
        }
        RLOG("grass: group %d %s variant %d: %s, bend %.2f, weight %.3f (behavior %d)", g, model.c_str(), variant,
             kind < 0 ? "no model" : "drawn", scale, w, bmBehavior);
        groupKind[gk] = kind;
        groupScale[g] = scale;
        groupW[g] = w;
      }
      const int kind = groupKind[gk];
      if (kind < 0) {
        continue;
      }
      Tuft t;
      t.kind = kind;
      std::copy(p.pos, p.pos + 3, t.pos);
      t.hasRot = true;
      std::copy(p.rot, p.rot + 9, t.rot);
      const float strength = std::max(0.0f, groupScale[p.group] - float(p.percent) / 100.0f);
      t.scale = asScale ? strength : 1.0f;
      t.bend = asScale ? 1.0f : strength;
      t.bendW = asScale ? 1.0f : groupW[p.group];
      t.bank = int(sTufts.size() & 3) | int(p.phase % 4) * 4;
      sTufts.push_back(t);
    }
    RLOG("grass: %s, %zu placed blades in %zu groups (%zu named by table)", room.c_str(), sTufts.size(),
         groupKind.size(), res.size());
    return;
  }
  Model& rm = *sRoomModel;
  auto xf = [&](int bone, const float* p, float* out) {
    if (bone < 0 || size_t(bone) >= sRoomWorld.size()) {
      std::memcpy(out, p, 3 * sizeof(float));
      return;
    }
    const auto& w = sRoomWorld[size_t(bone)];
    for (int i = 0; i < 3; i++) {
      out[i] = w[size_t(i * 4)] * p[0] + w[size_t(i * 4 + 1)] * p[1] + w[size_t(i * 4 + 2)] * p[2] + w[size_t(i * 4 + 3)];
    }
  };
  // the floors: every upward-facing triangle of the room (in its units), bucketed on a grid over x/z
  struct Tri {
    float a[3], b[3], c[3];
    bool grass;
  };
  std::vector<Tri> tris;
  for (const Shape& s : rm.shapes) {
    const Material& mt = rm.mats[size_t(s.mat)];
    if (mt.sky || rtNameEq("#h14d1815f3662d05b", mt.name.c_str()) || s.pos.empty() || s.skin >= 2) {
      continue;
    }
    bool grass = false; // ground a tuft may stand on (not roads, water, stone or wood)
    for (const char* k : {"Grass", "Weed", "Ground", "Lawn", "#h37a6f6aec56f1653", "Leaf", "#h8ad0f424f236fa22"}) {
      grass = grass || mt.name.find(rtNameOf(k)) != std::string::npos;
    }
    for (size_t i = 0; i + 2 < s.idx.size(); i += 3) {
      Tri t;
      xf(s.bone, &s.pos[size_t(s.idx[i]) * 3], t.a);
      xf(s.bone, &s.pos[size_t(s.idx[i + 1]) * 3], t.b);
      xf(s.bone, &s.pos[size_t(s.idx[i + 2]) * 3], t.c);
      const float ux = t.b[0] - t.a[0], uy = t.b[1] - t.a[1], uz = t.b[2] - t.a[2];
      const float vx = t.c[0] - t.a[0], vy = t.c[1] - t.a[1], vz = t.c[2] - t.a[2];
      const float nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;
      const float n = std::sqrt(nx * nx + ny * ny + nz * nz);
      if (n <= 1e-6f || std::fabs(ny) / n < 0.6f) {
        continue; // walls and slivers (either winding: up or down facing both count as a floor's plane)
      }
      t.grass = grass;
      tris.push_back(t);
    }
  }
  const float cell = 4.0f;
  std::unordered_map<int64_t, std::vector<uint32_t>> grid;
  auto key = [&](int gx, int gz) { return (int64_t(gx) << 32) ^ int64_t(uint32_t(gz)); };
  for (uint32_t i = 0; i < tris.size(); i++) {
    const Tri& t = tris[i];
    const int x0 = int(std::floor(std::min({t.a[0], t.b[0], t.c[0]}) / cell));
    const int x1 = int(std::floor(std::max({t.a[0], t.b[0], t.c[0]}) / cell));
    const int z0 = int(std::floor(std::min({t.a[2], t.b[2], t.c[2]}) / cell));
    const int z1 = int(std::floor(std::max({t.a[2], t.b[2], t.c[2]}) / cell));
    if ((x1 - x0) * (z1 - z0) > 4096) {
      continue; // a huge floor (a backdrop plane): not where grass stands
    }
    for (int gx = x0; gx <= x1; gx++) {
      for (int gz = z0; gz <= z1; gz++) {
        grid[key(gx, gz)].push_back(i);
      }
    }
  }
  // the highest floor at (x, z) between lo and hi; its grass flag
  auto floorAt = [&](float x, float z, float lo, float hi, float& y, bool& grass) {
    const auto it = grid.find(key(int(std::floor(x / cell)), int(std::floor(z / cell))));
    if (it == grid.end()) {
      return false;
    }
    bool found = false;
    for (uint32_t i : it->second) {
      const Tri& t = tris[i];
      const float d = (t.b[2] - t.c[2]) * (t.a[0] - t.c[0]) + (t.c[0] - t.b[0]) * (t.a[2] - t.c[2]);
      if (std::fabs(d) < 1e-9f) {
        continue;
      }
      const float l1 = ((t.b[2] - t.c[2]) * (x - t.c[0]) + (t.c[0] - t.b[0]) * (z - t.c[2])) / d;
      const float l2 = ((t.c[2] - t.a[2]) * (x - t.c[0]) + (t.a[0] - t.c[0]) * (z - t.c[2])) / d;
      const float l3 = 1.0f - l1 - l2;
      if (l1 < 0 || l2 < 0 || l3 < 0) {
        continue;
      }
      const float h = l1 * t.a[1] + l2 * t.b[1] + l3 * t.c[1];
      if (h < lo || h > hi || (found && h <= y)) {
        continue;
      }
      y = h;
      grass = t.grass;
      found = true;
    }
    return found;
  };
  const std::string& rt = root();
  const std::string area = room.substr(0, room.find('_'));
  uint32_t seed = rset::crc(room.c_str()) | 1u;
  auto rnd = [&]() {
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return float(seed & 0xFFFFFF) / float(0x1000000);
  };
  int boxes = 0;
  struct GrassBox {
    int firstKind = 0, kinds = 1;
    bool tall = false;
    float lo[3]{}, hi[3]{};
  };
  std::vector<GrassBox> gboxes; // (each kind's box in the room's units, filled below)
  for (const Shape& s : rm.shapes) {
    if (!rtNameEq("#h14d1815f3662d05b", rm.mats[size_t(s.mat)].name.c_str()) || s.name.rfind("GrassDispos_", 0) != 0) {
      continue;
    }
    std::string kind = s.name.substr(12);
    kind = kind.substr(0, kind.find("__"));
    std::string path;
    // (a box's kind may carry a suffix the model's name hasn't: "GrassF1_1", "<kind>_HL")
    for (std::string k = kind; path.empty() && !k.empty();) {
      for (const std::string dir : {"gobj/" + area + "/", std::string("gobj/Common/"), std::string("gobj/common/")}) {
        std::error_code ec;
        if (path.empty() && rtex::exists((fs::path(rt) / (dir + "Gobj_" + k + ".bfres.zst")).string())) {
          path = dir + "Gobj_" + k;
          kind = k;
        }
      }
      const size_t u = k.rfind('_');
      k = u == std::string::npos ? std::string() : k.substr(0, u);
    }
    if (path.empty()) {
      RLOG("grass: no model for %s", kind.c_str());
      continue;
    }
    // the flowered tufts (A4-A7: petal rings in the key colour) stand only where the GameCube room has its
    // flowers (decoDraw), in an area that has them (the rule: GameCube flowers -> the remake's flowers)
    const bool flowered = rtNameEq("#h83c96b4fe40b8d40", kind.c_str()) || rtNameEq("#h83c96c4fe40b8ef3", kind.c_str()) ||
                          rtNameEq("#h83c96d4fe40b90a6", kind.c_str()) || rtNameEq("#h83c96e4fe40b9259", kind.c_str());
    bool areaFlowers = false;
    for (const DecoKind& k : kDecoKinds) {
      areaFlowers = areaFlowers || area == k.area;
    }
    // ...and the remake fills its own A4-A7 boxes too (hei_00: white and pink flowers among the tufts around the
    // pipe, where the GameCube has none; audit #7, 2026-11-17), so the box fill keeps them, their petals painted the
    // room's GameCube flower colours in turn (a GUESS: the colour isn't in the files).
    // $TTYD_REMAKE_BOXFLOWERS=0: the old rule (flowered tufts only at the GameCube's flowers)
    static const bool boxFlowersOff = [] {
      const char* e = envGet("TTYD_REMAKE_BOXFLOWERS");
      return e != nullptr && e[0] == '0';
    }();
    if (flowered && areaFlowers && boxFlowersOff) {
      continue;
    }
    const std::string texDir = path.substr(0, path.rfind('/') + 1);
    const std::string tex = path + ";" + texDir + "Gobj_" + kind + ";graphics/textures/common/" + area +
                            ";graphics/textures/common/default";
    // the key square painted the atlas's palest green (its top row beside the square; a GUESS: the
    // colour for plain grass isn't in the files), the keyed layer under its green twin; a flowered tuft's key painted
    // a flower colour, its petals drawn last (over the green), one model per colour
    std::vector<std::string> paths;
    if (flowered && areaFlowers) {
      std::vector<uint32_t> cols;
      for (const FlowerColour& f : flowersOf(room).rows) {
        const uint32_t c = uint32_t(f.r) << 16 | uint32_t(f.g) << 8 | f.b;
        if (std::find(cols.begin(), cols.end(), c) == cols.end()) {
          cols.push_back(c);
        }
      }
      if (cols.empty()) {
        cols = {0xFFFFFFu, 0xFFC0EAu}; // (a room with no GameCube flowers: white and pink, as hei_00's remake shows)
      }
      for (uint32_t c : cols) {
        char k[16];
        std::snprintf(k, sizeof(k), "#%06XF", unsigned(c));
        paths.push_back(path + k);
      }
    } else {
      paths.push_back(kind.rfind("Grass", 0) == 0 ? path + "#CBFDC0" : path);
    }
    Model* m = modelFor(paths[0], tex.c_str(), true);
    if (m == nullptr) {
      continue;
    }
    boxes++;
    const int firstKind = int(sTuftModels.size());
    for (const std::string& p : paths) {
      sTuftModels.emplace_back(p, tex);
    }
    // the box in the room's units (its corners through its bone)
    float lo[3] = {1e30f, 1e30f, 1e30f}, hi[3] = {-1e30f, -1e30f, -1e30f};
    for (int c = 0; c < 8; c++) {
      const float p[3] = {(c & 1) ? s.hi[0] : s.lo[0], (c & 2) ? s.hi[1] : s.lo[1], (c & 4) ? s.hi[2] : s.lo[2]};
      float w[3];
      xf(s.bone, p, w);
      for (int k = 0; k < 3; k++) {
        lo[k] = std::min(lo[k], w[k]);
        hi[k] = std::max(hi[k], w[k]);
      }
    }
    // the tall kinds (A3-A7, wheat: 2.3 units, Mario's height) as sparse accents among the short ones, and
    // smaller: every kind's box covers the same meadow, so an even fill drew a field of tall clumps (a guess until
    // the remake's own placement is found)
    GrassBox gb;
    gb.firstKind = firstKind;
    gb.kinds = int(paths.size());
    gb.tall = m->bbMax[1] - m->bbMin[1] > 1.5f;
    std::copy(lo, lo + 3, gb.lo);
    std::copy(hi, hi + 3, gb.hi);
    gboxes.push_back(gb);
  }
  // the fill: the kinds' boxes overlap (usu_00's five kinds share one meadow, gor_01's six, win_00's four), and a
  // grid in each box stacked one meadow per kind (five times usu_00's tufts). One jittered grid over them all
  // instead, each point taking one of the boxes that hold it (a tall kind kept one time in four: its sparser grid
  // as before). $TTYD_REMAKE_GRASSSTACK=1: a grid in every box, the old way
  static const bool stack = envOn("TTYD_REMAKE_GRASSSTACK");
  auto plant = [&](const GrassBox& b, float x, float z, float sp) {
    Tuft t;
    t.kind = b.firstKind + int(rnd() * float(b.kinds)) % b.kinds;
    t.pos[0] = x + (rnd() - 0.5f) * sp;
    t.pos[2] = z + (rnd() - 0.5f) * sp;
    bool grass = false;
    if (!floorAt(t.pos[0], t.pos[2], b.lo[1] - 1.0f, b.hi[1] + 1.0f, t.pos[1], grass) || !grass) {
      return;
    }
    t.yaw = rnd() * 6.2831853f;
    t.scale = b.tall ? 0.5f + rnd() * 0.3f : 0.8f + rnd() * 0.4f;
    sTufts.push_back(t);
  };
  if (stack) {
    for (const GrassBox& b : gboxes) {
      const float sp = b.tall ? spacing * 2.0f : spacing;
      for (float x = b.lo[0] + sp * 0.5f; x < b.hi[0]; x += sp) {
        for (float z = b.lo[2] + sp * 0.5f; z < b.hi[2]; z += sp) {
          plant(b, x, z, sp);
        }
      }
    }
  } else if (!gboxes.empty()) {
    float ulo[2] = {1e30f, 1e30f}, uhi[2] = {-1e30f, -1e30f};
    for (const GrassBox& b : gboxes) {
      ulo[0] = std::min(ulo[0], b.lo[0]), ulo[1] = std::min(ulo[1], b.lo[2]);
      uhi[0] = std::max(uhi[0], b.hi[0]), uhi[1] = std::max(uhi[1], b.hi[2]);
    }
    std::vector<size_t> in;
    for (float x = ulo[0] + spacing * 0.5f; x < uhi[0]; x += spacing) {
      for (float z = ulo[1] + spacing * 0.5f; z < uhi[1]; z += spacing) {
        in.clear();
        for (size_t i = 0; i < gboxes.size(); i++) {
          const GrassBox& b = gboxes[i];
          if (x >= b.lo[0] && x < b.hi[0] && z >= b.lo[2] && z < b.hi[2]) {
            in.push_back(i);
          }
        }
        if (in.empty()) {
          continue;
        }
        const GrassBox& b = gboxes[in[size_t(rnd() * float(in.size())) % in.size()]];
        if (b.tall && rnd() >= 0.25f) {
          continue;
        }
        plant(b, x, z, spacing);
      }
    }
  }
  // more than the cap: an even thinning (the same every visit)
  if (float(sTufts.size()) > cap) {
    std::vector<Tuft> kept;
    const float step = float(sTufts.size()) / cap;
    for (float f = 0; size_t(f) < sTufts.size() && float(kept.size()) < cap; f += step) {
      kept.push_back(sTufts[size_t(f)]);
    }
    sTufts.swap(kept);
  }
  if (boxes > 0) {
    RLOG("grass: %s, %d boxes, %zu tufts", room.c_str(), boxes, sTufts.size());
  }
}

// The grass's influence map (12.7): 256 x 256 texels, 2 a remake unit (a 128-unit window centred on the player, moved
// with him a texel at a time and its content shifted by his move). Once a step (two of the game's frames: the remake
// draws 30 pictures a second and does this once a picture) all of it is multiplied by the fade, then each disc alive
// is stamped in: f = clamp(1 - distance / reach), red and green f x the unit way out from its centre, blue f x sqrt 2
// (the stamps add), alpha its height. A tuft reads red and green at its foot, halves each and keeps it within +-0.5,
// and leans by 1.0053 rad x that length about the level axis across the push, its tips away from the centre (a lone
// stamp: about 0.5 rad at the middle, nothing at the rim), only while its height is within the window of the stamped
// height.
//
// The discs are the characters' (port/src/common/remake_grass_pc.c, at most rgrs::Discs::kMax). Each one's reach, the two fades (as
// it is and while Flurrie blows) and the window are the room's own record in the player's files (grassRoomValues), else
// the values below. REMAKE_GAP(12.7): a whole tuft leans (the remake bends each blade in its shader); blue's shape
// term, the crush (the 480-frame wait and its clips) and the clear at an event's start are not drawn.
// $TTYD_REMAKE_GRASSBEND=0: no lean; $TTYD_REMAKE_GRASSWHO=0: Mario alone, once a frame, as through 0.7.0
constexpr float kGrassReach = 1.0f; // ours: anyone's reach with no record
struct GrassMap {
  static constexpr int kN = 256; // (a power of two: the ring's wrap is a mask)
  // kN x kN x 4 (red, green, blue, alpha), a ring over the room's texels (2 a unit): world texel (gx, gz) at slot
  // (gx & (kN - 1), gz & (kN - 1)) while it is inside the window. The fade is never run over the whole map: each
  // texel keeps the sum of the fades' logarithms it was last brought to (at), and its red, green and blue are faded
  // by what the sum has gone down since (texelNow), so a step touches only the stamps' few texels and the rows the
  // window moved over, whichever of the two fades ran meanwhile
  std::vector<float> px;
  std::vector<float> at; // kN x kN: the sum each texel's values are at
  int cx = 0, cz = 0;    // the window's centre, in texels
  std::string room;
  unsigned frame = 0;
  float sum = 0.0f;
  float fade = 0.9f, fadeBlown = 0.7f, window = 1.25f;
  bool own = false; // the room has a record of its own
  float reach[8] = {kGrassReach, kGrassReach, kGrassReach, kGrassReach,
                    kGrassReach, kGrassReach, kGrassReach, kGrassReach}; // Mario, then the seven partners
};
GrassMap sGrassMap;
rgrs::Discs sGrassDiscs;
bool sGrassBlown = false;

bool grassWho() {
  static const bool on = !envOff("TTYD_REMAKE_GRASSWHO");
  return on;
}

// the room's own reaches, fades and window (its record in the player's table; most rooms have none)
void grassRoomValues(GrassMap& g) {
  static const std::vector<uint8_t> raw = [] {
    std::vector<uint8_t> d;
    if (!rtex::readFile((fs::path(root()) / "data" / "param" / rtNameOf("#h1e5b6465907aea0a.elf.zst")).string(), d)) {
      d.clear();
    }
    return d;
  }();
  std::map<std::string, ElfSym> syms;
  if (raw.empty() || !elfSyms(raw, syms)) {
    RLOG("grass: %s: no table of its values, ours", g.room.c_str());
    return;
  }
  const Rd r{raw.data(), raw.size()};
  constexpr uint64_t kRec = 0x38;
  for (const auto& [name, s] : syms) {
    if (!rtNameEq("#h0713d27a26c39285", name.c_str())) {
      continue;
    }
    for (uint64_t at = 0; at + kRec <= s.size; at += kRec) {
      const auto nm = s.strs.find(at);
      if (nm == s.strs.end() || nm->second != g.room) {
        continue;
      }
      const auto sane = [&](uint64_t o, float lo, float hi, float& v) {
        const float f = std::fabs(r.f32(s.off + at + o));
        if (f >= lo && f <= hi) {
          v = f;
        }
      };
      for (int k = 0; k < 8; k++) {
        sane(8 + uint64_t(k) * 4, 0.05f, 16.0f, g.reach[k]);
      }
      sane(0x28, 0.01f, 0.999f, g.fade);
      sane(0x2C, 0.01f, 0.999f, g.fadeBlown);
      sane(0x30, 0.01f, 100.0f, g.window); // (kept negative there)
      g.own = true;
      RLOG("grass: %s has its own values", g.room.c_str());
      return;
    }
  }
}

// slot of world texel (gx, gz) in the ring
size_t grassSlot(int gx, int gz) {
  constexpr int m = GrassMap::kN - 1;
  return size_t(gz & m) * size_t(GrassMap::kN) + size_t(gx & m);
}
// a texel's values brought to now (the fades since it was last touched)
void grassTexelNow(GrassMap& g, size_t slot) {
  if (g.at[slot] != g.sum) {
    float* q = &g.px[slot * 4];
    const float f = std::exp(g.sum - g.at[slot]);
    q[0] *= f, q[1] *= f, q[2] *= f;
    g.at[slot] = g.sum;
  }
}
void grassTexelClear(GrassMap& g, size_t slot) {
  std::fill_n(&g.px[slot * 4], 4, 0.0f);
  g.at[slot] = g.sum;
}

// one disc pressed in: p its centre in the room's units
void grassStamp(GrassMap& g, const Vec& p, float radius) {
  constexpr int n = GrassMap::kN;
  const float ox = p.x * 2.0f - float(g.cx) + float(n / 2), oz = p.z * 2.0f - float(g.cz) + float(n / 2);
  if (!(ox > -64.0f && oz > -64.0f && ox < float(n + 64) && oz < float(n + 64))) {
    return; // (far outside the window)
  }
  const int rt = int(std::ceil(radius * 2.0f));
  for (int z = std::max(int(oz) - rt, 0); z <= int(oz) + rt + 1 && z < n; z++) {
    for (int x = std::max(int(ox) - rt, 0); x <= int(ox) + rt + 1 && x < n; x++) {
      const float ux = (float(x) + 0.5f - ox) * 0.5f, uz = (float(z) + 0.5f - oz) * 0.5f; // (units from the centre)
      const float d = std::sqrt(ux * ux + uz * uz);
      const float f = std::clamp(1.0f - d / radius, 0.0f, 1.0f);
      if (f <= 0.0f) {
        continue;
      }
      const size_t slot = grassSlot(g.cx - n / 2 + x, g.cz - n / 2 + z);
      grassTexelNow(g, slot);
      float* q = &g.px[slot * 4];
      if (d > 1e-4f) {
        q[0] += f * ux / d, q[1] += f * uz / d;
      }
      q[2] += f * 1.41421356f;
      q[3] = p.y;
    }
  }
}

void grassStep() {
  static const bool off = envOff("TTYD_REMAKE_GRASSBEND");
  GrassMap& g = sGrassMap;
  if (off || !sToRemakeOk) {
    g.px.clear();
    g.at.clear();
    return;
  }
  constexpr int n = GrassMap::kN;
  Vec at{sMarioAt[0], sMarioAt[1], sMarioAt[2]}, p;
  PSMTXMultVec(sToRemake, &at, &p);
  const int cx = int(std::lround(p.x * 2.0f)), cz = int(std::lround(p.z * 2.0f));
  if (g.room != sGrassRoom || g.px.empty()) {
    g = GrassMap{};
    g.room = sGrassRoom;
    g.px.assign(size_t(n) * n * 4, 0.0f); // (once a room)
    g.at.assign(size_t(n) * n, 0.0f);
    g.cx = cx, g.cz = cz;
    g.frame = sStatFrame;
    sGrassDiscs.clear();
    grassRoomValues(g);
  }
  const unsigned every = grassWho() ? 2u : 1u; // (frames a step)
  const unsigned gone = sStatFrame - g.frame;
  const int steps = int(std::min<unsigned>(gone / every, 8u));
  if (steps <= 0) {
    return;
  }
  g.frame += gone / every * every;
  g.sum += float(steps) * std::log(sGrassBlown ? g.fadeBlown : g.fade); // (taken by each texel when next touched)
  // the window follows the player: the ring's texels the window moved onto start empty (no copy, no allocation)
  const int dx = cx - g.cx, dz = cz - g.cz;
  if (dx != 0 || dz != 0) {
    if (std::abs(dx) >= n || std::abs(dz) >= n) {
      std::fill(g.px.begin(), g.px.end(), 0.0f);
      std::fill(g.at.begin(), g.at.end(), g.sum);
    } else {
      // the columns entering (on the new window's rows: every ring row), then the rows entering
      const int c0 = dx > 0 ? g.cx + n / 2 : cx - n / 2, c1 = dx > 0 ? cx + n / 2 : g.cx - n / 2;
      for (int gx = c0; gx < c1; gx++) {
        for (int r = 0; r < n; r++) {
          grassTexelClear(g, grassSlot(gx, r));
        }
      }
      const int r0 = dz > 0 ? g.cz + n / 2 : cz - n / 2, r1 = dz > 0 ? cz + n / 2 : g.cz - n / 2;
      for (int gz = r0; gz < r1; gz++) {
        for (int c = 0; c < n; c++) {
          grassTexelClear(g, grassSlot(c, gz));
        }
      }
    }
    g.cx = cx, g.cz = cz;
  }
  if (!grassWho()) {
    grassStamp(g, p, kGrassReach); // (Mario's disc at his feet)
    return;
  }
  for (size_t i = 0; i < sGrassDiscs.count(); i++) {
    const rgrs::Disc& d = sGrassDiscs[i];
    Vec w{d.pos[0], d.pos[1], d.pos[2]}, q;
    PSMTXMultVec(sToRemake, &w, &q);
    grassStamp(g, q, d.reach);
  }
  static size_t most = 0;
  if (sGrassDiscs.count() > most) {
    most = sGrassDiscs.count();
    RLOG("grass: %zu discs at once", most);
  }
  sGrassDiscs.step(sStatFrame);
}

// a tuft's lean at its foot (room units): the axis and angle (false: none)
bool grassLean(const float pos[3], Vec& axis, float& angle) {
  const GrassMap& g = sGrassMap;
  if (g.px.empty()) {
    return false;
  }
  constexpr int n = GrassMap::kN;
  const int x = int(std::floor(pos[0] * 2.0f - float(g.cx) + float(n / 2)));
  const int z = int(std::floor(pos[2] * 2.0f - float(g.cz) + float(n / 2)));
  if (x < 0 || z < 0 || x >= n || z >= n) {
    return false;
  }
  const size_t slot = grassSlot(g.cx - n / 2 + x, g.cz - n / 2 + z);
  const float* q = &g.px[slot * 4];
  if (std::fabs(pos[1] - q[3]) > g.window) {
    return false;
  }
  // (the fades since the texel was last touched: grassTexelNow without the write)
  const float frg = std::exp(g.sum - g.at[slot]);
  const float vx = std::clamp(q[0] * frg * 0.5f, -0.5f, 0.5f), vz = std::clamp(q[1] * frg * 0.5f, -0.5f, 0.5f);
  const float l = std::sqrt(vx * vx + vz * vz);
  if (l < 1e-4f) {
    return false;
  }
  angle = 1.0053f * l;
  axis = Vec{vz / l, 0.0f, -vx / l}; // (up x the push: the tips go along the push)
  return true;
}

float roomScale(); // (below)
#include "remake_3d_prints.inc" // the footprints in the snow

void grassDraw(Mtx room, Mtx view) {
  printsDraw(view);
  // (all grass hidden while Mario is inside a house: the house-door interior mode turns the grass's draw off and back
  // on as he comes out)
  if (sTufts.empty() || houseInside() != nullptr) {
    return;
  }
  grassStep();
  // one pose a model a frame (their idle sway together)
  static std::vector<std::pair<Pose, std::vector<std::array<float, 12>>>> poses;
  std::vector<Model*> models(sTuftModels.size());
  poses.resize(sTuftModels.size());
  // a placed blade's C1 sway: 4 sets 16 frames apart, each blade on set (phase % 4) and (its index & 3) frames
  // behind it (bank (index & 3) | (phase % 4) x 4: 16 poses a model)
  static std::vector<std::pair<Pose, std::vector<std::array<float, 12>>>> bankPoses;
  bankPoses.resize(sTuftModels.size() * 16);
  std::vector<uint8_t> bankUsed(sTuftModels.size() * 16, 0);
  for (const Tuft& t : sTufts) {
    if (t.bank >= 0) {
      bankUsed[size_t(t.kind) * 16 + size_t(t.bank & 15)] = 1;
    }
  }
  for (size_t k = 0; k < sTuftModels.size(); k++) {
    models[k] = modelFor(sTuftModels[k].first, sTuftModels[k].second.c_str(), true);
    if (models[k] != nullptr) {
      float fr = 0;
      const Anim* idle = idleAnim(*models[k], fr);
      poseEval(*models[k], idle, fr, poses[k].first, poses[k].second);
      for (int b = 0; b < 16; b++) {
        if (bankUsed[k * 16 + size_t(b)] == 0) {
          continue;
        }
        float bf = fr;
        if (idle != nullptr) {
          bf = std::fmod(fr - 16.0f * float(b >> 2) - float(b & 3) + 4.0f * idle->frames, idle->frames);
        }
        poseEval(*models[k], idle, bf, bankPoses[k * 16 + size_t(b)].first, bankPoses[k * 16 + size_t(b)].second);
      }
    }
  }
  DrawOpts o;
  o.lit = !envOn("TTYD_REMAKE_UNLIT");
  o.cull = true;
  o.object = true;
  o.noCast = true;
  o.post = sRoomTint;
  for (const Tuft& t : sTufts) {
    Model* m = models[size_t(t.kind)];
    if (m == nullptr) {
      continue;
    }
    const float s3[3] = {t.scale, t.scale, t.scale}, r3[3] = {0, t.yaw, 0};
    Mtx local, place;
    eulerMtx(s3, r3, t.pos, local);
    if (t.hasRot) {
      // (a placed blade: its record's 3x3 (the identity, or a half turn about y: usu_00's R180 ferns), the scale,
      // its position)
      for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
          local[i][j] = t.rot[i * 3 + j] * t.scale;
        }
        local[i][3] = t.pos[i];
      }
    }
    Vec axis;
    float angle = 0.0f;
    if (grassLean(t.pos, axis, angle) && t.bend > 0.0f) {
      // (leaned about its foot: the angle x the bend strength; the bent and unbent positions mixed by the weight)
      Mtx lean, leaned;
      PSMTXRotAxisRad(lean, &axis, angle * t.bend);
      for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) {
          lean[i][j] = t.bendW * lean[i][j] + (1.0f - t.bendW) * (i == j ? 1.0f : 0.0f);
        }
      }
      for (int i = 0; i < 3; i++) {
        lean[i][3] = t.pos[i] - (lean[i][0] * t.pos[0] + lean[i][1] * t.pos[1] + lean[i][2] * t.pos[2]);
      }
      PSMTXConcat(lean, local, leaned);
      PSMTXCopy(leaned, local);
    }
    PSMTXConcat(room, local, place);
    const auto& ps = t.bank >= 0 ? bankPoses[size_t(t.kind) * 16 + size_t(t.bank & 15)] : poses[size_t(t.kind)];
    drawModel(*m, ps.first, ps.second, place, o, view);
  }
}

float roomScale() {
  // (a battle stage's: the theatre's units, the world / 10 (stageDraw); the room pass's distances there are the
  // stage's, and the field room may be gone: none to read)
  if (sInBattleStage && sStageAxes) {
    return 10.0f;
  }
  if (sRoom == nullptr) {
    return 1.0f;
  }
  float s = sRoom->scale;
  if (const char* e = envGet("TTYD_REMAKE_MAP_FIT"); e != nullptr) {
    std::sscanf(e, "%f", &s);
  }
  return s;
}

// the remake's own distances to the view's (GameCube) units. The set's fog and depth of field keys are remake world
// units measured straight from the eye, unscaled: the units the room's model and its road camera's distance are in
// (jon_06: camera 55, fog 45..75). The room and the road camera's eye are both placed at the room's scale, so the
// pixel's distance from the eye in the view is the remake's distance x that scale, and the keys take it once to
// compare alike. $TTYD_REMAKE_FOGSCALE=0 (the fog) / $TTYD_REMAKE_DOFSCALE=0 (the depth of field): the keys taken
// straight as view units (a test of the units: the room then lies far past them)
float fogScale() {
  static const bool off = envOff("TTYD_REMAKE_FOGSCALE");
  return off ? 1.0f : roomScale();
}

// the remake set's fog (FogOn), laid over the fog the caller set (remake_3d_pc.c remakeGcFog): its start and end in
// the remake's units, times the room's scale; the camera's near and far from the projection. The room and every
// remake model drawn over it take it alike (lighting #9: the models drew with whatever fog the last GameCube draw had
// left set, since the GameCube sets it per model in the draw the remake replaces). An added fog (/expfog/blend 0:
// gor_10/12, dou_05/10, gon_10, muj_04) can't be GX's (a blend toward its colour: gor_12's (.02 0 .008) blacked
// the town and the sky), so it is left as a room with no fog here. $TTYD_REMAKE_FOGREAL=0:
// every fog laid over, as before
bool fogReal() {
  static const bool on = !envOff("TTYD_REMAKE_FOGREAL");
  return on;
}
// The remake measures its fog from its own eye. Where the frame is narrower than 16:9 the remake road's eye is moved
// back to show the remake's width (remake_cam_follow_pc.c): the fog is measured from the remake's eye still,
// or the room sinks into it by the move (jon_06's black fog, 45..75 remake units, took the whole of Bonetail's floor
// at 4:3). In the view (GameCube units): the remake's eye, or 0 (the view's own). $TTYD_REMAKE_FOGEYE=0: from the
// view's eye, as before
bool fogEyeView(const float* view, float out[3]) {
  out[0] = out[1] = out[2] = 0.0f;
  static const bool off = envOff("TTYD_REMAKE_FOGEYE");
  float e[3];
  if (off || view == nullptr || !portRemakeRoadFogEye(e)) {
    return false;
  }
  Mtx v;
  std::memcpy(v, view, sizeof(Mtx));
  Vec w = {e[0], e[1], e[2]}, ve;
  PSMTXMultVec(v, &w, &ve);
  out[0] = ve.x, out[1] = ve.y, out[2] = ve.z;
  return true;
}
float sFogEyeAhead = 0.0f; // GX's fog: how far the remake's eye stands ahead of the view's (GameCube units), or 0
bool passFog(); // (with the light pass, below: the pass draws the fog this frame)
void lookFog() {
  if (passFog() || !sLook.fog || sRoom == nullptr || envOn("TTYD_REMAKE_NOFOG") || (!sLook.fogLaid && fogReal())) {
    return;
  }
  float pr[7] = {};
  GXGetProjectionv(pr);
  const float a = pr[5], b = pr[6]; // -n/(f-n), -fn/(f-n)
  if (pr[0] == 0.0f && a != 0.0f && a != -1.0f) {
    const float far = b / a, near = a * far / (a - 1.0f);
    const float k = fogScale();
    auto ch = [](float x) { return uint8_t(std::clamp(int(x * 255.0f + 0.5f), 0, 255)); };
    // (GX's fog runs on the view's depth: the remake's eye's lead along the view added to both ends)
    GXSetFog(GX_FOG_PERSP_LIN, sLook.fogNear * k + sFogEyeAhead, sLook.fogFar * k + sFogEyeAhead, near, far,
             GXColor{ch(sLook.fogRgb[0]), ch(sLook.fogRgb[1]), ch(sLook.fogRgb[2]), 0xFF});
  }
}

bool partNoBlend(const char* part); // (below: a GameCube part the map's blend leaves alone, a house's inside)

void swapsDraw(Mtx view) {
  for (const Placed& pl : sPlaced) {
    if (pl.frame + 1 < drawFrame()) {
      continue; // not drawn by the game lately (hidden by a script)
    }
    const Swap& sw = *pl.swap;
    // a row with no sets of its own takes the shared ones every placed object takes (the area's "Cmn_<area>_*",
    // the gobj set, common/default's edge texture and Cmn_R*G*_DM): with none, a shape whose texture lives there
    // was skipped (hei_00's sun and moon stone faces; aji's curtain partition), and every swap row (88) had none. Keyed by area ("path@area"), as the sets differ.
    // $TTYD_REMAKE_SWAPSETS=0: no sets, as before
    static const bool setsOff = envOff("TTYD_REMAKE_SWAPSETS");
    Model* m = nullptr;
    if ((sw.tex == nullptr || sw.tex[0] == '\0') && !setsOff) {
      const std::string area = sRoomName.substr(0, sRoomName.find('_'));
      const std::string sets =
          "graphics/textures/common/" + area + ";graphics/textures/gobj;graphics/textures/common/default";
      m = modelFor(std::string(sw.model) + "@" + area, sets.c_str(), true);
    } else {
      m = modelFor(sw.model, sw.tex, true);
    }
    if (m == nullptr) {
      continue;
    }
    static Pose pose;
    static std::vector<std::array<float, 12>> world;
    float fr = 0;
    const Anim* idle = idleAnim(*m, fr);
    const Anim* rest[2] = {nullptr, nullptr};
    const int nRest = restOverlays(*m, idle, sw.part != nullptr ? sw.part : "", std::string(), rest);
    poseEval(*m, idle, fr, pose, world, rest, nRest);
    Mtx place, t;
    std::memcpy(place, pl.at.data(), sizeof(Mtx));
    PSMTXRotRad(t, 'y', sw.rotY * 3.14159265f / 180.0f);
    PSMTXConcat(place, t, place);
    const float k = roomScale() * (sw.scale > 0.0f ? sw.scale : 0.1f); // (Swap::scale: the map's 10x is in place)
    PSMTXScale(t, k, k, k);
    PSMTXConcat(place, t, place);
    DrawOpts o;
    o.lit = !envOn("TTYD_REMAKE_UNLIT"); // (unlit too, for the diagnosis rows: placed objects were always lit)
    o.cull = true;
    o.object = true;
    o.post = sRoomTint; // (the room's scripted darkness over its placed objects too, as over the room)
    if (partNoBlend(sw.part)) {
      o.post = GXColor{0xFF, 0xFF, 0xFF, sRoomTint.a}; // (a house's inside part: the town's blend leaves it lit)
    }
    if (taudit::on() && sw.part != nullptr) {
      taudit::drawNow.insert(std::string("swap:") + sw.part);
    }
    drawModel(*m, pose, world, place, o, view);
  }
}

void decoDraw(Mtx view) {
  static const bool off = [] {
    const char* e = envGet("TTYD_REMAKE_FLOWERS");
    return e != nullptr && e[0] == '0';
  }();
  if (off || sDecos.empty()) {
    return;
  }
  for (const auto& [part, d] : sDecos) {
    if (d.frame + 1 < drawFrame()) {
      continue; // (not drawn by the game lately)
    }
    const uint32_t h = rset::crc(part.c_str());
    // its colour: the GameCube flower's (its row read from the disc: flowersOf)
    const uint8_t rgb[3] = {d.colour->r, d.colour->g, d.colour->b};
    const char* base = d.kind->models[(h >> 4) % 4];
    char path[160];
    std::snprintf(path, sizeof(path), "%s#%02X%02X%02XF", base, rgb[0], rgb[1], rgb[2]);
    const std::string area = sRoomName.substr(0, sRoomName.find('_'));
    const std::string tex = std::string(base) + ";graphics/textures/common/" + area + ";graphics/textures/common/default";
    Model* m = modelFor(path, tex.c_str(), true);
    if (m == nullptr) {
      continue;
    }
    static Pose pose;
    static std::vector<std::array<float, 12>> world;
    float fr = 0;
    const Anim* idle = idleAnim(*m, fr);
    poseEval(*m, idle, fr, pose, world);
    // the tuft's foot: its bounds' bottom middle
    const Vec mc = {(m->bbMin[0] + m->bbMax[0]) * 0.5f, m->bbMin[1], (m->bbMin[2] + m->bbMax[2]) * 0.5f};
    Mtx place, t;
    PSMTXTrans(place, d.pos[0], d.pos[1], d.pos[2]);
    PSMTXRotRad(t, 'y', float(h >> 8 & 0xFFFF) / 65535.0f * 6.2831853f);
    PSMTXConcat(place, t, place);
    const float k = roomScale() * d.kind->scale;
    PSMTXScale(t, k, k, k);
    PSMTXConcat(place, t, place);
    PSMTXTrans(t, -mc.x, -mc.y, -mc.z);
    PSMTXConcat(place, t, place);
    DrawOpts o;
    o.lit = !envOn("TTYD_REMAKE_UNLIT");
    o.cull = true;
    o.object = true;
    o.post = sRoomTint;
    drawModel(*m, pose, world, place, o, view);
  }
}
