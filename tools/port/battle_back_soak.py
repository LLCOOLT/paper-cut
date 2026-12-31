#!/usr/bin/env python3
"""A player's line cut at many moments of a shared battle, for many lengths (docs/STATE_SYNC.md, "A player whose link
drops"): rounds of two or three headless games on this computer (sync_soak.py's, its script battle in hei_03) at the
game's own speed. Player 1's game plays player 2's fighter meanwhile and gives it back; every game must go through the
same steps, and nobody may be given up or waited for in vain.

  battle_back_soak.py --exe build-pc-us-headless/ttyd-us.exe --iso orig/G8ME01/game.iso --out D:/runs/back

Three kinds of round in turn: player 2's connection down for some seconds (offline_battle, port/online_faults.h), their
app in the background (TTYD_SYNC_BACKGROUND_AT: played for at once), and the first again with a third player. Every
player takes some time over a choice (TTYD_AUTO_BATTLE_HOLD, --think), as people do: most of a turn is an open menu. The
step it begins at, its length and the line's delay come from the round's number alone, so two programs play the same rounds
(--first to go on, --only for some). One JSON line a round in <out>/results.jsonl, and a table's line on the screen:
unmatched (by game), given up, never came, heals, the longest wait in frames, the steps by game. A heal (a follower's
action cut short as one that stands still) is counted, but fails no round: it has nothing to do with who plays. A
round's folder is kept when it failed (--keep-all: every one).

Exit status: 0 every round passed, 1 some failed, 2 it couldn't run."""

from __future__ import annotations

import argparse
import json
import re
import shutil
import sys
import threading
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import sync_soak

END = re.compile(r"battle \d+: the shared battle ends \(([^)]*)\) after \d+ frames, (\d+) steps: corrections (\d+) in \d+ "
                 r"steps, (\d+) unmatched.*?the longest (\d+) frames\); takeovers (\d+)")
WORDS = {"given_up": ": given up", "never_came": "never came", "heals": ": heal: "}
SAY = threading.Lock()


