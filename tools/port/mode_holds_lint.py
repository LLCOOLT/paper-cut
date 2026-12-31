#!/usr/bin/env python3
"""Whatever keeps the file's pouch, story or flags aside, or lends others, has its row in the table of what holds the game.

port/src/aurora/mode_holds_aurora.c's table says who holds the game: no save, save state or rewind takes a lent pouch or
story for the file's own, and the title, a Game Over and another file's load end it. A mode left off it can write its
notes over a file (0.7.0's levels, boss rush and time trials did). This lint (ctest mode_holds_lint) finds, in port/src,

- a pouch kept: a PouchData of a file's own (a static, a struct's member, a local);
- the story's words or flags copied out of the game (memcpy from gp->gsw0, gsw or gswf);
- a "...Lending(void)" of its own, moves, partners or a difficulty lent (portMovesLend, portPm64JoinHold(1),
  portDifficultyOverride);

and fails when the file is neither named by a row nor in NOT_HELD below, with why it needs none. It also checks that a
row marked INSIDE keeps its notes in the state (CMakeLists.txt's TTYD_SNAPSHOT_SECTION lists) and one marked OUTSIDE
doesn't, and that a row without an end says why (NO_END). New finding: add the row; only what can never outlive its own
frame, or is ruled out another way, goes in NOT_HELD.

And whatever puts a whole pouch back puts the shops back with it (port/shops_kept.h), or a badge bought with the lent
pouch is gone from the file and from its shop; one that never lets Mario near a shop with it is in NO_SHOPS, with why.

  python tools/port/mode_holds_lint.py [repo root]
  python tools/port/mode_holds_lint.py --self-test
"""
import functools
import os
import re
import sys

TABLE = "port/src/aurora/mode_holds_aurora.c"
NOT_HELD = {
    "moderun_aurora.c": "tests: the file's pouch as a mode began, compared after it, never put back",
    "moderun_battles_aurora.c": "tests: the same for the battles",
    "moderun_party_aurora.c": "tests: the same for the party games",
    "statesync_battle_pc.c": "online: no state is made or loaded in a session (savestate_aurora.c)",
    "statesync_pc.c": "online: the same",
    "statesync_world_pc.inc": "online: the same",
    "statesync_own_pc.inc": "online: the same",
    "share_cure_pc.c": "within one call: a time of the file's own read, and put on its clock",
    "practice_jump_pc.c": "within one call: the port's own words kept over the game's reset",
    "open_world_pc.c": "within one call: the open world's own words kept over a chapter's set-up",
    "badge_builder_pc.c": "within one call: its own words read",
}
NO_END = {
    "chapter": "a replay is part of the file's own save: each load says whether one goes on (chapters_aurora.c)",
    "dungeon_master": "a battle's: off as the battle is",
    "cards": "its own frame ends it at the title and a Game Over (portCardsFrame, portCardsStageFrame), and no file loads over a battle",
    "curtain_call": "its own frame ends it at the title and a Game Over (frameHook); it takes the controls meanwhile",
    "special_place": "seqdrv.c and seq_load.c tell it (portSpecialSeq)",
    "screening": "through special_places_pc.c's portSpecialSeq",
    "badge_try": "dropped as it is next asked (badge_try_pc.c dropIfStale); a battle's, so no file loads over it",
    "title_modes": "the title menu's own file, ended by it",
}
NO_SHOPS = {
    "badge_try_pc.c": "a battle's: no room is walked in with the pouch it lends",
    "dojo_aurora.c": "its own room and its battles",
    "glitz_career_aurora.c": "its own locker rooms and ring: no badge shop, no parlor",
    "modes_aurora.c": "the fights' own rooms, from one to the next by itself",
    "pit1000_aurora.c": "its own floors, and a merchant of its own",
    "puzzles_aurora.c": "a battle's",
    "raid_aurora.c": "a battle's",
    "rogue_aurora.c": "its own floors, and a shop of its own",
    "rogue_net_aurora.c": "the same floors, followed",
    "statesync_battle_pc.c": "a shared battle's",
    "versus_aurora.c": "a battle's",
}
SHOPS = "port/shops_kept.h"
POUCH_PUT = re.compile(r"\*\s*(?:pouchGetPtr\s*\(\s*\)|p|pd|pouch)\s*=\s*[A-Za-z_][\w.>-]*[pP]ouch\s*;|"
                       r"\bmemcpy\s*\(\s*pouchGetPtr\s*\(\s*\)\s*,|\*\s*pouchGetPtr\s*\(\s*\)\s*=")
