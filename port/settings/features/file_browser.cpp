// Paper Cut's own file browser: the files or folder a picker asks for, chosen inside the launcher or over the game,
// where the system's picker can't open (Batocera and other systems with neither xdg-desktop-portal nor zenity: issue
// 152; Steam Deck's game mode, whose picker a controller can't reach), and on Windows and macOS when a controller's
// press asked for it (System picker there hands over to the system's own). port/include/port/offscreen.h sends the
// callers here; the answer goes to the same callback, on the drawing thread.
//
// One list (a folder's, or the places to start from) and a row of buttons under it. Controller: confirm goes into a
// folder or chooses, back goes back to the folder before (from the first: cancels), the third button shows the places,
// the top one goes up a folder, Start is the main button, the shoulders move a page. Keyboard: the arrows, Enter or
// Space, Escape, Backspace (up), Page Up and Down. Mouse and touch: everything is on screen.
//
// Folders are listed on a thread of their own (file_browser_core.cpp): one on a drive that has gone, or with
// thousands of files, never holds the picture up, and can be left meanwhile. Nothing here opens a file.
// The last folder used is kept in last_folder.txt in the user folder.
//
// Tests: $TTYD_PICKER=unsupported (the system's picker as on such a system, on any computer, offscreen too),
// $TTYD_PICKER=auto (Windows, macOS: the choice as a player gets it, offscreen too, where the system's is only logged),
// $TTYD_PICKER_START=<folder or file> (where it starts; with a "!" before it nowhere else is tried);
// "[browse] ..." lines then name what is chosen.
#include "../file_browser.h"
#include "../file_browser_core.h"
#include "../file_util.h"
#include "../launcher_look.h"
#include "../launcher_style.h"
#include "../settings_ui.h"
#include "port/detach.h"
#include "port/menu_buttons.h"
#include "port/offscreen.h"
#include "port/pad_keyboard.h"
#include "port/settings.h"
#include "port/tr.h"

#include <SDL3/SDL.h>
#include <imgui.h>
#include <imgui_internal.h> // the pop-ups under the browser kept (OpenPopupStack), SetFocusID

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace fb = filebrowser;

