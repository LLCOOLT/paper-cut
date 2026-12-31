// update_install_test: a staged update put in place by the updater's own code (port/settings/features/
// update_install.cpp, compiled in here), and what it deletes after. The test makes a folder of its own, copies this
// program into it as a release's install, and runs that copy as a player would start the game:
//
//   an update's switch-over   links stood in the folders it replaces and at the top of the install: the new version
//                             runs, from the install's own path, and says so
//   the start after           update/old/ is gone, and the links with it; every file they pointed to is still there
//   the player's own files    plain ones changed or added in docs, examples and mod_sdk are kept in the user folder's
//                             Backups; the program's own aren't, once an update has listed them
//
//   cut off anywhere          the program ended after each thing it does on the disk in turn: the next start (Paper
//                             Cut.exe's, given as STARTER, or the game's own) leaves an install wholly of one version,
//                             the player's files kept, and nothing half done behind it
//   what stands in the way    a read-only file, one that can't be deleted, a link whose target is gone, an entry that
//                             can't be moved; another update downloaded while one is stuck between two versions; a list
//                             that can't be taken away; a folder that can't be written; two copies of the game started
//                             together
//
//   update_install_test FOLDER [STARTER]   (made if missing; a run-<n> folder in it is made, and removed when all is
//                                          well)
//
// The links lead only to folders this test made. Junctions on Windows, symbolic links too where they can be made.
// On a Mac the install is an app, and the update one entry, the new app: only the last two parts are played there.
#include <SDL3/SDL.h>
// Everything the updater does on the disk, one by one: $UPDATE_TEST_CUT=n ends the program right after the nth, as a
// power cut would (nothing is flushed, no one waits; a program it started goes on counting)
#include <cstdlib>
#include <string>
static void testStep() {
  if (const char* left = SDL_getenv("UPDATE_TEST_CUT")) {
    const int n = std::atoi(left);
    if (n == 1) {
      std::_Exit(99);
    }
    SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "UPDATE_TEST_CUT", std::to_string(n - 1).c_str(), true);
  }
}
static bool testRename(const char* from, const char* to) {
  const bool ok = SDL_RenamePath(from, to);
  testStep();
  return ok;
}
static bool testRemove(const char* path) {
  const bool ok = SDL_RemovePath(path);
  testStep();
  return ok;
}
#define SDL_RenamePath testRename
#define SDL_RemovePath testRemove
#define PUM_STEP testStep
#ifndef UPDATE_INSTALL_CPP
#define UPDATE_INSTALL_CPP "../../port/settings/features/update_install.cpp"
#endif
#include UPDATE_INSTALL_CPP
#undef SDL_RenamePath
#undef SDL_RemovePath

using namespace port_update;

#ifdef _WIN32
#include <winioctl.h>
#endif

namespace {

int sFailed = 0;

void expect(bool ok, const std::string& what, const std::string& is = std::string()) {
  sFailed += !ok;
  std::printf("%s: %s%s%s\n", ok ? "ok" : "FAIL", what.c_str(), ok || is.empty() ? "" : ": it is ", ok ? "" : is.c_str());
}

#ifdef _WIN32
const char* const kExe = "ttyd-us.exe";
std::wstring wide(const std::string& s) {
  std::wstring w(size_t(MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0)), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, w.data(), int(w.size()));
  w.pop_back();
  std::replace(w.begin(), w.end(), L'/', L'\\');
  return w;
}
// a junction, as mklink /J makes one (target: absolute)
bool makeFolderLink(const std::string& target, const std::string& link) {
  const std::wstring to = L"\\??\\" + wide(target), shown = wide(target);
  if (!CreateDirectoryW(wide(link).c_str(), nullptr)) {
    return false;
  }
  struct {
    DWORD tag;
    WORD length, reserved, toAt, toLen, shownAt, shownLen;
    wchar_t path[2 * MAX_PATH + 16];
  } data{};
  const size_t toBytes = to.size() * 2, shownBytes = shown.size() * 2;
  data.tag = IO_REPARSE_TAG_MOUNT_POINT;
  data.toLen = WORD(toBytes);
  data.shownAt = WORD(toBytes + 2);
  data.shownLen = WORD(shownBytes);
  std::memcpy(data.path, to.c_str(), toBytes);
  std::memcpy(data.path + to.size() + 1, shown.c_str(), shownBytes);
  data.length = WORD(8 + toBytes + 2 + shownBytes + 2);
  const HANDLE h = CreateFileW(wide(link).c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                               FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS, nullptr);
  DWORD n = 0;
  const bool ok = h != INVALID_HANDLE_VALUE &&
                  DeviceIoControl(h, FSCTL_SET_REPARSE_POINT, &data, data.length + 8, nullptr, 0, &n, nullptr);
  CloseHandle(h);
  return ok;
}
// (needs Windows' developer mode or an administrator: false without)
bool makeSymlink(const std::string& target, const std::string& link, bool folder) {
  return CreateSymbolicLinkW(wide(link).c_str(), wide(target).c_str(), (folder ? 1 : 0) | 2) != 0;
}
#else
#ifdef __APPLE__
const char* const kExe = "Contents/MacOS/ttyd-us"; // (in the app)
#else
const char* const kExe = "ttyd-us";
#endif
bool makeFolderLink(const std::string& target, const std::string& link) {
  return symlink(target.c_str(), link.c_str()) == 0;
}
bool makeSymlink(const std::string& target, const std::string& link, bool) {
  return symlink(target.c_str(), link.c_str()) == 0;
}
#endif

