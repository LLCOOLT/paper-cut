#!/usr/bin/env python3
"""Every English text Paper Cut draws through its translation path has a translation in every language
(gen_lang.LANGS), so no player meets an English line in the middle of their own language (0.7.1: eight names, the
Games and mods pages' short names "Star Spirits", "Reunions", ..., Display's "Start on screen" and Modes' "Replay
clock", had none in any language).

The texts (C/C++ under port/, comments left out, adjacent literals joined):
  - the literal given to a translating call: portTr, portTrf, portTrGame, portTrLabel (before its "##"),
    portTrNoPlayAs, portTrGameNoPlayAs, portTrMessage;
  - a settings row's name and help line (portSettingsAddToggle/Choice/Slider/ChoiceOf/Section) and the names of a
    choice's array, as the pages draw them translated;
  - an array given to portTrList;
  - the Start menu's short names for rows (pause_settings_aurora.c kShownAs);
  - the tabs and pages of settings_layout.cpp (TAB, GROUP).
Not checked: names that stay as written in every language (EXEMPT: the languages' own names, Paper Cut, ...).

A text missing from some languages is listed with them, and so is one whose "translation" is still the English
sentence (a placeholder: three or more ordinary lower-case words, so names and titles may stay as written). Japanese counts when ja has it (noto_lacks.py checks that
the JP release can draw it).

  python tools/port/tr_coverage.py [-v]
  exit 0 every text translated everywhere, 1 some missing (each listed)
"""
import argparse
import collections
import glob
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, HERE)
import gen_lang  # noqa: E402

# the same in every language: each language's own name (the language picker), names of things never translated
EXEMPT = {
    "English", "Deutsch", "Français", "Español", "Italiano", "日本語", "Português (Brasil)", "Русский", "Polski",
    "Nederlands", "简体中文", "한국어",
}
CALLS = re.compile(r"\b(portTr|portTrf|portTrGame|portTrLabel|portTrNoPlayAs|portTrGameNoPlayAs|portTrMessage)\(\s*"
                   r"((?:\"(?:[^\"\\\n]|\\.)*\"\s*)+)")
REG = re.compile(r"\bportSettingsAdd(Toggle|Choice|Slider|ChoiceOf|Section)\(")
TRLIST = re.compile(r"\bportTrList\(\s*(\w+)")
LAYOUT = re.compile(r"\b(?:TAB|GROUP)\(\s*\"((?:[^\"\\]|\\.)*)\"")


def strip_comments(src):
    out = []
    i, n = 0, len(src)
    while i < n:
        c = src[i]
        if c == '"' or c == "'":
            j = i + 1
            while j < n and src[j] != c:
                j += 2 if src[j] == "\\" else 1
            out.append(src[i:j + 1])
            i = j + 1
        elif src.startswith("//", i):
            j = src.find("\n", i)
            i = n if j < 0 else j
        elif src.startswith("/*", i):
            j = src.find("*/", i + 2)
            out.append(" ")
            i = n if j < 0 else j + 2
        else:
            out.append(c)
            i += 1
    return "".join(out)


def unquote(lits):
    s = "".join(re.findall(r'"((?:[^"\\]|\\.)*)"', lits))
    try:
        return s.encode("utf-8").decode("unicode_escape").encode("latin-1").decode("utf-8")
    except (UnicodeDecodeError, UnicodeEncodeError):
        return s


def call_args(src, i):
    """the top-level arguments of the call whose '(' ends just before src[i]"""
    depth, cur, out, j, quoted = 0, [], [], i, False
    while j < len(src):
        c = src[j]
        if quoted:
            cur.append(c)
            if c == "\\":
                cur.append(src[j + 1])
                j += 1
            elif c == '"':
                quoted = False
        elif c == '"':
            quoted = True
            cur.append(c)
        elif c in "([{":
            depth += 1
            cur.append(c)
        elif c in ")]}":
            if depth == 0:
                out.append("".join(cur).strip())
                return out
            depth -= 1
            cur.append(c)
        elif c == "," and depth == 0:
            out.append("".join(cur).strip())
            cur = []
        else:
            cur.append(c)
        j += 1
    return out


