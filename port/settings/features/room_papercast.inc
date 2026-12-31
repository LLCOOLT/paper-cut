// (included by room_deferred.cpp inside namespace rdef, its anonymous namespace open, after the character passes) the
// remake look's shadows cast by the paper characters themselves, in place of the round ones: each character's own
// drawing seen from the light, in a small map of his own, laid over what the G-buffer holds behind him along the
// light. The room's values come from the player's linked copy (Light::Paper); the maths, and every number that is
// ours, port/include/port/remake_papercast_math.h.
// Four passes a picture, none when nobody casts:
//   1 the maps: every caster's shapes, the very ones drawn, into his square of one shared picture (red his cover,
//     green cover x (depth range - depth): the larger of two is the nearer to the light, so no depth target)
//   2, 3 the blur across, then down, at half the size (Lighting on Lighter: every second tap)
//   4 the receive: a box a caster where his shadow can fall, into the G-buffer's t3, which the light pass reads
//     already: w (the shadow decals' result) and z (the occlusion), the smaller kept. No new texture in the light
//     pass, no pixel touched outside the boxes
// On Lighter the 16 nearest have maps of 128 at most; the others keep the round shadow.
// The receive takes several reads along the ground one screen row covers (a low camera's rows lie far apart there, and
// single reads made steps of the outline), keeps a share of the blurred map everywhere, and lays a soft round contact
// shadow about the feet, so nobody floats whose own shadow is a sliver or starts behind his shoes. It goes as he
// leaves the ground. $TTYD_REMAKE_PAPERFEET=0: none of the three, as before
// In a battle (paperStage, paperFight below) the same maps and blur, and instead of 4:
//   the stage's depth copied before the first fighter is drawn; at the round shadows' turn a mask of what is left of
//   the light over the stage, and one draw that darkens the picture by it where the stage is still what is seen

struct PaperGpu {
  float row[3][4];  // the room to the map: x and y -1..1, z from the near plane in room units
  float side[3][4]; // the box where it can fall: half its sides across, its whole length (xyz)
  float at[4];      // the middle of its near face; w the depth range the map's green counts from
  float tile[4];    // the map in the shared picture: left, top, width, height (0..1)
  float p[4];       // strength, the share that lowers the occlusion, the box's length, 0
  float dark[4];    // the darkness fade: from, 1 / (to - from), on, 0
  float blur[4];    // the blur fade: from, 1 / (to - from) (0: a step), on, 0
  float step[4];    // a tap's step across and down, in parts of the map; the contact shadow's strength
  float foot[4];    // where he stands (the room), the contact shadow's half width
};
static_assert(sizeof(PaperGpu) == 208);
struct PaperU {
  float proj[16], invProj[16];
  float toRoom[3][4], toView[3][4];
  float viewport[4], depth[4];
  float sun[4];
  float w[16];
  float misc[4]; // the taps on one side, the middle one too; the depth of nothing; the receive's reads (0: one, as before)
};
static_assert(rpcm::kTapsMax == 16);
struct PaperFrame {
  struct One {
    aurora::gfx::Range m{};
    int x = 0, y = 0, side = 0;
    std::vector<uint32_t> draws;
  };
  std::vector<One> ones;
  aurora::gfx::Range u{}, inst{};
  int cell = 0, cols = 1, rows = 1;
  bool ccw = true;
};

// ============================================================================================== the game thread ===
struct PaperGame {
  struct Draw {
    uint32_t draw = 0;
    bool posed = false;
    float lo[3]{}, hi[3]{};
  };
  struct Caster {
    PaperCaster c;
    std::vector<Draw> draws;
    float weight = 0.0f; // 1 the paper shadow, 0 the round one
  };
  struct State {
    rpcm::Held held;
    rpcm::Swing swing; // (a light of his own)
    float weight = 0.0f;
    bool chosen = false;
    uint32_t last = 0;
    float wide = 0.0f; // (his width over the ground, following slowly)
  };
  uint32_t frame = ~0u;
  std::vector<Caster> casters;
  std::unordered_map<int, State> state;
  rpcm::Swing swing[2];
  rdm::V3 look = rdm::v3(0), eye = rdm::v3(0);
  bool seen = false;
  std::chrono::steady_clock::time_point at{};
  int cells = 0; // (the shared picture's size never shrinks in a room)
  int cell = 0;
  PaperStats stats;
};
PaperGame sPaperG;

const aurora::gfx::RenderTargetLayout& paperLayout();
extern wpipe::Cache sPaperCache;
constexpr int kPaperVariants = 7; // 0 the maps, 1 and 2 the blur, 3 and 4 the receive (its winding), 5 and 6 a battle's
constexpr int kPaperRoomVariants = 5;
extern wpipe::Cache sPaperLayCache; // (a battle's mask over the picture)

} // namespace

void paperRoomChanged() { sPaperG = PaperGame{}; }

int paperCaster(const PaperCaster& c) {
  if (!on()) {
    return 0;
  }
  if (sPaperG.frame != frameNow()) {
    sPaperG.frame = frameNow();
    sPaperG.casters.clear();
  }
  for (size_t i = 0; i < sPaperG.casters.size(); i++) {
    if (sPaperG.casters[i].c.key == c.key) {
      return int(i) + 1; // (a character in several models: one shadow)
    }
  }
  sPaperG.casters.push_back({c, {}, 0.0f});
  return int(sPaperG.casters.size());
}
const PaperStats& paperStats() { return sPaperG.stats; }

