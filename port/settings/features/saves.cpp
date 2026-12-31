// The "Saves" tab: dated backups of each memory card file (.gci) kept as the
// game writes it, restored from here; and a save copied to another release's
// card in that release's layout (port/include/port/save_convert.h). Files:
//   <user>/<JAP|USA|EUR>/Card A/<name>.gci          the cards (Aurora's)
//   <user>/Backups/<JAP|USA|EUR>/<name> <date>.gci  the backups, <date> the
//                                                   saved state's own time
// Both work while a game runs, on its own card too: the file is written once
// the game isn't writing the card, the save there backed up first, and the
// game starts again to read it (port/include/port/restart.h); a phone or
// tablet app, which can't restart itself, does that from the launcher.
#include "port/cardsave_pc.h"
#include "port/file_backups.h"
#include "port/mem_guard.h"
#include "port/offscreen.h"
#include "port/replay.h"
#include "port/restart.h"
#include "port/resume.h"
#include "port/save_convert.h"
#include "port/save_sync.h"
#include "port/save_files.h"
#include "port/save_transfer.h"
#include "port/shared_storage.h"
#include "port/settings.h"
#include "port/pause_forms.h"
#include "port/tr.h"
#include "../settings_ui.h" // portui::button
#include "../file_util.h"
#include "save_records.h"
#include <SDL3/SDL.h>
#include <imgui.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

constexpr char kReleases[] = {'J', 'E', 'P'};
constexpr const char* kReleaseNames[] = {"Japan (JP)", "North America (US)", "Europe (EU)"};

int* sKeep; // backups kept per file (0: none)

const char* regionDir(char release) { return release == 'J' ? "JAP" : release == 'P' ? "EUR" : "USA"; }

int releaseIndex(char release) {
  for (int i = 0; i < 3; i++) {
    if (kReleases[i] == release) {
      return i;
    }
  }
  return 1;
}

std::string cardDir(char release) {
  return std::string(portSettingsUserPath()) + "/" + regionDir(release) + "/Card A";
}

std::string backupDir(char release) {
  return std::string(portSettingsUserPath()) + "/Backups/" + regionDir(release);
}

bool isFile(const std::string& path, SDL_Time* modified = nullptr) {
  SDL_PathInfo info;
  if (!SDL_GetPathInfo(path.c_str(), &info) || info.type != SDL_PATHTYPE_FILE) {
    return false;
  }
  if (modified != nullptr) {
    *modified = info.modify_time;
  }
  return true;
}

std::vector<std::string> glob(const std::string& dir, const std::string& pattern) {
  std::vector<std::string> names;
  int count = 0;
  char** found = SDL_GlobDirectory(dir.c_str(), pattern.c_str(), 0, &count);
  for (int i = 0; found != nullptr && i < count; i++) {
    names.push_back(found[i]);
  }
  SDL_free(found);
  std::sort(names.begin(), names.end()); // the dates sort as text: oldest first
  return names;
}

std::string stem(const std::string& name) { return name.substr(0, name.size() - 4); }

// a backup save sync made of the copy the other one replaced ("<stem> (sync folder) <date>.gci"): the only one there
// may be of another device's save, so the usual ones made since never take it away (port/include/port/save_sync.h)
bool ofSync(const std::string& backup) {
  const std::string mark = PORT_SYNC_KEPT " ";
  return backup.size() > 23 + mark.size() && backup.compare(backup.size() - 23 - mark.size(), mark.size(), mark) == 0;
}

// The records of a backup's files, kept with it when the card was replaced from outside (portSavesWriteWithRecords)
std::string recordsBeside(const std::string& backup) { return backup.substr(0, backup.size() - 4) + ".records"; }

// (why a replace stopped: the card there kept as it was)
const char* const kNoBackup = "the save there couldn't be backed up first, so it was left as it was. ";

// Copies the card file name (in release's Card A) to the backups, named by
// its own time (one copy per state), then keeps the newest *sKeep (never
// spare, the backup a restore is putting back; with "Backups kept" at 0 none
// are taken away: 0 only means none are made on saving). False when the card
// file is there and no copy of it could be made (a replace that promises its
// backups then stops: portSavesWriteFile). made: the copy's path.
std::string sSpared; // (the same, while a restore's own writes back up too)
bool backUp(char release, const std::string& name, const std::string& spare = {}, std::string* made = nullptr) {
  SDL_Time modified;
  if (!isFile(cardDir(release) + "/" + name, &modified)) {
    return true;
  }
  SDL_DateTime dt;
  SDL_TimeToDateTime(modified, &dt, true);
  char date[40];
  std::snprintf(date, sizeof(date), "%04d-%02d-%02d %02d.%02d.%02d", dt.year, dt.month, dt.day, dt.hour, dt.minute,
                dt.second);
  const std::string dir = backupDir(release);
  const std::string to = dir + "/" + stem(name) + " " + date + ".gci";
  SDL_CreateDirectory(dir.c_str());
  if (made != nullptr) {
    *made = to;
  }
  // (whole or not at all: a short copy left as the backup would never be made again, isFile(to) then true)
  if (!isFile(to) && !portfile::copyWhole(cardDir(release) + "/" + name, to)) {
    std::fprintf(stderr, "saves: no backup of %s: %s\n", name.c_str(), SDL_GetError());
    return false;
  }
  if (*sKeep <= 0) {
    return true;
  }
  std::vector<std::string> kept = glob(dir, stem(name) + " *.gci");
  kept.erase(std::remove_if(kept.begin(), kept.end(), ofSync), kept.end());
  const size_t keep = static_cast<size_t>(*sKeep);
  size_t count = kept.size();
  for (size_t i = 0; count > keep && i < kept.size(); i++) { // oldest first
    if (kept[i] != spare && kept[i] != sSpared && kept[i] != to.substr(dir.size() + 1)) {
      SDL_RemovePath((dir + "/" + kept[i]).c_str());
      SDL_RemovePath(recordsBeside(dir + "/" + kept[i]).c_str());
      count--;
    }
  }
  return true;
}

