// remake_set_test: a remake picture set and a power cut (port/settings/hd/remake_set_sync.h, remake_set_resume.h): every
// file of it goes to the disk before it is called ready, and one the cut left empty or as zeros isn't taken for made.
#include "remake_set_resume.h"
#include "remake_set_sync.h"

#include <cstdio>
#include <string>
#include <vector>

namespace fs = std::filesystem;
static int sBad;
static void check(bool ok, const char* what) {
  if (!ok) {
    std::printf("FAILED: %s\n", what);
    sBad++;
  }
}
static void put(const fs::path& p, const std::string& bytes) {
  std::ofstream(p, std::ios::binary) << bytes;
}

int main() {
  const fs::path dir = fs::temp_directory_path() / "remake_set_test_pictures";
  std::error_code ec;
  fs::remove_all(dir, ec);
  fs::create_directories(dir / "items", ec);
  put(dir / "items" / "good.dds", "DDS picture");
  put(dir / "items" / "empty.dds", "");
  put(dir / "items" / "zeros.dds", std::string(4096, '\0'));
  put(dir / "window.png", "\x89PNG picture");
  put(dir / "manifest.txt", "good done a\nempty done b\nzeros done c\nnone done d\n");

  const std::string at = dir.string();
  const auto made = [&](const std::string& name) { return rtex::madeFile(at + "/items/" + name + ".dds"); };
  check(made("good"), "a whole picture is made");
  check(!made("empty") && !made("none"), "an empty one and none aren't");
  check(!made("zeros"), "one of zeros isn't: the power went before its bytes were on the disk");

  std::vector<int> steps;
  check(rtex::setOnDisk(dir, [&](int n) { steps.push_back(n); return true; }) == 5 && steps.size() == 5,
        "every file of the set and its folders goes to the disk");
  check(rtex::setOnDisk(dir, [](int n) { return n < 2; }) == -1, "stopped part way: not on the disk");
  check(rtex::setOnDisk(dir / "nowhere", [](int) { return true; }) == 0, "no such folder: nothing");
  {
    rtex::SetManifest list;
    check(list.open(at, true, made) && list.kept.size() == 1 && list.kept.count("good") == 1,
          "gone on with: only the whole picture is kept, the others are made again");
  }
  fs::remove_all(dir, ec);
  std::printf(sBad ? "remake_set_test: %d wrong\n" : "remake_set_test: ok\n", sBad);
  return sBad != 0;
}
