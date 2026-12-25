#!/usr/bin/env python3
"""A real community texture pack the tester keeps themselves (the linkedtex_*_real rows' "user_gen"), copied into the
row's fresh user folder at test time. Never downloads, never commits: the pack stays where the tester keeps it
({testmods}: $PAPERCUT_TEST_MODS, else local-docs/test-mods).

  copy_test_pack.py DEST FOLDER    DEST (a pack folder in textures/<game>) gets FOLDER's files, its folders kept"""
import os
import shutil
import sys


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    dest, src = sys.argv[1], sys.argv[2]
    if not os.path.isdir(src):
        sys.exit(f"no pack folder {src}")
    shutil.copytree(src, dest, dirs_exist_ok=True)
    print(f"{sum(len(f) for _, _, f in os.walk(dest))} files in {dest}")


if __name__ == "__main__":
    main()
