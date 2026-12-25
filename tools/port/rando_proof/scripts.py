"""The game's scripts as trees: every EVT script, data table and C script function of the rooms and of the shared code,
read from the decomp's sources (nothing from the disc), for one version of the game.

A statement is [op, line, args...]; IF, SWITCH, LOOP and the inline events hold their bodies. An argument is an int, or
["LW", n] / ["GSWF", n] / ... (a script variable), ["S", text], ["P", name] (a script, table or function), ["?", text]
(not understood; counted by the coverage report)."""
import glob
import os
import re

# ($RANDO_ROOT: the scripts of another commit, laid out as this repository is)
ROOT = os.environ.get("RANDO_ROOT") or os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", ".."))
VERSIONS = {"us": "VERSION_US", "jp": "VERSION_JP", "eu": "VERSION_EU"}
AREAS = "aaa aji bom dou eki gon gor gra hei hom jin jon kpa las moo mri muj nok pik rsh sys tik tou tou2 usu win yuu".split()


def strip_comments(t):
    def f(m):
        s = m.group(0)
        return s if s[0] in "\"'" else re.sub(r"[^\n]", " ", s)
    return re.sub(r'"(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\'|/\*.*?\*/|//[^\n]*', f, t, flags=re.S)


class Pre:
    """#if by the version and TARGET_PC; the lines left out become empty, so line numbers hold"""

    def __init__(self, version, consts):
        self.defs = {"TARGET_PC": 1, "VERSION": consts[VERSIONS[version]]}
        self.consts = consts
        self.unknown = set()

    def ev(self, e):
        e = re.sub(r"defined\s*\(?\s*(\w+)\s*\)?", lambda m: "1" if m.group(1) in self.defs else "0", e)

        def name(m):
            n = m.group(0)
            if n in self.defs:
                return str(self.defs[n])
            if n in self.consts:
                return str(self.consts[n])
            self.unknown.add(n)
            return "0"
        e = re.sub(r"\b[A-Za-z_]\w*\b", name, e)
        e = e.replace("&&", " and ").replace("||", " or ")
        e = re.sub(r"!(?!=)", " not ", e)
        try:
            return bool(eval(re.sub(r"\b(\d+)[uUlL]+\b", r"\1", e)))
        except Exception:
            self.unknown.add(e)
            return False

    def run(self, t):
        out, st = [], []
        t = re.sub(r"\\\n", " \x01", t)
        for l in t.split("\n"):
            n = l.count("\x01")
            m = re.match(r"\s*#\s*(ifdef|ifndef|if|elif|else|endif)\b(.*)", l)
            if m:
                k, a = m.group(1), m.group(2).replace("\x01", " ").strip()
                if k == "endif":
                    st.pop()
                elif k == "else":
                    st[-1] = [not st[-1][1], True]
                elif k == "elif":
                    v = not st[-1][1] and self.ev(a)
                    st[-1] = [v, st[-1][1] or v]
                else:
                    if k == "ifdef":
                        v = a.split()[0] in self.defs
                    elif k == "ifndef":
                        v = a.split()[0] not in self.defs
                    else:
                        v = self.ev(a)
                    st.append([v, v])
                out.append("\n" * n)
            elif all(s[0] for s in st):
                out.append(l.replace("\x01", " ") + "\n" * n)
            else:
                out.append("\n" * n)
        return "\n".join(out)


def read(p):
    return open(p, encoding="utf8", errors="replace").read()


def defines(t, todo):
    for m in re.finditer(r"^[ \t]*#[ \t]*define[ \t]+(\w+)[ \t]+(\S.*?)[ \t]*$", t, re.M):
        todo.append((m.group(1), m.group(2), None))


