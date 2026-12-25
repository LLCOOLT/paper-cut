#!/usr/bin/env python3
"""tools/port/feel_private.py must find each kind of a player's things in an online recording, and pass a clean one.

  python tests/port/feel_private_check.py
"""
import os
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.join(ROOT, "tools", "port"))
import feel_private as fp  # noqa: E402

CLEAN = ("PCFEEL 1\nH 0 1 1 80350994 701\n" + "".join(
    f"L {2000 * i} 2 1 2000 0 0 0 16 105 1 87 149\nD {2000 * i} 2 -78 81:2 82:9 |\n" for i in range(1, 20)) + "E 40000 0 40\n")
RESUME = "papercut-online-resume 1\nnonce 8b6c9bab216003e8\nwhere 2TSTRXYM\nticket 6d92d309a32eb8b5\nname Zorvath Qel\n"
PLANTED = ["Zorvath Qel", "QUORVEX-PC"]


def judge(text, resume=RESUME, log="computer QUORVEX-PC", name="20261223-181530-p2.txt"):
    with tempfile.TemporaryDirectory() as d:
        os.mkdir(os.path.join(d, fp.FOLDER))
        with open(os.path.join(d, "online_resume.txt"), "w", encoding="utf-8") as f:
            f.write(resume)
        with open(os.path.join(d, fp.FOLDER, name), "wb") as f:
            f.write(text.replace("{USER}", os.path.abspath(d)).encode("utf-8"))
        return fp.problems(d, PLANTED, log)


def main():
    bad = 0

    def want(what, got, wrong):
        nonlocal bad
        ok = bool(got) == wrong
        bad += not ok
        print(f"  {'ok   ' if ok else 'WRONG'} {what}" + ("" if ok else f": {got}"))

    want("a clean one passes", judge(CLEAN), False)
    ticket = 0x6d92d309a32eb8b5
    for what, line in (("a name", "N Zorvath Qel"), ("a name in small letters", "zorvath qel"), ("the room's code", "2TST-RXYM"),
                       ("the code's secret half", "K 1 RXYM"), ("a ticket", "T 6d92d309a32eb8b5"),
                       ("half a ticket as a number", f"K 100 {ticket >> 32}"), ("the whole of it", f"K 100 {ticket}"),
                       ("an address", "A 203.0.113.7"), ("an IPv6 address", "A fe80::1"), ("the computer", "QUORVEX-PC"),
                       ("a path", "{USER}"), ("any text at all", "L 1 hello"), ("a map's name", "R 5 gor_01")):
        want(f"{what} is found", judge(CLEAN + line + "\n"), True)
    want("a name in 16 bits is found", judge(CLEAN + "Zorvath Qel".encode("utf-16-le").decode("latin-1") + "\n"), True)
    want("a text in the file's name is found", judge(CLEAN, name="Zorvath-p2.txt"), True)
    want("no secrets to look for is said", judge(CLEAN, resume=""), True)
    want("a planted string that never was there is said", judge(CLEAN, log=""), True)
    want("an empty recording is said", judge("PCFEEL 1\n"), True)
    print("feel_private_check:", "ok" if not bad else f"{bad} wrong")
    return bad != 0


if __name__ == "__main__":
    sys.exit(main())