bool put(const std::string& path, const std::string& text) {
  SDL_CreateDirectory(parentOf(path).c_str());
  return SDL_SaveFile(path.c_str(), text.data(), text.size());
}

// where a test's install stands in its folder, and in the update's folder (stageOf) the new version of all of it
#ifdef __APPLE__
const char* const kInstall = "/Applications/Paper Cut.app";
const char* const kNewAt = "/new/papercut.app"; // (the player's may have another name than the release's)
std::string stageOf(const std::string& install) { return parentOf(install) + "/.papercut-update"; }
#else
const char* const kInstall = "/install";
const char* const kNewAt = "/new";
std::string stageOf(const std::string& install) { return install + "/update"; }
#endif

// the version of the copy of this program at path: written at its end, so it goes where the file goes
std::string versionOf(const std::string& path) {
  size_t size = 0;
  char* data = static_cast<char*>(SDL_LoadFile(path.c_str(), &size));
  const std::string tail = data != nullptr ? std::string(data + (size > 64 ? size - 64 : 0), data + size) : std::string();
  SDL_free(data);
  const size_t at = tail.rfind("\nPCVER:");
  return at == std::string::npos ? std::string("9.9.8") : tail.substr(at + 7, tail.rfind('\n') - at - 7);
}

bool copyExe(const std::string& from, const std::string& to, const std::string& version) {
  SDL_CreateDirectory(parentOf(to).c_str());
  bool ok = SDL_CopyFile(from.c_str(), to.c_str());
  SDL_IOStream* io = SDL_IOFromFile(to.c_str(), "ab");
  const std::string tail = "\nPCVER:" + version + "\n";
  ok = io != nullptr && SDL_WriteIO(io, tail.data(), tail.size()) == tail.size() && ok;
  ok = io != nullptr && SDL_CloseIO(io) && ok;
#ifndef _WIN32
  chmod(to.c_str(), 0755);
#endif
  return ok;
}

// The test's own clean-up, not the code under test: only what this run made, and nothing through a link
void clear(const std::string& path) {
  SDL_PathType type = SDL_PATHTYPE_NONE;
  if (!portfile::isLink(path) && exists(path, &type) && type == SDL_PATHTYPE_DIRECTORY) {
    for (const std::string& name : entries(path)) {
      clear(path + "/" + name);
    }
  }
  SDL_RemovePath(path.c_str());
}

// the install's program started, its end waited for (the one it starts too: portEndForStarted below)
int startInstall(const std::string& install) {
  const std::string exe = install + "/" + kExe;
  const char* args[] = {exe.c_str(), "--as-the-game", nullptr};
  SDL_Process* p = SDL_CreateProcess(args, false);
  int code = -1;
  if (p == nullptr) {
    std::printf("can't start %s: %s\n", exe.c_str(), SDL_GetError());
    return -1;
  }
  SDL_WaitProcess(p, true, &code);
  SDL_DestroyProcess(p);
  return code;
}

// run by startInstall: the game's own first step, then which program this is, written down
int asTheGame(int argc, char** argv) {
  portUpdateApplyStaged(argc, argv);
  if (const char* zip = SDL_getenv("UPDATE_TEST_STAGE")) { // (a newer release, downloaded by this start)
    std::string why;
    const bool ok = stage(zip, "9.9.10", why);
    std::printf("staged another: %s\n", ok ? "yes" : why.c_str());
  }
  const char* applied = SDL_getenv("TTYD_UPDATE_APPLIED");
  put(std::string(SDL_getenv("UPDATE_TEST_OUT")), selfExe() + "\n" + (applied != nullptr ? applied : "") + "\n" +
                                                      (argc > 1 ? argv[1] : "") + "\n" + keptFolder() + "\n" +
                                                      portBuildVersion());
  return 0;
}

[[maybe_unused]] int run(const std::string& given) {
  SDL_CreateDirectory(given.c_str());
  std::string base;
  for (int n = 1; base.empty() || exists(base); n++) {
    base = given + "/run-" + std::to_string(n);
  }
  const std::string install = base + "/install", player = base + "/player", out = base + "/out.txt";
  SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "UPDATE_TEST_OUT", out.c_str(), true);
  // ($UPDATE_TEST_USER: a folder on another disk to make it in, where files can't be renamed over to)
  const char* other = SDL_getenv("UPDATE_TEST_USER");
  const std::string userDir = (other != nullptr ? std::string(other) + "/user-" + std::to_string(SDL_GetTicksNS()) : base + "/user");
  SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "TTYD_USER_DIR", userDir.c_str(), true);
  SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "TTYD_UPDATE_APPLIED");
  SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "TTYD_UPDATE_DELTA_TEST");
  SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "RECOMPLAUNCHER");
  SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "APPIMAGE");

  // the player's folders, elsewhere; the installed version with links to them; the new version, staged
  const std::vector<std::string> theirs = {"/inner/a.txt", "/inner/deep/b.txt", "/top/c.txt", "/top/deep/d.txt",
                                           "/sym/e.txt", "/file.txt"};
  bool made = true;
  for (const std::string& f : theirs) {
    made = put(player + f, "the player's " + f) && made;
  }
  const std::string self = selfExe();