// gPortCardWillWrite: before the game's first write of a save (one save is a
// few writes; the card's state before them is what is kept)
void willWrite() {
  static Uint64 sLast;
  const Uint64 now = SDL_GetTicks();
  if (*sKeep == 0 || (sLast != 0 && now - sLast < 20000) || portReplayApart()) {
    return;
  }
  sLast = now;
  const char release = PORT_GAME_ID[3];
  for (const std::string& name : glob(cardDir(release), "*.gci")) {
    backUp(release, name);
  }
}

using portfile::readAll;

// the backup's date from its name ("<stem> <date>.gci")
std::string dateOf(const std::string& backup) {
  const size_t at = backup.size() >= 23 ? backup.size() - 23 : 0;
  std::string date = backup.substr(at, 19);
  std::replace(date.begin(), date.end(), '.', ':');
  return date;
}

// release's backups by their dates, oldest first
std::vector<std::string> backupsOf(char release) {
  std::vector<std::string> list = glob(backupDir(release), "*.gci");
  std::stable_sort(list.begin(), list.end(),
                   [](const std::string& a, const std::string& b) { return dateOf(a) < dateOf(b); });
  return list;
}

std::string sStatus;        // the copy's outcome (copySection)
std::string sRestoreStatus; // a restore's (backupsSection)

// Restores backup b (in release's backups) over its save file, the save as it
// is now backed up first, so this can be undone
bool restore(char release, const std::string& b) {
  if (b.size() <= 24) {
    sRestoreStatus = portTr("Could not restore it: that isn't a backup's name.");
    return false;
  }
  // "<stem>.gci" (one save sync kept: without its mark, else it was put beside the card, which stayed as it was)
  const size_t mark = ofSync(b) ? std::strlen(PORT_SYNC_KEPT) : 0;
  const std::string name = b.substr(0, b.size() - 24 - mark) + ".gci";
  // the backup read first, and spared when the save as it is now is backed up (the
  // newest kept would otherwise take the oldest away: the one being restored)
  const std::vector<uint8_t> bytes = readAll(backupDir(release) + "/" + b);
  if (bytes.empty()) {
    sRestoreStatus = portTrf("Could not restore it: %s", SDL_GetError());
    return false;
  }
  if (const std::vector<uint8_t> kept = readAll(recordsBeside(backupDir(release) + "/" + b)); !kept.empty()) {
    // (one made as the card was replaced: its files' records are with it, and come back with it)
    portrec::Pack pack;
    std::string why;
    const bool sound = portrec::read(kept.data(), kept.size(), pack);
    sSpared = b;
    const bool ok = portSavesWriteWithRecords(release, name, bytes, sound ? &pack : nullptr, 15, why);
    sSpared.clear();
    if (!ok) {
      sRestoreStatus = std::string(portTr("Could not restore it: ")) + why;
      return false;
    }
    portResumeForget((std::string("G8M") + release + "01").c_str(), -1);
    sRestoreStatus = std::string(portTrf("Restored the save of %s.", dateOf(b).c_str())) + " " +
                     portTr(portSaveRecordsSaid(sound ? PORT_RECORDS_CAME : PORT_RECORDS_DAMAGED));
    return true;
  }
  SDL_CreateDirectory(cardDir(release).c_str());
  if (!backUp(release, name, b)) {
    sRestoreStatus = std::string(portTr("Could not restore it: ")) + portTr(kNoBackup) + SDL_GetError();
    return false;
  }
  if (release == PORT_GAME_ID[3]) {
    portSharedStorageCardChanging();
  }
  const bool ok = portfile::writeAll(cardDir(release) + "/" + name, bytes.data(), bytes.size());
  if (ok) {
    // Continue's quick resume save is of the card before: it would bring that game back
    portResumeForget((std::string("G8M") + release + "01").c_str(), -1);
  }
  sRestoreStatus =
      ok ? portTrf("Restored the save of %s.", dateOf(b).c_str()) : portTrf("Could not restore it: %s", SDL_GetError());
  return ok;
}

