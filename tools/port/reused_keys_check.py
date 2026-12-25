#!/usr/bin/env python3
"""Settings keys the last release already knew that this one gives a new meaning (tests/port/testpass/
upgrade_reused_keys.json; no game involved):

  reused_keys_check.py DEST       the check: each problem a "FAIL ..." line, the last line "RESULT ok" or "RESULT FAIL"
  reused_keys_check.py --make REV writes tests/port/upgrade/0.7.0/rows.tsv from that release's sources

0.7.1's playtest 3 made remake_place_names, a hidden part of Remake menus until then, a Remake rule with a row. The
upgrade's checks took it for a setting 0.7.0 had, so no step knew it was new, and every file on the Remake or Story
setup would have read as Custom. A key the release had (0.7.0/keys.txt, defaults.txt) fails here when
  - its row's name changed, or it has a row now and had none, or
  - the presets, the setups or the Remake rules name it now and didn't
unless REUSED says what an update does with it."""
import os
import re
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gen_presets_replay import DIR, REPO, Release  # noqa: E402

ROWS = os.path.join(DIR, "0.7.0", "rows.tsv")
# key -> what an update does with it
REUSED = {
    "remake_place_names": "a setting of its own, on by default as Remake menus had it; off where they did not show it "
                          "(remake_look.cpp portRemakeNamesAsShown)",
    "remake_notice_range": "as it was: 0 the GameCube's look, 1 the remake's, which since 0.7.1 is more than a shorter "
                           "range (notice_pc.c); no other values, no default changed",
}


def sources(rev):
    """(path, text) of every file that adds a row"""
    if rev:
        names = subprocess.run(["git", "-C", REPO, "grep", "-lE", "portSettingsAdd[A-Z]", rev, "--", "port"],
                               capture_output=True, text=True, check=True).stdout.split("\n")
        for n in filter(None, names):
            yield subprocess.run(["git", "-C", REPO, "show", n], capture_output=True, text=True, encoding="utf-8",
                                 errors="replace", check=True).stdout
        return
    for top in ("settings", "src"):
        for d, _, files in os.walk(os.path.join(REPO, "port", top)):
            for f in files:
                if f.endswith((".c", ".cpp", ".h", ".inc")):
                    text = open(os.path.join(d, f), encoding="utf-8", errors="replace").read()
                    if "portSettingsAdd" in text:
                        yield text


def arguments(text, at):
    """a call's arguments, from its ( on"""
    depth, out, cur, quoted, i = 0, [], "", False, at
    while i < len(text):
        c = text[i]
        if quoted:
            if c == "\\":
                cur += c
                i += 1
                c = text[i]
            elif c == '"':
                quoted = False
        elif c == '"':
            quoted = True
        elif c in "([{":
            depth += 1
            if depth == 1:
                i += 1
                continue
        elif c in ")]}":
            depth -= 1
            if depth == 0:
                return out + [cur]
        elif c == "," and depth == 1:
            out.append(cur)
            cur = ""
            i += 1
            continue
        cur += c
        i += 1
    return out


def literal(arg):
    text = re.findall(r'"((?:[^"\\]|\\.)*)"', arg)
    return "".join(text) if text and not re.sub(r'"(?:[^"\\]|\\.)*"', "", arg).strip() else None


def rows(rev):
    """key -> its row's name, of the rows whose key is written out"""
    out = {}
    for text in sources(rev):
        text = re.sub(r"//[^\n\"]*\n", "\n", text.replace("\r\n", "\n"))
        for m in re.finditer(r"portSettingsAdd(?:Toggle|Choice|ChoiceOf|Slider\w*)\(", text):
            args = arguments(text, m.end() - 1)
            for a in args[3:7]:
                key = literal(a)
                if key and re.fullmatch(r"[a-z][a-z0-9_]+", key):
                    out[key] = literal(args[1]) or "?"
                    break
    return out


def named(rev):
    r = Release(rev)
    return {k for values in r.values.values() for k, _ in values} | set(r.gameplay)


def main():
    if sys.argv[1] == "--make":
        r, n = rows(sys.argv[2]), named(sys.argv[2])
        with open(ROWS, "w", encoding="utf-8", newline="\n") as f:
            f.write("# key, its row's name (- none), 1 when the presets or setups name it (tools/port/reused_keys_check.py "
                    "--make)\n")
            f.writelines(f"{k}\t{r.get(k, '-')}\t{int(k in n)}\n" for k in sorted(set(r) | n))
        return
    keys = {x.split("=")[0] for f in ("keys.txt", "defaults.txt")
            for x in open(os.path.join(DIR, "0.7.0", f)).read().split("\n") if x and x[0] != "#"}
    old = {k: (row, n == "1") for k, row, n in
           (x.split("\t") for x in open(ROWS, encoding="utf-8").read().split("\n") if x and x[0] != "#")}
    now, names = rows(None), named(None)
    lines, fails, seen = [f"{len(now)} rows, {len(names)} keys the presets and setups name"], 0, set()
    if len(now) < 300 or len(names) < 200:
        lines.append("FAIL too few read from the sources: the check shows nothing")
        fails += 1
    for k in sorted(keys):
        row, had = old.get(k, ("-", False))
        why = []
        if k in now and now[k] != row:
            why.append(f"its row is {now[k]!r}, " + ("it had none" if row == "-" else f"it was {row!r}"))
        if k in names and not had:
            why.append("the presets, setups or Remake rules name it now")
        if why and k in REUSED:
            seen.add(k)
            lines.append(f"known: {k}: {'; '.join(why)}: {REUSED[k]}")
        elif why:
            lines.append(f"FAIL {k}, a setting 0.7.0 had: {'; '.join(why)}: say in REUSED what an update does with it")
            fails += 1
    for k in sorted(set(REUSED) - seen):
        lines.append(f"FAIL {k}: in REUSED, but nothing changed")
        fails += 1
    lines.append("RESULT " + ("FAIL" if fails else "ok"))
    with open(sys.argv[1], "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    print("\n".join(lines))


if __name__ == "__main__":
    main()
