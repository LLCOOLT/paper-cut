#!/usr/bin/env python3
"""A file another program holds is asked for again and again, and what was won meanwhile stays.

portKeptOpen (port/include/port/file_write.h) answers NULL and "not read" for a file that is there and can't be opened
now; its reader comes back to it at each use, once a second, until it can be. A reader that empties its table before it
opens the file threw away, each time, what the player had won since the last (a course's best time, a medal): the table
is only given what the file has once it is open, beside what is there. This lint (ctest kept_lint) fails when a function
that calls portKeptOpen sets a file-wide table, count or best to nothing before that call.

  python tools/port/kept_lint.py [repo root]
  python tools/port/kept_lint.py --self-test
"""
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from leaving_lint import bare  # noqa: E402

# what is emptied there on purpose
FINE = {
    ("port/src/aurora/daily_aurora.c", "sFrames"): "another day's; the held day's own stay",
    ("port/src/aurora/daily_aurora.c", "sDone"): "the same",
    ("port/src/aurora/daily_aurora.c", "sHeldDate"): "set again when the file is held",
    ("port/src/common/gameplus2_pc.c", "sFile"): "the save slot's: nothing is noted while its file is unread (fileLoad)",
    ("port/src/aurora/save_sync_aurora.c", "sStateCount"): "read afresh for each sync: a save both sides have is noted again",
    ("port/src/common/shared_storage_pc.c", "sBox"): "nothing goes in or out while its file is unread (portStorageUnread)",
}

CLEARS = re.compile(r"\bmemset\s*\(\s*&?\s*(s[A-Z]\w*)\s*,\s*0\b|(?<![\w.>])(s[A-Z]\w*)\s*=\s*(?:s[A-Z]\w*\s*=\s*)*(?:0|-1)\s*;")


def look(name, text):
    finds = []
    text = bare(text)
    for m in re.finditer(r"\bportKeptOpen\s*\([^;]*?,\s*&?\s*(\w[\w.]*)\s*\)", text):
        began = text.rfind("\n}", 0, m.start()) + 1
        body = text[began:m.start()]
        if re.search(r"\bportKeptOpen\s*\([^)]*\)\s*\{", text[m.start():m.end() + 3]):
            continue  # (its own definition)
        for c in CLEARS.finditer(body):
            what = c[1] or c[2]
            if what != m[1] and (name, what) not in FINE:
                line = text.count("\n", 0, began + c.start()) + 1
                finds.append("%s:%d: %s is emptied before its file is open: held by another program, it is asked for "
                             "again, and what was won meanwhile is gone" % (name, line, what))
    return finds


def self_test():
    bad = [
        "static void records(void) {\n  sRead = 1;\n  memset(sBest, 0, sizeof(sBest));\n  f = portKeptOpen(p, \"r\", &sRead);\n}\n",
        "static void looks(void) {\n  sCount = 0;\n  if ((f = portKeptOpen(p, \"r\", &sLooksRead)) == NULL) {\n}\n",
    ]
    good = [
        "static void records(void) {\n  sRead = 0;\n  f = portKeptOpen(p, \"r\", &sRead);\n  sCount = 0;\n}\n",
        "static void other(void) {\n  sCount = 0;\n}\nstatic void records(void) {\n  f = portKeptOpen(p, \"r\", &sRead);\n}\n",
    ]
    wrong = [t for t in bad if not look("bad", t)] + [t for t in good if look("good", t)]
    for t in wrong:
        print("self-test: judged wrongly:\n" + t)
    print("kept_lint: self-test %s" % ("FAILED" if wrong else "ok"))
    return 1 if wrong else 0


def main():
    if "--self-test" in sys.argv:
        return self_test()
    root = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
    finds, n = [], 0
    for folder in ("port/src", "port/settings"):
        for at, _, files in os.walk(os.path.join(root, folder)):
            for f in files:
                if f.endswith((".c", ".cpp", ".inc")):
                    path = os.path.join(at, f)
                    with open(path, encoding="utf-8", errors="replace") as h:
                        text = h.read()
                    if "portKeptOpen" in text:
                        finds += look(os.path.relpath(path, root).replace("\\", "/"), text)
                        n += 1
    print("\n".join(finds))
    print("kept_lint: %d files, %d finds" % (n, len(finds)))
    return 1 if finds else 0


if __name__ == "__main__":
    sys.exit(main())
