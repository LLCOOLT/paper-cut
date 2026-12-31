#!/usr/bin/env python3
"""A file held by another program as the game starts, as a virus scanner, a backup or a cloud folder does for a moment (a
testpass row's "user_gen"): written, then kept open by a program of its own, so it can't be read, until the game's log has a
line, or some seconds are over.

  hold_file.py FILE --text TEXT --until REGEX [--seconds N]

TEXT: the file's (\\n: a line's end). The log is the run's log.txt, beside the user folder FILE is in.
"""
import argparse
import os
import re
import subprocess
import sys
import time


def hold(path):
    """shares nothing on Windows; elsewhere its rights are taken away. -> what lets it go again"""
    if os.name != "nt":
        os.chmod(path, 0)
        return lambda: os.chmod(path, 0o644)
    import ctypes
    from ctypes import wintypes
    k = ctypes.WinDLL("kernel32", use_last_error=True)
    k.CreateFileW.restype = wintypes.HANDLE
    k.CreateFileW.argtypes = [wintypes.LPCWSTR, wintypes.DWORD, wintypes.DWORD, wintypes.LPVOID, wintypes.DWORD,
                              wintypes.DWORD, wintypes.HANDLE]
    h = k.CreateFileW(path, 0x80000000, 0, None, 3, 0, None)  # GENERIC_READ, no sharing, OPEN_EXISTING
    if h in (None, wintypes.HANDLE(-1).value):
        raise OSError("%s can't be held: %d" % (path, ctypes.get_last_error()))
    return lambda: k.CloseHandle(wintypes.HANDLE(h))


def holder(a):
    let_go = hold(a.file)
    print("held", flush=True)
    at = os.path.dirname(a.file)
    while os.path.basename(at) != "user" and os.path.dirname(at) != at:
        at = os.path.dirname(at)
    log = os.path.join(os.path.dirname(at), "log.txt")
    end = time.time() + a.seconds
    while time.time() < end:
        try:
            with open(log, encoding="utf-8", errors="replace") as f:
                if re.search(a.until, f.read(), re.M):
                    break
        except OSError:
            pass  # (the game hasn't started)
        time.sleep(0.1)
    let_go()


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("file")
    ap.add_argument("--text", required=True)
    ap.add_argument("--until", required=True, metavar="REGEX")
    ap.add_argument("--seconds", type=float, default=120)
    ap.add_argument("--hold", action="store_true", help="(its own: the program that holds it)")
    a = ap.parse_args()
    a.file = os.path.abspath(a.file)
    if a.hold:
        return holder(a)
    with open(a.file, "w", encoding="utf-8", newline="\n") as f:
        f.write(a.text.replace("\\n", "\n"))
    flags = {"start_new_session": True}
    if os.name == "nt":
        flags = {"creationflags": subprocess.CREATE_NO_WINDOW | subprocess.CREATE_NEW_PROCESS_GROUP}
    p = subprocess.Popen([sys.executable, os.path.abspath(__file__)] + sys.argv[1:] + ["--hold"], stdin=subprocess.DEVNULL,
                         stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True, **flags)
    if p.stdout.readline().strip() != "held":
        sys.exit("hold_file.py: %s couldn't be held" % a.file)
    return 0


if __name__ == "__main__":
    sys.exit(main())