// Said with a copy's outcome: the files left out of it for their randomizer ("" none)
std::string leftOut(const std::vector<uint8_t>& in) {
  const int files = portSaveRandomized(in.data(), in.size());
  std::string names;
  for (int i = 0; i < 4; i++) {
    if (files & (1 << i)) {
      names += (names.empty() ? "" : ", ") + std::to_string(i + 1);
    }
  }
  if (!names.empty()) {
    std::printf("[saves] left out for their randomizer: %s\n", names.c_str());
  }
  return names.empty() ? names
                       : portTrf("Not copied: File %s. Its randomizer only works in the release it was made in.",
                                 names.c_str());
}

// Writes a converted save over dst (to's), the save there backed up first
bool writeSave(char to, const std::string& toName, const std::string& dst, const std::vector<uint8_t>& out, int slots,
               const char* toLabel) {
  SDL_CreateDirectory(cardDir(to).c_str());
  if (!backUp(to, toName)) {
    sStatus = std::string(portTr("Could not write it: ")) + portTr(kNoBackup) + SDL_GetError();
    return false;
  }
  if (portfile::writeAll(dst, out.data(), out.size())) { // (the close checked too: file_util.h)
    portResumeForget((std::string("G8M") + to + "01").c_str(), -1); // (as restore: Continue's is of the card before)
    sStatus = portTrf("Copied to %s (%d of its files and their backups).", portTr(toLabel), slots);
    std::printf("[saves] copied to %s: %d files and backups\n", toLabel, slots);
    std::fflush(stdout);
    return true;
  }
  sStatus = portTrf("Could not write it: %s", SDL_GetError());
  return false;
}

// The running game's own card, changed from here: written once the game isn't
// writing the card (it has the card's files in memory and would write them
// back), then the game started again so it reads them (Restart now, with no
// quick resume: the save is the one to load). What waits for the card:
struct CardChange {
  char release;
  std::string backup;                 // a backup to restore, or
  std::string toName, dst, label;     // a converted save to write
  std::vector<uint8_t> bytes;
  int slots;
} sChange;

void backupsSection(int inGame) {
  static int sRelease = -1;
  static std::string sConfirm; // the backup whose Restore was pressed once
  if (sRelease < 0) {
    sRelease = releaseIndex(PORT_GAME_ID[3]);
  }
  ImGui::Combo(portTrLabel("Card"), &sRelease, portTrList(kReleaseNames, 3), 3);
  const char release = kReleases[sRelease];
  const std::vector<std::string> backups = backupsOf(release);
  if (backups.empty()) {
    ImGui::TextDisabled("%s", portTr("No backups yet: one is kept each time the game saves."));
  }
  // the running game's card: restored, then the game restarted to load it
  // (a phone or tablet app can't restart itself: from the launcher there)
  const bool running = inGame && release == PORT_GAME_ID[3];
  const bool locked = running && !portRestartSupported();
  for (size_t i = backups.size(); i-- > 0;) { // newest first
    const std::string& b = backups[i];
    ImGui::PushID(b.c_str());
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(
        (ofSync(b) ? dateOf(b) + " (" + portTr("Sync folder") + ")" : dateOf(b)).c_str());
    ImGui::SameLine();
    ImGui::BeginDisabled(locked || portRestartWaiting());
    const char* label = sConfirm != b    ? (running ? "Restore and restart##restore" : "Restore##restore")
                        : running        ? "Replace the save with this one and restart##restore"
                                         : "Replace the save with this one##restore";
    if (portui::button(portTrLabel(label), true)) {
      if (sConfirm != b) {
        sConfirm = b;
      } else if (running) {
        sChange = CardChange{release, b, {}, {}, {}, {}, 0};
        portRestartRequestWith(0, [] { return restore(sChange.release, sChange.backup) ? 1 : 0; });
        sConfirm.clear();
      } else {
        restore(release, b);
        sConfirm.clear();
      }
    }
    ImGui::EndDisabled();
    ImGui::PopID();
  }
  if (locked && !backups.empty()) {
    ImGui::TextDisabled("%s", portTr("Restore saves from the launcher, before starting."));
  } else if (running && !backups.empty()) {
    ImGui::TextDisabled("%s", portTr(portRestartWaiting() ? "Restarting when the game has finished saving..."
                                                          : "The game starts again to load it; the save as it is "
                                                            "now is kept as a backup."));
  }
  if (!sRestoreStatus.empty()) { // (a restore's outcome: done, or why not)
    ImGui::TextWrapped("%s", sRestoreStatus.c_str());
  }
}

