#!/usr/bin/env python3
"""A save sync folder as a testpass row's user_gen makes it (the folder_sync_* rows): DEST is the user folder's
sync_folder.txt, written with the path of a sync folder made beside it (<user>/sync_test), whose <region>/Card A
holds made-up card files (no game data: a header and zeros) of the kinds a sync folder can hold besides whole saves.
usage: sync_folder_gen.py DEST [--region USA] KIND...
  partial   the save under its own name, cut short (a sync app still writing it): 3 of its 17 blocks
  conflict  a whole save under a sync app's conflict name (Syncthing's .sync-conflict-...)
  copy      a whole save under a cloud app's duplicate name ("... (1).gci")"""
import os
import sys

BLOCK = 0x2000
HEADER = 0x40
NAME = "01-G8ME-mariost_save_file"


def card_file(blocks, whole_blocks):
    head = bytearray(HEADER)
    head[0:4] = b"G8ME"
    head[4:6] = b"01"
    head[8:8 + len("mariost_save_file")] = b"mariost_save_file"
    head[0x38] = blocks >> 8
    head[0x39] = blocks & 0xFF
    return bytes(head) + bytes(whole_blocks * BLOCK)


def main():
    args = sys.argv[1:]
    if not args:
        sys.exit(__doc__)
    dest = args.pop(0)
    region = "USA"
    if args[:1] == ["--region"]:
        region = args[1]
        args = args[2:]
    user = os.path.dirname(os.path.abspath(dest))
    folder = os.path.join(user, "sync_test")
    card = os.path.join(folder, region, "Card A")
    os.makedirs(card, exist_ok=True)
    for kind in args:
        if kind == "partial":
            name, data = NAME + ".gci", card_file(17, 3)
        elif kind == "conflict":
            name, data = NAME + ".sync-conflict-20261214-101010-ABCDEFG.gci", card_file(17, 17)
        elif kind == "copy":
            name, data = NAME + " (1).gci", card_file(17, 17)
        else:
            sys.exit(f"unknown kind {kind}")
        with open(os.path.join(card, name), "wb") as f:
            f.write(data)
    with open(dest, "w", encoding="utf-8", newline="\n") as f:
        f.write(folder.replace("\\", "/"))


if __name__ == "__main__":
    main()
