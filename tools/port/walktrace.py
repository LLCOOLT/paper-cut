#!/usr/bin/env python3
"""Read a run's [walktrace] lines ($TTYD_REMAKE_WALK_TRACE=1, remake_3d.cpp): the field characters drawn with
Remake characters, one line a draw:

  [walktrace] d <draw frame> i <pose> <GameCube file> <GameCube animation> gc <its frame> -> <clip> <frame shown>/<the
  clip's length>[ clock] at <x> <y> <z>

and say, per character, how its looping clip ran: the draws it was walking (moving between draws), and the cuts, a
looping clip's frame going back before it reached its own end (begun again mid-cycle: the feet jump and slide back,
"npc buffer when walking"). A clip played by the pose's own clock ("clock") wraps at its own length only.

  walktrace.py LOG [LOG ...]     a summary per log; exit 1 when a log has no [walktrace] lines
"""
import re
import sys
from collections import defaultdict

LINE = re.compile(r"^\[walktrace\] d (\d+) i (-?\d+) (\S+) (\S+) gc ([0-9.]+) -> (\S+) ([0-9.]+)/([0-9.]+)( clock)? "
                  r"at (-?[0-9.]+) (-?[0-9.]+) (-?[0-9.]+)")


def read(path):
    rows = defaultdict(list)  # (pose, file) -> [(draw, gcName, gcFrame, clip, shown, length, clock, x, z)]
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            m = LINE.match(line)
            if m:
                d, i, fl, gc, gf, clip, sh, ln, clk, x, _y, z = m.groups()
                rows[(int(i), fl)].append((int(d), gc, float(gf), clip, float(sh), float(ln), clk is not None,
                                           float(x), float(z)))
    return rows


def summary(path):
    rows = read(path)
    if not rows:
        print(f"{path}: no [walktrace] lines")
        return False
    total_draws = total_walk = total_cuts = 0
    out = []
    for (pose, fl), seq in sorted(rows.items()):
        seq.sort()
        walk = cuts = 0
        clips = set()
        for a, b in zip(seq, seq[1:]):
            if b[0] != a[0] + 1 or a[3] != b[3]:
                continue  # (not the next draw, or another clip: a change, not a cut)
            moved = ((b[7] - a[7]) ** 2 + (b[8] - a[8]) ** 2) ** 0.5
            if moved > 0.05:
                walk += 1
            length = b[5]
            if length > 2 and b[4] < a[4] - 0.5 and a[4] < length - 2.5:
                cuts += 1  # (back before the clip's own end: begun again mid-cycle)
            clips.add(a[3])
        total_draws += len(seq)
        total_walk += walk
        total_cuts += cuts
        if walk or cuts:
            out.append(f"  pose {pose} {fl}: {len(seq)} draws, {walk} moving, {cuts} cuts mid-cycle; clips "
                       f"{', '.join(sorted(clips))}")
    print(f"{path}: {len(rows)} characters, {total_draws} draws, {total_walk} of them moving, "
          f"{total_cuts} cuts mid-cycle")
    for o in out[:40]:
        print(o)
    return True


def main(argv):
    if not argv:
        print(__doc__)
        return 2
    ok = True
    for p in argv:
        ok = summary(p) and ok
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
