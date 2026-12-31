// late_lists_test: the mods each save was made with (mod_notes.txt)
#include "../../../port/settings/features/mod_notes.cpp"
#include "late_lists.h"

void lateModNotes() {
  const std::string now = late("mod_notes.txt", "f1\tone\t1.0\ts\tOne\nf1\ttwo\t\to\tTwo\nf2\t-\nf3\tone\t1.0\ts\tOne\n", [] {
    notes()["f3"] = {Note{"three", "2.0", "Three", true}};
    write();
  }, [] { notes(); });
  CHECK(lines(now, "f1\tone\t1.0\ts\tOne") && lines(now, "f1\ttwo\t\to\tTwo") && lines(now, "f2\t-") &&
        lines(now, "f3\tthree\t2.0\ts\tThree") && !lines(now, "f3\tone\t1.0\ts\tOne"));
}
