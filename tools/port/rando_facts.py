#!/usr/bin/env python3
"""What the game's own scripts say about getting about, room by room, for the randomizer's checks (docs/TESTING.md).

For every room Mario plays, from its start script on (with tools/port/rando_proof's reader):

  ways:   every door of its BeroEntry tables, and every scene that changes the room
          {kind "door" or "scene", door, to, entrance, when, how, by, file, line}
  shuts:  every line that turns a door off or on, gives it another table, or switches a floor or wall
          {what "off", "on", "table" or "wall", name, when, by, file, line}
  unread: what this couldn't follow {why, by, file, line}: never left out, always listed

`when` is what has to hold on the way there from the start script, all of it, as [kind, ...]:
  ["story", op, value]   ["flag", number, 0 or 1]   ["item", id, 0 or 1]   ["partner", id, 0 or 1]
  ["entered", name, 0 or 1]   ["other", text, 0 or 1] (a question about something else: said, not judged)
A door of the start table has `when` []: what shuts it is in `shuts`. A line reached by several paths is listed once
for each different `when`. `by` is the scripts from the start script to it.

    python tools/port/rando_facts.py OUT.json [--version us]     # writes it (never commit it: it is the disc's)
    python tools/port/rando_facts.py --count                     # what is read and what isn't"""
import collections
import glob
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "rando_proof"))
from scripts import Game, load_file  # noqa: E402

NOT_PLAYED = ("aaa", "dmo", "end", "kpa", "tst", "yuu", "jon", "sys", "dig", "sek")
# read by hand, since the reader can't: (file, what) -> what it does to the ways
JUDGED = {
    ("src/event/evt_memcard.c", "evt_memcard_save"): "saves the file and asks to go on or not; it changes no room (no map change in the file)",
    ("src/event/evt_bero.c", "goes to a room not known: LW(13)"): "the shared pipe runner, called for gor_03's pipe to the minigames: its room is "
                                                                    "the door's own (gor_03 A_dokan_02, in `ways`)",
}
PATHS = 24  # different `when`s kept for one script; past it the rest is listed as unread
FLIP = {"EQUAL": "NOT_EQUAL", "NOT_EQUAL": "EQUAL", "LESS": "GREATER_OR_EQUAL", "GREATER_OR_EQUAL": "LESS",
        "GREATER": "LESS_OR_EQUAL", "LESS_OR_EQUAL": "GREATER"}
SETS = {"SET_VALUE", "SET_RAW_VALUE", "SET_FLOAT_VALUE", "ADD", "SUBTRACT", "MULTIPLY", "DIVIDE", "MODULO"}
LW0 = str(["LW", 0])
STARTS = re.compile(r"\bevtEntry\w*\(\s*(?:\([^()]*\)\s*)?&?(\w+)")


def show(a):
    if isinstance(a, list) and len(a) == 2:
        return str(a[1]) if a[0] in ("S", "P", "F", "?") else "%s(%s)" % (a[0], show(a[1]))
    return str(a)


def port_scripts(game):
    """the port's own scripts too (the reader takes only the files the open world changes rooms with)"""
    have = {f.path for f in game.shared}
    root = os.path.dirname(os.path.dirname(HERE))
    for p in sorted(glob.glob(root + "/port/src/**/*.c", recursive=True)):
        if os.path.relpath(p, root).replace("\\", "/") in have:
            continue
        with open(p, encoding="utf-8", errors="replace") as fh:
            if "EVT_BEGIN(" not in fh.read():
                continue
        f = load_file(p, game.consts, game.pre)
        game.shared.append(f)
        game.add(f, game.names)
    return game


