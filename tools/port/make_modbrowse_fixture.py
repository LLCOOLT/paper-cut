#!/usr/bin/env python3
"""Synthetic stand-ins for the mod browser's rows (tests/port/testpass/modbrowse_*.json, their "user_gen"): made at
test time in DEST, nothing committed. Made-up mods, made-up people, generated pictures: no real listing, no real
mod, no game data. The tests never reach GameBanana ($TTYD_MODBROWSE_API names the listing made here).

  make_modbrowse_fixture.py DEST listing     DEST/listing.json (GameBanana's apiv11 Mod/Index shape: six made-up mods
                                             in three categories) and DEST/<picture>.png beside it (one has none)
  make_modbrowse_fixture.py DEST many        the same with 24 more made-up mods after the six (30 in all: a list that
                                             scrolls, for the scroll bar's rows)
  make_modbrowse_fixture.py DEST downloads   DEST as a Downloads folder: Shine_Sprite_Hats_v1.zip (a mod.json mod),
                                             "Paper Hues Texture Pack/" (tex1_ names), holiday_photos.zip (no mod),
                                             "Big Download.zip.crdownload" (still downloading), "Old Mod.zip" (a mod
                                             from two hours ago: there before the start), "Retro Menus.7z" (damaged)
  make_modbrowse_fixture.py DEST one         DEST as a Downloads folder with Shine_Sprite_Hats_v1.zip alone
  make_modbrowse_fixture.py DEST cache       DEST (a file: mods_browse_cache.json) as Paper Cut keeps the listing, an
                                             hour old: two made-up mods (the list shown with no connection)
  make_modbrowse_fixture.py DEST opened      DEST (a file: mods_browse_opened.txt) saying Get opened "Shine Sprite
                                             Hats" a minute ago
  make_modbrowse_fixture.py DEST texlisting  the six, then made-up packs of the linked games (their own GameBanana game
                                             ids: Paper Mario 8116, Super Paper Mario 6576, Sticker Star 6571), one of
                                             them not a texture pack (Browse's Texture packs list)
  make_modbrowse_fixture.py DEST texdownloads  DEST as a Downloads folder: "Flipside HD Pack/" (a Dolphin pack in its
                                             R8PE01 folder: Super Paper Mario's), Toad_Town_Retexture_v2.zip (an N64
                                             pack's PAPER MARIO#... files, opened with Get from the list) and a
                                             mods_browse_opened.txt beside it (copied in by the row's user_gen)
  make_modbrowse_fixture.py DEST texopened   DEST (a file: mods_browse_opened.txt) saying Get opened Paper Mario's
                                             "Toad Town Retexture" a minute ago"""
import json
import os
import struct
import sys
import time
import zipfile
import zlib


def png(path, w, h, seed):
    """a generated picture: stripes in a colour from seed"""
    rows = b""
    for y in range(h):
        row = bytearray([0])
        for x in range(w):
            band = ((x + y + seed * 7) // 6) % 2
            row += bytes([(60 + seed * 37) % 256 if band else 240, (120 + seed * 53) % 256, (200 + seed * 11) % 256])
        rows += bytes(row)

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)

    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) +
                chunk(b"IDAT", zlib.compress(rows)) + chunk(b"IEND", b""))


# the linked games' made-up packs: id, name, author, category, GameBanana game, picture
LINKED = [
    (1000201, "Petal Meadows HD", "BloomTex", "Textures", 8116, True),
    (1000202, "Toad Town Retexture", "MushroomInk", "Skins", 8116, False),
    (1000203, "Flipside HD Textures", "PixlPaint", "Skins", 6576, True),
    (1000204, "Pixl Glow Tweak", "PixlPaint", "Other/Misc", 6576, True),
    (1000205, "Sticker Shine Pack", "StickyFingers", "Skins", 6571, True),
]

