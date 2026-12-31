// mods_files_test: which file the game is given for each disc path when mods replace it, through the mods' own code
// (port/mods/mods.cpp, compiled in here) from the start: mods written in a folder of the test's own; the disc and
// Aurora's table of replaced files are made up. A file the game can't use (damaged, or that can't be read at all: a zip's rotted
// entry, one that is gone) is left out and named in the log and under its mod, and the next mod's or the disc's own is
// what the game gets; the plain tables beside the models (a/ag2tg.bin, a/vivian.bin, a code mod's own) are no models, but
// an empty one is none either. A file another program holds for a moment, or whose mod's drive is away until the player
// has answered, is the mod's all the same.
//
// Then mods.txt held by another program as the mods are read: they stay as it said last, nothing goes over it, and once
// it can be read a change in between is made to the mod it was meant for. At the start, where what it says isn't known,
// the player is asked: a mod he turned off never runs without his word.
//
//   mods_files_test FOLDER   (made if missing; a run-<n> folder in it is made, and removed when all is well)
#include <thread>
#include <zlib.h>
// (each unpacking of a zip's file counted)
static int sUnpacked;
static int testInflate(z_streamp z, int flush) {
  sUnpacked++;
  return inflate(z, flush);
}
#define inflate testInflate
#ifndef MODS_CPP
#define MODS_CPP "../../port/mods/mods.cpp"
#endif
#include MODS_CPP
#undef inflate
#ifndef _WIN32
#include <sys/stat.h>
#endif
using namespace std::string_literals;

// --- what the mods' code asks of the rest of the game: nothing of it here ---

AuroraConfig aurora::g_config;
std::string portTrUsMessage(const std::string& s) { return s; }
std::string portTrJaMessage(const std::string& s) { return s; }
void portLinkedTexApply() {}
bool portGameName(const std::string&, void*&, std::string&) { return false; }
bool portCodeImportSymbol(const std::string&, PortReflSymbol*, std::string&) { return false; }
const PortReflSymbol* portCodeKnobsSymbol() { return nullptr; }
void portLuaSetMods(std::vector<PortLuaModSpec>) {}
bool portMapEditsParse(const std::string&, const std::string&, std::string&, std::vector<PortMapThing>&,
                       std::vector<std::string>&) {
  return false;
}
aurora::texture::ReplacementGroup portTexPacksGroup(const std::string&) { return {}; }
size_t hd::gxBaseSize(int, int, int) { return 0; }
uint64_t hd::hashTexels(const uint8_t*, size_t) { return 0; }
namespace aurora::texture {
std::optional<TextureSourceKey> parse_replacement_filename(std::string_view) noexcept { return std::nullopt; }
ReplacementGroup load_replacement_directory(const std::filesystem::path&, ReplacementOptions) { return {}; }
ReplacementRegistration register_virtual_replacement(std::string_view, VirtualFileSource, ReplacementOptions) {
  return {};
}
ReplacementRegistration register_replacement(ReplacementKey, RawTextureReplacement, ReplacementOptions) { return {}; }
void unregister_replacement(const ReplacementRegistration&) {}
void unregister_replacements(const ReplacementGroup&) {}
} // namespace aurora::texture
namespace port_evt {
struct Expr {};
Program::Program() = default;
Program::~Program() = default;
bool Program::add(const std::string&, const std::string&, std::string&) { return false; }
bool Program::link(const std::function<bool(const std::string&, Word&, std::string&)>&, std::vector<std::string>&) {
  return false;
}
Word* Program::find(const std::string&) { return nullptr; }
} // namespace port_evt
extern "C" {
const PortReflSymbol portReflSymbols[1] = {};
const int portReflSymbolCount = 0;
const PortReflEnum portReflEnums[1] = {};
const int portReflEnumCount = 0;
unsigned short FontGetMessageWidth(const char*) { return 0; }
const char* portTr(const char* s) { return s; }
const char* portTextLanguageDir(void) { return nullptr; }
void portApInit(const char*) {}
void portBgReplaceSynced(const char* path, const char* data, size_t n) { portfile::writeAll(path, data, n); }
void portBrothersRegister(void) {}
void portCharPackSetZip(PortCharPackZipRead, PortCharPackZipList) {}
void portCoopAbilitiesRegister(void) {}
void portCoopExtrasHudRegister(void) {}
void portCoopExtrasRegister(void) {}
void portCoopPartnersRegister(void) {}
void portCoopRelayRegister(void) {}
void portDmRegister(void) {}
void portHdTexturesRegister(void) {}
unsigned long long portGameWaitBegin(void) { return 0; }
void portGameWaitEnd(unsigned long long, int, const char*) {}
int portLinkedTexReserved(const char*) { return 0; }
void portMapEditsAdd(const char*, const char*, const PortMapThing*) {}
void portMapEditsBegin(void) {}
void portMapEditsCommit(void) {}
const char* portModHostBuiltinId(int) { return nullptr; }
const char* portModHostBuiltinJson(int) { return nullptr; }
int portModHostHasBuiltin(const char*) { return 0; }
const char* portModHostHookUse(int, const char**, int*) { return nullptr; }
void portModHostInit(void) {}
const char* portModHostLoadLibrary(const char*, const char*, const char*) { return "none here"; }
const char* portModHostStartBuiltin(const char*, const char*) { return "none here"; }
void portModesRegisterMaps(void) {}
int portMusicModFileCount(void) { return 0; }
const char* portMusicNameOf(const char*) { return nullptr; }
void portMusicSetModFiles(const char* const*, const char* const*, const int*, int) {}
const char* portMusicTrackOfFile(const char*) { return nullptr; }
void* portRelSnapshotAt(const void*, size_t) { return nullptr; }
void portRemakeIconsAgain(void) {}
void portRemakeIconsRegister(void) {}
void portRemakeUiAgain(void) {}
void portRemakeUiRegister(void) {}
void portSoundPackSetSource(const PortSoundPackSource*) {}
void portStoryModeRegister(void) {}
void portStoryTestInit(void) {}
int portTexPacksActive(void) { return 0; }
const char* portTranslationOnlineToken(void) { return ""; }
int portTranslationOverlayCount(void) { return 0; }
int portTranslationOverlayFile(int, const char**, uint64_t*, const char**) { return 0; }
void portVersusRegisterMaps(void) {}
}