#ifdef _WIN32
  for (const std::string& lib : entries(parentOf(self))) { // (the DLLs beside this program: SDL3's)
    if (lib.size() > 4 && SDL_strcasecmp(lib.c_str() + lib.size() - 4, ".dll") == 0) {
      made = SDL_CreateDirectory(install.c_str()) &&
             SDL_CopyFile((parentOf(self) + "/" + lib).c_str(), (install + "/" + lib).c_str()) && made;
    }
  }
#endif
  made = copyExe(self, install + "/" + kExe, "9.9.8") && made;
  made = put(install + "/data/old.txt", "old") && put(install + "/data/sub/old.txt", "old") && made;
  made = makeFolderLink(player + "/inner", install + "/data/sub/linked") && made;
  made = makeFolderLink(player + "/top", install + "/extra") && made;
  // (what it points to is gone: a drive taken out)
  made = put(player + "/gone/x.txt", "x") && makeFolderLink(player + "/gone", install + "/data/dangling") && made;
  clear(player + "/gone");
  const bool sym = makeSymlink(player + "/sym", install + "/data/sym", true) &&
                   makeSymlink(player + "/file.txt", install + "/data/file.txt", false);
  if (!sym) {
    std::printf("(no symbolic links can be made here: the junctions alone)\n");
  }
  const std::string stage = install + "/update";
  made = copyExe(self, stage + "/new/" + kExe, "9.9.9") && put(stage + "/new/data/new.txt", "new") &&
         put(stage + "/new/extra/new.txt", "new") && put(stage + "/ready", "9.9.9") && made;
  expect(made, "the test's folders made in " + base);
  expect(portfile::isLink(install + "/extra") && exists(install + "/extra/deep/d.txt") &&
             exists(install + "/data/sub/linked/a.txt"),
         "the links lead to the player's folders");
  if (sFailed) {
    return 1;
  }

  // 1. the switch-over
  expect(startInstall(install) == 0, "the update's start");
  std::string said = readText(out);
  expect(exists(install + "/data/new.txt") && !exists(install + "/data/old.txt") && exists(install + "/extra/new.txt"),
         "the new version is in place");
  const std::string ran = said.substr(0, said.find('\n'));
  expect(samePath(ran, install + "/" + kExe), "the new version is what runs then, from the install: " + ran);
  expect(said.find("\n9.9.9\n--as-the-game") != std::string::npos, "with the same arguments, told of its update");
  expect(!exists(install + "/update/old/update"), "the version replaced didn't go on");

  // 2. the start after, which clears update/old/
  SDL_RemovePath(out.c_str());
  expect(startInstall(install) == 0, "the start after");
  expect(!exists(stage + "/old") && !portfile::isLink(stage + "/old"), "update/old is gone, the links with it");
  for (const std::string& f : theirs) {
    expect(readText(player + f) == "the player's " + f, "still there where the link led: " + f);
  }

  // 3. update/old itself a link
  expect(makeFolderLink(player + "/top", stage + "/old"), "update/old made a link");
  expect(startInstall(install) == 0, "a start with it");
  expect(!portfile::isLink(stage + "/old") && exists(player + "/top/deep/d.txt") && exists(player + "/top/c.txt"),
         "the link is gone, its folder whole");

  // 4. update/ itself a link, to a folder of the player's with an old/ and a new/ of its own
  clear(stage);
  made = put(player + "/own/old/o.txt", "o") && put(player + "/own/new/data/n.txt", "n") &&
         put(player + "/own/ready", "9.9.9") && makeFolderLink(player + "/own", stage);
  expect(made, "update/ made a link");
  expect(startInstall(install) == 0, "a start with that");
  expect(exists(player + "/own/old/o.txt") && exists(player + "/own/new/data/n.txt") && exists(player + "/own/ready") &&
             exists(install + "/data/new.txt"),
         "nothing behind it was cleared or moved");
  clear(stage);

  // 5. the player's own files in docs, examples and mod_sdk: an install from before the updater listed its own
  const std::string user = SDL_getenv("TTYD_USER_DIR");
  const auto update = [&](const std::string& version, const std::string& example) {
    bool ok = copyExe(self, stage + "/new/" + kExe, version) && put(stage + "/new/docs/MODDING.md", "docs " + version) &&
              put(stage + "/new/examples/mods/hello/mod.json", example) &&
              put(stage + "/new/examples/mods/hello/same.txt", "the same in all") &&
              put(stage + "/new/mod_sdk/template/build.bat", "build " + version) && put(stage + "/ready", version);
    SDL_RemovePath(out.c_str());
    ok = ok && startInstall(install) == 0;
    return ok && readText(install + "/docs/MODDING.md") == "docs " + version;
  };
  made = put(install + "/docs/MODDING.md", "docs 9.9.8") &&
         put(install + "/examples/mods/hello/mod.json", "changed by the player") &&
         put(install + "/examples/mods/hello/same.txt", "the same in all") &&
         put(install + "/examples/mods/mine/deep/mod.json", "the player's mod") &&
         put(install + "/mod_sdk/template/build.bat", "build 9.9.8") &&
         put(install + "/mod_sdk/template/build/mine.dll", "built by the player") &&
         makeFolderLink(player + "/top", install + "/examples/mods/linked");
  expect(made, "an install with the player's own files in it");
  expect(update("9.9.9", "example 9.9.9"), "updated");
  std::string to = user + "/Backups/Program folder before 9.9.9/";
  expect(readText(to + "examples/mods/hello/mod.json") == "changed by the player", "a changed example mod is kept");
  expect(readText(to + "examples/mods/mine/deep/mod.json") == "the player's mod", "a mod made there is kept");
  expect(readText(to + "mod_sdk/template/build/mine.dll") == "built by the player", "what was built there is kept");
  expect(!exists(to + "examples/mods/hello/same.txt") && !exists(to + "examples/mods/linked"),
         "a file the new version has the same isn't, nor a link");
  expect(exists(player + "/top/deep/d.txt"), "what the link led to is still there");
  expect(readText(out).find("Program folder before 9.9.9") != std::string::npos, "and the game knows where");
  expect(!exists(stage + "/old/docs") && !exists(stage + "/old/examples"), "update/old is cleared");

  // the next one, over an install the updater listed: only what the player did since
  made = put(install + "/examples/mods/hello/mod.json", "changed again") && put(install + "/docs/notes.txt", "notes");
  expect(startInstall(install) == 0 && made && update("9.9.10", "example 9.9.10"), "updated again");
  to = user + "/Backups/Program folder before 9.9.10/";
  std::vector<std::string> now;
  for (const char* top : {"docs", "examples", "mod_sdk"}) {
    for (const char* file : {"/MODDING.md", "/notes.txt", "/mods/hello/mod.json", "/mods/hello/same.txt",
                             "/template/build.bat"}) {
      if (exists(to + top + file)) {
        now.push_back(std::string(top) + file);
      }
    }
  }
  expect(now == std::vector<std::string>{"docs/notes.txt", "examples/mods/hello/mod.json"} &&
             readText(to + now[1]) == "changed again",
         "only the player's two files are kept, not the program's own older ones");
  expect(readText(user + "/Backups/Program folder before 9.9.9/examples/mods/hello/mod.json") ==
             "changed by the player",
         "and the ones kept before are as they were");
  // nothing of the player's: nothing kept, nothing said
  expect(update("9.9.11", "example 9.9.11") && !exists(user + "/Backups/Program folder before 9.9.11") &&
             readText(out).find("Program folder") == std::string::npos,
         "an update with nothing of the player's there keeps nothing");

  // the user folder can't take them: they stay beside the program, and the next update still goes in
  made = put(install + "/examples/mods/hello/mod.json", "changed a third time");
  SDL_RenamePath((user + "/Backups").c_str(), (user + "/Backups before").c_str());
  made = put(user + "/Backups", "a file in the folder's place") && made;
  expect(made && update("9.9.12", "example 9.9.12") &&
             readText(stage + "/Program folder before 9.9.12/examples/mods/hello/mod.json") == "changed a third time",
         "kept beside the program when the user folder can't take them");
  expect(startInstall(install) == 0 && update("9.9.13", "example 9.9.13") &&
             readText(stage + "/Program folder before 9.9.12/examples/mods/hello/mod.json") == "changed a third time",
         "and the update after goes in, with them still there");
  SDL_RemovePath((user + "/Backups").c_str());

  // a path that fits in the install and is too long for Windows once it stands in update/old/: not skipped in silence
  std::string deep = "/docs";
  while (install.size() + deep.size() + 30 < 235) {
    deep += "/a folder of the player's";
  }
  deep += "/";
  deep += std::string(install.size() + deep.size() + 4 < 252 ? 252 - 4 - install.size() - deep.size() : 1, 'n') + ".txt";
  expect(put(install + deep, "far down"), "a file of the player's far down in docs");
  expect(update("9.9.14", "example 9.9.14"), "updated with it");
  const std::string kept = base + "/k"; // (a short name, to be able to look)
  const bool aside = SDL_RenamePath((stage + "/Program folder before 9.9.14").c_str(), kept.c_str());
  expect(readText(aside ? kept + deep : user + "/Backups/Program folder before 9.9.14" + deep) == "far down" &&
             !exists(stage + "/old/docs"),
         "it is kept, and out of the next update's way");

  // the user folder in one of the three folders: left where it is, and never taken for the program's own files later
  const std::string inside = install + "/examples/me";
  SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "TTYD_USER_DIR", inside.c_str(), true);
  expect(put(inside + "/save.gci", "a save") && update("9.9.15", "example 9.9.15") &&
             readText(inside + "/save.gci") == "a save",
         "a user folder in examples stays where it is");
  SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "TTYD_USER_DIR", user.c_str(), true);
  expect(update("9.9.16", "example 9.9.16") &&
             readText(user + "/Backups/Program folder before 9.9.16/examples/me/save.gci") == "a save",
         "and once it is no longer the user folder, the update after keeps what is in it");

  // two copies of the game started together: a folder the other one moves into update/old/ after this one has looked
  expect(put(stage + "/old/docs/mine.txt", "mine") && keepPlayersFiles(install, stage), "what is there is kept");
  expect(put(stage + "/old/examples/late.txt", "late") && put(stage + "/old/data/old.txt", "old"), "then more comes");
  clearOld(stage + "/old");
  expect(readText(stage + "/old/examples/late.txt") == "late" && !exists(stage + "/old/docs") &&
             !exists(stage + "/old/data"),
         "what came later isn't cleared with it");
  expect(startInstall(install) == 0 && !exists(stage + "/old"), "the next start keeps that too");
  if (sFailed == 0) {
    clear(base);
  }
  std::printf("%s: %d failed\n", sFailed ? "FAIL" : "PASS", sFailed);
  return sFailed ? 1 : 0;
}

