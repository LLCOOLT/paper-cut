#!/usr/bin/env python3
"""The records Paper Cut keeps for a save file outside the save, as a played file leaves them, for the test pass
rows that prove none of them is lost (records_*, "user_gen"; compared after the run by the row's "user_kept"):
the Album, the Scrapbook with a picture and a postcard, the challenge seals, the lifetime numbers, achievements,
Tattle Log counts, shops seen, area maps, stickers, dishes, the recap's date, the Journal's pins and the loadouts.

usage: records_seed.py DEST [--file N] [--name NAME] [--game G8MP01] [--album-only] [--from-070] [--card-id ID] [--owner ID] [--kept ID] [--no-records]
  DEST: any file in the user folder (its folder is where the records go; a mark is written there)
  --card-id ID: the card's file N gets that Paper Cut id (its card is there already: the row's user_gen before)
  --owner ID: the slot's records are said to be that save's (Save files/USA/record_owners.txt)
  --kept ID: another, smaller set under that id in the library (and its save, the card's file N, as save.bin)
  --cut-album: the Album as a power cut leaves it: cut in the middle of a line, its backup whole
  --from-070: the Album as 0.7.0 and the first 0.7.1 playtests wrote it (no "name=" line, no backup)
"""
import argparse
import os
import struct
import zlib

GAME = "G8ME01"
ALBUM = [1, 6, 9, 20, 31, 66, 69, 77, 81, 130, 131, 140, 150, 160, 170, 180, 190, 200, 210, 220, 240, 250, 300, 330]


