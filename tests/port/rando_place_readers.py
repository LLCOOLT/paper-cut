#!/usr/bin/env python3
"""rando_place_readers: what reads the item at every place of the randomizer, from the game's own scripts.

A found partner's id is past 0x200, and the Shine Sprite blocks and the star panels cut such ids off: the partner was
gone, the place marked as found. So, for each kind of place and each kind of find (Paper Cut badge, own badge, linked
badge, partner, Crystal Star, plain item):
  arrives: every place the generator puts a find in is a word of a script or a table (ttyd_ap_data.h). The script's
    source is walked to that word, and the function that reads it must be one of READERS, whose own source is searched
    for a comparison that would cut an item id off below PORT_ITEM_END;
  is counted: a block's or panel's flag in that same command must be the flag the randomizer looks the place up by.

  python tests/port/rando_place_readers.py <rando_finds_solve program> [--list]
The program gives the finds' places over many seeds (--list). US's places; the scripts are the same source on JP and EU.
"""
import collections
import os
import re
import subprocess
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
VERSION = {"VERSION_DEMO_US": 0, "VERSION_DEMO_JP": 1, "VERSION_JP": 2, "VERSION_US": 3, "VERSION_DEMO_US2": 4,
           "VERSION_DEMO_EU": 5, "VERSION_EU": 6, "VERSION": 3, "TARGET_PC": 1}


def read(path):
    with open(os.path.join(ROOT, path), encoding="utf-8", errors="replace") as f:
        return f.read()


def condition(expr):
    expr = re.sub(r"/\*.*?\*/|//.*", "", expr)
    expr = re.sub(r"defined\s*\(?\s*(\w+)\s*\)?", lambda m: str(int(m.group(1) in VERSION)), expr)
    expr = re.sub(r"\b[A-Za-z_]\w*\b", lambda m: str(VERSION.get(m.group(0), 0)), expr)
    return bool(eval(expr.replace("&&", " and ").replace("||", " or ").replace("!=", "\0").replace("!", " not ")
                     .replace("\0", "!=")))


def preprocessed(text):
    """the lines a US PC build compiles, comments out"""
    text = re.sub(r"/\*.*?\*/", lambda m: "\n" * m.group(0).count("\n"), text, flags=re.S)
    out, stack = [], []
    for line in text.split("\n"):
        s = line.strip()
        m = re.match(r"#\s*(ifdef|ifndef|if|elif|else|endif)\b(.*)", s)
        if m:
            kind, rest = m.groups()
            if kind in ("if", "ifdef", "ifndef"):
                on = condition(rest) if kind == "if" else (rest.split()[0] in VERSION) == (kind == "ifdef")
                stack.append([on, on])
            elif kind == "elif":
                stack[-1][0] = not stack[-1][1] and condition(rest)
                stack[-1][1] = stack[-1][1] or stack[-1][0]
            elif kind == "else":
                stack[-1][0] = not stack[-1][1]
            else:
                stack.pop()
            continue
        if s.startswith("#") or not all(on for on, _ in stack):
            continue
        out.append(re.sub(r'//(?=(?:[^"]*"[^"]*")*[^"]*$).*', "", line))
    return "\n".join(out)


def split_args(text):
    args, depth, cur, quoted = [], 0, "", False
    for i, c in enumerate(text):
        if c == '"' and text[i - 1] != "\\":
            quoted = not quoted
        if not quoted:
            if c in "([{":
                depth += 1
            elif c in ")]}":
                depth -= 1
            elif c == "," and depth == 0:
                args.append(cur.strip())
                cur = ""
                continue
        cur += c
    if cur.strip():
        args.append(cur.strip())
    return args


def commands(body):
    """(name, arguments) of each script command, in order"""
    i, out = 0, []
    while True:
        m = re.compile(r"[A-Za-z_]\w*").search(body, i)
        if not m:
            return out
        name, i = m.group(0), m.end()
        j = i
        while j < len(body) and body[j] in " \t\n":
            j += 1
        if j < len(body) and body[j] == "(":
            depth, k, quoted = 0, j, False
            while True:
                c = body[k]
                if c == '"' and body[k - 1] != "\\":
                    quoted = not quoted
                if not quoted:
                    depth += (c == "(") - (c == ")")
                    if depth == 0:
                        break
                k += 1
            out.append((name, split_args(body[j + 1:k])))
            i = k + 1
        else:
            out.append((name, []))


SOURCES = {}


def sources(area):
    if area not in SOURCES:
        folder = {"tou": ["rels/tou2/src", "rels/tou/src"]}.get(area, ["rels/%s/src" % area, "rels/%s/src/window" % area])
        SOURCES[area] = {}
        for d in folder:
            for f in sorted(os.listdir(os.path.join(ROOT, d))) if os.path.isdir(os.path.join(ROOT, d)) else []:
                if f.endswith(".c"):
                    SOURCES[area].setdefault(f[:-2], d + "/" + f)
    return SOURCES[area]


