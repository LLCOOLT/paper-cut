// port/include/port/update_install.h: a downloaded release put in place.
//
//   <install>/update/new/...   the release's files, unpacked (its one top
//                              folder dropped), for the next start
//   <install>/update/ready     the version, once new/ is complete
//   <install>/update/moving    the moves under way, for the next start to finish after a power cut; then
//   <install>/update/placed    the same, until the new version has started (port/include/port/update_moves.h)
//   <install>/update/failed    the version that couldn't be put in place, until one is
//   <install>/update/old/...   what they replaced, removed once the new version has started
//   <install>/update/files.txt the installed version's own files in docs, examples and mod_sdk (SHA-256 and path):
//                              what an update finds changed or added there is the player's, and kept (keepPlayersFiles)
//
// <install> is the executable's folder (Windows, the Linux zip); on macOS the
// app bundle is what's replaced and update/ is ".papercut-update" beside it.
// The running program can't overwrite itself on Windows, but it can be moved
// aside: at the next start, before anything else, each of new/'s entries
// moves the install's own of that name to old/ and takes its place, then the
// program starts again from the new files. A move that fails puts back the
// ones done, and moves cut off are finished by the next start (Paper Cut.exe's
// first, on Windows), so the install is never half one version and half another.
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif
#include "port/update_install.h"
#include "port/build_id.h"
#include "port/json.h"
#include "port/mods.h"
#include "port/restart.h"
#include "port/safe_path.h"
#include <SDL3/SDL.h>
#include "../file_util.h"
#include <zlib.h>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <new>
#include <set>
#include <string>
#include <vector>
#ifdef __APPLE__
#include <TargetConditionals.h>
#include <mach-o/dyld.h>
#endif
#if !defined(_WIN32)
#include <sys/stat.h>
#include <unistd.h>
#endif

#if defined(__ANDROID__) || (defined(__APPLE__) && TARGET_OS_IPHONE) || defined(__EMSCRIPTEN__)
#define UPDATE_NONE 1
#else
#include "port/update_moves.h"
#endif

namespace port_update {

namespace {

bool exists(const std::string& path, SDL_PathType* type = nullptr) {
  SDL_PathInfo info;
  if (!SDL_GetPathInfo(path.c_str(), &info)) {
    return false;
  }
  if (type != nullptr) {
    *type = info.type;
  }
  return true;
}

std::string trimSlash(std::string path) {
  while (path.size() > 1 && (path.back() == '/' || path.back() == '\\')) {
    path.pop_back();
  }
  return path;
}

std::string parentOf(const std::string& path) {
  const size_t slash = path.find_last_of("/\\");
  return slash == std::string::npos ? std::string(".") : path.substr(0, slash);
}

// What an update replaces: the executable's folder, or on macOS the app bundle
std::string installRoot() {
  const char* base = SDL_GetBasePath();
  std::string root = base != nullptr ? trimSlash(base) : std::string();
#ifdef __APPLE__
  const size_t app = root.rfind(".app/Contents");
  root = app == std::string::npos ? std::string() : root.substr(0, app + 4);
#endif
  return root;
}

std::string readText(const std::string& path) {
  size_t size = 0;
  void* data = SDL_LoadFile(path.c_str(), &size);
  std::string text = data != nullptr ? std::string(static_cast<char*>(data), size) : std::string();
  SDL_free(data);
  while (!text.empty() && (text.back() == '\n' || text.back() == '\r' || text.back() == ' ')) {
    text.pop_back();
  }
  return text;
}

bool writeText(const std::string& path, const std::string& text) {
  return portfile::writeAll(path, text.data(), text.size());
}

std::vector<std::string> entries(const std::string& dir, bool* read = nullptr) {
  std::vector<std::string> names;
  const bool ok = SDL_EnumerateDirectory(
      dir.c_str(),
      [](void* user, const char*, const char* name) {
        static_cast<std::vector<std::string>*>(user)->push_back(name);
        return SDL_ENUM_CONTINUE;
      },
      &names);
  if (read != nullptr) {
    *read = ok;
  }
  std::sort(names.begin(), names.end());
  return names;
}

// one file, link or empty folder. (Windows doesn't delete what is marked read-only: the mark is taken off then)
bool removePath(const std::string& path) {
  if (SDL_RemovePath(path.c_str())) {
    return true;
  }
#ifdef _WIN32
  std::wstring wide(size_t(MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, nullptr, 0)), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, wide.data(), int(wide.size()));
  const DWORD marks = GetFileAttributesW(wide.c_str());
  if (marks != INVALID_FILE_ATTRIBUTES && (marks & FILE_ATTRIBUTE_READONLY) != 0) {
    SetFileAttributesW(wide.c_str(), marks & ~DWORD(FILE_ATTRIBUTE_READONLY));
    return SDL_RemovePath(path.c_str());
  }
#endif
  return false;
}

// a folder and everything in it. A link or junction, in it or path itself, is taken away alone, never gone through:
// what it points to is the player's, on another disk maybe (asked before exists(), which doesn't see a link whose
// target is gone: a macOS framework's Versions/Current, once its Versions/A is removed)
void removeTree(const std::string& path) {
  if (portfile::isLink(path)) {
    removePath(path);
    return;
  }
  SDL_PathType type = SDL_PATHTYPE_NONE;
  if (!exists(path, &type)) {
    return;
  }
  if (type == SDL_PATHTYPE_DIRECTORY) {
    for (const std::string& name : entries(path)) {
      removeTree(path + "/" + name);
    }
  }
  removePath(path);
}

// --- SHA-256 (FIPS 180-4) ---

struct Sha256 {
  uint32_t h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
  uint8_t block[64];
  size_t used = 0;
  uint64_t bits = 0;

  static uint32_t ror(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }

