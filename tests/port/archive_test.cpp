/* archive_test: the .7z reader (port/settings/features/mods_archive.cpp) on archives written here: one that is
 * right, ones whose files' names leave the folder, whose list tells sizes and an order no archive has, and ones
 * damaged at random. Its files are kept in memory (tests/port/memio). Build with -fsanitize=address to see it. */
#include "SDL3/SDL.h"
#include "damage.h"
#include "port/tr.h"

#include "../../port/settings/features/mods_archive.cpp"

#include <cstdio>

static int sChecks, sFailures;
#define CHECK(c)                                                                  \
  do {                                                                            \
    sChecks++;                                                                    \
    if (!(c)) {                                                                   \
      sFailures++;                                                                \
      std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c);  \
    }                                                                             \
  } while (0)

extern "C" const char* portTr(const char* text) { return text; }

using Bytes = std::vector<uint8_t>;

static void num(Bytes& b, uint64_t v) { // (7z's number: here always its long form)
  b.push_back(0xFF);
  for (int i = 0; i < 8; i++) {
    b.push_back(static_cast<uint8_t>(v >> (8 * i)));
  }
}
static void small(Bytes& b, int v) { b.push_back(static_cast<uint8_t>(v)); }

struct File {
  std::string name, text;
};

enum Part { kPack = 1, kFolders = 2, kSub = 4, kSubFirst = 8 };

struct Shape { // what of the list is told wrongly
  int parts = kPack | kFolders | kSub;
  uint64_t folderSize = 0, subSize = 0, packSize = 0, packPos = 0, files = 0; // (0: the right one)
};

static Bytes archive(const std::vector<File>& files, const Shape& shape = {}) {
  Bytes data, h;
  for (const File& f : files) {
    data.insert(data.end(), f.text.begin(), f.text.end());
  }
  const auto sub = [&] {
    small(h, 0x08);
    small(h, 0x0D);
    num(h, files.size());
    small(h, 0x09);
    for (size_t i = 0; i + 1 < files.size(); i++) {
      num(h, shape.subSize != 0 ? shape.subSize : files[i].text.size());
    }
    small(h, 0x00);
  };
  small(h, 0x01);
  small(h, 0x04);
  if (shape.parts & kSubFirst) {
    sub();
  }
  if (shape.parts & kPack) {
    small(h, 0x06);
    num(h, shape.packPos);
    num(h, 1);
    small(h, 0x09);
    num(h, shape.packSize != 0 ? shape.packSize : data.size());
    small(h, 0x00);
  }
  if (shape.parts & kFolders) {
    small(h, 0x07);
    small(h, 0x0B);
    num(h, 1);
    small(h, 0); // (not in another stream)
    num(h, 1);   // one coder: copy
    small(h, 0x01);
    small(h, 0x00);
    small(h, 0x0C);
    num(h, shape.folderSize != 0 ? shape.folderSize : data.size());
    small(h, 0x00);
  }
  if (shape.parts & kSub) {
    sub();
  }
  small(h, 0x00);
  small(h, 0x05);
  num(h, shape.files != 0 ? shape.files : files.size());
  Bytes names;
  small(names, 0);
  for (const File& f : files) {
    for (const char c : f.name) {
      names.push_back(static_cast<uint8_t>(c));
      names.push_back(0);
    }
    names.push_back(0);
    names.push_back(0);
  }
  small(h, 0x11);
  num(h, names.size());
  h.insert(h.end(), names.begin(), names.end());
  small(h, 0x00);
  small(h, 0x00);

  Bytes a = {'7', 'z', 0xBC, 0xAF, 0x27, 0x1C, 0, 4, 0, 0, 0, 0};
  for (const uint64_t v : {uint64_t(data.size()), uint64_t(h.size())}) {
    for (int i = 0; i < 8; i++) {
      a.push_back(static_cast<uint8_t>(v >> (8 * i)));
    }
  }
  a.resize(32);
  a.insert(a.end(), data.begin(), data.end());
  a.insert(a.end(), h.begin(), h.end());
  return a;
}

