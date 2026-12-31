#!/usr/bin/env python3
"""Data an effect, a partner or a table no longer has (or never had) isn't used: builds tests/port/freed_reads_test.c around
each source file it's about and plays the game's own functions in it, with everything else they name answering 0.

  python tests/port/freed_reads_check.py [--tree DIR] [--only NAME] [--plain]

--tree: another copy of the sources, tested in place of this one's. --plain: without the stop at a read past a table (the
values alone)."""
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
UNITS = ["%s/src/unit/unit_%s" % u for u in (
    ("jon", "bubble"), ("jon", "phantom"), ("dou", "hermos"), ("dou", "bubble"), ("muj", "hermos"), ("las", "phantom"),
    ("tst", "bubble"), ("tst", "phantom"), ("tst", "hermos"),
    ("jon", "ura_noko"), ("tst", "ura_noko"), ("tou2", "ura_noko"), ("tst", "ura_pata"), ("tou2", "ura_pata"),
    ("tik", "kamec"), ("tst", "kamec"), ("tst", "kamec_red"), ("tst", "kamec_white"), ("tst", "kamec_green"),
    ("tou2", "kamec_red"), ("tou2", "kamec_white"), ("tou2", "kamec_green"), ("las", "boss_kamec_obaba"))]
# (the case, the source it's built around, other sources it needs)
CASES = [("HELD", "rels/%s.c" % u, ["src/driver/effdrv.c"]) for u in UNITS] + [
    ("CIRCLE", "src/effect/eff_mahojin.c", ["src/driver/effdrv.c", "src/effect/eff_starstone.c"]),
    ("PARTNER", "src/party.c", ["src/driver/dispdrv.c"]),
    ("QUEUED", "src/driver/dispdrv.c", ["src/driver/effdrv.c"]),
    ("LUIGI", "port/src/common/brothers_pc.c", ["src/driver/dispdrv.c"]),
    ("PUNI", "rels/mri/src/mri_puni.c", ["libs/dolsdk2004/src/mtx/vec.c"]),
    ("SMORG", "rels/rsh/src/unit/unit_boss_moamoa.c", []),
    ("PITCH", "libs/musyx/src/musyx/runtime/synth_ac.c", []),
    ("RAND", "src/effect/n64/eff_n64.c", []),
    ("FLOOR", "src/battle/sac/sac_deka.c", ["libs/dolsdk2004/src/mtx/vec.c"]),
    ("GROWTH", "src/koopa_motion.c", []),
    ("DOORS", "src/pmario_sound.c", [])]
LIMIT = 60  # seconds for one program
# a function of the source the test calls that has no name outside it
NAMES = {"src/effect/eff_starstone.c": "\nvoid portTestStarMain(EffectEntry* effect) { effStarStoneMain(effect); }\n"}
UNDEFINED = re.compile(r"undefined (?:symbol|reference to)[: ]+[`'\"]?(\w+)|\"_(\w+)\", referenced from")

DATA = re.compile(r"g[A-Z_]\w*|_battleWorkPointer|__GXPCWGPipeNext|fadeConst\w+|\w+_?(?:[Tt]bl|[Dd]ata|[Tt]able)|mapalloc_\w+|R_\w+")


def flags(tree, rel, plain):
    inc = [os.path.join(tree, d) for d in ("port/include", "include", "libs/dolsdk2004/include", "libs/musyx/include")]
    area = re.match(r"rels/(\w+)/", rel)
    if area:
        inc.append(os.path.join(tree, "rels", area[1], "include"))
    return ["-std=gnu11", "-O1", "-g", "-w", "-DTARGET_PC=1", "-DNONMATCHING=1", "-DNDEBUG=1", "-D_USE_MATH_DEFINES=1",
            "-D_CRT_SECURE_NO_WARNINGS=1", "-DBUILD_VERSION=1", "-DSDK_REVISION=1", "-DVERSION_G8ME01",
            '-DPORT_GAME_ID="G8ME01"', "-funsigned-char", "-fno-strict-aliasing", "-fwrapv", "-fcommon", "-fgnu89-inline",
            "-ffp-contract=off", "-Wno-error=int-conversion", "-Wno-error=incompatible-pointer-types",
            "-Werror=implicit-function-declaration", "-include", os.path.join(tree, "port", "include", "port_prefix.h"),
            "-iquote", os.path.join(tree, "include", "sdk")] + ["-I" + i for i in inc] + (
        [] if plain else ["-fsanitize=bounds", "-fsanitize-trap=bounds"])


