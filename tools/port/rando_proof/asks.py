"""What each of the randomizer's places asks before its item, chest, block or scene is there: the conditions around the line
that makes it and around every way the script with that line is started from its room's init script. A place that asks more
than its own flag can go away without being taken. What is written along with taking it is listed too.

    python asks.py <game pickle> <out json>"""
import collections
import json
import pickle
import re
import sys

from places import Places
from scripts import ROOT, strip_comments, read

NOT = {"EQUAL": "!=", "NOT_EQUAL": "==", "LESS": ">=", "GREATER": "<=", "LESS_OR_EQUAL": ">", "GREATER_OR_EQUAL": "<",
       "FLAG": "&not", "NOT_FLAG": "&"}
YES = {"EQUAL": "==", "NOT_EQUAL": "!=", "LESS": "<", "GREATER": ">", "LESS_OR_EQUAL": "<=", "GREATER_OR_EQUAL": ">=",
       "FLAG": "&", "NOT_FLAG": "&not"}


class Asks:
    def __init__(self, g):
        self.g = g
        self.names = {}
        for k, v in g.consts.items():
            if k.startswith("GSWF_"):
                self.names[("GSWF", v)] = k
            elif k.startswith("GSW_"):
                self.names[("GSW", v)] = k
        self.refs = {}   # (path, name) -> [(path, name of what refers, line, op, conditions)]
        self.lines = {}  # (path, line) -> (script, conditions, statement)
        self.stories = collections.defaultdict(list)  # (path, script) -> [(line, value, conditions)]
        self.gone = collections.defaultdict(list)
        self.files = {f.path: f for f in g.shared + sum(g.areas.values(), [])}
        for f in self.files.values():
            for n, s in f.scripts.items():
                self.walk(f, n, s, [], {})
            for n, t in f.tables.items():
                for x in self.pointers(t):
                    self.refs.setdefault((f.path, x), []).append((f.path, n, 0, "table", ()))
            for n in f.funcs:
                body = f.funcs[n]
                for x in set(re.findall(r"\b[A-Za-z_]\w+", str(body))):
                    if x in f.scripts and x != n:
                        self.refs.setdefault((f.path, x), []).append((f.path, n, 0, "C code", ()))

    def pointers(self, x):
        if isinstance(x, (list, tuple)):
            if len(x) == 2 and x[0] == "P" and isinstance(x[1], str):
                yield x[1]
            for y in x:
                yield from self.pointers(y)

    def show(self, x, sets, depth=0):
        if isinstance(x, list) and len(x) == 2:
            k = (x[0], x[1]) if not isinstance(x[1], list) else None
            if x[0] in ("GSWF", "GSW"):
                return f"{x[0]}({x[1]}{' story' if k == ('GSW', 0) else ' ' + self.names[k] if k in self.names else ''})"
            if k in sets and depth < 3:
                return f"{x[0]}({x[1]})<-{sets[k]}"
            if x[0] == "S":
                return '"%s"' % x[1]
            if x[0] == "P":
                return str(x[1])
            return f"{x[0]}({x[1]})"
        return str(x)

    def walk(self, f, name, body, conds, sets):
        conds = list(conds)
        for s in body:
            op, line = s[0], s[1]
            self.lines[(f.path, line)] = (name, tuple(conds), s)
            if op == "IF":
                a, b = self.show(s[3], sets), self.show(s[4], sets)
                kind = s[2].split("_", 1)[1] if "_" in s[2] else s[2]
                yes, no = f"{a} {YES.get(kind, s[2])} {b}", f"{a} {NOT.get(kind, 'not ' + s[2])} {b}"
                self.walk(f, name, s[5], conds + [(line, yes)], dict(sets))
                self.walk(f, name, s[6], conds + [(line, no)], dict(sets))
                if self.ends(s[5]) and not self.ends(s[6]):
                    conds.append((line, no))
                elif self.ends(s[6]) and not self.ends(s[5]):
                    conds.append((line, yes))
                self.outs(s[5] + s[6], sets)
                continue
            if op == "SWITCH":
                a, before, out = self.show(s[2], sets), [], False
                for c in s[3]:
                    if c[0] == "DEFAULT":
                        t = "none of [" + "; ".join(before) + "]"
                    elif c[0] == "BETWEEN":
                        t = f"{a} in {self.show(c[1][0], sets)}..{self.show(c[1][1], sets)}"
                    else:
                        t = f"{a} {YES.get(c[0], c[0])} {' '.join(self.show(x, sets) for x in c[1])}"
                    first = [x for x in before] if c[0] != "EQUAL" else []
                    self.walk(f, name, c[2], conds + [(line, t + (" (after " + "; ".join(first) + ")" if first and c[0] != "DEFAULT" else ""))], dict(sets))
                    before.append(t)
                    if self.ends(c[2]):
                        out = True
                        conds.append((line, "not " + t))
                    self.outs(c[2], sets)
                continue
            if op in ("LOOP", "INLINE"):
                self.walk(f, name, s[-1], conds, sets)
                continue
            if op == "SET_VALUE" and isinstance(s[2], list) and s[2] == ["GSW", 0]:
                self.stories[(f.path, name)].append((line, self.show(s[3], sets), tuple(conds)))
            for x in self.pointers(s[2:]):
                self.refs.setdefault((f.path, x), []).append((f.path, name, line, op if op != "CALL" else s[2][1], tuple(conds)))
            self.outs([s], sets)

    def ends(self, body):
        return bool(body) and body[-1][0] in ("RETURN", "GOTO")

    def outs(self, body, sets):
        for s in body:
            if s[0] in ("SET_VALUE", "ADD", "SUBTRACT") and isinstance(s[2], list) and len(s[2]) == 2 and not isinstance(s[2][1], list):
                k = (s[2][0], s[2][1])
                v = self.show(s[3], sets, 1) if len(s) > 3 else "?"
                sets[k] = v if s[0] == "SET_VALUE" else f"{sets.get(k, '?')}{'+' if s[0] == 'ADD' else '-'}{v}"
            elif s[0] == "CALL" and isinstance(s[2], list):
                for x in s[3:]:
                    if isinstance(x, list) and len(x) == 2 and x[0] in ("LW", "LF", "GW"):
                        sets[(x[0], x[1])] = f"{s[2][1]}({', '.join(self.show(y, {}) for y in s[3:] if y != x)})@{s[1]}"

    def ways(self, path, name, seen=()):
        """[(chain of (path, script, line, op), conditions)] from an init script down to this one"""
        if (path, name) in seen or len(seen) > 8:
            return []
        f = self.files[path]
        if name.endswith("_init_evt"):
            return [((), ())]
        up = [(f.path, r) for r in self.refs.get((path, name), [])]
        if not up:  # used from another file of its area, or the shared code
            for p2 in self.files:
                if p2 != path and (p2.split("/")[:2] == path.split("/")[:2] or not path.startswith("rels/")
                                   or "tou" in p2 and "tou" in path) and (p2, name) in self.refs:
                    got = self.g.find(0, self.files[p2], name) or self.g.find(1, self.files[p2], name)
                    if got and got[0].path == path:
                        up += [(p2, r) for r in self.refs[(p2, name)]]
        out = []
        for _, (p, n, line, op, conds) in up:
            for chain, c in self.ways(p, n, seen + ((path, name),)):
                out.append((chain + ((p, n, line, op),), c + conds))
        return out[:60]