class Walk:
    def __init__(self, game, room):
        self.g, self.room = game, room
        self.ways, self.shuts, self.unread = [], [], []
        self.once = set()
        self.offered = []  # door tables put into LW(0), until one is put in place
        self.paths = collections.defaultdict(set)

    def add(self, out, row):
        k = (id(out), json.dumps(row, sort_keys=True, ensure_ascii=False))
        if k not in self.once:
            self.once.add(k)
            out.append(row)

    def miss(self, f, line, why, names):
        if why in ("script evt_memcard_save not found", "script SAVE_EVT not found") or (f.path, why) in JUDGED:
            return
        self.add(self.unread, {"why": why, "file": f.path, "line": line, "by": names})

    def literal(self, op, a, b, know, yes):
        op = op.replace("INT_", "")
        if isinstance(a, list) and a[0] == "LW" and str(a) in know:
            a = know[str(a)]
        if a == ["GSW", 0] and isinstance(b, int) and op in FLIP:
            return ["story", op if yes else FLIP[op], b]
        if isinstance(a, list) and a[0] == "GSWF" and isinstance(a[1], int) and isinstance(b, int) and op in ("EQUAL", "NOT_EQUAL"):
            return ["flag", a[1], int(((b != 0) == (op == "EQUAL")) == yes)]
        if isinstance(a, tuple) and a[0] in ("item", "partner") and b in (0, 1) and op in FLIP:
            has = {"EQUAL": b == 1, "NOT_EQUAL": b == 0, "GREATER_OR_EQUAL": True, "GREATER": True,
                   "LESS": False, "LESS_OR_EQUAL": False}[op]
            return [a[0], a[1], int(has == yes)]
        if isinstance(a, tuple) and a[0] == "entered" and isinstance(b, list) and b[0] == "S" and op in ("STR_EQUAL", "STR_NOT_EQUAL"):
            return ["entered", b[1], int((op == "STR_EQUAL") == yes)]
        return ["other", "%s %s %s" % (show(a), op, show(b)), int(yes)]

    def script(self, f, name, when, by):
        r = self.g.find(0, f, name)
        if r is None:
            return False
        f, body = r
        if (f.path, name) in by:
            return True
        k = json.dumps(when, ensure_ascii=False)
        seen = self.paths[(f.path, name)]
        if k in seen or "[]" in seen:  # (reached with no condition at all: every other path is inside that one)
            return True
        if len(seen) >= PATHS:
            self.miss(f, body[0][1] if body else 0, "more than %d ways to run %s" % (PATHS, name), [])
            return True
        seen.add(k)
        self.block(f, body, when, by + ((f.path, name),), {})
        return True

    def follow(self, f, a, when, by, tables=()):
        """a script, or a table with scripts in it, given to a call"""
        if not isinstance(a, list):
            return
        if len(a) == 2 and a[0] == "P" and isinstance(a[1], str):
            if self.script(f, a[1], when, by):
                return
            t = self.g.find(1, f, a[1])
            if t and a[1] not in tables and "BeroEntry" not in str(t[1][0]):  # (doors: when they are put in place)
                self.follow(t[0], t[1][1], when, by, tables + (a[1],))
            return
        for x in a:
            self.follow(f, x, when, by, tables)

    def is_doors(self, f, ref):
        t = self.g.find(1, f, ref[1]) if isinstance(ref, list) and len(ref) == 2 and ref[0] == "P" else None
        return t is not None and "BeroEntry" in str(t[1][0])

    def doors(self, f, ref, when, by, line, how):
        names = [x[1] for x in by]
        t = self.g.find(1, f, ref[1]) if isinstance(ref, list) and ref[0] == "P" else None
        if t is None or not isinstance(t[1][1], list):
            self.miss(f, line, "a door table not known: %s" % show(ref), names)
            return
        rows = t[1][1]
        for r in rows if rows and isinstance(rows[0], list) and rows[0] and isinstance(rows[0][0], list) else [rows]:
            if not (isinstance(r, list) and r and isinstance(r[0], list) and r[0] and r[0][0] == "S"):
                continue
            to = [x[1] if isinstance(x, list) and x[0] == "S" else "" for x in r[11:13]]  # (no room's name: this one)
            if len(to) < 2:
                self.miss(f, line, "a door's line not known", names)
            else:
                self.add(self.ways, {"kind": "door", "door": r[0][1], "to": to[0] or self.room[:6], "entrance": to[1],
                                     "when": when, "how": how, "by": names, "file": t[0].path, "line": line})
            for x in r:
                if isinstance(x, list) and len(x) == 2 and x[0] == "P":
                    self.script(t[0], x[1], when, by)

    def block(self, f, b, when, by, know):
        names = [x[1] for x in by]
        for s in b:
            op, line = s[0], s[1]
            if op == "IF":
                yes, no = (self.literal(s[2], s[3], s[4], know, v) for v in (True, False))
                self.block(f, s[5], when + [yes], by, dict(know))
                self.block(f, s[6], when + [no], by, dict(know))
                if s[5] and s[5][-1][0] == "RETURN":  # (that branch ends the script: what follows is the other's)
                    when = when + [no]
                elif s[6] and s[6][-1][0] == "RETURN":
                    when = when + [yes]
                self.forget(s[5], know)
                self.forget(s[6], know)
            elif op == "SWITCH":
                before, one_of = [], []
                for kind, args, body in s[3]:
                    if kind in ("OR_EQUAL", "AND_EQUAL"):
                        one_of.append(show(args[0]))
                        if body:
                            self.block(f, body, when + before + [["other", "%s is one of %s" % (show(s[2]), ", ".join(one_of)), 1]], by, dict(know))
                            one_of = []
                        continue
                    if kind == "DEFAULT":
                        self.block(f, body, when + before, by, dict(know))
                        continue
                    if kind == "BETWEEN":
                        at = [self.literal(o, s[2], x, know, True) for o, x in zip(("GREATER_OR_EQUAL", "LESS_OR_EQUAL"), args)]
                        self.block(f, body, when + before + at, by, dict(know))
                        continue
                    self.block(f, body, when + before + [self.literal(kind, s[2], args[0] if args else 0, know, True)], by, dict(know))
                    before = before + [self.literal(kind, s[2], args[0] if args else 0, know, False)]
                for c in s[3]:
                    self.forget(c[2], know)
            elif op == "LOOP":
                self.block(f, s[3], when, by, know)
            elif op == "INLINE":
                self.block(f, s[2], when, by, dict(know))
            elif op in ("CALL_CHILD", "SPAWN_EVENT", "SPAWN_EVENT_GET_ID", "RESTART_EVENT"):
                n = s[2]
                if isinstance(n, list) and n[0] == "LW" and isinstance(know.get(str(n)), list):
                    n = know[str(n)]
                if isinstance(n, list) and n[0] == "LW":
                    pass  # (one handed over by its name: followed where the name stands, in `follow`)
                elif not (isinstance(n, list) and n[0] == "P"):
                    self.miss(f, line, "runs a script not known: %s" % show(s[2]), names)
                elif n[1] in ("bero_case_switch_off", "bero_case_switch_on"):
                    if LW0 not in know:
                        self.miss(f, line, "a door switched that isn't known", names)
                    self.add(self.shuts, {"what": n[1][17:], "name": show(know.get(LW0)), "when": when, "by": names,
                                          "file": f.path, "line": line})
                elif n[1] not in ("evt_bero_info_run", "bero_case_entry") and not self.script(f, n[1], when, by):
                    self.miss(f, line, "script %s not found" % n[1], names)
                know.pop(LW0, None)
            elif op in SETS and len(s) > 2:
                if op == "SET_VALUE" and len(s) > 3 and isinstance(s[2], list) and s[2][0] == "LW":
                    know[str(s[2])] = s[3]
                    self.follow(f, s[3], when, by)
                    if s[2][1] == 0 and self.is_doors(f, s[3]):
                        self.offered.append((f, s[3], when, by))
                else:
                    know.pop(str(s[2]), None)
            elif op == "CALL":
                self.call(f, s, when, by, names, know, line)

    @staticmethod
    def forget(b, know):
        def deep(x):
            if isinstance(x, list):
                if len(x) == 2 and x[0] == "LW":
                    know.pop(str(x), None)
                for y in x:
                    deep(y)
        deep(b)

    def call(self, f, s, when, by, names, know, line):
        if not (isinstance(s[2], list) and s[2][0] == "P"):
            self.miss(f, line, "calls a function not known", names)
            return
        n, a = s[2][1], s[3:]

        def value(x):
            return know.get(str(x), x) if isinstance(x, list) and x[0] == "LW" else x
        where = {"when": when, "by": names, "file": f.path, "line": line}
        if n in ("evt_bero_mapchange", "evt_seq_set_seq"):
            if n == "evt_seq_set_seq":
                if a and a[0] != self.g.consts.get("SEQ_MAP_CHANGE"):
                    return
                a = a[1:]
            to, at = value(a[0]) if a else None, value(a[1]) if len(a) > 1 else 0
            if not (isinstance(to, list) and to[0] == "S"):
                self.miss(f, line, "goes to a room not known: %s" % show(to), names)
                return
            self.add(self.ways, dict(where, kind="scene", door="", to=to[1], how="",
                                     entrance=at[1] if isinstance(at, list) and at[0] == "S" else ""))
        elif n == "evt_bero_get_info":
            if LW0 in know or not self.offered:
                self.doors(f, know.get(LW0), when, by, line, "start")
            else:  # (a table chosen under a question: each with the conditions it is chosen by)
                for f2, ref, at, by2 in self.offered:
                    self.doors(f2, ref, at, by2, line, "start")
            self.offered = []
        elif n == "evt_bero_overwrite":
            self.doors(f, value(a[1]), when, by, line, "instead of %s" % show(value(a[0])))
            self.add(self.shuts, dict(where, what="table", name=show(value(a[0]))))
        elif n in ("evt_hitobj_onoff", "evt_hitobj_attr_onoff"):
            who = [x[1] for x in map(value, a) if isinstance(x, list) and x[0] == "S"]
            self.add(self.shuts, dict(where, what="wall", name=who[0] if who else show(a[0]), call=n,
                                      on=a[-1] if n == "evt_hitobj_onoff" else a[1]))
        else:
            self.follow(f, a, when, by)
            c = self.g.find(2, f, n)  # (a script its C function starts)
            for x in STARTS.findall(c[1][1]) if c else ():
                self.script(c[0], x, when, by)
        if n == "evt_pouch_check_item" and isinstance(a[0], int):
            know[str(a[1])] = ("item", a[0])
        elif n == "evt_mario_chk_join_party" and isinstance(a[0], int):
            know[str(a[1])] = ("partner", a[0])
        elif n == "evt_bero_get_entername":
            know[str(a[0])] = ("entered",)
        else:
            for x in a:
                if isinstance(x, list) and x[0] == "LW":
                    know.pop(str(x), None)


