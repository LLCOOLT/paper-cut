#!/usr/bin/env python3
"""The online recorder, proven with made-up sessions whose true numbers are known: compiles tests/port/net_feel_test.c with
port/src/common/net_feel_core_pc.c (clang alone, no game build), runs it, and holds tools/port/net_feel.py's answers to the
truth the test wrote beside each pair of files.

  python tests/port/net_feel_check.py [--clang PATH] [--keep DIR] [--sanitize]

--sanitize: the core's own calls under the address and undefined-behaviour checks as well."""
import argparse
import glob
import json
import os
import random
import re
import shutil
import subprocess
import sys
import tempfile
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.join(ROOT, "tools", "port"))
import net_feel  # noqa: E402

GOOD = dict(oneway=20, draw=45)
FAR = dict(oneway=65, jitter=20, loss=5, draw=140)  # (netshape.py's line:far)
FAR_WS = dict(oneway=65, jitter=20, loss=5, tcp=1, draw=430, drawJit=30)
STALL = dict(FAR, stallEvery=30000)
STALL_WS = dict(FAR_WS, stallEvery=30000)
LATE, BACK, CORR, POPS = "Others drawn late", "... normal again after a stall", "Visible corrections a minute", "Pops"
SCORR, SPOPS, FOES = "Corrections a stall", "Pops a stall", "Enemies standing in a walk"
LCORR, FLATE = "Corrections a load of theirs", "Enemies drawn late"
OWN, KEYS = "Own character moved by the host", "Own walk and jump"
MISS, LOST = "Good presses called a miss", "Lost sessions, seats, characters"

# name: (what is made, the column it must find, the rows that must fail, which side's (1 host, 2 guest, 3 both), {player: the
# rows that must be not proven})
SESSIONS = {
    "good": (GOOD, "good", [], 3),
    "far": (FAR, "far", [], 3),
    "farws": (FAR_WS, "far-ws", [], 3),
    "stall": (STALL, "stall", [], 3),
    "stallws": (STALL_WS, "stall-ws", [], 3),
    # one thing wrong each: that line fails, and no other
    "late": (dict(GOOD, draw=85), "good", [LATE, FLATE], 3),
    "latefar": (dict(FAR, draw=185), "far", [LATE, FLATE], 3),
    "latews": (dict(FAR_WS, draw=520), "far-ws", [LATE, FLATE], 3),
    "corr": (dict(GOOD, corr=2), "good", [CORR], 3),
    "corrfar": (dict(FAR, corr=3), "far", [CORR], 3),
    "corrfarok": (dict(FAR, corr=0.9), "far", [], 3),
    "pops": (dict(FAR, pops=0.4), "far", [POPS], 3),
    "foes": (dict(FAR, still=0.2), "far", [FOES], 2),
    "foesgood": (dict(GOOD, still=0.035), "good", [FOES], 2),
    "own": (dict(FAR, held=40), "far", [OWN], 2),
    "ownok": (dict(FAR, held=9), "far", [], 2),
    "owngood": (dict(GOOD, held=3), "good", [OWN], 2),
    "keys": (dict(GOOD, pressLate=0.3), "good", [KEYS], 2),
    "miss": (dict(FAR, missed=1), "far", [MISS], 2),
    "lost": (dict(FAR, lost=1), "far", [LOST], 2),
    "slowback": (dict(STALL, recover=1800), "stall", [BACK], 3),
    "stallcorr": (dict(STALL, stallCorr=3, recover=900), "stall", [SCORR], 3),
    "stallpops": (dict(STALL, stallPops=2, recover=900), "stall", [SPOPS], 3),
    # the clocks: drifting apart, one going round, devices that slept, frames that stop, repeats, other screens
    "drift": (dict(FAR, drift=150, minutes=40), "far", [], 3),
    "wrap": (dict(FAR, wrap=1), "far", [], 3),
    "sleep": (dict(FAR, sleep=1), "far", [], 3),
    "hitch": (dict(FAR, hitch=1, stallMs=1500), "far", [], 3),
    "dup": (dict(FAR, dup=1, jitter=90, oneway=30), "far", [], 3),
    "hz30": (dict(FAR, fps=30), "far", [], 3),
    "hz144": (dict(FAR, fps=144), "far", [], 3),
    # calls the game forgot: nothing seen is not nothing wrong
    "noplace": (dict(GOOD, noPlace=1), "good", [], 3, {1: [CORR, POPS], 2: [CORR, POPS]}),
    "nocorr": (dict(GOOD, noCorrect=1), "good", [], 3, {1: [CORR], 2: [CORR]}),
    # the host alone for long, then a friend for a while: only the time together counts
    "alone": (dict(FAR, corr=3, join=50, leave=2, minutes=62), "far", [CORR], 3),
    "alonegood": (dict(GOOD, corr=0.2, join=50, leave=2, minutes=62), "good", [CORR], 3),
    "brief": (dict(GOOD, join=8, minutes=12, leave=1), "good", [], 3, {1: [CORR, POPS], 2: [CORR, POPS]}),
    "never": (dict(GOOD, noShow=1), "good", [KEYS], 2),
    # both devices load for 1.5 s once a minute, and send nothing meanwhile: a good line all the same
    "loads": (dict(GOOD, hitch=2, stallMs=1500, stallCorr=0), "good", [], 3),
    "loadslate": (dict(GOOD, hitch=2, stallMs=1500, stallCorr=0, draw=100), "good", [LATE, FLATE], 3),
    "loadscorr": (dict(GOOD, hitch=2, stallMs=1500, stallCorr=1), "good", [LCORR], 3),
    # a phone locked for 45 s, its clock standing or running
    "lock": (dict(GOOD, jitter=20, oneway=10, lock=1, stallMs=45000), "good", [], 3),
    "lockrun": (dict(GOOD, jitter=20, oneway=10, lock=2, stallMs=45000), "good", [], 3),
    "roomlate": (dict(FAR, drawRoom=260), "far", [FLATE], 2),
    "foepops": (dict(FAR, foes=600), "far", [POPS], 1, {2: [FLATE, FOES]}),
    # both kinds of route in one session, each held to its own limits
    "mixed": (dict(FAR, mixed=1, drawWs=420, wsMore=40), "far-ws", [], 3),
    "mixedlate": (dict(FAR, mixed=1, drawWs=300, wsMore=40, draw=450), "far-ws", [LATE + " (UDP)", FLATE + " (UDP)"], 3),
    "fallback": (dict(FAR, mixed=2, drawWs=420, wsMore=40, stallMs=1500), "far", [], 3),
}

