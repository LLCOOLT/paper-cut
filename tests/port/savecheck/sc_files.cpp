// The Save files library (port/settings/features/save_files.cpp), whole, with its page's buttons callable.
#include "port/settings/features/save_files.cpp"

// The runs of A_OWN_RUN: the randomizer this start plays, and whether the game can start itself again (sc_game.c)
static std::string sRunNow;
static bool sRunSet;
std::string portRandoRunText(bool* booted) {
  *booted = true;
  return sRunSet ? sRunNow : isFile("U/sc_switch") ? "C" : "";
}
std::string portRandoPermalinkOf(const std::string& text) { return text; }
bool portRandoFileRun(const std::string& link) {
  sRunSet = true;
  sRunNow = link == "-" ? std::string() : link;
  return true;
}

// 1: the file in play has a run of its own and this start is another's, on a computer (which starts again for it; on a
// phone he is asked to open the app again, and may play on)
extern "C" int portRestartSupported(void);
extern "C" int sc_other_run(int slot) {
  const char* text = portCardSlotExtra(slot);
  const std::string own = lineOf(text != nullptr ? text : "", "run.rando");
  bool booted = false;
  const std::string now = portRandoRunText(&booted);
  return portRestartSupported() && !own.empty() && own != (now.empty() ? std::string("-") : now);
}

// The step for an older release's file (upgradeFile): the newest of the Remake rules, on once the file has had it
static int* sNewRule = portSettingsDeclare(kRemakeKeys[kRemakeCount - 1], 0, 0, 1);
bool portRemakeRulesAddNew() {
  if (*sNewRule) {
    return false;
  }
  *sNewRule = 1;
  return true;
}
extern "C" int sc_new_rule(void) { return *sNewRule; }

// "Play in that file" on the library's i-th save (as the page lists them), and "Add the card's saves"
extern "C" int sc_library_add(void) { return adoptAll(); }
extern "C" int sc_library_put(int i, int file) {
  adoptAll();
  readList();
  if (i < 0 || i >= static_cast<int>(sEntries.size())) {
    return 0;
  }
  const std::string id = sEntries[static_cast<size_t>(i)].id;
  return place(id, file) ? 1 : 0;
}
