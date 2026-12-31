// The Saves tab's whole backups (port/settings/features/save_manager.cpp), whole, with its page's buttons callable.
#include "port/settings/features/save_manager.cpp"

bool gPortLauncherShown = true; // (settings_ui.cpp)

// "Back up all saves now", and the newest of the player's own put back
extern "C" int sc_backup_all(void) { return backUpAll(); }
extern "C" int sc_restore_all(void) {
  int count = 0;
  char** names = SDL_GlobDirectory(allDir().c_str(), "All *", 0, &count);
  sRestoreFrom.clear();
  for (int i = 0; names != nullptr && i < count; i++) {
    if (sRestoreFrom < names[i] && !isFile(allDir() + "/" + names[i] + "/" + kBeforeRestore)) {
      sRestoreFrom = names[i];
    }
  }
  SDL_free(names);
  return !sRestoreFrom.empty() && restoreAll();
}
