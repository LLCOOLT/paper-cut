// Console-accurate mode (port/settings/features/console_accurate.cpp), whole, with its switch callable (A_CONSOLE).
#include "port/settings/features/console_accurate.cpp"

#include <type_traits>

// (settings_ui.cpp's: the settings marked "changes play". The one the checker changes)
extern "C" int portSettingsPlayKeys(const char** keys, int max) {
  if (max > 0) {
    keys[0] = "difficulty";
  }
  return max > 0;
}

// (an older release's says nothing: --old)
template <class F>
static int told(F f) {
  if constexpr (std::is_void_v<decltype(f())>) {
    f();
    return 1;
  } else {
    return f() ? 1 : -1;
  }
}

extern "C" int sc_console(int on) {
#ifdef SC_OLDER // (no order plays an older release so)
  return 0;
#else
  if (sOn == nullptr || (*sOn != 0) == (on != 0)) {
    return 0;
  }
  if (on) {
    return told([] { return turnOn(); }); // (-1: it said that the mode stays off)
  }
  turnOff();
  return 1;
#endif
}
