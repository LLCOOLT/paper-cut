#!/usr/bin/env python3
"""The Paper Mario 64 texts that come from the player's ROM, in a language no ROM here has: do they fit where shown?

A European or Japanese ROM's German, French, Spanish or Japanese isn't in the repository and can't be measured. This
measures the longest such a text can be instead: the US ROM's longest of its kind (the number of letters alone, below),
grown as the disc's own translations are, made of the language's own words (Paper Cut's translations of the same partners, badges and food),
with the game's own font from the disc. Each is put in its place as the game puts it there:

  help    the battle's help window (battle_menu_disp.c DrawMenuHelpWin): moves, partners, food: two lines, wrapped
          ever wider (narrower letters) by its kRoom, else three in a window a line taller; no line past its buffer
  bubble  the Tattles and bosses' lines (battlex_aurora.c gameLayout, 30 columns): inside the bubble, three lines a page
  page    the Tattle Log's page (pm64_journal_aurora.c wrappedAs): whole, smaller to SMALLEST, then in parts
  room    the buffers the texts go through: a longer one lost its end (an enemy version's Tattle was cut at 399 letters
          even in English)
  names   our own badge and food names: no wider than the widest item name on the US and European discs in any
          language (the lists, shop bubbles and cards are the same size in all of them; the Japanese one's its own), so
          every one that holds the game's names holds them; a ROM's longer one is squeezed in the battle's
          lists (DrawSubIconSub), as winmgr.c's and the shops' lists do

  python tools/port/pm64_fit_lint.py [-v]
  exit 0 all fit, 1 something doesn't (each listed), 2 no disc fonts found
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import gen_lang  # noqa: E402
import help_box_lint as hb  # noqa: E402
import msg_pages  # noqa: E402

GROW = 1.65, 1.35  # a text under and over 100 letters: 19 of 20 of the European disc's own German, French and Spanish
#                     ones are no longer than this over the English
BYTES = 1.15  # the accents' second bytes
LONGEST = {"move": 61, "partner": 62, "party": 271, "dizzy": 52, "food": 111, "badge": 137, "beam": 117,
           "line": 509, "field": 611, "tattle": 621}  # letters, the US ROM's
LANGS = ["de", "fr", "es"]
PAGE_H = 19.0 * 11  # pm64_journal_aurora.c wrappedAs
PAGE_W = 186.0 - 14.0

# the buffers: file, the declaration (its size a number, or a constant's name), the longest text through it
ROOMS = [
    ("port/include/port/pm64_enemy.h", r"#define PORT_PM64_TATTLE_MAX (\d+)", "tattle"),
    ("port/src/common/enemy_variant_pc.c", r"static void textsSet\(.*?tattle\[(\w+)\]", "tattle"),
    ("port/src/aurora/pm64_journal_aurora.c", r"void portPm64JournalDisp\(.*?char buf\[(\w+)\]", "tattle"),
    ("port/src/aurora/cards_stage_aurora.c", r"static char sWords\[(\w+)\]", "tattle"),
    ("port/src/aurora/cards_stage_aurora.c", r"char rom\[(\w+)\]", "tattle"),
    ("port/src/aurora/cards_stage_aurora.c", r"char rom\[\w+\], drawn\[(\w+)\]", "tattle"),
    ("port/src/aurora/pm64_bosses_aurora.c", r"char raw\[(\w+)\], out\[\w+\]", "line"),
    ("port/src/aurora/pm64_bosses_aurora.c", r"char raw\[\w+\], out\[(\w+)\]", "line"),
    ("port/src/common/pm64_field_pc.c", r"char raw\[(\w+)\], text\[\w+\]", "field"),
    ("port/src/common/pm64_field_pc.c", r"char raw\[\w+\], text\[(\w+)\]", "field"),
    ("port/src/common/pm64_partner_pc.c", r"char raw\[(\w+)\], text\[\w+\]", "party"),
    ("port/src/common/pm64_text_pc.c", r"int portPm64PartnerWords\(.*?char raw\[(\w+)\]", "party"),
    ("port/src/aurora/rank_blocks_aurora.c", r"char raw\[(\w+)\]", "beam"),
    ("port/src/aurora/pm64_badges_aurora.c", r"static void setTexts\(.*?desc\[(\w+)\]", "badge"),
    ("port/src/aurora/pm64_badges_aurora.c", r"static void setFoodTexts\(.*?desc\[(\w+)\]", "food"),
]


def grown(kind):
    return int(LONGEST[kind] * GROW[LONGEST[kind] >= 100])


def read(path):
    return open(os.path.join(gen_lang.ROOT, path), encoding="utf-8", errors="replace").read()


def rooms(bad):
    size = {"PORT_PM64_TATTLE_MAX": 0, "PORT_VARIANT_TATTLE_MAX": 400}
    for path, find, kind in ROOMS:
        m = re.search(find, read(path), re.S)
        if m is None:
            bad.append("%s: no %s (it moved: put it right here)" % (path, find))
            continue
        n = int(m.group(1)) if m.group(1).isdigit() else size.get(m.group(1), 0)
        if "#define" in find:
            size["PORT_PM64_TATTLE_MAX"] = n
        need = int(grown(kind) * BYTES) + 1
        if n < need:
            bad.append("%s: room for %d bytes, a %s can need %d: its end is lost" % (path, n, kind, need))


def words(code):
    """the language's own words for such texts, over and over"""
    t = gen_lang.read(code)
    out = [msg_pages.game_form(code, msg_pages.fill_formats(t[en])) for en, _, _, at in hb.texts()
           if en in t and "pm64_" in at and "{" not in t[en] and "<" not in t[en]]
    return " ".join(x.replace("\n", " ") for x in out).split(" ")


