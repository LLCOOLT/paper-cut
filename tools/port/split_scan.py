#!/usr/bin/env python3
"""Reads the game's scripts for gen_split_rooms.py: every event script, table and C function of src/, rels/ and
port/ as one graph, and at which story values each line of a script can run.

Story: a far room keeps the story value it was made at (the game makes it again when the story moves on), so inside
one visit the value is a constant S. Every IF and SWITCH on GSW(GSW_STORY_PROGRESS) then cuts the set of S for which
the lines under it can run. Anything not understood cuts nothing: the set only ever comes out too large, never too
small.

A flag tested against 0 or 1 is kept with the line as well (need: flag -> value), for scenes that play once.
"""
import copy
import functools
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import evt_lint_csrc as csrc  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(HERE))
STORY_MAX = 420  # past the last story value (include/evt/evt_story.h)
ALL = (1 << STORY_MAX) - 1  # story values as bits
VERSIONS = {"JP": 2, "US": 3, "EU": 6}

ID = re.compile(r"\b[A-Za-z_]\w*\b")


def below(v):
    v = max(0, min(STORY_MAX, v))
    return (1 << v) - 1


def between(a, b):
    """a <= S <= b"""
    return below(b + 1) & ~below(a)


def ranges(bits):
    """story bits -> [(from, to)], to not included; to = NEVER when it runs to the end."""
    out, v = [], 0
    while v < STORY_MAX:
        if bits >> v & 1:
            a = v
            while v < STORY_MAX and bits >> v & 1:
                v += 1
            out.append((a, v))
        else:
            v += 1
    return out


@functools.lru_cache(None)
def constants():
    """every enum constant of the headers with a plain or a counted value (the story's, GSW and GSWF names)."""
    out = {}
    for d in ("include/evt", "include/driver", "include/mario", "include/data", "include"):
        base = os.path.join(ROOT, d)
        for n in sorted(os.listdir(base)):
            if not n.endswith(".h"):
                continue
            t = strip_comments(open(os.path.join(base, n), encoding="utf-8", errors="replace").read())
            t = csrc.drop_preproc(t)
            for m in re.finditer(r"\benum\b[^{;]*\{([^}]*)\}", t):
                nxt = 0
                for item in m.group(1).split(","):
                    item = item.strip()
                    if not item:
                        continue
                    mm = re.match(r"(\w+)\s*(?:=\s*(.+))?$", item, re.S)
                    if not mm:
                        nxt = None
                        continue
                    if mm.group(2) is not None:
                        nxt = const_expr(mm.group(2), out)
                    if nxt is not None:
                        out.setdefault(mm.group(1), nxt)
                        nxt += 1
    return out


def const_expr(e, table):
    e = csrc.strip_casts(e.strip())
    try:
        s = ID.sub(lambda m: str(table[m.group(0)]) if not m.group(0)[0].isdigit() else m.group(0), e)
        s = re.sub(r"\b(0x[0-9A-Fa-f]+|\d+)[uUlL]+\b", r"\1", s)
        if not re.fullmatch(r"[\s0-9A-Fa-fx()+\-*|&<>~]+", s):
            return None
        return int(eval(s, {"__builtins__": {}}, {}))
    except Exception:
        return None


def value(e):
    return const_expr(e, constants())


def var(e):
    """'GSW(GSW_X)' -> ('GSW', 0); an index worked out in the script: ('GSW', None); no variable: None."""
    e = csrc.strip_casts(e.strip())
    m = re.match(r"(GSWF|GSW|LSWF|LSW|LW|GW|LF|GF|UW|UF)\s*\(", e)
    if m and csrc.match_paren(e, m.end() - 1) == len(e) - 1:
        return m.group(1), value(e[m.end():-1])
    return None


class Op:
    __slots__ = ("name", "args", "line")

    def __init__(self, name, args, line):
        self.name, self.args, self.line = name, args, line


