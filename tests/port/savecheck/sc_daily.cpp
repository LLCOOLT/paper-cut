// The daily seed's settings (port/settings/features/daily.cpp), whole, with its page's buttons callable (A_DAY).
#include "port/settings/features/daily.cpp"

#include <type_traits>

PortRandoSettings* portRandoSettings(const char*) {
  static PortRandoSettings s;
  return &s;
}

#ifdef SC_OLDER // (no order plays an older release's daily seed)
extern "C" void sc_day_restart(void) {}
extern "C" int sc_day(int) { return 0; }
#else
using Saved = decltype(portRandoSaveSettings()); // (nothing in an older release: --old)
Saved portRandoSaveSettings(void) { return Saved(1); }
const char* portRandoPermalink(void) { return ""; } // (the day's randomizer is on: save_files.cpp asks for its link)

// "Restart now" (none in an older release)
template <class... A>
static auto again(int, A... a) -> decltype(restartNow(a...)) {
  restartNow(a...);
}
template <class... A>
static void again(long, A...) {}
extern "C" void sc_day_restart(void) { again(0); }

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

// (a sentence, what it says to the player; an older release's a yes or no)
template <class T>
static int came(T said) {
  if constexpr (std::is_same_v<T, const char*>) {
    return std::strstr(said, "couldn't be read") != nullptr ? -1 : 1;
  } else {
    return said ? 1 : 0;
  }
}

// "Play today's seed" (a day whose rules are hard enemies' too) and "Put my settings back". -1: it said that the seed
// isn't set, or that his settings couldn't be read (he presses it again)
extern "C" int sc_day(int on) {
  if (!on) {
    return haveBefore() ? came(putBack()) : 0;
  }
  Day d = dayOf(20260101);
  while (std::strcmp(kDrawn[d.rule[0]].key, "difficulty") != 0 && std::strcmp(kDrawn[d.rule[1]].key, "difficulty") != 0) {
    d = dayOf(d.date + 1);
  }
  if (dayInPlace(d)) {
    return 0;
  }
  return told([&] { return playDay(d); });
}
#endif
