// The writer thread (port/src/common/bg_write_pc.cpp) without the game: a file that can't be replaced at that moment is
// written once it can be, a flush with a limit keeps to it, and the program's end never waits for the thread.
//   clang -c -Iport/include port/src/common/file_pc.c port/src/common/file_write_pc.c
//   clang++ -std=c++20 -Iport/include tests/port/bg_write_test.cpp port/src/common/bg_write_pc.cpp file_pc.o
//     file_write_pc.o -o bgtest            (Linux: g++ and -pthread too)
//   ./bgtest <empty folder>                "0 failed"
//   ./bgtest <empty folder> exit           ends by itself at once: on Linux it hung for good while the writer's
//                                          condition variables were destroyed by exit() (time it)
// A write that can't go through is made with a folder where its file goes: the rename over it is refused, as it is over a
// file another program holds open (on Windows that is tried too).
#include "port/bg_write.h"
#include "port/file_pc.h"

#ifdef _WIN32
#include <windows.h>
#endif
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <thread>

extern "C" { // (what those files ask of the rest of the port)
unsigned long long portGameWaitBegin(void) { return 0; }
void portGameWaitEnd(unsigned long long, int, const char*) {}
void portStallWait(const char*) {}
}

static int sFailed;
static void check(bool ok, const char* what) {
  std::printf("  %s: %s\n", ok ? "ok" : "FAIL", what);
  sFailed += !ok;
}
static std::string text(const std::string& path) {
  std::string out;
  if (FILE* f = portFopen(path.c_str(), "rb")) {
    char b[256];
    const size_t n = fread(b, 1, sizeof b, f);
    out.assign(b, n);
    fclose(f);
  }
  return out;
}
static void replace(const std::string& path, const char* with, bool synced = false) {
  (synced ? portBgReplaceSynced : portBgReplace)(path.c_str(), with, std::strlen(with));
}
using Clock = std::chrono::steady_clock;
static double since(Clock::time_point t) { return std::chrono::duration<double, std::milli>(Clock::now() - t).count(); }

int main(int argc, char** argv) {
  if (argc < 2) {
    return 2;
  }
  std::setvbuf(stdout, nullptr, _IONBF, 0);
  namespace fs = std::filesystem;
  const std::string at = argv[1];
  fs::create_directories(at);
  if (argc > 2) {
    replace(at + "/one.txt", "one");
    portBgFlush();
    std::printf("the writer waits; exit()\n");
    std::exit(text(at + "/one.txt") == "one" ? 0 : 1);
  }
  for (const bool synced : {false, true}) {
    const std::string a = at + (synced ? "/synced.txt" : "/plain.txt"), b = at + "/other.txt";
    fs::create_directories(a + "/in the way");
    replace(a, "first", synced);
    replace(b, synced ? "other 2" : "other 1");
    std::this_thread::sleep_for(std::chrono::milliseconds(400));
    check(text(b) == (synced ? "other 2" : "other 1"), "another file is written meanwhile");
    replace(a, "second", synced);
    const auto t = Clock::now();
    check(portBgFlushFor(300) == 0, "a flush with a limit says that not all is written");
    check(since(t) < 1000, "... and keeps to it");
    fs::remove_all(a);
    check(portBgFlushFor(3000) == 1 && text(a) == "second", "written once it can be, the newest");
    check(!fs::exists(a + ".new"), "nothing left beside it");
  }
  {
    const std::string a = at + "/lines.txt";
    fs::create_directories(a);
    portBgAppend(a.c_str(), "one\n", 4);
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    portBgAppend(a.c_str(), "two\n", 4);
    fs::remove_all(a);
    portBgFlush();
    check(text(a) == "one\ntwo\n", "lines wait too, in their order, once each");
  }
  {
    const std::string a = at + "/never.txt";
    fs::create_directories(a + "/in the way");
    replace(a, "never");
    const auto t = Clock::now();
    portBgFlush();
    check(since(t) > 1000 && since(t) < 8000, "one that can never be written is given up, and the flush ends");
  }
#ifdef _WIN32
  {
    const std::string a = at + "/held.txt";
    replace(a, "old");
    portBgFlush();
    const HANDLE h = CreateFileA(a.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    replace(a, "new");
    std::this_thread::sleep_for(std::chrono::milliseconds(600));
    CloseHandle(h);
    portBgFlush();
    check(h != INVALID_HANDLE_VALUE && text(a) == "new", "a file another program held for a moment has the new text");
  }
#endif
  std::printf("%d failed\n", sFailed);
  return sFailed != 0;
}
