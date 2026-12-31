// Texture packs by game (port/settings/texpack_games.h): which games count (TTYD and the linked ones), where a linked
// game's packs are, which are off, what a download names itself for, and Installed's list of the linked games' packs.
#include "../texpack_games.h"
#include "../file_util.h"
#include "../mods_archive.h"

#include "port/mods.h"
#include "port/pm64.h"
#include "port/settings.h"
#include "port/spm.h"
#include "port/sticker_star.h"
#include "port/tr.h"
#include "port/ui_click.h"

#include <SDL3/SDL.h>
#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace texgames {

// (the folder names: linkedtex's loader reads the same ones; change them here only)
const Game kTexGames[kCount] = {
    {"ttyd", "TTYD", 7030, ""},
    {"pm64", "Paper Mario", 8116, "pm64"},
    {"spm", "Super Paper Mario", 6576, "spm"},
    {"ss", "Sticker Star", 6571, "ss"},
};

namespace {

std::string lower(std::string s) {
  std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
  return s;
}

std::string userDir() {
  std::string s = portSettingsUserPath() != nullptr ? portSettingsUserPath() : ".";
  while (!s.empty() && (s.back() == '/' || s.back() == '\\')) {
    s.pop_back();
  }
  return s;
}

// the tests' linked games ($TTYD_TEXBROWSE_LINKED, only beside a test listing)
bool testLinked(int game) {
  static const std::string sWords = [] {
    const char* api = SDL_getenv("TTYD_MODBROWSE_API");
    const char* list = SDL_getenv("TTYD_TEXBROWSE_LINKED");
    return api == nullptr || api[0] == '\0' || list == nullptr ? std::string() : std::string(",") + list + ",";
  }(); // (read once: asked every frame)
  return !sWords.empty() && sWords.find(std::string(",") + kTexGames[game].key + ",") != std::string::npos;
}

std::string offFile(int game) { return userDir() + "/texture_packs_" + kTexGames[game].folder + ".txt"; }

std::set<std::string> readOff(int game) {
  std::set<std::string> out;
  bool read = false; // (there and not to be read now: none is written over it, writeAll)
  const std::string text = portfile::readKept(offFile(game), read);
  size_t at = 0;
  while (at < text.size()) {
    size_t end = text.find('\n', at);
    end = end == std::string::npos ? text.size() : end;
    std::string line = text.substr(at, end - at);
    at = end + 1;
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) {
      line.pop_back();
    }
    if (!line.empty() && line[0] != '#') {
      out.insert(line);
    }
  }
  return out;
}

void writeOff(int game, const std::set<std::string>& off) {
  std::string text = std::string("# Paper Cut: ") + kTexGames[game].name +
                     "'s texture packs turned off (Mods > Installed), one a line\n";
  for (const std::string& name : off) {
    text += name + "\n";
  }
  portfile::writeAll(offFile(game), text.data(), text.size(), portfile::kNoSync);
}

// a path's parts, lower case and as they are ("R8PE01/tex1_..." -> "R8PE01", "tex1_...")
int guessFromNames(const std::vector<std::string>& paths) {
  for (const std::string& p : paths) {
    size_t at = 0;
    while (at <= p.size()) {
      size_t end = p.find_first_of("/\\", at);
      end = end == std::string::npos ? p.size() : end;
      const std::string part = p.substr(at, end - at);
      at = end + 1;
      // Dolphin's packs sit in a folder named by the game's ID: R8PE01, R8PP01, R8PJ01, R8PK01
      if (part.size() == 6 && part.compare(0, 3, "R8P") == 0 && std::isupper(static_cast<unsigned char>(part[3])) &&
          std::isdigit(static_cast<unsigned char>(part[4])) && std::isdigit(static_cast<unsigned char>(part[5]))) {
        return byKey("spm");
      }
      // the N64 plugins' hi-res packs: a "PAPER MARIO" folder, its files "PAPER MARIO#<crc>#..."
      const std::string l = lower(part);
      if (l == "paper mario" || l.rfind("paper mario#", 0) == 0) {
        return byKey("pm64");
      }
    }
  }
  return 0;
}

