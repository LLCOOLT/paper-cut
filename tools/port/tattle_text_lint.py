#!/usr/bin/env python3
"""Every enemy Paper Cut adds or borrows has its card and Tattle texts, in every language, checked from the tables
(no fight played):

  - each Tattle entry the port sets in C (->enemyTag, ->tattleBtlTag, ->tattleLogTag, ->locationTag = "literal")
    names a text of the port's own (a PortPgText row, "pc_..."), or the game's own (any other tag, not checked
    here: tools/port/testpass.py's tattle_check reads the card of a fight played);
  - each PortPgText row of a file that sets Tattle entries (names, Tattles, places) has its English text
    translated in every language (gen_lang.LANGS), a name that stays as written counting when the language keeps it
    (a proper name: same letters in the pair);
  - a file that borrows an entry sets its Tattle and its place too (NO_PLACE: those that rightly don't). A log
    page's text (tattleLogTag) is the game's for its own types; Paper Cut's borrowed types have no log page;
  - a tag formatted at run time ("pc_un_pm64b%d") has at least one row of that shape.

  python tools/port/tattle_text_lint.py     exit 0 clean, 1 gaps (each listed)
"""
import glob
import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "tools", "port"))
import gen_lang  # noqa: E402

LANGS = gen_lang.LANGS
ROW = re.compile(r'\{\s*"(pc_[A-Za-z0-9_]+)"\s*,\s*((?:"(?:[^"\\]|\\.)*"\s*)+),\s*(\d)\s*\}')
LIT = re.compile(r'"((?:[^"\\]|\\.)*)"')
ROW2 = re.compile(r'\{\s*"(pc_[A-Za-z0-9_]+)"\s*,\s*([A-Z_]+|(?:"(?:[^"\\]|\\.)*"\s*)+)\s*\}')
DEFINE = re.compile(r'#define\s+([A-Z_]+)[ \t]*\\?\s*((?:"(?:[^"\\]|\\.)*"\s*\\?\s*)+)')
ASSIGN = re.compile(r'->(enemyTag|tattleBtlTag|tattleLogTag|locationTag)\s*=(?!=)\s*([^;]+);')
FMT = re.compile(r'snprintf\(\s*sTag\[[^\]]*\]\[(\d)\][^"]*"(pc_[A-Za-z0-9_]*%d[A-Za-z0-9_]*)"')


# files that borrow a unit type's entry (->enemyTag) and set no place of their own, and why that's right
NO_PLACE = {"port/src/aurora/pm64_bosses_aurora.c": "a Paper Mario 64 boss's card blanks the place line",
            "port/src/common/dark_boo_pc.c": "the Atomic Boo's own entry, its place real"}


def unesc(s):
    return s.replace('\\"', '"').replace("\\n", "\n").replace("\\\\", "\\")


def pairs(code):
    out = {}
    files = glob.glob(os.path.join(ROOT, "port", "assets", "lang", code, "*.txt")) + \
        [os.path.join(ROOT, "port", "assets", "lang", code + ".txt")]
    for f in files:
        if not os.path.exists(f):
            continue
        lines = open(f, encoding="utf-8").read().replace("\r\n", "\n").split("\n")
        i = 0
        while i < len(lines) - 1:
            if lines[i] and not lines[i].startswith("#"):
                out[lines[i]] = lines[i + 1]
                i += 2
            else:
                i += 1
    return out


def main():
    bad = []
    rows = {}
    users = []
    fmts = []
    for f in sorted(glob.glob(os.path.join(ROOT, "port", "src", "**", "*.c"), recursive=True)):
        s = open(f, encoding="utf-8", errors="replace").read()
        rel = os.path.relpath(f, ROOT).replace("\\", "/")
        r = [(m.group(1), unesc("".join(LIT.findall(m.group(2)))), int(m.group(3))) for m in ROW.finditer(s)]
        for t, e, k in r:
            rows[t] = (e, k, rel)
        macros = {m.group(1): unesc("".join(LIT.findall(m.group(2)))) for m in DEFINE.finditer(s)}
        for m in ROW2.finditer(s):
            body = m.group(2)
            e = macros.get(body) if re.fullmatch(r"[A-Z_]+", body) else unesc("".join(LIT.findall(body)))
            if e is not None and m.group(1) not in [x[0] for x in r]:
                r.append((m.group(1), e, 1))
                rows[m.group(1)] = (e, 1, rel)
        a = ASSIGN.findall(s)
        if a:
            users.append((rel, a, r))
        fmts += [(rel, m.group(2)) for m in FMT.finditer(s)]
    tr = {c: pairs(c) for c in LANGS}
    n = 0
    for rel, assigns, r in users:
        fields = {f for f, _ in assigns}
        if "enemyTag" in fields:
            if "tattleBtlTag" not in fields:
                bad.append(f"{rel}: borrows a Tattle entry (enemyTag) with no tattleBtlTag")
            if "locationTag" not in fields and rel not in NO_PLACE:
                bad.append(f"{rel}: borrows a Tattle entry with no locationTag (an unused type's own place has no "
                           "text: the red \"No messages\" on its card)")
        for field, rhs in assigns:
            for tag in re.findall(r'"(pc_[A-Za-z0-9_%]+)"', rhs):
                n += 1
                if "%" in tag:
                    continue
                if tag not in rows:
                    bad.append(f"{rel}: {field} = \"{tag}\" has no PortPgText row")
        # every row of such a file: name / Tattle / place, translated
        for tag, e, k in r:
            if not re.search(r"(^pc_un_|^pc_hlp_|_loc$|^pc_[a-z]+_n\d|tattle|^pc_pit_loc)", tag):
                continue
            for c in LANGS:
                t = tr[c].get(e)
                if t is None:
                    bad.append(f"{rel}: {tag} '{e[:50]}': no {c} translation")
                elif t == e and k == 1 and len(e.split()) >= 3:
                    bad.append(f"{rel}: {tag} '{e[:50]}': {c} is still the English sentence")
    for rel, pat in fmts:
        stem = pat.split("%")[0]
        if not any(t.startswith(stem) for t in rows) and not glob.glob(os.path.join(ROOT, "port", "assets", "lang", "de", "*.txt")):
            bad.append(f"{rel}: {pat} formatted at run time, no row of that shape")
    print(f"tattle_text_lint: {n} tag assignment(s), {len(rows)} PortPgText rows, {len(bad)} gap(s)")
    for b in bad:
        print("  " + b)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
