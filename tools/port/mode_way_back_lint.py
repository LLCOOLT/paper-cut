#!/usr/bin/env python3
"""Whatever a mode lends has somebody who gives it back, on every way out of it.

A mode lends Mario what isn't the file's: a pouch, who walks with him, a difficulty, a floor of the Pit, player 2's
setting. It is left by its own end (won or lost), by the Start menu's Leave, and by the title, a Game Over or another
file's load. What one of these forgets stays with the file: a lent partner after a boss rush, Punio after a chapter
played again, a rest floor's number in the Pit and no way out of its first room. This lint (ctest mode_way_back_lint)
reads

- port/src/aurora/mode_holds_aurora.c's table: every mode, its files, and what ends it as its file goes;
- port/src/aurora/mode_leave_aurora.c's table: every Leave row;
- WAYS below: each mode's own end;

and follows the calls inside the mode's files from each way out to the giving back. A Leave that only sets a mark is
followed from whoever reads the mark. It fails when

- a way out leads to no giving back of something in LENT that the mode's files lend;
- something is lent by name and never given back by that name;
- a mode of the first table is in none of WAYS and LENDS_NOTHING (with why), or one in LENDS_NOTHING lends;
- a file's pouch or story words are put back and not who walks with Mario (port/walkers.h; portMembersLend and
  portMembersReturn do it): NO_WALKERS, with why;
- who walks is kept after the file's pouch or story words are copied: a trade of places with player 3 or 4 that stands
  ends in portWalkersKeep, and the look it put on a partner would be in the copy. A mode that puts the words by itself
  and keeps nobody (versus) ends the trade first, with portCoopBatonEnd;
- a mode starts without asking portModeStartRefusal (another mode, indoors, the boat, someone following Mario, the
  story's stretches): NO_ASK, with who asks instead.

A new mode: its row in the first table, its line in WAYS.

  python tools/port/mode_way_back_lint.py [repo root]
  python tools/port/mode_way_back_lint.py --self-test
"""
import functools
import os
import re
import sys

HOLDS = "port/src/aurora/mode_holds_aurora.c"
LEAVES = "port/src/aurora/mode_leave_aurora.c"

# what is lent: its name, the lend, the giving back ({}: the lend's own word: the lender's name, the setting's), and
# whether the file's going has to give it back too
LENT = [
    ("the pouch and who walks", r'\bportMembersLend\(\s*("[^"]+")', r"\bportMembersReturn\(\s*{}", True),
    # (the title has nobody out, and a file's load brings its own: mario_party.c, seq_load.c)
    ("who walks", r"\bportWalkersKeep\(\s*(&[\w.]+)", r"\bportWalkersPut\(\s*{}", False),
    ("a difficulty", r"\bportDifficultyOverride\(\s*(?!0\s*,\s*0\s*\)|int\b)()", r"\bportDifficultyOverride\(\s*0\s*,\s*0\s*\)", True),
    ("the joins held", r"\bportPm64JoinHold\(\s*1\s*\)()", r"\bportPm64JoinHold\(\s*0\s*\)", True),
    ("a setting", r'\bportSettingsExtraSaveAs\(\s*("[^"]+")\s*,\s*1', r"\bportSettingsExtraSaveAs\(\s*{}\s*,\s*0", True),
    ("a merchant's stock", r"\bgPortMerchantStockHook\s*=(?!\s*NULL)()", r"\bgPortMerchantStockHook\s*=\s*NULL", True),
    ("the Pit's floor", r"\bswByteSet\(\s*(GSW_JON_FLOOR)\b", r"\bswByteSet\(\s*{}\s*,\s*0\s*\)", True),
    ("the level's own doors", r"\bportMapEditsLevelOn\(\s*1\s*\)()", r"\bportMapEditsLevelOn\(\s*0\s*\)", True),
]

