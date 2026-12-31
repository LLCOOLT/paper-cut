// The save checker's search: the game library (sc_game.dll: the real save code) driven through orders of a player's
// actions on a disk in memory, each step held against a book of what the player owns. docs: docs/TESTING.md.
#include "sc_host.h"
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

typedef std::vector<uint8_t> Bytes;
typedef std::shared_ptr<const Bytes> Ref;

static uint64_t mix(uint64_t h, uint64_t v) {
  h ^= v;
  h *= 0x9E3779B97F4A7C15ull;
  return h ^ (h >> 29);
}
static uint64_t hashOf(const void* p, size_t n, uint64_t h = 0x51CA) {
  const uint8_t* b = static_cast<const uint8_t*>(p);
  uint64_t a = h, c = h ^ 0xABCDEF;
  size_t i = 0;
  for (; i + 16 <= n; i += 16) {
    uint64_t x, y;
    memcpy(&x, b + i, 8);
    memcpy(&y, b + i + 8, 8);
    a = (a ^ x) * 0x9E3779B97F4A7C15ull;
    a ^= a >> 32;
    c = (c ^ y) * 0xC2B2AE3D27D4EB4Full;
    c ^= c >> 29;
  }
  uint64_t t = n;
  for (; i < n; i++) {
    t = t * 257 + b[i];
  }
  return mix(mix(a, c), t);
}
static uint64_t hashOf(const std::string& s, uint64_t h = 7) { return hashOf(s.data(), s.size(), h); }

// --- the disk ---
struct Blob {
  Bytes data;
  uint64_t hash;
  long long when;
  int synced, move; // on the disk for certain, or only in the system's memory (since which move)
};
typedef std::shared_ptr<const Blob> BlobRef;
typedef std::map<std::string, BlobRef> Files;

enum Fault { F_NONE, F_KILL, F_TORN, F_POWER, F_FULL, F_LOCK, F_FULL_KILL, // (full from the start, then killed)
             F_UNREAD, // (a file is there, and can't be opened as long as the move lasts)
             F_BRIEF, // (... for a second only: the first to look gives up, the next finds it)
             F_STAYS }; // (orders only: as F_UNREAD, and for the three moves after it)
constexpr int kBriefLooks = 21; // (settings_aurora.c's loadWhole: twenty more after its first)
// a whole move's disk before each of its changes (and half of what it was writing): each way it can be cut off
struct Cut {
  Files before;
  std::string path;
  BlobRef half; // (a write's)
};
struct Disk {
  Files files;
  long long now = 0;
  int move = 0;
  int ops = 0;
  Fault fault = F_NONE;
  int at = -1;
  std::string held; // (F_LOCK: the file another program has open)
  bool hit = false, lastWasData = false;
  int looks = 0; // (F_BRIEF: how often the file held was asked for)
  std::vector<std::string> opNames, openNames; // (openNames: the files opened to be read, each once)
  std::string log;
  bool logging = false, tracing = false;
  std::set<std::string> made; // (this move's new folders)
  std::vector<Cut> trace;
} D;

static void putBlob(const std::string& path, const void* data, size_t n, int synced) {
  auto b = std::make_shared<Blob>();
  b->data.assign(static_cast<const uint8_t*>(data), static_cast<const uint8_t*>(data) + n);
  b->hash = hashOf(data, n);
  b->when = D.now;
  b->synced = synced;
  b->move = D.move;
  D.files[path] = b;
}
static int dRead(void*, const char* path, const void** data, size_t* size, long long* when) {
  const auto f = D.files.find(path);
  if (f == D.files.end()) {
    return 0;
  }
  *data = f->second->data.data();
  *size = f->second->data.size();
  *when = f->second->when;
  return 1;
}
static int dOpen(void*, const char* path) {
  const auto at = std::find(D.openNames.begin(), D.openNames.end(), path);
  if (at == D.openNames.end()) {
    if ((D.fault == F_UNREAD || D.fault == F_BRIEF) && static_cast<int>(D.openNames.size()) == D.at) {
      D.held = path;
    }
    D.openNames.push_back(path);
  }
  if (D.held == path && (D.fault == F_UNREAD || (D.fault == F_BRIEF && D.looks++ < kBriefLooks))) {
    D.hit = true;
    return SC_FAIL;
  }
  return SC_OK;
}
// what the fault does to this change: SC_OK go on, SC_FAIL refused, SC_DEAD the end
static int judge(const char* what, const std::string& path, bool grows) {
  const int k = D.ops++;
  D.opNames.push_back(std::string(what) + " " + path);
  if (D.tracing) {
    D.trace.push_back({D.files, path, nullptr});
  }
  switch (D.fault) {
  case F_KILL:
  case F_POWER:
    if (k == D.at) {
      D.hit = true;
      return SC_DEAD;
    }
    break;
  case F_FULL:
    if (k >= D.at && grows) {
      D.hit = true;
      return SC_FAIL;
    }
    break;
  case F_FULL_KILL:
    if (k == D.at) {
      D.hit = true;
      return SC_DEAD;
    }
    return grows ? SC_FAIL : SC_OK;
  case F_LOCK:
    if (k == D.at) {
      D.held = path;
    }
    if (k >= D.at && path == D.held) {
      D.hit = true;
      return SC_FAIL;
    }
    break;
  case F_UNREAD:
    return path == D.held ? SC_FAIL : SC_OK;
  default:
    break;
  }
  return SC_OK;
}
static int dWrite(void*, const char* path, const void* data, size_t n, int synced) {
  const int k = D.ops, r = judge(n > 0 ? "write" : "empty", path, n > 0);
  if (D.tracing && n > 0) {
    auto half = std::make_shared<Blob>();
    half->data.assign(static_cast<const uint8_t*>(data), static_cast<const uint8_t*>(data) + n / 2);
    half->hash = hashOf(data, n / 2);
    half->when = D.now;
    half->synced = 1;
    half->move = D.move;
    D.trace.back().half = half;
  }
  if (D.fault == F_TORN && k == D.at && n > 0) {
    D.hit = true;
    putBlob(path, data, n / 2, 1);
    return SC_DEAD;
  }
  if (r == SC_OK) {
    putBlob(path, data, n, synced);
  }
  return r;
}
// (a folder is there with a file in it, or made in this move. A full disk has no room for a new one: what NTFS may keep in
// its table, the phones' and Linux' file systems can't)
static bool folderThere(const std::string& dir) {
  const auto f = D.files.lower_bound(dir + "/");
  return D.made.count(dir) || (f != D.files.end() && f->first.compare(0, dir.size() + 1, dir + "/") == 0);
}
static bool noRoom() { return (D.fault == F_FULL && D.ops >= D.at) || D.fault == F_FULL_KILL; }
static int dMkdir(void*, const char* path) {
  std::string dir = path;
  if (folderThere(dir)) {
    return SC_OK;
  }
  if (noRoom()) {
    D.hit = D.hit || D.fault == F_FULL;
    return SC_FAIL;
  }
  for (size_t bar; D.made.insert(dir).second && (bar = dir.rfind('/')) != std::string::npos;) {
    dir.resize(bar);
  }
  return SC_OK;
}
static int dRename(void*, const char* from, const char* to) {
  const auto f = D.files.find(from);
  if (f == D.files.end()) {
    return SC_FAIL;
  }
  const std::string at = to;
  const bool folder = !noRoom() || folderThere(at.substr(0, at.rfind('/')));
  int r = judge("rename", to, false);
  if ((D.fault == F_UNREAD || D.fault == F_LOCK) && D.held == from) { // (nor can it be moved away)
    r = SC_FAIL;
  }
  if (r == SC_OK && !folder) {
    r = SC_FAIL;
  }
  if (r == SC_OK) {
    D.files[to] = f->second;
    D.files.erase(from);
  }
  return r;
}
static int dRemove(void*, const char* path) {
  if (!D.files.count(path)) {
    return SC_FAIL;
  }
  const int r = judge("remove", path, false);
  if (r == SC_OK) {
    D.files.erase(path);
  }
  return r;
}
static const char* dList(void*, const char* dir, int i) {
  static std::string name;
  const std::string head = std::string(dir) + "/";
  std::string last;
  int n = 0;
  for (auto f = D.files.lower_bound(head); f != D.files.end() && f->first.compare(0, head.size(), head) == 0; ++f) {
    const std::string part = f->first.substr(head.size(), f->first.find('/', head.size()) - head.size());
    if (part == last && n > 0) {
      continue;
    }
    last = part;
    if (n++ == i) {
      name = part;
      return name.c_str();
    }
  }
  return nullptr;
}
static void dLog(void*, const char* text) {
  if (D.logging) {
    fputs(text, stdout);
  }
}

// --- the game library, and its whole memory ---
struct Area {
  uint8_t* at;
  size_t size;
};
struct Memory {
  Bytes data;
  size_t heap = 0;
};
struct Library { // the program: this version's, and an older release's (--old), each with its own memory
  ScDo run = nullptr;
  ScLook look = nullptr;
  ScLive live = nullptr;
  ScHeap heap = nullptr;
  void (*between)(int) = nullptr; // a display faster than the game (120 Hz): pictures between its frames
  ScSetDisk setDisk = nullptr;
  ScSetClock setClock = nullptr;
  std::vector<Area> areas;
  uint8_t* heapAt = nullptr;
  size_t heapHigh = 0; // (the most of the heap any run has used: beyond it all is zero)
  Memory pristine;
};
static Library gLibs[2];
static Library* gL = &gLibs[0]; // the one running
static double gSpent[3];
struct Watch {
  int i;
  std::chrono::steady_clock::time_point t = std::chrono::steady_clock::now();
  explicit Watch(int k) : i(k) {}
  ~Watch() { gSpent[i] += std::chrono::duration<double>(std::chrono::steady_clock::now() - t).count(); }
};
static size_t heapUsed() {
  void* base;
  size_t used, cap;
  gL->heap(&base, &used, &cap);
  gL->heapAt = static_cast<uint8_t*>(base);
  gL->heapHigh = std::max(gL->heapHigh, used);
  return used;
}
static void take(Memory& m) {
  Watch w(0);
  size_t n = 0;
  for (const Area& a : gL->areas) {
    n += a.size;
  }
  m.heap = heapUsed();
  m.data.resize(n + m.heap);
  n = 0;
  for (const Area& a : gL->areas) {
    memcpy(m.data.data() + n, a.at, a.size);
    n += a.size;
  }
  if (m.heap > 0) {
    memcpy(m.data.data() + n, gL->heapAt, m.heap);
  }
}
static void give(const Memory& m) {
  Watch w(1);
  heapUsed();
  size_t n = 0;
  for (const Area& a : gL->areas) {
    memcpy(a.at, m.data.data() + n, a.size);
    n += a.size;
  }
  if (m.heap > 0) {
    memcpy(gL->heapAt, m.data.data() + n, m.heap);
  }
  if (gL->heapHigh > m.heap) {
    memset(gL->heapAt + m.heap, 0, gL->heapHigh - m.heap);
  }
}
static uint64_t memoryHash() {
  Watch w(2);
  uint64_t h = 1;
  for (const Area& a : gL->areas) {
    h = hashOf(a.at, a.size, h);
  }
  const size_t used = heapUsed();
  return used > 0 ? hashOf(gL->heapAt, used, h) : h;
}
static std::vector<std::string> gSaid;
// a crash of the game's own code: where (tools/port/savecheck.py names it from the library's map), and the order
static LONG CALLBACK crashed(EXCEPTION_POINTERS* e) {
  if (e->ExceptionRecord->ExceptionCode != EXCEPTION_ACCESS_VIOLATION) {
    return EXCEPTION_CONTINUE_SEARCH;
  }
  printf("CRASH at 0x%llx (address 0x%llx)\n", static_cast<unsigned long long>(e->ContextRecord->Rip),
         static_cast<unsigned long long>(e->ExceptionRecord->ExceptionInformation[1]));
  CONTEXT c = *e->ContextRecord;
  for (int i = 0; i < 24 && c.Rip != 0; i++) {
    DWORD64 base = 0;
    PRUNTIME_FUNCTION f = RtlLookupFunctionEntry(c.Rip, &base, nullptr);
    char name[MAX_PATH] = "";
    if (base != 0) {
      GetModuleFileNameA(reinterpret_cast<HMODULE>(base), name, sizeof(name));
    }
    const char* leaf = strrchr(name, '\\');
    printf("  stack 0x%llx %s\n", static_cast<unsigned long long>(c.Rip), leaf != nullptr ? leaf + 1 : name);
    if (f == nullptr) {
      c.Rip = *reinterpret_cast<DWORD64*>(c.Rsp);
      c.Rsp += 8;
      continue;
    }
    void* data;
    DWORD64 frame;
    RtlVirtualUnwind(UNW_FLAG_NHANDLER, base, c.Rip, f, &c, &data, &frame, nullptr);
  }
  for (const std::string& t : gSaid) {
    printf("  %s\n", t.c_str());
  }
  fflush(stdout);
  _exit(3);
}

static bool loadLibrary(const char* path, int which) {
  gL = &gLibs[which];
  HMODULE m = LoadLibraryA(path);
  if (m == nullptr) {
    fprintf(stderr, "savecheck: can't load %s (%lu)\n", path, GetLastError());
    return false;
  }
  gL->run = reinterpret_cast<ScDo>(GetProcAddress(m, "sc_do"));
  gL->look = reinterpret_cast<ScLook>(GetProcAddress(m, "sc_look"));
  gL->live = reinterpret_cast<ScLive>(GetProcAddress(m, "sc_live"));
  gL->heap = reinterpret_cast<ScHeap>(GetProcAddress(m, "sc_heap"));
  gL->setDisk = reinterpret_cast<ScSetDisk>(GetProcAddress(m, "sc_set_disk"));
  gL->setClock = reinterpret_cast<ScSetClock>(GetProcAddress(m, "sc_set_clock"));
  uint8_t* base = reinterpret_cast<uint8_t*>(m);
  if (which == 0) {
    AddVectoredExceptionHandler(1, crashed);
  }
  const IMAGE_NT_HEADERS* nt =
      reinterpret_cast<const IMAGE_NT_HEADERS*>(base + reinterpret_cast<const IMAGE_DOS_HEADER*>(base)->e_lfanew);
  const IMAGE_SECTION_HEADER* s = IMAGE_FIRST_SECTION(nt);
  for (int i = 0; i < nt->FileHeader.NumberOfSections; i++) {
    char name[9] = {};
    memcpy(name, s[i].Name, 8);
    // (every section that can be written but the search's own: the program's whole memory, with its heap)
    if ((s[i].Characteristics & IMAGE_SCN_MEM_WRITE) && strcmp(name, "schost") != 0) {
      gL->areas.push_back({base + s[i].VirtualAddress, s[i].Misc.VirtualSize});
    }
  }
  gL->between = reinterpret_cast<void (*)(int)>(GetProcAddress(m, "sc_between"));
  static ScDisk d;
  d = {nullptr, dRead, dWrite, dRename, dRemove, dList, dLog, dMkdir, dOpen};
  gL->setDisk(&d);
  take(gL->pristine);
  return true;
}

// --- what is kept of a save: every saved word but these ---
// (the image is the GameCube's, big-endian: cardmgr.h's offsets. Left out: GlobalWork's clocks, countdown, fades,
// pointers and controllers (0x0-0x12C, 0x13C-0x174, 0x1274 on: set each frame or at the start of the program, not
// the player's), the slot numbers (0x11B8, 0x11D0: the file's place, checked by itself), Mario's place in the room
// (0x11D4), the save's time and count (0x11E8-0x11F4: each save's own))
struct Part {
  int at, size;
  const char* name;
};
static const Part kParts[] = {
    {8 + 0x12C, 0x10, "the room"},
    {8 + 0x174, 4, "the story"},
    {8 + 0x178, 0x400, "the story's flags"},
    {8 + 0x578, 0x800, "the story's words"},
    {8 + 0xD78, 0x440, "the area's flags and words"},
    {8 + 0x11BC, 0x14, "the player's name"},
    {8 + 0x11E0, 8, "the partner out"},
    {0x13E0, 0x9A, "Mario's and the partners' levels, HP and coins"},
    {0x13E0 + 0x9A, 4, "Star Pieces and Shine Sprites"},
    {0x13E0 + 0x9E, 2, "the Power Bounce record"},
    {0x13E0 + 0xA0, 0xF2, "the key items"},
    {0x13E0 + 0x192, 0x28, "the bag"},
    {0x13E0 + 0x1BA, 0x40, "the storage"},
    {0x13E0 + 0x1FA, 0x190, "the badges"},
    {0x13E0 + 0x38A, 0x190, "the badges worn"},
    {0x13E0 + 0x51A, 0x5D4 - 0x51A, "the mail, shop points and Yoshi's name"},
    {0x19B4, 0x500, "the enemies beaten"},
    {0x1EB4, 0x124, "the badge shops"},
    {0x1FD8, 0x258, "the Pianta Parlor"},
    {0x2230, 0x2B, "the rumours heard"},
};
enum { P_ROOM = 0, P_STORY = 1, P_FLAGS = 2, P_WORDS = 3, P_AREA = 4, P_PARTNER = 6, P_LEVELS = 7, P_PIECES = 8,
       P_KEYS = 10, P_BAG = 11, P_STORAGE = 12, P_BEATEN = 16 };
static int partAt(int k) {
  int at = 0;
  for (int i = 0; i < k; i++) {
    at += kParts[i].size;
  }
  return at;
}
static std::vector<std::pair<int, int>> gNotes;
static Ref words(const uint8_t* image) {
  auto b = std::make_shared<Bytes>();
  for (const Part& p : kParts) {
    b->insert(b->end(), image + p.at, image + p.at + p.size);
  }
  // (story flags that are the port's own notes about the save, not the player's: which chapter is being replayed and
  // the file's number; the shared storage's number and revision. What they are for is checked by what they do: chapter
  // by chapter, item by item. --notes: where the checkout's save_words.h has them)
  for (const auto& r : gNotes) {
    for (int f = r.first; f <= r.second; f++) {
      (*b)[static_cast<size_t>(0x14 + f / 32 * 4 + 3 - f % 32 / 8)] &= static_cast<uint8_t>(~(1u << (f % 8)));
    }
  }
  // (what a load puts back beside the save's own data, Peach or a tube: 0 while the game runs; save_words.h LOAD_MODES)
  (*b)[0x14 + 0x400 + 2033] = 0;
  return b;
}
static std::string different(const Bytes& a, const Bytes& b, unsigned skip = 0) {
  std::string out;
  int at = 0, i = 0;
  for (const Part& p : kParts) {
    if (!(skip >> i & 1) && memcmp(a.data() + at, b.data() + at, static_cast<size_t>(p.size)) != 0) {
      int k = 0;
      while (a[static_cast<size_t>(at + k)] == b[static_cast<size_t>(at + k)]) {
        k++;
      }
      char where[48];
      snprintf(where, sizeof(where), " (+0x%X: %02X, should be %02X)", k, a[static_cast<size_t>(at + k)],
               b[static_cast<size_t>(at + k)]);
      out += (out.empty() ? "" : ", ") + std::string(p.name) + where;
    }
    at += p.size;
    i++;
  }
  return out;
}
static int word16(const Bytes& b, int part, int i) {
  const size_t at = static_cast<size_t>(partAt(part) + i * 2);
  return static_cast<int16_t>(b[at] << 8 | b[at + 1]);
}
static int countItem(const Bytes& b, int part, int n, int item) {
  int c = 0;
  for (int i = 0; i < n; i++) {
    c += word16(b, part, i) == item;
  }
  return c;
}

static int storyOf(const Bytes& b) { return word16(b, P_STORY, 0) * 65536 + word16(b, P_STORY, 1); }