def longest(ws, letters, start):
    line, k = "", start
    while True:
        w = ws[k % len(ws)]
        if line and len(line) + 1 + len(w) > letters:
            return line
        line = (line + " " + w).strip()
        k += 1


def journal_rows(text, scale, letter_w):
    rows, line = 0, ""
    for w in text.split(" "):
        test = (line + " " + w).strip()
        if line and hb.width(test, letter_w) * scale > PAGE_W:
            rows, line = rows + 1, w
        else:
            line = test
    return rows + (line != "")


def fits(bad, fonts, verbose):
    menu = read("src/battle/battle_menu_disp.c")
    m = re.search(r"kRoom\[\] = \{([^}]*)\}", menu)
    tries = [hb.BATTLE_ROOM] + ([float(x.strip().rstrip("f")) for x in m.group(1).split(",")] if m else [hb.BATTLE_WIDE])
    most_lines = re.search(r"kMost\[\] = \{([^}]*)\}", menu)
    allow = [2] + ([int(x) for x in most_lines.group(1).split(",")] if most_lines else [2])
    lines_max = 3 if re.search(r"helpLines >= \(hasNumbers \? 2 : 3\)", menu) else hb.BATTLE_LINES
    page = read("port/src/aurora/pm64_journal_aurora.c")
    least = re.search(r"#define SMALLEST ([\d.]+)f", page) or re.search(r"while \(s > ([\d.]+)f &&", page)
    parts = re.search(r"#define PARTS_AT ([\d.]+)f", page)
    if "name) * scl[0][0] > room" not in menu:
        bad.append("src/battle/battle_menu_disp.c DrawSubIconSub: a name wider than its row isn't squeezed on every "
                   "release and in every list")
    for code in LANGS:
        ws = words(code)
        blen = hb.byte_len_of(code)
        for w in (msg_pages.latin_width(fonts["us"]), msg_pages.latin_width(fonts.get("eu", fonts["us"]))):
            most = {}
            for start in range(0, len(ws), 7):
                for kind in ("move", "partner", "dizzy", "food"):
                    text = longest(ws, grown(kind), start)
                    for room, some in zip(tries, allow):
                        laid = hb.wrap(text, room, w)
                        if len(laid) <= some:
                            break
                    most[kind] = max(most.get(kind, 0), room)
                    if len(laid) > lines_max or max(blen(x) for x in laid) > hb.BATTLE_BYTES:
                        bad.append("%s: help: a %s's %d letters take %d lines of the window's %d" %
                                   (code, kind, len(text), len(laid), lines_max))
                for kind in ("line", "tattle"):
                    text = longest(ws, grown(kind), start)
                    for lines, wide in msg_pages.measure(msg_pages.game_layout(text, 30, 3), w):
                        if lines > msg_pages.PAGE_LINES or wide > msg_pages.ROOM:
                            bad.append("%s: bubble: a %s's page: %d lines, %.0f px" % (code, kind, lines, wide))
                scale = float(least.group(1))
                rows = journal_rows(text, scale, w)
                most["page"] = max(most.get("page", 0), rows * 19.0 * scale / 0.62 / PAGE_H)
                if most["page"] > 1 and not parts:
                    bad.append("%s: page: a Tattle's %d letters take %d rows, past the page's end" %
                               (code, len(text), rows))
            if verbose:
                print("  %s: help rooms %s; a Tattle at its smallest fills %.2f of the page%s" %
                      (code, ", ".join("%s %.0f" % x for x in most.items() if x[0] != "page"), most["page"],
                       ", in parts at %s" % parts.group(1) if parts and most["page"] > 1 else ""))


