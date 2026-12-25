// (included by remake_3d_chardraw.inc, before its C entry points) A fighter's status looks on the remake's models
// (port/remake_unit_look.h): grey, his pictures without their colour, copies made the way the Wardrobe's are; Charge, a
// rainbow shine laid over him once he is drawn. The looks are ours. With none on, the draw is drawModel's alone.
#include "port/remake_unit_look.h"
#include "port/remake_unit_look_math.h"

namespace {

unsigned sLookBits = 0; // (of the draw being made)
float sLookT = 0.0f;
constexpr const char* kGreyKey = "|grey"; // (after the colours' own key: Model::tinted; tinted() knows it)

// level 0 of a picture as it is drawn, whatever it is kept as
bool lookPixels(Model& m, const std::string& name, const Tex* t, hd::Image& im) {
  std::unique_ptr<Tex> unpacked;
  if (t->packed) {
    const rtex::Bntx* fb = nullptr;
    const rtex::Texture* ft = nullptr;
    std::string fname;
    if (!findTex(m, name, fb, ft, fname)) {
      return false;
    }
    unpacked = std::make_unique<Tex>();
    decodeInto(m.keyed, m.key, *fb, *ft, fname, name, *unpacked, false, true);
    if (!unpacked->ok) {
      return false;
    }
    t = unpacked.get();
  }
  const int w = t->w, h = t->h;
  if (w <= 0 || h <= 0 || t->gx.size() < size_t(w) * size_t(h) * 4 || (!t->linear && ((w % 4) != 0 || (h % 4) != 0))) {
    return false;
  }
  im.resize(w, h);
  if (t->linear) {
    std::memcpy(im.px.data(), t->gx.data(), size_t(w) * size_t(h) * 4);
    return true;
  }
  const uint8_t* tile = t->gx.data();
  for (int by = 0; by < h; by += 4) {
    for (int bx = 0; bx < w; bx += 4, tile += 64) {
      for (int i = 0; i < 16; i++) {
        uint8_t* px = im.at(bx + (i & 3), by + (i >> 2));
        px[0] = tile[i * 2 + 1];
        px[1] = tile[32 + i * 2];
        px[2] = tile[32 + i * 2 + 1];
        px[3] = tile[i * 2];
      }
    }
  }
  return true;
}

std::unique_ptr<Tex> lookPicture(hd::Image&& im, const Tex* like, bool wrap) {
  auto t = std::make_unique<Tex>();
  t->w = im.w;
  t->h = im.h;
  t->linear = true;
  if (like != nullptr) {
    t->flat = like->flat;
    t->blackRamp = like->blackRamp;
    t->blackMask = like->blackMask;
    t->srgb = like->srgb;
    t->mip = like->mip && pow2(im.w) && pow2(im.h);
  }
  for (hd::Image lv = std::move(im);; lv = halfImage(lv)) {
    t->gx.insert(t->gx.end(), lv.px.begin(), lv.px.end());
    t->levels++;
    if (!t->mip || (lv.w == 1 && lv.h == 1)) {
      break;
    }
  }
  t->ok = true;
  finishTex(*t, wrap);
  return t;
}

// the pictures this pose shows, in the colours it wears (own: their key), as grey copies: all of them, or (ahead)
// the first one still missing. false: one can't be read
bool lookGrey(Model& m, const Pose& p, const std::string& own, bool ahead) {
  const std::string key = own + kGreyKey;
  for (const Shape& s : m.shapes) {
    if (s.idx.empty() || size_t(s.bone) >= p.vis.size() || !p.vis[size_t(s.bone)] || size_t(s.mat) >= m.mats.size() ||
        m.mats[size_t(s.mat)].cover) {
      continue;
    }
    const std::string name = shapeTexName(m, p, s);
    if (name.empty()) {
      continue;
    }
    if (auto k = m.tinted.find(key); k != m.tinted.end() && k->second.tex.count(name) != 0) {
      continue;
    }
    Tex* t = texture(m, name);
    if (t == nullptr) {
      continue; // (not drawn either)
    }
    t = tinted(m, name, t); // (sTintKey: his own colours; nothing with none)
    hd::Image im;
    if (!lookPixels(m, name, t, im)) {
      return false;
    }
    for (size_t i = 0; i + 3 < im.px.size(); i += 4) {
      im.px[i] = im.px[i + 1] = im.px[i + 2] = rulGrey(im.px[i], im.px[i + 1], im.px[i + 2]);
    }
    auto made = lookPicture(std::move(im), t, m.wrap);
    Model::Tinted& set = m.tinted[key];
    set.lastUse = ++sTintUse;
    set.tex[name] = std::move(made);
    if (ahead) {
      break;
    }
  }
  if (auto k = m.tinted.find(key); k != m.tinted.end()) {
    k->second.lastUse = ++sTintUse;
  }
  return true;
}

// the grey copies of every model, let go when a fight ends
void lookForget() {
  bool synced = false;
  for (auto& [path, m] : sModels) {
    for (auto it = m->tinted.begin(); it != m->tinted.end();) {
      const std::string& k = it->first;
      const size_t n = std::strlen(kGreyKey);
      if (k.size() < n || k.compare(k.size() - n, n, kGreyKey) != 0) {
        ++it;
        continue;
      }
      if (!synced) {
        AuroraGXSync(); // (Aurora's thread reads the texels as it goes)
        synced = true;
      }
      for (const auto& [name, tex] : it->second.tex) {
        if (tex) {
          emblemForget(tex->gx.data());
        }
      }
      it = m->tinted.erase(it);
    }
  }
}

// Charge: the drawn cards once more, their own alpha, a strip of soft rainbow running up across them, added. Over what
// is drawn by a hair, no depth written; an eye's card leaves it to the card it lies on
void lookShine(Model& m, const Pose& p, const std::vector<std::array<float, 12>>& world, Mtx place, const DrawOpts& o,
               Mtx view) {
  static std::unique_ptr<Tex> strip;
  if (!strip) {
    hd::Image im;
    im.resize(64, 4);
    for (int x = 0; x < im.w; x++) {
      float c[3];
      rulShine((float(x) + 0.5f) / float(im.w), c);
      for (int y = 0; y < im.h; y++) {
        uint8_t* px = im.at(x, y);
        for (int k = 0; k < 3; k++) {
          px[k] = uint8_t(c[k] * 255.0f + 0.5f);
        }
        px[3] = 0xFF;
      }
    }
    strip = lookPicture(std::move(im), nullptr, true);
  }
  constexpr float kPeriod = 90.0f; // (ours: a band passes every second and a half; one and a half heights apart)
  const float height = std::fmax(m.maxY - std::fmin(m.minY, 0.0f), 0.01f);
  const float per = 1.0f / (1.5f * height);
  // kept two frames, as drawModel's own posed vertices: Aurora reads an array by its address
  static std::vector<std::vector<float>> arena[2];
  static unsigned arenaFrame = ~0u;
  if (arenaFrame != sStatFrame) {
    arenaFrame = sStatFrame;
    arena[sStatFrame & 1].clear();
  }
  lightMarkEnd();
  GXSetNumChans(1);
  GXSetChanMatColor(GX_COLOR0A0, GXColor{0xFF, 0xFF, 0xFF, o.tint.a});
  GXSetChanCtrl(GX_COLOR0, GX_FALSE, GX_SRC_REG, GX_SRC_REG, GX_LIGHT_NULL, GX_DF_NONE, GX_AF_NONE);
  GXSetChanCtrl(GX_ALPHA0, GX_FALSE, GX_SRC_REG, GX_SRC_REG, GX_LIGHT_NULL, GX_DF_NONE, GX_AF_NONE);
  GXSetNumTexGens(2);
  GXSetTexCoordGen(GX_TEXCOORD0, GX_TG_MTX2x4, GX_TG_TEX0, GX_IDENTITY);
  GXSetTexCoordGen(GX_TEXCOORD1, GX_TG_MTX2x4, GX_TG_POS, GX_TEXMTX0);
  GXSetNumIndStages(0);
  GXSetNumTevStages(2);
  for (const GXTevStageID st : {GX_TEVSTAGE0, GX_TEVSTAGE1}) {
    GXSetTevDirect(st);
    GXSetTevSwapMode(st, GX_TEV_SWAP0, GX_TEV_SWAP0);
    GXSetTevColorOp(st, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
    GXSetTevAlphaOp(st, GX_TEV_ADD, GX_TB_ZERO, GX_CS_SCALE_1, GX_TRUE, GX_TEVPREV);
  }
  GXSetTevOrder(GX_TEVSTAGE0, GX_TEXCOORD0, GX_TEXMAP0, GX_COLOR0A0);
  GXSetTevColorIn(GX_TEVSTAGE0, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO);
  GXSetTevAlphaIn(GX_TEVSTAGE0, GX_CA_ZERO, GX_CA_TEXA, GX_CA_RASA, GX_CA_ZERO);
  GXSetTevOrder(GX_TEVSTAGE1, GX_TEXCOORD1, GX_TEXMAP1, GX_COLOR_NULL);
  GXSetTevColorIn(GX_TEVSTAGE1, GX_CC_ZERO, GX_CC_ZERO, GX_CC_ZERO, GX_CC_TEXC);
  GXSetTevAlphaIn(GX_TEVSTAGE1, GX_CA_ZERO, GX_CA_ZERO, GX_CA_ZERO, GX_CA_APREV);
  GXLoadTexObj(&strip->obj, GX_TEXMAP1);
  GXSetCurrentMtx(GX_PNMTX0);
  static const bool noSkin = envOn("TTYD_REMAKE_NOSKIN");
  for (Shape& s : m.shapes) {
    if (s.idx.empty() || size_t(s.bone) >= world.size() || size_t(s.bone) >= p.vis.size() || !p.vis[size_t(s.bone)] ||
        size_t(s.mat) >= m.mats.size() || s.uv.empty()) {
      continue;
    }
    const Material& mt = m.mats[size_t(s.mat)];
    if (mt.helper || mt.noDraw || mt.cover || mt.groundShadow || mt.paperEye || mt.cls.kind != rmc::Kind::Surface ||
        (mt.blend != kOpaque && o.soft)) {
      continue;
    }
    const std::string& name = shapeTexName(m, p, s);
    Tex* t = name.empty() ? nullptr : texture(m, name);
    if (t == nullptr) {
      continue;
    }
    const float* pos = s.pos.data();
    Mtx toModel;
    if (!s.bi.empty() && !noSkin && !m.invBind.empty()) {
      arena[sStatFrame & 1].emplace_back();
      std::vector<float>& out = arena[sStatFrame & 1].back();
      skinPosed(m, s, world, out);
      pos = out.data();
      PSMTXIdentity(toModel);
    } else {
      std::memcpy(toModel, world[size_t(s.bone)].data(), sizeof(Mtx));
    }
    Mtx mv, uv = {};
    PSMTXConcat(place, toModel, mv);
    PSMTXConcat(view, mv, mv);
    mv[2][3] += 0.05f; // (toward the eye: a quarter of the least step between two of his cards)
    for (int c = 0; c < 4; c++) {
      uv[0][c] = (toModel[1][c] + 0.4f * toModel[0][c]) * per; // (leaning a little)
    }
    uv[0][3] -= std::fmod(sLookT, kPeriod) / kPeriod;
    uv[1][3] = 0.5f;
    gxBlend(o, mt); // (cut where his own draw is)
    GXSetZMode(GX_TRUE, GX_LEQUAL, GX_FALSE);
    GXSetBlendMode(GX_BM_BLEND, GX_BL_SRCALPHA, GX_BL_ONE, GX_LO_CLEAR);
    GXLoadTexObj(&t->obj, GX_TEXMAP0);
    GXLoadPosMtxImm(mv, GX_PNMTX0);
    GXLoadTexMtxImm(uv, GX_TEXMTX0, GX_MTX2x4);
    GXSetArray(GX_VA_POS, pos, u32(s.pos.size() * 4), 12, true);
    GXSetArray(GX_VA_TEX0, s.uv.data(), u32(s.uv.size() * 4), 8, true);
    if (s.castSize == 0) {
      buildDl(s, 0, s.castBuf, s.castOff, s.castSize);
    }
    setDesc(0);
    GXCallDisplayList(s.castBuf.data() + s.castOff, s.castSize);
  }
  GXSetNumTexGens(1);
  GXSetNumTevStages(1);
  GXSetCullMode(GX_CULL_NONE);
}

void lookDraw(Model& m, const Pose& p, const std::vector<std::array<float, 12>>& world, Mtx place, const DrawOpts& o,
              Mtx view) {
  if (sLookBits == 0 || !o.paper || o.capture || view == nullptr) {
    drawModel(m, p, world, place, o, view);
    return;
  }
  const std::string own = sTintKey;
  const bool toad = sToadKeyed;
  bool grey = (sLookBits & PORT_LOOK_GREY) != 0;
  if (grey || (sLookBits & PORT_LOOK_SOON) != 0) {
    grey = lookGrey(m, p, own, !grey) && grey;
  }
  if (grey) {
    sTintKey = own + kGreyKey;
    sToadKeyed = false;
  }
  drawModel(m, p, world, place, o, view);
  sTintKey = own;
  sToadKeyed = toad;
  if ((sLookBits & PORT_LOOK_SHINE) != 0) {
    lookShine(m, p, world, place, o, view);
  }
}

} // namespace

extern "C" void portRemake3dUnitLook(unsigned bits, float t) {
  sLookBits = bits & (PORT_LOOK_SHINE | PORT_LOOK_GREY | PORT_LOOK_SOON);
  sLookT = t;
}
