// The weekend goal's and the raid's sends to the relay (port/settings/features/community_goal.cpp and, in
// relay_send_raid.cpp, raid.cpp, each the file itself; the relay is made up here): a send that didn't get through is
// not taken for sent, the player can send again, and one asked for while the board is being read goes after it.
//   relay_send_test <scratch folder>
#include "../../port/settings/features/community_goal.cpp"

#include "port/mod_host.h"
#include "port/pause_forms.h"
#include "port/versions.h"
#include "relay_send_test.h"

#include <condition_variable>

int gFailures, gChecks;
FakeRelay gRelay;

// ---- the relay: an answer is given once the test lets it ----
namespace {
std::mutex sGate;
std::condition_variable sGateOpen;

bool answer(const std::string& url, const std::string& body, std::vector<uint8_t>& out, int& status) {
  std::unique_lock<std::mutex> lock(sGate);
  gRelay.asked++;
  gRelay.url = url;
  gRelay.body = body;
  sGateOpen.wait(lock, [] { return gRelay.open; });
  out.assign(gRelay.text.begin(), gRelay.text.end());
  status = gRelay.status;
  return gRelay.status != 0;
}
} // namespace

void relayAnswers(int status, const char* text) {
  std::lock_guard<std::mutex> lock(sGate);
  gRelay.status = status;
  gRelay.text = text;
  gRelay.open = true;
  sGateOpen.notify_all();
}
void relayHolds() {
  std::lock_guard<std::mutex> lock(sGate);
  gRelay.open = false;
}
int relayAsked() {
  std::lock_guard<std::mutex> lock(sGate);
  return gRelay.asked;
}
std::string relayBody() {
  std::lock_guard<std::mutex> lock(sGate);
  return gRelay.body;
}

namespace port_http {
bool fetch(const std::string& url, std::vector<uint8_t>& out, uint64_t, std::string& error, const char*) {
  int status = 0;
  error = "couldn't connect";
  return answer(url, "", out, status) && status == 200;
}
bool post(const std::string& url, const std::string& body, const char*, std::vector<uint8_t>& out, int& status, uint64_t,
          std::string& error) {
  error = "couldn't connect";
  return answer(url, body, out, status);
}
} // namespace port_http

// ---- the game around it ----
static int sGoalOn = 1;
static PortStats sStats;
static std::string sUser;
static bool sHeldFile; // another program has the goal's file
extern "C" FILE* portKeptOpen(const char* path, const char* mode, int* read) {
  *read = sHeldFile ? 0 : 1;
  return sHeldFile ? nullptr : std::fopen(path, mode);
}
extern "C" int portKeptHeld(const char*) { return sHeldFile; }
extern "C" const char* portOnlineServices(void) { return ""; }
extern "C" const char* portOnlineRelayAt(int) { return nullptr; }
extern "C" void portCrashThreadInit(void) {}
extern "C" int* portSettingsDeclare(const char*, int, int, int) { return &sGoalOn; }
extern "C" const char* portSettingsUserPath(void) { return sUser.c_str(); }
extern "C" int portLabOn(const char*) { return 1; }
extern "C" void portDiscoverUsed(const char*) {}
extern "C" const PortStats* portStatsTotals(void) { return &sStats; }
extern "C" int portUnlockGrant(const char*) { return 0; }
extern "C" int portUnlockOwned(const char*) { return 0; }
extern "C" const char* portTr(const char* text) { return text; }
extern "C" const char* portTrGame(const char* text) { return text; }
extern "C" void portSettingsSave(void) {}
extern "C" void portSettingsAddToggle(const char*, const char*, const char*, unsigned, const char*, const char*) {}
extern "C" void portSettingsSetBelow(const char*, void (*)(int)) {}
extern "C" void portSettingsAddOverlay(void (*)(int), int (*)(const void*)) {}
// (the raid's)
extern "C" void portSettingsAddSection(const char*, const char*, const char*, unsigned, void (*)(int), const char*) {}
extern "C" void portPauseAddForm(const PortPauseForm*) {}
extern "C" void portModHostAddDraw(void (*)(void*), void*) {}
extern "C" const PortVersionInfo* portVersionSelf(void) {
  static const PortVersionInfo us = {"G8ME01", "the US release", "US", "us", "G8ME01", 0, 0, 1};
  return &us;
}

