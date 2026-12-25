#!/usr/bin/env python3
"""rando_soak.py: random randomizer seeds, one after another, until it's stopped (docs/TESTING.md).

    python tools/port/rando_soak.py play   --exe D:/.../ttyd-us.exe --out D:/.../soak      whole seeds on foot, headless
    python tools/port/rando_soak.py solve  --solver D:/.../rando_solve.exe --out D:/.../soak --count 5000
    python tools/port/rando_soak.py again N --exe ... --out ...                            line N of results.tsv again
    python tools/port/rando_soak.py causes --out ...                                       the failures by cause

play: each game takes a slot of game_slot.sh; one game at a time while others test, up to --most when slots are free.
Every seed ends as one line of <out>/results.tsv (number, time, result, seconds, seed and settings, permalink, cause,
where it stopped). Logs and saves are kept for failures only (<out>/failed/<number>). Started again with the same --out
it goes on after the last line; a seed cut off is played again. Stop it with Ctrl+C or a file <out>/stop.
solve: the generator and the separate solver (tests/port/rando_solve.cpp) only: solved.tsv, one line a seed."""
import argparse
import os
import re
import shutil
import subprocess
import sys
import threading
import time
from concurrent.futures import ThreadPoolExecutor

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import rando_walks as rw  # noqa: E402

SLOTS = os.environ.get("GAME_SLOT_SH") or os.path.dirname(rw.REPO) + "/game_slot.sh"
SLOT_DIR = os.path.dirname(SLOTS) + "/.game-slots"
LOCK = threading.Lock()
LOW = 0x4000 if os.name == "nt" else 0  # (below normal: the PC is shared)
HEAD = ["number", "time", "result", "seconds", "seed", "permalink", "cause", "stopped at"]


def bash():
    p = "C:/Program Files/Git/bin/bash.exe"
    return p if os.path.exists(p) else "bash"


class Slot:
    """one shared game slot, held while a game runs (none asked for where game_slot.sh isn't there)"""

    def __enter__(self):
        self.p = None
        if os.path.exists(SLOTS):
            self.p = subprocess.Popen([bash(), SLOTS, sys.executable.replace("\\", "/"),
                                       os.path.abspath(__file__).replace("\\", "/"), "hold"],
                                      stdin=subprocess.PIPE, stdout=subprocess.PIPE)
            if not self.p.stdout.readline():
                raise RuntimeError("game_slot.sh gave no slot")
        return self

    def __exit__(self, *_):
        if self.p is not None:
            self.p.stdin.close()
            self.p.wait()


def free_slots():
    try:
        return int(os.environ.get("GAME_SLOTS", 12)) - sum(n.isdigit() for n in os.listdir(SLOT_DIR))
    except OSError:
        return 99


def cause_of(code, why):
    """a failure's cause without what differs from seed to seed, so the same one groups"""
    text = "\n".join(why)
    room = re.search(r"STUCK: seed \S+, room (\w+)", text)
    wanted = re.search(r"STUCK: wanted (.*)", text)
    crash = re.search(r"\*\*\* crash.*", text)
    if crash:
        s = crash.group(0)
    elif wanted:
        s = "stuck in %s: %s" % (room.group(1) if room else "?", wanted.group(1))
    elif why:
        s = why[0]
    else:
        s = "exit %s" % code
    s = re.sub(r"check \d+ ", "", s)
    s = re.sub(r"0x[0-9A-Fa-f]+", "#", s)
    s = re.sub(r"(?<![A-Za-z_0-9])-?\d+(\.\d+)?", "#", s)
    return re.sub(r"\s+", " ", s)[:220]


def where_of(log):
    with open(log, encoding="utf8", errors="replace") as f:
        steps = re.findall(r'^\[rstep\] \{"n":(\d+),"room":"(\w*)","story":(\d+)', f.read(), re.M)
    return "%s story %s, step %s" % (steps[-1][1], steps[-1][2], steps[-1][0]) if steps else "before the first step"


