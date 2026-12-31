#!/usr/bin/env python3
"""What a save state (or the second screen's frame) puts back and what it doesn't, on the real sources: compiles
tests/port/state_carry_test.c with the files it plays, each file's data where CMakeLists.txt puts it (the save states'
sections or outside), and runs its cases, each in a program run of its own. No disc, no game run; about a minute.
Needs clang and lld (so not on a Mac: Xcode has no lld).

  python tests/port/state_carry_check.py [--case CASE] [--tree DIR] [--keep DIR]

--tree: another copy of the sources tested by this copy's cases (one from before a cure: the case fails there)."""
import argparse
import concurrent.futures
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path[:0] = [HERE, os.path.join(ROOT, "tools", "port")]
import state_carry_lint  # noqa: E402

CASES = ["units", "frame", "dizzy", "remake", "strike", "place", "step", "prices", "linked", "boo", "picks", "fight", "files",
         "texts", "seat", "kept", "renamed"]
# a part of the test, and the port's file it plays (None: its own)
PARTS = [("TEST", None), ("GAME", "game"), ("MODEL", None), ("QUIET", None), ("GAMEPLUS", "gameplus_pc"), ("TORQUE", "luigi_torque_pc"),
         ("ECHOES", "echoes_aurora"), ("HUB", "hub_pc"), ("SSGHOST", "statesync_ghost_pc"), ("COSTUME", "costume_pc"),
         ("RACE", "ghost_aurora"),
         ("JERRY", "luigi_jerry_pc"), ("PARTNERS", "luigi_partners_pc"), ("LUIGI", "luigi_pc"), ("RULES", "rules_pc"),
         ("SSB", "ss_bosses_aurora"), ("SPMB", "spm_bosses_aurora"), ("DOJO", "pm64_dojo_aurora"),
         ("DARKBOO", "dark_boo_pc"), ("THINGS", "ss_things_pc"), ("WARDROBE", "wardrobe_aurora"),
         ("BLOCK", "pm64_bosses_aurora"), ("WARP", "warp_map_aurora"), ("STORY", "pm64_story_aurora"),
         ("RANKS", "rank_blocks_aurora"), ("TELLS", "boss_tells_aurora"), ("STICKER", "sticker_star_pc"),
         ("HAYZEE", "luigi_hayzee_pc")]
FILES = ["members_pc", "pixl_units_pc", "pm64_badges_pc", "play_as_picks_pc", "bedecode", "bedecode_gen_anim",
         "bedecode_gen_tpl", "anim_pc", "tpl_pc", "gx_arrays_pc", "snapheap_pc", "snapshot_bounds_pc", "ap_native_game_pc",
         "pm64_food_pc", "remake_3d_pc", "restorations_pc"]


def run(cmd, **k):
    if os.name == "nt":
        k["creationflags"] = 0x4000  # (below normal: a test isn't the machine's first job)
    return subprocess.run(cmd, capture_output=True, text=True, errors="replace", **k)


