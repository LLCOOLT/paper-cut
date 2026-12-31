// The files' side of "Make this copy portable" (portable.cpp; tests/port/portable_copy_test.cpp): the user folder
// copied to User beside the program. A User folder that stands there already (from portable play before) is never
// written into: it is kept whole beside the new one, as "User <date>".
#pragma once

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "../file_util.h"

namespace portable {

// the copy's name until it is whole
inline const char* const kCopying = "User (copying)";

// What is played between the copy and the first start from it is in the folder it was made from: the copy has a note of
// what it was made of (that folder, a mark, and each file as it was then), the folder has the mark, and that start
// brings what changed since (catchUp). Both go with it
inline const char* const kMadeFrom = "portable_made_from.txt";
inline const char* const kMadeMark = "portable_made.txt";

struct Copied {
  bool ok = false;
  std::string kept; // the User folder that was there before, by its new name ("" when there was none)
  std::string left; // links that lead nowhere, or back into a folder being copied: not copied ("a, b")
};

struct Stamp { // a file as it was
  Uint64 size = 0;
  SDL_Time time = 0;
  bool operator==(const Stamp& o) const { return size == o.size && time == o.time; }
};
using Stamps = std::map<std::string, Stamp>; // by its path in the folder

struct Walk {
  std::vector<std::string> in;   // the real places of the folders the walk is in, and of the copy
  Stamps files;                  // each file, as it was just before its copy
  std::set<std::string> folders; // each folder listed ("" the folder itself)
  std::string left;
  const Stamps* had = nullptr; // (catchUp: a file still as it was then is left)
  int brought = 0;
  std::vector<std::string> failed; // the files that couldn't be copied
  bool unlisted = false;           // (and a folder that couldn't be read: which of its files, nobody knows)
};

inline bool standsThere(const std::string& path) {
  SDL_PathInfo info;
  return portfile::isLink(path) || SDL_GetPathInfo(path.c_str(), &info);
}

// where path really is, its links followed ("" when it leads nowhere)
inline std::string realPlace(const std::string& path) {
  std::error_code ec;
  const auto at = std::filesystem::canonical(std::filesystem::path(std::u8string(path.begin(), path.end())), ec);
  const std::u8string text = ec ? std::u8string() : at.generic_u8string();
  return std::string(text.begin(), text.end());
}

// (a linked folder or file is copied as what it leads to, unless that holds a folder being copied, or the copy: it would
// go round without end. No deeper than portfile::kMaxTreeDepth)
inline bool copyTree(Walk& w, const std::string& from, const std::string& to, const std::string& rel = "", int depth = 0) {
  SDL_PathInfo info;
  const bool link = depth > 0 && portfile::isLink(from);
  const bool there = SDL_GetPathInfo(from.c_str(), &info);
  if (there && info.type == SDL_PATHTYPE_FILE) {
    const Stamp now{info.size, info.modify_time};
    w.files[rel] = now;
    if (w.had != nullptr) {
      const auto was = w.had->find(rel);
      if (was != w.had->end() && was->second == now) {
        return true;
      }
    }
    // (a short copy is never "ok": the marker makes User the live folder)
    if (!portfile::copyListed(from, to)) {
      w.failed.push_back(rel);
      return false;
    }
    w.brought++;
    return true;
  }
  const std::string real = there ? realPlace(from) : std::string();
  bool round = link && real.empty();
  for (const std::string& in : w.in) {
    round = round || (link && (in == real || in.compare(0, real.size() + 1, real + "/") == 0));
  }
  if (round) {
    w.left += (w.left.empty() ? "" : ", ") + rel;
    return true;
  }
  if (!there) {
    return true;
  }
  if (depth > portfile::kMaxTreeDepth) {
    w.unlisted = true;
    return false;
  }
  SDL_CreateDirectory(to.c_str());
  if (depth == 0) {
    w.in.push_back(realPlace(to));
  }
  w.in.push_back(real);
  int count = 0;
  char** names = SDL_GlobDirectory(from.c_str(), "*", 0, &count);
  bool ok = names != nullptr; // (a folder that can't be read: never an empty copy called done)
  if (ok) {
    w.folders.insert(rel);
  } else {
    w.unlisted = true;
  }
  for (int i = 0; names != nullptr && i < count; i++) {
    const size_t len = std::strlen(names[i]);
    // (a .tmp is a file being written whole as the game goes on meanwhile, renamed over its own once
    // done: never one to copy, the finished file is)
    if (len >= 4 && SDL_strcasecmp(names[i] + len - 4, ".tmp") == 0) {
      continue;
    }
    // (the program's folder may lie in the user folder: never this copy into itself, nor one cut short before)
    if (std::strncmp(names[i], kCopying, std::strlen(kCopying)) == 0 || std::strcmp(names[i], kMadeFrom) == 0 ||
        std::strcmp(names[i], kMadeMark) == 0) {
      continue;
    }
    if (std::strchr(names[i], '/') == nullptr && std::strchr(names[i], '\\') == nullptr) {
      ok = copyTree(w, from + "/" + names[i], to + "/" + names[i], rel.empty() ? names[i] : rel + "/" + names[i],
                    depth + 1) &&
           ok;
    }
  }
  SDL_free(names);
  w.in.pop_back();
  return ok;
}

// "Back up all saves now" (save_manager.cpp): a folder of the user folder's into the backup as name, what its links lead to
// copied with it; left: the links that couldn't be, added to ("Save files/cloud, ..."). The folder itself may be a link
inline bool backUp(const std::string& from, const std::string& to, const std::string& name, std::string& left) {
  Walk w;
  if (!standsThere(from)) {
    return true; // (no save of that release yet)
  }
  const bool away = portfile::isLink(from) && realPlace(from).empty(); // (its drive is out)
  const bool ok = away || copyTree(w, from, to, name);
  if (const std::string& missed = away ? name : w.left; !missed.empty()) {
    left += (left.empty() ? "" : ", ") + missed;
  }
  return ok;
}

// a folder of the copy's own making, not finished: only ever one that wasn't there before it began
inline void removeCopy(const std::string& path) {
  SDL_PathInfo info;
  if (!portfile::isLink(path) && SDL_GetPathInfo(path.c_str(), &info) && info.type == SDL_PATHTYPE_DIRECTORY) {
    int count = 0;
    char** names = SDL_GlobDirectory(path.c_str(), "*", 0, &count);
    for (int i = 0; names != nullptr && i < count; i++) {
      if (std::strchr(names[i], '/') == nullptr && std::strchr(names[i], '\\') == nullptr) {
        removeCopy(path + "/" + names[i]);
      }
    }
    SDL_free(names);
  }
  SDL_RemovePath(path.c_str());
}

// (a virus scanner may hold a file of the new copy open for a moment: Windows refuses the folder's rename then)
inline bool renameFolder(const std::string& from, const std::string& to) {
  for (int tries = 0; !SDL_RenamePath(from.c_str(), to.c_str()); tries++) {
    if (tries == 20) {
      return false;
    }
    SDL_Delay(100);
  }
  return true;
}

// a name beside the program that nothing has yet: name, then "name (2)" and so on
inline std::string freeName(const std::string& dir, const std::string& name) {
  std::string out = name;
  for (int n = 2; standsThere(dir + out); n++) {
    out = name + " (" + std::to_string(n) + ")";
  }
  return out;
}

// the folder the game plays from is dir's User itself, or in it ($TTYD_USER_DIR, a link): nothing to copy, and never
// to be moved. Told by a file put into the one and looked for in the other, whatever the two are called
inline bool livesIn(const std::string& user, const std::string& there) {
  std::string a = portfile::trimTrailing(user), b = portfile::trimTrailing(there);
  for (std::string* s : {&a, &b}) {
    std::replace(s->begin(), s->end(), '\\', '/');
  }
  if (a.size() > b.size() && a[b.size()] == '/' && SDL_strncasecmp(a.c_str(), b.c_str(), b.size()) == 0) {
    return true;
  }
  const std::string name = "/portable_probe_" + std::to_string(SDL_GetTicksNS());
  if (!portfile::writeAll(a + name, "", 0, portfile::kNoSync)) {
    return SDL_strcasecmp(a.c_str(), b.c_str()) == 0;
  }
  SDL_PathInfo info;
  const bool same = SDL_GetPathInfo((b + name).c_str(), &info);
  SDL_RemovePath((a + name).c_str());
  return same;
}

// what fresh was made of (catchUp). (One that can't be written: the play until the next start stays in the old folder)
inline void noteMade(const std::string& user, const std::string& fresh, const Stamps& files) {
  SDL_Time now = 0;
  SDL_GetCurrentTime(&now);
  const std::string mark = std::to_string(now) + "-" + std::to_string(SDL_GetPerformanceCounter());
  std::string text = portfile::trimTrailing(user) + "\n" + mark + "\n";
  for (const auto& f : files) {
    text += std::to_string(f.second.size) + "\t" + std::to_string(f.second.time) + "\t" + f.first + "\n";
  }
  if (!portfile::writeAll(fresh + "/" + kMadeFrom, text) || !portfile::writeAll(user + "/" + kMadeMark, mark)) {
    std::printf("[portable] no note of the copy (%s): play from here until the next start isn't in it\n", SDL_GetError());
    SDL_RemovePath((fresh + "/" + kMadeFrom).c_str());
  }
}

// The first start from there, a folder copyUserFolder made: what was played since the copy brought from the folder it was
// made of. Files changed or made since are copied again, one gone since goes here too. Only once, and only from the very
// folder (its mark): with the program's folder on another computer nothing is looked for. How many files, -1 when not all.
// One that can't be read just then (another program has it) is waited for a little, and else named in the note, with the
// one here as it is: the next start tries it again, unless this one was played on by then
inline Stamp stampOf(const std::string& path) {
  SDL_PathInfo info;
  return SDL_GetPathInfo(path.c_str(), &info) ? Stamp{info.size, info.modify_time} : Stamp{};
}

inline int catchUp(const std::string& there) {
  const std::string note = there + "/" + kMadeFrom, text = portfile::readFile(note);
  if (text.empty()) {
    return 0;
  }
  std::string user, mark;
  Stamps had, again;
  static const char kAgain[] = "again\t";
  for (size_t at = 0, line = 0; at < text.size(); line++) {
    const size_t end = std::min(text.find('\n', at), text.size());
    std::string one = text.substr(at, end - at);
    at = end + 1;
    Stamps& in = one.compare(0, sizeof(kAgain) - 1, kAgain) == 0 ? again : had;
    if (&in == &again) {
      one.erase(0, sizeof(kAgain) - 1);
    }
    if (line < 2) {
      (line == 0 ? user : mark) = one;
      continue;
    }
    char* rest = nullptr;
    Stamp s;
    s.size = std::strtoull(one.c_str(), &rest, 10);
    if (rest != nullptr && *rest == '\t') {
      s.time = std::strtoll(rest + 1, &rest, 10);
      if (*rest == '\t') {
        in[rest + 1] = s;
      }
    }
  }
  int brought = 0;
  if (!mark.empty() && portfile::readFile(user + "/" + kMadeMark) == mark) {
    Walk walk;
    walk.had = &had;
    if (again.empty()) {
      copyTree(walk, user, there);
    }
    for (const auto& f : again) {
      if (!(stampOf(there + "/" + f.first) == f.second)) {
        std::printf("[portable] %s was played on here: the one of %s stays there\n", f.first.c_str(), user.c_str());
      } else if (standsThere(user + "/" + f.first)) {
        if (portfile::copyListed(user + "/" + f.first, there + "/" + f.first)) {
          walk.brought++;
        } else {
          walk.failed.push_back(f.first);
        }
      }
    }
    for (int tries = 0; again.empty() && !walk.failed.empty() && tries < 15; tries++) {
      SDL_Delay(200);
      walk.failed.erase(std::remove_if(walk.failed.begin(), walk.failed.end(),
                                       [&](const std::string& f) {
                                         const bool now = portfile::copyListed(user + "/" + f, there + "/" + f);
                                         walk.brought += now;
                                         return now;
                                       }),
                        walk.failed.end());
    }
    const bool ok = walk.failed.empty() && !walk.unlisted;
    brought = walk.brought;
    for (const auto& f : had) {
      if (walk.unlisted || walk.files.count(f.first)) {
        continue;
      }
      // (gone: its folder was listed without it. Not one behind a link that leads nowhere just now)
      for (std::string at = f.first; !at.empty();) {
        const size_t slash = at.find_last_of('/');
        const std::string folder = slash == std::string::npos ? "" : at.substr(0, slash);
        if (walk.folders.count(folder)) {
          if (!standsThere(user + "/" + at) && SDL_RemovePath((there + "/" + f.first).c_str())) {
            brought++;
          }
          break;
        }
        at = folder;
      }
    }
    std::printf("[portable] %d files of %s changed since the copy: %s\n", brought, user.c_str(),
                ok ? "brought" : "not all of them");
    brought = ok ? brought : -1;
    if (!walk.failed.empty()) {
      std::string left = user + "\n" + mark + "\n";
      for (const std::string& f : walk.failed) {
        const Stamp s = stampOf(there + "/" + f);
        left += kAgain + std::to_string(s.size) + "\t" + std::to_string(s.time) + "\t" + f + "\n";
        std::printf("[portable] not brought yet: %s\n", f.c_str());
      }
      if (portfile::writeAll(note, left)) {
        return brought;
      }
    }
    SDL_RemovePath((user + "/" + kMadeMark).c_str());
  }
  SDL_RemovePath(note.c_str());
  return brought;
}

// user copied to dir + "User" (dir with its trailing slash). The copy is made whole beside it first, then the User
// folder that stands there is renamed out of the way and the copy takes its name: whatever fails or is cut short,
// what was there is still there. false: SDL_GetError() says why, and nothing changed
inline Copied copyUserFolder(const std::string& user, const std::string& dir) {
  Copied out;
  const std::string there = dir + "User";
  SDL_CreateDirectory(dir.c_str()); // (a test's stand-in for the program's folder may not be there yet)
  SDL_PathInfo from;
  if (!SDL_GetPathInfo(user.c_str(), &from) || from.type != SDL_PATHTYPE_DIRECTORY) {
    SDL_SetError("the user folder isn't there: %s", user.c_str());
    return out;
  }
  if (livesIn(user, there)) {
    out.ok = true;
    return out;
  }
  const std::string fresh = dir + freeName(dir, kCopying);
  std::string why;
  Walk walk;
  const bool copied = copyTree(walk, user, fresh);
  out.left = walk.left;
  if (!copied) {
    why = SDL_GetError();
  } else {
    noteMade(user, fresh, walk.files);
    if (standsThere(there)) {
      char date[32] = "";
      SDL_Time now = 0;
      SDL_DateTime at{};
      if (SDL_GetCurrentTime(&now) && SDL_TimeToDateTime(now, &at, true)) {
        std::snprintf(date, sizeof(date), "%04d-%02d-%02d %02d.%02d", at.year, at.month, at.day, at.hour, at.minute);
      }
      out.kept = freeName(dir, std::string("User ") + (date[0] != '\0' ? date : "before"));
      if (!renameFolder(there, dir + out.kept)) {
        why = SDL_GetError();
        out.kept.clear();
      }
    }
    if (why.empty()) {
      out.ok = renameFolder(fresh, there);
      if (!out.ok) {
        why = SDL_GetError();
        if (!out.kept.empty() && renameFolder(dir + out.kept, there)) {
          out.kept.clear();
        }
      }
    }
  }
  if (!out.ok) {
    removeCopy(fresh);
    SDL_SetError("%s", why.c_str());
  }
  return out;
}

} // namespace portable
