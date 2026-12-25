// The remake look's timed light changes (port/include/port/remake_lightfade_math.h): their length, how values move,
// and when a house's lamps and light change. #included by remake_deferred_test.cpp, which calls test_lightfade() and
// owns the check helpers (near, yes).
#include "port/remake_csb.h"
#include "port/remake_lightfade_math.h"

#include <cstdint>
#include <cstring>
#include <vector>

static void test_lightfade() {
  using namespace rlfade;
  // the length: seconds x 60 as it is; under one whole frame, none
  near("fade length 0.5 s", changeFrames(0.5f), 30.0, 1e-5);
  near("fade length kept uncut", changeFrames(0.13f), 7.8, 1e-4);
  yes("fade length under a frame: at once", changeFrames(0.0166f) == 0.0f && changeFrames(0.0f) == 0.0f);
  yes("fade length just over a frame", changeFrames(0.0168f) > 1.0f);
  // the first frame is one step, no step is larger than another, the last is the target's own value
  {
    const float n = changeFrames(0.5f);
    float was = 2.0f, most = 0.0f;
    for (int f = 1; f <= 30; f++) {
      const float v = lerp(2.0f, 5.0f, float(f) / n);
      most = std::fmax(most, std::fabs(v - was));
      was = v;
    }
    near("fade biggest step", most, 3.0 / 30.0, 1e-5);
    near("fade last frame", was, 5.0, 1e-6);
  }
  // angles the short way round
  near("fade angle 350 to 10", lerpAngle(350.0f, 10.0f, 0.5f), 360.0, 1e-3);
  near("fade angle end", lerpAngle(350.0f, 10.0f, 1.0f), 10.0, 0.0);
  // switches: on from the first frame, off only at the end
  yes("fade switch on", lerpOn(false, true, 0.01f) && !lerpOn(false, true, 0.0f));
  yes("fade switch off", lerpOn(true, false, 0.99f) && !lerpOn(true, false, 1.0f));
  // whole numbers: blended, then cut
  near("fade whole", lerpWhole(8.0f, 16.0f, 0.45f), 11.0, 0.0);
  near("fade whole ends", lerpWhole(8.0f, 16.0f, 1.0f), 16.0, 0.0);
  // the dip while two probe sets swap
  near("fade dip start", dip(3.0f, 1.0f, 0.0f), 3.0, 1e-6);
  near("fade dip before the middle", dip(3.0f, 1.0f, 0.25f), 1.8, 1e-5);
  near("fade dip at the middle", dip(3.0f, 1.0f, 0.5f), 0.2, 1e-6);
  near("fade dip end", dip(3.0f, 1.0f, 1.0f), 1.0, 1e-6);

  // the box round a collision mesh: a file made here, two nodes, one with a vertex no face uses
  {
    std::vector<uint8_t> f(5, 0xFF);
    auto u32 = [&](uint32_t v) {
      for (int k = 0; k < 4; k++) {
        f.push_back(uint8_t(v >> (8 * k)));
      }
    };
    const uint32_t nodes = 2;
    u32(0x00010002), u32(nodes), u32(0), u32(10);
    f.resize(5 + 8 + 30 * nodes);
    u32(4), u32(0x00620061);
    f.resize(f.size() + 3); // (padding before the mark)
    const size_t mark = f.size();
    for (const char* c = "DEADBEEF"; *c != 0; c++) {
      f.push_back(uint8_t(*c));
    }
    f.resize(mark + 0x44);
    u32(4), u32(1);
    f.resize(mark + 0x88);
    const float v[12] = {-3, 1, 2, 5, 0, -7, 0, 4, 0, 1, -2, 9};
    for (float x : v) {
      uint32_t u;
      std::memcpy(&u, &x, 4);
      u32(u);
    }
    f.resize(f.size() + 24);
    float lo[3], hi[3];
    yes("map box read", remakeCsbBox(f.data(), f.size(), lo, hi) == 1);
    near("map box lo", lo[0] * 100 + lo[1] * 10 + lo[2], -300 - 20 - 7, 1e-4);
    near("map box hi", hi[0] * 100 + hi[1] * 10 + hi[2], 500 + 40 + 9, 1e-4);
    yes("map box cut short", remakeCsbBox(f.data(), f.size() - 30, lo, hi) == 0);
    yes("map box empty", remakeCsbBox(f.data(), 0, lo, hi) == 0);
  }

  // a house's lamps (every time here is made up): no wait, at once whatever the length; else held for the wait, then
  // a straight line over the length
  yes("house lamps no wait", lampFade(0.0f, 1.0f, 0, 7, 0).done && lampFade(0.0f, 1.0f, 0, 7, 0).value == 1.0f);
  near("house lamps wait holds", lampFade(1.0f, 0.0f, 30, 10, 29).value, 1.0, 0.0);
  near("house lamps first picture", lampFade(1.0f, 0.0f, 30, 10, 30).value, 0.9, 1e-6);
  yes("house lamps out at the end", lampFade(1.0f, 0.0f, 30, 10, 39).done && !lampFade(1.0f, 0.0f, 30, 10, 38).done);
  yes("house lamps no length after a wait", lampFade(1.0f, 0.0f, 5, 0, 5).done && !lampFade(1.0f, 0.0f, 5, 0, 4).begun);

  // the houses: 0 and 1 doors on a street, 2 a room inside 0
  const DoorTimes d{20, 0, 5, 2, 9, 12, 10, 7, 11}; // (made up)
  const std::vector<DoorTimes> doors(3, d);
  struct Seen {
    int house, frames, at;
    bool out;
  };
  auto run = [&](DoorLights& h, int in, int near, int frames, int& f, std::vector<Seen>& seen) {
    for (int i = 0; i < frames; i++, f++) {
      h.step(in, near, doors);
      for (const DoorLights::Change& c : h.take()) {
        seen.push_back({c.house, c.frames, f, c.out});
      }
    }
  };
  {
    // loaded on the street, to a door, in, out again
    DoorLights h;
    h.reset(3);
    int f = 0;
    std::vector<Seen> s;
    run(h, -1, -1, 100, f, s);
    yes("houses street: nothing", s.empty() && !h.lamps(0).in && h.lamps(0).value == 0.0f);
    run(h, -1, 0, 10, f, s); // (the door opens at 100)
    yes("houses door: not yet", s.empty() && !h.lamps(0).in);
    run(h, 0, -1, 30, f, s); // (inside from 110, before the door's own 20)
    yes("houses in: when first seen", s.size() == 1 && s[0].house == 0 && s[0].frames == 9 && s[0].at == 112 && !s[0].out);
    yes("houses in: lamps", h.lamps(0).in && h.lamps(0).value == 1.0f && !h.lamps(1).in);
    run(h, -1, 0, 20, f, s);
    yes("houses going out: the door still open", s.size() == 1 && h.lamps(0).in);
    run(h, -1, -1, 7, f, s); // (closes at 160)
    yes("houses out: lamps held", h.lamps(0).in && !h.lamps(0).fading);
    run(h, -1, -1, 10, f, s);
    yes("houses out: lamps fading", h.lamps(0).fading && h.lamps(0).fade > 0.0f && h.lamps(0).fade < 1.0f);
    run(h, -1, -1, 10, f, s);
    yes("houses out: lamps off", !h.lamps(0).in && h.lamps(0).value == 0.0f && !h.lamps(0).fading);
    yes("houses out: the room's light", s.size() == 2 && s[1].house == -1 && s[1].frames == 11 && s[1].at == 167 && s[1].out);
    // the door opened and left again
    run(h, -1, 1, 5, f, s);
    run(h, -1, -1, 40, f, s);
    yes("houses door only", s.size() == 2 && !h.lamps(1).in);
    // out of one door and in at the next before the first's change came: the second's alone
    run(h, 0, -1, 30, f, s);
    const size_t n = s.size();
    run(h, -1, -1, 2, f, s);
    run(h, 1, -1, 40, f, s);
    yes("houses next door", s.size() == n + 1 && s[n].house == 1);
  }
  {
    // already inside as the room loads: at once; then a room inside the house and back, then out of both
    DoorLights h;
    h.reset(3);
    int f = 0;
    std::vector<Seen> s;
    run(h, -1, -1, 3, f, s);
    run(h, 0, -1, 20, f, s);
    yes("houses load inside", s.size() == 1 && s[0].house == 0 && s[0].frames == 0 && s[0].at == 3 && h.lamps(0).in);
    run(h, 2, -1, 40, f, s);
    yes("houses room in a house", s.size() == 2 && s[1].house == 2 && h.lamps(0).in && h.lamps(2).in);
    run(h, 0, -1, 40, f, s);
    yes("houses back to the house", s.size() == 3 && s[2].house == 0 && s[2].out && h.lamps(0).in && !h.lamps(2).in);
    run(h, 2, -1, 40, f, s);
    run(h, -1, -1, 40, f, s);
    yes("houses out of both", s.size() == 5 && s[4].house == -1 && !h.lamps(0).in && !h.lamps(2).in);
  }

  // the room's own light, for the way out of a house
  {
    RoomSlot r;
    r.enter("");
    yes("room slot: none", r.leave() == "default");
    r.load("A");
    r.enter("");
    yes("room slot: the load's", r.leave() == "A");
    r.enter("B");
    yes("room slot: waits", r.waits("B") && !r.waits("A") && !r.waits(""));
    r.enter("C"); // (a room inside the house, after an event in it)
    yes("room slot: the event's before the load's", r.leave() == "B" && !r.waits("B"));
    r.enter("default");
    yes("room slot: an event's default", r.leave() == "default");
    RoomSlot late;
    late.enter(""); // (loaded inside, the script not read yet)
    late.load("A");
    yes("room slot: read later", late.leave() == "A");
    late.enter("B");
    late.outside(); // (another room loaded)
    late.load("");
    late.enter("");
    yes("room slot: another room", late.leave() == "default");
  }
}
