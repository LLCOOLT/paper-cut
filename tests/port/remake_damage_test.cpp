// The remake's file readers on damaged files (cut short, empty, wrong numbers in them): each says it can't read them, and
// none reads past its memory, goes round for ever or asks for gigabytes. Made-up files only (remake_made.h): a texture
// set, a font, a 2D layout, a material's colour, a room's lamps, a data file and a picture of a texture pack. Built with
// -fsanitize=address (an *-asan-us preset) a read past the end is said too. The room scripts' reader has the same in remake_script_start_test.
#include "../../port/settings/hd/remake_layout.cpp" // (its reader is its own: not in a header)

#include "../../port/settings/hd/hd_core.h"
#include "../../port/settings/hd/remake_font.h"
#include "../../port/settings/hd/remake_ui.h"
#include "cpu_time.h"
#include "damage.h"
#include "remake_made.h"

#include <cstdlib>
#include <functional>
#include <new>
#include <set>

bool readLamps(const std::vector<uint8_t>& d); // (remake_damage_lamps.cpp)

// every request for memory passes here: none of these small files is worth more than this
constexpr size_t kMostAsked = size_t(64) << 20;
static size_t sMostAsked;
void* operator new(size_t n) {
  sMostAsked = std::max(sMostAsked, n);
  void* p = n <= kMostAsked ? std::malloc(n + (n == 0)) : nullptr;
  if (p == nullptr) {
    throw std::bad_alloc();
  }
  return p;
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, size_t) noexcept { std::free(p); }

namespace {

int sFailed;

void expect(bool ok, const char* reader, const char* what) {
  if (!ok) {
    std::printf("FAIL: %s: %s\n", reader, what);
    sFailed++;
  }
}

bool asked(const char* reader, const std::function<bool(const std::vector<uint8_t>&)>& read, const std::vector<uint8_t>& d) {
  try {
    return read(d);
  } catch (const std::bad_alloc&) {
    expect(false, reader, "a damaged copy asks for more memory than its bytes can fill");
    return false;
  }
}

// read(bytes) for the whole file (must be read), every length of it shorter, and thousands of copies with some bytes or
// numbers changed, each in a block of its own size
void copies(const char* reader, const std::vector<uint8_t>& whole, const std::function<bool(const std::vector<uint8_t>&)>& read) {
  int opened = 0;
  expect(asked(reader, read, whole), reader, "the whole file isn't read");
  for (size_t n = 0; n < whole.size(); n += n < 256 ? 1 : 37) {
    asked(reader, read, std::vector<uint8_t>(whole.begin(), whole.begin() + ptrdiff_t(n)));
  }
  for (int t = 0; t < 6000; t++) {
    std::vector<uint8_t> bad = whole;
    // (a third of them in its head, a third anywhere, a third a 64-bit number near the top or the 32 bits' middle)
    if (t % 3 == 2) {
      static const uint64_t kFar[] = {~0ull, ~0ull - 7, 1ull << 63, 0x7FFFFFFFFFFFFFFFull, 0xFFFFFFFFull, 0x100000000ull, 0x7FFFFFF8ull};
      const uint64_t v = kFar[damageRand() % 7] - damageRand() % 3 * 0x60;
      std::memcpy(&bad[(damageRand() % (bad.size() / 8)) * 8], &v, 8);
    } else {
      bad.resize(damage(bad.data(), bad.size(), t % 3 == 0 ? 0x80 : 0));
    }
    const double from = cpuSeconds();
    opened += asked(reader, read, std::vector<uint8_t>(bad)) ? 1 : 0;
    if (cpuSeconds() - from > 3) {
      expect(false, reader, "a damaged copy took more than three seconds");
      break;
    }
  }
  std::printf("remake_damage_test: %s: 6000 damaged copies, %d still opened\n", reader, opened);
}

bool readBntx(const std::vector<uint8_t>& d) {
  rtex::Bntx b;
  std::string err;
  rtex::namesSeen(d.data(), d.size());
  if (!rtex::parseBntx(d.data(), d.size(), b, err)) {
    return false;
  }
  bool ok = !b.textures.empty();
  for (const rtex::Texture& t : b.textures) {
    hd::Image img;
    ok = rtex::decodeTexture(b, t, img, err) && img.w > 0 && ok;
    rtex::decodeTextureLevel(b, t, 1, img, err);
  }
  return ok;
}

bool readFont(const std::vector<uint8_t>& d) {
  rtex::Font f;
  std::string err;
  rtex::FontLine line;
  return rtex::parseFont(d, f, err) && rtex::drawLine(f, U"HABBA", line) && line.w > 0;
}

bool readLayout(const std::vector<uint8_t>& d) {
  PortRemakeLayout l;
  float x = 0, y = 0, box[4];
  if (!parse(d, l)) {
    return false;
  }
  for (const char* bone : {"root", "arm", "hand"}) {
    portRemakeLayoutBone(&l, bone, &x, &y);
    portRemakeLayoutScale(&l, bone, &x, &y);
    portRemakeLayoutBox(&l, bone, &box[0], &box[1], &box[2], &box[3]);
    for (int value = 0; value < 10; value++) {
      for (float frame : {-1.0f, 0.0f, 4.5f, 1e9f}) {
        portRemakeLayoutAnim(&l, "move", bone, value, frame, &x);
      }
    }
  }
  float four[4];
  portRemakeLayoutParam(&l, "skin", "diffuse", four, 4);
  return portRemakeLayoutBone(&l, "hand", &x, &y) != 0;
}

bool readElf(const std::vector<uint8_t>& d) {
  RtElf* e = rtElfFromBytes(d.data(), d.size());
  bool ok = false;
  for (int i = 0; i < rtElfSymCount(e); i++) {
    const RtSym* s = rtElfSymAt(e, i);
    // (a table's readers count its records by its size)
    for (uint64_t o = 0; o < s->size && o < 4096; o += 8) {
      uint64_t into = 0;
      const char* text = rtElfStr(e, s, o);
      const RtSym* to = rtElfPtr(e, s, o, &into);
      ok = ok || (text != nullptr && std::strcmp(text, "second") == 0);
      (void)rtElfU32(e, s, o);
      if (to != nullptr) {
        rtElfData(e, to, into, 4);
      }
    }
    if (s->size != 0) {
      const uint8_t* all = rtElfData(e, s, 0, s->size);
      volatile uint8_t last = all != nullptr ? all[s->size - 1] : 0;
      (void)last;
    }
  }
  rtElfSym(e, "kTable");
  rtElfSymSuffix(e, "Words");
  rtElfFree(e);
  return ok;
}

bool readColour(const std::vector<uint8_t>& d) {
  uint8_t rgb[3] = {};
  return rtex::materialColour(d.data(), d.size(), "skin", "diffuse", rgb) && rgb[0] == 255 && rgb[1] == 128;
}

bool readPicture(const std::vector<uint8_t>& d) {
  hd::Image img;
  return hd::decodeFile(d, img) && img.w > 0;
}

} // namespace