// --- an update cut off, or with something in its way ---

const char* const kOld = "9.9.8";
const char* const kNew = "9.9.9";
const char* const kByHand = "9.10.0"; // unpacked over the install by the player

// a small install of kOld in base, kNew staged, a file of the player's in docs, and an entry each has alone
bool installAt(const std::string& base, const std::string& self) {
  const std::string install = base + kInstall, stage = stageOf(install), fresh = stage + kNewAt;
  bool ok = copyExe(self, install + "/" + kExe, kOld);
#ifdef _WIN32
  for (const std::string& lib : entries(parentOf(self))) {
    if (lib.size() > 4 && SDL_strcasecmp(lib.c_str() + lib.size() - 4, ".dll") == 0) {
      ok = SDL_CopyFile((parentOf(self) + "/" + lib).c_str(), (install + "/" + lib).c_str()) && ok;
    }
  }
#endif
  for (const char* file : {"/HOW TO PLAY.txt", "/data/one.txt", "/data/sub/two.txt", "/docs/MODDING.md", "/zz.dll"}) {
    ok = put(install + file, kOld) && put(fresh + file, kNew) && ok;
  }
#ifndef __APPLE__ // (an app holds nothing of the player's: it is replaced whole)
  ok = put(install + "/docs/mine.txt", "the player's") && put(install + "/player.txt", "the player's") && ok;
#endif
  return ok && put(fresh + "/fresh.txt", kNew) && copyExe(self, fresh + "/" + kExe, kNew) && put(stage + "/ready", kNew);
}

