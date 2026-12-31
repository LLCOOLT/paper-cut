// log_exit_test: the log's last lines are in its file however the program ends (port/src/common/bg_write_pc.cpp: the
// pipe and its writer's thread), also when it ends just as the writer has read them from the pipe and not yet noted it.
// The writer reads through testReadFile: at the last lines it stands still right before or right after its read, and
// only then the program goes (_Exit, with no drain, as a test's end or a lost device's does). Then the same with no
// hand in it, many times.
// usage: log_exit_test [how many times]   (it starts itself as "child MODE", its stdout a file)
#include <windows.h>

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

namespace {
enum { AT_ONCE, AFTER_READ, BEFORE_READ };
int sMode;
DWORD sMain; // (the main thread's own reads, the exit's, go through)
std::atomic<int> sHold{0}, sStands{0};

BOOL testReadFile(HANDLE h, void* p, DWORD n, DWORD* got, OVERLAPPED* o) {
  const bool writer = GetCurrentThreadId() != sMain && sHold.load() != 0;
  if (writer && sMode == BEFORE_READ) {
    sStands.store(1);
    Sleep(INFINITE);
  }
  const BOOL ok = ReadFile(h, p, n, got, o);
  if (writer && sMode == AFTER_READ) {
    sStands.store(1);
    Sleep(INFINITE);
  }
  return ok;
}
} // namespace

#define ReadFile testReadFile
#include "../../port/src/common/bg_write_pc.cpp"
#undef ReadFile

extern "C" int portFileWriteAll(const char*, const void*, size_t) { return 1; }
extern "C" int portKeptHeld(const char*) { return 0; }
extern "C" void portStallWait(const char*) {}

static int child(int mode) {
  sMode = mode;
  sMain = GetCurrentThreadId();
  portLogPipeStart();
  std::printf("first line\n");
  std::fflush(stdout);
  if (mode != AT_ONCE) {
    portLogPipeSettle(5000);
  }
  sHold.store(1);
  std::printf("last line but one\nthe last line\n");
  std::fflush(stdout);
  while (mode != AT_ONCE && sStands.load() == 0) {
    Sleep(1);
  }
  std::_Exit(0);
}

int main(int argc, char** argv) {
  if (argc > 2) {
    return child(std::atoi(argv[2]));
  }
  static const char* const kWhen[] = {"ended at once", "ended after the writer's read", "ended before it"};
  const int ends = 2 + (argc > 1 ? std::atoi(argv[1]) : 100);
  char exe[MAX_PATH], out[80];
  GetModuleFileNameA(nullptr, exe, sizeof exe);
  std::snprintf(out, sizeof out, "log_exit_%lu.txt", GetCurrentProcessId());
  int bad = 0;
  for (int i = 0; i < ends; i++) {
    const int mode = i == 0 ? AFTER_READ : i == 1 ? BEFORE_READ : AT_ONCE;
    SECURITY_ATTRIBUTES sa = {sizeof sa, nullptr, TRUE};
    const HANDLE f = CreateFileA(out, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, CREATE_ALWAYS, 0,
                                 nullptr);
    STARTUPINFOA si = {sizeof si};
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdOutput = si.hStdError = f;
    PROCESS_INFORMATION pi;
    std::string cmd = std::string("\"") + exe + "\" child " + std::to_string(mode);
    if (f == INVALID_HANDLE_VALUE ||
        !CreateProcessA(exe, cmd.data(), nullptr, nullptr, TRUE, 0, nullptr, nullptr, &si, &pi)) {
      std::printf("log_exit_test: couldn't start its child\n");
      return 2;
    }
    const bool ended = WaitForSingleObject(pi.hProcess, 20000) == WAIT_OBJECT_0;
    if (!ended) {
      TerminateProcess(pi.hProcess, 9);
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    char text[400];
    DWORD n = 0;
    SetFilePointer(f, 0, nullptr, FILE_BEGIN);
    ReadFile(f, text, sizeof text - 1, &n, nullptr);
    text[n] = '\0';
    CloseHandle(f);
    DeleteFileA(out);
    // (written, and the writer stopped before it could say so: the lines are there twice, no harm)
    if (!ended || std::strstr(text, "first line\r\n") != text ||
        std::strstr(text, "last line but one\r\nthe last line\r\n") == nullptr) {
      bad++;
      std::printf("%s%s: the log has only:\n%s", kWhen[mode], ended ? "" : ", or rather never", text);
    }
  }
  std::printf("log_exit_test: %d of %d ends lost a line\n", bad, ends);
  return bad != 0;
}