// --- the book: what the player owns ---
struct Content {
  Ref words;
  int chapter = 0, kit = 0; // a chapter being played again
  Ref kept;                 // ... and the file as it was at its start
  int spent = 0;            // Star Pieces spent since
};
static bool same(const Content& a, const Content& b) {
  return a.chapter == b.chapter && a.words && b.words && *a.words == *b.words;
}
struct Place {
  int uid = 0; // which true file (0: none)
  std::string id;
  Content c;
  int device = -1; // which device made this save (-1: not known)
  long long at = 0; // ... and when
};
struct Owner { // a true file, wherever it is
  int setting = -1;
  std::vector<Content> since; // its states since its last save (that one first): what Continue may bring back
  Content began;               // the save this load of it, or a save warp, began from (since may go further back)
  uint64_t ever = 0;          // the marks ever made on it ("play a little")
  std::map<std::string, uint64_t> records; // the marks its records beside the card had, as last seen
  std::map<std::string, uint64_t> foreign; // (another file's in them, told once; a copy has them too)
  bool original = true;       // (not a copy)
  int rooms = 0;              // (the rooms its area maps have as seen, in play)
  bool roomsWait = false;     // (another program held them as it was played: they are there again at its next save)
  int savedRooms = -1;        // (... as it was last saved at a Save Block, -1: saved some other way since)
  int mostRooms = -1;         // (... ever seen in its own play, of a game begun here; -1: not known)
  int leastRooms = 0;         // (... its save there has these at the least)
  bool begun = false;         // its story was played on, saved or not: what it earned then is its own, and stays
  bool older = false;         // begun in the older release: this version's step for its settings is due at its load
  unsigned settings = 0;      // (every Difficulty it was played on: an older snapshot has its own)
  bool unread = false;        // (the power went: what its save has comes back to its records as it is loaded)
};
struct Book {
  int putBack = 0;    // the file put back from its backup last, until it is played: the box has what it did since till then
  bool began = false; // (a chapter begun in this run of the program is still on: its end counts in chapter_records.txt)
  int clears = 0;     // ... and how many have
  std::string stays; // (F_STAYS: the file held, and for how many moves yet)
  int staysFor = 0;
  bool runTold = false;
  int snapOf[2] = {}, otherSnapOf[2] = {}; // the file each crash-safe snapshot is of (and the other device's)
  int chapterWaits = 0; // (0.7.0's replay, which only its kept story tells: another program held that, or what says whose
                        // it is, as the file was loaded. It is asked for again, so many moves yet)
  Place card[4];
  std::map<std::string, Place> library;
  std::map<int, Owner> owners;
  int uids = 0, marks = 0;
  bool copied = false;
  // the older release has played (its autosaves gave the files new numbers: the library's saves under the old ones are
  // copies): how often each item may be there from then on, by the disk it left. (off: not counted)
  bool counted = false;
  int least[2] = {}, most[2] = {};
  // the game running
  int state = -1; // -1 the launcher, 1 the title, 2 in play
  int uid = 0, slot = -1;
  Content live;
  bool lending = false;
  bool borrowed = false; // a save warp's, over a real File 4: that file stays as it is until the player saves over it
  int copy = 0;          // the save warp played as File 4 last: Continue may bring it back
  std::string copyId;    // ... and the id of the save it is of
  int quit = 0;          // the file played as the game was closed (with exact)
  bool warps4 = false;   // file 4's records beside the card are such a warp's (played there last)
  bool tainted = false;  // another file's play put back by a save state: nothing is kept by itself
  int legacy = 0;        // the randomizer file from before 0.6.0: its number, 1 on
  struct {
    bool made = false;
    int uid = 0, slot = -1;
    bool borrowed = false;
    Content live;
    std::string copyId; // (a save warp's play: of which save)
  } state4; // the save state made in this run
  struct { // all saves as last backed up from the launcher
    bool made = false;
    Place card[4];
    std::map<std::string, Place> library;
  } backup;
  bool loose = false; // a full disk or a held file came before: some records may be the slot's earlier ones
  bool faulty = false; // (that a full disk or a held file: what the records had stays judged, all the same)
  std::set<uint64_t> onlyThere; // what a save cut off by the game's end left in Save files alone, never on the card (onlyKey)
  bool boxWaits = false; // (another program held the shared storage as a file took it: it has it with the next move)
  bool exact = false; // closed in play the usual way: Continue brings back just that
  int pay = 0;        // the last one-time reward, as the step before left it (ScState's)
  int payUid = 0;     // ... and the file it went to
  bool day = false, console = false; // a daily seed's settings kept in place of his; Console-accurate mode on
  bool dayLive = false;              // ... and the ones in play are the day's (no file loaded since)
  bool perFile = true;               // Settings per save file
  int old = 0;        // the older release: 0 not used, 1 running now, 2 used, and updated again since
  uint64_t scenes = 0, scenesDue = 0, otherScenes = 0; // the device's scenes seen: on its disk; of this run, not known to be yet
  // the other device (the save file taken along; everything else in its user folder stays its own)
  int device = 0, trips = 0;
  std::map<std::string, Place> otherLibrary;
  std::map<int, std::vector<Content>> otherSince;
};
static uint64_t hashContent(const Content& c, uint64_t h) {
  h = c.words ? hashOf(c.words->data(), c.words->size(), h) : mix(h, 1);
  h = c.kept ? hashOf(c.kept->data(), c.kept->size(), h) : mix(h, 2);
  return mix(h, static_cast<uint64_t>(c.chapter * 100 + c.kit * 10 + c.spent));
}
static uint64_t hashBook(const Book& b) {
  uint64_t h = 3;
  for (const Place& p : b.card) {
    h = hashContent(p.c, hashOf(p.id, mix(h, static_cast<uint64_t>(p.uid))));
  }
  for (const auto& l : b.library) {
    h = hashContent(l.second.c, hashOf(l.first, mix(h, static_cast<uint64_t>(l.second.uid))));
  }
  for (const auto& o : b.owners) {
    h = mix(mix(h, static_cast<uint64_t>(o.first * 100 + o.second.setting)), o.second.ever);
    for (const Content& c : o.second.since) {
      h = hashContent(c, h);
    }
    for (const auto& r : o.second.records) {
      h = mix(hashOf(r.first, h), r.second);
    }
  }
  h = mix(h, static_cast<uint64_t>(b.uids * 1000 + b.marks * 10 + b.copied));
  h = mix(h, static_cast<uint64_t>(b.counted * 10000 + b.least[0] * 1000 + b.most[0] * 100 + b.least[1] * 10 + b.most[1]));
  h = mix(h, static_cast<uint64_t>(b.old * 100 + b.device * 10 + b.trips));
  h = mix(mix(h, b.scenes), b.scenesDue);
  for (const auto& l : b.otherLibrary) {
    h = hashContent(l.second.c, hashOf(l.first, h));
  }
  h = mix(h, static_cast<uint64_t>((b.state + 2) * 1000 + b.uid * 10 + b.slot + 1));
  h = mix(h, static_cast<uint64_t>(b.copy * 64 + b.quit * 8 + b.tainted * 4 + b.state4.made * 2 + b.borrowed));
  h = mix(h, static_cast<uint64_t>(b.warps4 * 16 + b.perFile * 8 + b.day * 4 + b.dayLive * 2 + b.console));
  h = mix(hashOf(b.copyId, h), static_cast<uint64_t>(b.pay == 1 ? b.payUid : 0));
  for (const Place& p : b.backup.card) {
    h = hashContent(p.c, hashOf(p.id, mix(h, static_cast<uint64_t>(p.uid + b.backup.made))));
  }
  for (const uint64_t c : b.onlyThere) {
    h = mix(h, c);
  }
  h = hashContent(b.state4.live, mix(h, static_cast<uint64_t>(b.state4.uid * 8 + b.state4.borrowed)));
  return hashContent(b.live, mix(h, static_cast<uint64_t>(b.faulty * 8 + b.loose * 4 + b.lending * 2 + b.exact)));
}