def about(c, own):
    """a condition worth telling: on the story, a flag, a thing held; not the place's own flag"""
    t = c[1]
    if own and re.search(own, t):
        return False
    return bool(re.search(r"GSW|pouch|party|check_item|rank|chk|LSW", t))


def main():
    g = pickle.load(open(sys.argv[1], "rb"))
    P, A, out = Places(g), Asks(g), []
    for p, where in P.where.items():
        kind, n, v = P.flag[p]
        own = rf"\b{kind}\({n}\b" if kind == "GSWF" else None
        for path, line in where:
            got = A.lines.get((path, line))
            if not got:
                out.append({"place": P.names[p], "p": p, "path": path, "line": line, "unread": 1})
                continue
            script, conds, st = got
            flags = {(x[0], x[1]) for x in st[2:] if isinstance(x, list) and len(x) == 2 and x[0] in ("GSWF", "GSW")}
            ways = A.ways(path, script)
            taken = {script} | set(A.pointers(st[2:]))
            for chain, _ in ways:
                pass
            writes = [(q, *w) for q in taken for w in A.stories.get((path, q), [])]
            own2 = "|".join([own] if own else []) + ("|" if own and flags else "") + "|".join(rf"\b{a}\({b}\b" for a, b in flags if a == "GSWF")
            rows = set()
            for chain, c in ways or [((), ())]:
                rows.add((tuple(f"{x[1]}:{x[2]}" for x in chain), tuple(f"{l}: {t}" for l, t in c + conds if about((l, t), own2 or None))))
            out.append({"place": P.names[p], "p": p, "flag": P.flag[p], "path": path, "line": line, "script": script,
                        "op": st[2][1] if st[0] == "CALL" else st[0], "makes": sorted(map(list, flags)),
                        "ways": sorted(rows)[:12], "nways": len(ways), "writes": writes})
    json.dump(out, open(sys.argv[2], "w"), indent=0)
    print(len(out), "lines;", sum("unread" in r for r in out), "not found;", sum(not r.get("nways") and "unread" not in r for r in out), "with no way from an init script;",
          sum(any(w[1] for w in r.get("ways", ())) for r in out), "ask something more")


if __name__ == "__main__":
    main()
