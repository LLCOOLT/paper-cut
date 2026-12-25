#!/usr/bin/env python3
"""Counts the game's story writes a second way, and holds the lone guests' table to them.

A plain search of the room files' text for SET_VALUE(GSW(GSW_STORY_PROGRESS), X) (no script is read, nothing of
split_scan.py or story_beats.py is used), against two others' work:

  port/src/common/split_rooms.inc    the writes its generator read, file by file; and one step before each write its room
                                     is shut, or has a row that shuts it while a flag is so, or something in it is
                                     shut (split_acts.inc): else the write could run there
  tests/port/story_beats.json        every write listed there is in the files. The other way round it is only told:
                                     story_beats.py doesn't look in rels/win/src/window, so it counts fewer

usage: split_count.py    exits 1 on any difference
"""
import collections
import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
WRITE = re.compile(r"\bSET_(?:RAW_)?VALUE\s*\(\s*GSW\s*\(\s*(?:GSW_STORY_PROGRESS|0)\s*\)\s*,\s*(\w+(?:\(\d+\))?)\s*\)")
NEVER = 9999


def text(path, comments=False):
    t = open(os.path.join(ROOT, path), encoding="utf-8", errors="replace").read()
    if comments:
        return t
    keep = lambda m: re.sub(r"[^\n]", " ", m.group(0))  # noqa: E731 (line numbers kept)
    return re.sub(r"//[^\n]*", keep, re.sub(r"/\*.*?\*/", keep, t, flags=re.S))


NUMBERS = {k: int(v) for k, v in re.findall(r"#define VERSION_(\w+)\s+(\d+)", text("include/version.h"))}


def demo_only(t):
    """the lines only the demo's version has: in the branch of an #if on VERSION that none of JP, US and EU takes"""
    out = set()
    stack = []  # [the versions in this branch, those no branch before it took]
    for i, line in enumerate(t.split("\n"), 1):
        m = re.match(r"\s*#\s*(ifdef|ifndef|if|elif|else|endif)\b(.*)", line)
        if m:
            k, cond = m.group(1), re.fullmatch(r"\s*VERSION\s*(>=|<=|==|>|<)\s*VERSION_(\w+)\s*", m.group(2))
            yes = {"JP", "US", "EU"}
            if cond:
                n = NUMBERS
                a = n[cond.group(2)]
                yes = {v for v in yes if {">=": n[v] >= a, "<=": n[v] <= a, "==": n[v] == a, ">": n[v] > a,
                                          "<": n[v] < a}[cond.group(1)]}
            if k.startswith("if"):
                # (any other condition: both sides are read)
                stack.append([yes, {"JP", "US", "EU"} - yes if cond else {"JP", "US", "EU"}])
            elif k == "endif":
                stack.pop()
            else:
                left = stack[-1][1]
                stack[-1] = [left & yes, left - yes if k == "elif" and cond else left]
        elif stack and not set.intersection(*[s[0] for s in stack]):
            out.add(i)
    return out


def main():
    names = dict(re.findall(r"^\s*(STORY_\w+)\s*=\s*(\d+)", text("include/evt/evt_story.h"), re.M))
    mine, demos = [], []
    for dp, dn, fn in os.walk(os.path.join(ROOT, "rels")):
        dn.sort()
        for f in sorted(fn):
            if f.endswith(".c"):
                rel = os.path.relpath(os.path.join(dp, f), ROOT).replace("\\", "/")
                t = text(rel)
                demo = demo_only(t) if WRITE.search(t) else ()
                for m in WRITE.finditer(t):
                    v, line = m.group(1), t.count("\n", 0, m.start()) + 1
                    # (LW(n): the value kept from before and put back)
                    (demos if line in demo else mine).append((rel, line, None if "(" in v else int(names.get(v, v))))
    beats = [(b["file"], b["line"], b["value"]) for b in
             json.load(open(os.path.join(ROOT, "tests/port/story_beats.json"), encoding="utf-8"))["sets"]]
    err = []
    inc = text("port/src/common/split_rooms.inc", comments=True)
    a = collections.Counter(w[0] for w in mine)
    b = collections.Counter({f: int(n) for f, n in re.findall(r" (rels/\S+\.\w+)=(\d+)", inc)})
    for f in sorted(set(a) | set(b)):
        if a[f] != b[f]:
            err.append("%s: %d story writes here, %d read by gen_split_rooms.py" % (f, a[f], b[f]))
    a = collections.Counter((w[0], w[2]) for w in mine)
    b = collections.Counter((w[0], w[2]) for w in beats)
    for f, v in sorted(b - a - collections.Counter((w[0], w[2]) for w in demos)):
        err.append("%s: story = %d is in story_beats.json and not in the file" % (f, v))
    more = sorted(k for k in (a - b).elements() if k[1] is not None)
    if more:
        print("split_count: not in story_beats.json: " + ", ".join("%s %d" % (os.path.basename(f)[:-2], v) for f, v in more))
    rows = collections.defaultdict(list)
    for m, lo, hi, why in re.findall(r'\{"(\w+)", (\d+), (\w+), SPLIT_(\w+)\}', inc):
        rows[m].append((int(lo), NEVER if hi == "SPLIT_NEVER" else int(hi), why))
    acts = text("port/src/common/split_acts.inc", comments=True)
    some = collections.defaultdict(list)  # (what else is shut there: under a flag, or a talk or a door)
    for m, lo, hi in re.findall(r'\{"(\w+)", (\d+), (\w+), SPLIT_\w+, \{', inc) + \
            re.findall(r'\{"(\w+)", SPLIT_\w+, "[^"]*", (\d+), (\w+), SPLIT_(?!OPEN)\w+, \{[^}]*\}, 0\}', acts):
        some[m].append((int(lo), NEVER if hi == "SPLIT_NEVER" else int(hi)))
    held = 0
    lines = {(rel, line) for rel, line, _v in mine}
    for rel, line, v in mine:
        if v is None or (rel, line - 1) in lines:  # (right after another write: the step between them never lasts)
            continue
        room = os.path.basename(rel)[:-2]
        for m in [x for x in rows if x == room or x.startswith(room + "_")]:
            held += 1
            at = max(v - 1, 0)
            if any(why == "OPEN" and lo <= at < hi for lo, hi, why in rows[m]) and \
                    not any(lo <= at < hi for lo, hi in some[m]):
                err.append("%s is open at %d with nothing shut, and %s:%d sets the story to %d" % (m, at, rel, line, v))
    for m, r in sorted(rows.items()):
        r.sort()
        if r[0][0] != 0 or r[-1][1] != NEVER or any(x[1] != y[0] for x, y in zip(r, r[1:])):
            err.append("%s: its rows don't cover the whole story once" % m)
    for e in err:
        print("split_count:", e)
    print("split_count: %d story writes here (and %d only the demo has), %d in story_beats.json; %d held against the table's %d maps; %d problems" %
          (len(mine), len(demos), len(beats), held, len(rows), len(err)))
    return 1 if err else 0


if __name__ == "__main__":
    sys.exit(main())