namespace {

enum { kFile = 0, kFolder = 1, kSave = 2 }; // (offscreen.h's PORT_PICK_*)

struct Request {
  int kind = kFile;
  SDL_DialogFileCallback callback = nullptr;
  void* userdata = nullptr;
  std::string patterns; // the kinds asked for, together ("iso;rvz"), "" any
  std::string start;
  bool many = false;
  bool system = false; // the system's picker works here: System picker hands over to it
  std::vector<std::pair<std::string, std::string>> filters; // as asked (names, patterns), for that
};

// a folder's list, or the places, made on a thread of its own; let go (stop) when another is asked for
struct Job {
  std::atomic<bool> stop{false}, done{false};
  std::mutex lock;
  fb::Listing listing;          // (read once done is set)
  std::vector<fb::Place> found; // (under lock: they come one by one)
};

std::mutex& sLock = *new std::mutex;
std::deque<Request>& sAsked = *new std::deque<Request>; // (under sLock: Linux's picker answers on its own thread)
std::atomic<int> sWaiting{0};                           // sAsked's size
std::atomic<bool> sSystemFailed{false};

struct Browser {
  bool up = false;
  Request req;
  std::string dir;                  // the folder shown
  std::vector<std::pair<std::string, std::string>> before; // the folders before it and the row there, for back
  fb::Listing list;
  std::vector<int> rows;            // the list's entries shown
  int kept = 0;                     // files left out of rows (of another kind, hidden)
  bool all = false;                 // Show all files
  bool places = false;              // the places shown instead
  std::shared_ptr<Job> job;         // the folder being read
  std::shared_ptr<Job> placesJob;
  std::string wanted;               // the folder job reads, "" none
  std::string focusName;            // the row to start on once it is read
  int focusRow = -1;                // the row to put the cursor on
  int row = 0;                      // the row the cursor is on
  bool focusButtons = false;
  bool focusSystem = false;         // the cursor to System picker (a folder that can't be opened)
  std::set<std::string> ticked;     // several files: their paths
  char name[256] = {};              // a file to save
  std::string replace;              // the name asked about: it is there already
  std::string said;                 // a line under the list
  bool typing = false;              // the name was being typed in last frame
  int frames = 0;
};
Browser& b = *new Browser;

// the pop-ups and the window with the focus when the browser came up, put back after it
ImVector<ImGuiPopupData>& sPopups = *new ImVector<ImGuiPopupData>;
ImGuiWindow* sFocus = nullptr;
bool sRestore = false;

bool testSays(const char* what) {
  const char* v = SDL_getenv("TTYD_PICKER");
  return v != nullptr && std::strcmp(v, what) == 0;
}
bool forced() {
  static const bool on = testSays("unsupported");
  return on;
}
bool testing() {
  static const bool on = forced() || testSays("auto");
  return on;
}

// Windows and macOS: the last press was a controller's (as decides whose buttons are drawn), so the one that asked;
// their pickers answer to a mouse, the keyboard and touch only
[[maybe_unused]] bool padAsked() {
#if defined(_WIN32) || defined(__APPLE__)
  return (!portOffscreen() || testing()) && portMenuPadInUse() != 0;
#else
  return false;
#endif
}

// Steam Deck's game mode (Steam's own screen, gamescope): the system's picker opens out of a controller's reach.
// $TTYD_LAUNCHER_NO_DIALOG=1 (tests): as there.
[[maybe_unused]] bool gameMode() {
  static const bool on = [] {
    if (SDL_getenv("TTYD_LAUNCHER_NO_DIALOG") != nullptr) {
      return true;
    }
#if defined(__linux__) && !defined(__ANDROID__)
    const char* ui = SDL_getenv("SteamGamepadUI");
    const char* desktop = SDL_getenv("XDG_CURRENT_DESKTOP");
    return (ui != nullptr && std::atoi(ui) != 0) || (desktop != nullptr && SDL_strcasecmp(desktop, "gamescope") == 0);
#else
    return false;
#endif
  }();
  return on;
}

// (paths only in tests: a log goes into reports)
void say(const char* what, const std::string& path = std::string()) {
  if (testing() && !path.empty()) {
    std::printf("[browse] %s: %s\n", what, path.c_str());
  } else {
    std::printf("[browse] %s\n", what);
  }
  std::fflush(stdout);
}

std::string slashes(std::string s) {
#ifdef _WIN32
  std::replace(s.begin(), s.end(), '\\', '/');
#endif
  while (s.size() > 1 && s.back() == '/' && s[s.size() - 2] != ':') {
    s.pop_back();
  }
  return s;
}

std::string homeFolder() {
  const char* home = SDL_GetUserFolder(SDL_FOLDER_HOME);
  return home != nullptr ? slashes(home) : std::string();
}
std::string ownFolder() { return slashes(portSettingsUserPath()); }
std::string lastFile() { return portfile::join(portSettingsUserPath(), "last_folder.txt"); }

[[maybe_unused]] void ask(Request r) {
  std::lock_guard<std::mutex> lock(sLock);
  sAsked.push_back(std::move(r));
  sWaiting = static_cast<int>(sAsked.size());
}

// Linux: the system's picker answered. An error: ours, for the same caller; anything else goes on to it
[[maybe_unused]] void SDLCALL systemAnswered(void* p, const char* const* files, int filter) {
  Request* r = static_cast<Request*>(p);
  if (files == nullptr) {
    std::printf("[browse] the system's file picker can't open (%s): Paper Cut's own\n", SDL_GetError());
    std::fflush(stdout);
    sSystemFailed = true;
    ask(*r);
  } else {
    r->callback(r->userdata, files, filter);
  }
  delete r;
}

void show(const std::vector<std::string>& candidates, const std::string& focusName) {
  if (b.job) {
    b.job->stop = true; // (one stuck on a drive that has gone ends by itself, its answer unread)
  }
  b.job = std::make_shared<Job>();
  b.wanted.clear();
  for (const std::string& c : candidates) {
    if (!c.empty()) {
      b.wanted = c;
      break;
    }
  }
  b.focusName = focusName;
  b.places = false;
  b.said.clear();
  b.replace.clear();
  portDetach(
      [](std::shared_ptr<Job> job, std::vector<std::string> from, std::string patterns) {
        job->listing = fb::list(from, patterns, &job->stop);
        job->done = true;
      },
      b.job, candidates, b.req.patterns);
}

void goTo(const std::string& dir, const std::string& focusName = std::string()) {
  if (!b.dir.empty() && b.dir != dir) {
    const bool on = b.row >= 0 && b.row < static_cast<int>(b.rows.size());
    b.before.emplace_back(b.dir, on ? b.list.entries[static_cast<size_t>(b.rows[static_cast<size_t>(b.row)])].name
                                    : std::string());
  }
  show({dir}, focusName);
}

void findPlaces() {
  if (b.placesJob) {
    b.placesJob->stop = true;
  }
  b.placesJob = std::make_shared<Job>();
  portDetach(
      [](std::shared_ptr<Job> job, std::string home, std::string own) {
        fb::places(home, own, {}, [&](const fb::Place& p) {
          std::lock_guard<std::mutex> lock(job->lock);
          job->found.push_back(p);
        });
        job->done = true;
      },
      b.placesJob, homeFolder(), ownFolder());
}

void showPlaces() {
  if (!b.places) {
    findPlaces(); // (looked for again each time: a drive plugged in just now)
  }
  b.places = true;
  b.focusRow = 0;
  b.said.clear();
  say("places");
}

void goUp() {
  if (b.places) {
    return;
  }
  const std::string at = b.wanted.empty() ? b.dir : b.wanted;
  const std::string up = fb::parentOf(at);
  if (up.empty()) {
    showPlaces();
  } else {
    goTo(up, fb::lastName(at)); // (the cursor on the folder come from)
  }
}

void fillRows() {
  b.rows.clear();
  b.kept = 0;
  for (size_t i = 0; i < b.list.entries.size(); i++) {
    const fb::Entry& e = b.list.entries[i];
    if (!e.folder && b.req.kind == kFolder) {
      continue;
    }
    if (e.match || b.all) {
      b.rows.push_back(static_cast<int>(i));
    } else if (!e.folder) {
      b.kept++;
    }
  }
}

void open(Request r) {
  const bool wasUp = b.up;
  b = Browser();
  b.up = true;
  b.req = std::move(r);
  if (!wasUp && !sRestore) {
    ImGuiContext& g = *ImGui::GetCurrentContext();
    sFocus = g.NavWindow;
    sPopups.swap(g.OpenPopupStack);
  }
  sRestore = false;
  std::vector<std::string> from;
  bool only = false;
  if (const char* test = SDL_getenv("TTYD_PICKER_START"); test != nullptr && testing()) {
    only = test[0] == '!';
    from.push_back(slashes(test + (only ? 1 : 0)));
  }
  if (b.req.kind == kSave) {
    // (a "save as" gives the file's name, with no folder)
    std::snprintf(b.name, sizeof(b.name), "%s", fb::lastName(slashes(b.req.start)).c_str());
  } else if (!b.req.start.empty()) {
    from.push_back(slashes(b.req.start));
  }
  from.push_back(slashes(portfile::readFile(lastFile())));
  from.push_back(homeFolder());
  from.push_back(ownFolder());
  from.push_back("/");
  if (only) {
    from.resize(1);
  }
  show(from, std::string());
  say(b.req.kind == kFolder ? "asked for a folder" : b.req.kind == kSave ? "asked where to save" : "asked for a file");
}

// the browser closed; what was asked
Request close() {
  if (b.job) {
    b.job->stop = true;
  }
  if (b.placesJob) {
    b.placesJob->stop = true;
  }
  Request r = std::move(b.req);
  b = Browser();
  sRestore = true;
  return r;
}

// the browser closed, then the answer given (last: the caller may ask again)
void finish(const std::vector<std::string>& paths) {
  const Request r = close();
  if (!paths.empty()) {
    const std::string folder = r.kind == kFolder ? paths[0] : fb::parentOf(paths[0]);
    if (folder != slashes(portfile::readFile(lastFile()))) {
      portfile::writeAll(lastFile(), folder, portfile::kNoSync);
    }
  }
  if (paths.empty()) {
    say("cancelled");
  }
  std::vector<const char*> files;
  for (const std::string& p : paths) {
    say("chosen", p);
    files.push_back(p.c_str());
  }
  files.push_back(nullptr);
  r.callback(r.userdata, files.data(), -1);
}

// System picker: the browser closed and the same question put to the system's own, whose answer (a choice, a cancel or
// an error) is the caller's
void handOver() {
  struct Asked {
    Request r;
    std::vector<SDL_DialogFileFilter> filters; // (SDL wants them kept until it answers)
  };
  if (b.req.kind == kSave && b.name[0] != '\0') {
    b.req.start = b.name; // (the name as typed here)
  }
  Asked* a = new Asked{close(), {}};
  for (const auto& f : a->r.filters) {
    a->filters.push_back({f.first.c_str(), f.second.c_str()});
  }
  say("handed over to the system's picker");
  const SDL_DialogFileCallback answered = [](void* p, const char* const* files, int filter) {
    Asked* done = static_cast<Asked*>(p);
    done->r.callback(done->r.userdata, files, filter);
    delete done;
  };
  SDL_Window* window = SDL_GetKeyboardFocus();
  const char* start = a->r.start.empty() ? nullptr : a->r.start.c_str();
  const int count = static_cast<int>(a->filters.size());
  if (a->r.kind == kFolder) {
    portShowSystemOpenFolderDialog(answered, a, window, start, a->r.many);
  } else if (a->r.kind == kSave) {
    portShowSystemSaveFileDialog(answered, a, window, a->filters.data(), count, start);
  } else {
    portShowSystemOpenFileDialog(answered, a, window, a->filters.data(), count, start, a->r.many);
  }
}

void goBack() {
  if (b.places) {
    b.places = false;
    b.focusRow = b.row;
  } else if (!b.before.empty()) {
    const std::pair<std::string, std::string> to = b.before.back();
    b.before.pop_back();
    show({to.first}, to.second); // (the cursor where it was)
  } else {
    finish({});
  }
}

void takeListing() {
  // (not in the window's first frames: Dear ImGui puts its own first focus then, over the row's)
  if (!b.job || !b.job->done || b.frames < 3) {
    return;
  }
  b.list = std::move(b.job->listing);
  b.job.reset();
  b.dir = b.list.dir;
  b.wanted.clear();
  if (!b.list.ok) {
    b.list.entries.clear();
    b.said = portTr(b.list.denied ? "No permission to open this folder." : "This folder can't be opened.");
  } else if (b.list.cut) {
    b.said = portTr("This folder has too many files to show them all.");
  }
  if (b.focusName.empty()) {
    b.focusName = b.list.focus;
  }
  fillRows();
  b.focusRow = b.row = 0;
  for (size_t i = 0; i < b.rows.size(); i++) {
    if (!b.focusName.empty() && b.list.entries[static_cast<size_t>(b.rows[i])].name == b.focusName) {
      b.focusRow = b.row = static_cast<int>(i);
      break;
    }
  }
  if (testing()) {
    std::printf("[browse] folder %s: %s, %d rows, %d left out\n", b.dir.c_str(),
                b.list.ok ? "read" : b.list.denied ? "no permission" : "can't be opened",
                static_cast<int>(b.rows.size()), b.kept);
    std::fflush(stdout);
  }
}

// the main button: this folder, the files ticked, the name to save under
void mainPress() {
  if (b.places || b.job || !b.list.ok) {
    return;
  }
  if (b.req.kind == kFolder) {
    finish({b.dir});
    return;
  }
  if (b.req.kind == kFile) {
    if (!b.ticked.empty()) {
      finish(std::vector<std::string>(b.ticked.begin(), b.ticked.end()));
    }
    return;
  }
  std::string name = b.name;
  while (!name.empty() && name.back() == ' ') {
    name.pop_back();
  }
  if (!fb::goodName(name)) {
    b.said = portTr("That name can't be used for a file.");
    return;
  }
  if (name.find('.') == std::string::npos && !b.req.patterns.empty()) {
    name += "." + b.req.patterns.substr(0, b.req.patterns.find(';'));
  }
  for (const fb::Entry& e : b.list.entries) {
    if (SDL_strcasecmp(e.name.c_str(), name.c_str()) != 0) {
      continue;
    }
    if (e.folder) {
      b.said = portTr("That name can't be used for a file.");
      return;
    }
    if (b.replace != name) {
      b.replace = name;
      b.said = portTr("A file with this name is already here. Press again to replace it.");
      return;
    }
  }
  const std::string path = fb::joined(b.dir, name);
  if (b.list.cut && b.replace != name && SDL_GetPathInfo(path.c_str(), nullptr)) { // not a picked path: ours, unseen in the list
    b.replace = name;
    b.said = portTr("A file with this name is already here. Press again to replace it.");
    return;
  }
  finish({path});
}

void pressRow(int i) {
  b.row = i;
  const fb::Entry e = b.list.entries[static_cast<size_t>(b.rows[static_cast<size_t>(i)])];
  const std::string path = fb::joined(b.dir, e.name);
  if (e.folder) {
    goTo(path);
  } else if (b.req.kind == kSave) {
    std::snprintf(b.name, sizeof(b.name), "%s", e.name.c_str());
    b.replace.clear();
  } else if (b.req.many) {
    if (b.ticked.erase(path) == 0) {
      b.ticked.insert(path);
    }
  } else {
    finish({path});
  }
}

// text on one line in w, cut at its start (a path) or its end (a name) with "..."
std::string fitted(const std::string& text, float w, bool fromStart) {
  if (ImGui::CalcTextSize(text.c_str(), text.c_str() + text.size()).x <= w) {
    return text;
  }
  // whole letters only
  std::vector<size_t> at;
  for (size_t i = 0; i < text.size(); i++) {
    if ((static_cast<unsigned char>(text[i]) & 0xC0) != 0x80) {
      at.push_back(i);
    }
  }
  at.push_back(text.size());
  size_t lo = 0, hi = at.size() - 1; // letters kept
  while (lo < hi) {
    const size_t mid = (lo + hi + 1) / 2;
    const std::string s = fromStart ? "..." + text.substr(at[at.size() - 1 - mid]) : text.substr(0, at[mid]) + "...";
    if (ImGui::CalcTextSize(s.c_str(), s.c_str() + s.size()).x <= w) {
      lo = mid;
    } else {
      hi = mid - 1;
    }
  }
  return fromStart ? "..." + text.substr(at[at.size() - 1 - lo]) : text.substr(0, at[lo]) + "...";
}

enum class Icon { Folder, File, Place, Tick, NoTick };

void drawIcon(ImDrawList* dl, Icon icon, ImVec2 at, float h) {
  const float w = h * 1.1f, line = std::max(1.f, h * 0.08f);
  const ImU32 ink = IM_COL32(86, 40, 30, 255);
  if (icon == Icon::Folder || icon == Icon::Place) {
    const ImU32 face = icon == Icon::Folder ? kGold : IM_COL32(120, 170, 220, 255);
    dl->AddRectFilled(ImVec2(at.x, at.y + h * 0.1f), ImVec2(at.x + w * 0.5f, at.y + h * 0.4f), face, h * 0.1f);
    dl->AddRect(ImVec2(at.x, at.y + h * 0.1f), ImVec2(at.x + w * 0.5f, at.y + h * 0.4f), ink, h * 0.1f, 0, line);
    dl->AddRectFilled(ImVec2(at.x, at.y + h * 0.25f), ImVec2(at.x + w, at.y + h * 0.9f), face, h * 0.1f);
    dl->AddRect(ImVec2(at.x, at.y + h * 0.25f), ImVec2(at.x + w, at.y + h * 0.9f), ink, h * 0.1f, 0, line);
  } else if (icon == Icon::File) {
    const ImVec2 p0(at.x + w * 0.15f, at.y + h * 0.05f), p1(at.x + w * 0.85f, at.y + h * 0.95f);
    dl->AddRectFilled(p0, p1, IM_COL32(255, 255, 255, 255), h * 0.06f);
    dl->AddRect(p0, p1, ink, h * 0.06f, 0, line);
    for (int i = 0; i < 3; i++) {
      const float y = at.y + h * (0.3f + 0.2f * static_cast<float>(i));
      dl->AddLine(ImVec2(at.x + w * 0.3f, y), ImVec2(at.x + w * 0.7f, y), IM_COL32(170, 140, 110, 255), line);
    }
  } else {
    const ImVec2 p0(at.x + w * 0.1f, at.y + h * 0.1f), p1(at.x + w * 0.9f, at.y + h * 0.9f);
    dl->AddRectFilled(p0, p1, IM_COL32(255, 255, 255, 255), h * 0.12f);
    dl->AddRect(p0, p1, ink, h * 0.12f, 0, line);
    if (icon == Icon::Tick) {
      dl->AddLine(ImVec2(at.x + w * 0.25f, at.y + h * 0.5f), ImVec2(at.x + w * 0.45f, at.y + h * 0.72f), kCurtain, line * 2.f);
      dl->AddLine(ImVec2(at.x + w * 0.45f, at.y + h * 0.72f), ImVec2(at.x + w * 0.78f, at.y + h * 0.25f), kCurtain, line * 2.f);
    }
  }
}

// one row; true when pressed
bool row(int i, const std::string& text, Icon icon, float h, float scale) {
  ImGui::PushID(i);
  const ImVec2 at = ImGui::GetCursorScreenPos();
  const float w = ImGui::GetContentRegionAvail().x;
  const bool pressed = launcherRow("##row", false, h, scale);
  ImGui::NewLine(); // (launcherRow leaves the cursor on the row's line, for its contents: drawn by hand here)
  ImGui::PopID();
  const float icons = h * 0.62f, x = at.x + 42.f * scale;
  ImDrawList* dl = ImGui::GetWindowDrawList();
  drawIcon(dl, icon, ImVec2(x, at.y + (h - icons) * 0.5f), icons);
  const float left = x + icons * 1.1f + 8.f * scale;
  const std::string s = fitted(text, at.x + w - left - 6.f * scale, icon == Icon::Place);
  dl->AddText(ImVec2(left, at.y + (h - ImGui::GetFontSize()) * 0.5f), kInk, s.c_str(), s.c_str() + s.size());
  return pressed;
}

std::string placeName(const fb::Place& p) {
  const std::string path = fb::shown(p.path);
  switch (p.kind) {
  case fb::PlaceKind::Home: return std::string(portTr("Home folder")) + "  " + path;
  case fb::PlaceKind::Own: return std::string(portTr("Paper Cut's folder")) + "  " + path;
  case fb::PlaceKind::Games: return std::string(portTr("Games")) + "  " + path;
  case fb::PlaceKind::Network: return std::string(portTr("Network")) + "  " + path;
  default: return std::string(portTr("Drive")) + "  " + path;
  }
}

} // namespace

