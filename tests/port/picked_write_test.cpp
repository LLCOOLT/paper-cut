// Host unit test for a file saved into a document the player's picker made (port/settings/picked_write.h): an empty or
// short one is written again or said, never taken as saved. The storage is made up here.
#include "../../port/settings/picked_write.h"

#include <cstdio>

using portfile::Picked;

static int sFailures, sChecks;
#define CHECK(c)                                                                       \
  do {                                                                                 \
    sChecks++;                                                                         \
    if (!(c)) {                                                                        \
      sFailures++;                                                                     \
      std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c);       \
    }                                                                                  \
  } while (0)

// a document: the first `errors` writes fail, the first `empty` keep nothing, the first `cut` keep half; the bytes show
// after `late` looks; unreadable when !reads
struct Doc {
  int errors = 0, empty = 0, cut = 0, late = 0;
  bool reads = true;
  int writes = 0, looks = 0, waited = 0;
  std::vector<uint8_t> has;

  portfile::PickedStore store() {
    return {[this](const void* d, size_t n) {
              const uint8_t* b = static_cast<const uint8_t*>(d);
              const int w = writes++;
              looks = 0;
              if (w < errors) {
                return false;
              }
              has.assign(b, b + (w < empty ? 0 : w < cut ? n / 2 : n));
              return true;
            },
            [this](std::vector<uint8_t>& out) {
              if (!reads) {
                return false;
              }
              out = looks++ < late ? std::vector<uint8_t>() : has;
              return true;
            },
            [this](int ms) { waited += ms; }};
  }
};

int main() {
  std::vector<uint8_t> zip(5000);
  for (size_t i = 0; i < zip.size(); i++) {
    zip[i] = static_cast<uint8_t>(i * 7);
  }
  const auto save = [&zip](Doc& d) { return portfile::writePicked(d.store(), zip.data(), zip.size()); };
  {
    Doc d;
    CHECK(save(d) == Picked::kWhole && d.has == zip && d.writes == 1 && d.waited == 0);
  }
  { // empty once (the 0-byte report): written again
    Doc d;
    d.empty = 1;
    CHECK(save(d) == Picked::kWhole && d.has == zip && d.writes == 2);
  }
  { // cut short twice, then whole
    Doc d;
    d.cut = 2;
    CHECK(save(d) == Picked::kWhole && d.has == zip && d.writes == 3);
  }
  { // always empty: said, never saved
    Doc d;
    d.empty = 99;
    const Picked p = save(d);
    CHECK(p == Picked::kShort && !portfile::pickedOk(p) && d.writes == 3);
    CHECK(!portfile::pickedLeftover(d.store(), p)); // (a slow place looks the same: it stays)
  }
  { // never opens
    Doc d;
    d.errors = 99;
    const Picked p = save(d);
    CHECK(p == Picked::kFailed && !portfile::pickedOk(p) && d.writes == 3);
    CHECK(portfile::pickedLeftover(d.store(), p)); // (the picker's own, empty)
  }
  { // never opens, over a file the player had there
    Doc d;
    d.errors = 99;
    d.has.assign(10, 7);
    const Picked p = save(d);
    CHECK(p == Picked::kFailed && !portfile::pickedLeftover(d.store(), p) && d.has.size() == 10);
  }
  { // never opens, and can't be looked at
    Doc d;
    d.errors = 99;
    d.reads = false;
    const Picked p = save(d);
    CHECK(p == Picked::kFailed && !portfile::pickedLeftover(d.store(), p));
  }
  { // written each time, seen too late (a slow cloud drive): said, and the document stays
    Doc d;
    d.late = 99;
    const Picked p = save(d);
    CHECK(p == Picked::kShort && d.has == zip && !portfile::pickedLeftover(d.store(), p));
  }
  { // one error, then whole
    Doc d;
    d.errors = 1;
    CHECK(save(d) == Picked::kWhole && d.writes == 2);
  }
  { // a cloud drive: the bytes show a moment later, not written again
    Doc d;
    d.late = 5;
    CHECK(save(d) == Picked::kWhole && d.writes == 1 && d.waited > 0 && d.waited <= 2000);
  }
  { // a place that can only be written: its close is the only word there is
    Doc d;
    d.reads = false;
    const Picked p = save(d);
    CHECK(p == Picked::kUnchecked && portfile::pickedOk(p) && d.writes == 1);
  }
  std::printf("picked_write_test: %d checks, %d failed\n", sChecks, sFailures);
  return sFailures != 0;
}
