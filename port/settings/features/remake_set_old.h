// The remake's 2D sets over an update (remake_icons.cpp, remake_ui.cpp; decided in remake_art_auto.cpp). Each set's
// folder is named by its table's version, so an update that raises it has the set to make again. Until the new one is
// whole the set the version before made goes on being drawn: before 0.7.1's release it was left unread, and every
// player who updated saw the GameCube's menus, status bar and letters until the new set was done, for good where it never
// got done (the phone's app closed each time, no room left): "I lost the entire remake interface".
//
// A making that was cut off goes on where it stopped: making.txt keeps what the run was for (makingMark), the set's
// manifest what is made. The older set is deleted once the new one is whole and has been drawn from.
#pragma once

#include "../file_util.h"
#include "port/remake_icons.h" // PORT_REMAKE_FOLDER
#include "port/remake_names.h"

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <thread>
#include <vector>

namespace rmauto {

inline std::filesystem::path setPath(const std::string& s) {
  return std::filesystem::path(std::u8string(s.begin(), s.end()));
}

// a name as UTF-8 (string() is in the system's code page on Windows, and throws for a letter it hasn't)
inline std::string nameOf(const std::filesystem::path& p) {
  try {
    const std::u8string s = p.filename().u8string();
    return std::string(s.begin(), s.end());
  } catch (const std::system_error&) {
    return {};
  }
}

inline std::string firstLine(const std::string& s) { return s.substr(0, s.find_first_of("\r\n")); }

// the newest set under root named prefix + version that a version before current made whole, not older than oldest
// (what this build's code can still draw); 0: none, or no remake folder is linked now. From whichever folder it was
// made: the player's own copy, linked again from another place
inline int olderWholeSet(const std::string& root, const char* prefix, int oldest, int current, const char* folder) {
  if (folder == nullptr || folder[0] == '\0') {
    return 0;
  }
  for (int v = current - 1; v >= oldest; v--) {
    const std::string dir = root + "/" + prefix + std::to_string(v);
    std::error_code ec;
    if (!std::filesystem::exists(setPath(dir + "/manifest.txt"), ec) ||
        std::filesystem::exists(setPath(dir + "/making.txt"), ec)) {
      continue;
    }
    const std::string made = firstLine(portfile::readFile(dir + "/ready.txt"));
    if (!made.empty()) {
      return v;
    }
  }
  return 0;
}

// A set lacks pieces because the remake's names weren't found when it was made (names.txt: how many were; none kept:
// an earlier version's), and far more are known now: to make again. Before, a phone's 120 icons of 425 stayed for good
inline int namesKnown() {
  int keys = 0, found = 0;
  rtNamesCount(&keys, &found);
  return found;
}
inline bool lacksNames(const std::string& dir) {
  if (!rtNamesReady()) {
    return false;
  }
  const std::string text = portfile::readFile(dir + "/manifest.txt");
  int missing = 0;
  for (size_t at = text.find(" missing "); at != std::string::npos; at = text.find(" missing ", at + 1)) {
    missing++;
  }
  int keys = 0, found = 0;
  rtNamesCount(&keys, &found);
  return missing > 8 && found > std::atoi(portfile::readFile(dir + "/names.txt").c_str()) + keys / 20;
}

// the folders of the older versions deleted, behind the game's frames (hundreds of files); ready.txt first, so one
// cut off half way is never taken as whole
inline void dropOlderSets(const std::string& root, std::vector<std::string> prefixes, int current, const char* tag) {
  std::thread([root, prefixes = std::move(prefixes), current, tag = std::string(tag)] {
    namespace fs = std::filesystem;
    std::error_code ec;
    std::vector<fs::path> gone;
    for (fs::directory_iterator it(setPath(root), ec), end; !ec && it != end; it.increment(ec)) {
      const std::string name = nameOf(it->path());
      std::error_code dirEc;
      for (const std::string& p : prefixes) {
        if (name.rfind(p, 0) == 0 && name != p + std::to_string(current) && it->is_directory(dirEc)) {
          gone.push_back(it->path());
        }
      }
    }
    for (const fs::path& p : gone) {
      std::error_code rm;
      fs::remove(p / "ready.txt", rm);
      fs::remove_all(p, rm);
      std::printf("[%s] an older version's set removed: %s\n", tag.c_str(), nameOf(p).c_str());
      std::fflush(stdout);
    }
  }).detach();
}

// making.txt: what a run is for; a run cut off goes on only for the same folder and file format
inline std::string makingMark(const char* folder, bool dds) {
  return std::string("making 2\n") + (dds ? "bc7" : "png") + "\n" + folder + "\n";
}

// the bytes under a folder (0: not there)
inline uint64_t folderBytes(const std::string& dir) {
  namespace fs = std::filesystem;
  uint64_t n = 0;
  std::error_code ec;
  for (fs::recursive_directory_iterator it(setPath(dir), ec), end; !ec && it != end; it.increment(ec)) {
    std::error_code one;
    if (it->is_regular_file(one)) {
      const uintmax_t size = it->file_size(one);
      n += one ? 0 : uint64_t(size);
    }
  }
  return n;
}

// whether need bytes are free where root is (it exists); unknown: yes. $TTYD_REMAKE_SET_FREE_MB stands for the free
// space (tests)
inline bool roomFor(const std::string& root, uint64_t need) {
  if (const char* e = std::getenv("TTYD_REMAKE_SET_FREE_MB"); e != nullptr && e[0] != '\0') {
    return (std::strtoull(e, nullptr, 10) << 20) >= need;
  }
  std::error_code ec;
  const std::filesystem::space_info space = std::filesystem::space(setPath(root), ec);
  return ec || space.available >= need;
}

// what the sets that found no room need, together (bytes; 0: none stopped for that): the notice's
// (remake_art_auto.cpp)
inline uint64_t& roomNeeded(int set) {
  static uint64_t s[2] = {0, 0};
  return s[set];
}

// tests: $TTYD_REMAKE_SET_KILL=<set>:<n>: the process ended outright at that set's nth step, as a phone ends the app
inline void killAt(const char* set, int done) {
  static const char* e = std::getenv("TTYD_REMAKE_SET_KILL");
  if (e != nullptr && e[0] == set[0] && e[1] == ':' && std::atoi(e + 2) == done) {
    std::printf("[remake art] test: ended outright at step %d of the %s\n", done, set);
    std::fflush(stdout);
    std::_Exit(0);
  }
}

} // namespace rmauto
