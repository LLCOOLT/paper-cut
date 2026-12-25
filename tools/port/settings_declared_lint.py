#!/usr/bin/env python3
"""Every setting the game's code reads is declared in every build that has that code, and a key a test row or a preset
sets exists.

portSettingsFind (and portGameplus, portQol, a file's own on(key)... which end in it) gives NULL / 0 for a key nobody
declared. The headless build has no settings pages (port/settings), so a rule declared only by its page is always off
there and a row that turns it on passes without it: nine of 0.7.1's battle rules went that way. This lint (ctest
settings_declared_lint) reads the sources of each build kind (headless; aurora; touch: aurora's and port/touch) and
fails on:
  read      a key read by code of a build kind that doesn't declare it
  row       a test row (tests/port/testpass) that sets a key ("settings", $TTYD_SET_<key>, an input's "setting KEY V")
            that no build kind has, or that its own build kind ("backend") doesn't declare
  preset    a key in the presets' tables that Aurora doesn't declare
Known, decided cases are in tools/port/settings_declared_lint.txt, one a line: "read KEY FILE" (a read that is right
without the setting), "row KEY ROW..." (those rows alone: an old release's key that upgrade rows write), each with why
after "#".

It sees text only, not what runs: a declaration that is only reached later than the read isn't found.

  python tools/port/settings_declared_lint.py [repo root] [--ref REF] [--rows KIND] [--all]
    --ref REF     the tree of that commit or branch, read from git (nothing checked out)
    --rows KEYS   instead: the rows whose own build kind is headless that set one of these keys (comma-separated)
    --backend K   with --rows: rows of that kind (headless, aurora) or any
    --all         the known cases too
"""
import argparse
import io
import json
import os
import re
import subprocess
import tarfile

KNOWN = "tools/port/settings_declared_lint.txt"
ROWS = "tests/port/testpass"
TOPS = ("port/src", "port/settings", "port/include", "port/archipelago", "port/mods", "port/touch", "rels", "src", ROWS,
        KNOWN)
KEY = r"[a-z][a-z0-9]*(?:_[a-z0-9]+)*"
KEY_RE = re.compile(KEY + r"\Z")
STR = re.compile(r'"((?:[^"\\\n]|\\.)*)"')
# the readers everything else ends in, and the declarers: name -> which argument is the key
READERS = {"portSettingsFind": 0}
DECLARERS = {"portSettingsDeclare": 0, "portSettingsUpgradeOnce": 0}
# port/src/aurora files the headless build has too, and headless/settings files Aurora has (CMakeLists.txt)
HEADLESS_ALSO = ("port/src/aurora/story_test_aurora.c", "port/src/aurora/versus_cpu_aurora.c",
                 "port/settings/settings_layout.cpp", "port/settings/build_id.cpp")
FIELDS = {"headless": "port/src/headless/platform/headless.c", "aurora": "port/src/aurora/settings_aurora.c"}
PRESETS = ("port/settings/features/enhancement_presets.cpp", "port/settings/features/remake_rules.inc",
           "port/settings/features/badge_presets.cpp", "port/settings/features/remaster.cpp")
KINDS = ("headless", "aurora", "touch")
NOT_FUNCTIONS = {"if", "for", "while", "switch", "return", "sizeof", "defined", "else", "do", "catch"}


def in_kind(path, kind):
    if path in HEADLESS_ALSO:
        return True
    if path.startswith(("port/src/common/", "port/archipelago/", "rels/", "src/", "port/include/")):
        return True
    if kind == "headless":
        return path.startswith("port/src/headless/")
    if path.startswith("port/touch/"):
        return kind == "touch"
    return path.startswith(("port/src/aurora/", "port/settings/", "port/mods/"))


