// room_posed_test: a frame's posed vertices (port/settings/features/room_posed.h) when little memory is left, with an
// allocator of the test's own that gives no block above a limit.
//
//   clang++ -std=c++20 tests/port/room_posed_test.cpp        ("without": what happened before, std::bad_alloc)
#include "../../port/settings/features/room_posed.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

static size_t sLimit = SIZE_MAX, sLargest;
static int sAsked, sRefused, sFailed;

void* operator new(size_t n) {
  sAsked++;
  if (n > sLimit) {
    sRefused++;
    throw std::bad_alloc();
  }
  sLargest = std::max(sLargest, n);
  if (void* p = std::malloc(n != 0 ? n : 1)) {
    return p;
  }
  throw std::bad_alloc();
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, size_t) noexcept { std::free(p); }

static void expect(bool ok, const char* what) {
  sFailed += !ok;
  std::printf("%s: %s\n", ok ? "ok" : "FAIL", what);
}

int main(int argc, char** argv) {
  constexpr size_t kShape = 100000; // floats: 400 KB
  if (argc > 1 && std::strcmp(argv[1], "without") == 0) {
    std::vector<float> all;
    const std::vector<float> one(kShape);
    sLimit = size_t(8) << 20;
    try {
      for (int i = 0; i < 40; i++) {
        all.insert(all.end(), one.begin(), one.end());
      }
    } catch (const std::bad_alloc&) {
      std::printf("std::bad_alloc after %zu shapes: nobody caught it in the game\n", all.size() / kShape);
      return 1;
    }
    return 0;
  }
  rposed::Room room;
  {
    std::vector<float> v;
    int in = 0;
    for (int i = 0; i < 40; i++) {
      in += rposed::more(v, kShape, room);
      v[v.size() - 1] = 7.0f;
    }
    expect(in == 40 && v.size() == 40 * kShape && v[kShape - 1] == 7.0f, "plenty of memory: every shape, its place its own");
    room.last = v.size();
  }
  {
    std::vector<float> v;
    sAsked = 0;
    for (int i = 0; i < 40; i++) {
      rposed::more(v, kShape, room);
    }
    expect(sAsked == 1, "the next frame's block asked for once");
  }
  {
    // no block above 8 MB: 20 shapes and a little fit
    sLimit = size_t(8) << 20;
    room = {};
    std::vector<float> v;
    int in = 0;
    for (int i = 0; i < 40; i++) {
      in += rposed::more(v, kShape, room);
    }
    expect(in > 10 && in <= 20 && v.size() == size_t(in) * kShape, "little left: what fits, no more, and nothing thrown");
    room.last = v.size();
    sRefused = 0;
    std::vector<float> next;
    int again = 0;
    for (int i = 0; i < 40; i++) {
      again += rposed::more(next, kShape, room);
    }
    expect(again == in && sRefused <= 1, "the next frame: the same shapes, and not asked for one by one again");
    sLimit = SIZE_MAX;
  }
  {
    // the paper cast's copy of a few shapes has a room of its own: out of memory there leaves the frame's own alone,
    // and it asks for its own size, not for the whole frame's
    rposed::Room frame, copy;
    std::vector<float> all, few;
    for (int i = 0; i < 40; i++) {
      rposed::more(all, kShape, frame);
    }
    frame.last = all.size();
    sLargest = 0;
    expect(rposed::more(few, kShape, copy) && sLargest < 2 * kShape * sizeof(float), "a copy asks for its own size");
    sLimit = size_t(1) << 20;
    for (int i = 0; i < 40; i++) {
      rposed::more(few, kShape, copy);
    }
    sLimit = SIZE_MAX;
    std::vector<float> next;
    int in = 0;
    for (int i = 0; i < 40; i++) {
      in += rposed::more(next, kShape, frame);
    }
    expect(copy.most < rposed::kMost && in == 40, "a copy with no memory leaves the frame's shapes in the light");
  }
  {
    room = {};
    std::vector<float> v;
    expect(!rposed::more(v, rposed::kMost + 1, room) && v.empty(), "more than a GPU buffer holds: none of it");
    expect(!rposed::more(v, SIZE_MAX, room), "nor a size that wraps");
    expect(rposed::more(v, kShape, room), "the next shape still goes in");
  }
  {
    // a shape's or a map's own copy, made once: none for one too large, which isn't asked for again in the room
    rposed::Copies copies;
    std::vector<float> large, small;
    const auto ask = [&](std::vector<float>& v, size_t n) {
      return rposed::copy(n * sizeof(float), copies, [&] { v.assign(n, 1.0f); });
    };
    sLimit = size_t(1) << 20;
    sRefused = 0;
    bool got = false;
    for (int i = 0; i < 40; i++) { // (each frame it is drawn)
      got = ask(large, 10 * kShape) || got;
    }
    expect(!got && large.empty() && sRefused == 1, "a shape with no memory for its copy: left out, asked for once");
    expect(ask(small, kShape) && small.size() == kShape && small[kShape - 1] == 1.0f, "a smaller one has its own");
    sLimit = SIZE_MAX;
    copies = {};
    expect(ask(large, 10 * kShape) && large.size() == 10 * kShape, "the next room asks again");
  }
  std::printf("%s\n", sFailed == 0 ? "room_posed_test: ok" : "room_posed_test: FAILED");
  return sFailed != 0;
}
