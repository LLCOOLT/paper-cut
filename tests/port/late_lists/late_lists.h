// late_lists_test: a list of the player's that another program holds as it is first asked for (late_lists_test.cpp)
#pragma once
#include <cstdio>
#include <functional>
#include <string>

extern int gFailures, gChecks;
#define CHECK(c)                                                                                                       \
  do {                                                                                                                 \
    gChecks++;                                                                                                         \
    if (!(c)) {                                                                                                        \
      gFailures++;                                                                                                     \
      std::printf("%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c);                                                \
    }                                                                                                                  \
  } while (0)

// file, of the user folder, has this text and is held; meanwhile: the player plays on (nothing goes over it); then it can
// be read, and look asks for it once more. What the file has then
std::string late(const char* file, const std::string& has, const std::function<void()>& meanwhile,
                 const std::function<void()>& look);
inline bool lines(const std::string& text, const char* line) {
  return ("\n" + text).find("\n" + std::string(line) + "\n") != std::string::npos;
}

void lateModes();
void lateWeek();
void lateNotes();
void lateModNotes();
void lateLoops();
void latePacks();
void latePlaces();
void lateMail();
