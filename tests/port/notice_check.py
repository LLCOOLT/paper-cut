#!/usr/bin/env python3
"""Enemies must see you: npcMain's look at Mario, taken out of src/driver/npcdrv.c with and without the port's lines, run
over made-up enemies with the real port/src/common/notice_pc.c (tests/port/notice_test.c). Needs clang, nothing else.

    python tests/port/notice_check.py [--clang CLANG] [--version 0|1|2]   (JP, US, EU as BUILD_VERSION counts them)
"""
import argparse
import pathlib
import re
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[2]


def blocks():
    src = (ROOT / "src/driver/npcdrv.c").read_text(encoding="utf-8")
    chk = re.search(r"#define NPC_CHKMARIO\(ok\).*?while \(0\)\n", src, re.S)
    look = re.search(r"\n( +if \(entry->regularEvtId\) \{\n +EventEntry\* evt.*?npcCheckInterrupt\(entry\);\n +\}\n)", src, re.S)
    if not chk or not look or "portNoticeLook" not in look.group(1):
        sys.exit("notice_check: npcMain's look isn't where it was in src/driver/npcdrv.c")
    # (TARGET_PC stays defined for the headers; the block's own port lines go by another name)
    body = look.group(1).replace("TARGET_PC", "NOTICE_PORT")
    out = chk.group(0)
    for name, port in (("gcLook", 0), ("pcLook", 1)):
        out += f"#undef NOTICE_PORT\n" + ("#define NOTICE_PORT 1\n" if port else "")
        out += (f"static void {name}(NpcEntry* entry, Vec ownAt) {{\n    f32 dir, dist;\n    Vec dv2;\n"
                f"    (void)ownAt;\n{body}}}\n")
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--clang", default="clang")
    ap.add_argument("--version", default="1", choices=["0", "1", "2"])
    a = ap.parse_args()
    game = {"0": "G8MJ01", "1": "G8ME01", "2": "G8MP01"}[a.version]
    with tempfile.TemporaryDirectory() as tmp:
        tmp = pathlib.Path(tmp)
        (tmp / "notice_blocks.inc").write_text(blocks(), encoding="utf-8", newline="\n")
        exe = tmp / "notice_test.exe"
        cmd = [a.clang, "-O1", "-std=gnu11", "-w", "-funsigned-char", "-fno-strict-aliasing", "-fwrapv", "-fgnu89-inline",
               f"-DBUILD_VERSION={a.version}", f"-DVERSION_{game}", "-DTARGET_PC=1", "-DNONMATCHING=1", "-DSDK_REVISION=1",
               "-D_CRT_SECURE_NO_WARNINGS", "-D_USE_MATH_DEFINES", "-include", str(ROOT / "port/include/port_prefix.h"),
               "-Werror=implicit-function-declaration", "-Werror=incompatible-pointer-types"]
        for d in ("port/include", "include", "libs/dolsdk2004/include", "libs/musyx/include"):
            cmd.append(f"-I{ROOT / d}")
        cmd += ["-iquote", str(ROOT / "include/sdk"), f"-I{tmp}", str(ROOT / "tests/port/notice_test.c"),
                str(ROOT / "port/src/common/notice_pc.c"), "-o", str(exe)]
        if sys.platform != "win32":
            cmd.append("-lm")
        r = subprocess.run(cmd)
        if r.returncode:
            sys.exit(r.returncode)
        sys.exit(subprocess.run([str(exe)]).returncode)


if __name__ == "__main__":
    main()
