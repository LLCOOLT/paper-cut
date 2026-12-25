// The launcher's own file browser's look at the disk (port/settings/file_browser_core.h), on folders made here.
#include "file_browser_core.h"

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#ifndef _WIN32
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace fs = std::filesystem;
namespace fb = filebrowser;

static int sFailed;
#define CHECK(x)                                                                                                       \
  do {                                                                                                                 \
    if (!(x)) {                                                                                                        \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #x);                                                         \
      sFailed++;                                                                                                       \
    }                                                                                                                  \
  } while (0)

static std::string text(const fs::path& p) {
  const std::u8string s = p.generic_u8string();
  return std::string(s.begin(), s.end());
}
static fs::path path(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }
static void file(const fs::path& p) { std::ofstream(p) << "x"; }
static const fb::Entry* find(const fb::Listing& l, const std::string& name) {
  for (const fb::Entry& e : l.entries) {
    if (e.name == name) {
      return &e;
    }
  }
  return nullptr;
}

int main() {
  // kinds
  CHECK(fb::matches("a.iso", "iso;rvz"));
  CHECK(fb::matches("A.RVZ", "iso;rvz"));
  CHECK(!fb::matches("a.iso.txt", "iso;rvz"));
  CHECK(!fb::matches("iso", "iso;rvz"));
  CHECK(!fb::matches("a.is", "iso;rvz"));
  CHECK(!fb::matches("a.", "iso;rvz"));
  CHECK(fb::matches("anything", "*"));
  CHECK(fb::matches("anything", ""));
  // parents: up from anywhere ends at a root
  CHECK(fb::parentOf("/userdata/roms/") == "/userdata");
  CHECK(fb::parentOf("/userdata") == "/");
  CHECK(fb::parentOf("/").empty());
  CHECK(fb::parentOf("C:/Users") == "C:/");
  CHECK(fb::parentOf("C:/").empty());
  CHECK(fb::lastName("/userdata/roms/") == "roms");
  CHECK(fb::joined("/", "a") == "/a");
  CHECK(fb::joined("/a", "b") == "/a/b");
  // names to save under
  CHECK(fb::goodName("a b.txt"));
  CHECK(!fb::goodName(""));
  CHECK(!fb::goodName(".."));
  CHECK(!fb::goodName("../a"));
  CHECK(!fb::goodName("a\\b"));
  CHECK(!fb::goodName("a\nb"));
  // names shown: always UTF-8
  CHECK(fb::shown("Café.iso") == "Café.iso");
  CHECK(fb::shown("Caf\xE9.iso") == "Caf?.iso");
  CHECK(fb::shown("a\nb\x7F") == "a?b?");
  CHECK(fb::shown("\xE3\x81") == "??");
  // drives, from a Batocera's and a Steam Deck's kind of /proc/self/mounts
  {
    const std::vector<std::string> d = fb::drivesFrom("proc /proc proc rw 0 0\n"
                                                      "/dev/sda2 /userdata ext4 rw 0 0\n"
                                                      "/dev/sdb1 /run/media/deck/My\\040Card exfat rw 0 0\n"
                                                      "tmpfs /media/x tmpfs rw 0 0\n"
                                                      "/dev/sdc1 /media/usb vfat rw 0 0\n"
                                                      "/dev/sdc1 /media/usb vfat rw 0 0\n"
                                                      "/dev/sda1 /mediathek ext4 rw 0 0\n"
                                                      "broken\n"
                                                      "/dev/sda1 / ext4 rw 0 0");
    CHECK(d.size() == 3);
    CHECK(d.size() == 3 && d[0] == "/userdata" && d[1] == "/run/media/deck/My Card" && d[2] == "/media/usb");
  }

  const fs::path base =
      fs::temp_directory_path() /
      ("file_browser_test_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  fs::create_directories(base / "roms" / "gamecube");
  fs::create_directories(base / "empty");
  fs::create_directories(base / ".hidden");
  fs::create_directories(base / "Zeta");
  fs::create_directories(base / "alpha.iso"); // a folder whatever its name
  file(base / "b.iso");
  file(base / "A.ISO");
  file(base / "notes.txt");
  file(base / ".secret.iso");
  const std::string odd = "ペーパー マリオ's %s \xC3\xA9.iso";
  file(base / path(odd));
  const std::string dir = text(base);

  fb::Listing l = fb::list({dir}, "iso");
  CHECK(l.ok && !l.cut && l.dir == dir && l.focus.empty());
  CHECK(l.entries.size() == 10);
  CHECK(l.entries.size() > 5 && l.entries[0].name == ".hidden" && l.entries[1].name == "alpha.iso" &&
        l.entries[4].name == "Zeta" && l.entries[4].folder && !l.entries[5].folder);
  CHECK(find(l, "b.iso") && find(l, "b.iso")->match && !find(l, "b.iso")->folder);
  CHECK(find(l, "A.ISO") && find(l, "A.ISO")->match);
  CHECK(find(l, "alpha.iso") && find(l, "alpha.iso")->folder);
  CHECK(find(l, "notes.txt") && !find(l, "notes.txt")->match);
  CHECK(find(l, ".secret.iso") && !find(l, ".secret.iso")->match);
  CHECK(find(l, ".hidden") && !find(l, ".hidden")->match);
  CHECK(find(l, odd) && find(l, odd)->match);

  // a file to start on: its folder, on that file
  l = fb::list({dir + "/b.iso"}, "iso");
  CHECK(l.ok && l.dir == dir && l.focus == "b.iso");
  // the last folder gone (a drive pulled out): the next one that opens; none: said, not thrown
  l = fb::list({"", dir + "/gone/away", dir + "/empty"}, "iso");
  CHECK(l.ok && l.dir == dir + "/empty" && l.entries.empty());
  l = fb::list({dir + "/gone"}, "iso");
  CHECK(!l.ok && !l.denied && l.dir == dir + "/gone" && l.entries.empty());
  l = fb::list({}, "iso");
  CHECK(!l.ok && l.dir.empty());
  l = fb::list({std::string(100000, 'a')}, "iso");
  CHECK(!l.ok);

  // thousands of files: all listed, in good time; past the most, cut and said; told to stop, stops
  {
    const fs::path many = base / "many";
    fs::create_directories(many);
    for (int i = 0; i < 3000; i++) {
      file(many / (std::to_string(i) + ".iso"));
    }
    const auto from = std::chrono::steady_clock::now();
    l = fb::list({text(many)}, "iso");
    const auto ms =
        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - from).count();
    CHECK(l.ok && !l.cut && l.entries.size() == 3000);
    std::printf("3000 files listed in %lld ms\n", static_cast<long long>(ms));
    l = fb::list({text(many)}, "iso", nullptr, 100);
    CHECK(l.ok && l.cut && l.entries.size() == 100);
    std::atomic<bool> stop{true};
    l = fb::list({text(many)}, "iso", &stop);
    CHECK(l.entries.empty() && l.cut);
  }

  // links in a circle, and to nowhere: left out or walked one step, never followed round
  {
    std::error_code ec;
    const fs::path loops = base / "loops";
    fs::create_directories(loops);
    fs::create_directory_symlink(loops, loops / "self", ec);
    if (ec) {
      std::printf("links: not checked (this system lets no one make them: %s)\n", ec.message().c_str());
    } else {
      fs::create_symlink(loops / "two", loops / "one", ec);
      fs::create_symlink(loops / "one", loops / "two", ec);
      fs::create_symlink(loops / "nowhere.iso", loops / "dead.iso", ec);
      fs::create_symlink(base / "b.iso", loops / "good.iso", ec);
      l = fb::list({text(loops)}, "iso");
      CHECK(l.ok && l.entries.size() == 2);
      CHECK(find(l, "self") && find(l, "self")->folder);
      CHECK(find(l, "good.iso") && find(l, "good.iso")->match);
      CHECK(!fb::list({text(loops / "one")}, "iso").ok);
      std::string deep = text(loops);
      for (int i = 0; i < 2000; i++) {
        deep += "/self";
      }
      l = fb::list({deep}, "iso"); // (an answer either way)
      fs::remove(loops / "self", ec);
    }
  }
#ifdef _WIN32
  // drives by letter; a shared folder is a root
  {
    bool c = false;
    for (const fb::Place& p : fb::systemDrives()) {
      c = c || (p.path == "C:/" && p.kind == fb::PlaceKind::Drive);
      CHECK(p.path.size() == 3 || p.path.compare(0, 2, "//") == 0);
    }
    CHECK(c);
    CHECK(fb::parentOf("//server/share/games") == "//server/share");
    CHECK(fb::parentOf("//server/share").empty());
    CHECK(fb::parentOf("//server/share/").empty());
  }
  // a folder Windows keeps to itself: no permission, not an empty folder (read all the same when run as administrator)
  l = fb::list({"C:/System Volume Information"}, "iso");
  CHECK(l.ok || l.denied);
  // ... and one the player can use after it: that one, nothing said
  l = fb::list({"C:/System Volume Information", dir}, "iso");
  CHECK(l.ok && !l.denied);
  // past 260 letters, and not Latin: listed, up again, down again
  {
    std::string deep = dir;
    while (deep.size() < 600) {
      deep = fb::joined(deep, "とても長い名前のフォルダー Длинная папка");
      std::string full = "//?/" + deep;
      for (char& ch : full) {
        ch = ch == '/' ? '\\' : ch;
      }
      fs::create_directory(path(full));
      file(path(full) / path("игра ゲーム.iso"));
    }
    l = fb::list({deep}, "iso");
    CHECK(l.ok && l.dir == deep && l.entries.size() == 1 && find(l, "игра ゲーム.iso") &&
          find(l, "игра ゲーム.iso")->match);
    l = fb::list({fb::parentOf(deep)}, "iso");
    CHECK(l.ok && l.entries.size() == 2 && l.entries[0].folder && l.entries[0].name == fb::lastName(deep));
    std::string top = "//?/" + dir;
    for (char& ch : top) {
      ch = ch == '/' ? '\\' : ch;
    }
    std::error_code ec;
    fs::remove_all(path(top) / path("とても長い名前のフォルダー Длинная папка"), ec);
  }
#else
  // a pipe is never offered (opening one waits for ever); a folder that can't be read is said so
  CHECK(mkfifo((base / "pipe.iso").c_str(), 0600) == 0);
  l = fb::list({dir}, "iso");
  CHECK(l.ok && !find(l, "pipe.iso"));
  fs::permissions(base / "empty", fs::perms::none);
  if (geteuid() != 0) {
    l = fb::list({dir + "/empty"}, "iso");
    CHECK(!l.ok && l.denied); // (said as no permission, not as an empty folder)
    l = fb::list({dir + "/empty", dir}, "iso");
    CHECK(l.ok && !l.denied);
  }
  fs::permissions(base / "empty", fs::perms::owner_all);
  // a name that isn't UTF-8 keeps its bytes, so it can be opened
  if (std::ofstream(base / "Caf\xE9.iso") << "x") {
    CHECK(find(fb::list({dir}, "iso"), "Caf\xE9.iso") != nullptr);
  }
#endif

  // the places: home first, only the game folders there are, each once
  {
    std::vector<fb::Place> p;
    fb::places(dir, dir + "/empty", {dir + "/Zeta", dir}, [&](const fb::Place& x) { p.push_back(x); });
    CHECK(p.size() >= 5 && p[0].path == dir && p[0].kind == fb::PlaceKind::Home);
    CHECK(p.size() >= 5 && p[1].path == dir + "/empty" && p[1].kind == fb::PlaceKind::Own);
    CHECK(p.size() >= 5 && p[2].path == dir + "/Zeta" && p[2].kind == fb::PlaceKind::Drive);
    int gamecube = 0, roms = 0;
    for (const fb::Place& x : p) {
      gamecube += x.path == dir + "/roms/gamecube" ? 1 : 0;
      roms += x.path == dir + "/roms" ? 1 : 0;
      CHECK(x.path != dir + "/Emulation/roms");
    }
    CHECK(gamecube == 1 && roms == 1);
  }

  std::error_code ec;
  fs::remove_all(base, ec);
  std::printf(sFailed == 0 ? "file_browser_test: ok\n" : "file_browser_test: %d failed\n", sFailed);
  return sFailed == 0 ? 0 : 1;
}
