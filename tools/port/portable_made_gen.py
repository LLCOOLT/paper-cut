#!/usr/bin/env python3
"""A User folder just made portable, as a testpass row's user_gen makes it (portable_play_before_start): DEST is its
portable_made_from.txt, the note "Make this copy portable" leaves for the first start from it
(port/settings/features/portable_copy.h), and the folder it was made of stands beside the program's folder, played on
since: one file as it was, one changed, one new, one gone. Made-up files, no game data.
usage: portable_made_gen.py DEST"""
import os
import sys


def main():
    dest = os.path.abspath(sys.argv[1])
    user = os.path.dirname(dest)
    old = os.path.join(os.path.dirname(os.path.dirname(user)), "system")
    mark = "1766000000-1"
    lines = [old.replace("\\", "/"), mark]
    for name, then, now in (("as it was.txt", "the same", "the same"), ("changed.txt", "before", "played on"),
                            ("new.txt", None, "made after the copy"), ("gone.txt", "dropped since", None)):
        for folder, text in ((user, then), (old, now)):
            if text is not None:
                os.makedirs(os.path.join(folder, "Portable test"), exist_ok=True)
                with open(os.path.join(folder, "Portable test", name), "w", encoding="utf-8", newline="\n") as f:
                    f.write(text)
        if then is not None:
            size, when = len(then), 1  # (the time then: of a file from before the copy, but the one that is as it was)
            if then == now:
                when = os.stat(os.path.join(old, "Portable test", name)).st_mtime_ns
            lines.append(f"{size}\t{when}\tPortable test/{name}")
    with open(os.path.join(old, "portable_made.txt"), "w", encoding="utf-8", newline="\n") as f:
        f.write(mark)
    with open(dest, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")


if __name__ == "__main__":
    main()