def enums(t, todo):
    for m in re.finditer(r"\benum\b\s*\w*\s*(?:PORT_ENUM_BASE\(\w+\))?\s*\{([^}]*)\}", t):
        last, k = None, 0
        for e in re.sub(r"^[ \t]*#.*$", "", m.group(1), flags=re.M).split(","):
            e = e.strip()
            q = re.match(r"(\w+)\s*(?:=\s*(.*))?$", e, re.S)
            if not e or not q:
                continue
            if q.group(2) or last is None:
                todo.append((q.group(1), q.group(2) or "0", None))
                last, k = q.group(1), 0
            else:
                k += 1
                todo.append((q.group(1), "", (last, k)))


def resolve(todo, c, replace=False):
    for _ in range(6):
        left = []
        for n, e, prev in todo:
            v = num(e, c) if prev is None else (c[prev[0]] + prev[1] if prev[0] in c else None)
            if v is None:
                left.append((n, e, prev))
            elif replace:
                c[n] = v
            else:
                c.setdefault(n, v)
        if len(left) == len(todo):
            break
        todo = left


def load_consts(version):
    """every enum and number #define of the headers"""
    c = {"VERSION_DEMO_JP": -1, "VERSION_JP": 0, "VERSION_US": 1, "VERSION_EU": 2, "NULL": 0, "TRUE": 1, "FALSE": 0,
         "EVT_NULLPTR": 0}
    heads = sorted(glob.glob(ROOT + "/include/**/*.h", recursive=True))
    for f in heads:
        for m in re.finditer(r"^\s*#\s*define\s+(VERSION_\w+)\s+\(?(-?\d+)\)?\s*$", strip_comments(read(f)), re.M):
            c[m.group(1)] = int(m.group(2), 0)
    pre = Pre(version, c)
    heads += sorted(glob.glob(ROOT + "/port/include/**/*.h", recursive=True))
    heads += [f for a in AREAS for f in sorted(glob.glob(f"{ROOT}/rels/{a}/include/**/*.h", recursive=True))]
    todo = []
    for f in heads:
        t = pre.run(strip_comments(read(f)))
        enums(t, todo)
        defines(t, todo)
    resolve(todo, c)
    return c, pre


def num(e, c):
    e = re.sub(r"\(\s*(?:s8|u8|s16|u16|s32|u32|int|EvtWord|ItemType|unsigned|f32)\s*\)", "", e)
    e = re.sub(r"\b(0[xX][0-9a-fA-F]+|\d+)[uUlL]+\b", r"\1", e)
    if not re.fullmatch(r"[\w\s()+\-*/|&~<>.%^]+", e):
        return None
    for n in set(re.findall(r"\b[A-Za-z_]\w*\b", re.sub(r"\b0[xX][0-9a-fA-F]+\b|\b[\d.]+f?\b", "", e))):
        if n not in c:
            return None
    e = re.sub(r"(\d\.?)f\b", r"\1", e) if "." in e else e.replace("/", "//")
    try:
        v = eval(e, {"__builtins__": {}}, c)
        return v if isinstance(v, (int, float)) else None
    except Exception:
        return None


def close(t, i):
    """the index past the bracket that closes the one at t[i]"""
    d, q = 0, None
    while i < len(t):
        ch = t[i]
        if q:
            if ch == "\\":
                i += 1
            elif ch == q:
                q = None
        elif ch in "\"'":
            q = ch
        elif ch in "({[":
            d += 1
        elif ch in ")}]":
            d -= 1
            if d == 0:
                return i + 1
        i += 1
    raise ValueError("unclosed")


def split_args(s):
    out, i, a = [], 0, 0
    while i < len(s):
        ch = s[i]
        if ch in "\"'":
            q = ch
            i += 1
            while i < len(s) and s[i] != q:
                i += 2 if s[i] == "\\" else 1
            i += 1
        elif ch in "({[":
            i = close(s, i)
        elif ch == ",":
            out.append(s[a:i].strip())
            i += 1
            a = i
        else:
            i += 1
    if s[a:].strip():
        out.append(s[a:].strip())
    return out