namespace {

void paperOffer(int id, uint32_t draw, bool posed, const float lo[3], const float hi[3]) {
  if (id <= 0 || size_t(id) > sPaperG.casters.size() || sPaperG.frame != frameNow()) {
    return;
  }
  PaperGame::Draw d;
  d.draw = draw;
  d.posed = posed;
  std::copy(lo, lo + 3, d.lo);
  std::copy(hi, hi + 3, d.hi);
  sPaperG.casters[size_t(id) - 1].draws.push_back(d);
}

// how much of a round shadow still shows: what its owner's paper shadow leaves of it (the two change over a moment)
float paperCircleKeep(const StencilCaster& g, const float up[3]) {
  if (!g.gc || sPaperG.frame != frameNow()) {
    return 1.0f;
  }
  const PaperGame::Caster* best = nullptr;
  float bestD = 3e38f;
  for (const PaperGame::Caster& c : sPaperG.casters) {
    const float d[3] = {g.owner[0] - c.c.at[0], g.owner[1] - c.c.at[1], g.owner[2] - c.c.at[2]};
    const float v = d[0] * up[0] + d[1] * up[1] + d[2] * up[2];
    const float h = std::sqrt(std::max(d[0] * d[0] + d[1] * d[1] + d[2] * d[2] - v * v, 0.0f));
    if (h > c.c.reach || std::fabs(v) > 40.0f) {
      continue;
    }
    const float s = h + 0.25f * std::fabs(v);
    if (s < bestD) {
      bestD = s;
      best = &c;
    }
  }
  return best == nullptr ? 1.0f : best->c.none ? 0.0f : 1.0f - best->weight;
}

// this picture's maps: who has one, each one's box and place, and the receive's values
void paperFrame(const Light& L, const AuroraSceneView& view, Packet& p) {
  using rdm::V3;
  using rdm::v3;
  PaperGame& g = sPaperG;
  g.stats.shown = 0;
  if (g.frame != frameNow() || g.casters.empty()) {
    return;
  }
  const Light::Paper& lp = L.paper;
  const auto now = std::chrono::steady_clock::now();
  const float dt = g.seen ? std::clamp(std::chrono::duration<float>(now - g.at).count(), 0.0f, 0.1f) : 0.0f;
  g.at = now;
  const float(*R)[4] = L.viewToRoomPos;
  const auto room = [&](V3 v) {
    return v3(R[0][0] * v.x + R[0][1] * v.y + R[0][2] * v.z + R[0][3],
              R[1][0] * v.x + R[1][1] * v.y + R[1][2] * v.z + R[1][3],
              R[2][0] * v.x + R[2][1] * v.y + R[2][2] * v.z + R[2][3]);
  };
  PaperU u{};
  rdm::M4 inv;
  const rdm::M4 rm = rowsOf(R);
  const bool ok = chInv4(view.proj, u.invProj) && rdm::inverse(rm, inv);
  const V3 cx = v3(R[0][0], R[1][0], R[2][0]), cy = v3(R[0][1], R[1][1], R[2][1]), cz = v3(R[0][2], R[1][2], R[2][2]);
  const float units = rdm::len(cx); // (room units in a view unit)
  // a camera cut: the shadows are at once where they belong; else they follow
  const V3 look = rdm::norm(cz * -1.0f), eye = room(v3(0));
  const bool cut = !g.seen || rdm::dot(look, g.look) < 0.94f || rdm::len(eye - g.eye) > 6.0f;
  g.look = look, g.eye = eye, g.seen = true;
  V3 toward[2];
  for (int k = 0; k < 2; k++) {
    const Light::Paper::Channel& ch = lp.ch[k];
    toward[k] = rdm::norm(v3(ch.toward[0], ch.toward[1], ch.toward[2]));
    if (ch.turn) {
      toward[k] = rpcm::turnToView(toward[k], look, ch.limit, &g.swing[k], cut ? -1.0f : dt);
    } else {
      g.swing[k].on = false;
    }
  }
  // the pipelines ready (else the round shadows stay; they are asked for behind the room's fade)
  bool ready = ok && lp.on && !sPaperCache.refused();
  {
    aurora::gfx::DrawContext dc{};
    dc.layout = paperLayout();
    for (int v = 0; v < kPaperVariants; v++) {
      if (v < 3 || (v >= kPaperRoomVariants) == lp.fight) {
        ready = sPaperCache.settled(dc, v) && ready; // (asked for each, so a battle's come together)
      }
    }
    if (lp.fight) {
      dc.layout = aurora::gfx::scene_render_target_layout();
      ready = !sPaperLayCache.refused() && sPaperLayCache.settled(dc, 0) && ready;
    }
  }
  float w[rpcm::kTapsMax];
  const int taps = rpcm::blurWeights(lp.taps, lp.spread, lp.lighter, w);
  const float step = rpcm::blurStep(lp.intensity, lp.taps) * (lp.lighter && lp.taps > 3.5f ? 2.0f : 1.0f);
  const float pad = std::min(step * float(taps - 1), 1.5f);
  const int cap = lp.lighter ? 128 : 512, cell = lp.lighter ? 256 : 512;
  const float perUnit = lp.lighter ? 24.0f : 40.0f;
  const size_t most = size_t(lp.lighter ? rpcm::kCastersLight : rpcm::kCastersMax);

  struct One {
    size_t c;
    rpcm::Axes a;
    rpcm::Box box;
    float h[2], mid[2], near, reach, depth;
    int side;
    bool square, shown;
    float dist;
    V3 foot;
    float round;
  };
  std::vector<One> all;
  static const bool feet = [] {
    const char* e = std::getenv("TTYD_REMAKE_PAPERFEET");
    return e == nullptr || e[0] != '0';
  }();
  for (size_t i = 0; i < g.casters.size(); i++) {
    PaperGame::Caster& c = g.casters[i];
    if (c.c.none || c.draws.empty()) {
      continue;
    }
    PaperGame::State& st = g.state[c.c.key];
    if (st.last == 0 || g.frame - st.last > 30) {
      st = PaperGame::State{}; // (out of sight for a while: fitted and chosen anew)
    }
    const Light::Paper::Channel& ch = lp.ch[c.c.channel & 1];
    One o{};
    o.c = i;
    V3 l = toward[c.c.channel & 1];
    if (c.c.ownLight) {
      l = rdm::norm(v3(c.c.light[0], c.c.light[1], c.c.light[2]));
      if (ch.turn) {
        l = rpcm::turnToView(l, look, ch.limit, &st.swing, cut ? -1.0f : dt);
      }
    }
    o.a = rpcm::axesOf(l);
    const V3 ax[3] = {o.a.x, o.a.y, o.a.z};
    o.square = !c.c.rect;
    float over[2][2] = {{3e38f, 3e38f}, {-3e38f, -3e38f}}; // (over the ground: least and most, x and z)
    for (const PaperGame::Draw& d : c.draws) {
      if (d.draw >= p.draws.size() || d.draw >= sG.items.size()) {
        continue;
      }
      // (the shape's own points straight into the light's axes)
      const float(*mv)[4] = sG.items[d.draw].mv;
      float m[3][4];
      for (int r = 0; r < 3; r++) {
        const float s[3] = {rdm::dot(ax[r], cx), rdm::dot(ax[r], cy), rdm::dot(ax[r], cz)};
        for (int q = 0; q < 4; q++) {
          m[r][q] = s[0] * mv[0][q] + s[1] * mv[1][q] + s[2] * mv[2][q];
        }
        m[r][3] += rdm::dot(ax[r], v3(R[0][3], R[1][3], R[2][3]));
      }
      float g2[2][4];
      for (int k = 0; k < 2; k++) {
        const float* rr = R[k * 2];
        for (int q = 0; q < 4; q++) {
          g2[k][q] = rr[0] * mv[0][q] + rr[1] * mv[1][q] + rr[2] * mv[2][q] + (q == 3 ? rr[3] : 0.0f);
        }
      }
      const auto put = [&](const float* v) {
        for (int k = 0; k < 2; k++) {
          const float at2 = g2[k][0] * v[0] + g2[k][1] * v[1] + g2[k][2] * v[2] + g2[k][3];
          over[0][k] = std::min(over[0][k], at2);
          over[1][k] = std::max(over[1][k], at2);
        }
        o.box.add(v3(m[0][0] * v[0] + m[0][1] * v[1] + m[0][2] * v[2] + m[0][3],
                     m[1][0] * v[0] + m[1][1] * v[1] + m[1][2] * v[2] + m[1][3],
                     m[2][0] * v[0] + m[2][1] * v[1] + m[2][2] * v[2] + m[2][3]));
      };
      const Draw& pd = p.draws[d.draw];
      if (d.posed && pd.dynSize != 0) {
        o.square = false;
        const size_t from = pd.dynOff / 4, to = from + pd.dynSize / 4;
        for (size_t v = from; v + 2 < to && v + 2 < p.dynVerts.size(); v += kVertFloats) {
          put(&p.dynVerts[v]); // (the pose being drawn, so a quick move never cuts its own shadow)
        }
      } else {
        for (int k = 0; k < 8; k++) {
          const float v[3] = {(k & 1) ? d.hi[0] : d.lo[0], (k & 2) ? d.hi[1] : d.lo[1], (k & 4) ? d.hi[2] : d.lo[2]};
          put(v);
        }
      }
    }
    if (!o.box.any()) {
      continue;
    }
    // the contact shadow's circle: in the box, so it is never cut off
    o.foot = room(v3(c.c.at[0], c.c.at[1], c.c.at[2]));
    const float wide = std::max(over[1][0] - over[0][0], over[1][1] - over[0][1]);
    st.wide = st.last == 0 ? wide : st.wide + (wide - st.wide) * std::min(dt / rpcm::kWideFollow, 1.0f);
    o.round = feet ? rpcm::contactHalf(st.wide) : 0.0f;
    if (feet) {
      for (int k = 0; k < 4; k++) {
        o.box.add(rpcm::toLight(o.a, o.foot + v3((k & 1) ? o.round : -o.round, 0.0f, (k & 2) ? o.round : -o.round)));
      }
    }
    if (lp.fight && ch.cut) {
      o.box.hi.z = std::max(rpcm::cutFar(o.a, o.box, ch.cutAt), o.box.lo.z); // (what hangs below the stage)
    }
    o.dist = std::max(-c.c.at[2], 0.0f);
    const float hx = 0.5f * (o.box.hi.x - o.box.lo.x), hy = 0.5f * (o.box.hi.y - o.box.lo.y);
    rpcm::hold(st.held, (hx + pad) * 1.03f, (hy + pad) * 1.03f, o.square, dt);
    o.h[0] = st.held.h[0], o.h[1] = st.held.h[1];
    o.side = rpcm::sideFor(std::max(o.h[0], o.h[1]), perUnit, cap);
    const V3 own = rpcm::toLight(o.a, room(v3(c.c.at[0], c.c.at[1], c.c.at[2])));
    o.mid[0] = rpcm::snapTo(0.5f * (o.box.hi.x + o.box.lo.x), own.x, 2.0f * o.h[0] / float(o.side));
    o.mid[1] = rpcm::snapTo(0.5f * (o.box.hi.y + o.box.lo.y), own.y, 2.0f * o.h[1] / float(o.side));
    o.near = o.box.lo.z - rpcm::kNearPad;
    o.depth = o.box.hi.z - o.box.lo.z + 2.0f * rpcm::kNearPad;
    o.reach = o.depth + rpcm::reachOf({ch.darkFadeOn, ch.darkFade[0], ch.darkFade[1]});
    o.shown = l.y >= rpcm::kLeastUp;
    all.push_back(o);
  }
  // who has a map, and the change between the two kinds of shadow
  std::vector<float> dist;
  std::vector<bool> had, pick;
  for (const One& o : all) {
    dist.push_back(o.dist);
    had.push_back(g.state[g.casters[o.c].c.key].chosen);
  }
  rpcm::choose(dist, had, most, pick);
  int dropped = 0;
  for (size_t i = 0; i < all.size(); i++) {
    One& o = all[i];
    PaperGame::Caster& c = g.casters[o.c];
    PaperGame::State& st = g.state[c.c.key];
    const float want = ready && o.shown && pick[i] ? 1.0f : 0.0f;
    if (st.last == 0 || lp.fight) { // (a battle's round shadows are the game's own: the one or the other)
      st.weight = want;
    } else {
      const float s = dt / rpcm::kKindFade;
      st.weight = want > st.weight ? std::min(want, st.weight + s) : std::max(want, st.weight - s);
    }
    st.chosen = pick[i];
    st.last = std::max(g.frame, 1u);
    c.weight = st.weight;
    dropped += pick[i] ? 0 : 1;
  }
  g.stats.offered = int(all.size());
  g.stats.dropped = dropped;
  g.stats.square = g.stats.flat = 0;
  std::fill(g.stats.sides, g.stats.sides + 3, 0);
  g.stats.light[0] = toward[0].x, g.stats.light[1] = toward[0].y, g.stats.light[2] = toward[0].z;
  if (g.state.size() > 512) {
    for (auto it = g.state.begin(); it != g.state.end();) {
      it = g.frame - it->second.last > 300 ? g.state.erase(it) : std::next(it);
    }
  }
  if (!ready) {
    return;
  }
  // only those whose shadow can be on screen (its whole box outside one side of the view: none). A character out of
  // the picture whose shadow reaches into it still casts
  std::vector<One> use;
  for (const One& o : all) {
    if (!(g.casters[o.c].weight > 0.0f) || !(lp.ch[g.casters[o.c].c.channel & 1].dark * g.casters[o.c].c.mul > 0.0f)) {
      continue;
    }
    int out = 0x1F;
    for (int k = 0; k < 8; k++) {
      const V3 r = rpcm::fromLight(o.a, v3(o.mid[0] + ((k & 1) ? o.h[0] : -o.h[0]),
                                           o.mid[1] + ((k & 2) ? o.h[1] : -o.h[1]), o.near + ((k & 4) ? o.reach : 0.0f)));
      const V3 v = rdm::xformDiv(inv, r);
      const float x[4] = {v.x, v.y, v.z, 1.0f};
      float h[4];
      chMulVec4(view.proj, x, h);
      out &= (h[0] < -h[3] ? 1 : 0) | (h[0] > h[3] ? 2 : 0) | (h[1] < -h[3] ? 4 : 0) | (h[1] > h[3] ? 8 : 0) |
             (h[3] <= 0.0f ? 16 : 0);
    }
    if (out == 0) {
      use.push_back(o);
    }
  }
  if (use.empty()) {
    return;
  }
  // the maps' places, the largest first; more than the shared picture holds: every map's largest side halved
  std::vector<rpcm::Place> at;
  std::vector<int> sides;
  int cells = 0;
  for (int most1 = cap;; most1 /= 2) {
    for (One& o : use) {
      o.side = std::min(o.side, most1);
    }
    std::stable_sort(use.begin(), use.end(), [](const One& a, const One& b) { return a.side > b.side; });
    sides.clear();
    for (const One& o : use) {
      sides.push_back(o.side);
    }
    cells = rpcm::packCells(sides, cell, 1, at);
    if (cells <= 16 || most1 <= rpcm::kSideMin) {
      break;
    }
  }
  if (g.cell != cell) {
    g.cell = cell;
    g.cells = 0;
  }
  while (g.cells < cells) {
    g.cells = g.cells == 0 ? 1 : g.cells * 2;
  }
  auto f = std::make_shared<PaperFrame>();
  f->cell = cell;
  f->cols = g.cells >= 8 ? 4 : g.cells >= 2 ? 2 : 1;
  f->rows = std::max(g.cells / f->cols, 1);
  rpcm::packCells(sides, cell, f->cols, at);
  const float aw = float(cell * f->cols), ah = float(cell * f->rows);
  std::vector<PaperGpu> gpu;
  for (size_t i = 0; i < use.size(); i++) {
    const One& o = use[i];
    const PaperGame::Caster& c = g.casters[o.c];
    const Light::Paper::Channel& ch = lp.ch[c.c.channel & 1];
    PaperGpu q{};
    const V3 rx = o.a.x * (1.0f / o.h[0]), ry = o.a.y * (1.0f / o.h[1]);
    const float rows[3][4] = {{rx.x, rx.y, rx.z, -o.mid[0] / o.h[0]},
                              {ry.x, ry.y, ry.z, -o.mid[1] / o.h[1]},
                              {o.a.z.x, o.a.z.y, o.a.z.z, -o.near}};
    std::memcpy(q.row, rows, sizeof q.row);
    const V3 sd[3] = {o.a.x * o.h[0], o.a.y * o.h[1], o.a.z * o.reach};
    for (int k = 0; k < 3; k++) {
      q.side[k][0] = sd[k].x, q.side[k][1] = sd[k].y, q.side[k][2] = sd[k].z;
    }
    const V3 mid = rpcm::fromLight(o.a, v3(o.mid[0], o.mid[1], o.near));
    q.at[0] = mid.x, q.at[1] = mid.y, q.at[2] = mid.z, q.at[3] = o.depth;
    q.tile[0] = float(at[i].x) / aw, q.tile[1] = float(at[i].y) / ah;
    q.tile[2] = float(o.side) / aw, q.tile[3] = float(o.side) / ah;
    q.p[0] = rdm::sat(ch.dark / 100.0f) * rdm::sat(c.c.mul) * c.weight;
    q.p[1] = std::max(ch.share, 0.0f) / 100.0f;
    q.p[2] = o.reach;
    const float a = rdm::ddClampT0(ch.darkFade[0], ch.darkFade[1]), b = std::max(ch.darkFade[1], a + 0.001f);
    q.dark[0] = a, q.dark[1] = 1.0f / (b - a), q.dark[2] = ch.darkFadeOn ? 1.0f : 0.0f;
    const float bw = ch.blurFade[1] - ch.blurFade[0];
    q.blur[0] = ch.blurFade[0], q.blur[1] = bw > 0.0f ? 1.0f / bw : 0.0f, q.blur[2] = ch.blurFadeOn ? 1.0f : 0.0f;
    q.step[0] = step / (2.0f * o.h[0]), q.step[1] = step / (2.0f * o.h[1]);
    q.step[2] = feet ? rpcm::kContactDark * rdm::sat(c.c.mul) * c.weight : 0.0f;
    q.foot[0] = o.foot.x, q.foot[1] = o.foot.y, q.foot[2] = o.foot.z, q.foot[3] = std::max(o.round, 0.01f);
    gpu.push_back(q);
    // (view points to his map)
    const rdm::M4 vr = rowsOf(q.row) * rm;
    float m[4][4];
    std::memcpy(m, vr.m, sizeof m);
    for (int k = 0; k < 4; k++) {
      m[2][k] /= o.depth;
    }
    float cu[20];
    std::memcpy(cu, m, sizeof m);
    cu[16] = o.depth, cu[17] = cu[18] = cu[19] = 0.0f;
    PaperFrame::One one;
    one.m = aurora::gfx::push_uniform(reinterpret_cast<const uint8_t*>(cu), sizeof cu);
    one.x = at[i].x, one.y = at[i].y, one.side = o.side;
    for (const PaperGame::Draw& d : c.draws) {
      one.draws.push_back(d.draw);
    }
    if (one.m.size == 0) {
      return;
    }
    f->ones.push_back(std::move(one));
    (o.square ? g.stats.square : g.stats.flat)++;
    g.stats.sides[o.side >= 512 ? 2 : o.side >= 256 ? 1 : 0]++;
  }
  std::memcpy(u.proj, view.proj, sizeof u.proj);
  std::memcpy(u.toRoom, R, sizeof u.toRoom);
  std::memcpy(u.toView, inv.m, sizeof u.toView);
  std::memcpy(u.viewport, view.viewport, sizeof u.viewport);
  u.depth[0] = view.depthRange[0], u.depth[1] = view.depthRange[1];
  std::copy(L.sunView, L.sunView + 3, u.sun);
  std::copy(w, w + rpcm::kTapsMax, u.w);
  u.misc[0] = float(taps);
  u.misc[1] = view.reversedZ != 0 ? view.depthRange[0] : view.depthRange[1]; // (the depth of nothing)
  u.misc[2] = !feet ? 0.0f : lp.lighter ? 2.0f : 4.0f;
  f->u = aurora::gfx::push_uniform(reinterpret_cast<const uint8_t*>(&u), sizeof u);
  f->inst = aurora::gfx::push_storage(reinterpret_cast<const uint8_t*>(gpu.data()), gpu.size() * sizeof(PaperGpu));
  if (f->u.size == 0 || f->inst.size == 0) {
    return;
  }
  const float det = rdm::dot(cx, rdm::cross(cy, cz));
  f->ccw = (det > 0.0f) != (portWidescreenScaleX() < 0.0f); // (as the round shadows' volumes: room_chars.inc)
  g.stats.shown = int(use.size());
  g.stats.width = int(aw), g.stats.height = int(ah);
  g.stats.unit = units;
  p.paper = std::move(f);
}

// ============================================================================================ the render worker ===
constexpr wgpu::TextureFormat kPaperMap = wgpu::TextureFormat::RG16Float;
constexpr wgpu::TextureFormat kPaperLeft = wgpu::TextureFormat::R8Unorm; // (a battle's mask)

// the casters into their maps: the G-buffer's vertices and items, cut as the visible sheet is; the cut's edge a texel
// soft, so it doesn't crawl as he moves
constexpr const char* kPaperCastWgsl = R"(
struct Cast { m: mat4x4f, k: vec4f };
struct Item {
  mv0: vec4f, mv1: vec4f, mv2: vec4f,
  nm0: vec4f, nm1: vec4f, nm2: vec4f,
  srt0: vec4f, srt1: vec4f,
  p1v: vec4f, edge: vec4f, misc: vec4f,
  flags: vec4u,
  nmap0: vec4f, nmap1: vec4f,
};
@group(0) @binding(0) var<uniform> light: Cast;
@group(0) @binding(1) var<storage, read> items: array<Item>;
@group(1) @binding(0) var a0_t: texture_2d<f32>;
@group(1) @binding(1) var a0_s: sampler;
struct VOut {
  @builtin(position) clip: vec4f,
  @location(0) uv: vec2f,
  @location(1) @interpolate(flat) inst: u32,
};
@vertex
fn vs_paper(@location(0) pos: vec3f, @location(2) uv0: vec2f, @builtin(instance_index) inst: u32) -> VOut {
  let it = items[inst];
  let p = vec4f(pos, 1.0);
  let v = vec4f(dot(it.mv0, p), dot(it.mv1, p), dot(it.mv2, p), 1.0);
  var o: VOut;
  o.clip = v * light.m;
  o.uv = uv0;
  if ((it.flags.x & 128u) != 0u) {
    o.uv = vec2f(dot(it.srt0, vec4f(uv0, 0.0, 1.0)), dot(it.srt1, vec4f(uv0, 0.0, 1.0)));
  }
  o.inst = inst;
  return o;
}
@fragment
fn fs_paper(in: VOut) -> @location(0) vec4f {
  let a = textureSampleBias(a0_t, a0_s, in.uv, -0.5).a;
  let fw = max(fwidth(a), 1e-3);
  let it = items[in.inst];
  var c = 1.0;
  if ((it.flags.x & 1u) != 0u) {
    let cut = it.edge.w;
    c = clamp((a - cut) / fw + min(0.5, cut / fw), 0.0, 1.0);
  }
  if (c <= 0.0) {
    discard;
  }
  return vec4f(c, c * (1.0 - in.clip.z) * light.k.x, 0.0, 0.0);
}
)";