FINDS = [
    ("a pouch kept", re.compile(r"\bPouchData\s+(?!\*)[A-Za-z_]\w*\s*(?:\[[^\]]*\]\s*)?(?:[;,=])")),
    ("the story's words copied", re.compile(r"\bmemcpy\s*\([^;,]*,\s*&?\s*gp\s*->\s*gsw(?:0|f)?\b")),
    ("a Lending of its own", re.compile(r"\bint\s+\w*Lending\s*\(\s*void\s*\)\s*\{")),
    ("moves lent", re.compile(r"\bportMovesLend\s*\(\s*(?!int\b)")),
    ("partners lent", re.compile(r"\bportPm64JoinHold\s*\(\s*1\s*\)")),
    ("a difficulty lent", re.compile(r"\bportDifficultyOverride\s*\(\s*(?!0\s*,\s*0\s*\)|int\b)")),
]
ROW = re.compile(r'\{\s*"(\w+)",\s*"([^"]*)",\s*(\w+),\s*(\w+),\s*(INSIDE|OUTSIDE),\s*([^,]+),\s*(NULL|MODE_WHY|"[^"]*"),'
                 r'\s*(\w+)\s*\}')


def read(path):
    with open(path, encoding="utf-8", errors="replace") as f:
        return f.read().replace("\r\n", "\n")


def bare(text):
    """the code alone: no comments, no strings"""
    return re.sub(r'/\*.*?\*/|//[^\n]*|"(?:[^"\\\n]|\\.)*"', lambda m: "\n" * m.group(0).count("\n") or '""'
                  if m.group(0)[0] == '"' else " " + "\n" * m.group(0).count("\n"), text, flags=re.S)


WORDS = ("PouchData", "gsw", "Lending", "portMovesLend", "portPm64JoinHold", "portDifficultyOverride")


@functools.lru_cache(maxsize=None)  # (the self-test asks for the whole tree again and again)
def finds(text):
    if not any(w in text for w in WORDS):
        return []
    code = bare(text)
    out = []
    for what, pattern in FINDS:
        for m in pattern.finditer(code):
            out.append((code.count("\n", 0, m.start()) + 1, what))
    return sorted(out)


@functools.lru_cache(maxsize=None)
def pouch_put(text):
    """the line a whole pouch is put back on, 0 none"""
    if "PouchData" not in text and "pouchGetPtr" not in text:
        return 0
    code = bare(text)
    m = POUCH_PUT.search(code)
    return code.count("\n", 0, m.start()) + 1 if m else 0


def rows(text):
    code = re.sub(r"/\*.*?\*/", " ", text, flags=re.S)
    m = re.search(r"kHolds\[\]\s*=\s*\{(.*?)\n\};", code, re.S)
    return [r.groups() for r in ROW.finditer(m.group(1))] if m else [], m.group(1).count('{"') if m else 0


def snapshot_files(cmake):
    """the port's files whose data goes into a state (CMakeLists.txt)"""
    out = set()
    for m in re.finditer(r"foreach\(_f ([\w\s]+)\)\s*set_property\(SOURCE \$\{CMAKE_SOURCE_DIR\}/port/src/\w+/"
                         r"\$\{_f\}\.c APPEND PROPERTY\s*COMPILE_DEFINITIONS TTYD_SNAPSHOT_SECTION=1", cmake):
        out |= {f + ".c" for f in m.group(1).split()}
    return out


def check(files, table, cmake):
    """files: name -> text"""
    bad = []
    got, braces = rows(table)
    if len(got) < 15 or len(got) != braces:
        return ["%s: %d of %d rows read: this lint's ROW no longer fits the table" % (TABLE, len(got), braces)]
    inside = snapshot_files(cmake)
    if len(inside) < 20:
        return ["CMakeLists.txt: the TTYD_SNAPSHOT_SECTION lists weren't found (%d files)" % len(inside)]
    named = set()
    for key, sources, lends, on, place, _, why, gone in got:
        named |= set(sources.split())
        if (lends == "NULL") == (on == "NULL"):
            bad.append("%s: row %s: lends or on, one of them" % (TABLE, key))
        if place == "OUTSIDE" and why == "NULL":
            bad.append("%s: row %s: refuses with no word to the player" % (TABLE, key))
        if gone == "NULL" and key not in NO_END:
            bad.append("%s: row %s has no end for a file that goes, and NO_END doesn't say why" % (TABLE, key))
        if gone != "NULL" and key in NO_END:
            bad.append("NO_END: %s has an end now: take it out" % key)
        for s in sources.split():
            if s not in files:
                bad.append("%s: row %s names %s, which isn't there" % (TABLE, key, s))
            elif s.endswith(".c") and (s in inside) != (place == "INSIDE"):
                bad.append("%s: row %s says %s, and %s is %s a state's sections (CMakeLists.txt)"
                           % (TABLE, key, place, s, "in" if s in inside else "outside"))
    for name in sorted(files):
        if name == os.path.basename(TABLE):
            continue
        got = finds(files[name])
        if got and name not in named and name not in NOT_HELD:
            for line, what in got:
                bad.append("%s:%d: %s, and no row of %s names this file" % (name, line, what, TABLE))
        if name in NOT_HELD and (name in named or not got):
            bad.append("NOT_HELD: %s %s: take it out" % (name, "has a row" if name in named else "keeps nothing any more"))
    bad += ["NOT_HELD: %s isn't there: take it out" % n for n in sorted(NOT_HELD) if n not in files]
    for name in sorted(files):
        put = pouch_put(files[name])
        if put and SHOPS not in files[name] and name not in NO_SHOPS:
            bad.append("%s:%d: a whole pouch put back, and not the shops (%s; or NO_SHOPS, with why)" % (name, put, SHOPS))
        if name in NO_SHOPS and (not put or SHOPS in files[name]):
            bad.append("NO_SHOPS: %s %s: take it out" % (name, "keeps the shops" if put else "puts no pouch back"))
    bad += ["NO_SHOPS: %s isn't there: take it out" % n for n in sorted(NO_SHOPS) if n not in files]
    return bad