def read(path):
    if not os.path.exists(path):
        return []
    with open(path, encoding="utf8") as f:
        return [ln.rstrip("\n").split("\t") for ln in f if ln[:1].isdigit() and ln.endswith("\n")]


def add(path, row):
    with LOCK:
        new = not os.path.exists(path)
        with open(path, "a", encoding="utf8", newline="\n") as f:
            if new:
                f.write("#" + "\t".join(HEAD) + "\n")
            f.write("\t".join(re.sub(r"[\t\r\n]+", " ", str(x)) for x in row) + "\n")


def start_seed(a):
    """the run's own start, kept in <out>/start.txt so it goes on where it was"""
    p = a.out + "/start.txt"
    if os.path.exists(p):
        with open(p) as f:
            return f.read().strip()
    s = a.start or "%08X" % int.from_bytes(os.urandom(4), "big")
    with open(p, "w") as f:
        f.write(s + "\n")
    return s


def one(number, case, a, disc, stop):
    with Slot():
        if stop():
            return None
        work = argparse.Namespace(**vars(a))
        work.out = a.out + "/work%d" % number
        _, code, secs, log = rw.play(case, work, disc, stop)
    if code == "stopped":
        shutil.rmtree(work.out, ignore_errors=True)
        return None
    ok, _, _, why = rw.judge(code, log)
    where = "end_00" if ok else where_of(log)
    if not ok:
        os.makedirs(a.out + "/failed", exist_ok=True)
        keep = a.out + "/failed/%d" % number
        shutil.rmtree(keep, ignore_errors=True)
        shutil.move(os.path.dirname(log), keep)
    shutil.rmtree(work.out, ignore_errors=True)
    return [number, time.strftime("%m-%d %H:%M"), "PASS" if ok else "FAIL", int(secs), rw.line_of(case),
            rw.permalink(case), "" if ok else cause_of(code, why), where]


def play(a):
    disc, start, path = rw.iso(rw.REPO), start_seed(a), a.out + "/results.tsv"
    done = {int(r[0]) for r in read(path)}
    halt = threading.Event()

    def stop():
        return halt.is_set() or os.path.exists(a.out + "/stop")

    print("seeds from --from %s, %d played already; stop with Ctrl+C or the file %s/stop" % (start, len(done), a.out),
          flush=True)
    threads, number, begun = [], 0, 0

    def job(n):
        try:
            row = one(n, rw.randoms(1, start, n)[0], a, disc, stop)
        except Exception as e:  # (the soak goes on; the seed is played again at the next start)
            print("number %d: %s" % (n, e), flush=True)
            time.sleep(30)
            return
        if row is not None:
            add(path, row)
            print("  ".join(str(x) for x in row), flush=True)

    try:
        while not stop() and (a.count == 0 or begun < a.count):
            threads = [t for t in threads if t.is_alive()]
            # one game always asked for; another only with slots to spare for everyone else
            if not threads or (len(threads) < a.most and free_slots() > a.spare):
                while number in done:
                    number += 1
                threads.append(threading.Thread(target=job, args=(number,)))
                threads[-1].start()
                number += 1
                begun += 1
                time.sleep(10)  # (its slot is taken before the free ones are counted again)
            else:
                time.sleep(5)
        for t in threads:
            t.join()
    except KeyboardInterrupt:
        halt.set()
        for t in threads:
            t.join()
    causes(a)
    return 0


