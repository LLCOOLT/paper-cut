// late_lists_test: this week's bests and the days in a row (this_week.txt)
#include "../../../port/settings/features/this_week.cpp"
#include "late_lists.h"

void lateWeek() {
  const std::string now = late("this_week.txt", "raid 10 5 900\ndaily 20261225 4000\nstreak 100 6 9 -1\n", [] {
    readBest();
    sBest.raidWeek = 10;
    sBest.raidTurns = 4;
    sBest.raidFrames = 950;
    sBest.dailyDate = 20261225;
    sBest.dailyFrames = 5000;
    streakOn(101); // (the day after the file's)
    writeBest();
  }, readBest);
  CHECK(lines(now, "raid 10 4 950") && lines(now, "daily 20261225 4000") && lines(now, "streak 101 7 9 -1"));
}
