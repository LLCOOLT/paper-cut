// HD texture packs for the linked games' own pictures (port/include/port/linked_tex.h, docs/MODDING.md "Packs for
// the linked games"): textures/pm64, textures/spm and textures/ss, each holding packs (folders or zips) named as
// that game's community packs name their files, so a pack made for an emulator works as it is:
//
//  - Paper Mario 64 (N64): Rice Video's hi-res names, which GLideN64 reads too: <ROM name>#<crc>#<fmt>#<siz>
//    [#<palette crc>]_all.png (or _ciByRGBA, _allciByRGBA, or _rgb with its _a). The crc is Rice's checksum of the
//    texture as the RDP loads it (its rows at the load's padded pitch), the palette's of the entries it uses. A
//    sprite raster's checksum is made from the linked ROM's own bytes as pm64_pc.c makes its texture.
//  - Super Paper Mario (Wii): Dolphin's names. Its models and Pixls are drawn from its own TPLs' texels, which Aurora
//    names as Dolphin does, so a pack's files are registered as they are, for the textures of the TPLs the game is
//    handed (a Wii pack names the textures SPM shares with TTYD too, Toads' and fonts': those stay the TTYD packs').
//  - Sticker Star (3DS): Citra's / Azahar's names, tex1_<w>x<h>_<hash>_<format>[_mip0].png with the new hash
//    (CityHash64 of the level as the 3DS holds it; pack.json's options.use_new_hash), or pack.json's "textures"
//    map; the PNGs flipped as its options.flip_png_files says (true: drawn upright, as Citra dumps them).
//
// A pack's picture for a PM64 or Sticker Star texture is read and made (RGBA8, padded as the texture is) when the
// game makes that texture, and registered by the texture's own name before its first draw: nothing swaps on
// screen. Parsing is defensive: a file that isn't a readable PNG, past 4096 pixels a side or 64 MB is skipped, and
// all the pictures held stay under a budget (256 MB on phones, 1 GB elsewhere). Nothing is downloaded.
//
// Tests: $TTYD_LINKEDTEX_DUMP=<dir> writes each linked texture made, under the name a pack gives it, to
// <dir>/pm64, <dir>/spm (each image of an SPM texture palette handed to the game, palette formats left out) and
// <dir>/ss (once each): the start of a pack (tools/port/gen_linked_test_pack.py makes the tests' packs from them).
#include "../hd/hd_core.h"
#include "../file_util.h"

#include <dolphin/gx.h> // GXTexObj, for aurora/texture.hpp
#include <aurora/texture.hpp>

#include "port/json.h"
#include "port/linked_tex.h"
#include "port/mods.h"
#include "port/safe_path.h"
#include "port/settings.h"

#include <SDL3/SDL.h>

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace {

constexpr const char* kTab = "Mods";
constexpr const char* kKey = "linked_tex";
constexpr int kMaxSide = 4096;
constexpr uint64_t kMaxFile = 64ull << 20;
constexpr size_t kMaxOffers = 40000;
#if defined(__ANDROID__) || (defined(__APPLE__) && TARGET_OS_IPHONE)
constexpr uint64_t kBudget = 256ull << 20;
#else
constexpr uint64_t kBudget = 1024ull << 20;
#endif

enum Game { kPm64 = 0, kSpm = 1, kSs = 2, kGames = 3 };
const char* const kFolder[kGames] = {"pm64", "spm", "ss"};

int* sOn;

std::string lower(std::string s) {
  for (char& c : s) {
    c = char(std::tolower(static_cast<unsigned char>(c)));
  }
  return s;
}
bool endsWith(const std::string& s, const char* tail) {
  const size_t n = std::strlen(tail);
  return s.size() >= n && s.compare(s.size() - n, n, tail) == 0;
}
std::string userPath() {
  const char* p = portSettingsUserPath();
  std::string s = p != nullptr ? p : ".";
  while (!s.empty() && (s.back() == '/' || s.back() == '\\')) {
    s.pop_back();
  }
  return s;
}
std::string baseName(const std::string& rel) { return rel.substr(rel.rfind('/') + 1); }

// ---------------------------------------------------------------- the packs

struct Pack {
  int game = 0;
  std::string id;   // its folder or zip name in textures/<game>; "" the files loose there
  std::string path; // on disk
  bool zip = false;
  std::shared_ptr<const void> zipHandle;
  std::vector<std::string> files; // every file in it (paths in the pack)
  bool ssFlip = true;             // Sticker Star: pack.json's options.flip_png_files
  bool ssNewHash = false;         // and options.use_new_hash
  bool ssConfig = false;          // a pack.json was read
  std::string vroot;              // Super Paper Mario: its registrations' virtual folder
};

bool readPackFile(const Pack& p, const std::string& rel, std::vector<uint8_t>& out) {
  out.clear();
  if (!portPathInside(rel.c_str())) {
    return false;
  }
  if (p.zip) {
    return p.zipHandle != nullptr && portModsZipRead(p.zipHandle.get(), rel, out) && out.size() <= kMaxFile;
  }
  SDL_PathInfo info;
  const std::string path = p.path + "/" + rel;
  if (!SDL_GetPathInfo(path.c_str(), &info) || info.type != SDL_PATHTYPE_FILE || info.size > kMaxFile) {
    return false;
  }
  out = portfile::readAll(path);
  return !out.empty();
}

void walk(const std::string& root, const std::string& sub, int depth, std::vector<std::string>& out) {
  std::vector<std::string> names;
  const std::string dir = sub.empty() ? root : root + "/" + sub;
  SDL_EnumerateDirectory(
      dir.c_str(),
      [](void* user, const char*, const char* name) {
        static_cast<std::vector<std::string>*>(user)->push_back(name);
        return SDL_ENUM_CONTINUE;
      },
      &names);
  std::sort(names.begin(), names.end());
  for (const std::string& name : names) {
    if (name.empty() || name[0] == '.' || out.size() >= 200000) {
      continue;
    }
    const std::string rel = sub.empty() ? name : sub + "/" + name;
    SDL_PathInfo info;
    if (!SDL_GetPathInfo((root + "/" + rel).c_str(), &info)) {
      continue;
    }
    if (info.type == SDL_PATHTYPE_DIRECTORY) {
      if (depth < 12) {
        walk(root, rel, depth + 1, out);
      }
    } else if (info.type == SDL_PATHTYPE_FILE) {
      out.push_back(rel);
    }
  }
}

// <user>/texture_packs_<game>.txt: the packs turned off ("off <pack>", or the bare name; '#' a comment)
std::set<std::string> offList(int game) {
  std::set<std::string> off;
  const std::string text = portfile::readFile(userPath() + "/texture_packs_" + kFolder[game] + ".txt");
  size_t at = 0;
  while (at < text.size()) {
    size_t end = text.find('\n', at);
    if (end == std::string::npos) {
      end = text.size();
    }
    std::string line = text.substr(at, end - at);
    at = end + 1;
    while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) {
      line.pop_back();
    }
    if (line.empty() || line[0] == '#') {
      continue;
    }
    off.insert(line.compare(0, 4, "off ") == 0 ? line.substr(4) : line);
  }
  return off;
}