// what "Yours" shows beside it at the Box Office
static std::string yours() {
  PortPauseRow rows[PORT_GOAL_BOX_ROWS];
  const int n = portGoalBoxRows(rows, PORT_GOAL_BOX_ROWS, 0);
  for (int i = 0; i < n; i++) {
    if (rows[i].id == 2) {
      return rows[i].valueTr != nullptr ? rows[i].valueTr : rows[i].value;
    }
  }
  return "?";
}
static void settle() {
  for (int i = 0; i < 500 && sBusy; i++) {
    SDL_Delay(10);
  }
  CHECK(!sBusy);
}
static bool asked(int n) {
  for (int i = 0; i < 500 && relayAsked() < n; i++) {
    SDL_Delay(10);
  }
  return relayAsked() == n;
}

static void relay(const char* base) {
#ifdef _WIN32
  _putenv_s("TTYD_RELAY_HTTP", base);
#else
  setenv("TTYD_RELAY_HTTP", base, 1);
#endif
}

int main(int argc, char** argv) {
  sUser = argc > 1 ? argv[1] : ".";
  const std::string file = sUser + "/weekend_goal.txt", token = "0123456789abcdef";
  SDL_SaveFile(file.c_str(), ("token " + token + "\n").c_str(), token.size() + 7);
  constexpr long long week = 2970; // (a Saturday noon of it)
  const std::string now = std::to_string((week * 7 + 2) * 86400 + 43200);
  SDL_SetEnvironmentVariable(SDL_GetEnvironment(), "TTYD_GOAL_NOW", now.c_str(), true);
  relay("http://relay.test");
  const std::string goal = "goal " + std::to_string(week) + " " + std::to_string(kindOf(week)) + " 5000 ";

  // the goal's file held as the game starts: no new token over this device's own, and nothing sent without it
  sHeldFile = true;
  watch(0);
  portGoalBoxAct(2, 0);
  watch(0);
  CHECK(relayAsked() == 0 && sState.token.empty());
  sHeldFile = false;
  watch(0); // joined: counted from here
  CHECK(sState.token == token);
  for (long long& v : sStats.v) {
    v += 50;
  }
  relayHolds();
  CHECK(yours() == "50"); // (the board is looked at: its read under way)
  CHECK(asked(1));

  // Send while the board is being read: it goes once that is done, and nothing says it went before
  CHECK(portGoalBoxAct(2, 0) == nullptr);
  watch(0);
  CHECK(relayAsked() == 1 && yours() == "Sending...");
  relayAnswers(200, (goal + "10 1 1").c_str());
  settle();
  relayHolds();
  watch(0);
  CHECK(asked(2));
  CHECK(relayBody().rfind("add " + std::to_string(kindOf(week)) + " 50 ", 0) == 0);

  // it doesn't get through: not sent, and the player can send at once; the game by itself only after a while
  relayAnswers(0, "");
  settle();
  CHECK(sState.sent == 0 && yours() == "Try again");
  watch(0);
  CHECK(relayAsked() == 2);
  relayHolds();
  CHECK(portGoalBoxAct(2, 0) == nullptr);
  CHECK(asked(3) && yours() == "Sending...");

  // taken: that was the session's
  relayAnswers(200, (goal + "60 2 1").c_str());
  settle();
  CHECK(sState.sent == 50 && yours() == "Sent.");
  const char* said = portGoalBoxAct(2, 0);
  CHECK(said != nullptr && std::string(said).rfind("Sent already", 0) == 0);
  watch(0);
  CHECK(relayAsked() == 3);

  // a build with no relay: a word says so, and nothing is asked
  sSentThisRun = false;
  sSendEnd = 0;
  relay("");
  said = portGoalBoxAct(2, 0);
  CHECK(said != nullptr && std::string(said) == "This build has no relay.");
  CHECK(relayAsked() == 3 && !sSending && !sSendWanted);
  relay("http://relay.test");

  raidSends();
  std::fprintf(stderr, "relay_send_test: %d checks, %d failed\n", gChecks, gFailures);
  std::fflush(nullptr);
  std::_Exit(gFailures != 0);
}
