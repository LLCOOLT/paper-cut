#!/usr/bin/env python3
"""The hidden route without a game: compiles tests/port/online_route_test.c (a host and a player, port/src/common/
online_ice_pc.c and online_turn_pc.c twice, libjuice with our agent.c, its own TURN server) and plays each case many times,
several at once. Everything stays on this computer.

  python tests/port/online_route_check.py --juice DIR [--joins 100] [--each 50] [--at-once 12] [--case CASE]

--juice: libjuice 1.7.4's sources (the dependency cache's src/libjuice-1.7.4, or a build's _deps/libjuice-src).
A join counts when both sides are up within 5 s of the link on a far line (150 ms there and back, 5% lost): 95 in 100."""
import argparse
import concurrent.futures
import glob
import os
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
COMMON = os.path.join(ROOT, "port", "src", "common")
JUICE = ("addr crc32 const_time conn conn_poll conn_thread conn_mux base64 hash hmac ice juice log random server stun "
         "timestamp tcp turn udp").split()
# who may see an address: each side's choice about Direct connection, and what the messages between the games then hold
SAY = tuple("say_" + n for n in ("nobody both friends all_friends listed all_listed host player host_relay player_relay unsaid "
                                 "stale offered no_more no_soon host_no_more host_no_soon host_less public_more public_soon "
                                 "public_friends public_all public_all_more passed passed_all removed removed_more relink "
                                 "relink_all relink_public").split())
CASES = ("refused", "garbled", "none", "stop", "expired", "dies", "relink", "blocked", "less", "whole")


