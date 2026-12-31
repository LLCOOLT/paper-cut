#!/usr/bin/env python3
"""The verdict of the upgrade test from 0.7.0 (tests/port/testpass/upgrade070_check.json, from
tools/port/gen_upgrade_rows.py): a 0.7.0 player's folder after this release ran on it, after 0.7.0 ran on it again,
and after this release came back.

  upgrade070_compare.py DEST RUN_DIR VERSION [--classic]

RUN_DIR is the test pass run (local-docs/testpass/<run>); its rows (each <row>/<version>/):
  upgrade070_file2   the folder as 0.7.0 left it, and settings_dump.txt (0.7.0's settings as read)
  upgrade070_open    this release's start on it: file 1 loaded and saved, settings_dump.txt
  upgrade070_open2    file 2 loaded
  upgrade070_new      this release's own things used on it (Legend, Merluvlee's hints, the Star Finder badge)
  upgrade070_back     0.7.0 again: file 1 loaded, a fight, saved
  upgrade070_again    this release again: file 1 loaded and saved

Checked (each problem a "FAIL ..." line, notes "NOTE ..."; the last line "RESULT ok" or "RESULT FAIL"):
  files         every file of 0.7.0's folder is there at every later stage
  settings      each setting of 0.7.0's settings.txt has its value in this release, in 0.7.0 after going back and in
                this release after that, but those moved on purpose (MOVED_UP, MOVED_BACK); this release's own
                settings come through 0.7.0
  saves         files 1 and 2 of the card, field by field (tools/port/save_diff.py): after this release loaded and
                saved, and through going back
  looks, achievements, online   each line kept
--classic: upgrade070_classic (0.7.0's default setup, nothing changed) and upgrade070_classic_open instead: every
setting 0.7.0 had, whether in its file or not, by value (but CLASSIC_MOVED).
"""
import glob
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import save_diff  # noqa: E402
from upgrade_compare import IGNORED, dump_values, files_of, kv_file, read_text, wheres  # noqa: E402

# 0.7.0's settings this release changes on purpose: key -> (the value now, why)
MOVED_UP = {"playable_luigi": ("0", "each file has its own Play as, in 0.7.0 too: file 1, loaded, was saved as Mario")}
# (a room map's copies as of the last save: rewritten at each load and save)
COPIES = re.compile(r"\.saved\.txt\.prev$")
# this release's settings 0.7.0 can't hold: key -> (0.7.0's value, why)
MOVED_BACK = {"difficulty": ("3", "Legend (4) is new in 0.7.1: Custom in 0.7.0")}
# a new 0.7.0 player's Classic+: what this release changes in it
CLASSIC_MOVED = {"fast_field_text": ("0", "the game's own text speed on Classic+ (#136)"),
                 "area_banner_every": ("-1", "never picked: off, or the remake's small sign with its menus")}
# fields of a save that move with any load and save, or that a load sets up again
MOVES = ("saveCount", "saveTime", "saved on", "savePos", "playtime", "deadInfo", "wrapped.")


def read_save(user, slot):
    cards = glob.glob(os.path.join(user, "USA", "Card A", "*mariost_save_file*.gci")) + \
        glob.glob(os.path.join(user, "Save files", "USA", "Card A", "*mariost_save_file*.gci"))
    return save_diff.fields(save_diff.load(cards[0], slot)) if cards else None


def save_changes(a, b):
    return [(k, a.get(k), b.get(k)) for k in list(a) + [k for k in b if k not in a]
            if not k.startswith(MOVES) and a.get(k) != b.get(k)]


def lines_of(path):
    return [x for x in read_text(path).splitlines() if x and not x.startswith("#")] if os.path.isfile(path) else []


def check_opened(note, fail, what, a, b):
    """0.7.0's save a, loaded and saved by this release as b: only this release's marks on a file are new (its own
    saved words, port/include/port/save_words.h), set, nothing else changed"""
    for k, x, y in save_changes(a, b):
        ours = x is None and re.match(r"GSWF?\((7177|73[6-9]\d|74[01]\d|80[1-9]\d)\)", k)
        (note if ours else fail)(f"{what}: {k}: {x!r} -> {y!r}")