void copySection(int inGame) {
  static int sFrom = -1, sTo = -1;
  static bool sConfirm;
  if (sFrom < 0) {
    sFrom = releaseIndex(PORT_GAME_ID[3]);
    sTo = sFrom == 0 ? 1 : 0;
  }
  ImGui::TextWrapped("%s", portTr("The Japanese release keeps its Pianta Parlor records differently; the copy is converted. "
                     "Names typed in one release's letters may look different in another."));
  const bool fromChanged = ImGui::Combo(portTrLabel("From"), &sFrom, portTrList(kReleaseNames, 3), 3);
  if (ImGui::Combo(portTrLabel("To"), &sTo, portTrList(kReleaseNames, 3), 3) || fromChanged) { // (both drawn)
    sConfirm = false;
  }
  const char from = kReleases[sFrom], to = kReleases[sTo];
  char fromName[64], toName[64];
  portSaveFileName(from, fromName, sizeof(fromName));
  portSaveFileName(to, toName, sizeof(toName));
  const std::string src = cardDir(from) + "/" + fromName, dst = cardDir(to) + "/" + toName;
  const bool have = isFile(src), replaces = isFile(dst);
  // to the running game's card: written, then the game restarted to load it
  // (from the launcher on a phone or tablet, which can't restart the app)
  const bool running = inGame && to == PORT_GAME_ID[3];
  const bool locked = running && !portRestartSupported();
  if (!have) {
    ImGui::TextDisabled("%s", portTr("That card has no save of this game."));
  }
  ImGui::BeginDisabled(!have || from == to || locked || portRestartWaiting());
  const char* label = sConfirm ? (running ? "Replace its save and restart (a backup is kept)"
                                          : "Replace its save (a backup is kept)")
                               : (running ? "Copy and restart" : "Copy");
  if (portui::button(portTrLabel((std::string(label) + "##copy_release").c_str()), true)) {
    if (replaces && !sConfirm) {
      sConfirm = true;
    } else {
      sConfirm = false;
      std::vector<uint8_t> in = readAll(src), out(in.size());
      const int slots = in.empty() ? -1 : portSaveConvert(in.data(), in.size(), to, out.data());
      if (slots < 0) {
        sStatus = portTr("That file isn't a save of this game.");
      } else if (slots == 0) {
        sStatus = leftOut(in); // (nothing left to copy: the card there stays)
        if (sStatus.empty()) {
          sStatus = portTr("The memory card has no save file yet: start a game and save once first.");
        }
      } else if (running) {
        sChange = CardChange{to, {}, toName, dst, kReleaseNames[sTo], std::move(out), slots};
        portRestartRequestWith(0, [] {
          return writeSave(sChange.release, sChange.toName, sChange.dst, sChange.bytes, sChange.slots,
                           sChange.label.c_str())
                     ? 1
                     : 0;
        });
      } else {
        if (writeSave(to, toName, dst, out, slots, kReleaseNames[sTo])) {
          const std::string not_copied = leftOut(in);
          sStatus += not_copied.empty() ? "" : "\n" + not_copied;
        }
      }
    }
  }
  ImGui::EndDisabled();
  if (locked) {
    ImGui::TextDisabled("%s", portTr("Copy to the card of the game that is running from the launcher, before it starts."));
  } else if (running && portRestartWaiting()) {
    ImGui::TextDisabled("%s", portTr("Restarting when the game has finished saving..."));
  } else if (running && !sConfirm) {
    ImGui::TextDisabled("%s", portTr("This is the running game's card: the game starts again to load it."));
  } else if (sConfirm) {
    ImGui::TextDisabled(portTr("%s already has a save."), portTr(kReleaseNames[sTo]));
  }
  if (!sStatus.empty()) {
    ImGui::TextUnformatted(sStatus.c_str());
  }
}

// A copy of each card for Dolphin or a GameCube (<user>/For Dolphin/<JAP|USA|EUR>/<name>.gci):
// Paper Cut's own badges and dishes, which the GameCube game reads past its item table,
// sold for coins (port/include/port/save_convert.h portSaveDolphinSafe); the card here
// is left as it is.
std::string dolphinDir(char release) {
  return std::string(portSettingsUserPath()) + "/For Dolphin/" + regionDir(release);
}