// the parts every pass shares (a module is this and one of the two receives after it)
constexpr const char* kPaperWgsl = R"(
struct PU {
  proj: mat4x4f,
  inv_proj: mat4x4f,
  to_room: array<vec4f, 3>,
  to_view: array<vec4f, 3>,
  viewport: vec4f,
  depth: vec4f,
  sun: vec4f,
  w: array<vec4f, 4>,
  misc: vec4f,
};
struct One {
  r0: vec4f, r1: vec4f, r2: vec4f,
  s0: vec4f, s1: vec4f, s2: vec4f,
  mid: vec4f,
  tile: vec4f,
  p: vec4f,
  dark: vec4f,
  blur: vec4f,
  step: vec4f,
  foot: vec4f,
};
@group(0) @binding(0) var<uniform> pu: PU;
@group(0) @binding(1) var<storage, read> ones: array<One>;
@group(0) @binding(2) var sharp: texture_2d<f32>;
@group(0) @binding(3) var soft: texture_2d<f32>;
@group(0) @binding(4) var lin: sampler;

struct QOut {
  @builtin(position) clip: vec4f,
  @location(0) t: vec2f, // (0..1 over the map)
  @location(1) @interpolate(flat) inst: u32,
};
@vertex
fn vs_quad(@builtin(vertex_index) i: u32, @builtin(instance_index) inst: u32) -> QOut {
  let c = array<vec2f, 6>(vec2f(0.0, 0.0), vec2f(1.0, 0.0), vec2f(0.0, 1.0), vec2f(0.0, 1.0), vec2f(1.0, 0.0),
                          vec2f(1.0, 1.0))[i];
  let q = ones[inst].tile.xy + ones[inst].tile.zw * c;
  var o: QOut;
  o.clip = vec4f(q.x * 2.0 - 1.0, 1.0 - q.y * 2.0, 0.0, 1.0);
  o.t = c;
  o.inst = inst;
  return o;
}
fn tap(tile: vec4f, t: vec2f) -> vec2f {
  if (any(t < vec2f(0.0)) || any(t > vec2f(1.0))) {
    return vec2f(0.0); // (outside his map: nothing of him, and nobody else)
  }
  return textureSampleLevel(sharp, lin, tile.xy + tile.zw * t, 0.0).rg;
}
fn blurred(in: QOut, way: vec2f) -> vec4f {
  let o = ones[in.inst];
  var s = tap(o.tile, in.t) * pu.w[0].x;
  let n = i32(pu.misc.x);
  for (var i = 1; i < n; i++) {
    let d = way * o.step.xy * f32(i);
    s += (tap(o.tile, in.t + d) + tap(o.tile, in.t - d)) * pu.w[i / 4][i % 4];
  }
  return vec4f(s, 0.0, 0.0);
}
@fragment
fn fs_blur_x(in: QOut) -> @location(0) vec4f {
  return blurred(in, vec2f(1.0, 0.0));
}
@fragment
fn fs_blur_y(in: QOut) -> @location(0) vec4f {
  return blurred(in, vec2f(0.0, 1.0));
}