def build(clang, juice, d, sanitize):
    san = ["-fsanitize=address,undefined", "-fno-sanitize-recover=undefined"] if sanitize else []
    inc = ["-I" + os.path.join(ROOT, "port", "include"), "-I" + os.path.join(ROOT, "port", "third_party", "libjuice"),
           "-I" + os.path.join(juice, "include")]
    defs = ["-D_CRT_SECURE_NO_WARNINGS", "-DJUICE_STATIC", "-DPORT_DIRECT=1"]
    jobs = []
    jdefs = defs + ["-DJUICE_EXPORTS", "-DUSE_NETTLE=0", "-DJUICE_ENABLE_LOCALHOST_ADDRESS=1",
                    "-DJUICE_RELAY_ONLY_TEST_ADDRESSES=1", "-DWIN32_LEAN_AND_MEAN", "-DNOMINMAX", "-w",
                    "-I" + os.path.join(juice, "include", "juice"), "-I" + os.path.join(juice, "src")]
    for f in JUICE:
        jobs.append((os.path.join(juice, "src", f + ".c"), "j_" + f, jdefs))
    jobs.append((os.path.join(ROOT, "port", "third_party", "libjuice", "agent.c"), "j_agent", jdefs))
    names = set()
    for h in ("online_ice.h", "online_turn.h"):
        with open(os.path.join(ROOT, "port", "include", "port", h), encoding="utf-8") as f:
            names |= set(re.findall(r"\b(port(?:Ice|Turn|NameLook)[A-Z]\w*)\(", f.read()))
    names |= {"portDirectMode", "portDirectRoomPrivate", "portDirectHostSays"}
    names |= {"portNameLookFree", "portNameLookDone", "portNameLookStart"}
    twin = ["-D%s=B_%s" % (n, n) for n in sorted(names)]
    ours = defs + ["-ffunction-sections", "-Wall", "-Wno-unused-function"]
    for f in ("online_ice_pc", "online_turn_pc"):
        jobs.append((os.path.join(COMMON, f + ".c"), "a_" + f, ours))
        jobs.append((os.path.join(COMMON, f + ".c"), "b_" + f, ours + twin))
    for f in ("online_line_pc", "online_faults_pc", "online_delta_pc", "online_bytes_pc"):
        jobs.append((os.path.join(COMMON, f + ".c"), f, ours))
    jobs.append((os.path.join(ROOT, "tests", "port", "online_route_test.c"), "test", ours))
    objs = []
    for src, name, flags in jobs:
        o = os.path.join(d, name + ".o")
        subprocess.run([clang, "-std=gnu11", "-O1", "-g", "-c", src, "-o", o] + flags + inc + (san if not name.startswith("j_") else []), check=True)
        objs.append(o)
    exe = os.path.join(d, "online_route_test.exe")
    subprocess.run([clang, "-o", exe] + san + objs + (["-lws2_32", "-lbcrypt"] if os.name == "nt" else ["-lpthread", "-lm"]), check=True)
    return exe


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--juice")
    ap.add_argument("--exe", help="one built before (--keep DIR's), for a quiet window: nothing is compiled")
    ap.add_argument("--clang")
    ap.add_argument("--joins", type=int, default=100)
    ap.add_argument("--each", type=int, default=50)
    ap.add_argument("--at-once", type=int, default=12)
    ap.add_argument("--case")
    ap.add_argument("--say", action="store_true", help="only who may see an address, each case --each times")
    ap.add_argument("--ports", type=int, default=21000, help="the first of the ports it uses (Windows keeps ranges to itself: "
                    "'no TURN server')")
    ap.add_argument("--build-only", action="store_true", help="with --keep")
    ap.add_argument("--keep", help="build here and leave it")
    ap.add_argument("--sanitize", action="store_true", help="our own files with the address and undefined-behaviour checks")
    a = ap.parse_args()
    if not a.exe and not a.juice:
        ap.error("--juice or --exe")
    clang = a.clang or shutil.which("clang") or r"C:\Program Files\LLVM\bin\clang.exe"
    bad = 0
    asan = glob.glob(os.path.join(os.path.dirname(clang), "..", "lib", "clang", "*", "lib", "windows"))
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as d:
        exe = a.exe or build(clang, a.juice, a.keep or d, a.sanitize)
        if a.build_only:
            print(exe)
            return 0

        def one(case, seed, at):
            env = dict(os.environ, TTYD_SYNC_STUN="none", TTYD_SYNC_UDP_BIND="127.0.0.1" if case in SAY else "",
                       PATH=os.pathsep.join(asan + [os.environ["PATH"]]),
                       TTYD_SYNC_UDP_FAULTS="line:%s,seed:%d" % ("far" if case in ("join", "less", "whole", "sessions") else "good", seed + 1))
            for more in (0, 9000, 18000):  # (a range Windows keeps to itself: the next one)
                p = subprocess.run([exe, case, str(seed), str(at + more)], env=env, capture_output=True, text=True, timeout=90)
                if "no TURN server" not in p.stdout:
                    break
            return p.returncode, (p.stdout.strip().splitlines() or ["(nothing said, code %d)" % p.returncode])[-1]

        pre = {}
        if a.say:  # (a few seconds each, hardly any work: all of them at once)
            with concurrent.futures.ThreadPoolExecutor(a.at_once) as ex:
                jobs = [(c, ex.submit(one, c, i, a.ports + n * 64))
                        for n, (c, i) in enumerate((c, i) for c in SAY for i in range(a.each))]
                for c, j in jobs:
                    pre.setdefault(c, []).append(j.result())
        for case in ([a.case] if a.case else SAY if a.say else ("join",) + CASES + SAY + (("sessions",) if a.sanitize else ())):
            n = a.joins if case == "join" else a.each
            with concurrent.futures.ThreadPoolExecutor(a.at_once) as ex:
                jobs = []
                for i in range(0 if pre else n):
                    jobs.append(ex.submit(one, case, i, a.ports + (len(jobs) % 400) * 64))
                res = pre.get(case) or [j.result() for j in jobs]
            good = [r for r in res if r[0] == 0]
            slow = [int(m.group(1)) for r in res for m in [re.search(r"slowest frame (\d+) ms", r[1])] if m]
            line = "%s: %d of %d" % (case, len(good), n)
            if case == "join":
                ups = sorted(max(map(int, re.search(r"up (-?\d+)/(-?\d+) ms", r[1]).groups())) for r in good)
                soon = sum(u <= 5000 for u in ups)
                line += ", up within 5 s: %d (half of them within %d ms, the slowest %d ms)" % (
                    soon, ups[len(ups) // 2] if ups else -1, ups[-1] if ups else -1)
                bad += soon * 100 < 95 * n
            else:
                bad += len(good) < n
            print(line + "; the slowest frame %d ms" % (max(slow) if slow else -1), flush=True)
            for r in [r for r in res if r[0] != 0][:3]:
                print("   " + r[1])
    print("online_route_check: %s" % ("FAILED" if bad else "ok"))
    return bad != 0


if __name__ == "__main__":
    sys.exit(main())
