// late_lists_test: the modes' bests (modes.txt) and the boss modes' records (modes2.txt)
#include "../../../port/settings/features/modes.cpp"
#include "late_lists.h"

void lateModes() {
  std::string now = late("modes.txt", "rush0 900\nrush1 500\nrush2_1 0\npit 4\n", [] {
    readBests();
    sBestRush[0] = 700;
    sBestRush[1] = 800;
    sBestRush2[0] = 600;
    sBestRound = 3;
    writeBests();
  }, readBests);
  CHECK(lines(now, "rush0 700") && lines(now, "rush1 500") && lines(now, "rush2_1 600") && lines(now, "pit 4"));
  now = late("modes2.txt", "boss.1 1 5000 4\nboss.2 1 100 2\npit 7 30 0\nsplit.1 400 0 0\n", [] {
    readRecs();
    sRec["boss.1"] = {2, 4000, 6};
    sRec["boss.3"] = {4, 10, 1};
    sRec["pit"] = {7, 20, 0};
    sRec["split.1"] = {300, 0, 0};
    writeRecs();
  }, readRecs);
  CHECK(lines(now, "boss.1 3 4000 4") && lines(now, "boss.2 1 100 2") && lines(now, "boss.3 4 10 1") &&
        lines(now, "pit 7 30 0") && lines(now, "split.1 300 0 0"));
}