def play(clang, tree, case, src, others, plain, d):
    name = "%s %s" % (case, os.path.basename(src))
    out = os.path.join(d, re.sub(r"\W", "_", src))
    os.makedirs(out)
    text = open(os.path.join(tree, src), encoding="utf-8", errors="replace").read()
    has = [m for m, f in (("FIRE", r"USER_FUNC\(eff_fire\) \{"), ("AURA", r"USER_FUNC\(eff_aura\) \{"),
                          ("STAFF", r"USER_FUNC\(eff_staff\) \{"), ("STAFF1", r"USER_FUNC\(eff_staff1\) \{"),
                          ("FLARE", r"effThunderflareN64Entry\("), ("CHARGE", r"effPokopiPchargeN64Entry\(")) if re.search(f, text)]
    objs = []
    try:
        for i, s in enumerate(["test"] + others):
            o = os.path.join(out, "%d.o" % i)
            at = os.path.join(tree, src if i == 0 else s).replace("\\", "/")
            if i == 0:
                more = ["-DCASE_" + case, '-DSRC="%s"' % at] + ["-DHAS_" + h for h in has]
                at = os.path.join(HERE, "freed_reads_test.c")
            else:
                more = []
                if s in NAMES:
                    with open(os.path.join(out, "named.c"), "w", encoding="utf-8") as f:
                        f.write('#include "%s"\n%s' % (at, NAMES[s]))
                    at = os.path.join(out, "named.c")
            r = subprocess.run([clang, "-c", at, "-o", o] + flags(tree, src if i == 0 else s, plain) + more, capture_output=True,
                               text=True, errors="replace")
            if r.returncode:
                raise RuntimeError("\n".join(x for x in r.stderr.splitlines() if "error" in x))
            objs.append(o)
        exe = os.path.join(out, "test.exe")
        link = [clang, "-g", "-o", exe] + objs + (["-fuse-ld=lld", "-Wl,/errorlimit:0"] if os.name == "nt" else ["-lm"])
        for again in range(2):  # (first to hear what is missing)
            r = subprocess.run(link, capture_output=True, text=True, errors="replace")
            missing = sorted({a or b for a, b in UNDEFINED.findall(r.stdout + r.stderr)})
            if r.returncode == 0:
                break
            if again or not missing:
                raise RuntimeError("doesn't link: " + (r.stdout + r.stderr)[-1500:])
            with open(os.path.join(out, "zero.c"), "w", encoding="utf-8") as f:
                f.writelines(("long long %s[4096];\n" if DATA.fullmatch(m) else "void* %s(void) { return 0; }\n") % m for m in missing)
            subprocess.run([clang, "-w", "-fno-builtin", "-c", os.path.join(out, "zero.c"), "-o", os.path.join(out, "zero.o")], check=True)
            link.append(os.path.join(out, "zero.o"))
        r = subprocess.run([exe], capture_output=True, text=True, errors="replace", timeout=LIMIT)
    except (subprocess.CalledProcessError, RuntimeError) as e:
        return name, "not built: %s" % e
    except subprocess.TimeoutExpired:
        return name, "stopped: still going after %g s" % LIMIT
    said = (r.stdout + r.stderr).strip()
    if r.returncode == 0:
        return name, "" if not plain else "ok " + said
    if r.returncode != 1:
        said = (said + "\n" if said else "") + "stopped (0x%X): a read past its table" % (r.returncode & 0xFFFFFFFF)
    return name, said


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--tree", default=ROOT)
    ap.add_argument("--clang", default=os.environ.get("CLANG") or shutil.which("clang") or "C:/Program Files/LLVM/bin/clang.exe")
    ap.add_argument("--only", default="")
    ap.add_argument("--plain", action="store_true")
    ap.add_argument("--keep", help="build here and leave it")
    a = ap.parse_args()
    if not (os.path.exists(a.clang) or shutil.which(a.clang)):
        print("freed_reads_check: skipped (no clang)")
        return 0
    d = a.keep or tempfile.mkdtemp(prefix="freed_reads_")
    bad = 0
    try:
        cases = [c for c in CASES if a.only.lower() in ("%s %s" % c[:2]).lower()]
        with concurrent.futures.ThreadPoolExecutor(6) as ex:
            for name, said in ex.map(lambda c: play(a.clang, os.path.abspath(a.tree), *c, a.plain, d), cases):
                ok = not said or said.startswith("ok")
                bad += not ok
                print("%s %s%s" % ("ok  " if ok else "FAIL", name, "" if not said else ": " + "\n       ".join(said.splitlines()[:6])))
    finally:
        if not a.keep:
            shutil.rmtree(d, ignore_errors=True)
    print("freed_reads_check: %s" % ("%d of %d FAILED" % (bad, len(cases)) if bad else "%d cases ok" % len(cases)))
    return bad != 0


if __name__ == "__main__":
    sys.exit(main())
