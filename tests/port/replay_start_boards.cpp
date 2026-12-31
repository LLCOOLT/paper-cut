// replay_start_test's leaderboards: boards.cpp itself, from its Start menu row to the relay's answer.
#include "../../port/settings/features/boards.cpp"

#include "replay_start_test.h"

// ---- the relay ----
namespace {
std::mutex sGate;
std::string sPostUrl, sPostBody;
int sPosts;
std::string posted() {
  std::lock_guard<std::mutex> lock(sGate);
  return sPostUrl;
}
std::string told() {
  std::lock_guard<std::mutex> lock(sLock);
  return sNews;
}
bool busy() {
  std::lock_guard<std::mutex> lock(sLock);
  return sBusy;
}
} // namespace
namespace port_http {
bool fetch(const std::string&, std::vector<uint8_t>&, uint64_t, std::string& error, const char*) {
  error = "couldn't connect"; // (the board read again after: not what is looked at)
  return false;
}
bool post(const std::string& url, const std::string& body, const char*, std::vector<uint8_t>& out, int& status, uint64_t,
          std::string&) {
  std::lock_guard<std::mutex> lock(sGate);
  sPosts++;
  sPostUrl = url;
  sPostBody = body;
  const std::string answer = "ok id 2\n";
  out.assign(answer.begin(), answer.end());
  status = 200;
  return true;
}
} // namespace port_http

// ---- the game around it ----
extern "C" const char* portOnlineServices(void) { return "wss://relay.test"; }
extern "C" const char* portOnlineRelayAt(int) { return nullptr; }
extern "C" const char* portOnlineMenuName(void) { return "A name"; }
extern "C" void portCrashThreadInit(void) {}
extern "C" int portLabOn(const char*) { return 1; }
extern "C" int portGame50Hz(void) { return 0; }
extern "C" int* portSettingsFind(const char*) { return nullptr; }
extern "C" const char* portBoardKey(int) { return "bossrush-mid"; }
extern "C" int portBoardRunState(void) { return gBoardState; }
extern "C" unsigned portBoardRunFrames(void) { return gBoardFrames; }
extern "C" const char* portBoardRunWhy(void) { return nullptr; }
extern "C" int portPlaybillMenuUp(void) { return 0; }
int gPortCompanionMenu;

void boards() {
  const std::string path = replayDir() + "/run.pcreplay";
  writeRun(path, PORT_BOARD_RUSH_MID, 4321);
  sPicked = PORT_BOARD_RUSH_MID;
  listRuns();
  CHECK(sRuns.size() == 1);

  // Check and upload, from the Start menu's row: the next start plays the run and is to send it
  CHECK(restarts([] { boardAct(kRowRuns, 0); }));
  CHECK(startHas("TTYD_REPLAY_PLAY") == path && startHas("TTYD_BOARD_UPLOAD") == "1");

  // that start: the run plays, nothing goes out before its end, then it does, and the place it got is told
  CHECK(playsBack(startHas("TTYD_REPLAY_PLAY")));
  gBoardState = PORT_BOARD_RUN_RUNNING;
  playbackFrame();
  CHECK(posted().empty() && checkedOf(path).empty());
  gBoardState = PORT_BOARD_RUN_DONE;
  gBoardFrames = 4321;
  playbackFrame();
  for (int i = 0; i < 500 && (busy() || told().find("Uploaded") == std::string::npos); i++) {
    SDL_Delay(10);
  }
  CHECK(checkedOf(path) == "ok");
  CHECK(posted().find("https://relay.test/board?board=bossrush-mid&game=G8ME01") == 0);
  CHECK(posted().find("&frames=4321&name=A%20name") != std::string::npos);
  CHECK(told() == "Uploaded: number 2 on the board.");
  // (what went is the run itself, one the next player's game can play)
  std::string bytes;
  CHECK(inflateAll(reinterpret_cast<const uint8_t*>(sPostBody.data()), sPostBody.size(), bytes, 1 << 20));
  const std::string back = replayDir() + "/back.tmp";
  int board = -1;
  unsigned frames = 0;
  bool done = false;
  std::string name, date, game, version;
  CHECK(portfile::writeAll(back, bytes.data(), bytes.size()));
  CHECK(port_replay::boardRun(back, board, frames, done, name, date, game, version));
  CHECK(board == PORT_BOARD_RUSH_MID && frames == 4321 && done && name == "a run");
  playbackFrame();
  CHECK(sPosts == 1); // (once)
}