// the game's folder in textures (any case), "" if there is none
std::string gameFolder(int game) {
  const std::string root = userPath() + "/textures";
  std::vector<std::string> names;
  SDL_EnumerateDirectory(
      root.c_str(),
      [](void* user, const char*, const char* name) {
        static_cast<std::vector<std::string>*>(user)->push_back(name);
        return SDL_ENUM_CONTINUE;
      },
      &names);
  std::sort(names.begin(), names.end());
  for (const std::string& n : names) {
    SDL_PathInfo info;
    if (lower(n) == kFolder[game] && SDL_GetPathInfo((root + "/" + n).c_str(), &info) &&
        info.type == SDL_PATHTYPE_DIRECTORY) {
      return root + "/" + n;
    }
  }
  return {};
}

void readSsConfig(Pack& p, const std::string& rel) {
  std::vector<uint8_t> bytes;
  port_json::Json j;
  std::string err;
  if (!readPackFile(p, rel, bytes) || bytes.size() > (4u << 20) || !port_json::parseJson(bytes, j, err) ||
      j.type != port_json::Json::Object) {
    return;
  }
  p.ssConfig = true;
  p.ssNewHash = true; // (the template Citra writes; a pack.json is a new-hash pack's mark)
  if (const port_json::Json* o = j.get("options"); o != nullptr && o->type == port_json::Json::Object) {
    if (const port_json::Json* v = o->get("use_new_hash"); v != nullptr && v->type == port_json::Json::Bool) {
      p.ssNewHash = v->b;
    }
    if (const port_json::Json* v = o->get("flip_png_files"); v != nullptr && v->type == port_json::Json::Bool) {
      p.ssFlip = v->b;
    }
  }
}

std::vector<std::shared_ptr<Pack>> scanGame(int game, int& offCount) {
  std::vector<std::shared_ptr<Pack>> packs;
  offCount = 0;
  const std::string root = gameFolder(game);
  if (root.empty()) {
    return packs;
  }
  const std::set<std::string> off = offList(game);
  std::vector<std::string> names;
  SDL_EnumerateDirectory(
      root.c_str(),
      [](void* user, const char*, const char* name) {
        static_cast<std::vector<std::string>*>(user)->push_back(name);
        return SDL_ENUM_CONTINUE;
      },
      &names);
  std::sort(names.begin(), names.end());
  auto loose = std::make_shared<Pack>();
  loose->game = game;
  loose->path = root;
  for (const std::string& name : names) {
    if (name.empty() || name[0] == '.') {
      continue;
    }
    SDL_PathInfo info;
    const std::string path = root + "/" + name;
    if (!SDL_GetPathInfo(path.c_str(), &info)) {
      continue;
    }
    const bool dir = info.type == SDL_PATHTYPE_DIRECTORY;
    const bool zip = info.type == SDL_PATHTYPE_FILE && endsWith(lower(name), ".zip");
    if (!dir && !zip) {
      if (info.type == SDL_PATHTYPE_FILE) {
        loose->files.push_back(name);
      }
      continue;
    }
    if (off.count(name) != 0) {
      offCount++;
      continue;
    }
    auto p = std::make_shared<Pack>();
    p->game = game;
    p->id = name;
    p->path = path;
    if (dir) {
      walk(path, "", 0, p->files);
    } else {
      std::vector<std::pair<std::string, uint32_t>> list;
      std::string why;
      p->zip = true;
      p->zipHandle = portModsZipOpen(path, list, why);
      if (p->zipHandle == nullptr) {
        std::printf("[linkedtex] %s pack %s: the zip can't be read: %s\n", kFolder[game], name.c_str(), why.c_str());
        continue;
      }
      for (const auto& [rel, size] : list) {
        if (size <= kMaxFile && p->files.size() < 200000) {
          p->files.push_back(rel);
        }
      }
    }
    packs.push_back(p);
  }
  if (!loose->files.empty()) {
    packs.push_back(loose);
  }
  if (game == kSs) {
    for (auto& p : packs) {
      // (pack.json at the pack's top, or one folder down in a zip that holds the pack's folder)
      std::string best;
      for (const std::string& f : p->files) {
        if (lower(baseName(f)) == "pack.json" && (best.empty() || f.size() < best.size())) {
          best = f;
        }
      }
      if (!best.empty()) {
        readSsConfig(*p, best);
      }
    }
  }
  for (size_t i = 0; i < packs.size(); i++) {
    packs[i]->vroot = "l" + std::to_string(game) + "p" + std::to_string(i) + "/";
  }
  return packs;
}

// ---------------------------------------------------------------- the names

uint32_t hexOf(const std::string& s, bool& ok) {
  ok = !s.empty() && s.size() <= 8;
  uint32_t v = 0;
  for (char c : s) {
    const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
    if (d < 0) {
      ok = false;
      return 0;
    }
    v = v << 4 | uint32_t(d);
  }
  return v;
}

uint64_t hex64(const std::string& s, bool& ok) {
  if (s.empty() || s.size() > 16) {
    ok = false;
    return 0;
  }
  bool okHi = true, okLo = false;
  const size_t lo = s.size() > 8 ? s.size() - 8 : 0;
  const uint64_t hi = lo > 0 ? hexOf(s.substr(0, lo), okHi) : 0;
  const uint64_t v = hi << 32 | hexOf(s.substr(lo), okLo);
  ok = okHi && okLo;
  return v;
}

struct RiceName {
  uint32_t crc = 0, pal = 0;
  bool crcAny = false, hasPal = false, palAny = false;
  enum { kAll, kRgb, kAlpha } part = kAll;
};

