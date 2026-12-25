// The ground effects (port/include/port/remake_ground_math.h): names read and searched with words made up here (the
// remake's own are keys in the header, never in plain), and the surfaces looked up by place. Included by
// remake_deferred_test.cpp after its check helpers (near, yes); test_ground() is called from its main().
#include "port/remake_ground_math.h"
#include "port/remake_grass_math.h"
#include "port/remake_prints_math.h"
#include <memory>

namespace groundtest {
// a made-up word as the header's tables hold one (the key text is kept for the run)
inline rgnd::Word word(const char* s, int value) {
  static std::vector<std::unique_ptr<std::string>> kept;
  char k[24];
  std::snprintf(k, sizeof k, "#p%016llx", (unsigned long long)rgnd::hashOf(s, std::strlen(s)));
  kept.push_back(std::make_unique<std::string>(k));
  return {kept.back()->c_str(), std::strlen(s), value};
}
inline rgnd::Tri flat(float x0, float z0, float x1, float z1, float y, int surface, int object) {
  return {{{x0, y, z0}, {x1, y, z0}, {x0, y, z1}}, uint8_t(surface), int16_t(object)};
}
} // namespace groundtest

static void test_ground() {
  using namespace groundtest;
  const rgnd::Words w = {word("Zz_", 0),
                         {word("Bonk", PORT_GROUND_HAMMER), word("Step", PORT_GROUND_WALK),
                          word("Ring_Still", PORT_GROUND_STAND), word("Ring", PORT_GROUND_MOVE)},
                         {word("_Far", 1)},
                         {word("Obj_", 1)},
                         {word("Flat", PORT_GROUND_PLAIN), word("Wet", PORT_GROUND_WATER), word("WetDeep", PORT_GROUND_DEEP)},
                         {word("Thin", PORT_GROUND_PAPER)}};
  rgnd::Name n;
  yes("ground name", rgnd::parse("Zz_Step_Wet_Thin_abc_12", n, w) && n.act == PORT_GROUND_WALK &&
                         n.surface == PORT_GROUND_WATER && n.style == PORT_GROUND_PAPER && n.place == "abc_12" &&
                         !n.painted && n.object.empty());
  yes("ground longest word", rgnd::parse("Zz_Ring_Still_WetDeep", n, w) && n.act == PORT_GROUND_STAND &&
                                 n.surface == PORT_GROUND_DEEP);
  yes("ground object", rgnd::parse("Zz_Step_Obj_PailA_Wet", n, w) && n.object == "Obj_PailA" &&
                           n.surface == PORT_GROUND_WATER);
  yes("ground painted", rgnd::parse("Zz_Bonk_Far_Flat", n, w) && n.painted && n.surface == PORT_GROUND_PLAIN);
  yes("ground bare", rgnd::parse("Zz_Bonk", n, w) && n.surface == -1);
  yes("ground unknown word left out", !rgnd::parse("Zz_Step_Mud", n, w) && !rgnd::parse("Zz_Steps", n, w) &&
                                          !rgnd::parse("Yy_Step_Wet", n, w) && !rgnd::parse("Zz_Step_Wet_abcd", n, w));

  rgnd::Index ix;
  const char* const names[] = {"Zz_Bonk",      "Zz_Bonk_Wet",          "Zz_Bonk_Wet_abc", "Zz_Bonk_Wet_abc_12",
                               "Zz_Step_Flat", "Zz_Step_Obj_PailA_Wet", "Zz_Ring_Wet",     "Zz_Ring_Wet_Thin",
                               "Zz_Step_Mud"};
  for (int i = 0; i < 9; i++) {
    ix.add(names[i], i, w);
  }
  yes("ground index size", ix.size() == 8);
  const auto find = [&](int act, int surface, int style, const char* object, const char* room) {
    return ix.find(act, false, surface, style, object, room);
  };
  yes("ground room first", find(PORT_GROUND_HAMMER, PORT_GROUND_WATER, 0, "", "abc_12") == 3);
  yes("ground then area", find(PORT_GROUND_HAMMER, PORT_GROUND_WATER, 0, "", "abc_13") == 2);
  yes("ground then anywhere", find(PORT_GROUND_HAMMER, PORT_GROUND_WATER, 0, "", "xyz_00") == 1);
  yes("ground then bare", find(PORT_GROUND_HAMMER, PORT_GROUND_SNOW, 0, "", "abc_12") == 0);
  yes("ground object first", find(PORT_GROUND_WALK, PORT_GROUND_WATER, 0, "Obj_PailA", "abc_12") == 5);
  yes("ground object unknown", find(PORT_GROUND_WALK, PORT_GROUND_WATER, 0, "Obj_PailB", "abc_12") == 4);
  yes("ground form", find(PORT_GROUND_MOVE, PORT_GROUND_WATER, PORT_GROUND_PAPER, "", "abc_12") == 7);
  yes("ground form missing", find(PORT_GROUND_MOVE, PORT_GROUND_WATER, PORT_GROUND_ROLL, "", "abc_12") == -1);
  yes("ground loop none", find(PORT_GROUND_STAND, PORT_GROUND_WATER, 0, "", "abc_12") == -1);
  yes("ground painted none", ix.find(PORT_GROUND_WALK, true, PORT_GROUND_PLAIN, 0, "", "abc_12") == -1);

  rgnd::Surfaces s;
  float y = 0.0f;
  const auto all = [](int) { return true; };
  yes("ground no surfaces", s.at(0, 0, -100, 100, y, all) == nullptr);
  s.tris = {flat(0, 0, 100, 100, 10, PORT_GROUND_WATER, -1), flat(0, 0, 100, 100, 30, PORT_GROUND_DEEP, 4),
            flat(5000, 5000, 5100, 5100, 0, PORT_GROUND_SOAP, 1),
            {{{0, 0, 0}, {0, 50, 0}, {0, 0, 50}}, PORT_GROUND_DEEP, -1}}; // (the last stands upright)
  s.build();
  const rgnd::Tri* t = s.at(20, 20, 0, 40, y, all);
  yes("ground lowest", t != nullptr && t->surface == PORT_GROUND_WATER && y == 10.0f);
  t = s.at(20, 20, 11, 40, y, all);
  yes("ground from his feet", t != nullptr && t->object == 4 && y == 30.0f);
  yes("ground hidden object", s.at(20, 20, 11, 40, y, [](int o) { return o != 4; }) == nullptr);
  yes("ground outside the face", s.at(80, 80, 0, 40, y, all) == nullptr);
  yes("ground outside the room", s.at(-50, 20, 0, 40, y, all) == nullptr && s.at(9000, 20, 0, 40, y, all) == nullptr);
  yes("ground far cell", s.at(5010, 5010, -1, 1, y, all) != nullptr);

  yes("ground tube", portRemakeGroundTube(0, 20) == 1.0f && portRemakeGroundTube(10, 20) == 1.0f &&
                         portRemakeGroundTube(20, 20) == 0.0f && portRemakeGroundTube(5, 0) == 0.0f);
  near("ground tube over his middle", portRemakeGroundTube(15, 20), 2.0 / 3.0, 1e-5);
}

