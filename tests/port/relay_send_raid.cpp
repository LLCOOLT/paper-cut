// relay_send_test's raid: raid.cpp itself, its clear sent through the made-up relay.
#include "../../port/settings/features/raid.cpp"

#include "relay_send_test.h"

#include <SDL3/SDL.h>

namespace {
bool busy() {
  std::lock_guard<std::mutex> lock(sLock);
  return sBusy;
}
void settle() {
  for (int i = 0; i < 500 && busy(); i++) {
    SDL_Delay(10);
  }
  CHECK(!busy());
}
} // namespace

void raidSends() {
  PortRaidResult r{};
  r.serial = 7;
  std::snprintf(sName, sizeof(sName), "Party");
  const int before = relayAsked();
  relayAnswers(0, "");
  askBoard(2970, &r);
  settle();
  CHECK(relayAsked() == before + 1 && sSentSerial != r.serial); // not reached: Send our clear stays
  relayAnswers(200, "Too many requests");
  askBoard(2970, &r);
  settle();
  CHECK(sSentSerial != r.serial); // nor by an answer that isn't the board's
  relayAnswers(200, "raid 2970 1 4\n");
  askBoard(2970, nullptr);
  settle();
  CHECK(sBoardClears == 4 && sSentSerial != r.serial); // a look at the board sends nothing
  relayAnswers(200, "raid 2970 1 5 2\n1 9 100 2 A G8ME01\n2 10 100 2 Party G8ME01\n");
  askBoard(2970, &r);
  settle();
  CHECK(sYourRank == 2 && sSentSerial == r.serial);
}
