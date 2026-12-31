// Whole-file reads and writes the settings page's features share (port/settings/features/*.cpp).
#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>
#if !defined(_WIN32) && !defined(__EMSCRIPTEN__)
#include <unistd.h>
#endif
#ifdef __APPLE__
#include <TargetConditionals.h>
#endif
#if defined(__APPLE__) && TARGET_OS_IPHONE
#include "port/ios_pc.h" // portIosStorePath / portIosResolvePath
#endif

extern "C" {
FILE* portKeptOpen(const char* path, const char* mode, int* read); // port/file_write.h
FILE* portFopenSoon(const char* path, const char* mode);          // port/file_pc.h
int portKeptHeld(const char* path);
}

namespace portfile {

// A remembered path (the launcher's library.txt and last_disc.txt, and whatever reads them), as it is kept
// and back. iOS: relative to the app's container, which moves with a reinstall or an update (ios_pc.h; an
// older build's absolute path is found under today's container, or by its file name in Documents);
// elsewhere as it is.
inline std::string storePath(const std::string& path) {
#if defined(__APPLE__) && TARGET_OS_IPHONE
  char out[4096];
  portIosStorePath(path.c_str(), out, sizeof(out));
  return out;
#else
  return path;
#endif
}

inline std::string resolvePath(const std::string& stored) {
#if defined(__APPLE__) && TARGET_OS_IPHONE
  if (stored.empty()) {
    return stored;
  }
  char out[4096];
  portIosResolvePath(stored.c_str(), out, sizeof(out));
  return out;
#else
  return stored;
#endif
}

inline bool isSeparator(char c) { return c == '/' || c == '\\'; }

// path without its trailing separators (a root, "/" or "C:/", keeps its own)
inline std::string trimTrailing(std::string path) {
  while (path.size() > 1 && isSeparator(path.back()) && path[path.size() - 2] != ':') {
    path.pop_back();
  }
  return path;
}

// a symbolic link or a junction (features/file_links.cpp): never followed by a folder copy or removal
bool isLink(const std::string& path);

// A file the player picked (the system's file picker) or dropped (features/file_links.cpp). Android's
// picker gives content:// URIs, which SDL_GetPathInfo and stat() can't see though SDL_IOFromFile opens
// them (port/include/port/android_pc.h): every size or kind check on a picked or dropped path goes
// through these, never SDL_GetPathInfo. pickedInfo: true when it is a file that can be read, with its
// size (size may be null; 0 when the system doesn't tell it, which only a content URI can do).
bool pickedInfo(const std::string& path, uint64_t* size);
// its bytes, when it is a readable file of at most maxBytes; false otherwise (too big, a folder, gone).
// Never reads more than maxBytes + one step, even when the system didn't tell the size.
bool readPicked(const std::string& path, uint64_t maxBytes, std::vector<uint8_t>& out);

// how deep a folder copy goes at most (a mod's, the user folder's)
constexpr int kMaxTreeDepth = 32;

// dir and name joined by exactly one separator, whatever either has at the seam
inline std::string join(const std::string& dir, const std::string& name) {
  size_t from = 0;
  while (from < name.size() && isSeparator(name[from])) {
    from++;
  }
  if (dir.empty()) {
    return name.substr(from);
  }
  std::string out = trimTrailing(dir);
  if (!isSeparator(out.back())) {
    out += '/';
  }
  return out + name.substr(from);
}

// the file's bytes as a string ("" when it can't be read)
inline std::string readFile(const std::string& path) {
  size_t size = 0;
  void* data = SDL_LoadFile(path.c_str(), &size);
  std::string out;
  if (data != nullptr) {
    out.assign(static_cast<const char*>(data), size);
    SDL_free(data);
  }
  return out;
}

// the file's bytes (none when it can't be read)
inline std::vector<uint8_t> readAll(const std::string& path) {
  size_t size = 0;
  void* data = SDL_LoadFile(path.c_str(), &size);
  std::vector<uint8_t> bytes;
  if (data != nullptr) {
    bytes.assign(static_cast<uint8_t*>(data), static_cast<uint8_t*>(data) + size);
    SDL_free(data);
  }
  return bytes;
}

// portKeptHeld, once there is a file it can hold (save_files.cpp, readKept). A pointer: the small programs that only write
// (the tests, the headless Archipelago client) needn't have the game's file code.
inline int (*keptHeld)(const char* path) = nullptr;

// A file that is read whole and later written back whole from memory (a list, records, notes), read: portKeptOpen's rule
// (port/file_write.h) on the settings' side. read false: it is there and can't be read now (another program holds it,
// a cloud folder's file isn't on this device). It isn't an empty one: the caller asks again when it next needs it (once a
// second at most goes to the disk), and until it has been read writeAll and the C side's calls put nothing over it. What
// the player added meanwhile is then joined with what the file has. tools/port/whole_file_lint.py holds every such file to this.
inline std::string readKept(const std::string& path, bool& read) {
  keptHeld = portKeptHeld;
  int is = 1;
  std::string out;
  if (FILE* f = portKeptOpen(path.c_str(), "rb", &is)) {
    char part[8192];
    for (size_t n; (n = std::fread(part, 1, sizeof(part), f)) > 0;) {
      out.append(part, n);
    }
    is = std::ferror(f) == 0;
    std::fclose(f);
  }
  read = is != 0;
  return read ? out : std::string();
}
// ... where a start or a load needs what it has: one held for a moment (a virus scanner's look) is waited for, 0.2 s
inline std::string readKeptSoon(const std::string& path, bool& read) {
  if (!portKeptHeld(path.c_str())) {
    if (FILE* f = portFopenSoon(path.c_str(), "rb")) {
      std::fclose(f);
    }
  }
  return readKept(path, read);
}

// How writeAll leaves the file. kSync (saves, cards, lists, settings: anything written on a
// player's action): on the disk before the rename, so a power cut just after can't leave an empty
// file in its place (as file_write_pc.c does on the C side). kNoSync, for small files written often
// or worth little (a text field's value): the rename alone keeps them whole against a crash; a
// physical flush each time would stall the caller on a slow disk or SD card.
enum Sync { kSync, kNoSync };

// f's bytes on the disk: Windows' SDL_FlushIO is already FlushFileBuffers; elsewhere SDL's stdio
// backend only flushes to the OS, so the descriptor is synced here
inline bool syncToDisk(SDL_IOStream* f) {
#if defined(_WIN32) || defined(__EMSCRIPTEN__)
  (void)f;
  return true;
#else
  const SDL_PropertiesID props = SDL_GetIOProperties(f);
  int fd = static_cast<int>(SDL_GetNumberProperty(props, SDL_PROP_IOSTREAM_FILE_DESCRIPTOR_NUMBER, -1));
  if (fd < 0) {
    if (FILE* fp = static_cast<FILE*>(SDL_GetPointerProperty(props, SDL_PROP_IOSTREAM_STDIO_FILE_POINTER, nullptr))) {
      fd = fileno(fp);
    }
  }
  if (fd >= 0 && fsync(fd) != 0) {
    SDL_SetError("the file couldn't be synced to the disk");
    return false;
  }
  return true; // (no descriptor: a backend with nothing to sync)
#endif
}

// the file written whole or not at all: to path.tmp, then renamed over path (see Sync); not over one readKept couldn't read
inline bool writeAll(const std::string& path, const void* data, size_t size, Sync sync = kSync) {
  if (keptHeld != nullptr && keptHeld(path.c_str())) {
    SDL_SetError("another program holds %s", path.c_str());
    return false; // (what it has was never read: nothing goes over it)
  }
  SDL_IOStream* f = SDL_IOFromFile((path + ".tmp").c_str(), "wb");
  bool ok = f != nullptr && (size == 0 || SDL_WriteIO(f, data, size) == size) &&
            (sync == kNoSync || (SDL_FlushIO(f) && syncToDisk(f)));
  if (f != nullptr) {
    // (a full disk or a removed SD card shows up only here on the stdio-buffered backends: never renamed in)
    ok = SDL_CloseIO(f) && ok;
  }
  if (ok && SDL_RenamePath((path + ".tmp").c_str(), path.c_str())) {
    return true;
  }
  const std::string why = SDL_GetError(); // (the callers show it: not the clean-up's)
  SDL_RemovePath((path + ".tmp").c_str());
  SDL_SetError("%s", why.c_str());
  return false;
}

inline bool writeAll(const std::string& path, const std::string& text, Sync sync = kSync) {
  return writeAll(path, text.data(), text.size(), sync);
}

// path's text isn't what it should be (a hand edit gone wrong, a damaged disk): put beside it, as path.bad, before
// anything is written over it. Never over another one there (.bad2 ...). The name it has now, "" not kept.
inline std::string keepBad(const std::string& path, const std::string& text) {
  for (int i = 1; i < 10; i++) {
    const std::string at = path + ".bad" + (i > 1 ? std::to_string(i) : std::string());
    bool read = false;
    const std::string there = readKept(at, read);
    if (read && (there == text || (there.empty() && writeAll(at, text)))) {
      return at.substr(at.find_last_of("/\\") + 1);
    }
  }
  return {};
}

// readKept, a line at a time to take(const char*), which says false of one that is none of the file's. The others are read
// all the same; the file as it was is kept beside it then (keepBad): kept is its name. Anything in it?
template <class Take>
bool readLines(const std::string& path, bool& read, std::string& kept, Take&& take) {
  const std::string text = readKept(path, read);
  bool bad = false;
  for (size_t at = 0, end; at < text.size(); at = end + 1) {
    end = text.find('\n', at);
    end = end == std::string::npos ? text.size() : end;
    const std::string line = text.substr(at, end - at);
    bad |= line.find_first_not_of(" \t\r") != std::string::npos && !take(line.c_str());
  }
  kept = bad ? keepBad(path, text) : std::string();
  return !text.empty();
}

#ifndef PORT_HEADLESS_AP_SDL_H // (the headless Archipelago library's SDL stand-in has no copy: it needs none)
// from copied over to whole or not at all: to to.tmp (SDL_CopyFile; its size checked against from's), then
// renamed over to. SDL_CopyFile alone writes to in place: a full disk left it cut short, the old file gone. On
// false to is as it was and no .tmp is left.
inline bool copyWhole(const std::string& from, const std::string& to) {
  const std::string tmp = to + ".tmp";
  SDL_PathInfo a, b;
  bool ok = SDL_GetPathInfo(from.c_str(), &a) && SDL_CopyFile(from.c_str(), tmp.c_str());
  if (ok && (!SDL_GetPathInfo(tmp.c_str(), &b) || b.size != a.size)) {
    SDL_SetError("the copy of %s came out short", from.c_str());
    ok = false;
  }
  if (ok && SDL_RenamePath(tmp.c_str(), to.c_str())) {
    return true;
  }
  const std::string why = SDL_GetError();
  SDL_RemovePath(tmp.c_str());
  SDL_SetError("%s", why.c_str());
  return false;
}

// from read to its end and put at to whole or not at all: to to.tmp, renamed over to once every byte is there. Unlike
// copyWhole it also takes what a picker or a drop gave (Android's content:// URIs), and from may be to itself, by
// whatever name. step(bytes) after each piece. Not kDone: to is as it was, no .tmp is left, SDL_GetError() says why.
enum class CopyEnd { kDone, kCantRead, kCantWrite, kFailed };
template <class Step>
CopyEnd copyRead(const std::string& from, const std::string& to, Step&& step) {
  SDL_IOStream* in = SDL_IOFromFile(from.c_str(), "rb");
  if (in == nullptr) {
    return CopyEnd::kCantRead;
  }
  const std::string tmp = to + ".tmp";
  SDL_IOStream* out = SDL_IOFromFile(tmp.c_str(), "wb");
  if (out == nullptr) {
    const std::string why = SDL_GetError();
    SDL_CloseIO(in);
    SDL_SetError("%s", why.c_str());
    return CopyEnd::kCantWrite;
  }
  std::vector<uint8_t> buf(1 << 20);
  bool ok = true;
  for (;;) {
    const size_t n = SDL_ReadIO(in, buf.data(), buf.size());
    if (n == 0) {
      ok = SDL_GetIOStatus(in) == SDL_IO_STATUS_EOF;
      break;
    }
    if (SDL_WriteIO(out, buf.data(), n) != n) {
      ok = false;
      break;
    }
    step(static_cast<uint64_t>(n));
  }
  std::string why = ok ? std::string() : SDL_GetError();
  // (over a file that is there: on the disk before the rename, as writeAll's; a new one among hundreds isn't waited for)
  SDL_PathInfo info;
  ok = ok && (!SDL_GetPathInfo(to.c_str(), &info) || (SDL_FlushIO(out) && syncToDisk(out)));
  ok = SDL_CloseIO(out) && ok;
  SDL_CloseIO(in); // (before the rename: from may be to)
  if (ok && SDL_RenamePath(tmp.c_str(), to.c_str())) {
    return CopyEnd::kDone;
  }
  why = why.empty() ? SDL_GetError() : why;
  SDL_RemovePath(tmp.c_str());
  SDL_SetError("%s", why.c_str());
  return CopyEnd::kFailed;
}

// copyWhole for a file a folder's list named a moment ago, the game going on meanwhile: one gone since is no failure,
// nor is one being written (.tmp, .new: renamed over its own once whole) that can't be copied
inline bool copyListed(const std::string& from, const std::string& to) {
  if (copyWhole(from, to)) {
    return true;
  }
  const std::string why = SDL_GetError();
  SDL_PathInfo info;
  const std::string end = from.size() > 4 ? from.substr(from.size() - 4) : std::string();
  if (SDL_strcasecmp(end.c_str(), ".tmp") == 0 || SDL_strcasecmp(end.c_str(), ".new") == 0 ||
      !SDL_GetPathInfo(from.c_str(), &info)) {
    return true;
  }
  SDL_SetError("%s", why.c_str());
  return false;
}
#endif

} // namespace portfile