class Node:
    """A script, a table or a C function: kind 'evt' / 'data' / 'func'."""
    __slots__ = ("name", "file", "line", "kind", "static", "ops", "text", "bad", "refs", "user", "type")

    def __init__(self, name, file, line, kind, static):
        self.name, self.file, self.line, self.kind, self.static = name, file, line, kind, static
        self.ops, self.text, self.bad, self.refs, self.user = None, "", None, (), False
        self.type = ""  # a table's: 'NpcSetupInfo'

    @property
    def key(self):
        return self.file, self.name

    def __repr__(self):
        return "%s:%d %s" % (self.file, self.line, self.name)


MACRO0 = {"RETURN", "END", "END_LOOP", "BREAK_LOOP", "CONTINUE_LOOP", "ELSE", "END_IF", "CASE_DEFAULT", "CASE_END",
          "BREAK_SWITCH", "END_SWITCH", "BEGIN_INLINE_EVENT", "END_INLINE_EVENT", "BEGIN_SIBLING_EVENT",
          "END_SIBLING_EVENT", "DEBUG_MSG_CLEAR", "DEBUG_BP"}


@functools.lru_cache(None)
def evt_macros():
    """the script language's own words (include/evt/evt_cmd.h)"""
    t = open(os.path.join(ROOT, "include", "evt", "evt_cmd.h"), encoding="utf-8").read()
    return set(re.findall(r"^#define\s+(\w+)", t, re.M))


class Macros:
    """A feature's own #define used in a script: name -> [(parameters or None, text)], every definition of it."""
    table = {}

    @classmethod
    def learn(cls, text):
        for m in re.finditer(r"^[ \t]*#[ \t]*define[ \t]+(\w+)(\([^)\n]*\))?((?:\\\r?\n|[^\n])*)", text, re.M):
            body = m.group(3).replace("\\\n", " ").strip()
            if body:
                par = [x.strip() for x in m.group(2)[1:-1].split(",")] if m.group(2) else None
                cls.table.setdefault(m.group(1), {})[body] = par


def read_ops(body, line0, depth=0):
    """A script's text as Ops; (ops, what it couldn't read or None)."""
    ops, i, n, bad = [], 0, len(body), None
    while i < n:
        c = body[i]
        if c.isspace() or c == ",":
            i += 1
            continue
        m = re.compile(r"[A-Za-z_]\w*").match(body, i)
        if not m:
            bad = bad or "line %d: %r" % (line0 + body.count("\n", 0, i), body[i:i + 40].split("\n")[0])
            i = body.find("\n", i)
            if i < 0:
                break
            continue
        name, line = m.group(0), line0 + body.count("\n", 0, i)
        i = m.end()
        if name == "OPCODE_END_SCRIPT":
            break  # (a script closed by hand)
        if name not in evt_macros() and name in Macros.table and depth < 4:
            args = []
            if i < n and body[i] == "(":
                e = match_paren_str(body, i)
                if e < 0:
                    return ops, "line %d: open bracket" % line
                args, i = [a.strip() for a in csrc.split_top(body[i + 1:e])], e + 1
            for text, par in Macros.table[name].items():  # (more than one: all of them, one after another)
                for k, v in zip(par or [], args):
                    text = re.sub(r"\b%s\b" % re.escape(k), lambda _m: v, text) if k and k != "..." else text
                more, b2 = read_ops(text, line, depth + 1)
                for o in more:
                    o.line = line
                ops += more
                bad = bad or b2
            continue
        if name in MACRO0:
            ops.append(Op(name, [], line))
            continue
        while i < n and body[i] in " \t":
            i += 1
        if i < n and body[i] == "(":
            e = match_paren_str(body, i)
            if e < 0:
                return ops, "line %d: open bracket" % line
            if name not in evt_macros():
                bad = bad or "line %d: %s" % (line, name)
            ops.append(Op(name, [a.strip() for a in csrc.split_top(body[i + 1:e])], line))
            i = e + 1
        else:
            bad = bad or "line %d: %s" % (line, name)
            ops.append(Op("?" + name, [], line))
    return ops, bad


