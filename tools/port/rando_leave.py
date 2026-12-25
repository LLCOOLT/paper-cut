#!/usr/bin/env python3
"""What the rooms' scripts shut again, and where that can hold Mario (the reading half of tools/port/rando_stuck.py).

Reads every room's scripts (rando_proof's reader) and lists each statement that shuts a door, sends it elsewhere, makes a
wall solid or takes a person or thing away, with every condition on the way to it. `closes`: those that hold LATE, that is
whose conditions become true again after having been false (story >= n, == n, a flag set): what can close behind him.
  python tools/port/rando_leave.py [--proof DIR] all|closes|doors ROOM..."""
import argparse
import json
import os
import re
import sys

OPS = {"EQUAL": "==", "NOT_EQUAL": "!=", "LESS": "<", "LESS_OR_EQUAL": "<=", "GREATER": ">", "GREATER_OR_EQUAL": ">=",
       "FLAG": "&", "BITS_SET": "&", "BITS_CLEAR": "!&", "NOT_FLAG": "!&", "STR_EQUAL": "is", "STR_NOT_EQUAL": "isn't"}
NOT = {"==": "!=", "!=": "==", "<": ">=", ">=": "<", ">": "<=", "<=": ">", "&": "!&", "!&": "&", "is": "isn't", "isn't": "is"}
SHUT = {"bero_case_switch_off": "door off", "bero_case_switch_on": "door on", "evt_bero_overwrite": "door elsewhere", "evt_npc_delete": "person gone",
        "evt_mobj_delete": "thing gone", "evt_item_delete": "item gone"}


def plain(op):
    return op.replace("INT_", "").replace("FLOAT_", "")


def show(x):
    if isinstance(x, list):
        if len(x) == 2 and x[0] in ("S", "P", "?"):
            return '"%s"' % x[1] if x[0] == "S" else str(x[1])
        if len(x) == 2 and isinstance(x[0], str):
            return "%s(%s)" % (x[0], show(x[1]))
        return "{%s}" % ", ".join(show(y) for y in x)
    return str(x)


