#!/usr/bin/env python3
"""Do both ends of an online game carry a player on alike? Takes the game's own rules out of statesync_pc.c and
statesync_coop_pc.inc as they stand (what a game sends and leaves out: playerOutTo, coopOwnSend; where another game draws it:
placeSpan, ownAt, placeLate, ownLate), compiles them with net_smooth_pc.c and net_carry_test.c and plays players who turn, circle,
jump, stop and go over good, far and stalling lines, by the relay and direct, to three others at once; and a guest whose places go
on through the host (placeSend, gotPlace, passPlace), with exactly the packets lost that say where they stop or turn. And a
silence of every length from 100 ms to 2.5 s from every moment around a stop and a turn's end on, on every kind of line and with
what a poor line holds back (lineWaits, lineSlows): the first word that comes after it has to be enough. And one who
walks with a shaking hand or in a gentle curve over a line that fills up, which has to be slowed all the same. clang alone, two minutes
(four on a busy computer: under a shorter time limit its parts are stopped, and it says which);
compiled as the game is (-ffp-contract=off), so an ARM processor counts as every other.

  python tests/port/net_carry_check.py [--clang PATH] [--sanitize] [--seed N] [--root DIR] [--ends] [--gaps]

Fails where a player is drawn further off their way, later or with more hops than by the rules before it, or runs on past the end of
a movement."""
import argparse
import glob
import os
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
DEFINES = ("INTERP_MAX_MS PLACES_APART_MS PLAYER_SAME_MS PLAYER_SAME_COOP_MS PLAYER_SAME_COOP_MAX_MS LIGHT_SAME_MS DR_EPS "
           "DR_DIR_EPS DR_BASE_MS DR_MAX_MS DR_CARRY_MS DIRECT_EVERY LOOK_REPEAT_MS LOOK_REPEAT_GAP_MS PLAYER_AWAY_EVERY "
           "SAMPLES OTHER_EASES").split()
PLAYER = ("playerSame drLook drCarry drFrom carriedFrom placeSpan sameCapMs sameWaitMs drOff drDirOff drFitsOn drFits "
          "drWaitMs placeWent directTo directEvery smoothNow placeWhole playerOutTo lerpAngle interpTarget placeLate "
          "between bodiesAt").split()
OWN = "ownLook ownCarry ownFromOf ownFrom ownFits ownLate ownTarget ownAt ownWent gotOwnPlace".split()
STANDS = "standsFor placeStands allStand standT standAt standDir".split()  # (since a place says who stands)
STANDS_DEFINES = "STANDS_MOST STANDS_EPS STANDS_DIR_EPS STANDS_BREAK_MS".split()
GAPS_BESIDE = 4  # (their rooms in so many runs side by side)
LINE = "lineKeyOf lineMay lineLetGo lineWaits lineSlows".split()  # (what a poor line holds back, statesync_line_pc.inc)
OWN_DEFINES = "OWN_FACE OWN_HIST OWN_PLACE_AFTER_MS OWN_SAME_MS OWN_SAME_MAX_MS".split()
ALONE = "placePut placeGet placeBy placeSend placeFrom".split()  # (a place as its places alone, statesync_wire_pc.inc)
PASS = ("ringPut", "wayTo", "endAgain", "passFrom", "passStands", "passHas", "passWent", "passWhole", "passTo", "passPlace",
        "passFrame")  # (since the host passes places on by what each player has: a checkout before it has none)
PASS_DEFINES = "END_AGAIN PASS_QUIET_MS PASS_SAME_MS".split()