void dolphinSection(int) {
  static std::string sDone;
  ImGui::TextWrapped("%s", portTr("The GameCube game can't read Paper Cut's own badges and dishes (the badge set's, "
                                  "the badge maker's, Zess T.'s new dishes). This copy has them sold for the coins "
                                  "a shop pays (up to 999), a worn one taken off; your card here keeps them."));
  bool any = false;
  for (int i = 0; i < 3; i++) {
    char name[64];
    portSaveFileName(kReleases[i], name, sizeof(name));
    const std::string src = cardDir(kReleases[i]) + "/" + name;
    if (!isFile(src)) {
      continue;
    }
    any = true;
    ImGui::PushID(i);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(portTr(kReleaseNames[i]));
    ImGui::SameLine();
    if (portui::button(portTrLabel("Make the copy##dolphin"), true)) {
      std::vector<uint8_t> bytes = readAll(src);
      int coins = 0;
      const int sold = bytes.empty() ? -1 : portSaveDolphinSafe(bytes.data(), bytes.size(), &coins);
      const std::string dir = dolphinDir(kReleases[i]), dst = dir + "/" + name;
      char line[256];
      if (sold < 0) {
        std::snprintf(line, sizeof(line), "%s", portTr("That file isn't a save of this game."));
      } else {
        SDL_CreateDirectory(dir.c_str());
        if (!portfile::writeAll(dst, bytes.data(), bytes.size())) {
          std::snprintf(line, sizeof(line), "%s", portTr("The copy couldn't be written."));
        } else if (sold == 0) {
          std::snprintf(line, sizeof(line), portTr("Nothing to sell: the copy is the card as it is. %s"), dst.c_str());
        } else {
          std::snprintf(line, sizeof(line), portTr("%d sold for %d coins: %s"), sold, coins, dst.c_str());
        }
      }
      sDone = line;
      std::printf("[dolphin] %c: sold %d for %d coins, %s\n", kReleases[i], sold, coins, line);
    }
    ImGui::PopID();
  }
  if (!any) {
    ImGui::TextDisabled("%s", portTr("No card here has a save of this game yet."));
  }
#if !defined(__ANDROID__) && !(defined(__APPLE__) && TARGET_OS_IPHONE)
  if (any && ImGui::SmallButton(portTrLabel("Open the folder##dolphin"))) {
    const std::string dir = std::string(portSettingsUserPath()) + "/For Dolphin";
    SDL_CreateDirectory(dir.c_str());
    if (!portOpenFolder(dir.c_str())) {
      char why[1200];
      sDone = portOpenError(why, sizeof(why), dir.c_str(), true);
    }
  }
#endif
  if (!sDone.empty()) {
    ImGui::TextWrapped("%s", sDone.c_str());
  }
}

// The Start menu's forms (port/include/port/pause_forms.h): the running game's card's backups,
// and its save copied to the other releases' cards
std::vector<std::string>& formBackups() {
  static std::vector<std::string> list;
  return list;
}

int backupRows(PortPauseRow* out, int max) {
  std::vector<std::string>& list = formBackups();
  const char release = PORT_GAME_ID[3];
  list = glob(backupDir(release), "*.gci");
  std::reverse(list.begin(), list.end()); // newest first
  int n = 0;
  out[n++] = PortPauseRow{"Restore a backup", nullptr, {}, {}, nullptr, -1, PORT_PAUSE_ROW_HEADING};
  if (list.empty()) {
    out[n++] = PortPauseRow{"No backups yet", "One is kept each time the game saves.", {}, {}, nullptr, -1,
                            PORT_PAUSE_ROW_DIM};
    return n;
  }
  for (size_t i = 0; i < list.size() && n < max; i++) {
    PortPauseRow r{nullptr, "The game starts again to load it; the save as it is now is kept as a backup.", {}, {},
                   "Restore", static_cast<int>(i), PORT_PAUSE_ROW_CONFIRM};
    std::snprintf(r.text, sizeof(r.text), "%s", dateOf(list[i]).c_str());
    if (!portRestartSupported()) {
      r.flags = PORT_PAUSE_ROW_DIM;
    }
    out[n++] = r;
  }
  return n;
}

const char* backupAct(int id, int dir) {
  std::vector<std::string>& list = formBackups();
  if (dir != 0 || id < 0 || id >= static_cast<int>(list.size())) {
    return id < 0 ? "One is kept each time the game saves." : nullptr;
  }
  if (!portRestartSupported()) {
    return "Restore saves from the launcher, before starting.";
  }
  if (portRestartWaiting()) {
    return "Restarting when the game has finished saving...";
  }
  sChange = CardChange{PORT_GAME_ID[3], list[id], {}, {}, {}, {}, 0};
  portRestartRequestWith(0, [] { return restore(sChange.release, sChange.backup) ? 1 : 0; });
  return "Restarting when the game has finished saving...";
}

int copyRows(PortPauseRow* out, int max) {
  int n = 0;
  out[n++] = PortPauseRow{"Copy a save to another release", nullptr, {}, {}, nullptr, -1, PORT_PAUSE_ROW_HEADING};
  for (int i = 0; i < 3 && n < max; i++) {
    if (kReleases[i] == PORT_GAME_ID[3]) {
      continue;
    }
    char toName[64];
    portSaveFileName(kReleases[i], toName, sizeof(toName));
    const bool replaces = isFile(cardDir(kReleases[i]) + "/" + toName);
    out[n++] = PortPauseRow{kReleaseNames[i],
                            replaces ? "This game's save copied there, in place of the save it has; a backup of that "
                                       "one is kept."
                                     : "This game's save copied there.",
                            {}, {}, "Copy", i, PORT_PAUSE_ROW_CONFIRM};
  }
  return n;
}