// the question about a file that can't be read (port/disc_error.h), answered with Try again; before it the player puts the
// stick back in, when sBack says how
static int sAsked, sAskedUp;
static std::string sAskedFrom; // (whose file the window names: the last one's)
static std::function<void()> sBack;
extern "C" {
void portDiscReadFailed(const char* file) {
  sAsked++, sAskedUp = 1;
  const char* from = portModsFileFrom(file);
  sAskedFrom = from != nullptr ? from : "the disc image";
}
int portDiscErrorUp(void) { return sAskedUp; }
void OSYieldThread(void) {
  if (sBack) {
    sBack();
    sBack = nullptr;
  }
  sAskedUp = 0;
}
}

// --- the disc, and Aurora's table of what replaces its files ---

namespace {

struct Replaced {
  void* userData;
  size_t size;
};
std::map<std::string, Replaced> sReplaced;
AuroraOverlayCallbacks sCallbacks;
std::map<std::string, std::string> sDisc;

} // namespace

// (the disc's own files are the first entries, those that replace or join them after: as Aurora numbers them)
s32 aurora_dvd_base_entry_count() { return s32(sDisc.size()); }
s32 DVDConvertPathToEntrynum(const char* path) {
  const std::string at = lower(path);
  if (const auto it = sDisc.find(at); it != sDisc.end()) {
    return s32(std::distance(sDisc.begin(), it));
  }
  const auto it = sReplaced.find(at);
  return it != sReplaced.end() ? s32(sDisc.size() + size_t(std::distance(sReplaced.begin(), it))) : -1;
}
void aurora_dvd_overlay_callbacks(const AuroraOverlayCallbacks* callbacks) { sCallbacks = *callbacks; }
void aurora_dvd_overlay_files(const AuroraOverlayFile* files, size_t count, int32_t*) {
  sReplaced.clear();
  for (size_t i = 0; i < count; i++) {
    sReplaced[lower(files[i].fileName)] = {files[i].userData, files[i].size};
  }
}

