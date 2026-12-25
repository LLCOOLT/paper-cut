// (included by remake_3d_chardraw.inc, before its C entry points) How the remake's characters turn and move, the
// models' side (port/remake_charmove.h; the game's side: port/src/common/remake_charmove.inc)
#include "port/remake_charmove.h"
#include "port/remake_charmove_math.h"

namespace {

// the draw being made: who it is and what the game's side worked out for it; nullptr for every other draw
const RemakeCharMove* sMove = nullptr;

// a character's row, whatever it plays (an object, a battle item: none)
const CharRow* moveRow(const char* file, const char* anim) {
  const CharRow* c = file != nullptr ? charRow(file, anim) : nullptr;
  if (c == nullptr || (c->flags & kPaper) == 0 || (c->flags & kLit) != 0) {
    return nullptr;
  }
  return c;
}

// a change of clip that fades: the clip left plays on at its own speed underneath until the fade is done, as the new
// one comes in, instead of standing at its last picture
struct ClipNow {
  const Anim* a;
  float f;     // its frame
  double now;  // the game's frames
  bool commit; // a game frame's own picture (else one between two: nothing is kept)
};
struct ClipFade {
  const Anim* a = nullptr; // the clip playing, the frame it was last drawn at, and when; its speed as seen
  float f = 0.0f, speed = 1.0f;
  double at = -1e9;
  const Anim* from = nullptr; // the clip left, its frame when the fade began
  float fromF = 0.0f, fromSpeed = 1.0f;
  double t0 = -1e9;
  int n = 0; // frames it lasts
};

float clipAt(const Anim& a, float f) {
  if (!(a.frames > 0)) {
    return f;
  }
  return a.loop ? std::fmod(std::fmax(f, 0.0f), a.frames) : std::clamp(f, 0.0f, float(a.frames));
}

// what is kept (was) taken on to this picture; n: the frames a change to this clip fades over, 0 a cut
ClipFade clipFade(const ClipFade& was, const ClipNow& c, int n) {
  ClipFade s = was;
  const double dt = c.now - was.at;
  if (was.a == nullptr || dt < 0.0 || dt > 3.0) {
    s = ClipFade{}; // (new, or not drawn for a while)
  } else if (was.a != c.a) {
    if (n <= 0) {
      s.from = nullptr;
    } else if (was.t0 != c.now || was.from == nullptr) { // (two changes in one picture: the first one's old clip stays)
      s.from = was.a;
      s.fromF = was.f + was.speed * float(dt);
      s.fromSpeed = was.speed;
      s.t0 = c.now;
    }
    s.n = n;
    s.speed = 1.0f;
  } else if (dt > 0.0 && c.f >= was.f) {
    s.speed = std::clamp((c.f - was.f) / float(dt), 0.0f, 4.0f); // (a loop's wrap keeps the last)
  }
  if (s.from != nullptr && c.now - s.t0 >= s.n) {
    s.from = nullptr;
  }
  s.a = c.a;
  s.f = c.f;
  s.at = c.now;
  return s;
}
float clipFadeFrame(const ClipFade& s, double now) {
  return clipAt(*s.from, s.fromF + s.fromSpeed * float(now - s.t0));
}
float clipFadeWeight(const ClipFade& s, double now) { return (float(now - s.t0) + 1.0f) / float(s.n + 1); }

// who is drawn, for what is remembered of him from picture to picture: the same whichever of his poses is (the
// player's front, back and event poses are three), else the pose
int moveKey() { return sMove != nullptr ? sMove->key : sCharInst; }

// the back model for a row: its own, else the one another row of the same character names (Mario's front rows, the
// Play-as picks), else the one asked for (a townsperson's); nullptr: a character with a front alone
const char* moveBackPath(const CharRow& c, const char* asked) {
  static std::unordered_map<const CharRow*, const char*> known;
  const auto it = known.find(&c);
  if (it != known.end()) {
    return it->second != nullptr ? it->second : asked;
  }
  const char* path = c.back;
  for (const CharRow& o : kRemakeChars) {
    if (path != nullptr) {
      break;
    }
    if (o.back != nullptr && std::strcmp(o.model, c.model) == 0) {
      path = o.back;
    }
  }
  known[&c] = path;
  return path != nullptr ? path : asked;
}

// his back in place of the front, playing the action of the same name; an action the back has none of stays the front's
void moveBack(const CharRow& c, Model*& m, const Anim*& a, const char* file) {
  const char* path = moveBackPath(c, sMove->backFile);
  Model* b = path != nullptr && a != nullptr ? rowModelAt(c, path) : nullptr;
  const Anim* same = b != nullptr && b != m ? animNamed(*b, a->name.c_str()) : nullptr;
  if (static const bool log = envOn("TTYD_REMAKE_TURN_LOG"); log) {
    static std::set<std::string> said;
    if (said.size() < 2048 && said.insert(std::string(file) + "|" + (a != nullptr ? a->name : "-")).second) {
      RLOG("back %s: %s", file, same != nullptr ? "its own clip of the action" : "no such clip, the front's");
    }
  }
  if (same != nullptr) {
    m = b;
    a = same;
  }
}

// ---- the joints made to rock: a character's head, arms or hat swings on a moment after he stops, lands or begins a
// turn. They are bones of its own file, told by the start of their names, the axis in the next letter
struct RockJoints {
  std::vector<std::pair<int, char>> at; // the bone, 'Y', 'Z' or 0
};
const RockJoints& rockJoints(const Model& m) {
  static std::unordered_map<std::string, RockJoints> known; // by model file
  const auto it = known.find(m.file);
  if (it != known.end()) {
    return it->second;
  }
  RockJoints r;
  for (size_t i = 0; i < m.bones.size(); i++) {
    const std::string& n = m.bones[i].name;
    if (n.size() >= 10 && rtNamePrefixIs(n.c_str(), "#p0691e4b3298265ce", 10)) {
      const char x = n.size() > 10 ? n[10] : 0;
      r.at.emplace_back(int(i), x == 'Y' || x == 'Z' ? x : 0);
    }
  }
  if (envOn("TTYD_REMAKE_ROCK_LOG") && !r.at.empty()) {
    size_t y = 0, z = 0;
    for (const auto& j : r.at) {
      y += j.second == 'Y';
      z += j.second == 'Z';
    }
    std::printf("[remakerock] %s: %zu joints, %zu upright, %zu in the sheet\n", RK(m.file), r.at.size(), y, z);
  }
  return known.emplace(m.file, std::move(r)).first->second;
}

// what a clip is, for the stops and the landings
enum { kStepOther, kStepStand, kStepWalk, kStepRun, kStepAir };
int stepOf(const std::string& clip) {
  static const struct {
    const char* name;
    int step;
  } kSteps[] = {{"#hc08da950d1a4aa68", kStepStand}, {"N_WaitA1", kStepStand}, {"#h9d85387754c70692", kStepStand},
                {"#h83f8958fca94a795", kStepWalk},  {"#h7e2726eb49dfb9fd", kStepRun}, {"N_JumpA1", kStepAir},
                {"#hdabaf5b2c1d8c991", kStepAir}};
  for (const auto& s : kSteps) {
    if (rtNameEq(s.name, clip.c_str())) {
      return s.step;
    }
  }
  return kStepOther;
}

struct Rock {
  std::string clip;
  int step = kStepOther;
  unsigned turns = 0;
  double at = -1e9, t0 = -1e9; // last drawn, the swing's start
  float all = 0.0f, y = 0.0f, z = 0.0f, frames = 1.0f; // its power: every joint in the sheet, or each by its axis
};
std::unordered_map<int, Rock> sRocks; // by who and view

int moveViewKey() { return sMove->key * 2 + sMove->view; }

// the model's bones again with `turn` (degrees about an axis, by bone; 0 none) in each one's own space
void rockWorld(const Model& m, const Pose& p, const RockJoints& r, float all, float y, float z,
               std::vector<std::array<float, 12>>& world) {
  size_t next = 0;
  for (size_t i = 0; i < m.bones.size(); i++) {
    const auto& l = p.local[i];
    const float s[3] = {l[0], l[1], l[2]}, rr[3] = {l[3], l[4], l[5]}, t[3] = {l[7], l[8], l[9]};
    Mtx lm, w;
    eulerMtx(s, rr, t, lm);
    if (next < r.at.size() && r.at[next].first == int(i)) {
      const char axis = r.at[next++].second;
      const float by = all != 0.0f ? all : axis == 'Y' ? y : axis == 'Z' ? z : 0.0f;
      if (by != 0.0f) {
        Mtx turn;
        PSMTXRotRad(turn, all == 0.0f && axis == 'Y' ? 'y' : 'z', by * 0.017453292f);
        PSMTXConcat(lm, turn, lm);
      }
    }
    const int par = m.bones[i].parent;
    if (par >= 0 && size_t(par) < i) {
      Mtx pm;
      std::memcpy(pm, world[size_t(par)].data(), sizeof(Mtx));
      PSMTXConcat(pm, lm, w);
    } else {
      PSMTXCopy(lm, w);
    }
    std::memcpy(world[i].data(), w, sizeof(Mtx));
  }
}

// after the clip and its fade: the swing under way, if any
void moveRock(const CharRow& c, const Model& m, const Anim* a, const Pose& p, std::vector<std::array<float, 12>>& world) {
  static const bool on = !envOff("TTYD_REMAKE_ROCK");
  if (!on || sMove == nullptr || std::strncmp(c.model, "character/pera/", 15) != 0) {
    return;
  }
  Rock& kept = sRocks[moveViewKey()];
  Rock r = kept;
  const double now = sMove->now;
  const bool fresh = now - r.at > 3.0 || now < r.at;
  const bool walker = (sMove->role == 1 || sMove->role == 2) && !sMove->battle;
  const int was = r.step;
  if (a != nullptr && walker && r.clip != a->name) {
    r.clip = a->name;
    r.step = stepOf(r.clip);
  }
  float all = 0.0f, y = 0.0f, z = 0.0f, frames = RCM_ROCK_LONG;
  if (!fresh) {
    if (was != r.step && was == kStepWalk && r.step == kStepStand) {
      all = RCM_ROCK_WALK;
      frames = RCM_ROCK_FRAMES;
    } else if (was != r.step && was == kStepRun && r.step == kStepStand) {
      all = RCM_ROCK_RUN;
      frames = RCM_ROCK_FRAMES;
    } else if (was != r.step && was == kStepAir) {
      all = RCM_ROCK_RUN;
    } else if (r.turns != sMove->turns) {
      const bool bowser = sMove->role == 1 && std::strncmp(c.gc, "c_koopa", 7) == 0;
      y = RCM_ROCK_TURN_Y;
      z = bowser ? RCM_ROCK_RUN : RCM_ROCK_TURN_Z;
    }
  } else {
    r.t0 = -1e9;
  }
  r.turns = sMove->turns;
  if ((all != 0.0f || y != 0.0f) && now - r.t0 > RCM_ROCK_AGAIN) {
    r.t0 = now;
    r.all = all;
    r.y = y;
    r.z = z;
    r.frames = frames;
    if (static const bool log = envOn("TTYD_REMAKE_ROCK_LOG"); log && sMove->commit) {
      std::printf("[remakerock] %s who %d: %s\n", c.gc, sMove->key, y != 0.0f ? "turns" : was == kStepAir ? "lands" :
                  was == kStepRun ? "stops from a run" : "stops from a walk");
    }
  }
  r.at = now;
  const float swing = now - r.t0 < 1000.0 ? rcmSwing(1.0f, RCM_ROCK_SPEED, r.frames, float(now - r.t0) + 1.0f) : 0.0f;
  if (sMove->commit) {
    kept = r;
  }
  if (swing != 0.0f) {
    if (const RockJoints& j = rockJoints(m); !j.at.empty()) {
      rockWorld(m, p, j, r.all * swing, r.y * swing, r.z * swing, world);
    }
  }
}

// ---- the tails down to the floor (Vivian, Beldam, Marilyn): the joints chase their places, slower toward the tip
struct Tail {
  std::string file; // the model's: another (her back) starts afresh
  double at = -1e9;
  float pos[RCM_TAIL_MAX][3]{}, nrm[3]{0, 1, 0}, ground[3]{};
};
std::unordered_map<int, Tail> sTails; // by who and view

// the tail's bones from the top, the last at the floor
const std::vector<int>& tailJoints(const Model& m) {
  static std::unordered_map<std::string, std::vector<int>> known; // by model file
  const auto it = known.find(m.file);
  if (it != known.end()) {
    return it->second;
  }
  std::vector<int> v;
  for (bool more = true; more && v.size() < RCM_TAIL_MAX;) {
    more = false;
    for (size_t i = 0; i < m.bones.size(); i++) {
      const std::string& n = m.bones[i].name;
      if (n.size() == 13 && n[8] == char('1' + v.size()) && n.compare(9, 4, "_Jnt") == 0 &&
          rtNamePrefixIs(n.c_str(), "#p7f945e68dc9b4bb1", 8)) {
        v.push_back(int(i));
        more = true;
        break;
      }
    }
  }
  if (v.size() < 4) {
    v.clear();
  }
  RLOG("tail %s: %zu joints", RK(m.file), v.size());
  return known.emplace(m.file, std::move(v)).first->second;
}

// place: the model's, world (GameCube units); the bones' world matrices bent, in the model's
void moveTail(const Model& m, Mtx place, std::vector<std::array<float, 12>>& world) {
  if (sMove == nullptr || !sMove->tail) {
    return;
  }
  const std::vector<int>& js = tailJoints(m);
  const int n = int(js.size());
  Mtx back;
  if (n == 0 || PSMTXInverse(place, back) == 0) {
    return;
  }
  constexpr float kUnit = 0.1f; // (a room unit is ten of the GameCube's)
  RcmTailIn in{};
  for (int i = 0; i < 3; i++) {
    in.ground[i] = sMove->tailAt[i] * kUnit;
    in.right[i] = sMove->right[i];
  }
  in.top = sMove->tailTop * kUnit;
  in.fwd[0] = sMove->fwd[0];
  in.fwd[1] = sMove->fwd[1];
  in.speed = sMove->tailSpeed * kUnit;
  in.now = sMove->now;
  Mtx clip[RCM_TAIL_MAX];
  float from[RCM_TAIL_MAX][3], want[RCM_TAIL_MAX][3];
  for (int k = 0; k < n; k++) {
    Mtx j;
    std::memcpy(j, world[size_t(js[size_t(k)])].data(), sizeof(Mtx));
    PSMTXConcat(place, j, clip[k]);
    for (int i = 0; i < 3; i++) {
      from[k][i] = clip[k][i][3] * kUnit;
    }
  }
  rcmTailWant(&in, n, from, want);
  Tail& kept = sTails[moveViewKey()];
  Tail t = kept;
  const double dt = in.now - t.at;
  const float gx = in.ground[0] - t.ground[0], gz = in.ground[2] - t.ground[2];
  const float far = 3.0f * std::fmax(float(dt), 1.0f); // (ours: nobody runs so far a frame)
  if (t.file != m.file || dt < 0.0 || dt > 3.0 || gx * gx + gz * gz > far * far) {
    t.file = m.file;
    std::memcpy(t.pos, want, sizeof(want[0]) * size_t(n));
    std::memcpy(t.nrm, sMove->tailNrm, sizeof(t.nrm));
  } else {
    rcmTailFollow(&in, n, want, t.pos, float(dt));
    const float by = 1.0f - std::pow(RCM_TAIL_TILT, float(dt));
    float len = 0.0f;
    for (int i = 0; i < 3; i++) {
      t.nrm[i] += (sMove->tailNrm[i] - t.nrm[i]) * by;
      len += t.nrm[i] * t.nrm[i];
    }
    len = std::sqrt(std::fmax(len, 1e-6f));
    for (float& v : t.nrm) {
      v /= len;
    }
  }
  t.at = in.now;
  std::memcpy(t.ground, in.ground, sizeof(t.ground));
  if (sMove->commit) {
    kept = t;
  }
  // the bent joints, and what hangs from them moved along
  static std::vector<std::array<float, 12>> old; // (scratch)
  static std::vector<char> moved;
  old = world;
  moved.assign(world.size(), 0);
  for (size_t i = 0; i < world.size(); i++) {
    int k = 0;
    while (k < n && js[size_t(k)] != int(i)) {
      k++;
    }
    if (k < n) {
      Mtx w;
      PSMTXCopy(clip[k], w);
      if (k == n - 1) {
        float r[3][3];
        rcmTilt(t.nrm, r);
        for (int a = 0; a < 3; a++) {
          for (int b = 0; b < 3; b++) {
            w[a][b] = r[a][0] * clip[k][0][b] + r[a][1] * clip[k][1][b] + r[a][2] * clip[k][2][b];
          }
        }
      }
      for (int a = 0; a < 3; a++) {
        w[a][3] = t.pos[k][a] / kUnit;
      }
      PSMTXConcat(back, w, w);
      std::memcpy(world[i].data(), w, sizeof(Mtx));
      moved[i] = 1;
      continue;
    }
    const int par = m.bones[i].parent;
    if (par >= 0 && size_t(par) < i && moved[size_t(par)]) {
      Mtx was, now, inv, own;
      std::memcpy(was, old[size_t(par)].data(), sizeof(Mtx));
      std::memcpy(now, world[size_t(par)].data(), sizeof(Mtx));
      std::memcpy(own, old[i].data(), sizeof(Mtx));
      if (PSMTXInverse(was, inv) != 0) {
        PSMTXConcat(inv, own, own);
        PSMTXConcat(now, own, own);
        std::memcpy(world[i].data(), own, sizeof(Mtx));
      }
      moved[i] = 1;
    }
  }
}

} // namespace

extern "C" {

void portRemake3dCharMove(const RemakeCharMove* mv) { sMove = mv; }

int portRemake3dCharKind(const char* file, const char* anim) {
  const CharRow* c = moveRow(file, anim);
  if (c == nullptr) {
    return 0;
  }
  return std::strncmp(c->model, "character/pera/", 15) == 0 ? 1 : 2;
}

void portRemake3dCharAhead(const char* model) { modelAhead(model); }

int portRemake3dCharHasBack(const char* file, const char* anim, const char* backFile) {
  const CharRow* c = moveRow(file, anim);
  const char* path = c != nullptr ? moveBackPath(*c, backFile) : nullptr;
  if (path == nullptr) {
    return 0;
  }
  Model* m = rowModelAt(*c, path);
  if (m == nullptr || m == rowModelAt(*c, nullptr)) {
    return 0; // (the copy has no such file)
  }
  static std::unordered_map<std::string, unsigned> ready; // by model file: the room its pictures were made ready in
  unsigned& gen = ready.emplace(m->file, sRoomGen - 1).first->second;
  if (gen != sRoomGen) {
    gen = sRoomGen;
    warmTextures(*m);
  }
  return 1;
}

} // extern "C"
