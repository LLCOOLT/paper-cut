// The records that go with a save (port/settings/features/save_records.h) come from outside: a pack that is damaged, cut
// short, too big or made up is refused whole, none of it is a path, and a sound one comes back as it was written and finds
// its save by the save itself or its file's id, wherever it was on the card.
//   save_records_test
#include "../../port/settings/features/save_records.h"
#include "port/cardsave_pc.h"
#include "port/file_in_play.h"
#include "port/file_write.h"
#include "port/settings.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

extern "C" {
const char* portSettingsUserPath(void) { return "save_records_test_no_such_folder"; }
void portFileRecordsFlush(void) {}
unsigned long long portGameWaitBegin(void) { return 0; }
void portGameWaitEnd(unsigned long long, int, const char*) {}
void portBgReplaceSynced(const char* path, const char* data, size_t n) { portFileWriteAll(path, data, n); }
// a made-up save: "SAVE", its count, and its block
int portSaveImageInfo(const uint8_t* image, PortSaveInfo* info) {
  std::memset(info, 0, sizeof(*info));
  info->valid = std::memcmp(image, "SAVE", 4) == 0;
  info->saveCount = image[4];
  std::snprintf(info->name, sizeof(info->name), "A");
  return info->valid;
}
const char* portCardImageExtra(const uint8_t* image) {
  const char* text = reinterpret_cast<const char*>(image + PORT_CARD_EXTRA_AT);
  return std::memcmp(text, PORT_CARD_EXTRA_MAGIC, sizeof(PORT_CARD_EXTRA_MAGIC) - 1) == 0 ? text : nullptr;
}
}

namespace {
int sFailed;
void ok(bool is, const char* what) {
  if (!is) {
    std::printf("FAILED: %s\n", what);
    sFailed++;
  }
}

constexpr size_t kAt = 0x40 + PORT_CARD_META_SIZE, kSlot = PORT_CARD_SLOT_SIZE;
std::vector<uint8_t> card() { return std::vector<uint8_t>(kAt + 8 * kSlot, 0); }
void put(std::vector<uint8_t>& gci, int slot, int count, const char* id) {
  for (const int k : {slot, slot + 4}) {
    uint8_t* p = gci.data() + kAt + size_t(k) * kSlot;
    std::memset(p, 0, kSlot);
    std::memcpy(p, "SAVE", 4);
    p[4] = uint8_t(count);
    if (id != nullptr) {
      std::snprintf(reinterpret_cast<char*>(p + PORT_CARD_EXTRA_AT), 100, "%sid=%s\n", PORT_CARD_EXTRA_MAGIC, id);
    }
  }
}
std::vector<uint8_t> bytesOf(const char* s) { return std::vector<uint8_t>(s, s + std::strlen(s)); }

// one file's pack with one record of that name, its checksum right
std::vector<uint8_t> made(const std::string& name, const std::vector<uint8_t>& bytes, const std::string& id = "aa11") {
  portrec::Pack p;
  p.release = 'E';
  portrec::File f;
  f.id = id;
  f.image = 1;
  f.has = true;
  f.records[name] = bytes;
  p.files.push_back(f);
  return portrec::write(p);
}
bool reads(const std::vector<uint8_t>& b, portrec::Pack& p, bool pictures = false) {
  const std::vector<uint8_t> exact(b); // (its own allocation: a read past the end is caught by a checked build)
  return portrec::read(exact.data(), exact.size(), p, pictures);
}
} // namespace

