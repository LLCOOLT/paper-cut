#!/usr/bin/env python3
"""What still leaves by the relay's connection once it is given up or left: compiles tests/port/online_ws_test.c with the
connection as it is (port/src/common/online_ws_pc.c) and Mbed TLS's sources, and plays the cases against a server on
this computer.

  python tests/port/online_ws_check.py [--mbedtls DIR] [--tree DIR]

--mbedtls: Mbed TLS 3.6.7's sources (else the dependency cache's). --tree: another copy of port/ whose sources are tested."""
import argparse
import concurrent.futures
import glob
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--mbedtls", default=os.path.join(os.environ.get("TTYD_DEPS_CACHE") or
                                                      os.path.expanduser("~/.papercut-deps"), "src", "mbedtls-3.6.7"))
    ap.add_argument("--tree", default=ROOT)
    ap.add_argument("--clang")
    a = ap.parse_args()
    lib = sorted(glob.glob(os.path.join(a.mbedtls, "library", "*.c")))
    if not lib:
        print("online_ws_check: skipped (no Mbed TLS sources at %s)" % a.mbedtls)
        return 0
    clang = a.clang or shutil.which("clang") or r"C:\Program Files\LLVM\bin\clang.exe"
    tree = os.path.abspath(a.tree)
    bad = 0
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as d:
        test = os.path.join(d, "online_ws_test.c")  # (it takes the connection's source from the tree under test)
        with open(os.path.join(HERE, "online_ws_test.c"), encoding="utf-8") as f, open(test, "w", encoding="utf-8") as g:
            g.write(f.read().replace("../../port/", tree.replace("\\", "/") + "/port/"))
        flags = ["-std=gnu11", "-O1", "-g", "-w", "-D_CRT_SECURE_NO_WARNINGS", "-DPORT_ONLINE_WS=1", "-DTARGET_PC=1",
                 "-Werror=implicit-function-declaration", "-I" + os.path.join(a.mbedtls, "include"),
                 "-I" + os.path.join(tree, "port", "include"), "-I" + os.path.join(tree, "port", "src", "common")]

        def cc(src):
            o = os.path.join(d, os.path.basename(src) + ".o")
            subprocess.run([clang, "-c", src, "-o", o] + flags, check=True)
            return o

        with concurrent.futures.ThreadPoolExecutor(8) as ex:
            objs = list(ex.map(cc, lib + [test]))
        exe = os.path.join(d, "online_ws_test.exe")
        subprocess.run([clang, "-g", "-o", exe] + objs +
                       (["-lws2_32", "-lbcrypt", "-ladvapi32"] if os.name == "nt" else ["-lpthread"]), check=True)
        for case in ("away", "held", "leave"):
            try:
                p = subprocess.run([exe, case], capture_output=True, text=True, timeout=60)
                code, out = p.returncode, p.stdout
            except subprocess.TimeoutExpired:
                code, out = 1, "FAILED: stood still"
            bad += code != 0
            print("\n".join(t for t in out.strip().splitlines() if not t.startswith("INFO: ")) or
                  "%s: FAILED: code %d" % (case, code))
    print("online_ws_check: %s" % ("FAILED" if bad else "ok"))
    return bad != 0


if __name__ == "__main__":
    sys.exit(main())