// the one version every file of the install is of, or what is mixed
std::string wholly(const std::string& install) {
  std::string version = versionOf(install + "/" + kExe), out;
  if (!exists(install + "/" + kExe)) {
    return "no program";
  }
  for (const char* file : {"/HOW TO PLAY.txt", "/data/one.txt", "/data/sub/two.txt", "/docs/MODDING.md", "/zz.dll"}) {
    const std::string is = readText(install + file);
    if (is != version) {
      out += std::string(" ") + file + "=" + (is.empty() ? "gone" : is);
    }
  }
  if (exists(install + "/fresh.txt") != (version == kNew)) {
    out += " /fresh.txt";
  }
#ifndef __APPLE__
  if (readText(install + "/player.txt") != "the player's") {
    out += " /player.txt";
  }
#endif
  return out.empty() ? version : version + ", but" + out;
}

// the player's file in docs, wherever a good update may have left it
bool minesThere([[maybe_unused]] const std::string& base) {
#ifdef __APPLE__
  return true;
#else
  for (const std::string& name : {std::string(kNew), std::string(kOld)}) {
    if (readText(base + "/user/Backups/Program folder before " + name + "/docs/mine.txt") == "the player's") {
      return true;
    }
  }
  return readText(base + kInstall + "/docs/mine.txt") == "the player's";
#endif
}

// nothing of an update left in update/ (the lock's empty file is a Linux one's)
std::string leftOf(const std::string& install) {
  std::string out;
  for (const std::string& name : entries(stageOf(install))) {
    if (name != "files.txt" && name != "lock") {
      out += " " + name;
    }
  }
  return out;
}

void setup(const std::string& base) {
  SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "UPDATE_TEST_OUT", (base + "/out.txt").c_str(), true);
  SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "TTYD_USER_DIR", (base + "/user").c_str(), true);
}

// Paper Cut.exe started as a player would, its end waited for (one with no game to start stands behind its message box:
// ended after 10 s)
void startStarter(const std::string& install) {
  const std::string exe = install + "/Paper Cut.exe";
  const char* args[] = {exe.c_str(), "--as-the-game", nullptr};
  SDL_Process* p = SDL_CreateProcess(args, false);
  int ended = -1;
  for (int t = 0; p != nullptr && !SDL_WaitProcess(p, false, &ended); t++) {
    SDL_Delay(20);
    if (t == 500) {
      SDL_KillProcess(p, true);
    }
  }
  SDL_DestroyProcess(p);
}

// the program ended after the nth thing it does, for every n, then started as a player would: by the starter (Paper
// Cut.exe) or the program itself
void cutAnywhere(const std::string& top, const std::string& self, const std::string& starter) {
  int bad = 0, cuts = 0, finished = 0;
  std::string first;
  for (int n = 1; n < 400; n++) {
    const std::string base = top + "/cut", install = base + kInstall;
    clear(base);
    setup(base);
    if (!installAt(base, self) || (!starter.empty() && !SDL_CopyFile(starter.c_str(), (install + "/Paper Cut.exe").c_str()))) {
      expect(false, "an install for cut " + std::to_string(n));
      return;
    }
    SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "UPDATE_TEST_CUT", std::to_string(n).c_str(), true);
    const int code = startInstall(install);
    SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "UPDATE_TEST_CUT");
    if (code != 99) {
#ifdef __APPLE__
      constexpr int kLeast = 4; // (the app changed in one step, the old one put aside, the list renamed)
#else
      constexpr int kLeast = 10;
#endif
      expect(code == 0 && cuts > kLeast, "every point was tried (" + std::to_string(cuts) + ")");
      break;
    }
    cuts++;
    std::string why;
    if (starter.empty() && !exists(install + "/" + kExe)) {
#ifdef _WIN32
      continue; // (between its two moves: Paper Cut.exe finishes it, the pass with the starter)
#else
      why = "the program that starts the game is missing";
#endif
    }
    for (int start = 0; start < 2 && why.empty(); start++) {
      SDL_RemovePath((base + "/out.txt").c_str());
      if (starter.empty()) {
        startInstall(install);
      } else {
        startStarter(install);
      }
      const std::string is = wholly(install), said = readText(base + "/out.txt");
      if (is != kNew && is != kOld) {
        why = "mixed: " + is;
      } else if (said.empty() || said.substr(said.rfind('\n') + 1) != is) {
        why = "the program that runs isn't the one there (" + is + ")";
      } else if (!minesThere(base)) {
        why = "the player's file is gone";
      } else if (start == 1 && !leftOf(install).empty()) {
        why = "left behind:" + leftOf(install);
      }
    }
    finished += wholly(install) == kNew;
    if (!why.empty()) {
      bad++;
      if (first.empty()) {
        first = "cut " + std::to_string(n) + ": " + why;
      }
    }
  }
  expect(bad == 0, std::string("cut off anywhere, then started again") + (starter.empty() ? "" : " by Paper Cut.exe") +
                       ": the install is whole (" + std::to_string(cuts) + " cuts, " + std::to_string(finished) +
                       " ended as the new version)" + (bad ? "; " + std::to_string(bad) + " bad, first " + first : ""));
  clear(top + "/cut");
}