TEXTS = {}


def word_reader(target, area, offset):
    """the command holding the word at offset (bytes, 8 a word) of a script: (name, arguments, argument, the rest)"""
    unit, label = target.split("::")
    files = sources(area)
    if unit not in files:
        return None, "no source %s" % unit
    if unit not in TEXTS:
        TEXTS[unit] = preprocessed(read(files[unit]))
    text = TEXTS[unit]
    m = re.search(r"EVT_BEGIN\(\s*%s\s*\)" % re.escape(label), text)
    if not m:
        return None, "no script %s" % label
    end = text.index("EVT_END", m.end())
    at, want = 0, offset // WORD
    script = commands(text[m.end():end])
    for n, (name, args) in enumerate(script):
        size = 1 + len(args)
        if want < at + size:
            if want == at:
                return None, "a command's own word (%s)" % name
            return (name, args, want - at - 1, script[n + 1:]), ""
        at += size
    return None, "past the end (%d words, %d asked)" % (at, want)


WORD = 8


def tables():
    text = read("port/archipelago/ttyd_ap_data.h")
    targets, locations = [], []
    block = re.search(r"static const TtydApTarget kTtydApTargets\[\] = \{(.*?)\n\};", text, re.S).group(1)
    use = block
    if "#if" in block:
        parts = re.split(r"\n?#(?:if|elif|else|endif)[^\n]*\n?", block)
        heads = re.findall(r"#(if|elif|else|endif)([^\n]*)", block)
        for (kind, rest), part in zip(heads, parts[1:]):
            if kind == "else" or "G8ME01" in rest:
                use = part
                break
    for m in re.finditer(r'\{"([^"]*)", "([^"]*)", (\w+), (\w+), (\d+), (\d+), (\w+)\}', use):
        targets.append((m.group(1), m.group(2), int(m.group(3), 0), m.group(4), int(m.group(6))))
    block = re.search(r"static const TtydApLocation kTtydApLocations\[\] = \{(.*?)\n\};", text, re.S).group(1)
    for m in re.finditer(r'\{(\d+), "((?:[^"\\]|\\.)*)", (\d+), (\d+), (\d+), ([^,]+), (\d+), (\d+), (\d+)\}', block):
        locations.append((int(m.group(1)), m.group(2), int(m.group(3)), int(m.group(4)), int(m.group(7)), int(m.group(8)),
                          int(m.group(9))))
    return targets, locations


# what reads an item, and the argument it is: (its file, its body's start, the argument of the place's flag or None)
READERS = {
    ("evt_item_entry", 1): ("src/event/evt_item.c", ["USER_FUNC(evt_item_entry)"], 6),
    ("evt_mobj_powerupblk", 4): ("src/event/evt_mobj.c", ["USER_FUNC(evt_mobj_powerupblk)", "powerupblkItem(MapObjectEntry"], 5),
    ("evt_mobj_badgeblk", 4): ("src/event/evt_mobj.c", ["USER_FUNC(evt_mobj_badgeblk)"], 6),
    ("evt_mobj_brick", 4): ("src/event/evt_mobj.c", ["USER_FUNC(evt_mobj_brick)"], 7),
    ("evt_mobj_kururing_floor", 5): ("src/event/evt_mobj.c", ["USER_FUNC(evt_mobj_kururing_floor)"], 6),
    ("evt_pouch_add_item", 0): ("src/event/evt_pouch.c", ["USER_FUNC(evt_pouch_add_item)"], None),
}
# places whose own scene asks for the item (portOpenPartnerReward, portOpenChestReward), not a word of a script: it is
# made by evt_item_entry from a variable (open_world_pc.c's open_lecture_item, the four chests' scripts)
SCENES = {**{v: "a partner's scene" for v in (55, 56, 57, 58, 59, 111, 112)}, **{v: "a black chest" for v in (2, 3, 4, 5)}}
# what every one of them ends in
COMMON = [("src/driver/itemdrv.c", ["PORT_HOOKABLE(itemEntry)(", "itemGetPouch(ItemEntry"]),
          ("src/mario/mario_pouch.c", ["PORT_HOOKABLE(pouchGetItem)("]),
          ("port/src/common/rando_finds_pc.c", ["static void itemName("])]  # (the importance notice)


def body(path, start):
    text = preprocessed(read(path))
    i = text.find(start)
    while i >= 0:
        brace, semi = text.find("{", i), text.find(";", i)
        if brace >= 0 and (semi < 0 or brace < semi):
            break
        i = text.find(start, i + 1)
    if i < 0:
        raise SystemExit("FAIL: %s not in %s" % (start, path))
    depth, k = 0, brace
    while True:
        depth += (text[k] == "{") - (text[k] == "}")
        if depth == 0:
            return text[brace:k + 1]
        k += 1