def match_paren_str(s, i):
    depth, n = 0, len(s)
    while i < n:
        c = s[i]
        if c == '"':
            i += 1
            while i < n and s[i] != '"':
                i += 2 if s[i] == "\\" else 1
        elif c == "(":
            depth += 1
        elif c == ")":
            depth -= 1
            if depth == 0:
                return i
        i += 1
    return -1


EVT_RE = re.compile(r"(static\s+)?\bEVT_BEGIN\s*\(\s*(\w+)\s*\)")
EVT_STOP = re.compile(r"\bEVT_END(?:_PAD\d*)?\s*\(\s*\)|\}\s*;")
STR = r'"(?:\\.|[^"\\\n])*"' + r"|'(?:\\.|[^'\\\n])*'"
TOKEN = re.compile(r"//[^\n]*|/\*.*?\*/|" + STR, re.S)
MARK = re.compile(STR + r"|[{};]", re.S)
USER_MACRO = re.compile(r"#[ \t]*define[^\n]*\([^\n]*\\\n(?:[^\n]*\\\n)*?[^\n]*\bUSER_FUNC\b")
HEAD_NAME = re.compile(r"(\w+)\s*(?:\[[^=]*\]\s*)?$", re.S)
FUNC_NAME = re.compile(r"\bUSER_FUNC\s*\(\s*(?:PORT_HOOKABLE\s*\(\s*)?(\w+)|\bPORT_HOOKABLE\s*\(\s*(\w+)|(\w+)\s*\)?\s*\(")


def strip_comments(t):
    """Comments out, strings and line numbers kept."""
    return TOKEN.sub(lambda m: m.group(0) if m.group(0)[0] in "\"'" else re.sub(r"[^\n]", " ", m.group(0)), t)


def top_level(t):
    """(header, start of the body, end of the body, start of the header) of everything defined at file level with an
    initializer or a body."""
    out, depth, start, begin, head = [], 0, 0, 0, None
    for m in MARK.finditer(t):
        c = m.group(0)
        if c == "{":
            if depth == 0:
                head = t[start:m.start()]
                if re.search(r"\bextern\s+\"C\"\s*$|\bnamespace\b[\w\s:]*$", head):
                    start = m.end()
                    continue
                begin = m.start()
            depth += 1
        elif c == "}":
            if depth:
                depth -= 1
                if depth == 0:
                    out.append((head, begin, m.end(), start))
                    if "=" not in head:
                        start = m.end()
            else:
                start = m.end()
        elif c == ";" and depth == 0:
            s = t[start:m.start()]
            if "=" in s and "{" not in s:
                k = s.index("=")
                out.append((s[:k + 1], start + k + 1, m.start(), start))
            start = m.end()
    return out