// holds a file so it can be neither deleted nor moved, nor the folders it is in
struct Held {
#ifdef _WIN32
  HANDLE h = INVALID_HANDLE_VALUE;
  explicit Held(const std::string& path) {
    h = CreateFileW(wide(path).c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
  }
  ~Held() { CloseHandle(h); }
#else
  std::string dir;
  explicit Held(const std::string& path) : dir(parentOf(path)) { chmod(dir.c_str(), 0500); }
  ~Held() { chmod(dir.c_str(), 0700); }
#endif
};

// base an install whose update was cut off once its data was in place and its program wasn't
bool cutHalfway(const std::string& base, const std::string& self) {
  const std::string install = base + kInstall;
  for (int n = 1; n < 100; n++) {
    clear(base);
    setup(base);
    if (!installAt(base, self)) {
      return false;
    }
    SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "UPDATE_TEST_CUT", std::to_string(n).c_str(), true);
    const int code = startInstall(install);
    SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "UPDATE_TEST_CUT");
    if (code != 99 || readText(install + "/data/one.txt") == kNew) {
      return code == 99;
    }
  }
  return false;
}

// a folder nothing can be made in
struct Closed {
  std::string dir;
  explicit Closed(const std::string& path) : dir(path) { may(false); }
  ~Closed() { may(true); }
  void may(bool write) {
#ifdef _WIN32
    std::string native = dir;
    std::replace(native.begin(), native.end(), '/', '\\');
    const char* deny[] = {"icacls", native.c_str(), "/deny", "*S-1-1-0:(WD,AD)", "/q", nullptr};
    const char* allow[] = {"icacls", native.c_str(), "/remove:d", "*S-1-1-0", "/q", nullptr};
    SDL_Process* p = SDL_CreateProcess(write ? allow : deny, true);
    SDL_free(SDL_ReadProcess(p, nullptr, nullptr));
    SDL_DestroyProcess(p);
#else
    chmod(dir.c_str(), write ? 0755 : 0500);
#endif
  }
};

