// Settings presets (General > Settings presets): this player's setup as a code
// to share (copied, pasted) or a file (saved, opened), and someone else's put
// in place. A preset holds the settings that differ from the defaults among
// those that change the game: gameplay, challenges, accessibility, cosmetics,
// mirror mode... not this device's own (its window and graphics, its keys and
// controllers, its paths, online and sync). Putting one in place first puts
// those settings back to their defaults, so the result is the sharer's setup.
//
//   PCSET1:<base64url of "key=value;key=value...">, its first pair a check that all of it is there (code_seal.h)
//
// The settings a code changes are kept as they were (setup_before.txt): "Put mine back".
#include "port/settings.h"
#include "../settings_ui.h"
#include "port/code_seal.h"
#include "port/labs.h"
#include "port/offscreen.h"
#include "port/pause_forms.h"
#include "port/statesync.h"
#include "port/tr.h"
#include "../code_cards.h"
#include "../device_keys.h"
#include "../file_util.h"
#include "../file_export.h"

#include <SDL3/SDL.h>
#include <imgui.h>

#include <atomic>
#include <cstdio>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <vector>

extern "C" void portConsoleAccurateForget(void); // console_accurate.cpp
extern "C" int portConsoleAccurateKeptEach(void (*each)(const char* key, const char* value, void* to), void* to);