def tree(root, ref):
    """path -> text"""
    out = {}
    if ref:
        tops = [t for t in TOPS if subprocess.run(["git", "-C", root, "cat-file", "-e", f"{ref}:{t}"],
                                                  stderr=subprocess.DEVNULL).returncode == 0]
        raw = subprocess.run(["git", "-C", root, "archive", ref, *tops], check=True, stdout=subprocess.PIPE).stdout
        with tarfile.open(fileobj=io.BytesIO(raw)) as t:
            for m in t:
                if m.isfile() and wanted(m.name):
                    out[m.name] = t.extractfile(m).read().decode("utf-8", "replace")
        return out
    for top in TOPS:
        at = os.path.join(root, top)
        files = [at] if os.path.isfile(at) else [os.path.join(r, x) for r, _, fs in os.walk(at) for x in fs]
        for f in files:
            rel = os.path.relpath(f, root).replace(os.sep, "/")
            if wanted(rel):
                with open(f, encoding="utf-8", errors="replace") as h:
                    out[rel] = h.read()
    return out


def wanted(rel):
    return rel == KNOWN or rel.endswith(".json") if rel.startswith((ROWS, "tools/")) else \
        rel.endswith((".c", ".cpp", ".h", ".hpp", ".inc"))


def no_comments(s):
    """comments blanked, lines and strings kept"""
    return re.sub(r'"(?:[^"\\\n]|\\.)*"|\'(?:[^\'\\\n]|\\.)*\'|/\*.*?\*/|//[^\n]*',
                  lambda m: m.group(0) if m.group(0)[0] in "\"'" else re.sub(r"[^\n]", " ", m.group(0)), s, flags=re.S)


def for_kind(s, kind):
    """without the lines of the other backend's (#ifdef TTYD_BACKEND_AURORA and its #else, PORT_MODS as it goes)"""
    if "TTYD_BACKEND_AURORA" not in s:
        return s
    aurora = kind != "headless"
    out, stack = [], []
    for line in s.split("\n"):
        d = re.match(r"\s*#\s*(if|ifdef|ifndef|elif|else|endif)\b(.*)", line)
        if d:
            w, rest = d.group(1), d.group(2).strip()
            if w in ("if", "ifdef", "ifndef"):
                on = None
                if re.fullmatch(r"(defined)?\s*\(?\s*TTYD_BACKEND_AURORA\s*\)?", rest):
                    on = aurora != (w == "ifndef")
                elif re.fullmatch(r"!\s*(defined)?\s*\(?\s*TTYD_BACKEND_AURORA\s*\)?", rest):
                    on = not aurora
                stack.append(on)
            elif w == "elif" and stack:
                stack[-1] = None if stack[-1] is not True else False
            elif w == "else" and stack:
                stack[-1] = None if stack[-1] is None else not stack[-1]
            elif w == "endif" and stack:
                stack.pop()
            out.append("")
        else:
            out.append("" if False in stack else line)
    return "\n".join(out)


def close(s, i):
    """the index after the bracket that closes the one at i"""
    pair = {"(": ")", "{": "}", "[": "]"}[s[i]]
    n = 0
    for m in re.compile(r'"(?:[^"\\\n]|\\.)*"|\'(?:[^\'\\\n]|\\.)*\'|[%s%s]' % (re.escape(s[i]), re.escape(pair))).finditer(s, i):
        c = m.group(0)
        n += (c == s[i]) - (c == pair)
        if n == 0:
            return m.end()
    return len(s)


def args_of(s, i):
    """the arguments of the call whose ( is at i"""
    inner, out, depth, last = s[i + 1:close(s, i) - 1], [], 0, 0
    for m in re.finditer(r'"(?:[^"\\\n]|\\.)*"|\'(?:[^\'\\\n]|\\.)*\'|[()\[\]{},]', inner):
        c = m.group(0)
        if c in "([{":
            depth += 1
        elif c in ")]}":
            depth -= 1
        elif c == "," and depth == 0:
            out.append(inner[last:m.start()].strip())
            last = m.end()
    out.append(inner[last:].strip())
    return out


DEF = re.compile(r"^[ \t]*(static[ \t]+)?(?:[A-Za-z_][\w:<>]*[ \t*&]+)+([A-Za-z_]\w*)\(", re.M)


