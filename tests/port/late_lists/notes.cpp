// late_lists_test: which paper notes are the player's, and the ones he rated (notes.txt)
#include "../../../port/settings/features/notes.cpp"
#include "late_lists.h"

void lateNotes() {
  const std::string now = late("notes.txt", "mine aaaa\nmine bbbb\nrated cccc 1\nrated dddd 1\n", [] {
    readOwn();
    sMine.push_back("eeee");
    sRated["cccc"] = -1;
    writeOwn();
  }, readOwn);
  CHECK(lines(now, "mine aaaa") && lines(now, "mine bbbb") && lines(now, "mine eeee") && lines(now, "rated cccc -1") &&
        lines(now, "rated dddd 1"));
}