  void compress() {
    static const uint32_t k[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
        0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
        0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
        0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
        0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
        0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
        0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
        0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
    uint32_t w[64];
    for (int i = 0; i < 16; i++) {
      w[i] = uint32_t(block[i * 4]) << 24 | uint32_t(block[i * 4 + 1]) << 16 | uint32_t(block[i * 4 + 2]) << 8 |
             block[i * 4 + 3];
    }
    for (int i = 16; i < 64; i++) {
      const uint32_t s0 = ror(w[i - 15], 7) ^ ror(w[i - 15], 18) ^ (w[i - 15] >> 3);
      const uint32_t s1 = ror(w[i - 2], 17) ^ ror(w[i - 2], 19) ^ (w[i - 2] >> 10);
      w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
    for (int i = 0; i < 64; i++) {
      const uint32_t t1 = hh + (ror(e, 6) ^ ror(e, 11) ^ ror(e, 25)) + ((e & f) ^ (~e & g)) + k[i] + w[i];
      const uint32_t t2 = (ror(a, 2) ^ ror(a, 13) ^ ror(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
      hh = g;
      g = f;
      f = e;
      e = d + t1;
      d = c;
      c = b;
      b = a;
      a = t1 + t2;
    }
    h[0] += a, h[1] += b, h[2] += c, h[3] += d, h[4] += e, h[5] += f, h[6] += g, h[7] += hh;
  }

  void add(const uint8_t* data, size_t size) {
    bits += uint64_t(size) * 8;
    while (size > 0) {
      const size_t n = std::min(size, 64 - used);
      std::memcpy(block + used, data, n);
      used += n;
      data += n;
      size -= n;
      if (used == 64) {
        compress();
        used = 0;
      }
    }
  }

  std::string hex() {
    const uint64_t total = bits;
    const uint8_t one = 0x80, zero = 0;
    add(&one, 1);
    while (used != 56) {
      add(&zero, 1);
    }
    uint8_t length[8];
    for (int i = 0; i < 8; i++) {
      length[i] = uint8_t(total >> (56 - 8 * i));
    }
    add(length, 8);
    char out[65];
    for (int i = 0; i < 8; i++) {
      std::snprintf(out + i * 8, 9, "%08x", h[i]);
    }
    return out;
  }
};

// --- the zip (stored or deflated entries, no zip64) ---

uint16_t le16(const uint8_t* p) { return uint16_t(p[0] | (p[1] << 8)); }
uint32_t le32(const uint8_t* p) { return uint32_t(p[0] | (p[1] << 8) | (p[2] << 16)) | (uint32_t(p[3]) << 24); }

struct Entry {
  std::string name;
  uint16_t method, madeBy;
  uint32_t crc, compressed, size, local, attributes;
};

bool readDirectory(SDL_IOStream* io, std::vector<Entry>& out, std::string& why) {
  const Sint64 fileSize = SDL_GetIOSize(io);
  const Sint64 tail = std::min<Sint64>(fileSize, 22 + 65535);
  std::vector<uint8_t> buf(size_t(tail > 0 ? tail : 0));
  if (tail < 22 || SDL_SeekIO(io, fileSize - tail, SDL_IO_SEEK_SET) < 0 ||
      SDL_ReadIO(io, buf.data(), buf.size()) != buf.size()) {
    why = "the download isn't a zip";
    return false;
  }
  Sint64 eocd = -1;
  for (Sint64 i = Sint64(buf.size()) - 22; i >= 0; i--) {
    if (le32(&buf[size_t(i)]) == 0x06054B50) {
      eocd = i;
      break;
    }
  }
  if (eocd < 0) {
    why = "the download isn't a zip";
    return false;
  }
  const uint8_t* e = &buf[size_t(eocd)];
  const uint32_t count = le16(e + 10), cdSize = le32(e + 12), cdOffset = le32(e + 16);
  // within the file: a stray end record in a damaged download gives any size
  if (Sint64(cdOffset) + Sint64(cdSize) > fileSize) {
    why = "the zip is damaged";
    return false;
  }
  std::vector<uint8_t> cd(cdSize);
  if (cdOffset == 0xFFFFFFFF || SDL_SeekIO(io, cdOffset, SDL_IO_SEEK_SET) < 0 ||
      SDL_ReadIO(io, cd.data(), cd.size()) != cd.size()) {
    why = "the zip is damaged";
    return false;
  }
  size_t at = 0;
  for (uint32_t i = 0; i < count; i++) {
    if (at + 46 > cd.size() || le32(&cd[at]) != 0x02014B50) {
      why = "the zip is damaged";
      return false;
    }
    const uint8_t* h = &cd[at];
    Entry entry{std::string(), le16(h + 10), le16(h + 4), le32(h + 16), le32(h + 20), le32(h + 24), le32(h + 42),
                le32(h + 38)};
    const uint16_t nameLen = le16(h + 28);
    const size_t next = at + 46 + nameLen + le16(h + 30) + le16(h + 32);
    if (next > cd.size()) {
      why = "the zip is damaged";
      return false;
    }
    entry.name.assign(reinterpret_cast<const char*>(h + 46), nameLen);
    std::replace(entry.name.begin(), entry.name.end(), '\\', '/');
    at = next;
    if ((le16(h + 8) & 1) != 0 || (entry.method != 0 && entry.method != 8) || entry.size == 0xFFFFFFFF) {
      why = "the zip has an entry this can't unpack";
      return false;
    }
    // sizes the file and deflate can hold (~1032 to 1 at most), so no
    // extract allocates from a damaged header
    if (Sint64(entry.local) + 30 + Sint64(entry.compressed) > fileSize ||
        (entry.method == 0 ? entry.size != entry.compressed
                           : uint64_t(entry.size) > uint64_t(entry.compressed) * 1032 + 1024)) {
      why = "the zip is damaged";
      return false;
    }
    out.push_back(std::move(entry));
  }
  return true;
}

bool safeName(const std::string& name) {
  return name.find('\0') == std::string::npos && portPathInside(name.c_str());
}

bool extract(SDL_IOStream* io, const Entry& entry, const std::string& to, std::string& why) {
  uint8_t header[30];
  std::vector<uint8_t> data(entry.compressed);
  if (SDL_SeekIO(io, entry.local, SDL_IO_SEEK_SET) < 0 || SDL_ReadIO(io, header, 30) != 30 ||
      le32(header) != 0x04034B50 ||
      SDL_SeekIO(io, Sint64(entry.local) + 30 + le16(header + 26) + le16(header + 28), SDL_IO_SEEK_SET) < 0 ||
      SDL_ReadIO(io, data.data(), data.size()) != data.size()) {
    why = "the zip is damaged";
    return false;
  }
  std::vector<uint8_t> out;
  if (entry.method == 0) {
    out = std::move(data);
  } else if (entry.size == 0) {
    // an empty file, deflated (Python's zipfile writes them so): nothing to
    // inflate (zlib refuses the empty vector's null buffer)
  } else {
    out.resize(entry.size);
    z_stream z{};
    if (inflateInit2(&z, -MAX_WBITS) != Z_OK) {
      why = "out of memory";
      return false;
    }
    z.next_in = data.data();
    z.avail_in = uInt(data.size());
    z.next_out = out.data();
    z.avail_out = uInt(out.size());
    const int result = inflate(&z, Z_FINISH);
    inflateEnd(&z);
    if (result != Z_STREAM_END || z.total_out != entry.size) {
      why = "the zip is damaged";
      return false;
    }
  }
  if (crc32(0, out.data(), uInt(out.size())) != entry.crc) {
    why = "the zip is damaged (a file's checksum)";
    return false;
  }
  SDL_CreateDirectory(parentOf(to).c_str());
#if !defined(_WIN32)
  const unsigned mode = (entry.madeBy >> 8) == 3 ? entry.attributes >> 16 : 0;
  if ((mode & 0170000) == 0120000) { // a symbolic link (a macOS framework's), its target the contents
    const std::string target(out.begin(), out.end());
    if (target.empty() || target[0] == '/' || symlink(target.c_str(), to.c_str()) != 0) {
      why = "a link in the zip can't be made";
      return false;
    }
    return true;
  }
#endif
  static const uint8_t kNothing = 0;
  // (the close checked: SDL_SaveFile doesn't check it, and on a full disk only the close fails, leaving a cut-short
  // file to be moved into the install)
  // (and on the disk: the program put in place from it must be whole after a power cut too)
  if (!portfile::writeAll(to, out.empty() ? &kNothing : out.data(), out.size())) {
    why = std::string("can't write beside the install (") + SDL_GetError() + ")";
    return false;
  }
#if !defined(_WIN32)
  if ((mode & 0777) != 0) {
    chmod(to.c_str(), mode & 0777);
  }
#endif
  return true;
}

// the file's bytes on the disk before the next step counts on them
bool onDisk(const std::string& path) {
  SDL_IOStream* io = SDL_IOFromFile(path.c_str(), "r+b");
  const bool synced = io != nullptr && SDL_FlushIO(io) && portfile::syncToDisk(io);
  return io != nullptr && SDL_CloseIO(io) && synced;
}

// This program's own executable
std::string selfExe() {
#ifdef _WIN32
  static wchar_t path[32768];
  const DWORD n = GetModuleFileNameW(nullptr, path, DWORD(sizeof(path) / sizeof(path[0])));
  if (n == 0 || n >= sizeof(path) / sizeof(path[0])) {
    return std::string();
  }
  const int len = WideCharToMultiByte(CP_UTF8, 0, path, int(n), nullptr, 0, nullptr, nullptr);
  std::string out(size_t(len), '\0');
  WideCharToMultiByte(CP_UTF8, 0, path, int(n), out.data(), len, nullptr, nullptr);
  return out;
#elif defined(__APPLE__)
  char path[4096];
  uint32_t size = sizeof(path);
  char real[PATH_MAX];
  return _NSGetExecutablePath(path, &size) == 0 && realpath(path, real) != nullptr ? std::string(real) : std::string();
#else
  char path[4096];
  const ssize_t n = readlink("/proc/self/exe", path, sizeof(path) - 1);
  return n > 0 ? std::string(path, size_t(n)) : std::string();
#endif
}

bool samePath(std::string a, std::string b) {
  a = trimSlash(a);
  b = trimSlash(b);
  std::replace(a.begin(), a.end(), '\\', '/');
  std::replace(b.begin(), b.end(), '\\', '/');
#ifdef _WIN32
  for (std::string* s : {&a, &b}) {
    for (char& c : *s) {
      c = char(c >= 'A' && c <= 'Z' ? c + 32 : c);
    }
  }
#endif
  return a == b;
}

// path is the user folder or holds it (saves, settings, mods: never moved)
bool holdsUserFolder(const std::string& path) {
  std::vector<std::string> users;
  if (const char* dir = SDL_getenv("TTYD_USER_DIR")) {
    users.push_back(dir);
  }
#ifndef UPDATE_NONE
  if (char* pref = SDL_GetPrefPath(nullptr, "ttyd")) {
    users.push_back(pref);
    SDL_free(pref);
  }
#endif
  for (std::string user : users) {
    user = trimSlash(user);
    for (std::string at = user; !at.empty() && at != parentOf(at); at = parentOf(at)) {
      if (samePath(at, path)) {
        return true;
      }
    }
  }
  return false;
}

#ifndef UPDATE_NONE
// --- the player's own files in the folders an update replaces ---

// the package's folders a player may work in (an example mod changed, a mod made from the template); the rest of it is
// the program's files alone
const char* const kOpenFolders[] = {"docs", "examples", "mod_sdk"};

std::string sKept; // where this start kept the player's files (keptFolder)

std::string userFolder() {
  if (const char* dir = SDL_getenv("TTYD_USER_DIR"); dir != nullptr && dir[0] != '\0') {
    return trimSlash(dir);
  }
  std::string out;
  if (char* pref = SDL_GetPrefPath(nullptr, "ttyd")) {
    out = trimSlash(pref);
    SDL_free(pref);
  }
  return out;
}

// every plain file under root + "/" + at, by its path from root. Links are left out, never gone through. false when
// something there can't be looked at: a folder too deep or that can't be read, a path that is too long for Windows now
// that it stands in update/old/
bool listFiles(const std::string& root, const std::string& at, std::vector<std::string>& out, int depth = 0) {
  const std::string path = root + "/" + at;
  SDL_PathType type = SDL_PATHTYPE_NONE;
  if (portfile::isLink(path)) {
    return true;
  }
  if (!exists(path, &type)) {
    return depth == 0; // (one of the folders themselves isn't there; anything below was just listed)
  }
  if (type != SDL_PATHTYPE_DIRECTORY) {
    out.push_back(at);
    return true;
  }
  if (depth > portfile::kMaxTreeDepth) {
    return false;
  }
  bool ok = true;
  for (const std::string& name : entries(path, &ok)) {
    ok = listFiles(root, at + "/" + name, out, depth + 1) && ok;
  }
  return ok;
}

// from moved to a name nothing has yet: renamed, or on another disk copied, on the disk before from may go
bool moveFile(const std::string& from, const std::string& wanted) {
  const std::string sha = sha256File(from); // ("" can't be read: the same as nothing)
  std::string to = wanted;
  for (int n = 2; exists(to) || portfile::isLink(to); n++) {
    if (!sha.empty() && sha256File(to) == sha) {
      return true; // (kept by an earlier start that couldn't clear it here)
    }
    to = wanted + " (" + std::to_string(n) + ")";
  }
  SDL_CreateDirectory(parentOf(to).c_str());
  if (SDL_RenamePath(from.c_str(), to.c_str())) {
    return true;
  }
  if (!portfile::copyWhole(from, to)) {
    return false;
  }
  return onDisk(to);
}

// Before update/old/ is cleared: what stood in docs, examples and mod_sdk and isn't the program's own file, unchanged,
// goes to the user folder's Backups. The program's own is what the new version has the same, or what files.txt lists.
// (0.7.0 and before wrote no files.txt: a file of theirs the new version changed is kept too, that once.)
// Each file is taken from old/ here, one by one, once it is known whose it is, and clearOld goes by that: another copy
// of the game started at the same moment may still be moving a folder in there.
// true: nothing of the player's was left in old/
bool keepPlayersFiles(const std::string& root, const std::string& dir, const std::string& folder = "old") {
  const std::string old = dir + "/" + folder;
  if (portfile::isLink(old)) {
    return true; // (taken away as a link: nothing behind it goes)
  }
  std::vector<std::string> files;
  bool ok = true;
  for (const char* open : kOpenFolders) {
    ok = listFiles(old, open, files) && ok;
  }
  if (files.empty() && ok) {
    return true;
  }
  std::set<std::string> ours; // files.txt's lines
  const std::string text = readText(dir + "/files.txt");
  for (size_t at = 0; at < text.size();) {
    const size_t end = std::min(text.find('\n', at), text.size());
    ours.insert(text.substr(at, end - at));
    at = end + 1;
  }
  const std::string user = userFolder(), name = std::string("Program folder before ") + portBuildVersion();
  const std::string to = user + "/Backups/" + name;
  int kept = 0;
  for (const std::string& file : files) {
    const std::string sha = sha256File(old + "/" + file);
    if (!sha.empty() && (ours.count(sha + " " + file) != 0 || sha == sha256File(root + "/" + file))) {
      removePath(old + "/" + file);
      continue;
    }
    if (!user.empty() && moveFile(old + "/" + file, to + "/" + file)) {
      removePath(old + "/" + file); // (copied to another disk, or kept there by an earlier start)
      kept++;
    } else {
      std::printf("[update] can't keep %s in %s: %s\n", file.c_str(), to.c_str(), SDL_GetError());
      ok = false;
    }
  }
  if (kept > 0) {
    sKept = to;
    std::printf("[update] %d files from the program's folder kept in %s\n", kept, to.c_str());
  }
  if (ok) {
    return true;
  }
  // the rest stays beside the program, out of the next update's way
  std::string aside = dir + "/" + name;
  for (int n = 2; exists(aside); n++) {
    aside = dir + "/" + name + " (" + std::to_string(n) + ")";
  }
  SDL_CreateDirectory(aside.c_str());
  ok = true;
  for (const char* open : kOpenFolders) {
    const std::string from = old + "/" + open;
    if (exists(from) && !SDL_RenamePath(from.c_str(), (aside + "/" + open).c_str())) {
      ok = false;
    }
  }
  sKept = aside;
  std::printf("[update] the replaced docs, examples and mod_sdk %s %s\n", ok ? "kept in" : "not all moved to",
              aside.c_str());
  return ok;
}

// path's links and empty folders taken away; a file there stays, and the folders it is in
void removeEmpty(const std::string& path) {
  SDL_PathType type = SDL_PATHTYPE_NONE;
  if (!portfile::isLink(path)) {
    if (!exists(path, &type) || type != SDL_PATHTYPE_DIRECTORY) {
      return;
    }
    for (const std::string& name : entries(path)) {
      removeEmpty(path + "/" + name);
    }
  }
  removePath(path); // (a folder with something in it isn't removed)
}

// update/old/ cleared, after keepPlayersFiles: of the player's folders only what that left empty
void clearOld(const std::string& old) {
  if (!portfile::isLink(old)) {
    for (const std::string& name : entries(old)) {
      const bool open = std::any_of(std::begin(kOpenFolders), std::end(kOpenFolders),
                                    [&](const char* folder) { return name == folder; });
      if (open) {
        removeEmpty(old + "/" + name);
      } else {
        removeTree(old + "/" + name);
      }
    }
  }
  SDL_RemovePath(old.c_str());
}

// The folders what an update replaced stands in: old, and "old (2)" and so on beside one that couldn't be cleared
std::vector<std::string> oldFolders(const std::string& dir) {
  std::vector<std::string> out;
  for (const std::string& name : entries(dir)) {
    if (name == "old" || name.compare(0, 5, "old (") == 0) {
      out.push_back(name);
    }
  }
  return out;
}

// The new version's own files in those folders, listed for the update after: only at the very start the switch-over
// made (the version it put in place says so), before a player can have changed one
void listOwnFiles(const std::string& root, const std::string& dir) {
  const char* applied = SDL_getenv("TTYD_UPDATE_APPLIED");
  const std::string path = dir + "/files.txt", first = std::string("version ") + (applied != nullptr ? applied : "");
  if (applied == nullptr || readText(path).substr(0, first.size() + 1) == first + "\n") {
    return; // (a later start, or a restart that still names the update)
  }
  std::vector<std::string> files;
  for (const char* folder : kOpenFolders) {
    if (!holdsUserFolder(root + "/" + folder)) { // (one that holds the user folder was left as it was: the player's)
      listFiles(root, folder, files);
    }
  }
  std::string text = first + "\n";
  for (const std::string& file : files) {
    text += sha256File(root + "/" + file) + " " + file + "\n";
  }
  writeText(path, text);
}
#endif

} // namespace

std::string keptFolder() {
#ifdef UPDATE_NONE
  return std::string();
#else
  return sKept;
#endif
}

std::string assetName(const std::string& version) {
#if defined(__ANDROID__) || (defined(__APPLE__) && TARGET_OS_IPHONE)
  // one app for every game version since 0.7.0 (tools/port/release.py's names)
#ifdef __ANDROID__
#ifdef __x86_64__
  return "papercut-" + version + "-android-x86_64.apk"; // (Intel and AMD Chromebooks)
#else
  return "papercut-" + version + "-android-arm64.apk";
#endif
#else
  return "papercut-" + version + "-ios-unsigned.ipa";
#endif
#endif
#if defined(__APPLE__) && !TARGET_OS_IPHONE
  // one universal app for Apple silicon and Intel Macs since 0.6.0 (release.py also uploads it as
  // macos-arm64.zip, the name the updaters before it ask for)
  return "papercut-" + version + "-macos-universal.zip";
#endif
#if defined(_WIN32)
  const char* os = "windows";
#elif defined(__APPLE__)
  const char* os = "macos";
#else
  const char* os = "linux";
#endif
#if defined(__aarch64__) || defined(_M_ARM64)
  const char* arch = "arm64";
#else
  const char* arch = "x64";
#endif
  return "papercut-" + version + "-" + os + "-" + arch + ".zip";
}

std::string stageDir() {
  const std::string root = installRoot();
  if (root.empty()) {
    return std::string();
  }
#ifdef __APPLE__
  const std::string dir = parentOf(root) + "/.papercut-update";
#else
  const std::string dir = root + "/update";
#endif
  // (a link in its place isn't the updater's: the old/ and new/ it would clear there are the player's. No updates from
  // here then, as when the folder can't be written)
  return portfile::isLink(dir) ? std::string() : dir;
}

Mode mode(std::string* why) {
#ifdef UPDATE_NONE
#if defined(__ANDROID__)
  // started by RecompLauncher on Android (its RECOMPLAUNCHER intent extra, set as $RECOMPLAUNCHER by TtydActivity):
  // it installs and updates the APK, so no APK from here
  if (const char* launcher = SDL_getenv("RECOMPLAUNCHER"); launcher != nullptr && std::strcmp(launcher, "1") == 0) {
    if (why != nullptr) {
      *why = "RecompLauncher installs and updates it";
    }
    return Mode::Launcher;
  }
  return Mode::Android; // (update_check.cpp: the APK to Android's installer)
#elif defined(__APPLE__) && TARGET_OS_IPHONE
  (void)why;
  return Mode::AltStore; // an app can't install itself: AltStore's or SideStore's source
#else
  if (why != nullptr) {
    *why = "the browser build is always the newest";
  }
  return Mode::Elsewhere;
#endif
#else
  // RecompLauncher installs and updates the game itself, an update from here would replace files under it
  // (first: its Flatpak has a /.flatpak-info, and its Linux installs are unpacked AppImages, $APPIMAGE unset)
  if (const char* launcher = SDL_getenv("RECOMPLAUNCHER"); launcher != nullptr && std::strcmp(launcher, "1") == 0) {
    if (why != nullptr) {
      *why = "RecompLauncher installs and updates it";
    }
    return Mode::Launcher;
  }
#if defined(__linux__)
  if (exists("/.flatpak-info")) {
    return Mode::Flatpak;
  }
  if (SDL_getenv("APPIMAGE") != nullptr) {
    return Mode::AppImage;
  }
#endif
  static int sChecked = -1; // the install's folder can be written: checked once
  static std::string sWhy;
  if (sChecked < 0) {
    const std::string root = installRoot(), stage = stageDir();
#if defined(_WIN32)
    const bool release = !root.empty() && exists(root + "/ttyd-us.exe");
#elif defined(__APPLE__)
    const bool release = !root.empty();
#else
    const bool release = !root.empty() && exists(root + "/ttyd-us");
#endif
    const std::string probe = stage + "/probe";
    if (!release) {
      sWhy = "this isn't a release's install";
      sChecked = 0;
    } else if (!SDL_CreateDirectory(stage.c_str()) || !writeText(probe, "ok")) {
      sWhy = "the install's folder can't be written";
      sChecked = 0;
    } else {
      SDL_RemovePath(probe.c_str());
      sChecked = 1;
    }
  }
  if (why != nullptr) {
    *why = sWhy;
  }
  return sChecked == 1 ? Mode::Install : Mode::Elsewhere;
#endif
}

std::string sha256File(const std::string& path) {
  SDL_IOStream* io = SDL_IOFromFile(path.c_str(), "rb");
  if (io == nullptr) {
    return std::string();
  }
  Sha256 sha;
  static thread_local uint8_t chunk[65536];
  size_t n;
  while ((n = SDL_ReadIO(io, chunk, sizeof(chunk))) > 0) {
    sha.add(chunk, n);
  }
  SDL_CloseIO(io);
  return sha.hex();
}

bool unfinished() {
  const std::string dir = stageDir();
  return !dir.empty() && exists(dir + "/moving");
}

namespace {
// The install may be half of the version whose moves these are, and what they need is in new/ and old/: nothing is put
// there until a start has finished them, or taken them back
bool movesWait(const std::string& dir, std::string& why) {
  if (!exists(dir + "/moving")) {
    return false;
  }
  why = "the last update isn't finished";
  return true;
}
} // namespace

bool stage(const std::string& zip, const std::string& version, std::string& why) {
  const std::string dir = stageDir();
  if (dir.empty()) {
    why = "this isn't a release's install";
    return false;
  }
  if (movesWait(dir, why)) {
    return false;
  }
  SDL_RemovePath((dir + "/ready").c_str());
  removeTree(dir + "/new");
  SDL_IOStream* io = SDL_IOFromFile(zip.c_str(), "rb");
  if (io == nullptr) {
    why = "the download can't be read";
    return false;
  }
  std::vector<Entry> list;
  bool ok = false;
  try {
    ok = readDirectory(io, list, why);
  } catch (const std::bad_alloc&) {
    why = "out of memory";
  }
  // the zip's one top folder ("papercut-0.3.0-windows-x64/") is dropped
  std::string top;
  for (const Entry& e : list) {
    const size_t slash = e.name.find('/');
    const std::string first = slash == std::string::npos ? std::string() : e.name.substr(0, slash + 1);
    if (first.empty() || (!top.empty() && first != top)) {
      top.clear();
      break;
    }
    top = first;
  }
  int files = 0;
  for (size_t i = 0; ok && i < list.size(); i++) {
    const std::string name = list[i].name.substr(top.size());
    if (name.empty() || name.back() == '/') {
      continue; // a folder: made with its files
    }
    if (!safeName(name)) {
      why = "the zip has a file outside its folder";
      ok = false;
      break;
    }
    try {
      ok = extract(io, list[i], dir + "/new/" + name, why);
    } catch (const std::bad_alloc&) {
      why = "out of memory";
      ok = false;
    }
    files++;
  }
  SDL_CloseIO(io);
  if (ok && files == 0) {
    why = "the zip is empty";
    ok = false;
  }
  if (ok && !writeText(dir + "/ready", version)) {
    why = "can't write beside the install";
    ok = false;
  }
  if (!ok) {
    removeTree(dir + "/new");
  }
  return ok;
}

std::string staged() {
  const std::string dir = stageDir();
  return dir.empty() ? std::string() : readText(dir + "/ready");
}

// --- smaller downloads (tools/port/update_delta.py) ---

namespace {
// the package's name without ".zip": "papercut-<version>-windows-x64"
std::string packageStem(const std::string& version) {
  std::string name = assetName(version);
  if (name.size() > 4 && name.compare(name.size() - 4, 4, ".zip") == 0) {
    name.resize(name.size() - 4);
  }
  return name;
}

bool hexSha(const std::string& s) {
  return s.size() == 64 && s.find_first_not_of("0123456789abcdef") == std::string::npos;
}
} // namespace

std::string manifestName(const std::string& version) { return packageStem(version) + ".manifest.json"; }

std::string deltaName(const std::string& version, const std::string& from) {
  return packageStem(version) + "-from-" + from + ".zip";
}

bool stageDelta(const std::string& manifest, const std::string& deltaZip, const std::string& version,
                std::string& why, DeltaResult* result) {
  const std::string root = installRoot(), dir = stageDir();
  if (root.empty() || dir.empty()) {
    why = "this isn't a release's install";
    return false;
  }
  return stageDeltaAt(root, dir, manifest, deltaZip, version, why, result);
}

bool stageDeltaAt(const std::string& root, const std::string& dir, const std::string& manifest,
                  const std::string& deltaZip, const std::string& version, std::string& why, DeltaResult* result) {
  DeltaResult counts;
  port_json::Json m;
  std::string error;
  const std::vector<uint8_t> text(manifest.begin(), manifest.end());
  if (!port_json::parseJson(text, m, error) || m.type != port_json::Json::Object) {
    why = "the release's file list can't be read";
    return false;
  }
  const port_json::Json* format = m.get("format");
  const port_json::Json* files = m.get("files");
  if (format == nullptr || format->type != port_json::Json::Number || format->n != 1 || files == nullptr ||
      files->type != port_json::Json::Array || files->items.empty() || m.str("version") != version) {
    why = "the release's file list is of another kind";
    return false;
  }
  if (movesWait(dir, why)) {
    return false;
  }
  SDL_RemovePath((dir + "/ready").c_str());
  removeTree(dir + "/new");
  SDL_IOStream* io = SDL_IOFromFile(deltaZip.c_str(), "rb");
  if (io == nullptr) {
    why = "the download can't be read";
    return false;
  }
  // the delta's files by their path in the package (its one top folder dropped, as stage() does)
  std::vector<Entry> list;
  bool ok = false;
  try {
    ok = readDirectory(io, list, why);
  } catch (const std::bad_alloc&) {
    why = "out of memory";
  }
  std::string top;
  for (const Entry& e : list) {
    const size_t slash = e.name.find('/');
    const std::string first = slash == std::string::npos ? std::string() : e.name.substr(0, slash + 1);
    if (first.empty() || (!top.empty() && first != top)) {
      top.clear();
      break;
    }
    top = first;
  }
  std::map<std::string, size_t> inDelta;
  for (size_t i = 0; i < list.size(); i++) {
    inDelta[list[i].name.substr(top.size())] = i;
  }
  for (size_t i = 0; ok && i < files->items.size(); i++) {
    const port_json::Json& f = files->items[i];
    const std::string path = f.str("path"), sha = f.str("sha256"), link = f.str("link");
    if (!safeName(path) || (link.empty() && !hexSha(sha))) {
      why = "the release's file list names a file outside its folder";
      ok = false;
      break;
    }
    // where the install has it: the executable's folder; on macOS the app bundle stands for the package's
    // "<name>.app" (whatever the player named it), and the notes beside the app aren't installed
    std::string local;
#ifdef __APPLE__
    const size_t app = path.find(".app/");
    if (app == std::string::npos || path.find('/') != app + 4) {
      continue;
    }
    local = root + path.substr(app + 4);
#else
    local = root + "/" + path;
#endif
    const std::string to = dir + "/new/" + path;
    const auto at = inDelta.find(path);
    try {
      if (at != inDelta.end()) {
        ok = extract(io, list[at->second], to, why);
        counts.fromDelta++;
      } else if (!link.empty()) {
#if defined(_WIN32)
        why = "the release's file list has a link";
        ok = false;
#else
        char target[4096];
        const ssize_t n = readlink(local.c_str(), target, sizeof(target) - 1);
        SDL_CreateDirectory(parentOf(to).c_str());
        ok = n > 0 && std::string(target, size_t(n)) == link && symlink(link.c_str(), to.c_str()) == 0;
        if (!ok) {
          why = "a file here isn't the one the update expects: " + path;
        }
        counts.kept++;
#endif
      } else {
        SDL_CreateDirectory(parentOf(to).c_str());
        ok = portfile::copyWhole(local, to) && onDisk(to);
        if (!ok) {
          why = "a file the update keeps isn't here: " + path;
        }
        counts.kept++;
      }
    } catch (const std::bad_alloc&) {
      why = "out of memory";
      ok = false;
    }
    if (!ok) {
      break;
    }
    if (link.empty()) {
      // every file, kept or downloaded, as the release has it (a kept file changed here, or a delta that
      // isn't this release's, stops it: the whole zip is downloaded then)
      if (sha256File(to) != sha) {
        why = "a file doesn't match the release's list: " + path;
        ok = false;
        break;
      }
#if !defined(_WIN32)
      const port_json::Json* mode = f.get("mode");
      if (mode != nullptr && mode->type == port_json::Json::Number && mode->n > 0 && mode->n < 01000) {
        chmod(to.c_str(), mode_t(mode->n));
      }
#endif
    }
  }
  SDL_CloseIO(io);
  if (ok && counts.fromDelta + counts.kept == 0) {
    why = "the release's file list is empty";
    ok = false;
  }
  if (ok && !writeText(dir + "/ready", version)) {
    why = "can't write beside the install";
    ok = false;
  }
  if (!ok) {
    removeTree(dir + "/new");
  }
  if (result != nullptr) {
    *result = counts;
  }
  return ok;
}

#ifndef UPDATE_NONE
namespace {

#ifdef _WIN32
std::wstring native(const std::string& path) {
  std::wstring wide(size_t(MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, nullptr, 0)), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, wide.data(), int(wide.size()));
  wide.pop_back();
  std::replace(wide.begin(), wide.end(), L'/', L'\\');
  return wide;
}
#else
const std::string& native(const std::string& path) { return path; }
#endif

// line n (0: the first) of update/placed or update/moving (port/include/port/update_moves.h)
std::string listLine(const std::string& path, int n) {
  const std::string text = readText(path);
  size_t at = 0;
  for (; n > 0 && at != std::string::npos; n--) {
    at = text.find('\n', at);
    at = at == std::string::npos ? at : at + 1;
  }
  return at == std::string::npos ? std::string() : text.substr(at, text.find('\n', at) - at);
}

// What the start before left, then an update that waits put in place; under the lock (port/include/port/update_moves.h).
// true: the program in place is another one than this now, to be started in its stead (version: the one put there, or
// empty for the one before the update).
bool switchOver(const std::string& root, const std::string& dir, std::string& version) {
  const auto at = native(dir), in = native(root);
  const std::string moving = dir + "/moving", placed = dir + "/placed", ready = dir + "/ready";
  int moved = 0;
  if (exists(moving)) { // cut off: the power went, or the program was ended
    version = listLine(moving, 1);
    switch (portUpdateMoves(at.c_str(), in.c_str(), portBuildVersion(), &moved)) {
    case PORT_MOVES_DONE:
      if (moved > 0) {
        std::printf("[update] Paper Cut %s was being put in place when it was cut off: finished; starting it\n",
                    version.c_str());
        return true;
      }
      if (exists(moving)) {
        return false; // (the list couldn't be renamed: nothing is cleared yet)
      }
      break;
    case PORT_MOVES_BACK:
      std::printf("[update] Paper Cut %s was being put in place when it was cut off, and can't be finished: the "
                  "version before is back\n",
                  version.c_str());
      if (exists(moving)) { // (the list can't be renamed, and comes to this at every start)
        const bool here = listLine(moving, 2) == portBuildVersion(); // (the program for what is back is this one)
        version.clear();
        return !here;
      }
      SDL_RemovePath(ready.c_str());
      writeText(dir + "/failed", version);
      version.clear();
      return true;
    case PORT_MOVES_BAD:
      SDL_RemovePath(moving.c_str());
      break;
    case PORT_MOVES_OVER:
      std::printf("[update] Paper Cut %s was being put in place when it was cut off: this one is newer, and stays\n",
                  version.c_str());
      SDL_RemovePath(moving.c_str());
      if (exists(moving)) {
        return false; // (held for a moment: at the next start)
      }
      SDL_RemovePath(ready.c_str());
      removeTree(dir + "/new");
      break;
    default:
      std::printf("[update] Paper Cut %s can't be put in place or taken back now: tried again at the next start\n",
                  version.c_str());
      return false;
    }
  }
  if (const std::string back = listLine(dir + "/failed", 1); !back.empty()) { // (by Paper Cut.exe, which has no log)
    std::printf("[update] Paper Cut %s was being put in place when it was cut off, and couldn't be finished: the "
                "version before is back\n",
                back.c_str());
    writeText(dir + "/failed", back);
  }
  const std::string now = listLine(placed, 1), was = listLine(placed, 2); // (update/placed: until the new one starts)
  const char* applied = SDL_getenv("TTYD_UPDATE_APPLIED");
  const bool told = applied != nullptr && now == applied;
  // (the version replaced, started just before: the new one clears what is left, once it runs)
  if (now.empty() || told || was != portBuildVersion() || was == now) {
    if (!now.empty()) {
      // (cut off before its first start, or Paper Cut.exe finished the moves. A newer one unpacked by hand since: it wasn't
      // updated to that one)
      if (!told && !pumNewer(portBuildVersion(), now.c_str())) {
        SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "TTYD_UPDATE_APPLIED", now.c_str(), true);
      }
      if (readText(ready) == now) {
        SDL_RemovePath(ready.c_str()); // (cut off between the list and this)
      }
      if (!exists(ready)) {
        removeTree(dir + "/new");
      }
      SDL_RemovePath((dir + "/failed").c_str());
    }
    // the last update's (on Windows, once that program has ended)
    const std::vector<std::string> olds = oldFolders(dir);
    for (const std::string& old : olds) {
      if (keepPlayersFiles(root, dir, old)) {
        clearOld(dir + "/" + old);
      }
    }
    if (!now.empty() || !olds.empty()) {
      listOwnFiles(root, dir);
    }
    SDL_RemovePath(placed.c_str());
  }

  version = readText(ready);
  if (version.empty()) {
    return false;
  }
  if (pumNewer(portBuildVersion(), version.c_str())) { // (a newer one unpacked over the install by hand since)
    std::printf("[update] Paper Cut %s was to be put in place: this one is newer, and stays\n", version.c_str());
    SDL_RemovePath(ready.c_str());
    removeTree(dir + "/new");
    return false;
  }
  std::string old = "old";
  for (int n = 2; exists(dir + "/" + old) || portfile::isLink(dir + "/" + old); n++) {
    old = "old (" + std::to_string(n) + ")"; // (something in it can't be deleted: a program that still runs, say)
  }
  std::string list = std::string(PUM_FORMAT "\n") + version + "\n" + portBuildVersion() + "\n" + old + "\n";
  size_t count = 0;
  for (const std::string& name : entries(dir + "/new")) {
#ifdef __APPLE__
    // the app alone (the zip's notes beside it stay out of /Applications), at the bundle's own path
    if (name.size() <= 4 || name.compare(name.size() - 4, 4, ".app") != 0 || count > 0) {
      continue;
    }
    const std::string to = root;
#else
    const std::string to = root + "/" + name;
#endif
    if (samePath(to, dir) || holdsUserFolder(to)) {
      std::printf("[update] %s left as it is (the update's or the user's folder)\n", to.c_str());
      continue;
    }
    list += (pumThere(native(to).c_str()) ? "1 " : "0 ") +
            std::to_string(pumId(native(dir + "/new/" + name).c_str())) + " " + name + "\n";
    count++;
  }
  list += "end\n";
  if (count > 0 && count <= PUM_MAX && list.size() < PUM_TEXT - 1) {
    if (!SDL_CreateDirectory((dir + "/" + old).c_str()) || !writeText(moving, list)) {
      std::printf("[update] can't write beside the install (%s): tried again at the next start\n", SDL_GetError());
      return false; // (nothing has moved)
    }
    SDL_RemovePath(ready.c_str()); // (tried once: a failure isn't tried at every start)
    const int result = portUpdateMoves(at.c_str(), in.c_str(), portBuildVersion(), &moved);
    if (result == PORT_MOVES_DONE) {
      removeTree(dir + "/new");
      SDL_RemovePath((dir + "/failed").c_str());
      std::printf("[update] Paper Cut %s is in place (%zu entries); starting it\n", version.c_str(), count);
      return true;
    }
    if (result != PORT_MOVES_BACK) {
      std::printf("[update] Paper Cut %s can't be put in place or taken back now: tried again at the next start\n",
                  version.c_str());
      return false;
    }
  }
  SDL_RemovePath(ready.c_str());
  std::fprintf(stdout, "[update] Paper Cut %s was not installed; this version goes on\n", version.c_str());
  writeText(dir + "/failed", version);
  return false;
}

} // namespace
#endif

} // namespace port_update

// Tests ($TTYD_UPDATE_DELTA_TEST=<folder>, tools/port/update_delta.py fixture): the folder's install/
// (an older release unpacked), manifest.json and delta.zip put together in its stage/ as an update would
// be, then the program ends: 0 staged, 7 not (and why). Nothing of this program's own install is touched.
static void deltaTest(const char* folder) {
  const std::string base = folder;
  std::string manifest;
  {
    size_t size = 0;
    void* data = SDL_LoadFile((base + "/manifest.json").c_str(), &size);
    manifest = data != nullptr ? std::string(static_cast<char*>(data), size) : std::string();
    SDL_free(data);
  }
  port_json::Json m;
  std::string error, why;
  const std::vector<uint8_t> text(manifest.begin(), manifest.end());
  const std::string version = port_json::parseJson(text, m, error) ? m.str("version") : std::string();
  port_update::DeltaResult counts;
  const bool ok = port_update::stageDeltaAt(base + "/install", base + "/stage", manifest, base + "/delta.zip",
                                            version, why, &counts);
  if (ok) {
    std::printf("[update] delta test: staged %s (%d files from the delta, %d kept)\n", version.c_str(),
                counts.fromDelta, counts.kept);
  } else {
    std::printf("[update] delta test: failed: %s\n", why.c_str());
  }
  std::fflush(stdout);
  std::_Exit(ok ? 0 : 7);
}

extern "C" void portUpdateApplyStaged(int argc, char** argv) {
  if (const char* test = SDL_getenv("TTYD_UPDATE_DELTA_TEST"); test != nullptr && test[0] != '\0') {
    deltaTest(test);
  }
#ifdef UPDATE_NONE
  (void)argc;
  (void)argv;
#else
  using namespace port_update;
  if (mode() == Mode::Launcher) {
    return; // (RecompLauncher's install: nothing here moves its files, an update staged before is left as it is)
  }
  const std::string dir = stageDir();
  if (dir.empty() || (!exists(dir + "/ready") && !exists(dir + "/moving") && !exists(dir + "/placed") &&
                      oldFolders(dir).empty())) {
    return;
  }
  // the program to start again, asked for before anything moves: Linux names the running file by where it is now, and
  // after the move that is update/old/, the version just replaced
  const std::string exe = selfExe();
  PumLock lock; // (of two copies started together, the second would clear or take back what the first is moving)
  if (const int held = portUpdateLock(native(dir).c_str(), &lock); held != 1) {
    std::printf(held == 0 ? "[update] another copy of the game is at the update: nothing done here\n"
                          : "[update] the install's folder can't be written: what an update left there stays\n");
    return;
  }
  std::string version; // the one put in place; empty: the one before is back
  const bool again = switchOver(installRoot(), dir, version);
  portUpdateUnlock(lock);
  std::fflush(stdout);
  if (!again) {
    return;
  }
  // the program in place now, from the same path, with the same arguments
  std::vector<const char*> args{exe.c_str()};
  for (int i = 1; i < argc; i++) {
    args.push_back(argv[i]);
  }
  args.push_back(nullptr);
  if (version.empty()) {
    SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "TTYD_UPDATE_APPLIED");
  } else {
    SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "TTYD_UPDATE_APPLIED", version.c_str(), true);
  }
  SDL_Process* process = exe.empty() ? nullptr : SDL_CreateProcess(args.data(), false);
  if (process == nullptr) {
    std::fprintf(stdout, "[update] can't start the new version (%s): this one goes on\n", SDL_GetError());
    // (and a build of another version started from this launcher later mustn't think it was updated)
    SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "TTYD_UPDATE_APPLIED");
    return;
  }
  portModsStartedOk();         // an update's restart isn't a failed start (safe mode, port/include/port/mods.h)
  portEndForStarted(process); // it runs on; this one ends
#endif
}