void listTree(const std::string& dir, const std::string& rel, int depth, std::vector<std::string>& out) {
  if (depth > 3 || out.size() > 400) {
    return;
  }
  struct Ctx {
    std::vector<std::string> names;
  } ctx;
  SDL_EnumerateDirectory(
      dir.c_str(),
      [](void* user, const char*, const char* name) -> SDL_EnumerationResult {
        static_cast<Ctx*>(user)->names.emplace_back(name);
        return SDL_ENUM_CONTINUE;
      },
      &ctx);
  for (const std::string& name : ctx.names) {
    const std::string path = dir + "/" + name;
    if (portfile::isLink(path)) {
      continue; // (never followed)
    }
    out.push_back(rel + name);
    SDL_PathInfo info;
    if (SDL_GetPathInfo(path.c_str(), &info) && info.type == SDL_PATHTYPE_DIRECTORY) {
      listTree(path, rel + name + "/", depth + 1, out);
    }
  }
}

// --- Installed's list ---

struct Installed {
  int game = 0;
  std::string name; // its folder or zip name
  bool on = true;
};
std::vector<Installed> sInstalled;
Uint64 sReadAt = 0;
std::string sSaid; // what the list was logged as

void readInstalled() {
  if (sReadAt != 0 && SDL_GetTicks() - sReadAt < 1500) {
    return;
  }
  sReadAt = SDL_GetTicks();
  std::vector<Installed> list;
  for (int g = 1; g < kCount; g++) {
    std::vector<std::string> names;
    SDL_EnumerateDirectory(
        dir(g).c_str(),
        [](void* user, const char*, const char* name) -> SDL_EnumerationResult {
          static_cast<std::vector<std::string>*>(user)->emplace_back(name);
          return SDL_ENUM_CONTINUE;
        },
        &names);
    std::sort(names.begin(), names.end(), [](const std::string& a, const std::string& b) { return lower(a) < lower(b); });
    const std::set<std::string> off = names.empty() ? std::set<std::string>() : readOff(g);
    for (const std::string& name : names) {
      const std::string path = dir(g) + "/" + name;
      SDL_PathInfo info;
      if (name.empty() || name[0] == '.' || !SDL_GetPathInfo(path.c_str(), &info)) {
        continue;
      }
      const bool zip = info.type == SDL_PATHTYPE_FILE && lower(name).size() > 4 &&
                       lower(name).compare(name.size() - 4, 4, ".zip") == 0;
      if (info.type != SDL_PATHTYPE_DIRECTORY && !zip) {
        continue;
      }
      list.push_back({g, name, off.count(name) == 0});
    }
  }
  sInstalled = std::move(list);
  std::string said;
  for (const Installed& p : sInstalled) {
    said += std::string(" ") + kTexGames[p.game].key + "/" + p.name + (p.on ? " on" : " off") + ";";
  }
  if (said != sSaid) {
    sSaid = said;
    std::printf("[texgames] installed %d:%s\n", int(sInstalled.size()), said.c_str());
    std::fflush(stdout);
  }
}

void setOn(const Installed& p, bool on) {
  std::set<std::string> off = readOff(p.game);
  if (on) {
    off.erase(p.name);
  } else {
    off.insert(p.name);
  }
  writeOff(p.game, off);
  std::printf("[texgames] %s/%s %s\n", kTexGames[p.game].key, p.name.c_str(), on ? "on" : "off");
  std::fflush(stdout);
  portModsReloadTextures(); // (the linked games' loader reads the off file again with the rest)
  sReadAt = 0;
}

} // namespace

bool linked(int game) {
  if (game <= 0) {
    return game == 0;
  }
  if (game >= kCount) {
    return false;
  }
  if (testLinked(game)) {
    return true;
  }
  switch (game) {
  case 1: return portPm64Linked() != PM64_NONE;
  case 2: return portSpmLinked() != 0;
  case 3: return portSsOn() != 0;
  default: return false;
  }
}

int byKey(const std::string& key) {
  for (int g = 0; g < kCount; g++) {
    if (key == kTexGames[g].key) {
      return g;
    }
  }
  return -1;
}

std::string dir(int game, bool make) {
  const std::string root = userDir() + "/textures";
  if (game <= 0 || game >= kCount) {
    return root;
  }
  const std::string d = root + "/" + kTexGames[game].folder;
  if (make) {
    SDL_CreateDirectory(d.c_str()); // (the textures folder with it)
  }
  return d;
}

