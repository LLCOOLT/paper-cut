#!/usr/bin/env python3
"""The online play's line rules, without a game: compiles tests/port/online_line_test.c with port/src/common/online_line_pc.c
and online_faults_pc.c (clang alone) and runs it. A minute at most.

  python tests/port/online_line_check.py [--clang PATH] [--sanitize]"""
import argparse
import glob
import os
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--clang")
    ap.add_argument("--sanitize", action="store_true", help="with the address and undefined-behaviour checks")
    a = ap.parse_args()
    clang = a.clang or shutil.which("clang") or r"C:\Program Files\LLVM\bin\clang.exe"
    env = dict(os.environ)
    with tempfile.TemporaryDirectory() as d:
        exe = os.path.join(d, "online_line_test.exe")
        cmd = [clang, "-std=gnu11", "-Wall", "-Wextra", "-Werror", "-O2", "-g", "-D_CRT_SECURE_NO_WARNINGS",
               "-I" + os.path.join(ROOT, "port", "include"), os.path.join(ROOT, "tests", "port", "online_line_test.c"),
               os.path.join(ROOT, "port", "src", "common", "online_line_pc.c"),
               os.path.join(ROOT, "port", "src", "common", "online_faults_pc.c"), "-o", exe]
        if a.sanitize:
            cmd[1:1] = ["-fsanitize=address,undefined", "-fno-sanitize-recover=undefined"]
            for p in glob.glob(os.path.join(os.path.dirname(clang), "..", "lib", "clang", "*", "lib", "windows")):
                env["PATH"] = p + os.pathsep + env["PATH"]
        subprocess.run(cmd, check=True)
        return subprocess.run([exe], env=env).returncode


if __name__ == "__main__":
    sys.exit(main())