class Tree:
    """All nodes of one game version, by (file, name) and by name."""

    def __init__(self, version, dirs=("src", "rels", "port")):
        csrc.PP_DEFINES["VERSION"] = VERSIONS[version]
        csrc.PP_DEFINES.pop("__cplusplus", None)  # (it is C that is read: a header's #ifndef __cplusplus is in)
        self.version = version
        self.nodes = {}
        self.by_name = {}
        self.files = {}
        paths = []
        for d in dirs:
            for dp, dn, fn in os.walk(os.path.join(ROOT, d)):
                dn[:] = sorted(x for x in dn if x not in ("patches", "relay", "android", "ios", "apple", "build", "assets"))
                for n in sorted(fn):
                    if n.endswith((".c", ".cpp", ".inc", ".h")):
                        paths.append(os.path.join(dp, n))
        texts = [(p, strip_comments(open(p, encoding="utf-8", errors="replace").read())) for p in paths]
        Macros.table = {}
        for d in ("include/evt", "port/include/port"):  # (names a header gives a call or a piece of a script)
            for n in sorted(os.listdir(os.path.join(ROOT, d))):
                if n.endswith(".h") and n != "evt_cmd.h":
                    Macros.learn(strip_comments(open(os.path.join(ROOT, d, n), encoding="utf-8", errors="replace").read()))
        for p, t in texts:
            Macros.learn(t)
        for p, t in texts:
            if USER_MACRO.search(t):  # (functions written by a macro: evt_pouch.c's GETTER)
                t = csrc.expand_user_macros(t)
            self.read(p, csrc.drop_preproc(t))
        for node in self.nodes.values():
            self.by_name.setdefault(node.name, []).append(node)
        self.link()

    def add(self, node):
        old = self.nodes.get(node.key)
        if old is None or (old.kind == "data" and node.kind != "data"):
            self.nodes[node.key] = node
        elif old.kind == node.kind:  # (written twice in one file: both count)
            old.text += "\n" + node.text
            if node.ops is not None:
                old.bad = old.bad or "defined twice"

    parsed = {}  # file -> (its text as compiled, its nodes): the same in most versions

    def read(self, path, t):
        rel = os.path.relpath(path, ROOT).replace("\\", "/")
        old = Tree.parsed.get(rel)
        if old and old[0] == t:
            self.files[rel] = t
            for node in old[1]:
                self.nodes[node.key] = copy.copy(node)
            return
        before = len(self.nodes)
        self.read_text(rel, t)
        Tree.parsed[rel] = (t, [copy.copy(n) for n in list(self.nodes.values())[before:]])

    def read_text(self, rel, t):
        self.files[rel] = t
        # scripts out first: their macros hold no braces
        spans = []
        for m in EVT_RE.finditer(t):
            e = EVT_STOP.search(t, m.end())
            if not e:
                continue
            node = Node(m.group(2), rel, t.count("\n", 0, m.start()) + 1, "evt", bool(m.group(1)))
            node.text = t[m.end():e.start()]
            node.ops, node.bad = read_ops(node.text, t.count("\n", 0, m.end()) + 1)
            self.add(node)
            spans.append((m.start(), e.end()))
        parts, p = [], 0
        for a, b in spans:
            if a < p:
                continue
            parts.append(t[p:a])
            parts.append(re.sub(r"[^\n]", " ", t[a:b]))
            p = b
        rest = "".join(parts) + t[p:]
        for head, o, e, start in top_level(rest):
            if "typedef" in head:
                continue
            line = rest.count("\n", 0, o) + 1
            static = re.search(r"\bstatic\b", head) is not None
            if "=" in head:
                m = HEAD_NAME.search(head[:head.index("=")].rstrip())
                if not m:
                    continue
                node = Node(m.group(1), rel, line, "data", static)
                ty = re.search(r"(\w+)[\s*]+$", head[:head.index("=")].rstrip()[:m.start()] + " ")
                node.type = ty.group(1) if ty else ""
            else:
                m = None
                for m in re.finditer(r"\bUSER_FUNC\b", head):
                    pass
                m = FUNC_NAME.search(head, m.start() if m else 0)
                name = m and (m.group(1) or m.group(2) or m.group(3))
                if not name or name in csrc.KEYWORDS:
                    continue
                node = Node(name, rel, line, "func", static)
                node.user = bool(m.group(1)) or "EventEntry" in head
            node.text = rest[o:e]
            self.add(node)

    def port_names(self):
        """what the port offers the game: functions and scripts declared in port/include"""
        if not hasattr(self, "_port"):
            self._port = set()
            for rel, t in self.files.items():
                if rel.startswith("port/include/port/"):
                    self._port.update(re.findall(r"\b(\w+)\s*\(", t))
                    self._port.update(re.findall(r"\bUSER_FUNC\s*\(\s*(\w+)", t))
                    self._port.update(re.findall(r"\bextern\s+[^;(]*?(\w+)\s*(?:\[[^;]*)?;", t))
        return self._port

    def declared(self, rel):
        """names a file declares itself (a prototype or an extern in the middle of the game's code)"""
        if not hasattr(self, "_decl"):
            self._decl = {}
        if rel not in self._decl:
            t = self.files.get(rel, "")
            self._decl[rel] = set(re.findall(r"^[ \t]*(?:extern\s+)?[A-Za-z_][\w \t*]*?[ *](\w+)\s*(?:\([^;{]*\)|\[\w*\])?;", t, re.M)) | \
                set(re.findall(r"\bUSER_FUNC\s*\(\s*(\w+)\s*\)\s*;", t))
        return self._decl[rel]

    def find(self, name, frm):
        """What `name` means in file frm: that file's own, then the same REL's, then the game's, then the port's."""
        own = self.nodes.get((frm, name))
        if own is not None:
            return own
        c = [n for n in self.by_name.get(name, ()) if not n.static]
        game = frm.startswith(("rels/", "src/", "include/"))
        if game:
            area = "/".join(frm.split("/")[:2]) + "/"
            hit = [n for n in c if frm.startswith("rels/") and n.file.startswith(area)] or \
                  [n for n in c if n.file.startswith(("src/", "include/"))]
            if hit:
                return hit[0]
            if name not in self.port_names() and name not in self.declared(frm):
                return None
            c = [n for n in c if n.file.startswith("port/src/") and not n.file.endswith((".h", ".cpp")) or
                 n.name.startswith(("port", "evt_"))]
        elif not c:
            # (a piece of the same port file: statesync_pc.c and its statesync_*.inc)
            mine = os.path.basename(frm).split("_")[0]
            c = [n for n in self.by_name.get(name, ()) if n.file.endswith(".inc") and
                 os.path.basename(n.file).split("_")[0] == mine]
        for want in ("src/", "port/src/common", "port/src/aurora", "port/src/"):
            hit = [n for n in c if n.file.startswith(want)]
            if hit:
                return hit[0]
        return None if frm.startswith("port/") and c and c[0].file.startswith("rels/") else (c[0] if c else None)

    def link(self):
        for node in self.nodes.values():
            seen = []
            text = re.sub(r'"(?:[^"\\]|\\.)*"', '""', node.text)
            for name in dict.fromkeys(ID.findall(text)):
                if name in self.by_name and name != node.name:
                    t = self.find(name, node.file)
                    if t is not None and t is not node:
                        seen.append(t)
            node.refs = tuple(seen)