struct BOut {
  @builtin(position) clip: vec4f,
  @location(0) @interpolate(flat) inst: u32,
};
@vertex
fn vs_box(@builtin(vertex_index) i: u32, @builtin(instance_index) inst: u32) -> BOut {
  let k = array<u32, 36>(0u, 2u, 3u, 0u, 3u, 1u, 4u, 5u, 7u, 4u, 7u, 6u, 0u, 4u, 6u, 0u, 6u, 2u,
                         1u, 3u, 7u, 1u, 7u, 5u, 0u, 1u, 5u, 0u, 5u, 4u, 2u, 6u, 7u, 2u, 7u, 3u)[i];
  let o = ones[inst];
  let r = vec4f(o.mid.xyz + o.s0.xyz * select(-1.0, 1.0, (k & 1u) != 0u) + o.s1.xyz * select(-1.0, 1.0, (k & 2u) != 0u) +
                    o.s2.xyz * select(0.0, 1.0, (k & 4u) != 0u), 1.0);
  let v = vec4f(dot(pu.to_view[0], r), dot(pu.to_view[1], r), dot(pu.to_view[2], r), 1.0);
  var b: BOut;
  b.clip = v * pu.proj;
  b.clip.z = 0.5 * b.clip.w; // (never cut by the near or the far plane: its far side is what is drawn)
  b.inst = inst;
  return b;
}
// the soft contact shadow about his feet, 0 to 1: whole under them, gone at its circle, a little above them (so none
// climbs a wall) and as he leaves the ground
fn contact(o: One, r: vec3f) -> f32 {
  let f = r - o.foot.xyz;
  let h = dot(f.xz, f.xz) / (o.foot.w * o.foot.w);
  if (h >= 1.0) {
    return 0.0;
  }
  return (1.0 - h) * (1.0 - h) * (1.0 - smoothstep(0.1, 1.5, -f.y)) * (1.0 - smoothstep(0.1, 0.5, f.y));
}
// what the shadow of caster `o` leaves of the light at a room point (1: all of it), and 1 where he reaches at all.
// row: the ground from this screen row to the next (the room)
fn left_at(o: One, r: vec4f, row: vec3f) -> vec2f {
  let q = vec3f(dot(o.r0, r), dot(o.r1, r), dot(o.r2, r));
  let inside = abs(q.x) < 1.0 && abs(q.y) < 1.0 && q.z > 0.0 && q.z < o.p.z;
  let uv = o.tile.xy + o.tile.zw * vec2f(0.5 + 0.5 * q.x, 0.5 - 0.5 * q.y);
  let b = textureSampleLevel(soft, lin, uv, 0.0).rg;
  if (!inside || b.x < 0.003) {
    return vec2f(1.0, 0.0);
  }
  let far = q.z - (o.mid.w - b.y / b.x); // (behind the sheet by this much)
  let fine = pu.misc.z > 0.5;
  let touch = select(clamp((far - 0.02) / 0.06, 0.0, 1.0), smoothstep(-0.4, 0.1, far), fine);
  var m = 1.0;
  if (o.blur.z > 0.5) {
    m = select(select(0.0, 1.0, far >= o.blur.x), clamp((far - o.blur.x) * o.blur.y, 0.0, 1.0), o.blur.y > 0.0);
  }
  var c = 0.0;
  if (fine) {
    m = max(m, 0.8); // (hardly the bare map: its edge is a hard one)
    let k = i32(pu.misc.z);
    let way = row * min(2.0, 1.0 / max(length(row), 1e-6)); // (two rows, a room unit at most)
    let d = o.tile.zw * vec2f(0.5, -0.5) * vec2f(dot(o.r0.xyz, way), dot(o.r1.xyz, way));
    let rim = 0.75 / vec2f(textureDimensions(sharp));
    for (var i = 0; i < k; i++) {
      let t = clamp(uv + d * ((f32(i) + 0.5) / f32(k) - 0.5), o.tile.xy + rim, o.tile.xy + o.tile.zw - rim);
      c += mix(textureSampleLevel(sharp, lin, t, 0.0).r, textureSampleLevel(soft, lin, t, 0.0).r, m);
    }
    c /= f32(k);
  } else {
    c = mix(textureSampleLevel(sharp, lin, uv, 0.0).r, b.x, m);
  }
  let gone = select(0.0, clamp((far - o.dark.x) * o.dark.y, 0.0, 1.0), o.dark.z > 0.5);
  return vec2f(1.0 - c * o.p.x * touch * (1.0 - gone), 1.0);
}
)";