// (what the readers stand on: no folder, no names)
extern "C" {
const char* portPracticeUserDir(void) { return ""; }
int portRemakeFolderFile(const char*, char*, size_t) { return 0; }
FILE* portRemakeOpenRead(const char*) { return nullptr; }
const char* portRemakeMusicFolder(void) { return ""; }
int portRemakeIsTreePath(const char*) { return 0; }
int rtNamesReady(void) { return 1; }
int rtNamesBusy(void) { return 0; }
int rtNamesLoad(const char*) { return 0; }
void rtNamesBuildAsync(const char*) {}
void rtNameSeen(const char*, size_t) {}
uint64_t rtNameHash(const char*, size_t) { return 0; }
const char* rtNameOf(const char* s) { return s; }
int rtNameEq(const char* committed, const char* name) { return std::strcmp(committed, name) == 0; }
int rtNameEndsWith(const char*, const char*) { return 0; }
int rtNameHasKey(const char*) { return 0; }
}

int main() {
  std::setvbuf(stdout, nullptr, _IONBF, 0); // (a crash shows which reader it was)
  copies("a texture set", made::bntx(16, 16, 1, 0x1D01, 512, "sheets"), readBntx);
  copies("a font", made::font(), readFont);
  copies("a 2D layout", made::model(), readLayout);
  copies("a material's colour", made::model(), readColour);
  copies("a room's lamps", made::lamps(), readLamps);
  copies("a data file", made::elf(), readElf);
  hd::Image img;
  img.resize(20, 12);
  for (size_t i = 0; i < img.px.size(); i++) {
    img.px[i] = uint8_t(i * 7);
  }
  std::vector<uint8_t> png = hd::encodePng(img);
  copies("a PNG", png, readPicture);
  // (a picture that says it is 16384 x 16384, with the bytes of a small one: a gigabyte was made ready for it)
  for (size_t at : {16, 20}) {
    png[at] = png[at + 1] = png[at + 3] = 0;
    png[at + 2] = 0x40;
  }
  sMostAsked = 0;
  expect(!asked("a PNG", readPicture, png) && sMostAsked < (size_t(1) << 20), "a PNG", "a size its bytes can't hold is asked room for");
  copies("a DDS", hd::encodeDdsBc7(img), readPicture);
  // (a bone that is its own ancestor: the way up the row of bones never came to its end)
  std::vector<uint8_t> ring = made::model();
  PortRemakeLayout l;
  const std::vector<uint8_t> whole = ring;
  size_t arr;
  uint64_t at;
  std::memcpy(&at, &ring[0x28], 8), std::memcpy(&at, &ring[size_t(at) + 0x18], 8), std::memcpy(&at, &ring[size_t(at) + 0x10], 8);
  arr = size_t(at);
  ring[arr + 0x2A] = 2, ring[arr + 0x2B] = 0; // (the first bone's parent: the last)
  float x = 0, y = 0;
  expect(parse(ring, l) && portRemakeLayoutBone(&l, "hand", &x, &y) == 1, "a 2D layout", "bones in a ring");
  // (a font whose widths lead back to themselves)
  std::vector<uint8_t> loop = made::font();
  uint32_t info = 0x14 + 8, wide;
  std::memcpy(&wide, &loop[info + 16], 4);
  std::memcpy(&loop[wide + 4], &wide, 4);
  expect(readFont(loop), "a font", "widths in a ring");
  std::printf("remake_damage_test: %d failed\n", sFailed);
  return sFailed != 0;
}