// <anything>#<crc>#<fmt>#<siz>[#<palette crc>]_<all|ciByRGBA|allciByRGBA|rgb|a>.png ("$" for any)
bool parseRice(const std::string& file, RiceName& out) {
  std::string n = baseName(file);
  if (!endsWith(lower(n), ".png")) {
    return false;
  }
  n.resize(n.size() - 4);
  const size_t us = n.rfind('_');
  if (us == std::string::npos) {
    return false;
  }
  const std::string suffix = lower(n.substr(us + 1));
  if (suffix == "all" || suffix == "cibyrgba" || suffix == "allcibyrgba") {
    out.part = RiceName::kAll;
  } else if (suffix == "rgb") {
    out.part = RiceName::kRgb;
  } else if (suffix == "a") {
    out.part = RiceName::kAlpha;
  } else {
    return false;
  }
  std::vector<std::string> f;
  size_t at = 0;
  const std::string body = n.substr(0, us);
  while (true) {
    const size_t h = body.find('#', at);
    f.push_back(body.substr(at, h == std::string::npos ? std::string::npos : h - at));
    if (h == std::string::npos) {
      break;
    }
    at = h + 1;
  }
  auto digit = [](const std::string& s) { return s.size() == 1 && s[0] >= '0' && s[0] <= '9'; };
  bool ok = false;
  const size_t k = f.size();
  if (k >= 5 && digit(f[k - 2]) && digit(f[k - 3])) {
    out.hasPal = true;
    out.palAny = f[k - 1] == "$";
    out.crcAny = f[k - 4] == "$";
    if (!out.palAny) {
      out.pal = hexOf(f[k - 1], ok);
      if (!ok) {
        return false;
      }
    }
    if (!out.crcAny) {
      out.crc = hexOf(f[k - 4], ok);
      if (!ok) {
        return false;
      }
    }
    return !(out.crcAny && out.palAny);
  }
  if (k >= 4 && digit(f[k - 1]) && digit(f[k - 2])) {
    out.crc = hexOf(f[k - 3], ok);
    return ok && out.crc != 0;
  }
  return false;
}

struct SsName {
  uint64_t hash = 0;
  int w = 0, h = 0, fmt = -1;
};

// tex1_<w>x<h>_<hash>_<format>[_mip<n>].png: level 0's only
bool parseCitra(const std::string& file, SsName& out) {
  std::string n = lower(baseName(file));
  if (!endsWith(n, ".png") || n.compare(0, 5, "tex1_") != 0) {
    return false;
  }
  n.resize(n.size() - 4);
  unsigned w = 0, h = 0, fmt = 0;
  unsigned long long hash = 0;
  int used = 0;
  if (std::sscanf(n.c_str(), "tex1_%ux%u_%llx_%u%n", &w, &h, &hash, &fmt, &used) != 4) {
    return false;
  }
  const std::string rest = n.substr(size_t(used));
  if (!rest.empty() && rest != "_mip0") {
    return false;
  }
  if (w == 0 || h == 0 || w > 1024 || h > 1024 || fmt > 13) {
    return false;
  }
  out.hash = hash;
  out.w = int(w);
  out.h = int(h);
  out.fmt = int(fmt);
  return true;
}

bool isDolphin(const std::string& rel) {
  const std::string base = baseName(rel);
  const std::string name = lower(base);
  if ((!endsWith(name, ".png") && !endsWith(name, ".dds")) || name.find("_mip") != std::string::npos) {
    return false;
  }
  return aurora::texture::parse_replacement_filename(base).has_value();
}

// ---------------------------------------------------------------- the checksums

uint32_t be32At(const uint8_t* p, const uint8_t* end) {
  uint32_t v = 0;
  for (int i = 0; i < 4; i++) {
    v = v << 8 | (p + i < end ? p[i] : 0u);
  }
  return v;
}

// The number that Rice Video's packs name a texture by. The rows are taken from the top, the big-endian words of a row
// from its right end. A word counts XORed with its byte offset; the sum turns by four bits before each is added. At the
// end of a row its leftmost word counts once more, XORed with how many rows are still to come.
uint32_t riceNumber(const uint8_t* texels, const uint8_t* end, int width, int height, int size, int pitch) {
  const int bytes = (width << size) / 2;
  const int margin = bytes % 4; // (a row that isn't whole words long: its first bytes don't count)
  uint32_t sum = 0;
  for (int row = 0; row < height; row++) {
    const uint8_t* line = texels + ptrdiff_t(row) * pitch;
    uint32_t mixed = 0;
    for (int word = bytes / 4; word-- > 0;) {
      const int offset = margin + word * 4;
      mixed = be32At(line + offset, end) ^ uint32_t(offset);
      sum = (sum << 4 | sum >> 28) + mixed;
    }
    sum += mixed ^ uint32_t(height - 1 - row);
  }
  return sum;
}

// the largest palette index a CI4 texture uses (its rows at the load's pitch)
int maxCi4(const uint8_t* src, const uint8_t* end, int width, int height, int rowStride) {
  int m = 0;
  for (int y = 0; y < height; y++) {
    const uint8_t* row = src + size_t(y) * size_t(rowStride);
    for (int x = 0; x < width; x++) {
      const uint8_t* b = row + x / 2;
      if (b >= end) {
        break;
      }
      const int c = (x & 1) ? (*b & 15) : (*b >> 4);
      m = c > m ? c : m;
      if (m == 15) {
        return m;
      }
    }
  }
  return m;
}

