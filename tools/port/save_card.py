#!/usr/bin/env python3
"""A test's card with chosen files, made at test time (testpass.py's user_gen), for the rows about saves themselves.

  save_card.py DEST FILE1 [FILE2 [FILE3 [FILE4]]] [--resume N] [--kept N] [--kept-story N CHAPTER]

A FILE is "-" (empty) or CHECKPOINT[,key=value ...]: a full run's checkpoint (tests/port/full_run/checkpoints/us) with
  story=N         the story's step
  map=NAME        the room (with bero=NAME, the entrance)
  pos=X:Y:Z       where in it
  flag=N gsw=N:V  a saved flag set, a saved byte
  stored=ID/ID    the stored items; badge=ID one more badge in the bag; pieces=N shines=N the counts
  box=ID:REV      the stored items are shared storage's box ID as of its revision REV
  id=HEX          Paper Cut's block, with this file id; s.KEY=V and any other key: its lines
--resume N writes only that file as a card of its own (what quick resume's save is).
--kept N writes only that file as Save files keeps it (Save files/USA/<its id>/save.bin: it was saved on this device).
--shared-box ID:REV:ITEM/ITEM:KEY[/KEY][:REV:ITEM/ITEM (the first file's last save there)] writes shared storage's file instead: the box, its items and the files in it.
--kept-story N CHAPTER writes chapter select's kept state of file N instead, as a release before 0.7.1 did."""

import argparse
import os
import re
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import full_run  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
GLOBAL, POUCH, DATA, EXTRA = 0x8, 0x13E0, 0x2260, 0x3800
STORY, FLAGS, BYTES, LFLAGS, LBYTES = 0x174, 0x178, 0x578, 0xD78, 0xDB8


def put_text(s, at, size, text):
    s[at:at + size] = text.encode("ascii").ljust(size, b"\0")[:size]


def shared_box_first():
    """SHARED_BOX's first flag (port/include/port/save_words.h)"""
    with open(os.path.join(ROOT, "port/include/port/save_words.h"), encoding="utf-8") as f:
        return int(re.search(r"X\(GSWF, SHARED_BOX, (\d+)", f.read()).group(1))


def first_free(s, at, count):
    for i in range(count):
        if struct.unpack_from(">h", s, at + i * 2)[0] == 0:
            return at + i * 2
    sys.exit("save_card: no room in the list")


def make(spec):
    if spec == "-":
        return full_run.empty_slot("us")
    name, *sets = spec.split(",")
    s = bytearray(open(os.path.join(full_run.SEG_DIR, "checkpoints", "us", name + ".sav"), "rb").read())
    lines = []
    for one in sets:
        key, value = one.split("=", 1)
        if key == "story":
            struct.pack_into(">i", s, GLOBAL + STORY, int(value))
        elif key == "map":
            put_text(s, GLOBAL + 0x12C, 16, value)
            put_text(s, GLOBAL + 0x11C, 16, "")
        elif key == "bero":
            put_text(s, GLOBAL + 0x11C, 16, value)
        elif key == "pos":
            struct.pack_into(">3f", s, GLOBAL + 0x11D4, *(float(v) for v in value.split(":")))
        elif key == "flag":
            n = int(value)
            at = GLOBAL + FLAGS + n // 32 * 4
            struct.pack_into(">I", s, at, struct.unpack_from(">I", s, at)[0] | 1 << n % 32)
        elif key == "box":
            box, rev = (int(v) for v in value.split(":"))
            first = shared_box_first()
            for i in range(38):
                if (box | rev << 16) >> i & 1:
                    at = GLOBAL + FLAGS + (first + i) // 32 * 4
                    struct.pack_into(">I", s, at, struct.unpack_from(">I", s, at)[0] | 1 << (first + i) % 32)
        elif key == "gsw":
            n, v = value.split(":")
            s[GLOBAL + BYTES + int(n)] = int(v)
        elif key == "stored":
            ids = [int(v, 0) for v in value.split("/")]
            struct.pack_into(">32h", s, POUCH + 0x1BA, *(ids + [0] * (32 - len(ids))))
        elif key == "badge":
            struct.pack_into(">h", s, first_free(s, POUCH + 0x1FA, 200), int(value, 0))
        elif key == "pieces":
            struct.pack_into(">h", s, POUCH + 0x9A, int(value))
        elif key == "shines":
            struct.pack_into(">h", s, POUCH + 0x9C, int(value))
        else:
            lines.append(f"{key}={value}\n")
    if lines:
        block = ("pcx1\n" + "".join(lines)).encode()
        s[EXTRA:EXTRA + 0x7F0] = block.ljust(0x7F0, b"\0")
    total = sum(s[:DATA])
    struct.pack_into(">II", s, 0x3FF8, total, total ^ 0xFFFFFFFF)
    return bytes(s)


def kept_story(s, chapter):
    """chapters_aurora.c's Snapshot, its first version ("PCC1"): the program's own layout, little-endian"""
    g = GLOBAL
    out = struct.pack("<Ii", 0x50434331, chapter)
    out += s[g + 0x12C:g + 0x13C] + s[g + 0x11BC:g + 0x11D0]
    out += struct.pack("<i", struct.unpack_from(">i", s, g + STORY)[0])
    out += struct.pack("<256I", *struct.unpack_from(">256I", s, g + FLAGS)) + s[g + BYTES:g + BYTES + 0x800]
    out += struct.pack("<16I", *struct.unpack_from(">16I", s, g + LFLAGS)) + s[g + LBYTES:g + LBYTES + 0x400]
    out += struct.pack("<121h", *struct.unpack_from(">121h", s, POUCH + 0xA0))
    out += struct.pack("<8H", *(struct.unpack_from(">H", s, POUCH + i * 0xE)[0] for i in range(8)))
    out += struct.pack("<Hh", *struct.unpack_from(">H", s, POUCH + 0x8C), *struct.unpack_from(">h", s, POUCH + 0x7C))
    return out + b"\0" * 8


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("dest")
    ap.add_argument("files", nargs="*")
    ap.add_argument("--resume", type=int, default=0)
    ap.add_argument("--kept", type=int, default=0)
    ap.add_argument("--kept-story", type=int, nargs=2)
    ap.add_argument("--shared-box")
    a = ap.parse_args()
    if a.shared_box:
        box, rev, items, keys, *last = a.shared_box.split(":")
        text = f"box={items.replace('/', ',')}\nmark={box} {rev}\n" + "".join(f"member={k}\n" for k in keys.split("/"))
        if last:  # (the first file's last save here: its revision and its list)
            text += f"last.{keys.split('/')[0]}={last[0]} 0 0 {last[1].replace('/', ',')}\n"
        os.makedirs(os.path.dirname(os.path.abspath(a.dest)), exist_ok=True)
        with open(a.dest, "w", newline="\n", encoding="utf-8") as f:
            f.write(text)
        return
    slots = [make(f) for f in a.files] + [full_run.empty_slot("us")] * (4 - len(a.files))
    if a.kept_story:
        data = kept_story(slots[a.kept_story[0] - 1], a.kept_story[1])
    elif a.kept:
        data = slots[a.kept - 1]
    elif a.resume:
        data = full_run.gci_from_slot(slots[a.resume - 1], "us")
    else:
        card = full_run.gci_from_slot(slots[0], "us")
        data = card[:full_run.GCI_HEADER + full_run.META] + b"".join(slots) * 2
    os.makedirs(os.path.dirname(os.path.abspath(a.dest)), exist_ok=True)
    with open(a.dest, "wb") as f:
        f.write(data)


if __name__ == "__main__":
    main()
