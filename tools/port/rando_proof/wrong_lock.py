"""Seeds that lock when the one Steeple Key in hand goes into the wrong lock.

The open world's two Steeple Keys are one kind, and the steeple has two locks: the hall's north door (jin_00, story 199:
Doopliss's first battle, and with it the Superbombomb, Vivian and the Ruby Star) and the parrot room's (jin_08), which asks
for no story step. The logic counts the north door with one key. With Vivian from elsewhere (jin_10's gate) and the Super
Boots (jin_11's floor) the parrot room can be entered first. A seed is counted when the other key can then only be had past
the north door. The game's cure (jin_08's lock leaves the key while the north door is shut) is looked for in the sources:
with it there such a seed doesn't lock, and only how many it saves is said.

    python wrong_lock.py <dump exe> <first> <count> [dump's options...]      # exit 1 if there is any that locks"""
import json
import os
import re
import sys

import verdict as v

KEY = "Steeple Key"
NEVER = ["of", 1]


ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "..")


def cured():
    """jin_08's lock leaves Mario the key below story 199: the padlock asks before it takes one, the room's script takes
    no second, and the answer is by the room and the north door's step"""
    def src(*path):
        text = open(os.path.join(ROOT, *path), encoding="utf-8").read()
        return re.sub(r"\s+", " ", re.sub(r"/\*.*?\*/|//[^\n]*", " ", text, flags=re.S))
    return ("if (!portOpenLockKeepsKey(item)) #endif pouchRemoveItem((ItemType)item);" in src("src", "event", "evt_mobj.c")
            and "CALL(portEvtOpenSteepleKeyKept, LW(1))" in src("rels", "jin", "src", "jin_08.c")
            and 'isMap("jin_08") && trackOf(0) == 4 && trackValue(4) < STORY_STG4_09_05_LOCK;'
            in src("port", "src", "common", "open_world_pc.c"))


def both(r):
    if r[0] == "has" and r[1] == KEY:
        return ["has", KEY, 2]
    return [both(x) if isinstance(x, list) else x for x in r]


def solve(L, at, opts, change):
    kept = dict(L.places)
    for p in change:
        z = kept[p]
        r = change[p]
        L.places[p] = (z[0], v.rule(r), z[2], z[3], r)
    s = v.Seed(L, at, opts[1], opts[2]).solve()
    L.places.update(kept)
    return s


def main(exe, first, count, opts):
    nums = [int(x, 0) for x in opts] + [0] * 9
    n, bad = 0, []
    for d, L, x in v.seeds(exe, first, count, opts):
        if not x["ok"]:
            continue
        n += 1
        at, end = {p: i for p, i, _ in x["at"]}, L.R.index(v.END)
        north = [p for p in L.places if '"' + KEY + '"' in json.dumps(L.places[p][4])]
        if end in solve(L, at, nums, {p: both(L.places[p][4]) for p in north}).G:
            continue
        t = solve(L, at, nums, {p: NEVER for p in north})  # what is had before the north door
        if L.R.index("Creepy Steeple") in t.G and t.H[KEY] == 1 and t.H["Vivian"] and t.H["Progressive Boots"] >= 2:
            bad.append((x["seed"], [p for p, i in at.items() if i in L.items and L.items[i][0] == KEY and p not in t.P]))
    ok = cured()
    print("open seeds %d-%d, options %s: %d, LOCKED by the wrong lock %d%s; the other key lies at" % (
        first, first + count - 1, " ".join(opts), n, 0 if ok else len(bad),
        " (%d without the game's cure)" % len(bad) if ok else ""), bad[:6])
    return bool(bad) and not ok


if __name__ == "__main__":
    sys.exit(main(sys.argv[1], int(sys.argv[2]), int(sys.argv[3]), sys.argv[4:]))