class Source:
    def __init__(self, path, text):
        self.path, self.text = path, text
        self.defs = []  # (name, is static, params, body)
        for m in DEF.finditer(text):
            if m.group(2) in NOT_FUNCTIONS:
                continue
            end = text.find(")", m.end())
            while end >= 0 and text.count("(", m.end(), end) > text.count(")", m.end(), end):
                end = text.find(")", end + 1)
            after = re.compile(r"\s*(?:const\s*)?\{").match(text, end + 1) if end >= 0 else None
            given = text[m.end():end]
            if not after or not ("char" in given or "string" in given):
                continue
            params = [(re.search(r"(\w+)\s*(?:\[\])?$", p.strip()) or [None, ""])[1] for p in given.split(",")]
            self.defs.append((m.group(2), bool(m.group(1)) or path.endswith(".cpp"), params,
                              text[after.end() - 1:close(text, after.end() - 1)]))
        self.calls = {}

    def call(self, name):
        """[(offset, args)] of name( in this file"""
        if name not in self.calls:
            found = []
            if name in self.text:
                for m in re.finditer(r"(?<![\w.>])%s\s*\(" % re.escape(name), self.text):
                    found.append((m.start(), args_of(self.text, m.end() - 1)))
            self.calls[name] = found
        return self.calls[name]

    def line(self, at):
        return self.text.count("\n", 0, at) + 1


class Build:
    """the sources of one build kind: the keys it declares and the ones it reads"""

    def __init__(self, files, kind):
        self.src = [Source(p, for_kind(t, kind)) for p, t in files.items() if in_kind(p, kind)]
        self.consts = {}
        for s in self.src:
            for m in re.finditer(r'#\s*define\s+(\w+)\s+"(%s)"' % KEY, s.text):
                self.consts[m.group(1)] = m.group(2)
        self.readers, self.declarers = self.wrappers()
        self.declared, self.patterns = {}, []
        for s in self.src:
            for name, at in self.of(self.declarers, s).items():
                for off, args in s.call(name):
                    if at < len(args):
                        for k in self.keys(s, args[at], off, True):
                            self.declared.setdefault(k, "%s:%d" % (s.path, s.line(off)))
        self.read = []  # (key, path, line)
        for s in self.src:
            for name, at in self.of(self.readers, s).items():
                for off, args in s.call(name):
                    if at < len(args):
                        for k in self.keys(s, args[at], off, False):
                            self.read.append((k, s.path, s.line(off)))

    @staticmethod
    def of(table, s):
        """the names of a table as seen from a file: everybody's and the file's own"""
        return {n: at for (n, p), at in table.items() if p in (None, s.path)}

    def wrappers(self):
        """a function that hands its own key on to a reader is a reader; to a declarer (declared as it is read), one"""
        readers = {(n, None): a for n, a in READERS.items()}
        declarers = {(n, None): a for n, a in DECLARERS.items()}
        while True:
            more = 0
            for s in self.src:
                rd, dc = self.of(readers, s), self.of(declarers, s)
                for name, own, params, body in s.defs:
                    where = (name, s.path if own else None)
                    if name in READERS or name in DECLARERS or where in declarers:
                        continue
                    for table, names in ((declarers, dc), (readers, rd)):
                        if where in table:
                            continue
                        for m in re.finditer(r"(?<![\w.>])(%s)\s*\(" % "|".join(names), body):
                            args = args_of(body, m.end() - 1)
                            at = names[m.group(1)]
                            if at < len(args) and args[at] and args[at] in params:
                                table[where] = params.index(args[at])
                                if table is declarers:
                                    readers.pop(where, None)
                                more += 1
                                break
                        if where in declarers:
                            break
            if not more:
                return readers, declarers

    def keys(self, s, arg, off, declaring):
        """the keys an argument can be"""
        lits = STR.findall(arg)
        if lits and "+" not in arg:
            return [k for k in lits if KEY_RE.match(k)]
        if lits:  # ("mode_on_" + id)
            if declaring:
                self.patterns.append(re.compile("(?:%s.*|.*%s)$" % (re.escape(lits[0]), re.escape(lits[-1]))))
            return []
        name = re.match(r"\W*(\w+)", arg)
        name = name.group(1) if name else ""
        if name == "portLabAt":  # (a feature's own switch: lab_<id> of settings_layout.cpp's kLabs)
            return ["lab_" + k for k in re.findall(r'\b(?:LAB|FEATURE|TAG)\(\s*"(%s)"' % KEY, s.text)]
        if not declaring and re.search(r"\]\s*(?:\.|->)", arg):
            return []  # (a table with other names beside its keys: discover_pc.c's kInfo)
        if name in self.consts:
            return [self.consts[name]]
        c = re.search(r'\b%s(?:\[\])?\s*=\s*"(%s)"' % (re.escape(name), KEY), s.text) if name else None
        if c:
            return [c.group(1)]
        t = re.search(r"\b%s\s*(?:\[[^\]]*\]\s*)+=\s*\{" % re.escape(name), s.text) if name else None
        if t:
            body = s.text[t.end() - 1:close(s.text, t.end() - 1)]
            found = [k for k in STR.findall(body) if KEY_RE.match(k)]
            found += [v for n, v in self.consts.items() if re.search(r"\b%s\b" % n, body)]
            return found
        if declaring and not self.param(s, name, off):
            # a loop's t.key, a made name: every key-like string of the file, and its formats
            for f in STR.findall(s.text):
                if "%" in f and re.fullmatch(r"[a-z0-9_%.]*", f) and re.search(r"[a-z]{2,}_|_[a-z]{2,}", f):
                    self.patterns.append(re.compile(re.sub(r"%[0-9.]*[a-z]", "[a-z0-9_]+", f) + r"\Z"))
            return [k for k in STR.findall(s.text) if KEY_RE.match(k)] + \
                   [v for n, v in self.consts.items() if re.search(r"\b%s\b" % n, s.text)]
        return []

    @staticmethod
    def param(s, name, off):
        """the argument is the key a wrapper was given (its callers say which)"""
        before = s.text[:off]
        return any(name in p and b in s.text and s.text.find(b) <= off < s.text.find(b) + len(b)
                   for _, _, p, b in s.defs if name in p) and bool(before)

    def has(self, k):
        return k in self.declared or any(p.match(k) for p in self.patterns)