VARS = {"LW", "GW", "LF", "GF", "LSWF", "GSWF", "LSW", "GSW", "UW", "UF"}
WORD = re.compile(r"\s*([A-Za-z_]\w*)")
OPEN = re.compile(r"\s*\(")
GAP = re.compile(r"[\s;,]*")
ENDS = ("ELSE", "END_IF", "END_SWITCH", "END_LOOP", "END_INLINE_EVENT", "END_SIBLING_EVENT")


class Reader:
    def __init__(self, consts):
        self.c = consts

    def arg(self, e):
        e = e.strip()
        while True:
            m = re.match(r"\(\s*(?:const\s+)?(?:EvtWord|s32|u32|void|char|u8|s16|u16|int|ItemType)\s*\**\s*\)\s*", e)
            if not m:
                break
            e = e[m.end():]
        if e.startswith("&"):
            e = e[1:].strip()
        if e.startswith("(") and close(e, 0) == len(e):
            return self.arg(e[1:-1])
        m = re.match(r"(\w+)\s*\(", e)
        if m and close(e, m.end() - 1) == len(e):
            f, inner = m.group(1), e[m.end():-1]
            if f in VARS:
                return [f, self.arg(inner)]
            if f in ("PTR", "STRING"):
                return self.arg(inner)
            if f == "FLOAT":
                v = num(inner, self.c)
                return ["F", v] if v is not None else ["?", e]
        if e.startswith('"'):
            return ["S", "".join(re.findall(r'"((?:\\.|[^"\\])*)"', e))]
        v = num(e, self.c)
        if v is not None:
            return v if isinstance(v, int) else ["F", v]
        m = re.fullmatch(r"([A-Za-z_]\w*)(\s*\[\s*0\s*\])?", e)
        if m:
            return ["P", m.group(1)]
        return ["?", e]

    def script(self, t, base):
        """the statements of one script's text"""
        flat, i, word = [], 0, 0
        self.words = {}  # the word each statement starts at: the randomizer's tables name a place by one
        while True:
            m = WORD.match(t, i)
            if not m:
                break
            op, i, args = m.group(1), m.end(), []
            line = base + t.count("\n", 0, m.start(1))
            k = OPEN.match(t, i)
            if k:
                e = close(t, k.end() - 1)
                args = [self.arg(a) for a in split_args(t[k.end():e - 1])]
                i = e
            i = GAP.match(t, i).end()
            flat.append([op, line] + args)
            if op not in ("END",):
                self.words[word] = (line, op, len(args))
                word += 1 + len(args)
        if t[i:].strip():
            raise ValueError(f"line {base + t.count(chr(10), 0, i)}: not a statement: {t[i:i+60]!r}")
        self.i = 0
        out = self.block(flat)
        if self.i < len(flat):
            raise ValueError(f"line {flat[self.i][1]}: {flat[self.i][0]} without its beginning")
        return out

    def block(self, f, in_if=False):
        out = []
        while self.i < len(f):
            s = f[self.i]
            op = s[0]
            if op == "END_IF" and not in_if:  # a stray one (three original scripts have it): it does nothing when run
                self.i += 1
                continue
            if op in ENDS or (op.startswith("CASE_") and op != "CASE_END"):
                return out
            self.i += 1
            if op.startswith("IF_"):
                a, b = self.block(f, True), []
                if self.i < len(f) and f[self.i][0] == "ELSE":
                    self.i += 1
                    b = self.block(f, True)
                self.need(f, "END_IF", s)
                out.append(["IF", s[1], op[3:], s[2], s[3], a, b])
            elif op in ("SWITCH", "SWITCH_RAW"):
                cases = []
                while self.i < len(f) and f[self.i][0].startswith("CASE_"):
                    c = f[self.i]
                    self.i += 1
                    cases.append([c[0][5:], c[2:], self.block(f)])
                self.need(f, "END_SWITCH", s)
                out.append(["SWITCH", s[1], s[2], cases])
            elif op == "LOOP":
                b = self.block(f)
                self.need(f, "END_LOOP", s)
                out.append(["LOOP", s[1], s[2], b])
            elif op.startswith("BEGIN_INLINE") or op.startswith("BEGIN_SIBLING"):
                b = self.block(f)
                self.i += 1
                out.append(["INLINE", s[1], b])
            else:
                out.append(s)
        return out

    def need(self, f, op, s):
        if self.i >= len(f) or f[self.i][0] != op:
            raise ValueError(f"line {s[1]}: {s[0]} without its {op}")
        self.i += 1

    def table(self, t):
        """a C initialiser {..} as nested lists"""
        out = []
        for a in split_args(t[1:-1]):
            a = re.sub(r"^\.\w+\s*=\s*", "", a)
            out.append(self.table(a) if a.startswith("{") else self.arg(a))
        return out