class Leave:
    def __init__(self, g, names):
        self.g, self.names, self.out = g, names, []
        self.tables = {}  # room -> its door tables: [(file, table's name)]

    def shut(self, s, regs):
        """what this statement shuts: (kind, what) or None"""
        if s[0] not in ("CALL", "CALL_CHILD") or not (isinstance(s[2], list) and s[2][0] == "P"):
            return None
        n, a = s[2][1], s[3:]
        if n in SHUT and n.startswith("bero_case"):
            return SHUT[n], regs.get("LW(0)", "LW(0)")
        if n in SHUT:
            return SHUT[n], " ".join(show(x) for x in a)
        if n in ("evt_hitobj_onoff", "evt_hitobj_attr_onoff"):
            # evt_hitobj_onoff(name, grouped, on); evt_hitobj_attr_onoff(grouped, on, name, attributes)
            on = a[2] if n == "evt_hitobj_onoff" and len(a) > 2 else a[1] if len(a) > 1 else None
            return ("wall on" if on == 1 else "floor or door off" if on == 0 else "hit ?"), " ".join(show(x) for x in a)
        if n == "evt_npc_set_position" and any(isinstance(x, int) and x <= -900 for x in a[1:]):
            return "person gone", " ".join(show(x) for x in a)
        return None

    def cond(self, op, a, b, regs):
        def r(x):
            k = show(x)
            return regs.get(k, k)
        return "%s %s %s" % (r(a), OPS.get(plain(op), op), r(b))

    def walk(self, room, f, name, body, conds, regs, how, seen):
        regs = dict(regs)
        for s in body:
            if s[0] == "IF":
                c = self.cond(s[2], s[3], s[4], regs)
                o = OPS.get(plain(s[2]), s[2])
                self.walk(room, f, name, s[5], conds + [c], regs, how, seen)
                if s[6]:
                    self.walk(room, f, name, s[6], conds + [c.replace(" %s " % o, " %s " % NOT.get(o, "not " + o), 1)], regs, how, seen)
            elif s[0] == "SWITCH":
                w, before = regs.get(show(s[2]), show(s[2])), []
                for k, a, b in s[3]:
                    c = "%s case %s %s" % (w, k, ",".join(show(x) for x in a))
                    self.walk(room, f, name, b, conds + before[-3:] + [c], regs, how, seen)
                    before.append("not(%s %s)" % (k, ",".join(show(x) for x in a)))
            elif s[0] in ("LOOP", "INLINE"):
                self.walk(room, f, name, s[-1], conds, regs, how, seen)
            else:
                if s[0] == "CALL" and s[2] == ["P", "evt_bero_get_info"]:
                    self.tables.setdefault(room, []).append((f, regs.get("LW(0)", "")))
                h = self.shut(s, regs)
                if h:
                    self.out.append((room, h[0], h[1], " & ".join(conds), "%s:%d" % (f.path, s[1]), name, how))
                if s[0] == "SET_VALUE" and len(s) >= 4:
                    regs[show(s[2])] = show(s[3])
                elif s[0] not in ("CALL", "CALL_CHILD") and s[0].startswith("SET"):
                    regs.pop(show(s[2]) if len(s) > 2 else "", None)
                for x in s[2:]:  # scripts it starts or hands on
                    if isinstance(x, list) and x[0] == "P" and (f.path, x[1]) not in seen:
                        q = self.g.find(0, f, x[1])
                        if q and q[0].path.startswith("rels/"):
                            seen.add((f.path, x[1]))
                            started = s[0].startswith(("CALL", "RUN", "SPAWN")) and s[2] is x
                            self.walk(room, q[0], x[1], q[1], conds if started else [], regs if started else {},
                                      how if started else "event", seen)

    def rooms(self, want=()):
        for n in sorted(self.g.inits):
            if want and n not in want and n[:3] not in want:
                continue
            f, init = self.g.inits[n]
            q = self.g.find(0, f, init)
            if q:
                self.walk(n, q[0], init, q[1], [], {}, "arrival", {(f.path, init)})
        return self.out


    def doors(self, room):
        """the room's doors in their order: [(hit name, map it leads to, that map's door)]"""
        out = []
        for f, name in self.tables.get(room, []):
            r = self.g.find(1, f, name)
            for e in (r[1][1] if r else []):
                if isinstance(e, list) and len(e) >= 13 and isinstance(e[0], list) and e[0][0] == "S":
                    out.append(tuple(x[1] if isinstance(x, list) and x[0] == "S" else "" for x in (e[0], e[11], e[12])))
        return out


ASKS = re.compile(r"^(GSWF?)\((\d+)\) (?:(==|!=|<=|>=|<|>) (-?\d+)|case (\w+) ([-\d,]*))$")
CMP = {"==": lambda a, b: a == b, "!=": lambda a, b: a != b, "<": lambda a, b: a < b, "<=": lambda a, b: a <= b,
       ">": lambda a, b: a > b, ">=": lambda a, b: a >= b}
CASE = {"EQUAL": "==", "NOT_EQUAL": "!=", "LESS": "<", "LESS_OR_EQUAL": "<=", "GREATER": ">", "GREATER_OR_EQUAL": ">="}


def holds(cond, story):
    """one condition at a story step: True, False, or what it asks besides the story"""
    m = ASKS.match(cond)
    if not m or (m.group(1), m.group(2)) != ("GSW", "0"):
        return cond
    if m.group(3):
        return CMP[m.group(3)](story, int(m.group(4)))
    v = [int(x) for x in m.group(6).split(",") if x]
    if m.group(5) == "BETWEEN" and len(v) == 2:
        return v[0] <= story <= v[1]
    return CMP[CASE[m.group(5)]](story, v[0]) if m.group(5) in CASE and v else cond


def shut_at(lines, story):
    """what else each closing line asks at this step; [] is shut for certain. A line that can't be met is left out."""
    out = []
    for kind, conds in lines:
        left = [h for h in (holds(c, story) for c in conds.split(" & ") if c) if h is not True]
        if False not in left:
            out.append((kind, " & ".join(left)))
    return out


