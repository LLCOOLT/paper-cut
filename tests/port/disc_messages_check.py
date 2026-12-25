#!/usr/bin/env python3
"""Every message of the player's own discs, filled in by the port's safe sprintf and by plain sprintf with the same good
arguments: byte for byte the same (tests/port/disc_messages_test.c, the target disc_messages_test).

  disc_messages_check.py DISC_MESSAGES_TEST_EXE DISC.iso [DISC.iso ...]

The message files are unpacked into a temporary folder that is removed again; only counts and message ids are printed.
"""
import os
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "tools", "port"))
from gcdisc import Disc  # noqa: E402


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    bad = 0
    for path in sys.argv[2:]:
        disc = Disc(path)
        names = [n for n in disc.files if n.startswith("msg/") and n.endswith(".txt")]
        with tempfile.TemporaryDirectory() as tmp:
            for n in names:
                out = os.path.join(tmp, n)
                os.makedirs(os.path.dirname(out), exist_ok=True)
                with open(out, "wb") as f:
                    f.write(disc.read(n))
            print(disc.game_id, ", ".join(sorted({n.split("/")[1] for n in names if n.count("/") > 1})))
            sys.stdout.flush()
            bad |= subprocess.run([os.path.abspath(sys.argv[1]), *names], cwd=tmp).returncode
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
