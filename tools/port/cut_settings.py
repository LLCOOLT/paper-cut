#!/usr/bin/env python3
"""A test's user folder as a power cut can leave it (testpass.py's user_gen):

  cut_settings.py DEST/settings.txt.safe keep [key=value ...]   the folder's settings.txt with these lines, whole
  cut_settings.py DEST/settings.txt zero N                      settings.txt as N zero bytes (0: empty)"""
import os
import sys

dest, how, rest = sys.argv[1], sys.argv[2], sys.argv[3:]
if how == "zero":
    data = b"\0" * int(rest[0])
else:
    with open(os.path.join(os.path.dirname(os.path.abspath(dest)), "settings.txt"), encoding="utf-8") as f:
        own = {a.split("=")[0] for a in rest}
        lines = [x.rstrip("\n") for x in f if x.split("=")[0] not in own]
    data = "".join(x + "\n" for x in lines + rest).encode()
with open(dest, "wb") as f:
    f.write(data)