// --- the disk read as a player's things ---
static const char kCard[] = "U/USA/Card A/01-G8ME-mariost_save_file.gci";
struct Slot {
  bool there = false;
  Ref words;
  std::string id;
  bool step071 = false; // (its settings had 0.7.1's step)
};
static uint32_t be32(const uint8_t* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
static std::string idOf(const uint8_t* image) {
  const char* extra = reinterpret_cast<const char*>(image) + 0x3800;
  if (strncmp(extra, "pcx1\n", 5) != 0) {
    return {};
  }
  const char* id = strstr(extra, "\nid=");
  return id == nullptr ? std::string() : std::string(id + 4, strcspn(id + 4, "\r\n"));
}
static bool imageThere(const uint8_t* image) { return ((image[0] << 8 | image[1]) & 3) == 0 && be32(image + 0x3FF4) != 0; }
static Slot readSlot(const uint8_t* image) {
  Slot s;
  if (imageThere(image)) {
    s.there = true;
    s.words = words(image);
    s.id = idOf(image);
    static const char kStep[] = "s.saved_071=";
    s.step071 = std::search(image, image + 0x4000, kStep, kStep + sizeof(kStep) - 1) != image + 0x4000;
  }
  return s;
}
static Slot cardSlot(const Files& files, int slot) {
  const auto f = files.find(kCard);
  if (f == files.end() || f->second->data.size() != 0x40 + 0x22000) {
    return {};
  }
  const uint8_t* a = f->second->data.data() + 0x40 + 0x2000 + slot * 0x4000;
  const uint8_t* b = a + 4 * 0x4000;
  const uint32_t countA = be32(a + 8 + 0x11F0), countB = be32(b + 8 + 0x11F0);
  // (the game's: the newer of the two copies, by the save's count)
  const uint8_t* pick = !imageThere(a) ? b : !imageThere(b) ? a : countB > countA ? b : a;
  if (memcmp(a, b, 2) != 0 && (!imageThere(a) || !imageThere(b))) {
    pick = countB > countA ? b : a; // (an erased copy written over a save, cut half way: the erase is newer or not)
    if (!imageThere(pick)) {
      pick = pick == a ? b : a;
    }
  }
  return readSlot(pick);
}
static std::string textOf(const Files& files, const std::string& path) {
  const auto f = files.find(path);
  return f == files.end() ? std::string() : std::string(f->second->data.begin(), f->second->data.end());
}
// how often chapters have been played to their end, by the device's own record
static int clearsOn(const Files& files) {
  std::istringstream in(textOf(files, "U/chapter_records.txt"));
  int n = 0;
  for (std::string line; std::getline(in, line);) {
    int clears;
    n += sscanf(line.c_str(), "record %*d %*d %*u %*u %*u %*u %*u %*u %*d %*d %d", &clears) == 1 ? clears : 0;
  }
  return n;
}
// (a record that isn't there, or is empty: its backup, as portRecordOpen reads them)
static std::string recordText(const Files& files, const std::string& path) {
  const std::string text = textOf(files, path);
  return text.empty() ? textOf(files, path + ".prev") : text;
}
// the marks "play a little" left in a save
static uint64_t marksOf(const Bytes& w) {
  uint64_t in = 0;
  for (int i = 0; i < 40; i++) {
    const int f = SC_FLAG(i);
    in |= static_cast<uint64_t>(w[static_cast<size_t>(partAt(P_FLAGS) + f / 32 * 4 + 3 - f % 32 / 8)] >> (f % 8) & 1) << i;
  }
  return in;
}
// the marks in a file's records: kind -> the marks its lines name
struct RecordPaths {
  std::string achievements, album, stats, tattles, notes;
};
static std::map<std::string, uint64_t> recordsIn(const Files& files, const RecordPaths& at) {
  std::map<std::string, uint64_t> out;
  {
    const std::string t = "\n" + recordText(files, at.achievements);
    const size_t mark = t.find("savecheck");
    if (mark != std::string::npos) {
      const char* p = t.c_str() + mark + 9;
      while (*p == ' ' || *p == '=') {
        p++;
      }
      out["achievements"] = strtoull(p, nullptr, 10);
    }
  }
  // (the others: a line a mark, its number after these words)
  const auto lines = [&](const char* kind, const std::string& path, const std::string& word, int first) {
    const std::string t = "\n" + recordText(files, path), start = "\n" + word;
    uint64_t m = 0;
    for (size_t p = t.find(start); p != std::string::npos; p = t.find(start, p + 1)) {
      const int k = atoi(t.c_str() + p + start.size()) - first;
      if (k >= 0 && k < 40) {
        m |= 1ull << k;
      }
    }
    if (m != 0) {
      out[kind] = m;
    }
  };
  lines("the album", at.album, "had ", 0xF0);
  lines("the stats", at.stats, "enemy ", 1);
  lines("the Tattle Log's counts", at.tattles, "sb:mark", 0);
  {
    const std::string t = "\n" + recordText(files, at.notes);
    const size_t inn = t.find("\ninn=");
    unsigned low = 0, high = 0;
    if (inn != std::string::npos && sscanf(t.c_str() + inn, "\ninn=%x,%x", &low, &high) == 2 && (low | high) != 0) {
      out["the chats at inns"] = (static_cast<uint64_t>(high) << 32 | low) & ((1ull << 40) - 1);
    }
    // (A_SCENE's. The Tattles heard are kept as numbers made of their names)
    const size_t seen = t.find("\nseen="), heard = t.find("\ntattle=");
    if (seen != std::string::npos && sscanf(t.c_str() + seen, "\nseen=%x,%x", &low, &high) == 2 && (low | high) != 0) {
      out["the scenes seen"] = (static_cast<uint64_t>(high) << 32 | low) & ((1ull << 40) - 1);
    }
    const std::string tattles = heard == std::string::npos ? std::string() : t.substr(heard, t.find('\n', heard + 1) - heard);
    for (int k = 0; k < 40; k++) {
      const std::string mark = "mark" + std::to_string(k);
      uint32_t h = 2166136261u;
      for (const char ch : mark) {
        h = (h ^ static_cast<uint8_t>(ch)) * 16777619u;
      }
      char hex[16];
      snprintf(hex, sizeof(hex), "%08x", h);
      if (tattles.find(hex) != std::string::npos) {
        out["the Tattles heard"] |= 1ull << k;
      }
    }
    for (size_t p = t.find("\nfortune"); p != std::string::npos; p = t.find("\nfortune", p + 1)) {
      int k = -1;
      if (sscanf(t.c_str() + p, "\nfortune%*d=mark%d", &k) == 1 && k >= 0 && k < 40) {
        out["the fortunes told"] |= 1ull << k;
      }
    }
  }
  return out;
}
// the scenes seen on this device, by any file (A_SCENE)
static uint64_t scenesOn(const Files& files) {
  unsigned low = 0, high = 0;
  sscanf(textOf(files, "U/gameplus_us_seen.txt").c_str(), "seen=%x,%x", &low, &high);
  return static_cast<uint64_t>(high) << 32 | low;
}
// how many achievements a slot's record has as earned (a line each: its number, then the day)
static int earnedIn(const Files& files, int slot) {
  const std::string t = "\n" + recordText(files, "U/Achievements/G8ME01/file" + std::to_string(slot + 1) + ".txt");
  int n = 0;
  for (size_t p = t.find('\n'); p != std::string::npos; p = t.find('\n', p + 1)) {
    n += t[p + 1] >= '0' && t[p + 1] <= '9';
  }
  return n;
}
static RecordPaths slotPaths(int slot, const char* end) {
  const std::string n = "/G8ME01/file" + std::to_string(slot + 1) + end;
  return {"U/Achievements" + n, "U/Album" + n, "U/Stats" + n, "U/TattleCounts" + n,
          "U/gameplus_us_file" + std::to_string(slot + 1) + end};
}
static std::map<std::string, uint64_t> recordsOf(const Files& files, int slot) {
  return recordsIn(files, slotPaths(slot, ".txt"));
}
// ... and in its entry in Save files, where they wait for the save to be put back, or for a move not finished
static std::map<std::string, uint64_t> recordsKept(const Files& files, const std::string& id) {
  const std::string at = "U/Save files/USA/" + id + "/slot/";
  return recordsIn(files, {at + "achievements.txt", at + "album.txt", at + "stats.txt", at + "tattle_counts.txt", at + "gameplus.txt"});
}
static std::vector<int> listOf(const std::string& text, const char* key) {
  std::vector<int> out;
  size_t at = ("\n" + text).find(std::string("\n") + key);
  if (at == std::string::npos) {
    return out;
  }
  const char* p = text.c_str() + at + strlen(key);
  while (*p >= '0' && *p <= '9') {
    out.push_back(static_cast<int>(strtol(p, const_cast<char**>(&p), 10)));
    p += *p == ',';
  }
  return out;
}

// --- moves ---
struct Move {
  int action, arg;
  Fault fault = F_NONE;
  int at = 0;
  std::string on = {}; // (--order's "@name": the first change to a file with this in its name, whatever its number)
};
// the program gone, nothing said; and with the power (what the system still held); the older release put in its place,
// and this one again; the save file taken to the other device, and back
enum { M_CRASH = 100, M_POWER = 101, M_OLD = 102, M_NOW = 103, M_DEVICE = 104,
       M_UPDATE = 105,   // (105, in --order only: the first start after an update from 0.7.0, which kept no note of whose the records are.
                         // arg an empty file: the records of one like File 1 that it erased there are there still)
       M_ADOPTED = 106, // (106, the same, arg a file: its achievements are a co-op copy's, kept and not loaded since: "name=*")
       M_ASIDE = 107 }; // (107, the same, arg a file: some of its records are set aside beside their places still. + 4: and are the newest. 8: older ones of a file in Save files alone)

struct Node {
  Memory memory;
  Files files, otherFiles; // (the other device's)
  Book book;
  long long clock = 0;
  int depth = 0;
};
static bool gShared, gQuiet, gFast, gDevices, gRestore; // (gRestore: an order may put a backup back)
int gWorld = 1;
static int gSecond = 1; // the second file's slot (worlds 6 and 7: File 4)

static std::string words(const Move& m, const std::vector<std::string>& ops) {
  static const char* const kKit[] = {"this file's Mario", "the Stage kit"};
  char t[400];
  const int a = m.arg;
  switch (m.action) {
  case M_CRASH: snprintf(t, sizeof(t), "The game is killed (a crash, the task ended), nothing saved"); break;
  case M_POWER: snprintf(t, sizeof(t), "The power goes at once"); break;
  case M_OLD: snprintf(t, sizeof(t), "Go back to the older release"); break;
  case M_NOW: snprintf(t, sizeof(t), "Update to this version again"); break;
  case M_UPDATE: snprintf(t, sizeof(t), "As after an update from 0.7.0: no note of whose the records are%s", a ? ", and those of a file it erased are in an empty place" : ""); break;
  case M_ASIDE: snprintf(t, sizeof(t), "(%s has records set aside beside their places still, %s the ones %s)", a & 8 ? "A file no longer on the card" : ("File " + std::to_string((a & 3) + 1)).c_str(),
                                a & 4 ? "newer than" : "from before", a & 8 ? "in Save files" : "there"); break;
  case M_ADOPTED: snprintf(t, sizeof(t), "(File %d's achievements are a co-op copy's, kept and not loaded since)", a + 1); break;
  case M_DEVICE: snprintf(t, sizeof(t), "Take the save file to the other device and go on there"); break;
  case A_START: snprintf(t, sizeof(t), "Start the game: Play, to the title"); break;
  case A_CONTINUE: snprintf(t, sizeof(t), a > 1 ? "Start the game: Continue, the start naming it file %d's" : a ? "Record a replay from where he was (Continue), and stop recording" : "Start the game: Continue", a - 1); break;
  case A_NEW: snprintf(t, sizeof(t), "Start a new game in File %d", a + 1); break;
  case A_LOAD:
    snprintf(t, sizeof(t), "Load File %d%s", (a & 3) + 1, a / 4 == 1 ? ", recording a replay from the title" : a / 4 == 2 ? ", an online room open" : "");
    break;
  case A_TITLE: snprintf(t, sizeof(t), "Back to the title"); break;
  case A_OPENING: snprintf(t, sizeof(t), "Leave the title alone: its opening scene plays"); break;
  case A_PLAY: snprintf(t, sizeof(t), "Play a little (win a badge and 3 coins, spend a Star Piece)"); break;
  case A_SCENE: snprintf(t, sizeof(t), "See a scene that can be skipped from then on, hear a Tattle and have a fortune told"); break;
  case A_SAVE: snprintf(t, sizeof(t), "Save at a Save Block"); break;
  case A_ROOM: snprintf(t, sizeof(t), "%s 6 minutes later (autosave)", a == 1 ? "Peach comes to the hall" : a == 3 ? "Peach's part begins" : a == 2 ? "Bowser's part begins" : a == 4 ? "Aboard the Excess Express, and in a cabin" : a == 5 ? "Keelhaul Key, and in its shop" : "Go through a door"); break;
  case A_WAIT: snprintf(t, sizeof(t), "Stand still for a minute"); break;
  case A_QUIT: snprintf(t, sizeof(t), "Close the game"); break;
  case A_RESTART: snprintf(t, sizeof(t), "Restart now (after a change that needs it): the game closes, its place named to the next start"); break;
  case A_LOST: snprintf(t, sizeof(t), "%sThe graphics stop: the program keeps his place and starts itself again",
                        a == 1 ? "Start the game: Continue, and before he can move: " : a == 2 ? "Start the game: the crash screen's snapshot, and before he can move: " : ""); break;
  case A_PRACTICE: snprintf(t, sizeof(t), a == 1 ? "Turn Quick resume off" : "Use a Practice tool: no snapshot from here on"); break;
  case A_OLDER: snprintf(t, sizeof(t), "(File %d and Continue's save are as %s left them)", a % 4 + 1, a & 4 ? "0.5.1, fast-forward used," : "0.6.0"); break;
  case A_RESTART_KEEP: snprintf(t, sizeof(t), "Daily seed, Restart now: the game starts again at its title"); break;
  case A_BACKGROUND: snprintf(t, sizeof(t), "The app goes to the background, and the phone ends it"); break;
  case A_CHAPTER: snprintf(t, sizeof(t), "Chapter select: play chapter 1 again with %s", kKit[a & 1]); break;
  case A_CHAPTER_END: snprintf(t, sizeof(t), "Play the chapter to its end"); break;
  case A_CHAPTER_LEAVE: snprintf(t, sizeof(t), "Leave the chapter from the menu"); break;
  case A_COPY: snprintf(t, sizeof(t), "Copy File %d to File %d", a / 4 + 1, a % 4 + 1); break;
  case A_ERASE: snprintf(t, sizeof(t), "Erase File %d", a + 1); break;
  case A_PUT: snprintf(t, sizeof(t), "In the launcher, Save files: put save %d of the list in File %d", a / 4 + 1, a % 4 + 1); break;
  case A_STATE: snprintf(t, sizeof(t), "Make a save state"); break;
  case A_STATE_LOAD: snprintf(t, sizeof(t), "Load the save state"); break;
  case A_UNNAMED: snprintf(t, sizeof(t), "(File %d's save is one from a GameCube, with no id)", a + 1); break;
  case A_BRANCH: snprintf(t, sizeof(t), "(File %d's save on the card is another play of it than the one in Save files, saved fewer times)", a + 1); break;
  case A_LEGACY: snprintf(t, sizeof(t), "(File %d's save is one from before 0.6.0, and named the randomizer file)", a + 1); break;
  case A_WARP: snprintf(t, sizeof(t), "Save warp: a copy of File %d's save, played as File 4", a + 1); break;
  case A_SNAPSHOT: snprintf(t, sizeof(t), "Start the game: the crash screen's snapshot %d%s", a % 2 + 1, a & 2 ? ", and Continue, asked first" : ""); break;
  case A_COOP: snprintf(t, sizeof(t), "In the launcher: keep the co-op copy of File %d's adventure as File %d", a ? 1 : 2, a + 1); break;
  case A_ROGUE: snprintf(t, sizeof(t), "%s", a == 0 ? "Start a roguelike run from the field" : a == 1 ? "Start a run of the Pit of 1000" : a == 2 ? "Continue the kept run of the Pit of 1000" : "Play a level made with the map editor"); break;
  case A_ROGUE_LEAVE: snprintf(t, sizeof(t), "Leave the run (or the level)"); break;
  case A_ROGUE_LOSE: snprintf(t, sizeof(t), "Lose the run (Game Over, back to the title)"); break;
  case A_SET: snprintf(t, sizeof(t), "Set Difficulty to %d", a); break;
  case A_DAY: snprintf(t, sizeof(t), a ? "Modes, Daily seed: play today's seed (hard enemies)" : "Modes, Daily seed: put my settings back"); break;
  case A_RACE: snprintf(t, sizeof(t), a & 4 ? "Watch a replay begun in File %d, to its end" : "Race the ghost of a replay begun in File %d: play, save, copy that file, erase it, begin another there; stop the race", a % 4 + 1); break;
  case A_CONSOLE: snprintf(t, sizeof(t), "Turn Console-accurate mode %s", a ? "on" : "off"); break;
  case A_PER_FILE: snprintf(t, sizeof(t), "Turn Settings per save file %s", a ? "on" : "off"); break;
  case A_STORE: snprintf(t, sizeof(t), "Put item %d from the bag in the storage", a - 0x80 + 1); break;
  case A_FILL: snprintf(t, sizeof(t), "Put %d more of a third item in the storage", a); break;
  case A_SHARE: snprintf(t, sizeof(t), "Turn Shared storage %s", a ? "on" : "off"); break;
  case A_LET_GO: snprintf(t, sizeof(t), "(At the title: the program that had Continue's file open is done with it)"); break;
  case A_TITLE_AWAY: snprintf(t, sizeof(t), a ? "At the title, open Settings; Continue's file is free again; close Settings" : "From the title, play a mode; Continue's file is free again; back to the title"); break;
  case A_BACKUP_ALL: snprintf(t, sizeof(t), "In the launcher, Saves: back up all saves now"); break;
  case A_RESTORE_ALL: snprintf(t, sizeof(t), "In the launcher, Saves: put that whole backup back"); break;
  case A_ADD: snprintf(t, sizeof(t), "In the launcher, press Add the card's saves to the library"); break;
  case A_HZ: snprintf(t, sizeof(t), "The file is one of the European game at 50 Hz, brought over"); break;
  case A_GIVE: snprintf(t, sizeof(t), "Win one more of item %d", a - 0x80 + 1); break;
  case A_TAKE: snprintf(t, sizeof(t), "Take item %d out of the storage", a - 0x80 + 1); break;
  case A_RESTORE: snprintf(t, sizeof(t), "At the file select, put File %d back from its newest backup", a + 1); break;
  case A_STORY: snprintf(t, sizeof(t), "Play the story on into chapter 1"); break;
  case A_FROM_TITLE: snprintf(t, sizeof(t), "(As taken over online by a player who came from the title)"); break;
  case A_FINISH: snprintf(t, sizeof(t), "Play the story to its end"); break;
  case A_OWN_RUN: snprintf(t, sizeof(t), "(File %d %s, on a %s)", a % 4 + 1,
                               a & 8 ? "is a save from Dolphin, and the randomizer is on" : "has its own randomizer",
                               a & 4 ? "computer" : "phone"); break;
  default: snprintf(t, sizeof(t), "action %d (%d)", m.action, a); break;
  }
  std::string out = m.action == A_WAIT && a == 1 ? "Turn Quick resume off and use a Practice tool: no snapshot from here on" : t;
  const std::string op = m.at >= 0 && static_cast<size_t>(m.at) < ops.size() ? ops[static_cast<size_t>(m.at)] : "?";
  switch (m.fault) {
  case F_KILL: out += "; the game is killed just before change " + std::to_string(m.at + 1) + " on the disk (" + op + ")"; break;
  case F_TORN: out += "; the game is killed half way through change " + std::to_string(m.at + 1) + " (" + op + ")"; break;
  case F_POWER: out += "; the power goes just before change " + std::to_string(m.at + 1) + " on the disk (" + op + ")"; break;
  case F_FULL: out += "; the disk is full from change " + std::to_string(m.at + 1) + " on (" + op + ")"; break;
  case F_FULL_KILL: out += "; the disk is full, and the game is killed just before change " + std::to_string(m.at + 1) + " (" + op + ")"; break;
  case F_UNREAD:
    out += "; " + (m.at >= 0 && static_cast<size_t>(m.at) < D.openNames.size() ? D.openNames[static_cast<size_t>(m.at)] : "?") +
           " is there and can't be opened meanwhile";
    break;
  case F_STAYS:
    out += "; " + (m.at >= 0 && static_cast<size_t>(m.at) < D.openNames.size() ? D.openNames[static_cast<size_t>(m.at)] : "?") +
           " is there and can't be opened, nor in the three moves after it";
    break;
  case F_BRIEF:
    out += "; " + (m.at >= 0 && static_cast<size_t>(m.at) < D.openNames.size() ? D.openNames[static_cast<size_t>(m.at)] : "?") +
           " can't be opened for a second";
    break;
  case F_LOCK: out += "; another program holds the file of change " + std::to_string(m.at + 1) + " (" + op + ")"; break;
  default: break;
  }
  return out;
}

static std::vector<Move> movesOf(const Node& n) {
  const Book& b = n.book;
  std::vector<Move> v;
  auto add = [&](int action, int arg = 0) { v.push_back({action, arg}); };
  if (b.old == 1) {
    // (the older release: only what leaves something behind for this one; its own faults are its own)
    if (b.state == -1) {
      add(A_CONTINUE);
      add(A_START);
      add(M_NOW);
      for (int i = 0; i < std::min<int>(3, static_cast<int>(b.library.size())); i++) {
        add(A_PUT, i * 4);
        add(A_PUT, i * 4 + 1);
      }
    } else if (b.state == 1) {
      for (int s : {0, gSecond}) {
        if (b.card[s].uid) {
          add(A_LOAD, s);
        }
      }
      add(A_QUIT);
    } else {
      add(A_PLAY);
      add(A_SAVE);
      add(A_ROOM);
      add(A_QUIT);
      add(M_CRASH);
      if (b.live.chapter) {
        add(A_CHAPTER_END);
      } else {
        add(A_CHAPTER, 0);
      }
    }
    return v;
  }
  if (b.state == -1) {
    add(A_CONTINUE);
    add(A_START);
    if (gLibs[1].run != nullptr && b.old == 0) {
      add(M_OLD);
    }
    if (gDevices && b.trips < 3) {
      add(M_DEVICE);
    }
    for (int k = 0; k < 4; k++) {
      add(A_SNAPSHOT, k);
    }
    if (b.card[0].uid || b.card[gSecond].uid) {
      int others = 0;
      // (the library's list, newest first: the entries that are not what the file already has)
      for (int i = 0; i < std::min<int>(3, static_cast<int>(b.library.size())); i++) {
        add(A_PUT, i * 4);
        add(A_PUT, i * 4 + gSecond);
        others++;
      }
      if (b.card[0].uid && !b.card[0].c.chapter) { // (another game's, really: its kept story never comes with it)
        add(A_COOP, gSecond);
      }
    }
    return v;
  }
  // (a replay's kept story isn't in its save: a warp of one can't be what the file was)
  const auto warps = [&] {
    if (!b.lending && b.card[0].uid && !b.card[0].c.chapter) {
      add(A_WARP, 0);
    }
    if (gSecond == 3 && !b.lending && b.card[3].uid && !b.card[3].c.chapter) {
      add(A_WARP, 3); // (of File 4 itself: a practice state made in it)
    }
  };
  if (b.state == 1) {
    for (int s : {0, gSecond}) {
      if (b.card[s].uid) {
        add(A_LOAD, s);
      }
    }
    if (!b.card[gSecond].uid && b.card[3].uid && gSecond != 3) {
      add(A_LOAD, 3); // (a save warp's, saved)
    }
    if (b.copy && b.card[3].uid && b.card[3].uid != b.copy && !b.card[3].c.chapter) {
      add(A_LOAD, 3 + 4); // (the real File 4 after a warp, as a replay is recorded)
    }
    warps();
    add(A_NEW, gSecond);
    add(A_NEW, 0);
    if (b.card[0].uid) {
      add(A_COPY, 0 * 4 + gSecond);
      add(A_ERASE, 0);
      add(A_RESTORE, 0);
    }
    if (b.card[gSecond].uid) {
      add(A_COPY, gSecond * 4 + 0);
    }
    add(A_OPENING);
    if (b.card[0].uid && gWorld != 3) {
      add(A_RACE, 0);
    }
    add(A_QUIT);
    return v;
  }
  add(A_PLAY);
  add(A_SAVE);
  add(A_ROOM);
  add(A_QUIT);
  add(M_CRASH);
  add(A_TITLE);
  warps();
  if (gSecond == 3 && !b.lending && !b.live.chapter) {
    add(b.state4.made ? A_STATE_LOAD : A_STATE);
  }
  if (b.lending) {
    add(A_ROGUE_LEAVE);
    add(A_ROGUE_LOSE);
  } else {
    add(A_ROGUE);
    for (int a = gSecond == 3 ? 4 : 1; a < 4; a++) {
      add(A_ROGUE, a);
    }
  }
  if (b.live.chapter) {
    if (!b.lending) {
      add(A_CHAPTER_END); // (a run's floors have none of the chapter's story)
    }
    add(A_CHAPTER_LEAVE);
  }
  add(A_CHAPTER, 0);
  add(A_CHAPTER, 1);
  add(A_SET, 1);
  if (gWorld == 1) {
    add(A_DAY, !b.day);
    add(A_CONSOLE, !b.console);
  }
  add(A_WAIT);
  if (!b.lending && !b.live.chapter && b.live.words && word16(*b.live.words, P_STORY, 0) == 0 &&
      word16(*b.live.words, P_STORY, 1) == 0) {
    add(A_STORY);
  }
  add(A_BACKGROUND);
  add(M_POWER);
  if (gShared && b.live.words) {
    for (int item = 0x80; item < 0x82; item++) {
      if (countItem(*b.live.words, P_BAG, 20, item)) {
        add(A_STORE, item);
      }
      if (countItem(*b.live.words, P_STORAGE, 32, item)) {
        add(A_TAKE, item);
      }
    }
  }
  return v;
}

// a replay's end: the file as it was, with what was won on the way (the file's own Mario), or just as it was (Stage)
static Content afterChapter(const Content& c) {
  Content out;
  auto w = std::make_shared<Bytes>(*c.kept);
  if (c.kit == 0) {
    auto from = [&](int part, int skip = 0, int size = -1) {
      const int at = partAt(part) + skip;
      const int n = size < 0 ? kParts[part].size - skip : size;
      std::copy(c.words->begin() + at, c.words->begin() + at + n, w->begin() + at);
    };
    for (size_t p = P_LEVELS; p < sizeof(kParts) / sizeof(kParts[0]); p++) {
      if (static_cast<int>(p) != P_KEYS && static_cast<int>(p) != P_PIECES) {
        from(static_cast<int>(p));
      }
    }
    // (the partners who are with him, and the Star Powers: the file's)
    for (int i = 0; i < 8; i++) {
      const int at = partAt(P_LEVELS) + i * 0xE;
      std::copy(c.kept->begin() + at, c.kept->begin() + at + 2, w->begin() + at);
    }
    for (int k : {0x7C, 0x8C}) {
      const int at = partAt(P_LEVELS) + k;
      std::copy(c.kept->begin() + at, c.kept->begin() + at + 2, w->begin() + at);
    }
    // (what the logs learned stays known: recipes, badges, the Tattle Log)
    for (const auto& r : {std::pair<int, int>{64, 233}, {4474, 4775}}) {
      for (int f = r.first; f < r.second; f++) {
        const size_t k = static_cast<size_t>(partAt(P_FLAGS) + f / 32 * 4 + 3 - f % 32 / 8);
        (*w)[k] |= static_cast<uint8_t>((*c.words)[k] & 1u << (f % 8));
      }
    }
    const int at = partAt(P_PIECES), left = std::max(0, word16(*c.kept, P_PIECES, 0) - c.spent);
    (*w)[static_cast<size_t>(at)] = static_cast<uint8_t>(left >> 8);
    (*w)[static_cast<size_t>(at + 1)] = static_cast<uint8_t>(left);
  } else {
    // (nothing of the Stage kit's stays: the shops have again what its coins bought. The enemies beaten aren't its)
    const int at = partAt(P_BEATEN);
    std::copy(c.words->begin() + at, c.words->begin() + at + kParts[P_BEATEN].size, w->begin() + at);
  }
  out.words = w;
  return out;
}

extern int gWorld;
static const char* worldSettings() {
  return gWorld == 2   ? "shared_storage=1\n"
         : gWorld == 3 ? "hardcore_next=1\n"
         : gWorld == 4 ? "new_game_plus=3\nnew_game_plus_from=1\n"
         : gWorld == 5 || gWorld == 7 ? "autosave=0\n"
                       : "";
}
extern double gByAction[64];
extern int gCount[64];
struct Judge {
  std::string rule, detail; // (empty: all is well)
  bool ok() const { return rule.empty(); }
};
// finds after which the search goes on, the book put right (their consequences are finds of their own)
static std::vector<Judge> gSoft;
static const unsigned kNoRoom = 1u << P_ROOM | 1u << P_AREA;

// whose id the slot's records are under, by the note of it on the disk
static std::string recordsOwner(const Files& files, int slot) {
  const std::string t = "\n" + textOf(files, "U/Save files/USA/record_owners.txt"), key = "\nfile" + std::to_string(slot + 1) + "=";
  const size_t at = t.find(key);
  return at == std::string::npos ? std::string() : t.substr(at + key.size(), t.find('\n', at + 1) - at - key.size());
}
// his rooms' record was held by another program as they were asked for, all the move long or for its first second: it is
// read as soon as it can be, and they are all there from then on (Owner's roomsWait)
static bool roomsHeld(const Move& m) {
  return m.fault == F_UNREAD || (m.fault == F_BRIEF && D.held.rfind("U/AreaMaps/", 0) == 0);
}

// what the file in play wrote beside the slot's records, another file's still there (a full disk, a record held)
static std::map<std::string, uint64_t> besideOf(const Book& b, const Files& files) {
  const std::string& id = b.card[b.slot].id;
  return id.empty() || b.borrowed ? std::map<std::string, uint64_t>() : recordsIn(files, slotPaths(b.slot, (".txt." + id + ".out1").c_str()));
}
// ... is its own from then on, whether the program ends before it can go into its place or not
static void besideIts(Book& b, const Files& files) {
  Owner& o = b.owners[b.uid];
  for (const auto& r : besideOf(b, files)) {
    o.records[r.first] |= r.second & o.ever;
  }
}

// ... and it plays with those yet: a move into the slot not done, or none begun (a save warp's own not all copied for it).
// The files tell it, not what is in them: those of a file that has won nothing have none of the checker's marks
static bool besideStill(const Book& b, const Files& files) {
  const std::string whose = recordsOwner(files, b.slot), &id = b.card[b.slot].id;
  const std::string beside = "file" + std::to_string(b.slot + 1) + ".txt." + id + ".out1";
  return files.count("U/Save files/USA/moving.txt") ||
         (!whose.empty() && whose != id && !id.empty() && !b.borrowed &&
          std::any_of(files.begin(), files.end(), [&](const auto& f) { return f.first.find(beside) != std::string::npos; }));
}

// the records beside the card of the file in play, against the book
static Judge recordsCheck(Book& b, const Files& files, bool first) {
  const auto now = recordsOf(files, b.slot);
  Owner& o = b.owners[b.uid];
  const std::string whose = recordsOwner(files, b.slot);
  const bool fours = whose == b.card[b.slot].id;
  if (b.faulty && b.borrowed && !b.card[b.slot].id.empty() &&
      (fours || (whose.empty() ? now.empty() : whose.rfind("c0", 0) == 0 && whose != "c0" + b.copyId))) {
    // (a save warp made with the disk full: File 4's own are in the slot yet, or on their way into its entry, or an earlier
    // warp's are or were, and this one's are kept beside them. What is looked at is that File 4's own are all there)
    auto own = recordsKept(files, b.card[b.slot].id);
    for (const auto& r : fours ? now : std::map<std::string, uint64_t>()) {
      own[r.first] |= r.second;
    }
    for (const auto& r : b.owners[b.card[b.slot].uid].records) {
      if (r.second & ~own[r.first]) {
        gSoft.push_back({"records lost", r.first + " of File " + std::to_string(b.slot + 1) + ", a save warp played in its place, no longer has what it had"});
      }
    }
    return {};
  }
  for (const auto& r : now) {
    if (first) {
      break; // (a new game's own come with its first change)
    }
    const bool moved = b.faulty && !besideStill(b, files); // (a disk full or a file held: every move done since)
    if ((!b.loose || moved) && r.second & ~o.ever & ~o.foreign[r.first]) {
      gSoft.push_back({"another file's records", r.first + " of File " + std::to_string(b.slot + 1) + " has what another file did"});
      o.foreign[r.first] |= r.second & ~o.ever;
    }
  }
  // (an older file's record has them with no mark of the checker's in it)
  if (const int n = earnedIn(files, b.slot); !first && n > 0 && !b.loose && !o.begun && b.live.words && storyOf(*b.live.words) == 0) {
    gSoft.push_back({"another file's records", "achievements of File " + std::to_string(b.slot + 1) + " has " +
                                                   std::to_string(n) + " earned, and its story hasn't begun"});
  }
  if (b.loose && !b.faulty) {
    o.records = {};
    return {};
  }
  // (a disk still full, a file still held: the slot may have the last file's a little longer, this one's in its entry)
  const bool waits = b.faulty && besideStill(b, files);
  std::map<std::string, uint64_t> kept;
  if (waits) {
    kept = recordsKept(files, b.card[b.slot].id);
    // (or made ready beside the slot's already, where the file in play reads them until they can go in)
    for (const auto& r : recordsIn(files, slotPaths(b.slot, ".txt.in"))) {
      kept[r.first] |= r.second;
    }
    for (const auto& r : besideOf(b, files)) {
      kept[r.first] |= r.second;
    }
  }
  o.unread = false;
  for (const auto& r : o.records) {
    const std::map<std::string, uint64_t>::const_iterator f = now.find(r.first), k = kept.find(r.first);
    if (r.second & ~((f == now.end() ? 0 : f->second) | (k == kept.end() ? 0 : k->second))) {
      gSoft.push_back({"records lost", r.first + " of File " + std::to_string(b.slot + 1) + " no longer has what it had"});
    }
  }
  if (waits) {
    besideIts(b, files);
    return {};
  }
  o.records = now;
  for (auto& r : o.records) {
    r.second &= o.ever;
    if (b.faulty && b.loose) {
      r.second &= ~o.foreign[r.first];
    }
  }
  return {};
}
// the save warp Continue or a snapshot brought back: one of another save than the last has its own records and settings, not the last's
static void warpBack(Book& b, const std::string& id) {
  if (id != b.copyId) {
    b.owners[b.copy].records.clear();
    b.owners[b.copy].began = {};
    b.owners[b.copy].setting = -1; // (and its own settings, not known here)
    b.copyId = id;
  }
}
// c loaded, of a file that isn't on the card: a new game played on a full disk, whose first save failed
static void neverSaved(Book& b, const Content& c) {
  if (b.uid || !b.faulty) {
    return;
  }
  for (const auto& o : b.owners) {
    const bool on = std::any_of(b.card, b.card + 4, [&](const Place& p) { return p.uid == o.first; });
    if (!on && std::any_of(o.second.since.begin(), o.second.since.end(),
                           [&](const Content& k) { return different(*c.words, *k.words, kNoRoom).empty(); })) {
      b.uid = o.first; // (the newest)
    }
  }
}
// an older release's quick resume or snapshot of file 4, loaded as c: was it the save warp's play, not the real File 4's?
static bool warpsPlay(const Book& b, const Content& c) {
  const auto has = [&](int uid) {
    const auto o = b.owners.find(uid);
    return o != b.owners.end() && std::any_of(o->second.since.begin(), o->second.since.end(), [&](const Content& k) {
             return different(*c.words, *k.words, 1u << P_STORAGE).empty();
           });
  };
  return b.old && b.slot == 3 && b.copy && b.card[3].uid && b.card[3].uid != b.copy && has(b.copy) && !has(b.card[3].uid);
}
// (gShared) what the older release left: each item as often as the card's bags, the box and what isn't in it yet have it
static void itemsLeft(Book& b, const Files& files) {
  const std::string text = textOf(files, "U/shared_storage_us.txt");
  const std::vector<int> box = listOf(text, "box=");
  for (int k = 0; k < 2; k++) {
    b.least[k] = b.most[k] = static_cast<int>(std::count(box.begin(), box.end(), 0x80 + k));
  }
  for (const Place& p : b.card) {
    if (!p.uid) {
      continue;
    }
    std::vector<int> own;
    for (int i = 0; i < 32; i++) {
      if (const int item = word16(*p.c.words, P_STORAGE, i)) {
        own.push_back(item);
      }
    }
    // (in the box, under its number or as its very list; else its own, or an earlier list of the box: not to be told)
    const bool in = own == box || (!p.id.empty() && ("\n" + text).find("\nmember=" + p.id) != std::string::npos);
    for (int k = 0; k < 2; k++) {
      const int bag = countItem(*p.c.words, P_BAG, 20, 0x80 + k), more = countItem(*p.c.words, P_STORAGE, 32, 0x80 + k);
      b.least[k] += bag + (text.empty() ? more : 0);
      b.most[k] += bag + (in && !text.empty() ? 0 : more);
    }
  }
  b.counted = true;
}
// ... and after that: in the bags of the card's files and in the storage of the one played
static Judge itemsKept(const Book& b) {
  for (int k = 0; k < 2; k++) {
    int n = countItem(*b.live.words, P_BAG, 20, 0x80 + k) + countItem(*b.live.words, P_STORAGE, 32, 0x80 + k);
    int away = 0; // (stored on the other device, whose library has that save: in this box once the file is played here)
    for (const Place& p : b.card) {
      n += p.uid && p.uid != b.uid ? countItem(*p.c.words, P_BAG, 20, 0x80 + k) : 0;
      const auto in = [&](const std::map<std::string, Place>& library) {
        const auto l = library.find(p.id);
        return l != library.end() && l->second.c.words && p.c.words && *l->second.c.words == *p.c.words;
      };
      away += in(b.otherLibrary) && !in(b.library) && p.uid && p.uid != b.uid ? countItem(*p.c.words, P_STORAGE, 32, 0x80 + k) : 0;
    }
    // (on the other device, what is in this one's box isn't there)
    if ((n + away < b.least[k] && !b.device) || n > b.most[k]) {
      return {n > b.most[k] ? "an item doubled" : "an item lost",
              "item " + std::to_string(k + 1) + " is there " + std::to_string(n) + " times (bags and shared storage), " +
                  std::to_string(n > b.most[k] ? b.most[k] : b.least[k]) + " as the older release left it"};
    }
  }
  return {};
}
// (gShared) each item once: in the box, or in one file's bag
static Judge itemsCheck(const Book& b) {
  if (gShared && b.counted && b.old != 1 && !b.copied && b.state == 2 && !b.lending && !b.live.chapter) {
    return itemsKept(b);
  }
  if (!gShared || b.counted || b.copied || b.state != 2 || b.lending || b.live.chapter) {
    return {};
  }
  for (int item = 0x80; item < 0x82; item++) {
    int n = countItem(*b.live.words, P_BAG, 20, item) + countItem(*b.live.words, P_STORAGE, 32, item);
    bool any = n > 0, away = false;
    std::set<int> seen = {b.uid};
    auto count = [&](const Place& p) {
      if (p.uid && seen.insert(p.uid).second) {
        // (a file from the other device that this one's box hasn't yet: what it has stored comes in as it is played here)
        away = away || (b.trips && ("\n" + textOf(D.files, "U/shared_storage_us.txt")).find("\nmember=" + p.id) == std::string::npos &&
                        countItem(*p.c.words, P_STORAGE, 32, item) > 0);
        const int k = countItem(*p.c.words, P_BAG, 20, item);
        n += k;
        any = any || k > 0 || countItem(*p.c.words, P_STORAGE, 32, item) > 0; // (stored by another file: there for all)
      }
    };
    for (const Place& p : b.card) {
      count(p);
    }
    for (const auto& l : b.library) {
      count(l.second);
    }
    const auto& c = b.owners.at(b.uid).since;
    bool owned = any;
    for (const Content& k : c) {
      owned = owned || countItem(*k.words, P_BAG, 20, item) || countItem(*k.words, P_STORAGE, 32, item);
    }
    if (owned && n != 1 && !(n == 0 && away)) {
      return {n > 1 ? "an item doubled" : "an item lost",
              "item " + std::to_string(item - 0x7F) + " is there " + std::to_string(n) + " times (bags and shared storage)"};
    }
  }
  return {};
}
// (gShared) what the box's file keeps aside for a file is that file's: no other's play changes it
static Judge asideCheck(const Book& b, const Files& before, const Files& after) {
  if (!gShared || !b.uid) {
    return {};
  }
  for (const Place& p : b.card) {
    const std::string key = "aside." + p.id + "=";
    if (p.uid && p.uid != b.uid && !p.id.empty() &&
        listOf(textOf(before, "U/shared_storage_us.txt"), key.c_str()) != listOf(textOf(after, "U/shared_storage_us.txt"), key.c_str())) {
      return {"another file's items put aside are gone", std::to_string(listOf(textOf(before, "U/shared_storage_us.txt"), key.c_str()).size()) +
                                                             " of a file that isn't played"};
    }
  }
  return {};
}
// the card and the library on the disk, against the book
static void libraryTake(Book& b, const Place& p);
static Judge diskCheck(Book& b, const Book& was, const Files& files) {
  for (int s = 0; s < 4; s++) {
    const Slot d = cardSlot(files, s);
    Place& p = b.card[s];
    const std::string file = "File " + std::to_string(s + 1);
    if (!p.uid) {
      if (d.there) {
        return {"a save from nowhere", file + " has a save, and should be empty"};
      }
      continue;
    }
    if (!d.there) {
      return {"a save lost", file + " is empty"};
    }
    const std::string diff = different(*d.words, *p.c.words);
    if (!diff.empty()) {
      return {"a save is not what was saved", file + ": " + diff};
    }
    if (d.id != p.id && b.trips && (b.copied || b.counted) && !D.files.count("U/Save files/USA/" + p.id + "/save.bin")) {
      // (a copy made on another device, and Continue here of the file it was made from: the same save twice, one goes on)
      b.library.erase(p.id);
      p.id = d.id;
      b.library[d.id] = p;
    } else if (d.id != p.id && s == 3 && was.borrowed && !b.borrowed && was.card[3].uid) {
      libraryTake(b, was.card[3]); // (an older state of a warp, saved over the one saved before it: a file of its own)
      p.id = d.id;
      libraryTake(b, p);
    } else if (p.id.empty() && !d.id.empty() && !b.library.count(d.id)) {
      p.id = d.id; // (a GameCube's save, with none until the game first writes it: an autosave's too)
      b.library[d.id] = p;
    } else if (d.id != p.id) {
      gSoft.push_back({"a file's identity changed", file + " was " + p.id + ", now " + d.id});
      const auto kept = was.library.find(p.id); // (the entry under the old one stays as it was)
      if (kept != was.library.end()) {
        b.library[p.id] = kept->second;
      }
      p.id = d.id;
      if (!d.id.empty()) {
        b.library[d.id] = p;
      }
    }
  }
  return {};
}
static void libraryTake(Book& b, const Place& p) {
  if (!p.id.empty()) {
    b.library[p.id] = p;
  }
}
// File i's save on the card as it was before a move that puts something else there (or nothing): Save files has it, or
// a newer one of that file (kept there, and the card's own write failed). False: it is lost
static bool replacedKept(Book& b, const Book& was, const Files& before, const Files& after, int i) {
  const Place& p = was.card[i];
  if (!p.uid || p.id.empty()) {
    return true;
  }
  const auto f = after.find("U/Save files/USA/" + p.id + "/save.bin");
  const bool there = f != after.end() && f->second->data.size() == 0x4000;
  if (there && *words(f->second->data.data()) == *p.c.words) {
    libraryTake(b, p);
    return true;
  }
  const uint8_t* slot = before.find(kCard)->second->data.data() + 0x40 + 0x2000 + i * 0x4000;
  const uint32_t count = std::max(be32(slot + 8 + 0x11F0), be32(slot + 4 * 0x4000 + 8 + 0x11F0));
  return there && be32(f->second->data.data() + 8 + 0x11F0) >= count;
}
// Which saves each was played on from (saved(), below), by what they hold: the same in every order looked at
static std::unordered_map<uint64_t, std::set<uint64_t>> gWent;
static uint64_t holds(const Content& c) { return c.words ? hashOf(c.words->data(), c.words->size()) : 0; }
static uint64_t onlyKey(const std::string& id, const Content& c) { return hashOf(id, holds(c)); }
static void wentOn(const Content& from, const Content& to) {
  if (const uint64_t a = holds(from), k = holds(to); a && k && a != k) {
    gWent[k].insert(a);
  }
}
// c is before, or was played on from it
static bool cameFrom(const Content& c, const Content& before) {
  const uint64_t b = holds(before);
  std::set<uint64_t> seen = {holds(c)};
  for (std::vector<uint64_t> left(seen.begin(), seen.end()); !left.empty() && !seen.count(b);) {
    const auto f = gWent.find(left.back());
    left.pop_back();
    for (const uint64_t from : f == gWent.end() ? std::set<uint64_t>() : f->second) {
      if (seen.insert(from).second) {
        left.push_back(from);
      }
    }
  }
  return seen.count(b) != 0;
}
// Two plays of one file, with one id (an older card put back, or played on on another device: A_BRANCH, A_RESTORE_ALL,
// M_DEVICE): the one in Save files, or the one on the card, that a save, an erase or a new game went over is there still, as a
// file of its own. The one it was itself played on from needs no keeping
static Judge playsKept(Book& b, const Book& was, const Files& before, const Files& after, bool look) {
  std::vector<Place> had(was.card, was.card + 4);
  for (const auto& l : was.library) {
    had.push_back(l.second);
  }
  std::set<const Place*> there;
  for (auto f = after.lower_bound("U/Save files/USA/"); f != after.end() && f->first.compare(0, 17, "U/Save files/USA/") == 0; ++f) {
    if (!f->first.ends_with("/save.bin") || f->second->data.size() != 0x4000) {
      continue;
    }
    const Ref its = words(f->second->data.data());
    const std::string id = f->first.substr(17, f->first.find('/', 17) - 17);
    for (const Place& p : had) {
      if (p.uid && p.c.words && *p.c.words == *its) {
        there.insert(&p);
        if (p.id == id && &p - had.data() < 4 && std::none_of(b.card, b.card + 4, [&](const Place& k) { return k.uid && k.id == id; })) {
          // (the card's, taken in there before another file's went over it)
          libraryTake(b, p);
        }
        if (!before.count(f->first) && !b.library.count(id)) { // (kept there now, under an id of its own)
          Place q = p;
          q.id = id;
          libraryTake(b, q);
          const auto now = b.library.find(p.id);
          // (one the card never got is on no save's list of what it went on from: kept, to be safe)
          if (look && !b.faulty && !b.onlyThere.count(onlyKey(p.id, p.c)) && now != b.library.end() && *now->second.c.words != *p.c.words && cameFrom(now->second.c, p.c)) {
            gSoft.push_back({"an earlier save is a file of its own", id + ": " + p.id + " was played on from it"});
          }
        }
      }
    }
  }
  if (!look || b.faulty) { // (a full disk, a file held: the save couldn't be kept there)
    return {};
  }
  for (size_t i = 0; i < had.size(); i++) {
    const Place& p = had[i];
    if (!p.uid || p.id.empty() || !p.c.words || there.count(&p)) {
      continue;
    }
    const auto on = [&](const Place& k) { return k.uid && k.c.words && cameFrom(k.c, p.c); };
    if (i < 4) {
      if (std::none_of(b.card, b.card + 4, on) &&
          std::none_of(b.library.begin(), b.library.end(), [&](const auto& l) { return on(l.second); })) {
        return {"a save lost", "a file of the card, another play of it than the one in Save files"};
      }
      continue;
    }
    // (or one the game in play has been itself, which the card couldn't take: a new game's, whose id the card hasn't then)
    const auto now = b.library.find(p.id);
    const auto own = was.owners.find(p.uid);
    bool older = now == b.library.end() || on(now->second) ||
                 (was.state == 2 && std::none_of(was.card, was.card + 4, [&](const Place& k) { return k.uid && k.id == p.id; })) ||
                 (p.uid == was.uid && own != was.owners.end() &&
                  std::any_of(own->second.since.begin(), own->second.since.end(), [&](const Content& k) { return k.words && *k.words == *p.c.words; }));
    for (int k = 0; k < 4; k++) {
      older = older || (was.card[k].uid && *was.card[k].c.words == *p.c.words);
    }
    if (!older) {
      return {"a play in Save files is lost", "save " + p.id + ": another play of that file was saved over it"};
    }
  }
  return {};
}
// A record set aside beside its place (a full disk, a file another program held) goes where it belongs as soon as it can:
// with the program started again and a file loaded, nothing held, none is left there, nor the backup of one
static Judge leftCheck(const Files& files) {
  if (files.count("U/Save files/USA/moving.txt")) {
    return {};
  }
  for (const auto& f : files) {
    const size_t at = f.first.rfind(".out");
    if (at != std::string::npos && f.first.find('/', at) == std::string::npos && !f.second->data.empty()) {
      return {"a record left aside", f.first + " is still there, and nothing puts it back"};
    }
  }
  return {};
}
static Judge libraryCheck(const Book& b, const Files& files) {
  for (const auto& l : b.library) {
    const auto f = files.find("U/Save files/USA/" + l.first + "/save.bin");
    if (f == files.end() || f->second->data.size() != 0x4000) {
      return {"a library save lost", "save " + l.first + " is gone from Save files"};
    }
    const Slot d = readSlot(f->second->data.data());
    if (!d.there || !different(*d.words, *l.second.c.words).empty()) {
      return {"a library save is not the file's last", "save " + l.first + ": " +
                                                           (d.there ? different(*d.words, *l.second.c.words) : "unreadable")};
    }
  }
  // (a save in the library the book knows nothing of: something the player never saved)
  for (auto f = files.lower_bound("U/Save files/USA/"); f != files.end() && f->first.compare(0, 17, "U/Save files/USA/") == 0;
       ++f) {
    const size_t end = f->first.find('/', 17);
    if (end != std::string::npos && f->first.compare(end, std::string::npos, "/save.bin") == 0 &&
        !b.library.count(f->first.substr(17, end - 17))) {
      return {"a save from nowhere", "Save files has a save the player never made: " + f->first.substr(17, end - 17)};
    }
  }
  return {};
}

static void saved(Book& b, const std::string& id) {
  Place& p = b.card[b.slot];
  Owner& o = b.owners[b.uid];
  if (o.began.words || !o.since.empty()) {
    wentOn(o.began.words ? o.began : o.since.front(), b.live);
  }
  o.began = {};
  p.uid = b.uid;
  p.id = id;
  p.c = b.live;
  p.device = b.device;
  p.at = D.now;
  b.owners[b.uid].since = {b.live};
  libraryTake(b, p);
}
static void lived(Book& b, const Content& c) {
  b.live = c;
  std::vector<Content>& s = b.owners[b.uid].since;
  if (!b.lending && (s.empty() || !same(s.back(), c))) {
    s.push_back(c);
  }
}
// Continue or a snapshot: the play goes on from its last save, or from one before it (a save warp's from the save it was made of)
static void began(Book& b) {
  for (auto& o : b.owners) {
    if (o.first != b.copy) {
      o.second.began = {};
    }
  }
}
static int newOwner(Book& b, int from) {
  const int u = ++b.uids;
  if (from) {
    Owner o = b.owners[from];
    o.records.clear(); // (whether a copy takes the records along isn't promised; only never another's)
    o.original = false;
    b.owners[u] = o;
    b.copied = true;
  }
  return u;
}

static void toLauncher(Node& n) {
  gL = &gLibs[n.book.old == 1];
  give(gL->pristine);
  gL->between(gFast);
  gL->setClock(n.clock + 300000);
  if (D.fault != F_BRIEF) { // (that one: a file held as the program starts)
    D.fault = F_NONE;
  }
  gL->run(A_BOOT, 0);
  D.fault = F_NONE;
  n.book.state = -1;
  n.book.scenesDue = 0; // (never written, as the program ended: a full disk to its end, or a crash)
  n.book.began = false;
  n.book.uid = 0;
  n.book.slot = -1;
  n.book.lending = false;
  n.book.borrowed = false;
  n.book.tainted = false;
  n.book.state4 = {};
  n.book.live = {};
}

// a move cut off: each file is as it was before, or as the whole move would have left it
static Judge cutCheck(Book& out, const Book& before, const Book& after, const Files& files, const Move& m) {
  out = before;
  out.uids = std::max(before.uids, after.uids);
  out.copy = after.copy ? after.copy : before.copy;
  out.copyId = after.copyId;
  out.copied = before.copied || after.copied;
  for (int s = 0; s < 4; s++) {
    const Slot d = cardSlot(files, s);
    const Place &x = before.card[s], &y = after.card[s];
    auto fits = [&](const Place& p) {
      return p.uid ? d.there && d.words && different(*d.words, *p.c.words).empty() : !d.there;
    };
    if (fits(y) && (!y.uid || d.id == y.id || !fits(x))) {
      out.card[s] = y;
    } else if (fits(x)) {
      out.card[s] = x;
    } else if (!d.there && m.action == A_NEW && m.arg == s) {
      out.card[s] = {}; // (the player asked for the file to go; the new one isn't there yet)
    } else {
      return {"a cut-off write broke a file", "File " + std::to_string(s + 1) +
                                                   (d.there ? " is neither the old save nor the new one"
                                                            : " is gone: neither the old save nor the new one")};
    }
    if (d.there) {
      out.card[s].id = d.id;
    }
  }
  out.owners = after.owners;
  bool changed = false;
  for (auto& o : out.owners) {
    if (!before.owners.count(o.first) && m.action != A_WARP) {
      o.second.records.clear(); // (a copy cut off, or made with a record held)
    }
  }
  for (const auto& o : before.owners) {
    Owner& k = out.owners[o.first];
    // (Continue may bring back either's)
    k.since.insert(k.since.begin(), o.second.since.begin(), o.second.since.end());
    k.records = o.second.records;
    k.ever |= o.second.ever;
    if (k.setting != o.second.setting) {
      changed = true; // (a change cut off: the old or the new, both right)
    }
  }
  if (const Place &four = before.card[3], &now = after.card[3]; m.action == A_SAVE && before.borrowed && four.uid && now.uid && now.id == four.id) {
    out.owners[four.uid].ever |= out.owners[now.uid].ever; // (a save warp of that very file, saved as it: what he won stays the file's)
  }
  if (changed) { // (settings.txt may have it and the note of whose it is not yet: whichever file is next has it)
    for (auto& o : out.owners) {
      o.second.setting = -1;
    }
  }
  out.library = before.library;
  for (const auto& l : after.library) {
    const auto f = files.find("U/Save files/USA/" + l.first + "/save.bin");
    if (f != files.end() && f->second->data.size() == 0x4000) {
      const Slot d = readSlot(f->second->data.data());
      if (d.there && different(*d.words, *l.second.c.words).empty()) {
        out.library[l.first] = l.second;
      } else if (d.there && after.live.words && out.library.count(l.first) &&
                 different(*d.words, *after.live.words, kNoRoom).empty()) {
        out.library[l.first].c = after.live; // (kept there first; the card didn't get it: no loss)
        out.library[l.first].c.words = d.words;
      }
    }
  }
  // (an entry made for a move that never came to its end: a spare copy, no loss)
  for (auto f = files.lower_bound("U/Save files/USA/"); f != files.end() && f->first.compare(0, 17, "U/Save files/USA/") == 0;
       ++f) {
    const size_t end = f->first.find('/', 17);
    if (end != std::string::npos && f->first.compare(end, std::string::npos, "/save.bin") == 0) {
      const std::string id = f->first.substr(17, end - 17);
      const Slot d = f->second->data.size() == 0x4000 ? readSlot(f->second->data.data()) : Slot();
      if (!out.library.count(id) && d.there) {
        Place p;
        p.uid = ++out.uids;
        p.id = id;
        p.c.words = d.words;
        out.owners[p.uid].original = false;
        out.owners[p.uid].ever = ~0ull;
        out.library[id] = p;
        out.copied = true;
      }
    }
  }
  // (its file has another save on the card, or none and this one is new. By the bytes: saved twice with nothing done in
  // between, the two hold the same)
  const std::vector<uint8_t>* card = files.count(kCard) ? &files.find(kCard)->second->data : nullptr;
  for (const auto& l : out.library) {
    const auto f = files.find("U/Save files/USA/" + l.first + "/save.bin");
    const auto had = before.library.find(l.first);
    if (f == files.end() || f->second->data.size() != 0x4000) {
      continue;
    }
    bool there = false, its = false;
    for (int at = 0; at < 8; at++) {
      const size_t from = 0x40 + 0x2000 + static_cast<size_t>(at) * 0x4000;
      there = there || (out.card[at % 4].uid && out.card[at % 4].id == l.first);
      its = its || (card != nullptr && card->size() >= from + 0x4000 && std::equal(f->second->data.begin(), f->second->data.end(), card->begin() + static_cast<long long>(from)));
    }
    if (!its && (there || had == before.library.end() || holds(had->second.c) != holds(l.second.c))) {
      out.onlyThere.insert(onlyKey(l.first, l.second.c));
    }
  }
  out.exact = false;
  return {};
}

// what the system had not written yet, of the moves since that one: named on the disk, its bytes never there
static void powerGoes(Files& files, int since) {
  for (auto& f : files) {
    if (!f.second->synced && f.second->move >= since && !f.second->data.empty()) {
      auto empty = std::make_shared<Blob>(*f.second);
      empty->data.clear();
      empty->hash = 0;
      empty->synced = 1;
      f.second = empty;
    }
  }
}

// the older release has played: what it left on the disk is what there is now (its own faults aren't this version's)
static void adoptDisk(Book& b, const Files& files, const Content* live, const ScState* s) {
  // (a save warp not saved yet: its play is no file's on the card, whether it has a File 4 or none)
  const Slot four = cardSlot(files, 3);
  const bool warp = b.copy && b.uid == b.copy && b.card[3].uid != b.copy &&
                    (b.card[3].c.words && four.there ? *b.card[3].c.words == *four.words : !b.card[3].uid && !four.there);
  for (int i = 0; i < 4; i++) {
    const Slot d = cardSlot(files, i);
    Place& p = b.card[i];
    if (!d.there) {
      p = {};
      continue;
    }
    if (!p.uid) {
      p.uid = newOwner(b, 0);
    }
    if (!p.c.words || *p.c.words != *d.words) {
      p.c = {};
      p.c.words = d.words;
      b.owners[p.uid].since = {p.c};
    }
    p.id = d.id;
    b.owners[p.uid].ever = ~0ull;
    b.owners[p.uid].setting = -1; // (0.7.0's own way with each file's settings)
  }
  b.counted = true; // (itemsLeft, as the older release is left)
  std::map<std::string, Place> library;
  for (auto f = files.lower_bound("U/Save files/USA/"); f != files.end() && f->first.compare(0, 17, "U/Save files/USA/") == 0;
       ++f) {
    const size_t end = f->first.find('/', 17);
    if (end == std::string::npos || f->first.compare(end, std::string::npos, "/save.bin") != 0 ||
        f->second->data.size() != 0x4000) {
      continue;
    }
    const std::string id = f->first.substr(17, end - 17);
    const Slot d = readSlot(f->second->data.data());
    if (!d.there) {
      continue;
    }
    const auto had = b.library.find(id);
    Place p;
    if (had != b.library.end() && *had->second.c.words == *d.words) {
      p = had->second;
    } else {
      p.id = id;
      p.c.words = d.words;
      for (const Place& c : b.card) {
        if (c.uid && c.id == id) {
          p.uid = c.uid;
        }
      }
      if (!p.uid) {
        p.uid = newOwner(b, 0);
      }
    }
    b.owners[p.uid].ever = ~0ull;
    library[id] = p;
  }
  b.library = library;
  if (b.state == 2 && live != nullptr && live->words && s->saveSlot >= 0 && s->saveSlot < 4) {
    b.slot = s->saveSlot;
    b.uid = warp && b.slot == 3 ? b.copy : b.card[b.slot].uid;
    Owner& o = b.owners[b.uid];
    o.setting = s->setting;
    Content k = b.live;
    if (!k.words || k.chapter != live->chapter) {
      k = {};
      k.chapter = live->chapter;
      const Ref& saved = b.card[b.slot].c.words; // (none: a new game not saved yet)
      k.kept = !saved || storyOf(*saved) < 405 ? nullptr : saved; // (saved in the replay: not known)
    }
    k.words = live->words;
    lived(b, k);
  }
  // (0.7.0 moves the achievements with a save itself, and what is there now is each file's; the Album it leaves where it is)
  const auto had = [&](int uid, std::map<std::string, uint64_t> r) {
    b.owners[uid].records = {{"achievements", r["achievements"]}};
  };
  for (const auto& l : b.library) {
    had(l.second.uid, recordsKept(files, l.first));
  }
  for (int i = 0; i < 4; i++) {
    if (b.card[i].uid && (i != 3 || !b.warps4)) {
      had(b.card[i].uid, recordsOf(files, i));
    }
  }
}

// does move m from node n (which stays): the node after it, and what broke. applied false: it can't be done there
// (after: for a cut-off move, the book as the whole move left it)
static Judge step(const Node& n, const Move& asked, Node& out, bool& applied, int& ops, const Book* after = nullptr) {
  const Book& was = n.book;
  Move m = asked;
  if (asked.fault == F_STAYS || (was.staysFor > 0 && asked.fault == F_NONE)) {
    m.fault = F_UNREAD;
    m.at = asked.fault == F_STAYS ? asked.at : -2;
  }
  gSoft.clear();
  applied = true;
  ops = 0;
  out.files.clear();
  out.otherFiles = n.otherFiles;
  gL = &gLibs[was.old == 1];
  give(n.memory);
  D.files = n.files;
  D.now = n.clock;
  D.move = n.depth + 1;
  D.ops = 0;
  D.at = m.at;
  D.fault = m.fault;
  D.held = asked.fault == F_NONE && was.staysFor > 0 ? was.stays : "";
  D.looks = 0;
  D.hit = false;
  D.made.clear();
  D.opNames.clear();
  D.openNames.clear();
  out.book = was;
  out.depth = n.depth + 1;
  out.clock = n.clock + 600000;
  Book& b = out.book;
  gL->setClock(n.clock);
  auto done = [&](Judge j) {
    ops = D.ops;
    out.files = D.files;
    out.book.staysFor = asked.fault == F_STAYS ? 3 : std::max(0, was.staysFor - 1);
    out.book.stays = D.held;
    return j;
  };
  if (m.action == M_CRASH || m.action == M_POWER) {
    if (m.action == M_POWER) {
      powerGoes(D.files, n.depth);
      // (the records go back with the save, whose marks are flags: what was done since it is gone from both)
      for (const Place& p : b.card) {
        if (!p.uid) {
          continue;
        }
        const uint64_t in = marksOf(*p.c.words);
        for (auto& r : b.owners[p.uid].records) {
          r.second &= in;
        }
        b.owners[p.uid].unread = true;
      }
      if (b.copy && b.card[3].uid != b.copy) { // (a save warp's, on no card: from its snapshots, the oldest its first)
        const uint64_t in = marksOf(*b.owners[b.copy].since.front().words);
        for (auto& r : b.owners[b.copy].records) {
          r.second &= in;
        }
      }
    }
    b.exact = false;
    b.clears = std::min(b.clears, clearsOn(D.files));
    toLauncher(out);
    Judge j = diskCheck(b, was, D.files);
    take(out.memory);
    return done(j);
  }
  if (m.action == M_OLD || m.action == M_NOW) {
    b.old = m.action == M_OLD ? 1 : 2;
    if (b.old == 2) {
      itemsLeft(b, D.files);
      for (int i = 0; i < 4; i++) { // (0.7.1 had the step for its settings itself: its files get none now)
        if (b.card[i].uid && cardSlot(D.files, i).step071) {
          b.owners[b.card[i].uid].older = false;
        }
      }
    }
    toLauncher(out);
    take(out.memory);
    return done({});
  }
  if (m.action == M_UPDATE) {
    applied = b.state == -1 && b.old != 1 && (m.arg == 0 || !b.card[m.arg & 3].uid);
    D.files.erase("U/Save files/USA/record_owners.txt");
    const std::string to = "file" + std::to_string((m.arg & 3) + 1);
    for (const auto& f : Files(m.arg ? D.files : Files())) {
      const size_t at = f.first.find("file1");
      if (at != std::string::npos && (f.first.find("/G8ME01/file1") != std::string::npos || f.first.find("U/gameplus_us_file1") == 0)) {
        D.files[f.first.substr(0, at) + to + f.first.substr(at + 5)] = f.second;
      }
    }
    toLauncher(out);
    take(out.memory);
    return done({});
  }
  if (m.action == M_ADOPTED) {
    const std::string path = "U/Achievements/G8ME01/file" + std::to_string(m.arg + 1) + ".txt";
    std::string text = textOf(D.files, path);
    const size_t name = text.find("name="), end = text.find('\n', name);
    applied = b.state == -1 && b.old != 1 && name != std::string::npos && end != std::string::npos;
    if (applied) {
      text.replace(name, end - name, "name=*");
      putBlob(path, text.data(), text.size(), 1);
      D.files.erase(path + ".prev");
    }
    toLauncher(out);
    take(out.memory);
    return done({});
  }
  if (m.action == M_ASIDE) {
    const RecordPaths at = slotPaths(m.arg & 3, ".txt");
    std::string id = b.card[m.arg & 3].id;
    for (const auto& l : b.library) {
      if (m.arg & 8 && std::none_of(b.card, b.card + 4, [&](const Place& k) { return k.id == l.first; })) {
        id = l.first;
      }
    }
    applied = b.state == -1 && b.old != 1 && !id.empty();
    for (const std::string& path : {at.achievements, at.tattles}) {
      const auto f = D.files.find(m.arg & 8 ? "U/Save files/USA/" + id + "/slot/" + (path == at.tattles ? "tattle_counts.txt" : "achievements.txt") : path);
      if (!applied || f == D.files.end()) {
        continue;
      }
      // (the older of the two: as it began, with nothing in it but the player's name)
      const std::string aside = path + "." + id + ".out", name = textOf(D.files, f->first);
      const long long when = f->second->when - 60000;
      if (m.arg & 4) {
        D.files[aside] = f->second;
        D.files.erase(path + ".prev");
      }
      const std::string& old = m.arg & 4 ? path : aside;
      putBlob(old, name.data(), name.find('\n') + 1, 1);
      Blob older = *D.files[old];
      older.when = when;
      D.files[old] = std::make_shared<const Blob>(older);
    }
    toLauncher(out);
    take(out.memory);
    return done({});
  }
  if (m.action == M_DEVICE) {
    const auto card = D.files.find(kCard);
    if (card == D.files.end()) {
      applied = false;
      return done({});
    }
    const BlobRef taken = card->second;
    std::swap(D.files, out.otherFiles);
    if (D.files.empty() && *worldSettings()) {
      putBlob("U/settings.txt", worldSettings(), static_cast<int>(strlen(worldSettings())), 1);
    }
    D.files[kCard] = taken;
    std::swap(b.library, b.otherLibrary);
    std::swap(b.snapOf, b.otherSnapOf);
    std::swap(b.scenes, b.otherScenes);
    b.device ^= 1;
    b.clears = clearsOn(D.files);
    b.loose = true; // (records are each device's own: a file of the same name there may be taken for this one)
    b.faulty = false;
    b.trips++;
    b.exact = false;
    for (auto& o : b.owners) {
      o.second.records.clear(); // (each device's own)
      o.second.setting = -1;    // (the save file's block has it, or this device's own: not looked at)
    }
    for (Place& p : b.card) {
      if (p.uid) {
        std::vector<Content>& since = b.owners[p.uid].since;
        if (since.empty() || !since[0].words || *since[0].words != *p.c.words) {
          since = {p.c}; // (the save file is the newest there is; not saved to since, Continue there may have more)
        }
        if (!b.library.count(p.id)) {  // (one this device had keeps its older one until the next save here)
          libraryTake(b, p);
        }
      }
    }
    toLauncher(out);
    // (its launcher takes the saves into Save files at the start of play: until then they are the card's alone)
    for (auto l = b.library.begin(); l != b.library.end();) {
      l = D.files.count("U/Save files/USA/" + l->first + "/save.bin") ? std::next(l) : b.library.erase(l);
    }
    take(out.memory);
    return done({});
  }
  const int arg = m.action == A_PLAY || m.action == A_SCENE ? was.marks : m.arg;
  const auto t0 = std::chrono::steady_clock::now();
  const int r = gL->run(m.action, arg);
  gByAction[m.action & 63] += std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
  gCount[m.action & 63]++;
  if (r == SC_NOT && D.hit && (m.action == A_PUT || m.action == A_COOP || m.action == A_DAY || m.action == A_CONSOLE)) {
    // (refused, for the full disk or the file held: said so, and everything is as it was, or a spare copy more)
    for (const char* kept : {"U/daily_before.txt", "U/console_accurate.txt"}) {
      if (m.arg == 1 && D.files.count(kept) && !n.files.count(kept)) {
        return done({"a mode that isn't on has kept the player's settings", kept});
      }
    }
    Book cut;
    const Judge k = cutCheck(cut, was, after != nullptr ? *after : was, D.files, m);
    cut.faulty = cut.faulty || !cut.loose;
    cut.loose = true;
    b = cut;
    take(out.memory);
    return done(k);
  }
  if (r == SC_NOT) {
    applied = false;
    return done({});
  }
  if (asked.fault != F_NONE && !D.hit) {
    applied = false; // (the fault never came up)
    return done({});
  }
  if (r == SC_DIED) {
    if (m.fault == F_POWER) {
      powerGoes(D.files, D.move);
    }
    const Judge cut = cutCheck(b, was, after != nullptr ? *after : was, D.files, m);
    toLauncher(out);
    take(out.memory);
    return done(cut);
  }
  if (m.fault == F_KILL || m.fault == F_TORN || m.fault == F_POWER || m.fault == F_FULL_KILL) {
    applied = false;
    return done({});
  }
  ScState s;
  gL->look(&s);
  if (m.action == A_PER_FILE) {
    b.perFile = arg != 0;
  }
  if (s.again) { // (the game starts again for a file with a run of its own, and is judged where it comes up)
    const int state = b.state;
    toLauncher(out);
    b.state = state;
    if (gL->run(A_AGAIN, 0) != SC_DONE) {
      return done({"the game started again doesn't come up", ""});
    }
    gL->look(&s);
  }
  if (!b.perFile) {
    s.locked = 1; // (no file has settings of its own)
  }
  static uint8_t image[0x4000];
  const bool live = gL->live(image) != 0;
  Content c;
  if (live) {
    c.words = words(image);
    c.chapter = s.chapter;
  }
  const std::string file = "File " + std::to_string(s.saveSlot + 1);
  Judge j;
  auto fail = [&](const char* rule, const std::string& detail) {
    if (j.ok()) {
      j = {rule, detail};
    }
  };
  b.runTold = s.otherRun && (b.runTold || s.told); // (the disk full: the next start can't be made for it, and he is told)
  if (s.otherRun && b.old != 1 && !b.runTold) {
    fail("a file plays in another run", file + ": it has a randomizer of its own, and this start's is another's");
  }
  if (s.lentImage) {
    fail("a save made of what a mode lends", file + ": an image of the game in the middle of a run (" + std::string(s.map) + ")");
  }
  if (s.noBlocks && s.seq == 2 && (m.action == A_LOAD || m.action == A_CONTINUE || m.action == A_WARP)) {
    fail("a file without Save Blocks", file + ": no room of it has one any more");
  }
  // (a file erased, copied over or begun anew here: its last save is in Save files)
  if (const int gone = m.action == A_ERASE || m.action == A_NEW ? arg & 3 : m.action == A_COPY ? arg % 4 : -1;
      gone >= 0 && was.old != 1 && !replacedKept(b, was, n.files, D.files, gone) && m.fault == F_NONE) {
    bool twin = false; // (two files with one id, a save warp's: the entry is one's)
    for (int k = 0; k < 4; k++) {
      twin = twin || (k != gone && was.card[k].uid && was.card[k].id == was.card[gone].id);
    }
    if (!twin) {
      fail("a save lost", "File " + std::to_string(gone + 1) + "'s last save is gone, and Save files doesn't have it");
    }
  }
  const bool held = D.hit && (m.fault == F_UNREAD || m.fault == F_BRIEF);
  // (what is loaded, or the card, which says whether to ask first, is held by another program)
  const auto waitsFor = [&](const char* what) {
    return held && (D.held.rfind(what, 0) == 0 || D.held == kCard);
  };
  // (the replay found still has another program's file to wait for)
  const auto chapterWaits = [&](int its) {
    b.chapterWaits = its && !s.chapter && held ? (asked.fault == F_STAYS ? 4 : 1) : 0;
    return b.chapterWaits > 0;
  };
  if (b.chapterWaits > 0) {
    b.chapterWaits = s.chapter ? 0 : b.chapterWaits - 1;
  }
  const bool waited = was.chapterWaits > 0 && !s.chapter;
  // what the move should have done
  // (a start made for a file with a run of its own, or by Restart now, loads it by itself: held to what Continue is)
  switch (m.action == A_START && (s.seq == 2 || s.asked) ? static_cast<int>(A_CONTINUE) : m.action) {
  case A_START:
    b.state = 1;
    if (n.files.count("U/sc_next_start")) {
      fail("the program started again isn't where he was", "at the title, and nothing says that his play is kept");
    }
    break;
  case A_WARP: {
    // (the save chosen can't be opened: the game says so, and he plays on, or is at the title still)
    const bool stays = was.state == 2 ? live && s.saveSlot == was.slot && different(*c.words, *was.live.words, 1u << P_STORAGE).empty() : s.seq != 2;
    if (held && D.held == "U/warp.gci" && (s.told || stays)) {
      if (!s.told) {
        fail("a save warp doesn't load", "and nothing says why");
      } else if (!stays) {
        fail("the game changed by itself", file + ": a save warp that says it can't be opened");
      }
      break;
    }
    const Place from = b.card[arg];
    const int u = newOwner(b, from.uid), before = b.copy;
    b.state = 2;
    b.uid = u;
    b.slot = 3;
    b.exact = false;
    b.borrowed = b.card[3].uid != 0;
    if (b.borrowed && !before && b.old && was.uid != b.card[3].uid && b.owners[b.card[3].uid].records.empty()) {
      b.owners[b.card[3].uid].records = recordsOf(n.files, 3); // (an older release's play: looked at now)
    }
    b.owners[u].since = {from.c};
    b.owners[u].began = from.c;
    if (!b.old && !b.trips && from.uid) {
      b.owners[u].records = was.owners.at(from.uid).records; // (it starts with what that file has, at once or as soon as it can be copied)
    }
    b.owners[u].setting = s.locked ? -1 : s.setting; // (a warp plays on the settings there are)
    b.owners[u].rooms = 0;
    if (before) { // (Continue may still have the one before)
      Owner &o = b.owners[u], &w = b.owners[before];
      o.since.insert(o.since.begin(), w.since.begin(), w.since.end());
      o.ever |= w.ever;
      o.setting = -1;
    }
    b.copy = u;
    b.copyId = s.id[3];
    b.tainted = false;
    if (!live || s.saveSlot != 3) {
      fail("a save warp doesn't load", file);
      break;
    }
    const std::string diff = different(*c.words, *from.c.words, 1u << P_STORAGE);
    if (!diff.empty()) {
      fail("a save warp is not its save", diff);
    }
    if (gShared && (countItem(*c.words, P_STORAGE, 32, 0x80) > 1 || countItem(*c.words, P_STORAGE, 32, 0x81) > 1)) {
      fail("an item doubled", "the shared storage has it twice after a save warp");
    }
    const std::string whose = recordsOwner(n.files, arg); // (another file's are there: the card's was put back outside the game)
    if (arg != 3 && !b.old && !b.trips && !b.faulty && !b.loose && m.fault == F_NONE && (whose.empty() || whose == from.id)) {
      // (what its file has won as it is made, no more and no less: an earlier warp's of the same save is over)
      // (or as it was written then: a file loaded and not saved since has its album in memory alone)
      auto its = recordsOf(n.files, arg), now = recordsOf(D.files, arg), has = recordsOf(D.files, 3);
      for (const char* kind : {"achievements", "the album", "the Tattle Log's counts"}) {
        if (its[kind] != has[kind] && now[kind] != has[kind]) {
          fail("a save warp doesn't start with its file's records", kind);
        }
      }
    }
    if (b.legacy == arg + 1 && textOf(D.files, "U/Save files/USA/next_run.txt").find("rando=" SC_LEGACY_LINK) == std::string::npos) {
      fail("a save warp loses its randomizer", "it plays in the game without it");
    }
    Content k = from.c;
    k.words = c.words;
    b.live = k;
    b.owners[u].since.push_back(k);
    break;
  }
  case A_SNAPSHOT: {
    b.exact = false;
    began(b);
    if (s.asked) {
      b.state = 1;
      if (!b.trips && !b.loose && !b.old) {
        fail("a snapshot asks for nothing", "no other device has saved that file");
      }
      break;
    }
    if (s.seq != 2) {
      b.state = 1;
      if (!waitsFor("U/crashsafe_") || !s.told) { // (else it loads once the other program is done with it: A_LET_GO)
        fail("a snapshot doesn't load", "back at the title");
      }
      break;
    }
    b.state = 2;
    b.slot = s.saveSlot;
    b.tainted = false;
    b.uid = b.card[s.saveSlot & 3].uid ? b.card[s.saveSlot & 3].uid : b.slot == 3 ? b.copy : 0;
    const std::string at = "U/crashsafe_G8ME01_" + std::to_string((arg & 1) + 1);
    if (b.slot == 3 && b.copy && textOf(n.files, at + ".txt").find("\ncopy=1") != std::string::npos) {
      b.uid = b.copy; // (a save warp's play)
      warpBack(b, s.id[3]);
      b.borrowed = b.card[3].uid != 0;
      lived(b, c);
      break;
    }
    if (warpsPlay(b, c)) {
      b.uid = b.copy; // (made by the older release: only the play itself says so)
      b.borrowed = true;
      lived(b, c);
      break;
    }
    const int of = atoi(textOf(n.files, at + ".txt").c_str()) & 3;
    const std::string id = idOf(n.files.at(at + ".gci")->data.data() + 0x40 + 0x2000);
    // (a snapshot from before its file had a number: the book knows whose it is)
    const bool another = !id.empty() ? id != b.card[of].id : b.snapOf[arg & 1] && b.snapOf[arg & 1] != b.card[of].uid;
    if (b.card[of].uid && another &&
        (!b.old || textOf(n.files, at + ".txt").find("\ncopy=") != std::string::npos)) {
      // (that file is another save now: the snapshot plays as a copy, a save warp's. So does one from before 0.7.0 was
      // gone back to, whose autosaves give a file another number: nothing tells it from another file under the same
      // player's name, and as File 4 it goes over neither)
      if (b.slot != 3 || s.id[3] == b.card[of].id || (of == 3 && !s.borrows)) {
        fail("a snapshot puts one file in another's place", file + " is another save since");
      }
      b.uid = newOwner(b, 0);
      b.owners[b.uid].ever = ~0ull;
      b.copied = true;
      b.borrowed = b.card[3].uid != 0;
      b.copy = b.uid;
      b.copyId = s.id[3];
    } else if (b.slot != of) {
      fail("a snapshot is not loaded as its file", file + ", should be File " + std::to_string(of + 1));
    } else if (!(arg & 2) && b.trips && !b.old && b.card[of].uid && !id.empty() && b.card[of].device >= 0 && b.card[of].device != b.device &&
               b.card[of].at > n.files.at(at + ".gci")->when) {
      // (else it was played here since, and the snapshot is of that; + 2: it asked, and he said Continue)
      fail("a snapshot goes over another device's save", file + " was saved there since, and nothing asks");
    }
    neverSaved(b, c);
    if (!b.uid) {
      fail("a snapshot brings back an erased file", file + " was erased");
      break;
    }
    if (c.chapter) {
      applied = false; // (which replay it was, the book doesn't keep)
      return done({});
    }
    const Owner& o = b.owners[b.uid];
    const uint64_t marks = marksOf(*c.words);
    if (marks & ~o.ever) {
      fail("a snapshot puts one file in another's place", file + " has what another file did");
    }
    if (o.setting >= 0 && !s.locked && s.setting != o.setting && !(o.settings >> s.setting & 1)) {
      fail("another file's settings", file + ", a snapshot: Difficulty " + std::to_string(s.setting) + ", this file's is " +
                                          std::to_string(o.setting));
    }
    lived(b, c);
    break;
  }
  case A_OWN_RUN:
    b.card[arg % 4].id = cardSlot(D.files, arg % 4).id; // (+ 8: it has none)
    break;
  case A_NEW:
    b.state = 2;
    b.uid = newOwner(b, 0);
    b.slot = arg;
    b.owners[b.uid].setting = s.locked ? -1 : s.setting;
    b.owners[b.uid].older = was.old == 1;
    b.live = c;
    {
      // (saved at its name entry, before its first room)
      const Slot d = cardSlot(D.files, arg);
      if (d.there) {
        b.live.words = d.words;
      }
      saved(b, s.id[arg]);
      lived(b, c);
    }
    b.exact = false;
    if (gWorld == 4 && live && was.card[0].uid && arg != 0) {
      b.owners[b.uid].foreign["the album"] = was.owners.at(was.card[0].uid).ever; // (it has that file's badges)
      if (const auto& far1 = was.owners.at(was.card[0].uid).foreign; far1.count("the album")) {
        b.owners[b.uid].foreign["the album"] |= far1.at("the album"); // (and those it had the same way)
      }
      // (New Game+ with its badges: a combined badge is nothing without the two it is made of, words 1856-1887)
      const size_t at = static_cast<size_t>(partAt(P_WORDS) + 1856), g = static_cast<size_t>(partAt(P_BAG + 2));
      const Bytes &from = *was.card[0].c.words, &to = *c.words;
      if (std::equal(from.begin() + static_cast<long long>(g), from.begin() + static_cast<long long>(g) + 0x190, to.begin() + static_cast<long long>(g)) &&
          !std::equal(from.begin() + static_cast<long long>(at), from.begin() + static_cast<long long>(at) + 32, to.begin() + static_cast<long long>(at))) {
        gSoft.push_back({"New Game+ breaks a combined badge", file + " has it, and not what it is made of"});
      }
    }
    if (live && (s.saveSlot != arg || s.chapter != 0)) {
      fail("a new game is not one", file + (s.chapter ? " starts inside a replayed chapter" : " is not the file chosen"));
    }
    break;
  case A_LOAD: {
    const Place& p = b.card[arg & 3];
    b.state = 2;
    b.uid = p.uid;
    b.slot = arg & 3;
    if (p.uid) {
      b.owners[p.uid].began = p.c;
    }
    if (!live) {
      fail("a file can't be played any more", "File " + std::to_string(b.slot + 1) + ": back at the title, though it never fell");
      break;
    }
    if (live && p.uid) {
      // (with the shared storage, the storage is what all its files have put in it: itemsCheck)
      // (a new game's file on another device where the next one is to be of one life: it is, from there)
      const std::string diff = different(*c.words, *p.c.words, (gShared ? 1u << P_STORAGE : 0) |
                                         (gWorld == 3 && b.trips && storyOf(*p.c.words) == 0 ? 1u << P_WORDS : 0));
      if (!diff.empty()) {
        fail("a load is not the save", file + ": " + diff);
      }
      if (p.c.chapter && !c.chapter && b.trips) {
        applied = false; // (the finished story it goes back to is on the other device: the game says so)
        return done({});
      }
      const bool found = b.old && c.chapter && !p.c.chapter && // (0.7.0's save made in a replay: found again)
                         storyOf(*p.c.words) > 0 && storyOf(*p.c.words) < 405;
      const bool waits = chapterWaits(p.c.chapter); // (asked for again: the steps after it look)
      if (c.chapter != p.c.chapter && !found && !waits) {
        fail(p.c.chapter ? "a replay's file loads as the file itself" : "a file loads into a replay",
             file + ": chapter " + std::to_string(c.chapter) + ", should be " + std::to_string(p.c.chapter));
      }
      if (b.owners[p.uid].savedRooms >= 0 && !b.old && !b.trips && s.rooms > b.owners[p.uid].savedRooms) {
        fail("rooms of a play never saved", file + ": " + std::to_string(s.rooms) + " rooms seen, its save has " +
                                                std::to_string(b.owners[p.uid].savedRooms));
      }
      if (b.owners[p.uid].mostRooms >= 0 && !b.old && !b.trips && s.rooms > b.owners[p.uid].mostRooms) {
        fail("another file's rooms", file + ": " + std::to_string(s.rooms) + " rooms seen, and it has been in " +
                                         std::to_string(b.owners[p.uid].mostRooms));
      }
      if (s.rooms < b.owners[p.uid].leastRooms && !b.old && !b.trips && m.fault == F_NONE) {
        fail("rooms forgotten", file + ": " + std::to_string(s.rooms) + " rooms seen, its save has " +
                                    std::to_string(b.owners[p.uid].leastRooms));
      }
      if (b.owners[p.uid].setting >= 0 && !s.locked && s.setting != b.owners[p.uid].setting) {
        fail("another file's settings", file + ": Difficulty " + std::to_string(s.setting) + ", this file's is " +
                                            std::to_string(b.owners[p.uid].setting));
      }
      if (b.owners[p.uid].older && b.old == 2 && arg < 4 && !s.locked && !(s.rule & 1)) {
        fail("an older release's file isn't upgraded", file + ": the rules that release hadn't are off");
      }
      Content k = p.c;
      k.words = c.words;
      if (found) {
        k.chapter = c.chapter; // (the finished file it was, the book doesn't know: k.kept stays none)
      }
      lived(b, k);
    }
    break;
  }
  case A_LET_GO:
  case A_CONTINUE: {
    began(b);
    if (m.action == A_LET_GO && s.seq != 2 && !s.asked) { // (or it asks now, as another device saved the file since)
      fail("Continue is given up", "the other program let go of quick resume's save, and it doesn't load");
      break;
    }
    if (s.asked) {
      b.state = 1;
      // (rightly when the play in quick resume's file is another file than the card's there: a save warp's saved over
      // File 4, cut off before the card had it)
      const auto resume = n.files.find("U/resume_G8ME01.gci");
      const bool whole = resume != n.files.end() && resume->second->data.size() >= 0x40 + 0x2000 + 0x4000;
      const std::string its = whole ? idOf(resume->second->data.data() + 0x40 + 0x2000) : std::string();
      const int at = atoi(textOf(n.files, "U/resume_G8ME01.txt").c_str()) & 3;
      const bool another = !its.empty() && b.card[at].uid && !b.card[at].id.empty() && b.card[at].id != its;
      if (!b.trips && !b.loose && !b.old && !another) {
        fail("Continue asks for nothing", "the card has the save quick resume was made after");
      }
      b.exact = false;
      break;
    }
    if (s.seq != 2) {
      b.state = 1;
      if (waitsFor("U/resume_") ? !s.told : b.exact) { // (else it waits there for the program that has it, and says so: A_LET_GO)
        fail("Continue doesn't", "closed in play, and Continue ends at the title");
      }
      break;
    }
    b.state = 2;
    b.slot = s.saveSlot;
    b.tainted = false;
    b.uid = b.card[s.saveSlot & 3].uid ? b.card[s.saveSlot & 3].uid : b.slot == 3 ? b.copy : 0;
    if (b.slot == 3 && b.copy &&
        (textOf(n.files, "U/resume_G8ME01.txt").find("\ncopy=1") != std::string::npos ||
         (s.borrows && b.card[3].uid != b.copy && different(*c.words, *b.owners[b.copy].since.back().words, kNoRoom).empty()))) {
      // (a save warp's play: the card's File 4 stays. Without the word when it was being saved over that file, and the
      // power went before the card had it: lent, it isn't saved by itself)
      b.uid = b.copy;
      warpBack(b, s.id[3]);
      b.borrowed = b.card[3].uid != 0;
    } else if (warpsPlay(b, c)) {
      b.uid = b.copy; // (made by the older release: only the play itself says so)
      b.borrowed = true;
    }
    if (was.exact) {
      neverSaved(b, c);
    }
    for (const auto& o : b.owners) { // (erased on another device before its second save there: it goes on here, nothing lost)
      for (const Content& k : o.second.since) {
        if (!b.uid && b.trips && different(*c.words, *k.words, kNoRoom).empty()) {
          b.uid = o.first;
        }
      }
    }
    if (b.exact && b.uid != b.quit) {
      fail("Continue is another file than the one closed", file);
    }
    if (!b.uid) {
      fail("Continue brings back an erased file", file + " was erased");
      break;
    }
    const std::vector<Content>& since = b.owners[b.uid].since;
    const Content* found = nullptr;
    std::string nearest;
    for (size_t i = b.exact && !since.empty() ? since.size() - 1 : 0; i < since.size(); i++) {
      const std::string diff = different(*c.words, *since[i].words, 1u << P_STORAGE | (since[i].chapter ? kNoRoom : 0));
      if (diff.empty()) {
        found = &since[i];
        if (since[i].chapter == c.chapter) {
          break;
        }
      }
      nearest = diff;
    }
    if (found == nullptr) {
      bool other = false;
      for (const auto& o : b.owners) {
        for (const Content& k : o.second.since) {
          other = other || (o.first != b.uid && *k.words == *c.words);
        }
      }
      fail(other ? "Continue puts one file in another's place" : "Continue is not where the player was",
           file + ": " + nearest);
      break;
    }
    if (b.old && c.chapter && !found->chapter) {
      found = nullptr; // (0.7.0's Continue lost the replay: this version has found it again)
    } else if (b.old && !c.chapter && found->chapter &&
               !D.files.count("U/chapter_replay_" + std::to_string(b.slot) + ".bin")) {
      found = nullptr; // (0.7.0 threw the kept story away as the chapter ended, before any save: nothing to find)
    } else if (found->chapter != c.chapter && !chapterWaits(found->chapter)) { // (else asked for again)
      fail(found->chapter ? "a replay continues as the file itself" : "Continue starts a replay",
           file + ": chapter " + std::to_string(c.chapter) + ", should be " + std::to_string(found->chapter));
      break;
    }
    if (b.owners[b.uid].setting >= 0 && !s.locked && s.setting != b.owners[b.uid].setting) {
      fail("another file's settings", file + ", Continue: Difficulty " + std::to_string(s.setting) + ", this file's is " +
                                          std::to_string(b.owners[b.uid].setting));
    }
    if (s.unshown) {
      fail("Continue puts him where nothing is", file + ", " + s.map + ": in a part of the room hidden as it starts");
    }
    if (b.exact && s.rooms < b.owners[b.uid].rooms && !held) { // (that one: its record not read yet, nor whose the slot's are)
      fail("rooms forgotten", file + ", Continue: " + std::to_string(s.rooms) + " rooms seen, were " +
                                  std::to_string(b.owners[b.uid].rooms));
    }
    Content k = found != nullptr ? *found : c;
    k.words = c.words;
    lived(b, k);
    b.exact = false;
    break;
  }
  case A_STATE:
    b.state4 = {true, b.uid, b.slot, b.borrowed, b.live, b.uid == b.copy ? b.copyId : std::string()};
    break;
  case A_STATE_LOAD:
    if (b.copy && !b.state4.copyId.empty() && b.state4.copyId == b.copyId) {
      b.state4.uid = b.copy; // (the same save warped into again since: one play to the game, with one set of records)
    }
    b.tainted = b.tainted || b.uid != b.state4.uid || b.slot != b.state4.slot;
    b.uid = b.state4.uid;
    b.slot = b.state4.slot;
    b.borrowed = b.state4.borrowed && b.card[3].uid && b.card[3].uid != b.uid;
    b.exact = false;
    if (const std::string diff = live ? different(*c.words, *b.state4.live.words, gShared ? 1u << P_STORAGE : 0) : "no game"; !diff.empty()) {
      fail("a save state is not the game it was made in", diff);
      break;
    }
    if (Content k = b.state4.live; gShared) {
      k.words = c.words; // (its storage: what the other file did since the state is there too: itemsCheck)
      lived(b, k);
    } else {
      lived(b, k);
    }
    break;
  case A_BRANCH: {
    Place& p = b.card[arg];
    p.uid = newOwner(b, p.uid);
    p.c.words = cardSlot(D.files, arg).words;
    b.owners[p.uid].since = {p.c};
    b.exact = false;
    break;
  }
  case A_UNNAMED:
    if (const auto l = b.library.find(b.card[arg].id); l != b.library.end()) {
      l->second.uid = newOwner(b, l->second.uid); // (the one in Save files is another file from here on, its records its own)
    }
    b.card[arg].id.clear();
    break;
  case A_ADD:
    // (each of the card's saves once: one with no id too, however often it is pressed)
    for (auto f = D.files.lower_bound("U/Save files/USA/"); f != D.files.end() && f->first.compare(0, 17, "U/Save files/USA/") == 0;
         ++f) {
      const size_t end = f->first.find('/', 17);
      if (end == std::string::npos || f->first.compare(end, std::string::npos, "/save.bin") != 0 || n.files.count(f->first)) {
        continue;
      }
      const Slot d = readSlot(f->second->data.data());
      for (const auto& l : b.library) {
        if (d.there && l.second.c.words && *l.second.c.words == *d.words) {
          fail("a save twice in the library", "the same save is there as " + l.first + " and as " + d.id);
        }
      }
      for (int i = 0; i < 4; i++) {
        if (d.there && b.card[i].uid && *b.card[i].c.words == *d.words && !b.library.count(d.id)) {
          Place p = b.card[i];
          p.uid = p.id == d.id ? p.uid : newOwner(b, p.uid);
          p.id = d.id;
          b.library[p.id] = p;
        }
      }
    }
    break;
  case A_LEGACY:
    b.legacy = arg + 1;
    break;
  case A_TITLE:
  case A_ROGUE_LOSE:
    b.borrowed = false;
    b.tainted = false;
    b.state = 1;
    b.uid = 0;
    b.slot = -1;
    b.lending = false;
    b.live = {};
    b.exact = false;
    break;
  case A_OPENING:
    break;
  case A_TITLE_AWAY:
    if (s.seq != 1) {
      fail(arg ? "Continue loads under the title's pages" : "Continue loads over a mode", "it waited at the title, and he had gone on");
    }
    b.exact = b.exact && arg;
    break;
  case A_PLAY: {
    b.exact = false;
    if (b.lending) {
      break;
    }
    b.owners[b.uid].ever |= 1ull << arg;
    b.marks++;
    Content k = b.live;
    if (k.chapter && word16(*k.words, P_PIECES, 0) > 0) {
      k.spent++;
    }
    k.words = c.words;
    if (s.chapter != k.chapter && !waited) {
      fail("a replay ends by itself", file + ": chapter " + std::to_string(s.chapter));
    }
    lived(b, k);
    break;
  }
  case A_SCENE:
    b.owners[b.uid].ever |= 1ull << arg;
    b.marks++;
    b.scenesDue |= 1ull << arg;
    b.exact = false;
    break;
  case A_STORE:
  case A_TAKE: {
    Content k = b.live;
    k.words = c.words;
    lived(b, k);
    b.exact = false;
    break;
  }
  case A_STORY:
  case A_FINISH: {
    b.live.words = c.words;
    lived(b, b.live);
    b.owners[b.uid].begun = true;
    break;
  }
  case A_SAVE:
  case A_ROOM:
  case A_WAIT:
  case A_SET: {
    if (m.action == A_SET) {
      if (was.state == 2) {
        b.owners[b.uid].setting = b.dayLive || s.locked ? -1 : arg; // (a change of the day's own rules: not looked at)
      }
    }
    b.exact = false;
    if (b.lending || was.state != 2) { // (a setting changed with no file played)
      break;
    }
    const std::string diff =
        different(*c.words, *b.live.words, (m.action == A_ROOM ? kNoRoom : 0) | (b.boxWaits ? 1u << P_STORAGE : 0));
    if (!diff.empty()) {
      fail("the game changed by itself", file + ": " + diff);
    }
    if (s.chapter != b.live.chapter && !waited) {
      fail("a replay ends by itself", file);
    }
    Content k = b.live;
    k.words = c.words;
    lived(b, k);
    if (m.action == A_SAVE) {
      if (m.fault != F_NONE) { // (the disk took no save, or one of its two copies: the reward still waits for a whole one)
        const bool none = textOf(D.files, kCard) == textOf(n.files, kCard);
        if (was.pay == 1 && (s.pay == 2 || (none && s.pay == 0))) {
          fail("a reward's save not written", file + (s.pay == 2 ? ": the device takes the reward back, and he has it"
                                                                 : ": the device takes it for saved"));
        }
      } else if (s.pay != 0 && !(s.pay == 1 && s.chapter && b.payUid != b.uid)) {
        // (another file's, never saved: in a chapter's replay it isn't looked whether this one has it, till that ends)
        fail("a reward paid and saved", file + ": the device still waits for a save that has it");
      }
      const bool first = b.card[b.slot].uid != b.uid;
      const auto kept = was.library.find(s.id[b.slot]);
      // (its own, kept as its first save was cut off: cutCheck knows no owner for that one)
      const bool others = kept != was.library.end() && kept->second.uid != b.uid && was.owners.at(kept->second.uid).ever != ~0ull;
      if (s.rooms < was.owners.at(b.uid).rooms && !roomsHeld(m)) {
        fail("rooms forgotten", file + ", a save: " + std::to_string(s.rooms) + " rooms seen, were " +
                                    std::to_string(was.owners.at(b.uid).rooms));
      }
      // (a save warp's is the save it was made of, under its number)
      if (first && b.uid != b.copy && (others || s.id[b.slot] == was.card[0].id)) {
        fail("a copy has the same identity", file + " is " + std::string(s.id[b.slot]) + " too");
      }
      saved(b, first || b.card[b.slot].id.empty() ? s.id[b.slot] : b.card[b.slot].id); // (none: a GameCube's)
      b.borrowed = false; // (over the real File 4, as the player asked: it is this one now)
      b.owners[b.uid].savedRooms = roomsHeld(m) ? -1 : s.rooms;
      b.owners[b.uid].leastRooms = s.rooms;
    } else if (m.action == A_ROOM && gWorld != 5 && gWorld != 7) {
      b.owners[b.uid].savedRooms = -1; // (saved by itself)
    }
    break;
  }
  case A_CHAPTER: {
    Content k;
    k.words = c.words;
    k.chapter = s.chapter;
    k.kit = arg;
    k.kept = b.live.words;
    lived(b, k);
    b.exact = false;
    break;
  }
  case A_CHAPTER_END:
  case A_CHAPTER_LEAVE: {
    if (s.chapter && m.fault == F_UNREAD) {
      applied = false; // (its finished story is still held: it ends once that can be read)
      break;
    }
    const std::string diff =
        b.live.kept ? different(*c.words, *afterChapter(b.live).words, kNoRoom | 1u << P_PARTNER) : std::string();
    if (!diff.empty()) {
      fail("a replay's end is not the file as it was", file + ": " + diff);
    }
    if (s.chapter) {
      fail("a replay doesn't end", file);
    }
    b.lending = s.lending != 0; // (left from inside a run: the run is over with it)
    Content k;
    k.words = c.words;
    lived(b, k);
    b.exact = false;
    break;
  }
  case A_ROGUE:
    b.lending = true;
    b.exact = false;
    break;
  case A_ROGUE_LEAVE: {
    b.lending = false;
    const std::string diff = different(*c.words, *b.live.words, 1u << P_AREA | 1u << P_PARTNER |
                                                                   (word16(*b.live.words, P_ROOM, 0) ? 0 : kNoRoom)); // (never in a room yet)
    if (!diff.empty()) {
      fail("after a run the file is not as it was", file + ": " + diff);
    }
    if (s.chapter != b.live.chapter && !waited) {
      fail("a replay ends by itself", file + ", after a run");
    }
    Content k = b.live;
    k.words = c.words;
    lived(b, k);
    break;
  }
  case A_COPY: {
    const Place from = b.card[arg / 4];
    Place& to = b.card[arg % 4];
    const int u = newOwner(b, from.uid);
    b.owners[u].since = {from.c};
    if (m.fault == F_NONE && !b.trips) {
      b.owners[u].records = b.owners[from.uid].records; // (it starts with what that file has)
    }
    if (b.owners[u].setting != 0) {
      b.owners[u].setting = -1; // (the copy is of the save: a change since it may stay behind)
    }
    to.uid = u;
    to.c = from.c;
    to.id = s.id[arg % 4];
    bool known = to.id.empty();
    for (const Place& p : was.card) {
      known = known || (p.uid && p.id == to.id);
    }
    if (known || was.library.count(to.id)) { // (the file's it was made from, the one's it replaces, any other's)
      fail("a copy has the same identity", "File " + std::to_string(arg % 4 + 1) + " is " + to.id + " too");
    }
    libraryTake(b, to);
    b.exact = false;
    break;
  }
  case A_ERASE:
    b.card[arg] = {};
    b.exact = false;
    break;
  case A_RESTORE: {
    // (any earlier state of the file, chosen by the player: its own save, under its own identity)
    const Slot d = cardSlot(D.files, arg);
    if (d.there) {
      Place p;
      p.uid = newOwner(b, b.card[arg].uid);
      p.id = d.id;
      p.c.words = d.words;
      if (b.card[arg].uid && d.id == b.card[arg].id) {
        b.owners[p.uid].records = b.owners[b.card[arg].uid].records;
        b.copied = was.copied; // (the file itself, as it was before: its items are there once, in its bag or in the box ...)
        b.putBack = p.uid;
      } else {
        b.owners[p.uid].ever = ~0ull;
      }
      b.owners[p.uid].since = {p.c};
      p.c.chapter = 0;
      b.card[arg] = p;
      libraryTake(b, p);
    }
    if (!gRestore) {
      applied = false; // (looked at again when the states a backup holds are kept in the book)
      return done({});
    }
    break;
  }
  case A_PUT:
  case A_COOP: {
    const int to = m.action == A_COOP ? arg : arg % 4;
    const Slot d = cardSlot(D.files, to);
    b.exact = false;
    // (a save on the card that Save files hasn't, or has another one of: one kept there couldn't be, or another device
    // had it, or an older card was put back. The launcher keeps the card's, the newer of one play or a file of its own)
    for (int i = 0; i < 4; i++) {
      const Place& p = was.card[i];
      const auto f = D.files.find("U/Save files/USA/" + p.id + "/save.bin");
      if (!p.uid || p.id.empty()) {
        continue;
      }
      const bool there = f != D.files.end() && f->second->data.size() == 0x4000;
      // (another play of it, or an older state the library's is past: kept as a file of its own)
      const Slot onCard = cardSlot(n.files, i);
      bool kept = false;
      for (const auto& e : D.files) {
        if (i == to && onCard.there && e.first.compare(0, 17, "U/Save files/USA/") == 0 && e.first.ends_with("/save.bin") &&
            e.second->data.size() == 0x4000 && *words(e.second->data.data()) == *onCard.words) {
          kept = true;
          Place q = p;
          q.id = e.first.substr(17, e.first.find('/', 17) - 17);
          if (!n.files.count(e.first) && q.id != p.id && q.id != d.id) { // (d: the save put there, a copy with an id of its own)
            q.c.words = onCard.words;
            libraryTake(b, q);
          }
        }
      }
      if (there && *words(f->second->data.data()) == *p.c.words) {
        libraryTake(b, p);
      } else if (i == to && !kept) {
        fail("a save lost", "File " + std::to_string(i + 1) + "'s save was replaced, and Save files doesn't have it");
      }
    }
    if (to >= 0 && to < 4 && was.card[to].uid && was.card[to].id.empty()) { // (a GameCube's: it gets its number there)
      for (const auto& f : D.files) {
        if (f.first.compare(0, 17, "U/Save files/USA/") == 0 && f.first.ends_with("/save.bin") && !n.files.count(f.first) &&
            f.second->data.size() == 0x4000 && *words(f.second->data.data()) == *was.card[to].c.words) {
          Place p = was.card[to];
          p.id = f.first.substr(17, f.first.find('/', 17) - 17);
          libraryTake(b, p);
        }
      }
    }
    if (to >= 0 && to < 4 && was.card[to].uid && was.card[to].c.words && !was.card[to].id.empty()) {
      // (two of the card's files with one id, a save warp's: the one replaced is in Save files too, or on the card)
      bool twin = false, there = false;
      for (int k = 0; k < 4; k++) {
        const Slot c = cardSlot(D.files, k);
        twin = twin || (k != to && was.card[k].uid && was.card[k].id == was.card[to].id);
        there = there || (c.there && *c.words == *was.card[to].c.words);
      }
      for (const auto& f : D.files) {
        if (twin && f.first.compare(0, 17, "U/Save files/USA/") == 0 && f.first.ends_with("/save.bin") &&
            f.second->data.size() == 0x4000) {
          const Slot c = readSlot(f.second->data.data());
          if (c.there && *c.words == *was.card[to].c.words) {
            there = true;
            if (!n.files.count(f.first)) { // (kept there under an id of its own)
              Place p = was.card[to];
              p.id = c.id;
              libraryTake(b, p);
            }
          }
        }
      }
      if (twin && !there) {
        fail("a save lost", "File " + std::to_string(to + 1) + "'s, replaced from the launcher: not in Save files");
        break;
      }
    }
    if (!d.there) {
      fail("a save lost", "File " + std::to_string(to + 1) + " is empty after a save was put in it");
      break;
    }
    const auto l = b.library.find(d.id);
    if (m.action == A_PUT && l != b.library.end()) {
      b.card[to] = l->second;
    } else {
      // a copy: of the file with these words
      int from = 0;
      Content was1;
      for (const auto* lib : {&b.library, &b.otherLibrary}) {
        for (const auto& e : *lib) {
          if (*e.second.c.words == *d.words) {
            from = e.second.uid;
            was1 = e.second.c;
          }
        }
      }
      for (int i = 0; i < 4 && !from; i++) { // (what a cut-off write left on the card, not in the library yet)
        const Slot c0 = cardSlot(n.files, i);
        if (c0.there && *c0.words == *d.words) {
          from = was.card[i].uid;
          was1 = was.card[i].c;
          was1.words = d.words;
        }
      }
      if (const Place& host = was.card[to == 0 ? 1 : 0]; m.action == A_COOP && from && host.c.words && *host.c.words == *d.words) {
        from = host.uid; // (that file itself, whatever else has the same words: a save warp of it)
        was1 = host.c;
      }
      if (!from) {
        fail("a save from nowhere", "File " + std::to_string(to + 1) + " has a state no save had");
        break;
      }
      Place p;
      // (which file it was made from, only its words say; files with the same words can differ in their settings)
      bool setting = false;
      uint64_t ever = 0; // (and what they did since)
      std::map<std::string, uint64_t> records = b.owners[from].records; // (what all of them have)
      const auto maybe = [&](const Place& e) {
        if (e.uid && *e.c.words == *d.words) {
          setting = setting || was.owners.at(e.uid).setting != 0;
          ever |= was.owners.at(e.uid).ever;
          for (auto& r : records) {
            const auto& theirs = was.owners.at(e.uid).records;
            r.second &= theirs.count(r.first) ? theirs.at(r.first) : 0;
          }
        }
      };
      for (const auto* lib : {&was.library, &was.otherLibrary}) {
        for (const auto& e : *lib) {
          maybe(e.second);
        }
      }
      for (const Place& e : was.card) {
        maybe(e);
      }
      p.uid = newOwner(b, from);
      b.owners[p.uid].ever |= ever;
      if (m.action == A_PUT && m.fault == F_NONE && !b.trips) {
        b.owners[p.uid].records = records;
      }
      if (setting) {
        b.owners[p.uid].setting = -1;
      }
      p.id = d.id;
      p.c = was1;
      b.owners[p.uid].since = {p.c};
      b.card[to] = p;
      libraryTake(b, p);
    }
    break;
  }
  case A_PRACTICE:
    b.exact = false;
    break;
  case A_BACKUP_ALL:
    b.backup.made = true;
    std::copy(b.card, b.card + 4, b.backup.card);
    b.backup.library = b.library;
    break;
  case A_RESTORE_ALL:
    // (the four files as they were then, each still itself: its records beside the card, which no backup has, stay its own)
    std::copy(b.backup.card, b.backup.card + 4, b.card);
    for (const auto& l : b.backup.library) { // (one played on since keeps its newer save)
      if (!b.library.count(l.first)) {
        b.library[l.first] = l.second;
      }
    }
    for (const Place& p : b.card) {
      if (p.uid) {
        b.owners[p.uid].since = {p.c};
        b.owners[p.uid].setting = -1;
        b.owners[p.uid].savedRooms = -1;
        b.owners[p.uid].leastRooms = 0;
      }
    }
    b.exact = false;
    b.copy = 0;
    b.copyId.clear();
    break;
  case A_FILL:
  case A_SHARE:
    b.exact = false;
    if (b.state == 2) {
      b.live.words = c.words;
      lived(b, b.live);
    }
    break;
  case A_GIVE:
    b.least[arg - 0x80]++;
    b.most[arg - 0x80]++;
    b.live.words = c.words;
    lived(b, b.live);
    b.exact = false;
    break;
  case A_RACE:
    // (its game isn't the player's: nothing of his is another than it was)
    for (const auto& f : D.files) {
      const auto had = n.files.find(f.first);
      // (crashsafe_G8ME01.txt: why no snapshot is made in this run, written anew by each. Held by another program as it is
      // written, its .tmp is left there: the next one's place. The shared storage: what a full disk kept from being written
      // before is, once there is room, whatever is played then)
      if (f.first.rfind("U/replays/", 0) != 0 && f.first != "U/crashsafe_G8ME01.txt" && !(b.faulty && f.first == "U/shared_storage_us.txt") &&
          f.first != "U/crashsafe_G8ME01.txt.tmp" && (had == n.files.end() || had->second->data != f.second->data)) {
        fail("a replay's or a race's game goes over the player's", f.first + (had == n.files.end() ? " is new" : " has changed"));
        break;
      }
    }
    for (const auto& f : n.files) {
      // (its own folder: what a race cut off left there, the next one clears)
      if (f.first.rfind("U/replays/play/", 0) != 0 && f.first != "U/crashsafe_G8ME01.txt.tmp" && !D.files.count(f.first)) {
        fail("a replay's or a race's game goes over the player's", f.first + " is gone");
        break;
      }
    }
    break;
  case A_DAY:
  case A_CONSOLE:
    if (m.action == A_DAY) {
      b.day = b.dayLive = arg != 0;
    } else {
      b.console = arg != 0;
    }
    if (!arg && live && b.state == 2 && b.owners[b.uid].setting >= 0 && !s.locked && !b.dayLive &&
        s.setting != b.owners[b.uid].setting) {
      fail("another file's settings", file + ", back from " + (m.action == A_DAY ? "the daily seed" : "Console-accurate mode") +
                                          ": Difficulty " + std::to_string(s.setting) + ", this file's is " +
                                          std::to_string(b.owners[b.uid].setting));
    }
    break;
  case A_PER_FILE:
    if (arg && b.state == 2 && !b.dayLive) {
      b.owners[b.uid].setting = s.locked ? -1 : s.setting; // (its own from here on)
    }
    break;
  case A_QUIT:
  case A_RESTART:
  case A_LOST:
  case A_RESTART_KEEP:
  case A_BACKGROUND:
    if (was.state == 2) {
      // (the opening, Mario's own house, is no place to come back to: Continue is the last save then)
      // (nor a chapter's title card, nor the title's scene, dmo_00: a new game here has its name still, after A_OPENING,
      // until its first real room)
      const uint8_t* room = b.live.words->data() + partAt(P_ROOM);
      b.quit = b.uid;
      b.exact = !was.lending && !was.tainted && memcmp(room, "aaa", 3) != 0 && memcmp(room, "sys", 3) != 0 &&
                memcmp(room, "dmo", 3) != 0;
      if (b.exact) {
        b.owners[b.uid].since.push_back(b.live);
      }
    }
    if (m.action == A_LOST && b.exact && m.fault == F_NONE && !D.files.count("U/sc_next_start")) {
      fail("the graphics stopped, and his place isn't kept", "the program starts again without it");
    }
    break;
  }
  // (an autosave on the way, at any room change: the card then has the file as it is now)
  if (b.state == 2 && !b.lending && !b.borrowed && b.live.words) {
    const Slot d = cardSlot(D.files, b.slot), old = cardSlot(n.files, b.slot);
    const auto kept = [&](const Files& f) {
      const auto at = f.find("U/Save files/USA/" + d.id + "/save.bin");
      return at == f.end() ? nullptr : at->second.get();
    };
    // (or it had these words already, after one that failed: the library's copy tells)
    if (d.there && different(*d.words, *b.live.words, kNoRoom).empty() &&
        (!old.there || *old.words != *d.words || kept(D.files) != kept(n.files))) {
      const Content now = b.live; // (saved in a room he only passed through, maybe)
      b.live.words = d.words;
      // (a new game whose first save failed: this one is its first)
      saved(b, b.card[b.slot].uid == b.uid ? b.card[b.slot].id : d.id);
      lived(b, now);
    } else if (D.logging && d.there) {
      printf("(card against play: %s)\n", different(*d.words, *b.live.words).c_str());
    }
  }
  if (m.action == A_LOAD || m.action == A_NEW || m.action == A_CONTINUE || m.action == A_SNAPSHOT || m.action == A_WARP) {
    b.dayLive = b.dayLive && !b.perFile; // (the file's own are, or the day's are the new file's)
  }
  if (!b.perFile && b.state == 2) {
    b.owners[b.uid].older = b.owners[b.uid].older && m.action != A_SAVE && m.action != A_ROOM; // (nor that release's)
    b.owners[b.uid].setting = -1; // (saved so, its save has none)
  }
  if (const unsigned plain = 1u << A_START | 1u << A_LOAD | 1u << A_TITLE | 1u << A_OPENING | 1u << A_PLAY | 1u << A_SAVE |
                             1u << A_ROOM | 1u << A_QUIT | 1u << A_SET | 1u << A_STORE | 1u << A_TAKE | 1u << A_WAIT;
      m.action > 31 || !(plain >> m.action & 1)) {
    for (auto& o : b.owners) { // (its save may be another now)
      o.second.savedRooms = -1;
      o.second.leastRooms = 0;
    }
  }
  if (b.putBack && b.state == 2) {
    b.copied = b.copied || b.uid != b.putBack; // (... but for what another file took out of there first)
    b.putBack = 0;
  }
  if (m.action == A_CHAPTER_END && was.began) {
    b.clears++;
  }
  b.began = m.action == A_CHAPTER ||
            (was.began && (m.action == A_PLAY || m.action == A_SAVE || m.action == A_ROOM || m.action == A_SET || m.action == A_WAIT));
  if (asked.fault != F_NONE && asked.fault != F_UNREAD && asked.fault != F_STAYS && asked.fault != F_BRIEF) {
    b.clears = std::min(b.clears, clearsOn(D.files)); // (never written, perhaps)
  } else if ((m.action == A_WAIT || m.action == A_QUIT) && m.fault == F_NONE && clearsOn(D.files) < b.clears) {
    fail("a chapter's record lost", std::to_string(clearsOn(D.files)) + " played to their end by the record, it was " + std::to_string(b.clears));
  }
  if (live && s.seq == 2 && b.state == 2 && b.uid) {
    b.boxWaits = m.fault == F_UNREAD && D.hit && D.held.rfind("U/shared_storage", 0) == 0;
    Owner& o = b.owners[b.uid];
    if (m.action == A_LOAD) { // (its save's own rooms, those of a play left unsaved are gone: waited for when their list is held)
      o.roomsWait = roomsHeld(m) && D.held.rfind("U/AreaMaps/", 0) == 0;
    } else {
      o.roomsWait = roomsHeld(m) || (held && m.action == A_CONTINUE) || (o.roomsWait && m.action != A_SAVE && m.action != A_CONTINUE);
    }
    o.rooms = o.roomsWait ? std::max(s.rooms, m.action == A_LOAD ? o.savedRooms : o.rooms) : s.rooms;
    if (m.action == A_NEW && was.old != 1) {
      o.mostRooms = 0;
    }
    o.mostRooms = o.mostRooms < 0 ? -1 : std::max(o.mostRooms, s.rooms);
    if (!b.dayLive && !s.locked) {
      o.settings |= 1u << (s.setting & 31);
    }
  }
  if ((arg == 3 && (m.action == A_ERASE || m.action == A_NEW || m.action == A_COOP)) ||
      (arg % 4 == 3 && (m.action == A_COPY || m.action == A_PUT))) {
    // (File 4 is another's now: Continue's went with the one before. Not the other device's, which plays on as a copy)
    if (textOf(out.otherFiles, "U/resume_G8ME01.txt").find("\ncopy=1") == std::string::npos) {
      b.copy = 0;
    }
  }
  if (m.action == A_LOAD || m.action == A_NEW) {
    b.tainted = false;
  }
  if (b.counted && ((m.action == A_NEW && was.card[arg & 3].uid) || m.action == A_ERASE || m.action == A_PUT || m.action == A_COOP)) {
    b.copied = true; // (a file went from the card, another came: its bag with it)
  }
  for (int k = 0; k < 2; k++) {
    const std::string at = "U/crashsafe_G8ME01_" + std::to_string(k + 1) + ".gci";
    const auto had = n.files.find(at);
    if (D.files.count(at) && (had == n.files.end() || had->second != D.files.at(at))) {
      b.snapOf[k] = b.uid ? b.uid : was.uid;
    }
  }
  int kept[2] = {}; // (the card, and Continue's save)
  for (auto f = D.files.lower_bound("U/Kept saves/"); f != D.files.end() && f->first.rfind("U/Kept saves/", 0) == 0; ++f) {
    if (!n.files.count(f->first) && ++kept[f->first.find(" (Continue)") != std::string::npos] > 1) {
      fail("one card kept again and again", f->first);
    }
  }
  if (live && (s.rule & 2)) {
    fail("another game's speed", file + ": the game runs at the 50 Hz its save had");
  }
  if ((m.action == A_CONTINUE || (m.action == A_SNAPSHOT && s.seq == 2)) && s.borrows && !s.told && live &&
      textOf(n.files, m.action == A_CONTINUE ? "U/resume_G8ME01.txt" : "U/crashsafe_G8ME01_" + std::to_string((arg & 1) + 1) + ".txt")
              .find("\ncopy=1") == std::string::npos) {
    fail("a play that isn't saved by itself, and he isn't told", file); // (no warp he asked for)
  }
  if (b.state == 2 && b.slot == 3) {
    b.warps4 = b.uid == b.copy && b.card[3].uid && b.card[3].uid != b.copy;
  }
  if (was.old == 1) {
    if (j.rule != "a load is not the save") {
      j = {};
    }
    gSoft.clear();
    adoptDisk(b, D.files, live ? &c : nullptr, &s);
  } else if (m.fault != F_NONE) {
    Book cut;
    const Judge k = cutCheck(cut, was, b, D.files, m);
    if (!j.ok()) {
      return done(j);
    }
    if (!k.ok()) {
      return done({m.fault == F_FULL ? "a full disk broke a file" : "a file held by another program broke a save", k.detail});
    }
    cut.state = b.state;
    cut.uid = b.uid;
    cut.slot = b.slot;
    cut.live = b.live;
    cut.lending = b.lending;
    cut.borrowed = b.borrowed;
    cut.copy = b.copy;
    cut.copyId = b.copyId;
    cut.warps4 = b.warps4;
    cut.tainted = b.tainted;
    cut.state4 = b.state4;
    cut.marks = b.marks;
    cut.scenesDue = b.scenesDue;
    cut.day = b.day;
    cut.dayLive = b.dayLive;
    cut.console = b.console;
    cut.boxWaits = b.boxWaits;
    cut.began = b.began;
    cut.putBack = b.putBack;
    cut.runTold = b.runTold;
    cut.chapterWaits = b.chapterWaits;
    cut.clears = b.clears;
    std::copy(b.snapOf, b.snapOf + 2, cut.snapOf);
    if (b.uid && cut.owners.count(b.uid)) {
      cut.owners[b.uid].begun = b.owners[b.uid].begun;
    }
    if (roomsHeld(m) && b.uid && cut.owners.count(b.uid)) {
      cut.owners[b.uid].roomsWait = b.owners[b.uid].roomsWait;
      cut.owners[b.uid].rooms = b.owners[b.uid].rooms;
    }
    if (m.fault == F_FULL || m.fault == F_LOCK || m.fault == F_UNREAD) {
      cut.faulty = cut.faulty || !cut.loose; // (from here on not whether a file's records have another's in them)
      cut.loose = true;
    }
    b = cut;
    if (m.fault == F_UNREAD && b.state == 2 && b.uid && !b.lending) {
      besideIts(b, D.files);
    }
  } else {
    if (j.ok()) {
      j = diskCheck(b, was, D.files);
    }
    if (j.ok() && b.trips) {
      // (a device meeting the save file takes its saves into Save files, whenever it does)
      for (const Place& p : b.card) {
        if (p.uid && !b.library.count(p.id) && D.files.count("U/Save files/USA/" + p.id + "/save.bin")) {
          libraryTake(b, p);
        }
      }
    }
    if (j.ok() && m.action != A_UNNAMED) {
      j = playsKept(b, was, n.files, D.files,
                    !b.old && m.action != A_PUT && m.action != A_COOP && m.action != A_ADD && m.action != A_BRANCH &&
                        m.action != A_RESTORE && m.action != A_RESTORE_ALL); // (those: looked at above, or put there by the player)
    }
    if (j.ok() && !b.old && !was.staysFor && (m.action == A_LOAD || m.action == A_CONTINUE)) {
      j = leftCheck(D.files);
    }
    if (j.ok()) {
      j = libraryCheck(b, D.files);
    }
    if (j.ok() && b.state == 2 && !b.lending) {
      j = recordsCheck(b, D.files, m.action == A_NEW);
    }
    for (const Place& p : b.card) {
      for (int item = 0x80; item < 0x82 && gShared && m.action == A_SNAPSHOT && b.live.words && p.uid && p.uid != b.uid; item++) {
        // (this file went back to before it stored that item, which another file has taken out since: both have it)
        b.copied = b.copied || (countItem(*b.live.words, P_BAG, 20, item) && countItem(*p.c.words, P_BAG, 20, item));
      }
    }
    if (j.ok()) {
      j = itemsCheck(b);
    }
    if (j.ok()) {
      j = asideCheck(b, n.files, D.files);
    }
  }
  if (b.old != 1) {
    // (a scene seen is written at once, or once a second until it is, and as the game is closed)
    if (m.fault == F_NONE && (m.action == A_SCENE || m.action == A_WAIT || m.action == A_QUIT)) {
      b.scenes |= b.scenesDue;
      b.scenesDue = 0;
    }
    if (const uint64_t gone = b.scenes & ~scenesOn(D.files); gone && j.ok()) {
      j = {"a scene seen is forgotten", "it can't be skipped on another file"};
    }
  }
  if (s.pay == 1 && (was.pay != 1 || m.action == A_PLAY)) {
    b.payUid = b.uid;
  }
  b.pay = s.pay;
  if (m.action == A_QUIT || m.action == A_RESTART || m.action == A_RESTART_KEEP || m.action == A_LOST || m.action == A_BACKGROUND || m.action == A_RACE) {
    toLauncher(out);
  }
  take(out.memory);
  return done(j);
}

// --- the search ---
struct Find {
  std::vector<Move> order;
  std::vector<std::string> said;
  Judge judge;
};
static std::map<std::string, Find> gFinds;
static std::unordered_map<uint64_t, int> gSeen; // state -> the moves that were left when it was looked at
static long long gSteps, gStates, gSkipped, gCuts;
static std::vector<Move> gPath;
static int gShard = 0, gShards = 1;
static double gLimit = 1e9;
// (where the time goes: the game's own steps, by action)
double gByAction[64];
int gCount[64];
static std::chrono::steady_clock::time_point gStart;
static double elapsed() { return std::chrono::duration<double>(std::chrono::steady_clock::now() - gStart).count(); }

static std::string keyOf(const Judge& j, const std::vector<Move>& path) {
  std::string k = j.rule;
  char t[32];
  snprintf(t, sizeof(t), "|%d", path.back().action);
  k += t;
  // (which of the special things came before: the same rule by another way is another find)
  std::set<int> special;
  for (const Move& m : path) {
    if (m.fault != F_NONE) {
      special.insert(1000 + m.fault * 100 + m.action);
    } else if (m.action >= A_CHAPTER || m.action == A_OPENING || m.action == A_CONTINUE || m.action == A_ROOM ||
               m.action == A_NEW) {
      if (m.action != A_WAIT) {
        special.insert(m.action);
      }
    }
  }
  for (int a : special) {
    snprintf(t, sizeof(t), ",%d", a);
    k += t;
  }
  return k;
}
static bool covered(const Judge& j, const std::vector<Move>& path) {
  // a find whose whole order is inside this one, for the same rule: nothing new
  for (const auto& f : gFinds) {
    if (f.second.judge.rule != j.rule) {
      continue;
    }
    size_t i = 0;
    for (const Move& m : path) {
      if (i < f.second.order.size() && f.second.order[i].action == m.action) {
        i++;
      }
    }
    if (i == f.second.order.size()) {
      return true;
    }
  }
  return false;
}
static void found(const Judge& j) {
  if (covered(j, gPath)) {
    return;
  }
  const std::string key = keyOf(j, gPath);
  if (gFinds.count(key)) {
    return;
  }
  gFinds[key] = {gPath, gSaid, j};
  if (!gQuiet) {
    printf("\nFOUND: %s\n", j.rule.c_str());
    for (size_t i = 0; i < gSaid.size(); i++) {
      printf("  %zu. %s\n", i + 1, gSaid[i].c_str());
    }
    printf("  -> %s\n     (--world %d --order ", j.detail.c_str(), gWorld);
    for (size_t i = 0; i < gPath.size(); i++) {
      const Move& m = gPath[i];
      printf("%s%d:%d", i ? "," : "", m.action, m.arg);
      if (m.fault != F_NONE) {
        printf(":%d:%d", static_cast<int>(m.fault), m.at);
      }
    }
    printf(")\n");
    fflush(stdout);
  }
}
static bool writes(int action) {
  return action != A_START && action != A_TITLE && action != A_OPENING && action != A_STATE &&
         (action < A_COUNT || action == A_DAY || action == A_CONSOLE || action == A_RACE || action == A_PER_FILE);
}

static void search(const Node& n, int left, bool faults) {
  if (left <= 0 || elapsed() > gLimit) {
    return;
  }
  int k = 0;
  for (const Move& m : movesOf(n)) {
    if (static_cast<int>(gPath.size()) == 2 && k++ % gShards != gShard && gShards > 1) {
      continue;
    }
    Book whole;
    std::vector<Cut> cuts;
    std::vector<std::string> cutNames, readNames;
    auto one = [&](const Move& move, bool more) -> int {
      // (one node a level, used again: its memory is large)
      static std::vector<std::unique_ptr<Node>> sPool;
      while (sPool.size() <= gPath.size()) {
        sPool.push_back(std::make_unique<Node>());
      }
      Node* const next = sPool[gPath.size()].get();
      bool applied;
      int ops;
      D.tracing = more && writes(move.action);
      D.trace.clear();
      const Judge j = step(n, move, *next, applied, ops, &whole);
      D.tracing = false;
      cuts.swap(D.trace);
      cutNames = D.opNames;
      readNames = D.openNames;
      gSteps++;
      if (move.fault == F_NONE) {
        whole = next->book;
      }
      if (!applied) {
        return -1;
      }
      gPath.push_back(move);
      gSaid.push_back(words(move, D.opNames));
      for (const Judge& soft : std::vector<Judge>(gSoft)) {
        found(soft);
      }
      if (!j.ok()) {
        found(j);
      } else if (left > 1) {
        give(next->memory);
        uint64_t h = memoryHash();
        for (const auto& f : next->files) {
          h = mix(hashOf(f.first, h), f.second->hash + static_cast<uint64_t>(f.second->synced));
        }
        h = mix(h, hashBook(next->book));
        h = mix(h, more);
        int& had = gSeen[h];
        if (had >= left) {
          gSkipped++;
        } else {
          had = left;
          gStates++;
          search(*next, left - 1, more);
        }
      }
      gPath.pop_back();
      gSaid.pop_back();
      return ops;
    };
    const int ops = one(m, faults);
    if (!faults || ops <= 0 || !writes(m.action) || n.book.old == 1) {
      continue;
    }
    // cut off before each change, half way through each write, and with the power: the program is gone, so the disk
    // as the whole move had it there is all there is
    const std::vector<Cut> each = std::move(cuts);
    const std::vector<std::string> names = cutNames, read = readNames;
    static std::vector<std::unique_ptr<Node>> sCut;
    while (sCut.size() <= gPath.size()) {
      sCut.push_back(std::make_unique<Node>());
    }
    for (size_t i = 0; i < each.size(); i++) {
      for (const Fault f : {F_KILL, F_TORN, F_POWER}) {
        if (f == F_TORN && !each[i].half) {
          continue;
        }
        Node& c = *sCut[gPath.size()];
        c.files = each[i].before;
        if (f == F_TORN) {
          c.files[each[i].path] = each[i].half;
        } else if (f == F_POWER) {
          powerGoes(c.files, n.depth + 1);
        }
        const Move cut{m.action, m.arg, f, static_cast<int>(i)};
        c.otherFiles = n.otherFiles;
        c.depth = n.depth + 1;
        c.clock = n.clock + 600000;
        const Judge j = cutCheck(c.book, n.book, whole, c.files, cut);
        gSteps++;
        gCuts++;
        if (j.ok() && left <= 1) {
          continue;
        }
        gPath.push_back(cut);
        gSaid.push_back(words(cut, names));
        if (!j.ok()) {
          found(j);
        } else {
          c.book.state = -1;
          c.book.uid = 0;
          c.book.slot = -1;
          c.book.lending = false;
          c.book.borrowed = c.book.tainted = false;
          c.book.state4 = {};
          c.book.live = {};
          uint64_t h = mix(77, hashBook(c.book));
          for (const auto& x : c.files) {
            if (x.first.size() < 4 || x.first.compare(x.first.size() - 4, 4, ".tmp") != 0) {
              h = mix(hashOf(x.first, h), x.second->hash);
            }
          }
          int& had = gSeen[h];
          if (had >= left) {
            gSkipped++;
          } else {
            had = left;
            gStates++;
            D.files = c.files;
            D.now = c.clock;
            D.move = c.depth;
            toLauncher(c);
            c.files = D.files;
            take(c.memory);
            search(c, left - 1, false);
          }
        }
        gPath.pop_back();
        gSaid.pop_back();
      }
    }
    // a full disk from each file on, and each file held by another program (Windows)
    std::set<std::string> files;
    for (size_t i = 0; i < each.size(); i++) {
      if (files.insert(each[i].path).second) {
        one({m.action, m.arg, F_FULL, static_cast<int>(i)}, false);
        one({m.action, m.arg, F_LOCK, static_cast<int>(i)}, false);
      }
    }
    // each file read there and not to be opened now (but a save itself, which the game says it can't open, and
    // Continue's own two: they are asked for once, and waited for a little)
    for (size_t i = 0; i < read.size(); i++) {
      if (read[i] != kCard && read[i] != "U/warp.gci" && read[i].rfind("U/resume_", 0) != 0) {
        one({m.action, m.arg, F_UNREAD, static_cast<int>(i)}, false);
      }
    }
    // the program ended on a full disk, as a file's records go by renames alone
    if (m.action == A_NEW || m.action == A_COPY || m.action == A_ERASE) {
      for (int i = 0; one({m.action, m.arg, F_FULL_KILL, i}, false) >= 0; i++) {
      }
    }
  }
}

// a step as the search takes it: a cut-off one after its uncut self (whose book it is held against)
static Judge stepAny(const Node& n, Move& m, Node& out, bool& applied, int& ops) {
  Book whole;
  if (m.fault != F_NONE) {
    step(n, {m.action, m.arg}, out, applied, ops);
    if (!applied) {
      return {};
    }
    whole = out.book;
    if (m.fault == F_FULL_KILL && !m.on.empty()) {
      step(n, {m.action, m.arg, F_FULL, 0}, out, applied, ops); // (its changes are others)
    }
    const std::vector<std::string>& changes = m.fault == F_UNREAD || m.fault == F_BRIEF || m.fault == F_STAYS ? D.openNames : D.opNames;
    for (size_t i = 0; !m.on.empty(); i++) {
      if (i == changes.size()) {
        applied = false;
        gSoft.clear();
        return {"no such change", "nothing is written to a file with \"" + m.on + "\" in its name"};
      }
      const std::string &op = changes[i], end = m.on.back() == '$' ? m.on.substr(0, m.on.size() - 1) : std::string();
      if (end.empty() ? op.find(m.on) != std::string::npos
                      : op.size() >= end.size() && op.compare(op.size() - end.size(), end.size(), end) == 0) {
        m.at = static_cast<int>(i);
        m.on.clear();
      }
    }
  }
  return step(n, m, out, applied, ops, &whole);
}
// an order played from the start, moves that can't be done left out: whether it breaks that rule, and where
static bool breaks(const Node& from, std::vector<Move>& order, const std::string& rule, Judge& what,
                   std::vector<std::string>& said) {
  static Node a, b;
  a = from;
  said.clear();
  std::vector<Move> done;
  for (Move& m : order) {
    bool can = false;
    for (const Move& k : movesOf(a)) {
      can = can || (k.action == m.action && k.arg == m.arg);
    }
    bool applied = false;
    int ops;
    if (!can) {
      continue;
    }
    const Judge j = stepAny(a, m, b, applied, ops);
    if (!applied) {
      continue;
    }
    done.push_back(m);
    said.push_back(words(m, D.opNames));
    for (const Judge& k : gSoft) {
      if (k.rule == rule) {
        what = k;
        order = done;
        return true;
      }
    }
    if (!j.ok()) {
      what = j;
      order = done;
      return j.rule == rule;
    }
    std::swap(a, b);
  }
  return false;
}
static void shortened(const Node& start, std::vector<Move> order, const std::string& rule) {
  gPath = order;
  if (covered({rule, ""}, order)) {
    return;
  }
  Judge what;
  std::vector<std::string> said;
  std::vector<Move> best = order;
  if (!breaks(start, best, rule, what, said)) {
    printf("savecheck: %s: not found again when played again (a fault of the checker's)\n", rule.c_str());
    return;
  }
  for (bool again = true; again;) {
    again = false;
    for (size_t i = 0; i < best.size() && best.size() > 1; i++) {
      std::vector<Move> less = best;
      less.erase(less.begin() + static_cast<long long>(i));
      Judge w;
      std::vector<std::string> t;
      if (breaks(start, less, rule, w, t) && less.size() < best.size()) {
        best = less;
        what = w;
        said = t;
        again = true;
        i--;
      }
    }
  }
  gPath = best;
  gSaid = said;
  found(what);
}
static uint64_t gDice;
static int dice(int n) {
  gDice = gDice * 6364136223846793005ull + 1442695040888963407ull;
  return static_cast<int>((gDice >> 33) % static_cast<uint64_t>(n));
}
static void atRandom(const Node& start, double seconds, int length, bool faults) {
  const double end = elapsed() + seconds;
  long long orders = 0;
  static Node a, b;
  while (elapsed() < end) {
    a = start;
    orders++;
    std::vector<Move> order;
    const int n = 6 + dice(length - 5);
    bool cut = false;
    for (int i = 0; i < n; i++) {
      const std::vector<Move> can = movesOf(a);
      Move m = can[static_cast<size_t>(dice(static_cast<int>(can.size())))];
      bool applied = false;
      int ops;
      Judge j = step(a, m, b, applied, ops);
      gSteps++;
      if (!applied) {
        continue;
      }
      if (faults && !cut && a.book.old != 1 && ops > 0 && writes(m.action) && dice(6) == 0) {
        const Book whole = b.book;
        Move f{m.action, m.arg, static_cast<Fault>(F_KILL + dice(6)), dice(ops)};
        const Judge k = step(a, f, b, applied, ops, &whole);
        if (applied) {
          m = f;
          j = k;
          cut = true;
        } else {
          j = step(a, m, b, applied, ops);
        }
      }
      order.push_back(m);
      const std::vector<Judge> soft = gSoft;
      const std::vector<Move> played = order;
      if (!soft.empty() || !j.ok()) {
        for (const Judge& k : soft) {
          shortened(start, played, k.rule);
        }
        if (!j.ok()) {
          shortened(start, played, j.rule);
          break;
        }
        // (the finds were played again: this step's own state once more)
        Book whole;
        step(a, {m.action, m.arg}, b, applied, ops);
        whole = b.book;
        if (m.fault != F_NONE) {
          step(a, m, b, applied, ops, &whole);
        }
      }
      std::swap(a, b);
    }
  }
  printf("orders of 6 to %d at random: %lld, %lld steps in all, %zu finds, %.1f s\n", length, orders, gSteps, gFinds.size(),
         elapsed());
}

// a real user folder read into the disk, and the disk written out as one (--disk, --dump: held against the real game)
static void diskFrom(const std::filesystem::path& dir) {
  for (const auto& e : std::filesystem::recursive_directory_iterator(dir)) {
    if (e.is_regular_file()) {
      std::ifstream f(e.path(), std::ios::binary);
      const std::string data((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
      putBlob("U/" + std::filesystem::relative(e.path(), dir).generic_string(), data.data(), data.size(), 1);
    }
  }
}
static void diskTo(const Files& files, const std::filesystem::path& dir) {
  for (const auto& f : files) {
    if (f.first.compare(0, 2, "U/") != 0) {
      continue;
    }
    const std::filesystem::path to = dir / f.first.substr(2);
    std::filesystem::create_directories(to.parent_path());
    std::ofstream out(to, std::ios::binary);
    out.write(reinterpret_cast<const char*>(f.second->data.data()), static_cast<std::streamsize>(f.second->data.size()));
  }
}
static std::string gDisk;
static bool setUp(Node& n, const std::vector<Move>& moves, const char* settings) {
  D.files.clear();
  if (settings[0] != '\0') {
    putBlob("U/settings.txt", settings, strlen(settings), 1);
  }
  if (!gDisk.empty()) {
    diskFrom(gDisk);
  }
  n.files = D.files;
  n.clock = 1000000;
  n.book = Book();
  toLauncher(n);
  n.files = D.files;
  if (!gDisk.empty()) {
    adoptDisk(n.book, D.files, nullptr, nullptr);
    itemsLeft(n.book, D.files);
  }
  take(n.memory);
  for (const Move& m : moves) {
    Node next;
    bool applied;
    int ops;
    const Judge j = step(n, m, next, applied, ops);
    if (!applied || !j.ok()) {
      printf("savecheck: the start itself breaks at \"%s\": %s: %s\n", words(m, D.opNames).c_str(),
             applied ? j.rule.c_str() : "can't be done", j.detail.c_str());
      if (applied) {
        gPath = {m};
        gSaid = {words(m, D.opNames)};
        found(j);
      }
      return false;
    }
    n = std::move(next);
  }
  return true;
}

// two user folders' files as a player would see them: the card's four slots, the library's saves; what differs
static int compared(const std::string& a, const std::string& b) {
  Files one, two;
  D.files.clear();
  diskFrom(a);
  one = D.files;
  D.files.clear();
  diskFrom(b);
  two = D.files;
  int bad = 0;
  for (int i = 0; i < 4; i++) {
    const Slot x = cardSlot(one, i), y = cardSlot(two, i);
    std::string diff = x.there != y.there ? (x.there ? "only in the first" : "only in the second")
                       : x.there          ? different(*x.words, *y.words)
                                          : "";
    if (diff.empty() && x.id != y.id) {
      diff = "id " + x.id + ", and " + y.id;
    }
    printf("File %d: %s\n", i + 1, !diff.empty() ? diff.c_str() : x.there ? "the same" : "empty in both");
    bad += !diff.empty();
  }
  return bad;
}

// "action:arg,...,action:arg:*[faults],...": one order with that move cut off, refused or held at every change of it (each
// fault by its number, all of them with none named), and what comes after it held to the book each time
static int everyFault(const Node& start, const std::string& order) {
  std::vector<Move> moves;
  size_t star = std::string::npos;
  std::string faults;
  for (const char* p = order.c_str(); *p;) {
    Move m{0, 0};
    int f = 0, at = 0;
    const std::string one(p, strcspn(p, ","));
    if (const size_t s = one.find(":*"); s != std::string::npos) {
      star = moves.size();
      faults = one.size() > s + 2 ? one.substr(s + 2) : "123456";
      sscanf(one.c_str(), "%d:%d", &m.action, &m.arg);
    } else {
      sscanf(one.c_str(), "%d:%d:%d:%d", &m.action, &m.arg, &f, &at);
      m.fault = static_cast<Fault>(f);
      m.at = at;
      if (const size_t name = one.find('@'); name != std::string::npos) { // (as --order's)
        m.on = one.substr(name + 1);
      }
    }
    moves.push_back(m);
    p += one.size();
    p += *p == ',';
  }
  if (star == std::string::npos) {
    return 2;
  }
  static Node before, a, b;
  before = start;
  bool applied;
  int ops, played = 0, bad = 0;
  for (size_t i = 0; i < star; i++) {
    const Judge j = stepAny(before, moves[i], a, applied, ops);
    if (!applied || !j.ok()) {
      printf("%s: %s\n", words(moves[i], D.opNames).c_str(), applied ? j.rule.c_str() : "can't");
      return 2;
    }
    std::swap(before, a);
  }
  std::map<std::string, std::pair<int, std::string>> kinds;
  for (const char f : faults) {
    for (int at = 0, misses = 0; misses < 3 && at < 1000; at++) {
      Move m = moves[star];
      m.fault = static_cast<Fault>(f - '0');
      m.at = at;
      std::string wrong;
      std::string where;
      static Node n, next;
      Judge j = stepAny(before, m, n, applied, ops);
      if (!applied) {
        misses++;
        continue;
      }
      misses = 0;
      played++;
      where = words(m, D.opNames);
      if (!j.ok()) {
        wrong = j.rule;
      }
      for (const Judge& k : gSoft) {
        wrong = k.rule + ": " + k.detail;
      }
      // (a move that can't be done after it, Continue with nothing to come back to, is left out)
      for (size_t i = star + 1; i < moves.size() && wrong.empty(); i++) {
        j = stepAny(n, moves[i], next, applied, ops);
        if (!applied) {
          continue;
        }
        if (!j.ok()) {
          wrong = j.rule + ": " + j.detail.substr(0, 90);
        }
        for (const Judge& k : gSoft) {
          wrong = k.rule + ": " + k.detail;
        }
        std::swap(n, next);
      }
      if (!wrong.empty()) {
        bad++;
        auto& k = kinds[std::string(1, f) + " " + wrong];
        if (k.first++ < 12) {
          k.second += (k.second.empty() ? "" : ",") + std::to_string(at);
        }
      }
    }
  }
  printf("%d ways played, %d go wrong\n", played, bad);
  for (const auto& k : kinds) {
    printf("  fault %s (%d: at %s)\n", k.first.c_str(), k.second.first, k.second.second.c_str());
  }
  return bad ? 1 : 0;
}

int main(int argc, char** argv) {
  const char* dll = "sc_game.dll";
  const char* old = "";
  int depth = 4, world = 1, faults = 0, length = 24;
  double seconds = 0;
  unsigned long long seed = 0;
  std::string order, disk, dump;
  for (int i = 1; i < argc; i++) {
    const std::string a = argv[i];
    const char* v = i + 1 < argc ? argv[i + 1] : "";
    if (a == "--dll") { dll = v; i++; }
    else if (a == "--depth") { depth = atoi(v); i++; }
    else if (a == "--old") { old = v; i++; }
    else if (a == "--devices") { gDevices = true; }
    else if (a == "--random") { seconds = atof(v); i++; }
    else if (a == "--seed") { seed = strtoull(v, nullptr, 10); i++; }
    else if (a == "--length") { length = atoi(v); i++; }
    else if (a == "--disk") { disk = v; i++; }
    else if (a == "--dump") { dump = v; i++; }
    else if (a == "--compare") { return i + 2 < argc ? compared(v, argv[i + 2]) : 2; }
    else if (a == "--notes") {
      int from = 0, to = 0;
      if (sscanf(v, "%d-%d", &from, &to) == 2) {
        gNotes.push_back({from, to});
      }
      i++;
    }
    else if (a == "--world") { world = atoi(v); i++; }
    else if (a == "--fast-display") { gFast = true; }
    else if (a == "--faults") { faults = 1; }
    else if (a == "--shard") { sscanf(v, "%d/%d", &gShard, &gShards); i++; }
    else if (a == "--limit") { gLimit = atof(v); i++; }
    else if (a == "--order") { order = v; i++; }
    else if (a == "--log") { D.logging = true; }
  }
  if ((old[0] != '\0' && !loadLibrary(old, 1)) || !loadLibrary(dll, 0)) {
    return 2;
  }
  gStart = std::chrono::steady_clock::now();
  // the starts: 0 nothing yet; 1 two files, the first finished; 2 the same with the shared storage on;
  // 3 one file of one life (Hardcore); 4 two files, the second New Game+ from the first; 5 as 1, autosave off;
  // 6 as 1, the second is File 4 (a save warp's slot); 7 as 6, autosave off
  gSecond = world == 6 || world == 7 ? 3 : 1;
  std::vector<Move> moves;
  if (world > 0) {
    moves = {{A_START, 0}, {A_NEW, 0}, {A_FINISH, 0}, {A_SAVE, 0}, {A_TITLE, 0}, {A_NEW, gSecond},
             {A_PLAY, 0}, {A_FINISH, 0}, {A_SAVE, 0}, {A_QUIT, 0}};
  }
  gShared = world == 2;
  gWorld = world;
  if (world == 3) { // one file, of one life (Hardcore)
    moves = {{A_START, 0}, {A_NEW, 0}, {A_FINISH, 0}, {A_SAVE, 0}, {A_QUIT, 0}};
  }
  Node n;
  if (!disk.empty()) {
    moves.clear();
  }
  gDisk = disk;
  if (!setUp(n, moves, worldSettings())) {
    return 1;
  }
  if (order.empty() && !dump.empty()) {
    diskTo(n.files, dump);
    return 0;
  }
  gRestore = !order.empty();
  if (order.find(":*") != std::string::npos) {
    return everyFault(n, order);
  }
  if (!order.empty()) {
    // "action:arg[:fault:at],..." one order, told step by step (at: the change's number, or @part of its file's name)
    const char* p = order.c_str();
    bool well = true;
    while (*p) {
      Move m{0, 0};
      int f = 0, at = 0;
      sscanf(p, "%d:%d:%d:%d", &m.action, &m.arg, &f, &at);
      m.fault = static_cast<Fault>(f);
      m.at = at;
      if (const size_t name = strcspn(p, "@,"); p[name] == '@') { // (the file's name, or its end, instead of the number)
        m.on.assign(p + name + 1, strcspn(p + name + 1, ","));
      }
      Node next;
      bool applied;
      int ops;
      const Judge j = stepAny(n, m, next, applied, ops);
      printf("%s%s\n", words(m, D.opNames).c_str(), applied ? "" : " (can't)");
      for (const Judge& k : gSoft) {
        printf("   -> %s: %s\n", k.rule.c_str(), k.detail.c_str());
        well = false;
      }
      printf("   -> %s %s\n", j.ok() ? "well" : j.rule.c_str(), j.detail.c_str());
      for (const std::string& o : D.opNames) {
        printf("      %s\n", o.c_str());
      }
      if (!applied || !j.ok()) {
        return 1;
      }
      n = std::move(next);
      p += strcspn(p, ",");
      p += *p == ',';
    }
    if (!dump.empty()) {
      diskTo(n.files, dump);
    }
    return well ? 0 : 1;
  }
  printf("memory %zu KB (heap %zu KB), start %.2f s\n", n.memory.data.size() / 1024, n.memory.heap / 1024, elapsed());
  for (int d = 1; d <= depth && elapsed() < gLimit; d++) {
    gPath.clear();
    gSaid.clear();
    search(n, d, faults != 0);
    printf("orders up to %d: %lld steps (%lld cut off), %lld states, %lld seen before, %zu finds, %.1f s\n", d, gSteps, gCuts, gStates,
           gSkipped, gFinds.size(), elapsed());
    fflush(stdout);
  }
  if (seconds > 0) {
    if (seed == 0) {
      seed = static_cast<unsigned long long>(std::chrono::system_clock::now().time_since_epoch().count() / 1000 % 1000000007);
    }
    printf("seed %llu\n", seed);
    gDice = seed * 2862933555777941757ull + 1;
    atRandom(n, seconds, length, faults != 0);
  }
  if (getenv("SC_TIMES") != nullptr) {
    printf("  kept %.2f s, put back %.2f s, hashed %.2f s\n", gSpent[0], gSpent[1], gSpent[2]);
    for (int i = 0; i < 64; i++) {
      if (gCount[i]) {
        printf("  %5d x %.2f ms  %s\n", gCount[i], 1000 * gByAction[i] / gCount[i], words(Move{i, 0}, {}).c_str());
      }
    }
  }
  return gFinds.empty() ? 0 : 1;
}
