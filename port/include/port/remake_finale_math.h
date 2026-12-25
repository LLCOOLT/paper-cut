// The finale's light in the remake look (port/settings/hd/remake_finale.inc): the darkness scenes' timed values and
// the lamps' share, as plain arithmetic, tested on its own (tests/port/remake_finale_test.inc). What the values are
// and when they run is in the player's own settings files; nothing of them is kept here.
#pragma once

#include <algorithm>
#include <cmath>

namespace rfin {

// the values an event can move, in the order the sets number them; the last one moves the light's category
enum Value { kFarA = 0, kFarB, kFloor, kWall, kCategory, kValues };
constexpr int kMaxEvents = 6;

struct Event {
  float begin = 0.0f, end = 0.0f;
  bool locked[kValues] = {true, true, true, true, true}; // (a value the set says nothing about isn't moved)
  float from[kValues] = {}, to[kValues] = {};
  int category = 0; // 0 the set's resting light, n its nth
};

struct State {
  bool given[kValues] = {}; // an event has moved it: it is drawn, at its last value once the event is over
  float value[kValues] = {};
  int reached = 0;    // the category the light has wholly come to
  int toward = -1;    // the one it is on the way to (-1 none)
  float share = 0.0f; // how much of that way
};

// one step: the counter at c (it goes up one at a time, so an event's last picture is never jumped over)
inline void step(State& s, const Event* e, int n, float c) {
  for (int i = 0; i < n && i < kMaxEvents; i++) {
    if (c < e[i].begin || c > e[i].end) {
      continue;
    }
    const float span = e[i].end - e[i].begin;
    const float t = span > 0.0f ? (c - e[i].begin) / span : 1.0f;
    for (int v = 0; v < kValues; v++) {
      if (e[i].locked[v]) {
        continue;
      }
      const float x = e[i].from[v] + (e[i].to[v] - e[i].from[v]) * t;
      s.given[v] = true;
      s.value[v] = x;
      if (v != kCategory || e[i].category == s.reached) {
        continue;
      }
      s.toward = e[i].category;
      s.share = std::clamp(x, 0.0f, 1.0f);
      if (s.share >= 1.0f) {
        s.reached = s.toward;
        s.toward = -1;
        s.share = 0.0f;
      }
    }
  }
}

// the counter after `frames` game frames of a scene that began to count: one picture every second frame, held at last
inline int counterAt(int frames, int last) { return std::clamp(frames / 2, 0, last); }

// how much of the lamps' light there is while the stars come up: nothing before, then with the stars' own rise (the
// GameCube scene's cosine in and out over `riseMs`)
inline float lampShare(float ms, float riseMs) {
  if (ms <= 0.0f) {
    return 0.0f;
  }
  const float u = riseMs > 0.0f ? std::min(ms / riseMs, 1.0f) : 1.0f;
  return u >= 1.0f ? 1.0f : 0.5f * (1.0f - std::cos(3.14159265f * u));
}

} // namespace rfin
