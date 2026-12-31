#!/usr/bin/env python3
"""How each saved value is shared online when each plays in their own game: the table (port/include/port/online_share.h)
checked against the game's scripts, and its page (docs/ONLINE_SHARING.md).

  online_share.py            write the page
  online_share.py --check    exit 1 when a saved word or flag has no row, a flag the game clears again has none, a
                             script uses values together that nobody has judged (tests/port/online_share_pairs.txt),
                             a place's item isn't counted, or the page is old (local CI's audits; about 40 s)
  online_share.py --pairs    print the pairs not judged yet, as lines for that file

The scripts are read by rando_proof/scripts.py, from the decomp's sources."""
import os
import re
import sys

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "tools", "port", "rando_proof"))
sys.setrecursionlimit(20000)
HEADER = "port/include/port/online_share.h"
PAGE = "docs/ONLINE_SHARING.md"
PAIRS = "tests/port/online_share_pairs.txt"
STORY = 0


def read(p):
    with open(os.path.join(ROOT, p), encoding="utf-8", errors="replace") as f:
        return f.read()


def save_words():
    t = read("port/include/port/save_words.h")
    return [(k, n, int(a), int(b), w) for k, n, a, b, w in
            re.findall(r'X\((GSWF?|LSWF?), (\w+), (\d+), (\d+), "((?:[^"\\]|\\.)*)"\)', t)]


def table():
    """{"GSW": [(first, last, chapter, rule, what)], "GSWF": ...} from the header"""
    t = read(HEADER)
    num = {}
    for k, n, a, b, _ in save_words():
        num["PORT_%s_%s_FIRST" % (k, n)], num["PORT_%s_%s_LAST" % (k, n)] = a, b
    t = re.sub(r"SHARE_(GSWF?)_OF\((\w+)\)", r"PORT_\1_\2_FIRST, PORT_\1_\2_LAST", t)
    out = {}
    for kind in ("GSW", "GSWF"):
        i = t.index("#define PORT_SHARE_%s(X)" % kind)
        body = []
        for line in t[i:].split("\n")[1:]:
            body.append(line)
            if not line.rstrip().endswith("\\"):
                break
        rows = []
        for a, b, c, r, w in re.findall(r'X\(([^,]+), ([^,]+), (\d+), (\w+), "((?:[^"\\]|\\.)*)"\)', "\n".join(body)):
            v = [eval(re.sub(r"PORT_\w+", lambda m: str(num[m.group(0)]), x), {"__builtins__": {}}) for x in (a, b)]
            rows.append((v[0], v[1], int(c), r, w))
        out[kind] = rows
    return out


def names():
    """the game's names: (kind, number) -> name"""
    out = {}
    for m in re.finditer(r"^\s*(GSWF?)_(\w+)\s*=\s*(\d+)", read("include/evt/evt_story.h"), re.M):
        out.setdefault((m.group(1), int(m.group(3))), m.group(1) + "_" + m.group(2))
    return out


class Table:
    def __init__(self):
        self.rows = table()
        self.of = {"GSW": {}, "GSWF": {}}
        self.bad = []
        for kind, rows in self.rows.items():
            last = 0
            for r in rows:
                if r[0] <= last or r[1] < r[0]:
                    self.bad.append("%s: the row from %d isn't in order" % (HEADER, r[0]))
                if kind == "GSW" and r[0] != last + 1:
                    self.bad.append("%s: GSW %d to %d have no row" % (HEADER, last + 1, r[0] - 1))
                if r[3] in ("NUM", "NUMB") and (r[1] - r[0]) % 2 != 1 or r[3] == "CLOCK" and r[1] - r[0] != 7:
                    self.bad.append("%s: %d to %d isn't the size of %s" % (HEADER, r[0], r[1], r[3]))
                last = r[1]
                for i in range(r[0], r[1] + 1):
                    self.of[kind][i] = r
            if kind == "GSW" and last != 2047:
                self.bad.append("%s: the last GSW row ends at %d" % (HEADER, last))

    def rule(self, kind, i):
        """(rule, chapter) of a value"""
        if kind == "GSW" and i == 0:
            return ("the story", 0)
        r = self.of[kind].get(i)
        return (r[3], r[2]) if r else ("UNION", 0) if kind == "GSWF" else ("none", 0)


