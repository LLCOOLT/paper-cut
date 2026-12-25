#!/usr/bin/env python3
"""sfx_name_lint: every sound effect Paper Cut's code names is one the game has.

psndSFXOn and the rest look a name up in the game's list (src/pmario_sound.c's pssfxlist). One it hasn't got, or has
with no sound, plays nothing: "SFX_SYS_MENU_NG1" stood in nine places for the menus' "can't", and all were silent.
In play that is one "[sfx] no such sound" line, if anyone gets there.

It reads the sources, no build or game: each string literal of port/ that is a whole SFX_ name (an "SOUND_X|SFX_Y"
pair's stand-in too), comments left out. Not bad: Super Paper Mario's own labels (SPM), a name the game's own code asks
for though its list hasn't got it (SFX_ENM_KURI_ATTACK1: a copied script stays as silent as the game's), and ALLOWED.
Exit 1 on a bad name.

  python tools/port/sfx_name_lint.py [-v]
"""
import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
LIST = os.path.join(ROOT, "src", "pmario_sound.c")
EXTS = (".c", ".cpp", ".h", ".inc", ".mm")

# a file's words that aren't a sound to play: the beginnings of names it compares with
ALLOWED = {
    "port/settings/features/accessibility.cpp": {"SFX_DOOR_OPEN", "SFX_DOOR_SHUT", "SFX_MOBJ_RIDE_SWITCH_ON"},
    "port/src/common/remake_reverb_pc.c": {"SFX_SYS"},
    "port/src/common/sound_shuffle_pc.c": {"SFX_AMB", "SFX_OFF", "SFX_CURSOR", "SFX_SYS", "SFX_MENU"},
    "port/mods/evt_table_gen.h": {"SFX_FLAG_EFFECT", "SFX_FLAG_SONG", "SFX_FLAG_STREAM"},
}
# Super Paper Mario's labels, played from its disc (no name of TTYD's begins so)
SPM = re.compile(r"SFX_(?:BS|F|P)_")

ENTRY = re.compile(r'\{\s*"(SFX_\w+)"\s*,')
# a comment, a character or a string: whichever begins first (so "//" in a string is no comment)
TOKEN = re.compile(r'//[^\n]*|/\*.*?\*/|\'(?:\\.|[^\'\\\n])*\'|"((?:\\.|[^"\\\n])*)"', re.S)
NAME = re.compile(r"(?:\w+\|)?(SFX_\w*[A-Za-z0-9])")


def game_list():
    """the names of the retail game's list (the file's last; the demo's stands before it)"""
    text = open(LIST, encoding="utf-8", errors="replace").read()
    text = text[text.rindex("SoundEffectEntry pssfxlist[] = {"):]
    text = text[:text.index("\n};")]
    return {m.group(1) for m in ENTRY.finditer(text)}


def words(text):
    """each string literal that is a whole sound name, and where it stands; comments left out"""
    for t in TOKEN.finditer(text):
        m = NAME.fullmatch(t.group(1) or "")
        if m is not None:
            yield m.group(1), t.start()


def sources(*tops):
    for top in tops:
        for at, dirs, files in os.walk(os.path.join(ROOT, top)):
            for f in sorted(files):
                if f.endswith(EXTS):
                    path = os.path.join(at, f)
                    text = open(path, encoding="utf-8", errors="replace").read()
                    if "SFX_" in text:
                        yield os.path.relpath(path, ROOT).replace("\\", "/"), text


def problems(verbose=False):
    """the bad names, a line each (testpass.py lint runs it too)"""
    names = game_list()
    if len(names) < 1000:
        return ["the game's list wasn't read (%d names)" % len(names)]
    odd = []
    for path, text in sources("port"):
        for name, at in words(text):
            if name not in names and name not in ALLOWED.get(path, ()) and not SPM.match(name):
                odd.append((path, text.count("\n", 0, at) + 1, name))
    if not odd:
        return []
    # (the game's own code read only then)
    asked = {n for path, text in sources("src", "rels") if path != "src/pmario_sound.c" for n, _ in words(text)}
    if verbose:
        for o in odd:
            if o[2] in asked:
                print("%s:%d: %s: silent, as in the game's own scripts" % o)
    return ["%s:%d: no such sound: %s" % o for o in odd if o[2] not in asked]


def main():
    bad = problems("-v" in sys.argv)
    for b in bad:
        print(b)
    print("sfx_name_lint: %d bad" % len(bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
