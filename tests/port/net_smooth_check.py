#!/usr/bin/env python3
"""How late the others are drawn online and how often they are put right, with the parts on against off, without a game:
compiles and runs net_smooth_test.c (the players) and npc_smooth_test.c (the enemies), seen_past_test.c (a touch, judged
where the guest saw it), mario_lead_test.c (a guest who leads Mario) with the game's own net_smooth_pc.c
and npc_smooth_pc.c (clang alone, two minutes; compiled as the game is, with
-ffp-contract=off, so an ARM processor counts as every other). They fail where the parts draw anyone later, or less
steadily, than without them. release.py runs it: no build ships without it.

  python tests/port/net_smooth_check.py [--clang PATH] [--sanitize]"""
import argparse
import glob
import os
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
TESTS = {"net_smooth_test": ["net_smooth_pc.c"], "npc_smooth_test": ["npc_smooth_pc.c"],
         "seen_past_test": ["seen_past_pc.c", "npc_smooth_pc.c", "net_smooth_pc.c"],
         "mario_lead_test": ["mario_lead_core_pc.c", "net_smooth_pc.c", "seen_past_pc.c"]}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--clang")
    ap.add_argument("--sanitize", action="store_true", help="with the address and undefined-behaviour checks")
    a = ap.parse_args()
    clang = a.clang or shutil.which("clang") or shutil.which("cc") or r"C:\Program Files\LLVM\bin\clang.exe"
    env = dict(os.environ)
    bad = 0
    with tempfile.TemporaryDirectory() as d:
        for name, files in TESTS.items():
            exe = os.path.join(d, name + ".exe")
            cmd = [clang, "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-O2", "-g", "-ffp-contract=off",
                   "-D_CRT_SECURE_NO_WARNINGS",
                   "-I" + os.path.join(ROOT, "port", "include"), os.path.join(ROOT, "tests", "port", name + ".c"),
                   *(os.path.join(ROOT, "port", "src", "common", f) for f in files), "-o", exe]
            if a.sanitize:
                cmd[1:1] = ["-fsanitize=address,undefined", "-fno-sanitize-recover=undefined"]
                for p in glob.glob(os.path.join(os.path.dirname(clang), "..", "lib", "clang", "*", "lib", "windows")):
                    env["PATH"] = p + os.pathsep + env["PATH"]
            if os.name != "nt":
                cmd.append("-lm")
            subprocess.run(cmd, check=True)
            bad |= subprocess.run([exe], env=env).returncode
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
