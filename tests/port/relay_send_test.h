// relay_send_test's two files: the made-up relay, the checks (relay_send_test.cpp)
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

struct FakeRelay {
  bool open = true;
  int status = 0, asked = 0; // (0: not reached)
  std::string text, url, body;
};
extern FakeRelay gRelay;
void relayAnswers(int status, const char* text); // what it says now, to what waits too
void relayHolds();                               // it answers nothing before that
int relayAsked();
std::string relayBody();
void raidSends(); // relay_send_raid.cpp