def check_words(t):
    bad = list(t.bad)
    for k, n, a, b, _ in save_words():
        if k not in ("GSW", "GSWF"):
            continue
        for i in range(a, b + 1):
            r = t.of[k].get(i)
            if r is None or r[3] == "FREE":
                bad.append("%s %s (%d, save_words.h) has no row in %s: how do two players' files share it?"
                           % (k, n, i, HEADER))
                break
    for (k, i), n in names().items():
        if k == "GSW" and i > 0 and t.of[k].get(i, (0, 0, 0, "FREE"))[3] == "FREE":
            bad.append("%s (%d) has no row in %s" % (n, i, HEADER))
    return bad


# ---- the scripts ----

def vars_in(x, out):
    """the saved values in an argument or expression"""
    if isinstance(x, list):
        if len(x) == 2 and x[0] in ("GSW", "GSWF") and isinstance(x[1], int):
            out.add((x[0], x[1]))
            return
        for y in x:
            vars_in(y, out)


WRITES = ("SET_VALUE", "SET_RAW_VALUE", "ADD", "SUBTRACT", "MULTIPLY", "DIVIDE", "MODULO", "AND", "OR")


def walk(b):
    for s in b:
        if isinstance(s, list):
            if s and isinstance(s[0], str) and len(s) > 1 and isinstance(s[1], int):
                yield s
            for x in s:
                if isinstance(x, list):
                    yield from walk([x] if x and isinstance(x[0], str) else x)


def scripts_of(g):
    for files in list(g.areas.values()) + [g.shared]:
        for f in files:
            for name, tree in f.scripts.items():
                yield f, name, tree


def facts(tree):
    """what one script reads, writes, clears, counts up, and the key items it takes"""
    r = {"use": set(), "write": set(), "clear": set(), "add": set(), "take": False, "lock": []}
    for s in walk(tree):
        op = s[0]
        vars_in(s[2:], r["use"]) if op not in ("IF", "SWITCH", "LOOP", "INLINE") else vars_in(s[2:4], r["use"])
        if op in WRITES and len(s) > 3 and isinstance(s[2], list) and s[2][0] in ("GSW", "GSWF"):
            v = (s[2][0], s[2][1])
            if not isinstance(v[1], int):
                continue
            r["write"].add(v)
            if s[2][0] == "GSWF" and s[3] == 0:
                r["clear"].add(v)
            if op in ("ADD", "SUBTRACT"):
                r["add"].add(v)
        if op == "CALL" and len(s) > 2 and s[2] == ["P", "evt_pouch_remove_item"]:
            r["take"] = True
        if op == "CALL" and len(s) > 11 and s[2] == ["P", "evt_mobj_lock"]:
            r["lock"].append((s[4], s[11]))
    return r


# cleared only by a self-test, or to undo what the same function set
CLEARS_JUDGED = {1494}

C_CLEAR = re.compile(r"swClear\(\s*(?:\w+->\w+ \+ |i \+ |\w+ \+ )?(GSWF_\w+)")


def check_clears(t, g):
    """a flag cleared again needs a row: "either has it" would bring it back at a join"""
    bad, num = [], {n: i for (k, i), n in names().items() if k == "GSWF"}
    seen = {}
    for f, name, tree in scripts_of(g):
        for v in facts(tree)["clear"]:
            seen.setdefault(v[1], "%s %s" % (f.path, name))
    for top in ("rels", "src", "port/src"):
        for d, _, files in os.walk(os.path.join(ROOT, top)):
            for fn in files:
                p = os.path.relpath(os.path.join(d, fn), ROOT).replace("\\", "/")
                if fn.endswith((".c", ".inc")) and p != "src/event.c":  # (event.c: the debug menu's jumps)
                    for n in C_CLEAR.findall(read(p)):
                        if n in num:
                            seen.setdefault(num[n], p)
    back = {i: n for n, i in num.items()}
    for i, where in sorted(seen.items()):
        if i not in t.of["GSWF"] and i not in CLEARS_JUDGED:
            bad.append("%s (%d) is cleared again (%s): it needs a row in %s" % (back.get(i, "GSWF"), i, where, HEADER))
    return bad