namespace {

constexpr const char* kPrefix = "PCSET1:";

// This player's own beside device_keys.h's (key prefixes; not there: a replay's settings leave out what that list has,
// and it needs these, which change play or the frames). Never in a preset, never changed by one: what the page promises
// stays, and what can't be had back.
constexpr const char* kOwn[] = {
    "skip_intro", "pal_50hz",
    "badge_maker_", // the badges of their own: saves hold them by slot, and with the effects gone they are empty
    "menu_confirm_pad", "menu_back_pad", "menu_swap_confirm", "menu_mouse", "touchpad_scroll", "wheel_on_l", // controls
    "translation", "text_language", "second_text", // the languages they read
    "rt_lighting", "bloom", "remaster_", "remake_quality", "remake_auto_", "texture_pack", "stereo_", "p2_window",
    "handheld_preset", "hd_lost", "hd_pace_", "audio_48k", // the picture and sound this device can do
    "autosave", "crash_", "save_before_sleep", "settings_per_file", // what keeps their play
    "obs_overlay", "mods_watch_downloads", "community_goal", "lua_dev", "dev_view", // what this computer opens or sends
    // upgrade steps and notices done once: back at 0, the step would run again over what was chosen since
    "field_text_071", "pm64_boss_music_071", "pixls_told", "spm_playas_told", "remake_part_said", "remake_room_said",
    "remake_phone_tip", "install_expiry_told", "first_run_again",
};

bool device(const std::string& key) {
  for (const char* p : kOwn) {
    if (key.compare(0, std::strlen(p), p) == 0) {
      return true;
    }
  }
  return portdevice::owns(key);
}

// a setting a code holds: one of the game's
bool inCodes(const std::string& key) {
  int def = 0;
  return !device(key) && portSettingsDefault(key.c_str(), &def) != 0;
}

// the player's own value of a setting. In a friend's room its host's rules are in place: his is for once he has left it
void ownSet(const std::string& key, const std::string& value) {
  if (!portStateSyncRuleSetOwn(key.c_str(), std::atoi(value.c_str()))) {
    portSettingsSetKey(key.c_str(), value.c_str());
  }
}

// the player's settings as settings.txt is to have them now: key -> value. Not read from the file: one that couldn't be
// written has the ones from before, and one that couldn't be read had none. False: not known now. held: settings.txt is
// left alone for now, a replay or a shared battle has its own in place (portSettingsText)
bool current(std::map<std::string, std::string>& out, bool& held) {
  out.clear();
  portSettingsSave();
  int is = 0;
  char* text = portSettingsText(&is);
  held = is != 0;
  if (text == nullptr) {
    return false;
  }
  const std::string all = text;
  SDL_free(text);
  size_t at = 0;
  while (at < all.size()) {
    size_t end = all.find('\n', at);
    if (end == std::string::npos) {
      end = all.size();
    }
    const std::string line = all.substr(at, end - at);
    at = end + 1;
    const size_t eq = line.find('=');
    if (eq != std::string::npos) {
      out[line.substr(0, eq)] = line.substr(eq + 1);
    }
  }
  return true;
}

// --- base64url, no padding ---
constexpr char kB64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";

std::string encode(const std::string& in) {
  std::string out;
  unsigned v = 0;
  int bits = 0;
  for (unsigned char c : in) {
    v = (v << 8) | c;
    bits += 8;
    while (bits >= 6) {
      out += kB64[(v >> (bits - 6)) & 63];
      bits -= 6;
    }
  }
  if (bits > 0) {
    out += kB64[(v << (6 - bits)) & 63];
  }
  return out;
}

bool decode(const std::string& in, std::string& out) {
  unsigned v = 0;
  int bits = 0;
  out.clear();
  for (char c : in) {
    const char* at = std::strchr(kB64, c);
    if (at == nullptr || c == '\0') {
      return false;
    }
    v = (v << 6) | unsigned(at - kB64);
    bits += 6;
    if (bits >= 8) {
      out += char((v >> (bits - 8)) & 0xFF);
      bits -= 8;
    }
  }
  return true;
}

// this player's preset: the game's settings that differ from their defaults. "" when they aren't known now (an empty
// setup is a code too: every setting at its default)
std::string makeCode() {
  std::string body;
  std::map<std::string, std::string> now;
  bool held = false;
  if (!current(now, held)) {
    return "";
  }
  for (const auto& [key, value] : now) {
    int def = 0;
    if (device(key) || !portSettingsDefault(key.c_str(), &def) || std::atoi(value.c_str()) == def) {
      continue;
    }
    body += (body.empty() ? "" : ";") + key + "=" + value;
  }
  char seal[PORT_CODE_SEAL_MAX];
  portCodeSeal("zz", body.c_str(), seal);
  return std::string(kPrefix) + encode(seal + body);
}

// someone's preset put in place: the game's settings back to their defaults, then the preset's.
// The count it changed, or nothing is: -1 when it isn't a preset, -4 when what Console-accurate mode keeps can't be read
// now, -5 when settings.txt is left alone now. again: the player's own setup at once after a code that isn't to stay
int apply(const std::string& typed, bool again = false) {
  std::string code;
  for (char c : typed) {
    if (c != ' ' && c != '\n' && c != '\r' && c != '\t') {
      code += c;
    }
  }
  const size_t start = code.find(kPrefix);
  std::string body;
  if (start == std::string::npos || !decode(code.substr(start + std::strlen(kPrefix)), body) || body.empty()) {
    return -1; // (the prefix alone put every setting at its default)
  }
  const char* const pairs = portCodeUnseal("zz", body.c_str());
  if (pairs == nullptr) {
    return -1; // (cut short: a value cut in two is another value, and every setting after it would go to its default)
  }
  body = std::string(pairs);
  std::map<std::string, std::string> wanted;
  size_t at = 0;
  while (at < body.size()) {
    size_t end = body.find(';', at);
    if (end == std::string::npos) {
      end = body.size();
    }
    const std::string pair = body.substr(at, end - at);
    at = end + 1;
    const size_t eq = pair.find('=');
    if (eq == std::string::npos || eq == 0) {
      return -1;
    }
    const std::string key = pair.substr(0, eq), value = pair.substr(eq + 1);
    if (value.empty() || value.find_first_not_of("-0123456789") != std::string::npos) {
      return -1; // numbers only: every preset setting is one
    }
    if (!device(key)) {
      wanted[key] = value;
    }
  }
  int changed = 0;
  std::map<std::string, std::string> now;
  bool held = false;
  if (!current(now, held) || held) {
    return -5;
  }
  // Console-accurate mode turned off by this: what it had put back of the settings no code holds comes back with it
  std::map<std::string, std::string> kept;
  const auto mode = wanted.find("console_accurate");
  if (!again && (mode == wanted.end() || std::atoi(mode->second.c_str()) == 0) &&
      portConsoleAccurateKeptEach(
          [](const char* key, const char* value, void* to) {
            if (!inCodes(key)) {
              (*static_cast<std::map<std::string, std::string>*>(to))[key] = value;
            }
          },
          &kept) < 0) {
    return -4;
  }
  for (const auto& [key, value] : wanted) {
    int def = 0;
    // settings.txt leaves out the settings at their defaults (settings.h): the preset's own too
    if (now.find(key) == now.end() && portSettingsDefault(key.c_str(), &def)) {
      now[key] = std::to_string(def);
    }
  }
  for (const auto& [key, value] : now) {
    int def = 0;
    if (device(key) || !portSettingsDefault(key.c_str(), &def)) {
      continue;
    }
    const auto w = wanted.find(key);
    const std::string to = w != wanted.end() ? w->second : std::to_string(def);
    if (to != value) {
      ownSet(key, to);
      changed++;
    }
  }
  for (const auto& [key, value] : kept) {
    ownSet(key, value);
  }
  portSettingsSave(); // (and applied)
  return changed;
}

// --- "Put mine back": the setup as it was before a code, in <user>/setup_before.txt, and as the code left it, a line
// each. Another code tried on the first one's setup, nothing changed between, keeps what was before the first ---

std::string beforePath() { return std::string(portSettingsUserPath()) + "/setup_before.txt"; }

// the two codes; false when there's nothing to put back. held: it is there and can't be read now (another program has it)
bool beforeRead(std::string& before, std::string& after, bool* held = nullptr) {
  bool read = false;
  const std::string text = portfile::readKeptSoon(beforePath(), read);
  if (held != nullptr) {
    *held = !read;
  }
  const size_t a = text.find(kPrefix), ae = text.find('\n', a), b = text.find(kPrefix, ae);
  if (a == std::string::npos || ae == std::string::npos || b == std::string::npos) {
    return false;
  }
  before = text.substr(a, ae - a);
  after = text.substr(b, text.find('\n', b) - b);
  return true;
}

int sHaveBefore = -1; // (asked for each time a row is drawn: read once) -1 not known

bool haveBefore() {
  if (sHaveBefore < 0) {
    std::string before, after;
    bool held = false;
    const bool have = beforeRead(before, after, &held);
    sHaveBefore = held ? -1 : have ? 1 : 0;
  }
  return sHaveBefore > 0;
}

// a code someone shared put in place, the player's own setup kept. -2: that couldn't be written (a full disk, another
// program has the file), and his own is back
int applyShared(const std::string& typed) {
  const std::string mine = makeCode();
  if (mine.empty()) {
    return -5; // (his own aren't known now: they couldn't be kept)
  }
  const int changed = apply(typed);
  if (changed > 0) {
    std::string before, after;
    const std::string now = makeCode();
    const std::string text = "# Paper Cut: your settings before the last setup code (Setup codes, Put mine back), then "
                             "as it left them\n" + (beforeRead(before, after) && after == mine ? before : mine) + "\n" +
                             now + "\n";
    sHaveBefore = -1;
    if (!portfile::writeAll(beforePath(), text)) {
      apply(mine, true);
      return -2;
    }
  }
  return changed;
}

// his own setup in place again. Its file goes once settings.txt has it (-3: not yet, it stays for another try; -4: it
// can't be read now)
int putBack() {
  std::string before, after;
  bool unread = false;
  const int changed = beforeRead(before, after, &unread) ? apply(before) : unread ? -4 : -1;
  if (changed >= 0) {
    if (portSettingsSaved() == 0) {
      return -3;
    }
    portConsoleAccurateForget();
    SDL_RemovePath(beforePath().c_str());
    sHaveBefore = 0;
  }
  return changed;
}

// --- the page ---

char sTyped[64 * 1024]; // (every setting's code fits; a longer paste is refused, never cut)
std::string sMessage;
std::mutex sFileLock;
std::string sOpenPath; // from the file dialogs' threads
int sSaved;            // the save's answer: 1 written, -1 not (sSaveError why), 0 none
std::string sSaveError;
std::string sOpenError; // the open dialog couldn't show (portPickerError's text)
std::atomic<bool> sPending{false};

// (portfile::exportFile's answer: after the write)
[[maybe_unused]] void saved(void*, const char* const* files, int) {
  if (files == nullptr || files[0] != nullptr) {
    std::lock_guard<std::mutex> lock(sFileLock);
    sSaved = files != nullptr ? 1 : -1;
    sSaveError = files != nullptr ? "" : SDL_GetError();
    sPending = true;
  } // (cancelled: nothing written)
}

void openChosen(void*, const char* const* files, int) {
  if (files == nullptr) {
    char why[1024];
    portPickerError(why, sizeof(why), nullptr);
    std::lock_guard<std::mutex> lock(sFileLock);
    sOpenError = why;
    sPending = true;
  } else if (files[0] != nullptr) {
    std::lock_guard<std::mutex> lock(sFileLock);
    sOpenPath = files[0];
    sPending = true;
  }
}

// English: why a code wasn't put in place
const char* notPut(int changed) {
  return changed == -2   ? "The file couldn't be written."
         : changed == -3 ? "Your settings are back but couldn't be saved. Try again."
         : changed == -4 ? "Your settings from before couldn't be read."
         : changed == -5 ? "Can't do that right now."
                         : "That isn't a settings preset.";
}

void report(int changed) {
  if (changed < 0) {
    sMessage = portTr(notPut(changed));
  } else {
    char text[160];
    std::snprintf(text, sizeof(text), portTr("Preset put in place: %d settings changed. Some apply from the next start."),
                  changed);
    sMessage = text;
  }
}

constexpr const char* kNoCode = "That file couldn't be read."; // (settings.txt, in a replay or a shared battle)

// this setup's code to the clipboard; what to say, in English
const char* copyCode() {
  const std::string code = makeCode();
  if (code.empty()) {
    return kNoCode;
  }
  SDL_SetClipboardText(code.c_str());
  return "Code copied: paste it wherever you share it.";
}

// the dialogs' results, on the page's own thread
void fileWork() {
  if (!sPending) {
    return;
  }
  std::string open, why, openError;
  int save;
  {
    std::lock_guard<std::mutex> lock(sFileLock);
    open.swap(sOpenPath);
    save = sSaved;
    why.swap(sSaveError);
    openError.swap(sOpenError);
    sSaved = 0;
    sPending = false;
  }
  if (!openError.empty()) {
    sMessage = openError;
  }
  if (save > 0) {
    sMessage = portTr("Preset saved.");
  } else if (save < 0) {
    sMessage = std::string(portTr("The preset couldn't be saved there.")) + (why.empty() ? "" : " (" + why + ")");
  }
  if (!open.empty()) {
    // (read on the frame's thread: a preset is a few KB, so a big file picked by mistake is refused by its
    // size, not read whole first; portfile::readPicked takes a phone picker's content:// URI too)
    std::vector<uint8_t> text;
    if (!portfile::readPicked(open, 1u << 20, text)) {
      sMessage = portTr("That file couldn't be read.");
    } else {
      report(applyShared(std::string(text.begin(), text.end())));
    }
  }
}

void section(int inGame) {
  (void)inGame;
  fileWork();
  if (ImGui::Button(portTrLabel("Copy this setup's code"))) {
    sMessage = portTr(copyCode());
  }
  portui::sameLineOrButton(portTrLabel("Show as a picture"));
  codecard::button("preset", [] { // (the code on a card with a QR code: code_cards.h)
    const std::string code = makeCode();
    if (code.empty()) {
      sMessage = portTr(kNoCode);
    }
    return code;
  });
#if !defined(__ANDROID__) // (iOS: the system's export and document pickers, file_export.h and ios_app.m)
  portui::sameLineOrButton(portTrLabel("Save as a file..."));
  if (portui::button(portTrLabel("Save as a file..."))) {
    static SDL_DialogFileFilter kFilter[] = {{nullptr, "txt"}};
    kFilter[0].name = portTr("Paper Cut settings preset"); // (kept until the dialog answers)
    if (const std::string code = makeCode(); code.empty()) {
      sMessage = portTr(kNoCode);
    } else {
      const std::string text = "# Paper Cut settings preset: General > Setup codes > Open a preset file\n" + code + "\n";
      portfile::exportFile(saved, nullptr, kFilter, 1, "paper-cut-preset.txt",
                           std::vector<uint8_t>(text.begin(), text.end()));
    }
  }
  portui::sameLineOrButton(portTrLabel("Open a preset file..."));
  if (portui::button(portTrLabel("Open a preset file..."))) {
    static SDL_DialogFileFilter kFilter[] = {{nullptr, "txt"}};
    kFilter[0].name = portTr("Paper Cut settings preset");
    portShowOpenFileDialog(openChosen, nullptr, SDL_GetKeyboardFocus(), kFilter, 1, nullptr, false);
  }
#endif
  ImGui::SetNextItemWidth(ImGui::GetFontSize() * 18.f);
  ImGui::InputText(portTrLabel("A preset's code##preset_code"), sTyped, sizeof(sTyped));
  portui::sameLineOrButton(portTrLabel("Paste##preset_paste"));
  if (ImGui::Button(portTrLabel("Paste##preset_paste"))) {
    if (char* clip = SDL_GetClipboardText()) {
      if (std::strlen(clip) < sizeof(sTyped)) {
        std::snprintf(sTyped, sizeof(sTyped), "%s", clip);
      } else {
        sMessage = portTr("That code is too long."); // (never cut: a cut inside a value would put a wrong one in place)
      }
      SDL_free(clip);
    }
  }
  ImGui::SameLine();
  ImGui::BeginDisabled(sTyped[0] == '\0');
  if (ImGui::Button(portTrLabel("Put in place##preset_apply"))) {
    report(applyShared(sTyped));
  }
  ImGui::EndDisabled();
  if (haveBefore()) {
    if (ImGui::Button(portTrLabel("Put mine back##preset_back"))) {
      report(putBack());
    }
    portui::hint("Your settings as they were before the last code.");
  }
  if (!sMessage.empty()) {
    ImGui::TextWrapped("%s", sMessage.c_str());
  }
}

// The Start menu's form (port/include/port/pause_forms.h): the code copied, a copied one put in place
int formRows(PortPauseRow* out, int max) {
  if (max < 3) {
    return 0;
  }
  out[0] = PortPauseRow{"Copy this setup's code", "Your settings as a code, copied to paste wherever you share it.",
                        {}, {}, nullptr, 0, 0};
  out[1] = PortPauseRow{"Put the copied code in place",
                        "Someone's preset code, copied: the settings that change the game put in place.", {}, {},
                        nullptr, 1, PORT_PAUSE_ROW_CONFIRM};
  int n = 2;
  if (haveBefore()) {
    out[n++] = portPauseRow("Put mine back", "Your settings as they were before the last code.", nullptr, 3,
                            PORT_PAUSE_ROW_CONFIRM);
  }
  if (portLabOn("code_pictures") != 0 && n < max) {
    out[n++] = portPauseRow("Show the code as a picture",
                            "Your settings' code on a card with a QR code: scan it with a phone, or save the picture.",
                            nullptr, 2, portExperimental("code_pictures") ? PORT_PAUSE_ROW_EXPERIMENTAL : 0u);
  }
  return n;
}

const char* formAct(int id, int dir) {
  if (dir != 0) {
    return nullptr;
  }
  if (id == 0) {
    return copyCode();
  }
  if (id == 2) {
    const std::string code = makeCode();
    if (code.empty()) {
      return kNoCode;
    }
    codecard::openPage("Show the code as a picture", code);
    return nullptr;
  }
  if (id == 3) {
    const int back = putBack();
    report(back);
    return back < 0 ? notPut(back) : "Preset put in place. Some settings apply from the next start.";
  }
  std::string clip;
  if (char* text = SDL_GetClipboardText()) {
    clip = text;
    SDL_free(text);
  }
  const int changed = applyShared(clip);
  report(changed);
  return changed < 0 ? notPut(changed) : "Preset put in place. Some settings apply from the next start.";
}

const PortPauseForm kForm = {"General", "Setup codes", formRows, formAct, PORT_PAUSE_FORM_OWN};

const bool sAdded = [] {
  portSettingsAddSection("General", "Setup codes",
                         "Share your settings as a code or a file, or use a code or file someone shared. Only the "
                         "settings that change the game go in (gameplay, challenges, accessibility, cosmetics, mirror "
                         "mode...), not this device's own (window, graphics, keys, controllers). For ready-made sets, "
                         "see Adventure's Presets.",
                         0, section, "preset presets share code export import setup file copy paste");
  portPauseAddForm(&kForm);
  return true;
}();

} // namespace

