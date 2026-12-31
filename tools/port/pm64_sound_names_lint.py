#!/usr/bin/env python3
"""Checks Paper Mario's sound names: the header is in the order the lookup needs, and every sound that a source, a
settings file, a mod or a document names is in it. A name that isn't would compile and stay silent.

  python tools/port/pm64_sound_names_lint.py <pm64_sound_ids.h> <folder or file> [...]        0 = all right, 1 = something to mend"""
import os, re, sys
SKIP = {".git", "SDL", "node_modules", "save", "orig", "handoff", "__pycache__", "sdk"}
KINDS = (".c", ".h", ".inc", ".cpp", ".hpp", ".m", ".mm", ".json", ".lua", ".toml", ".ini", ".txt", ".md", ".py", ".cfg", ".csv")
NOT_SOUNDS = {"LIST", "ENUM", "ROW", "IDS", "NAME", "X"}     # (the header's own macros; X: "SOUND_X" in explanations)
                                                             # (SOUND_GUIDE_...: the spoken guide's texts)

def names_of(header):
    return [(n, int(v, 16)) for n, v in re.findall(r"PM64_SOUND\((\w+), (0x[0-9A-Fa-f]+)\)", open(header, encoding="utf-8").read())]

def files(roots):
    for root in roots:
        if os.path.isfile(root):
            yield root
        for d, dirs, names in os.walk(root):
            dirs[:] = [x for x in dirs if x not in SKIP and not x.startswith("build")]
            for n in names:
                if n.endswith(KINDS) and n not in ("pm64_sound_ids.h", "evt_table_gen.h"):  # (the second: the GameCube's SOUND_*_FLAG)
                    yield os.path.join(d, n)

def main(header, roots):
    bad = 0
    rows = names_of(header)
    names = [n for n, _ in rows]
    if not names:
        print("no sounds in", header); bad += 1
    for a, b in zip(names, names[1:]):
        if not a.encode() < b.encode():                      # (plain bytes: digits, capitals, "_")
            print("%s: %s stands before %s" % (header, a, b)); bad += 1
    known, uses = set(names), 0
    word = re.compile(r"(?<![A-Za-z0-9_])(PM64_SOUND_|SOUND_)([A-Za-z0-9_]+)")
    for path in files(roots):
        text = open(path, "rb").read().decode("utf-8", "replace")
        if "SOUND_" not in text:
            continue
        for i, line in enumerate(text.split("\n"), 1):
            for m in word.finditer(line):
                # ours are "SOUND_..." at a string's start or before a "|", and PM64_SOUND_...; others' constants are not
                quoted = m[1] == "PM64_SOUND_" or line[m.start() - 1:m.start()] in ('"', "`", "'") or line[m.end():m.end() + 1] == "|"
                if not quoted or m[2] in NOT_SOUNDS or m[2].startswith("GUIDE_") or m[2].endswith("_") or re.fullmatch(r"0x[0-9A-Fa-f]{1,4}", m[2]):
                    continue
                uses += 1
                if m[2] not in known:
                    print("%s:%d: no such sound: %s" % (path, i, m[0])); bad += 1
        if os.path.basename(path) == "pm64_sfx_pc.c":        # (its table's short constants carry the number themselves)
            number = dict(rows)
            for n, v in re.findall(r"#define S_(\w+)\s+(0x[0-9A-Fa-f]+|\d+)", text):
                uses += 1
                if number.get(n) != int(v, 0):
                    print("%s: S_%s is %s, the list says %s" % (path, n, v, number.get(n))); bad += 1
    print("%d sounds, %d uses, %d wrong" % (len(names), uses, bad))
    return bad

if __name__ == "__main__":
    sys.exit(1 if main(sys.argv[1], sys.argv[2:]) else 0)