void inTheWay(const std::string& top, const std::string& self, const std::string& starter) {
  // a read-only file among what the last update replaced: cleared, and the next one goes in
  std::string base = top + "/way-1", install = base + kInstall, stage = stageOf(install);
  // (two starts: the update's, and the one after; as they left the install)
  const auto start = [&](const char* version) { return startInstall(install) == 0 && wholly(install) == version; };
  const auto clean = [&] { return startInstall(install) == 0 && leftOf(install).empty(); };
  setup(base);
  bool made = installAt(base, self) && put(stage + "/old/data/kept.txt", "read-only") && put(stage + "/old/zz.dll", "x");
#ifdef _WIN32
  SetFileAttributesW(wide(stage + "/old/data/kept.txt").c_str(), FILE_ATTRIBUTE_READONLY);
#else
  chmod((stage + "/old/data/kept.txt").c_str(), 0400);
#endif
  bool ok = made && start(kNew);
  expect(ok, "an update goes in with a read-only file left by the last", wholly(install));
  ok = clean();
  expect(ok, "and nothing is left of it", leftOf(install));

  // one that can't be deleted at all (a program still runs from there): the same, and it goes once it can
  base = top + "/way-2", install = base + kInstall, stage = stageOf(install);
  setup(base);
  made = installAt(base, self) && put(stage + "/old/data/held.txt", "held") && put(stage + "/old/zz.dll", "x");
  {
    const Held held(stage + "/old/data/held.txt");
    ok = made && start(kNew);
    expect(ok, "an update goes in with a file left that can't be deleted", wholly(install));
  }
  ok = clean() && minesThere(base);
  expect(ok, "and it goes at a later start", leftOf(install));

#ifndef __APPLE__
  // a link whose target is gone, of the name of a file and of a folder the update brings
  base = top + "/way-3", install = base + kInstall, stage = stageOf(install);
  setup(base);
  made = installAt(base, self) && put(stage + "/new/media/a.txt", kNew) && put(base + "/away/x.txt", "x") &&
         makeFolderLink(base + "/away", install + "/media") && makeFolderLink(base + "/away", install + "/fresh.txt");
  clear(base + "/away");
  expect(made && portfile::isLink(install + "/media") && entries(install + "/media").empty(),
         "dead links in the install");
  // (on Windows SDL_GetPathInfo sees such a link, elsewhere not)
  ok = start(kNew) && readText(install + "/media/a.txt") == kNew;
  expect(ok, "an update goes in over dead links", wholly(install));
  ok = clean();
  expect(ok, "and they are gone", leftOf(install));
#endif

  // an entry that can't be moved: the version before stays, whole, and runs
  base = top + "/way-4", install = base + kInstall, stage = stageOf(install);
  setup(base);
  made = installAt(base, self);
#ifndef _WIN32
  if (geteuid() != 0) // (nothing is held for root)
#endif
  {
#ifdef __APPLE__
    const Held held(install); // (the folder the app is in)
#else
    const Held held(install + "/zz.dll"); // (the last entry: everything else is in place by then)
#endif
    ok = made && start(kOld);
    expect(ok, "with an entry that can't be moved the version before stays", wholly(install));
  }
  ok = startInstall(install) == 0 && wholly(install).size() == 5 && minesThere(base);
  expect(ok, "and at the next start", wholly(install));

  // cut off, and then one can't be moved, nor another taken back: the start after finishes it all the same
#ifdef _WIN32
  base = top + "/way-5", install = base + kInstall, stage = stageOf(install);
  made = cutHalfway(base, self);
  {
    const Held one(install + "/data/one.txt"), two(install + "/zz.dll");
    startInstall(install);
    expect(made && readText(stage + "/old/data/one.txt") == kOld && minesThere(base),
           "stuck between the two: what was replaced isn't cleared", leftOf(install));
    // a newer release downloaded meanwhile, whose unpacking fails too (the disk is full, say)
    SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "UPDATE_TEST_STAGE", (base + "/none.zip").c_str(), true);
    startInstall(install);
    SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "UPDATE_TEST_STAGE");
    expect(exists(stage + "/moving") && exists(stage + "/new/zz.dll"),
           "another update isn't unpacked over what this one still needs", leftOf(install));
  }
  ok = start(kNew) && clean() && minesThere(base);
  expect(ok, "and it is finished once it can be", wholly(install) + "," + leftOf(install));

  // stuck, and a newer release unpacked over it all by hand: that one stays, whole, and what the list still had is
  // cleared; the player's file in what was put aside too
  base = top + "/way-9", install = base + kInstall, stage = stageOf(install);
  made = cutHalfway(base, self) && exists(stage + "/moving");
  const auto byHand = [&] {
    std::string mixed;
    for (const char* file : {"/HOW TO PLAY.txt", "/data/one.txt", "/data/sub/two.txt", "/docs/MODDING.md", "/zz.dll"}) {
      mixed += readText(install + file) == kByHand ? "" : std::string(" ") + file;
    }
    return mixed + (versionOf(install + "/" + kExe) == kByHand ? "" : " the program");
  };
  const auto unpack = [&] {
    bool all = copyExe(self, install + "/" + kExe, kByHand);
    for (const char* file : {"/HOW TO PLAY.txt", "/data/one.txt", "/data/sub/two.txt", "/docs/MODDING.md", "/zz.dll"}) {
      all = put(install + file, kByHand) && all;
    }
    return all;
  };
  made = made && unpack() && startInstall(install) == 0;
  expect(made && byHand().empty() && minesThere(base), "stuck, then a newer one unpacked by hand: that one stays, whole",
         byHand());
  ok = clean();
  expect(ok, "and nothing is left of the older update", leftOf(install));
  // the same with one that was only downloaded yet
  base = top + "/way-10", install = base + kInstall, stage = stageOf(install);
  setup(base);
  made = installAt(base, self) && unpack() && startInstall(install) == 0;
  ok = clean();
  expect(made && ok && byHand().empty(), "one waiting to be put in place, then a newer one by hand: the same",
         byHand() + "," + leftOf(install));
  // and one that was in place and never started yet: the newer one by hand doesn't say it was updated to it
  base = top + "/way-11", install = base + kInstall, stage = stageOf(install);
  int cut = 99;
  for (int n = 1; n < 200 && cut == 99 && !exists(stage + "/placed"); n++) {
    clear(base);
    setup(base);
    made = installAt(base, self);
    SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "UPDATE_TEST_CUT", std::to_string(n).c_str(), true);
    cut = startInstall(install);
    SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "UPDATE_TEST_CUT");
  }
  made = made && cut == 99 && exists(stage + "/placed") && wholly(install) == kNew && unpack();
  SDL_RemovePath((base + "/out.txt").c_str());
  made = startInstall(install) == 0 && made;
  const std::string told = readText(base + "/out.txt");
  expect(made && byHand().empty() && told.find("\n\n--as-the-game") != std::string::npos,
         "one in place but never started, then a newer one by hand: not \"Updated to\" the older", told);
  ok = clean();
  expect(ok && byHand().empty(), "... and nothing is left of it", leftOf(install));
  expect(pumNewer("1.0.1", "1.0") && pumNewer("v1.10", "1.9.4") && !pumNewer("1.0", "1.0.0") &&
             !pumNewer("1.0.0-playtest-2+abc", "1.0.0") && !pumNewer("dev", "1.0.0") && !pumNewer("0.9.9", "1.0.0"),
         "which version is newer");

  // cut off, one can't be moved, and the list can't be taken away: the version before runs, and isn't started again
  // and again
  base = top + "/way-6", install = base + kInstall, stage = stageOf(install);
  made = cutHalfway(base, self);
  {
    const Held list(stage + "/moving"), last(install + "/zz.dll");
    SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "UPDATE_TEST_CUT", "400", true); // (an end to it)
    const int code = startInstall(install);
    SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), "UPDATE_TEST_CUT");
    expect(made && code == 0 && wholly(install) == kOld, "taken back with a list that stays: started once",
           std::to_string(code) + ", " + wholly(install));
  }
  ok = start(kNew) && clean() && minesThere(base);
  expect(ok, "and it goes in once it can", wholly(install) + "," + leftOf(install));

  // taken back by Paper Cut.exe: the game says so, and the version that failed is written down as when it does it itself
  if (!starter.empty()) {
    base = top + "/way-7", install = base + kInstall, stage = stageOf(install);
    made = cutHalfway(base, self) && SDL_CopyFile(starter.c_str(), (install + "/Paper Cut.exe").c_str());
    {
      const Held last(install + "/zz.dll");
      startStarter(install);
      expect(made && wholly(install) == kOld && readText(stage + "/failed") == kNew,
             "taken back by Paper Cut.exe, and said", wholly(install) + ", " + readText(stage + "/failed"));
    }
    ok = start(kOld) && minesThere(base);
    expect(ok, "and not tried again by itself", wholly(install));
  }
