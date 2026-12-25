#!/usr/bin/env python3
"""tests/port/upgrade/presets_replay.txt: settings files as older releases' presets and setups left them, for the
upgrade's replay test ($TTYD_PRESETS_TEST=replay, enhancement_presets.cpp replayTest; tests/port/testpass/
upgrade_presets_replay.json), read from each release's own sources, never from this one's: a value changed here, or a
setting added, without its upgrade step shows as a difference.

  gen_presets_replay.py           writes the file (the releases' tags are needed)
  gen_presets_replay.py --check   fails when it would change

A release's files: the presets of 0.5.1 and 0.6.0, the setups of 0.7.0, those of 0.7.1's playtest 2, and 0.7.0's as
playtest 2 left them. What an update changes on purpose (docs/release_notes, "Updating") is written as "want" lines.
A new release adds its tag to RELEASES when the next one starts.

And tests/port/upgrade/per_file.txt: the settings each release kept in a save file's own block, and its Remake rules
in the packed line's order (old_files.py makes the blocks of the upg071_file_* rows from it)."""
import os
import re
import subprocess
import sys

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
DIR = os.path.join(REPO, "tests", "port", "upgrade")
OUT = os.path.join(DIR, "presets_replay.txt")
PER_FILE = os.path.join(DIR, "per_file.txt")
SRC = "port/settings/features/"
PLAYTEST2 = "0be96cb60"

# the marks each release's file has (each step done once: portSettingsUpgradeOnce)
M051 = ["preset_migrated", "preset_picker_seen", "wide_hud_050"]
M060 = M051 + ["defaults_060", "pixls_060", "lab_item_wheel_one", "lab_pm64_bosses_one", "lab_bros_attacks_one",
               "lab_pm64_integration_one", "remake_look_060", "remake_rooms_060", "remake_levels_060",
               "pm64_partners_060", "cards_stage_060", "badge_stall_060", "recap_060", "remake_rules_060",
               "pixl_spread_060"]
M070 = M060 + ["defaults_070", "bindings_070"]
MPT2 = M070 + ["field_text_071", "pm64_boss_music_071", "remake_rules_071"]

BASES = ["classic", "plus"]
RULES = ["original", "remake", "story", "challenge"]
PACKS = ["pm64", "spm", "ss", "party", "bros", "explorer", "rando", "access", "speed", "luigi"]
LINKED = {"pm64", "spm", "ss"}
QUICK = [("plus", "story", ["explorer", "access"]), ("plus", "original", ["party"]),
         ("plus", "original", ["explorer", "rando"]), ("classic", "original", ["speed"]),
         ("plus", "original", [p for p in PACKS if p not in ("access", "speed")])]


def show(rev, path):
    if rev is None:  # (this checkout's: reused_keys_check.py)
        return open(os.path.join(REPO, path), encoding="utf-8").read()
    return subprocess.run(["git", "-C", REPO, "show", f"{rev}:{path}"], capture_output=True, check=True,
                          text=True, encoding="utf-8").stdout


def body(text, start):
    """the {...} from text[start] on, without comments"""
    depth, i, out, quoted = 0, start, "", False
    while True:
        c = text[i]
        if quoted:
            quoted = c != '"'
        elif text.startswith("//", i):
            i = text.index("\n", i)
            continue
        elif text.startswith("/*", i):
            i = text.index("*/", i) + 2
            continue
        elif c == '"':
            quoted = True
        elif c == "{":
            depth += 1
        elif c == "}":
            depth -= 1
        out += c
        i += 1
        if depth == 0:
            return out


def items(block):
    """the top-level {...} of a {...}"""
    out, depth, cur, quoted = [], 0, "", False
    for c in block[1:-1]:
        if c == '"':
            quoted = not quoted
        if not quoted and c == "{":
            depth += 1
        if depth:
            cur += c
        if not quoted and c == "}":
            depth -= 1
            if depth == 0:
                out.append(cur)
                cur = ""
    return out


