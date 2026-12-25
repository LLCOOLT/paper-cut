#!/usr/bin/env python3
"""release.py must refuse a package with a program built with TTYD_JUICE_TEST_ADDRESSES (relay-only play that takes peers
at private addresses: for tests with two devices at home), and take the same package without it.

  python tests/port/release_test_addresses_check.py
"""
import os
import re
import subprocess
import sys
import tempfile
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "tools", "port"))


def main():
    # the mark is what the program's own source has it be
    with open(os.path.join(ROOT, "port", "third_party", "libjuice", "agent.c"), encoding="utf-8") as f:
        source = f.read()
    if "papercut-relay-only:test-addresses" not in source:
        sys.exit("release_test_addresses_check: agent.c has no such mark any more: release.py looks for nothing")
    bad = 0
    with tempfile.TemporaryDirectory() as d:
        for name, inner in (("a.zip", "papercut.exe"), ("a.apk", "lib/arm64-v8a/libmain.so"), ("a.ipa", "Payload/P.app/P")):
            for mark, refuse in ((b"papercut-relay-only:test-addresses", True), (b"papercut-relay-only:rules", False)):
                path = os.path.join(d, name)
                with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as z:
                    z.writestr("readme.txt", "text")
                    z.writestr(inner, b"\0" * 5000 + mark + b"\0" * 5000)
                r = subprocess.run([sys.executable, "-c", "import sys, release; release.check_package(sys.argv[1])", path],
                                   cwd=os.path.join(ROOT, "tools", "port"), capture_output=True, text=True)
                said = "TTYD_JUICE_TEST_ADDRESSES" in r.stderr
                ok = (r.returncode != 0 and said) if refuse else r.returncode == 0
                bad += not ok
                print(f"  {name} {'with' if refuse else 'without'} the mark: exit {r.returncode}"
                      + ("" if ok else "  WRONG: " + re.sub(r"\s+", " ", r.stderr)[-300:]))
    print("release_test_addresses_check:", "ok" if not bad else f"{bad} wrong")
    return bad != 0


if __name__ == "__main__":
    sys.exit(main())
