// portable_copy_test: "Make this copy portable" (port/settings/features/portable_copy.h) in folders of the test's own:
// played portable, the system's folder again, portable once more, and what the player had in either place is still
// there, whole.
//
//   portable_copy_test FOLDER   (made if missing; a run-<n> folder in it is made, and removed when all is well)
#ifndef PORTABLE_COPY_H
#define PORTABLE_COPY_H "../../port/settings/features/portable_copy.h"
#endif
#include PORTABLE_COPY_H

#include <map>

namespace {

int sFailed = 0;

void expect(bool ok, const std::string& what) {
  sFailed += !ok;
  std::printf("%s: %s\n", ok ? "ok" : "FAIL", what.c_str());
}

std::vector<std::string> namesIn(const std::string& dir) {
  std::vector<std::string> out;
  int count = 0;
  char** names = SDL_GlobDirectory(dir.c_str(), "*", 0, &count);
  for (int i = 0; names != nullptr && i < count; i++) {
    if (std::strchr(names[i], '/') == nullptr && std::strchr(names[i], '\\') == nullptr) {
      out.push_back(names[i]);
    }
  }
  SDL_free(names);
  std::sort(out.begin(), out.end());
  return out;
}

using Files = std::map<std::string, std::string>; // path in the folder -> contents

void readInto(Files& out, const std::string& dir, const std::string& at) {
  for (const std::string& name : namesIn(dir + at)) {
    SDL_PathInfo info;
    if (SDL_GetPathInfo((dir + at + "/" + name).c_str(), &info) && info.type == SDL_PATHTYPE_DIRECTORY) {
      readInto(out, dir, at + "/" + name);
    } else {
      out[at + "/" + name] = portfile::readFile(dir + at + "/" + name);
    }
  }
}

Files filesOf(const std::string& dir) {
  Files out;
  readInto(out, dir, "");
  return out;
}

void put(const std::string& path, const std::string& text) {
  SDL_CreateDirectory(path.substr(0, path.find_last_of('/')).c_str());
  if (!SDL_SaveFile(path.c_str(), text.data(), text.size())) {
    expect(false, "can't write " + path);
  }
}

// a user folder as play leaves it
void play(const std::string& user, const std::string& when) {
  put(user + "/EUR/Card A/01-G8ME-mariost_save_file0.gci", "save " + when);
  put(user + "/achievements.txt", "records " + when);
  put(user + "/settings.cfg", "settings " + when);
  put(user + "/photos/" + when + ".png", "photo " + when);
}

// the names beside the program that hold exactly these files
int foldersWith(const std::string& dir, const Files& files) {
  int n = 0;
  for (const std::string& name : namesIn(dir)) {
    n += !portfile::isLink(dir + name) && filesOf(dir + name) == files;
  }
  return n;
}

// the test's own clean-up: only in the folder this run made, nothing through a link
void clear(const std::string& path, const std::string& run) {
  if (path.compare(0, run.size(), run) != 0) {
    return;
  }
  SDL_PathInfo info;
  if (!portfile::isLink(path) && SDL_GetPathInfo(path.c_str(), &info) && info.type == SDL_PATHTYPE_DIRECTORY) {
    for (const std::string& name : namesIn(path)) {
      clear(path + "/" + name, run);
    }
  }
  SDL_RemovePath(path.c_str());
}

int run(const std::string& given) {
  SDL_CreateDirectory(given.c_str());
  std::string base;
  for (int n = 1; base.empty() || portable::standsThere(base); n++) {
    base = given + "/run-" + std::to_string(n);
  }
  const std::string system = base + "/system", dir = base + "/program/", user = dir + "User";

  // 1. the first time: no User there
  play(system, "1");
  portable::Copied done = portable::copyUserFolder(system, dir);
  expect(done.ok && done.kept.empty() && filesOf(user) == filesOf(system), "made portable: a whole copy");
  expect(namesIn(dir).size() == 1, "and nothing else beside the program");

  // 2. played on portable, then the system's folder again and played there, then portable once more
  play(user, "2 portable");
  const Files portablePlay = filesOf(user);
  play(system, "3 system");
  const Files systemPlay = filesOf(system);
  done = portable::copyUserFolder(system, dir);
  expect(done.ok && filesOf(user) == systemPlay, "portable again: User is what was played last, nothing mixed in");
  expect(foldersWith(dir, portablePlay) == 1, "the portable play from before is still there, whole");
  expect(!done.kept.empty() && filesOf(dir + done.kept) == portablePlay, "and it is said where: " + done.kept);
  expect(filesOf(system) == systemPlay, "the system's folder is as it was");

  // 3. the way back that is told
  if (!done.kept.empty()) {
    expect(SDL_RenamePath(user.c_str(), (dir + "User other").c_str()) &&
               SDL_RenamePath((dir + done.kept).c_str(), user.c_str()) && filesOf(user) == portablePlay,
           "renamed back, the earlier play is User again");
  }

  // 4. again within the same minute: each is kept under a name of its own
  play(user, "4 portable");
  const Files fourth = filesOf(user);
  const portable::Copied a = portable::copyUserFolder(system, dir);
  play(user, "5 portable");
  const Files fifth = filesOf(user);
  const portable::Copied b = portable::copyUserFolder(system, dir);
  expect(a.ok && b.ok && a.kept != b.kept && foldersWith(dir, fourth) == 1 && foldersWith(dir, fifth) == 1,
         "twice more: both kept");

  // 5. a copy that fails (a folder where a file has to go can't be made to fail everywhere: too deep a tree does)
  std::string deep = system;
  for (int i = 0; i < portfile::kMaxTreeDepth + 2; i++) {
    deep += "/d";
  }
  put(deep + "/x.txt", "x");
  const Files before = filesOf(user);
  const size_t beside = namesIn(dir).size();
  const portable::Copied failed = portable::copyUserFolder(system, dir);
  expect(!failed.ok && failed.kept.empty() && filesOf(user) == before && namesIn(dir).size() == beside,
         "a copy that fails leaves User as it was, and nothing behind");
  clear(system + "/d", base);

  // 6. the folder played from is User itself ($TTYD_USER_DIR): not moved from under the game
  const portable::Copied own = portable::copyUserFolder(user, dir);
  expect(own.ok && own.kept.empty() && filesOf(user) == before && namesIn(dir).size() == beside,
         "User already the folder in use: left alone");
  const portable::Copied gone = portable::copyUserFolder(base + "/nowhere", dir);
  expect(!gone.ok && filesOf(user) == before, "a user folder that isn't there: nothing changed");

  // 7. the program's folder in the user folder: the copy isn't copied into itself, nor what one cut short left
  const std::string holds = base + "/holds", in = holds + "/program/";
  play(holds, "7");
  play(in + "User (copying)", "cut short");
  const portable::Copied nested = portable::copyUserFolder(holds, in);
  expect(nested.ok && portfile::readFile(in + "User/achievements.txt") == "records 7" &&
             !portable::standsThere(in + "User/program/User (copying)") &&
             !portable::standsThere(in + "User/program/User (copying) (2)"),
         "the program's folder in the user folder: one whole copy, not a copy of the copy");

  if (sFailed == 0) {
    clear(base, base);
  }
  std::printf("%s: %d failed\n", sFailed ? "FAIL" : "PASS", sFailed);
  return sFailed ? 1 : 0;
}

} // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    std::printf("portable_copy_test FOLDER\n");
    return 2;
  }
  return run(portfile::trimTrailing(argv[1]));
}