class File:
    def __init__(self, path):
        self.path = path
        self.scripts, self.tables, self.funcs, self.errors = {}, {}, {}, []
        self.words = {}  # script -> {word index: (line, op, number of arguments)}


TABLE = re.compile(r"^(?:static\s+|const\s+)*([A-Za-z_][\w ]*?[\s*]+)(?:const\s+)?(\w+)((?:\s*\[[^\]]*\])*)\s*=\s*", re.M)
STRUCT_TABLE = re.compile(r"^(?:static\s+|const\s+)*(struct)\s*\{[^}]*\}\s*(\w+)((?:\s*\[[^\]]*\])*)\s*=\s*", re.M)
ARRAY = re.compile(r"^(?:static\s+)?EvtWord\s+(\w+)\s*\[\s*\]\s*=\s*\{(?=\s*(?:CALL|CALL_CHILD|SET_VALUE|LABEL|LOOP|IF_\w+|SWITCH|SPAWN_EVENT|BEGIN_INLINE_EVENT|WAIT_\w+)\s*\()", re.M)
FUNC = re.compile(r"^(?:static\s+|inline\s+)*(?:USER_FUNC\s*\(\s*(\w+)\s*\)|[A-Za-z_][\w ]*?[\s*]+(\w+)\s*"
                  r"\(([^;{}()]*(?:\([^()]*\)[^;{}()]*)*)\))\s*\{", re.M)


def load_file(path, consts, pre):
    f = File(os.path.relpath(path, ROOT).replace("\\", "/"))
    t = pre.run(strip_comments(read(path)))
    todo = []
    enums(t, todo)
    defines(t, todo)
    c = dict(consts)
    resolve(todo, c, True)
    rd = Reader(c)
    rest, at = [], 0
    for m in re.finditer(r"\bEVT_BEGIN\s*\(\s*(\w+)\s*\)", t):
        e = re.compile(r"\bEVT_END(?:_PAD4?)?\s*\(\s*\)").search(t, m.end())
        if e is None or m.start() < at:
            continue
        try:
            f.scripts[m.group(1)] = rd.script(t[m.end():e.start()], t.count("\n", 0, m.end()) + 1)
            f.words[m.group(1)] = rd.words
        except ValueError as x:
            f.errors.append(f"{f.path}: {m.group(1)}: {x}")
        rest.append(t[at:m.start()] + "\n" * t.count("\n", m.start(), e.end()))
        at = e.end()
    rest = "".join(rest) + t[at:]
    for m in ARRAY.finditer(rest):  # a script written as a plain array of words
        e = close(rest, m.end() - 1)
        try:
            f.scripts[m.group(1)] = rd.script(re.sub(r"\bEVT_END(?:_PAD4?)?\s*\(\s*\)", "", rest[m.end():e - 1]), rest.count("\n", 0, m.end()) + 1)
            f.words[m.group(1)] = rd.words
        except ValueError as x:
            f.errors.append(f"{f.path}: {m.group(1)}: {x}")
    for m in list(TABLE.finditer(rest)) + list(STRUCT_TABLE.finditer(rest)):
        s = m.end()
        try:
            e = close(rest, s) if rest[s] == "{" else rest.index(";", s)
            f.tables[m.group(2)] = (m.group(1).strip(), rd.table(rest[s:e]) if rest[s] == "{" else rd.arg(rest[s:e]))
        except (ValueError, IndexError):
            f.errors.append(f"{f.path}: table {m.group(2)} not read")
    for m in FUNC.finditer(rest):
        try:
            b = close(rest, m.end() - 1)
        except ValueError:
            continue
        f.funcs[m.group(1) or m.group(2)] = (rest.count("\n", 0, m.start()) + 1, rest[m.end():b - 1])
    return f


