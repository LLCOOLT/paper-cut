// The launcher's own file browser's look at the disk (port/settings/features/file_browser.cpp draws it): a folder's
// list, the places to start from, a path's parent. Folder lists only: no file is opened (but Linux's list of mounted
// drives, /proc/self/mounts). No window, no SDL: tests/port/file_browser_test.cpp checks it on any host. Everything
// here may block on a drive that has gone, so the browser calls it on a thread of its own.
//
// Paths are UTF-8 with '/' (Linux: the name's own bytes, whatever they are, so an odd name still opens).
#pragma once

#include <atomic>
#include <cstddef>
#include <functional>
#include <string>
#include <vector>

namespace filebrowser {

// more than this in one folder are left out (Listing::cut), so no folder holds the list up for good
constexpr size_t kMaxEntries = 20000;

struct Entry {
  std::string name;
  bool folder = false;
  bool match = false; // a folder, or a file of the kinds asked for, not a hidden one (a name starting with a dot; Windows: a
                      // folder with the hidden mark, as AppData)
};

struct Listing {
  bool ok = false;
  std::string dir;            // the folder listed (the first of the candidates that opened, else the first one)
  std::string focus;          // a name in it to start on: the candidate was that file
  std::vector<Entry> entries; // folders first, each by name without regard to case
  bool denied = false;        // not ok, and because the system doesn't allow it (macOS: the player said no to the folder)
  bool cut = false;           // there were more than kMaxEntries, or the drive went away part way
};

// The first of the candidates that can be read (a file: its folder). patterns: SDL's filter form, "iso;rvz" ("*" or
// "": every file). maxEntries: tests. stop (may be null): set, the list ends early.
Listing list(const std::vector<std::string>& candidates, const std::string& patterns,
             const std::atomic<bool>* stop = nullptr, size_t maxEntries = kMaxEntries);

// name is one of the kinds in patterns ("iso;rvz", any case)
bool matches(const std::string& name, const std::string& patterns);
// path's folder; "" at a root ("/", "C:/", Windows: a shared folder, "//server/share")
std::string parentOf(const std::string& path);
std::string lastName(const std::string& path);
std::string joined(const std::string& dir, const std::string& name);
// a name a file can be saved under: not empty, no separator or control character, not "." or ".."
bool goodName(const std::string& name);
// name as it can be shown: bytes that aren't UTF-8 and control characters as '?'
std::string shown(const std::string& name);

enum class PlaceKind { Home, Own, Games, Drive, Network };
struct Place {
  std::string path;
  PlaceKind kind;
};
// The drives a player plugged in or keeps games on, from the text of /proc/self/mounts (no look at the drives)
std::vector<std::string> drivesFrom(const std::string& mounts);
// Windows: the drives by letter (network ones among them) and the shared folders connected without a letter; macOS:
// what is in /Volumes (drives, cards and shared folders). By name only: none is looked at, for one that has gone may
// answer late, and macOS asks the player before an app may look. Elsewhere none (Linux: drivesFrom).
std::vector<Place> systemDrives();
// Home, Paper Cut's own folder, the drives, then the usual game folders there are (Batocera's /userdata/roms,
// EmuDeck's Emulation/roms...), each given to found as it is known; extraRoots (tests): folders looked in as drives.
void places(const std::string& home, const std::string& own, const std::vector<std::string>& extraRoots,
            const std::function<void(const Place&)>& found);

} // namespace filebrowser
