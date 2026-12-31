// ap_items_test: this slot's own items on an Archipelago session with the game's side built in (docs/ARCHIPELAGO.md):
// each one comes into the file once, from its place or from the server, whatever happens between the find and the
// save. The client (port/archipelago/ttyd_ap.cpp, ap_native.cpp) and the game's side of it (ap_native_game_pc.c, the
// pouch) are the real ones; the server is this file's, the field game.c's, the rest of the game stubs.c's.
//
//   ap_items_test                    every case, each of its starts of the program a process of its own
//   ap_items_test <case> <start> <file>
#include "ap_client.h"
#include "ap_enemies.h"
#include "ap_native_session.h"
#include "papercut_ap.h"
#include "port/ap_native.h"
#include "port/json.h"
#include "port/mods.h"
#include "port/save_words.h"
#include "ttyd_ap.h"
#include "ttyd_ap_data.h"
#include "ttyd_rando.h"

#include "game.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <thread>
#include <vector>

extern "C" {
void portApFrame(void);
int portApGswfGet(int flag);
void portApGswfSet(int flag);
int portApGswGet(int index);
void portApGswSet(int index, int value);
unsigned portApFileSlot(int* no);
void portApFileSlotSet(unsigned key, int no);
}

namespace {

int sFails;
const char* sCase = "";

void check(const char* what, long long is, long long want) {
  if (is == want) return;
  std::printf("FAILED %s: %s: %lld, wanted %lld\n", sCase, what, is, want);
  sFails++;
}

// --- the areas' words ---
std::map<std::string, std::vector<uint8_t>> sWords;

uint8_t* wordsOf(const std::string& name) {
  std::vector<uint8_t>& w = sWords[name];
  if (w.empty()) {
    size_t size = 0;
    for (const TtydApTarget& t : kTtydApTargets) {
      if (name == t.name) size = std::max<size_t>(size, t.offset + 16);
    }
    if (size == 0) return nullptr;
    w.resize(size);
  }
  return w.data();
}

const TtydApLocation& at(int64_t id) {
  for (const TtydApLocation& l : kTtydApLocations) {
    if (l.id == id) return l;
  }
  std::printf("no location %lld\n", (long long)id);
  std::exit(2);
}

// an area linked: its words as the disc has them, then the client's
void link(const char* area, const char* map) {
  for (const TtydApLocation& l : kTtydApLocations) {
    for (int i = l.first; i < l.first + l.count; i++) {
      const TtydApTarget& t = kTtydApTargets[i];
      if (std::strcmp(t.area, area) != 0 || t.kind == TTYD_AP_LOWMEM) continue;
      uint8_t* base = wordsOf(t.name);
      if (t.kind == TTYD_AP_SCRIPT) {
        *reinterpret_cast<intptr_t*>(base + t.offset) = l.vanilla;
      } else {
        *reinterpret_cast<int32_t*>(base + t.offset) = t.price ? 10 : l.vanilla;
      }
    }
  }
  gameMap(map);
  gameRoom();
  portApAreaLinked(area);
}

// a place's item as its room makes it
int lay(int64_t id) {
  const TtydApLocation& l = at(id);
  const TtydApTarget& t = kTtydApTargets[l.first];
  const bool own = l.gswType == 1 && l.gswOffset < PORT_GSWF_AP_LOCATIONS_FIRST; // (the game's own flag, not the mod's)
  return gameLay(wordsOf(t.name) + t.offset, l.gswOffset, own ? 1 : 0);
}

// --- the server ---
struct Server {
  bool up = false;
  std::set<int64_t> checked;
  std::vector<port_ap::NetworkItem> items;
  std::map<int64_t, std::pair<int64_t, int>> placed; // location -> item, player
  int remoteItems = 0;
  int deathLink = 0;
  bool silent = false; // it hasn't told yet what the places hold
} sServer;
constexpr int kSlot = 1;

int64_t itemOf(int rom) {
  for (const TtydApItem& i : kTtydApItems) {
    if (i.romId == rom) return i.id;
  }
  std::printf("no item 0x%X\n", unsigned(rom));
  std::exit(2);
}

port_ap::Client::Callbacks* sBack;
void (*sPoster)(); // the client's notices, asked for each frame they are drawn
bool sJoined;                    // the client was told Connected
size_t sTold;                    // the items it was told of
std::vector<int64_t> sScouted;

void frames(int n) {
  for (int i = 0; i < n; i++) portApFrame();
}

void linkUp() {
  sServer.up = true;
  frames(3);
}

void linkDown() {
  sServer.up = false;
  sJoined = false;
  sScouted.clear();
  frames(3);
}

// --- a file kept between two starts of the program ---
void keepFile(const char* path) {
  std::vector<char> game(size_t(gameSave(nullptr)));
  gameSave(game.data());
  FILE* f = std::fopen(path, "wb");
  const int64_t n[2] = {int64_t(sServer.checked.size()), int64_t(sServer.items.size())};
  std::fwrite(game.data(), 1, game.size(), f);
  std::fwrite(n, sizeof(n), 1, f);
  for (int64_t c : sServer.checked) std::fwrite(&c, sizeof(c), 1, f);
  std::fwrite(sServer.items.data(), sizeof(port_ap::NetworkItem), sServer.items.size(), f);
  std::fclose(f);
}

void takeFile(const char* path) {
  std::vector<char> game(size_t(gameSave(nullptr)));
  int64_t n[2] = {};
  FILE* f = std::fopen(path, "rb");
  if (f == nullptr || std::fread(game.data(), 1, game.size(), f) != game.size() || std::fread(n, sizeof(n), 1, f) != 1) {
    std::exit(2);
  }
  for (int64_t i = 0; i < n[0]; i++) {
    int64_t c = 0;
    if (std::fread(&c, sizeof(c), 1, f) == 1) sServer.checked.insert(c);
  }
  sServer.items.resize(size_t(n[1]));
  if (n[1] > 0 && std::fread(sServer.items.data(), sizeof(port_ap::NetworkItem), size_t(n[1]), f) != size_t(n[1])) {
    std::exit(2);
  }
  std::fclose(f);
  gameLoad(game.data());
}

std::vector<char> save() {
  std::vector<char> out(size_t(gameSave(nullptr)));
  gameSave(out.data());
  return out;
}

// --- the places used ---
constexpr int64_t kHpDrain = 78780000;    // gor_00, the game's own flag
constexpr int64_t kDocksPiece = 78780001; // gor_00, the same
constexpr int64_t kShelf = 78780003;      // gor_01's shop, a shelf: the mod's flag
constexpr int64_t kCastleKey = 78780194;  // gon_03, only the mod's flag
constexpr int64_t kLeaf = 78780181;       // nok_01, given anew at every visit, the mod's flag
constexpr int64_t kGalleyPot = 78780519;  // rsh_02, one of nine places on one counter of the mod's
constexpr int64_t kPowerSmash = 78780060; // gor_02, the prologue's story says it is found
constexpr int kMushroom = 0x94, kFireFlower = 0x84, kTurtleyLeaf = 0xAE;
constexpr int kStoryBadgeTaught = 20; // STORY_STG0_17_BADGE_TUTORIAL
constexpr int kHammer = 0x9, kSuperHammer = 0xA, kUltraHammer = 0xB; // (the apworld's Progressive Hammer is the first)

void own(int64_t place, int rom) { sServer.placed[place] = {itemOf(rom), kSlot}; }

bool sSeedFile; // the slot's patch file is chosen: its places are the seed's before there is a connection

void environment(const char* name, const char* value) {
#ifdef _WIN32
  _putenv_s(name, value);
#else
  setenv(name, value, 1);
#endif
}

// a new file of the slot's, connected
void begin(bool connected = true) {
  for (const auto& [place, rom] : {std::pair<int64_t, int>{kHpDrain, kMushroom}, {kDocksPiece, kFireFlower},
                                   {kCastleKey, kMushroom}, {kLeaf, kFireFlower}}) {
    if (!sServer.placed.count(place)) own(place, rom); // (the case's own else)
  }
  environment("TTYD_AP_SERVER", "ws://test");
  if (sSeedFile) environment("TTYD_AP_SEED", "seed.apttyd");
  portApInit(".");
  if (connected) linkUp();
}

// found with the connection down, the file saved, the program closed; connected again in another area
void offline(int start, const char* path) {
  begin();
  if (start == 0) {
    gameNew();
    link("gor", "gor_00");
    frames(60);
    linkDown();
    check("the place gives it", gameTake(lay(kHpDrain)), 1);
    frames(5);
    check("in the bag", gameHas(kMushroom), 1);
    keepFile(path);
    return;
  }
  takeFile(path);
  link("nok", "nok_00");
  frames(300);
  check("its check was sent", int(sServer.checked.count(kHpDrain)), 1);
  check("the server's copy is passed over", gameHas(kMushroom), 1);
  link("gor", "gor_00");
  frames(300);
  check("and nothing lies there", lay(kHpDrain), -1);
  check("still one", gameHas(kMushroom), 1);
}

// the same with the connection back in the same start of the program
void reconnected(int, const char*) {
  begin();
  gameNew();
  link("gor", "gor_00");
  frames(60);
  linkDown();
  check("the place gives it", gameTake(lay(kHpDrain)), 1);
  link("nok", "nok_00");
  linkUp();
  frames(300);
  check("its check was sent", int(sServer.checked.count(kHpDrain)), 1);
  check("one", gameHas(kMushroom), 1);
}

// a shop's one-off item, a Game Over after it: sold out once the server's copy has come
void shelf(int, const char*) {
  own(kShelf, kHammer);
  begin();
  gameNew();
  link("gor", "gor_01");
  frames(60);
  const TtydApTarget& t = kTtydApTargets[at(kShelf).first];
  const uint8_t* word = wordsOf(t.name) + t.offset;
  const std::vector<char> before = save();
  check("bought", gameBuy(word), 1);
  frames(300);
  check("one", gameHas(kHammer), 1);
  check("sold out", gameBuy(word), 0);
  gameLoad(before.data());
  link("gor", "gor_01");
  frames(300);
  check("the server's copy comes", gameHas(kHammer), 1);
  check("sold out again", gameBuy(word), 0);
  check("no Super Hammer", gameHas(kSuperHammer), 0);
}

// found, its check sent, then a Game Over: the file is from before the find
void gameOver(int, const char*) {
  begin();
  gameNew();
  link("gor", "gor_00");
  frames(60);
  const std::vector<char> before = save();
  check("the place gives it", gameTake(lay(kHpDrain)), 1);
  frames(300);
  check("one", gameHas(kMushroom), 1);
  gameLoad(before.data());
  link("gor", "gor_00");
  int lying = lay(kHpDrain); // (made before the server's copy is given)
  frames(300);
  check("the server's copy comes", gameHas(kMushroom), 1);
  check("the one lying there is taken", gameTake(lying), 1);
  check("into no pouch", gameHas(kMushroom), 1);
  frames(300);
  check("one still", gameHas(kMushroom), 1);
  // the same, the place come to later
  gameLoad(before.data());
  link("nok", "nok_00");
  frames(300);
  check("the server's copy comes again", gameHas(kMushroom), 1);
  const std::vector<char> after = save();
  link("gor", "gor_00");
  lying = lay(kHpDrain);
  check("the place holds an AP item", gameItem(lying), PORT_AP_ROM_REMOTE);
  check("taken", gameTake(lying), 1);
  frames(300);
  check("one after all", gameHas(kMushroom), 1);
  link("gor", "gor_00");
  check("and found", lay(kHpDrain), -1);
  // picked up in the frames before the copy's turn
  gameLoad(before.data());
  link("gor", "gor_00");
  check("the place gives it first", gameTake(lay(kHpDrain)), 1);
  frames(300);
  check("and the copy is passed over", gameHas(kMushroom), 1);
  // a save from after the copy, and the place then: once more
  gameLoad(after.data());
  link("gor", "gor_00");
  check("an AP item there on that save", gameItem(lay(kHpDrain)), PORT_AP_ROM_REMOTE);
  check("one on that save", gameHas(kMushroom), 1);
}

// the same at a place only the mod's flag marks, whose check the room has already
void gameOverModFlag(int, const char*) {
  begin();
  gameNew();
  link("gon", "gon_03");
  frames(60);
  const std::vector<char> before = save();
  check("the place gives it", gameTake(lay(kCastleKey)), 1);
  frames(300);
  gameLoad(before.data());
  link("gon", "gon_03");
  check("given first by the place again", gameTake(lay(kCastleKey)), 1);
  frames(300);
  check("one", gameHas(kMushroom), 1);
  link("gon", "gon_03");
  check("and it is found on this file", lay(kCastleKey), -1);
}

// a full bag: the game's own scene gives a place's item (port/include/port/ap_native.h, PortApPlaces), a door, then room
void noRoom(int start, const char* path) {
  begin();
  if (start == 0) {
    gameNew();
    link("gor", "gor_00");
    frames(60);
    gameFillBag(kFireFlower);
    portApNativePlaceGive(kHpDrain);
    check("no room for it", gameHas(kMushroom), 0);
    link("gor", "gor_00"); // (a door)
    frames(300);
    check("still none", gameHas(kMushroom), 0);
    keepFile(path);
    gameDrop(kFireFlower);
    frames(300);
    check("it comes once there's room", gameHas(kMushroom), 1);
    frames(300);
    check("once", gameHas(kMushroom), 1);
    return;
  }
  takeFile(path);
  link("gor", "gor_00");
  frames(300);
  gameDrop(kFireFlower);
  frames(300);
  check("it comes on a later start too", gameHas(kMushroom), 1);
}

// a full bag at a place only the mod's flag marks: it isn't found until its item is in the pouch
void fullBag(int, const char*) {
  begin();
  gameNew();
  link("gon", "gon_03");
  frames(60);
  gameFillBag(kFireFlower);
  check("no room", gameTake(lay(kCastleKey)), 0);
  frames(300);
  check("not checked", int(sServer.checked.count(kCastleKey)), 0);
  link("gon", "gon_03");
  gameDrop(kFireFlower);
  const int lying = lay(kCastleKey);
  check("it lies there still", lying >= 0, 1);
  check("taken", lying >= 0 ? gameTake(lying) : 0, 1);
  frames(300);
  check("one", gameHas(kMushroom), 1);
  check("checked", int(sServer.checked.count(kCastleKey)), 1);
}

// the full bag's list, and the item just found is the one that goes. Thrown away: it was found, its check goes out and
// the server's copy is passed over; the game makes it again there, and it can be taken yet
void thrown(int, const char*) {
  begin();
  gameNew();
  link("gon", "gon_03");
  frames(60);
  gameFillBag(kFireFlower);
  const int lying = lay(kCastleKey);
  check("no room", gameTake(lying), 0);
  gameLeave(lying, 0);
  frames(300);
  check("checked", int(sServer.checked.count(kCastleKey)), 1);
  gameDrop(kFireFlower);
  frames(300);
  check("not given again by the server", gameHas(kMushroom), 0);
  link("gon", "gon_03");
  const int again = lay(kCastleKey);
  check("it lies there still", gameItem(again), kMushroom);
  check("taken", again >= 0 ? gameTake(again) : 0, 1);
  frames(300);
  check("one", gameHas(kMushroom), 1);
  link("gon", "gon_03");
  check("and no more", lay(kCastleKey), -1);
}

// ... eaten at once, or sent to storage: found as if it had gone in. (The seed put the disc's own item there: no flag
// goes with it)
void eaten(int, const char*) {
  own(kLeaf, kTurtleyLeaf);
  begin();
  gameNew();
  link("nok", "nok_01");
  frames(60);
  gameFillBag(kFireFlower);
  const int lying = lay(kLeaf);
  check("the seed's is the disc's", gameItem(lying), kTurtleyLeaf);
  check("no room", gameTake(lying), 0);
  gameLeave(lying, 1);
  frames(300);
  check("checked", int(sServer.checked.count(kLeaf)), 1);
  gameDrop(kFireFlower);
  frames(300);
  check("not given again by the server", gameHas(kTurtleyLeaf), 0);
}

// the copy of an item the server gave meanwhile, met with a full bag: nothing has to go for it
void copyFullBag(int, const char*) {
  begin();
  gameNew();
  link("gon", "gon_03");
  frames(60);
  const std::vector<char> before = save();
  check("the place gives it", gameTake(lay(kCastleKey)), 1);
  frames(300);
  gameLoad(before.data());
  link("gon", "gon_03");
  const int lying = lay(kCastleKey);
  frames(300);
  check("the server's copy comes", gameHas(kMushroom), 1);
  gameFillBag(kFireFlower);
  check("the one lying there is taken with no list", gameTake(lying), 1);
  check("into no pouch", gameHas(kMushroom), 1);
  link("gon", "gon_03");
  check("and found", lay(kCastleKey), -1);
}

// the slot's patch file chosen, and no connection on a later start: what the server gave first lies there no more
void offlineCopied(int start, const char* path) {
  sSeedFile = true;
  sServer.placed[kDocksPiece] = {itemOf(kFireFlower), 2}; // (another player's)
  own(kHpDrain, kHammer);
  begin(start == 0);
  if (start == 0) {
    gameNew();
    link("gor", "gor_00");
    frames(60);
    const std::vector<char> before = save();
    check("the place gives it", gameTake(lay(kHpDrain)), 1);
    frames(300);
    gameLoad(before.data()); // (a Game Over)
    link("nok", "nok_00");
    frames(300);
    check("the server's copy comes", gameHas(kHammer), 1);
    keepFile(path);
    return;
  }
  takeFile(path);
  link("gor", "gor_00");
  frames(60);
  const int lying = lay(kHpDrain);
  check("an AP item there", gameItem(lying), PORT_AP_ROM_REMOTE);
  check("taken", gameTake(lying), 1);
  check("the other player's", gameTake(lay(kDocksPiece)), 1);
  check("nothing in the pouch for either", gameHas(PORT_AP_ROM_REMOTE), 0);
  frames(5);
  linkUp();
  frames(300);
  check("one Hammer", gameHas(kHammer), 1);
  check("no Super Hammer", gameHas(kSuperHammer), 0);
  check("the other's check goes out", int(sServer.checked.count(kDocksPiece)), 1);
}

// Professor Frankly's Power Smash taken with the patch file chosen and no connection yet: the story says it is found
void powerSmash(int start, const char* path) {
  sSeedFile = true;
  own(kPowerSmash, kHammer);
  begin(start != 1);
  if (start == 0) {
    gameNew();
    gameStory(kStoryBadgeTaught - 1);
    link("gor", "gor_01");
    frames(60);
    keepFile(path);
    return;
  }
  takeFile(path);
  link("gor", start == 1 ? "gor_02" : "gor_01");
  if (start == 1) {
    check("he gives the seed's", gameTake(lay(kPowerSmash)), 1);
    gameStory(kStoryBadgeTaught);
    frames(5);
    keepFile(path);
    return;
  }
  frames(300);
  check("its check goes out", int(sServer.checked.count(kPowerSmash)), 1);
  check("one Hammer", gameHas(kHammer), 1);
  check("no Super Hammer", gameHas(kSuperHammer), 0);
}

// a finished chapter played again: its end puts the file's words and key items back, so what was found in it wasn't
void replay(int, const char*) {
  own(kGalleyPot, kHammer);
  begin();
  gameNew();
  link("rsh", "rsh_02");
  frames(60);
  const std::vector<char> before = save();
  gameMode("Leave the chapter", 0);
  frames(5);
  check("the place gives it", gameTake(lay(kGalleyPot)), 1);
  frames(300);
  check("its check goes out", int(sServer.checked.count(kGalleyPot)), 1);
  check("no copy while it lasts", gameHas(kHammer), 1);
  gamePut(before.data());
  gameMode(nullptr, 0);
  frames(300);
  check("the server's copy comes", gameHas(kHammer), 1);
  check("no Super Hammer", gameHas(kSuperHammer), 0);
  link("rsh", "rsh_02");
  check("so an AP item there", gameItem(lay(kGalleyPot)), PORT_AP_ROM_REMOTE);
}

// a mode lent Mario its own pouch, whether or not the Start menu has a Leave for it (the Glitz Pit career's locker
// room has none): the server's items wait
void lentPouch(int, const char*) {
  begin();
  gameNew();
  link("nok", "nok_00");
  frames(60);
  const std::vector<char> file = save();
  gameMode(nullptr, 1); // (PORT_LEND_POUCH)
  sServer.items.push_back({itemOf(kMushroom), 1, 2, 0});
  frames(300);
  check("not into the mode's", gameHas(kMushroom), 0);
  gamePut(file.data()); // (the file's own again)
  gameMode(nullptr, 0);
  frames(300);
  check("into the file's", gameHas(kMushroom), 1);
}

// a file played before it was the slot's: the places found then gave the disc's items, the seed's come from the server
void tiedLater(int, const char*) {
  begin(false);
  gameNew();
  link("gor", "gor_00");
  frames(5);
  check("the disc's item", gameTake(lay(kDocksPiece)), 1);
  check("a Star Piece", gameStarPieces(), 1);
  linkUp();
  frames(5);
  port_ap_native::fileUse(); // (the page's "Use this file for the slot")
  link("gor", "gor_00");
  frames(300);
  check("the seed's comes from the server", gameHas(kFireFlower), 1);
}

// connected in the room: the disc's item lying there is taken, the seed's comes from the server
void lyingThere(int, const char*) {
  begin(false);
  gameNew();
  link("gor", "gor_00");
  const int lying = lay(kDocksPiece);
  linkUp();
  port_ap_native::fileUse();
  frames(5);
  check("the disc's item taken", gameTake(lying), 1);
  check("a Star Piece", gameStarPieces(), 1);
  frames(300);
  check("the seed's comes from the server", gameHas(kFireFlower), 1);
}

// remote_items: the places hold AP items and every item is the server's to give
void remoteItems(int, const char*) {
  sServer.remoteItems = 1;
  begin();
  gameNew();
  link("gor", "gor_00");
  frames(60);
  const int lying = lay(kHpDrain);
  check("an AP item there", gameItem(lying), PORT_AP_ROM_REMOTE);
  check("taken", gameTake(lying), 1);
  frames(300);
  check("the server gives it", gameHas(kMushroom), 1);
  const std::vector<char> now = save();
  gameLoad(now.data());
  link("gor", "gor_00");
  frames(300);
  check("once", gameHas(kMushroom), 1);
}

// the next hammer at a place only the mod's flag marks: found as the tier it gives, and once
void progressive(int, const char*) {
  own(kHpDrain, kHammer);
  own(kCastleKey, kHammer);
  begin();
  gameNew();
  link("gor", "gor_00");
  frames(60);
  check("the first", gameTake(lay(kHpDrain)), 1);
  frames(300);
  check("the Hammer", gameHas(kHammer), 1);
  link("gon", "gon_03");
  check("the next", gameTake(lay(kCastleKey)), 1);
  frames(300);
  check("checked", int(sServer.checked.count(kCastleKey)), 1);
  check("the Super Hammer", gameHas(kSuperHammer), 1);
  check("no Ultra Hammer", gameHas(kUltraHammer), 0);
  link("gon", "gon_03");
  check("nothing more there", lay(kCastleKey), -1);
}

// a file saved by 0.7.1 (no word of the game's gives): two items had from the server's list, one of them found in the
// game since, the other's place still to be found
void oldSave(int, const char*) {
  sServer.checked = {kHpDrain, kDocksPiece};
  sServer.items = {{itemOf(kMushroom), kHpDrain, kSlot, 1}, {itemOf(kFireFlower), kDocksPiece, kSlot, 1}};
  begin();
  gameNew();
  portApGswfSet(at(kHpDrain).gswOffset);
  portApGswSet(PORT_GSW_AP_RECEIVED_FIRST, 2);
  const std::vector<char> old = save();
  gameLoad(old.data());
  link("nok", "nok_00");
  frames(300);
  check("no Mushroom given again", gameHas(kMushroom), 0);
  check("nor a Fire Flower", gameHas(kFireFlower), 0);
  link("gor", "gor_00");
  check("found", lay(kHpDrain), -1);
  check("the other's item was had: an AP item there", gameItem(lay(kDocksPiece)), PORT_AP_ROM_REMOTE);
}

// every place's bit is its own, and another slot's file begins with none
void words(int, const char*) {
  int most = 0;
  for (const TtydApLocation& l : kTtydApLocations) most = std::max(most, int(l.id - 78780000));
  check("a bit for every location", most < 8 * (PORT_GSW_AP_GIVEN_LAST - PORT_GSW_AP_GIVEN_FIRST + 1), 1);
  begin();
  gameNew();
  link("gor", "gor_00");
  frames(60);
  gameTake(lay(kHpDrain));
  frames(5);
  int bits = 0;
  for (int i = PORT_GSW_AP_GIVEN_FIRST; i <= PORT_GSW_AP_GIVEN_LAST; i++) bits += portApGswGet(i) != 0;
  check("one place kept", bits, 1);
  portApFileSlotSet(portApFileSlot(nullptr) ^ 1u, 0);
  for (int i = PORT_GSW_AP_GIVEN_FIRST; i <= PORT_GSW_AP_GIVEN_LAST; i++) bits -= portApGswGet(i) != 0;
  check("forgotten for another slot", bits, 1);
}

// --- a start with no connection: what only the mod's flags and counters mark is found all the same ---
constexpr int64_t kKoops = 78780185;     // hei_01, his joining scene (the mod's flag)
constexpr int64_t kPaperMode = 78780204; // gon_06, the black chest's curse (the mod's flag)
constexpr int64_t kMcGoomba = 78780991;  // gor_01, a trouble's coins (a counter of the mod's)
constexpr int kKoopsItem = 0x38, kKoopsParty = 2, kPaperCurse = 2, kTenCoins = 0x53;
constexpr int kCastleKeyItem = 12, kGalleyPotItem = 74;

const uint8_t* wordOf(int64_t id) {
  const TtydApTarget& t = kTtydApTargets[at(id).first];
  return wordsOf(t.name) + t.offset;
}

void others(int64_t place) { sServer.placed[place] = {itemOf(kFireFlower), 2}; } // (another player's)

// the places taken in the second start, with no connection: items the seed or the disc put there
void takeOffline(bool seed) {
  link("gon", "gon_03");
  frames(5);
  int lying = lay(kCastleKey);
  check("the Castle Key's place", gameItem(lying), seed ? PORT_AP_ROM_REMOTE : kCastleKeyItem);
  check("taken", gameTake(lying), 1);
  link("rsh", "rsh_02");
  check("another item of that scene", gameGive(wordOf(kGalleyPot), kMushroom), 1);
  check("isn't the Galley Pot's place's", portApGswfGet(PORT_GSWF_AP_PLACES_FIRST + 2), 0);
  lying = lay(kGalleyPot);
  check("the Galley Pot's place", gameItem(lying), seed ? PORT_AP_ROM_REMOTE : kGalleyPotItem);
  check("taken", gameTake(lying), 1);
  link("nok", "nok_01");
  lying = lay(kLeaf);
  check("the leaf's place", gameItem(lying), seed ? kFireFlower : kTurtleyLeaf);
  check("taken", gameTake(lying), 1);
  link("gor", "gor_01");
  check("the trouble's coins are paid", gameCoins(wordOf(kMcGoomba)), 0);
  check("nothing of another world's in the pouch", gameHas(PORT_AP_ROM_REMOTE), 0);
  frames(5);
}

void sentAfter(int flowers) {
  frames(300);
  check("the Castle Key's check goes out", int(sServer.checked.count(kCastleKey)), 1);
  check("the Galley Pot's", int(sServer.checked.count(kGalleyPot)), 1);
  check("the leaf's", int(sServer.checked.count(kLeaf)), 1);
  check("the trouble's", int(sServer.checked.count(kMcGoomba)), 1);
  check("the slot's own item once", gameHas(kFireFlower), flowers);
}

void offlinePlaces(int start, bool seedFile, const char* path) {
  sSeedFile = seedFile;
  others(kCastleKey);
  others(kGalleyPot);
  others(kMcGoomba);
  begin(start != 1);
  if (start == 0) {
    gameNew();
    link("nok", "nok_00");
    frames(60);
    keepFile(path);
    return;
  }
  takeFile(path);
  if (start == 1) {
    takeOffline(seedFile);
    keepFile(path);
    return;
  }
  link("gor", "gor_00");
  sentAfter(1);
}

void offlineSeedFile(int start, const char* path) { offlinePlaces(start, true, path); }
void offlineServer(int start, const char* path) { offlinePlaces(start, false, path); }

// ... on a file never connected before: the player says it is the slot's
void offlineNew(int start, const char* path) {
  sSeedFile = true;
  others(kCastleKey);
  others(kGalleyPot);
  others(kMcGoomba);
  begin(start != 0);
  if (start == 0) {
    gameNew();
    takeOffline(true);
    link("gor", "gor_00");
    check("one with the game's own flag", gameTake(lay(kHpDrain)), 1);
    frames(5);
    keepFile(path);
    return;
  }
  takeFile(path);
  link("gor", "gor_00");
  frames(5);
  port_ap_native::fileUse();
  sentAfter(1);
  check("the Mushroom once", gameHas(kMushroom), 2); // (and the one takeOffline's scene handed over)
}

// the server hasn't told what the places hold yet, and the link drops before it does: found with the disc's items
void untold(int, const char*) {
  others(kMcGoomba);
  sServer.silent = true;
  begin();
  gameNew();
  link("gon", "gon_03");
  frames(5);
  int lying = lay(kCastleKey);
  check("the disc's key", gameItem(lying), kCastleKeyItem);
  check("taken", gameTake(lying), 1);
  link("nok", "nok_01");
  check("the disc's leaf", gameTake(lay(kLeaf)), 1);
  link("gor", "gor_01");
  check("the trouble's coins are paid", gameCoins(wordOf(kMcGoomba)), 0);
  check("Dazzle waits", gameDazzle(nullptr), 0);
  frames(5);
  linkDown();
  sServer.silent = false;
  linkUp();
  link("gor", "gor_00");
  frames(300);
  check("the Castle Key's check goes out", int(sServer.checked.count(kCastleKey)), 1);
  check("the leaf's", int(sServer.checked.count(kLeaf)), 1);
  check("the trouble's", int(sServer.checked.count(kMcGoomba)), 1);
  check("the seed's Mushroom comes", gameHas(kMushroom), 1);
  check("and its Fire Flower", gameHas(kFireFlower), 1);
  // connected again and not told again yet: what lies there is the seed's as before
  link("gor", "gor_00");
  lying = lay(kDocksPiece);
  sServer.silent = true;
  linkDown();
  linkUp();
  check("the next one", gameTake(lying), 1);
  frames(100);
  link("gon", "gon_03");
  check("no more of the key", lay(kCastleKey), -1);
  sServer.silent = false;
  frames(300);
  check("its check goes out", int(sServer.checked.count(kDocksPiece)), 1);
  check("once", gameHas(kFireFlower), 2);
}

// a seed file's item taken in the frames before the player says whose the file is: the seed's still, and noted
void asked(int, const char*) {
  sSeedFile = true;
  others(kDocksPiece);
  begin(false);
  gameNew();
  const std::vector<char> file = save();
  link("gor", "gor_00");
  frames(5);
  const int lying = lay(kHpDrain), other = lay(kDocksPiece);
  linkUp();
  frames(5);
  check("taken", gameTake(lying), 1);
  check("the other player's", gameTake(other), 1);
  check("not in the pouch", gameHas(PORT_AP_ROM_REMOTE), 0);
  frames(5);
  check("nothing sent yet", int(sServer.checked.size()), 0);
  port_ap_native::fileUse();
  frames(300);
  check("its check goes out", int(sServer.checked.count(kHpDrain)), 1);
  check("the other's", int(sServer.checked.count(kDocksPiece)), 1);
  check("one", gameHas(kMushroom), 1);
  link("gor", "gor_00");
  check("nothing more there", lay(kHpDrain), -1);
  // another file loaded, connected: the disc's items until the player says so
  gameLoad(file.data());
  link("gor", "gor_00");
  frames(5);
  check("the disc's item", gameItem(lay(kHpDrain)), at(kHpDrain).vanilla);
}

// Dazzle with no connection: the seed file's rewards, or none (his own badges would take the Star Pieces they need)
constexpr int64_t kDazzle1 = 78780974, kDazzle2 = 78780975;
void dazzlePlaces(int start, bool seedFile, const char* path) {
  sSeedFile = seedFile;
  own(kDazzle1, kMushroom);
  others(kDazzle2);
  begin(start != 1);
  if (start == 0) {
    gameNew();
  } else {
    takeFile(path);
  }
  link("tik", "tik_00");
  frames(start == 1 ? 5 : 300);
  int price = 0;
  if (start == 1 && !seedFile) {
    check("none now", gameDazzle(&price), 0);
  } else if (start == 1) {
    check("the first reward", gameDazzle(&price), kMushroom);
    check("its price", price, 1);
    check("bought", gameDazzleBuy(), 1);
    frames(5);
    check("the second", gameDazzle(&price), PORT_AP_ROM_REMOTE);
    check("its price", price, 2);
    check("bought", gameDazzleBuy(), 1);
    frames(5);
    check("no more", gameDazzle(&price), 0);
    check("nothing of another world's in the pouch", gameHas(PORT_AP_ROM_REMOTE), 0);
    check("one Mushroom", gameHas(kMushroom), 1);
  } else if (start == 2) {
    check("what is left", gameDazzle(&price), seedFile ? 0 : kMushroom);
    check("the first's check", int(sServer.checked.count(kDazzle1)), seedFile);
    check("the second's", int(sServer.checked.count(kDazzle2)), seedFile);
    check("not given again", gameHas(kMushroom), seedFile);
  }
  keepFile(path);
}
void dazzleSeedFile(int start, const char* path) { dazzlePlaces(start, true, path); }
void dazzleServer(int start, const char* path) { dazzlePlaces(start, false, path); }

// a file that is no slot's, no seed file chosen: none of the mod's flags are set on it
void offlineNobodys(int, const char*) {
  begin(false);
  gameNew();
  link("gon", "gon_03");
  frames(5);
  check("the disc's key", gameTake(lay(kCastleKey)), 1);
  frames(5);
  check("not noted", portApGswfGet(at(kCastleKey).gswOffset), 0);
  check("Dazzle's own badges", gameDazzle(nullptr), -1);
}

// the apworld's own ids at the places, with the seed file and no connection: as on a connection
void offlineIds(int start, const char* path) {
  sSeedFile = true;
  own(kHpDrain, kHammer);
  own(kDocksPiece, kHammer);
  own(kCastleKey, kKoopsItem);
  own(kLeaf, kTenCoins);
  begin(start != 1);
  if (start == 0) {
    gameNew();
    link("nok", "nok_00");
    frames(60);
    keepFile(path);
    return;
  }
  takeFile(path);
  if (start == 1) {
    link("gor", "gor_00");
    check("the first Hammer", gameTake(lay(kHpDrain)), 1);
    check("the second", gameTake(lay(kDocksPiece)), 1);
    link("gon", "gon_03");
    check("Koops", gameTake(lay(kCastleKey)), 1);
    check("joins", gameJoined >> kKoopsParty & 1, 1);
    link("nok", "nok_01");
    check("coins", gameTake(lay(kLeaf)), 1);
    frames(5);
    keepFile(path);
  } else {
    link("gor", "gor_00");
    frames(300);
  }
  check("one Hammer", gameHas(kHammer), 1);
  check("the Super Hammer", gameHas(kSuperHammer), 1);
  check("no Ultra Hammer", gameHas(kUltraHammer), 0);
  check("no item of their ids", gameHas(kKoopsItem) + gameHas(kTenCoins), 0);
}

// the client looks for them twice a second, one at a time
void aWhile() {
  for (int i = 0; i < 4; i++) {
    std::this_thread::sleep_for(std::chrono::milliseconds(510));
    frames(5);
  }
}

// scenes played with no check (no connection then, or the game's own story): their places are checked once it is over
void lateScenes(int, const char*) {
  others(kKoops);
  own(kPaperMode, kPaperCurse);
  constexpr int64_t kBump1 = 78780454, kBump2 = 78780455;
  others(kBump1);
  others(kBump2);
  begin();
  gameNew(); // (the story past Koops's joining, one bump given, the chest opened and its curse had)
  portApGswfSet(1493); // GSWF_GON06_BLACK_CHEST_OPENED
  portApGswSet(721, 1); // GSW_MUJ00_WHACKA_BUMPS
  portApNativeGive(kPaperCurse);
  link("gon", "gon_06");
  aWhile();
  check("Koops's place", int(sServer.checked.count(kKoops)), 1);
  check("the chest's, not while Mario stands there", int(sServer.checked.count(kPaperMode)), 0);
  link("nok", "nok_00");
  aWhile();
  check("the chest's", int(sServer.checked.count(kPaperMode)), 1);
  check("one curse", gameHas(kPaperCurse), 1);
  check("the bump given", int(sServer.checked.count(kBump1)), 1);
  check("not the next", int(sServer.checked.count(kBump2)), 0);
}

// an open-world file's story taken past those scenes by an item from elsewhere: their places are given in their own rooms,
// but for one whose scene did play
void lateScenesOpen(int, const char*) {
  constexpr int64_t kPlaces[] = {kKoops, 78780227, 78780298, 78780444, 78780305, 78780488};
  for (int64_t place : kPlaces) others(place);
  begin();
  gameNew();
  gameOpen(1, 60);
  gameOpen(2, 100);
  gameOpen(3, 138);
  gameOpen(4, 207);
  gameOpen(5, 240);
  link("tou", "tou_08");
  aWhile();
  aWhile();
  for (int64_t place : kPlaces) check(at(place).name, int(sServer.checked.count(place)), 0);
  portApGswfSet(1781); // GSWF_HEI01_KOOPS_ASKED_TO_JOIN
  aWhile();
  for (int64_t place : kPlaces) check(at(place).name, int(sServer.checked.count(place)), place == kKoops);
}

// --- the notices, as they are drawn ---
std::vector<std::string> sShown;
std::string sShownId;

// how often one with this text came up since the last look at the notices (each stays some seconds)
void look() {
  for (int i = 0; i < 4000 && sPoster != nullptr; i++) sPoster();
}
int said(const char* text) {
  int n = 0;
  for (const std::string& s : sShown) n += s.find(text) != std::string::npos;
  return n;
}

constexpr int kTitle = 1, kField = 2, kGameOver = 5; // (driver/seqdrv.h's sequences)
constexpr const char *kFallen = "and so do you", *kPassed = "before this file was loaded";

void death() { sBack->deathLink("Luigi", "Luigi fell."); }

// a DeathLink takes Mario in the game it came to, and in no other file: one still waiting as that game ended, or that
// came with no game on, is said in the next instead
void deathLink(int, const char*) {
  sServer.deathLink = 1;
  begin();
  gameNew();
  gameMap("gor_01");
  frames(3);
  const std::vector<char> file = save();
  death();
  frames(2);
  check("hp, a death in the field", gameHp(), 0);
  gameSequence(kGameOver);
  frames(2);
  look();
  check("said, a death in the field", said(kFallen), 1);
  // the same file again: nothing left over
  gameSequence(kTitle);
  frames(2);
  gameLoad(file.data());
  gameSequence(kField);
  frames(5);
  look();
  check("hp, the file loaded after it", gameHp(), 10);
  check("said, the file loaded after it", said(kPassed), 0);
  // in a mode of Paper Cut's it waits, and still waits as the player leaves for the title
  gameMode("Leave", 0);
  death();
  frames(5);
  check("hp, a mode on", gameHp(), 10);
  gameMode(nullptr, 0);
  gameSequence(kTitle);
  frames(5);
  gameLoad(file.data());
  gameSequence(kField);
  frames(5);
  look();
  check("hp, the title since", gameHp(), 10);
  check("said, the title since", said(kPassed), 1);
  // at the title itself, and one more
  gameSequence(kTitle);
  death();
  frames(5);
  death();
  gameLoad(file.data());
  gameSequence(kField);
  frames(5);
  look();
  check("hp, a death at the title", gameHp(), 10);
  check("said, a death at the title", said(kPassed), 2);
  // as another file is loaded with no title between
  gameMode("Leave", 0);
  death();
  frames(5);
  gameMode(nullptr, 0);
  gameLoad(file.data());
  frames(5);
  look();
  check("hp, loaded in the field", gameHp(), 10);
  check("said, loaded in the field", said(kPassed), 3);
  // a mode's own load is none of these: over, it takes him
  gameMode("Leave", 0);
  death();
  frames(5);
  gameLoad(file.data());
  frames(5);
  gameMode(nullptr, 0);
  frames(2);
  look();
  check("hp, a mode's own load", gameHp(), 0);
  gameSequence(kGameOver);
  frames(2);
  gameLoad(file.data());
  gameSequence(kField);
  frames(5);
  // Mario's own Game Over with one waiting
  gameMode("Leave", 0);
  death();
  frames(5);
  gameMode(nullptr, 0);
  gameSequence(kGameOver);
  frames(5);
  gameLoad(file.data());
  gameSequence(kField);
  frames(5);
  look();
  check("hp, a Game Over since", gameHp(), 10);
  check("said, a Game Over since", said(kPassed) * 10 + said(kFallen), 33);
  // and the next one still takes him
  death();
  frames(2);
  check("hp, the next death", gameHp(), 0);
}

// the link lost in the middle of a file, and back: each said once
void linkLost(int, const char*) {
  begin();
  gameNew();
  gameMap("gor_01");
  frames(3);
  look();
  check("said, connected", said("Connected") + said("Connection lost"), 0);
  linkDown();
  frames(50);
  look();
  check("said, lost", said("Connection lost"), 1);
  linkUp();
  frames(50);
  look();
  check("said, lost and back", said("Connection lost") * 10 + said("Connected"), 11);
  // at the title it waits for a file
  gameSequence(kTitle);
  linkDown();
  frames(5);
  look();
  check("said, at the title", said("Connection lost"), 1);
  gameSequence(kField);
  frames(5);
  look();
  check("said, in the file", said("Connection lost"), 2);
  portApDisconnect();
  frames(5);
  look();
  check("said, the player's own", said("Connection lost") * 10 + said("Connected"), 21);
}

// archipelago.json held by another program as the game starts, and free again a moment later: what the player sets then
// goes over his own of that alone. The rest is the file's
extern "C" int gPortTestHeld;
void settingsHeld(int, const char*) {
  const auto put = [](const char* text) {
    if (FILE* f = std::fopen("./archipelago.json", "wb")) {
      std::fputs(text, f);
      std::fclose(f);
    }
  };
  const auto has = [](const char* what) {
    std::string all;
    if (FILE* f = std::fopen("./archipelago.json", "rb")) {
      char part[1024];
      all.assign(part, std::fread(part, 1, sizeof(part), f));
      std::fclose(f);
    }
    all.erase(std::remove(all.begin(), all.end(), ' '), all.end());
    return all.find(what) != std::string::npos ? 1 : 0;
  };
  const char* const kOwn = "{\"seed\": \"old.apttyd\", \"server\": \"mine:1\", \"slot\": \"Mario\", "
                           "\"password\": \"secret\", \"deathlink\": 1, \"left\": 1}";
  put(kOwn);
  gPortTestHeld = 1;
  portApInit(".");
  portApSetDeathLink(0); // (held still: nothing goes over it)
  check("held, it stays", has("\"password\":\"secret\"") * 10 + has("\"deathlink\":1"), 11);
  gPortTestHeld = 0;
  portApSetSeed("new.apttyd");
  check("the seed is the new one", has("\"seed\":\"new.apttyd\""), 1);
  check("the room is his own", has("\"server\":\"mine:1\"") * 100 + has("\"slot\":\"Mario\"") * 10 +
                                   has("\"password\":\"secret\""), 111);
  check("left as he left it, DeathLink as set", has("\"left\":1") * 10 + has("\"deathlink\":0"), 11);
  std::remove("./archipelago.json");
}

// ... another room joined, DeathLink back on the slot's own and the seed cleared while it is held: these are his last word
void settingsHeldRoom(int, const char*) {
  FILE* f = std::fopen("./archipelago.json", "wb");
  std::fputs("{\"seed\": \"old.apttyd\", \"server\": \"mine:1\", \"slot\": \"Mario\", \"password\": \"secret\", "
             "\"deathlink\": 1, \"left\": 1}", f);
  std::fclose(f);
  gPortTestHeld = 1;
  portApInit(".");
  portApConnect("other:2", "Luigi", "");
  portApSetDeathLink(-1);
  portApSetSeed("");
  gPortTestHeld = 0;
  portApSetDeathLink(-1);
  check("the new room", std::string(portApServer()) == "other:2" && std::string(portApSlot()) == "Luigi", 1);
  check("no password of the old one", portApPassword()[0], 0);
  check("the slot's own DeathLink", portApDeathLink(), -1);
  check("no seed", portApSeedPath()[0], 0);
  char all[1024] = "";
  f = std::fopen("./archipelago.json", "rb");
  all[std::fread(all, 1, sizeof(all) - 1, f)] = 0;
  std::fclose(f);
  check("and so in the file", std::strstr(all, "other:2") != nullptr && std::strstr(all, "secret") == nullptr &&
                                  std::strstr(all, "old.apttyd") == nullptr, 1);
  std::remove("./archipelago.json");
}

// ... and in the launcher, whose Archipelago page is there before the game's start (portApInit): a seed and a room chosen
// there are the ones played, and in the file. Held all the while, the player's own aren't written over by nothing
const char* const kLauncherOwn = "{\"seed\": \"\", \"server\": \"mine:1\", \"slot\": \"Mario\", \"password\": \"secret\", "
                                 "\"deathlink\": 1, \"left\": 0}";
void launcherFile(const char* text) {
  FILE* f = std::fopen("./archipelago.json", "wb");
  std::fputs(text, f);
  std::fclose(f);
}
bool launcherHas(const char* what) {
  char all[1024] = "";
  FILE* f = std::fopen("./archipelago.json", "rb");
  all[std::fread(all, 1, sizeof(all) - 1, f)] = 0;
  std::fclose(f);
  std::string text = all;
  text.erase(std::remove(text.begin(), text.end(), ' '), text.end());
  return text.find(what) != std::string::npos;
}
bool roomIs(const char* server, const char* slot, const char* password) {
  return std::string(portApServer()) == server && std::string(portApSlot()) == slot &&
         std::string(portApPassword()) == password;
}
void settingsLauncher(int start, const char*) {
  if (start == 4) { // its pages show what the player chose in the game before, also once a file that was held is free
    launcherFile("{\"seed\": \"old.apttyd\", \"server\": \"mine:1\", \"slot\": \"Mario\", \"password\": \"secret\", "
                 "\"deathlink\": 1, \"left\": 1}");
    gPortTestHeld = 1;
    check("the seed isn't known yet", portApSeedPath()[0], 0);
    gPortTestHeld = 0;
    check("the launcher shows the seed", std::string(portApSeedPath()) == "old.apttyd", 1);
    check("... the room and DeathLink", roomIs("mine:1", "Mario", "secret") && portApDeathLink() == 1, 1);
    std::remove("./archipelago.json");
    return;
  }
  launcherFile(kLauncherOwn);
  if (start == 0) { // another room
    portApConnect("other:2", "Luigi", "");
    check("a room joined in the launcher is in the file", launcherHas("\"server\":\"other:2\"") &&
                                                              launcherHas("\"password\":\"\"") && launcherHas("\"deathlink\":1"), 1);
    portApInit(".");
    check("... and the one the game goes to", roomIs("other:2", "Luigi", ""), 1);
  } else if (start == 1) { // a seed, the room as it was
    portApSetSeed("./new.apttyd");
    check("a seed chosen in the launcher is in the file", launcherHas("\"seed\":\"./new.apttyd\""), 1);
    check("... with the player's room", launcherHas("\"server\":\"mine:1\"") && launcherHas("\"password\":\"secret\""), 1);
    portApInit(".");
    check("... and the game's", std::string(portApSeedPath()) == "./new.apttyd" && roomIs("mine:1", "Mario", "secret"), 1);
  } else { // both kinds with the file held until the game runs
    gPortTestHeld = 1;
    if (start == 2) {
      portApSetSeed("./new.apttyd");
    } else {
      portApConnect("other:2", "Luigi", "");
    }
    portApInit(".");
    check("held, it stays", launcherHas("\"server\":\"mine:1\""), 1);
    gPortTestHeld = 0;
    portApSetDeathLink(0);
    check("DeathLink as set", launcherHas("\"deathlink\":0"), 1);
    if (start == 2) {
      check("the launcher's seed", launcherHas("\"seed\":\"./new.apttyd\""), 1);
      check("the player's room", launcherHas("\"server\":\"mine:1\"") && launcherHas("\"slot\":\"Mario\"") &&
                                     launcherHas("\"password\":\"secret\"") && roomIs("mine:1", "Mario", "secret"), 1);
    } else {
      check("the launcher's room", launcherHas("\"server\":\"other:2\"") && launcherHas("\"slot\":\"Luigi\"") &&
                                       launcherHas("\"password\":\"\"") && roomIs("other:2", "Luigi", ""), 1);
    }
  }
  std::remove("./archipelago.json");
}

struct Case {
  const char* name;
  void (*play)(int start, const char* path);
  int starts;
};
const Case kCases[] = {
    {"offline", offline, 2},
    {"reconnected", reconnected, 1},
    {"game_over", gameOver, 1},
    {"game_over_mod_flag", gameOverModFlag, 1},
    {"shelf", shelf, 1},
    {"no_room", noRoom, 2},
    {"full_bag", fullBag, 1},
    {"thrown", thrown, 1},
    {"eaten", eaten, 1},
    {"copy_full_bag", copyFullBag, 1},
    {"offline_copied", offlineCopied, 2},
    {"offline_seed_file", offlineSeedFile, 3},
    {"offline_server", offlineServer, 3},
    {"offline_new", offlineNew, 2},
    {"offline_nobodys", offlineNobodys, 1},
    {"untold", untold, 1},
    {"asked", asked, 1},
    {"dazzle_seed_file", dazzleSeedFile, 3},
    {"dazzle_server", dazzleServer, 3},
    {"offline_ids", offlineIds, 3},
    {"late_scenes", lateScenes, 1},
    {"late_scenes_open", lateScenesOpen, 1},
    {"power_smash", powerSmash, 3},
    {"replay", replay, 1},
    {"lent_pouch", lentPouch, 1},
    {"tied_later", tiedLater, 1},
    {"lying_there", lyingThere, 1},
    {"remote_items", remoteItems, 1},
    {"progressive", progressive, 1},
    {"old_save", oldSave, 1},
    {"words", words, 1},
    {"death_link", deathLink, 1},
    {"link_lost", linkLost, 1},
    {"settings_held", settingsHeld, 1},
    {"settings_held_room", settingsHeldRoom, 1},
    {"settings_launcher", settingsLauncher, 5},
};

} // namespace