def solve(a):
    path, start = a.out + "/solved.tsv", start_seed(a)
    first = max([int(r[0]) + 1 for r in read(path)] or [0])
    count = a.count or 1000

    def job(n):
        c = rw.randoms(1, start + "S", n)[0]
        level, tricks, extra, ways = c[4].split(",")
        r = subprocess.run([a.solver, "--seed", c[0], "--logic", "pc", "--pools", str(c[1]), "--goal", str(c[2]),
                            "--level", level, "--tricks", tricks, "--extra", extra, "--entrances", ways, "--shines", str(c[3])],
                           stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=300,
                           creationflags=LOW)
        lines = r.stdout.decode("utf8", "replace").splitlines()
        # (a SOFTLOCK line is a trip the game's own guard refuses, no failure: rando_solve's batch says so too; a guard
        # that lets him go where the solver can't finish is a PROBLEM. The solver's exit code counts both, so the
        # lines are read instead)
        bad = [ln for ln in lines if ln.startswith(("PROBLEM", "refused"))]
        done = [ln for ln in lines if ln.startswith("seed ") and "gen goal" in ln]
        if done and not ("gen goal 1 ways 1 door 1 queen 1; game goal 1 queen 1" in done[0]):
            bad.append("can't be finished: " + done[0].split("tries; ")[-1])
        ok = r.returncode in (0, 1) and bool(done) and not bad
        if not ok and not bad:
            bad = lines[-1:] or ["exit %d" % r.returncode]
        return ok, [n, time.strftime("%m-%d %H:%M"), "PASS" if ok else "FAIL", 0, rw.line_of(c), rw.permalink(c),
                    "" if ok else re.sub(r"\d+", "#", bad[0])[:220],
                    "solved" if ok else " | ".join(bad)[:900]]

    t, failed = time.time(), 0
    with ThreadPoolExecutor(a.threads) as pool:
        for ok, row in pool.map(job, range(first, first + count)):
            failed += not ok
            add(path, row)
    print("%d seeds, %d failed, %d s" % (count, failed, time.time() - t))
    causes(a)
    return 1 if failed else 0


def causes(a):
    for name in ("results.tsv", "solved.tsv"):
        rows = read(a.out + "/" + name)
        if not rows:
            continue
        groups = {}
        for r in rows:
            if r[2] == "FAIL":
                groups.setdefault(r[6], []).append(r)
        print("%s: %d seeds, %d passed" % (name, len(rows), sum(r[2] == "PASS" for r in rows)))
        for cause, rs in sorted(groups.items(), key=lambda g: -len(g[1])):
            print("  %4d  %s\n        numbers %s" % (len(rs), cause, ", ".join(r[0] for r in rs[:12])))
    return 0


def main():
    if sys.argv[1:] == ["hold"]:
        print("held", flush=True)
        sys.stdin.read()
        return 0
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("what", choices=["play", "solve", "again", "causes"])
    ap.add_argument("number", nargs="?", type=int)
    ap.add_argument("--exe")
    ap.add_argument("--solver")
    ap.add_argument("--out", required=True)
    ap.add_argument("--from", dest="start", default="")
    ap.add_argument("--count", type=int, default=0, help="stop after so many (play: 0 goes on until stopped)")
    ap.add_argument("--most", type=int, default=4, help="games at once when slots are free")
    ap.add_argument("--spare", type=int, default=4, help="slots left free for others before a second game starts")
    ap.add_argument("--threads", type=int, default=4)
    ap.add_argument("--limit", type=int, default=3000, help="seconds a game may take")
    ap.add_argument("--idle", type=int, default=420, help="seconds without any progress before a game is ended")
    ap.add_argument("--strict", action="store_true", help="a walk that has to be helped across a room fails")
    a = ap.parse_args()
    a.out = os.path.abspath(a.out).replace("\\", "/")
    os.makedirs(a.out, exist_ok=True)
    if a.what == "causes":
        return causes(a)
    if a.what == "solve":
        if not a.solver:
            ap.error("--solver is needed")
        return solve(a)
    if not a.exe:
        ap.error("--exe is needed")
    if a.what == "play":
        return play(a)
    row = next((r for r in read(a.out + "/results.tsv") if int(r[0]) == a.number), None)
    if row is None:
        ap.error("results.tsv has no number %s" % a.number)
    a.out += "/again"
    with Slot():
        _, code, secs, log = rw.play(rw.parse(row[4]), a, rw.iso(rw.REPO))
    ok, _, notes, why = rw.judge(code, log)
    print("%s %s %d s; was %s: %s\n%s\n%s" % ("PASS" if ok else "FAIL", row[4], secs, row[2], row[6],
                                              "\n".join(notes + why), log))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
