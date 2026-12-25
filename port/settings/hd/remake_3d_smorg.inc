// Smorg's swarm drawn as the remake's figures (included by remake_3d.cpp at file scope, after the battle stages and the
// level of detail; port/remake_swarm.h). Up to a thousand small paper figures of a few cards each, showing a few dozen
// poses between them: each pose is worked out once a draw, its cards set down at all its places into one vertex array a
// card and picture, and drawn in a dozen calls. Cut out by alpha with depth, nothing sorted.
#include "port/remake_swarm.h"
#include "port/remake_swarm_math.h"

namespace {

struct SwarmPart { // a card of a pose: its corners in the model's space, and the batch it goes into
  std::vector<float> pos;
  int batch = -1;
};
struct SwarmFigure { // a line of the list as it's drawn now
  const CharRow* c = nullptr;
  Model* m = nullptr;
  const Anim* a = nullptr;
  float f = 0.0f, k = 1.0f;
  int shown = 0; // (how many stand in it)
  std::vector<SwarmPart> parts;
};
struct SwarmBatch {
  const Shape* s = nullptr;
  const Material* mt = nullptr;
  Tex* t = nullptr;
  std::vector<float>* pos = nullptr;
  int n = 0; // (figures in it)
  std::vector<float>* uv = nullptr; // set: not whole cards but what the stage's edge leaves of them, corner by corner
};

// the list's lines as our characters and clips; false: the sprites (why says the reason)
bool swarmFigures(const RemakeSwarmPic* pics, int nPics, std::vector<SwarmFigure>& out, std::string& why) {
  static const int want = [] {
    const char* e = envGet("TTYD_REMAKE_SMORG");
    return e == nullptr || e[0] == '\0' ? 1 : std::atoi(e);
  }();
  if (want == 0) {
    why = "off ($TTYD_REMAKE_SMORG=0)";
    return false;
  }
  if (want != 2 && rperf::phoneRows() && rperf::tier() >= 2) {
    why = "a phone on the Light tier";
    return false;
  }
  if (!modelsOn()) {
    why = "Remake characters off";
    return false;
  }
  out.assign(size_t(nPics), SwarmFigure());
  for (int i = 0; i < nPics;) {
    int end = i + 1; // (one animation's pictures stand together in the list)
    while (end < nPics && std::strcmp(pics[end].file, pics[i].file) == 0 && std::strcmp(pics[end].anim, pics[i].anim) == 0) {
      end++;
    }
    const CharRow* c = charRow(pics[i].file, pics[i].anim);
    if (c == nullptr || (c->flags & kPaper) == 0 || !lookPartOn(*c)) {
      why = std::string("no remake character for ") + pics[i].file;
      return false;
    }
    Model* m = rowModel(*c, false);
    if (m == nullptr) {
      why = std::string("no remake model for ") + pics[i].file;
      return false;
    }
    const char* how = "";
    const Anim* a = pickAnim(*m, *c, pics[i].anim, &how);
    if (a == nullptr) {
      why = std::string("no clip for ") + pics[i].file + " " + pics[i].anim;
      return false;
    }
    // (whole characters all: the one size they share, uniformSize, at twice their files' as every draw of one is)
    constexpr float k = 2.0f * 5.0f;
    for (int q = i; q < end; q++) {
      SwarmFigure& f = out[size_t(q)];
      f.c = c;
      f.m = m;
      f.a = a;
      f.k = k;
      f.f = rswFrame(pics[q].frame, pics[i].frame, pics[end - 1].frame, end - i, a->frames, a->loop ? 1 : 0);
    }
    i = end;
  }
  return true;
}

bool swarmShape(const SwarmFigure& f, const Pose& p, const Shape& s, size_t bones) {
  if (s.idx.empty() || s.uv.empty() || size_t(s.bone) >= bones || size_t(s.bone) >= p.vis.size() ||
      !p.vis[size_t(s.bone)] || size_t(s.mat) >= f.m->mats.size()) {
    return false;
  }
  const Material& mt = f.m->mats[size_t(s.mat)];
  return !mt.helper && !mt.noDraw && !mt.cover && !mt.groundShadow && mt.cls.kind == rmc::Kind::Surface;
}

} // namespace