def label(v, nm):
    return "the story" if v == ("GSW", 0) else nm.get(v, "%s(%d)" % v)


def pairs(t, g):
    """the scripts that write values whose join rules differ, count a saved word up, or take a key item with nothing
    saved about it: {"file script": why}. A flag set and the story written are left out: both only ever go up."""
    out, nm = {}, names()
    plain = {("UNION", 0), ("the story", 0)}
    for f, name, tree in scripts_of(g):
        r = facts(tree)
        why = []
        rules = {}
        for v in r["write"]:
            rules.setdefault(t.rule(*v), set()).add(v)
        if len(rules) > 1 and not set(rules) <= plain:
            why.append("writes " + " + ".join(
                "%s (%s)" % (", ".join(sorted(label(v, nm) for v in vs)), k[0] + (" %d" % k[1] if k[1] else ""))
                for k, vs in sorted(rules.items())))
        for v in sorted(r["add"]):
            why.append("counts %s (%s)" % (label(v, nm), t.rule(*v)[0]))
        if r["take"] and not r["write"]:
            why.append("takes an item, nothing saved")
        for item, flag in r["lock"]:
            gates = sorted(label(v, nm) for v in r["use"] if v == ("GSW", 0))
            why.append("a lock: %s%s" % (label(tuple(flag), nm) if isinstance(flag, list) else "no flag of its own",
                                         ", the story read" if gates else ""))
        if why:
            key = "%s %s" % (f.path, name)
            out[key] = "; ".join(why)
    return out


def judged():
    out = {}
    for line in read(PAIRS).split("\n") if os.path.exists(os.path.join(ROOT, PAIRS)) else []:
        if line.strip() and not line.startswith("#"):
            a = [x.strip() for x in line.split("|")]
            out[a[0]] = (a[1], a[2] if len(a) > 2 else "")
    return out


PLACE_CALLS = {"evt_item_entry": (4, 9), "evt_mobj_badgeblk": (7, 9), "evt_mobj_itembox": (7, 10),
               "evt_mobj_powerupblk": (None, 8)}


# places the list leaves out, and why the higher count of the two files is right for them
PLACES_JUDGED = {
    1201: "Trouble 16's badge, left with the Trouble Center's people: one of its kind",
    1360: "a Mushroom", 1361: "a Mushroom",
    4178: "the Card Key's chest: its key has a place of its own, one of its kind",
    4179: "the Card Key's chest: its key has a place of its own, one of its kind",
    5405: "a Trouble's working flag", 5406: "a Trouble's working flag", 5407: "a Trouble's working flag",
}


def check_places(g):
    """a place whose flag is shared and whose Shine Sprite, Star Piece, badge or key isn't in the places' list
    (ttyd_ap_data.h) would be lost at a join: its flag crosses, what lay there isn't counted"""
    known = {int(x) for x in re.findall(r'^\s*\{\d+, "[^"]*", 1, (\d+), 1, ', read("port/archipelago/ttyd_ap_data.h"), re.M)}
    known |= {int(x) for x in re.findall(r"^\s*\{\d+, (\d+)\}, //", read("port/archipelago/place_items.cpp"), re.M)}
    known |= set(PLACES_JUDGED)
    items = item_numbers()
    bad, nm = {}, names()
    for f, name, tree in scripts_of(g):
        for s in walk(tree):
            if s[0] == "CALL" and len(s) > 2 and isinstance(s[2], list) and s[2][0] == "P" and s[2][1] in PLACE_CALLS:
                it, _ = PLACE_CALLS[s[2][1]]
                item = items["ITEM_SHINE_SPRITE"] if it is None else s[it] if it < len(s) else None
                flags = [x[1] for x in s[4:] if isinstance(x, list) and len(x) == 2 and x[0] == "GSWF"
                         and isinstance(x[1], int)]
                if isinstance(item, int) and flags and flags[0] not in known and kept(item, items):
                    bad[flags[0]] = "%s (%d), %s %s: item %d isn't in the places' list" % (
                        nm.get(("GSWF", flags[0]), "GSWF"), flags[0], f.path, name, item)
    return [bad[k] for k in sorted(bad)]