// CityHash64 (Geoff Pike and Jyrki Alakuijala, Google; MIT licence: docs/THIRD_PARTY.md), the hash Citra names its
// textures by
namespace city {
constexpr uint64_t k0 = 0xc3a5c85c97cb3127ull, k1 = 0xb492b66fbe98f273ull, k2 = 0x9ae16a3b2f90404full;
uint64_t f64(const uint8_t* p) {
  uint64_t v = 0;
  for (int i = 7; i >= 0; i--) {
    v = v << 8 | p[i];
  }
  return v;
}
uint32_t f32(const uint8_t* p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; }
uint64_t rot(uint64_t v, int s) { return s == 0 ? v : (v >> s) | (v << (64 - s)); }
uint64_t shiftMix(uint64_t v) { return v ^ (v >> 47); }
uint64_t swap64(uint64_t v) {
  uint64_t r = 0;
  for (int i = 0; i < 8; i++) {
    r = r << 8 | ((v >> (8 * i)) & 0xFF);
  }
  return r;
}
uint64_t len16(uint64_t u, uint64_t v, uint64_t mul) {
  uint64_t a = (u ^ v) * mul;
  a ^= a >> 47;
  uint64_t b = (v ^ a) * mul;
  b ^= b >> 47;
  return b * mul;
}
uint64_t len16(uint64_t u, uint64_t v) { return len16(u, v, 0x9ddfea08eb382d69ull); }
uint64_t len0to16(const uint8_t* s, size_t len) {
  if (len >= 8) {
    const uint64_t mul = k2 + len * 2, a = f64(s) + k2, b = f64(s + len - 8);
    const uint64_t c = rot(b, 37) * mul + a, d = (rot(a, 25) + b) * mul;
    return len16(c, d, mul);
  }
  if (len >= 4) {
    const uint64_t mul = k2 + len * 2, a = f32(s);
    return len16(len + (a << 3), f32(s + len - 4), mul);
  }
  if (len > 0) {
    const uint8_t a = s[0], b = s[len >> 1], c = s[len - 1];
    const uint32_t y = uint32_t(a) + (uint32_t(b) << 8), z = uint32_t(len) + (uint32_t(c) << 2);
    return shiftMix(y * k2 ^ z * k0) * k2;
  }
  return k2;
}
uint64_t len17to32(const uint8_t* s, size_t len) {
  const uint64_t mul = k2 + len * 2, a = f64(s) * k1, b = f64(s + 8), c = f64(s + len - 8) * mul,
                 d = f64(s + len - 16) * k2;
  return len16(rot(a + b, 43) + rot(c, 30) + d, a + rot(b + k2, 18) + c, mul);
}
std::pair<uint64_t, uint64_t> weak32(uint64_t w, uint64_t x, uint64_t y, uint64_t z, uint64_t a, uint64_t b) {
  a += w;
  b = rot(b + a + z, 21);
  const uint64_t c = a;
  a += x;
  a += y;
  b += rot(a, 44);
  return {a + z, b + c};
}
std::pair<uint64_t, uint64_t> weak32(const uint8_t* s, uint64_t a, uint64_t b) {
  return weak32(f64(s), f64(s + 8), f64(s + 16), f64(s + 24), a, b);
}
uint64_t len33to64(const uint8_t* s, size_t len) {
  const uint64_t mul = k2 + len * 2;
  uint64_t a = f64(s) * k2, b = f64(s + 8);
  const uint64_t c = f64(s + len - 24), d = f64(s + len - 32), e = f64(s + 16) * k2, f = f64(s + 24) * 9,
                 g = f64(s + len - 8), h = f64(s + len - 16) * mul;
  const uint64_t u = rot(a + g, 43) + (rot(b, 30) + c) * 9, v = ((a + g) ^ d) + f + 1;
  const uint64_t w = swap64((u + v) * mul) + h, x = rot(e + f, 42) + c;
  const uint64_t y = (swap64((v + w) * mul) + g) * mul, z = e + f + c;
  a = swap64((x + z) * mul + y) + b;
  b = shiftMix((z + a) * mul + d + h) * mul;
  return b + x;
}
uint64_t hash64(const uint8_t* s, size_t len) {
  if (len <= 32) {
    return len <= 16 ? len0to16(s, len) : len17to32(s, len);
  }
  if (len <= 64) {
    return len33to64(s, len);
  }
  uint64_t x = f64(s + len - 40), y = f64(s + len - 16) + f64(s + len - 56),
           z = len16(f64(s + len - 48) + len, f64(s + len - 24));
  auto v = weak32(s + len - 64, len, z);
  auto w = weak32(s + len - 32, y + k1, x);
  x = x * k1 + f64(s);
  len = (len - 1) & ~size_t(63);
  do {
    x = rot(x + y + v.first + f64(s + 8), 37) * k1;
    y = rot(y + v.second + f64(s + 48), 42) * k1;
    x ^= w.second;
    y += v.first + f64(s + 40);
    z = rot(z + w.first, 33) * k1;
    v = weak32(s, v.second * k1, x + w.first);
    w = weak32(s + 32, z + w.second, y + f64(s + 16));
    std::swap(z, x);
    s += 64;
    len -= 64;
  } while (len != 0);
  return len16(len16(v.first, w.first) + shiftMix(y) * k1 + z, len16(v.second, w.second) + x);
}
} // namespace city

// ---------------------------------------------------------------- the index and the textures made

struct FileRef {
  std::shared_ptr<Pack> pack;
  std::string rel, alphaRel; // (PM64's _rgb picture: its _a)
  std::string vpath;         // (Super Paper Mario's registration)
};

std::recursive_mutex sLock;
std::vector<std::shared_ptr<Pack>> sPacks[kGames];
std::atomic<int> sSpmReads{0}; // (Super Paper Mario's pack pictures read: drawn)
std::deque<FileRef> sSpmRefs;
std::unordered_multimap<uint64_t, FileRef> sSpmIndex; // (by texels' hash and size)
std::unordered_set<uint64_t> sSpmSeen, sSpmRegistered; // (the linked game's own textures, met in its TPLs)
uint64_t spmKey(uint64_t hash, uint32_t w, uint32_t h) { return hash ^ (uint64_t(w) << 48) ^ (uint64_t(h) << 32); } // (stable: Aurora's user data)
aurora::texture::ReplacementGroup sSpmGroup;
// PM64: by crc and palette crc; by crc alone (a "$" palette, or none); by palette alone (a "$" crc)
std::unordered_map<uint64_t, FileRef> sRiceExact;
std::unordered_map<uint32_t, std::vector<uint32_t>> sRicePalsOf; // (the palettes the pack names for a crc)
std::unordered_map<uint32_t, FileRef> sRiceCrc, sRicePal;
std::unordered_map<uint64_t, FileRef> sCitra;
std::unordered_map<uint64_t, std::pair<int, int>> sCitraSize; // (the name's size, checked against the texture's)
unsigned sGeneration = 1;
bool sApplied = false;

