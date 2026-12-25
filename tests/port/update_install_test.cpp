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
//   update_install_test FOLDER   (made if missing; a run-<n> folder in it is made, and removed when all is well)
//
// The links lead only to folders this test made. Junctions on Windows, symbolic links too where they can be made.
#ifndef UPDATE_INSTALL_CPP
#define UPDATE_INSTALL_CPP "../../port/settings/features/update_install.cpp"
#endif
#include UPDATE_INSTALL_CPP

using namespace port_update;

#ifdef _WIN32
#include <winioctl.h>
#endif

namespace {

int sFailed = 0;

void expect(bool ok, const std::string& what) {
  sFailed += !ok;
  std::printf("%s: %s\n", ok ? "ok" : "FAIL", what.c_str());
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
const char* const kExe = "ttyd-us";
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

bool copyExe(const std::string& from, const std::string& to) {
  SDL_CreateDirectory(parentOf(to).c_str());
  const bool ok = SDL_CopyFile(from.c_str(), to.c_str());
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
  const char* applied = SDL_getenv("TTYD_UPDATE_APPLIED");
  put(std::string(SDL_getenv("UPDATE_TEST_OUT")), selfExe() + "\n" + (applied != nullptr ? applied : "") + "\n" +
                                                      (argc > 1 ? argv[1] : "") + "\n" + keptFolder());
  return 0;
}

int run(const std::string& given) {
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
      made = copyExe(parentOf(self) + "/" + lib, install + "/" + lib) && made;
    }
  }
#endif
  made = copyExe(self, install + "/" + kExe) && made;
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
  made = copyExe(self, stage + "/new/" + kExe) && put(stage + "/new/data/new.txt", "new") &&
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
    bool ok = copyExe(self, stage + "/new/" + kExe) && put(stage + "/new/docs/MODDING.md", "docs " + version) &&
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

} // namespace

extern "C" void portModsStartedOk(void) {}

// (port/settings/build_id.cpp's: each copy of this program stands for the version it was installed as)
extern "C" const char* portBuildVersion(void) {
  const char* applied = SDL_getenv("TTYD_UPDATE_APPLIED");
  return applied != nullptr ? applied : "9.9.8";
}

// (port/settings/features/restart.cpp's: here the new program is waited for, so the test knows when it is done)
extern "C" void portEndForStarted(SDL_Process* process) {
  int code = -1;
  SDL_WaitProcess(process, true, &code);
  std::_Exit(code);
}

int main(int argc, char** argv) {
  if (argc > 1 && std::strcmp(argv[1], "--as-the-game") == 0) {
    return asTheGame(argc, argv);
  }
  if (argc < 2) {
    std::printf("update_install_test FOLDER\n");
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
  return run(trimSlash(base));
}
