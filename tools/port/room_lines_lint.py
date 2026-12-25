#!/usr/bin/env python3
"""Every map Paper Cut adds on a borrowed room needs a row in Tippi's room table (kRooms,
port/src/common/pixl_tippi_pc.c), or her Tattle there is the borrowed area's ("It's so dark down here" in Star Haven).

A map of ours is a name a game room can't have (a letter after "abc_"), written whole or built as "%.3s_w%02d".
Each file that calls portModsAddHostMap must show at least one such name, so a new way of naming them is seen too.

  python tools/port/room_lines_lint.py
"""
import glob
import io
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
AREAS = "aaa|gor|tik|hei|nok|gon|win|mri|tou|usu|gra|jin|muj|dou|rsh|eki|hom|pik|bom|moo|aji|las|jon|kpa"
NAME = re.compile(r'"((?:%s)_[a-z][a-z0-9])"' % AREAS)
BUILT = re.compile(r'"%\.3s_([a-z])%02d"')


def read(path):
    with io.open(path, encoding="utf-8", errors="replace") as f:
        return f.read()


def matches(pat, name):
    return len(pat) == len(name) and all(
        c.isdigit() if p == "#" else "a" <= c <= "z" if p == "?" else c == p for p, c in zip(pat, name))


def main():
    table = re.search(r"\bkRooms\[\] = \{(.*?)\n\};", read(os.path.join(ROOT, "port/src/common/pixl_tippi_pc.c")),
                      re.S)
    if not table:
        sys.exit("room_lines_lint: kRooms not found in pixl_tippi_pc.c")
    rows = re.findall(r'^\s*\{"([^"]+)",', table.group(1), re.M)
    bad, names = [], 0
    files = []
    for top in ("port/src", "port/settings"):
        for ext in ("c", "cpp", "h"):  # (.inc: the remake object names, not maps)
            files += glob.glob(os.path.join(ROOT, top, "**", "*." + ext), recursive=True)
    for path in files:
        text = read(path)
        found = set(NAME.findall(text))
        found |= {"gon_%s00" % letter for letter in BUILT.findall(text)}
        rel = os.path.relpath(path, ROOT).replace(os.sep, "/")
        if re.search(r"^\s*portModsAddHostMap\(", text, re.M) and not found:
            bad.append("%s adds a map whose name this lint can't read" % rel)
        for name in sorted(found):
            names += 1
            if not any(matches(row, name) for row in rows):
                bad.append('%s: "%s" has no row in kRooms (pixl_tippi_pc.c): give Tippi a line there' % (rel, name))
    for line in bad:
        print("room_lines_lint: " + line)
    print("room_lines_lint: %d rows, %d map names, %d gap(s)" % (len(rows), names, len(bad)))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