int main() {
  portrec::Pack p;
  // there and back
  std::vector<uint8_t> gci = card();
  put(gci, 0, 5, "aa11");
  put(gci, 2, 9, nullptr); // (from a GameCube: no id)
  portrec::Pack from;
  from.release = 'E';
  for (const int k : {0, 2}) {
    portrec::File f = portrec::match(gci, k, nullptr);
    f.has = true;
    f.records["achievements.txt"] = bytesOf(k == 0 ? "name=A\n2 2026-01-01\n" : "name=A\n7 2026-01-01\n");
    f.records["area_maps.txt"] = bytesOf("name=A\nv gor_01\n");
    from.files.push_back(f);
  }
  const std::vector<uint8_t> good = portrec::write(from);
  ok(reads(good, p) && p.release == 'E' && p.files.size() == 2 && p.files[0].records == from.files[0].records &&
         p.files[1].id == from.files[1].id && portrec::any(p), "a sound pack comes back as it was");
  std::vector<uint8_t> padded = good;
  padded.resize(padded.size() + 5000, 0xFF);
  ok(reads(padded, p), "with a card's block filled up after it");
  // its save, in the other files of another card
  std::vector<uint8_t> other = card();
  put(other, 3, 5, "aa11");
  put(other, 1, 9, nullptr);
  put(other, 0, 1, "bb22");
  ok(portrec::match(other, 3, &p).records == from.files[0].records, "a save in another file has its records");
  ok(portrec::match(other, 1, &p).records == from.files[1].records, "also one with no id");
  ok(!portrec::match(other, 0, &p).has && !portrec::match(other, 2, &p).has, "another save, or no save, has none of them");
  put(other, 3, 6, "aa11");
  ok(portrec::match(other, 3, &p).has, "the same file saved since is that file");
  // damaged and cut short
  int taken = 0;
  for (size_t n = 0; n < good.size(); n++) {
    taken += reads(std::vector<uint8_t>(good.begin(), good.begin() + long(n)), p) ? 1 : 0;
    std::vector<uint8_t> bad = good;
    bad[n] ^= uint8_t(1 + n % 255);
    taken += reads(bad, p) ? 1 : 0;
    ok(p.files.empty(), "nothing is left of one refused");
  }
  ok(taken == 0, "each byte changed, each length cut: refused");
  // made up, the checksum right: random bodies never read past their end, nor say anything but known names
  std::srand(7);
  for (int i = 0; i < 200000; i++) {
    std::vector<uint8_t> bad = good;
    const int edits = 1 + std::rand() % 4;
    for (int k = 0; k < edits; k++) {
      bad[24 + size_t(std::rand()) % (bad.size() - 24)] = uint8_t(std::rand());
    }
    if (std::rand() % 4 == 0) {
      bad.resize(24 + size_t(std::rand()) % (bad.size() - 24));
    }
    uint64_t h = 14695981039346656037ull;
    for (size_t k = 24; k < bad.size(); k++) {
      h = (h ^ bad[k]) * 1099511628211ull;
    }
    const uint32_t size = uint32_t(bad.size() - 24);
    for (int k = 0; k < 4; k++) {
      bad[12 + size_t(k)] = uint8_t(size >> (8 * k));
    }
    for (int k = 0; k < 8; k++) {
      bad[16 + size_t(k)] = uint8_t(h >> (8 * k));
    }
    if (reads(bad, p, i % 2 == 0)) {
      for (const portrec::File& f : p.files) {
        ok(f.id.empty() || portrec::validId(f.id), "an id is digits and a-f");
        ok(f.slot >= 0 && f.slot < 4, "a file is one of four");
        for (const auto& [name, bytes] : f.records) {
          ok(name.find("..") == std::string::npos && name.find('\\') == std::string::npos && name.find(':') == std::string::npos &&
                 (name.find('/') == std::string::npos || name.rfind("scrapbook/", 0) == 0), "no path");
        }
      }
    }
  }
  for (const char* name : {"../achievements.txt", "/etc/passwd", "C:\\x.txt", "settings.txt", "achievements.txt/../x", "slot/x",
                           "scrapbook", "scrapbook/../x.png", "scrapbook/a.exe", "scrapbook/a/b.png", ""}) {
    ok(reads(made(name, bytesOf("x")), p, true) && p.files[0].records.empty() && !p.files[0].has, "a name that is none of them is left out");
  }
  ok(reads(made("scrapbook/039_1_1.png", bytesOf("x")), p) && !portrec::any(p), "no picture from another device");
  ok(reads(made("scrapbook/039_1_1.png", bytesOf("x")), p, true) && portrec::any(p), "one from a whole backup");
  ok(!reads(made("achievements.txt", std::vector<uint8_t>(5, 0)), p), "a text with a zero in it is none");
  ok(!reads(made("achievements.txt", std::vector<uint8_t>(300u << 10, 'a')), p), "nor one of 300 KB");
  ok(!reads(made("chapter_replay.bin", bytesOf("nothing")), p), "nor any file as a chapter's kept story");
  ok(!reads(made("achievements.txt", bytesOf("x"), "../../x"), p), "an id that is a path is none");
  std::printf("save_records_test: %s\n", sFailed ? "FAILED" : "ok");
  return sFailed != 0;
}