def disc_names(iso_dirs, game, path, enc):
    for d in iso_dirs:
        data = msg_pages.disc_file(d, game, path)
        if data:
            parts = data.split(b"\0")
            return [b.decode(enc, "replace") for a, b in zip(parts[::2], parts[1::2]) if a.startswith(b"in_")]
    return []


def names(bad, fonts, verbose):
    root = gen_lang.ROOT
    dirs = [os.path.join(root, "orig"), os.path.join(os.path.dirname(root), "ttyd-port", "orig")]
    ours = []
    for file, get in (("pm64_badges_pc.c", hb.pm64_badges), ("pm64_food_pc.c", hb.pm64_food)):
        path = os.path.join(hb.COMMON, file)
        ours += get(hb.source(path), path)[0]
    rows = (
            ("en", "G8ME01", "msg/US/global.txt", "latin-1", "us"), ("de", "G8MP01", "msg/DE/global.txt", "latin-1", "eu"),
            ("fr", "G8MP01", "msg/FR/global.txt", "latin-1", "eu"), ("es", "G8MP01", "msg/SP/global.txt", "latin-1", "eu"),
            ("it", "G8MP01", "msg/IT/global.txt", "latin-1", "eu"), ("nl", "G8ME01", "msg/US/global.txt", "latin-1", "us"),
            ("pt-br", "G8ME01", "msg/US/global.txt", "latin-1", "us"), ("ja_game", "G8MJ01", "msg/global.txt", "cp932", "jp"))
    for code, game, path, enc, font in rows:
        if font not in fonts:
            continue
        w = msg_pages.jp_width(fonts[font]) if font == "jp" else msg_pages.latin_width(fonts[font])
        own = lambda s: sum(w(c) for c in hb.TAG.sub("", s))  # noqa: E731
        disc = [own(x) for r in rows if (r[4] == "jp") == (font == "jp") and r[0] not in ("nl", "pt-br")
                for x in disc_names(dirs, r[1], r[2], enc) if "\n" not in x]
        if not disc:
            continue
        table = {} if code == "en" else dict(gen_lang.read("ja") if code == "ja_game" else {}, **gen_lang.read(code))
        wide = max(((own(msg_pages.game_form(code, table.get(en, en))), en) for en, _ in ours))
        if verbose:
            print("  %s: our widest name %.0f (%s), the disc's %.0f" % (code, wide[0], wide[1], max(disc)))
        for en, at in ours:
            x = own(msg_pages.game_form(code, table.get(en, en)))
            if x > max(disc):
                bad.append("%s: %s: %r is %.0f px, the game's widest item name %.0f" %
                           (code, at, table.get(en, en), x, max(disc)))


def problems(verbose=False):
    bad = []
    rooms(bad)
    fonts = msg_pages.find_fonts()
    if fonts is not None:
        fits(bad, fonts, verbose)
        names(bad, fonts, verbose)
    return list(dict.fromkeys(bad))


def main():
    if msg_pages.find_fonts() is None:
        print("pm64_fit_lint: no disc fonts (orig/G8ME01 and orig/G8MJ01)")
        return 2
    bad = problems("-v" in sys.argv[1:])
    for b in bad:
        print("  " + b)
    print("pm64_fit_lint: %s" % ("%d problems" % len(bad) if bad else "every text fits"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
