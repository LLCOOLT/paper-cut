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

// "Play in that file" on the library's i-th save (as the page lists them), and "Add the card's saves"
extern "C" int sc_library_put(int i, int file) {
  adoptAll();
  readList();
  if (i < 0 || i >= static_cast<int>(sEntries.size())) {
    return 0;
  }
  const std::string id = sEntries[static_cast<size_t>(i)].id;
  return place(id, file) ? 1 : 0;
}
