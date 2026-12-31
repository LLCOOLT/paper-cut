// pad_keys_test: keys only the mouse and a finger reached, gone through by a controller and the keyboard (Dear ImGui's
// navigation, as Paper Cut's pages have it) in the files themselves: the mixer's speakers (volume.cpp, in
// pad_keys_volume.cpp), and the map editor's panel driven by a controller (map_editor.cpp): the help opened from it is
// the controller's, scrolled and closed, and Hide the panel gives the room back. By the keyboard alone the view is
// turned and the help gone through. Nothing is drawn.
#include <dolphin/types.h>

#include "../../port/settings/features/map_editor.cpp"

#include "../../port/settings/features/game_look.cpp"

#include <functional>

void mixerRows(); // pad_keys_volume.cpp
extern int gMasterMute, gMusicMute;

// ---- what the files ask of the rest: none of it is there ----
LauncherFonts gLauncherFonts;
bool portCosmeticsDecode(const PortTexInfo&, std::vector<uint8_t>&) { return false; }
ImTextureID aurora_imgui_add_texture(uint32_t, uint32_t, const void*) { return ImTextureID{}; }
void launcherShotTexture(ImTextureID, int, int, const void*) {}
void portui::dottedHeading(const char* label) { ImGui::TextUnformatted(label); }
void portui::sameLineOrButton(const char*) {}
static int sReleased; // (settings_ui.cpp's: the controls the editor's and the game's again)
void portUiReleaseInput() { sReleased++; }
extern "C" {
int portWakuTexture(PortTexInfo*) { return 0; }
int portFontLayout(PortFontLayout*) { return 0; }
int portFontGlyphOf(uint32_t) { return -1; }
uint8_t* portFontGlyphWidth(int) { return nullptr; }
int portIconTexture(int, PortTexInfo*) { return 0; }
void portTextForGame(const char*, char* out, size_t size) {
  if (size > 0) {
    out[0] = '\0';
  }
}
void portUiSfx(int) {}
float portLargeTextScale(void) { return 1.f; }
float portUiTextPx(float px) { return px; }
// (the editor's frame: a room it can edit, no level's play, no file, nothing in the picture)
int portReplayActive(void) { return 0; }
int portStateSyncOn(void) { return 0; }
int portMapEditorTakeRequest(void) { return 0; }
int portLevelPlaying(void) { return 0; }
int portLevelArrived(void) { return 0; }
int portLevelHoldKept(void) { return 0; }
int portMenuPadInUse(void) { return 0; }
const char* portMapEditsRoomName(void) { return "gor_01"; }
void portViewEditorPicture(float, float, float rect[4]) { std::fill(rect, rect + 4, 0.f); }
int portViewEditorProject(const float*, float*, float*) { return 0; }
int portViewEditorRay(float, float, float*, float*) { return 0; }
void portViewEditorSet(int, const float*, const float*) {}
static bool sKeysDown[SDL_SCANCODE_COUNT];
const bool* SDL_GetKeyboardState(int*) { return sKeysDown; }
const char* portTr(const char* text) { return text; }
const char* portTrLabel(const char* text) { return text; }
const char* portMapEditsLastError(void) { return ""; }
const char* portMapEditsModel(int) { return nullptr; }
int portMapThingPlaced(int) { return 1; }
int portMapThingHasPos(int) { return 1; }
int portMapThingBlock(int) { return 0; }
int portUiTouchOn(void) { return 0; }
int portMenuRoleButton(int role, unsigned) {
  return role == PORT_MENU_CONFIRM ? SDL_GAMEPAD_BUTTON_SOUTH : SDL_GAMEPAD_BUTTON_EAST;
}
void portSettingsAddOverlay(void (*)(int), int (*)(const void*)) {}
void portSettingsAddEventFirst(int (*)(const void*)) {}
void portSettingsAddSection(const char*, const char*, const char*, unsigned, void (*)(int), const char*) {}
}

static int sFailed;
static void check(bool ok, const char* what) {
  sFailed += !ok;
  std::printf("%s: %s\n", ok ? "ok" : "FAIL", what);
}

static std::function<void()> sDraw;
static void frames(int n) {
  while (n-- > 0) {
    ImGui::NewFrame();
    sDraw();
    ImGui::Render();
  }
}
static void press(ImGuiKey key) {
  ImGui::SetNavCursorVisible(true); // (as portMenuUiEvent does for a confirm)
  ImGui::GetIO().AddKeyEvent(key, true);
  frames(2);
  ImGui::GetIO().AddKeyEvent(key, false);
  frames(3);
}
static void begin(float w, float h) {
  ImGui::CreateContext();
  ImGuiIO& io = ImGui::GetIO();
  io.IniFilename = nullptr;
  io.DisplaySize = ImVec2(w, h);
  io.DeltaTime = 1.f / 60.f;
  io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
  io.BackendFlags |= ImGuiBackendFlags_HasGamepad;
  unsigned char* pixels;
  int pw, ph;
  io.Fonts->GetTexDataAsRGBA32(&pixels, &pw, &ph);
}

static void mixer(ImGuiKey left, ImGuiKey down) {
  begin(800.f, 600.f);
  gMasterMute = gMusicMute = 0;
  sDraw = [] {
    ImGui::SetNextWindowSize(ImVec2(600.f, 400.f), ImGuiCond_Always);
    ImGui::Begin("Audio", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoSavedSettings);
    mixerRows();
    ImGui::End();
  };
  frames(4);
  press(down);
  press(left); // (from the music's slider, or on its speaker already)
  press(ImGuiKey_Space);
  check(gMusicMute == 1 && gMasterMute == 0, "the music's speaker: reached, and confirm mutes it");
  press(ImGuiKey_Space);
  check(gMusicMute == 0, "confirm again: heard again");
  ImGui::DestroyContext();
}