def tree(root):
    files = {}
    for r, dirs, fs in os.walk(os.path.join(root, "port/src")):
        dirs[:] = [d for d in dirs if d not in ("test", "headless")]
        for x in fs:
            if x.endswith((".c", ".cpp", ".inc", ".h")):
                files[x] = read(os.path.join(r, x))
    return files, read(os.path.join(root, TABLE)), read(os.path.join(root, "CMakeLists.txt"))


def self_test(root):
    files, table, cmake = tree(root)
    fails = []

    def want(what, bad, text):
        if not any(text in b for b in bad):
            fails.append("%s: not found" % what)
    for what, code in (("a static pouch", "static PouchData sKept;"),
                       ("a pouch in a struct", "static struct {\n    int on;\n    PouchData pouch, saved;\n} sNew;"),
                       ("the flags", "void f(void) { memcpy(sF, gp->gswf, sizeof(sF)); }"),
                       ("the story and all after it", "void f(void) { memcpy(k.words, &gp->gsw0, sizeof(k.words)); }"),
                       ("a Lending", "int portNewModeLending(void) {\n return 1;\n}"),
                       ("moves lent", "void f(void) { portMovesLend(PORT_LENDER_NEW, 3); }"),
                       ("partners lent", "void f(void) { portPm64JoinHold(1); }"),
                       ("a difficulty lent", "void f(void) { portDifficultyOverride(90, 80); }")):
        want(what, check(dict(files, **{"new_mode_aurora.c": code}), table, cmake), "new_mode_aurora.c:")
    for what, code in (("a pointer", "void f(void) { PouchData* p = pouchGetPtr(); const PouchData *q = p; }"),
                       ("words put into the game", "void f(void) { memcpy(gp->gswf, sF, sizeof(gp->gswf)); }"),
                       ("a comment", "/* static PouchData sKept; */\n// PouchData x;\n"),
                       ("a hold let go", "void f(void) { portPm64JoinHold(0); portDifficultyOverride(0, 0); }")):
        if any("new_mode_aurora.c" in b for b in check(dict(files, **{"new_mode_aurora.c": code}), table, cmake)):
            fails.append("%s: found, and is none" % what)
    for f in ("chapters_aurora.c", "levels_aurora.c", "special_places_pc.c", "screening_pc.c"):
        want("the shops left out of " + f, check(dict(files, **{f: files[f].replace(SHOPS, "x.h")}), table, cmake),
             "not the shops")
    want("a row taken out", check(files, re.sub(r'\{"raid",.*?\},\n', "", table, count=1, flags=re.S), cmake),
         "raid_aurora.c:")
    want("a row's notes moved out of the state", check(files, table, cmake.replace("screening_pc badge_try_pc", "")),
         "row screening")
    want("an end taken out", check(files, table.replace("portRaidFileGone}", "NULL}"), cmake), "row raid has no end")
    for f in fails:
        print("mode_holds_lint: self-test FAILED: " + f)
    return fails


def main():
    args = [a for a in sys.argv[1:] if a != "--self-test"]
    root = args[0] if args else os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    files, table, cmake = tree(root)
    bad = check(files, table, cmake) + self_test(root)
    for b in bad:
        print(b)
    print("mode_holds_lint: %s (%d rows, %d files)" % ("%d problems" % len(bad) if bad else "OK", len(rows(table)[0]),
                                                       len(files)))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