#if PORT_OWN_PICKER
extern "C" int portPickerOursFirst(void) {
  return forced() || gameMode() || sSystemFailed || padAsked() ? 1 : 0;
}

extern "C" void portPickerSystemFailed(void) {
#if defined(__linux__)
  sSystemFailed = true;
#endif
}

extern "C" int portPickerOurs(int kind, SDL_DialogFileCallback* callback, void** userdata,
                              const SDL_DialogFileFilter* filters, int nfilters, const char* start, bool allow_many) {
  if (portOffscreen() && !testing()) {
    return 0;
  }
  const bool first = portPickerOursFirst() != 0;
#if !defined(__linux__)
  if (!first) {
    say("the system's picker"); // (asked by mouse, keyboard or touch; an error is the caller's to say)
    return 0;
  }
#endif
  Request r;
  r.kind = kind;
  r.callback = *callback;
  r.userdata = *userdata;
  r.many = allow_many && kind == PORT_PICK_FILE;
  r.start = start != nullptr ? start : "";
#if !defined(__linux__)
  r.system = !forced() && !gameMode();
#endif
  for (int i = 0; i < nfilters && filters != nullptr; i++) {
    const std::string p = filters[i].pattern != nullptr ? filters[i].pattern : "";
    r.filters.emplace_back(filters[i].name != nullptr ? filters[i].name : p, p);
    if (!p.empty() && p != "*") { // (every kind asked for at once; "all files" is the browser's own choice)
      r.patterns += (r.patterns.empty() ? "" : ";") + p;
    }
  }
  if (first) {
    ask(std::move(r));
    return 1;
  }
  *callback = systemAnswered;
  *userdata = new Request(std::move(r));
  return 0;
}
#endif