// the crowd as one caster of the fighters' paper shadows: every figure's cards into one map. They are handed over
// kCrowd figures at a time over index and UV lists that never change (a run's last figure repeated to fill it), so
// nothing but the points is sent again as figures come and go
constexpr size_t kCrowd = 32;
struct CrowdLists {
  std::vector<uint32_t> idx;
  std::vector<float> uv;
};
const CrowdLists* crowdLists(const Shape& s) {
  static std::map<const Shape*, std::shared_ptr<CrowdLists>> held;
  static std::vector<std::shared_ptr<CrowdLists>> old; // (kept: the renderer knows a mesh by its lists' addresses)
  std::shared_ptr<CrowdLists>& c = held[&s];
  const size_t nv = s.pos.size() / 3;
  if (c && c->idx.size() == s.idx.size() * kCrowd && c->uv.size() == s.uv.size() * kCrowd &&
      std::equal(s.idx.begin(), s.idx.end(), c->idx.begin()) && std::equal(s.uv.begin(), s.uv.end(), c->uv.begin())) {
    return c.get();
  }
  if (c) {
    old.push_back(std::move(c));
  }
  c = std::make_shared<CrowdLists>();
  for (size_t g = 0; g < kCrowd; g++) {
    for (const uint32_t i : s.idx) {
      c->idx.push_back(uint32_t(g * nv + i));
    }
    c->uv.insert(c->uv.end(), s.uv.begin(), s.uv.end());
  }
  return c.get();
}
void swarmCast(const std::vector<SwarmBatch>& batches, const Vec& mid, float (*view)[4]) {
  if (!sInBattle || !fightRoom()) {
    return;
  }
  Mtx at = {{1.0f, 0.0f, 0.0f, mid.x}, {0.0f, 1.0f, 0.0f, mid.y}, {0.0f, 0.0f, 1.0f, mid.z}};
  fightCaster(PORT_REMAKE_FIGHTER_CROWD, true, 1.0f, at, view);
  if (!sPaperNow.can) {
    return;
  }
  const int id = rdef::paperCaster(sPaperNow.c);
  sPaperNow.can = false;
  std::vector<float> pos;
  for (const SwarmBatch& b : batches) {
    const size_t nv = b.s->pos.size() / 3;
    if (b.n == 0 || b.uv != nullptr || b.mt->paperEye || nv == 0 || b.s->uv.size() != nv * 2) { // (an eye lies on its card; a cut card is in the list whole, below)
      continue;
    }
    const CrowdLists& lists = *crowdLists(*b.s);
    rdef::Item it;
    it.castOnly = true;
    it.paperId = id;
    it.a0 = deferredTex(b.t, nullptr);
    it.alphaTest = it.a0 != 0;
    it.alphaRef = b.mt->paperRef;
    std::memcpy(it.mv, view, sizeof it.mv);
    for (size_t g = 0; g < size_t(b.n); g += kCrowd) {
      const size_t n = std::min(kCrowd, size_t(b.n) - g), one = nv * 3;
      const float* from = b.pos->data() + g * one;
      pos.assign(from, from + n * one);
      for (size_t k = n; k < kCrowd; k++) {
        pos.insert(pos.end(), from + (n - 1) * one, from + n * one);
      }
      rdef::MeshDesc md;
      md.key = &lists;
      md.pos = pos.data();
      md.uv[0] = lists.uv.data();
      md.nv = nv * kCrowd;
      md.idx = lists.idx.data();
      md.ni = lists.idx.size();
      rdef::offer(md, true, it);
    }
  }
}
// the stage's edge in the world: its floor, and its front (both stages': the note at the top of remake_3d_stage.inc)
// (kSwarmNear: from here to the front it is a leg over the edge, farther back the body's root under the stage)
constexpr float kSwarmFloor = 0.0f, kSwarmFront = 100.0f, kSwarmNear = 70.0f;

