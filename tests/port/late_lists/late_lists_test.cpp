// Lists of the player's that another program holds as they are first asked for, through the settings side's own files
// (each of the other files here is one of them, as it is): nothing is written over what is there, and once it can be read
// it has what it had and what was won, kept or turned off meanwhile. The rest of the game isn't linked.
//   late_lists_test <scratch folder>
#include "late_lists.h"

#include "../../../port/settings/file_util.h"
#include "port/bindings.h"
#include "port/mod_host.h"
#include "port/pause_forms.h"
#include "port/settings.h"

#include <algorithm>

#ifdef _WIN32
#include <windows.h>
#else
#include <sys/stat.h>
#endif

int gFailures, gChecks;
static std::string sUser;

extern "C" {
// what the pages do as the program starts, and ask as they read
int* portSettingsDeclare(const char*, int def, int, int) {
  static int all[64], n;
  all[n] = def;
  return &all[n++];
}
const char* portSettingsUserPath(void) { return sUser.c_str(); }
void portSettingsAddSection(const char*, const char*, const char*, unsigned, void (*)(int), const char*) {}
void portSettingsAddToggle(const char*, const char*, const char*, unsigned, const char*, const char*) {}
void portSettingsAddChoiceOf(const char*, const char*, const char*, unsigned, const char*, int (*)(void), void (*)(int),
                             const char* const*, int, const char*) {}
void portSettingsAddOverlay(void (*)(int), int (*)(const void*)) {}
void portSettingsSetBelow(const char*, void (*)(int)) {}
void portSettingsSetInside(const char*, const char*) {}
void portUiAddPoster(void (*)(void)) {}
void portBindingsSetHandler(int, PortBindHandler) {}
void portModHostAddDraw(void (*)(void*), void*) {}
void portPauseAddForm(const PortPauseForm*) {}
int portLabOn(const char*) { return 1; }
int portReplayApart(void) { return 0; }
const char* portTr(const char* text) { return text; }
const char* portMusicFolder(void) {
  static const std::string at = sUser + "/music";
  return at.c_str();
}
void portModsReloadTextures(void) {}
int (*gPortMusicLoopOverride)(const char* path, unsigned* start, unsigned* end);
unsigned long long portGameWaitBegin(void) { return 0; }
void portGameWaitEnd(unsigned long long, int, const char*) {}
void portBgReplaceSynced(const char* path, const char* data, size_t n) { portfile::writeAll(path, data, n); }
void portRecordOwed(void (*)(void)) {}
void portRecordOwedDevice(void (*)(void)) {}
}

#ifdef _WIN32
static HANDLE sHand;
static void hold(const std::string& path) {
  sHand = CreateFileA(path.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
}
static void letGo(const std::string&) { CloseHandle(sHand); }
#else
static void hold(const std::string& path) { chmod(path.c_str(), 0); }
static void letGo(const std::string& path) { chmod(path.c_str(), 0600); }
#endif

std::string late(const char* file, const std::string& has, const std::function<void()>& meanwhile,
                 const std::function<void()>& look) {
  const std::string path = sUser + "/" + file;
  portfile::writeAll(path, has);
  hold(path);
  meanwhile();
  letGo(path);
  const bool kept = portfile::readFile(path) == has;
  CHECK(kept);
  SDL_Delay(1100); // (asked for once a second at most)
  look();
  std::string now = portfile::readFile(path);
  look();
  CHECK(portfile::readFile(path) == now);
  now.erase(std::remove(now.begin(), now.end(), '\r'), now.end()); // (Windows' line ends)
  std::printf("%s: %s\n", file, now.c_str());
  return now;
}

int main(int argc, char** argv) {
  if (argc < 2) {
    return 2;
  }
  sUser = argv[1];
  SDL_CreateDirectory(sUser.c_str());
  for (void (*list)() : {lateModes, lateWeek, lateNotes, lateModNotes, lateLoops, latePacks, latePlaces, lateMail}) {
    list();
  }
  std::printf("late_lists_test: %d checks, %d failed\n", gChecks, gFailures);
  std::fflush(stdout);
  std::_Exit(gFailures != 0); // (the pages' own threads and lists aren't ended: the program's end isn't here)
}
