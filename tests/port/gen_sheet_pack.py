#!/usr/bin/env python3
"""A made-up texture pack for paper_sheets_pack.json: the L Emblem's plane sheet (p_hikohki_g), its four pictures of the
fold (2 to 5) as plain orange with a blue frame, under the names a pack of the tester's own disc has. No game pixels.
usage: gen_sheet_pack.py OUTDIR DISC"""
import os
import struct
import sys
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from hd_check import gcdisc, xxh64  # noqa: E402

FILE = "a/p_hikohki_g-"


def png(path, w, h):
    edge = bytes((20, 60, 255, 255))
    row = b"\0" + edge * 6 + bytes((255, 140, 0, 255)) * (w - 12) + edge * 6
    raw = (b"\0" + edge * w) * 6 + row * (h - 12) + (b"\0" + edge * w) * 6

    def chunk(k, d):
        return struct.pack(">I", len(d)) + k + d + struct.pack(">I", zlib.crc32(k + d) & 0xFFFFFFFF)
    with open(path, "wb") as f:
        f.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)) +
                chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))


def main():
    out, iso = sys.argv[1], sys.argv[2]
    os.makedirs(out, exist_ok=True)
    d = gcdisc.Disc(iso).read(FILE)
    table = struct.unpack(">I", d[8:12])[0]
    for i in range(2, 6):
        head = struct.unpack(">I", d[table + i * 8:table + i * 8 + 4])[0]
        h, w, fmt, at = struct.unpack(">HHII", d[head:head + 12])
        size = (w + 7) // 8 * ((h + 7) // 8) * 32  # (CMPR)
        assert fmt == 14
        png(os.path.join(out, f"tex1_{w}x{h}_{xxh64(d[at:at + size]):016x}_{fmt}.png"), w * 2, h * 2)


if __name__ == "__main__":
    main()