extern "C" int portRemake3dSwarm(const RemakeSwarmPic* pics, int nPics, const RemakeSwarmOne* ones, int n,
                                 float (*view)[4], int offscreen) {
  static std::vector<SwarmFigure> figs;
  static std::string told;
  std::string why;
  if (pics == nullptr || nPics <= 0) {
    return 0;
  }
  if (!swarmFigures(pics, nPics, figs, why)) {
    if (told != why) {
      told = why;
      RLOG("swarm: the GameCube's sprites, %s", why.c_str());
    }
    return 0;
  }
  const auto t0 = std::chrono::steady_clock::now();
  if (view != nullptr) {
    for (int i = 0; i < n; i++) {
      figs[size_t(ones[i].pic)].shown++;
    }
  }
  // the vertex arrays, kept two frames: Aurora reads an array by its address (as drawModel's posed ones). Their memory
  // is used again
  struct Pool {
    std::vector<std::unique_ptr<std::vector<float>>> v;
    size_t used = 0;
  };
  static Pool pools[2];
  static unsigned poolFrame = ~0u;
  Pool& pool = pools[sStatFrame & 1];
  if (poolFrame != sStatFrame) {
    poolFrame = sStatFrame;
    pool.used = 0;
  }
  std::vector<SwarmBatch> batches;
  std::vector<SwarmBatch> cutWhole; // the cards the stage's edge cuts, whole, for the shadow alone
  auto batchFor = [&](const Shape& s, const Material& mt, Tex* t) {
    const size_t nv = s.pos.size() / 3;
    for (size_t i = batches.size(); i-- > 0;) {
      const SwarmBatch& b = batches[i];
      if (b.s == &s && b.t == t && b.uv == nullptr) {
        if (size_t(b.n + 1) * nv <= 0xFFFF) {
          return int(i);
        }
        break; // (as many as an index reaches: another)
      }
    }
    if (pool.used == pool.v.size()) {
      pool.v.push_back(std::make_unique<std::vector<float>>());
    }
    SwarmBatch b;
    b.s = &s;
    b.mt = &mt;
    b.t = t;
    b.pos = pool.v[pool.used++].get();
    b.pos->clear();
    batches.push_back(b);
    return int(batches.size()) - 1;
  };
  auto cutFor = [&](const Shape& s, const Material& mt, Tex* t) -> SwarmBatch& { // (a few dozen figures' at most)
    for (SwarmBatch& b : batches) {
      if (b.t == t && b.mt == &mt && b.uv != nullptr && b.pos->size() / 3 + 6 <= 65532) {
        return b;
      }
    }
    while (pool.v.size() < pool.used + 2) {
      pool.v.push_back(std::make_unique<std::vector<float>>());
    }
    SwarmBatch b;
    b.s = &s;
    b.mt = &mt;
    b.t = t;
    b.pos = pool.v[pool.used++].get();
    b.uv = pool.v[pool.used++].get();
    b.pos->clear();
    b.uv->clear();
    batches.push_back(b);
    return batches.back();
  };
  static const bool edgeOff = envOff("TTYD_REMAKE_SMORG_EDGE");
  const bool edge = !edgeOff && !offscreen && portRemake3dStageShown() != 0;
  int cut = 0, bent = 0;
  static Pose p; // (scratch)
  static std::vector<std::array<float, 12>> world;
  size_t poses = 0;
  for (SwarmFigure& f : figs) {
    if (view != nullptr && f.shown == 0) {
      continue;
    }
    poses++;
    poseEval(*f.m, f.a, f.f, p, world);
    visInherit(*f.m, p);
    f.parts.assign(f.m->shapes.size(), SwarmPart());
    for (size_t i = 0; i < f.m->shapes.size(); i++) {
      Shape& s = f.m->shapes[i];
      if (!swarmShape(f, p, s, world.size())) {
        continue;
      }
      const std::string& name = shapeTexName(*f.m, p, s);
      Tex* t = name.empty() ? nullptr : texture(*f.m, name); // (made drawable here when read ahead)
      if (t == nullptr || view == nullptr) {
        continue;
      }
      std::vector<float>& pos = f.parts[i].pos;
      if (!s.bi.empty() && !f.m->invBind.empty()) {
        skinPosed(*f.m, s, world, pos);
      } else {
        const auto& w = world[size_t(s.bone)];
        pos.resize(s.pos.size());
        for (size_t v = 0; v + 2 < s.pos.size(); v += 3) {
          for (size_t r = 0; r < 3; r++) {
            pos[v + r] = w[r * 4] * s.pos[v] + w[r * 4 + 1] * s.pos[v + 1] + w[r * 4 + 2] * s.pos[v + 2] + w[r * 4 + 3];
          }
        }
      }
      for (float& q : pos) {
        q *= f.k;
      }
      f.parts[i].batch = batchFor(s, f.m->mats[size_t(s.mat)], t);
    }
  }
  if (view == nullptr) {
    RLOG("swarm: %d pictures read ahead (%.1f ms)", nPics,
         std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count());
    return 1;
  }
  Vec mid = {0.0f, 0.0f, 0.0f};
  for (int i = 0; i < n; i++) {
    const float(*at)[4] = ones[i].at;
    SwarmFigure& f = figs[size_t(ones[i].pic)];
    mid.x += at[0][3] / float(n);
    mid.y += at[1][3] / float(n);
    mid.z += at[2][3] / float(n);
    const float out = edge ? rswOut(at[1][3], at[2][3], kSwarmFloor, kSwarmNear) : 0.0f;
    bent += out > 0.0f;
    for (size_t k = 0; k < f.parts.size(); k++) {
      SwarmPart& part = f.parts[k];
      if (part.batch < 0) {
        continue;
      }
      if (size_t(batches[size_t(part.batch)].n + 1) * (part.pos.size() / 3) > 0xFFFF) {
        part.batch = batchFor(f.m->shapes[k], *batches[size_t(part.batch)].mt, batches[size_t(part.batch)].t);
      }
      SwarmBatch& b = batches[size_t(part.batch)];
      const size_t base = b.pos->size();
      b.pos->resize(base + part.pos.size());
      float* o = b.pos->data() + base;
      const float* q = part.pos.data();
      for (size_t v = 0; v + 2 < part.pos.size(); v += 3) {
        for (size_t r = 0; r < 3; r++) {
          o[v + r] = at[r][0] * q[v] + at[r][1] * q[v + 1] + at[r][2] * q[v + 2] + at[r][3];
        }
        if (out > 0.0f) {
          o[v + 2] = rswDepth(o[v + 2], out, kSwarmNear, kSwarmFront);
        }
      }
      const Shape& s = f.m->shapes[k];
      const size_t nv = part.pos.size() / 3;
      bool low = false;
      for (size_t v = 0; edge && v < nv && !low; v++) {
        low = o[v * 3 + 1] < kSwarmFloor && o[v * 3 + 2] < kSwarmFront;
      }
      if (!low) {
        b.n++;
        continue;
      }
      // over the stage's edge: this one triangle by triangle, out of the whole ones
      cut++;
      static std::vector<float> placed;
      placed.assign(o, o + nv * 3);
      const Material& mt = *b.mt;
      Tex* t = b.t;
      b.pos->resize(base);
      if (sInBattle && fightRoom()) {
        size_t w = 0;
        while (w < cutWhole.size() && (cutWhole[w].s != &s || cutWhole[w].t != t)) {
          w++;
        }
        if (w == cutWhole.size()) {
          if (pool.used == pool.v.size()) {
            pool.v.push_back(std::make_unique<std::vector<float>>());
          }
          SwarmBatch c;
          c.s = &s;
          c.mt = &mt;
          c.t = t;
          c.pos = pool.v[pool.used++].get();
          c.pos->clear();
          cutWhole.push_back(c);
        }
        cutWhole[w].pos->insert(cutWhole[w].pos->end(), placed.begin(), placed.end());
        cutWhole[w].n++;
      }
      SwarmBatch& c = cutFor(s, mt, t); // (b may be gone)
      for (size_t q3 = 0; q3 + 2 < s.idx.size(); q3 += 3) {
        float tri[3][3], st[3][2], out[6][5];
        for (size_t q = 0; q < 3; q++) {
          const size_t v = s.idx[q3 + q];
          std::copy_n(&placed[v * 3], 3, tri[q]);
          std::copy_n(&s.uv[v * 2], 2, st[q]);
        }
        const int how = rswUnder(tri, kSwarmFloor, kSwarmFront);
        int nt = how == 2 ? rswOver(tri, st, kSwarmFloor, out) : how == 0 ? 1 : 0;
        for (int q = 0; q < nt * 3; q++) {
          const float* w = how == 2 ? out[q] : tri[q];
          const float* u = how == 2 ? out[q] + 3 : st[q];
          c.pos->insert(c.pos->end(), w, w + 3);
          c.uv->insert(c.uv->end(), u, u + 2);
        }
      }
      c.n = c.pos->empty() ? 0 : 1;
    }
  }
  // the room's or the stage's light where the swarm's middle is, one for all of it (a character's rule: drawModel)
  DrawOpts o;
  o.paper = true;
  o.character = true;
  bool twice = false;
  if (n > 0 && !offscreen && giGains()[1] > 0.0f) {
    GXColor c;
    float ext[3];
    if (charColorAt(mid, c, ext)) {
      twice = true; // (the light up to 2: half of it here, doubled below)
      o.tint = GXColor{u8(std::clamp(ext[0] * 127.5f, 0.0f, 255.0f)), u8(std::clamp(ext[1] * 127.5f, 0.0f, 255.0f)),
                       u8(std::clamp(ext[2] * 127.5f, 0.0f, 255.0f)), 0xFF};
    }
  }
  lightMarkEnd();
  GXSetFog(GX_FOG_NONE, 0.0f, 0.0f, 0.0f, 0.0f, GXColor{0xFF, 0xFF, 0xFF, 0xFF}); // (as the sprites)
  gxCommon(o, view);
  gxChannel(o, false, false);
  if (twice) {
    GXSetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_2, GX_TRUE, GX_TEVPREV);
  }
  setDesc(0);
  GXLoadPosMtxImm(view, GX_PNMTX0);
  size_t draws = 0;
  for (int eyes = 0; eyes < 2; eyes++) { // (an eye lies over its card and writes no depth: after every card)
    for (const SwarmBatch& b : batches) {
      if (b.n == 0 || (b.mt->paperEye ? 1 : 0) != eyes) {
        continue;
      }
      gxBlend(o, *b.mt);
      if (offscreen) {
        GXSetBlendMode(GX_BM_NONE, GX_BL_ONE, GX_BL_ZERO, GX_LO_CLEAR); // (its alpha is read back: whole or none)
        GXSetAlphaCompare(GX_GEQUAL, 0x80, GX_AOP_AND, GX_ALWAYS, 0);
      }
      GXLoadTexObj(&b.t->obj, GX_TEXMAP0);
      GXSetArray(GX_VA_POS, b.pos->data(), u32(b.pos->size() * 4), 12, true);
      const std::vector<float>& uv = b.uv != nullptr ? *b.uv : b.s->uv;
      GXSetArray(GX_VA_TEX0, uv.data(), u32(uv.size() * 4), 8, true);
      if (b.uv != nullptr) {
        const u16 nc = u16(b.pos->size() / 3);
        GXBegin(GX_TRIANGLES, GX_VTXFMT7, nc);
        for (u16 k = 0; k < nc; k++) {
          GXPosition1x16(k);
          GXTexCoord1x16(k);
        }
        GXEnd();
        draws++;
        continue;
      }
      const size_t ni = b.s->idx.size() / 3 * 3, nv = b.s->pos.size() / 3;
      const size_t per = ni > 0 ? 65532 / ni : 0; // (figures a call)
      for (size_t at = 0; at < size_t(b.n) && per > 0; at += per) {
        const size_t end = std::min(size_t(b.n), at + per);
        GXBegin(GX_TRIANGLES, GX_VTXFMT7, u16((end - at) * ni));
        for (size_t g = at; g < end; g++) {
          for (size_t k = 0; k < ni; k++) {
            GXPosition1x16(u16(g * nv + b.s->idx[k]));
            GXTexCoord1x16(u16(b.s->idx[k]));
          }
        }
        GXEnd();
        draws++;
      }
    }
  }
  if (!offscreen) {
    batches.insert(batches.end(), cutWhole.begin(), cutWhole.end());
    swarmCast(batches, mid, view); // (its shadow, one for all of it: the fighters' paper shadows)
  }
  GXSetTevColorOp(GX_TEVSTAGE0, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
  GXSetNumTevStages(1);
  GXSetCullMode(GX_CULL_NONE);
  const double us = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - t0).count();
  sModelAcc += us;
  if (told != "drawn") {
    told = "drawn";
    RLOG("swarm: %d of the remake's figures, %zu poses, %zu draws, %.2f ms, k %.2f", n, poses, draws, us / 1000.0,
         double(figs[0].k));
  }
  static const bool perf = envOn("TTYD_REMAKE_SMORG_LOG"); // (tests: its cost, every five seconds)
  static bool toldBent = false;
  if (bent > 0 && !toldBent) {
    toldBent = true;
    RLOG("swarm: %d figures round the stage's edge, %d cards under the stage cut", bent, cut);
  }
  static double sum = 0.0;
  static int count = 0;
  sum += us;
  if (++count == 300) {
    if (perf) {
      for (int i = 0; i < n; i++) { // (where the legs meet the stage's edge)
        const float(*at)[4] = ones[i].at;
        if (at[1][3] < 20.0f) {
          RLOG("swarm low: %.0f %.0f %.0f", double(at[0][3]), double(at[1][3]), double(at[2][3]));
        }
      }
      RLOG("swarm cost: %.3f ms a draw, %d figures, %zu draws", sum / 300000.0, n, draws);
    }
    sum = 0.0;
    count = 0;
  }
  return 1;
}
