"""What each room gives, sets and who stands in it, with the conditions on the way there from its start script: the other
half of tools/port/rando_facts.py (ways and shuts), on the same walk and in the same words (`when` is all of it, see there).

  gives:  {item, name, place (the randomizer's, if it is one), flag, how, when, by, file, line}
  sets:   {what "story" or "flag", number, value, when, by, file, line}
  people: {name, talk, init, when, by, file, line}
  shuts, unread: as the walk makes them, `unread` with the items here not known by number

    python facts.py OUT.json     # never commit what it writes"""
import collections
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.append(os.path.dirname(HERE))
import rando_facts as rf  # noqa: E402
from interp import OBJECTS  # noqa: E402
from places import Places  # noqa: E402
from scripts import Game  # noqa: E402

MAKES = {"evt_item_entry": 4, "evt_pouch_add_item": 3, "evt_pouch_get_item": 3}  # (the item's place in the statement)
FLAG = {"evt_item_entry": 9}


class Facts(rf.Walk):
    def __init__(self, game, room, places, items):
        super().__init__(game, room)
        self.P, self.items = places, items
        self.gives, self.sets, self.people = [], [], []

    def block(self, f, b, when, by, know):
        names = [x[1] for x in by]
        for s in b:
            if s[0] in ("SET_VALUE", "SET_RAW_VALUE", "ADD", "SUBTRACT") and isinstance(s[2], list) and s[2][0] in ("GSW", "GSWF"):
                v = know.get(str(s[3]), s[3]) if isinstance(s[3], list) else s[3]
                self.add(self.sets, {"what": "story" if s[2] == ["GSW", 0] else "flag" if s[2][0] == "GSWF" else "word",
                                     "number": s[2][1], "value": v if s[0] in ("SET_VALUE", "SET_RAW_VALUE") else "%s %s" % (s[0], rf.show(v)),
                                     "when": when, "by": names, "file": f.path, "line": s[1]})
            super().block(f, [s], when, by, know)
            if s[0] == "IF":  # (as the walk does it: a branch that ends the script leaves the other's condition)
                if s[5] and s[5][-1][0] == "RETURN":
                    when = when + [self.literal(s[2], s[3], s[4], know, False)]
                elif s[6] and s[6][-1][0] == "RETURN":
                    when = when + [self.literal(s[2], s[3], s[4], know, True)]

    def call(self, f, s, when, by, names, know, line):
        n = s[2][1] if isinstance(s[2], list) and s[2][0] == "P" else ""
        at = OBJECTS[n][2] if n in OBJECTS else MAKES.get(n)
        flag = OBJECTS[n][0] if n in OBJECTS else FLAG.get(n)
        place = self.P.at.get((f.path, line))
        if n in OBJECTS and at is not None:
            at, flag = at + 0, flag
        if at is not None or place is not None:
            item = self.pick(s, at, know)
            fl = self.pick(s, flag, know)
            row = {"item": item if isinstance(item, int) else rf.show(item), "name": self.items.get(item, "") if isinstance(item, int) else "",
                   "place": self.P.names[place] if place is not None else "", "flag": fl[1] if isinstance(fl, list) and fl[0] == "GSWF" else None,
                   "how": n, "when": when, "by": names, "file": f.path, "line": line}
            self.add(self.gives, row)
            if at is not None and not isinstance(item, int):
                self.miss(f, line, "an item not known by number: %s" % rf.show(item), names)
        if n == "evt_npc_setup":
            t = self.g.find(1, f, s[3][1]) if isinstance(s[3], list) and s[3][0] == "P" else None
            if t is None:
                self.miss(f, line, "people not known: %s" % rf.show(s[3]), names)
            else:
                rows = t[1][1]
                for r in rows if rows and isinstance(rows[0], list) and rows[0] and isinstance(rows[0][0], list) else [rows]:
                    if isinstance(r, list) and r and isinstance(r[0], list) and r[0][0] == "S":
                        p = [x[1] if isinstance(x, list) and len(x) == 2 and x[0] == "P" else "" for x in r]
                        self.add(self.people, {"name": r[0][1], "init": p[3] if len(p) > 3 else "", "talk": p[5] if len(p) > 5 else "",
                                               "when": when, "by": names, "file": t[0].path, "line": line})
        super().call(f, s, when, by, names, know, line)

    @staticmethod
    def pick(s, k, know):
        if k is None or k >= len(s):
            return None
        x = s[k]
        return know.get(str(x), x) if isinstance(x, list) and x[0] == "LW" else x


def main(argv):
    game = rf.port_scripts(Game("us"))
    items = {v: k[5:] for k, v in game.consts.items() if k.startswith("ITEM_") and isinstance(v, int) and not k.startswith(("ITEM_FLAG", "ITEM_ENTRY")) and not k.endswith(("_MIN", "_MAX", "_NUM"))}
    P, inits, out = Places(game), rf.inits_of(game), {}
    for room in sorted(game.inits):
        if room[:3] in rf.NOT_PLAYED:
            continue
        w = Facts(game, room, P, items)
        for f, name, when in inits[room]:
            w.script(f, name, when if len(inits[room]) > 1 else [], ())
        out[room] = {"gives": w.gives, "sets": w.sets, "people": w.people, "shuts": w.shuts, "unread": w.unread}
    got = {r["place"] for x in out.values() for r in x["gives"] if r["place"]}
    left = [P.names[i] for i in range(len(P.names)) if i in P.where and P.names[i] not in got]
    why = collections.Counter(u["why"].split(":")[0].split(" to run ")[0] for x in out.values() for u in x["unread"])
    print("%d rooms: %d lines give something, %d set something, %d people; %d of the randomizer's %d places with a line; not met: %s" % (
        len(out), *(sum(len(x[k]) for x in out.values()) for k in ("gives", "sets", "people")), len(got),
        len({P.names[i] for i in P.where}), left))
    print(why.most_common(20))
    with open(argv[0], "w", encoding="utf-8", newline="\n") as fh:
        json.dump(out, fh, ensure_ascii=False, indent=0)


if __name__ == "__main__":
    main(sys.argv[1:])
