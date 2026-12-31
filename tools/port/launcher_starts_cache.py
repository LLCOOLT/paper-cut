#!/usr/bin/env python3
"""Copies a run's graphics cache folder and makes it what N starts that only show the launcher leave of it: each counts
as a run of the cache (Aurora's gpu_cache.cpp, cache_runs) and uses none of the game's pipelines, so its prune has
deleted what the last ten runs didn't use, while custom_pipelines.txt still says "# built" (a testpass user_gen script
for the test pass's gfx_warm_cache_pruned: its first argument is where to write it). With "gone" for N the cache's file
is taken out instead and its notes are left (gfx_warm_cache_gone).

usage: launcher_starts_cache.py DEST SRC N|gone
"""
import os
import shutil
import sqlite3
import sys

KEEP_RUNS = 10  # (gpu_cache.cpp: KeepRuns)


def main():
    dest, src, n = sys.argv[1], sys.argv[2], sys.argv[3]
    shutil.rmtree(dest, ignore_errors=True)
    shutil.copytree(src, dest)
    with open(os.path.join(dest, "custom_pipelines.txt"), encoding="utf-8", errors="replace") as f:
        if not any(line.startswith("# built ") for line in f):
            sys.exit(f"{src}: its custom draws' pipelines aren't built")
    if n == "gone":
        for name in os.listdir(dest):
            if name.startswith("dawn_cache.db"):
                os.remove(os.path.join(dest, name))
        print(f"{dest}: the cache's file taken out")
        return
    db = sqlite3.connect(os.path.join(dest, "dawn_cache.db"))
    run = (db.execute("SELECT MAX(value) FROM cache_runs").fetchone()[0] or 0) + int(n)
    db.execute("DELETE FROM cache_runs")
    db.execute("INSERT INTO cache_runs VALUES (?)", (run,))
    gone = db.execute("DELETE FROM cache WHERE key IN (SELECT key FROM cache_seen WHERE run <= ?)",
                      (run - KEEP_RUNS,)).rowcount
    db.execute("DELETE FROM cache_seen WHERE NOT EXISTS (SELECT 1 FROM cache WHERE cache.key = cache_seen.key)")
    db.commit()
    db.close()
    if gone < 1:
        sys.exit(f"{src}: nothing to prune at its run {run}")
    print(f"{dest}: run {run}, {gone} rows pruned")


if __name__ == "__main__":
    main()