namespace {

// As Aurora reads one of them (lib/dolphin/dvd/dvd.cpp, readOnce): size bytes from offset on, piece by piece until none
// comes. Fewer are what src/manager/dvdmgr.c asks the player about, "Try again" reading the same once more
std::string readsPart(void* h, size_t offset, size_t size) {
  std::string out(size, '?');
  size_t got = 0;
  if (sCallbacks.seek(h, int64_t(offset), 0) >= 0) {
    for (int64_t n; got < size && (n = sCallbacks.read(h, reinterpret_cast<uint8_t*>(&out[got]), size - got)) > 0;) {
      got += size_t(n);
    }
  }
  out.resize(got);
  return out;
}

// As DVDMgrOpen and its reads (src/manager/dvdmgr.c): the path told to the mods, then what replaces the file, else the
// disc's own. "(none)": no such file, or one that can't be opened, which most of the game doesn't get over
std::string gameReads(const char* path) {
  std::string at = "/" + lower(portModsPathAlias(path));
  for (size_t dot; (dot = at.find("/./")) != std::string::npos || (dot = at.find("//")) != std::string::npos;) {
    at.erase(dot, at[dot + 1] == '.' ? 2 : 1);
  }
  if (const auto it = sReplaced.find(at); it != sReplaced.end()) {
    void* h = sCallbacks.open(it->second.userData);
    if (h == nullptr) {
      return "(none)";
    }
    const std::string out = readsPart(h, 0, it->second.size);
    sCallbacks.close(h);
    return out;
  }
  const auto it = sDisc.find(at);
  return it == sDisc.end() ? "(none)" : it->second;
}

int sFailed;
void expect(bool ok, const std::string& what, const std::string& is = std::string()) {
  sFailed += !ok;
  std::printf("%s: %s%s\n", ok ? "ok" : "FAIL", what.c_str(),
              ok || is.empty() ? "" : (": it is " + is.substr(0, 60)).c_str());
}
// path gives the game want (whose: for the text)
void gives(const char* path, const std::string& want, const char* whose) {
  const std::string is = gameReads(path);
  expect(is == want, std::string(path) + " is " + whose, is.substr(0, is.find('\0')));
}

// what the Mods page says in amber under the mod
std::string warned(const char* id) {
  for (int i = 0; i < portModsCount(); i++) {
    const PortModInfo* info = portModsGet(i);
    if (std::strcmp(info->id, id) == 0) {
      return info->warning != nullptr ? info->warning : "";
    }
  }
  return "(no such mod)";
}
bool names(const char* id, const char* file, const char* what = " is damaged and isn't used.") {
  return warned(id).find(std::string(file) + what) != std::string::npos;
}
constexpr const char* kCant = " can't be read and isn't used.";

void be32(std::string& s, size_t at, uint32_t v) {
  for (int i = 0; i < 4; i++) {
    s[at + size_t(i)] = char(v >> (24 - 8 * i));
  }
}
// a texture file with one 8x4 picture, whose tag tells it from the others
std::string tpl(char tag) {
  std::string t(0x80, '\0');
  be32(t, 0, 0x0020AF30), be32(t, 4, 1), be32(t, 8, 0xC), be32(t, 0xC, 0x20);
  be32(t, 0x20, 0x00040008), be32(t, 0x24, 1), be32(t, 0x28, 0x60);
  t[0x60] = tag;
  return t;
}

bool put(const std::string& path, const std::string& text) {
  SDL_CreateDirectory(path.substr(0, path.rfind('/')).c_str());
  return SDL_SaveFile(path.c_str(), text.data(), text.size());
}
std::string modJson(const char* id) { return std::string("{\"id\": \"") + id + "\", \"name\": \"" + id + "\"}"; }

// a zip of deflated files (or one stored as it is); rotted: that file's packed bytes are no longer any (its place in the
// list is whole)
struct ZipFile {
  std::string name, text;
  bool rotted = false, stored = false;
};
std::string zipOf(const std::vector<ZipFile>& files) {
  std::string out, list;
  const auto le = [](std::string& s, uint32_t v, int n) {
    for (int i = 0; i < n; i++) {
      s += char(v >> (8 * i));
    }
  };
  for (const ZipFile& f : files) {
    std::string packed(f.text.size() + 256, '\0');
    z_stream z{};
    deflateInit2(&z, 9, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY);
    z.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(f.text.data()));
    z.avail_in = uInt(f.text.size());
    z.next_out = reinterpret_cast<Bytef*>(packed.data());
    z.avail_out = uInt(packed.size());
    deflate(&z, Z_FINISH);
    packed.resize(z.total_out);
    deflateEnd(&z);
    if (f.stored) {
      packed = f.text;
    }
    if (f.rotted) {
      packed[0] = 7; // (a block of a kind there isn't; stored: another letter)
    }
    std::string head;
    le(head, 20, 2), le(head, 0, 2), le(head, f.stored ? 0 : 8, 2), le(head, 0, 4);
    le(head, uint32_t(crc32(0, reinterpret_cast<const Bytef*>(f.text.data()), uInt(f.text.size()))), 4);
    le(head, uint32_t(packed.size()), 4), le(head, uint32_t(f.text.size()), 4), le(head, uint32_t(f.name.size()), 2);
    le(head, 0, 2);
    le(list, 0x02014B50, 4), le(list, 20, 2), list += head, le(list, 0, 2), le(list, 0, 2), le(list, 0, 2);
    le(list, 0, 4), le(list, uint32_t(out.size()), 4), list += f.name;
    le(out, 0x04034B50, 4), out += head, out += f.name, out += packed;
  }
  const size_t at = out.size();
  out += list;
  le(out, 0x06054B50, 4), le(out, 0, 4), le(out, uint32_t(files.size()), 2), le(out, uint32_t(files.size()), 2);
  le(out, uint32_t(list.size()), 4), le(out, uint32_t(at), 4), le(out, 0, 2);
  return out;
}

