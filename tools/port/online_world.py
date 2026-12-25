#!/usr/bin/env python3
"""Online co-op's "same world" check: do all the games hold the same adventure?

Reads each game's last "[online-world]" line (an input script's "wait_peer world",
port/src/common/statesync_test_pc.inc): the story, the room, Mario's HP and FP, Star Power, coins, level, Star
Points, Star Pieces, Shine Sprites, the bag's items, the badges held and worn, and the digests of the story's flags,
the pouch, the area's flags and the party's stats. Every value of every guest must be the host's.

A row's "check": {"same_world": true}, or {"same_world": {"skip": ["hp"]}} (say why in the row's desc).

    python tools/port/online_world.py host.txt guest.txt ...
"""
import re
import sys

LINE = re.compile(r"^\[online-world\] (.*)$", re.M)


def last(text):
    """a log's last world line: {field: value}, None without one"""
    got = LINE.findall(text)
    if not got:
        return None
    w = dict(f.split("=", 1) for f in got[-1].split() if "=" in f)
    story, pouch, area, stats = (w.pop("digest").split("/") + [""] * 4)[:4]
    w.update(digest_story=story, digest_pouch=pouch, digest_area=area, digest_stats=stats)
    w.pop("p", None)
    return w


def problems(logs, opts=True):
    """logs: {role: log}, the host's first. [what differs]"""
    skip = set(opts.get("skip", [])) if isinstance(opts, dict) else set()
    worlds = {r: last(t) for r, t in logs.items()}
    bad = [f"{r}: no '[online-world]' line (its script never came to 'wait_peer world')"
           for r, w in worlds.items() if w is None]
    got = [(r, w) for r, w in worlds.items() if w is not None]
    if len(got) < 2:
        return bad or ["same_world: needs two games"]
    host, ref = got[0]
    for r, w in got[1:]:
        diff = [f"{k} {w.get(k)} ({host}'s {ref[k]})" for k in ref if k not in skip and w.get(k) != ref[k]]
        if diff:
            bad.append(f"{r}: another world than {host}'s: " + ", ".join(diff))
    return bad


if __name__ == "__main__":
    out = problems({f"{i} {p}": open(p, encoding="utf-8", errors="replace").read()
                    for i, p in enumerate(sys.argv[1:])})
    print("\n".join(out) or "PASS")
    sys.exit(1 if out else 0)