const char* copyAct(int id, int dir) {
  if (dir != 0 || id < 0 || id >= 3) {
    return nullptr;
  }
  const char from = PORT_GAME_ID[3], to = kReleases[id];
  char fromName[64], toName[64];
  portSaveFileName(from, fromName, sizeof(fromName));
  portSaveFileName(to, toName, sizeof(toName));
  const std::string src = cardDir(from) + "/" + fromName, dst = cardDir(to) + "/" + toName;
  if (!isFile(src)) {
    return "That card has no save of this game.";
  }
  std::vector<uint8_t> in = readAll(src), out(in.size());
  const int slots = in.empty() ? -1 : portSaveConvert(in.data(), in.size(), to, out.data());
  if (slots < 0) {
    return "That file isn't a save of this game.";
  }
  static std::string sLeftOut; // (the form keeps the pointer; translated already)
  sLeftOut = leftOut(in);
  if (slots == 0) {
    return sLeftOut.empty() ? "The memory card has no save file yet: start a game and save once first." : sLeftOut.c_str();
  }
  return writeSave(to, toName, dst, out, slots, kReleaseNames[id])
             ? (sLeftOut.empty() ? "Copied." : sLeftOut.c_str()) : "The save couldn't be written there.";
}

const PortPauseForm kBackupForm = {"Saves", "Restore a backup", backupRows, backupAct, PORT_PAUSE_FORM_OWN};
const PortPauseForm kCopyForm = {"Saves", "Copy a save to another release", copyRows, copyAct, PORT_PAUSE_FORM_OWN};

struct SavesSettings {
  SavesSettings() {
    sKeep = portSettingsDeclare("save_backups", 5, 0, 20);
    gPortCardWillWrite = willWrite;
    portSettingsAddSlider("Saves", "Backups kept", "How many dated copies of each save file to keep, one made each time you save; past that, the "
                          "oldest goes. 0: none.",
                          0, "save_backups", 0, 20, "%d", "backup restore gci memory card");
    portSettingsAddSection("Saves", "Restore a backup",
                           "Puts one of a file's dated backups back in its place (the file as it is now becomes a "
                           "backup too, so this can be undone).",
                           0, backupsSection, "backup restore undo gci memory card");
    portSettingsAddSection("Saves", "Copy a save to another release",
                           "Copies a save file to the Japanese, American or European game's memory card, so you can "
                           "go on with it there.",
                           0, copySection, "convert transfer japan jp us eu pal region gci memory card");
    portSettingsAddSection("Saves", "A copy for Dolphin or a GameCube",
                           "Writes a save file as a .gci the original game can load, in Dolphin or on a GameCube; "
                           "what only Paper Cut has is left out.",
                           0, dolphinSection,
                           "dolphin gamecube export gci badges dishes sell memory card");
    portPauseAddForm(&kBackupForm);
    portPauseAddForm(&kCopyForm);
  }
} sSaves;

} // namespace

std::string portSavesCardDir(char release) { return cardDir(release); }

bool portSavesWriteFile(char release, const std::string& name, const std::vector<uint8_t>& bytes, std::string& why) {
  // only this release's own save file, at the game's size (a damaged or made-up file would become the
  // card's: its .raw export copies the card's blocks, and the game reads it)
  char expected[64];
  portSaveFileName(release, expected, sizeof(expected));
  if (name != expected || portSaveRelease(bytes.data(), bytes.size()) != release) {
    why = portTr("that isn't a save file of this game.");
    return false;
  }
  const std::string dst = cardDir(release) + "/" + name;
  SDL_CreateDirectory(cardDir(release).c_str());
  if (!backUp(release, name)) {
    why = std::string(portTr(kNoBackup)) + SDL_GetError();
    return false;
  }
  if (release == PORT_GAME_ID[3]) {
    portSharedStorageCardChanging();
  }
  if (portfile::writeAll(dst, bytes.data(), bytes.size())) { // (the close checked too: file_util.h)
    return true;
  }
  why = SDL_GetError();
  return false;
}

// --- The file select's backups (port/src/aurora/file_backups_aurora.c) ---

// The running release's card backups' names, newest first (up to max)
extern "C" int portSavesBackupNames(char (*out)[96], int max) {
  const std::vector<std::string> list = backupsOf(PORT_GAME_ID[3]);
  int n = 0;
  for (size_t i = list.size(); i-- > 0 && n < max;) {
    if (list[i].size() < sizeof(out[0])) {
      std::snprintf(out[n++], sizeof(out[0]), "%s", list[i].c_str());
    }
  }
  return n;
}

// A backup's date ("2026-11-12 18:04:33"), as its name has it
extern "C" void portSavesBackupDate(const char* name, char* out, int size) {
  std::snprintf(out, static_cast<size_t>(size), "%s", dateOf(name).c_str());
}