def cut_offs(path, starts, limit):
    """the comparisons with a number that leave ids below limit out"""
    bad = []
    for start in starts:
        for m in re.finditer(r"(?:item\w*|under|event|type|itemId|sTestItem)\s*(<=?|>=?)\s*(0x[0-9A-Fa-f]+|\d+|ITEM_TYPE_MAX)\b", body(path, start)):
            if m.group(2) == "ITEM_TYPE_MAX" or 0x100 <= int(m.group(2), 0) < limit:
                bad.append("%s: %s" % (start, m.group(0)))
    return bad


def flag_names():
    names = {}
    for d in ("include", "port/include"):
        for folder, _, files in os.walk(os.path.join(ROOT, d)):
            for f in files:
                if f.endswith(".h"):
                    text = read(os.path.relpath(os.path.join(folder, f), ROOT))
                    for m in re.finditer(r"\b(GSWF_\w+)\s*=?\s+(\d+|0x[0-9A-Fa-f]+)\b", text):
                        names.setdefault(m.group(1), int(m.group(2), 0))
    return names


def kind_of(item):
    if item >= 0x1F0:
        return "partner"
    if item >= 0x1A0:
        return "linked badge"
    if item >= 0x170 and item < 0x178:
        return "own badge"
    if item >= 0x149:
        return "Paper Cut badge"
    return "Crystal Star" if 114 <= item <= 120 else "item"


def main():
    if len(sys.argv) < 2:
        raise SystemExit(__doc__)
    end = int(re.search(r"#define PORT_ITEM_END (\w+)", read("port/include/port/battlex.h")).group(1), 0)
    problems = []
    for (name, _), (path, starts, _) in READERS.items():
        problems += ["%s cuts item ids off: %s" % (name, b) for b in cut_offs(path, starts, end)]
    for path, starts in COMMON:
        problems += ["cuts item ids off: %s" % b for b in cut_offs(path, starts, end)]
    held = collections.defaultdict(set)  # a place -> the kinds of thing put there
    out = subprocess.run([sys.argv[1], "--list", "0", "1500"], capture_output=True, text=True, check=True).stdout
    for line in out.split("\n"):
        p = line.split("\t")
        if p[0] == "placed":
            held[int(p[1])].add(kind_of(int(p[3])))
    targets, locations = tables()
    names = flag_names()
    count = collections.Counter()
    unread = collections.defaultdict(list)
    for loc_id, name, sw, at, first, n, vanilla in locations:
        for t in targets[first:first + n]:
            if loc_id not in held or t[4] or not t[0]:
                continue
            if vanilla in SCENES:
                reader = SCENES[vanilla]
            elif t[3] != "TTYD_AP_SCRIPT" or t[0].endswith("::treasure_tbl"):
                reader = "a table (%s)" % ("the Pit" if "treasure_tbl" in t[0] else "a shop" if "goods" in t[0] else t[0])
            else:
                got, why = word_reader(t[0], t[1], t[2])
                if not got:
                    unread[why].append((loc_id, name, sorted(held[loc_id])))
                    continue
                command, args, k, rest = got
                if command == "SET_VALUE" and k == 1:
                    # a variable: the first command after it that makes an item of it
                    use = [a for c, a in rest if c == "CALL" and a and a[0] in ("evt_item_entry", "evt_pouch_add_item") and
                           args[0] in a[1:3]]
                    if not use:
                        unread["SET_VALUE %s, not read as an item" % args[0]].append((loc_id, name, sorted(held[loc_id])))
                        continue
                    reader = "a variable, " + use[0][0]
                elif command != "CALL" or (args[0], k - 1) not in READERS:
                    unread["%s %s argument %d" % (command, args[0] if args else "", k)].append((loc_id, name, sorted(held[loc_id])))
                    continue
                else:
                    reader = args[0]
                    flag = READERS[(args[0], k - 1)][2]
                    word = args[flag + 1] if flag is not None and flag + 1 < len(args) else ""
                    m = re.fullmatch(r"GSWF\((\w+)\)", word)
                    if m and sw == 1 and at < 6100:
                        v = int(m.group(1)) if m.group(1).isdigit() else names.get(m.group(1))
                        if v != at:
                            problems.append("%s (%d): the script sets GSWF %s, looked up by %d" % (name, loc_id, v, at))
                        else:
                            count["flag checked"] += 1
            for kind in held[loc_id]:
                count[(reader, kind)] += 1
    for why, rows in sorted(unread.items()):
        problems.append("%s: %s" % (why, rows if "--list" in sys.argv else rows[:3]))
    kinds = ["item", "Paper Cut badge", "own badge", "linked badge", "partner", "Crystal Star"]
    print("%-34s %s" % ("places read by", "  ".join("%15s" % k for k in kinds)))
    for reader in sorted({k[0] for k in count if isinstance(k, tuple)}):
        print("%-34s %s" % (reader, "  ".join("%15d" % count[(reader, k)] for k in kinds)))
    print("%d places' flags checked against their scripts" % count["flag checked"])
    for p in problems:
        print("FAIL: " + p)
    print("PASS" if not problems else "%d problems" % len(problems))
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main())