struct Offer {
  int game = 0;
  uint32_t crc = 0, pal = 0; // PM64
  uint8_t palRaw[32] = {};   // (its palette and largest index: the dump's log, to check the checksum by)
  int cimax = 0;
  std::vector<uint32_t> spritePals; // (PM64: every palette of its sprite file, as crcs)
  bool alone = false;               // (matched by its texture alone)
  uint64_t hash = 0;         // Sticker Star
  int w = 0, h = 0, texW = 0, texH = 0;
  aurora::texture::TextureSourceKey key;
  std::vector<uint8_t> bytes; // the picture registered (RGBA8, rows)
  aurora::texture::ReplacementRegistration reg;
  std::string from;
};
std::deque<Offer> sOffers;
std::unordered_set<uint64_t> sOffered; // by the texture's key
uint64_t sHeld = 0;                    // bytes of the pictures registered
int sSaidHits = 0, sSaidBudget = 0;

uint64_t keyId(const aurora::texture::TextureSourceKey& k) {
  return k.textureHash ^ (uint64_t(k.width) << 48) ^ (uint64_t(k.height) << 32) ^ k.format;
}

// spritePals: the palette crcs of every palette in the raster's sprite file (the same largest index)
const FileRef* findRice(uint32_t crc, uint32_t pal, const std::vector<uint32_t>& spritePals, bool* alone = nullptr) {
  if (auto it = sRiceExact.find(uint64_t(pal) << 32 | crc); it != sRiceExact.end()) {
    return &it->second;
  }
  if (auto it = sRiceCrc.find(crc); it != sRiceCrc.end()) {
    return &it->second;
  }
  if (auto it = sRicePal.find(pal); it != sRicePal.end()) {
    return &it->second;
  }
  // The pack names one palette for this texture and it is none of the sprite file's: the picture was dumped with a
  // palette the game made as it ran (a partner's, Goombario's in the Mollymutt pack), so it is this texture's
  // whatever palette draws it. Where the pack's palette is one of the file's (a Red and a Blue Goomba sharing
  // rasters), only that palette's draw takes it.
  if (auto it = sRicePalsOf.find(crc); it != sRicePalsOf.end() && it->second.size() == 1 &&
                                       std::find(spritePals.begin(), spritePals.end(), it->second[0]) == spritePals.end()) {
    if (alone != nullptr) {
      *alone = true;
    }
    return &sRiceExact.find(uint64_t(it->second[0]) << 32 | crc)->second;
  }
  return nullptr;
}

bool pngSize(const std::vector<uint8_t>& b, int& w, int& h) {
  static const uint8_t kSig[8] = {0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A};
  if (b.size() < 33 || std::memcmp(b.data(), kSig, 8) != 0 || std::memcmp(b.data() + 12, "IHDR", 4) != 0) {
    return false;
  }
  w = int(be32At(b.data() + 16, b.data() + b.size()));
  h = int(be32At(b.data() + 20, b.data() + b.size()));
  return w > 0 && h > 0 && w <= kMaxSide && h <= kMaxSide;
}

bool decodePng(const std::vector<uint8_t>& bytes, hd::Image& img) {
  int w = 0, h = 0;
  if (!pngSize(bytes, w, h)) {
    return false;
  }
  SDL_Surface* s = SDL_LoadPNG_IO(SDL_IOFromConstMem(bytes.data(), bytes.size()), true);
  if (s == nullptr) {
    return false;
  }
  SDL_Surface* rgba = SDL_ConvertSurface(s, SDL_PIXELFORMAT_RGBA32);
  SDL_DestroySurface(s);
  if (rgba == nullptr || rgba->w != w || rgba->h != h) {
    SDL_DestroySurface(rgba);
    return false;
  }
  img.resize(rgba->w, rgba->h);
  for (int y = 0; y < rgba->h; y++) {
    std::memcpy(img.at(0, y), static_cast<const uint8_t*>(rgba->pixels) + size_t(y) * size_t(rgba->pitch),
                size_t(rgba->w) * 4);
  }
  SDL_DestroySurface(rgba);
  return true;
}

// a pack's picture for an offer, padded as the texture is (the w x h drawing at the top left of texW x texH)
bool makePicture(const FileRef& f, Offer& o) {
  std::vector<uint8_t> bytes;
  hd::Image img;
  if (!readPackFile(*f.pack, f.rel, bytes) || !decodePng(bytes, img)) {
    return false;
  }
  if (!f.alphaRel.empty()) {
    hd::Image a;
    if (readPackFile(*f.pack, f.alphaRel, bytes) && decodePng(bytes, a) && a.w == img.w && a.h == img.h) {
      for (size_t i = 0; i < img.px.size(); i += 4) {
        img.px[i + 3] = a.px[i]; // (Rice: the alpha picture's grey)
      }
    }
  }
  if (o.game == kSs && !f.pack->ssFlip) {
    for (int y = 0; y < img.h / 2; y++) {
      std::swap_ranges(img.at(0, y), img.at(0, y) + size_t(img.w) * 4, img.at(0, img.h - 1 - y));
    }
  }
  int cw = img.w, ch = img.h;
  if (o.texW != o.w || o.texH != o.h) {
    cw = int((int64_t(o.texW) * img.w + o.w / 2) / o.w);
    ch = int((int64_t(o.texH) * img.h + o.h / 2) / o.h);
    if (cw < img.w || ch < img.h || cw > kMaxSide || ch > kMaxSide) {
      return false;
    }
  }
  const uint64_t need = uint64_t(cw) * uint64_t(ch) * 4;
  if (sHeld + need > kBudget) {
    if (sSaidBudget++ == 0) {
      std::printf("[linkedtex] the linked games' packs hold %llu MB: no more pictures this run\n",
                  static_cast<unsigned long long>(sHeld >> 20));
    }
    return false;
  }
  if (cw == img.w && ch == img.h) {
    o.bytes = std::move(img.px);
  } else {
    o.bytes.assign(need, 0);
    for (int y = 0; y < img.h; y++) {
      std::memcpy(o.bytes.data() + size_t(y) * size_t(cw) * 4, img.at(0, y), size_t(img.w) * 4);
    }
  }
  o.from = f.pack->id.empty() ? f.rel : f.pack->id + "/" + f.rel;
  sHeld += need;
  o.reg = aurora::texture::register_replacement(
      o.key,
      aurora::texture::RawTextureReplacement{
          .bytes = o.bytes,
          .width = uint32_t(cw),
          .height = uint32_t(ch),
          .mipCount = 1,
          .gxFormat = GX_TF_RGBA8_PC,
          .label = "Linked game pack",
      },
      aurora::texture::ReplacementOptions{.priority = 1});
  if (sSaidHits++ < 40) {
    std::printf("[linkedtex] %s texture %dx%d replaced by %s (%dx%d)%s\n", kFolder[o.game], o.w, o.h, o.from.c_str(),
                img.w, img.h, o.alone ? " (by its texture alone: the pack's palette is one the game made)" : "");
    std::fflush(stdout);
  }
  return true;
}

