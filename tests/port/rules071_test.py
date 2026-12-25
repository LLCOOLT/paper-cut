#!/usr/bin/env python3
"""0.7.1's Remake rules and pipe room checked on the real sources, no game run (tests/port/rules071_test.c).

    python tests/port/rules071_test.py --build build-pc-us-headless [--out DIR]

The compile flags are the build folder's (compile_commands.json, a configured US headless build; nothing of it is
built). What the sources need of the rest of the game is linked as a stub that ends the program and says its name.
"""
import argparse, json, os, re, subprocess, sys, tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
TEST = "tests/port/rules071_test.c"
# (PART or None: the source as it is, the source)
PARTS = [
    ("RULES", "port/src/common/rules_pc.c"),
    ("SYNC", "port/src/common/statesync_battle_pc.c"),
    ("MAPS", "port/src/common/remake_maps_pc.c"),
    ("EDITS", "port/src/common/map_edits_pc.c"),
    ("SFX", "port/src/common/remake_sfx_pc.c"),
    ("TEST", "port/src/common/rules_pc.c"),
    (None, "port/src/common/gameplus_pc.c"),
    (None, "port/src/common/remake_pipes_pc.c"),
    (None, "src/driver/swdrv.c"),
    (None, "src/data/item_data.c"),
    (None, "src/event/evt_badgeshop.c"),
    (None, "src/battle/battle_audience.c"),
    (None, "src/battle/battle_actrecord.c"),
    (None, "src/battle/ac/ac_timing_a.c"),
]


def flags(entries, src):
    for e in entries:
        f = e["file"].replace("\\", "/")
        if f.endswith("/" + src):
            c = re.sub(r"\s(-MD|-MT\s\S+|-MF\s\S+|-o\s\S+|-c\s\S+|-flto\S*|-g|-Xclang -gcodeview)(?=\s|$)", " ", e["command"] + " ")
            return e["directory"], c.replace("-O2", "-O1")
    sys.exit("%s isn't in the build's list" % src)


def run(cmd, cwd, **k):
    if os.name == "nt":
        k["creationflags"] = 0x4000  # (below normal: a test isn't the machine's first job)
    return subprocess.run(cmd, cwd=cwd, capture_output=True, text=True, errors="replace", **k)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--build", required=True)
    ap.add_argument("--out")
    a = ap.parse_args()
    entries = json.load(open(os.path.join(a.build, "compile_commands.json")))
    out = os.path.abspath(a.out or tempfile.mkdtemp(prefix="rules071_"))
    os.makedirs(out, exist_ok=True)
    objs = []
    for part, src in PARTS:
        cwd, c = flags(entries, src)
        obj = os.path.join(out, (part or os.path.basename(src)) + ".o")
        own = os.path.join(ROOT, TEST if part else src)
        c += ' -iquote "%s"' % os.path.dirname(os.path.join(ROOT, src))
        c += ' -DPART_%s=1 -ffunction-sections -fdata-sections -o "%s" -c "%s"' % (part or "NONE", obj, own)
        r = run(c, cwd, shell=os.name != "nt")
        if r.returncode:
            sys.exit("%s:\n%s" % (part or src, r.stderr[:4000]))
        objs.append(obj)
    cc = re.match(r'\s*("[^"]+"|\S+)', c).group(1).strip('"')
    exe = os.path.join(out, "rules071_test.exe")
    win = os.name == "nt"
    link = [cc, "-fuse-ld=lld", "-o", exe] + objs + (["-Wl,/errorlimit:0", "-lmsvcrt"] if win else ["-Wl,--error-limit=0", "-lm"])
    r = run(link, out)
    missing = sorted(set(re.findall(r"undefined symbol: (?:__imp_)?(\w+)", r.stderr)))
    if r.returncode and missing:
        stub = os.path.join(out, "stubs.c")
        with open(stub, "w") as f:
            f.write("#include <stdio.h>\n#include <stdlib.h>\n")
            f.write('static void no(const char* n) { printf("the test asked for %s\\n", n); fflush(stdout); exit(3); }\n')
            for m in missing:
                f.write('void %s(void) { no("%s"); }\n' % (m, m))
        r = run([cc, "-w", "-fno-builtin", "-c", stub, "-o", stub + ".o"], out)
        if r.returncode:
            sys.exit(r.stderr[:4000])
        r = run(link + [stub + ".o"], out)
    if r.returncode:
        sys.exit(r.stderr[:4000])
    r = run([exe], out, timeout=120)
    print(r.stdout[-6000:] + r.stderr[-1000:], end="")
    print("(%d functions stood in for)" % len(missing))
    return r.returncode


if __name__ == "__main__":
    sys.exit(main())