# ------------------------------------------------------------------ at which story values a line runs

class State:
    """Where a line can run: story bits, the flags known there ({flag: 0/1}), what they were found to be on the way
    before the script itself wrote them (need: {flag: 0/1}, wrote: the flags it wrote; None: whenever they were so), and at which story values each
    of the script's own LF()s can be 0 and 1 (own: {n: (bits, bits)}; not there: anything)."""
    __slots__ = ("s", "f", "need", "wrote", "own")

    def __init__(self, s, f=None, need=None, wrote=frozenset(), own=None):
        self.s, self.f, self.need, self.wrote, self.own = s, f or {}, need or {}, wrote, own or {}

    def but(self, **kw):
        a = {k: getattr(self, k) for k in self.__slots__}
        a.update(kw)
        return State(**a)

    def cut(self, bits):
        return self.but(s=self.s & bits)

    def flag(self, k, v):
        if self.f.get(k, v) != v:
            return State(0)
        need = self.need
        if k not in need and (self.wrote is None or k not in self.wrote and None not in self.wrote):
            need = {**need, k: v}
        return self.but(f={**self.f, k: v}, need=need)

    def write(self, ks, own=()):
        """these flags written, and these LF()s (a flag None: any)"""
        f = {k: v for k, v in self.f.items() if k not in ks and (None not in ks or k[0] == ENTER)}
        return self.but(f=f, wrote=self.wrote if self.wrote is None else self.wrote | frozenset(ks), own={k: v for k, v in self.own.items() if k not in own})

    def join(self, o):
        if o is None or not o.s:
            return self
        if not self.s:
            return o
        own = {}
        for k in set(self.own) | set(o.own):
            a, b = self.own.get(k, (self.s, self.s)), o.own.get(k, (o.s, o.s))
            own[k] = (a[0] | b[0], a[1] | b[1])
        return State(self.s | o.s, {k: v for k, v in self.f.items() if o.f.get(k) == v},
                     {k: v for k, v in self.need.items() if o.need.get(k) == v}, None if self.wrote is None or o.wrote is None else self.wrote | o.wrote, own)

    def key(self):
        return self.s, frozenset(self.f.items()), frozenset(self.need.items()), self.wrote, frozenset(self.own.items())

    def same(self, o):
        return self.key() == o.key()


