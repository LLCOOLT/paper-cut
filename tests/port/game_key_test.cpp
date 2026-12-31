// game_key_test: the game's keys on Paper Cut's own windows (port/settings/features/game_look.cpp, the file itself, before
// the disc's font and frame are in), through Dear ImGui as a controller and the keyboard go through one: a question of two
// keys, the first the one chosen as it comes up. Asked for with nav, down and confirm press the second; a disabled one is
// steered past; the map editor's (without nav) are a finger's and the mouse's, as they were. Nothing is drawn.
#include "../../port/settings/features/game_look.cpp"

#include <cstdio>

// ---- what the look asks of the game: none of it is there ----
bool portCosmeticsDecode(const PortTexInfo&, std::vector<uint8_t>&) { return false; }
ImTextureID aurora_imgui_add_texture(uint32_t, uint32_t, const void*) { return ImTextureID{}; }
void launcherShotTexture(ImTextureID, int, int, const void*) {}
static int sOks;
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
void portUiSfx(int id) { sOks += id == PORT_UI_SFX_OK; }
float portLargeTextScale(void) { return 1.f; }
float portUiTextPx(float px) { return px; }
}

static int sFailed;
static void check(bool ok, const char* what) {
  sFailed += !ok;
  std::printf("%s: %s\n", ok ? "ok" : "FAIL", what);
}

// one frame of the question; 0, or which key was pressed. `plain`: in Dear ImGui's own look, as the question before
// Continue is until the game's font is in
static int sPlain; // (so many of the first frames)
static int frame(bool first, bool nav, bool secondOn = true) {
  const bool plain = sPlain > 0;
  sPlain -= plain;
  ImGui::NewFrame();
  if (first) {
    ImGui::SetNextWindowFocus();
  }
  ImGui::SetNextWindowPos(ImVec2(400.f, 300.f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
  ImGui::SetNextWindowSize(ImVec2(500.f, 0.f), ImGuiCond_Always);
  int pressed = 0;
  if (ImGui::Begin("Question", nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoSavedSettings)) {
    const ImVec2 key(ImGui::GetContentRegionAvail().x, 40.f);
    pressed = (plain ? ImGui::Button("As usual###first", key) : gamelook::button("###first", "As usual", 16.f, true, key, nav))
                  ? 1 : pressed;
    if (first) {
      ImGui::SetItemDefaultFocus();
    }
    pressed = (plain ? ImGui::Button("Continue###second", key)
                     : gamelook::button("###second", "Continue", 16.f, secondOn, key, nav))
                  ? 2 : pressed;
    pressed = gamelook::button("##third", "Something else", 16.f, true, key, nav) ? 3 : pressed;
  }
  ImGui::End();
  ImGui::Render();
  return pressed;
}

// the question comes up, `down` is pressed so many times, then confirm (space, as Paper Cut's own pages have it)
static int answer(bool nav, ImGuiKey down, int times, bool secondOn = true) {
  ImGui::CreateContext();
  ImGuiIO& io = ImGui::GetIO();
  io.IniFilename = nullptr;
  io.DisplaySize = ImVec2(800.f, 600.f);
  io.DeltaTime = 1.f / 60.f;
  io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
  io.BackendFlags |= ImGuiBackendFlags_HasGamepad;
  unsigned char* pixels;
  int w, h, pressed = 0;
  io.Fonts->GetTexDataAsRGBA32(&pixels, &w, &h);
  const auto frames = [&](int n) {
    for (int i = 0; i < n && pressed == 0; i++) {
      pressed = frame(false, nav, secondOn);
    }
  };
  pressed = frame(true, nav, secondOn);
  frames(5);
  for (int i = 0; i < times; i++) {
    io.AddKeyEvent(down, true);
    frames(2);
    io.AddKeyEvent(down, false);
    frames(3);
  }
  ImGui::SetNavCursorVisible(true); // (as portMenuUiEvent does for a confirm)
  io.AddKeyEvent(ImGuiKey_Space, true);
  frames(2);
  io.AddKeyEvent(ImGuiKey_Space, false);
  frames(3);
  ImGui::DestroyContext();
  return pressed;
}

int main() {
  IMGUI_CHECKVERSION();
  check(answer(true, ImGuiKey_DownArrow, 0) == 1, "confirm alone: the first key, chosen as the question comes up");
  check(answer(true, ImGuiKey_DownArrow, 1) == 2, "down on the keyboard (or the stick), then confirm: the second");
  check(answer(true, ImGuiKey_GamepadDpadDown, 1) == 2, "the controller's down, then confirm: the second");
  check(answer(true, ImGuiKey_GamepadDpadDown, 2) == 3, "twice down: the third");
  sPlain = 3;
  check(answer(true, ImGuiKey_GamepadDpadDown, 0) == 1, "the game's look some frames late: the first key is still the one chosen");
  sPlain = 3;
  check(answer(true, ImGuiKey_GamepadDpadDown, 1) == 2, "... and down goes to the second");
  check(answer(true, ImGuiKey_GamepadDpadDown, 1, false) == 3, "a key that can't be pressed is steered past");
  check(sOks == 7, "each press has the game's sound");
  check(answer(false, ImGuiKey_GamepadDpadDown, 1) == 1, "without nav a key isn't steered to: as the map editor's were");
  std::printf("game_key_test: %s\n", sFailed ? "FAILED" : "ok");
  return sFailed != 0;
}