// Tests ($TTYD_PRESET_TEST=<file>): this setup's code written to the file, then the
// code in $TTYD_PRESET_APPLY put in place (main_aurora.c doesn't call it: the
// first settings page frame does, via the overlay below)
namespace {
void testOverlay(int pageOpen) {
  (void)pageOpen;
  static bool done;
  if (done) {
    return;
  }
  done = true;
  if (const char* out = SDL_getenv("TTYD_PRESET_TEST")) {
    const std::string code = makeCode() + "\n";
    SDL_SaveFile(out, code.data(), code.size());
  }
  if (const char* in = SDL_getenv("TTYD_PRESET_APPLY")) {
    std::string code = in;
    if (in[0] == '@') {
      // ("@<file>": the code another run wrote with $TTYD_PRESET_TEST, a round trip into a fresh setup)
      size_t size = 0;
      if (void* data = SDL_LoadFile(in + 1, &size)) {
        code.assign(static_cast<const char*>(data), size);
        SDL_free(data);
        while (!code.empty() && (code.back() == '\n' || code.back() == '\r')) {
          code.pop_back();
        }
      }
    }
    std::printf("[presets] put in place: %d settings changed\n", applyShared(code));
    std::fflush(stdout);
  }
  if (SDL_getenv("TTYD_PRESET_BACK") != nullptr) { // (then "Put mine back")
    std::printf("[presets] put back: %d settings changed\n", putBack());
    std::fflush(stdout);
  }
}
const bool sTest = [] {
  if (SDL_getenv("TTYD_PRESET_TEST") != nullptr || SDL_getenv("TTYD_PRESET_APPLY") != nullptr ||
      SDL_getenv("TTYD_PRESET_BACK") != nullptr) {
    portSettingsAddOverlay(testOverlay, nullptr);
  }
  return true;
}();
} // namespace
