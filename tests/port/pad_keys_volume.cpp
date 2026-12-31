// pad_keys_test's mixer: the Audio tab's rows (port/settings/features/volume.cpp, the file itself) over settings kept here.
#include "../../port/settings/features/volume.cpp"

#include <cstdarg>
#include <cstring>

int gMasterMute, gMusicMute;
static int sMusicVolume = 80;
static int sOther = 80, sOtherMute;
void mixerRows() { mixerSection(1); }

extern "C" {
PortSettings* portSettings(void) {
  static PortSettings s;
  s.volume = s.volume == 0 ? 80 : s.volume;
  return &s;
}
int* portSettingsDeclare(const char* key, int, int, int) {
  return std::strcmp(key, "mute") == 0           ? &gMasterMute
         : std::strcmp(key, "music_mute") == 0   ? &gMusicMute
         : std::strcmp(key, "music_volume") == 0 ? &sMusicVolume
         : std::strstr(key, "_mute") != nullptr  ? &sOtherMute
                                                 : &sOther;
}
int* portSettingsFind(const char* key) { return portSettingsDeclare(key, 0, 0, 1); }
void portSettingsApply(void) {}
void portSettingsSave(void) {}
void portUiAddPoster(void (*)(void)) {}
void portPauseAddForm(const PortPauseForm*) {}
void portBindingsSetHandler(int, int (*)(int, int)) {}
const char* portTrf(const char* english, ...) {
  static char text[256];
  va_list args;
  va_start(args, english);
  std::vsnprintf(text, sizeof(text), english, args);
  va_end(args);
  return text;
}
}
