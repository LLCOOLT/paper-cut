#!/usr/bin/env python3
"""A small text file for a test pass scenario's user folder (its "user_gen"): TEXT written to DEST, made with its
folders. E.g. a remake 2D set's ready.txt naming another folder, as a phone's app update moves the linked folder's
path: the set is made again while the game starts.

usage: user_text_file.py DEST TEXT [PLACE]
PLACE: the file is DEST/PLACE, a * in its folder's name standing for what a row can't know (a texture set's number is
the build's: DEST textures/_remake, PLACE ui-t*/ready.txt): the one folder there that fits, an error when there is none
or more than one.
"""
import glob
import os
import sys


def main():
    if len(sys.argv) not in (3, 4):
        sys.exit(__doc__)
    dest, text = sys.argv[1], sys.argv[2]
    if len(sys.argv) == 4:
        folder, name = os.path.split(os.path.join(dest, sys.argv[3]))
        fit = glob.glob(folder)
        if len(fit) != 1:
            sys.exit(f"user_text_file.py: {len(fit)} folders fit {folder}, one was asked for")
        dest = os.path.join(fit[0], name)
    os.makedirs(os.path.dirname(os.path.abspath(dest)), exist_ok=True)
    with open(dest, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)


if __name__ == "__main__":
    main()
