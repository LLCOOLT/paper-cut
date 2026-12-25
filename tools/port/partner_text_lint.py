#!/usr/bin/env python3
"""Every added partner's battle and Party tab texts, in every language: Paper Mario 64's, the Pixls and Luigi's.

A partner from another game stands in a TTYD partner's place, so a text of its own that is missing shows the TTYD
partner's instead: Parakarry's four moves read as Yoshi's on the European release in Spanish, with a US Paper Mario
ROM (no Spanish in it). The Paper Mario 64 partners have words of Paper Cut's own for that now
(port/src/common/pm64_text_pc.c); this checks that each text exists and is translated in every language, the JP
release's own font form too:

  PM64     each of the 8 partners' 4 moves: name and explanation (none only for Goombario's Tattle, which is
           Goombella's own move), and his Party tab text: a first sentence of its own (the Change Partner list's
           line), then his field ability with the partner button {X}
  Pixls    each PixlMoveDef's name and explanation (pixl_*_pc.c), the action command hints (kAcHelp), the Party
           tab's help (kHelp)
  items    the Paper Mario 64 badges' and food's names and own descriptions (pm64_badges_pc.c, pm64_food_pc.c), shown
           where the ROM has none in the game's language; a badge's or a food's name in German, French and Spanish
           with the disc's gender mark where it has a noun's (the food's all do)
  Luigi's  each friend's "sl_..." pairs: names, explanations, action command hints, and the Party tab text (menuText)

  python tools/port/partner_text_lint.py [-v]
  exit 0 all there, 1 something missing (each listed)
"""
import glob
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import gen_lang  # noqa: E402
import help_box_lint as hb  # noqa: E402

COMMON = hb.COMMON


def table(src, name):
    m = re.search(r"\b%s\[[^=;]*=\s*\{" % name, src)
    if not m:
        return ""
    return src[m.end():src.index("\n};", m.end())]


def pm64(out, bad):
    path = os.path.join(COMMON, "pm64_text_pc.c")
    src = hb.source(path)
    rows = re.findall(r"\{\s*(NULL|%s)\s*,\s*(NULL|%s)\s*\}" % (hb.LITS, hb.LITS), table(src, "kOwnMoves"))[4:]
    if len(rows) != 32:
        bad.append("pm64_text_pc.c kOwnMoves: %d moves, not 8 partners x 4" % len(rows))
    for i, (name, desc) in enumerate(rows):
        who = "PM64 partner %d move %d" % (i // 4 + 1, i % 4)
        if name == "NULL" or desc == "NULL":
            if i != 1 or name != desc:
                bad.append(who + ": no text of its own (the TTYD partner's would show)")
            continue
        out.append((hb.joined(name), who + " name"))
        out.append((hb.joined(desc), who + " explanation"))
    help_ = [hb.joined(x) for x in re.findall(hb.LITS, table(src, "kOwnPartner"))]
    if len(help_) != 8:
        bad.append("pm64_text_pc.c kOwnPartner: %d partners, not 8" % len(help_))
    for i, t in enumerate(help_):
        out.append((t, "PM64 partner %d Party tab" % (i + 1)))


def pixls(out, bad):
    row = re.compile(r'\{\s*"(pixl_[a-z0-9_]*)"\s*,\s*(%s)\s*,\s*(%s)' % (hb.LIT, hb.LITS))
    n = 0
    for path in sorted(glob.glob(os.path.join(COMMON, "pixl_*_pc.c"))):
        for tag, name, desc in row.findall(hb.source(path)):
            n += 1
            out.append((hb.joined(name), tag + " name"))
            out.append((hb.joined(desc), tag + " explanation"))
    hints = re.findall(r'\{\s*"(\w+)"\s*,\s*(%s)\}' % hb.LITS,
                       table(hb.source(os.path.join(COMMON, "pixl_battle_pc.c")), "kAcHelp"))
    out += [(hb.joined(t), tag) for tag, t in hints]
    help_ = re.findall(hb.LITS, table(hb.source(os.path.join(COMMON, "spm_pixl_party_pc.c")), "kHelp"))
    out += [(hb.joined(t), "Pixl %d Party tab" % (i + 1)) for i, t in enumerate(help_)]
    if n < 24 or not hints or len(help_) != 13:
        bad.append("Pixls: found %d moves, %d hints, %d Party tab texts: a table moved?" % (n, len(hints), len(help_)))


def luigis(out, bad):
    n = 0
    for path in sorted(glob.glob(os.path.join(COMMON, "luigi_*_pc.c"))):
        src = hb.source(path)
        for tag, text in re.findall(r'"(sl_[a-z0-9_]+)"\s*,\s*(%s)' % hb.LITS, src):
            t = hb.joined(text)
            if t.startswith("sl_") or re.fullmatch(r"[a-z0-9_/.?!]*", t):
                continue  # (a table of tags, not a tag and its text; a bare "?")
            n += 1
            out.append((t, tag))
        for text in re.findall(r"\.?menuText\s*=\s*(%s)" % hb.LITS, src):
            out.append((hb.joined(text), os.path.basename(path) + " menuText"))
    if n < 40:
        bad.append("Luigi's partners: only %d texts found: a table moved?" % n)


def items(out, bad):
    path = os.path.join(COMMON, "pm64_badges_pc.c")
    src = hb.source(path)
    names, descs = hb.pm64_badges(src, path)
    out += [(t, "PM64 badge name") for t, _ in names] + [(t, "PM64 badge " + t[:20]) for t, _ in descs]
    out += [(hb.joined(x), "PM64 Attack FX") for x in re.findall(r'"Mario\'s attacks [^"]*"', src)]
    out.append((hb.joined(re.search(r'portPm64ItemWords\("Dizzy Stomp",\s*0,\s*(%s)' % hb.LIT, src).group(1)),
                "Dizzy Stomp's battle help"))
    path = os.path.join(COMMON, "pm64_food_pc.c")
    names, descs = hb.pm64_food(hb.source(path), path)
    out += [(t, "PM64 food name") for t, _ in names] + [(t, "PM64 food") for t, _ in descs]


def problems(verbose=False):
    out, bad = [], []
    pm64(out, bad)
    items(out, bad)
    pixls(out, bad)
    luigis(out, bad)
    tables = {c: gen_lang.read(c) for c in list(gen_lang.LANGS) + ["ja_game"]}
    for text, who in out:
        lacks = [c for c, t in tables.items() if text not in t]
        if "ja_game" in lacks and "ja" not in lacks and not any(
                ch not in gen_lang.JA_FONT for ch in hb.TAG.sub("", tables["ja"][text])):
            lacks.remove("ja_game")  # (the Japanese text is in the JP release's font as it is)
        if lacks:
            bad.append("%s: %r has no translation in %s" % (who, text[:60], ", ".join(lacks)))
        if who == "PM64 food name":
            for c in ("de", "fr", "es"):
                if not re.match(r"<[A-Za-z]+>", tables[c].get(text, "<M>")):
                    bad.append("%s: %r in %s has no gender mark (the game's articles)" % (who, text, c))
        if "Party tab" in who and who.startswith("PM64"):
            for c, t in list(tables.items()) + [("en", {text: text})]:
                s = t.get(text, "")
                if s and "{X}" not in s:
                    bad.append("%s: %s: no partner button {X}" % (who, c))
    if verbose:
        print("partner_text_lint: %d texts x %d languages" % (len(out), len(tables)))
    return bad


def main():
    bad = problems(True)
    for b in bad:
        print("  " + b)
    print("partner_text_lint: %s" % ("%d problems" % len(bad) if bad else "ok"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