def block_end(t, at):
    """where the block that opens at t[at] ('{') ends"""
    depth = 0
    for k in range(at, len(t)):
        depth += {"{": 1, "}": -1}.get(t[k], 0)
        if depth == 0:
            return k
    return len(t)


def inits_of(game):
    """{room: [(file, start script, conditions)]}: an area may register other start scripts later in the story (the train)"""
    out = collections.defaultdict(list)
    for area, files in game.areas.items():
        for f in files:
            for _, body in f.funcs.values():
                if "relSetEvtAddr" not in body:
                    continue
                spans = []  # (from, to, condition)
                for m in re.finditer(r"\bif\s*\((?:\s*\(portOpenOn\(\) \? portOpenChapterStory\(\d\) :)?\s*swByteGet\(\s*(?:GSW_STORY_PROGRESS|0)\s*\)\s*\)?\s*<\s*(\w+)\s*\)\s*\{", body):
                    step = int(m.group(1)) if m.group(1).isdigit() else game.consts[m.group(1)]
                    end = block_end(body, m.end() - 1)
                    spans.append((m.end(), end, ["story", "LESS", step]))
                    other = re.match(r"\}\s*else\s*\{", body[end:])
                    if other:
                        at = end + other.end() - 1
                        spans.append((at, block_end(body, at), ["story", "GREATER_OR_EQUAL", step]))
                for m in re.finditer(r'relSetEvtAddr\(\s*"(\w+)"\s*,\s*\(?[^;,]*?(\w+)\s*\)', body):
                    r = game.find(0, f, m.group(2))
                    if r:
                        row = (r[0], m.group(2), [c for a, b, c in spans if a <= m.start() < b])
                        if row not in out[m.group(1)]:
                            out[m.group(1)].append(row)
    for room, rows in out.items():
        assert len(rows) == 1 or all(when for _, _, when in rows), "%s has two start scripts, and nothing says when" % room
    return out


