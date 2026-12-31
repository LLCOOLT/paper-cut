#!/usr/bin/env python3
"""Made-up stand-ins for other games' files, by name and folder only, for the row mods_other_games (a game added as a
mod is told apart): one line of text in each, nothing of any game.  gen_test_other_games.py OUT_FOLDER"""
import os
import sys
import zipfile

NAMES = ["Sticker Star.3ds", "notes.dat"] + ["remake/romfs/%s/empty.txt" % d for d in ("sound", "ui", "character", "map")]

for name in NAMES:
    path = os.path.join(sys.argv[-1], name)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8") as f:
        f.write("a made-up test file\n")
with zipfile.ZipFile(os.path.join(sys.argv[-1], "zipped.zip"), "w") as z:
    z.writestr("Some Game/Color Splash.3ds", "a made-up test file\n")