def fields(files, kind):
    text = files.get(FIELDS[kind], "")
    m = re.search(r"\b(?:sFields|kFields)\[\]\s*=\s*\{", text)
    return set(re.findall(r'\{\s*(?:\w+,\s*)?"(%s)"' % KEY, text[m.end() - 1:close(text, m.end() - 1)])) if m else set()


def row_games(s):
    """[(kinds, keys it sets)] of a row: its own game's; or each online player's, and what the row gives them all, which
    is right when one of them has it"""
    def sets(d):
        out = [k for k, v in (d.get("settings") or {}).items() if v is not None]
        out += [k[9:] for k in (d.get("env") or {}) if k.startswith("TTYD_SET_")]
        for i in d.get("input") or []:
            for line in str(i).split("\n"):
                m = re.match(r"\s*setting\s+([a-z]\w*)\s+-?\d", line)
                if m:
                    out.append(m.group(1))
        return out
    online = (s.get("online") or {}).get("players") or []
    own, base = sets(s), s.get("backend")
    if online:
        each = [("headless" if (p.get("backend") or base or "headless") == "headless" else "aurora", sets(p))
                for p in online]
        return [({k}, keys) for k, keys in each] + [({k for k, _ in each}, own)]
    return [({"headless" if base == "headless" else "aurora"}, own)]