def item_numbers():
    t = read("include/mario/mario_pouch.h")
    return {n: int(v, 16) for n, v in re.findall(r"\b(ITEM_\w+),?\s*//\s*(0x[0-9A-F]+)", t)}


def kept(i, items):
    return i < items["ITEM_COIN"] or i == items["ITEM_STAR_PIECE"] or i >= items["ITEM_POWER_JUMP"]


# ---- the page ----

# what the online code shares beside the words and flags: every field of Progress and Stats (statesync_pc.c)
FIELDS = {
    "gswf": None, "gsw": None,
    "gsw0": ("The story", "goes up as it is written", "the further of the two", "the game's own; each chapter's story has its row below"),
    "area": ("The area", "-", "-", "-"),
    "lswf": ("The area's flags", "as they are now, to players in the same area; for a while kept for the others",
             "either has it, in the same area only", "-"),
    "lsw": ("The area's words", "as they are now, to players in the same area; for a while kept for the others",
            "the higher, in the same area only", "-"),
    "count": ("Key items, badges, items carried and stored", "+1 or -1 of each. One place emptied by two players at once "
              "gives one (the host takes the second back)",
              "counted from the places either has emptied: what lay there, and each file's own difference from its places "
              "(sold, used, bought). Items that are used up only when neither has used any found. Never fewer than either had",
              "the places' items are the seed's; both games must have the same list"),
    "coins": ("Coins", "the difference, then the host's count to every guest", "the more of the two", "-"),
    "starPieces": ("Star Pieces", "the difference, then the host's count to every guest",
                   "counted from the places, as badges", "the seed's places"),
    "shines": ("Shine Sprites", "the difference, then the host's count to every guest",
               "counted from the places, less 3 for each rank either has taken (both get the ranks)", "the seed's places"),
    "stats": None,
    "level": ("Mario's level", "the higher level, with its HP, FP, BP and Star Points", "the same", "-"),
    "baseMaxHP": "level", "baseMaxFP": "level", "maximumBP": "level", "starPoints": "level",
    "maximumSP": ("Star Power", "the higher", "the higher", "100 for each star both have together, in any order"),
    "starPowers": ("Crystal Stars", "either has it", "either has it", "-"),
    "rank": ("Mario's title, boots and hammer", "the higher", "the higher", "-"), "jump": "rank", "hammer": "rank",
    "partyFlags": ("Partners", "joined, left or away as in the game where it happened", "joined in either: in both", "-"),
    "partyHPLevel": ("Partners' ranks", "the higher", "the higher", "-"),
    "partyAttack": "partyHPLevel", "partyTech": "partyHPLevel", "partyBaseMaxHP": "partyHPLevel",
}

JOIN = {
    "HIGH": "the higher", "NUM": "the higher (two bytes)", "NUMB": "the higher (two bytes)", "BITS": "both files' bits",
    "UNION": "either has it", "STORY": "as the player further in {c} has it", "SET": "whole from one player",
    "CLOCK": "each keeps its own; only the other has one: made here too, as long ago on this file's clock", "COUNT": "worked out from its flags",
    "TRACK": "each chapter the further of the two", "AWAY": "both files', but for partners in the party",
    "OWN": "stays each player's own", "FILE": "stays the file's own", "MARK": "stays the file's own, never sent",
}
LIVE = {"OWN": "never crosses", "FILE": "never crosses", "MARK": "never crosses",
        "COUNT": "worked out again by each game", "TRACK": "only ever up",
        "CLOCK": "made in one: made in the other too, now on its own clock"}


