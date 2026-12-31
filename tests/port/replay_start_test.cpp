// What a replay's start is told (port/settings/features/replay.cpp and, in replay_start_boards.cpp, boards.cpp, each the
// file itself): the restart never comes back, as with the memory card idle, so whatever isn't set before it is asked for
// reaches no start. Check and upload, a leaderboard run's recording, a run to watch and a video export's end are each
// asked for as the game does, and the next start's variables looked at; then the start that Check and upload made is
// played on: the run checked, sent to a made-up relay, its answer told. The export's end is said at its own start.
// And a start whose replay or race is refused: nothing of the replay's is in place, its randomizer neither, and why is
// said over the title.
//   replay_start_test <scratch folder>
#include "../../port/settings/features/replay.cpp"

#include "replay_start_test.h"

#include <condition_variable>
#include <thread>

int gFailures, gChecks;
int gBoardState, gPlaying;
unsigned gBoardFrames;

// ---- the restart: the next start's environment is taken, and the caller never goes on ----
namespace {
std::mutex sGate;
std::condition_variable sAsked;
int sRestarts;
std::string sUser;
} // namespace

extern "C" int portRestartSupported(void) { return 1; }
extern "C" void portRestartForReplay(void) {
  portReplayRestartEnv(); // (restart.cpp's restartNow: into the environment the next program gets)
  {
    std::lock_guard<std::mutex> lock(sGate);
    sRestarts++;
  }
  sAsked.notify_all();
  for (;;) {
    SDL_Delay(1000); // (this program has ended)
  }
}
bool restarts(void (*ask)()) {
  for (const char* name : {"TTYD_REPLAY_PLAY", "TTYD_REPLAY_RECORD", "TTYD_BOARD_UPLOAD", "TTYD_BOARD_ENTRY",
                           "TTYD_BOARD_RUN", "TTYD_VIDEO_DONE"}) {
    SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), name);
  }
  std::unique_lock<std::mutex> lock(sGate);
  const int before = sRestarts;
  std::thread(ask).detach();
  return sAsked.wait_for(lock, std::chrono::seconds(5), [&] { return sRestarts > before; });
}
std::string startHas(const char* name) {
  const char* v = SDL_GetEnvironmentVariable(SDL_GetEnvironment(), name);
  return v != nullptr ? v : "(none)";
}

// ---- the game around it ----
extern "C" int portStateSyncOn(void) { return 0; }
extern "C" const char* portSettingsUserPath(void) { return sUser.c_str(); }
extern "C" const char* portBuildVersion(void) { return "1.0.0"; }
extern "C" const char* portTr(const char* text) { return text; }
extern "C" const char* portTrGame(const char* text) { return text; }
extern "C" int portReplayActive(void) { return 0; }
extern "C" int portReplayPlaying(void) { return gPlaying; }
extern "C" int portReplayRecording(void) { return 0; }
extern "C" int portReplayFinished(void) { return 0; }
extern "C" int portGhostRacing(void) { return 0; }
extern "C" int portGhostHasTrack(const unsigned char* data, size_t size) {
  return size >= 8 && std::memcmp(data, "GHST", 4) == 0;
}
extern "C" int portGhostRaceBegin(const unsigned char* data, size_t size, const char*) {
  return portGhostHasTrack(data, size) && data[4] == 1; // (else damaged)
}
namespace {
std::string sRando; // the randomizer this start has
}
void portRandoSettingsForRun(const std::string& text) { sRando = text; }
extern "C" int portResumeWriteNow(void) { return 1; }
extern "C" const void* portResumeImage(int*, size_t*) {
  static const unsigned char there = 1;
  return &there;
}
extern "C" void portResumePath(char* path, size_t size, const char*, int sidecar) {
  std::snprintf(path, size, "%s/%s", sUser.c_str(), sidecar != 0 ? "resume.txt" : "resume.gci");
}
extern "C" const PortVersionInfo* portVersionSelf(void) {
  static const PortVersionInfo us = {"G8ME01", "the US release", "US", "us", "G8ME01", 0, 0, 1};
  return &us;
}
extern "C" void portSettingsAddSection(const char*, const char*, const char*, unsigned, void (*)(int), const char*) {}
extern "C" void portSettingsAddOverlay(void (*)(int), int (*)(const void*)) {}
extern "C" void portPauseAddForm(const PortPauseForm*) {}
extern "C" void portUiAddPoster(void (*)(void)) {}
namespace {
int sSeq;            // the game's sequence now (0 the logos, 1 the title, 2 the field)
std::string sPosted; // the notice posted this frame
} // namespace
extern "C" int seqGetSeq(void) { return sSeq; }
extern "C" const char* portUiGameTextMade(const char* shown) { return shown; }
extern "C" void portUiPostNotice(const char*, int, int, const char* text) { sPosted = text; }
// what a frame of the logos, then of the title, says over the game
std::string saidAtTitle() {
  sPosted.clear();
  sSeq = 0;
  drawVideoNotice();
  const std::string early = sPosted;
  sSeq = 1;
  drawVideoNotice();
  return early.empty() ? sPosted : "too early: " + early;
}