void resolve(Offer& o) {
  const FileRef* f = nullptr;
  if (o.game == kPm64) {
    f = findRice(o.crc, o.pal, o.spritePals, &o.alone);
  } else if (auto it = sCitra.find(o.hash); it != sCitra.end()) {
    const auto size = sCitraSize[o.hash];
    f = size.first < 0 || (size.first == o.w && size.second == o.h) ? &it->second : nullptr;
  }
  if (f != nullptr && !makePicture(*f, o)) {
    std::printf("[linkedtex] %s %s: not a picture read here (a PNG at most %d pixels a side)\n", kFolder[o.game],
                f->rel.c_str(), kMaxSide);
  }
}

void unresolve(Offer& o) {
  if (o.reg.id != 0) {
    aurora::texture::unregister_replacement(o.reg);
    o.reg = {};
  }
  sHeld -= std::min<uint64_t>(sHeld, o.bytes.size());
  o.bytes.clear();
  o.bytes.shrink_to_fit();
}

bool readSpmRef(void* user, const char* path, std::vector<uint8_t>& out) {
  const auto* f = static_cast<const FileRef*>(user);
  if (path != nullptr && f->vpath != path) {
    const std::string p = path; // (a sidecar mip: the pack's own file of that name)
    if (p.compare(0, f->pack->vroot.size(), f->pack->vroot) != 0) {
      return false;
    }
    return readPackFile(*f->pack, p.substr(f->pack->vroot.size()), out);
  }
  static int sSaid = 0;
  const bool ok = readPackFile(*f->pack, f->rel, out);
  sSpmReads += ok ? 1 : 0;
  if (ok && sSaid < 40) {
    sSaid++;
    std::printf("[linkedtex] spm texture replaced by %s\n",
                (f->pack->id.empty() ? f->rel : f->pack->id + "/" + f->rel).c_str());
    std::fflush(stdout);
  }
  return ok;
}

// $TTYD_LINKEDTEX_DUMP: the texture as a pack names it
void dumpOffer(const Offer& o, const void* tex) {
  static const char* sDir = SDL_getenv("TTYD_LINKEDTEX_DUMP");
  static std::unordered_set<std::string> sDone;
  if (sDir == nullptr || sDir[0] == '\0') {
    return;
  }
  char name[160];
  if (o.game == kPm64) {
    std::snprintf(name, sizeof(name), "PAPER MARIO#%08X#2#0#%08X_ciByRGBA.png", o.crc, o.pal);
  } else {
    std::snprintf(name, sizeof(name), "tex1_%dx%d_%016llX_%d_mip0.png", o.w, o.h,
                  static_cast<unsigned long long>(o.hash), int(o.pal));
  }
  if (!sDone.insert(name).second) {
    return;
  }
  hd::Image gx, img;
  if (!hd::decodeGx(static_cast<const uint8_t*>(tex), size_t(o.texW) * size_t(o.texH) * 4, o.texW, o.texH, hd::kRGBA8,
                    gx)) {
    return;
  }
  img.resize(o.w, o.h);
  for (int y = 0; y < o.h; y++) {
    std::memcpy(img.at(0, y), gx.at(0, y), size_t(o.w) * 4);
  }
  const std::string dir = std::string(sDir) + "/" + kFolder[o.game];
  SDL_CreateDirectory(dir.c_str());
  const std::vector<uint8_t> png = hd::encodePng(img);
  portfile::writeAll(dir + "/" + name, png.data(), png.size(), portfile::kNoSync);
  std::printf("[linkedtex] dumped %s/%s\n", kFolder[o.game], name);
  if (o.game == kPm64) {
    char hex[65];
    for (int i = 0; i < 32; i++) {
      std::snprintf(hex + 2 * i, 3, "%02X", o.palRaw[i]);
    }
    std::printf("[linkedtex] pm64 %dx%d palette %s, largest index %d\n", o.w, o.h, hex, o.cimax);
  }
}

void offer(Offer&& o, const void* tex) {
  o.key.textureHash = hd::hashTexels(static_cast<const uint8_t*>(tex), size_t(o.texW) * size_t(o.texH) * 4);
  o.key.width = uint32_t(o.texW);
  o.key.height = uint32_t(o.texH);
  o.key.format = GX_TF_RGBA8;
  o.key.hasTlut = false;
  o.key.mipmapped = false;
  std::lock_guard lk(sLock);
  dumpOffer(o, tex);
  if (sOffers.size() >= kMaxOffers || !sOffered.insert(keyId(o.key)).second) {
    return;
  }
  sOffers.push_back(std::move(o));
  if (sApplied && sOn != nullptr && *sOn != 0) {
    resolve(sOffers.back());
  }
}

int sSaidOn = -1;

// how many of each game's textures made so far a pack replaces (said when it changes, at most every 5 s)
void tally() {
  static int sFrames = 0;
  static std::string sSaid;
  if (++sFrames % 300 != 0) {
    return;
  }
  std::lock_guard lk(sLock);
  int made[kGames] = {}, replaced[kGames] = {};
  for (const Offer& o : sOffers) {
    made[o.game]++;
    replaced[o.game] += o.reg.id != 0 ? 1 : 0;
  }
  char line[200];
  std::snprintf(line, sizeof(line), "pm64 %d of %d textures made, ss %d of %d, spm %d pictures read", replaced[kPm64],
                made[kPm64], replaced[kSs], made[kSs], sSpmReads.load());
  if (sSaid != line && (made[kPm64] + made[kSs] + sSpmReads.load()) > 0) {
    sSaid = line;
    std::printf("[linkedtex] replaced: %s\n", line);
    std::fflush(stdout);
  }
}

void frame(int /*pageOpen*/) {
  tally();
  if (sOn != nullptr && *sOn != sSaidOn) {
    const bool first = sSaidOn < 0;
    sSaidOn = *sOn;
    if (!first) {
      portModsReloadTextures(); // (the packs on or off at once)
    }
  }
}