// the receive of a room: into the G-buffer
constexpr const char* kPaperRoomWgsl = R"(
@group(0) @binding(5) var gdepth: texture_depth_2d;
@group(0) @binding(6) var gnrm: texture_2d<f32>;
@group(0) @binding(7) var gbits: texture_2d<u32>;
fn room_at(px: vec2i, d: f32) -> vec3f {
  let c = vec2f(px) + vec2f(0.5);
  let ndc = vec2f((c.x - pu.viewport.x) / pu.viewport.z * 2.0 - 1.0, 1.0 - (c.y - pu.viewport.y) / pu.viewport.w * 2.0);
  let h = vec4f(ndc, (d - pu.depth.x) / max(pu.depth.y - pu.depth.x, 1e-6), 1.0) * pu.inv_proj;
  let v = vec4f(h.xyz / h.w, 1.0);
  return vec3f(dot(pu.to_room[0], v), dot(pu.to_room[1], v), dot(pu.to_room[2], v));
}
fn beside(px: vec2i, step: vec2i, r: vec3f) -> vec3f {
  let e = vec2i(textureDimensions(gdepth)) - vec2i(1);
  let a = clamp(px + step, vec2i(0), e);
  let b = clamp(px - step, vec2i(0), e);
  let p = room_at(a, textureLoad(gdepth, a, 0)) - r;
  let q = r - room_at(b, textureLoad(gdepth, b, 0));
  return select(q, p, dot(p, p) < dot(q, q) && any(a != px));
}
@fragment
fn fs_receive(in: BOut) -> @location(0) vec4f {
  let px = vec2i(in.clip.xy);
  let d = textureLoad(gdepth, px, 0);
  // (nothing there; a paper character, a surface without sun shadows, one drawn after the reflection: none falls on it)
  if (d <= 0.0 || (textureLoad(gbits, px, 0).r & 73u) != 0u) {
    discard;
  }
  let r = room_at(px, d);
  let o = ones[in.inst];
  let la = left_at(o, vec4f(r, 1.0), beside(px, vec2i(0, 1), r));
  let by = contact(o, r) * o.step.z;
  if (la.y < 0.5 && by <= 0.0) {
    discard;
  }
  let left = min(la.x, 1.0 - by);
  let t = textureLoad(gnrm, px, 0);
  let e = t.xy - vec2f(0.5);
  let az = clamp(1.0 - 8.0 * dot(e, e), 0.0, 1.0);
  let n = vec3f(e * sqrt(8.0 * az + 8.0), select(az, -az, t.w < 0.5));
  // (the contact shadow takes from the light all round too, so it is there in a dark room or out of the sun)
  let occ = min(1.0 - max(dot(n, pu.sun.xyz), 0.0) * (1.0 - la.x) * o.p.y, 1.0 - by);
  return vec4f(1.0, 1.0, occ, left);
}
)";

// the receive of a battle, whose stage is drawn without a G-buffer: from the stage's own depth, copied before the first
// fighter, into a mask of what is left of the light (the smaller kept, so two shadows are no darker than the darker
// one). The way a surface faces comes from the depth beside it, each time from the nearer side
constexpr const char* kPaperFightWgsl = R"(
@group(0) @binding(5) var stage: texture_2d<f32>;
fn room_at(px: vec2i, d: f32) -> vec3f {
  let c = vec2f(px) + vec2f(0.5);
  let ndc = vec2f((c.x - pu.viewport.x) / pu.viewport.z * 2.0 - 1.0, 1.0 - (c.y - pu.viewport.y) / pu.viewport.w * 2.0);
  let h = vec4f(ndc, (d - pu.depth.x) / max(pu.depth.y - pu.depth.x, 1e-6), 1.0) * pu.inv_proj;
  let v = vec4f(h.xyz / h.w, 1.0);
  return vec3f(dot(pu.to_room[0], v), dot(pu.to_room[1], v), dot(pu.to_room[2], v));
}
fn beside(px: vec2i, step: vec2i, r: vec3f) -> vec3f {
  let e = vec2i(textureDimensions(stage)) - vec2i(1);
  let a = clamp(px + step, vec2i(0), e);
  let b = clamp(px - step, vec2i(0), e);
  let p = room_at(a, textureLoad(stage, a, 0).r) - r;
  let q = r - room_at(b, textureLoad(stage, b, 0).r);
  return select(q, p, dot(p, p) < dot(q, q) && any(a != px));
}
@fragment
fn fs_stage(in: BOut) -> @location(0) vec4f {
  let px = vec2i(in.clip.xy);
  let d = textureLoad(stage, px, 0).r;
  if (abs(d - pu.misc.y) < 1e-7) {
    discard; // (nothing there)
  }
  let r = room_at(px, d);
  let o = ones[in.inst];
  let down = beside(px, vec2i(0, 1), r);
  let la = left_at(o, vec4f(r, 1.0), down);
  let by = contact(o, r) * o.step.z;
  if (la.y < 0.5 && by <= 0.0) {
    discard;
  }
  let eye = vec3f(pu.to_room[0].w, pu.to_room[1].w, pu.to_room[2].w);
  let c = cross(down, beside(px, vec2i(1, 0), r));
  let n = c / max(length(c), 1e-12);
  let up = dot(n, -o.r2.xyz) * select(-1.0, 1.0, dot(n, eye - r) >= 0.0);
  return vec4f(1.0 - max(1.0 - la.x, by) * clamp(up * 4.0, 0.0, 1.0), 0.0, 0.0, 1.0);
}
)";

// the mask over the picture: only where the stage is still what is seen. The stage's own depth, a hair nearer, is
// tested against the frame's, so a fighter before it, or an effect with a depth, keeps his colour, and each sample of
// an edge is judged by itself
constexpr const char* kPaperLayWgsl = R"(
struct Lay { p: vec4f }; // the share taken where nothing is left, a depth's tolerance (its part, a slope's), 1 reversed
@group(0) @binding(0) var<uniform> lay: Lay;
@group(0) @binding(1) var left: texture_2d<f32>;
@group(0) @binding(2) var stage: texture_2d<f32>;
@vertex
fn vs_lay(@builtin(vertex_index) i: u32) -> @builtin(position) vec4f {
  let c = vec2f(f32((i << 1u) & 2u), f32(i & 2u));
  return vec4f(c.x * 2.0 - 1.0, 1.0 - c.y * 2.0, 0.5, 1.0);
}
struct LOut {
  @location(0) c: vec4f,
  @builtin(frag_depth) z: f32,
};
fn slope(px: vec2i, step: vec2i, d: f32) -> f32 {
  let e = vec2i(textureDimensions(stage)) - vec2i(1);
  let a = abs(textureLoad(stage, clamp(px + step, vec2i(0), e), 0).r - d);
  let b = abs(textureLoad(stage, clamp(px - step, vec2i(0), e), 0).r - d);
  return max(min(a, b), 0.0);
}
@fragment
fn fs_lay(@builtin(position) q: vec4f) -> LOut {
  let px = vec2i(q.xy);
  if (any(px >= vec2i(textureDimensions(left)))) {
    discard;
  }
  let m = textureLoad(left, px, 0).r;
  if (m > 0.997) {
    discard;
  }
  let d = textureLoad(stage, px, 0).r;
  let from_far = select(1.0 - d, d, lay.p.w > 0.5);
  let t = from_far * lay.p.y + min((slope(px, vec2i(1, 0), d) + slope(px, vec2i(0, 1), d)) * 0.6, from_far * lay.p.z);
  var o: LOut;
  let k = 1.0 - lay.p.x * (1.0 - m);
  o.c = vec4f(k, k, k, 1.0);
  o.z = clamp(d + select(-t, t, lay.p.w > 0.5), 0.0, 1.0);
  return o;
}
)";

struct PaperTargets {
  int w = 0, h = 0;
  wgpu::Texture sharp, across, soft;
  wgpu::TextureView sharpV, acrossV, softV;
  int lw = 0, lh = 0; // (a battle's mask, the picture's size)
  wgpu::Texture left;
  wgpu::TextureView leftV;
};
PaperTargets sPT;
wgpu::BindGroupLayout sPaperCastLayout, sPaperBindLayout, sPaperBlurLayout, sPaperFightLayout, sPaperLayLayout;
wgpu::ShaderModule sPaperCastModule, sPaperModule, sPaperFightModule, sPaperLayModule;

const aurora::gfx::RenderTargetLayout& paperLayout() {
  static const aurora::gfx::RenderTargetLayout lay = [] {
    aurora::gfx::RenderTargetLayout l{};
    l.key = 0x524D2D5041504552ull; // (ours: every variant keys on it)
    l.colorAttachmentCount = 0;
    l.depthStencilFormat = wgpu::TextureFormat::Undefined;
    l.sampleCount = 1;
    return l;
  }();
  return lay;
}

// (under sGpuMutex, after ensureShared)
void ensurePaper(const wgpu::Device& dev) {
  if (sPaperModule) {
    return;
  }
  const auto both = wgpu::ShaderStage::Vertex | wgpu::ShaderStage::Fragment;
  const wgpu::BindGroupLayoutEntry c[2] = {
      {.binding = 0,
       .visibility = both,
       .buffer = {.type = wgpu::BufferBindingType::Uniform, .minBindingSize = 80}},
      {.binding = 1,
       .visibility = both,
       .buffer = {.type = wgpu::BufferBindingType::ReadOnlyStorage, .minBindingSize = sizeof(GpuItem)}},
  };
  const wgpu::BindGroupLayoutDescriptor cd{.label = "Remake paper shadow casters", .entryCount = 2, .entries = c};
  sPaperCastLayout = dev.CreateBindGroupLayout(&cd);
  wgpu::BindGroupLayoutEntry e[8] = {};
  e[0] = {.binding = 0,
          .visibility = both,
          .buffer = {.type = wgpu::BufferBindingType::Uniform, .minBindingSize = sizeof(PaperU)}};
  e[1] = {.binding = 1,
          .visibility = both,
          .buffer = {.type = wgpu::BufferBindingType::ReadOnlyStorage, .minBindingSize = sizeof(PaperGpu)}};
  const auto tex = [&](uint32_t b, wgpu::TextureSampleType t) {
    e[b] = {.binding = b,
            .visibility = wgpu::ShaderStage::Fragment,
            .texture = {.sampleType = t, .viewDimension = wgpu::TextureViewDimension::e2D}};
  };
  tex(2, wgpu::TextureSampleType::Float);
  tex(3, wgpu::TextureSampleType::Float);
  e[4] = {.binding = 4,
          .visibility = wgpu::ShaderStage::Fragment,
          .sampler = {.type = wgpu::SamplerBindingType::Filtering}};
  tex(5, wgpu::TextureSampleType::Depth);
  tex(6, wgpu::TextureSampleType::UnfilterableFloat);
  tex(7, wgpu::TextureSampleType::Uint);
  const wgpu::BindGroupLayoutDescriptor ld{.label = "Remake paper shadows", .entryCount = 8, .entries = e};
  sPaperBindLayout = dev.CreateBindGroupLayout(&ld);
  const wgpu::BindGroupLayoutEntry be[4] = {e[0], e[1], e[2], e[4]};
  const wgpu::BindGroupLayoutDescriptor bd{.label = "Remake paper shadow blur", .entryCount = 4, .entries = be};
  sPaperBlurLayout = dev.CreateBindGroupLayout(&bd);
  e[5].texture.sampleType = wgpu::TextureSampleType::UnfilterableFloat;
  const wgpu::BindGroupLayoutDescriptor fd{.label = "Remake fighters' shadows", .entryCount = 6, .entries = e};
  sPaperFightLayout = dev.CreateBindGroupLayout(&fd);
  sPaperCastModule = moduleOf(dev, kPaperCastWgsl, "Remake paper shadow casters");
  sPaperFightModule = moduleOf(dev, (std::string(kPaperWgsl) + kPaperFightWgsl).c_str(), "Remake fighters' shadows");
  sPaperModule = moduleOf(dev, (std::string(kPaperWgsl) + kPaperRoomWgsl).c_str(), "Remake paper shadows");
}