void writeRun(const std::string& path, int board, unsigned frames) {
  Replay r;
  r.version = portBuildVersion();
  r.game = "G8ME01";
  r.name = "a run";
  r.date = "2026-12-24 12:00:00";
  r.board = board;
  r.boardDone = 1;
  r.boardFrames = frames;
  CHECK(writeFile(path, encode(r)));
}
bool playsBack(const std::string& path) {
  sPlayPath = path;
  gPlaying = decode(readFile(path), sPlay) ? 1 : 0;
  return gPlaying != 0;
}

// a start that plays (races) this file: the randomizer it has before the mods, "" the player's own
std::string startHasRando(const char* env, const std::string& data) {
  const std::string path = sUser + "/replays/start.pcreplay";
  CHECK(writeFile(path, data));
  SDL_SetEnvironmentVariable(SDL_GetEnvironment(), env, path.c_str(), true);
  sRando.clear();
  sMessage.clear();
  sVideoNotice.clear();
  sPlay = Replay{};
  portReplayEarly();
  if (!sPlayReady) {
    portReplayStartup(); // (refused: it puts nothing in place and comes back)
  }
  SDL_UnsetEnvironmentVariable(SDL_GetEnvironment(), env);
  return sRando;
}
void refusedStarts() {
  const char *kPlay = "TTYD_REPLAY_PLAY", *kRace = "TTYD_GHOST_RACE";
  Replay whole;
  whole.version = portBuildVersion();
  whole.game = "G8ME01";
  whole.hasRando = true;
  whole.rando = "its own seed";
  whole.ghost = std::string("GHST\1\0\0\0", 8) + std::string(12, '\0'); // (no rooms, no animations, no samples)
  CHECK(startHasRando(kPlay, encode(whole)) == whole.rando);
  CHECK(startHasRando(kRace, encode(whole)) == whole.rando);
  Replay r = whole; // a damaged ghost, or none
  r.ghost[4] = 2;
  CHECK(startHasRando(kRace, encode(r)).empty() && sMessage == "This file isn't a replay, or isn't whole.");
  CHECK(saidAtTitle() == sMessage);
  r.ghost.clear();
  CHECK(startHasRando(kRace, encode(r)).empty());
  CHECK(startHasRando(kPlay, encode(r)) == whole.rando);
  r = whole; // another release's disc
  r.game = "G8MJ01";
  CHECK(startHasRando(kRace, encode(r)).empty() && saidAtTitle().find("another release's disc (G8MJ01)") != std::string::npos);
  CHECK(startHasRando(kPlay, encode(r)).empty() && saidAtTitle().find("another release's disc (G8MJ01)") != std::string::npos);
  r = whole; // another release's game: its ghost can be raced
  r.version = "0.6.0";
  r.logic = PORT_GAME_LOGIC - 1;
  CHECK(startHasRando(kPlay, encode(r)).empty() && saidAtTitle().find("Paper Cut 0.6.0 plays it.") != std::string::npos);
  CHECK(startHasRando(kRace, encode(r)) == whole.rando && saidAtTitle().empty());
  r = whole; // the chapters its loads went on in: kept, a file without any as before 1.0
  r.chapters = std::string("\0\x21", 2);
  Replay back, none;
  CHECK(decode(encode(r), back) && back.chapters == r.chapters);
  CHECK(encode(r).compare(0, encode(whole).size(), encode(whole)) == 0 && decode(encode(whole), none) && none.chapters.empty());
  const std::string data = encode(whole); // cut off
  CHECK(startHasRando(kPlay, data.substr(0, data.size() / 3)).empty());
  CHECK(saidAtTitle() == "This file isn't a replay, or isn't whole.");
}