const bool sAdded = [] {
  sOn = portSettingsDeclare(kKey, 1, 0, 1);
  portSettingsAddToggle(kTab, "Linked game packs",
                        "HD packs for the linked games' pictures, each in its own folder in textures: pm64 (Rice or "
                        "GLideN64 names), spm (Dolphin's) and ss (Citra's, new hash). A pack is a folder or a zip.",
                        0, kKey, "linked games texture packs hd pm64 paper mario 64 spm super paper mario sticker star "
                                 "rice gliden64 dolphin citra azahar");
  portSettingsAddOverlay(frame, nullptr);
  return true;
}();

} // namespace

extern "C" int portLinkedTexReserved(const char* name) {
  if (name == nullptr) {
    return 0;
  }
  const std::string n = lower(name);
  for (const char* f : kFolder) {
    if (n == f) {
      return 1;
    }
  }
  return 0;
}

namespace {
// a Super Paper Mario texture's pictures from its packs (every one the packs name for it: its _m and palette forms)
void registerSpm(uint64_t key) {
  if (!sSpmRegistered.insert(key).second) {
    return;
  }
  const auto range = sSpmIndex.equal_range(key);
  for (auto it = range.first; it != range.second; ++it) {
    sSpmRefs.push_back(it->second);
    const auto reg = aurora::texture::register_virtual_replacement(sSpmRefs.back().vpath, {readSpmRef, &sSpmRefs.back()},
                                                                  {.priority = 0, .preview = false});
    if (reg.id != 0) {
      sSpmGroup.registrations.push_back(reg);
    }
  }
}
} // namespace

void portLinkedTexApply() {
  std::lock_guard lk(sLock);
  // (the last registrations let go first: no read of the old files is in flight after)
  aurora::texture::unregister_replacements(sSpmGroup);
  sSpmGroup = {};
  for (Offer& o : sOffers) {
    unresolve(o);
  }
  sSpmRefs.clear();
  sSpmIndex.clear();
  sSpmRegistered.clear();
  sRiceExact.clear();
  sRicePalsOf.clear();
  sRiceCrc.clear();
  sRicePal.clear();
  sCitra.clear();
  sCitraSize.clear();
  sHeld = 0;
  sSaidHits = 0;
  sSaidBudget = 0;
  sGeneration++;
  sApplied = true;
  const bool on = sOn == nullptr || *sOn != 0;
  for (int g = 0; g < kGames; g++) {
    int off = 0;
    sPacks[g] = on ? scanGame(g, off) : std::vector<std::shared_ptr<Pack>>{};
    int pictures = 0, skipped = 0;
    for (const auto& p : sPacks[g]) {
      if (g == kSs && !p->ssNewHash) {
        std::printf("[linkedtex] ss pack %s: %s, so it uses Citra's old hash, which isn't read here (pack.json "
                    "\"use_new_hash\": true packs are)\n",
                    p->id.empty() ? "(loose files)" : p->id.c_str(),
                    p->ssConfig ? "its pack.json turns use_new_hash off" : "it has no pack.json");
        continue;
      }
      std::unordered_set<std::string> alphas;
      if (g == kPm64) {
        for (const std::string& f : p->files) {
          RiceName r;
          if (parseRice(f, r) && r.part == RiceName::kAlpha) {
            alphas.insert(lower(f));
          }
        }
      }
      for (const std::string& f : p->files) {
        FileRef ref;
        ref.pack = p;
        ref.rel = f;
        if (g == kSpm) {
          // (registered when a texture palette of the linked game's holds its texture: portLinkedTexSpmTpl. A Wii
          // pack also names the textures SPM shares with TTYD, Toads' and fonts': those stay the TTYD packs')
          const auto key = isDolphin(f) ? aurora::texture::parse_replacement_filename(baseName(f)) : std::nullopt;
          if (!key || key->textureHash == aurora::texture::kWildcardTextureHash) {
            continue;
          }
          ref.vpath = p->vroot + f;
          sSpmIndex.emplace(spmKey(key->textureHash, key->width, key->height), std::move(ref));
          pictures++;
        } else if (g == kPm64) {
          RiceName r;
          if (!parseRice(f, r) || r.part == RiceName::kAlpha) {
            skipped += endsWith(lower(f), ".png") ? 1 : 0;
            continue;
          }
          if (r.part == RiceName::kRgb) {
            const std::string a = f.substr(0, f.size() - 8) + "_a.png";
            if (alphas.count(lower(a)) != 0) {
              for (const std::string& g2 : p->files) {
                if (lower(g2) == lower(a)) {
                  ref.alphaRel = g2;
                  break;
                }
              }
            }
          }
          // (the first pack in the folder's order that names one wins)
          const bool added = !r.hasPal || r.palAny ? sRiceCrc.emplace(r.crc, ref).second
                             : r.crcAny            ? sRicePal.emplace(r.pal, ref).second
                                                   : sRiceExact.emplace(uint64_t(r.pal) << 32 | r.crc, ref).second &&
                                                         (sRicePalsOf[r.crc].push_back(r.pal), true);
          pictures += added ? 1 : 0;
        } else {
          SsName s;
          if (!parseCitra(f, s)) {
            continue;
          }
          if (sCitra.emplace(s.hash, ref).second) {
            sCitraSize[s.hash] = {s.w, s.h};
            pictures++;
          }
        }
      }
      if (g == kSs) {
        // pack.json's "textures": { "<hash>": "file.png" or ["file.png", ...] } (sizes from the picture's texture)
        for (const std::string& f : p->files) {
          if (lower(baseName(f)) != "pack.json") {
            continue;
          }
          std::vector<uint8_t> bytes;
          port_json::Json j;
          std::string err;
          if (!readPackFile(*p, f, bytes) || bytes.size() > (4u << 20) || !port_json::parseJson(bytes, j, err)) {
            continue;
          }
          const port_json::Json* t = j.get("textures");
          const std::string dir = f.find('/') == std::string::npos ? std::string() : f.substr(0, f.rfind('/') + 1);
          for (size_t i = 0; t != nullptr && t->type == port_json::Json::Object && i < t->fields.size(); i++) {
            const auto& [hashText, v] = t->fields[i];
            const port_json::Json* file = v.type == port_json::Json::Array && !v.items.empty() ? &v.items[0] : &v;
            bool ok = false;
            const uint64_t hash = hex64(hashText, ok);
            if (!ok || file->type != port_json::Json::String || !portPathInside(file->s.c_str()) ||
                !endsWith(lower(file->s), ".png")) {
              continue;
            }
            FileRef ref;
            ref.pack = p;
            ref.rel = dir + file->s;
            if (sCitra.emplace(hash, ref).second) {
              sCitraSize[hash] = {-1, -1}; // (any size)
              pictures++;
            }
          }
        }
      }
    }
    if (!sPacks[g].empty() || off > 0) {
      std::printf("[linkedtex] %s: %d packs (%d off), %d pictures%s\n", kFolder[g], int(sPacks[g].size()), off,
                  pictures, skipped > 0 ? " (PNGs without a Rice name left out)" : "");
    }
  }
  for (Offer& o : sOffers) {
    if (on) {
      resolve(o);
    }
  }
  for (uint64_t k : sSpmSeen) {
    registerSpm(k);
  }
  std::fflush(stdout);
}

