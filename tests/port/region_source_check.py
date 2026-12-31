#!/usr/bin/env python3
"""What reads right on the American game and wrong on the Japanese one, read from the source (no build, no disc):

- an item's name taken from the item table's `id`, by itemDataTable[...].id or by a pointer to its row. That is the Japanese release's name of the disc's own items; Paper
  Cut's own have an internal one there ("pc_item_160"), which the player then reads. portItemNameText
  (port/include/port/item_wheel.h) is right for every item on every release;
- a plain number for a battle move's icon. From 0x3A on, the icon sheet's numbers differ by release: ICON_150
  (include/icon_ids.h) is each release's own.

  region_source_check.py
"""
import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
VERSIONS = {"VERSION_DEMO_US": 0, "VERSION_DEMO_JP": 1, "VERSION_JP": 2, "VERSION_US": 3, "VERSION_DEMO_US2": 4,
            "VERSION_DEMO_EU": 5, "VERSION_EU": 6}  # include/version.h
ICONS_SAME = 0x3A
# where the id is a name to look a recipe up by, the very choice between the two, or a window no shop opens any more
NOT_SHOWN = [("rels/gor/src/gor_01.c", "id = itemDataTable[item].id;"),
             ("port/src/common/item_wheel_pc.c", "return id >= PORT_ITEM_MIN ?"),
             ("src/event/evt_win.c", "const char* name = itemDataTable[wp->goods[wp->goodsIdx]].id;"),
             ("src/event/evt_win.c", "FontDrawString(36.0f, wp->scroll + (80 - row * 24)"),
             # (the badges' order by name, never drawn; and the row of a badge that isn't one of Paper Cut's own)
             ("src/mario/mario_pouch.c", "const char* ida = a->id;"),
             ("src/mario/mario_pouch.c", "const char* idb = b->id;"),
             ("src/window/win_badge.c", "colB, MSG_PLAIN(item->id));")]


def holds(expr):
    """an #if on the release or the port, as the Japanese game on PC has it; anything else: taken"""
    e = re.sub(r"/\*.*?\*/|//.*", "", expr)
    e = re.sub(r"defined\s*\(?\s*(\w+)\s*\)?", lambda m: "1" if m[1] in ("TARGET_PC", "PORT_MODS") else "0", e)
    e = re.sub(r"\bVERSION\b", "2", e)
    e = re.sub(r"\bVERSION_\w+", lambda m: str(VERSIONS.get(m[0], 9)), e)
    e = e.replace("&&", " and ").replace("||", " or ")
    e = re.sub(r"!(?!=)", " not ", e)
    if re.search(r"[A-Za-z_]\w*", re.sub(r"\b(and|or|not)\b", "", e)):
        return True
    try:
        return bool(eval(e, {"__builtins__": {}}))  # (digits, brackets, comparisons and and/or/not alone)
    except (SyntaxError, TypeError):
        return True


def japanese(text):
    """(line number, line) of what the Japanese game's PC build compiles"""
    stack = []  # [taken before, taken now]
    for n, line in enumerate(text.split("\n"), 1):
        m = re.match(r"\s*#\s*(ifdef|ifndef|if|elif|else|endif)\b(.*)", line)
        if not m:
            if all(now for _, now in stack):
                yield n, line
            continue
        word, rest = m[1], m[2].strip()
        if word in ("if", "ifdef", "ifndef"):
            on = holds(rest) if word == "if" else (rest.split()[0] in ("TARGET_PC", "PORT_MODS")) == (word == "ifdef")
            stack.append([on, on])
        elif stack and word == "elif":
            on = not stack[-1][0] and holds(rest)
            stack[-1] = [stack[-1][0] or on, on]
        elif stack and word == "else":
            stack[-1] = [True, not stack[-1][0]]
        elif stack and word == "endif":
            stack.pop()


def names_taken(line):
    """itemDataTable[ ... ].id, its brackets matched, out of a comment"""
    line = re.sub(r"/\*.*?(\*/|$)|//.*", "", line)
    for m in re.finditer(r"itemDataTable\[", line):
        depth, i = 1, m.end()
        while i < len(line) and depth:
            depth += {"[": 1, "]": -1}.get(line[i], 0)
            i += 1
        if re.match(r"\.id\b", line[i:]):
            return True
    return False


def pointer_names(lines):
    """(line number, line) of an `id` read through an ItemData pointer: x->id, x's nearest declaration above an item's"""
    types = {}
    for n, line in lines:
        code = re.sub(r"/\*.*?(\*/|$)|//.*", "", line)
        for m in re.finditer(r"\b(\w+)\s*\*+\s*(?:const\s+)?(\w+)\s*(?=[;=,)\[])", code):
            types[m[2]] = m[1]
        for m in re.finditer(r"\b(\w+)->id\b(?!\s*=[^=])", code):
            if types.get(m[1]) == "ItemData":
                yield n, line
                break


def sources():
    for top in ("src", "rels", "port/src", "port/settings"):
        for base, dirs, files in os.walk(os.path.join(ROOT, top)):
            dirs.sort()
            for name in sorted(files):
                if name.endswith((".c", ".cpp", ".inc")):
                    yield os.path.join(base, name)


def main():
    bad, seen = [], 0
    for path in sources():
        rel = os.path.relpath(path, ROOT).replace(os.sep, "/")
        text = open(path, encoding="utf-8", errors="replace").read()
        if "itemDataTable" in text and rel != "src/data/item_data.c":
            lines = list(japanese(text))
            for n, line in [x for x in lines if names_taken(x[1])] + list(pointer_names(lines)):
                if "strcmp(" not in line and not any(rel == f and t in line for f, t in NOT_SHOWN):
                    bad.append("%s:%d: an item's name by the item table's id: portItemNameText\n    %s"
                               % (rel, n, line.strip()))
        if rel.startswith("port/") and "BattleWeapon" in text:
            for m in re.finditer(r"\.icon\s*=\s*(0[xX][0-9A-Fa-f]+|\d+)\b", text):
                seen += 1
                if int(m[1], 0) >= ICONS_SAME:
                    bad.append("%s:%d: a move's icon by number (%s): its ICON_* (include/icon_ids.h)"
                               % (rel, text.count("\n", 0, m.start()) + 1, m[1]))
    for line in bad:
        print("FAIL: " + line)
    print("region_source_check: %d failed" % len(bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
