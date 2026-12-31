#!/usr/bin/env python3
"""Compares two recordings of battle moves, frame by frame ($TTYD_MOVE_TRACE=1, story_test_aurora.c).

    python tools/port/move_trace.py OLD_LOG NEW_LOG [--near 0.5] [--all]

Each move of the two logs, in order: its length, and for every unit the first frame where its place, offsets, turn,
scale, facing, HP or PM64 row differ and by how much at most; then the sounds started and the hits, in order with
their frame. "same" when nothing differs by more than --near (units, degrees; scale a hundredth of it).
"""
import argparse
import re
import sys

USED = re.compile(r"^\[movesweep\] (.*?): used$")
TOOK = re.compile(r"^\[movesweep\] .*?: the move took (\d+) frames")
LINE = re.compile(r"^\[movetrace\] (\d+) (\d+)/(\d+) (.*)$")
SOUND = re.compile(r"^\[(?:sfx log|pm64sfx)\] (?:frame \d+: )?(.*?)(?:, delay \d+ ms)?(?: \(retrace \d+\))?$")
AMBIENT = re.compile(r"SFX_AMB_|_WAIT1")  # (the room's own, at random)
HIT = re.compile(r"^\[pm64\] (\S+'s move \d+ hit .*)$")
NAMES = {"p": "place", "o": "offset", "d": "display offset", "r": "turn", "t": "turn offset", "s": "scale",
         "f": "facing", "h": "HP", "a": "row", "v": "row over it"}


def read(path):
    """[{name, length, units: {unit: {frame: {field: (numbers)}}}, events: [(frame, text)]}]"""
    moves, cur, at = [], None, 0
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            line = line.rstrip("\r\n")
            m = USED.match(line)
            if m:
                cur, at = {"name": m.group(1), "length": None, "units": {}, "events": []}, 0
                moves.append(cur)
                continue
            if cur is None:
                continue
            m = TOOK.match(line)
            if m:
                cur["length"] = int(m.group(1))
                cur = None
                continue
            m = LINE.match(line)
            if m:
                at = int(m.group(1))
                fields = {w[0]: tuple(float(x) for x in w[1:].split(",")) for w in m.group(4).split()}
                cur["units"].setdefault(m.group(2) + "/" + m.group(3), {})[at] = fields
                continue
            m = HIT.match(line)
            if m:
                cur["events"].append((at, "hit: " + m.group(1)))
                continue
            m = SOUND.match(line)
            if m and not AMBIENT.search(m.group(1)):
                cur["events"].append((at, "sound: " + re.sub(r" \(slot \d+\)", "", m.group(1))))
    return moves


def filled(frames, last):
    """every frame's fields (a line stands until the next)"""
    out, now = [], None
    for i in range(last + 1):
        now = frames.get(i, now)
        out.append(now)
    return out


def compare(a, b, near):
    out = []
    if a["length"] != b["length"]:
        out.append("length %s -> %s frames" % (a["length"], b["length"]))
    last = max([0] + [k for m in (a, b) for u in m["units"].values() for k in u])
    for unit in sorted(set(a["units"]) | set(b["units"])):
        x, y = filled(a["units"].get(unit, {}), last), filled(b["units"].get(unit, {}), last)
        for key, what in NAMES.items():
            first, most, count = None, 0.0, 0
            for i, (p, q) in enumerate(zip(x, y)):
                if p is None and q is None:
                    continue
                if p is None or q is None or len(p[key]) != len(q[key]):
                    d = float("inf")
                else:
                    d = max(abs(s - t) for s, t in zip(p[key], q[key]))
                    if key == "r":  # (a turn is the same however often it went round)
                        d = max(abs((s - t + 180) % 360 - 180) for s, t in zip(p[key], q[key]))
                if d > (near / 100 if key == "s" else 0 if key in "fha" else near):
                    first = i if first is None else first
                    most, count = max(most, d), count + 1
            if first is not None:
                out.append("%s: %s differs from frame %d, %d frames, by up to %.3g" % (unit, what, first, count, most))
    ea, eb = a["events"], b["events"]
    if [t for _, t in ea] != [t for _, t in eb]:
        ta, tb = [t for _, t in ea], [t for _, t in eb]
        gone = [e for e in ea if ta.count(e[1]) > tb.count(e[1])]
        new = [e for e in eb if tb.count(e[1]) > ta.count(e[1])]
        out.append("sounds and hits: only old %s; only new %s" % (gone[:6], new[:6]))
    else:
        off = [(p[0], q[0], p[1]) for p, q in zip(ea, eb) if abs(p[0] - q[0]) > 1]
        if off:
            out.append("sounds and hits at other frames: %s" % off[:6])
    return out


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("old")
    p.add_argument("new")
    p.add_argument("--near", type=float, default=0.5)
    p.add_argument("--all", action="store_true", help="the moves that are the same too")
    a = p.parse_args()
    old, new = read(a.old), read(a.new)
    bad = 0
    if not old or [m["name"] for m in old] != [m["name"] for m in new]:
        print("the moves aren't the same ones: %s / %s" % ([m["name"] for m in old], [m["name"] for m in new]))
        bad = 1
    for x, y in zip(old, new):
        d = compare(x, y, a.near)
        bad += bool(d)
        if d or a.all:
            print("%s: %s" % (x["name"], "same (%s frames)" % x["length"] if not d else ""))
            for line in d:
                print("  " + line)
    print("%d moves, %d differ" % (min(len(old), len(new)), bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
