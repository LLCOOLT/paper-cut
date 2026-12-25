#!/usr/bin/env python3
"""Would a shared battle take every first strike the game has? Takes firstStrikeBad out of statesync_battle_pc.c as it stands, compiles
it with the game's own kinds of hit (FbatHitKind) and asks it about each of them and about every number a script gives an enemy's own
attack (evt_npc_set_attack_mode; tou_03.c's firstAttackParam). One refused: every guest is left out of that enemy's battles. Mario's
and his partner's numbers (1 to 8) as an enemy's stay refused. clang alone, a second.

  python tests/port/first_strike_check.py [--clang PATH]"""
import argparse
import glob
import os
import re
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


def read(*path):
    with open(os.path.join(ROOT, *path), encoding="utf-8", errors="replace") as f:
        return f.read()


def modes():
    """number -> the files whose scripts give it"""
    got = {}
    for top in ("src", "rels", os.path.join("port", "src")):
        for p in glob.glob(os.path.join(ROOT, top, "**", "*.c"), recursive=True):
            with open(p, encoding="utf-8", errors="replace") as f:
                text = f.read()
            for v in re.findall(r"CALL\(\s*evt_npc_set_attack_mode\s*,\s*[^,()]+(?:\([^()]*\))?\s*,\s*([^()\s]+)\s*\)", text) + \
                    re.findall(r"\bfirstAttackParam = (0[xX][0-9a-fA-F]+|\d+);", text):
                try:
                    got.setdefault(int(v, 0), set()).add(os.path.relpath(p, ROOT))
                except ValueError:
                    sys.exit("first_strike_check: %s gives an attack mode this check can't read: %s" % (p, v))
    return got


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--clang", default=shutil.which("clang") or "C:/Program Files/LLVM/bin/clang.exe")
    args = ap.parse_args()
    rule = re.search(r"^static const char\* firstStrikeBad\(.*?^\}\n", read("port", "src", "common", "statesync_battle_pc.c"), re.M | re.S)
    kinds = re.search(r"^enum FbatHitKind \{.*?^\};\n", read("include", "driver", "npcdrv.h"), re.M | re.S)
    if rule is None or kinds is None:
        sys.exit("first_strike_check: firstStrikeBad or FbatHitKind isn't where it was: put this check right")
    names = re.findall(r"^\s+(FBAT_HIT_\w+) = ", kinds.group(0), re.M)
    found = modes()
    if len(found) < 5 or len(names) < 9:
        sys.exit("first_strike_check: only %d attack modes and %d kinds found: put this check right" % (len(found), len(names)))
    c = ["#include <stdint.h>\n#include <stdio.h>\ntypedef uint32_t u32;\n", kinds.group(0), rule.group(0),
         "static int bad;\nstatic void ask(int32_t kind, int32_t param, int want, const char* what) {\n"
         "    const char* no = firstStrikeBad(kind, param, 0, 1);\n"
         "    if ((no == NULL) != want) {\n"
         "        printf(\"FAIL: %s, attack %d: %s\\n\", what, (int)param, no != NULL ? \"refused\" : \"taken\");\n"
         "        bad = 1;\n    }\n}\nint main(void) {\n    int i;\n"]
    c += ["    ask(%s, 0, 1, \"%s\");\n" % (n, n) for n in names]
    c += ["    ask(FBAT_HIT_ENEMY_FIRST, %d, 1, \"%s\");\n" % (v, sorted(w)[0].replace("\\", "/")) for v, w in sorted(found.items())]
    c.append("    for (i = 1; i <= 8; i++) {\n        ask(FBAT_HIT_ENEMY_FIRST, i, 0, \"Mario's own\");\n    }\n"
             "    ask(FBAT_HIT_ENEMY_FIRST, -1, 0, \"none\");\n    ask(FBAT_HIT_ENEMY_FIRST, 0x7FFFFFFF, 0, \"none\");\n"
             "    ask(0x30000, 0, 0, \"no kind\");\n    return bad;\n}\n")
    with tempfile.TemporaryDirectory() as tmp:
        src, exe = os.path.join(tmp, "t.c"), os.path.join(tmp, "t.exe")
        with open(src, "w", encoding="utf-8") as f:
            f.write("".join(c))
        subprocess.run([args.clang, "-Wno-everything", src, "-o", exe], check=True)
        rc = subprocess.run([exe]).returncode
    print("first_strike_check: %d kinds, attack modes %s: %s" % (len(names), " ".join(map(str, sorted(found))), "FAIL" if rc else "ok"))
    return rc


if __name__ == "__main__":
    sys.exit(main())
