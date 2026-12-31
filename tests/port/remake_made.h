// Small made-up files in the remake's formats (a texture set, a font, a model with a skeleton and an animation, a room's
// lamps, a data file), for the readers' tests: every byte of them is written here, nothing is from a game.
#pragma once

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

namespace made {

struct File {
  std::vector<uint8_t> d;
  size_t used; // (what bytes() gave out so far)
  explicit File(size_t size, size_t head) : d(size), used(head) {}
  void w8(size_t o, unsigned v) { d[o] = uint8_t(v); }
  void w16(size_t o, unsigned v) { w8(o, v & 255), w8(o + 1, v >> 8); }
  void w32(size_t o, uint32_t v) { w16(o, v & 0xFFFF), w16(o + 2, v >> 16); }
  void w64(size_t o, uint64_t v) { w32(o, uint32_t(v)), w32(o + 4, uint32_t(v >> 32)); }
  void f32(size_t o, float v) {
    uint32_t u;
    std::memcpy(&u, &v, 4);
    w32(o, u);
  }
  size_t bytes(size_t n) { // (a block of its own, on a place of 8)
    const size_t at = used;
    used = (used + n + 7) & ~size_t(7);
    if (used > d.size()) {
      d.resize(used);
    }
    return at;
  }
  size_t str(const char* s) { // a u16 length and the text
    const size_t n = std::strlen(s), at = bytes(n + 3);
    w16(at, unsigned(n));
    std::memcpy(&d[at + 2], s, n);
    return at;
  }
  size_t names(const std::vector<const char*>& list) { // a dictionary: its count at 4, 16 bytes an entry after the root
    const size_t at = bytes(8 + 16 * (list.size() + 1));
    w32(at + 4, uint32_t(list.size()));
    for (size_t i = 0; i < list.size(); i++) {
      w64(at + 8 + 16 * (i + 1) + 8, str(list[i]));
    }
    return at;
  }
};

// a texture set with one texture of one level, its blocks counting up
inline std::vector<uint8_t> bntx(int w, int h, int layers, uint32_t format, size_t layerBytes, const char* name) {
  File f(0x58, 0x58);
  std::memcpy(f.d.data(), "BNTX", 4);
  f.w16(0x0C, 0xFEFF);
  std::memcpy(&f.d[0x20], "NX  ", 4);
  f.w32(0x24, 1);
  const size_t list = f.bytes(8), t = f.bytes(0xA0), mips = f.bytes(8);
  f.w64(0x28, list);
  f.w64(list, t);
  std::memcpy(&f.d[t], "BRTI", 4);
  f.w8(t + 0x11, 2);
  f.w16(t + 0x16, 1);
  f.w32(t + 0x1C, format);
  f.w32(t + 0x24, uint32_t(w));
  f.w32(t + 0x28, uint32_t(h));
  f.w32(t + 0x2C, 1);
  f.w32(t + 0x30, uint32_t(layers));
  f.w32(t + 0x50, uint32_t(layerBytes * size_t(layers)));
  f.w32(t + 0x58, 0x05040302);
  f.w64(t + 0x60, f.str(name));
  f.w64(t + 0x70, mips);
  const size_t data = f.bytes(layerBytes * size_t(layers));
  f.w64(mips, data);
  for (size_t i = 0; i < layerBytes * size_t(layers); i++) {
    f.d[data + i] = uint8_t(i * 37);
  }
  f.w32(0x1C, uint32_t(f.d.size()));
  return f.d;
}

// a font of two sheets, letters A to H, one kerned pair
inline std::vector<uint8_t> font() {
  File f(0x14, 0x14);
  std::memcpy(f.d.data(), "FFNT\xFF\xFE", 6);
  f.w16(6, 0x14);
  const size_t info = f.bytes(8 + 0x18), table = f.bytes(8 + 0x1C), wide = f.bytes(8 + 8 + 8 * 3),
               map = f.bytes(8 + 16 + 4), kern = f.bytes(8 + 4 + 8 + 4 + 8);
  const char* const tag[] = {"FINF", "TGLP", "CWDH", "CMAP", "KRNG"};
  const size_t at[] = {info, table, wide, map, kern};
  for (int i = 0; i < 5; i++) {
    std::memcpy(&f.d[at[i]], tag[i], 4);
    f.w32(at[i] + 4, uint32_t((i < 4 ? at[i + 1] : f.used) - at[i]));
  }
  f.w8(info + 8 + 3, 12);
  f.w16(info + 8 + 4, 16);
  f.w8(info + 8 + 9, 7), f.w8(info + 8 + 10, 7);
  f.w32(info + 8 + 12, uint32_t(table + 8));
  f.w32(info + 8 + 16, uint32_t(wide + 8));
  f.w32(info + 8 + 20, uint32_t(map + 8));
  const size_t t = table + 8;
  f.w8(t, 7), f.w8(t + 1, 7), f.w8(t + 2, 2); // cells of 7, two sheets of 2 x 2
  f.w16(t + 12, 2), f.w16(t + 14, 2), f.w16(t + 16, 16), f.w16(t + 18, 16);
  f.w16(wide + 8 + 2, 7);
  for (size_t g = 0; g < 8; g++) {
    f.w8(wide + 8 + 8 + 3 * g + 1, 6), f.w8(wide + 8 + 8 + 3 * g + 2, 7);
  }
  f.w32(map + 8, 'A'), f.w32(map + 12, 'H');
  f.w32(kern + 8, 1), f.w32(kern + 12, 'A'), f.w32(kern + 16, 12);
  f.w32(kern + 20, 1), f.w32(kern + 24, 'B'), f.w16(kern + 28, 0xFFFF);
  const std::vector<uint8_t> sheets = bntx(16, 16, 2, 0x1D01, 512, "sheets"); // (BC4: 4 x 4 blocks of 8 bytes, one GOB)
  const size_t b = f.bytes(sheets.size());
  std::memcpy(&f.d[b], sheets.data(), sheets.size());
  f.w32(t + 20, uint32_t(b));
  return f.d;
}

// a model: three bones in a row, a material, a square on the last bone, an animation that moves it and one that hides it
inline std::vector<uint8_t> model() {
  File f(0x100, 0x100);
  std::memcpy(f.d.data(), "FRES    ", 8);
  const size_t mdl = f.bytes(0x78), sk = f.bytes(0x40), bones = f.bytes(3 * 0x60), shape = f.bytes(0x60),
               mat = f.bytes(0xA8), fv = f.bytes(0x60), mesh = f.bytes(0x38), attr = f.bytes(3 * 16), size = f.bytes(16),
               stride = f.bytes(16), info = f.bytes(16);
  f.w64(0x28, mdl);
  f.w16(0xDC, 1);
  f.w64(0xB0, info);
  std::memcpy(&f.d[mdl], "FMDL", 4);
  f.w64(mdl + 0x18, sk), f.w64(mdl + 0x28, shape), f.w64(mdl + 0x38, mat);
  f.w16(mdl + 0x6A, 1), f.w16(mdl + 0x6C, 1);
  const char* const bone[] = {"root", "arm", "hand"};
  f.w64(sk + 8, f.names({bone[0], bone[1], bone[2]}));
  f.w64(sk + 0x10, bones);
  f.w16(sk + 0x3A, 3);
  for (size_t i = 0; i < 3; i++) {
    const size_t b = bones + i * 0x60;
    f.w64(b, f.str(bone[i]));
    f.w16(b + 0x2A, i == 0 ? 0xFFFF : unsigned(i - 1));
    f.w16(b + 0x2C, 0xFFFF), f.w16(b + 0x2E, 0xFFFF);
    f.w32(b + 0x34, 1);
    f.f32(b + 0x38, 1), f.f32(b + 0x3C, 1), f.f32(b + 0x40, 1), f.f32(b + 0x50, 1);
    f.f32(b + 0x54, 2);
  }
  // the material: a texture, one parameter
  std::memcpy(&f.d[mat], "FMAT", 4);
  f.w64(mat + 8, f.str("skin"));
  const size_t tex = f.bytes(8), par = f.bytes(0x20), val = f.bytes(16);
  f.w64(tex, f.str("skin_a"));
  f.w64(mat + 0x30, tex);
  f.w8(mat + 0x9D, 1);
  f.w64(mat + 0x50, par), f.w64(mat + 0x58, f.names({"diffuse"})), f.w64(mat + 0x60, val);
  f.w64(par + 8, f.str("diffuse"));
  f.w8(par + 0x11, 16);
  f.f32(val, 1), f.f32(val + 4, 0.5f);
  // the shape: four corners (position, texture coordinates, normal: three floats, two floats, three floats)
  f.w64(shape + 8, f.str("square"));
  f.w64(shape + 0x10, fv), f.w64(shape + 0x18, mesh);
  f.w16(shape + 0x54, 2);
  f.w8(shape + 0x5B, 1);
  f.w64(fv + 8, attr), f.w64(fv + 0x30, size), f.w64(fv + 0x38, stride);
  f.w8(fv + 0x4C, 3), f.w8(fv + 0x4D, 1);
  f.w32(fv + 0x50, 4);
  const char* const what[] = {"_p0", "_u0", "_n0"};
  const unsigned kind[] = {0x1805, 0x1705, 0x1805}, off[] = {0, 12, 20};
  for (size_t i = 0; i < 3; i++) {
    f.w64(attr + 16 * i, f.str(what[i]));
    f.w32(attr + 16 * i + 8, kind[i]);
    f.w16(attr + 16 * i + 0xC, off[i]);
  }
  f.w32(size, 128), f.w32(stride, 32);
  const size_t pool = f.bytes(128 + 24);
  f.w64(info + 8, pool);
  for (size_t v = 0; v < 4; v++) {
    f.f32(pool + 32 * v, v == 1 || v == 2 ? 1.0f : 0.0f);
    f.f32(pool + 32 * v + 4, v >= 2 ? 1.0f : 0.0f);
    f.f32(pool + 32 * v + 28, 1);
  }
  f.w32(mesh + 0x20, 128), f.w32(mesh + 0x24, 3), f.w32(mesh + 0x28, 1), f.w32(mesh + 0x2C, 6);
  const unsigned corner[] = {0, 1, 2, 0, 2, 3};
  for (size_t i = 0; i < 6; i++) {
    f.w16(pool + 128 + 2 * i, corner[i]);
  }
  // the animations: the hand moves along x (a straight line and a curved one), and is hidden from frame 5 on
  const size_t ska = f.bytes(0x50), ba = f.bytes(0x38), cv = f.bytes(2 * 0x30), fr = f.bytes(8), key = f.bytes(32);
  f.w16(0xE2, 1), f.w64(0x58, ska);
  f.w64(ska + 8, f.str("move")), f.w64(ska + 0x28, ba), f.w32(ska + 0x40, 10), f.w16(ska + 0x4C, 1);
  f.w64(ba, f.str("hand")), f.w64(ba + 8, cv), f.w8(ba + 0x2E, 2);
  f.f32(fr + 4, 10);
  for (size_t c = 0; c < 2; c++) { // (linear, two numbers a key; cubic, four)
    const size_t o = cv + c * 0x30;
    f.w64(o, fr), f.w64(o + 8, key), f.w16(o + 0x10, c == 0 ? 0x10 : 0), f.w16(o + 0x12, 2);
    f.w32(o + 0x14, c == 0 ? 0x10 : 0x14), f.f32(o + 0x1C, 10), f.f32(o + 0x20, 1);
  }
  f.f32(key + 4, 5), f.f32(key + 8, 5);
  const size_t bva = f.bytes(0x60), who = f.bytes(8), base = f.bytes(8), hide = f.bytes(0x30), hf = f.bytes(8),
               hk = f.bytes(8);
  f.w16(0xE6, 1), f.w64(0x78, bva);
  f.w64(bva + 8, f.str("hide")), f.w64(bva + 0x28, hide), f.w64(bva + 0x30, base), f.w64(bva + 0x38, who);
  f.w32(bva + 0x50, 10), f.w16(bva + 0x58, 1), f.w16(bva + 0x5A, 1);
  f.w64(who, f.str("hand")), f.w8(base, 1);
  f.w64(hide, hf), f.w64(hide + 8, hk), f.w16(hide + 0x10, 0x60), f.w16(hide + 0x12, 2), f.f32(hide + 0x1C, 10);
  f.f32(hf + 4, 5), f.w8(hk, 1);
  f.bytes(16);
  return f.d;
}

// a room's lamp file: two scenes of two lamps (a torch that flickers, a spot), and the table of the lamps' places
inline std::vector<uint8_t> lamps() {
  File f(0xD0, 0xD0);
  std::memcpy(f.d.data(), "FRES", 4);
  const size_t scene = f.bytes(2 * 0x60), light = f.bytes(2 * 0x58), base = f.bytes(12 * 4), data = f.bytes(0x40),
               list = f.bytes(13 * 4), cv = f.bytes(2 * 0x30), fr = f.bytes(8), key = f.bytes(32), part = f.bytes(0x10),
               table = f.bytes(8 + 2 * 0x60);
  const char* const sceneName[] = {"day", "night"};
  const char* const lightName[] = {"torch", "stage"};
  const char* const kind[] = {"point", "spot"};
  f.w64(0x98, scene), f.w64(0xA0, f.names({sceneName[0], sceneName[1]}));
  f.w64(0xB8, part), f.w64(0xC0, f.names({"places"}));
  const size_t both = f.names({lightName[0], lightName[1]});
  for (size_t i = 0; i < 2; i++) {
    const size_t s = scene + 0x60 * i, l = light + 0x58 * i, c = cv + 0x30 * i;
    std::memcpy(&f.d[s], "FSCN", 4);
    f.w64(s + 8, f.str(sceneName[i])), f.w64(s + 0x28, light), f.w64(s + 0x30, both);
    std::memcpy(&f.d[l], "FLIT", 4);
    f.w16(l + 4, 4 | 1u << 9 | 1u << 10 | 1u << 14); // (looping; on, place and colour stored)
    f.w64(l + 8, f.str(lightName[i])), f.w64(l + 0x10, cv), f.w64(l + 0x18, base), f.w64(l + 0x20, data);
    f.w64(l + 0x30, f.str(kind[i]));
    f.w16(l + 0x50, 1), f.w8(l + 0x52, 2);
    f.w64(c, fr), f.w64(c + 8, key), f.w16(c + 0x10, i == 0 ? 0x10 : 0), f.w16(c + 0x12, 2); // (linear; cubic)
    f.w32(c + 0x14, i == 0 ? 4 : 44), f.f32(c + 0x1C, 10), f.f32(c + 0x20, 1);
    const size_t t = table + 8 + 0x60 * i;
    std::memcpy(&f.d[t], i == 0 ? "by_wall" : "by_door", 7);
    f.w32(t + 0x20, unsigned(i + 1)), f.f32(t + 0x24, 1), f.f32(t + 0x34, 45);
  }
  f.w32(base, 1);
  f.w64(data, f.str("#h3fed5adacd82b8bd")), f.w64(data + 8, list), f.w32(data + 0x10, 13), f.w32(data + 0x14, 1);
  f.f32(list, 3), f.f32(list + 4, 1), f.f32(list + 8, 5);
  f.f32(fr + 4, 10), f.f32(key, 1), f.f32(key + 8, 0.5f);
  f.w64(part, table), f.w32(part + 8, 8 + 2 * 0x60);
  f.w32(table, 1), f.w32(table + 4, 2);
  return f.d;
}

// a data file: a table of two records, each a pointer to a word and a number
inline std::vector<uint8_t> elf() {
  static const char kSec[] = "\0.data\0.symtab\0.rodata.str1.8", kSym[] = "\0kTable";
  File f(0x40, 0x40);
  std::memcpy(f.d.data(), "\x7F" "ELF\2\1\1", 7);
  const size_t data = f.bytes(0x20), words = f.bytes(0x20), sym = f.bytes(3 * 24), rel = f.bytes(2 * 24),
               ss = f.bytes(sizeof(kSec)), st = f.bytes(sizeof(kSym)), sh = f.bytes(7 * 64);
  std::memcpy(&f.d[ss], kSec, sizeof(kSec));
  std::memcpy(&f.d[st], kSym, sizeof(kSym));
  std::memcpy(&f.d[words], "first\0second", 13);
  f.w32(data + 8, 11), f.w32(data + 24, 22);
  f.w32(sym + 24, 1), f.w16(sym + 24 + 6, 1), f.w64(sym + 24 + 16, 32);
  f.w16(sym + 48 + 6, 6); // (the words' section itself)
  for (size_t i = 0; i < 2; i++) {
    f.w64(rel + 24 * i, 16 * i), f.w64(rel + 24 * i + 8, (uint64_t(2) << 32) | 0x101), f.w64(rel + 24 * i + 16, 6 * i);
  }
  const struct { uint32_t name, type; size_t off, size; uint32_t link, info; } sec[7] = {
      {0, 0, 0, 0, 0, 0},           {1, 1, data, 0x20, 0, 0},       {7, 2, sym, 3 * 24, 4, 1},
      {0, 4, rel, 48, 2, 1},        {0, 3, st, sizeof(kSym), 0, 0}, {0, 3, ss, sizeof(kSec), 0, 0},
      {15, 1, words, 0x20, 0, 0}};
  for (size_t i = 0; i < 7; i++) {
    const size_t h = sh + 64 * i;
    f.w32(h, sec[i].name), f.w32(h + 4, sec[i].type), f.w64(h + 0x18, sec[i].off), f.w64(h + 0x20, sec[i].size);
    f.w32(h + 0x28, sec[i].link), f.w32(h + 0x2C, sec[i].info);
  }
  f.w64(0x28, sh), f.w16(0x3A, 64), f.w16(0x3C, 7), f.w16(0x3E, 5);
  return f.d;
}

} // namespace made
