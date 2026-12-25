// The finale's light (port/include/port/remake_finale_math.h): the timed list, the counter and the lamps' share.
// #included by remake_deferred_test.cpp, which calls test_finale() and owns the check helpers (near, yes).
#include "port/remake_finale_math.h"

static void test_finale() {
  using namespace rfin;
  // (numbers of our own: a hold of the resting light, a way to the first category, then one on to the second, and a
  // value that isn't the category's)
  Event e[3];
  e[0].begin = 0, e[0].end = 4, e[0].category = 0;
  e[0].locked[kCategory] = false, e[0].from[kCategory] = e[0].to[kCategory] = 1.0f;
  e[1].begin = 10, e[1].end = 30, e[1].category = 1;
  e[1].locked[kCategory] = false, e[1].to[kCategory] = 1.0f;
  e[1].locked[kFloor] = false, e[1].from[kFloor] = 5.0f, e[1].to[kFloor] = 9.0f;
  e[2].begin = 40, e[2].end = 50, e[2].category = 2;
  e[2].locked[kCategory] = false, e[2].to[kCategory] = 1.0f;
  State s;
  auto run = [&](int from, int to) {
    for (int c = from; c <= to; c++) {
      step(s, e, 3, float(c));
    }
  };
  run(0, 9);
  yes("finale: the category already reached is no change", s.reached == 0 && s.toward == -1);
  yes("finale: a held value is never drawn", !s.given[kFloor] && !s.given[kWall]);
  run(10, 20);
  yes("finale: on the way to the first", s.reached == 0 && s.toward == 1);
  near("finale: half of the way at half the time", s.share, 0.5, 1e-6);
  near("finale: another value on its own line", s.value[kFloor], 7.0, 1e-6);
  run(21, 30);
  yes("finale: wholly at the first", s.reached == 1 && s.toward == -1 && s.share == 0.0f);
  run(31, 45);
  near("finale: a value stays at its last after its event", s.value[kFloor], 9.0, 1e-6);
  yes("finale: from the first to the second", s.reached == 1 && s.toward == 2);
  run(46, 200);
  yes("finale: the second stays", s.reached == 2 && s.toward == -1);
  // a list that covers the start stands on its category at once
  State at0;
  Event one;
  one.end = 100, one.category = 1, one.locked[kCategory] = false;
  one.from[kCategory] = one.to[kCategory] = 1.0f;
  step(at0, &one, 1, 0.0f);
  yes("finale: at the start already there", at0.reached == 1);
  // an event with no length takes its end
  State z;
  one.end = 0, one.from[kCategory] = 0.0f;
  step(z, &one, 1, 0.0f);
  yes("finale: no length, its end", z.reached == 1);
  // the counter: a step every second frame, held at the last
  yes("finale: the counter", counterAt(0, 9) == 0 && counterAt(1, 9) == 0 && counterAt(2, 9) == 1 && counterAt(99, 9) == 9);
  // the lamps: none before the stars, all once they are up, evenly between
  near("finale: no lamps yet", lampShare(-16.0f, 3000.0f), 0.0, 0.0);
  near("finale: half", lampShare(1500.0f, 3000.0f), 0.5, 1e-5);
  near("finale: all", lampShare(3000.0f, 3000.0f), 1.0, 0.0);
}
