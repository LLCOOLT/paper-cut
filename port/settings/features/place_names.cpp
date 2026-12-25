// Place names (Remake tab, Scenes and text; port/include/port/place_names.h, GitHub #84): the area name banner on
// every area entry, as the remake shows it, and the remake's names for the places it renames (Remake rules).
#include "../hd/remake_tex.h"
#include "../hd/remake_ui.h" // uiName: the remake's names are keys here (port/remake_names.h)
#include "port/place_names.h"
#include "port/remake_icons.h"
#include "port/remake_layout.h"
#include "port/remake_music.h"
#include "port/remake_telop.h"
#include "port/remake_toggle.h"
#include "port/settings.h"

#include <cstdio>
#include <vector>

// the remake's small sign's picture in its layout's file (a key: port/remake_names.h)
static const char* const kSignTexture = "#hca9d16a7dd58a6c2";

// The place sign as picked: never picked, it goes with the remake's menus (the sign's, else off; the GameCube look
// held: off). The settings row shows the same.
static int signChoice(bool inGame) {
  const int c = portAreaBannerChoice();
  if (c != PORT_PLACE_ENTRY_AUTO) {
    return c;
  }
  const bool menus = inGame ? portRemakeUiChosen() != 0 : portRemakeUiWanted() != 0;
  return menus && !portRemakeLookHeld() ? PORT_PLACE_ENTRY_SIGN : PORT_PLACE_ENTRY_OFF;
}

extern "C" int portPlaceSignChoice(void) {
  return signChoice(true);
}

// The remake's small place sign's picture, from the player's own files (in memory only): read once
extern "C" const unsigned char* portPlaceSignPicture(int* w, int* h) {
  static hd::Image sImage;
  static int sState; // 0 not read, 1 read, -1 none
  if (sState == 0) {
    if (portRemakeLayoutNamesPending()) {
      return nullptr; // (asked again once the names are known)
    }
    sState = -1;
    const std::string rel = rtex::uiName("ui/cmn/#h2f78571e3469f9f8.bfres.zst");
    const std::string want = rtex::uiName(kSignTexture);
    char path[1400];
    std::vector<uint8_t> data;
    if (portRemakeFolderFile(rel.c_str(), path, sizeof(path)) && rtex::readFile(path, data)) {
      for (size_t at : rtex::findBntx(data.data(), data.size())) {
        rtex::Bntx b;
        std::string err;
        if (!rtex::parseBntx(data.data() + at, data.size() - at, b, err)) {
          continue;
        }
        for (const auto& t : b.textures) {
          if (t.name == want && rtex::decodeTexture(b, t, sImage, err)) {
            sState = 1;
          }
        }
      }
    }
    std::printf("[place] sign picture: %s\n", sState == 1 ? "read" : "none (the small window)");
    std::fflush(stdout);
  }
  if (sState != 1) {
    return nullptr;
  }
  *w = sImage.w;
  *h = sImage.h;
  return sImage.px.data();
}

namespace {

int rowGet() {
  return signChoice(false);
}

void rowSet(int v) {
  if (int* value = portSettingsFind("area_banner_every")) {
    *value = v;
  }
}

const bool sAdded = [] {
  (void)portAreaBannerChoice(); // (declared: port/src/common/place_names_pc.c)
  (void)portRemakePlaceNames();
  static const char* const kEntry[] = {"Off", "Banner", "Small sign"};
  portSettingsAddChoiceOf("Enhancements", "Place name on every area entry",
                          "The area's name each time you walk into one, not only the first: the big banner, or a "
                          "small sign at the edge, as in the remake.",
                          0, "area_banner_entry", rowGet, rowSet, kEntry, 3,
                          "area name banner small sign place location entry every time remake telop");
  // (Display > HUD and pop-ups: the game's own banner, also for the places it gives none, Discord #support 0.7.1)
  (void)portAreaBannerMore();
  portSettingsAddToggle("Interface", "More place banners",
                        "Places with no name banner of their own get one the first time you walk in: the sewers, "
                        "the Pit of 100 Trials, the Excess Express, Flurrie's House and more, and Paper Cut's own "
                        "rooms.",
                        0, "area_banner_more",
                        "area name banner place location first visit pit sewers express trophy room telop more");
  // (Remake rules > Scenes and text: the places the remake renamed, by its own text; remake_rules_merge.cpp)
  portSettingsAddToggle("Enhancements", "Remake place names",
                        "The Rogueport Sewers are called Rogueport Underground, as in the remake. With your own remake "
                        "linked, every place it renamed goes by its name.",
                        0, "remake_place_names", "remake place names rename underground sewers journal map banner");
  return true;
}();

} // namespace