MODS = [
    # id, name, author, category, version, likes, views, updated (days ago), added (days ago), picture
    (1000001, "Goombella Recolor (US)", "PaperFan01", "Partner", "1.0", 12, 900, 3, 40, True),
    (1000002, "Shine Sprite Hats", "HatMaker", "Skins", "1.2", 30, 2400, 10, 12, True),
    (1000003, "Crisp Menus HD", "TexturePal", "Textures", "", 8, 5000, 1, 200, True),
    (1000004, "Koops Jacket", "PaperFan01", "Partner", "PAL 2.0", 3, 120, 60, 61, True),
    (1000005, "Rogueport Sunset", "TexturePal", "Textures", "0.9", 45, 7000, 30, 90, False),
    (1000006, "Vivian Hair Ribbon", "RibbonCo", "Skins", "", 0, 15, 5, 5, True),
]


# (many: made-up names in turn, older than the six, so the six stay first by last update)
EXTRA_WORDS = ["Paper", "Star", "Glitz", "Boggly", "Keelhaul", "Petal", "Twilight", "Fahr", "Poshley", "Excess"]
EXTRA_KINDS = ["Recolor", "Hat", "Menu Font", "Badge Icons", "Sky", "Music Swap"]
EXTRA = [(1000100 + n, "%s %s %d" % (EXTRA_WORDS[n % 10], EXTRA_KINDS[n % 6], n + 1), "Maker%02d" % (n % 7),
          ["Skins", "Textures", "Partner"][n % 3], "1.%d" % (n % 4), n % 9, 50 + n * 13, 100 + n * 5, 300 + n, n % 4 != 1)
         for n in range(24)]


def listing(dest, many=False, linked=False):
    os.makedirs(dest, exist_ok=True)
    now = int(time.time())
    records = []
    for i, (mid, name, author, cat, ver, likes, views, upd, added, pic) in enumerate(MODS + (EXTRA if many else [])):
        r = {
            "_idRow": mid, "_sModelName": "Mod", "_sSingularTitle": "Mod", "_sName": name,
            "_sProfileUrl": "https://gamebanana.com/mods/%d" % mid,
            "_tsDateAdded": now - added * 86400, "_tsDateModified": now - upd * 86400, "_bHasFiles": True,
            "_aTags": [], "_aSubmitter": {"_idRow": 9000 + i, "_sName": author},
            "_aGame": {"_idRow": 7030, "_sName": "Paper Mario: The Thousand Year Door"},
            "_aRootCategory": {"_sName": cat}, "_sVersion": ver, "_bIsObsolete": False,
            "_nLikeCount": likes, "_nViewCount": views,
            "_aPreviewMedia": {"_aImages": []},
        }
        if pic:
            file = "thumb_%d.png" % mid
            png(os.path.join(dest, file), 110, 88, i % 9)
            r["_aPreviewMedia"]["_aImages"].append({"_sType": "screenshot",
                                                     "_sBaseUrl": "https://images.gamebanana.com/img/ss/mods",
                                                     "_sFile": file, "_sFile220": file})
        records.append(r)
    for i, (mid, name, author, cat, game, pic) in enumerate(LINKED if linked else []):
        r = dict(records[0], _idRow=mid, _sName=name, _aSubmitter={"_idRow": 9100 + i, "_sName": author},
                 _aGame={"_idRow": game, "_sName": "made-up"}, _aRootCategory={"_sName": cat}, _sVersion="",
                 _nLikeCount=5 + i, _nViewCount=100 + i, _tsDateModified=now - (2 + i) * 86400,
                 _aPreviewMedia={"_aImages": []})
        if pic:
            file = "thumb_%d.png" % mid
            png(os.path.join(dest, file), 110, 88, (i + 3) % 9)
            r["_aPreviewMedia"] = {"_aImages": [{"_sType": "screenshot",
                                                 "_sBaseUrl": "https://images.gamebanana.com/img/ss/mods",
                                                 "_sFile": file, "_sFile220": file}]}
        records.append(r)
    # not this game's, and not a mod: both left out
    records.append(dict(records[0], _idRow=1000099, _sName="Another Game's Mod", _aGame={"_idRow": 19143}))
    records.append({"_idRow": 112733, "_sModelName": "Question", "_sName": "A question, not a mod"})
    page = {"_aMetadata": {"_nRecordCount": len(records), "_bIsComplete": True, "_nPerpage": 50}, "_aRecords": records}
    with open(os.path.join(dest, "listing.json"), "w", encoding="utf-8") as f:
        json.dump(page, f, indent=1)