class Release:
    def __init__(self, rev):
        cpp = show(rev, SRC + "enhancement_presets.cpp")
        self.values = {}
        for m in re.finditer(r"const Value (k\w+)\[\] = (?=\{)", cpp):
            self.values[m[1]] = [(k, int(v)) for k, v in re.findall(r'\{"(\w+)",\s*(-?\d+)\}', body(cpp, m.end()))]
        self.values["kRemake"] = [(k, int(v)) for k, v in re.findall(
            r'^REMAKE_RULE\("(\w+)", (\d+)\)', show(rev, SRC + "remake_rules.inc"), re.M)]
        self.gameplay = re.findall(r'"(\w+)"', body(cpp, re.search(r"const char\* const kGameplay\[\] = (?=\{)", cpp).end()))

        def table(name):
            m = re.search(r"const \w+ " + name + r"\[[^\]]*\] = (?=\{)", cpp)
            out = []
            for it in items(body(cpp, m.end())) if m else []:
                braces = [b for b in re.findall(r"\{((?:PART\(\w+\)(?:,\s*)?)*)\}|PART\((\w+)\)", it[1:-1])]
                parts = re.findall(r"PART\((\w+)\)", braces[0][0]) if braces else []
                rest = [b[1] or "" for b in braces[1:]]
                out.append((re.match(r'\{"([^"]+)"', it)[1], parts, rest + ["", ""]))
            return out
        self.presets, self.bases, self.rules, self.packs = (table(n) for n in ("kPresets", "kBases", "kRules", "kPacks"))
        assert self.presets and all(p in self.values for t in (self.presets, self.bases, self.rules, self.packs)
                                    for _, ps, x in t for p in ps + [y for y in x if y]), rev

    def preset(self, parts, extras):
        out = {}
        for p in parts + [x for x in extras if x]:
            out.update(self.values[p])
        return out

    def setup(self, base, rules, packs, here):
        """every key the setup puts in place, as target() does"""
        b, r = BASES.index(base), RULES.index(rules)
        def keys(layers):
            return {k for _, parts, _ in layers for p in parts for k, _ in self.values[p]}
        v = {k: 0 for k in keys(self.bases + self.rules + self.packs)}
        in_play = keys(self.bases + self.rules + [p for i, p in enumerate(self.packs) if PACKS[i] in here])
        in_play |= set(self.gameplay)
        for _, parts, _ in [self.bases[b], self.rules[r]] + [self.packs[PACKS.index(p)] for p in PACKS if p in packs]:
            for p in parts:
                v.update(self.values[p])
        v = {k: x for k, x in v.items() if k in in_play}
        for i, (_, _, x) in enumerate(self.packs):
            if PACKS[i] in here and x[0 if PACKS[i] in packs else 1]:
                v.update(self.values[x[0 if PACKS[i] in packs else 1]])
        return v


def per_file():
    out = ["# The settings each release kept in a save file's block (Settings per save file), and its Remake rules in",
           "# the packed line's order. Made by tools/port/gen_presets_replay.py from the releases' own sources"]
    for name, rev in (("0.5.1", "v0.5.1"), ("0.6.0", "v0.6.0"), ("0.7.0", "v0.7.0"), ("playtest 2", PLAYTEST2)):
        text = show(rev, SRC + "save_files.cpp")
        keys = re.findall(r'"(\w+)"', body(text, text.index("{", text.index("kPerFile[] ="))))
        out.append(f"[{name}]")
        out.extend(keys)
        if "kRemakeLine" in text:
            rules = re.findall(r'^REMAKE_RULE\("(\w+)"', show(rev, SRC + "remake_rules.inc"), re.M)
            out.extend("rule " + k for k in rules)
    return "\n".join(out) + "\n"