DEAD = State(0)
STORY = ("GSW", 0)
JOB = ("GSW", 1420)  # GSW_TROUBLE_ACTIVE: read as "no job is on" (0); what asks for a job is listed apart


def cond_bits(op, v):
    return {"EQUAL": between(v, v), "NOT_EQUAL": ALL & ~between(v, v), "LESS": below(v), "GREATER": ALL & ~below(v + 1),
            "LESS_OR_EQUAL": below(v + 1), "GREATER_OR_EQUAL": ALL & ~below(v)}[op]


def if_split(op, st):
    """(state in the IF, state in its ELSE)"""
    m = re.fullmatch(r"IF_INT_(\w+)", op.name)
    if not m or len(op.args) != 2:
        return st, st
    a, b = var(op.args[0]), var(op.args[1])
    va, vb = (None if a else value(op.args[0])), (None if b else value(op.args[1]))
    kind = m.group(1)
    if b == STORY and a is None and va is not None:  # (X < story)
        a, vb = b, va
        kind = {"LESS": "GREATER", "GREATER": "LESS", "LESS_OR_EQUAL": "GREATER_OR_EQUAL",
                "GREATER_OR_EQUAL": "LESS_OR_EQUAL"}.get(kind, kind)
    if a == STORY and vb is not None:
        bits = cond_bits(kind, vb)
        return st.cut(bits), st.cut(ALL & ~bits)
    if a == JOB and vb is not None and b is None:
        yes = bool(cond_bits(kind, vb) & 1) if vb >= 0 else kind in ("NOT_EQUAL", "GREATER", "GREATER_OR_EQUAL")
        return (st, DEAD) if yes else (DEAD, st)
    n = own_key(a)
    if n in st.own and vb in (0, 1) and kind in ("EQUAL", "NOT_EQUAL"):
        v = vb if kind == "EQUAL" else 1 - vb
        was = st.own[n]
        hit = [(was[0], 0), (0, was[1])]
        return (st.but(s=st.s & was[v], own={**st.own, n: hit[v]}),
                st.but(s=st.s & was[1 - v], own={**st.own, n: hit[1 - v]}))
    if a and a[0] in ("GSWF", "LSWF") and a[1] is not None and vb in (0, 1) and kind in ("EQUAL", "NOT_EQUAL"):
        v = vb if kind == "EQUAL" else 1 - vb
        return st.flag(a, v), st.flag(a, 1 - v)
    return st, st


def own_key(v):
    """a script's own word in State.own: an LF() by its number, an LW() by 100 more (known only until the next call,
    as a C function may write any)"""
    return None if not v or v[0] not in ("LF", "LW") or v[1] is None else v[1] + (100 if v[0] == "LW" else 0)


LF_REF = re.compile(r"\bLF\s*\(\s*(\w+)\s*\)")


def cur_text(op):
    return op.args[0] if op.args else ""


def written(cur, op, child):
    """the state after this line's own writes: a saved flag, an LF() (its own, or a child script's, which hands its
    LF()s back). child(name): (the flags, the LF()s) a script it calls may write"""
    if cur.own and any(k >= 100 for k in cur.own) and not op.name.startswith(("IF_", "SET_", "ELSE", "END_IF")):
        cur = cur.but(own={k: x for k, x in cur.own.items() if k < 100})
    v = var(op.args[0]) if op.args and op.name in WRITES else None
    if v and v[0] in ("GSWF", "LSWF"):
        return cur.write({v if v[1] is not None else None})
    if v and v[0] in ("LF", "LW"):
        w = value(op.args[1]) if op.name == "SET_VALUE" and len(op.args) > 1 else None
        if v[1] is not None and w in (0, 1):
            return cur.but(own={**cur.own, own_key(v): (cur.s, 0) if w == 0 else (0, cur.s)})
        return cur.but(own={k: x for k, x in cur.own.items() if v[1] is not None and k != own_key(v)})
    if op.name.startswith("SET_") and "LW" in cur_text(op):  # (another way to set one: SET_FLOAT_VALUE ...)
        cur = cur.but(own={k: x for k, x in cur.own.items() if k < 100})
    if op.name == "CALL_CHILD":
        flags, own = child(op.args[0])
        return cur.write(flags, range(16) if own is None else own)
    refs = {value(x) for a in op.args for x in LF_REF.findall(a)}
    if refs and op.name not in ("IF_INT_EQUAL", "IF_INT_NOT_EQUAL", "SWITCH"):
        return cur.write((), range(16) if None in refs else refs)
    return cur


