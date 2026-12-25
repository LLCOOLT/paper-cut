// Texture packs by game (port/settings/features/texpack_games.cpp): TTYD's and each linked game's (Paper Mario,
// Super Paper Mario, Sticker Star). Mods > Browse's Texture packs list (mods_browse.cpp) lists GameBanana's packs for
// TTYD and for each game the player has linked; Installed shows the linked games' packs with their switches; the
// Downloads pickup (mods_pickup.cpp) puts a linked game's pack in that game's folder.
//
// Where a linked game's packs go: <user>/textures/<folder>/<pack> (a folder or a .zip), folder pm64, spm or ss
// (kTexGames below: the one place the names are). Which are off: <user>/texture_packs_<folder>.txt, one pack's
// folder or zip name a line, '#' a comment (texture_packs.txt's format). The packs are drawn by the linked games'
// texture loader (the linkedtex work), which reads the same folder and file. TTYD's packs stay as they were: a mod
// of their own (Installed's list) or the textures folder's (the Texture pack list).
//
// Nothing is downloaded here: the packs are the player's own files, copied in from Downloads or a drop.
// Tests: $TTYD_TEXBROWSE_LINKED=pm64,spm,ss counts those games as linked (only with a test listing,
// $TTYD_MODBROWSE_API: never in play). Logs "[texgames] ...".
#pragma once

#include <string>
#include <vector>

namespace texgames {

struct Game {
  const char* key;    // "ttyd", "pm64", "spm", "ss"
  const char* name;   // as shown (through portTr): "TTYD", "Paper Mario"...
  int gamebanana;     // GameBanana's game id
  const char* folder; // under <user>/textures ("" TTYD: the textures folder itself)
};
constexpr int kCount = 4;
extern const Game kTexGames[kCount]; // 0 TTYD, then the linked games

// The game is TTYD (0, always) or a game the player has linked (and its feature on)
bool linked(int game);
// by key ("pm64"...), -1 none
int byKey(const std::string& key);
// <user>/textures/<folder> (made when asked)
std::string dir(int game, bool make = false);

// A GameBanana listing's entry is a texture pack: its category's (Textures, Texture Packs, Skins, Retextures) or
// "texture" in its name
bool isTexturePack(const std::string& category, const std::string& name);

// What a folder, .zip or .7z names itself for: a Dolphin pack's R8P... folder (Super Paper Mario), an N64 pack's
// "PAPER MARIO" folder or PAPER MARIO#... files (Paper Mario); 0 nothing said (TTYD, or not known)
int guess(const std::string& path);

// The linked games' packs, as Installed shows them: each switch flips its line in the off file, the textures
// read again. Drawn only when there is one.
void drawInstalled(bool inLauncher, float scale);
// how many packs the linked games have installed (tests, the Installed list's "nothing yet")
int installedCount();

} // namespace texgames
