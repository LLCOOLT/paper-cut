#!/usr/bin/env python3
"""rando_walks.py: whole randomizer seeds played on foot (port/src/test/rando_walk.c; docs/TESTING.md).

    python tools/port/rando_walks.py short  --exe D:/.../ttyd-us.exe     the merge set (three seeds, 20 minutes at most)
    python tools/port/rando_walks.py long   --exe ...                    every fixed seed and --random N random ones
    python tools/port/rando_walks.py random --random 6 [--from SEED]     random seeds; each prints the line to replay it
    python tools/port/rando_walks.py ways [FILE] --exe ...               one way across one room at a time (2 minutes)
    python tools/port/rando_walks.py one "SEED;pools=31;goal=0;shines=0;rules=0,0,0,0"      one seed again

Each game is headless, from the first Rogueport room to the credits, going through the doors on foot, never given an
item it didn't find. A seed passes when the walk ends in end_00 with nothing needed missed. Needs no window and no
network. Exit code 0: all passed."""
import argparse
import os
import random
import re
import shutil
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))).replace("\\", "/")

# pools: badges 1, items 2, key items 4, Star Pieces 8, Shine Sprites 16
# rules: level (0 glitchless, 1 tricks, 2 none), tricks' bits, extra (shops 1, troubles 2, mystery 4, pm64 8,
# moves 16), entrances (gates 1, rooms 2, mix 4, transports 8). "No logic" isn't here: such a seed may have no end.
FIXED = [
    # name, pools, goal, shines, rules, in the short set
    ("RWDEFAULT1", 31, 0, 0, "0,0,0,0", True),
    ("RWGOAL3", 31, 3, 0, "0,0,3,0", True),
    ("RWWAYS1", 31, 0, 0, "0,0,0,15", True),
    ("RWGATES1", 31, 5, 0, "0,0,0,1", False),
    ("RWROOMS1", 31, 5, 0, "0,0,0,2", False),
    ("RWTRANS1", 31, 5, 0, "0,0,0,8", False),
    ("RWHUNT5", 31, 0, 5, "0,0,0,0", False),
    ("RWHUNT35", 31, 0, 35, "0,0,7,0", False),
    ("RWTRICKS", 31, 7, 0, "1,255,3,0", False),
    ("RWMOVES1", 31, 0, 0, "0,0,23,0", False),
    ("RWLEAN1", 6, 1, 0, "0,0,0,0", False),
    ("RWALL1", 31, 7, 0, "1,255,23,15", False),
    # seeds the logic check found to lock (12-23): the lift's key, the Glitz Pit's storage keys, places that vanish,
    # Doopliss without the Superbombomb, a needed item left on the moon, a hunt's placements
    ("X5JR8BM8ZN", 31, 0, 0, "0,0,0,0", False),
    ("QWCLKZ29FC", 31, 0, 0, "0,0,0,0", False),
    ("LB3HJ28S7E", 31, 0, 0, "0,0,0,0", False),
    ("3DL256A5LS", 31, 0, 0, "0,0,0,0", False),
    ("8WQ6LNDCFZ", 31, 0, 0, "0,0,0,0", False),
    ("KMRGBTLWLA", 31, 0, 0, "0,0,0,0", False),
    ("R6H653SQGK", 31, 0, 0, "0,0,0,0", False),
    ("X5JR8BM8ZN", 31, 0, 15, "0,0,0,0", False),
]


def line_of(c):
    return "%s;pools=%d;goal=%d;shines=%d;rules=%s" % c[:5]


def parse(text):
    parts = text.split(";")
    v = dict(p.split("=", 1) for p in parts[1:])
    return (parts[0], int(v.get("pools", 31)), int(v.get("goal", 0)), int(v.get("shines", 0)),
            v.get("rules", "0,0,0,0"), False)