# each mode that lends (the first table's key): its own end, by its function; and the function that its Leave row names
WAYS = {
    "boss_modes": ("evt_mode_battle_end", "portModeStop"),
    "raid": ("evt_raid_battle_end", None),  # (no Leave: it is one battle)
    "dojo": ("evt_dojo_battle_end", "portDojoStop"),
    "puzzle": ("evt_puzzle_battle_end", "portPuzzleGiveUp"),
    "versus": ("evt_versus_battle_end", "versusLeave"),
    "rogue": ("endRun", "portRogueStop"),
    "pit1000": ("endRun", "portPit1000Stop"),
    "glitz_career": ("endCareer", None),  # (its own locker room's menu: endCareer)
    "level": ("endHold", "portLevelLeave"),
    "chapter": ("endNow", "portChapterAbandon"),
    "tower": ("endClimb", "portTowerStop"),
    "pit_coop": ("endRun", "portPitCoopStop"),
    "special_place": ("spotFrame", None),  # (the visit's own way home; the title is told by portSpecialSeq)
    "screening": ("spotFrame", None),
}
# a lend whose end as the file goes is another function than the row's: (key, its word) -> the function
OTHER_GONE = {
    ("rogue", '"the host\'s run"'): "mirrorFrame",  # (a guest's copy of the host's run: it sees the title itself)
}
OTHER_END = {
    ("rogue", '"the host\'s run"'): "mirrorFrame",
}
LENDS_NOTHING = {
    "course": "the whole game goes back: a save state of its start",
    "field_trial": "the whole game goes back: a save state of its start",
    "draft": "a badge picked before a battle, in the battle",
    "dungeon_master": "a battle's enemies are played, nothing of the file's changes",
    "badge_try": "a battle's: no room is walked in with the pouch it lends (badge_try_pc.c gives it back)",
    "room": "Mario's room and spot alone, and a fight with his own pouch",
    "title_modes": "a file of its own, gone with the title menu's mode",
    "cards": "Mario's spot alone",
    "curtain_call": "Mario's room and spot alone",
}
NO_WALKERS = {
    "badge_try_pc.c": "a battle's: nobody is entered in the field",
    "statesync_battle_pc.c": "a shared battle's: it puts this player's own partner back itself (partnerBack)",
    "statesync_coop_pc.inc": "the host's world, the guest's partner with it",
    "statesync_own_pc.inc": "the host's world, the guest's partner with it",
    "statesync_world_pc.inc": "the host's world, the guest's partner with it",
}
# started from the field without portModeStartRefusal: who asks instead
NO_ASK = {
    "course": "a save state of its start brings everything back",
    "field_trial": "a save state of its start brings everything back",
    "draft": "asked in a battle",
    "dungeon_master": "a player's part in a battle that is on",
    "badge_try": "asked in a battle's menu",
    "special_place": "portTravelDepartRefusal: a trip like any other",
    "screening": "its room's own way in asks portTravelStoryKeeps and portModeSceneRefusal",
    "title_modes": "from the title, a file of its own",
    "cards": "played where Mario stands, at the players' own table",
}
# lends nothing, no row of its own on every branch: it still has to ask
ALSO_ASKS = ("curtain_call_aurora.c", "exhibition_aurora.c")
PUTS = re.compile(r"\*\s*(?:pouchGetPtr\s*\(\s*\)|p|pd|pouch)\s*=\s*[A-Za-z_][\w.>-]*[pP]ouch\s*;|"
                  r"\bmemcpy\s*\(\s*pouchGetPtr\s*\(\s*\)\s*,|\bmemcpy\s*\(\s*&?\s*gp\s*->\s*gsw(?:0|f)?\b(?!\s*\[)|"
                  r"\bgp\s*->\s*gsw0\s*=\s*\w+(?:\.|->)gsw0\s*;")
KEEPS = re.compile(r"\bport(?:MembersReturn|WalkersPut)\s*\(")
COPIES = re.compile(r"\bmemcpy\s*\([^,;]*,\s*&?\s*(?:gp\s*->\s*gsw|pouchGetPtr\b)|=\s*\*\s*pouchGetPtr\b|=\s*gp\s*->\s*gsw")
WORDS = re.compile(r"\bmemcpy\s*\([^,;]*,\s*&?\s*gp\s*->\s*gsw")
ROW = re.compile(r'\{\s*"(\w+)",\s*"([^"]*)",\s*(\w+),\s*(\w+),\s*(?:INSIDE|OUTSIDE),\s*[^,]+,\s*(?:NULL|MODE_WHY|"[^"]*"),'
                 r'\s*(\w+)\s*\}')