BAD = []


def check(ok, what):
    if not ok:
        BAD.append(what)
        print("  WRONG:", what)


def session(exe, d, name, made, column, fails, whose, opens=None):
    args = [f"{k}={v}" for k, v in made.items()]
    subprocess.run([exe, "session", d, name, "seed=%d" % (len(name) * 7 + ord(name[0])), *args], check=True, timeout=300)
    paths = [os.path.join(d, f"{name}.{s}.txt") for s in ("host", "guest")]
    truth = json.load(open(os.path.join(d, f"{name}.truth.json"), encoding="utf-8"))
    sides, out, _, code = net_feel.analyse(paths)
    check(len(out) == 2, f"{name}: two sides")
    line = []
    for o, t in zip(out, truth, strict=True):
        i = o["side"].me
        who = f"{name}, player {i}"
        rows = {r[0]: r for r in o["rows"]}
        bad = [r[0] for r in o["rows"] if r[3] == net_feel.FAIL]
        want = [x for x in fails if whose & i and (i == 2 or not x.startswith(FLATE))]
        check(o["column"] == column, f"{who}: taken for {o['column']}, made as {column}")
        check(bad == want, f"{who}: failed {bad}, should have {want}")
        unproven = [r[0] for r in o["rows"] if r[3] == net_feel.OPEN]
        check(unproven == (opens or {}).get(i, []), f"{who}: not proven: {unproven}")
        s = o["side"]
        for kind, key in (("udp", "late"), ("ws", "lateWs")):
            late = net_feel.pct(net_feel.lateness(s.drawn, s, o["who"], o["offsets"], kind)[0]) or 0
            check(abs(late - t[key]) <= 12, f"{who}: drawn {late} ms late ({kind}), truly {t[key]}")
        late, true_late = net_feel.pct(o["late"]), max(t["late"], t["lateWs"])
        check(not s.wrong and not s.missing, f"{who}: {s.wrong} lines wrong, {s.missing} missing")
        chars = [c for c in s.chars if c["id"] == o["who"] - 1]
        corr, pops = sum(c["corr"] for c in chars), sum(c["pops"] for c in chars)
        check(corr == t["corr"], f"{who}: {corr} corrections, truly {t['corr']}")
        check(made.get("noPlace") or pops == t["pops"], f"{who}: {pops} pops, truly {t['pops']}")
        if t["foePops"]:
            pops = sum(c["pops"] for c in s.chars if c["id"] == 8)
            check(pops == t["foePops"], f"{who}: {pops} pops of an enemy, truly {t['foePops']}")
        check(len(s.stalls) == t["stalls"], f"{who}: {len(s.stalls)} stalls, truly {t['stalls']}")
        corr = sum(c["corr_s"] for c in chars)
        pops = sum(c["pops_s"] for c in chars)
        check(made.get("noPlace") or made.get("noCorrect") or corr == t["stallCorr"] and pops == t["stallPops"],
              f"{who}: in stalls {corr} corrections and {pops} pops, truly {t['stallCorr']} and {t['stallPops']}")
        for x in s.stalls:
            if x is s.stalls[-1] and x["back"] == -1:
                continue  # (the session's end came first)
            check(abs(x["ms"] - made.get("stallMs", 2000)) <= (350 if made.get("tcp") else 150), f"{who}: a stall of {x['ms']} ms, truly {made.get('stallMs', 2000)}")
            check(0 <= x["back"] <= 1000 if made.get("mixed") else abs(x["back"] - made.get("recover", 500)) <= 60,
                  f"{who}: {x['back']} ms until as before, truly {made.get('recover', 500)}")
        f = o["facts"]
        if made.get("tcp"):
            check(f["loss"] is None, f"{who}: a loss on a WebSocket")
        else:
            true = 100.0 * t["dropped"] / t["sent"]
            check(abs(f["loss"] - true) < 0.35, f"{who}: {f['loss']:.2f}% lost, truly {true:.2f}%")
            check(made.get("jitter", 0) > 30 or abs(f["jitter"] - t["jitterStep"]) < 360 / made.get("fps", 60),
                  f"{who}: {f['jitter']} ms uneven, truly {t['jitterStep']}")
        check(made.get("mixed") or abs(f["rtt"] - t["rtt"]) <= 8, f"{who}: a round trip of {f['rtt']} ms, truly {t['rtt']}")
        if t["walk"]:
            foe = [c for c in s.chars if c["id"] == 8]
            got, true = 100 * sum(c["still"] for c in foe) / sum(c["walk"] for c in foe), 100 * t["still"] / t["walk"]
            check(abs(got - true) < 1, f"{who}: the enemy stood in {got:.1f}% of its walk, truly {true:.1f}%")
        line.append(f"late {late} ({true_late}), " + (f"loss {f['loss']:.1f}, " if f["loss"] is not None else "") +
                    f"stalls {len(s.stalls)}, " + ("fails: " + ", ".join(bad) if bad else "all pass"))
        del rows
    check(code == (1 if fails else 2 if opens or any(o["milder"] for o in out) else 0), f"{name}: exit {code}")
    print(f"  {name:10} host: {line[0]} | guest: {line[1]}")
    return paths


