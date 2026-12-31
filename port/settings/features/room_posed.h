#pragma once

// The posed shapes' vertices of one frame of a remake room (room_deferred.cpp): one block, as they go into one GPU
// buffer. A room full of characters asks for tens of MB of it, every frame anew. So a frame's block is asked for at
// the last frame's size at once (it grew by half each time, with the old one still there), it never gets larger than
// what every GPU takes as one buffer, and a shape no memory is left for is left out of the frame's light, its model
// still drawn: an allocation nobody caught ended the game. What didn't fit isn't asked for again in that room (each
// time that fails, the game's place is written first: memory_ballast.h).
//
// tests/port/room_posed_test.cpp runs it with an allocator of its own.

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <new>
#include <vector>

namespace rposed {

constexpr size_t kMost = (size_t(256) << 20) / sizeof(float); // (WebGPU's own least limit of a buffer)

struct Room {
  size_t most = kMost; // (less once an allocation failed here)
  size_t last = 0;     // the last frame's
};

// n more floats (0) at the end of v; false: no room for them, v as it was
inline bool more(std::vector<float>& v, size_t n, Room& r) {
  const size_t want = v.size() + n;
  if (n > r.most || want > r.most) {
    return false;
  }
  const size_t ample = std::min(r.most, std::max({want, r.last + r.last / 8, v.capacity() + v.capacity() / 2}));
  for (const size_t cap : {ample, want}) {
    try {
      if (want > v.capacity()) {
        v.reserve(cap);
      }
      v.resize(want);
      return true;
    } catch (const std::bad_alloc&) {
      if (ample == want) {
        break;
      }
    }
  }
  r.most = v.size();
  return false;
}

// A shape's or a map's own copy, made as the room first draws it and kept: the same rule. What there was no memory for
// isn't asked for again in that room, nor anything as large
struct Copies {
  size_t most = SIZE_MAX; // (less than this many bytes)
};

// make(), which asks for about that many bytes; false: no memory for them (what it had made is let go by the caller)
template <class Make>
inline bool copy(size_t bytes, Copies& c, Make&& make) {
  if (bytes >= c.most) {
    return false;
  }
  try {
    make();
    return true;
  } catch (const std::bad_alloc&) {
    c.most = bytes;
    return false;
  }
}

} // namespace rposed