def main():
    defaults = dict(line.split("=") for line in open(os.path.join(DIR, "0.7.0", "defaults.txt")).read().split("\n")
                    if line and line[0] != "#")
    out = ["# Settings files as older releases' presets and setups left them (made by tools/port/gen_presets_replay.py",
           "# from the releases' own sources: never edited by hand). What each line means: replayTest,",
           "# port/settings/features/enhancement_presets.cpp"]

    def section(name, wants, marks, values, known=True):
        out.append(f"[{name}]")
        out.extend("want " + w for w in wants)
        out.extend(f"{m}=1" for m in marks)
        # (a release writes a setting only away from its default)
        out.extend(f"{k}={v}" for k, v in sorted(values.items()) if not known or defaults.get(k) != str(v))

    for name, rev, marks in (("0.5.1", "v0.5.1", M051), ("0.6.0", "v0.6.0", M060)):
        r = Release(rev)
        for preset, parts, extras in r.presets:
            values = {k: v for k, v in r.preset(parts, extras).items() if v != 0}
            # (0.7.0's step keeps the old defaults of these two)
            wants = ["away audience_players", "away pm64_partners"]
            if preset == "Enhanced":
                wants = ["preset Story"] + wants
            elif not (preset == "Story" and name == "0.5.1"):  # (0.5.1's Story had no Remake rules: kept as it was)
                wants = ["preset " + preset] + wants
            section(f"{name} preset {preset}", wants, marks, values, known=False)
        if name == "0.6.0":  # (0.6.0 put Enhanced into Story; its previews' files are Enhanced's still)
            values = {k: v for k, v in r.preset(["kVanillaPlus", "kRemake", "kEnhancedOld"], []).items() if v != 0}
            section("0.6.0 preset Enhanced", ["preset Story"] + wants[-2:], marks, values, known=False)

    setups = [(b, r, []) for b in BASES for r in RULES]
    setups += [("plus", r, [p]) for r in ("original", "remake", "story") for p in PACKS]
    setups += QUICK
    r070, rpt2 = Release("v0.7.0"), Release(PLAYTEST2)
    for mask, here in ((0, set(PACKS) - LINKED), (7, set(PACKS))):
        for base, rules, packs in setups:
            packs = [p for p in packs if p in here]
            if mask and not (set(packs) & LINKED or not packs):
                continue
            name = f"{base},{rules}," + "+".join(packs)
            custom = rules in ("remake", "story") and "rando" in packs  # (its bag isn't the rules': Custom from the start)
            want = [f"here {mask}"] + ([] if custom else ["setup " + name])
            tag = " linked" if mask else ""
            if f"[0.7.0 setup {name}{tag}]" in out:
                continue
            v070 = r070.setup(base, rules, packs, here)
            moved = ["value fast_field_text 0"] if v070.get("fast_field_text") else []
            if v070.get("pm64_boss_music") == 0:
                moved.append("value pm64_boss_music 1")
            section(f"0.7.0 setup {name}{tag}", want + moved, M070, v070)
            section(f"playtest 2 setup {name}{tag}", want, MPT2, rpt2.setup(base, rules, packs, here))
            # 0.7.0's, started since by playtest 2: its two steps done, the Champion's pass left at its default (on: the
            # same as turned on by hand, so it stays), 0.7.0's Story without the new Remake rules
            via = dict(v070)
            if moved:
                via["fast_field_text"] = 0
                if "pm64_boss_music" in via:
                    via["pm64_boss_music"] = 1
            section(f"0.7.0 then playtest 2 setup {name}{tag}", want + ["away glitz_champ_pass"], MPT2, via)
    text, files = "\n".join(out) + "\n", per_file()
    if "--check" in sys.argv:
        same = all(os.path.isfile(p) and open(p, encoding="utf-8").read() == t
                   for p, t in ((OUT, text), (PER_FILE, files)))
        print("presets_replay.txt and per_file.txt are " + ("current" if same else "NOT what the releases' sources give"))
        sys.exit(not same)
    with open(OUT, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)
    with open(PER_FILE, "w", encoding="utf-8", newline="\n") as f:
        f.write(files)
    print(f"{OUT}: {text.count(chr(10) + '[') } files")


if __name__ == "__main__":
    main()
