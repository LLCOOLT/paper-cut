// The files' side of "Make this copy portable" (portable.cpp; tests/port/portable_copy_test.cpp): the user folder
// copied to User beside the program. A User folder that stands there already (from portable play before) is never
// written into: it is kept whole beside the new one, as "User <date>".
#pragma once

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "../file_util.h"

namespace portable {

// the copy's name until it is whole
inline const char* const kCopying = "User (copying)";

struct Copied {
  bool ok = false;
  std::string kept; // the User folder that was there before, by its new name ("" when there was none)
};

// (links and junctions inside are left out, never followed; no deeper than portfile::kMaxTreeDepth. The folder asked
// for may be one itself, a user folder kept on another disk: left out, the copy was empty and still "done")
inline bool copyTree(const std::string& from, const std::string& to, int depth = 0) {
  SDL_PathInfo info;
  if ((depth > 0 && portfile::isLink(from)) || !SDL_GetPathInfo(from.c_str(), &info)) {
    return true;
  }
  if (info.type == SDL_PATHTYPE_FILE) {
    return portfile::copyWhole(from, to); // (a short copy is never "ok": the marker below makes User the live folder)
  }
  if (depth > portfile::kMaxTreeDepth) {
    return false;
  }
  SDL_CreateDirectory(to.c_str());
  int count = 0;
  char** names = SDL_GlobDirectory(from.c_str(), "*", 0, &count);
  bool ok = names != nullptr; // (a folder that can't be read: never an empty copy called done)
  for (int i = 0; names != nullptr && i < count; i++) {
    const size_t len = std::strlen(names[i]);
    // (a .tmp is a file being written whole as the game goes on meanwhile, renamed over its own once
    // done: never one to copy, the finished file is)
    if (len >= 4 && SDL_strcasecmp(names[i] + len - 4, ".tmp") == 0) {
      continue;
    }
    // (the program's folder may lie in the user folder: never this copy into itself, nor one cut short before)
    if (std::strncmp(names[i], kCopying, std::strlen(kCopying)) == 0) {
      continue;
    }
    if (std::strchr(names[i], '/') == nullptr && std::strchr(names[i], '\\') == nullptr) {
      ok = copyTree(from + "/" + names[i], to + "/" + names[i], depth + 1) && ok;
    }
  }
  SDL_free(names);
  return ok;
}

inline bool standsThere(const std::string& path) {
  SDL_PathInfo info;
  return portfile::isLink(path) || SDL_GetPathInfo(path.c_str(), &info);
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
  if (!copyTree(user, fresh)) {
    why = SDL_GetError();
  } else {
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