def check_fields():
    t = read("port/src/common/statesync_pc.c")
    bad = []
    for name in ("Stats", "Progress"):
        body = re.search(r"typedef struct %s \{(.*?)\} %s;" % (name, name), t, re.S).group(1)
        for decl in body.split(";"):
            for part in decl.split(","):
                m = re.search(r"(\w+)\s*(?:\[[^]]*\])*\s*$", part.strip())
                if m and m.group(1) not in FIELDS:
                    bad.append("statesync_pc.c's %s has a field nobody has judged: %s (FIELDS in online_share.py)"
                               % (name, m.group(1)))
    return bad


def page(t):
    o = ["# What two files share online", "",
         "Made by `tools/port/online_share.py` from `port/include/port/online_share.h`; don't edit it here.", "",
         "**Playing together** there is one file, the host's: every value is the host's, at once, after a drop and for the",
         "player who hosts on. The table is for **each in their own game**. There, for every line:", "",
         "- *After a drop* the changes made meanwhile are sent, then the two files are joined again by the join's rule.",
         "- *When the host goes* each player's file holds everything shared so far; the next host joins with each by the same rule.",
         "- *With a randomizer seed* both files must be of one seed and one set of rules. An Archipelago file is refused.",
         "- *A 0.7.0 game* can't join: it is told to update.", "",
         "| Value | Live | At a join | With a seed |", "|---|---|---|---|"]
    for k, v in FIELDS.items():
        if isinstance(v, tuple) and k != "area":
            o.append("| %s | %s | %s | %s |" % v)
    seeds = {"TRACK": "only there", "AWAY": "only there"}
    for kind, head in (("GSW", "Words"), ("GSWF", "Flags")):
        o += ["", "## " + head, ""]
        if kind == "GSWF":
            o += ["A flag with no line here is shared as it is made and, at a join, set if either file has it. Places taken are",
                  "such flags. Every flag the game clears again has a line.", ""]
        o += ["| %s | What | Live | At a join | With a seed |" % kind, "|---|---|---|---|---|"]
        for a, b, c, r, w in t.rows[kind]:
            if r == "FREE":
                continue
            where = "chapter %d" % c if c else "the story"
            o.append("| %s | %s | %s | %s | %s |" % (
                a if a == b else "%d-%d" % (a, b), w, LIVE.get(r, "as it is now"), JOIN[r].format(c=where),
                seeds.get(r, "by that chapter's own story" if r == "STORY" and c else "the same")))
    j = judged()
    o += ["", "## Scripts that use values with different rules", "",
          "Each is judged in `%s` (%d). The ones that were wrong in 0.7.0:" % (PAIRS, len(j)), ""]
    o += ["- `%s`: %s" % (k, v[1][7:].strip()) for k, v in sorted(j.items()) if v[1].startswith("fixed:")]
    return "\n".join(o) + "\n"


def main():
    t = Table()
    if "--pairs" in sys.argv or "--check" in sys.argv:
        import scripts
        g = scripts.Game("us")
        now, have = pairs(t, g), judged()
        new = {k: v for k, v in now.items() if k not in have or have[k][0] != v}
        if "--pairs" in sys.argv:
            for k in sorted(new):
                print("%s | %s | " % (k, new[k]))
            return 0
        bad = check_words(t) + check_fields() + check_clears(t, g) + check_places(g)
        bad += ["not judged in %s: %s | %s" % (PAIRS, k, new[k]) for k in sorted(new)]
        bad += ["%s: %s has no verdict" % (PAIRS, k) for k, v in have.items() if not v[1]]
        bad += ["%s: %s is no longer there" % (PAIRS, k) for k in have if k not in now]
        if read(PAGE).replace("\r\n", "\n") != page(t):
            bad.append("%s is old: run tools/port/online_share.py" % PAGE)
        for b in bad:
            print("online_share:", b)
        if not bad:
            print("online_share: %d rows, %d scripts judged: fine" % (sum(len(r) for r in t.rows.values()), len(have)))
        return 1 if bad else 0
    bad = check_words(t) + check_fields()
    for b in bad:
        print("online_share:", b)
    with open(os.path.join(ROOT, PAGE), "w", encoding="utf-8", newline="\n") as f:
        f.write(page(t))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
