// late_lists_test: the texture packs turned off (texture_packs.txt)
#include "../../../port/settings/features/texture_packs.cpp"
#include "late_lists.h"

void latePacks() {
  const std::string now = late("texture_packs.txt", "off one\noff two\n", [] {
    setPackOn("two", true);
    setPackOn("three", false);
  }, readState);
  CHECK(lines(now, "off one") && lines(now, "off three") && !lines(now, "off two"));
}
