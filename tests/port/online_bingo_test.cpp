// A lockout Bingo's room as the game plays it, without the relay, the page or a picture: the room's half of
// port/settings/features/bingo.cpp itself (BINGO_ROOM: cut out of it by tests/port/online_files_check.py, which runs this),
// against a room as every deployed relay keeps one: it takes any claim, whatever card the asker had in play. So a square may
// be claimed only once the room has said which card is its, and only one that is done on that card.
#include "port/http.h"
#include "port/party.h"
#include "port/together.h"
#include "port/tr.h"

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <vector>

static int sFailed, sChecks;
#define CHECK(c, ...)                                                                                                       \
  do {                                                                                                                      \
    sChecks++;                                                                                                              \
    if (!(c)) {                                                                                                             \
      sFailed++;                                                                                                            \
      std::printf("FAIL ");                                                                                                 \
      std::printf(__VA_ARGS__);                                                                                             \
      std::printf("\n");                                                                                                    \
    }                                                                                                                       \
  } while (0)

// --- the clock and the threads: a request is on its way until the test lets it come ----------------------------------------

using Uint64 = uint64_t;
static Uint64 sNow = 1000;
static Uint64 SDL_GetTicks() { return sNow; }
static std::vector<std::function<void()>> sOnTheWay;
template <class F, class... A> void portDetach(F f, A... a) {
  sOnTheWay.push_back([=] { f(a...); });
}

// --- this game's card ------------------------------------------------------------------------------------------------------

static std::string sCard;
static unsigned sMarks;
static int sOwners[PORT_BINGO_CELLS], sCardChanges, sLockoutOn, sTeamOn;
extern "C" {
const char* portTr(const char* s) { return s; }
const char* portBingoSeed(void) { return sCard.c_str(); }
void portBingoNew(const char* seed) {
  sCard = seed != nullptr && seed[0] != '\0' ? seed : "RANDOM";
  sMarks = 0;
  sTeamOn = 0;
  std::memset(sOwners, 0, sizeof(sOwners));
  sCardChanges++;
}
int portBingoDone(int i) { return (sMarks >> i & 1u) != 0; }
int portBingoChanges(void) { return sCardChanges; }
void portBingoSetOwner(int i, int owner) { sOwners[i] = owner; }
void portBingoSetLockout(int on) { sLockoutOn = on; }
void portBingoSetTeam(void) { sTeamOn = 1; }
const char* portOnlineRelayAt(int i) { return i == 0 ? "wss://relay.test" : nullptr; }
const char* portOnlineServices(void) { return ""; }
}
static void mark(unsigned cells) {
  sMarks |= cells;
  sCardChanges++;
}

// --- the relay's rooms -----------------------------------------------------------------------------------------------------

struct Room {
  std::string seed;
  std::vector<std::string> names;
  std::map<int, int> claims;
};
static std::map<std::string, Room> sRooms;
static std::string sFirstClaim; // the claims in the first request of the room last joined
static int sAsks;

static std::string field(const std::string& url, const char* name) {
  const std::string key = std::string(name) + "=";
  size_t at = url.find("?" + key);
  at = at == std::string::npos ? url.find("&" + key) : at;
  if (at == std::string::npos) {
    return "";
  }
  at += key.size() + 1;
  return url.substr(at, url.find('&', at) - at);
}

bool port_http::fetch(const std::string& url, std::vector<uint8_t>& out, uint64_t, std::string&, const char*) {
  const size_t at = url.find("/bingo/") + 7;
  Room& r = sRooms[url.substr(at, url.find('?') - at)];
  const std::string name = field(url, "name"), claim = field(url, "claim");
  if (sAsks++ == 0) {
    sFirstClaim = claim;
  }
  r.seed = r.seed.empty() ? field(url, "seed") : r.seed;
  size_t you = std::find(r.names.begin(), r.names.end(), name) - r.names.begin();
  if (you == r.names.size()) {
    r.names.push_back(name);
  }
  for (const char* p = claim.c_str(); *p != '\0';) {
    r.claims.emplace(std::atoi(p), int(you)); // (the first one keeps it)
    p += std::strcspn(p, ",");
    p += *p == ',';
  }
  std::string text = "bingo " + r.seed + "\nyou " + std::to_string(you) + "\n";
  for (size_t i = 0; i < r.names.size(); i++) {
    text += "player " + std::to_string(i) + " " + r.names[i] + "\n";
  }
  for (const auto& [cell, who] : r.claims) {
    text += "claim " + std::to_string(cell) + " " + std::to_string(who) + "\n";
  }
  out.assign(text.begin(), text.end());
  return true;
}