// --- the client's connection, to the server above (the real one's: port/archipelago/ap_client.cpp) ---
namespace port_ap {
class WebSocket {};

Client::Client(Callbacks callbacks) : mCallbacks(std::move(callbacks)) { sBack = &mCallbacks; }
Client::~Client() { sBack = nullptr; }
void Client::start(const Settings& settings) {
  mSettings = settings;
  mSlot = kSlot;
  mSeedName = "SEED";
  mLink->status = Status::Connecting;
}
void Client::leave() { mLink->status = Status::Off; }
void Client::pollJoin() {}
void Client::poll() {
  mLink->status = sServer.up ? Status::Connected : Status::Failed;
  if (!sServer.up) return;
  if (!sJoined) {
    sJoined = true;
    sTold = 0;
    mChecked = sServer.checked;
    mMissing.clear();
    for (const auto& [id, item] : sServer.placed) {
      if (!mChecked.count(id)) mMissing.insert(id);
    }
    using port_json::number;
    mCallbacks.connected(port_json::object({{"goal", number(1)}, {"remote_items", number(sServer.remoteItems)},
                                             {"death_link", number(sServer.deathLink)}}), mChecked);
    mCallbacks.items(0, sServer.items);
    sTold = sServer.items.size();
  }
  if (!sScouted.empty() && !sServer.silent) {
    std::vector<NetworkItem> info;
    for (int64_t id : sScouted) {
      const auto p = sServer.placed.find(id);
      if (p != sServer.placed.end()) info.push_back({p->second.first, id, p->second.second, 1});
    }
    sScouted.clear();
    mCallbacks.locationInfo(info);
  }
  if (sTold < sServer.items.size()) {
    mCallbacks.items(int(sTold), {sServer.items.begin() + std::ptrdiff_t(sTold), sServer.items.end()});
    sTold = sServer.items.size();
  }
}
Status Client::status() const { return mLink->status; }
std::string Client::message() const { return ""; }
void Client::checkLocations(const std::vector<int64_t>& locations) {
  for (int64_t id : locations) {
    if (!sServer.checked.insert(id).second) continue;
    mMissing.erase(id);
    const auto p = sServer.placed.find(id);
    if (p != sServer.placed.end() && p->second.second == kSlot) sServer.items.push_back({p->second.first, id, kSlot, 1});
  }
}
void Client::goal() {}
void Client::sendDeathLink(const std::string&) {}
void Client::setValue(const std::string&, port_json::Json) {}
void Client::say(const std::string&) {}
void Client::scout(const std::vector<int64_t>& locations) { sScouted = locations; }
void Client::setTags(const std::vector<std::string>&) {}
std::string Client::playerName(int slot) const { return slot == kSlot ? "Mario" : "Luigi"; }
std::string Client::itemName(int64_t id, int) const { return "item " + std::to_string(id); }
std::string Client::locationName(int64_t id, int) const { return "location " + std::to_string(id); }
std::string Client::slotGame(int) const { return ""; }
} // namespace port_ap

