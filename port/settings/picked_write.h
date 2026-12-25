// A file written into a document the player's picker made (Android's "Save as": a content:// address, not a path).
// The document is there, empty, from the moment the picker closes: no .tmp beside it and no rename, as a path's file
// is written (portfile::writeAll did that until 0.7.1: every such file stayed at 0 bytes). So it is written in place,
// closed, then read back: an empty or short one is written again, and one that never holds the bytes is a failure the
// caller says, never a success (the document stays, though: pickedLeftover). Plain C++, the storage given by the caller: tests/port/picked_write_test.cpp.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

namespace portfile {

struct PickedStore {
  std::function<bool(const void* data, size_t size)> write; // the whole document written and closed; false: an error
  std::function<bool(std::vector<uint8_t>& out)> read;      // its bytes; false: it can't be opened for reading
  std::function<void(int ms)> wait;
};

enum class Picked {
  kWhole,     // read back, every byte
  kUnchecked, // written and closed without an error, but the place can't be read back
  kShort,     // no error, but the bytes aren't there
  kFailed,    // couldn't be written
};

inline bool pickedOk(Picked p) { return p == Picked::kWhole || p == Picked::kUnchecked; }

// kTries writes at most; after each, the read-back is waited for (an app such as a cloud drive takes the bytes through
// a pipe and has them a moment after the close)
inline Picked writePicked(const PickedStore& store, const void* data, size_t size) {
  constexpr int kTries = 3, kLooks = 8, kLookMs = 250;
  const uint8_t* bytes = static_cast<const uint8_t*>(data);
  Picked last = Picked::kFailed;
  for (int t = 0; t < kTries; t++) {
    if (t > 0) {
      store.wait(kLookMs);
    }
    if (!store.write(data, size)) {
      last = Picked::kFailed;
      continue;
    }
    for (int k = 0; k < kLooks; k++) {
      std::vector<uint8_t> back;
      if (!store.read(back)) {
        return Picked::kUnchecked;
      }
      if (back.size() == size && std::equal(back.begin(), back.end(), bytes)) {
        return Picked::kWhole;
      }
      store.wait(kLookMs);
    }
    last = Picked::kShort;
  }
  return last;
}

// After a write that failed: the document is removed only when it is certain to be the empty one the picker made. One
// written without an error stays, though its bytes were not seen in time (a cloud drive may show them later); so does one
// that can't be read, or has bytes: it may be a file the player had there before.
inline bool pickedLeftover(const PickedStore& store, Picked p) {
  std::vector<uint8_t> has;
  return p == Picked::kFailed && store.read(has) && has.empty();
}

} // namespace portfile