def finish(dest, lines, fails):
    lines.append("RESULT " + ("ok" if not fails else "FAIL"))
    with open(dest, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    print("\n".join(lines))


def main():
    dest, run, version = sys.argv[1:4]
    lines, fails = [], []

    def at(name, *more):
        return os.path.join(run, name, version, *more)

    def fail(text):
        fails.append(text)
        lines.append("FAIL " + text)

    def note(text):
        lines.append("NOTE " + text)

    if "--classic" in sys.argv:
        old, now = (dump_values(at(n, "settings_dump.txt")) for n in ("upgrade070_classic", "upgrade070_classic_open"))
        kept = 0
        for k, v in sorted(old.items()):
            if k in IGNORED:
                continue
            want, why = CLASSIC_MOVED.get(k, (v, ""))
            if now.get(k) != want:
                fail(f"{k}: {v} in 0.7.0, {now.get(k)} now")
            elif why:
                note(f"{k}: {v} -> {want} ({why})")
            else:
                kept += 1
        lines.append(f"{kept} of 0.7.0's settings the same")
        if kept < 900:
            fail("too few settings to compare: the check shows nothing")
        finish(dest, lines, fails)
        return

    made = at("upgrade070_file2", "user")
    stages = [("this release", "upgrade070_open"), ("this release, its own things", "upgrade070_new"),
              ("0.7.0 again", "upgrade070_back"), ("this release again", "upgrade070_again")]

    # --- files ---
    old_files = {f for f in files_of(made) if not COPIES.search(f)}
    lines.append(f"0.7.0's folder: {len(old_files)} files")
    if len(old_files) < 10:
        fail("0.7.0's folder is not there")
    for label, name in stages:
        now = {f for f in files_of(at(name, "user")) if not COPIES.search(f)}
        for rel in sorted(old_files - now):
            fail(f"{label}: {rel} is gone")
        for rel in sorted(now - old_files):
            note(f"{label}: new file {rel}")

    # --- settings ---
    old_set = kv_file(os.path.join(made, "settings.txt"))
    old_dump = dump_values(at("upgrade070_file2", "settings_dump.txt"))
    lines.append(f"0.7.0's settings.txt: {len(old_set)} settings, {len(old_dump)} known to it")
    if len(old_set) < 80:
        fail("0.7.0's settings.txt has too few settings: the check shows nothing")

    def same_settings(label, name, want, moved):
        now, saved = dump_values(at(name, "settings_dump.txt")), kv_file(at(name, "user", "settings.txt"))
        kept = 0
        for k, v in sorted(want.items()):
            if k in IGNORED:
                continue
            if k in moved:
                v = moved[k][0]
                note(f"{label}: {k} {want[k]} -> {now.get(k)} ({moved[k][1]})")
            got = now.get(k, saved.get(k))
            if got != v:
                fail(f"{label}: {k}={v} before, {got} now")
            else:
                kept += 1
        lines.append(f"{label}: {kept} settings kept by value")

    same_settings("this release", "upgrade070_open", old_set, MOVED_UP)
    new_set = kv_file(at("upgrade070_new", "user", "settings.txt"))
    same_settings("0.7.0 again", "upgrade070_back", new_set, MOVED_BACK)
    back_set = kv_file(at("upgrade070_back", "user", "settings.txt"))
    same_settings("this release again", "upgrade070_again", back_set, {})
    # (a setting 0.7.0 knows and never wrote, at its default: another default now is a change he sees)
    now = dump_values(at("upgrade070_open", "settings_dump.txt"))
    for k, v in sorted(old_dump.items()):
        if k not in old_set and k not in IGNORED and k in now and now[k] != v:
            note(f"this release: {k}, not in 0.7.0's file: {v} there, {now[k]} now")

    # --- saves ---
    s1, s2 = read_save(made, 0), read_save(made, 1)
    if s1 is None or s2 is None or not s1.get("pouch.equipped") or \
            not any(v[4] == 2 for k, v in s1.items() if k.startswith("partner ") and k != "partner out"):
        fail("0.7.0's card has no file 1 with badges worn and an Ultra Rank partner, or no file 2")
    else:
        for label, name in stages:
            b1, b2 = read_save(at(name, "user"), 0), read_save(at(name, "user"), 1)
            if b1 is None or b2 is None:
                fail(f"{label}: no card")
                continue
            for k, x, y in save_changes(s2, b2):
                fail(f"{label}: file 2, not touched: {k}: {x!r} -> {y!r}")
            if name == "upgrade070_open":
                check_opened(note, fail, f"{label}: file 1 loaded and saved", s1, b1)
        n1, b1, a1 = (read_save(at(n, "user"), 0) for n in ("upgrade070_new", "upgrade070_back", "upgrade070_again"))
        if n1 and b1 and a1:
            # (0.7.0 played a fight: what a fight gives may go up, nothing else)
            fight = ("pouch.current", "pouch.starPoints", "pouch.coins", "pouch.audience", "GSW", "pouch.level")
            for k, x, y in save_changes(n1, b1):
                (note if k.startswith(fight) and y is not None else fail)(f"0.7.0 again: file 1: {k}: {x!r} -> {y!r}")
            for k, x, y in save_changes(b1, a1):
                fail(f"this release again: file 1 loaded and saved: {k}: {x!r} -> {y!r}")
    for slot, a, b in [(1, "upgrade070_story", "upgrade070_open"), (2, "upgrade070_file2", "upgrade070_open2"),
                       (1, "upgrade070_new", "upgrade070_back"), (1, "upgrade070_back", "upgrade070_again")]:
        x, y = wheres(at(a, "log.txt")), wheres(at(b, "log.txt"))
        keys = ("map", "story", "partner") if a == "upgrade070_back" else ("map", "story", "coins", "hp", "partner")
        if not x or not y:
            fail(f"file {slot}: no where line in {a if not x else b}")
        elif [x[-1][k] for k in keys] != [y[0][k] for k in keys]:
            fail(f"file {slot} ({b}): {x[-1]} saved, {y[0]} loaded")
        else:
            lines.append(f"file {slot} ({b}): {y[0]['map']}, story {y[0]['story']}, coins {y[0]['coins']}, "
                         f"HP {y[0]['hp']}, partner {y[0]['partner']}: as saved")

    # --- looks, achievements, online: every line of 0.7.0's still there ---
    keep = ["wardrobe_looks.txt", "online.txt"] + \
        sorted(r for r in old_files if r.startswith("Achievements/") and r.endswith(".txt"))
    for rel in keep:
        want = lines_of(os.path.join(made, rel))
        if not want:
            fail(f"0.7.0's folder has no {rel} to compare")
        for label, name in stages:
            got = lines_of(at(name, "user", rel))
            for x in want:
                # (an achievement's counters, "c <name> <n>", go up as the game is played)
                m = re.match(r"c (\S+) (\d+)$", x)
                if m and any(int(g.split()[2]) >= int(m.group(2)) for g in got if g.startswith(f"c {m.group(1)} ")):
                    continue
                if x not in got:
                    fail(f"{label}: {rel} lost the line {x[:80]!r}")
        lines.append(f"{rel}: {len(want)} lines looked for at each stage")

    finish(dest, lines, fails)


if __name__ == "__main__":
    main()