def main():
    here = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    a = argparse.ArgumentParser(description="settings read, set or preset that a build doesn't declare")
    a.add_argument("root", nargs="?", default=here)
    a.add_argument("--ref")
    a.add_argument("--rows")
    a.add_argument("--backend", default="headless")
    a.add_argument("--all", action="store_true")
    a = a.parse_args()
    files = tree(a.root, a.ref)
    rows = {}
    for p in sorted(files):
        if p.startswith(ROWS):
            try:
                rows[p] = json.loads(files[p])
            except ValueError:
                continue  # (testpass_lint's)
    rows = {p: s for p, s in rows.items() if isinstance(s, dict)}
    if a.rows:
        want = set(a.rows.split(","))
        for p, s in rows.items():
            hit = sorted({k for kinds, ks in row_games(s) if a.backend in kinds | {"any"} for k in ks} & want)
            if hit:
                print("%s: %s" % (os.path.basename(p)[:-5], " ".join(hit)))
        return 0
    # (a game file with nothing of the port's in it reads no setting)
    code = {p: no_comments(t) for p, t in files.items()
            if not p.startswith((ROWS, "tools/")) and (p.startswith("port/") or re.search(r"\bport[A-Z]", t))}
    fixed = {k: fields(code, k) for k in FIELDS}
    fixed["touch"] = fixed["aurora"]
    builds = {}
    for kind in KINDS:
        builds[kind] = Build(code, kind)
    if len(builds["headless"].declared) < 200 or len(builds["aurora"].read) < 200 or not all(fixed.values()):
        print("settings_declared_lint: read too little (%d, %d)" % (len(builds["headless"].declared),
                                                                    len(builds["aurora"].read)))
        return 1
    known = {}
    for line in files.get(KNOWN, "").splitlines():
        w = line.split("#")[0].split()
        if w:
            known[tuple(w)] = 0
    bad = []

    def say(key, text):
        if key in known:
            known[key] += 1
            if not a.all:
                return
        bad.append(text)

    reads = set()
    for kind, b in builds.items():
        for k, path, line in b.read:
            if not b.has(k):
                reads.add((k, path, line))
    for key, path, line in sorted(reads, key=lambda x: (x[1], x[2], x[0])):
        where = ", ".join(k for k in KINDS if builds[k].has(key)) or "no build"
        if key in fixed["aurora"]:
            where += "; a fixed field: portSettingsFieldValue"
        say(("read", key, path), "read: %s:%d: %s (declared in %s)" % (path, line, key, where))
    for p in PRESETS:
        text = code.get(p, "")
        for m in re.finditer(r'(?:\{|REMAKE_RULE\()\s*"(%s)"\s*,\s*-?[\w(]' % KEY, text):
            k = m.group(1)
            if "_" in k and not builds["aurora"].has(k) and k not in fixed["aurora"]:
                say(("preset", k), "preset: %s:%d: %s (no such setting)" % (p, text.count("\n", 0, m.start()) + 1, k))
    made = set()  # a choice made of other settings (portSettingsAddChoiceOf): no value of its own to set
    for s in builds["touch"].src:
        for _, args in s.call("portSettingsAddChoiceOf"):
            if len(args) > 4:
                made |= set(STR.findall(args[4]))
    lost = {}
    for p, s in rows.items():
        for kinds, ks in row_games(s):
            for k in ks:
                # (Aurora's fixed fields, its window and picture, are nothing headless; a touch key's rows run on touch)
                if k not in fixed["aurora"] and \
                        not any(builds["headless" if x == "headless" else "touch"].has(k) for x in kinds):
                    why = "not in headless" if builds["touch"].has(k) else \
                        "a choice made of other settings" if k in made else "no such setting"
                    lost.setdefault((k, why), set()).add(os.path.basename(p)[:-5])
    for (k, why), names in sorted(lost.items()):
        rest = names - {r for w in known if w[:2] == ("row", k) for r in w[2:]}
        for w in known:
            if w[:2] == ("row", k):
                known[w] += len(names & set(w[2:])) == len(w[2:])
        if not a.all:
            names = rest
        if not names:
            continue
        names = sorted(names)
        say(("row", k), "row: %s (%s): %d row(s): %s" % (
            k, why, len(names), " ".join(names if a.all else names[:6]) + ("" if a.all or len(names) < 7 else " ...")))
    if not a.all:
        for k, n in known.items():
            if not n:
                bad.append("%s: \"%s\" isn't needed any more" % (KNOWN, " ".join(k)))
    for b in bad:
        print(b)
    print("settings_declared_lint: %s (declared: %s; %d rows)" % (
        "%d problems" % len(bad) if bad else "OK",
        ", ".join("%s %d" % (k, len(builds[k].declared)) for k in KINDS), len(rows)))
    return 1 if bad else 0


if __name__ == "__main__":
    raise SystemExit(main())