def array_strings(src, name):
    m = re.search(r"\b" + re.escape(name) + r"\s*\[\s*\w*\s*\]\s*=\s*\{(.*?)\};", src, re.S)
    return [unquote('"%s"' % x) for x in re.findall(r'"((?:[^"\\]|\\.)*)"', m.group(1))] if m else []


def texts():
    """{English: a place it is drawn from}"""
    found = {}
    files = sorted(glob.glob(os.path.join(ROOT, "port", "**", "*.c"), recursive=True) +
                   glob.glob(os.path.join(ROOT, "port", "**", "*.cpp"), recursive=True))
    for path in files:
        rel = os.path.relpath(path, ROOT).replace(os.sep, "/")
        with open(path, encoding="utf-8", errors="replace") as f:
            src = strip_comments(f.read())
        for m in CALLS.finditer(src):
            s = unquote(m.group(2))
            if m.group(1) == "portTrLabel":
                s = s.split("##")[0]
            found.setdefault(s, rel)
        for m in REG.finditer(src):
            a = call_args(src, m.end())
            for x in a[1:3]:
                if x.startswith('"'):
                    found.setdefault(unquote(x), rel)
            choices = a[5] if m.group(1) == "Choice" and len(a) > 5 else a[7] if m.group(1) == "ChoiceOf" and len(a) > 7 else ""
            if re.fullmatch(r"\w+", choices or ""):
                for s in array_strings(src, choices):
                    found.setdefault(s, rel)
        for m in TRLIST.finditer(src):
            for s in array_strings(src, m.group(1)):
                found.setdefault(s, rel)
        if rel.endswith("pause_settings_aurora.c"):
            m = re.search(r"\}\s*kShownAs\[\]\s*=\s*\{(.*?)\};", src, re.S)
            for pair in re.findall(r'\{\s*"(?:[^"\\]|\\.)*"\s*,\s*"((?:[^"\\]|\\.)*)"\s*\}', m.group(1) if m else ""):
                found.setdefault(unquote('"%s"' % pair), rel)
        if "PortSlFriend" in src:
            # Luigi's partners: kText's tag/English pairs (portSlSetMessage, drawn through portTrGameNoPlayAs) and
            # each friend's name and Party tab description (the 0.7.1 Ultra review: 68 of them had no ko, nl, pl,
            # pt-br, ru or zh-hans line, and this check never saw them)
            m = re.search(r"\bkText\s*\[\s*\]\s*=\s*\{(.*?)\bNULL\b", src, re.S)
            for _tag, en in re.findall(r'"((?:[^"\\]|\\.)*)"\s*,\s*"((?:[^"\\]|\\.)*)"', m.group(1) if m else ""):
                found.setdefault(unquote('"%s"' % en), rel)
            for m in re.finditer(r"\bstatic const PortSlFriend \w+ = \{", src):
                a = call_args(src, m.end())
                for x in (a[2], a[4]) if len(a) > 4 else ():
                    if x.startswith('"'):
                        found.setdefault(unquote(x), rel)
        if rel.endswith("settings_layout.cpp"):
            for m in LAYOUT.finditer(src):
                found.setdefault(unquote('"%s"' % m.group(1)), rel)
    return found


def problems():
    tables = {code: gen_lang.read(code) for code in gen_lang.LANGS}
    out = []
    for english, where in sorted(texts().items()):
        if english in EXEMPT or not re.search(r"[A-Za-z]{2}", english.replace("%s", "").replace("%d", "")):
            continue
        if re.fullmatch(r"\{[A-Z_0-9]+\}", english):  # a button glyph alone ({START})
            continue
        missing = [code for code in gen_lang.LANGS if english not in tables[code]]
        if missing:
            out.append(f"{where}: {english[:70]!r} has no {', '.join(missing)}")
        # an English placeholder: the "translation" is the English sentence itself (names and titles stay as written:
        # only a text with three or more ordinary lower-case words counts)
        if len(re.findall(r"(?<![A-Za-z'])[a-z]{3,}\b", english)) >= 3:
            same = [code for code in gen_lang.LANGS if tables[code].get(english) == english]
            if same:
                out.append(f"{where}: {english[:70]!r} is still the English in {', '.join(same)}")
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("-v", action="store_true")
    ap.parse_args()
    bad = problems()
    for line in bad:
        print(line)
    print(f"tr_coverage: {len(bad)} text(s) missing a translation" if bad else "tr_coverage: ok")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
