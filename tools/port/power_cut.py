#!/usr/bin/env python3
"""A test's user folder as a power cut can leave it (testpass.py's user_gen):

  power_cut.py DEST FOLDER [SECONDS]   every file of DEST's folder's FOLDER written in the last SECONDS (default 5)
                                       before its newest one is empty, as one not synced to the disk yet can be"""
import os
import sys

dest, folder = sys.argv[1], sys.argv[2]
seconds = float(sys.argv[3]) if len(sys.argv) > 3 else 5.0
root = os.path.join(os.path.dirname(os.path.abspath(dest)), folder)
files = [os.path.join(d, f) for d, _, names in os.walk(root) for f in names]
newest = max(map(os.path.getmtime, files))
cut = [f for f in files if newest - os.path.getmtime(f) < seconds]
for f in cut:
    open(f, "wb").close()
with open(dest, "w", encoding="utf-8") as f:
    f.write("".join(os.path.relpath(x, root) + "\n" for x in cut))