def facts(game):
    out = {}
    inits = inits_of(game)
    for room in sorted(game.inits):
        if room[:3] in NOT_PLAYED:
            continue
        w = Walk(game, room)
        for f, name, when in inits[room]:
            w.script(f, name, when if len(inits[room]) > 1 else [], ())
        out[room] = {"ways": w.ways, "shuts": w.shuts, "unread": w.unread}
    return out


def main(argv):
    version = argv[argv.index("--version") + 1] if "--version" in argv else "us"
    out = facts(port_scripts(Game(version)))
    why = collections.Counter(u["why"].split(":")[0].split(" to run ")[0] for r in out.values() for u in r["unread"])
    kinds = collections.Counter(w["kind"] for r in out.values() for w in r["ways"])
    print("%d rooms: %d doors, %d scenes that change the room, %d lines that shut or open something; %d rooms with nothing unread" % (
        len(out), kinds["door"], kinds["scene"], sum(len(r["shuts"]) for r in out.values()),
        sum(not r["unread"] for r in out.values())))
    for k, n in why.most_common(20):
        print("  unread %5d  %s" % (n, k))
    if argv and not argv[0].startswith("-"):
        with open(argv[0], "w", encoding="utf-8", newline="\n") as fh:
            json.dump(out, fh, ensure_ascii=False, indent=0)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