wgpu::RenderPipeline paperBuild(const wgpu::Device& dev, const aurora::gfx::RenderTargetLayout&, int v) {
  std::unique_lock lock{sGpuMutex};
  ensureShared(dev);
  ensurePaper(dev);
  const wgpu::VertexAttribute attrs[2] = {
      {.format = wgpu::VertexFormat::Float32x3, .offset = 0, .shaderLocation = 0},
      {.format = wgpu::VertexFormat::Float32x2, .offset = 24, .shaderLocation = 2},
  };
  const wgpu::VertexBufferLayout vbl{
      .stepMode = wgpu::VertexStepMode::Vertex, .arrayStride = kVertBytes, .attributeCount = 2, .attributes = attrs};
  using BC = decltype(wgpu::BlendState::color);
  const auto one = wgpu::BlendFactor::One;
  const BC larger{.operation = wgpu::BlendOperation::Max, .srcFactor = one, .dstFactor = one};
  const BC smaller{.operation = wgpu::BlendOperation::Min, .srcFactor = one, .dstFactor = one};
  const wgpu::BlendState max{.color = larger, .alpha = larger}, min{.color = smaller, .alpha = smaller};
  const bool fight = v >= kPaperRoomVariants;
  const wgpu::ColorTargetState target =
      fight    ? wgpu::ColorTargetState{.format = kPaperLeft, .blend = &min}
      : v == 0 ? wgpu::ColorTargetState{.format = kPaperMap, .blend = &max}
      : v <= 2 ? wgpu::ColorTargetState{.format = kPaperMap}
               : wgpu::ColorTargetState{.format = kT3,
                                        .blend = &min,
                                        .writeMask = wgpu::ColorWriteMask::Blue | wgpu::ColorWriteMask::Alpha};
  const wgpu::ShaderModule& mod = v == 0 ? sPaperCastModule : fight ? sPaperFightModule : sPaperModule;
  const wgpu::FragmentState fragment{
      .module = mod,
      .entryPoint = v == 0 ? "fs_paper" : v == 1 ? "fs_blur_x" : v == 2 ? "fs_blur_y" : fight ? "fs_stage" : "fs_receive",
      .targetCount = 1,
      .targets = &target};
  const wgpu::BindGroupLayout groups[2] = {v == 0   ? sPaperCastLayout
                                          : v <= 2 ? sPaperBlurLayout
                                          : fight  ? sPaperFightLayout
                                                   : sPaperBindLayout,
                                          sTexLayout};
  const wgpu::PipelineLayoutDescriptor pld{.bindGroupLayoutCount = v == 0 ? 2u : 1u, .bindGroupLayouts = groups};
  const auto pl = dev.CreatePipelineLayout(&pld);
  const wgpu::RenderPipelineDescriptor desc{
      .label = "Remake paper shadows",
      .layout = pl,
      .vertex = {.module = mod,
                 .entryPoint = v == 0 ? "vs_paper" : v <= 2 ? "vs_quad" : "vs_box",
                 .bufferCount = v == 0 ? 1u : 0u,
                 .buffers = v == 0 ? &vbl : nullptr},
      .primitive = {.topology = wgpu::PrimitiveTopology::TriangleList,
                    .frontFace = v == 4 || v == 6 ? wgpu::FrontFace::CW : wgpu::FrontFace::CCW,
                    .cullMode = v >= 3 ? wgpu::CullMode::Front : wgpu::CullMode::None},
      .multisample = {.count = 1, .mask = UINT32_MAX},
      .fragment = &fragment,
  };
  lock.unlock(); // (the build unlocked, as the casters' of the sun)
  return dev.CreateRenderPipeline(&desc);
}
wpipe::Cache sPaperCache{"remake_paper_shadows", paperBuild};

bool paperTargets(const wgpu::Device& dev, int w, int h) {
  sTargetsUsed = true;
  if (sPT.w == w && sPT.h == h && sPT.softV) {
    return true;
  }
  {
    PaperTargets n;
    n.lw = sPT.lw, n.lh = sPT.lh, n.left = sPT.left, n.leftV = sPT.leftV;
    sPT = n;
  }
  const auto mk = [&](int tw, int th, const char* label) {
    const wgpu::TextureDescriptor td{
        .label = label,
        .usage = wgpu::TextureUsage::RenderAttachment | wgpu::TextureUsage::TextureBinding,
        .size = {uint32_t(tw), uint32_t(th), 1},
        .format = kPaperMap};
    return dev.CreateTexture(&td);
  };
  sPT.sharp = mk(w, h, "Remake paper shadow maps");
  sPT.across = mk(w / 2, h / 2, "Remake paper shadow blur across");
  sPT.soft = mk(w / 2, h / 2, "Remake paper shadow blur");
  if (!sPT.sharp || !sPT.across || !sPT.soft) {
    sPT = {};
    return false;
  }
  sPT.sharpV = sPT.sharp.CreateView();
  sPT.acrossV = sPT.across.CreateView();
  sPT.softV = sPT.soft.CreateView();
  sPT.w = w, sPT.h = h;
  return true;
}

wgpu::RenderPassEncoder paperBegin(const wgpu::CommandEncoder& cmd, const wgpu::TextureView& dst, bool keep,
                                   const char* label, double clear = 0.0) {
  const wgpu::RenderPassColorAttachment ca{.view = dst,
                                           .loadOp = keep ? wgpu::LoadOp::Load : wgpu::LoadOp::Clear,
                                           .storeOp = wgpu::StoreOp::Store,
                                           .clearValue = {clear, clear, clear, clear}};
  const wgpu::RenderPassDescriptor rd{.label = label, .colorAttachmentCount = 1, .colorAttachments = &ca};
  return cmd.BeginRenderPass(&rd);
}

// (render worker) the maps and their blur; the receive's pipeline when all went well
wgpu::RenderPipeline paperMaps(const aurora::gfx::EncoderTaskContext& ctx, const wgpu::CommandEncoder& cmd,
                               const Packet& p, int receive) {
  if (!p.paper || p.paper->ones.empty() || p.items.size == 0) {
    return {};
  }
  const PaperFrame& f = *p.paper;
  aurora::gfx::DrawContext dc{};
  dc.layout = paperLayout();
  wgpu::RenderPipeline pl[4] = {sPaperCache.get(dc, 0), sPaperCache.get(dc, 1), sPaperCache.get(dc, 2),
                                sPaperCache.get(dc, receive + (f.ccw ? 0 : 1))};
  if (!pl[0] || !pl[1] || !pl[2] || !pl[3] || !paperTargets(ctx.device, f.cell * f.cols, f.cell * f.rows)) {
    return {};
  }
  wgpu::BindGroupLayout castLay, lay, texLay;
  wgpu::TextureView dummy, white;
  wgpu::Sampler samp;
  {
    std::lock_guard lock{sGpuMutex};
    castLay = sPaperCastLayout, lay = sPaperBlurLayout, texLay = sTexLayout;
    dummy = sDummyD0, white = sWhite, samp = sLinClamp;
  }
  if (!castLay || !lay || !texLay || !samp) {
    return {};
  }
  {
    const wgpu::RenderPassEncoder pass = paperBegin(cmd, sPT.sharpV, false, "Remake paper shadow maps");
    pass.SetPipeline(pl[0]);
    std::map<std::array<uint64_t, 5>, wgpu::BindGroup> groups;
    for (const PaperFrame::One& o : f.ones) {
      const wgpu::BindGroupEntry ce[2] = {
          {.binding = 0, .buffer = ctx.uniformBuffer, .offset = o.m.offset, .size = 80},
          {.binding = 1, .buffer = ctx.storageBuffer, .offset = p.items.offset, .size = p.items.size},
      };
      const wgpu::BindGroupDescriptor cd{.layout = castLay, .entryCount = 2, .entries = ce};
      pass.SetBindGroup(0, ctx.device.CreateBindGroup(&cd), 0, nullptr);
      pass.SetViewport(float(o.x), float(o.y), float(o.side), float(o.side), 0.0f, 1.0f);
      pass.SetScissorRect(uint32_t(o.x), uint32_t(o.y), uint32_t(o.side), uint32_t(o.side));
      for (const uint32_t i : o.draws) {
        const Draw& d = p.draws[i];
        const auto mi = sMeshes.find(d.mesh);
        const auto ai = sTexs.find(d.a0);
        if (mi == sMeshes.end() || (d.a0 != 0 && (ai == sTexs.end() || !ai->second.view))) {
          texMissDraw();
          continue;
        }
        const std::array<uint64_t, 5> key = mapsKey(d);
        auto gi = groups.find(key);
        if (gi == groups.end()) {
          wgpu::BindGroupEntry te[10];
          mapsEntries(ctx.device, d, dummy, white, te);
          const wgpu::BindGroupDescriptor tgd{.layout = texLay, .entryCount = 10, .entries = te};
          gi = groups.emplace(key, ctx.device.CreateBindGroup(&tgd)).first;
        }
        pass.SetBindGroup(1, gi->second, 0, nullptr);
        if (d.dynSize != 0) {
          pass.SetVertexBuffer(0, sDyn, d.dynOff, d.dynSize);
        } else {
          pass.SetVertexBuffer(0, mi->second.vb, 0, mi->second.vb.GetSize());
        }
        pass.SetIndexBuffer(mi->second.ib, wgpu::IndexFormat::Uint32, 0, mi->second.ib.GetSize());
        pass.DrawIndexed(mi->second.ni, 1, 0, 0, i);
      }
    }
    pass.End();
  }
  const uint32_t n = uint32_t(f.ones.size());
  const auto run = [&](const wgpu::TextureView& dst, const wgpu::TextureView& src, int v, const char* label) {
    const wgpu::BindGroupEntry e[4] = {
        {.binding = 0, .buffer = ctx.uniformBuffer, .offset = f.u.offset, .size = sizeof(PaperU)},
        {.binding = 1, .buffer = ctx.storageBuffer, .offset = f.inst.offset, .size = f.inst.size},
        {.binding = 2, .textureView = src},
        {.binding = 4, .sampler = samp},
    };
    const wgpu::BindGroupDescriptor gd{.layout = lay, .entryCount = 4, .entries = e};
    const wgpu::RenderPassEncoder pass = paperBegin(cmd, dst, false, label);
    pass.SetPipeline(pl[v]);
    pass.SetBindGroup(0, ctx.device.CreateBindGroup(&gd), 0, nullptr);
    pass.Draw(6, n);
    pass.End();
  };
  run(sPT.acrossV, sPT.sharpV, 1, "Remake paper shadow blur across");
  run(sPT.softV, sPT.acrossV, 2, "Remake paper shadow blur down");
  return pl[3];
}

