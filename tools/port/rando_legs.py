#!/usr/bin/env python3
"""The ways through rooms the randomizer's walk can't find itself, taken from the story chain's own run.

    python tools/port/full_run.py --exe GAME --iso DISC --out RUN --env TTYD_INPUT_AT=1     (a test build)
    python tools/port/rando_legs.py RUN... --out tests/port/rando_legs

The log says before each step where Mario stood. A visit is a room's steps from where he had control to the step
that took him out of it. For each door left by, the shortest visit without a story step is written as
<room>.<door>.1.txt, .2 ...: the same way from later and later points in it, the last first, so the walk plays
the shortest bit it can walk to the start of. A hand-written <room>.<door>.txt is never touched. The files hold
steps (stick moves, waits) and no game data."""
import argparse
import glob
import os
import re

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
STEP = re.compile(r"\[input\] frame \d+: (.*)$")
AT = re.compile(r"\[input\] at (\S+) (-?\d+) (-?\d+) (-?\d+) story (\d+) who (\d+) party (\d+) by (\S+)")
MOVES = {"walk_to", "stick", "hold", "wait", "press", "press_until_control", "press_until_map", "wait_hit", "wait_map",
         "jump_to", "run_jump", "swim_to", "glide_to", "wait_y", "party", "swap_to", "firebar_run", "wave_dodge",
         "through", "release", "wait_seq", "press_until_seq"}
DROP = {"(release)", "where", "shot", "save", "expect", "watch"}
MOST = 8


def exits():
    """{(room, to room): [doors]} of the game's own tables"""
    s = open(os.path.join(ROOT, "port/src/common/area_maps_gen.c"), encoding="utf-8").read()
    rooms = re.findall(r'^\s*\{"(\w+)", "\w+", -?\d+, -?\d+\}', s, re.M)
    out = {}
    for r, hit, to in re.findall(r'^\s*\{(\d+), "([^"]+)", "([^"]*)", -?\d+, \d+\}', s, re.M):
        if to:
            out.setdefault((rooms[int(r)], to[:6]), []).append(hit)
    return out


def steps(log):
    """[(text, room, (x, y, z), story, who, party)]"""
    out, text = [], None
    with open(log, "rb") as f:
        for line in f.read().decode("cp932", "replace").splitlines():
            m = STEP.search(line)
            if m:
                text = m.group(1).strip()
                continue
            m = AT.search(line)
            if m and text is not None:
                out.append((text, m.group(1)[:6], tuple(int(v) for v in m.group(2, 3, 4)), int(m.group(5)),
                            int(m.group(6)), int(m.group(7))))
                text = None
    return out


def visits(run):
    """(room, to room, steps) for every room left"""
    i = 0
    while i < len(run):
        j = i
        while j < len(run) and run[j][1] == run[i][1]:
            j += 1
        if j < len(run):
            yield run[i][1], run[j][1], run[i:j]
        i = j


def story_rooms(run):
    """[(story, room)]: after each step that waited for a story, the room Mario is in once he can move again"""
    out = []
    for k, s in enumerate(run):
        w = s[0].split()
        if w[:1] != ["press_until_story"] or len(w) < 3:
            continue
        for after in run[k + 1:]:
            word = after[0].split()[0]
            if word in DROP or word in ("press_until_control", "wait", "wait_seq", "wait_map", "press_until_map"):
                continue
            if after[3] == int(w[2]) and word != "press_until_story":
                out.append((int(w[2]), after[1]))
            break
    return out


def usable(seg):
    """the visit's steps after its last story change or step that isn't a plain move"""
    first = 0
    for k, s in enumerate(seg):
        word = s[0].split()[0] if s[0].split() else ""
        if word in DROP:
            continue
        if word not in MOVES or s[3] != seg[-1][3] or s[4] != 0:
            first = k + 1
    seg = [s for s in seg[first:] if s[0].split()[0] not in DROP]
    while seg and seg[0][0].split()[0] in ("press_until_control", "wait", "wait_seq", "wait_map"):
        seg = seg[1:]
    return seg


def starts(seg):
    """the places in the visit a leg may start at: before a walk or a jump, 60 units apart, the last first"""
    out = []
    for k in range(len(seg) - 1, -1, -1):
        word = seg[k][0].split()[0]
        if word not in ("walk_to", "stick", "wait_hit", "hold", "party"):
            continue
        if k and seg[k - 1][0].split()[0] not in ("walk_to", "press_until_control", "wait_seq", "wait_map", "party", "through"):
            continue  # (in the middle of a jump, a glide or a ride: nowhere to walk to)
        at = seg[k][2]
        if out and max(abs(at[n] - seg[out[-1]][2][n]) for n in range(3)) < 60 and k:
            continue
        out.append(k)
    if not out:
        return [0]
    if len(out) > MOST:  # (the last ones, then spread to the way in)
        far = out[3:]
        out = out[:3] + [far[round(n * (len(far) - 1) / (MOST - 4))] for n in range(MOST - 3)]
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("run", nargs="+", help="the story chain's out folders")
    ap.add_argument("--out", default=os.path.join(ROOT, "tests/port/rando_legs"))
    a = ap.parse_args()
    doors, best, rooms = exits(), {}, {}
    for run in a.run:
        for log in sorted(glob.glob(os.path.join(run, "*", "log.txt"))):
            name = os.path.basename(os.path.dirname(log))
            rooms[name] = story_rooms(steps(log)) or rooms.get(name, [])
            for room, to, seg in visits(steps(log)):
                seg = usable(seg)
                if not seg:
                    continue
                for door in doors.get((room, to), []):
                    old = best.get((room, door))
                    if old is None or len(seg) < len(old[1]):
                        best[(room, door)] = (name, seg)
    os.makedirs(a.out, exist_ok=True)
    with open(os.path.join(a.out, "story_rooms.txt"), "w", encoding="utf-8", newline="\n") as f:
        f.write("# the room each story step of the chain leaves Mario in: segment, story, room (tools/port/rando_legs.py)\n")
        for name in sorted(rooms):
            f.write("".join("%s %d %s\n" % (name, s, r) for s, r in rooms[name]))
    n = 0
    for (room, door), (name, seg) in sorted(best.items()):
        for old in glob.glob(os.path.join(glob.escape(a.out), f"{room}.{glob.escape(door)}.[1-9].txt")):
            os.remove(old)
        for i, k in enumerate(starts(seg)):
            with open(os.path.join(a.out, f"{room}.{door}.{i + 1}.txt"), "w", encoding="utf-8", newline="\n") as f:
                f.write(f"# from the story chain's {name} (tools/port/rando_legs.py)\n")
                f.write("#at %d %d %d\n" % seg[k][2])
                # (whom the way needs: only one that uses a partner's own move, the X button)
                if seg[k][5] and any("x" in w.split("+") for s in seg[k:] for w in s[0].split()[1:]):
                    f.write(f"#party {seg[k][5]}\nparty {seg[k][5]}\n")
                f.write("".join(s[0] + "\n" for s in seg[k:]))
            n += 1
    print(f"{len(best)} doors, {n} legs in {a.out}")


if __name__ == "__main__":
    main()
