"""The classic randomizer against the rooms' scripts: does anything a script asks for leave its place?

The classic randomizer has no logic: the story is played as it is, so a seed can be finished when no item that a script
looks for, takes away or offers in a choice was moved. verdict.py writes what moved (MOVED=file.json); this reads what is
asked for from the rooms' and the engine's own sources.

    RANDO_LOGIC=0 MOVED=moved.json python verdict.py <dump exe> 0 5000 <options>
    python asked.py <repo> <dump exe> moved.json

Exit code 1: a key item moved that a script asks for. The rest it prints are things for sale, to be looked at by hand."""
import collections
import glob
import json
import os
import re
import subprocess
import sys

ASK = re.compile(r"\b(?:evt_pouch_check_item|evt_pouch_remove_item(?:_index)?|pouchCheckItem|pouchRemoveItem(?:Index)?"
                 r"|evt_pouch_check_have_item)\s*[,(]\s*(ITEM_\w+)")
TABLE = re.compile(r"\b(?:s32|int|EvtWord)\s+\w+\s*\[\d*\]\s*=\s*\{([^{}]*?-1,?\s*)\}", re.S)


def main(repo, exe, moved):
    head, ids, at = open(repo + "/include/mario/mario_pouch.h", encoding="utf-8", errors="replace").read(), {}, -1
    for n, v in re.findall(r"^\s*(ITEM_\w+)\s*(?:=\s*(0x[0-9A-Fa-f]+|\d+))?\s*,", head, re.M):
        at = int(v, 0) if v else at + 1
        ids[n] = at
    asked = collections.defaultdict(set)
    for f in glob.glob(repo + "/rels/**/*.c", recursive=True) + glob.glob(repo + "/src/**/*.c", recursive=True):
        s = open(f, encoding="utf-8", errors="replace").read()
        names = set(ASK.findall(s))
        for t in TABLE.findall(s):
            names |= set(re.findall(r"\bITEM_\w+", t))
        for n in names:
            asked[n].add(os.path.basename(f)[:-2])
    names = {v: k for k, v in ids.items()}
    d = json.loads(subprocess.run([exe, "0", "1", "0x1F"], capture_output=True, check=True, env=dict(os.environ, RANDO_LOGIC="0")).stdout)
    game = {int(k): v[1] for k, v in d["items"].items()}
    counts = collections.Counter()
    for p, i, n in json.load(open(moved)):
        counts[game.get(i, i)] += n
    print(len(ids), "items named,", len(asked), "asked for by a script,", len(counts), "moved by the seeds")
    bad = 0
    for i, n in sorted(counts.items(), key=str):
        name = names.get(i, "?%s" % i)
        if name in asked or not isinstance(i, int):
            key = isinstance(i, int) and 0 < i < ids["ITEM_GOLD_BAR"]
            bad += key
            print("  %s %s (%d) x%d: %s" % ("KEY ITEM" if key else "asked for", name, i, n, " ".join(sorted(asked[name]))))
    return bad


if __name__ == "__main__":
    sys.exit(1 if main(*sys.argv[1:]) else 0)