// (render worker, after the G-buffer and its decals, before the light pass) the four passes
void paperDraw(const aurora::gfx::EncoderTaskContext& ctx, const wgpu::CommandEncoder& cmd, const Packet& p) {
  if (!sT.depthV) {
    return;
  }
  const wgpu::RenderPipeline pl = paperMaps(ctx, cmd, p, 3);
  if (!pl) {
    return;
  }
  const PaperFrame& f = *p.paper;
  wgpu::BindGroupLayout lay;
  wgpu::Sampler samp;
  {
    std::lock_guard lock{sGpuMutex};
    lay = sPaperBindLayout, samp = sLinClamp;
  }
  const wgpu::BindGroupEntry e[8] = {
      {.binding = 0, .buffer = ctx.uniformBuffer, .offset = f.u.offset, .size = sizeof(PaperU)},
      {.binding = 1, .buffer = ctx.storageBuffer, .offset = f.inst.offset, .size = f.inst.size},
      {.binding = 2, .textureView = sPT.sharpV},
      {.binding = 3, .textureView = sPT.softV},
      {.binding = 4, .sampler = samp},
      {.binding = 5, .textureView = sT.depthV},
      {.binding = 6, .textureView = sT.v[1]},
      {.binding = 7, .textureView = sT.v[4]},
  };
  const wgpu::BindGroupDescriptor gd{.layout = lay, .entryCount = 8, .entries = e};
  const wgpu::RenderPassEncoder pass = paperBegin(cmd, sT.v[3], true, "Remake paper shadows received");
  pass.SetViewport(p.viewport[0], p.viewport[1], std::max(p.viewport[2], 1.0f), std::max(p.viewport[3], 1.0f), 0.0f,
                   1.0f);
  pass.SetPipeline(pl);
  pass.SetBindGroup(0, ctx.device.CreateBindGroup(&gd), 0, nullptr);
  pass.Draw(36, uint32_t(f.ones.size()));
  pass.End();
}

// ================================================================================================= in a battle ===
struct PaperFight {
  wgpu::TextureView stage; // (the stage's depth: this frame's alone)
  int w = 0, h = 0;
  aurora::gfx::Range lay;
};
struct PaperLayPayload {
  uint64_t seq;
};
struct PaperStage {
  uint32_t frame = ~0u;
  aurora::gfx::ResolvedTargets t;
};
PaperStage sPaperStage;
aurora::gfx::DrawTypeId sPaperLay = aurora::gfx::InvalidDrawType;
// (render worker) the mask made last, for the draw that follows it
struct {
  uint64_t seq = 0;
  std::shared_ptr<PaperFight> f;
} sPaperMade;

wgpu::RenderPipeline paperLayBuild(const wgpu::Device& dev, const aurora::gfx::RenderTargetLayout& lay, int) {
  std::unique_lock lock{sGpuMutex};
  if (!sPaperLayModule) {
    sPaperLayModule = moduleOf(dev, kPaperLayWgsl, "Remake fighters' shadows laid");
    wgpu::BindGroupLayoutEntry e[3] = {};
    e[0] = {.binding = 0,
            .visibility = wgpu::ShaderStage::Fragment,
            .buffer = {.type = wgpu::BufferBindingType::Uniform, .minBindingSize = 16}};
    for (uint32_t b = 1; b < 3; b++) {
      e[b] = {.binding = b,
              .visibility = wgpu::ShaderStage::Fragment,
              .texture = {.sampleType = wgpu::TextureSampleType::UnfilterableFloat,
                          .viewDimension = wgpu::TextureViewDimension::e2D}};
    }
    const wgpu::BindGroupLayoutDescriptor d{.label = "Remake fighters' shadows laid", .entryCount = 3, .entries = e};
    sPaperLayLayout = dev.CreateBindGroupLayout(&d);
  }
  // (the picture x what is left; its alpha kept)
  using BC = decltype(wgpu::BlendState::color);
  const BC mul{.operation = wgpu::BlendOperation::Add,
               .srcFactor = wgpu::BlendFactor::Zero,
               .dstFactor = wgpu::BlendFactor::Src};
  const BC keep{.operation = wgpu::BlendOperation::Add,
                .srcFactor = wgpu::BlendFactor::Zero,
                .dstFactor = wgpu::BlendFactor::One};
  const wgpu::BlendState blend{.color = mul, .alpha = keep};
  wgpu::ColorTargetState targets[aurora::gfx::MaxColorAttachments]{};
  const uint32_t count = std::max<uint32_t>(lay.colorAttachmentCount, 1);
  for (uint32_t i = 0; i < count && i < aurora::gfx::MaxColorAttachments; ++i) {
    targets[i].format = lay.colorAttachments[i].format;
    const bool scene = i == aurora::gfx::SceneColorAttachmentIndex;
    targets[i].blend = scene ? &blend : nullptr;
    targets[i].writeMask = scene ? wgpu::ColorWriteMask::Red | wgpu::ColorWriteMask::Green | wgpu::ColorWriteMask::Blue
                                 : wgpu::ColorWriteMask::None;
  }
  const wgpu::FragmentState fragment{
      .module = sPaperLayModule, .entryPoint = "fs_lay", .targetCount = count, .targets = targets};
  const wgpu::PipelineLayoutDescriptor pld{.bindGroupLayoutCount = 1, .bindGroupLayouts = &sPaperLayLayout};
  const auto pl = dev.CreatePipelineLayout(&pld);
  const wgpu::DepthStencilState depth{
      .format = lay.depthStencilFormat,
      .depthWriteEnabled = wgpu::OptionalBool::False,
      .depthCompare = aurora::gfx::uses_reversed_z() ? wgpu::CompareFunction::GreaterEqual
                                                     : wgpu::CompareFunction::LessEqual,
  };
  const wgpu::RenderPipelineDescriptor desc{
      .label = "Remake fighters' shadows laid",
      .layout = pl,
      .vertex = {.module = sPaperLayModule, .entryPoint = "vs_lay"},
      .primitive = {.topology = wgpu::PrimitiveTopology::TriangleList},
      .depthStencil = lay.depthStencilFormat != wgpu::TextureFormat::Undefined ? &depth : nullptr,
      .multisample = {.count = std::max<uint32_t>(lay.sampleCount, 1), .mask = UINT32_MAX},
      .fragment = &fragment,
  };
  lock.unlock();
  return dev.CreateRenderPipeline(&desc);
}
wpipe::Cache sPaperLayCache{"remake_fighter_shadows", paperLayBuild};

