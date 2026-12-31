// The Dear ImGui calls the makers' pages make, for makers_test.cpp: nothing is drawn; a button is pressed, a text typed
// and a slider moved when the test says so, by its label (what stands before "##") and which one of that label it is.
#pragma once
#include <cstdarg>
#include <cstddef>
#include <string>

struct ImVec2 {
  float x = 0, y = 0;
  ImVec2() = default;
  ImVec2(float a, float b) : x(a), y(b) {}
};
struct ImVec4 {
  float x = 0, y = 0, z = 0, w = 0;
};
typedef unsigned ImU32;
enum { ImGuiCol_Text, ImGuiCol_TextDisabled, ImGuiCol_Button };
enum { ImGuiInputTextFlags_AllowTabInput = 1, ImGuiColorEditFlags_NoInputs = 2, ImGuiInputTextFlags_EnterReturnsTrue = 4 };

// the test's hand: see makers_test.cpp
bool uiPressed(const char* label);
bool uiTyped(const char* label, char* buf, size_t size);
bool uiSlid(const char* label, int* v);
void uiSaid(const char* text);
extern int gUiDisabled; // how many BeginDisabled(true) are open

namespace ImGui {
inline bool sDisabledWas[16];
inline int sDisabledAt;
inline void saidV(const char* fmt, va_list ap) {
  char buf[4096];
  vsnprintf(buf, sizeof(buf), fmt, ap);
  uiSaid(buf);
}
#define FAKE_TEXT(name)                                                                                                \
  inline void name(const char* fmt, ...) {                                                                             \
    va_list ap;                                                                                                        \
    va_start(ap, fmt);                                                                                                 \
    saidV(fmt, ap);                                                                                                    \
    va_end(ap);                                                                                                        \
  }
FAKE_TEXT(Text)
FAKE_TEXT(TextWrapped)
FAKE_TEXT(TextDisabled)
#undef FAKE_TEXT
inline void TextUnformatted(const char* t, const char* = nullptr) { uiSaid(t); }
inline bool Button(const char* label, const ImVec2& = ImVec2()) { return uiPressed(label); }
inline bool SmallButton(const char* label) { return uiPressed(label); }
inline bool Selectable(const char* label, bool = false, int = 0, const ImVec2& = ImVec2()) { return uiPressed(label); }
inline bool Checkbox(const char* label, bool* v) { return uiPressed(label) && (*v = !*v, true); }
inline bool BeginCombo(const char* label, const char*, int = 0) { return uiPressed(label); }
inline void EndCombo() {}
inline bool TreeNode(const char*) { return true; }
inline void TreePop() {}
inline bool InputText(const char* label, char* buf, size_t size, int = 0) { return uiTyped(label, buf, size); }
inline bool InputTextWithHint(const char* label, const char*, char* buf, size_t size, int = 0) {
  return uiTyped(label, buf, size);
}
inline bool InputTextMultiline(const char* label, char* buf, size_t size, const ImVec2& = ImVec2(), int = 0) {
  return uiTyped(label, buf, size);
}
inline bool SliderInt(const char* label, int* v, int, int, const char* = "%d", int = 0) { return uiSlid(label, v); }
inline bool ColorEdit4(const char*, float*, int = 0) { return false; }
inline void BeginDisabled(bool off = true) { gUiDisabled += off; sDisabledWas[sDisabledAt++ & 15] = off; }
inline void EndDisabled() { gUiDisabled -= sDisabledWas[--sDisabledAt & 15]; }
inline void PushID(int) {}
inline void PushID(const char*) {}
inline void PopID() {}
inline void PushStyleColor(int, const ImVec4&) {}
inline void PushStyleColor(int, ImU32) {}
inline void PopStyleColor(int = 1) {}
inline const ImVec4& GetStyleColorVec4(int) {
  static const ImVec4 kNone;
  return kNone;
}
inline bool CollapsingHeader(const char*) { return true; }
inline void TextColored(const ImVec4&, const char* fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  saidV(fmt, ap);
  va_end(ap);
}
void SetClipboardText(const char* text);
inline void Spacing() {}
inline void SameLine(float = 0, float = 0) {}
inline void SetNextItemWidth(float) {}
inline void SetItemDefaultFocus() {}
inline float GetFontSize() { return 16; }
inline float GetTextLineHeight() { return 16; }
inline ImVec2 GetContentRegionAvail() { return {600, 400}; }
} // namespace ImGui
