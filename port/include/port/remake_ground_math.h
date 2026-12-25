#ifndef PORT_REMAKE_GROUND_MATH_H
#define PORT_REMAKE_GROUND_MATH_H
// The remake look's ground effects as plain C++ (header only, no game calls): the names of the player's own effect
// table read into what each is for (an action, a surface, a paper form, a place), the search among them, and the
// room's water surfaces and named patches looked up by place. tests/port/remake_ground_test.inc runs it on names and
// shapes it makes up; port/settings/hd/remake_fx.cpp and remake_3d_api/ground.inc feed it the player's files.
// Words are compared by their "#p" keys (port/remake_names.h): no name of the remake's is written here.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

#include "port/remake_ground.h"

namespace rgnd {

struct Word {
  const char* key; // "#p" + 16 hex: the FNV-1a of the word
  size_t len;      // its length
  int value;
};

inline uint64_t hashOf(const char* s, size_t n) {
  uint64_t h = 0xcbf29ce484222325ull;
  for (size_t i = 0; i < n; i++) {
    h = (h ^ uint8_t(s[i])) * 0x100000001b3ull;
  }
  return h;
}
inline bool startsWith(const char* s, const Word& w) {
  return strnlen(s, w.len) == w.len && hashOf(s, w.len) == std::strtoull(w.key + 2, nullptr, 16);
}

// the words an effect's name is made of, in the order they stand
struct Words {
  Word prefix;
  std::vector<Word> labels, layers, objects, surfaces, styles;
};
inline const Words& words() {
  static const Words w = {{"#p03b4c149d15a160f", 12, 0},
                          {{"#p0884dfac6228806d", 12, PORT_GROUND_HAMMER},
                           {"#p087f2197e7479fe0", 11, PORT_GROUND_WALL},
                           {"#p2fa9d8710b089a3c", 7, PORT_GROUND_LAND},
                           {"#p8904bd022d8e7e10", 4, PORT_GROUND_WALK},
                           {"#p86b1da6d15abb07e", 10, PORT_GROUND_IN},
                           {"#p7a3ecd5bc8a4dbbf", 11, PORT_GROUND_OUT},
                           {"#p19436f3df3080083", 16, PORT_GROUND_STAND},
                           {"#p4ff28bef0ed39bab", 12, PORT_GROUND_MOVE}},
                          {{"#pb8b25c1a0c57bf79", 3, 1}},
                          {{"#p90dc2ff9cd4ee436", 5, 1}},
                          {{"#p139200afa0695967", 5, PORT_GROUND_PLAIN},
                           {"#pb12883fb6b36e542", 4, PORT_GROUND_GRASS},
                           {"#p8300b224ee074d12", 4, PORT_GROUND_SNOW},
                           {"#pb45f564751a7db49", 12, PORT_GROUND_FLOWERS},
                           {"#p006032a9b6b44ec7", 11, PORT_GROUND_WHEAT},
                           {"#p938ab4b2f4fb10d0", 5, PORT_GROUND_WATER},
                           {"#p0e59ba6f6240537e", 9, PORT_GROUND_DEEP},
                           {"#p36b9e55d2a6298a4", 12, PORT_GROUND_PUDDLE},
                           {"#pf056c1e558d3400b", 9, PORT_GROUND_SOAP}},
                          {{"#pda89d00e1b71df59", 5, PORT_GROUND_PAPER},
                           {"#pca7ff42bef53d77e", 4, PORT_GROUND_ROLL},
                           {"#pf5197db2d5f2926a", 6, PORT_GROUND_TURN_IN},
                           {"#p93b38b71b79d98c1", 6, PORT_GROUND_TURN_OUT}}};
  return w;
}

// what one effect's name says
struct Name {
  int act = -1, surface = -1, style = 0;
  bool painted = false; // the background layer's
  std::string object;   // for one placed object's water ("" any)
  std::string place;    // for one room or one area ("" any)
};

// a word that ends at the name's end or at an underscore; at moves past both
inline bool take(const char*& at, const Word& w) {
  if (!startsWith(at, w) || (at[w.len] != '\0' && at[w.len] != '_')) {
    return false;
  }
  at += w.len;
  return true;
}
inline bool takeAny(const char*& at, const std::vector<Word>& ws, int& value) {
  const char* p = at;
  if (*p == '_') {
    p++;
  }
  for (const Word& w : ws) {
    if (take(p, w)) {
      at = p;
      value = w.value;
      return true;
    }
  }
  return false;
}
// "abc" or "abc_12"
inline bool isPlace(const char* s) {
  for (int i = 0; i < 3; i++) {
    if (s[i] < 'a' || s[i] > 'z') {
      return false;
    }
  }
  return s[3] == '\0' ||
         (s[3] == '_' && s[4] >= '0' && s[4] <= '9' && s[5] >= '0' && s[5] <= '9' && s[6] == '\0');
}

// false: not a ground effect's name, or one that says something this reader doesn't know (never guessed at)
inline bool parse(const std::string& s, Name& out, const Words& w = words()) {
  out = Name{};
  const char* at = s.c_str();
  if (!startsWith(at, w.prefix)) {
    return false;
  }
  at += w.prefix.len;
  if (*at == '_' || !takeAny(at, w.labels, out.act)) {
    return false;
  }
  for (const Word& l : w.layers) { // (its key holds the underscore before it)
    const char* p = at;
    if (take(p, l)) {
      at = p;
      out.painted = true;
      break;
    }
  }
  for (const Word& o : w.objects) {
    if (*at == '_' && startsWith(at + 1, o)) {
      const char* p = at + 1 + o.len;
      while (*p != '\0' && *p != '_') {
        p++;
      }
      out.object.assign(at + 1, p);
      at = p;
      break;
    }
  }
  takeAny(at, w.surfaces, out.surface);
  takeAny(at, w.styles, out.style);
  if (*at == '\0') {
    return true;
  }
  if (*at != '_' || !isPlace(at + 1)) {
    return false;
  }
  out.place = at + 1;
  return true;
}

// the table's ground effects by what they are for
class Index {
public:
  void add(const std::string& name, int record, const Words& w = words()) {
    Name n;
    if (parse(name, n, w)) {
      by_.emplace(key(n), record);
    }
  }
  size_t size() const { return by_.size(); }
  // the record for an action on a surface: first the object's own water, then the surface, then plain ground, then
  // the action alone; each for this room, then its area, then anywhere. The loops and the going in and out have no
  // object's own. -1: none
  int find(int act, bool painted, int surface, int style, const std::string& object, const std::string& room) const {
    const bool once = act <= PORT_GROUND_WALK;
    Name n;
    n.act = act;
    n.painted = painted && once;
    int r;
    n.surface = surface;
    n.style = style;
    if (once && !object.empty()) {
      n.object = object;
      if ((r = placed(n, room)) >= 0) {
        return r;
      }
      n.object.clear();
    }
    if ((r = placed(n, room)) >= 0) {
      return r;
    }
    n.surface = PORT_GROUND_PLAIN;
    if (surface != PORT_GROUND_PLAIN && (r = placed(n, room)) >= 0) {
      return r;
    }
    n.surface = -1;
    n.style = 0;
    return placed(n, room);
  }

private:
  std::unordered_map<std::string, int> by_;
  static std::string key(const Name& n) {
    std::string k = {char('a' + n.act), n.painted ? '1' : '0', char('a' + n.surface + 1), char('a' + n.style)};
    return k + n.object + "/" + n.place;
  }
  int placed(Name& n, const std::string& room) const {
    const std::string places[3] = {room, room.substr(0, room.find('_')), ""};
    for (const std::string& p : places) {
      n.place = p;
      if (const auto it = by_.find(key(n)); it != by_.end()) {
        return it->second;
      }
    }
    return -1;
  }
};

// ------------------------------------------------------------------------------------- the room's surfaces ---
struct Tri {
  float v[3][3]; // the GameCube room's units
  uint8_t surface;
  int16_t object; // the placed object it belongs to (the caller's number), -1 the room's own
};

// the surfaces binned by place, seen from above
class Surfaces {
public:
  std::vector<Tri> tris;
  void build() {
    start_.clear();
    items_.clear();
    if (tris.empty()) {
      return;
    }
    float hi[2] = {-1e30f, -1e30f};
    lo_[0] = lo_[1] = 1e30f;
    for (const Tri& t : tris) {
      for (const auto& v : t.v) {
        lo_[0] = std::min(lo_[0], v[0]), lo_[1] = std::min(lo_[1], v[2]);
        hi[0] = std::max(hi[0], v[0]), hi[1] = std::max(hi[1], v[2]);
      }
    }
    size_ = std::max(40.0f, std::max(hi[0] - lo_[0], hi[1] - lo_[1]) / float(kSide) + 0.01f);
    start_.assign(size_t(kSide) * kSide + 1, 0);
    for (int pass = 0; pass < 2; pass++) { // (counted, then filled)
      for (size_t i = 0; i < tris.size(); i++) {
        int c[4];
        cells(tris[i], c);
        for (int z = c[2]; z <= c[3]; z++) {
          for (int x = c[0]; x <= c[1]; x++) {
            const size_t k = size_t(z) * kSide + size_t(x);
            if (pass == 0) {
              start_[k + 1]++;
            } else {
              items_[fill_[k]++] = uint32_t(i);
            }
          }
        }
      }
      if (pass == 0) {
        for (size_t k = 1; k < start_.size(); k++) {
          start_[k] += start_[k - 1];
        }
        items_.resize(start_.back());
        fill_.assign(start_.begin(), start_.end() - 1);
      }
    }
    fill_.clear();
    fill_.shrink_to_fit();
  }
  // the lowest surface between y0 and y1 over (x, z) that shown(object) lets count; nullptr: none
  template <class Shown> const Tri* at(float x, float z, float y0, float y1, float& y, Shown shown) const {
    const Tri* best = nullptr;
    if (start_.empty()) {
      return nullptr;
    }
    const float fx = (x - lo_[0]) / size_, fz = (z - lo_[1]) / size_;
    if (!(fx >= 0.0f && fz >= 0.0f && fx < float(kSide) && fz < float(kSide))) {
      return nullptr;
    }
    const size_t k = size_t(fz) * kSide + size_t(fx);
    for (uint32_t i = start_[k]; i < start_[k + 1]; i++) {
      const Tri& t = tris[items_[i]];
      float h;
      if (heightAt(t, x, z, h) && h >= y0 && h <= y1 && (best == nullptr || h < y) && shown(int(t.object))) {
        best = &t;
        y = h;
      }
    }
    return best;
  }
  static bool heightAt(const Tri& t, float x, float z, float& h) {
    const float ax = t.v[1][0] - t.v[0][0], az = t.v[1][2] - t.v[0][2], bx = t.v[2][0] - t.v[0][0],
                bz = t.v[2][2] - t.v[0][2], px = x - t.v[0][0], pz = z - t.v[0][2];
    const float d = ax * bz - az * bx;
    if (std::fabs(d) < 1e-6f) {
      return false; // (seen edge on: a waterfall's sheet)
    }
    const float u = (px * bz - pz * bx) / d, v = (ax * pz - az * px) / d;
    if (u < -1e-4f || v < -1e-4f || u + v > 1.0002f) {
      return false;
    }
    h = t.v[0][1] + u * (t.v[1][1] - t.v[0][1]) + v * (t.v[2][1] - t.v[0][1]);
    return true;
  }

private:
  static constexpr int kSide = 64;
  float lo_[2] = {}, size_ = 1.0f;
  std::vector<uint32_t> start_, items_, fill_;
  void cells(const Tri& t, int c[4]) const {
    for (int k = 0; k < 2; k++) {
      const int a = k * 2;
      const float mn = std::min({t.v[0][a], t.v[1][a], t.v[2][a]}), mx = std::max({t.v[0][a], t.v[1][a], t.v[2][a]});
      c[a] = std::clamp(int((mn - lo_[k]) / size_), 0, kSide - 1);
      c[a + 1] = std::clamp(int((mx - lo_[k]) / size_), 0, kSide - 1);
    }
  }
};

} // namespace rgnd
#endif