def png(w, h, rgb):
    raw = b"".join(b"\0" + bytes(rgb) * w for _ in range(h))
    out = b"\x89PNG\r\n\x1a\n"
    for kind, data in ((b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)), (b"IDAT", zlib.compress(raw)), (b"IEND", b"")):
        out += struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("dest")
    ap.add_argument("--file", type=int, default=1)
    ap.add_argument("--name", default="")
    ap.add_argument("--game", default=GAME, choices=("G8ME01", "G8MP01", "G8MJ01"))
    ap.add_argument("--album-only", action="store_true")
    ap.add_argument("--from-070", action="store_true")
    ap.add_argument("--cut-album", action="store_true")
    ap.add_argument("--no-records", action="store_true")
    ap.add_argument("--old-stickers", action="store_true", help="only a finished game's stickers' record")
    for o in ("--card-id", "--owner", "--kept"):
        ap.add_argument(o, default="")
    a = ap.parse_args()
    game, region = a.game, {"E": "USA", "P": "EUR", "J": "JAP"}[a.game[3]]
    letters = {"E": "us", "P": "eu", "J": "jp"}[a.game[3]]
    user, n, name = os.path.dirname(a.dest), a.file, f"name={a.name}"

    def put(rel, data):
        path = os.path.join(user, rel)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "wb") as f:
            f.write(data if isinstance(data, bytes) else ("\n".join(data) + "\n").encode())

    card = os.path.join(user, f"{region}/Card A/01-{game[:4]}-mariost_save_file.gci")
    at = 0x40 + 0x2000 + 0x4000 * (n - 1)

    def block(image, save_id):  # port/include/port/cardsave_pc.h: PORT_CARD_EXTRA_AT, _SIZE
        text = f"pcx1\nid={save_id}\nchar=mario\n".encode()
        return image[:0x3800] + text + b"\0" * (0x7F0 - len(text)) + image[0x3800 + 0x7F0:]

    if a.card_id or a.kept:
        with open(card, "rb") as f:
            gci = bytearray(f.read())
    if a.kept:
        lib = f"Save files/{region}/{a.kept}"
        put(f"{lib}/save.bin", block(bytes(gci[at:at + 0x4000]), a.kept))
        put(f"{lib}/slot/album.txt", ["# kept", name, "had 60", "had 61"])
        put(f"{lib}/slot/seals.txt", ["# kept", name, "held 9 0", "run 0", "story 16", "chapter 3 16"])
        put(f"{lib}/slot/scrapbook/book.txt", ["# kept", name, "hw 405", "pic 56 1 1 1 056_1_1.png"])
        put(f"{lib}/slot/scrapbook/056_1_1.png", png(64, 48, (10, 90, 60)))
    if a.card_id:
        for k in (at, at + 4 * 0x4000):
            gci[k:k + 0x4000] = block(bytes(gci[k:k + 0x4000]), a.card_id)
        put(os.path.relpath(card, user), bytes(gci))
    if a.owner:
        put(f"Save files/{region}/record_owners.txt", [f"file{k}={a.owner if k == n else ''}" for k in range(1, 5)])
    if a.old_stickers:
        put(f"Stickers/{game}/file{n}.txt", [name, "had 11", "had 120", "had 130", "had 131"])
    if a.no_records or a.old_stickers:
        put(os.path.basename(a.dest), "seeded\n".encode())
        return
    album = ["# Paper Cut's album: what this save file has had, and the hints bought"]
    put(f"Album/{game}/file{n}.txt", album + ([] if a.from_070 else [name]) + [f"had {i}" for i in ALBUM] + ["hint 45"])
    if a.cut_album:  # (the record itself cut in the middle of "had 250", its backup whole)
        put(f"Album/{game}/file{n}.txt.prev", album + [name] + [f"had {i}" for i in ALBUM] + ["hint 45"])
        put(f"Album/{game}/file{n}.txt", ("\n".join(album + [name, "had 1", "had 6", "had 25"])).encode())
    if not a.album_only:
        book = f"Scrapbook/{game}/file{n}"
        put(f"{book}/book.txt", ["# Paper Cut's Scrapbook and Adventure in numbers (port/include/port/scrapbook.h)",
                                 name, "hw 405", "c 0 5000 3 2 100 9 1 0 0 0 0 0 0 1", "c 1 9000 5 4 200 12 1 1 0 0 0 0 0 1",
                                 "pic 39 1 1 1 039_1_1.png", "post 1 1 shot_1.png"])
        put(f"{book}/039_1_1.png", png(64, 48, (200, 120, 40)))
        put(f"{book}/shot_1.png", png(64, 48, (40, 120, 200)))
        put(f"Seals/{game}/file{n}.txt", ["# Paper Cut's challenge seals (port/include/port/seals.h)", name, "held 9 0",
                                          "run 0", "story 32", "chapter 1 32", "chapter 2 32", "boss 1 32"])
        put(f"Stats/{game}/file{n}.txt", [name, "play_frames 900000", "battles_won 210", "superguards 14"])
        put(f"Achievements/{game}/file{n}.txt", [name, "2 2026-01-01", "10 2026-01-02", "c tower_floor 12"])
        put(f"TattleCounts/{game}/file{n}.txt", [name, "t1 99", "t2 41"])
        put(f"ShopLedger/{game}/file{n}.txt", [name, "gor_01 0 128:5 130:8"])
        put(f"AreaMaps/{game}/file{n}.txt", [name, "v gor_01", "v gor_02", "v hei_00", "m gor_01", "m gor_02", "m hei_00"])
        put(f"AreaMaps/{game}/file{n}.saved.txt", [name, "v gor_01", "v gor_02", "v hei_00", "m gor_01", "m gor_02", "m hei_00"])
        put(f"Stickers/{game}/file{n}.txt", [name, "had 130", "had 245", "stick gor_01 0 0 10.00 0.00 20.00 0.0 0"])
        put(f"Recap/{game}/file{n}.txt", ["# Paper Cut: when this file was last played, for its recap", name, "played=1700000000"])
        put(f"gameplus_{letters}_file{n}.txt", ["heard=ffffffff,00000003" + ",00000000" * 7, "seen=00000003,00000000", "stock=2", "tattle=0000abcd",
                                         "loadout0=Bosses", "badges0=240,250"])
        put(f"journal_{letters}_file{n}.txt", ["pin=10.0,20.0,gor_01", "pin=30.0,40.0,hei_00"])
    put(os.path.basename(a.dest), "seeded\n".encode())


main()
