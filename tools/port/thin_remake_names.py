#!/usr/bin/env python3
"""A user folder's remake_names.tsv cut down to its first 120 names, its stamp kept: the names a build kept when they
were made while the linked remake folder lacked files (a phone's folder read in part).
Used by tests/port/testpass/remakeset_names_thin.json.  thin_remake_names.py FILE"""
import sys

path = sys.argv[1]
lines = open(path, "rb").read().split(b"\n")
if not lines[0].startswith(b"#stamp") or len(lines) < 1000:
    sys.exit(f"{path}: no whole names file")
names = [x for x in lines[1:] if not x.startswith(b"#")]  # (a build before 0.7.1 kept no "#files" line)
open(path, "wb").write(b"\n".join([lines[0]] + names[:120]) + b"\n")
