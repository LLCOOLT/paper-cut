#!/usr/bin/env python3
"""The Wardrobe's costumes from behind (docs/COSTUMES.md): the model a/pc_costume_back, whose cards are the
pictures costume_back.recipe makes from the player's disc.

The enemies the costumes are cut from are only ever drawn from the side they face, so a wearer who turns his back
had a side view stuck on it. This model has one card for each costume that needs a picture of its own from behind;
costume_pc.c draws the worn one's on the wearer's back.

port/assets/luigi/costume_back.bin is the model file the game reads (src/driver/animdrv.c): flat cards of our own,
no disc data in it. Its textures (a/pc_costume_back-) are made at startup, in ART's order (luigi_model_pc.c).
A card's size is in the units of Mario's model (he is 23.5 tall), its middle at the origin: where it goes on each
wearer is costume_fit.inc's (gen_costume_fit.py).

  costume_back.py            write port/assets/luigi/costume_back.bin
  costume_back.py --check    exit 1 if it differs from what this writes
"""
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)

import bowser_back as B  # noqa: E402
import ttyd_anim as T  # noqa: E402

OUT = os.path.join(REPO, "port", "assets", "luigi", "costume_back.bin")
RECIPE = os.path.join(REPO, "port", "assets", "luigi", "art", "recipes", "costume_back.recipe")
NAME = "pc_costume_back"

# (the group's and the picture's name, the picture's width and height in texels, the card's width in model units):
# the pictures in the order of luigi_model_pc.c's kCostumeBackArt
CARDS = [
    ("koopa", 152, 120, 12.6),
    ("para", 152, 88, 21.0),
    ("parag", 96, 56, 17.5),
    ("boo", 112, 112, 27.0),
    ("key", 40, 64, 4.4),
    ("buzzy", 152, 120, 12.6),
    ("spiny", 144, 136, 14.5),
]


def model():
    t = {name: [] for name, _s, _c in T.TABLES}
    empty = {name: [] for name, _s, _c in T.TABLES}
    t["vis"].append(b"\x01")
    half = 0.0
    for i, (name, w, h, units) in enumerate(CARDS):
        x, y = units / 2.0, units * h / w / 2.0
        half = max(half, x, y)
        g = B._mesh(empty, t, name, [(-x, -y, 0.0), (x, -y, 0.0), (-x, y, 0.0), (x, y, 0.0)],
                    [(0.0, 1.0), (1.0, 1.0), (0.0, 0.0), (1.0, 0.0)], 1, i, 0, i - 1)
        t["groups"].append(g)
    root = bytearray(0x58)
    root[0:64] = T._pad_name("root", 64)
    struct.pack_into(">6i", root, 0x40, -1, len(CARDS) - 1, -1, 0, len(t["node"]), 0)
    t["node"] += [struct.pack(">f", v) for v in [0.0] * 3 + [1.0] * 3 + [0.0] * 18]
    t["groups"].append(bytes(root))
    p = T.PoseFile()
    p.tables = t
    p.set_names(NAME, NAME)
    struct.pack_into(">Iii6f", p.header, 0xC4, 1, int(half), int(half * 2), -half, -half, -0.1, half, half, 0.1)
    a = T.Anim("Z_1")
    a.bbox = (-half, -half, -0.1, half, half, 0.1)
    a.keys = [T.Key(0.0)]
    p.anims = [a]
    data = p.build()
    ok, why = T.check_model(data, lambda n: True)
    if not ok:
        raise SystemExit("costume_back: the model fails its check: " + why)
    return data


def art_images(disc):
    """the pictures made from the disc (its extracted folder): [(w, h, rgba rows)], CARDS' order"""
    sys.path.insert(0, os.path.join(REPO, "port", "assets", "luigi", "art", "tools"))
    import recipes as R
    run = R.Runner(R.Disc(disc))
    with open(RECIPE, encoding="utf-8") as f:
        text = f.read()
    out = []
    for name, w, h, _units in CARDS:
        im = run.make(text, "art/models/%s/%s.png" % (NAME, name))
        if (im.w, im.h) != (w, h):
            raise SystemExit("costume_back: %s is %dx%d, its card %dx%d" % (name, im.w, im.h, w, h))
        out.append((im.w, im.h, [[tuple(im.px[y * im.w + x]) for x in range(im.w)] for y in range(im.h)]))
    return out


def main(argv):
    data = model()
    old = open(OUT, "rb").read() if os.path.exists(OUT) else None
    if "--check" in argv:
        print("costume_back: %s" % ("as written" if old == data else "differs from what it writes (run it)"))
        return 0 if old == data else 1
    if old != data:
        with open(OUT, "wb") as f:
            f.write(data)
    print("costume_back: %d cards, %d bytes" % (len(CARDS), len(data)))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
