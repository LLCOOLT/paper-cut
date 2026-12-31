// A made set's pictures on the disk itself, before its ready.txt says they are all there (remake_icons.cpp,
// remake_ui.cpp in port/settings/features): they are written and renamed one by one without waiting for the disk, so a
// power cut within seconds left blank ones in a set marked ready, never made again.
#pragma once

#include <filesystem>
#include <functional>
#include <system_error>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

namespace rtex {

inline bool fileOnDisk(const std::filesystem::path& file) {
#ifdef _WIN32
  const int fd = _wopen(file.c_str(), _O_RDWR | _O_BINARY);
  const bool ok = fd >= 0 && _commit(fd) == 0;
  if (fd >= 0) {
    _close(fd);
  }
#else
  const int fd = ::open(file.c_str(), O_RDONLY);
  const bool ok = fd >= 0 && ::fsync(fd) == 0;
  if (fd >= 0) {
    ::close(fd);
  }
#endif
  return ok;
}

// every file of the folder and of the folders in it; step(files so far) before each, false: stop. The files flushed (one
// that can't be is left: the rest still go), -1 stopped
inline int setOnDisk(const std::filesystem::path& dir, const std::function<bool(int)>& step) {
  std::error_code ec;
  int n = 0;
  for (std::filesystem::recursive_directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
    std::error_code is;
    if (!it->is_regular_file(is)) {
      continue;
    }
    if (!step(n)) {
      return -1;
    }
    n += fileOnDisk(it->path());
  }
  return n;
}

} // namespace rtex