def modzip(path, mid, name):
    with zipfile.ZipFile(path, "w") as z:
        z.writestr("%s/mod.json" % name.replace(" ", "_"),
                   json.dumps({"id": mid, "name": name, "version": "1.2", "author": "HatMaker",
                               "description": "A synthetic test mod (no game data)."}))
        z.writestr("%s/readme.txt" % name.replace(" ", "_"), "Synthetic test mod for Paper Cut.\n")


def downloads(dest, one):
    os.makedirs(dest, exist_ok=True)
    modzip(os.path.join(dest, "Shine_Sprite_Hats_v1.zip"), "dev.test.shinehats", "Shine Sprite Hats")
    if one:
        return
    tex = os.path.join(dest, "Paper Hues Texture Pack", "textures")
    os.makedirs(tex, exist_ok=True)
    png(os.path.join(tex, "tex1_8x8_00000000deadbeef_14.png"), 8, 8, 3)
    with zipfile.ZipFile(os.path.join(dest, "holiday_photos.zip"), "w") as z:
        z.writestr("notes.txt", "Not a mod.\n")
    with open(os.path.join(dest, "Big Download.zip.crdownload"), "wb") as f:
        f.write(b"PK\x03\x04 partial")
    old = os.path.join(dest, "Old Mod.zip")
    modzip(old, "dev.test.oldmod", "Old Mod")
    then = time.time() - 2 * 3600
    os.utime(old, (then, then))
    with open(os.path.join(dest, "Retro Menus.7z"), "wb") as f:
        f.write(b"7z\xbc\xaf\x27\x1c synthetic")


def texdownloads(dest):
    os.makedirs(dest, exist_ok=True)
    spm = os.path.join(dest, "Flipside HD Pack", "R8PE01")
    os.makedirs(spm, exist_ok=True)
    png(os.path.join(spm, "tex1_8x8_00000000cafef00d_14.png"), 8, 8, 5)
    with zipfile.ZipFile(os.path.join(dest, "Toad_Town_Retexture_v2.zip"), "w") as z:
        z.writestr("PAPER MARIO/readme.txt", "Synthetic test pack for Paper Cut (no game data).\n")
        buf = os.path.join(dest, "_pm64.png")
        png(buf, 8, 8, 6)
        z.write(buf, "PAPER MARIO/PAPER MARIO#1234ABCD#0#2_all.png")
        os.remove(buf)


def texopened(dest):
    os.makedirs(os.path.dirname(os.path.abspath(dest)), exist_ok=True)
    with open(dest, "w", encoding="utf-8", newline="\n") as f:
        f.write("%d\tToad Town Retexture\tpm64\n" % (int(time.time()) - 60))


def opened(dest):
    os.makedirs(os.path.dirname(os.path.abspath(dest)), exist_ok=True)
    with open(dest, "w", encoding="utf-8", newline="\n") as f:
        f.write("%d\tShine Sprite Hats\n" % (int(time.time()) - 60))


def cache(dest):
    now = int(time.time())
    mods = [{"id": mid, "name": name, "author": author, "category": cat, "version": ver, "thumb": "", "likes": likes,
             "views": views, "updated": now - upd * 86400, "added": now - added * 86400}
            for (mid, name, author, cat, ver, likes, views, upd, added, _) in MODS[:2]]
    with open(dest, "w", encoding="utf-8") as f:
        json.dump({"version": 1, "at": now - 3600, "mods": mods}, f)


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    dest, what = sys.argv[1], sys.argv[2]
    if what in ("listing", "many", "texlisting"):
        listing(dest, what == "many", what == "texlisting")
    elif what == "texdownloads":
        texdownloads(dest)
    elif what == "texopened":
        texopened(dest)
    elif what in ("downloads", "one"):
        downloads(dest, what == "one")
    elif what == "cache":
        cache(dest)
    elif what == "opened":
        opened(dest)
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main()
