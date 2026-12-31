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
    } else if (name.rfind("portable_made", 0) != 0) { // (the copy's own notes, until the first start from it)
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

// a link at path to the folder target (Windows: a junction, which needs no rights)
bool link(const std::string& target, const std::string& path) {
  SDL_CreateDirectory(path.substr(0, path.find_last_of('/')).c_str());
#ifdef _WIN32
  std::string a = path, b = target;
  std::replace(a.begin(), a.end(), '/', '\\');
  std::replace(b.begin(), b.end(), '/', '\\');
  return std::system(("mklink /J \"" + a + "\" \"" + b + "\" > nul").c_str()) == 0;
#else
  std::error_code ec;
  std::filesystem::create_directory_symlink(std::filesystem::absolute(target), path, ec);
  return !ec;
#endif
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

  // 8. a folder and a file kept elsewhere, by a link in the user folder: copied with it; links that go round, or
  // nowhere, are left out and named
  const std::string linked = base + "/linked", dir8 = base + "/program 8/", away = base + "/other disk";
  play(linked, "8");
  put(away + "/mods/pack/a.txt", "a mod");
  put(away + "/gone/x.txt", "x");
  const bool canLink = link(away + "/mods", linked + "/mods") && link(linked, linked + "/photos/round") &&
                       link(away + "/gone", linked + "/gone");
  clear(away + "/gone", base);
  if (canLink) {
    const portable::Copied with = portable::copyUserFolder(linked, dir8);
    expect(with.ok && portfile::readFile(dir8 + "User/mods/pack/a.txt") == "a mod" &&
               !portfile::isLink(dir8 + "User/mods"),
           "a linked folder: what it leads to is copied");
    expect(!portable::standsThere(dir8 + "User/photos/round") && with.left == "gone, photos/round",
           "links that go round or nowhere are left out, and named: " + with.left);
    SDL_RenamePath((away + "/mods").c_str(), (away + "/mods, unplugged").c_str());
    portable::catchUp(dir8 + "User");
    expect(portfile::readFile(dir8 + "User/mods/pack/a.txt") == "a mod", "the other disk away at the first start: its copy stays");
    // "Back up all saves now": the same, name by name; a whole folder whose drive is away is named too
    std::string left;
    expect(portable::backUp(linked, base + "/Backups/All 1/Save files", "Save files", left) &&
               portfile::readFile(base + "/Backups/All 1/Save files/mods/pack/a.txt").empty() &&
               portfile::readFile(base + "/Backups/All 1/Save files/achievements.txt") == "records 8" &&
               left == "Save files/gone, Save files/mods, Save files/photos/round",
           "a backup with the other disk away: what isn't in it is named: " + left);
    SDL_RenamePath((away + "/mods, unplugged").c_str(), (away + "/mods").c_str());
    left.clear();
    expect(portable::backUp(linked, base + "/Backups/All 2/Save files", "Save files", left) &&
               portfile::readFile(base + "/Backups/All 2/Save files/mods/pack/a.txt") == "a mod" &&
               left == "Save files/gone, Save files/photos/round",
           "and with it back: a linked folder's saves are in it: " + left);
    left.clear();
    expect(portable::backUp(linked + "/gone", base + "/Backups/All 2/USA/Card A", "USA/Card A", left) &&
               portable::backUp(linked + "/never", base + "/Backups/All 2/EUR/Card A", "EUR/Card A", left) &&
               left == "USA/Card A",
           "a card's folder that leads nowhere is named, one that never was isn't: " + left);
    clear(base + "/Backups", base);
    clear(linked + "/photos/round", base);
    clear(linked + "/gone", base);
    clear(linked + "/mods", base);
  } else {
    std::printf("skip: no links can be made here (%s)\n", SDL_GetError());
  }

  // 9. played on after the copy, then the first start from it: all of it is there
  const std::string old9 = base + "/nine", dir9 = base + "/program 9/", user9 = dir9 + "User";
  play(old9, "9");
  put(old9 + "/resume_G8ME01.txt", "an older quick resume");
  expect(portable::copyUserFolder(old9, dir9).ok, "made portable once more");
  play(old9, "9 and played on"); // (a photo more)
  put(old9 + "/same size.txt", "one");
  SDL_RemovePath((old9 + "/resume_G8ME01.txt").c_str());
  put(old9 + "/EUR/Card A/01-G8ME-mariost_save_file0.gci", "save 9 and played ON");
  expect(portable::catchUp(user9) > 0 && filesOf(user9) == filesOf(old9),
         "played on, then the first start: the save, the new files, the one gone, as in the old folder");
  play(old9, "10, the old folder's again");
  const Files portable9 = filesOf(user9);
  expect(portable::catchUp(user9) == 0 && filesOf(user9) == portable9, "the starts after it leave User alone");

  // 9b. files that can't be brought at that first start: tried again at the next, unless played on here meanwhile
  expect(portable::copyUserFolder(old9, dir9).ok, "made portable once more");
  const std::string save9 = "/USA/Card A/01-G8ME-mariost_save_file.gci", other9 = "/EUR/Card A/01-G8ME-mariost_save_file0.gci";
  const std::string was9 = portfile::readFile(user9 + other9);
  put(old9 + save9, "save 11, played on");
  put(old9 + other9, "save 11 of the other, played on");
  put(old9 + "/new since.txt", "new");
  SDL_RemovePath((old9 + "/same size.txt").c_str());
  for (const std::string& f : {save9, other9}) { // (a folder with something in it in their place: no copy goes there)
    SDL_RenamePath((user9 + f).c_str(), (user9 + f + ".was").c_str());
    put(user9 + f + "/in the way.txt", "x");
  }
  expect(portable::catchUp(user9) == -1, "two files that can't be brought: it says so");
  expect(portfile::readFile(user9 + "/new since.txt") == "new" && !portable::standsThere(user9 + "/same size.txt"),
         "all else is as in the old folder");
  expect(portable::standsThere(user9 + "/portable_made_from.txt"), "they are noted for the next start");
  for (const std::string& f : {save9, other9}) {
    clear(user9 + f, base);
  }
  portfile::writeAll(user9 + "/new since.txt", std::string("played on here"));
  { // (the note has the one here as it was then: the folder in its place, so what a held file has is noted by hand)
    const std::string note9 = user9 + "/portable_made_from.txt", text9 = portfile::readFile(note9);
    SDL_RenamePath((user9 + save9 + ".was").c_str(), (user9 + save9).c_str());
    portfile::writeAll(user9 + other9, std::string("save 12, played on here"));
    const portable::Stamp now9 = portable::stampOf(user9 + save9);
    const size_t head9 = text9.find('\n', text9.find('\n') + 1) + 1;
    portfile::writeAll(note9, text9.substr(0, head9) + "again\t" + std::to_string(now9.size) + "\t" +
                                  std::to_string(now9.time) + "\t" + save9.substr(1) + "\n" + "again\t" +
                                  std::to_string(was9.size()) + "\t1\t" + other9.substr(1) + "\n");
  }
  expect(portable::catchUp(user9) == 1 && portfile::readFile(user9 + save9) == "save 11, played on",
         "the next start brings the save");
  expect(portfile::readFile(user9 + other9) == "save 12, played on here", "not over one played on here meanwhile");
  expect(portfile::readFile(user9 + "/new since.txt") == "played on here", "nor over what it had brought");
  expect(portable::catchUp(user9) == 0 && !portable::standsThere(user9 + "/portable_made_from.txt") &&
             !portable::standsThere(old9 + "/portable_made.txt"),
         "and that is all");

  // 10. the program's folder taken to another computer, where the same path has another player's folder
  expect(portable::copyUserFolder(old9, dir9).ok, "made portable once more");
  const Files made = filesOf(old9);
  clear(old9, base);
  play(old9, "another player's");
  expect(portable::catchUp(user9) == 0 && filesOf(user9) == made, "another computer's folder of that name: nothing taken from it");
  clear(old9, base);
  expect(portable::catchUp(user9) == 0 && filesOf(user9) == made, "nor from none");

  // 11. a file renamed over its own, or gone, since the folder was listed
  put(base + "/list/notes.txt.new", "half");
  SDL_CreateDirectory((base + "/to/notes.txt.new.tmp").c_str()); // (it can't be copied)
  expect(portfile::copyListed(base + "/list/notes.txt.new", base + "/to/notes.txt.new"),
         "a file being written that can't be copied: no failure");
  expect(portfile::copyListed(base + "/list/gone.txt", base + "/to/gone.txt"), "one gone since the list: no failure");
  put(base + "/list/taken.txt", "x");
  put(base + "/to/taken.txt/in.txt", "a folder in its place");
  expect(!portfile::copyListed(base + "/list/taken.txt", base + "/to/taken.txt"), "one that is there and can't be copied is told");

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
