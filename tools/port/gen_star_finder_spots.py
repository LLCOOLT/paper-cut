#!/usr/bin/env python3
"""Write port/src/common/star_finder_spots.inc: where each Star Piece and Shine Sprite of the collectible tracker
(port/src/common/gameplus2_pc.c kCollectibles, by its GSWF flag) is in its room, for the Star Finder badge
(port/include/port/star_finder.h).

The places are read from the decompiled rooms' own scripts (rels/<area>/src/**/*.c): the call that makes the
thing with that flag, evt_item_entry (a Star Piece on the ground, in a bush or tree, under a panel's floor),
evt_mobj_powerupblk (a Shine Sprite's block) or evt_mobj_kururing_floor (a spin panel hiding a Star Piece), and
its x, y, z. A flag set by a scene instead (a prize, an NPC's gift) has no place and is left out. A flag made
in more than one place keeps the first, and the others are printed.

  gen_star_finder_spots.py [--check]   (--check: fail if the committed file is out of date)
"""
import argparse
import glob
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.path.join(ROOT, "port", "src", "common", "star_finder_spots.inc")
TRACKER = os.path.join(ROOT, "port", "src", "common", "gameplus2_pc.c")

CALL = re.compile(
    r"CALL\((evt_item_entry|evt_mobj_powerupblk|evt_mobj_kururing_floor),\s*STRING\(\"[^\"]*\"\),\s*"
    r"(?:(ITEM_[A-Z0-9_]+),\s*)?(-?\d+),\s*(-?\d+),\s*(-?\d+),.*?GSWF\((GSWF_[A-Z0-9_]+)\)")


def tracker_flags():
    text = open(TRACKER, encoding="utf-8").read()
    body = text[text.index("kCollectibles[] = {"):]
    body = body[:body.index("};")]
    return re.findall(r"\{\"(\w+)\", (GSWF_[A-Z0-9_]+), ([01])\}", body)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--check", action="store_true")
    args = ap.parse_args()
    places = {}
    for path in sorted(glob.glob(os.path.join(ROOT, "rels", "*", "src", "**", "*.c"), recursive=True)):
        for line in open(path, encoding="utf-8", errors="replace"):
            m = CALL.search(line)
            if not m:
                continue
            kind, _item, x, y, z, flag = m.groups()
            where = (int(x), int(y), int(z), kind)
            if flag in places:
                if places[flag][:3] != where[:3]:
                    print(f"{flag}: also at {where[:3]} ({os.path.relpath(path, ROOT)}), kept {places[flag][:3]}")
                continue
            places[flag] = where
    rows, missing = [], []
    for room, flag, sprite in tracker_flags():
        if flag not in places:
            missing.append(flag)
            continue
        x, y, z, kind = places[flag]
        # (a spin panel's Star Piece comes up from under the floor; a block's Shine Sprite sits over it)
        rows.append(f'    {{"{room}", {flag}, {sprite}, {x}, {y}, {z}}}, /* {kind} */')
    out = ("/* Made by tools/port/gen_star_finder_spots.py from the rooms' scripts (rels/AREA/src): each tracked Star Piece's\n"
           " * and Shine Sprite's room, flag, kind (1 a Shine Sprite) and place. Not edited by hand. */\n" +
           "\n".join(rows) + "\n")
    print(f"{len(rows)} places; no place (a scene's gift): {', '.join(missing) if missing else 'none'}")
    if args.check:
        old = open(OUT, encoding="utf-8").read() if os.path.exists(OUT) else ""
        if old != out:
            print("star_finder_spots.inc is out of date: run tools/port/gen_star_finder_spots.py")
            return 1
        return 0
    with open(OUT, "w", encoding="utf-8", newline="\n") as f:
        f.write(out)
    return 0


if __name__ == "__main__":
    sys.exit(main())