LEAVE = re.compile(r'\{\s*"([^"]+)",\s*"([^"]+)",\s*(\w+),\s*(\w+)\s*\}')
FUNC = re.compile(r"^(?:USER_FUNC\((\w+)\)|(?!typedef|struct|enum|union)[A-Za-z_][\w \t*]*?[ *](\w+)\s*\([^;{}]*\))\s*\{\n(.*?)^\}",
                  re.M | re.S)


def read(path):
    with open(path, encoding="utf-8", errors="replace") as f:
        return f.read().replace("\r\n", "\n")


@functools.lru_cache(maxsize=None)
def bare(text):
    """the code alone: no comments (the strings stay: they are the lenders' names)"""
    return re.sub(r'"(?:[^"\\\n]|\\.)*"|/\*.*?\*/|//[^\n]*',
                  lambda m: m.group(0) if m.group(0)[0] == '"' else " " + "\n" * m.group(0).count("\n"), text, flags=re.S)


@functools.lru_cache(maxsize=None)
def functions(code):
    return {m.group(1) or m.group(2): m.group(3) for m in FUNC.finditer(code)}


def names(body):
    return set(re.findall(r"[A-Za-z_]\w*", body))


def table(text, start, row):
    m = re.search(start + r"\[\]\s*=\s*\{(.*?)\n\};", text, re.S)
    return ([r.groups() for r in row.finditer(m.group(1))], len(re.findall(r'\{\s*"', m.group(1)))) if m else ([], 0)


def led_to(fn, direct):
    """every function of the mode's files from which one of direct is called, itself too"""
    uses = {n: names(c) for n, c in fn.items()}
    got = set(direct)
    while True:
        more = {n for n, u in uses.items() if n not in got and u & got}
        if not more:
            return got
        got |= more


def leaves_by(fn, leaves, start):
    """the functions a Leave's own one ends in: itself, or whoever reads a mark it sets"""
    body = fn.get(start) or leaves.get(start)
    if body is None:
        return None
    out, marks = {start}, set()
    for callee in [start] + sorted(names(body) & set(fn)):
        code = fn.get(callee) if callee != start else body
        out.add(callee)
        marks |= set(re.findall(r"__atomic_store_n\(\s*&(\w+)\s*,\s*[1-9]", code)) | set(re.findall(r"\b(s[A-Z]\w*)\s*=\s*1\s*;", code))
    for n, c in fn.items():
        if any(re.search(r"\b%s\b(?!\s*=[^=])" % m, c) for m in marks):
            out.add(n)
    return out


