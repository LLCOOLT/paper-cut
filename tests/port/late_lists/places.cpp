// late_lists_test: the places' music (place_music.txt) and the friends' letter addresses (mail.txt)
#include "late_lists.h"

#include "../../../port/settings/file_util.h"
#include "port/file_pc.h"
#include "port/place_music.h"
#include "port/settings.h"

#include <cstdlib>

extern "C" {
const char* lateMailFile(void);
void lateMailLook(void);
void lateMailMeanwhile(void);
}

void latePlaces() {
  const auto look = [] { portPlaceMusicPicked(0, "BGM_STG1_NOK1"); };
  const std::string now =
      late("place_music.txt", "pm64 BGM_STG1_NOK1 = 5\npm64 BGM_STG1_HEI1 = 6\nspm BGM_STG0_GOR1 = song\n", [] {
        portPlaceMusicSet(0, "BGM_STG1_NOK1", "7");
        portPlaceMusicSet(0, "BGM_STG5_MUJ1", "=");
      }, look);
  CHECK(lines(now, "pm64 BGM_STG1_NOK1 = 7") && lines(now, "pm64 BGM_STG1_HEI1 = 6") &&
        lines(now, "pm64 BGM_STG5_MUJ1 = =") && lines(now, "spm BGM_STG0_GOR1 = song"));
}

void lateMail() {
  const std::string file = lateMailFile();
  portMkdir((std::string(portSettingsUserPath()) + "/" + file.substr(0, file.find('/'))).c_str());
  const std::string now = late(file.c_str(),
                               "AAAAAAAA DDDDDDDD\nEEEEEEEE FFFFFFFF\nHHHHHHHH JJJJJJJJ\nKKKKKKKK MMMMMMMM\n- GGGGGGGG\n"
                               "- QQQQQQQQ\n",
                               lateMailMeanwhile, lateMailLook);
  CHECK(lines(now, "AAAAAAAA BBBBBBBB") && lines(now, "EEEEEEEE FFFFFFFF") && lines(now, "- GGGGGGGG") &&
        lines(now, "- CCCCCCCC") && !lines(now, "AAAAAAAA DDDDDDDD"));
  CHECK(lines(now, "- JJJJJJJJ") && !lines(now, "HHHHHHHH JJJJJJJJ")); // (removed: nothing more from theirs)
  CHECK(lines(now, "NNNNNNNN MMMMMMMM") && !lines(now, "- MMMMMMMM") && !lines(now, "KKKKKKKK MMMMMMMM"));
  CHECK(lines(now, "PPPPPPPP QQQQQQQQ") && !lines(now, "- QQQQQQQQ")); // (friends again: their letters come)
}
