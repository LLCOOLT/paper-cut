#!/usr/bin/env python3
"""Builds and runs tests/port/friends_core_test.c: the friends list's core without the game.

    python tools/port/friends_core_test.py --out DIR [--mbedtls DIR] [--sanitize] [--seed N] [--kills N]

It compiles with clang alone (no game build): the core with warnings as errors, the few files of Mbed TLS it needs from
the shared dependency cache ($PAPERCUT_DEPS, else ~/.papercut-deps), and the test. Then it runs the test, and kills a
game that saves its list for ever --kills times: the list must be whole each time. Everything goes in DIR.
"""
import argparse
import os
import random
import shutil
import subprocess
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
MBED = "md hkdf entropy entropy_poll ctr_drbg sha256 aes aesni constant_time platform_util platform".split()
# (only what the core uses: the game's own build has it all, by the same sources)
CONFIG = "MD HKDF ENTROPY CTR_DRBG SHA256 AES PLATFORM AESNI HAVE_ASM".split()
SHIM = ["-DportFopen=tFopen", "-DportRename=tRename", "-DportRenameQuick=tRenameQuick", "-DportRemove=tRemove",
        "-DportMkdir=tMkdir"]


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--out", required=True)
    ap.add_argument("--mbedtls")
    ap.add_argument("--sanitize", action="store_true", help="with the address and undefined behaviour checks")
    ap.add_argument("--seed", default="1")
    ap.add_argument("--kills", type=int, default=30)
    a = ap.parse_args()
    deps = os.environ.get("PAPERCUT_DEPS") or os.path.join(os.path.expanduser("~"), ".papercut-deps")
    mbed = a.mbedtls or os.path.join(deps, "src", "mbedtls-3.6.7")
    clang = os.environ.get("CC") or shutil.which("clang") or r"C:\Program Files\LLVM\bin\clang.exe"
    out = os.path.abspath(a.out)
    os.makedirs(out, exist_ok=True)
    with open(os.path.join(out, "mbed_small.h"), "w") as f:
        f.writelines(f"#define MBEDTLS_{c}{'' if c == 'HAVE_ASM' else '_C'}\n" for c in CONFIG)
    win = os.name == "nt"
    common = ["-std=gnu11", "-O1" if a.sanitize else "-O2", "-g", "-funsigned-char", "-D_CRT_SECURE_NO_WARNINGS=1",
              "-DPORT_ONLINE_WS=1", "-I", os.path.join(ROOT, "port", "include"), "-I", os.path.join(mbed, "include"),
              "-I", out, "-DMBEDTLS_CONFIG_FILE=\"mbed_small.h\""]
    if a.sanitize:
        common += ["-fsanitize=address,undefined", "-fno-sanitize-recover=undefined"]
    strict = ["-Wall", "-Wextra", "-Wconversion", "-Wno-sign-conversion", "-Werror"]
    objects = []

    def compile_one(path, name, flags):
        obj = os.path.join(out, name + ".o")
        subprocess.run([clang, *common, *flags, "-c", path, "-o", obj], check=True)
        objects.append(obj)

    src = os.path.join(ROOT, "port", "src", "common")
    compile_one(os.path.join(src, "friends_core_pc.c"), "core", strict + SHIM)
    # (without cryptography, as a build with no Mbed TLS has it: it must still compile)
    subprocess.run([clang, *common, *strict, "-UPORT_ONLINE_WS", "-fsyntax-only", os.path.join(src, "friends_core_pc.c")],
                   check=True)
    compile_one(os.path.join(src, "file_write_pc.c"), "file_write", SHIM + ["-D_commit=tSync", "-Dfsync=tSync"])
    compile_one(os.path.join(src, "file_pc.c"), "file", [])
    compile_one(os.path.join(ROOT, "tests", "port", "friends_core_test.c"), "test", ["-Wall", "-Wextra", "-Werror"])
    for m in MBED:
        compile_one(os.path.join(mbed, "library", m + ".c"), "mbed_" + m, ["-w", "-I", os.path.join(mbed, "library")])
    exe = os.path.join(out, "friends_core_test" + (".exe" if win else ""))
    subprocess.run([clang, *common[:3], *(["-fsanitize=address,undefined"] if a.sanitize else []), *objects, "-o", exe,
                    *(["-lbcrypt"] if win else [])], check=True)

    if a.sanitize and win:  # (its runtime is a DLL beside clang's libraries)
        res = subprocess.run([clang, "-print-resource-dir"], capture_output=True, text=True).stdout.strip()
        os.environ["PATH"] = os.path.join(res, "lib", "windows") + os.pathsep + os.environ["PATH"]
    data = os.path.join(out, "data")
    os.makedirs(data, exist_ok=True)
    code = subprocess.run([exe, data, a.seed], timeout=1500).returncode
    if code != 0:
        print(f"the test failed or never started (exit {code})")
        return 1
    kill = os.path.join(out, "kill")
    rng = random.Random(int(a.seed))
    whole = 0
    for i in range(a.kills):
        p = subprocess.Popen([exe, "save", kill], stdout=subprocess.DEVNULL)
        time.sleep(3 if i == 0 else 0.1 + rng.random())
        p.kill()
        p.wait()
        whole += subprocess.run([exe, "check", kill], stdout=subprocess.DEVNULL).returncode == 0
    print(f"killed while saving, {a.kills} times: the list whole {whole} times")
    return 0 if whole == a.kills else 1


if __name__ == "__main__":
    sys.exit(main())
