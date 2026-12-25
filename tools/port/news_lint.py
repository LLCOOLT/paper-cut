#!/usr/bin/env python3
"""The launcher's What's new card against the release notes' Highlights.

The card (kNews, port/settings/features/launcher_onboard.cpp) and the newest
docs/release_notes/<version>.md say the highlights in one wording, so one
translation serves the card and the in-game What's new page:

  - every highlight has its card line, in the notes' order, unless it is in
    NO_PAGE (a fix: there is nothing for a button to open);
  - every card line is a highlight, word for word;
  - every highlight is translated in every language;
  - every card button has an id of its own.

usage: news_lint.py
"""
import glob
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
import whats_new

CARD = os.path.join(ROOT, "port", "settings", "features", "launcher_onboard.cpp")
NOTES = os.path.join(ROOT, "docs", "release_notes")
LANG = os.path.join(ROOT, "port", "assets", "lang")

# highlights that are fixes only
NO_PAGE = {
    "No more crashes at choices, and iPhone plays EU and JP discs.",
}

STRING = r'"(?:[^"\\]|\\.)*"'


def card_lines():
    """[(text, button)] of kNews, and how many buttons the table has"""
    src = open(CARD, encoding="utf-8").read()
    table = re.search(r"const NewsLine kNews\[\] = \{(.*?)\n\};", src, re.S).group(1)
    table = re.sub(r"(?m)^\s*//.*$", "", table)
    found = re.findall(r"\{\s*((?:%s\s*)+),\s*(%s)" % (STRING, STRING), table)
    lines = [("".join(s[1:-1] for s in re.findall(STRING, text)).replace('\\"', '"'), button[1:-1])
             for text, button in found]
    return lines, table.count("##news_")


def translated(code):
    """the English keys of one language's packs"""
    keys = set()
    for path in glob.glob(os.path.join(LANG, code, "*.txt")):
        for block in re.split(r"\n\s*\n", open(path, encoding="utf-8-sig").read().replace("\r\n", "\n")):
            rows = [r for r in block.split("\n") if r and not r.startswith("#")]
            if len(rows) >= 2:
                keys.add(rows[0])
    return keys


def problems():
    names = [f[:-3] for f in os.listdir(NOTES) if re.fullmatch(r"\d+(\.\d+)*\.md", f)]
    version = max(names, key=whats_new.version_key)
    highlights = [text for _, text in whats_new.lines(os.path.join(NOTES, version + ".md"))[1]]
    lines, buttons = card_lines()
    card = [text for text, _ in lines]
    bad = []
    if not highlights:
        bad.append(f"{version}.md has no Highlights")
    if len(lines) != buttons:
        bad.append(f"kNews: {buttons} buttons but {len(lines)} lines read")
    for text in highlights:
        if text not in card and text not in NO_PAGE:
            bad.append(f"highlight of {version}.md without its line in kNews: {text}")
    for text in card:
        if text not in highlights:
            bad.append(f"kNews line that is no highlight of {version}.md: {text}")
    if [t for t in card if t in highlights] != [t for t in highlights if t in card]:
        bad.append(f"kNews is not in the order of {version}.md's Highlights")
    ids = [button.split("##")[-1] for _, button in lines]
    for i in sorted({i for i in ids if ids.count(i) > 1}):
        bad.append(f"kNews: two buttons with the id {i}")
    for code in sorted(os.listdir(LANG)):
        if not os.path.isdir(os.path.join(LANG, code)):
            continue
        keys = translated(code)
        bad += [f"{code}: highlight not translated: {text}" for text in highlights if text not in keys]
    return bad


if __name__ == "__main__":
    found = problems()
    for line in found:
        print(line)
    print(f"news_lint: {len(found)} problems")
    sys.exit(1 if found else 0)