def permalink(c):
    """the Randomizer page's text for a case (codeOf in port/archipelago/ttyd_rando.cpp)"""
    level, tricks, extra, ways = (int(x) for x in c[4].split(","))
    pools = c[1]
    code = (pools & 1) | (pools >> 1 & 1) << 1 | (pools >> 3 & 1) << 2 | (pools >> 4 & 1) << 3 | (pools >> 2 & 1) << 4
    code |= 1 << 5 | (c[2] & 7) << 6 | (level & 3) << 9 | (tricks & 0xFF) << 11 | (extra & 7) << 19 | (ways & 15) << 24
    code |= (extra >> 3 & 1) << 28 | (c[3] // 5 & 7) << 29 | (extra >> 4 & 1) << 32
    return "PC1-%07X-%s" % (code, c[0])


def randoms(n, seed, first=0):
    """n cases from number `first` on: each only from the start seed and its number, so a run can be taken up again"""
    out = []
    for i in range(first, first + n):
        r = random.Random("%s:%d" % (seed, i))
        name = "RW" + "".join(r.choice("ABCDEFGHJKLMNPQRSTUVWXYZ23456789") for _ in range(8))
        shines = 5 * r.randint(1, 7) if r.random() < 0.2 else 0
        level = 1 if r.random() < 0.3 else 0
        pools = 4 | r.randint(0, 31)
        if not pools & 11:
            pools |= r.choice((1, 2, 8))  # (the generator refuses key items and Shine Sprites alone)
        out.append((name, pools, 0 if shines else r.randint(1, 7), shines, "%d,%d,%d,%d" % (
            level, r.randint(1, 255) if level else 0, r.randint(0, 31) & ~8, r.randint(0, 15)), False))
    return out


def iso(repo):
    for d in (repo + "/orig/G8ME01", os.path.dirname(repo) + "/ttyd-port/orig/G8ME01"):
        if os.path.isdir(d):
            for f in sorted(os.listdir(d)):
                if f.lower().endswith((".iso", ".gcm", ".rvz", ".ciso")):
                    return d + "/" + f
    sys.exit("no US disc in orig/G8ME01")


PROGRESS = re.compile(rb"^\[(rwalk|rstep|fullrun|open|input)\]", re.M)


def play(c, a, disc, stop=None):
    """one game; a.idle: seconds with no step, room, item or story moving before it is ended as hung"""
    out = "%s/%s%s" % (a.out, c[0], "_hunt%d" % c[3] if c[3] else "")
    shutil.rmtree(out, ignore_errors=True)  # (this tool's own folder of that seed)
    os.makedirs(out + "/user")
    with open(out + "/user/settings.txt", "w") as f:
        f.write("skip_intro=1\nfullscreen=0\n")
    env = {k: v for k, v in os.environ.items() if not k.startswith("TTYD_")}
    env.update({
        "TTYD_MAP": "gor_01", "TTYD_STORY": "21", "TTYD_PARTY": "1", "TTYD_GOD": "1", "TTYD_GOD_POWER": "4",
        "TTYD_AUTO_TEXT": "1", "TTYD_AUTO_BATTLE": "1", "TTYD_AUTO_BATTLE_RUN": "1", "TTYD_FAST": "1",
        "TTYD_EXIT_FRAMES": "8000000", "TTYD_WATCHDOG": "120", "TTYD_PAD_UNPLUG": "2@0,3@0,4@0",
        "TTYD_AUTO_CHOICE": "pc_cj_rows:1,mac_0_084_02_yesno:0,mac_0_084_03_yesno:1,mac_majin_17:1,"
                            "mac_0_103_03_yesno:1,mac_0_121_02_yesno:1",
        "TTYD_USER_DIR": out + "/user", "TTYD_INPUT": REPO + "/tests/port/input/rando_fullrun.txt",
        "TTYD_FULLRUN_SEGMENTS": REPO + "/tests/port/full_run;" + REPO + "/tests/port/fullrun_open",
        "TTYD_RWALK": "1", "TTYD_RWALK_LEGS": REPO + "/tests/port/rando_legs",
        "TEMP": out,  # (the game's own copies of the segments: two games at once wrote over each other's)
        "TTYD_OPEN_SEED": c[0], "TTYD_OPEN_POOLS": str(c[1]), "TTYD_OPEN_GOAL": str(c[2]), "TTYD_OPEN_RULES": c[4],
    })
    if c[3]:
        env["TTYD_OPEN_SHINES"] = str(c[3])
    if a.strict or a.set == "ways":
        env["TTYD_RWALK_HOPS"] = "0"
    if a.set == "ways":
        env["TTYD_RWALK_WAYS"] = os.path.abspath(a.seed or REPO + "/tests/port/rando_ways.txt")
    t = moved = time.time()
    log, at, code = out + "/log.txt", 0, None
    with open(log, "wb") as f:
        p = subprocess.Popen([a.exe, disc], env=env, stdin=subprocess.DEVNULL, stdout=f, stderr=subprocess.STDOUT, cwd=out,
                             creationflags=0x4000 if os.name == "nt" else 0)  # (below normal: the PC is shared)
        while code is None:
            try:
                code = p.wait(5)
                break
            except subprocess.TimeoutExpired:
                pass
            with open(log, "rb") as r:
                r.seek(at)
                new = r.read()
            at += len(new)
            now = time.time()
            if PROGRESS.search(new):
                moved = now
            if stop is not None and stop():
                code = "stopped"
            elif now - t > a.limit:
                code = "time limit"
            elif now - moved > a.idle:
                code = "no progress for %d s" % a.idle
            if code is not None:
                p.kill()
                p.wait()
    return c, code, time.time() - t, log


def judge(code, log):
    with open(log, encoding="utf8", errors="replace") as f:
        text = f.read()
    why = [m.group(0) for m in re.finditer(r"^\[rwalk\] STUCK.*$", text, re.M)][:3]
    why += re.findall(r"^\[fullrun\].*FAIL.*$", text, re.M)[:5]
    why += re.findall(r"^\[rcheck\] FAIL.*$", text, re.M)[:5]
    why += re.findall(r"^\*\*\* crash.*$", text, re.M)[:1]
    over = re.findall(r"^\[rwalk\] over:.*$", text, re.M)
    walked = re.findall(r"^\[rwalk\] walked:.*$", text, re.M)
    left = re.findall(r"^\[rwalk\] FIGHT LEFT.*$", text, re.M)  # (not a failure, but listed: one that can't be won?)
    end = "[rwalk] THE END" in text
    needed = re.search(r"\((\d+) needed\)", over[-1]) if over else None
    ok = end and not why and code == 0 and needed is not None and needed.group(1) == "0"
    if not end:
        why.append("no end reached (exit %s)" % code)
    if needed is not None and needed.group(1) != "0":
        why += re.findall(r"^\[rwalk\] MISSED.*NEEDED.*$", text, re.M)[:5]
    return ok, end, over[-1:] + walked[-1:] + left, why


def ways(a, disc):
    """the walk's small tests: one way across one room each (tests/port/rando_ways.txt), hops not allowed"""
    a.out += "/ways"
    c, code, secs, log = play(("RWWAYS1", 15, 0, 0, "0,0,0,0", False), a, disc)
    with open(log, encoding="utf8", errors="replace") as f:
        found = re.findall(r"^\[rways\] (.*)$", f.read(), re.M)
    print("\n".join(found))
    over = [s for s in found if s.startswith("over:")]
    ok = code == 0 and over and over[0].endswith(", 0 failed") and any(s.startswith("PASS") for s in found)
    print("%s  the ways, %d s%s" % ("PASS" if ok else "FAIL", secs, "" if code == 0 else " (exit %s)" % code))
    return 0 if ok else 1


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("set", choices=["short", "long", "random", "one", "ways"])
    ap.add_argument("seed", nargs="?")
    ap.add_argument("--exe", required=True)
    ap.add_argument("--out", required=True, help="a folder for the logs")
    ap.add_argument("--random", type=int, default=6)
    ap.add_argument("--from", dest="start", default="")
    ap.add_argument("--jobs", type=int, default=2)
    ap.add_argument("--limit", type=int, default=0, help="seconds a seed may take (short: 560, else 3000)")
    ap.add_argument("--idle", type=int, default=420, help="seconds without any progress before a game is ended")
    ap.add_argument("--strict", action="store_true", help="a walk that would have to be helped across a room fails")
    a = ap.parse_args()
    a.out = os.path.abspath(a.out).replace("\\", "/")
    a.limit = a.limit or (560 if a.set == "short" else 3000)
    start = a.start or "%08X" % random.SystemRandom().getrandbits(32)
    if a.set == "ways":
        cases = []
    elif a.set == "one":
        cases = [parse(a.seed)]
    else:
        cases = [c for c in FIXED if c[5] or a.set == "long"] if a.set != "random" else []
        if a.set != "short":
            cases += randoms(a.random, start)
            print("random seeds from --from %s" % start)
    disc, bad, t = iso(REPO), 0, time.time()
    if a.set == "ways":
        return ways(a, disc)
    with ThreadPoolExecutor(a.jobs) as pool:
        for c, code, secs, log in pool.map(lambda c: play(c, a, disc), cases):
            ok, end, notes, why = judge(code, log)
            bad += not ok
            print("%s %s  %d s%s" % ("PASS" if ok else "FAIL", line_of(c) + "  " + permalink(c), secs, "" if end else "  (not to the end)"))
            for s in notes + why:
                print("    " + s[:300])
            if not ok:
                print('    again: python tools/port/rando_walks.py one "%s" --exe %s --out %s' % (line_of(c), a.exe, a.out))
            sys.stdout.flush()
    print("%d of %d seeds played to the end, %d s" % (len(cases) - bad, len(cases), time.time() - t))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