def taken(root):
    def read(name):
        with open(os.path.join(root, "port", "src", "common", name), encoding="utf-8") as f:
            return f.read()

    def one(text, pattern, what):
        m = re.search(pattern, text, re.M | re.S)
        if m is None:
            sys.exit("net_carry_check: %s isn't where it was: put this check right" % what)
        return m.group(0).rstrip() + "\n"

    def func(text, name):
        return one(text, r"^static [^\n;{}]*?\b%s\([^;{}]*?\) \{\n.*?^\}\n" % name, name)

    game, wire = read("statesync_pc.c"), read("statesync_wire_pc.inc")
    coop = read("statesync_coop_pc.inc")
    line = read("statesync_line_pc.inc")
    passes, stands = "static void passPlace(" in game, "static uint8_t standsFor(" in game
    player = PLAYER + (list(PASS) if passes else []) + (STANDS if stands else [])
    out = [re.sub(r"/\*.*", "", one(game, r"^#define %s [^\n]*\n" % d, d), flags=re.S) + "\n"
           for d in DEFINES + (PASS_DEFINES if passes else []) + (STANDS_DEFINES if stands else [])]
    out.append(one(game, r"^typedef struct PlayerMsg \{.*?^\} PlayerMsg;\n", "PlayerMsg"))
    out.append(one(game, r"^typedef struct Other \{.*?^\} Other;\n", "Other"))
    out.append(one(game, r"^typedef struct PlaceOut \{.*?^\} PlaceOut;\n", "PlaceOut"))
    if passes:
        out.append(one(game, r"^#define END_AGAIN_MS\([^\n]*\n", "END_AGAIN_MS"))
        out.append("#define HAVE_PASS 1\n" + one(game, r"^typedef struct PassOut \{.*?^\} PassOut;\n", "PassOut"))
    out.append(one(game, r"^#define PLAYER_070 [^\n]*\n", "PLAYER_070"))
    if stands:
        out.append("#define HAVE_STANDS 1\n" + one(game, r"^typedef struct Stood \{.*?^\} Stood;\n", "Stood"))
        out.append("static Stood sStood[OTHER_EASES];\n")
    out.append("#include \"net_carry_rest.h\"\n")
    both = [(wire if n == "placeWhole" else game, n) for n in player] + [(wire, n) for n in ALONE] + [(game, "gotPlace")]
    out += [re.sub(r" \{\n.*", ";\n", func(t, n), flags=re.S) for t, n in both]
    out.append(one(wire, r"^#define PLACE_AFTER_MS [^\n]*\n", "PLACE_AFTER_MS"))
    out += [func(t, n) for t, n in both]
    out += [re.sub(r"/\*.*", "", one(coop, r"^#define %s [^\n]*\n" % d, d), flags=re.S) + "\n" for d in OWN_DEFINES]
    out.append(one(coop, r"^typedef struct OwnMsg \{.*?^\} OwnMsg;\n", "OwnMsg"))
    out.append(one(coop, r"^static struct \{\n    /\* the host, by seat \*/.*?^\} O\[5\];\n", "O[5]"))
    out.append("static OwnMsg sOwnFull[2];\n")
    out += [re.sub(r" \{\n.*", ";\n", func(coop, n), flags=re.S) for n in OWN]
    out += [func(coop, n) for n in OWN]
    send = func(coop, "coopOwnSend")
    a, b = send.find("        static OwnMsg sLast"), send.find("    {\n        const int soon")
    if a < 0 or b < 0:
        sys.exit("net_carry_check: coopOwnSend's two parts aren't where they were: put this check right")
    out.append("static void ownOut(OwnMsg m) {\n    {\n" + send[a:])
    names = LINE + (["lineStops"] if stands else [])
    out += [re.sub(r" \{\n.*", ";\n", func(line, n), flags=re.S) for n in names] + [func(line, n) for n in names]
    return "\n".join(out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--clang")
    ap.add_argument("--sanitize", action="store_true", help="with the address and undefined-behaviour checks: only run through, not judged")
    ap.add_argument("--seed", type=int, default=1, help="other walks and other luck")
    ap.add_argument("--ends", action="store_true", help="only where movements end, and what the relay carries")
    ap.add_argument("--gaps", action="store_true", help="only the silences around where movements end")
    ap.add_argument("--root", default=ROOT, help="another checkout's rules")
    a = ap.parse_args()
    clang = a.clang or shutil.which("clang") or shutil.which("cc") or r"C:\Program Files\LLVM\bin\clang.exe"
    env = dict(os.environ)
    with tempfile.TemporaryDirectory() as d:
        with open(os.path.join(d, "net_carry_real.inc"), "w", encoding="utf-8") as f:
            f.write(taken(a.root))
        exe = os.path.join(d, "net_carry_test.exe")
        cmd = [clang, "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function", "-Wno-unused-parameter", "-O2", "-g",
               "-ffp-contract=off", "-D_CRT_SECURE_NO_WARNINGS", "-I" + os.path.join(a.root, "port", "include"), "-I" + d,
               "-I" + os.path.join(ROOT, "tests", "port"), os.path.join(ROOT, "tests", "port", "net_carry_test.c"),
               os.path.join(a.root, "port", "src", "common", "net_smooth_pc.c"),
               os.path.join(a.root, "port", "src", "common", "online_line_pc.c"), "-o", exe]
        if a.sanitize:
            cmd[1:1] = ["-fsanitize=address,undefined", "-fno-sanitize-recover=undefined"]
            for p in glob.glob(os.path.join(os.path.dirname(clang), "..", "lib", "clang", "*", "lib", "windows")):
                env["PATH"] = p + os.pathsep + env["PATH"]
        if os.name == "nt":  # (clang takes there what no other system does)
            cmd.insert(1, "-Werror=microsoft-redeclare-static")
        else:
            cmd.append("-lm")
        subprocess.run(cmd, check=True)
        runs = [["short"] if a.sanitize else ["ends"] if a.ends else []] if not a.gaps else []
        if a.gaps or not (a.ends or a.sanitize):
            runs += [["gaps", str(i), str(GAPS_BESIDE)] for i in range(GAPS_BESIDE)]
        if a.sanitize:
            runs.append(["gaps", "9", "11"])  # (one room of them)
        out = [tempfile.TemporaryFile() for _ in runs]
        ps = [subprocess.Popen([exe, str(a.seed)] + r, env=env, stdout=o) for r, o in zip(runs, out)]
        codes = [p.wait() for p in ps]
        for o in out:
            o.seek(0)
            print(o.read().decode("utf-8", "replace").replace("\r\n", "\n"), end="")
            o.close()
        if a.sanitize:  # (only run through: a failed judgement there is no fault)
            codes = [c if c != 1 else 0 for c in codes]
        for r, c in zip(runs, codes):
            if c:  # (1: judged so, its lines above say what; anything else: it broke off, or was stopped, before its end)
                print("net_carry_check: %s: %s" % (" ".join(r) or "the movements", "not right" if c == 1 else "stopped, code %d" % c))
        print("net_carry_check: %s" % ("FAILED" if any(codes) else "ok"))
        return int(any(codes))


if __name__ == "__main__":
    sys.exit(main())
