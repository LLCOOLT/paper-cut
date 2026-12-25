// See file_browser_core.h.
#include "file_browser_core.h"

#include <algorithm>
#include <cctype>
#include <exception>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <system_error>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <winnetwk.h>
#endif
#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

namespace fs = std::filesystem;

namespace filebrowser {
namespace {

fs::path toPath(const std::string& s) {
#ifdef _WIN32
  // (a path near Windows' old limit of 260 letters: its long form, which has none)
  if (s.size() > 240 && (s.compare(1, 2, ":/") == 0 || s.compare(0, 2, "//") == 0)) {
    std::string full = s[0] == '/' ? "//?/UNC" + s.substr(1) : "//?/" + s;
    std::replace(full.begin(), full.end(), '/', '\\');
    return fs::path(std::u8string(full.begin(), full.end()));
  }
#endif
  return fs::path(std::u8string(s.begin(), s.end()));
}
std::string fromPath(const fs::path& p) {
  const std::u8string s = p.generic_u8string();
  return std::string(s.begin(), s.end());
}

unsigned char lower(char c) {
  const unsigned char u = static_cast<unsigned char>(c);
  return u >= 'A' && u <= 'Z' ? static_cast<unsigned char>(u + 32) : u;
}

bool sameText(const char* a, const char* b, size_t n) {
  for (size_t i = 0; i < n; i++) {
    if (lower(a[i]) != lower(b[i])) {
      return false;
    }
  }
  return true;
}

bool before(const Entry& a, const Entry& b) {
  if (a.folder != b.folder) {
    return a.folder;
  }
  const size_t n = std::min(a.name.size(), b.name.size());
  for (size_t i = 0; i < n; i++) {
    const unsigned char x = lower(a.name[i]), y = lower(b.name[i]);
    if (x != y) {
      return x < y;
    }
  }
  return a.name.size() != b.name.size() ? a.name.size() < b.name.size() : a.name < b.name;
}

bool isFolder(const std::string& path) {
  try {
    std::error_code ec;
    return fs::is_directory(toPath(path), ec) && !ec;
  } catch (const std::exception&) {
    return false;
  }
}

bool notAllowed(const std::error_code& ec) {
  return ec == std::errc::permission_denied || ec == std::errc::operation_not_permitted; // (macOS's no is the second)
}

// one candidate; false when it can't be read
bool listOne(const std::string& candidate, const std::string& patterns, const std::atomic<bool>* stop,
             size_t maxEntries, Listing& out) {
  std::error_code ec;
  fs::path dir = toPath(candidate);
  const fs::file_status st = fs::status(dir, ec);
  if (ec) {
    out.denied = notAllowed(ec);
    return false;
  }
  out.dir = candidate;
  out.focus.clear();
  if (!fs::is_directory(st)) {
    out.dir = parentOf(candidate);
    out.focus = lastName(candidate);
    if (out.dir.empty()) {
      return false;
    }
    dir = toPath(out.dir);
  }
  fs::directory_iterator it(dir, ec);
  if (ec) {
    out.denied = notAllowed(ec);
    return false;
  }
  out.entries.clear();
  out.cut = false;
  for (const fs::directory_iterator end; it != end; it.increment(ec)) {
    if (ec) {
      break;
    }
    if (stop != nullptr && stop->load()) {
      out.cut = true;
      break;
    }
    if (out.entries.size() >= maxEntries) {
      out.cut = true;
      break;
    }
    Entry e;
    try {
      e.name = fromPath(it->path().filename());
    } catch (const std::exception&) {
      continue; // (Windows: a name that isn't Unicode has no UTF-8)
    }
    // what a link leads to; one that leads nowhere or round in a circle is an error here, and left out, as are
    // pipes, sockets and devices (opening one could wait for ever)
    std::error_code kind;
    if (it->is_directory(kind)) {
      e.folder = true;
    } else if (kind || !it->is_regular_file(kind)) {
      continue;
    }
    bool hidden = !e.name.empty() && e.name[0] == '.';
#ifdef _WIN32
    if (e.folder && !hidden) {
      const DWORD marks = GetFileAttributesW(it->path().c_str());
      hidden = marks != INVALID_FILE_ATTRIBUTES && (marks & FILE_ATTRIBUTE_HIDDEN) != 0;
    }
#endif
    e.match = !hidden && (e.folder || matches(e.name, patterns));
    out.entries.push_back(std::move(e));
  }
  if (ec) {
    if (out.entries.empty()) {
      out.denied = notAllowed(ec);
      return false; // (the drive went away before anything was read)
    }
    out.cut = true;
  }
  std::sort(out.entries.begin(), out.entries.end(), before);
  return true;
}

} // namespace

Listing list(const std::vector<std::string>& candidates, const std::string& patterns, const std::atomic<bool>* stop,
             size_t maxEntries) {
#ifdef _WIN32
  // (a card reader with no card in it: an error here, never Windows' own "no disk" window)
  SetThreadErrorMode(SEM_FAILCRITICALERRORS, nullptr);
#endif
  Listing out;
  bool first = true, denied = false; // (what is said is about the first one)
  for (const std::string& c : candidates) {
    if (c.empty()) {
      continue;
    }
    out = Listing();
    try {
      if (listOne(c, patterns, stop, maxEntries, out)) {
        out.ok = true;
        return out;
      }
    } catch (const std::exception&) {
      // (a path the system can't take, or no memory for the list: the next one)
    }
    denied = first ? out.denied : denied;
    first = false;
  }
  out = Listing();
  out.denied = denied;
  for (const std::string& c : candidates) {
    if (!c.empty()) {
      out.dir = c;
      break;
    }
  }
  return out;
}

bool matches(const std::string& name, const std::string& patterns) {
  if (patterns.empty()) {
    return true;
  }
  const size_t dot = name.rfind('.');
  size_t at = 0;
  while (at <= patterns.size()) {
    size_t end = patterns.find(';', at);
    if (end == std::string::npos) {
      end = patterns.size();
    }
    const size_t n = end - at;
    if (n == 1 && patterns[at] == '*') {
      return true;
    }
    if (n > 0 && dot != std::string::npos && name.size() - dot - 1 == n &&
        sameText(name.c_str() + dot + 1, patterns.c_str() + at, n)) {
      return true;
    }
    at = end + 1;
  }
  return false;
}

std::string parentOf(const std::string& path) {
  std::string p = path;
  while (p.size() > 1 && p.back() == '/') {
    p.pop_back();
  }
  const size_t slash = p.rfind('/');
  if (slash == std::string::npos || p.size() == 1) {
    return std::string(); // "C:", "/", a bare name
  }
#ifdef _WIN32
  if (p.compare(0, 2, "//") == 0) { // a shared folder is a root: a server by itself has no list of files
    const size_t share = p.find('/', 2);
    if (share == std::string::npos || p.find('/', share + 1) == std::string::npos) {
      return std::string();
    }
  }
#endif
  if (slash == 0) {
    return "/";
  }
  if (slash == 2 && p[1] == ':') {
    return p.substr(0, 3); // "C:/"
  }
  return p.substr(0, slash);
}

std::string lastName(const std::string& path) {
  std::string p = path;
  while (p.size() > 1 && p.back() == '/') {
    p.pop_back();
  }
  const size_t slash = p.rfind('/');
  return slash == std::string::npos || p.size() == 1 ? p : p.substr(slash + 1);
}

std::string joined(const std::string& dir, const std::string& name) {
  return dir.empty() || dir.back() == '/' ? dir + name : dir + "/" + name;
}

bool goodName(const std::string& name) {
  if (name.empty() || name.size() > 255 || name == "." || name == "..") {
    return false;
  }
  for (const char c : name) {
    if (c == '/' || c == '\\' || static_cast<unsigned char>(c) < 0x20) {
      return false;
    }
#ifdef _WIN32
    if (c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') {
      return false;
    }
#endif
  }
  return true;
}

std::string shown(const std::string& name) {
  std::string out;
  size_t i = 0;
  while (i < name.size()) {
    const unsigned char c = static_cast<unsigned char>(name[i]);
    const size_t n = c < 0x80 ? 1 : c >= 0xC2 && c < 0xE0 ? 2 : c >= 0xE0 && c < 0xF0 ? 3 : c >= 0xF0 && c < 0xF5 ? 4 : 0;
    bool good = n != 0 && i + n <= name.size() && c >= 0x20 && c != 0x7F;
    for (size_t k = 1; good && k < n; k++) {
      good = (static_cast<unsigned char>(name[i + k]) & 0xC0) == 0x80;
    }
    if (good) {
      out.append(name, i, n);
      i += n;
    } else {
      out += '?';
      i++;
    }
  }
  return out;
}

std::vector<std::string> drivesFrom(const std::string& mounts) {
  std::vector<std::string> out;
  size_t at = 0;
  while (at < mounts.size()) {
    size_t end = mounts.find('\n', at);
    if (end == std::string::npos) {
      end = mounts.size();
    }
    // "device folder type options 0 0", a space in a name as \040
    const std::string line = mounts.substr(at, end - at);
    at = end + 1;
    const size_t a = line.find(' ');
    const size_t b = a == std::string::npos ? a : line.find(' ', a + 1);
    if (b == std::string::npos) {
      continue;
    }
    const std::string type = line.substr(b + 1, line.find(' ', b + 1) - b - 1);
    if (type == "tmpfs" || type == "devtmpfs" || type == "proc" || type == "sysfs" || type == "squashfs" ||
        type == "overlay" || type == "autofs" || type == "fuse.portal" || type == "fuse.gvfsd-fuse") {
      continue;
    }
    std::string dir;
    for (size_t i = a + 1; i < b; i++) {
      if (line[i] == '\\' && i + 3 < b && line[i + 1] >= '0' && line[i + 1] <= '3' && line[i + 2] >= '0' &&
          line[i + 2] <= '7' && line[i + 3] >= '0' && line[i + 3] <= '7') {
        dir += static_cast<char>((line[i + 1] - '0') * 64 + (line[i + 2] - '0') * 8 + (line[i + 3] - '0'));
        i += 3;
      } else {
        dir += line[i];
      }
    }
    const auto under = [&](const char* root) {
      const std::string r = root;
      return dir == r || (dir.size() > r.size() && dir.compare(0, r.size(), r) == 0 && dir[r.size()] == '/');
    };
    // where desktops put a plugged-in drive, and the games' partition of Batocera, ROCKNIX and ArkOS
    if ((under("/media") || under("/run/media") || under("/mnt") || dir == "/userdata" || dir == "/storage" ||
         dir == "/roms" || dir == "/roms2") &&
        std::find(out.begin(), out.end(), dir) == out.end()) {
      out.push_back(dir);
    }
  }
  return out;
}

std::vector<Place> systemDrives() {
  std::vector<Place> out;
#if defined(_WIN32)
  const DWORD letters = GetLogicalDrives();
  for (int i = 0; i < 26; i++) {
    if ((letters & (1u << i)) != 0) {
      const wchar_t root[] = {static_cast<wchar_t>(L'A' + i), L':', L'\\', 0};
      out.push_back({std::string(1, static_cast<char>('A' + i)) + ":/",
                     GetDriveTypeW(root) == DRIVE_REMOTE ? PlaceKind::Network : PlaceKind::Drive});
    }
  }
  // the shared folders in use now without a letter: Windows' own list of its connections, nothing is asked of the
  // network. mpr.dll is loaded for it alone.
  if (const HMODULE mpr = LoadLibraryExW(L"mpr.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32); mpr != nullptr) {
    const auto open = reinterpret_cast<decltype(&WNetOpenEnumW)>(
        reinterpret_cast<void*>(GetProcAddress(mpr, "WNetOpenEnumW")));
    const auto next = reinterpret_cast<decltype(&WNetEnumResourceW)>(
        reinterpret_cast<void*>(GetProcAddress(mpr, "WNetEnumResourceW")));
    const auto close =
        reinterpret_cast<decltype(&WNetCloseEnum)>(reinterpret_cast<void*>(GetProcAddress(mpr, "WNetCloseEnum")));
    HANDLE all = nullptr;
    if (open != nullptr && next != nullptr && close != nullptr &&
        open(RESOURCE_CONNECTED, RESOURCETYPE_DISK, 0, nullptr, &all) == NO_ERROR) {
      std::vector<NETRESOURCEW> buffer(16384 / sizeof(NETRESOURCEW));
      for (int turn = 0; turn < 64; turn++) {
        DWORD count = 0xFFFFFFFFu, size = static_cast<DWORD>(buffer.size() * sizeof(NETRESOURCEW));
        if (next(all, &count, buffer.data(), &size) != NO_ERROR) {
          break;
        }
        for (DWORD i = 0; i < count; i++) {
          const NETRESOURCEW& r = buffer[i];
          if (r.lpRemoteName == nullptr || (r.lpLocalName != nullptr && r.lpLocalName[0] != 0)) {
            continue; // (one with a letter is there already)
          }
          try {
            const std::string path = fromPath(fs::path(r.lpRemoteName));
            if (path.compare(0, 2, "//") == 0) {
              out.push_back({path, PlaceKind::Network});
            }
          } catch (const std::exception&) {
          }
        }
      }
      close(all);
    }
    FreeLibrary(mpr);
  }
#elif defined(__APPLE__) && !TARGET_OS_IPHONE
  std::error_code ec;
  fs::directory_iterator it("/Volumes", ec);
  for (const fs::directory_iterator end; !ec && it != end; it.increment(ec)) {
    const std::string name = fromPath(it->path().filename());
    std::error_code kind;
    if (name.empty() || name[0] == '.') {
      continue;
    }
    // (the Mac's own disk is a link to "/" there)
    out.push_back({it->is_symlink(kind) ? "/" : "/Volumes/" + name, PlaceKind::Drive});
  }
#endif
  return out;
}

void places(const std::string& home, const std::string& own, const std::vector<std::string>& extraRoots,
            const std::function<void(const Place&)>& found) {
  std::vector<std::string> given;
  const auto give = [&](const std::string& path, PlaceKind kind) {
    if (!path.empty() && std::find(given.begin(), given.end(), path) == given.end()) {
      given.push_back(path);
      found(Place{path, kind});
    }
  };
  give(home, PlaceKind::Home);
  give(own, PlaceKind::Own);
  std::vector<std::string> roots = extraRoots;
#if defined(__linux__) && !defined(__ANDROID__)
  {
    std::ifstream f("/proc/self/mounts", std::ios::binary);
    const std::string text((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    for (const std::string& d : drivesFrom(text)) {
      roots.push_back(d);
    }
  }
#endif
  // (the drives by name first, none looked at: one that has gone holds up only what comes after)
  for (const std::string& d : roots) {
    give(d, PlaceKind::Drive);
  }
  for (const Place& p : systemDrives()) { // (named only: no look in them for games, see the header)
    give(p.path, p.kind);
  }
#if defined(__linux__) && !defined(__ANDROID__)
  for (const char* d : {"/userdata", "/storage"}) {
    if (std::find(roots.begin(), roots.end(), d) == roots.end()) {
      roots.push_back(d); // (looked in for games even when not a drive of its own)
    }
  }
  for (const char* d : {"/roms", "/roms2"}) {
    if (isFolder(d)) {
      give(d, PlaceKind::Games);
    }
  }
#endif
  if (!home.empty()) {
    roots.insert(roots.begin(), home);
  }
  for (const std::string& root : roots) {
    for (const char* games : {"roms", "ROMs", "Emulation/roms"}) {
      const std::string dir = joined(root, games);
      if (!isFolder(dir)) {
        continue;
      }
      for (const char* gc : {"gamecube", "gc", "ngc"}) {
        if (isFolder(joined(dir, gc))) {
          give(joined(dir, gc), PlaceKind::Games);
          break;
        }
      }
      give(dir, PlaceKind::Games);
      break; // (a drive that doesn't mind case has "roms" and "ROMs" as one folder)
    }
  }
}

} // namespace filebrowser