// what is unpacked under out/ (its paths), or "" and why when it is refused
static bool unpack(const Bytes& a, std::vector<std::string>& out, std::string& why) {
  memFiles().clear();
  memFiles()["mod.7z"] = a;
  why.clear();
  out.clear();
  const bool ok = modarc::extract("mod.7z", "out", nullptr, why);
  for (const auto& f : memFiles()) {
    if (f.first != "mod.7z") {
      out.push_back(f.first);
    }
  }
  return ok;
}

static bool refused(const Shape& shape) {
  std::vector<std::string> out;
  std::string why;
  return !unpack(archive({{"a.txt", "alpha"}, {"b.txt", "beta"}}, shape), out, why) && !why.empty() && out.empty();
}

int main() {
  std::vector<std::string> out;
  std::vector<std::pair<std::string, uint64_t>> files;
  std::vector<uint8_t> one;
  std::string why;
  const std::vector<File> good = {{"mod.json", "{\"name\": \"x\"}"}, {"files/msg/US/a.txt", "alpha"}, {"b.txt", "beta"}};
  const Bytes a = archive(good);
  CHECK(unpack(a, out, why) && out.size() == 3 && memFiles()["out/files/msg/US/a.txt"].size() == 5);
  CHECK(modarc::list("mod.7z", files, why) && files.size() == 3 && files[2].first == "b.txt" && files[2].second == 4);
  CHECK(modarc::readFile("mod.7z", "b.txt", one, why) && std::string(one.begin(), one.end()) == "beta");

  // names that leave the folder: left out, the others unpacked
  CHECK(unpack(archive({{"../up.txt", "1"},
                        {"..\\up.txt", "2"},
                        {"a/..\\..\\up.txt", "3"},
                        {"C:/up.txt", "4"},
                        {"C:up.txt", "5"},
                        {"/up.txt", "6"},
                        {"\\\\host\\up.txt", "7"},
                        {"NUL", "8"},
                        {"a/con.txt", "9"},
                        {"up.txt:s", "a"},
                        {".. /up.txt", "b"},
                        {"in/kept.txt", "c"}}),
               out, why));
  CHECK(out.size() == 1 && out[0] == "out/in/kept.txt");

  // lists no archive has: refused before anything is written
  Shape s;
  s.parts = kPack | kSubFirst | kFolders; // (files' sizes before the folders they are in)
  CHECK(refused(s));
  s.parts = kPack | kFolders | kSub | kSubFirst;
  CHECK(refused(s));
  s = {};
  s.subSize = ~0ull; // (more than the folder: the last file's size wraps)
  CHECK(refused(s));
  s = {};
  s.folderSize = 1ull << 30; // (a gigabyte out of nine bytes)
  CHECK(refused(s));
  s.folderSize = ~0ull;
  CHECK(refused(s));
  s = {};
  s.packSize = 1ull << 40;
  CHECK(refused(s));
  s.packSize = 1000;
  CHECK(refused(s));
  s = {};
  s.packPos = ~0ull - 40; // (the file's place wraps)
  CHECK(refused(s));
  s = {};
  s.files = 900000;
  CHECK(refused(s));

  // a file too big to be a mod's own page isn't read whole before it is installed
  {
    std::vector<File> big = {{"mod.json", std::string((1u << 20) + 1, 'x')}, {"b.txt", "beta"}};
    memFiles()["mod.7z"] = archive(big);
    CHECK(!modarc::readFile("mod.7z", "mod.json", one, why));
  }

  for (int i = 0; i < 60000; i++) {
    Bytes bad = a;
    const size_t head = 32 + 22; // (the list starts there)
    if (i & 1) {
      bad.resize(damage(bad.data(), bad.size(), 0));
    } else {
      damage(bad.data() + head, bad.size() - head, 0);
    }
    unpack(bad, out, why);
    for (const std::string& p : out) {
      if (p.compare(0, 4, "out/") != 0 || !portPathPlain(p.c_str() + 4)) {
        CHECK(false);
      }
    }
    files.clear();
    modarc::list("mod.7z", files, why);
    modarc::readFile("mod.7z", "mod.json", one, why);
  }
  std::printf("archive_test: %d checks, %d failed\n", sChecks, sFailures);
  return sFailures != 0;
}