PORT_FILES = ["open_world_pc.c", "map_edits_pc.c", "ap_native_game_pc.c", "ap_story_gates_pc.c"]


class Game:
    def __init__(self, version="us"):
        self.version = version
        self.consts, self.pre = load_consts(version)
        self.areas, self.maps, self.area_names, self.errors = {}, {}, {}, []
        skip = ("/unit/", "/battle/", "/data/", "/effect/", "battle_database")

        def files(pat):
            return [p for p in sorted(glob.glob(pat, recursive=True)) if not any(s in p.replace("\\", "/") for s in skip)]
        self.shared = [load_file(p, self.consts, self.pre)
                       for p in files(ROOT + "/src/**/*.c") + [ROOT + "/port/src/common/" + p for p in PORT_FILES]]
        self.names = ({}, {}, {})
        for f in self.shared:
            self.add(f, self.names)
        for a in AREAS:
            self.areas[a] = [load_file(p, self.consts, self.pre) for p in files(f"{ROOT}/rels/{a}/src/**/*.c")]
            self.area_names[a] = ({}, {}, {})
            for f in self.areas[a]:
                self.add(f, self.area_names[a])
                n = os.path.basename(f.path)[:-2]
                if re.fullmatch(r"[a-z]{3}_\d\d", n) and "/window/" not in f.path:
                    self.maps[n] = f

        self.inits = {}  # a map's name -> (file, its init script), as the areas register them
        for a in AREAS:
            for f in self.areas[a]:
                for _, body in f.funcs.values():
                    for m in re.finditer(r'relSetEvtAddr\(\s*"(\w+)"\s*,\s*\(?[^;,]*?(\w+)\s*\)', body):
                        r = self.find(0, f, m.group(2))
                        if r:
                            self.inits.setdefault(m.group(1), (r[0], m.group(2)))

    def add(self, f, names):
        self.errors += f.errors
        for d, x in zip(names, (f.scripts, f.tables, f.funcs)):
            for k, v in x.items():
                d.setdefault(k, (f, v))

    def find(self, kind, f, name):
        """a script (0), table (1) or function (2) as the file f sees it: (file, body) or None"""
        own = (f.scripts, f.tables, f.funcs)[kind]
        if name in own:
            return f, own[name]
        a = f.path.split("/")[1] if f.path.startswith("rels/") else None
        for area in ([a] if a else []) + (["tou"] if a == "tou2" else []):
            if name in self.area_names[area][kind]:
                return self.area_names[area][kind][name]
        return self.names[kind].get(name)


if __name__ == "__main__":
    import collections
    import sys
    import time
    t0 = time.time()
    g = Game(sys.argv[1] if len(sys.argv) > 1 else "us")
    n = len(g.names[0]) + sum(len(a[0]) for a in g.area_names.values())
    print(f"{len(g.maps)} rooms, {n} scripts, {len(g.errors)} errors, {time.time() - t0:.1f}s")
    for e in g.errors[:30]:
        print(" ", e[:200])
    q = collections.Counter()

    def walk(x):
        if isinstance(x, list):
            if len(x) == 2 and x[0] == "?":
                q[x[1][:60]] += 1
            for y in x:
                walk(y)
    for f in g.shared + sum(g.areas.values(), []):
        walk(list(f.scripts.values()))
    print(len(q), "arguments not understood", q.most_common(20))
    print("#if names unknown:", sorted(g.pre.unknown)[:40])
