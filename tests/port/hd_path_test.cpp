// The linked remake folder and the user folder under names in other letters (port/settings/hd/hd_path.h): found, read
// and listed whatever the system's code page is. A plain std::filesystem::path(std::string) threw for some of these on a
// Japanese, Korean or Chinese Windows, and named another folder on the others.
// On Windows 11 it runs again as on a Japanese, Korean and Chinese one: copies of this program beside it, each with a
// manifest that asks for that language's code page.
//   hd_path_test FOLDER   makes its own files in FOLDER
#include "../../port/settings/hd/hd_path.h"
#include "../../port/settings/hd/remake_tex.h"
#include "port/remake_names.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif

extern "C" void rtNameSeen(const char*, size_t) {} // (the tables' names: none here)

static int sFailed;

static void expect(bool ok, const char* name, const char* what) {
  if (!ok) {
    std::printf("FAIL: %s: %s\n", name, what);
    sFailed++;
  }
}

static std::filesystem::path wide(const std::string& s) {
  return std::filesystem::path(std::u8string(s.begin(), s.end()));
}

#ifdef _WIN32
// this program again, in a process whose code page is the one language's Windows has
static void runAs(const wchar_t* language, unsigned codePage, const std::string& folder) {
  wchar_t self[MAX_PATH];
  GetModuleFileNameW(nullptr, self, MAX_PATH);
  const std::wstring copy = std::wstring(self, wcslen(self) - 4) + L"-" + language + L".exe";
  const std::filesystem::path manifest = copy + L".manifest";
  CopyFileW(self, copy.c_str(), FALSE);
  std::string name;
  for (const wchar_t* c = language; *c != 0; c++) {
    name += char(*c);
  }
  std::ofstream(manifest, std::ios::binary)
      << "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
         "<assembly xmlns=\"urn:schemas-microsoft-com:asm.v1\" manifestVersion=\"1.0\">\n"
         "<assemblyIdentity type=\"win32\" name=\"papercut.hd_path_test\" version=\"1.0.0.0\"/>\n"
         "<application><windowsSettings><activeCodePage "
         "xmlns=\"http://schemas.microsoft.com/SMI/2019/WindowsSettings\">"
      << name << "</activeCodePage></windowsSettings></application>\n</assembly>\n";
  std::wstring line = L"\"" + copy + L"\" \"" + std::filesystem::absolute(folder + "/" + name).wstring() + L"\" " +
                      std::to_wstring(codePage);
  STARTUPINFOW si{};
  si.cb = sizeof(si);
  PROCESS_INFORMATION pi{};
  DWORD code = 1;
  std::fflush(stdout);
  if (CreateProcessW(copy.c_str(), line.data(), nullptr, nullptr, TRUE, 0, nullptr, nullptr, &si, &pi)) {
    WaitForSingleObject(pi.hProcess, INFINITE);
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
  }
  expect(code == 0, name.c_str(), code == 1 ? "fails on that Windows" : "ends the program on that Windows");
  DeleteFileW(copy.c_str());
  std::error_code ec;
  std::filesystem::remove(manifest, ec);
}
#endif

int main(int argc, char** argv) {
  if (argc < 2) {
    return 2;
  }
#ifdef _WIN32
  SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
  if (argc > 2 && GetACP() != unsigned(std::atoi(argv[2]))) {
    std::printf("(this Windows gives a program no other code page: %s not tried)\n", argv[2]);
    return 0;
  }
  if (argc == 2) {
    runAs(L"ja-JP", 932, argv[1]);
    runAs(L"ko-KR", 949, argv[1]);
    runAs(L"zh-CN", 936, argv[1]);
  }
#endif
  namespace fs = hdfs;
  std::error_code ec;
  const std::string base = hdfs::text(std::filesystem::absolute(argv[1], ec), true);
  for (const char* name : {"plain", "Jos\xC3\xA9", "\xE5\xA4\xAA\xE9\x83\x8E", "\xE3\x82\xB2\xE3\x83\xBC\xE3\x83\xA0",
                           "\xEB\x8B\xA4\xEC\x9A\xB4\xEB\xA1\x9C\xEB\x93\x9C", "\xE7\xBA\xB8\xE7\x89\x87\xE9\xA9\xAC",
                           "\xD0\x91\xD1\x83\xD0\xBC\xD0\xB0\xD0\xB3\xD0\xB0", "\xF0\x9F\x8D\x84"}) {
    const std::string top = base + "/" + name;
    const std::string linked = top + "/romfs/sound"; // (what the player linked: a folder below the root)
    const std::string file = std::string("field_") + name + ".bin";
    std::filesystem::create_directories(wide(linked), ec);
    std::filesystem::create_directories(wide(top + "/romfs/map/field"), ec);
    std::ofstream(wide(top + "/romfs/map/field/" + file), std::ios::binary) << "four";
    std::ofstream(wide(top + "/remake_room_warm.txt"), std::ios::binary) << "one line\n";

    // the root found from the linked folder, as rtex::rootTries and its readers do
    std::string root;
    for (const std::string& t : hdfs::foldersAbove(linked)) {
      if (root.empty() && rtex::isDir((fs::path(t) / "map" / "field").string())) {
        root = fs::path(t).string();
      }
    }
    expect(!root.empty() && std::filesystem::equivalent(wide(root), wide(top + "/romfs"), ec), name, "the root isn't found");
    const std::string field = (fs::path(root) / "map" / "field").string();
    std::vector<uint8_t> bytes;
    expect(rtex::exists((fs::path(field) / file).string()) && rtex::isFile((fs::path(field) / file).string()), name,
           "its file isn't there");
    expect(rtex::readFile((fs::path(field) / file).string(), bytes) && bytes == std::vector<uint8_t>{'f', 'o', 'u', 'r'},
           name, "its file isn't read");
    const auto list = rtex::listDir(field);
    expect(list.size() == 1 && list[0].name == file && !list[0].folder, name, "its list has another name");

    // the user folder, as the room warm-up reads it
    std::ifstream in{fs::path((fs::path(top) / "remake_room_warm.txt").string())};
    std::string line;
    expect(std::getline(in, line) && line == "one line", name, "the user folder's file isn't read");
  }
  // text that is no UTF-8: an empty path, never a throw
  expect(fs::path("C:/\xFF\xFE/x").empty() || !rtex::exists("C:/\xFF\xFE/x"), "no UTF-8", "found");
  expect(hdfs::foldersAbove("").empty(), "empty", "has folders above it");
#ifdef _WIN32
  std::printf("hd_path_test (code page %u): %s\n", GetACP(), sFailed ? "FAIL" : "ok");
#else
  std::printf("hd_path_test: %s\n", sFailed ? "FAIL" : "ok");
#endif
  return sFailed != 0;
}