extern "C" void portUiAddPoster(void (*fn)(void)) { sPoster = fn; }
extern "C" void portUiPostNoticeIcon(const char* id, int, int, int, const char* text) {
  if (sShownId != id) sShown.push_back(text);
  sShownId = id;
}

// --- what else ttyd_ap.cpp asks of C++ (the rest: stubs.c) ---
namespace port_pcap {
bool on() { return false; }
void reset() {}
void connected(port_ap::Client&, const port_json::Json&, const std::set<int64_t>&) {}
void frame(port_ap::Client&, const std::vector<port_ap::NetworkItem>&) {}
bool fileOurs() { return false; }
void newFile() {}
port_ap_native::FileState fileState() { return port_ap_native::FileState::None; }
void fileAnswer(bool) {}
} // namespace port_pcap
bool apEnemiesFromSeedFiles(const std::vector<uint8_t>&, const std::vector<uint8_t>&, const port_json::Json&) { return true; }
void apEnemiesFromSlotData(const port_json::Json&, const std::string&, int) {}
void apEnemiesOff() {}
bool portRandoStartRun(const char*, PortRandoRun&) { return false; }
std::vector<std::pair<int, int>> portRandoFileMoves() { return {}; }
// (the slot's patch file: the apworld's options.json and locations.json)
bool portModsReadZip(const std::string&, const std::string& member, std::vector<uint8_t>& bytes) {
  std::string text;
  if (member == "options.json") {
    text = "{\"seed_name\": \"SEED\", \"player_name\": \"Mario\", \"player\": 1}";
  } else if (member == "locations.json") {
    for (const auto& [id, item] : sServer.placed) {
      text += (text.empty() ? "{\"" : ", \"") + std::string(at(id).name) + "\": [" + std::to_string(item.first) + ", " +
              std::to_string(item.second) + ", 10]";
    }
    text += "}";
  } else {
    return false;
  }
  bytes.assign(text.begin(), text.end());
  return true;
}
void* portModsGameAddress(const std::string& name, std::string& why) {
  why = "no such word";
  return wordsOf(name);
}

int main(int argc, char** argv) {
  if (argc == 4) {
    for (const Case& c : kCases) {
      if (std::strcmp(c.name, argv[1]) != 0) continue;
      sCase = c.name;
      c.play(std::atoi(argv[2]), argv[3]);
      return sFails != 0;
    }
    return 2;
  }
  int bad = 0;
  for (const Case& c : kCases) {
    const std::string path = std::string("ap_items_test_") + c.name + ".sav";
    int failed = 0;
    for (int start = 0; start < c.starts; start++) {
      std::string cmd = "\"" + std::string(argv[0]) + "\" " + c.name + " " + std::to_string(start) + " " + path;
#ifdef _WIN32
      cmd = "\"" + cmd + "\""; // (cmd.exe takes one pair off)
#endif
      std::fflush(stdout);
      failed |= std::system(cmd.c_str()) != 0;
    }
    std::remove(path.c_str());
    std::printf("%s %s\n", failed ? "FAILED" : "ok    ", c.name);
    bad += failed;
  }
  std::printf("ap_items_test: %d of %d cases failed\n", bad, int(sizeof(kCases) / sizeof(kCases[0])));
  return bad != 0;
}