def check(files, holds, leave):
    """files: name -> text"""
    bad = []
    rows, braces = table(bare(holds), "kHolds", ROW)
    if len(rows) < 15 or len(rows) != braces:
        return ["%s: %d of %d rows read: this lint's ROW no longer fits the table" % (HOLDS, len(rows), braces)]
    left, braces = table(bare(leave), "kModes", LEAVE)
    if len(left) < 8 or len(left) != braces:
        return ["%s: %d of %d rows read: this lint's LEAVE no longer fits the table" % (LEAVES, len(left), braces)]
    leaves = functions(bare(leave))
    known = {w[1] for w in WAYS.values()}
    for name, _, _, f in left:
        if f not in known:
            bad.append("%s: \"%s\" is left by %s, and no line of WAYS says so" % (LEAVES, name, f))
    for key, sources, _, _, gone in rows:
        code = "\n".join(bare(files[s]) for s in sources.split() if s in files)
        fn = functions(code)
        lent = [(what, x, back, away) for what, lend, back, away in LENT for x in sorted(set(re.findall(lend, code)))]
        if key in LENDS_NOTHING:
            for what, x, _, _ in lent:
                bad.append("%s: lends %s %s, and LENDS_NOTHING says it doesn't" % (key, what, x))
        elif key not in WAYS:
            bad.append("%s: a mode with no line in WAYS: how does it end, and who gives back what it lent?" % key)
        else:
            end, start = WAYS[key]
            ends = {"its end (%s)" % end: {end} if end in fn else None}
            if start is not None:
                ends["its Leave (%s)" % start] = leaves_by(fn, leaves, start)
            if gone != "NULL":
                ends["its file's going (%s)" % gone] = {gone} if gone in fn else None
            for way, by in ends.items():
                if by is None:
                    bad.append("%s: %s isn't there" % (key, way))
            if not lent:
                bad.append("%s: nothing of LENT is lent: LENDS_NOTHING, with why" % key)
            for what, x, back, away in lent:
                direct = [n for n, c in fn.items() if re.search(back.replace("{}", re.escape(x)), c)]
                got = led_to(fn, direct)
                for way, by in ends.items():
                    if by is None or (way.startswith("its file") and not away):
                        continue
                    other = OTHER_GONE.get((key, x)) if way.startswith("its file") else OTHER_END.get((key, x))
                    if not (by if other is None else {other}) & got:
                        bad.append("%s: %s %s is lent, and %s leads to no giving back" % (key, what, x, way))
        if key not in NO_ASK and key not in ("room",) and "portModeStartRefusal" not in code and \
                not any(s in ALSO_ASKS for s in sources.split()):
            bad.append("%s: starts without asking portModeStartRefusal (NO_ASK, with who asks instead)" % key)
    keys = {r[0] for r in rows}
    bad += ["WAYS: %s has no row in %s" % (k, HOLDS) for k in WAYS if k not in keys]
    for s in ALSO_ASKS:
        if s not in files or "portModeStartRefusal" not in bare(files[s]):
            bad.append("%s: starts without asking portModeStartRefusal" % s)
    for name in sorted(files):
        text = files[name]
        if ("pouch" not in text and "gsw" not in text) or name in ("moderun_aurora.c",):
            continue
        code = bare(text)
        if "portWalkersKeep" in code and name != "walkers_pc.c":
            fn = functions(code)
            copy = led_to(fn, [n for n, c in fn.items() if COPIES.search(c)])
            for n, c in fn.items():
                first, keep, _ = c.partition("portWalkersKeep")
                if keep and (COPIES.search(first) or names(first) & copy):
                    bad.append("%s: %s copies the file's pouch or words before portWalkersKeep, which ends a trade of places: "
                               "keep who walks first" % (name, n))
        m = PUTS.search(code)
        if m and name not in NO_WALKERS and "portWalkersKeep" not in code:
            fn = functions(code)
            for take in [n for n, c in fn.items() if WORDS.search(c)]:
                by = {n: c.partition(take + "(")[0] for n, c in fn.items() if n != take and take in names(c)}
                for n, first in (by or {take: WORDS.split(fn[take])[0]}).items():
                    if "portCoopBatonEnd" not in first:
                        bad.append("%s: %s puts the file's words by with a trade of places still on, whose look is in them: "
                                   "portCoopBatonEnd first" % (name, n))
        if m and not KEEPS.search(code) and name not in NO_WALKERS:
            bad.append("%s:%d: a file's pouch or story is put back, and not who walks with Mario (port/walkers.h; or "
                       "NO_WALKERS, with why)" % (name, code.count("\n", 0, m.start()) + 1))
        if name in NO_WALKERS and not m:
            bad.append("NO_WALKERS: %s puts nothing back any more: take it out" % name)
    bad += ["NO_WALKERS: %s isn't there: take it out" % n for n in sorted(NO_WALKERS) if n not in files]
    return bad


def tree(root):
    files = {}
    for d in ("port/src/aurora", "port/src/common"):
        for x in os.listdir(os.path.join(root, d)):
            if x.endswith((".c", ".inc", ".h")):
                files[x] = read(os.path.join(root, d, x))
    return files, read(os.path.join(root, HOLDS)), read(os.path.join(root, LEAVES))


