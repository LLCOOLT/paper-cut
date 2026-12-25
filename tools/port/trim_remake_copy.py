#!/usr/bin/env python3
"""A copy of the tester's own remake folder with only some of its folders, as a phone's often is (hard links where the
drive lets it: nothing is written into the tester's own). Used by tests/port/testpass/remakeset_trimmed*.json, remakeset_sound_*.json.
trim_remake_copy.py DEST FROM FOLDER...   (FOLDER "sound/*": what is in sound, without the folder itself)"""
import os
import shutil
import sys


def one(a, b):
    try:
        os.link(a, b)
    except OSError:
        shutil.copyfile(a, b)
    return b


dest, src, folders = sys.argv[1], sys.argv[2], sys.argv[3:]
for f in folders:
    inner = f.endswith("/*")
    name = f[:-2] if inner else f
    shutil.copytree(os.path.join(src, name), dest if inner else os.path.join(dest, name), copy_function=one,
                    dirs_exist_ok=True)
