#!/usr/bin/env python3
"""A wanted poster's bounty after a save state is loaded, on the real wanted_posters_aurora.c with its data where
CMakeLists.txt puts it: in the save states' sections (TTYD_SNAPSHOT_SECTION) or outside, where the bounty Mario met
was a plain enemy, and beating it counted for nothing. No disc, no game run; a few seconds. Needs clang and lld.

  python tests/port/wanted_state_check.py [--clang CLANG] [--outside]

--outside: as if it weren't in the sections (it must fail then)."""
import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SOURCE = "wanted_posters_aurora"


def placed():
    """the file is in one of CMakeLists.txt's lists of port/src/aurora files whose data goes to the sections"""
    with open(os.path.join(ROOT, "CMakeLists.txt"), encoding="utf-8") as f:
        text = re.sub(r"#[^\n]*", "", f.read())
    for names, body in re.findall(r"foreach\(_f ([^)]*)\)(.*?)endforeach\(\)", text, re.S):
        if SOURCE in names.split() and re.search(r"port/src/aurora/\$\{_f\}\.c.*?TTYD_SNAPSHOT_SECTION=1", body, re.S):
            return True
    return False


def run(cmd):
    return subprocess.run(cmd, capture_output=True, text=True, errors="replace")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--clang")
    ap.add_argument("--outside", action="store_true")
    a = ap.parse_args()
    clang = a.clang or shutil.which("clang") or r"C:\Program Files\LLVM\bin\clang.exe"
    p = lambda *n: os.path.join(ROOT, *n)  # noqa: E731
    version = re.search(r"version (\d+)", run([clang, "--version"]).stdout)
    flags = ["-std=gnu11", "-O1", "-g", "-w", "-DTARGET_PC=1", "-DNONMATCHING=1", "-DNDEBUG=1", "-D_USE_MATH_DEFINES=1",
             "-D_CRT_SECURE_NO_WARNINGS=1", "-DBUILD_VERSION=1", "-DVERSION_G8ME01", "-DSDK_REVISION=1",
             '-DPORT_GAME_ID="G8ME01"', "-DTTYD_SAVE_STATES=1", "-DPORT_RELS_STATIC=1", "-funsigned-char",
             "-fno-strict-aliasing", "-fwrapv", "-fcommon", "-fgnu89-inline", "-ffp-contract=off",
             "-Werror=implicit-function-declaration", "-include", p("port", "include", "port_prefix.h"),
             "-iquote", p("include", "sdk"), "-iquote", p("port", "src", "aurora"), "-I" + p("port", "include"),
             "-I" + p("include"), "-I" + p("libs", "dolsdk2004", "include"), "-I" + p("libs", "musyx", "include"),
             "-I" + p("port", "include", "no_disc_assets")]
    if os.name == "nt" and version and int(version.group(1)) < 20:
        flags.append("-DTTYD_COFF_MS_SECTIONS=1")  # (port/coff_section.h)
    section = ["-DTTYD_SNAPSHOT_SECTION=1", "-fno-common"]
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as d:
        test = p("tests", "port", "wanted_state_test.c")
        objs = []
        for src, name, own in ((test, "test", []),
                               (test, "wanted", ["-DWANTED"] + (section if placed() and not a.outside else [])),
                               (p("port", "src", "common", "snapshot_bounds_pc.c"), "bounds",
                                section + ["-DPORT_COMPANION_MENU_SECTIONS=1"])):  # (portSnapSection)
            objs.append(os.path.join(d, name + ".o"))
            r = run([clang, "-c", src, "-o", objs[-1]] + flags + own)
            if r.returncode:
                sys.exit("wanted_state_check: %s:\n%s" % (name, r.stderr[:3000]))
        exe = os.path.join(d, "wanted_state_test.exe")
        win = os.name == "nt"
        link = [clang, "-fuse-ld=lld", "-o", exe, "-g"] + objs + ["-Wl,/errorlimit:0" if win else "-Wl,--error-limit=0"]
        r = run(link)
        # (what the file asks of the rest of the game and the test doesn't play: it says its name and ends the test)
        missing = sorted(set(re.findall(r"undefined symbol: (?:__imp_)?(\w+)", r.stderr)))
        if r.returncode and missing:
            stubs = os.path.join(d, "stubs.c")
            with open(stubs, "w", encoding="utf-8") as f:
                f.write("extern int printf(const char*, ...);\nextern void exit(int);\n")
                f.writelines('void %s(void) {\n    printf("the test plays no %s\\n");\n    exit(3);\n}\n' % (n, n)
                             for n in missing)
            r = run([clang, "-w", "-fno-builtin", "-c", stubs, "-o", stubs + ".o"])
            r = r if r.returncode else run(link + [stubs + ".o"])
        if r.returncode:
            sys.exit("wanted_state_check: " + r.stderr[:3000])
        r = run([exe])
        print(r.stdout.strip())
        print("wanted_state_check: %s" % ("ok" if r.returncode == 0 else "FAILED (%#x)" % (r.returncode & 0xFFFFFFFF)))
        return r.returncode != 0


if __name__ == "__main__":
    sys.exit(main())
