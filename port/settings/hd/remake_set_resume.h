// The manifest of a remake 2D set being made (remake_ui.cpp, remake_icons.cpp), so that a run that was cut off goes on
// where it stopped: a line a piece ("<name> done|missing|fail <texture>"), written out after each table row.
#pragma once

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <string>
#include <unordered_set>

namespace rtex {

struct SetManifest {
  std::unordered_set<std::string> kept; // the pieces a run before made whole
  std::ofstream out;

  // resume: the pieces dir's manifest says are done and whose file is there (hasFile) are kept; else a new manifest.
  // False if the folder can't be written
  bool open(const std::string& dir, bool resume, const std::function<bool(const std::string&)>& hasFile) {
    namespace fs = std::filesystem;
    const auto at = [&dir](const char* name) {
      const std::string s = dir + "/" + name;
      return fs::path(std::u8string(s.begin(), s.end()));
    };
    std::string lines;
    if (resume) {
      std::ifstream in(at("manifest.txt"), std::ios::binary);
      const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
      for (size_t from = 0, end; (end = text.find('\n', from)) != std::string::npos; from = end + 1) {
        const std::string line = text.substr(from, end - from); // (a last line with no end was cut off: made again)
        const size_t sp = line.find(" done ");
        if (sp != std::string::npos && hasFile(line.substr(0, sp)) && kept.insert(line.substr(0, sp)).second) {
          lines += line + "\n";
        }
      }
    }
    // (through a second file: cut off here, the lines before are still there for the next run)
    {
      std::ofstream next(at("manifest.tmp"), std::ios::binary | std::ios::trunc);
      next << lines;
      next.close();
      if (!next) {
        return false;
      }
    }
    std::error_code ec;
    fs::rename(at("manifest.tmp"), at("manifest.txt"), ec);
    if (ec) {
      return false;
    }
    out.open(at("manifest.txt"), std::ios::binary | std::ios::app);
    return bool(out);
  }
};

// a made file that is there, not empty and not zeros (what a power cut leaves of one whose bytes weren't on the disk yet;
// a picture starts with its kind's letters)
inline bool madeFile(const std::string& path) {
  std::ifstream in(std::filesystem::path(std::u8string(path.begin(), path.end())), std::ios::binary);
  char first[4] = {};
  in.read(first, sizeof(first));
  return in.gcount() == sizeof(first) && (first[0] != 0 || first[1] != 0 || first[2] != 0 || first[3] != 0);
}

} // namespace rtex
