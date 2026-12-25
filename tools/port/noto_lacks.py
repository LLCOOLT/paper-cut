"""Paper Cut's own fonts against the translations they draw: no letter a language's font lacks.

Russian, Polish, Chinese and Korean are drawn whole in the bundled Noto copies (port/assets/fonts/*-pc.*, cut down
by subset_fonts.py; tr.cpp's extKept, font_ext.cpp), each language in its own: Chinese in Noto Sans SC, Korean in
Noto Sans KR, with Noto Sans for the Latin, digits and marks. A translation with one letter its language's copy
lacks is shown in English instead (TTYD_TR_MISS's "font": the 0.7.1 review's Chinese help line, its 妲). subset_fonts.py
--check takes every copy together, so a Chinese letter only the Korean copy has passed it; this takes each
language with its own copy. Fix a finding by rewording with letters the copy has (a common word, the remake's
official name where it has one, else the English name as the language's other texts write it); a new letter means
cutting the fonts again from the upstream files (subset_fonts.py --src), never a download from here.

Japanese: every ja line has a form the JP release's game font draws (ja_game's, or the ja text itself when its
letters are all the font's: kana, the font's few kanji), else a JP player sees it in English.

  python tools/port/noto_lacks.py      (exit 1 and the findings; testpass.py lint runs it too)
"""
import os
import re
import sys

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gen_lang  # noqa: E402

FONTS = os.path.join(REPO, "port", "assets", "fonts")
LATIN = "NotoSans-Medium-pc.ttf"
OWN = {"zh-hans": "NotoSansSC-Medium-pc.otf", "ko": "NotoSansKR-Medium-pc.otf", "ru": None, "pl": None}


def findings():
    try:
        from fontTools.ttLib import TTFont
    except ImportError:
        return ["noto_lacks: fontTools is not installed (pip install fonttools): the check did not run"]
    cmaps = {}

    def cmap(name):
        if name not in cmaps:
            cmaps[name] = set(TTFont(os.path.join(FONTS, name), lazy=True).getBestCmap())
        return cmaps[name]

    out = []
    for code, own in OWN.items():
        have = cmap(LATIN) | (cmap(own) if own else set())
        for en, tr in sorted(gen_lang.read(code).items()):
            lacking = sorted({c for c in tr if ord(c) > 0x20 and c != "\n" and ord(c) not in have})
            if lacking:
                out.append(f"{code}: {''.join(lacking)} in {en[:60]!r}")
    # Japanese on the JP release: the game's windows draw ja_game's form of a text, else the ja translation itself
    # when every letter of it is the JP font's (gen_lang.py's JA_FONT), else the English. Every ja line needs one of
    # the two (Japanese menus on the other releases are greyed out: there the menus are English).
    tags = re.compile(r"<[a-zA-Z_/][^<>]*>")
    game = gen_lang.read("ja_game")
    for en, tr in sorted(gen_lang.read("ja").items()):
        if en in game:
            continue
        lacking = sorted({c for c in tags.sub("", tr) if c not in gen_lang.JA_FONT})
        if lacking:
            out.append(f"ja: {''.join(lacking)} in {en[:60]!r} (no ja_game form the JP font draws)")
    return out


def problems():
    found = findings()
    if not found:
        return ""
    return "; ".join(found[:12]) + (f" (and {len(found) - 12} more)" if len(found) > 12 else "")


def main():
    found = findings()
    for f in found:
        print(f)
    print(f"noto_lacks: {len(found)} problem(s)" if found else "noto_lacks: ok")
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main())
