// More soundtracks (Audio tab, the Soundtrack page): another Paper Mario's music from the player's own files,
// port/src/common/more_music_pc.c, port/include/port/more_music.h.
#include "port/labs.h"
#include "port/more_music.h"
#include "port/offscreen.h"
#include "port/settings.h"
#include "port/tr.h"
#include "../settings_ui.h"

#include <imgui.h>

#include <string>

namespace {

constexpr const char* kGames[] = {"Off", "Color Splash", "The Origami King", "Sticker Star"};

std::string sMessage; // (the folder couldn't be opened: its path)

// the full page, under the row: the picked game's folder, how many of its files were found, and a way to it
void below(int inGame) {
  (void)inGame;
  const char* folder = portMoreMusicFolder(); // (made, its tracks.txt written, the first time it is picked)
  if (folder == nullptr) {
    sMessage.clear();
    return;
  }
  const int n = portMoreMusicFileCount();
  if (n == 0) {
    portui::hint(portTrf("No music files in %s yet: put the files you extracted from your own copy there. They "
                         "play from the next track; until then the game's own music plays.",
                         folder));
  } else {
    portui::hint(portTrf("%d music files found in %s.", n, folder));
  }
#if !defined(__ANDROID__) && !(defined(__APPLE__) && TARGET_OS_IPHONE)
  if (portui::button(portTrLabel("Open the folder##moremusic"), true)) {
    sMessage.clear();
    if (!portOpenFolder(folder)) {
      char why[1200];
      sMessage = portOpenError(why, sizeof(why), folder, true);
    }
  }
#endif
  if (!sMessage.empty()) {
    ImGui::TextWrapped("%s", sMessage.c_str());
  }
}

const bool sAdded = [] {
  // Sticker Star stashed (port/include/port/labs.h PORT_STICKER_STAR): its choice isn't offered, nor named
  if (portLabStashed("ss_link")) {
    portSettingsDeclare("more_music", 0, 0, 2);
    portSettingsAddChoice("Audio", "Other soundtracks",
                          "Another Paper Mario's music in place of this one's, from files you extract from your own "
                          "copy into the music folder's color_splash or origami_king folder. Its tracks.txt pairs a "
                          "track with a file; the rest pick by kind.",
                          0, "more_music", kGames, 3,
                          "color splash origami king soundtrack music bfstm bwav extracted wii u switch other games");
    portSettingsSetBelow("more_music", below);
    return true;
  }
  portSettingsDeclare("more_music", 0, 0, 3);
  portSettingsAddChoice("Audio", "Other soundtracks",
                        "Another Paper Mario's music in place of this one's, from files you extract from your own "
                        "copy into the music folder's color_splash, origami_king or sticker_star folder. Its "
                        "tracks.txt pairs a track with a file; the rest pick by kind.",
                        0, "more_music", kGames, 4,
                        "color splash origami king sticker star soundtrack music bfstm bcstm bwav extracted wii u "
                        "3ds switch other games");
  portSettingsSetBelow("more_music", below);
  return true;
}();

} // namespace