def round_of(n: int) -> dict:
    """round n: the same for every program. In this battle player 1's turns are steps 5, 23 and 39, player 2's 7 and 25.
    Two rounds in three are to come back while player 1 thinks over player 2's turn: down since player 1's own turn, for
    that turn and a part of the next. The third is at any moment"""
    kind = ("line", "away", "line", "line3")[n % 4]
    think = ((300, 60), (360, 150), (240, 240), (420, 200), (330, 30))[n % 5]
    own = think[0] * 1000 // 60
    if n % 3 == 2:
        step = (3, 20, 8, 12, 25, 17, 4, 24, 7)[n % 9]
        ms = 300 + (n * 977) % 7300 if kind == "away" else 5300 + (n * 1571) % 9000
    elif kind == "away":
        step = (6, 24)[n // 4 % 2]
        ms = 300 + (n * 977) % own
    else:
        step = (5, 23)[n // 4 % 2]
        ms = own + 1900 + (n * 1571) % (own - 500)  # (the turn missed takes its game some 4 s to play)
    return {"round": n, "kind": kind, "step": step, "ms": ms, "delay": (0, 25, 70)[n // 4 % 3], "think": think}


def text(folder: Path, role: str) -> str:
    return (folder / role / "log.txt").read_text(encoding="utf-8", errors="replace")


def look(roles: list[str], folder: Path, timed_out: bool) -> dict:
    r = {"roles": roles, "problems": [], "unmatched": [], "steps": [], "ends": [], "corrections": [], "longest": 0,
         "backs": 0, "in_turn": 0, "takeovers": 0}
    for w in WORDS:
        r[w] = 0
    for role in roles:
        t = text(folder, role)
        m = END.search(t)
        if m is None:
            r["problems"].append("%s: the shared battle never ended" % role)
        r["ends"].append(m.group(1) if m else None)
        r["steps"].append(int(m.group(2)) if m else None)
        r["corrections"].append(int(m.group(3)) if m else None)
        r["unmatched"].append(int(m.group(4)) if m else None)
        if m:
            r["longest"] = max(r["longest"], int(m.group(5)))
        if role == "host":
            r["takeovers"] = int(m.group(6)) if m else 0
            r["backs"] = t.count("is back: their units are theirs again")
            r["in_turn"] = t.count("to play now: this game's menu for it closed")
        for w, say in WORDS.items():
            r[w] += sum(1 for line in t.splitlines() if say in line and line.startswith("[sync]"))
        if "*** crash" in t:
            r["problems"].append("%s: crashed" % role)
    if any(r["unmatched"][i] for i in range(len(roles))):
        r["problems"].append("unmatched")
    r["problems"] += [w.replace("_", " ") for w in ("given_up", "never_came") if r[w]]
    if len(set(r["steps"])) != 1 or set(r["ends"]) != {"back in the field"}:
        r["problems"].append("not the same battle: steps %s, ends %s" % (r["steps"], r["ends"]))
    if not r["takeovers"]:
        r["problems"].append("nobody was played for")
    if timed_out:
        r["problems"].append("ran too long")
    r["ok"] = not r["problems"]
    return r


def one(a, q: dict) -> dict:
    n = q["round"]
    three = q["kind"] == "line3"
    roles = ["host", "guest", "guest2"] if three else ["host", "guest"]
    folder = Path(a.out).resolve() / ("round-%03d-%s-%d-%d" % (n, q["kind"], q["step"], q["ms"]))
    if folder.exists():
        shutil.rmtree(folder)
    own = {"TTYD_FAST": None, "TTYD_SYNC_PACE": "60", "TTYD_ONL_BATTLE": "1", "TTYD_SYNC_DIRECT": "off", "TTYD_SYNC_STUN": "none"}
    env = {r: dict(own) for r in roles}
    if a.think:
        for r in roles:
            env[r]["TTYD_AUTO_BATTLE_HOLD"] = str(q["think"][r != "host"] * a.think // 100)
    faults = ["delay:%d-%d" % (q["delay"], q["delay"] + 15)] if q["delay"] else []
    if q["kind"] == "away":
        env["guest"]["TTYD_SYNC_BACKGROUND_AT"] = "b%d:%d" % (q["step"], q["ms"])
    else:
        faults.append("offline_battle:%d-%d" % (q["step"], q["ms"]))
    if faults:
        env["guest"]["TTYD_NET_FAULTS"] = ",".join(faults)

    def over(f: Path) -> bool:
        return all("the shared battle ends (" in text(f, r) for r in roles)

    r = sync_soak.play("battle3" if three else "battle", folder, a.exe, a.iso, a.port_base + n % 40, None, n, 1.6,
                       more_env=env, stop_when=over, check_round=lambda k, f, late: look(roles, f, late))
    r.update(q)
    with SAY:
        with open(Path(a.out) / "results.jsonl", "a", encoding="utf-8") as f:
            f.write(json.dumps(r) + "\n")
        print("round %3d %-5s step %2d %5d ms: unmatched %s, given up %d, never came %d, heals %d, longest wait %d, "
              "steps %s, back %d (%d in the turn) %s" % (n, q["kind"], q["step"], q["ms"], r["unmatched"], r["given_up"],
              r["never_came"], r["heals"], r["longest"], r["steps"], r["backs"], r["in_turn"],
              "ok" if r["ok"] else "FAILED: " + "; ".join(r["problems"])), flush=True)
    if r["ok"] and not a.keep_all:
        shutil.rmtree(folder, ignore_errors=True)
    return r


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--exe", required=True, help="the headless build's ttyd-*.exe")
    ap.add_argument("--iso", required=True)
    ap.add_argument("--out", default="battle_back_soak")
    ap.add_argument("--rounds", type=int, default=40)
    ap.add_argument("--first", type=int, default=0)
    ap.add_argument("--only", help="these rounds alone, by number: 3,17")
    ap.add_argument("--jobs", type=int, default=3)
    ap.add_argument("--port-base", type=int, default=47850)
    ap.add_argument("--think", type=int, default=100, metavar="PERCENT", help="the time over a choice, 0: none")
    ap.add_argument("--keep-all", action="store_true")
    a = ap.parse_args()
    a.exe, a.iso = Path(a.exe).resolve(), Path(a.iso).resolve()
    if not a.exe.is_file() or not a.iso.is_file():
        print("the exe or the disc image isn't there")
        return 2
    Path(a.out).mkdir(parents=True, exist_ok=True)
    which = [int(x) for x in a.only.split(",")] if a.only else range(a.first, a.first + a.rounds)
    with ThreadPoolExecutor(max_workers=max(1, a.jobs)) as pool:
        got = list(pool.map(lambda n: one(a, round_of(n)), which))
    bad = [r for r in got if not r["ok"]]
    print("battle_back_soak: %d rounds, %d failed: %d unmatched, %d given up, %d never came, %d heals; the longest wait "
          "%d frames; %d given back, %d of them in the turn itself" % (len(got), len(bad),
          sum(sum(u or 0 for u in r["unmatched"]) for r in got), sum(r["given_up"] for r in got),
          sum(r["never_came"] for r in got), sum(r["heals"] for r in got), max([r["longest"] for r in got] or [0]),
          sum(r["backs"] for r in got), sum(r["in_turn"] for r in got)))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