// (closed, what it covered not back yet: still its frame)
bool portFileBrowserShown() { return b.up || sRestore || sWaiting > 0; }

bool portFileBrowserFrame() {
  if (ImGui::GetCurrentContext() == nullptr) {
    return false;
  }
  if (!b.up && sWaiting > 0) {
    Request r;
    {
      std::lock_guard<std::mutex> lock(sLock);
      r = std::move(sAsked.front());
      sAsked.pop_front();
      sWaiting = static_cast<int>(sAsked.size());
    }
    open(std::move(r));
  }
  if (!b.up && sRestore) {
    sRestore = false;
    ImGuiContext& g = *ImGui::GetCurrentContext();
    g.OpenPopupStack.swap(sPopups);
    sPopups.clear();
    ImGui::FocusWindow(sFocus); // (and its item: the button the picker was asked with)
    sFocus = nullptr;
  }
  return b.up;
}

bool portFileBrowserKeeps(const void* sdlEvent) {
  if (!portFileBrowserShown()) {
    return false;
  }
  switch (static_cast<const SDL_Event*>(sdlEvent)->type) {
  case SDL_EVENT_KEY_DOWN:
  case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
  case SDL_EVENT_MOUSE_BUTTON_DOWN:
  case SDL_EVENT_MOUSE_WHEEL:
  case SDL_EVENT_TEXT_INPUT:
  case SDL_EVENT_FINGER_DOWN:
  case SDL_EVENT_FINGER_UP:
  case SDL_EVENT_FINGER_MOTION:
  case SDL_EVENT_FINGER_CANCELED: return true;
  default: return false; // (a key or button let go goes on: it may have been held from before)
  }
}

