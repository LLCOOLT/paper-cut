#!/usr/bin/env python3
"""Whatever puts a save state back by itself asks whether an Archipelago session is on before it begins.

The server keeps what was sent and received, so no state goes back in a session (savestate_aurora.c refuses every load).
A trial or a retry that makes a state anyway can't be left or tried again: Mario stays where it put him. Asking
portApNativeOn alone isn't enough: a slot of Paper Cut's own world, and a slot whose file isn't the one played, are
sessions too (port/include/port/ap_native.h, portApSessionOn). In port/src and port/settings, a file that loads one of
the states kept for a mode (the retry slot, a trial's own two) must ask portApSessionOn.

And whatever port/archipelago does to the file in play waits while a mode has the game: it asks modeHolds
(ap_native.cpp), never one half of it. A mode can lend Mario its own pouch with no Leave row in the Start menu (the
Glitz Pit career's locker room: portModeLeaveLabel is NULL), and portModeLending is always 0 in that library, built
without what tells port/mode_lending.h that there are modes.

  python tools/port/ap_states_lint.py [repo root]
"""
import os
import re
import sys

LOADS = re.compile(r"\bportSaveStateRequest\s*\(\s*PORT_SAVE_STATE_(?:RETRY|COURSE_\w+)\s*,\s*1\s*\)")


HALVES = re.compile(r"\b(portModeLeaveLabel|portModeLending)\s*\(")
WHOLE = "port/archipelago/ap_native.cpp"  # (modeHolds, by portApPouchLent of the game's side)


def halves(root):
    """port/archipelago's lines that ask one half of modeHolds"""
    out, whole = [], False
    folder = os.path.join(root, "port", "archipelago")
    for name in sorted(os.listdir(folder)):
        if not name.endswith((".c", ".cpp", ".h", ".inc")):
            continue
        path = "port/archipelago/" + name
        with open(os.path.join(folder, name), encoding="utf-8", errors="replace") as f:
            text = re.sub(r"/\*.*?\*/", lambda m: "\n" * m.group(0).count("\n"), f.read(), flags=re.S)
        for at, line in enumerate(text.split("\n"), 1):
            line = line.split("//")[0]
            if path == WHOLE and all(n + "()" in line for n in ("modeHolds", "portModeLeaveLabel", "portApPouchLent")):
                whole = True
            elif HALVES.search(line):
                out.append("%s:%d: asks %s: ask port_ap_native::modeHolds" % (path, at, HALVES.search(line).group(1)))
    return out if whole else out + ["%s: modeHolds doesn't ask portModeLeaveLabel and portApPouchLent" % WHOLE]


def main():
    root = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
    bad, n = [], 0
    for top in ("port/src", "port/settings"):
        for folder, _, names in os.walk(os.path.join(root, top)):
            for name in sorted(names):
                if not name.endswith((".c", ".cpp", ".inc")):
                    continue
                path = os.path.join(folder, name)
                with open(path, encoding="utf-8", errors="replace") as f:
                    text = re.sub(r"/\*.*?\*/|//[^\n]*", " ", f.read(), flags=re.S)
                if LOADS.search(text):
                    n += 1
                    if not re.search(r"\bportApSessionOn\s*\(\s*\)", text):
                        bad.append(os.path.relpath(path, root).replace("\\", "/"))
    for path in bad:
        print("%s: puts a state back, and doesn't ask portApSessionOn before it starts" % path)
    asked = halves(root)
    for line in asked:
        print(line)
    bad += asked
    if n == 0:
        print("no file loads a state of its own any more: mend this lint")
    print("ap_states_lint: %s" % ("FAILED" if bad or not n else "OK (%d files)" % n))
    return 1 if bad or not n else 0


if __name__ == "__main__":
    sys.exit(main())