bool isTexturePack(const std::string& category, const std::string& name) {
  const std::string c = lower(category);
  return c == "textures" || c == "texture packs" || c == "texture pack" || c == "skins" || c == "retextures" ||
         lower(name).find("texture") != std::string::npos;
}

int guess(const std::string& path) {
  std::vector<std::string> names;
  std::string base = path;
  std::replace(base.begin(), base.end(), '\\', '/');
  base = base.substr(base.find_last_of('/') + 1);
  names.push_back(base);
  SDL_PathInfo info;
  if (!SDL_GetPathInfo(path.c_str(), &info)) {
    return 0;
  }
  const std::string l = lower(base);
  auto ends = [&](const char* tail) {
    const size_t n = std::strlen(tail);
    return l.size() >= n && l.compare(l.size() - n, n, tail) == 0;
  };
  std::string why;
  if (info.type == SDL_PATHTYPE_DIRECTORY) {
    listTree(path, "", 0, names);
  } else if (ends(".zip")) {
    std::vector<std::pair<std::string, uint32_t>> files;
    if (portModsZipList(path, files, why)) {
      for (size_t i = 0; i < files.size() && i < 400; i++) {
        names.push_back(files[i].first);
      }
    }
  } else if (modarc::archiveName(base)) {
    std::vector<std::pair<std::string, uint64_t>> files;
    if (modarc::list(path, files, why)) {
      for (size_t i = 0; i < files.size() && i < 400; i++) {
        names.push_back(files[i].first);
      }
    }
  }
  return guessFromNames(names);
}

int installedCount() {
  readInstalled();
  return int(sInstalled.size());
}

void drawInstalled(bool inLauncher, float scale) {
  readInstalled();
  if (sInstalled.empty()) {
    return;
  }
  ImGui::Spacing();
  ImGui::TextUnformatted(portTr("Texture packs"));
  ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
  ImGui::TextWrapped("%s", portTr("For your linked games: each one's own textures."));
  ImGui::PopStyleColor();
  const float rowH = std::max(ImGui::GetFrameHeight(), 30.f * scale); // (a finger's size)
  for (const Installed& p : sInstalled) {
    const std::string id = std::string(kTexGames[p.game].key) + "/" + p.name;
    ImGui::PushID(id.c_str());
    const float y = ImGui::GetCursorPosY();
    ImGui::SetCursorPosY(y + (rowH - ImGui::GetFrameHeight()) * 0.5f);
    bool on = p.on;
    bool changed = ImGui::Checkbox("##on", &on);
    if (!changed && portUiClickTake(("texg_on_" + id).c_str())) { // (a test's queued click)
      on = !on;
      changed = true;
    }
    ImGui::SameLine();
    const bool live = linked(p.game);
    if (!p.on || !live) {
      ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    }
    ImGui::SetCursorPosY(y + (rowH - ImGui::GetTextLineHeight()) * 0.5f);
    const std::string shown = lower(p.name).size() > 4 && lower(p.name).compare(p.name.size() - 4, 4, ".zip") == 0
                                  ? p.name.substr(0, p.name.size() - 4)
                                  : p.name; // (a zip pack by its name, as a folder's)
    ImGui::TextUnformatted(shown.c_str());
    if (!p.on || !live) {
      ImGui::PopStyleColor();
    }
    ImGui::SameLine();
    char what[160];
    std::snprintf(what, sizeof(what), portTr("For %s"), portTr(kTexGames[p.game].name));
    std::string line = what;
    if (!live) {
      line += std::string("  ·  ") + portTr("Not linked");
    }
    ImGui::SetCursorPosY(y + (rowH - ImGui::GetTextLineHeight()) * 0.5f);
    ImGui::TextDisabled("%s", line.c_str());
    ImGui::SetCursorPosY(y + rowH + ImGui::GetStyle().ItemSpacing.y);
    ImGui::PopID();
    if (changed) {
      setOn(p, on);
      break; // (the list read again next frame)
    }
  }
  (void)inLauncher;
  ImGui::Separator();
}

} // namespace texgames