def arrivals(lv, rows, first, last):
    """for each arrival, the steps at which the door he came by is shut, elsewhere or not there: {(name, kind, asks): steps}"""
    found = {}
    for r in rows:
        if not r.get("way"):
            continue
        names = [d[0] for d in lv.doors(r["room"])]
        if r["way"] not in names:
            found[(r["name"], "door not found", r["way"])] = [0]
            continue
        own = {'"%s"' % r["way"], str(names.index(r["way"]))}
        pipe = "dokan" in r["way"]
        lines = []
        for room, kind, what, conds, at, script, how in lv.out:
            if room != r["room"] or how != "arrival":
                continue
            if kind in ("door off", "door elsewhere") and what.split(" ")[0] in own:
                lines.append((kind, conds))
            elif kind == "floor or door off" and (('"%s"' % r["way"]) in what or pipe and "dokan" in what.lower()):
                lines.append(("door gone", conds))
        for story in range(first[r["chapter"]], last[r["chapter"]] + 1):
            for kind, asks in shut_at(lines, story):
                found.setdefault((r["name"], kind, asks), []).append(story)
    return found


def spans(v):
    out = []
    for x in v:
        if out and out[-1][1] == x - 1:
            out[-1][1] = x
        else:
            out.append([x, x])
    return ",".join(str(a) if a == b else "%d-%d" % (a, b) for a, b in out)


# the steps each chapter's own story runs through in the open world (kChapterStart and each chapter's end, port/src/common/open_world_pc.c)
FIRST = {0: 21, 1: 21, 2: 70, 3: 125, 4: 176, 5: 228, 6: 280, 7: 351, 8: 377}
LAST = {0: 403, 1: 64, 2: 119, 3: 172, 4: 220, 5: 270, 6: 346, 7: 377, 8: 403}


def check(lv, path):
    """every arrival's closings against the table's judgements: a new one, or one judged that is gone, fails"""
    with open(path, encoding="utf8") as f:
        t = json.load(f)
    found = {"%s | %s | %s | %s" % (n, k, spans(v), a): 1 for (n, k, a), v in arrivals(lv, t["arrivals"], FIRST, LAST).items()}
    judged = {j["closes"]: j for j in t.get("judged", [])}
    bad = 0
    for k in sorted(found):
        j = judged.get(k)
        print("%-9s %s%s" % (j["verdict"] if j else "NEW", k, ": " + j["why"] if j else ""))
        bad += j is None or j["verdict"] == "TRAP"
    for k in sorted(set(judged) - set(found)):
        print("GONE      " + k)
        bad += 1
    print("%d arrivals, %d ways they close, %d to look at" % (len(t["arrivals"]), len(found), bad))
    return 1 if bad else 0


def late(cs):
    """a condition that can become true again, once false"""
    parts = [c for c in cs.split(" & ") if "GSW(0)" in c or "GSWF(" in c or "GSW(" in c]
    def up(c):
        if "GSW(0)" in c and any(w in c for w in (" >= ", " > ", " == ", "case GREATER", "case EQUAL", "case RANGE", "case BETWEEN")):
            return True
        if "GSWF(" in c and (" == 1" in c or " != 0" in c or "case EQUAL 1" in c):
            return True
        return "GSW(" in c and "GSW(0)" not in c and " == 0" not in c
    return any(up(c) for c in parts)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("what", choices=["all", "closes", "doors", "arrivals"])
    ap.add_argument("rooms", nargs="*")
    ap.add_argument("--proof", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "rando_proof"))
    a = ap.parse_args()
    sys.path.insert(0, a.proof)
    sys.dont_write_bytecode = True
    from scripts import Game
    g = Game("us")
    seen, lv = set(), Leave(g, {})
    if a.what == "arrivals":
        lv.rooms()
        return check(lv, os.path.join(os.path.dirname(os.path.abspath(__file__)), "../../tests/port/rando_stuck/arrivals.json"))
    for r in lv.rooms(a.rooms):
        if a.what == "doors" and not r[1].startswith(("door", "wall", "floor", "hit")):
            continue
        if a.what == "closes" and not (r[6] == "event" or late(r[3])):
            continue
        if r not in seen:
            seen.add(r)
            print("\t".join(r))
    print(len(g.inits), "rooms with scripts,", len(seen), "lines", file=sys.stderr)
    return 0


if __name__ == "__main__":
    sys.exit(main())