void clear(const std::string& path) {
  SDL_PathInfo info;
  if (SDL_GetPathInfo(path.c_str(), &info) && info.type == SDL_PATHTYPE_DIRECTORY && !portPathIsLink(path.c_str())) {
    std::vector<std::string> in;
    SDL_EnumerateDirectory(
        path.c_str(),
        [](void* user, const char*, const char* name) {
          static_cast<std::vector<std::string>*>(user)->push_back(name);
          return SDL_ENUM_CONTINUE;
        },
        &in);
    for (const std::string& name : in) {
      clear(path + "/" + name);
    }
  }
  SDL_RemovePath(path.c_str());
}

const std::string kText = "not such a file at all, only a text that somebody renamed; it is of some length, too";

void run(const std::string& user) {
  for (const char* path : {"/a/a_mario", "/a/a_mario-", "/a/ag2tg.bin", "/msg/us/gor_02.txt", "/msg/us/gor_03.txt", "/m/hei_01/t", "/a/vivian.bin", "/a/c_goomba-", "/m/gor_01/d",
                           "/m/gor_01/t", "/m/gor_01/c", "/m/gor_02/t", "/m/gor_03/t", "/msg/us/global.txt",
                           "/msg/us/gor_01.txt", "/sound/a.dsp", "/sound/b.dsp", "/m/gor_04/t", "/m/gor_05/t", "/m/gor_06/t",
                           "/sound/c.dsp"}) {
    sDisc[path] = std::string("the disc's ") + path;
  }
  const auto disc = [](const char* path) { return sDisc[path]; };
  const std::string mods = user + "/mods", one = mods + "/a-folder", zip = mods + "/b-zip.zip";
  bool made = put(one + "/mod.json", modJson("folder"));
  // plain tables beside the models, one of them the disc hasn't
  made = put(one + "/overlay/a/ag2tg.bin", "a_mario of the mod's") && put(one + "/overlay/a/vivian.bin", "her hair") &&
         put(one + "/overlay/a/own_table.bin", "a code mod's own") && made;
  made = put(one + "/overlay/a/a_mario", kText) && put(one + "/overlay/a/a_mario-", tpl('1')) &&
         put(one + "/overlay/a/c_goomba-", kText) && put(one + "/overlay/m/gor_01/d", kText) &&
         put(one + "/overlay/m/gor_02/t", kText) && put(one + "/overlay/msg/us/global.txt", "the mod's text") &&
         put(one + "/overlay/sound/a.dsp", "the mod's sound") && put(one + "/overlay/m/gor_01/c", kText) && made;
  const auto theZip = [&](bool rotted) {
    return zipOf({{"mod.json", modJson("zip")},
                  {"overlay/m/gor_01/d", kText + kText, rotted},
                  {"overlay/m/gor_01/t", tpl('2'), rotted},
                  {"overlay/m/gor_02/t", tpl('3')},
                  {"overlay/m/gor_03/t", tpl('4')},
                  {"overlay/msg/us/gor_01.txt", rotted ? "the zip's text" : "the zip's text, mended", rotted},
                  {"overlay/sound/b.dsp", "the zip's sound"},
                  {"overlay/msg/us/gor_02.txt", "the zip's stored text", rotted, true},
                  {"overlay/msg/us/gor_03.txt", "the zip's other stored text", false, true},
                  {"overlay/m/own_01/d", kText, rotted}});
  };
  made = put(zip, theZip(true)) && made;
  expect(made, "the mods written in " + mods);
  portModsInit(user.c_str(), (user + "/cache").c_str());
  expect(portModsCount() == 2 && warned("folder").empty() && warned("zip").empty(), "both are there, nothing said yet");

  // tables, in no way models
  gives("a/ag2tg.bin", "a_mario of the mod's", "the mod's table");
  gives("a/vivian.bin", "her hair", "the mod's table");
  gives("a/own_table.bin", "a code mod's own", "the mod's, which the disc hasn't");
  expect(warned("folder").empty(), "and nothing is said of them", warned("folder"));

  // damaged ones in a folder
  gives("a/a_mario", disc("/a/a_mario"), "the disc's");
  gives("a/a_mario-", tpl('1'), "the mod's");
  gives("a/c_goomba-", disc("/a/c_goomba-"), "the disc's");
  gives("./m/gor_01/c", disc("/m/gor_01/c"), "the disc's");
  gives("././msg/US/global.txt", "the mod's text", "the mod's");
  expect(names("folder", "a/a_mario") && names("folder", "a/c_goomba-") && names("folder", "m/gor_01/c") &&
             warned("folder").find("a_mario-") == std::string::npos,
         "the mod's page names them", warned("folder"));

  // a zip whose list is whole and some of whose files no longer unpack, below that mod
  expect(!names("folder", "m/gor_01/d") && !names("zip", "m/gor_01/d"), "a file nobody opened isn't tried");
  gives("./m/gor_01/d", disc("/m/gor_01/d"), "the disc's: the folder's is no map, the zip's doesn't unpack");
  expect(names("folder", "m/gor_01/d") && names("zip", "m/gor_01/d", kCant), "and both mods' pages say so", warned("zip"));
  gives("./m/gor_01/d", disc("/m/gor_01/d"), "the disc's again, at the next visit");
  gives("./m/gor_01/t", disc("/m/gor_01/t"), "the disc's");
  gives("././msg/US/gor_01.txt", disc("/msg/us/gor_01.txt"), "the disc's: a text that doesn't unpack");
  gives("././msg/US/gor_02.txt", disc("/msg/us/gor_02.txt"), "the disc's: a text stored as it is, a letter of it another");
  gives("././msg/US/gor_03.txt", "the zip's other stored text", "the zip's, whole");
  gives("m/own_01/d", "(none)", "in no place: the zip's own room, whose file doesn't unpack");
  gives("./m/gor_02/t", tpl('3'), "the zip's: the folder's is damaged");
  sUnpacked = 0;
  gives("./m/gor_03/t", tpl('4'), "the zip's");
  expect(sUnpacked == 1, "unpacked once to try it and to open it", std::to_string(sUnpacked));
  gives("./m/gor_03/t", tpl('4'), "the zip's again");
  expect(sUnpacked == 2, "and once for the open after", std::to_string(sUnpacked));
  sUnpacked = 0;
  gives("sound/b.dsp", "the zip's sound", "the zip's");
  expect(sUnpacked == 1, "unpacked once", std::to_string(sUnpacked));

  // a file of a folder that is gone since the mods were read
  SDL_RemovePath((one + "/overlay/sound/a.dsp").c_str());
  gives("sound/a.dsp", disc("/sound/a.dsp"), "the disc's: the mod's is gone");
  expect(sAsked == 0, "nobody was asked: the mods are there");

  // the zip mended, the folder off: read again, everything is tried anew
  made = put(zip, theZip(false));
  SDL_RemovePath((one + "/mod.json").c_str());
  clear(one);
  portModsReload();
  expect(made && portModsCount() == 1 && warned("zip").empty(), "mended and read again, nothing is said",
         warned("zip"));
  gives("./m/gor_01/t", tpl('2'), "the zip's now");
  gives("././msg/US/gor_01.txt", "the zip's text, mended", "the zip's now");
  gives("./m/gor_01/d", disc("/m/gor_01/d"), "the disc's: it unpacks now, and is no map");
  expect(names("zip", "m/gor_01/d"), "which is said", warned("zip"));

  // an empty table is none, an empty text is one
  made = put(one + "/mod.json", modJson("folder")) && put(one + "/overlay/a/ag2tg.bin", "") &&
         put(one + "/overlay/a/vivian.bin", "") && put(one + "/overlay/msg/us/global.txt", "") &&
         put(one + "/overlay/m/gor_01/t", tpl('5')) && put(one + "/overlay/m/gor_02/t", tpl('6')) &&
         put(one + "/overlay/m/hei_01/t", tpl('7')) && put(one + "/overlay/sound/a.dsp", "the mod's sound") &&
         put(one + "/overlay/a/own_marker.bin", "") && put(one + "/overlay/mod/table.dat", "") &&
         put(one + "/overlay/m/own_02/d", "") && put(one + "/overlay/m/gor_04/t", tpl('8')) &&
         put(one + "/overlay/sound/c.dsp", "the mod's other sound") && put(one + "/overlay/m/gor_05/t", tpl('9')) &&
         put(one + "/overlay/m/gor_06/t", tpl('0'));
  portModsReload();
  gives("a/ag2tg.bin", disc("/a/ag2tg.bin"), "the disc's: the mod's table is empty");
  gives("a/vivian.bin", disc("/a/vivian.bin"), "the disc's: that one too");
  gives("././msg/US/global.txt", "", "the mod's, an empty text");
  expect(made && names("folder", "a/ag2tg.bin"), "the empty table is named", warned("folder"));
  gives("a/own_marker.bin", "", "the mod's own, which the disc hasn't: empty as it is");
  gives("mod/table.dat", "", "that one too");
  gives("./m/own_02/d", "(none)", "in no place: an empty map");
  expect(!names("folder", "own_marker.bin") && !names("folder", "table.dat") && names("folder", "m/own_02/d"),
         "and only the map is named", warned("folder"));
  // read again with the overlay in place, whose entries aren't the disc's
  portModsReload();
  gives("a/own_marker.bin", "", "still the mod's own");
  gives("a/ag2tg.bin", disc("/a/ag2tg.bin"), "still the disc's");

#ifdef _WIN32
  // another program has the file for a moment (a virus scanner), as the game first opens it
  const HANDLE held = CreateFileA((one + "/overlay/m/gor_01/t").c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
  std::thread scanner([held] { Sleep(500), CloseHandle(held); });
  gives("./m/gor_01/t", tpl('5'), "the mod's, held for half a second");
  scanner.join();
  expect(held != INVALID_HANDLE_VALUE && sAsked == 0, "without a question");
  // ... or a part of it only: the zip opens, and can't be read for the same half second (more than one look long)
  const HANDLE part = CreateFileA(zip.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
  const bool locked = LockFile(part, 0, 0, 0x7FFFFFFF, 0) != 0;
  std::thread letGo([part] { Sleep(500), CloseHandle(part); });
  gives("./m/gor_03/t", tpl('4'), "the zip's, whose bytes were held for half a second");
  letGo.join();
  expect(locked && sAsked == 0, "without a question");
#endif

  // the drive with the mod is away (its folder is gone), and back once the player was asked
  const std::string away = user + "/away";
  SDL_RenamePath(one.c_str(), away.c_str());
  sBack = [&] { SDL_RenamePath(away.c_str(), one.c_str()); };
  gives("./m/gor_02/t", tpl('6'), "the mod's, its drive away and back");
  expect(sAsked == 1 && !names("folder", "m/gor_02/t", kCant), "asked once, nothing said of it", std::to_string(sAsked));
  expect(sAskedFrom == "folder", "the question names the mod", sAskedFrom);
  SDL_RenamePath(one.c_str(), away.c_str());
  sBack = [&] { SDL_RenamePath(away.c_str(), one.c_str()); };
  gives("sound/a.dsp", "the mod's sound", "the mod's too: a file the game reads as it plays");
  // and one that never comes back
  sAsked = 0;
  SDL_RenamePath(one.c_str(), away.c_str());
  gives("./m/hei_01/t", disc("/m/hei_01/t"), "the disc's: the drive stays away");
  expect(sAsked == 3 && names("folder", "m/hei_01/t", kCant), "asked three times, then said", warned("folder"));
  // the player has answered for that mod: its other files aren't asked about, one after the other
  Uint64 from = SDL_GetTicks();
  gives("./m/gor_04/t", disc("/m/gor_04/t"), "the disc's, the drive still away");
  gives("sound/c.dsp", disc("/sound/c.dsp"), "the disc's too");
  expect(sAsked == 3 && SDL_GetTicks() - from < 600, "nobody was asked again, or kept waiting", std::to_string(sAsked));
  // ... until it is back: gone once more, it is asked about as before
  SDL_RenamePath(away.c_str(), one.c_str());
  gives("./m/gor_05/t", tpl('9'), "the mod's, its drive back");
  SDL_RenamePath(one.c_str(), away.c_str());
  sBack = [&] { SDL_RenamePath(away.c_str(), one.c_str()); };
  gives("./m/gor_06/t", tpl('0'), "the mod's, away and back once more");
  expect(sAsked == 4, "asked again then", std::to_string(sAsked));
  clear(one); // (the zip alone is left)
}

// a mod's loose files saved anew while the game runs, no Reload pressed: the game takes their lengths from the list
void savedShorter(const std::string& user) {
  const std::string mod = user + "/mods/s-short";
  const std::string text = "a tag\0its long text\0\0"s, now = "a tag\0text\0\0"s, sound = std::string(1000, 's');
  const auto zeros = [](const std::string& t, size_t to) { return t + std::string(to - t.size(), '\0'); };
  bool made = put(mod + "/mod.json", modJson("short")) && put(mod + "/overlay/msg/us/own_01.txt", text) &&
              put(mod + "/overlay/m/own_03/t", tpl('1') + tpl('2')) && put(mod + "/overlay/sound/own.samp", sound) &&
              put(mod + "/overlay/a/own_table.bin", "a table") && put(mod + "/overlay/msg/us/own_02.txt", "short");
  portModsReload();
  gives("././msg/US/own_01.txt", text, "the mod's");
  sAsked = 0;
  made = put(mod + "/overlay/msg/us/own_01.txt", now) && put(mod + "/overlay/m/own_03/t", tpl('3')) &&
         put(mod + "/overlay/sound/own.samp", sound.substr(0, 100)) && put(mod + "/overlay/a/own_table.bin", "") &&
         put(mod + "/overlay/msg/us/own_02.txt", "longer than it was") && made;
  expect(made, "saved anew");
  gives("././msg/US/own_01.txt", zeros(now, text.size()), "the new, shorter one, and zeros to its old size");
  gives("./m/own_03/t", zeros(tpl('3'), tpl('1').size() * 2), "a picture's alike");
  gives("././msg/US/own_02.txt", "longer than it was"s.substr(0, 5), "a longer one as far as it was, as ever");
  // a sound bank in pieces, some past its new end
  void* h = sCallbacks.open(sReplaced["/sound/own.samp"].userData);
  expect(readsPart(h, 0, 64) == sound.substr(0, 64) && readsPart(h, 64, 64) == zeros(sound.substr(64, 36), 64) &&
             readsPart(h, 512, 128) == std::string(128, '\0') && readsPart(h, 960, 64) == std::string(40, '\0') &&
             readsPart(h, 32, 32) == sound.substr(32, 32),
         "a sound bank's pieces: what it has, silence after it, its old end where it was");
  sCallbacks.close(h);
  // an empty table is none, whatever its size was: the read fails, and the player is asked
  h = sCallbacks.open(sReplaced["/a/own_table.bin"].userData);
  unsigned char byte = 0;
  expect(sCallbacks.read(h, &byte, 1) < 0, "an emptied table can't be read");
  sCallbacks.close(h);
  // one just being written: what is there of it isn't taken for all of it
  const std::string path = mod + "/overlay/msg/us/own_01.txt";
  FILE* f = std::fopen(path.c_str(), "wb");
  std::fwrite(text.data(), 1, 3, f);
  std::fflush(f);
  std::thread writer([&] {
    SDL_Delay(300);
    std::fwrite(text.data() + 3, 1, text.size() - 3, f);
    std::fclose(f);
  });
  // (another program's handle keeps SDL from opening it on Windows, which is waited for as the game opens it)
  h = nullptr;
  for (int i = 0; i < 20 && h == nullptr; i++) {
    h = sCallbacks.open(sReplaced["/msg/us/own_01.txt"].userData);
    SDL_Delay(h == nullptr ? 50 : 0);
  }
  const std::string is = h != nullptr ? readsPart(h, 0, text.size()) : "(none)";
  writer.join();
  expect(is == text, "one being written: the whole of it", is);
  sCallbacks.close(h);
  clear(mod);
}

#ifdef _WIN32
HANDLE sHand;
void hold(const std::string& path) { sHand = CreateFileA(path.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr); }
void letGo(const std::string&) { CloseHandle(sHand); }
#else
void hold(const std::string& path) { chmod(path.c_str(), 0); }
void letGo(const std::string& path) { chmod(path.c_str(), 0600); }
#endif

// the mods in the list's order, one that is off with a "-"
std::string listed() {
  std::string all;
  for (int i = 0; i < portModsCount(); i++) {
    all += std::string(all.empty() ? "" : " ") + (portModsGet(i)->enabled ? "" : "-") + portModsGet(i)->id;
  }
  return all;
}
int at(const char* id) {
  for (int i = 0; i < portModsCount(); i++) {
    if (std::strcmp(portModsGet(i)->id, id) == 0) {
      return i;
    }
  }
  return -1;
}

void lateList(const std::string& user) {
  const std::string mods = user + "/mods", list = mods + "/mods.txt", text = "# mine\ntwo\n-one\nzip\nthree\n";
  const auto reads = [&] { return portfile::readFile(list); };
  bool made = true;
  for (const char* id : {"one", "two", "three"}) {
    made = put(mods + "/" + id + "/mod.json", modJson(id)) && made;
  }
  made = put(list, text) && made;
  portModsReload();
  expect(made && listed() == "two -one zip three" && portModsListAgain() == 0, "the list as mods.txt has it", listed());

  hold(list);
  portModsReload();
  expect(listed() == "two -one zip three" && portModsListAgain() == 0, "held: as it said last, none turned on",
         listed());
  portModsSetEnabled(at("three"), 0);
  letGo(list);
  expect(reads() == text, "a change meanwhile: nothing goes over it", reads());
  SDL_Delay(1200); // (asked for once a second at most)
  expect(portModsListAgain() == 1 && listed() == "two -one zip -three", "read again: its own order, the change in it, said",
         listed());
  expect(portModsListAgain() == 0 && reads().find("two\n-one\nzip\n-three\n") != std::string::npos, "once, and written",
         reads());

  hold(list);
  portModsReload();
  const int three = at("three");
  letGo(list);
  SDL_Delay(1200);
  portModsSetEnabled(three, 1);
  expect(listed() == "two -one zip three", "a change that reads it: made to the mod it was meant for", listed());
  expect(portModsListAgain() == 1 && portModsListAgain() == 0, "and the new order is said, once");
  expect(reads().find("two\n-one\nzip\nthree\n") != std::string::npos, "and written", reads());
}

// The start (the first of this run: what mods.txt says isn't known) with it held. Asked to try again, he lets it go or not
int sAsks, sLetGoAt;
std::string sHeldList;
int askHeld(const char* names) {
  sAsks += names == nullptr;
  if (sAsks == sLetGoAt) {
    letGo(sHeldList);
    return 0;
  }
  return sLetGoAt == 0 && sAsks > 1;
}

void heldStart(const std::string& user) {
  const std::string mods = user + "/mods", text = "on\n-off\n";
  sHeldList = mods + "/mods.txt";
  const bool made = put(mods + "/on/mod.json", modJson("on")) && put(mods + "/off/mod.json", modJson("off")) &&
                    put(mods + "/off/overlay/msg/us/gor_01.txt", "of a mod he turned off") && put(sHeldList, text);
  portModsSetSafeAsk(askHeld);
  hold(sHeldList);
  portModsInit(user.c_str(), (user + "/cache").c_str());
  expect(made && sAsks == 2 && portModsSafeMode() && portModsListUnread() == 1 && sReplaced.empty(),
         "a start whose list can't be read: asked, again, then every mod off", listed() + " asked " + std::to_string(sAsks));
  letGo(sHeldList);
  expect(portfile::readFile(sHeldList) == text, "and the list as it was", portfile::readFile(sHeldList));

  portModsSetSafeMode(0);
  sAsks = 0, sLetGoAt = 1;
  hold(sHeldList);
  portModsInit(user.c_str(), (user + "/cache").c_str());
  expect(sAsks == 1 && !portModsSafeMode() && portModsListUnread() == 0 && listed() == "on -off" && sReplaced.empty(),
         "let go as he tries again: the mods as he has them", listed() + " asked " + std::to_string(sAsks));

  // (no mods, or the list read as the launcher showed it: nothing to ask)
  sAsks = 0, sLetGoAt = 0;
  hold(sHeldList);
  portModsInit(user.c_str(), (user + "/cache").c_str());
  expect(sAsks == 0 && !portModsSafeMode() && portModsListUnread() == 0 && listed() == "on -off",
         "read once in this run: as it said then", listed());
  letGo(sHeldList);
  portModsSetSafeAsk(nullptr);
  clear(user);
}

} // namespace

int main(int argc, char** argv) {
  if (argc < 2) {
    std::printf("mods_files_test FOLDER\n");
    return 2;
  }
  std::string base = argv[1], user;
  std::replace(base.begin(), base.end(), '\\', '/');
  SDL_CreateDirectory(base.c_str());
  for (int n = 1; user.empty() || SDL_GetPathInfo(user.c_str(), nullptr); n++) {
    user = base + "/run-" + std::to_string(n);
  }
  heldStart(user + "-start");
  run(user);
  savedShorter(user);
  lateList(user);
  if (sFailed == 0) {
    clear(user);
  }
  std::printf("%s: %d failed\n", sFailed ? "FAIL" : "PASS", sFailed);
  std::fflush(stdout);
  std::_Exit(sFailed ? 1 : 0); // (the start's file, mods_starting.txt, went with the folder)
}