// File slot's save in backup name (its card's first copy that is a save, else its second): 1 with image
// (PORT_CARD_SLOT_SIZE bytes) filled
extern "C" int portSavesBackupSlot(const char* name, int slot, uint8_t* image) {
  const std::vector<uint8_t> bytes = readAll(backupDir(PORT_GAME_ID[3]) + "/" + name);
  constexpr size_t kHeader = 0x40; // (the .gci's directory entry, then the card file)
  for (int copy = 0; copy < 2 && slot >= 0 && slot < 4; copy++) {
    const size_t at = kHeader + PORT_CARD_META_SIZE + static_cast<size_t>(slot + copy * 4) * PORT_CARD_SLOT_SIZE;
    if (bytes.size() < at + PORT_CARD_SLOT_SIZE) {
      return 0;
    }
    PortSaveInfo info;
    if (portSaveImageInfo(bytes.data() + at, &info)) {
      std::memcpy(image, bytes.data() + at, PORT_CARD_SLOT_SIZE);
      return 1;
    }
  }
  return 0;
}

// The running game's card backed up now (before a restore over one of its files); 0 when it couldn't be
extern "C" int portSavesBackUpNow(void) {
  char name[64];
  portSaveFileName(PORT_GAME_ID[3], name, sizeof(name));
  return backUp(PORT_GAME_ID[3], name) ? 1 : 0;
}

namespace {

// a card file no save can be read from: not the game's size or code, or a file on it damaged and none there
bool cardLost(const std::vector<uint8_t>& gci, char release) {
  if (portSaveRelease(gci.data(), gci.size()) != release) {
    return true;
  }
  bool damaged = false;
  for (int k = 0; k < 4; k++) {
    const int kind = portSaveFileKind(gci.data(), gci.size(), k);
    if (kind == PORT_SAVE_FILE_THERE) {
      return false;
    }
    damaged = damaged || kind == PORT_SAVE_FILE_DAMAGED;
  }
  return damaged;
}

bool cardHasSave(const std::vector<uint8_t>& gci, char release) {
  if (portSaveRelease(gci.data(), gci.size()) != release) {
    return false;
  }
  for (int k = 0; k < 4; k++) {
    if (portSaveFileKind(gci.data(), gci.size(), k) == PORT_SAVE_FILE_THERE) {
      return true;
    }
  }
  return false;
}

} // namespace

// (port/include/port/file_backups.h)
extern "C" void portSavesMend(void) {
  for (const char release : kReleases) {
    char name[64];
    portSaveFileName(release, name, sizeof(name));
    const std::string path = cardDir(release) + "/" + name;
    SDL_PathInfo info;
    if (!SDL_GetPathInfo(path.c_str(), &info) || info.type != SDL_PATHTYPE_FILE) {
      continue;
    }
    const std::vector<uint8_t> bytes = readAll(path);
    if (bytes.size() != info.size || !cardLost(bytes, release)) {
      continue; // (one that couldn't be read just now is never judged by that)
    }
    std::vector<uint8_t> good;
    std::string from;
    const std::vector<std::string> list = backupsOf(release);
    for (size_t i = list.size(); i-- > 0 && good.empty();) {
      // (this save file's own; one of another device's, save sync's, is for the player to choose)
      if (list[i].compare(0, stem(name).size() + 1, stem(name) + " ") == 0 && !ofSync(list[i])) {
        std::vector<uint8_t> b = readAll(backupDir(release) + "/" + list[i]);
        if (cardHasSave(b, release)) {
          good = std::move(b);
          from = list[i];
        }
      }
    }
    if (good.empty() && portSaveRelease(bytes.data(), bytes.size()) == release) {
      continue; // (nothing to put back, and the game reads the card: its file select says which files are damaged)
    }
    SDL_DateTime dt;
    SDL_TimeToDateTime(info.modify_time, &dt, true);
    char date[40];
    std::snprintf(date, sizeof(date), "%04d-%02d-%02d %02d.%02d.%02d", dt.year, dt.month, dt.day, dt.hour, dt.minute,
                  dt.second);
    const std::string root = std::string(portSettingsUserPath()) + "/Kept saves", dir = root + "/" + regionDir(release);
    const std::string aside = dir + "/" + date + " damaged.gci";
    SDL_CreateDirectory(root.c_str());
    SDL_CreateDirectory(dir.c_str());
    if (!SDL_RenamePath(path.c_str(), aside.c_str())) {
      std::printf("[saves] mend: %s is damaged and couldn't be moved aside: %s\n", name, SDL_GetError());
      continue;
    }
    if (good.empty()) {
      std::printf("[saves] mend: %s is damaged (%d bytes), no backup: moved to %s\n", name,
                  static_cast<int>(bytes.size()), aside.c_str());
      portMemGuardSay("Your save file was damaged and there was no backup. It is kept in Kept saves.");
    } else if (portfile::writeAll(path, good.data(), good.size())) {
      std::printf("[saves] mend: %s was damaged (%d bytes): put back from %s\n", name, static_cast<int>(bytes.size()),
                  from.c_str());
      portMemGuardSay("Your save file was damaged. Its newest backup was put back.");
    } else {
      std::printf("[saves] mend: %s: the backup couldn't be written: %s\n", name, SDL_GetError());
      SDL_RenamePath(aside.c_str(), path.c_str());
    }
    std::fflush(stdout);
  }
}

