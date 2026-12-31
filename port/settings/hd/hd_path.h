// The HD code's file paths: std::filesystem's, made from and turned back into UTF-8 text.
//
// Every path here is UTF-8 (SDL's, the linked folder's, the user folder's). On Windows a std::filesystem::path made
// from a plain std::string, and its string(), use the system's code page instead: a folder named José became another
// one, and on a Japanese, Korean or Chinese Windows a name its code page can't take (太郎) threw, which ended the game.
//
// `namespace fs = hdfs;` in a file and its paths are right both ways. Letters that can't be turned are an empty path
// or text, never a throw. tools/port/path_lint.py keeps the plain ones out.
#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace hdfs {

inline std::string text(const std::filesystem::path& p, bool generic = false) {
  try {
    const std::u8string s = generic ? p.generic_u8string() : p.u8string();
    return std::string(s.begin(), s.end());
  } catch (const std::system_error&) {
    return {};
  }
}

class path : public std::filesystem::path {
  using Base = std::filesystem::path;
  static Base from(std::string_view s) {
    try {
      return Base(std::u8string(s.begin(), s.end()));
    } catch (const std::system_error&) {
      return {};
    }
  }

public:
  path() = default;
  path(const std::string& s) : Base(from(s)) {}
  path(const char* s) : Base(from(s)) {}
  path(const Base& p) : Base(p) {}
  path(Base&& p) : Base(std::move(p)) {}

  std::string string() const { return text(*this); }
  std::string generic_string() const { return text(*this, true); }
  path parent_path() const { return Base::parent_path(); }
  path filename() const { return Base::filename(); }
  path stem() const { return Base::stem(); }
  path extension() const { return Base::extension(); }
  friend path operator/(const path& a, const path& b) {
    return static_cast<const Base&>(a) / static_cast<const Base&>(b);
  }
};

inline bool create_directories(const path& p, std::error_code& ec) { return std::filesystem::create_directories(p, ec); }

// a folder and every one above it, each with the romfs folder in it (where the remake's root may be: rtex::rootTries)
inline std::vector<std::string> foldersAbove(const std::string& folder) {
  std::vector<std::string> out;
  for (path p = path(folder); !p.empty() && p != p.parent_path(); p = p.parent_path()) {
    out.push_back(p.string());
    out.push_back((p / "romfs").string());
  }
  return out;
}

} // namespace hdfs