void portFileBrowserDraw(ImVec2 min, ImVec2 max, float scale, bool pad, void (*placed)()) {
  takeListing();
  // the top button is Up a folder here: kept from Dear ImGui's navigation, which presses the item under the cursor with
  // it too (the file was chosen)
  ImGui::SetKeyOwner(ImGuiKey_GamepadFaceUp, ImHashStr("file_browser_up"));
  const bool save = b.req.kind == kSave, folder = b.req.kind == kFolder;
  ImGui::SetNextWindowPos(min, ImGuiCond_Always);
  ImGui::SetNextWindowSize(ImVec2(max.x - min.x, max.y - min.y), ImGuiCond_Always);
  if (b.frames++ < 2) {
    ImGui::SetNextWindowFocus();
  }
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(22.f * scale, 14.f * scale));
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(10.f * scale, 5.f * scale));
  ImGui::Begin("file_browser", nullptr,
               ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                   ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoDocking);
  if (placed != nullptr) {
    placed();
  }
  ImGui::PushFont(gLauncherFonts.body);
  launcherPaperCard(ImGui::GetWindowDrawList(), min, max, scale);

  ImGui::PushFont(gLauncherFonts.heading);
  ImGui::TextUnformatted(folder        ? portTr("Choose a folder")
                         : save        ? portTr("Choose where to save")
                         : b.req.many  ? portTr("Choose files")
                                       : portTr("Choose a file"));
  ImGui::PopFont();
  const float width = ImGui::GetContentRegionAvail().x;
  const std::string at = b.places ? std::string(portTr("Places")) : fb::shown(b.wanted.empty() ? b.dir : b.wanted);
  ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
  ImGui::TextUnformatted(fitted(at, width, true).c_str());
  ImGui::PopStyleColor();
  bool typing = false;
  if (save) {
    ImGui::SetNextItemWidth(std::min(width * 0.7f, 460.f * scale));
    if (ImGui::InputText(portTrLabel("Name##fb_name"), b.name, sizeof(b.name))) {
      b.replace.clear();
      b.said.clear();
    }
    typing = ImGui::IsItemActive();
    portLauncherTestItemHere("fb_name");
  }

  // the buttons under the list, in as many lines as they need
  struct Button {
    enum What { Main, Up, Places, All, System, Cancel } what;
    std::string label;
    const char* test;
    bool on;
  };
  std::vector<Button> buttons;
  const bool ready = !b.places && !b.job && b.list.ok;
  if (folder) {
    buttons.push_back({Button::Main, portTrLabel("Use this folder##fb_main"), "fb_main", ready});
  } else if (save) {
    buttons.push_back({Button::Main, portTrLabel(b.replace.empty() ? "Save here##fb_main" : "Replace it##fb_main"),
                       "fb_main", ready && b.name[0] != '\0'});
  } else if (b.req.many) {
    char text[96];
    std::snprintf(text, sizeof(text), portTr("Choose (%d)"), static_cast<int>(b.ticked.size()));
    buttons.push_back({Button::Main, std::string(text) + "###fb_main", "fb_main", ready && !b.ticked.empty()});
  }
  buttons.push_back({Button::Up, portTrLabel("Up a folder##fb_up"), "fb_up", !b.places});
  buttons.push_back({Button::Places, portTrLabel("Places##fb_places"), "fb_places", !b.places});
  if (!folder) {
    buttons.push_back({Button::All, portTrLabel(b.all ? "Show fewer files##fb_all" : "Show all files##fb_all"),
                       "fb_all", !b.places});
  }
  if (b.req.system) {
    buttons.push_back({Button::System, portTrLabel("System picker##fb_system"), "fb_system", true});
  }
  buttons.push_back({Button::Cancel, portTrLabel("Cancel##fb_cancel"), "fb_cancel", true});
  const float gap = 14.f * scale, buttonH = ImGui::GetTextLineHeight() + 16.f * scale;
  const auto buttonW = [&](const Button& x) {
    return ImGui::CalcTextSize(x.label.c_str(), ImGui::FindRenderedTextEnd(x.label.c_str())).x + 28.f * scale;
  };
  int lines = 1;
  float x = 0.f;
  for (const Button& u : buttons) {
    const float w = buttonW(u);
    if (x > 0.f && x + w > width) {
      lines++;
      x = 0.f;
    }
    x += w + gap;
  }
  const float promptsH = pad ? 26.f * scale : 0.f;
  const float saidH = ImGui::GetTextLineHeightWithSpacing();
  const float under = saidH + static_cast<float>(lines) * (buttonH + ImGui::GetStyle().ItemSpacing.y) +
                      (pad ? promptsH + ImGui::GetStyle().ItemSpacing.y : 0.f);

  const float rowH = std::max(ImGui::GetTextLineHeight() + 10.f * scale, 30.f * scale);
  int press = -1; // (acted on after the window: a press changes the list being drawn)
  int count = 0, page = 1;
  bool inList = false;
  static int placesRow = 0; // (the places' own row: the folder's is kept for the way back)
  std::string placeTo;
  ImGui::BeginChild("fb_list", ImVec2(0, std::max(rowH * 2.f, ImGui::GetContentRegionAvail().y - under)),
                    ImGuiChildFlags_NavFlattened, ImGuiWindowFlags_NoBackground);
  // (a held scroll bar is a press however it moves, not a finger's scroll)
  if (const ImGuiWindow* w = ImGui::GetCurrentWindow(); w->ScrollbarY) {
    const ImRect bar = ImGui::GetWindowScrollbarRect(ImGui::GetCurrentWindow(), ImGuiAxis_Y);
    portUiTouchHoldArea(bar.Min.x, bar.Min.y, bar.Max.x, bar.Max.y);
  }
  std::vector<fb::Place> found;
  bool looking = false;
  if (b.places && b.placesJob) {
    std::lock_guard<std::mutex> lock(b.placesJob->lock);
    found = b.placesJob->found;
    looking = !b.placesJob->done;
  }
  count = b.places ? static_cast<int>(found.size()) : b.job ? 0 : static_cast<int>(b.rows.size());
  page = std::max(1, static_cast<int>(ImGui::GetWindowHeight() / rowH) - 1);
  if (b.focusRow >= count && count > 0) {
    b.focusRow = count - 1;
  }
  ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(ImGui::GetStyle().ItemSpacing.x, 0.f));
  ImGuiListClipper clipper;
  clipper.Begin(count, rowH);
  if (b.focusRow >= 0 && b.focusRow < count) {
    clipper.IncludeItemByIndex(b.focusRow);
  }
  while (clipper.Step()) {
    for (int i = clipper.DisplayStart; i < clipper.DisplayEnd; i++) {
      bool pressed;
      if (b.places) {
        pressed = row(i, placeName(found[static_cast<size_t>(i)]), Icon::Place, rowH, scale);
        if (pressed) {
          placeTo = found[static_cast<size_t>(i)].path;
        }
      } else {
        const fb::Entry& e = b.list.entries[static_cast<size_t>(b.rows[static_cast<size_t>(i)])];
        const Icon icon = e.folder     ? Icon::Folder
                          : b.req.many ? (b.ticked.count(fb::joined(b.dir, e.name)) ? Icon::Tick : Icon::NoTick)
                                       : Icon::File;
        pressed = row(i, fb::shown(e.name), icon, rowH, scale);
        if (pressed) {
          press = i;
        }
      }
      // (at once, not FocusItem, which asks for the next frame: the button that still has the cursor is drawn after the
      // list, in the window around it, and Dear ImGui drops what was asked when it moves back to that window)
      if (i == b.focusRow) {
        ImGuiContext& g = *ImGui::GetCurrentContext();
        const bool cursor = pad || g.NavCursorVisible, lit = pad || g.NavHighlightItemUnderNav;
        ImGui::SetFocusID(ImGui::GetItemID(), ImGui::GetCurrentWindow());
        ImGui::SetNavCursorVisible(cursor);
        g.NavHighlightItemUnderNav = lit; // (the glove points at it, as after a move)
        ImGui::SetScrollHereY(0.5f);
        b.focusRow = -1;
      }
      if (!b.places && ImGui::IsItemFocused()) {
        b.row = i;
      }
      if (ImGui::IsItemFocused()) {
        placesRow = i;
        inList = true;
      }
      if (i < 12) {
        char id[24];
        std::snprintf(id, sizeof(id), "fb_row%d", i);
        portLauncherTestItemHere(id);
      }
    }
  }
  ImGui::PopStyleVar();
  if (count == 0) {
    const char* text = b.job || looking ? portTr("Looking at the folder...")
                       : !b.list.ok     ? (b.req.system ? portTr("Try System picker instead.") : "")
                       : b.kept > 0     ? portTr("No files of the right kind here.")
                       : folder         ? portTr("No folders in here.")
                                        : portTr("Nothing in here.");
    ImGui::TextWrapped("%s", text);
    if (!b.job && !looking && b.focusRow >= 0) { // (no row to be on: the buttons)
      b.focusButtons = true;
      b.focusSystem = b.req.system && !b.places && !b.list.ok;
      b.focusRow = -1;
    }
  }
  ImGui::EndChild();

  // a line under the list: what went wrong, the kinds looked for
  std::string line = b.said;
  if (line.empty() && !b.places && !folder && !b.all && !b.req.patterns.empty()) {
    line = "." + b.req.patterns;
    for (size_t i = 0; (i = line.find(';', i)) != std::string::npos; i += 2) {
      line.replace(i, 1, "  .");
    }
  }
  ImGui::PushStyleColor(ImGuiCol_Text, b.said.empty() ? ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled)
                                                      : ImGui::ColorConvertU32ToFloat4(kCurtain));
  ImGui::TextUnformatted(fitted(line, width, false).c_str());
  ImGui::PopStyleColor();

  int hit = -1;
  x = 0.f;
  for (size_t i = 0; i < buttons.size(); i++) {
    const Button& u = buttons[i];
    const float w = buttonW(u);
    if (i > 0) {
      if (x + w <= width) {
        ImGui::SameLine(0, gap);
      } else {
        x = 0.f;
      }
    }
    x += w + gap;
    ImGui::BeginDisabled(!u.on);
    if (launcherButton(u.label.c_str(), ImVec2(w, buttonH), scale)) {
      hit = u.what;
    }
    ImGui::EndDisabled();
    portLauncherTestItemHere(u.test);
    if (b.focusButtons && u.on && (!b.focusSystem || u.what == Button::System)) {
      ImGui::FocusItem();
      if (pad) {
        ImGui::SetNavCursorVisible(true);
      }
      b.focusButtons = b.focusSystem = false;
    }
  }
  if (pad) {
    std::vector<PortPromptText> prompts = {{PortPrompt::Confirm, portTr("Choose")}, {PortPrompt::Back, portTr("Back")}};
    if (folder) {
      prompts.push_back({PortPrompt::Start, portTr("Use this folder")});
    } else if (save) {
      prompts.push_back({PortPrompt::Start, portTr("Save here")});
    } else if (b.req.many) {
      prompts.push_back({PortPrompt::Start, portTr("Done")});
    }
    prompts.push_back({PortPrompt::Top, portTr("Up a folder")});
    prompts.push_back({PortPrompt::Third, portTr("Places")});
    prompts.push_back({PortPrompt::Shoulders, portTr("Page")});
    const ImVec2 p = ImGui::GetCursorScreenPos();
    portLauncherPromptRow(prompts.data(), static_cast<int>(prompts.size()), p, ImVec2(p.x + width, p.y + promptsH),
                          scale, kInk);
  }

  // the keys and buttons for the whole page (not while the name is typed in: they are its, or the on-screen keyboard's)
  const bool busy = typing || b.typing || portPadKeyboardShown() != 0;
  b.typing = typing;
  const bool fresh = b.frames <= 2; // (the press that asked for the browser)
  enum { kNothing, kUp, kBack } go = kNothing;
  if (!busy && !fresh) {
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsMouseClicked(3)) {
      go = kBack;
    } else if (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceUp, false) || ImGui::IsKeyPressed(ImGuiKey_Backspace, false)) {
      go = kUp;
    } else if (portMenuUiPressed(PORT_MENU_THIRD) != 0) {
      hit = Button::Places;
    } else if (ImGui::IsKeyPressed(ImGuiKey_GamepadStart, false)) {
      hit = Button::Main;
    } else if (count > 0 && ImGui::IsKeyPressed(ImGuiKey_GamepadL1)) {
      b.focusRow = std::max(0, (b.places ? placesRow : b.row) - page);
    } else if (count > 0 && ImGui::IsKeyPressed(ImGuiKey_GamepadR1)) {
      b.focusRow = std::min(count - 1, (b.places ? placesRow : b.row) + page);
    } else if (inList && (ImGui::IsKeyPressed(ImGuiKey_RightArrow, false) ||
                          ImGui::IsKeyPressed(ImGuiKey_GamepadDpadRight, false))) {
      b.focusButtons = true; // (from anywhere in a long list to the buttons)
    }
  }
  ImGui::PopFont();
  ImGui::End();
  ImGui::PopStyleVar(2);

  if (!placeTo.empty()) {
    goTo(placeTo);
  } else if (press >= 0) {
    pressRow(press);
  } else if (go == kBack) {
    launcherSound(LauncherSound::Back);
    goBack();
  } else if (go == kUp || hit == Button::Up) {
    goUp();
  } else if (hit == Button::Places) {
    showPlaces();
  } else if (hit == Button::All) {
    b.all = !b.all;
    fillRows();
    b.row = 0; // (the cursor stays on the button; the list from its top)
    say(b.all ? "all files shown" : "the kinds asked for shown");
  } else if (hit == Button::Main) {
    mainPress();
  } else if (hit == Button::System) {
    handOver();
  } else if (hit == Button::Cancel) {
    finish({});
  }
}