def self_test(root):
    files, holds, leave = tree(root)
    fails = []

    def swap(f, a, b, count=1):
        if a not in files[f]:
            fails.append("%s: \"%s\" isn't there to be taken out" % (f, a))
        return dict(files, **{f: files[f].replace(a, b, count)})

    def want(what, bad, text):
        if not any(text in b for b in bad):
            fails.append("%s: not found" % what)
    for what, got, text in (
            ("the Pit's floor left as it is", swap("pit_coop_aurora.c", "swByteSet(GSW_JON_FLOOR, 0);", ";", 1), "pit_coop: the Pit's floor"),
            ("a chapter's walkers never put back", swap("chapters_aurora.c", "portWalkersPut(&sWalkers", "(void)(&sWalkers"), "chapter: who walks"),
            ("a level's walkers", swap("levels_aurora.c", "portWalkersPut(&sWalkers", "(void)(&sWalkers"), "level: who walks"),
            ("a scene's walkers", swap("screening_pc.c", "portWalkersPut(&sSnap", "(void)(&sSnap"), "screening: who walks"),
            ("a scene's walkers not kept", dict(files, **{"screening_pc.c": files["screening_pc.c"].replace("portWalkers", "x")}),
             "screening_pc.c:"),
            ("a visit's words copied first", swap("special_places_pc.c", "    portWalkersKeep(&sSnap.walkers);",
                                                  "    memcpy(sSnap.words, &gp->gsw0, sizeof(sSnap.words));\n    portWalkersKeep(&sSnap.walkers);"),
             "special_places_pc.c: snapTake copies"),
            ("a chapter's kept first", swap("chapters_aurora.c", "    portWalkersKeep(&sWalkers);", "    keep(chapter);\n    portWalkersKeep(&sWalkers);"),
             "chapters_aurora.c: startNow copies"),
            ("a lend's copy first", swap("members_pc.c", "        portWalkersKeep(&walkers);", "        lentCopy(l, 0);\n        portWalkersKeep(&walkers);"),
             "members_pc.c: portMembersLend copies"),
            ("a fight's words with a trade on", swap("versus_aurora.c", 'portCoopBatonEnd("versus", 1);', ";"),
             "versus_aurora.c: frameHook puts"),
            ("a return by another name", swap("versus_aurora.c", 'portMembersReturn("versus")', 'portMembersReturn("verse")'), "versus: the pouch"),
            ("the Leave's mark read by nobody", swap("dojo_aurora.c", "&sStopAsked, 1, __ATOMIC_SEQ_CST);\n}", "&sStopOther, 1, 0);\n}"),
             "dojo: the pouch"),
            ("the file's going without the pouch", dict(files, **{"raid_aurora.c": re.sub(
                r"(void portRaidFileGone\(void\) \{\n).*?^\}", r"\1}", files["raid_aurora.c"], flags=re.S | re.M)}), "raid: the pouch"),
            ("a difficulty kept", swap("modes_aurora.c", "portDifficultyOverride(0, 0);", ";"), "boss_modes: a difficulty"),
            ("the curtain call that doesn't ask", dict(files, **{"curtain_call_aurora.c": files["curtain_call_aurora.c"].replace(
                "portModeStartRefusal", "x")}), "curtain_call_aurora.c"),
            ("a mode that doesn't ask", dict(files, **{"puzzles_aurora.c": files["puzzles_aurora.c"].replace(
                "portModeStartRefusal", "x")}), "puzzle: starts"),
            ("a new file's pouch", dict(files, **{"new_mode_aurora.c": "void f(void) {\n    *pouchGetPtr() = sSavedPouch;\n}\n"}),
             "new_mode_aurora.c:2")):
        want(what, check(got, holds, leave), text)
    row = '    {"new", "new_mode_aurora.c", newLends, NULL, OUTSIDE, TURN, MODE_WHY, portNewFileGone},\n    {"title_modes"'
    want("a new mode without a line", check(dict(files, **{"new_mode_aurora.c": ""}), holds.replace('    {"title_modes"', row), leave),
         "new: a mode with no line in WAYS")
    want("a new Leave without a line", check(files, holds, leave.replace(
        '    {"Your levels"', '    {"New", "Leave it", newOn, portNewStop},\n    {"Your levels"')), "left by portNewStop")
    for f in fails:
        print("mode_way_back_lint: self-test FAILED: " + f)
    return fails


def main():
    args = [a for a in sys.argv[1:] if a != "--self-test"]
    root = args[0] if args else os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    bad = check(*tree(root))
    if not bad:
        bad = self_test(root)
    for b in bad:
        print(b)
    print("mode_way_back_lint: %s (%d modes that lend)" % ("%d problems" % len(bad) if bad else "OK", len(WAYS)))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