// (port/include/port/file_backups.h)
extern "C" int portSavesKeepCopy(const char* why) {
  char name[64], date[40], resume[1024];
  SDL_Time now = 0;
  SDL_DateTime dt;
  SDL_GetCurrentTime(&now);
  SDL_TimeToDateTime(now, &dt, true);
  std::snprintf(date, sizeof(date), "%04d-%02d-%02d %02d.%02d.%02d", dt.year, dt.month, dt.day, dt.hour, dt.minute,
                dt.second);
  const std::string root = std::string(portSettingsUserPath()) + "/Kept saves", dir = root + "/" + regionDir(PORT_GAME_ID[3]);
  const std::string to = dir + "/" + date + " " + why;
  portSaveFileName(PORT_GAME_ID[3], name, sizeof(name));
  portResumePath(resume, sizeof(resume), PORT_GAME_ID, 0);
  SDL_CreateDirectory(root.c_str());
  SDL_CreateDirectory(dir.c_str());
  std::string made;
  for (const auto& [from, end] : {std::pair<std::string, const char*>{cardDir(PORT_GAME_ID[3]) + "/" + name, ".gci"},
                                  std::pair<std::string, const char*>{resume, " (Continue).gci"}}) {
    if (!isFile(from)) {
      continue;
    }
    if (!portfile::copyWhole(from, to + end)) {
      std::fprintf(stderr, "saves: no copy of %s: %s\n", from.c_str(), SDL_GetError());
      if (!made.empty()) {
        SDL_RemovePath(made.c_str()); // (asked for again until both are there: each try left another)
      }
      return 0;
    }
    made = to + end;
    std::printf("[saves] kept: %s\n", made.c_str());
  }
  std::fflush(stdout);
  return made.empty() ? 0 : 1;
}

bool portSavesWriteWithRecords(char release, const std::string& name, const std::vector<uint8_t>& bytes,
                               const portrec::Pack* came, int taken, std::string& why, bool later) {
  const std::string path = cardDir(release) + "/" + name, arriving = portrec::arrivingPath(release);
  char expected[64];
  portSaveFileName(release, expected, sizeof(expected));
  if (name != expected || portSaveRelease(bytes.data(), bytes.size()) != release) {
    why = portTr("that isn't a save file of this game."); // (before anything is written for it)
    return false;
  }
  const std::vector<uint8_t> now = readAll(path);
  portrec::Pack before;
  if (isFile(path)) {
    // the records here as they are, beside the dated backup of the card they are of
    before = portrec::gather(release, now, false);
    const std::vector<uint8_t> text = portrec::write(before);
    std::string made;
    if (now.empty() || !backUp(release, name, {}, &made) ||
        (portrec::any(before) && !portfile::writeAll(recordsBeside(made), text.data(), text.size()))) {
      why = std::string(portTr(kNoBackup)) + SDL_GetError();
      return false;
    }
  }
  // which files the card gets, what came with each, and the save each one is put in place of
  portrec::Pack pack, waits;
  pack.release = release;
  bool known = false;
  const std::string old = portfile::readKeptSoon(arriving, known); // (one brought in before, for a release not started since)
  if (!known) {
    why = "another program holds " + arriving;
    return false;
  }
  const bool waiting = portrec::read(reinterpret_cast<const uint8_t*>(old.data()), old.size(), waits, true);
  for (int k = 0; k < 4; k++) {
    if ((taken & (1 << k)) != 0) {
      portrec::File f = portrec::match(bytes, k, came);
      PortSaveInfo info;
      const portrec::File here = portrec::match(now, k, nullptr);
      f.was = here.id;
      f.wasImage = here.image;
      f.wasName = portrec::cardSave(now, k, &info) != nullptr ? info.name : "";
      for (const portrec::File& w : waits.files) {
        if (waiting && w.slot == k) { // (what its slot has is still the one's before that)
          f.was = w.was;
          f.wasName = w.wasName;
          f.wasImage = w.wasImage;
        }
      }
      pack.files.push_back(std::move(f));
    } else if (waiting) {
      for (const portrec::File& w : waits.files) {
        if (w.slot == k) {
          pack.files.push_back(w);
        }
      }
    }
  }
  const std::vector<uint8_t> text = portrec::write(pack);
  SDL_CreateDirectory(arriving.substr(0, arriving.find_last_of('/')).c_str());
  if (!portfile::writeAll(arriving + ".new", text.data(), text.size())) {
    why = SDL_GetError();
    return false;
  }
  if (!portSavesWriteFile(release, name, bytes, why)) {
    SDL_RemovePath((arriving + ".new").c_str());
    return false;
  }
  SDL_RenamePath((arriving + ".new").c_str(), arriving.c_str()); // (else as that release starts: save_files.cpp)
  std::printf("[saves] %s written with %s records\n", name.c_str(), portrec::any(pack) ? "its files'" : "no");
  std::fflush(stdout);
  if (release == PORT_GAME_ID[3] && !later) {
    portSaveRecordsArrived();
  }
  return true;
}
