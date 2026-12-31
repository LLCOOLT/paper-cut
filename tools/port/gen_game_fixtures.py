#!/usr/bin/env python3
"""Stand-ins for Add a game's tests (port/settings/features/your_games.cpp, portYourGamesIdentify): files and
folders that carry only what identification reads, a header's ID or a folder's names, and nothing of any game.

  gen_game_fixtures.py DEST KIND [ISO]

KIND:
  pm64_v64     an N64 ROM header in the byte-swapped (.v64) order, game code NMQE: known as Paper Mario 64 (US);
               it doesn't link (its SHA-1 is no release's), so the launcher says why
  pm64_n64     the same in the little-endian (.n64) order
  spm_plain    a plain Wii disc header (the Wii magic, ID R8PE01): Super Paper Mario as an encrypted .iso
  remake       a folder with the remake's folder names (sound, ui, character/pera, map/field), empty
  remake_part  a folder with ui only (part of the remake's files)
  unknown      a text file: not one of the games
  ttyd_cut     the first 32 MB or so of the player's own disc image ISO (its header, program and whole file list): a copy
               that stopped early (the run's own folder only, as every file made here)
  zip          a zip with a text file in it
  nsp          a Switch package's first bytes (PFS0) and nothing after them
  nsp_folder   a folder with such a package in it, nothing extracted
  rvz_broken   an RVZ file's magic and nothing readable after it: a damaged or half-copied disc image

Made at test time (testpass.py's user_gen), never committed as data.
"""
import os
import struct
import sys


def rom_header(order):
    h = bytearray(0x1000)
    h[0:4] = bytes([0x80, 0x37, 0x12, 0x40])  # the N64 boot word, big-endian (.z64)
    h[0x20:0x34] = b"PAPER CUT FIXTURE   "
    h[0x3B:0x3F] = b"NMQE"
    if order == "v64":
        for i in range(0, len(h), 2):
            h[i], h[i + 1] = h[i + 1], h[i]
    elif order == "n64":
        for i in range(0, len(h), 4):
            h[i:i + 4] = h[i:i + 4][::-1]
    return bytes(h)


def main():
    dest, kind = sys.argv[1], sys.argv[2]
    parent = os.path.dirname(dest)
    if parent:
        os.makedirs(parent, exist_ok=True)
    if kind in ("pm64_v64", "pm64_n64"):
        with open(dest, "wb") as f:
            f.write(rom_header(kind[5:]))
    elif kind == "spm_plain":
        h = bytearray(0x8000)
        h[0:6] = b"R8PE01"
        h[0x18:0x1C] = struct.pack(">I", 0x5D1C9EA3)
        with open(dest, "wb") as f:
            f.write(bytes(h))
    elif kind in ("remake", "remake_part"):
        names = ("sound", "ui", "character/pera", "map/field") if kind == "remake" else ("ui",)
        for name in names:
            os.makedirs(os.path.join(dest, name), exist_ok=True)
    elif kind == "zip":
        import zipfile
        with zipfile.ZipFile(dest, "w") as z:
            z.writestr("game.txt", "a fixture " * 20)
    elif kind in ("nsp", "nsp_folder"):
        if kind == "nsp_folder":
            os.makedirs(dest, exist_ok=True)
            dest = os.path.join(dest, "game.nsp")
        with open(dest, "wb") as f:
            f.write(b"PFS0" + bytes(0x1000))
    elif kind == "rvz_broken":
        with open(dest, "wb") as f:
            f.write(b"RVZ\x01" + bytes(0x4000))
    elif kind == "ttyd_cut":
        with open(sys.argv[3], "rb") as f:
            f.seek(0x424)
            fst, size = struct.unpack(">II", f.read(8))
            f.seek(0)
            head = f.read(max(32 << 20, fst + size))
        with open(dest, "wb") as f:
            f.write(head)
    elif kind == "unknown":
        with open(dest, "w") as f:
            f.write("Not a game: a test file for Add a game.\n" * 64)
    else:
        sys.exit("unknown kind " + kind)
    return 0


if __name__ == "__main__":
    sys.exit(main())