// the panel's focus on this key, as the D-pad's steps leave it
static void focusOn(const char* window, const char* label) {
  ImGuiWindow* w = ImGui::FindWindowByName(window);
  check(w != nullptr, window);
  if (w != nullptr) {
    ImGui::FocusWindow(w);
    ImGui::SetFocusID(w->GetID(label), w);
  }
}
static bool focused(const char* window) {
  const ImGuiWindow* w = ImGui::GetCurrentContext()->NavWindow;
  return w != nullptr && std::strcmp(w->Name, window) == 0;
}

static void editor(ImGuiKey close) {
  static const char *const kPanel = "Map editor##window", *const kHelp = "Help##mapeditor_help";
  begin(480.f, 220.f); // (small: the help lies over the whole panel, longer than its window)
  E = Editor{};
  E.on = true;
  E.room = "gor_01";
  E.panelPad = true; // (Start)
  sReleased = 0;
  sDraw = [] {
    E.rects.clear();
    panel();
    helpWindow();
  };
  frames(5);
  check(focused(kPanel), "Start: the panel is the controller's");
  E.helpFocus = true; // (as $TTYD_MAPEDIT_TEST=pad gets there)
  frames(2);
  press(ImGuiKey_Space);
  check(E.showHelp && focused(kHelp), "Help, by a controller: it is up, and the controller's");
  ImGuiWindow* help = ImGui::FindWindowByName(kHelp);
  check(help != nullptr && help->ScrollMax.y > 0.f && help->Scroll.y == 0.f, "(it is longer than its window)");
  for (int i = 0; i < 40; i++) {
    press(ImGuiKey_GamepadDpadDown);
  }
  check(help != nullptr && help->Scroll.y >= help->ScrollMax.y - 1.f, "the D-pad scrolls it to its last line");
  press(close);
  check(!E.showHelp && focused(kPanel) && E.panelPad, "closed from there, and the panel is the controller's again");
  focusOn(kPanel, "Hide the panel##fold");
  press(ImGuiKey_Space);
  check(E.panelFolded && !E.panelPad && sReleased == 1, "Hide the panel: hidden, and the controller flies in the room");
  ImGui::DestroyContext();
}

// a key of the keyboard, as SDL gives it: 1 when the editor takes it
static int key(SDL_Scancode k) {
  SDL_Event e{};
  e.type = SDL_EVENT_KEY_DOWN;
  e.key.scancode = k;
  const int took = event(&e);
  frames(3);
  return took;
}
static void keyboard() {
  begin(480.f, 220.f);
  ImGui::GetIO().ConfigFlags = 0; // (Dear ImGui's own navigation is a controller's in the panel alone)
  E = Editor{};
  E.on = true;
  E.room = "gor_01";
  sDraw = [] { tick(0); };
  frames(3);
  const struct {
    SDL_Scancode key;
    float yaw, pitch;
  } kLook[] = {{SDL_SCANCODE_L, 1.f, 0.f}, {SDL_SCANCODE_J, -1.f, 0.f}, {SDL_SCANCODE_O, 0.f, 1.f}, {SDL_SCANCODE_U, 0.f, -1.f}};
  for (const auto& l : kLook) {
    const float yaw = E.yaw, pitch = E.pitch;
    const int took = key(l.key); // (else it is a shortcut's too: the Message log, Where am I)
    sKeysDown[l.key] = true;
    SDL_Delay(20);
    frames(2);
    sKeysDown[l.key] = false;
    check(took && (E.yaw - yaw) * l.yaw >= 0.f && (E.yaw != yaw) == (l.yaw != 0.f) && (E.pitch - pitch) * l.pitch >= 0.f &&
              (E.pitch != pitch) == (l.pitch != 0.f),
          l.yaw != 0.f ? "a key turns the view" : "a key tilts it");
  }
  key(SDL_SCANCODE_F1);
  const ImGuiWindow* help = ImGui::FindWindowByName("Help##mapeditor_help");
  check(E.showHelp && help != nullptr && help->ScrollMax.y > 0.f && help->Scroll.y == 0.f, "F1: the help, longer than its window");
  for (int i = 0; i < 20; i++) {
    key(SDL_SCANCODE_PAGEDOWN);
  }
  check(help != nullptr && help->Scroll.y >= help->ScrollMax.y - 1.f, "Page Down: to its last line");
  key(SDL_SCANCODE_PAGEUP);
  check(help != nullptr && help->Scroll.y < help->ScrollMax.y - 1.f, "Page Up: back");
  ImGui::DestroyContext();
}

int main() {
  IMGUI_CHECKVERSION();
  mixer(ImGuiKey_LeftArrow, ImGuiKey_DownArrow);
  mixer(ImGuiKey_GamepadDpadLeft, ImGuiKey_GamepadDpadDown);
  editor(ImGuiKey_Escape); // (a controller's back comes as Escape, its confirm as Space: menu_buttons.cpp)
  editor(ImGuiKey_Space);
  keyboard();
  std::printf("pad_keys_test: %s\n", sFailed ? "FAILED" : "ok");
  std::fflush(stdout);
  return sFailed != 0;
}
