// replay_start_test's two files: the made-up restart, the checks (replay_start_test.cpp)
#pragma once
#include <cstdio>
#include <string>

extern int gFailures, gChecks;
#define CHECK(c)                                                                 \
  do {                                                                           \
    gChecks++;                                                                   \
    if (!(c)) {                                                                  \
      gFailures++;                                                               \
      std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); \
    }                                                                            \
  } while (0)

extern int gBoardState, gPlaying; // the board's run as the game has it (PORT_BOARD_RUN_*), a replay plays
extern unsigned gBoardFrames;     // and its time
bool restarts(void (*ask)());     // ask, on a thread of its own as it never comes back: a restart was asked for
std::string startHas(const char* name); // what the next start is given, "(none)"
void writeRun(const std::string& path, int board, unsigned frames); // a finished run's replay
bool playsBack(const std::string& path); // the start that plays it (portReplayStartup's part of it)
void boards();                           // replay_start_boards.cpp
