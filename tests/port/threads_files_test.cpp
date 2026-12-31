// The files' writer and its worker with several threads at once, for the thread checker (tests/port/threads_check.py):
// port/src/common/file_write_pc.c and bg_write_pc.cpp as they are. The game's thread, the settings' workers and the writer
// thread write, append, ask for files another program holds and wait for the queue, all at the same time.
//   threads_files_test FOLDER     "0 failed"; the checker's own reports come from clang's -fsanitize=thread
#include "port/bg_write.h"
#include "port/file_pc.h"
#include "port/file_write.h"

#include <atomic>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <thread>
#include <vector>

extern "C" { // (what those files ask of the rest of the port)
unsigned long long portGameWaitBegin(void) { return 0; }
void portGameWaitEnd(unsigned long long, int, const char*) {}
void portStallWait(const char*) {}
}

namespace fs = std::filesystem;
static std::atomic<int> sFailed{0};
static void check(bool ok, const char* what) {
  if (!ok) {
    std::printf("  FAIL: %s\n", what);
    sFailed++;
  }
}
static std::string text(const std::string& path) {
  std::string out;
  if (FILE* f = portFopen(path.c_str(), "rb")) {
    char b[4096];
    for (size_t n; (n = fread(b, 1, sizeof b, f)) > 0;) {
      out.append(b, n);
    }
    fclose(f);
  }
  return out;
}

int main(int argc, char** argv) {
  if (argc < 2) {
    return 2;
  }
  const std::string at = argv[1];
  fs::create_directories(at + "/held"); // (a folder where a file is wanted: there, and it can't be read, as one held)
  constexpr int kThreads = 6, kRounds = 60;
  std::vector<std::thread> all;
  for (int t = 0; t < kThreads; t++) {
    all.emplace_back([&, t] {
      const std::string own = at + "/own" + std::to_string(t) + ".txt", lines = at + "/lines" + std::to_string(t) + ".txt",
                        later = at + "/later" + std::to_string(t) + ".txt", held = at + "/held";
      for (int i = 0; i < kRounds; i++) {
        const std::string now = std::to_string(t) + " " + std::to_string(i);
        check(portFileWriteAll(own.c_str(), now.data(), now.size()) == 1, "a file written whole");
        check(text(own) == now, "... and read back");
        portBgAppend(lines.c_str(), (now + "\n").data(), now.size() + 1);
        portBgReplace((at + "/shared.txt").c_str(), now.data(), now.size());
        if (FILE* f = portFileWriteOpen(later.c_str(), "wb")) {
          fwrite(now.data(), 1, now.size(), f);
          check(portFileWriteCloseLater(f, later.c_str()) == 1, "a file handed to the writer");
        }
        int read = 1;
        if (FILE* f = portKeptOpen((t & 1 ? held : own).c_str(), "rb", &read)) {
          fclose(f);
        }
        portKeptHeld(held.c_str());
        portKeptHeld(own.c_str());
        if (i % 16 == t) {
          portKeptForget(held.c_str());
        }
        if (i % 20 == 7) {
          portBgFlushFor(5);
        }
        portLogFlushSoon();
        portLogFlushFrame();
      }
    });
  }
  for (std::thread& t : all) {
    t.join();
  }
  portBgFlush();
  for (int t = 0; t < kThreads; t++) {
    std::string want;
    for (int i = 0; i < kRounds; i++) {
      want += std::to_string(t) + " " + std::to_string(i) + "\n";
    }
    check(text(at + "/lines" + std::to_string(t) + ".txt") == want, "every line appended, in its order, once");
    check(text(at + "/later" + std::to_string(t) + ".txt") == std::to_string(t) + " " + std::to_string(kRounds - 1),
          "the newest of a file written later");
  }
  std::printf("threads_files_test: %d failed\n", sFailed.load());
  return sFailed != 0;
}
