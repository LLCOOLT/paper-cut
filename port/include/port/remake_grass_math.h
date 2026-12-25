#ifndef PORT_REMAKE_GRASS_MATH_H
#define PORT_REMAKE_GRASS_MATH_H
// Who bends the remake rooms' grass (port/settings/hd/remake_3d_grass.inc): the discs alive now, as plain C++ (header
// only, no game calls; tests/port/remake_ground_test.inc). A disc is a place, a reach and how many of the grass's
// steps it still presses; one step is two of the game's frames.
#include <cstddef>

namespace rgrs {

struct Disc {
  float pos[3]; // where its middle is
  float reach;  // how far it presses
  int who;      // someone's only disc (a new one takes its place), -1: one of a trail
  int steps;    // how many more steps it presses
  unsigned at;  // the frame it was last set
};

class Discs {
public:
  static constexpr size_t kMax = 48; // (ours, a frame's most: more are dropped)
  size_t count() const { return n_; }
  const Disc& operator[](size_t i) const { return d_[i]; }
  void clear() { n_ = 0; }
  bool set(const Disc& d) {
    for (size_t i = 0; d.who >= 0 && i < n_; i++) {
      if (d_[i].who == d.who) {
        d_[i] = d;
        return true;
      }
    }
    if (n_ >= kMax || d.reach <= 0.0f || d.steps <= 0) {
      return false;
    }
    d_[n_++] = d;
    return true;
  }
  // one step done: each presses one less; the spent ones go, and any not set for longer than its steps last
  void step(unsigned frame) {
    size_t k = 0;
    for (size_t i = 0; i < n_; i++) {
      Disc d = d_[i];
      if (--d.steps > 0 && frame - d.at < 256u) {
        d_[k++] = d;
      }
    }
    n_ = k;
  }

private:
  Disc d_[kMax];
  size_t n_ = 0;
};

} // namespace rgrs
#endif
