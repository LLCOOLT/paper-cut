// The settings side's whole-file calls (port/settings/file_util.h) over the real file code:
//  - copyRead (a loose texture dropped on the window, a mod's files): what is at to stays when the source ends early, and
//    a file copied onto itself keeps its bytes;
//  - readKept: a list another program holds is not an empty one. Nothing is written over it until it has been read, and
//    then it is read whole.
// Windows: held by a handle that shares nothing, a range of it locked; elsewhere: chmod 000 (not as root), a folder.
//   held_files_test <empty folder>
#include "../../port/settings/file_util.h"
#include "port/bg_write.h"
#include "port/file_pc.h"
#include "port/file_write.h"
#include "port/game_wait.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/stat.h>
#endif

extern "C" {
unsigned long long portGameWaitBegin(void) { return 0; }
void portGameWaitEnd(unsigned long long, int, const char*) {}
void portBgReplaceSynced(const char* path, const char* data, size_t n) { portFileWriteAll(path, data, n); }
}

namespace {
int sFailed;
void ok(bool is, const char* what) {
  std::printf("%s: %s\n", is ? "ok" : "FAILED", what);
  sFailed += !is;
}

#ifdef _WIN32
HANDLE sHand;
void hold(const std::string& path) { sHand = CreateFileA(path.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr); }
void letGo(const std::string&) { CloseHandle(sHand); }
#else
void hold(const std::string& path) { chmod(path.c_str(), 0); }
void letGo(const std::string& path) { chmod(path.c_str(), 0600); }
#endif

bool there(const std::string& path) { return SDL_GetPathInfo(path.c_str(), nullptr); }

void copies(const std::string& dir) {
  const std::string from = dir + "/from.png", to = dir + "/to.png", old = "the player's older one";
  const std::string big(3u << 20, 'x');
  uint64_t n = 0;
  const auto count = [&n](uint64_t bytes) { n += bytes; };
  portfile::writeAll(from, big);
  portfile::writeAll(to, old);

  // the source gives its first part, then no more (a stick pulled out)
  std::string broken = from;
#ifdef _WIN32
  OVERLAPPED at{};
  at.Offset = 2u << 20;
  sHand = CreateFileA(from.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                      OPEN_EXISTING, 0, nullptr);
  LockFileEx(sHand, LOCKFILE_EXCLUSIVE_LOCK, 0, 1u << 20, 0, &at);
#else
  broken = dir; // (a folder opens, and gives nothing)
#endif
  ok(portfile::copyRead(broken, to, count) != portfile::CopyEnd::kDone, "a source that ends early is no copy");
  ok(portfile::readFile(to) == old, "... and what was there stays");
  ok(!there(to + ".tmp"), "... with nothing left beside it");
#ifdef _WIN32
  CloseHandle(sHand);
#endif
  ok(portfile::copyRead(dir + "/none.png", to, count) == portfile::CopyEnd::kCantRead && portfile::readFile(to) == old,
     "nor does one that isn't there take it away");
  ok(portfile::copyRead(to, to, count) == portfile::CopyEnd::kDone && portfile::readFile(to) == old,
     "a file copied onto itself keeps its bytes");
  n = 0;
  ok(portfile::copyRead(from, to, count) == portfile::CopyEnd::kDone && portfile::readFile(to) == big && n == big.size(),
     "a whole one takes its place");
}

void lists(const std::string& dir) {
  const std::string path = dir + "/list.txt";
  portfile::writeAll(path, std::string("mine\n"));
  hold(path);
  bool read = true;
  ok(portfile::readKept(path, read).empty() && !read, "a list another program holds isn't an empty one");
  letGo(path);
  ok(!portfile::writeAll(path, std::string("new\n")), "nothing is written over it before it has been read");
  ok(!portFileWriteAll(path.c_str(), "new\n", 4), "... from the game's side either");
  ok(portfile::readFile(path) == "mine\n", "... and it is as it was");
  portFileWait(1100);
  ok(portfile::readKept(path, read) == "mine\n" && read, "asked for again, it is read");
  ok(portfile::writeAll(path, std::string("mine\nnew\n")) && portfile::readFile(path) == "mine\nnew\n", "... and then written");
  ok(portfile::readKept(dir + "/none.txt", read).empty() && read, "one that isn't there is an empty one");

  // (more held at once than a run ever has: a whole folder a cloud service hasn't brought yet)
  int kept = 0;
  for (int i = 0; i < 60; i++) {
    const std::string one = dir + "/cloud" + std::to_string(i) + ".txt";
    portfile::writeAll(one, std::string("mine\n"));
    hold(one);
    portfile::readKept(one, read);
    letGo(one);
    kept += !portfile::writeAll(one, std::string("new\n")) && portfile::readFile(one) == "mine\n";
  }
  ok(kept == 60, "sixty held at once: each stays");
}
} // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    std::printf("held_files_test <empty folder>\n");
    return 2;
  }
#ifndef _WIN32
  if (geteuid() == 0) {
    std::printf("skipped: root reads everything\n");
    return 0;
  }
#endif
  copies(argv[1]);
  lists(argv[1]);
  std::printf("%s\n", sFailed ? "FAILED" : "all ok");
  return sFailed != 0;
}
