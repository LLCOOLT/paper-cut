#!/usr/bin/env python3
"""A window of the port's that makes the field wait is named where the player's states ask.

A paper note, an options card or a quiz takes the game's lock (marioStSystemLevel(1), marioKeyOff, the NPCs stopped, the
HUD or the event bars out of the way) and keeps "I hold it" in a static no state has. A save state or rewind made
meanwhile brings the lock back without its owner, and the field stands still for good. So
port/src/aurora/field_windows_aurora.c names every such window, and none of the player's states is made while one is up.

This lint (ctest field_windows_lint) finds each file of port/src that takes a lock in C. It passes when the file's data
is in the state with the game's (CMakeLists.txt, TTYD_SNAPSHOT_SECTION), when a mode's row of mode_holds_aurora.c refuses
the player's states anyway, when field_windows_aurora.c's table names it, or when OWN below says why it needs none.
(A script's evt_mario_key_onoff needs nothing: the script is in the state too.)

  python tools/port/field_windows_lint.py [repo root]
  python tools/port/field_windows_lint.py --self-test
"""
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mode_holds_lint as mh  # noqa: E402

TABLE = "port/src/aurora/field_windows_aurora.c"
OWN = {
    "statesync_party_pc.inc": "online: no state is made or loaded in a session (savestate_aurora.c)",
    "statesync_handoff_pc.inc": "online: the same",
    "statesync_coop_pc.inc": "online: the same",
    "statesync_battle_pc.c": "online: the same",
    "input_pc.c": "tests: the input script's talk, a thing used",
    "story_test_aurora.c": "tests: the story test's talks",
    "trophy_room_aurora.c": "tests: the wall's own talk ($TTYD_TROPHY_*)",
    "talk_guard_pc.c": "a talk's own lock taken again; the talk's script, in the state, gives it back",
    "luigi_partners_pc.c": "a friend's field move: its script is in the state and gives the level back at its end "
                           "(evt_sl_ability_done)",
}
LOCKS = [
    ("the field stopped", re.compile(r"\bmarioStSystemLevel\s*\(\s*(?!0\s*\)|s32\b|void\b)")),
    ("Mario's keys taken", re.compile(r"\bmarioKeyOff\s*\(\s*\)\s*;")),
    ("Mario's controls taken", re.compile(r"\bmarioCtrlOff\s*\(\s*\)\s*;")),
    ("the NPCs stopped", re.compile(r"\bnpcStopForEvent\s*\(\s*\)\s*;")),
    ("the HUD closed", re.compile(r"\bstatusWinForceClose\s*\(\s*\)\s*;")),
    ("the event bars held out", re.compile(r"\|=\s*CAM_FLAG_LETTER_BOX_DISABLE\b")),
]
WORDS = ("marioStSystemLevel", "marioKeyOff", "marioCtrlOff", "npcStopForEvent", "statusWinForceClose",
         "CAM_FLAG_LETTER_BOX_DISABLE")
ROW = re.compile(r'\{\s*"(\w+\.(?:c|inc))",\s*(\w+)\s*\}')


def locks(text):
    if not any(w in text for w in WORDS):
        return []
    code = mh.bare(text)
    return sorted((code.count("\n", 0, m.start()) + 1, what) for what, p in LOCKS for m in p.finditer(code))


def refused_by_mode(table):
    """the files whose mode lets none of the player's states be made while it runs"""
    out = set()
    for _, sources, _, _, place, lets, _, _ in mh.rows(table)[0]:
        if place == "OUTSIDE" and "PLAYER" not in lets:
            out |= set(sources.split())
    return out


def check(files, table, modes, cmake, pixl):
    bad = []
    code = re.sub(r"/\*.*?\*/", " ", table, flags=re.S)
    rows = dict(ROW.findall(code))
    if len(rows) < 10 or len(rows) != code.count('{"'):
        return ["%s: %d of %d rows read: this lint's ROW no longer fits the table" % (TABLE, len(rows), code.count('{"'))]
    inside = mh.snapshot_files(cmake) | pixl
    byMode = refused_by_mode(modes)
    if len(inside) < 20 or len(byMode) < 10:
        return ["the snapshot's files or the modes' rows weren't found (%d, %d)" % (len(inside), len(byMode))]
    for name, holds in sorted(rows.items()):
        if name not in files:
            bad.append("%s names %s, which isn't there" % (TABLE, name))
        elif not re.search(r"\bint\s+%s\s*\(\s*void\s*\)\s*\{" % holds, files[name]):
            bad.append("%s: %s isn't in %s" % (TABLE, holds, name))
        elif not locks(files[name]):
            bad.append("%s names %s, which takes no lock any more: take it out" % (TABLE, name))
    for name in sorted(files):
        got = locks(files[name])
        held = name in inside or name in byMode or name in rows
        if got and not held and name not in OWN:
            bad += ["%s:%d: %s, and %s doesn't name this file" % (name, line, what, TABLE) for line, what in got]
        if name in OWN and (held or not got):
            bad.append("OWN: %s %s: take it out" % (name, "is covered" if held else "takes no lock any more"))
    return bad + ["OWN: %s isn't there: take it out" % n for n in sorted(OWN) if n not in files]


def tree(root):
    files, modes, cmake = mh.tree(root)
    # (the Pixls' and duo moves' files, globbed into the state's sections)
    pixl = {f for f in files if re.match(r"(pixl_\w*|duo_team\w*)_pc\.c$", f)}
    if "/pixl_*_pc.c" not in cmake or "duo_team*_pc.c" not in cmake:
        pixl = set()
    return files, mh.read(os.path.join(root, TABLE)), modes, cmake, pixl


def self_test(got):
    files, table, modes, cmake, pixl = got
    fails = []
    for what, code, wanted in (
            ("the level raised", "void f(void) { marioStSystemLevel(1); }", 1),
            ("the keys", "void f(void) { marioKeyOff(); }", 1), ("the NPCs", "void f(void) { npcStopForEvent(); }", 1),
            ("the HUD", "void f(void) { statusWinForceClose(); }", 1),
            ("the level let go", "void f(void) { marioStSystemLevel(0); marioKeyOn(); }", 0),
            ("a comment", "/* marioKeyOff(); */", 0)):
        bad = check(dict(files, **{"new_window_aurora.c": code}), table, modes, cmake, pixl)
        if any("new_window_aurora.c" in b for b in bad) != bool(wanted):
            fails.append(what)
    bad = check(files, re.sub(r' *\{"notes_aurora\.c".*?\n', "", table), modes, cmake, pixl)
    if not any(b.startswith("notes_aurora.c:") for b in bad):
        fails.append("a row taken out")
    return ["field_windows_lint: self-test FAILED: " + f for f in fails]


def main():
    args = [a for a in sys.argv[1:] if a != "--self-test"]
    root = args[0] if args else os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    got = tree(root)
    bad = check(*got) + self_test(got)
    for b in bad:
        print(b)
    print("field_windows_lint: %s" % ("%d problems" % len(bad) if bad else "OK"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
