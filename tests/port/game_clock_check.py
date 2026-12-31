#!/usr/bin/env python3
"""The game's clock, without a game: compiles and runs game_clock_test.c with the port's own os_time_aurora.c (clang alone,
some seconds), as a player's and with $TTYD_FAST. It fails where a shared battle's or a recording's virtual clock isn't
given back, its end or the next one's start jumps, a run's time or the day takes a shared battle's clock, or the calendar
stands still with the game.

  python tests/port/game_clock_check.py [--clang PATH]"""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OS_H = """#pragma once
#include <dolphin/types.h>
typedef s64 OSTime;
typedef u32 OSTick;
#define OS_TIMER_CLOCK 40500000
#define OSMicrosecondsToTicks(us) ((OSTime)(us) * (OS_TIMER_CLOCK / 125000) / 8)
"""
TYPES_H = """#pragma once
#include <stdint.h>
typedef int8_t s8; typedef uint8_t u8; typedef int16_t s16; typedef uint16_t u16; typedef int32_t s32;
typedef uint32_t u32; typedef int64_t s64; typedef uint64_t u64; typedef float f32; typedef double f64; typedef int BOOL;
#define TRUE 1
#define FALSE 0
"""


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--clang")
    a = ap.parse_args()
    clang = a.clang or shutil.which("clang") or shutil.which("cc") or r"C:\Program Files\LLVM\bin\clang.exe"
    env = {k: v for k, v in os.environ.items() if not k.startswith("TTYD_")}
    with tempfile.TemporaryDirectory() as d:
        os.mkdir(os.path.join(d, "dolphin"))
        for name, text in (("os.h", OS_H), ("types.h", TYPES_H), ("pad.h", "typedef struct PADStatus PADStatus;\n")):
            with open(os.path.join(d, "dolphin", name), "w") as f:
                f.write(text)
        exe = os.path.join(d, "game_clock_test.exe")
        subprocess.run([clang, "-std=gnu11", "-Wall", "-Werror", "-O1", "-g", "-D_CRT_SECURE_NO_WARNINGS", "-I" + d,
                        "-I" + os.path.join(ROOT, "port", "include"),
                        os.path.join(ROOT, "tests", "port", "game_clock_test.c"), "-o", exe], check=True)
        bad = subprocess.run([exe], env=env).returncode
        bad |= subprocess.run([exe, "fast"], env=dict(env, TTYD_FAST="1")).returncode
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