int main(int argc, char** argv) {
  sUser = std::string(argc > 1 ? argv[1] : ".") + "/replay_start_test_user";
  SDL_CreateDirectory((sUser + "/replays").c_str());
  SDL_RemovePath((sUser + "/replays/checked.txt").c_str());
  CHECK(writeFile(sUser + "/resume.gci", "a save") && writeFile(sUser + "/resume.txt", "1 area=x\n"));

  // a leaderboard's run: recorded from where he is, for its board
  CHECK(restarts([] { portReplayRestartForBoard(PORT_BOARD_CHAPTER_1 + 2, "Chapter 3"); }));
  CHECK(startHas("TTYD_BOARD_RUN") == std::to_string(PORT_BOARD_CHAPTER_1 + 2));
  CHECK(startHas("TTYD_REPLAY_RECORD") == "1" && startHas("TTYD_LOAD_SAVE") == sUser + "/resume.gci");
  CHECK(startHas("TTYD_LOAD_SAVE_SLOT") == "1");
  // a board's run to watch: its check is told to the relay
  CHECK(restarts([] { portReplayRestartPlay("x.pcreplay", "TTYD_BOARD_ENTRY", "2:abc"); }));
  CHECK(startHas("TTYD_REPLAY_PLAY") == "x.pcreplay" && startHas("TTYD_BOARD_ENTRY") == "2:abc");
  CHECK(startHas("TTYD_BOARD_RUN") == "(none)"); // (nothing left of the restart before)

  boards();
  refusedStarts();

  // a video export over: its end is said at the next start, once, whatever it was
  gPlaying = 0;
  CHECK(restarts([] { portReplayLeaveWith("TTYD_VIDEO_DONE", "ok\tC:/v/run.mp4"); }));
  CHECK(startHas("TTYD_VIDEO_DONE") == "ok\tC:/v/run.mp4" && startHas("TTYD_LOAD_SAVE") == sUser + "/resume.gci");
  videoResult();
  CHECK(sVideoNotice == "Video saved: C:/v/run.mp4" && sVideoFolder == "C:/v" && sMessage == sVideoNotice);
  CHECK(saidAtTitle().empty()); // (once in the field: over the title it lay on the logo)
  CHECK(startHas("TTYD_VIDEO_DONE") == "(none)");
  sVideoNotice.clear();
  videoResult();
  CHECK(sVideoNotice.empty());
  CHECK(restarts([] { portReplayLeaveWith("TTYD_VIDEO_DONE", "fail\tThe disk is full."); }));
  videoResult();
  CHECK(sVideoNotice == "The video couldn't be exported: The disk is full.");
  CHECK(restarts([] { portReplayLeaveWith("TTYD_VIDEO_DONE", "cancel"); }));
  videoResult();
  CHECK(sVideoNotice == "The video export was cancelled.");

  std::printf("replay_start_test: %d checks, %d failed\n", gChecks, gFailures);
  std::fflush(stdout);
  std::_Exit(gFailures != 0); // (the callers that wait for good go with it)
}
