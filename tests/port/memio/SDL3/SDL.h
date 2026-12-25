/* SDL's file calls that port/settings/features/mods_archive.cpp uses, over files kept in memory: what
 * tests/port/archive_test.cpp reads and unpacks never touches the disk. Not SDL's own header. */
#pragma once

#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>

typedef int64_t Sint64;
enum SDL_IOWhence { SDL_IO_SEEK_SET, SDL_IO_SEEK_CUR, SDL_IO_SEEK_END };

struct SDL_IOStream {
  std::vector<uint8_t>* file;
  size_t at;
};

inline std::map<std::string, std::vector<uint8_t>>& memFiles() {
  static std::map<std::string, std::vector<uint8_t>> sFiles;
  return sFiles;
}

inline SDL_IOStream* SDL_IOFromFile(const char* path, const char* mode) {
  auto& files = memFiles();
  if (mode[0] == 'w') {
    files[path].clear();
  } else if (files.count(path) == 0) {
    return nullptr;
  }
  return new SDL_IOStream{&files[path], 0};
}
inline bool SDL_CloseIO(SDL_IOStream* io) {
  delete io;
  return true;
}
inline Sint64 SDL_GetIOSize(SDL_IOStream* io) { return static_cast<Sint64>(io->file->size()); }
inline Sint64 SDL_SeekIO(SDL_IOStream* io, Sint64 to, SDL_IOWhence whence) {
  const Sint64 at = to + (whence == SDL_IO_SEEK_SET ? 0 : whence == SDL_IO_SEEK_CUR ? Sint64(io->at) : SDL_GetIOSize(io));
  if (at < 0) {
    return -1;
  }
  io->at = static_cast<size_t>(at);
  return at;
}
inline Sint64 SDL_TellIO(SDL_IOStream* io) { return static_cast<Sint64>(io->at); }
inline size_t SDL_ReadIO(SDL_IOStream* io, void* out, size_t n) {
  if (io->at >= io->file->size()) {
    return 0;
  }
  n = n < io->file->size() - io->at ? n : io->file->size() - io->at;
  std::memcpy(out, io->file->data() + io->at, n);
  io->at += n;
  return n;
}
inline size_t SDL_WriteIO(SDL_IOStream* io, const void* data, size_t n) {
  const uint8_t* p = static_cast<const uint8_t*>(data);
  io->file->insert(io->file->end(), p, p + n);
  return n;
}
inline bool SDL_CreateDirectory(const char*) { return true; }
