// memory_ballast_test: an allocation that fails (port/settings/features/memory_ballast.h), under a memory limit of the
// test's own (Windows: a job object's, as little page file left is; elsewhere only the last words are tried); and when a
// computer is short of memory (low_room.h).
//
//   clang++ -std=c++20 tests/port/memory_ballast_test.cpp          ("without": what happened before, nothing aside)
#include "../../port/settings/features/low_room.h"
#include "../../port/settings/features/memory_ballast.h"

#include <cstdio>
#include <cstring>
#include <vector>

static int sFailed, sFreedSaid, sLastSaid;
static bool sLastAsks; // the last words ask for memory too, and get none

static bool take(size_t mb);
static void lastWords() {
  sLastSaid++;
  if (sLastAsks) {
    std::vector<char> v(size_t(1) << 40);
    static_cast<volatile char*>(v.data())[0] = 1;
  }
}

static void expect(bool ok, const char* what) {
  sFailed += !ok;
  std::printf("%s: %s\n", ok ? "ok" : "FAIL", what);
}

static bool take(size_t mb) {
  try {
    std::vector<char> v(mb << 20);
    volatile char* p = v.data();
    p[0] = 1;
    return true;
  } catch (const std::bad_alloc&) {
    return false;
  }
}

static void lowRoom() {
  using namespace portmem;
  expect(lowRoom(65536) == 1536 && lowRoom(24576) == 1536, "a computer with plenty: short under 1536 MB");
  // 8 GB, a page file of 2 to 3 GB as Windows makes it, a browser open: 1.2 GB left is an ordinary day
  expect(lowRoom(10700) == 1070 && 1200 >= lowRoom(10700), "8 GB and its page file: 1.2 GB left isn't short");
  expect(lowRoom(4096 + 1024) == 512, "4 GB: under 512 MB");
  expect(lowRoom(0) == 1024, "unknown");
  expect(!veryLow(600, 1070) && veryLow(534, 1070) && !veryLow(0, 1070), "480 lines under half of it, never unknown");
  LowRoomWatch watch;
  bool said = false;
  for (int i = 0; i < 20; i++) { // (two looks short, then the page file made larger)
    said = watch.look(i % 3 == 2 ? 4000 : 300, 1070) || said;
  }
  expect(!said, "never three looks short in a row: nothing done, however little there was");
  watch.look(4000, 1070);
  const bool first = watch.look(300, 1070), second = watch.look(300, 1070);
  expect(!first && !second && watch.look(300, 1070), "the third in a row is one");
  expect(!watch.look(0, 1070), "an unknown room isn't short");
  expect(roomIsBack(true, 1070, 1070) && !roomIsBack(true, 1069, 1070), "at the door: the room is back, or not");
  expect(!roomIsBack(false, 60000, 1536), "a failed allocation's settings are put on, whatever is left now");
}

int main(int argc, char** argv) {
  const bool without = argc > 1 && std::strcmp(argv[1], "without") == 0;
  lowRoom();
  if (!without) {
    portmem::start([] { sFreedSaid++; }, lastWords);
  }
#ifdef _WIN32
  // 100 MB more than this program has now: less than the 160 MB asked for below, more with the 128 aside let go
  JOBOBJECT_EXTENDED_LIMIT_INFORMATION limit{};
  HANDLE job = CreateJobObjectW(nullptr, nullptr);
  if (job == nullptr || !AssignProcessToJobObject(job, GetCurrentProcess()) ||
      !QueryInformationJobObject(job, JobObjectExtendedLimitInformation, &limit, sizeof(limit), nullptr)) {
    std::printf("no job object here: not run\n");
    return 77;
  }
  const size_t now = limit.PeakProcessMemoryUsed != 0 ? limit.PeakProcessMemoryUsed : (without ? 0 : portmem::kAside) + (4u << 20);
  limit.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_PROCESS_MEMORY;
  limit.ProcessMemoryLimit = now + (size_t(100) << 20);
  if (!SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limit, sizeof(limit))) {
    std::printf("the limit isn't taken here: not run\n");
    return 77;
  }
  expect(take(50), "50 MB with 100 left");
  expect(sFreedSaid == 0, "nothing let go for it");
  expect(take(160), "160 MB with 100 left: what was aside let go, the allocation made");
  expect(sFreedSaid == 1 && sLastSaid == 0, "said once (the graphics step down), no last words");
  expect(!take(400), "400 MB: none, std::bad_alloc for whoever catches it");
  expect(sLastSaid == 1, "the last words before it");
  if (!without) {
    expect(portmem::putAside(), "put aside again once there is room");
    expect(!portmem::putAside(), "once only");
    expect(take(160), "and there for the next one");
  }
#else
  expect(!take(size_t(1) << 40), "a block no system has: std::bad_alloc");
  expect(sLastSaid == 1, "the last words before it");
#endif
  if (!without) {
    // (the save's stamp read from the card: a list of bytes. The thread was taken for one still in its last words)
    const int was = sLastSaid;
    sLastAsks = true;
    expect(!take(size_t(1) << 20) && sLastSaid == was + 1, "last words that get no memory themselves: said, and given up");
    sLastAsks = false;
#ifdef _WIN32
    portmem::letGo();
#endif
    expect(!take(size_t(1) << 20) && sLastSaid == was + 2, "the next failure has its last words again");
  }
  std::printf("%s\n", sFailed == 0 ? "memory_ballast_test: ok" : "memory_ballast_test: FAILED");
  return sFailed != 0;
}