WRITES = {"SET_VALUE", "SET_RAW_VALUE", "ADD", "SUBTRACT", "OR", "AND"}


ENTER = "entername"  # a State's f: this LW() holds the entrance's name


def enter_names(cur, op):
    """keeps track of the LW()s that hold the name of the entrance the player came in by"""
    if op.name == "CALL" and op.args[0] == "evt_bero_get_entername":
        v = var(op.args[1])
        return cur.but(f={**cur.f, (ENTER, v[1]): 1}) if v and v[0] == "LW" and v[1] is not None else cur
    held = [k for k in cur.f if k[0] == ENTER]
    if held and not op.name.startswith("IF_") and (op.name == "CALL_CHILD" or re.search(r"\bLW\s*\(", " ".join(op.args))):
        n = {value(x) for x in re.findall(r"\bLW\s*\(\s*(\w+)\s*\)", " ".join(op.args))}
        return cur.but(f={k: v for k, v in cur.f.items() if k[0] != ENTER or op.name != "CALL_CHILD" and k[1] not in n})
    return cur


def flow(ops, start, child=lambda name: ({None}, None), ways=None):
    """[State] for each op, before it runs. GOTOs and loops until nothing changes. ways: the entrances of this room a
    door leads to (what only runs at another one can't)."""
    n = len(ops)
    at = [DEAD] * n
    labels = {}
    for _ in range(60):
        changed = False
        cur = start
        stack = []
        for i, op in enumerate(ops):
            name = op.name
            if name == "LABEL":
                cur = cur.join(labels.get(op.args[0], DEAD))
            if name in ("ELSE", "END_IF") and not (stack and stack[-1][0] == "if"):
                return [start] * n  # (blocks that don't close: no cut at all)
            new = cur
            if name == "ELSE" and stack and stack[-1][0] == "if":
                top = stack[-1]
                if top[1] is None:  # (two ELSEs: not a shape this reads)
                    return [start] * n
                top[2] = cur if top[2] is None else top[2].join(cur)
                cur = top[1]
                top[1] = None
                new = cur
            elif name == "END_IF" and stack and stack[-1][0] == "if":
                top = stack.pop()
                for x in (top[1], top[2]):
                    if x is not None:
                        cur = cur.join(x)
                new = cur
            elif name.startswith("CASE_") and name != "CASE_END" or name in ("END_SWITCH", "CASE_END", "BREAK_SWITCH"):
                top = next((x for x in reversed(stack) if x[0] == "switch"), None)
                if top is None:
                    pass
                elif name == "BREAK_SWITCH":
                    top[2] = top[2].join(cur)
                    cur = DEAD
                elif name == "END_SWITCH":
                    while stack and stack[-1] is not top:
                        stack.pop()
                    stack.pop()
                    cur = cur.join(top[2]).join(top[1])
                    new = cur
                elif name == "CASE_END":
                    top[2] = top[2].join(cur)
                    top[4] = None
                    cur = DEAD
                    new = cur
                else:
                    subj = top[3]
                    group = name in ("CASE_OR_EQUAL", "CASE_AND_EQUAL")
                    if not group:
                        top[2] = top[2].join(cur)  # (the case before ends here)
                        top[4] = None
                    hit, miss = case_split(op, top[1], subj, top[5])
                    if name == "CASE_AND_EQUAL":
                        hit, miss = top[1], top[1]
                    if group and top[4] is not None:
                        hit = hit.join(cur)
                    cur = hit
                    top[1] = miss
                    top[4] = True if group else None
                    new = cur
            if not at[i].same(at[i].join(new)):
                at[i] = at[i].join(new)
                changed = True
            elif at[i].s == 0 and new.s:
                at[i] = new
                changed = True
            if name.startswith("IF_"):
                yes, no = if_split(op, cur)
                if ways is not None and name in ("IF_STR_EQUAL", "IF_STR_NOT_EQUAL") and len(op.args) == 2:
                    v, m = var(op.args[0]), re.search(r'"([^"]*)"', op.args[1])
                    if v and m and cur.f.get((ENTER, v[1])):
                        yes = cur if m.group(1) in ways else DEAD  # (no door leads there)
                        no = cur if set(ways) - {m.group(1)} else DEAD  # (every door leads there)
                        if name == "IF_STR_NOT_EQUAL":
                            yes, no = no, yes
                stack.append(["if", no, None])
                cur = yes
            elif name in ("SWITCH", "SWITCH_RAW"):
                stack.append(["switch", cur, DEAD, var(op.args[0]) if op.args and name == "SWITCH" else None, None, cur])
                cur = DEAD
            elif name == "LOOP":
                stack.append(["loop", cur])
            elif name == "END_LOOP" and stack:
                while stack and stack[-1][0] != "loop":
                    stack.pop()
                if stack:
                    cur = stack.pop()[1]
            elif name in ("BREAK_LOOP", "CONTINUE_LOOP"):
                cur = DEAD
            elif name in ("BEGIN_INLINE_EVENT", "BEGIN_INLINE_EVENT_GET_ID", "BEGIN_SIBLING_EVENT",
                          "BEGIN_SIBLING_EVENT_GET_ID"):
                stack.append(["side", cur])
            elif name in ("END_INLINE_EVENT", "END_SIBLING_EVENT"):
                while stack and stack[-1][0] != "side":
                    stack.pop()
                if stack:
                    cur = stack.pop()[1]
            elif name == "GOTO":
                old = labels.get(op.args[0], DEAD)
                j = old.join(cur)
                if not old.same(j):
                    labels[op.args[0]] = j
                    changed = True
                cur = DEAD
            elif name == "RETURN":
                cur = DEAD
            if cur.s:
                cur = enter_names(written(cur, op, child), op)
        if not changed:
            break
    else:
        return [start] * n  # (never settled: no cut at all)
    return at


