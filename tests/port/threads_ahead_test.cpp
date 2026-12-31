// The remake files' read-ahead with several readers at once, for the thread checker (tests/port/threads_check.py):
// port/settings/hd/remake_tex.cpp and port/src/common/remake_names_pc.c as they are, on files made up here. The game's
// thread asks for a room's files, reads them and lets the last room's go, while the makers' and effects' threads read the
// same ones: every read has the whole file, whoever began it.
//   threads_ahead_test FOLDER     "0 failed"; the checker's own reports come from clang's -fsanitize=thread
#include "../../port/settings/hd/remake_tex.h"
#include "port/remake_names.h"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <random>
#include <string>
#include <thread>
#include <vector>

constexpr int kFiles = 24;
static std::atomic<int> sFailed{0};
static std::vector<uint8_t> made(int i) { // (text-like bytes: the names' scan goes through them)
  std::vector<uint8_t> v(size_t(3000 + i * 1777));
  for (size_t k = 0; k < v.size(); k++) {
    v[k] = k % 23 == 22 ? 0 : uint8_t('a' + (k * 7 + size_t(i) * 13 + k / 97) % 26);
  }
  return v;
}

int main(int argc, char** argv) {
  if (argc < 2) {
    return 2;
  }
#ifdef _WIN32
  _putenv_s("TTYD_REMAKE_READ_DELAY_MS", "2");
#else
  setenv("TTYD_REMAKE_READ_DELAY_MS", "2", 1); // (a slow disk: a file is asked for while it is being read)
#endif
  const std::string at = argv[1];
  std::filesystem::create_directories(at);
  std::vector<std::string> path;
  std::vector<std::vector<uint8_t>> want;
  for (int i = 0; i < kFiles; i++) {
    path.push_back(at + "/file" + std::to_string(i) + ".bin");
    want.push_back(made(i));
    std::ofstream(path.back(), std::ios::binary)
        .write(reinterpret_cast<const char*>(want.back().data()), std::streamsize(want.back().size()));
  }
  auto read = [&](int i) {
    std::vector<uint8_t> got;
    if (!rtex::readFile(path[size_t(i)], got) || got != want[size_t(i)]) {
      std::printf("  FAIL: file %d read as %zu of %zu bytes\n", i, got.size(), want[size_t(i)].size());
      sFailed++;
    }
  };
  std::atomic<bool> over{false};
  std::vector<std::thread> others;
  for (int t = 0; t < 3; t++) {
    others.emplace_back([&, t] {
      std::mt19937 r{unsigned(t)};
      while (!over) {
        const int i = int(r() % kFiles);
        if (r() % 4 == 0) {
          rtex::readKeep(path[size_t(i)]);
        }
        rtex::readAheadHas(path[size_t(i)]);
        read(i);
        rtNameEq("#h0123456789abcdef", "no such name");
        if (r() % 32 == 0) {
          rtex::readKeepDrop();
        }
      }
    });
  }
  std::mt19937 r{99};
  for (int room = 0; room < 60; room++) {
    if (room == 30) {
      over = true; // (the other threads done, the read-ahead's own idle for so long that they end: begun again after)
      for (std::thread& t : others) {
        t.join();
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(2300));
    }
    rtex::readAheadDrop();
    const int first = int(r() % kFiles);
    for (int k = 0; k < 8; k++) {
      rtex::readAhead(path[size_t((first + k) % kFiles)]);
    }
    for (int k = 0; k < 6; k++) { // (two of the eight are never taken: the next room lets them go)
      read((first + int(r() % 8)) % kFiles);
    }
  }
  std::printf("threads_ahead_test: %d failed\n", sFailed.load());
  std::fflush(stdout);
  std::_Exit(sFailed != 0); // (its threads never end: they wait for the next room)
}

extern "C" { // (what remake_names_pc.c asks of the rest of the port: no remake linked, no names made)
const char* portPracticeUserDir(void) { return ""; }
const char* portRemakeMusicFolder(void) { return ""; }
int portRemakeFolderEach(const char*, void*, void*) { return 0; }
int portRemakeSameFolder(const char*, const char*) { return 0; }
void rtMark(const char*, int) {}
void rtRemakeHoldLinkedRoot(int) {}
void* rtRemakeReadFile(const char*, size_t*) { return nullptr; }
void rtRemakeRelease(void*) {}
const char* rtRemakeRootDir(void) { return nullptr; }
const char* rtRemakeVersion(void) { return ""; }
}