#endif

  // a folder that can't be written (an install in Program Files): told from another copy at the update, and at once
  base = top + "/way-8";
  SDL_CreateDirectory((base + "/update").c_str());
#ifndef _WIN32
  if (geteuid() != 0)
#endif
  {
    const Closed closed(base + "/update");
    PumLock lock;
    const Uint64 from = SDL_GetTicks();
    const int held = portUpdateLock(native(base + "/update").c_str(), &lock);
    const Uint64 took = SDL_GetTicks() - from;
    expect(held == -1 && took < 700, "a folder that can't be written is told at once",
           std::to_string(held) + ", " + std::to_string(took) + " ms");
  }
  {
    PumLock one, two;
    const int held = portUpdateLock(native(base + "/update").c_str(), &one);
    const int other = portUpdateLock(native(base + "/update").c_str(), &two);
    expect(held == 1 && other == 0, "and one at the update by another copy as that",
           std::to_string(held) + ", " + std::to_string(other));
    portUpdateUnlock(one);
  }

  // two copies started together, a few times over
  int bad = 0;
  for (int i = 0; i < 6; i++) {
    base = top + "/two", install = base + kInstall;
    clear(base);
    setup(base);
    made = installAt(base, self);
    const std::string exe = install + "/" + kExe;
    const char* args[] = {exe.c_str(), "--as-the-game", nullptr};
    SDL_Process *a = SDL_CreateProcess(args, false), *b = SDL_CreateProcess(args, false);
    int code = 0;
    for (SDL_Process* p : {a, b}) {
      if (p != nullptr) {
        SDL_WaitProcess(p, true, &code);
        SDL_DestroyProcess(p);
      }
    }
    const std::string is = wholly(install);
    startInstall(install);
    startInstall(install);
    bad += !made || is != kNew || wholly(install) != kNew || !minesThere(base) || !leftOf(install).empty();
  }
  expect(bad == 0, "two copies started together: the update is whole, the player's file kept (" + std::to_string(bad) +
                       " of 6 not)");
}

} // namespace

extern "C" void portModsStartedOk(void) {}

// (port/settings/build_id.cpp's: each copy of this program stands for the version it was installed as)
static std::string sVersion = "9.9.8"; // (read at the start: the file moves)
extern "C" const char* portBuildVersion(void) { return sVersion.c_str(); }

// (port/settings/features/restart.cpp's: here the new program is waited for, so the test knows when it is done)
extern "C" void portEndForStarted(SDL_Process* process) {
  int code = -1;
  SDL_WaitProcess(process, true, &code);
  std::_Exit(code);
}

int main(int argc, char** argv) {
  if (argc > 1 && std::strcmp(argv[1], "--as-the-game") == 0) {
    sVersion = versionOf(selfExe());
    return asTheGame(argc, argv);
  }
  if (argc < 2) {
    std::printf("update_install_test FOLDER [STARTER]\n");
    return 2;
  }
  // (absolute: the junctions' targets, and the copies' own paths)
  std::string base = argv[1];
#ifdef _WIN32
  wchar_t full[MAX_PATH];
  char utf8[MAX_PATH * 3];
  if (GetFullPathNameW(wide(base).c_str(), MAX_PATH, full, nullptr) == 0 ||
      WideCharToMultiByte(CP_UTF8, 0, full, -1, utf8, sizeof(utf8), nullptr, nullptr) == 0) {
    return 2;
  }
  base = utf8;
  std::replace(base.begin(), base.end(), '\\', '/');
#else
  SDL_CreateDirectory(base.c_str());
  char full[PATH_MAX];
  if (realpath(base.c_str(), full) == nullptr) {
    return 2;
  }
  base = full;
#endif
#ifdef __APPLE__
  int failed = 0;
#else
  int failed = run(trimSlash(base));
#endif
  const std::string top = trimSlash(base) + "/way", self = selfExe();
  clear(top);
  cutAnywhere(top, self, std::string());
#ifdef _WIN32
  if (argc > 2) {
    cutAnywhere(top, self, argv[2]);
  }
#endif
  inTheWay(top, self, argc > 2 ? argv[2] : "");
  failed += sFailed;
  if (failed == 0) {
    clear(top);
  }
  std::printf("%s: %d failed in all\n", failed ? "FAIL" : "PASS", sFailed);
  return failed ? 1 : 0;
}
