#!/usr/bin/env python3
"""No address leaves a player's computer, first or again, but while both allow Direct connection: compiles
tests/port/online_kept_test.c (a host and a player: the game's own link, port/src/common/statesync_net_pc.c, and its direct
connection, online_ice_pc.c with libjuice, twice in one program) and plays each case several times, many at once.
Everything stays on this computer.

  python tests/port/online_kept_check.py [--juice DIR] [--each 12] [--at-once 24] [--case CASE] [--tree DIR]

--juice: libjuice 1.7.4's sources (else the dependency cache's). --tree: another copy of port/ whose sources are tested."""
import argparse
import concurrent.futures
import os
import re
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from online_route_check import JUICE, ROOT  # noqa: E402

HERE = os.path.dirname(os.path.abspath(__file__))
SIDE = ("online_ice_pc", "online_turn_pc")
BOTH = ("online_line_pc", "online_faults_pc", "online_delta_pc", "online_bytes_pc")


def build(clang, juice, tree, d):
    inc = ["-I" + os.path.join(tree, "port", "include"), "-I" + os.path.join(ROOT, "include"),
           "-I" + os.path.join(tree, "port", "third_party", "libjuice"), "-I" + os.path.join(juice, "include"), "-I" + HERE]
    defs = ["-D_CRT_SECURE_NO_WARNINGS", "-DJUICE_STATIC", "-DPORT_DIRECT=1"]
    jdefs = defs + ["-DJUICE_EXPORTS", "-DUSE_NETTLE=0", "-DJUICE_ENABLE_LOCALHOST_ADDRESS=1", "-DWIN32_LEAN_AND_MEAN",
                    "-DNOMINMAX", "-w", "-I" + os.path.join(juice, "include", "juice"), "-I" + os.path.join(juice, "src")]
    ours = defs + ["-DTARGET_PC=1", "-DNDEBUG=1", "-funsigned-char", "-fno-strict-aliasing", "-fwrapv", "-w",
                   "-Werror=implicit-function-declaration", "-Werror=incompatible-pointer-types"]
    game = ours + ["-DNONMATCHING=1", "-DBUILD_VERSION=1", "-DSDK_REVISION=1", "-DVERSION_G8ME01", '-DPORT_GAME_ID="G8ME01"',
                   "-DPORT_ONLINE_WS=1", "-I" + os.path.join(ROOT, "libs", "dolsdk2004", "include"),
                   "-I" + os.path.join(ROOT, "libs", "musyx", "include"), "-include",
                   os.path.join(tree, "port", "include", "port_prefix.h"), "-iquote", os.path.join(ROOT, "include", "sdk")]
    side = os.path.join(d, "online_kept_side.c")  # (it takes the link's source from the tree under test)
    with open(os.path.join(HERE, "online_kept_side.c"), encoding="utf-8") as f, open(side, "w", encoding="utf-8") as g:
        g.write(f.read().replace("../../port/src/common/", os.path.join(tree, "port", "src", "common").replace("\\", "/") + "/"))

    with open(os.path.join(tree, "port", "src", "common", "statesync_net_pc.c"), encoding="utf-8") as f:
        game += [] if "linesGo(" in f.read() else ["-DKEPT_NO_LINES"]  # (--tree: one from before lines waited without a number)

    def cc(job):
        src, name, flags = job
        o = os.path.join(d, name + ".o")
        subprocess.run([clang, "-std=gnu11", "-O1", "-g", "-c", src, "-o", o] + flags + inc, check=True)
        return o

    def common(f):
        return os.path.join(tree, "port", "src", "common", f + ".c")

    jobs = [(os.path.join(juice, "src", f + ".c"), "j_" + f, jdefs) for f in JUICE]
    jobs.append((os.path.join(tree, "port", "third_party", "libjuice", "agent.c"), "j_agent", jdefs))
    jobs += [(common(f), f, ours) for f in BOTH]
    jobs += [(os.path.join(HERE, "online_kept_" + f + ".c"), f, ours) for f in ("test", "stubs")]
    host = [(common(f), "a_" + f, ours) for f in SIDE] + [(side, "a_side", game + ["-DSIDE=0"])]
    with concurrent.futures.ThreadPoolExecutor(8) as ex:
        objs = list(ex.map(cc, jobs + host))
        # the player's side: every name the host's three files make, with B_ in front
        nm = os.path.join(os.path.dirname(clang), "llvm-nm" + (".exe" if os.name == "nt" else ""))
        nm = nm if os.path.exists(nm) else shutil.which("llvm-nm") or "nm"
        out = subprocess.run([nm, "-g", "--defined-only"] + objs[-len(host):], check=True, capture_output=True, text=True).stdout
        names = sorted(set(re.findall(r"\b[TDBRC] _?((?:port|ss|kept)[A-Z]\w*)$", out, re.M)))
        names_h = os.path.join(d, "twin.h")
        with open(names_h, "w", encoding="utf-8") as f:
            f.writelines("#define %s B_%s\n" % (n, n) for n in names)
        twin = ["-include", names_h]
        objs += list(ex.map(cc, [(common(f), "b_" + f, ours + twin) for f in SIDE] + [(side, "b_side", game + twin + ["-DSIDE=1"])]))
    exe = os.path.join(d, "online_kept_test.exe")
    subprocess.run([clang, "-g", "-o", exe] + objs + (["-lws2_32", "-lbcrypt", "-ladvapi32", "-lwinmm"] if os.name == "nt" else
                                                      ["-lpthread", "-lm"]), check=True)
    return exe


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--juice", default=os.path.join(os.environ.get("TTYD_DEPS_CACHE") or os.path.expanduser("~/.papercut-deps"),
                                                    "src", "libjuice-1.7.4"))
    ap.add_argument("--tree", default=ROOT)
    ap.add_argument("--clang")
    ap.add_argument("--each", type=int, default=12)
    ap.add_argument("--at-once", type=int, default=24)
    ap.add_argument("--case")
    ap.add_argument("--keep", help="build here and leave it")
    a = ap.parse_args()
    if not os.path.isdir(a.juice):
        print("online_kept_check: skipped (no libjuice sources at %s)" % a.juice)
        return 0
    clang = a.clang or shutil.which("clang") or r"C:\Program Files\LLVM\bin\clang.exe"
    with open(os.path.join(HERE, "online_kept_test.c"), encoding="utf-8") as f:
        cases = re.findall(r'^    \{"(\w+)", [01], ', f.read(), re.M)
    bad = 0
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as d:
        exe = build(clang, a.juice, os.path.abspath(a.tree), a.keep or d)

        def one(case, seed):
            env = dict(os.environ, TTYD_SYNC_STUN="none", TTYD_SYNC_UDP_BIND="127.0.0.1")
            try:
                p = subprocess.run([exe, case, str(seed)], env=env, capture_output=True, text=True, timeout=90)
            except subprocess.TimeoutExpired:
                return 1, ["(stood still)"]
            return p.returncode, (p.stdout.strip().splitlines() or ["(nothing said, code %d)" % p.returncode])

        with concurrent.futures.ThreadPoolExecutor(a.at_once) as ex:
            jobs = [(c, ex.submit(one, c, i)) for i in range(a.each) for c in ([a.case] if a.case else cases)]
            res = {}
            for c, j in jobs:
                res.setdefault(c, []).append(j.result())
        for c, rs in res.items():
            failed = [r for r in rs if r[0] != 0]
            bad += len(failed)
            print("%s: %d of %d" % (c, len(rs) - len(failed), len(rs)))
            for r in failed[:2]:
                print("\n".join("   " + t for t in r[1] if not t.startswith("[sync]")))
    print("online_kept_check: %s" % ("FAILED" if bad else "ok"))
    return bad != 0


if __name__ == "__main__":
    sys.exit(main())