// (render worker) a battle's maps, blur and mask
void paperFightDraw(const aurora::gfx::EncoderTaskContext& ctx, const wgpu::CommandEncoder& cmd, const Packet& p,
                    uint64_t seq) {
  sPaperMade = {};
  const std::shared_ptr<PaperFight> fight = p.fight;
  const wgpu::RenderPipeline pl = paperMaps(ctx, cmd, p, kPaperRoomVariants);
  if (!pl || !fight->stage) {
    return;
  }
  if (!sPT.leftV || sPT.lw != fight->w || sPT.lh != fight->h) {
    const wgpu::TextureDescriptor td{
        .label = "Remake fighters' shadows",
        .usage = wgpu::TextureUsage::RenderAttachment | wgpu::TextureUsage::TextureBinding,
        .size = {uint32_t(fight->w), uint32_t(fight->h), 1},
        .format = kPaperLeft};
    sPT.left = ctx.device.CreateTexture(&td);
    if (!sPT.left) {
      sPT.leftV = {};
      return;
    }
    sPT.leftV = sPT.left.CreateView();
    sPT.lw = fight->w, sPT.lh = fight->h;
  }
  const PaperFrame& f = *p.paper;
  wgpu::BindGroupLayout lay;
  wgpu::Sampler samp;
  {
    std::lock_guard lock{sGpuMutex};
    lay = sPaperFightLayout, samp = sLinClamp;
  }
  const wgpu::BindGroupEntry e[6] = {
      {.binding = 0, .buffer = ctx.uniformBuffer, .offset = f.u.offset, .size = sizeof(PaperU)},
      {.binding = 1, .buffer = ctx.storageBuffer, .offset = f.inst.offset, .size = f.inst.size},
      {.binding = 2, .textureView = sPT.sharpV},
      {.binding = 3, .textureView = sPT.softV},
      {.binding = 4, .sampler = samp},
      {.binding = 5, .textureView = fight->stage},
  };
  const wgpu::BindGroupDescriptor gd{.layout = lay, .entryCount = 6, .entries = e};
  const wgpu::RenderPassEncoder pass = paperBegin(cmd, sPT.leftV, false, "Remake fighters' shadows received", 1.0);
  pass.SetViewport(p.viewport[0], p.viewport[1], std::max(p.viewport[2], 1.0f), std::max(p.viewport[3], 1.0f), 0.0f,
                   1.0f);
  pass.SetPipeline(pl);
  pass.SetBindGroup(0, ctx.device.CreateBindGroup(&gd), 0, nullptr);
  pass.Draw(36, uint32_t(f.ones.size()));
  pass.End();
  sPaperMade.seq = seq;
  sPaperMade.f = fight;
}

// (render worker, in the frame's own pass) the mask over the picture
void paperLayDraw(const aurora::gfx::DrawContext& ctx, const wgpu::RenderPassEncoder& pass, const void* data,
                  size_t size, void*) {
  PaperLayPayload pay{};
  if (size != sizeof pay) {
    return;
  }
  std::memcpy(&pay, data, sizeof pay);
  if (!sPaperMade.f || sPaperMade.seq != pay.seq || !sPT.leftV) {
    return;
  }
  const PaperFight& f = *sPaperMade.f;
  const wgpu::RenderPipeline pl = sPaperLayCache.get(ctx, 0);
  if (!pl) {
    return;
  }
  wgpu::BindGroupLayout lay;
  {
    std::lock_guard lock{sGpuMutex};
    lay = sPaperLayLayout;
  }
  const wgpu::BindGroupEntry e[3] = {
      {.binding = 0, .buffer = ctx.uniformBuffer, .offset = f.lay.offset, .size = 16},
      {.binding = 1, .textureView = sPT.leftV},
      {.binding = 2, .textureView = f.stage},
  };
  const wgpu::BindGroupDescriptor gd{.layout = lay, .entryCount = 3, .entries = e};
  pass.SetViewport(0.0f, 0.0f, float(f.w), float(f.h), 0.0f, 1.0f);
  pass.SetScissorRect(0, 0, uint32_t(f.w), uint32_t(f.h));
  pass.SetPipeline(pl);
  pass.SetBindGroup(0, ctx.device.CreateBindGroup(&gd), 0, nullptr);
  pass.Draw(3);
  sPaperMade = {};
}

} // namespace

// (game thread, once a picture) the stage's depth as it is before the first fighter
void paperStage() {
  AuroraSceneView view;
  if (!on() || sPaperStage.frame == frameNow() || !aurora_scene_view(&view)) { // (the view: GX's draws all sent)
    return;
  }
  sPaperStage.frame = frameNow();
  sPaperStage.t = {};
  if (!aurora::gfx::resolve_pass({.color = false, .depth = true, .normal = false}, sPaperStage.t)) {
    sPaperStage.t = {};
  }
}

bool paperFight(const Light& L, float share) {
  PaperGame& g = sPaperG;
  if (!on() || !sG.cur || sG.frame != frameNow()) {
    return false;
  }
  Packet& cur = *sG.cur;
  auto p = std::make_shared<Packet>();
  std::vector<GpuItem> items;
  const bool any = g.frame == frameNow() && !g.casters.empty();
  if (any) {
    // the fighters' shapes alone, out of everything the battle's draws have handed over
    std::set<uint32_t> meshes, texs;
    for (PaperGame::Caster& c : g.casters) {
      std::vector<PaperGame::Draw> kept;
      for (PaperGame::Draw pd : c.draws) {
        if (pd.draw >= cur.draws.size() || pd.draw >= sG.items.size()) {
          continue;
        }
        Draw d = cur.draws[pd.draw];
        d.d0 = d.m0 = d.p0 = d.n0 = 0; // (his picture's cut is all a map asks)
        d.decal = 0;
        if (d.dynSize != 0) {
          const size_t from = d.dynOff / 4, n = d.dynSize / 4;
          const size_t at = p->dynVerts.size();
          if (from + n > cur.dynVerts.size() || !rposed::more(p->dynVerts, n, sG.posedPaper)) {
            continue;
          }
          d.dynOff = uint32_t(at * 4);
          std::copy_n(&cur.dynVerts[from], n, &p->dynVerts[at]);
        }
        meshes.insert(d.mesh);
        texs.insert(d.a0);
        items.push_back(sG.items[pd.draw]);
        pd.draw = uint32_t(p->draws.size());
        p->draws.push_back(d);
        kept.push_back(pd);
      }
      c.draws = std::move(kept);
    }
    // what of theirs the GPU hasn't had yet; the rest waits for the next room, as before
    const auto take = [](auto& from, auto& to, const std::set<uint32_t>& ids, auto gone) {
      for (auto it = from.begin(); it != from.end();) {
        if (ids.count((*it)->id) != 0) {
          gone(**it);
          to.push_back(std::move(*it));
          it = from.erase(it);
        } else {
          ++it;
        }
      }
    };
    sG.posedPaper.last = p->dynVerts.size();
    take(cur.meshUps, p->meshUps, meshes, [](const auto&) {});
    take(cur.texUps, p->texUps, texs, [](const auto&) {});
    take(sG.texWait, p->texUps, texs, [](const auto& t) { sG.texWaitBytes -= std::min(sG.texWaitBytes, t.n); });
  }
  // (the draws handed over so far are done with: what follows starts anew)
  cur.draws.clear();
  cur.dynVerts.clear();
  sG.items.swap(items);
  sG.casts.clear();
  AuroraSceneView view;
  const bool stage = sPaperStage.frame == frameNow() && sPaperStage.t.depth && sPaperStage.t.width > 0;
  if (any && stage && aurora_scene_view(&view) && view.viewport[2] >= 1.0f && view.viewport[3] >= 1.0f) {
    paperFrame(L, view, *p);
    std::memcpy(p->viewport, view.viewport, sizeof p->viewport);
    if (p->paper) {
      p->items = aurora::gfx::push_storage(reinterpret_cast<const uint8_t*>(sG.items.data()),
                                           sG.items.size() * sizeof(GpuItem));
      auto f = std::make_shared<PaperFight>();
      f->stage = sPaperStage.t.depth;
      f->w = int(sPaperStage.t.width), f->h = int(sPaperStage.t.height);
      const float lay[4] = {share, 2e-4f, aurora::gfx::sample_count() > 1 ? 4e-3f : 0.0f,
                            view.reversedZ != 0 ? 1.0f : 0.0f};
      f->lay = aurora::gfx::push_uniform(reinterpret_cast<const uint8_t*>(lay), sizeof lay);
      if (p->items.size != 0 && f->lay.size != 0) {
        p->fight = std::move(f);
      } else {
        aurora::gfx::take_push_full();
      }
    }
  }
  sG.items.clear();
  const bool shown = p->fight != nullptr;
  if (!shown) {
    p->draws.clear();
    for (PaperGame::Caster& c : g.casters) {
      c.weight = 0.0f; // (nothing drawn: the round ones)
    }
    if (p->meshUps.empty() && p->texUps.empty()) {
      return false;
    }
  }
  if (sTask == aurora::gfx::InvalidEncoderTask) {
    sTask = aurora::gfx::register_encoder_task_type({.label = "Remake G-buffer", .callback = gbufTask});
  }
  if (sPaperLay == aurora::gfx::InvalidDrawType) {
    sPaperLay = aurora::gfx::register_draw_type({.label = "Remake fighters' shadows", .draw = paperLayDraw});
  }
  if (sTask == aurora::gfx::InvalidEncoderTask || sPaperLay == aurora::gfx::InvalidDrawType) {
    return false;
  }
  pushPacket(std::move(p));
  if (shown) {
    const PaperLayPayload pay{sG.seq};
    aurora::gfx::push_custom_draw(sPaperLay, &pay, sizeof pay);
  }
  return shown;
}

bool paperHas(int key) {
  for (const PaperGame::Caster& c : sPaperG.casters) {
    if (c.c.key == key && sPaperG.frame == frameNow()) {
      return c.weight > 0.5f;
    }
  }
  return false;
}

void paperFightsWanted(bool want) { sPaperFights = want; }

namespace {
