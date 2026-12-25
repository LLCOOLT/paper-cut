#pragma once
// The remake look's timed light changes, as plain numbers: how long a change runs, how its values move, and (further
// down) when a house's lamps and light change with its door. No game or GPU calls, so
// tests/port/remake_lightfade_test.inc runs it natively; used by port/settings/hd/room_params.cpp and remake_3d.cpp.
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace rlfade {

// a change's length in game frames (60 a second): its seconds x 60, not rounded; under one whole frame it is none at
// all and the change is made at once (0)
inline float changeFrames(float seconds) {
  const float f = seconds * 60.0f;
  return std::trunc(f) <= 0.0f ? 0.0f : f;
}

inline float lerp(float a, float b, float t) { return a + (b - a) * t; }
// an azimuth the short way round, exactly the target's at the end
inline float lerpAngle(float a, float b, float t) {
  if (t >= 1.0f) {
    return b;
  }
  float d = std::fmod(b - a, 360.0f);
  d = d > 180.0f ? d - 360.0f : d < -180.0f ? d + 360.0f : d;
  return a + d * t;
}
// a switch blends as 0/1 and is on wherever the blend is not exactly 0: on at the first frame, off only at the end
inline bool lerpOn(bool a, bool b, float t) { return lerp(a ? 1.0f : 0.0f, b ? 1.0f : 0.0f, t) != 0.0f; }
// a value the settings keep as a whole number: blended, then cut
inline float lerpWhole(float a, float b, float t) { return std::trunc(lerp(a, b, t)); }
// the probes' light while the two ends' probe sets differ: down to a fifth of a's by the middle, where the sets swap,
// then up from a fifth of b's
inline float dip(float a, float b, float t) {
  return t < 0.5f ? lerp(a, 0.2f * a, t / 0.5f) : lerp(0.2f * b, b, (t - 0.5f) / 0.5f);
}

// ---- a house's light and its door ----
// The door's own times (frames, the player's house-door table). start: from the door opening to the moment the inside
// is shown, where the going-in waits begin.
struct DoorTimes {
  int start = 0;
  int lampWait = 0, lampLen = 0, subWait = 0, subLen = 0;                     // going in
  int closeLampWait = 0, closeLampLen = 0, closeSubWait = 0, closeSubLen = 0; // going out
};

// a house's lamps `at` frames after their wait began: the value they stand at and whether the change is over. No wait:
// over at once, whatever the length. Else, after the wait, straight from one to the other over the door's length (the
// straight line is ours; the wait and the length are the door's, read from the player's files)
struct LampFade {
  float value = 1.0f;
  bool begun = false, done = false;
};
inline LampFade lampFade(float from, float to, int wait, int doorLen, int at) {
  LampFade r;
  r.value = from;
  if (wait <= 0) {
    return at >= 0 ? LampFade{to, true, true} : r;
  }
  if (at < wait) {
    return r;
  }
  const float len = float(doorLen), elapsed = float(at - wait + 1);
  if (len <= 0.0f || elapsed >= len) {
    return LampFade{to, true, true};
  }
  return LampFade{lerp(from, to, elapsed / len), true, false};
}

// The houses of one room, from which one Mario is inside of (in) and, with none, whose door he is at (near), -1 none,
// once a game frame. Says when each house's lamps play their inside or outside clip, how bright they are till then, and
// when the room's light changes to the house's and back.
// what a room's light rests on outside its houses, for the way out of one: the slot an event left it on, else the one the
// room's script picked as it loaded, which may be read only later (so it is asked for on the way out)
class RoomSlot {
public:
  void load(const std::string& slot) { load_ = slot; }
  void outside() { in_ = false; }
  // into a house from the room (from one house into another: the room's stays); held: the event's slot, "" none
  void enter(const std::string& held) {
    if (!in_) {
      in_ = true;
      held_ = held;
    }
  }
  // out to the room again: the slot to go back to
  std::string leave() {
    const std::string s = in_ && !held_.empty() ? held_ : load_;
    in_ = false;
    return s.empty() ? "default" : s;
  }
  // an event's slot that waits outside while he is in a house
  bool waits(const std::string& held) const { return in_ && !held_.empty() && held == held_; }

private:
  bool in_ = false;
  std::string load_, held_;
};

class DoorLights {
public:
  struct Lamps {
    bool in = false;      // the clip last asked for: the inside one, or the outside one
    float value = 0.0f;   // the brightness given with it
    unsigned serial = 0;  // (counts the asks over all houses: a new one is a new number)
    bool fading = false;  // before the next ask: the lamps at `fade` on what plays now
    float fade = 1.0f;
  };
  struct Change {
    int house = -1;       // to this house's light; -1: back to the room's own
    int frames = 0;       // over this long
    bool out = false;     // (a house's door closed: back to `house` or the room)
    int from = -1;        // (out: the house left)
  };
  static constexpr int kGrace = 12; // a house he is in this soon after the room's load was on already: at once

  void reset(int count) {
    houses_.assign(size_t(std::max(count, 0)), House{});
    changes_.clear();
    clock_ = 0;
    at_ = -1;
    for (House& h : houses_) {
      h.lamps.serial = ++serial_; // (outside as the room loads: the outside clip, no light)
    }
  }

  void step(int in, int near, const std::vector<DoorTimes>& times) {
    const int n = int(houses_.size());
    in = in < n ? in : -1;
    // (while he stands at one house's door another's box may come nearer: the first stays)
    int at = in >= 0 ? in : at_ >= 0 && near >= 0 ? at_ : near < n ? near : -1;
    if (at != at_) {
      if (at_ >= 0 && at >= 0 && in >= 0 && houses_[size_t(at_)].phase == kIn && houses_[size_t(at)].phase != kIn) {
        houses_[size_t(at)].parent = at_; // (straight from one house into another: a room inside it, it stays on)
      } else {
        for (int h = at_; h >= 0 && h != at;) {
          const int up = houses_[size_t(h)].parent;
          // (out of a room inside a house and out of the house at once: one change, to the room's own light)
          leave(h, up == at || up < 0, up == at ? at : -1);
          h = up;
        }
      }
      if (at >= 0 && houses_[size_t(at)].phase != kIn) {
        House& h = houses_[size_t(at)];
        h.phase = kOpen;
        h.t = clock_;
      }
      at_ = at;
    }
    for (int i = 0; i < n; i++) {
      House& h = houses_[size_t(i)];
      const DoorTimes& d = times[size_t(i)];
      if (h.phase == kOpen && i == in && clock_ < kGrace) {
        h.phase = kIn;
        h.lampsDue = h.subDue = false;
        ask(h, true, 1.0f);
        changes_.push_back(Change{i, 0, false, -1});
      } else if (h.phase == kOpen && (i == in || clock_ - h.t >= d.start)) {
        h.phase = kIn;
        h.t = clock_;
        h.lampsDue = h.subDue = true;
      }
      const int since = clock_ - h.t;
      if (h.lampsDue && (h.phase == kIn || h.phase == kOut)) {
        const bool goIn = h.phase == kIn;
        const LampFade f = goIn ? lampFade(0.0f, 1.0f, d.lampWait, d.lampLen, since)
                                : lampFade(1.0f, 0.0f, d.closeLampWait, d.closeLampLen, since);
        h.lamps.fading = f.begun && !f.done;
        h.lamps.fade = f.value;
        if (f.done) {
          h.lampsDue = false;
          ask(h, goIn, goIn ? 1.0f : 0.0f);
        }
      }
      if (h.subDue && h.phase == kIn && since >= d.subWait) {
        h.subDue = false;
        changes_.push_back(Change{i, d.subLen, false, -1});
      } else if (h.subDue && h.phase == kOut && since >= d.closeSubWait) {
        h.subDue = false;
        if (at_ < 0 || at_ == h.back) { // (in or at another house by now: that one's change stands)
          changes_.push_back(Change{h.back, d.closeSubLen, true, i});
        }
      }
    }
    clock_++;
  }

  const Lamps& lamps(int house) const { return houses_[size_t(house)].lamps; }
  int count() const { return int(houses_.size()); }
  // the room's light changes due since the last call, in order
  std::vector<Change> take() {
    std::vector<Change> c;
    c.swap(changes_);
    return c;
  }

private:
  enum Phase { kOut, kOpen, kIn };
  struct House {
    Phase phase = kOut;
    int t = 0;           // when the phase's waits began
    int parent = -1;     // the house it is a room of
    int back = -1;       // (closing: the house to go back to, -1 the room)
    bool lampsDue = false, subDue = false;
    Lamps lamps;
  };
  void ask(House& h, bool in, float value) {
    h.lamps.in = in;
    h.lamps.value = value;
    h.lamps.serial = ++serial_;
    h.lamps.fading = false;
  }
  void leave(int i, bool change, int back) {
    House& h = houses_[size_t(i)];
    const bool was = h.phase == kIn;
    h.phase = kOut;
    h.parent = -1;
    // (left before the change to its light came: nothing to undo; the same for its lamps)
    h.subDue = change && was && !h.subDue;
    h.lampsDue = was;
    h.lamps.fading = false;
    h.back = back;
    h.t = clock_;
  }
  std::vector<House> houses_;
  std::vector<Change> changes_;
  int clock_ = 0, at_ = -1;
  unsigned serial_ = 0;
};

} // namespace rlfade
