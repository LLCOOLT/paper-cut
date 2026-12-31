#!/usr/bin/env python3
"""An achievements record for a test's file. Without LINEs: one as releases before the numbered ids wrote it ("<name key>
<date>" lines), for the migration test (tests/port/testpass/achv_migrate_ids.json): the game must read it and write it back
under the numbers (Castle Crasher 2, Happily Ever After 10), counters kept. With LINEs: those, a record as the game writes it.
usage: achv_old_record.py DEST [LINE...]   (a testpass row's user_gen)"""
import os
import sys

dest = sys.argv[1]
# (name=*: taken as the loaded file's, whatever its player's name)
lines = sys.argv[2:] or ["name=*", "chapter1 2026-01-01", "credits 2026-01-02", "c tower_floor 12"]
os.makedirs(os.path.dirname(dest), exist_ok=True)
with open(dest, "w", encoding="utf-8", newline="\n") as f:
    f.write("\n".join(lines) + "\n")