std::vector<uint32_t> spritePalCrcs(const uint8_t* data, const uint8_t* dataEnd, const uint32_t* palettes, int count,
                                    int cimax) {
  std::vector<uint32_t> out;
  for (int k = 0; palettes != nullptr && k < count && k < 256; k++) {
    if (data + palettes[k] + 32 <= dataEnd) {
      out.push_back(riceNumber(data + palettes[k], data + palettes[k] + 32, cimax + 1, 1, 2, 512));
    }
  }
  return out;
}

extern "C" void portLinkedTexPm64Offer(const uint8_t* raster, const uint8_t* data, const uint8_t* dataEnd, int w,
                                       int h, const uint8_t* pal, const uint32_t* palettes, int paletteCount,
                                       const void* tex, int texW, int texH) {
  if (raster == nullptr || pal == nullptr || tex == nullptr || w <= 0 || h <= 0 || texW < w || texH < h ||
      raster >= dataEnd) {
    return;
  }
  const int stride = ((w >> 1) + 7) / 8 * 8; // (gDPLoadTextureBlock_4b's line: its rows padded to 8 bytes)
  Offer o;
  o.game = kPm64;
  o.crc = riceNumber(raster, dataEnd, w, h, 0, stride);
  const int cimax = maxCi4(raster, dataEnd, w, h, stride);
  o.pal = riceNumber(pal, pal + 32, cimax + 1, 1, 2, 512);
  o.spritePals = spritePalCrcs(data, dataEnd, palettes, paletteCount, cimax);
  std::memcpy(o.palRaw, pal, 32);
  o.cimax = cimax;
  o.w = w;
  o.h = h;
  o.texW = texW;
  o.texH = texH;
  offer(std::move(o), tex);
}

extern "C" int portLinkedTexPm64Has(const uint8_t* raster, const uint8_t* data, const uint8_t* dataEnd, int w, int h,
                                    const uint8_t* pal, const uint32_t* palettes, int paletteCount) {
  static std::unordered_map<uint64_t, std::pair<unsigned, int>> sCache;
  if (raster == nullptr || pal == nullptr || w <= 0 || h <= 0 || raster >= dataEnd || (sOn != nullptr && *sOn == 0)) {
    return 0;
  }
  std::lock_guard lk(sLock);
  if (sRiceExact.empty() && sRiceCrc.empty() && sRicePal.empty()) {
    return 0;
  }
  const uint64_t id = reinterpret_cast<uintptr_t>(raster) * 0x9E3779B97F4A7C15ull ^ reinterpret_cast<uintptr_t>(pal);
  if (auto it = sCache.find(id); it != sCache.end() && it->second.first == sGeneration) {
    return it->second.second;
  }
  const int stride = ((w >> 1) + 7) / 8 * 8;
  const int cimax = maxCi4(raster, dataEnd, w, h, stride);
  const uint32_t crc = riceNumber(raster, dataEnd, w, h, 0, stride);
  const uint32_t palCrc = riceNumber(pal, pal + 32, cimax + 1, 1, 2, 512);
  const int has =
      findRice(crc, palCrc, spritePalCrcs(data, dataEnd, palettes, paletteCount, cimax)) != nullptr ? 1 : 0;
  if (sCache.size() > 50000) {
    sCache.clear();
  }
  sCache[id] = {sGeneration, has};
  return has;
}

extern "C" void portLinkedTexSsOffer(const uint8_t* guest, size_t guestBytes, int w, int h, int fmt, const void* tex) {
  if (guest == nullptr || tex == nullptr || guestBytes == 0 || w <= 0 || h <= 0 || w > 1024 || h > 1024) {
    return;
  }
  Offer o;
  o.game = kSs;
  o.hash = city::hash64(guest, guestBytes);
  o.pal = uint32_t(fmt); // (its format: the dump's name)
  o.w = o.texW = w;
  o.h = o.texH = h;
  offer(std::move(o), tex);
}

extern "C" void portLinkedTexSpmTpl(const uint8_t* tpl, size_t size) {
  static const char* sDir = SDL_getenv("TTYD_LINKEDTEX_DUMP");
  if (tpl == nullptr || size < 12) {
    return;
  }
  std::lock_guard lk(sLock);
  static std::unordered_set<std::string> sDone;
  const std::string dir = sDir != nullptr ? std::string(sDir) + "/spm" : std::string();
  for (const hd::TplImage& t : hd::parseTpl(tpl, size)) {
    const size_t bytes = hd::gxBaseSize(t.w, t.h, t.format);
    if (bytes == 0 || t.dataOffset + bytes > size) {
      continue;
    }
    const uint64_t hash = hd::hashTexels(tpl + t.dataOffset, bytes);
    const uint64_t key = spmKey(hash, uint32_t(t.w), uint32_t(t.h));
    if (sSpmSeen.size() < 200000 && sSpmSeen.insert(key).second && sApplied) {
      registerSpm(key);
    }
    if (dir.empty() || sDir[0] == '\0') {
      continue;
    }
    hd::Image img;
    // (a palette format's name needs its palette's hash: those are left out of the dump)
    if (!hd::decodeGx(tpl + t.dataOffset, bytes, t.w, t.h, t.format, img)) {
      continue;
    }
    char name[96];
    std::snprintf(name, sizeof(name), "tex1_%dx%d%s_%016llx_%d.png", t.w, t.h, t.levels > 1 ? "_m" : "",
                  static_cast<unsigned long long>(hash), t.format);
    if (!sDone.insert(name).second) {
      continue;
    }
    SDL_CreateDirectory(dir.c_str());
    const std::vector<uint8_t> png = hd::encodePng(img);
    portfile::writeAll(dir + "/" + name, png.data(), png.size(), portfile::kNoSync);
    std::printf("[linkedtex] dumped spm/%s\n", name);
  }
}
