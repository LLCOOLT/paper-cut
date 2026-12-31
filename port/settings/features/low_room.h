// When a computer is short of memory (mem_guard.cpp): the rules alone, for memory_ballast_test.
#pragma once

#include <algorithm>

namespace portmem {

// The room (memory and page file together, MiB) under which the last steps down are taken: less than a big remake room
// takes as it loads, or a tenth of all that the computer may give out where that is less. (1536 MB, or 1024 under 6 GB
// of memory, was what an 8 GB computer with a browser open had left all the time: its page file is made larger as it
// fills up.) limit 0: unknown
constexpr unsigned lowRoom(unsigned limit) {
  return limit == 0 ? 1024u : std::min(1536u, limit / 10);
}

// Short in earnest: half of it. Only then the picture itself gets coarse (480 lines)
constexpr bool veryLow(unsigned room, unsigned low) { return room != 0 && room < low / 2; }

// The looks, one a second while the game plays. Three in a row: Windows makes its page file larger when it is nearly
// full, and the room is back a moment later
class LowRoomWatch {
 public:
  bool look(unsigned room, unsigned low) {
    looks_ = room != 0 && room < low ? looks_ + 1 : 0;
    return looks_ >= 3;
  }

 private:
  int looks_ = 0;
};

// At the door, where the lighter settings wait to be put on: they aren't needed any more when only the looks asked for
// them (not an allocation that failed, nor video memory that ran out) and the room is back
constexpr bool roomIsBack(bool looksOnly, unsigned room, unsigned low) { return looksOnly && room >= low; }

} // namespace portmem