def case_split(op, rest, subj, whole):
    """(state in the case, state left for the cases after it)"""
    name = op.name
    if name == "CASE_DEFAULT":
        return rest, DEAD
    if subj == JOB and op.args and name not in ("CASE_FLAG", "CASE_AND_EQUAL"):
        v = value(op.args[0])
        w = value(op.args[1]) if name == "CASE_BETWEEN" else v
        if v is None or w is None or v < 0 or w < 0:
            return rest, rest
        yes = v == 0 if name in ("CASE_OR_EQUAL", "CASE_BETWEEN") else bool(cond_bits(name[5:], v) & 1)
        return (rest, DEAD) if yes else (DEAD, rest)
    if subj == STORY and op.args:
        v = value(op.args[0])
        if v is None:
            return rest, rest
        if name == "CASE_BETWEEN":
            w = value(op.args[1])
            if w is None:
                return rest, rest
            bits = between(v, w)
        elif name == "CASE_OR_EQUAL":
            bits = between(v, v)
        elif name in ("CASE_FLAG", "CASE_AND_EQUAL"):
            return rest, rest
        else:
            bits = cond_bits(name[5:], v)
        return rest.cut(bits), rest.cut(ALL & ~bits)
    if subj and subj[0] in ("GSWF", "LSWF") and subj[1] is not None and name == "CASE_EQUAL":
        v = value(op.args[0])
        if v in (0, 1):
            return rest.flag(subj, v), rest.flag(subj, 1 - v)
    return rest, rest