def words(path):
    """nothing in a file but the format's own letters and numbers"""
    data = open(path, "rb").read()
    ok = re.fullmatch(rb"PCFEEL 1\n(?:[HLDNCUSOPGKIFJBE](?: (?:-?\d+(?::\d+)?|\|))+\n)+", data) is not None
    check(ok, f"{os.path.basename(path)}: something in it that isn't the format's")


def cut(d, paths):
    """half a file: the rest still counts, and it says so; cut at every length, never a crash"""
    data = open(paths[1], "rb").read()
    half = os.path.join(d, "half.guest.txt")
    with open(half, "wb") as f:
        f.write(data[:len(data) // 2 + 3])
    _, out, notes, code = net_feel.analyse([paths[0], half])
    g = next(o for o in out if o["side"].me == 2)
    check(code == 2, f"half a file: exit {code}, should be 2 (not proven)")
    check(any("cut off" in n for n in notes), "half a file: it doesn't say so")
    check(4 < g["side"].minutes < 6, f"half a file: {g['side'].minutes} minutes of 10")
    check([r[3] for r in g["rows"] if r[0] == LOST] == [net_feel.OPEN], "half a file: lost sessions can't be known")
    late = net_feel.pct(g["late"])
    truth = json.load(open(paths[1].replace(".guest.txt", ".truth.json"), encoding="utf-8"))[1]["late"]
    check(abs(late - truth) <= 12, f"half a file: drawn {late} late, truly {truth}")
    print(f"  half a file: {g['side'].minutes:.1f} minutes read, drawn {late} ms late ({truth}), exit {code}: {notes}")
    rng, read, refused = random.Random(3), 0, 0
    for i in range(400):
        part = bytearray(data[:rng.randrange(len(data)) if i % 2 else 6000])
        for _ in range(0 if i % 4 == 1 else rng.randrange(1, 60)):  # and with wrong bytes in it
            part[rng.randrange(len(part))] = rng.choice(b"0123456789 :|-\nLDNCSOPGKFJBEU\x00\xff")
        with open(half, "wb") as f:
            f.write(part)
        try:
            net_feel.analyse([paths[0], half])
            read += 1
        except net_feel.Bad:
            refused += 1
    print(f"  400 files cut or with wrong bytes: {read} read as far as they go, {refused} refused, no crash")


def damaged(d, made):
    """lines that are lost: never a pass, whatever is left"""
    bad = os.path.join(d, "bad.guest.txt")

    def verdict(what, pair, data, want):
        with open(bad, "wb") as f:
            f.write(data)
        _, _, notes, code = net_feel.analyse([pair[0], bad])
        check(code == want, f"{what}: exit {code}, should be {want}")
        print(f"  {what}: exit {code} ({notes[0] if notes else ''})")

    good = open(made["good"][1], "rb").read()
    lines = good.split(b"\n")
    verdict("a whole good file", made["good"], good, 0)
    n = next(i for i, x in enumerate(lines) if x.startswith(b"C "))
    verdict("a wrong letter in one line", made["good"], b"\n".join([*lines[:n], b"C x" + lines[n][3:], *lines[n + 1:]]), 2)
    verdict("one line gone", made["good"], b"\n".join(lines[:n] + lines[n + 1:]), 2)
    end = next(i for i, x in enumerate(lines) if x.startswith(b"E "))
    e = lines[end].split()
    verdict("full before its end", made["good"], b"\n".join([*lines[:end], b" ".join([e[0], e[1], b"1524", e[3]]), b""]), 2)


def crafted(d, other):
    """files made to keep the reader busy: refused, or read in a time that grows with their size only"""
    bad = os.path.join(d, "bad.guest.txt")
    zero = " 0" * 5
    pair = ["L {t} 1 3 40 1 130 130 1 5 1 5 0 0 0 1 0 0 0 0", "D {t} 1 5 90:2 |"]
    many = {
        "20,000 clock jumps": [f"B {t} 1" for t in range(20000)] + [p.format(t=20000 + i * 40) for i in range(3000) for p in pair],
        "290 jumps, 20,000 lines, stalls and loads": [f"{'BJ'[t % 2]} {t} 1" for t in range(290)] + [
            x.format(t=1000 + i * 30000) for i in range(20000)
            for x in (*pair, "S {t} 1 400 500 0 1 1", "F {t} 600", "C {t} 8 9 9" + zero[:8])],
    }
    twin = os.path.join(d, "bad.host.txt")
    for what, rows in many.items():
        end = f"E 604000000 0 {len(rows) + 1}"
        with open(bad, "w", encoding="ascii", newline="\n") as f:
            f.write("\n".join(["PCFEEL 1", "H 701 2 0 5 2097152", *rows, end, ""]))
        with open(twin, "w", encoding="ascii", newline="\n") as f:  # (one that fits it, so all of the work is done)
            rows = [re.sub(r"^([LDSB] \d+) 1", r"\1 2", x) for x in rows]
            f.write("\n".join(["PCFEEL 1", "H 701 1 1 5 2097152", *rows, end, ""]))
        t0 = time.process_time()
        said = []
        for files in ([other, bad], [bad], [twin, bad]):
            try:
                said.append(f"exit {net_feel.analyse(files)[3]}")
            except net_feel.Bad as e:
                said.append(f"refused ({e})")
        took = time.process_time() - t0
        check(took < 40, f"{what}: {took:.0f} s of work")
        print(f"  {what}, {os.path.getsize(bad) >> 10} KB, with another's, alone, with its twin: {', '.join(said)}; {took:.1f} s of work")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--clang")
    ap.add_argument("--keep")
    ap.add_argument("--sanitize", action="store_true")
    a = ap.parse_args()
    clang = a.clang or shutil.which("clang") or r"C:\Program Files\LLVM\bin\clang.exe"
    d = a.keep or tempfile.mkdtemp(prefix="net_feel_")
    os.makedirs(d, exist_ok=True)
    exe = os.path.join(d, "net_feel_test.exe" if os.name == "nt" else "net_feel_test")
    build = [clang, "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-D_CRT_SECURE_NO_WARNINGS",
             "-I" + os.path.join(ROOT, "port", "include"), os.path.join(HERE, "net_feel_test.c"),
             os.path.join(ROOT, "port", "src", "common", "net_feel_core_pc.c")] + ([] if os.name == "nt" else ["-lm"])
    subprocess.run([*build, "-O2", "-o", exe], check=True)
    for what in (["unit"], ["hostile"], ["offline", d], ["long", d]):
        check(subprocess.run([exe, *what], timeout=600).returncode == 0, " ".join(what[:1]))
    if a.sanitize:
        san = exe.replace("net_feel_test", "net_feel_san")
        subprocess.run([*build, "-O1", "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=undefined", "-o", san],
                       check=True)
        env = dict(os.environ)
        for p in glob.glob(os.path.join(os.path.dirname(clang), "..", "lib", "clang", "*", "lib", "windows")):
            env["PATH"] = p + os.pathsep + env["PATH"]
        for what in (["unit"], ["hostile"], ["session", d, "san", "minutes=3", "stallEvery=30000", "loss=5", "jitter=20"]):
            check(subprocess.run([san, *what], env=env, timeout=900).returncode == 0, "sanitized " + what[0])
        print("sanitized: address and undefined-behaviour checks ran")
    print("sessions (in brackets the truth):")
    made = {}
    for name, (opts, column, fails, whose, *opens) in SESSIONS.items():
        made[name] = session(exe, d, name, opts, column, fails, whose, *opens)
        for p in made[name]:
            words(p)
    words(os.path.join(d, "long4.guest.txt"))
    cut(d, made["stall"])
    damaged(d, made)
    crafted(d, made["far"][0])
    # one file alone: a guess, and it says so; two sessions' files; a file twice; offline; not a recording
    _, out, _, code = net_feel.analyse([made["far"][1]])
    check(code == 2 and abs(net_feel.pct(out[0]["late"]) - 143) < 20, f"one file: exit {code}, {net_feel.pct(out[0]['late'])}")
    print(f"  one file alone: about {net_feel.pct(out[0]['late'])} ms late, exit {code}")
    odd = os.path.join(d, "odd.txt")
    with open(odd, "wb") as f:
        f.write(b"\x00\xff" * 5000)
    for what, files in (("two sessions' files", [made["far"][0], made["wrap"][1]]), ("one file twice", [made["far"][0]] * 2),
                        ("offline", [os.path.join(d, "offline.host.txt")]), ("not a recording", [odd])):
        try:
            net_feel.analyse(files)
            check(False, f"{what}: taken")
        except net_feel.Bad as e:
            print(f"  {what}: refused ({e})")
    # three players: guests 2 and 3 hear each other through the host, with no round trip or count of packets of their own
    subprocess.run([exe, "three", d], check=True, timeout=300)
    three = [os.path.join(d, f"three.{i}.txt") for i in (1, 2, 3)]
    _, out, _, code = net_feel.analyse(three)
    pairs = [(o["side"].me, o["who"], o["column"], len(o["rows"])) for o in out]
    # (what isn't about one player is judged once a file: 9 lines, else 3)
    want = [(a, b, "far", 9 if b == (2 if a == 1 else 1) else 3) for a in (1, 2, 3) for b in (1, 2, 3) if a != b]
    check(pairs == want, f"three players: {pairs}")
    check(code == 2 and not any(o["milder"] for o in out), f"three players: exit {code}")
    late = {(o["side"].me, o["who"]): net_feel.pct(o["late"]) for o in out}
    check(len(late) == 6 and all(abs(v - 145) < 14 for v in late.values()), f"three players: {late}")
    print(f"  three players: exit {code}, drawn late {late}")
    # a good line can't prove Far
    _, out, _, code = net_feel.analyse(made["good"], "far")
    check(code == 2 and all(o["milder"] for o in out), "a good line proves Far")
    print(f"  a good line held to Far: exit {code} ({out[0]['milder']})")
    if not a.keep:
        shutil.rmtree(d, ignore_errors=True)
    print("net_feel_check:", f"{len(BAD)} WRONG" if BAD else "ok")
    return 1 if BAD else 0


if __name__ == "__main__":
    sys.exit(main())