static void test_grass() {
  rgrs::Discs d;
  yes("grass one each", d.set({{0, 0, 0}, 1, 3, 1, 10}) && d.set({{5, 0, 0}, 1, 3, 1, 11}) && d.count() == 1 &&
                            d[0].pos[0] == 5.0f);
  yes("grass trail", d.set({{1, 0, 0}, 1, -1, 2, 11}) && d.set({{2, 0, 0}, 1, -1, 2, 11}) && d.count() == 3);
  d.step(12);
  yes("grass spent", d.count() == 2 && d[0].pos[0] == 1.0f && d[1].pos[0] == 2.0f);
  d.step(13);
  yes("grass all spent", d.count() == 0);
  yes("grass no reach", !d.set({{0, 0, 0}, 0, -1, 2, 13}) && !d.set({{0, 0, 0}, 1, -1, 0, 13}));
  size_t taken = 0;
  for (int i = 0; i < 100; i++) {
    taken += d.set({{0, 0, 0}, 1, -1, 9, 13}) ? 1 : 0;
  }
  yes("grass at most", taken == rgrs::Discs::kMax && d.count() == rgrs::Discs::kMax);
  d.step(2000);
  yes("grass left behind", d.count() == 0);
}

static void test_prints() {
  Walker w{};
  int made = 0;
  unsigned f = 100;
  yes("prints first frame", printWalk(&w, 1, 0, 0, 0, 0, 10, f) == 0);
  // 2 units of the caller's a frame at 10 a remake unit: 0.2 a frame, a walk; the gap of frames holds it back
  for (int i = 1; i <= 60; i++) {
    made += printWalk(&w, 1, 0, float(i) * 2.0f, 5, 0, 10, ++f);
  }
  yes("prints walking", made == 5);
  yes("prints feet in turn", w.ring[0].side != w.ring[1].side && w.ring[1].side != w.ring[2].side &&
                                 w.ring[0].pos[2] * w.ring[1].pos[2] < 0.0f);
  near("prints off the middle", std::fabs(w.ring[0].pos[2]), PRINTS_SIDE * 10.0, 1e-4);
  // the toes (-z of the picture) go the walker's way and the right foot lies on its right, all four ways
  for (int way = 0; way < 4; way++) {
    static const float kX[4] = {1, -1, 0, 0}, kZ[4] = {0, 0, 1, -1};
    Walker q{};
    unsigned t = 100;
    for (int i = 0; i < 40; i++) {
      printWalk(&q, 1, 0, kX[way] * float(i) * 2.0f, 0, kZ[way] * float(i) * 2.0f, 10, ++t);
    }
    const Print& r = q.ring[0].side ? q.ring[0] : q.ring[1];
    near("prints toes x", -std::sin(r.yaw), kX[way], 1e-5);
    near("prints toes z", -std::cos(r.yaw), kZ[way], 1e-5);
    // (seen from above with -z ahead, +x is the right hand)
    yes("prints right foot", r.side == 1 && r.pos[0] * -kZ[way] + r.pos[2] * kX[way] > 0.0f);
  }
  near("prints height", w.ring[0].pos[1], 5.0, 0);
  made = 0;
  for (int i = 0; i < 60; i++) {
    made += printWalk(&w, 1, 0, 120, 5, 0, 10, ++f);
  }
  yes("prints none standing", made == 0);
  yes("prints none on a warp", printWalk(&w, 1, 0, 900, 5, 0, 10, ++f) == 0 && w.gone == 0.0f);
  yes("prints none in the air", printWalk(&w, 0, 0, 910, 5, 0, 10, ++f) == 0 &&
                                    printWalk(&w, 1, 0, 960, 5, 0, 10, ++f) == 0);
  // five minutes of walking: never more than the ring, and every one gone in time
  for (int i = 0; i < 18000; i++) {
    printWalk(&w, 1, 0, 960.0f + float(i % 2000) * 3.0f, 5, 0, 10, ++f);
  }
  int live = 0;
  for (const Print& p : w.ring) {
    live += printShown(&p, f) > 0.0f ? 1 : 0;
  }
  yes("prints at most", live > 0 && live <= PRINTS_EACH);
  live = 0;
  for (const Print& p : w.ring) {
    live += printShown(&p, f + PRINTS_LIFE) > 0.0f ? 1 : 0;
  }
  yes("prints fade out", live == 0);
  const Print half{{0, 0, 0}, 0, 0, 0, 0, 1};
  near("prints fade evenly", printShown(&half, 51), 0.8, 1e-5);
}