#include "relay_util.h"
#include BINGO_ROOM

// the page's frame (bingo.cpp frame), a sixtieth of a second each; every request answered in the next one
static void frames(int n) {
  while (n-- > 0) {
    std::vector<std::function<void()>> now;
    now.swap(sOnTheWay);
    for (auto& f : now) {
      f();
    }
    sNow += 16;
    takeAnswer();
    askRoom(false);
  }
}

static void join(const char* room, const char* name, const char* seed) {
  sAsks = 0;
  portBingoJoinOnline(room, name, seed);
}

static unsigned claimed(const std::string& room) {
  unsigned m = 0;
  for (const auto& [cell, who] : sRooms[room].claims) {
    m |= 1u << cell;
  }
  return m;
}

int main() {
  // another card in play with squares done, the room's is another's: nothing of it is claimed there
  sRooms["ROOM1"] = {"THEIRS", {"Peach"}, {}};
  sCard = "MINE";
  mark(0x1Fu);
  join("ROOM1", "Luigi", ""); // (the page's own Join: the card in play)
  frames(5);
  CHECK(sFirstClaim.empty() && claimed("ROOM1") == 0, "the squares of another card are claimed in the room: %x", claimed("ROOM1"));
  CHECK(sCard == "THEIRS" && sMarks == 0 && sLockoutOn, "the card is '%s', marks %x", sCard.c_str(), sMarks);
  mark(1u << 7);
  frames(30);
  CHECK(claimed("ROOM1") == 1u << 7 && sOwners[7] == 1, "a square done on the room's card: %x claimed, whose %d", claimed("ROOM1"),
        sOwners[7]);

  // a room's own card in play, squares done on it before the room answered: claimed as soon as it has said so
  sRooms["ROOM2"] = {"PARTY-2", {"Peach"}, {{3, 0}}};
  portBingoNew("PARTY-2");
  mark(0xFu);
  join("ROOM2", "Luigi", "PARTY-2");
  CHECK(sMarks == 0xFu, "the card in play already starts over: %x", sMarks);
  frames(30); // (half a second, not the next poll's twenty)
  CHECK(sFirstClaim.empty(), "claimed before the room has named its card: %s", sFirstClaim.c_str());
  CHECK(claimed("ROOM2") == 0xFu && sOwners[0] == 1 && sOwners[3] == 2, "claimed %x, whose %d, the first come's %d",
        claimed("ROOM2"), sOwners[0], sOwners[3]);

  // the evening's next card, its room's own, while the last room's answer is still on its way: nothing crosses
  mark(1u << 9);
  askRoom(true); // (on its way as the host picks again)
  join("ROOM3", "Luigi", "PARTY-3");
  for (auto& f : sOnTheWay) {
    f();
  }
  sOnTheWay.clear();
  frames(5);
  CHECK(sCard == "PARTY-3" && sMarks == 0 && claimed("ROOM3") == 0, "the next round: card '%s', marks %x, %x claimed",
        sCard.c_str(), sMarks, claimed("ROOM3"));
  sNow += 21000;
  frames(5);
  mark(1u << 2);
  frames(30);
  CHECK(sRooms["ROOM3"].seed == "PARTY-3" && claimed("ROOM3") == 1u << 2, "its card '%s', %x claimed",
        sRooms["ROOM3"].seed.c_str(), claimed("ROOM3"));

  // the team's card after it: the room is left, and asked no more
  portBingoTeam("PARTY-4", 1);
  sAsks = 0;
  mark(1u << 5);
  sNow += 60000;
  frames(30);
  CHECK(!sLockoutOn && sTeamOn && sCard == "PARTY-4" && sAsks == 0 && claimed("ROOM3") == 1u << 2,
        "the team's card: lockout %d, the team's %d, card '%s', %d asks", sLockoutOn, sTeamOn, sCard.c_str(), sAsks);
  portBingoTeam("PARTY-5", 0);
  CHECK(!sTeamOn && sCard == "PARTY-5", "a card of this game's own is the team's");
  std::printf("online_bingo_test: %d checks, %d failed\n", sChecks, sFailed);
  return sFailed != 0;
}
