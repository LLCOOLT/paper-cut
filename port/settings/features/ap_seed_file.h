// Archipelago's seed file (.apttyd) chosen in the game (docs/ARCHIPELAGO.md): the system's own file picker (a
// phone's or tablet's too), the file copied into the user folder, checked with the seed loader's own reader (the
// zip reader and the JSON parser, port/archipelago/ttyd_ap.cpp's loadSeed), and named as the next start's seed.
// The Start menu's Archipelago page (archipelago_page.cpp) and the settings page's Archipelago tab both use it.
#pragma once

#include <string>
#include <utility>
#include <vector>

namespace port_ap_seed {

// what a seed file holds, as the page shows it
struct Summary {
  bool ok = false;
  std::string seedName, playerName; // (made safe to show: no tag marks or control letters)
  int slot = 0;
  int places = 0;
  // each option the file sets: the apworld's own name ("Full Run Bar"), its value ("On" and "Off" in English:
  // portTr them where shown; a choice's name, a number, a text)
  std::vector<std::pair<std::string, std::string>> options;
};

// The picker (or $TTYD_AP_SEED_PICK: paths, ';' between them, each pick taking the next, for tests)
void pick();
// on the page's thread, each frame it is shown: a pick's answer put in place
void work();
// a picker or a copy running now
bool busy();
// the last pick's outcome: "" none, else English (portTr it); error: it was refused or failed
const std::string& outcome();
bool outcomeIsError();
// the picker's own error, already in the menu language ("" none)
const std::string& outcomeDetail();
// a new seed was put in place this run (counts up): the page fills the slot from it
int loads();
// the seed chosen for the next start (portApSeedPath), read once per path
const Summary& chosen();
// the seed file named as a seed path (archipelago.json's, relative to the user folder when it was copied in)
std::string resolve(const std::string& seed);
// no seed for the next start (and the outcome cleared)
void clear();

} // namespace port_ap_seed