def build(clang, tree, d):
    inside = {os.path.basename(f)[:-2] for f in state_carry_lint.state_files(tree)}
    port = os.path.join(tree, "port", "include")
    version = re.search(r"version (\d+)", run([clang, "--version"]).stdout)
    flags = ["-std=gnu11", "-O1", "-g", "-w", "-DTARGET_PC=1", "-DNONMATCHING=1", "-DNDEBUG=1", "-D_USE_MATH_DEFINES=1",
             "-D_CRT_SECURE_NO_WARNINGS=1", "-DBUILD_VERSION=1", "-DVERSION_G8ME01", "-DSDK_REVISION=1",
             '-DPORT_GAME_ID="G8ME01"', "-DTTYD_SAVE_STATES=1", "-DPORT_RELS_STATIC=1", "-funsigned-char",
             "-fno-strict-aliasing", "-fwrapv", "-fcommon", "-fgnu89-inline", "-ffp-contract=off",
             "-Werror=implicit-function-declaration", "-include", os.path.join(port, "port_prefix.h"),
             "-iquote", os.path.join(tree, "include", "sdk"), "-iquote", os.path.join(tree, "port", "src", "common"),
             "-iquote", HERE, "-I" + port, "-I" + os.path.join(tree, "include"),
             "-I" + os.path.join(tree, "libs", "dolsdk2004", "include"), "-I" + os.path.join(tree, "libs", "musyx", "include"),
             "-I" + os.path.join(tree, "port", "include", "no_disc_assets"),
             "-I" + os.path.join(tree, "extern", "aurora", "include")]  # (after the SDK's: savestate.h's aurora/dvd.h alone)
    if os.name == "nt" and version and int(version.group(1)) < 20:
        flags.append("-DTTYD_COFF_MS_SECTIONS=1")  # (port/coff_section.h)

    def cc(job):
        src, name, own = job
        o = os.path.join(d, name + ".o")
        r = run([clang, "-c", src, "-o", o] + flags + own)
        return o, r.returncode, r.stderr

    # what a load calls once the state is back: portSnapMetaPut's own list of them
    with open(os.path.join(tree, "port", "src", "aurora", "savestate_aurora.c"), encoding="utf-8") as f:
        put = re.search(r"\nvoid portSnapMetaPut\(.*?\n}", state_carry_lint.code(f.read()), re.S).group(0)
    hooks = os.path.join(d, "hooks.c")
    with open(hooks, "w", encoding="utf-8") as f:
        f.write("void carryHooks(void) {\n%s}\n" % "".join(
            "    extern void %s(void);\n    %s();\n" % (n, n) for n in re.findall(r"\b(port\w+StateLoaded)\(\)", put)))
    placed = ["-DTTYD_SNAPSHOT_SECTION=1", "-fno-common"]
    test = os.path.join(d, "state_carry_test.c")
    with open(os.path.join(HERE, "state_carry_test.c"), encoding="utf-8") as f, open(test, "w", encoding="utf-8") as g:
        g.write(f.read().replace("../../port/src/", os.path.join(tree, "port", "src").replace("\\", "/") + "/"))
    jobs = [(test, "part_" + part.lower(), ["-DPART=PART_" + part] + (placed if src == "game" or src in inside else []))
            for part, src in PARTS]
    jobs += [(os.path.join(tree, "port", "src", "common", f + ".c"), f, placed if f in inside else []) for f in FILES]
    jobs.append((hooks, "hooks", []))
    with concurrent.futures.ThreadPoolExecutor(6) as ex:
        out = list(ex.map(cc, jobs))
    for (o, code, err), job in zip(out, jobs):
        if code:
            sys.exit("state_carry_check: %s:\n%s" % (job[1], "\n".join(x for x in err.split("\n") if "error" in x)[:3000] or err[:3000]))
    objs = [o for o, _, _ in out]
    exe = os.path.join(d, "state_carry_test.exe")
    win = os.name == "nt"
    link = [clang, "-g", "-fuse-ld=lld", "-o", exe] + objs + (["-Wl,/errorlimit:0"] if win else ["-Wl,--error-limit=0", "-lpthread", "-lm"])
    r = run(link)
    # (what the files ask of the rest of the game and the test doesn't play: a function that says its name and ends it;
    # a load's call into a file that isn't here: nothing)
    missing = sorted(set(re.findall(r"undefined symbol: (?:__imp_)?(\w+)", r.stderr)))
    if r.returncode and missing:
        stubs = os.path.join(d, "stubs.c")
        with open(stubs, "w", encoding="utf-8") as f:
            f.write("extern int printf(const char*, ...);\nextern void exit(int);\n")
            f.write('static void no(const char* n) {\n    printf("the test plays no %s\\n", n);\n    exit(3);\n}\n')
            f.writelines('void %s(void) { no("%s"); }\n' % (n, n) for n in missing if not n.endswith("StateLoaded"))
            f.writelines("void %s(void) {}\n" % n for n in missing if n.endswith("StateLoaded"))
        r = run([clang, "-w", "-fno-builtin", "-c", stubs, "-o", stubs + ".o"])
        if not r.returncode:
            r = run(link + [stubs + ".o"])
    if r.returncode:
        sys.exit("state_carry_check: " + r.stderr[:4000])
    return exe


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--tree", default=ROOT)
    ap.add_argument("--clang")
    ap.add_argument("--case", choices=CASES)
    ap.add_argument("--keep", help="build here and leave it")
    a = ap.parse_args()
    clang = a.clang or shutil.which("clang") or r"C:\Program Files\LLVM\bin\clang.exe"
    bad = 0
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as d:
        if a.keep:
            os.makedirs(a.keep, exist_ok=True)
        exe = build(clang, os.path.abspath(a.tree), a.keep or d)
        for case in [a.case] if a.case else CASES:
            r = run([exe, case], timeout=60, env=dict(os.environ))
            bad += r.returncode != 0
            print("%-7s %s" % (case, "ok" if r.returncode == 0 else "FAILED (%#x)" % (r.returncode & 0xFFFFFFFF)))
            if r.returncode:
                print("\n".join("        " + x for x in (r.stdout + r.stderr).strip().split("\n")[-12:]))
    print("state_carry_check: %s" % ("FAILED" if bad else "ok"))
    return bad != 0


if __name__ == "__main__":
    sys.exit(main())
