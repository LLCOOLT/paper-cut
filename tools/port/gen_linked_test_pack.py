#!/usr/bin/env python3
"""A test pack for the linked games' texture packs (port/settings/features/linked_tex.cpp), made at test time from
another run's $TTYD_LINKEDTEX_DUMP pictures (the player's own ROM and discs, never committed):

    gen_linked_test_pack.py DEST DUMPDIR GAME COUNT

DEST is the pack's folder (textures/<game>/<pack> in the fresh user folder), DUMPDIR the dump run's dump folder,
GAME pm64, spm or ss, COUNT how many of the dumped pictures (the largest first) or "all". Each is recoloured (its
red, green and blue turned round, a strong magenta-green look no game texture has) and drawn 4x as large (nearest),
under the same name, so a picture from the pack is plain to see in a capture. Sticker Star's pack gets the pack.json
Citra writes (new hash, PNGs upright)."""
import json
import os
import sys

from PIL import Image


def main():
    if len(sys.argv) != 5:
        sys.exit(__doc__)
    dest, dump, game, count = sys.argv[1:]
    src = os.path.join(dump, game)
    names = sorted(n for n in os.listdir(src) if n.lower().endswith(".png")) if os.path.isdir(src) else []
    if not names:
        sys.exit(f"no {game} dumps in {src}")
    sizes = []
    for n in names:
        with Image.open(os.path.join(src, n)) as im:
            sizes.append((im.width * im.height, n))
    sizes.sort(key=lambda t: (-t[0], t[1]))
    pick = [n for _, n in sizes] if count == "all" else [n for _, n in sizes[: int(count)]]
    os.makedirs(dest, exist_ok=True)
    for n in pick:
        with Image.open(os.path.join(src, n)) as im:
            im = im.convert("RGBA")
            r, g, b, a = im.split()
            out = Image.merge("RGBA", (b, r, g, a)).resize((im.width * 4, im.height * 4), Image.NEAREST)
            out.save(os.path.join(dest, n))
        print(f"{game}: {n}")
    if game == "ss":
        with open(os.path.join(dest, "pack.json"), "w", encoding="utf-8") as f:
            json.dump({"author": "test", "version": "1.0", "description": "linked_tex test pack",
                       "options": {"skip_mipmap": False, "flip_png_files": True, "use_new_hash": True}}, f, indent=2)
    print(f"{len(pick)} pictures in {dest}")


if __name__ == "__main__":
    main()
