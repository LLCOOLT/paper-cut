#!/usr/bin/env python3
"""A user folder's files as an older release left them, for the upg071_file_* rows (user_gen): from the presets and
setups of tests/port/upgrade/presets_replay.txt and the per-file settings of per_file.txt (gen_presets_replay.py).

  old_files.py DEST settings OF [key=value ...]     settings.txt of that preset or setup, with these lines over it
  old_files.py DEST card SEGMENT --file SPEC ...    a memory card, each file a full-run checkpoint (s5_card.py)

OF is a section's name ("0.7.0 setup plus,original,"). A SPEC is s5_card.py's, and an entry "@OF" in it stands for
every per-file setting as that release would save it on that preset or setup; entries before it change one first
("=quick_swap=0", a rule's key too). Example: "id=00000000a7100002|char=mario|=difficulty=2|@0.7.0 setup plus,original,"."""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
DIR = os.path.join(os.path.dirname(os.path.dirname(HERE)), "tests", "port", "upgrade")


def sections(path):
    out, now = {}, None
    for line in open(path, encoding="utf-8").read().split("\n"):
        if line.startswith("["):
            now = out.setdefault(line[1:-1], [])
        elif line and line[0] != "#":
            now.append(line)
    return out


def values(of):
    lines = sections(os.path.join(DIR, "presets_replay.txt")).get(of)
    if lines is None:
        sys.exit(f"old_files: no section [{of}] in presets_replay.txt")
    return dict(line.split("=", 1) for line in lines if not line.startswith("want "))


def rules_hash(keys):  # (save_files.cpp's remakeHash)
    h = 2166136261
    for key in keys:
        for c in key.encode() + b"\n":
            h = ((h ^ c) * 16777619) & 0xFFFFFFFF
    return f"{h:08x}"


def block(of, changes):
    defaults = dict(line.split("=") for line in open(os.path.join(DIR, "0.7.0", "defaults.txt")).read().split("\n")
                    if line and line[0] != "#")
    now = dict(defaults, **values(of))
    now.update(changes)
    release = next(r for r in ("0.7.0 then playtest 2", "playtest 2", "0.7.0", "0.6.0", "0.5.1") if of.startswith(r))
    keys = sections(os.path.join(DIR, "per_file.txt"))[release.replace("0.7.0 then ", "")]
    out = [f"s.{k}={now.get(k, 0)}" for k in keys if not k.startswith("rule ")]
    rules = [k[5:] for k in keys if k.startswith("rule ")]
    if rules:
        out.append(f"s.remake_rules_060={rules_hash(rules)}:" + "".join(str(now.get(k, 0)) for k in rules))
    return out


def main():
    dest, what = sys.argv[1:3]
    if what == "settings":
        now = values(sys.argv[3])
        now.update(a.split("=", 1) for a in sys.argv[4:])
        os.makedirs(os.path.dirname(os.path.abspath(dest)), exist_ok=True)
        with open(dest, "w", encoding="utf-8", newline="\n") as f:
            f.writelines(f"{k}={v}\n" for k, v in now.items())
        return
    args = []
    for a in sys.argv[3:]:
        entries, changes = [], {}
        for e in a.split("|"):
            if e.startswith("="):
                k, v = e[1:].split("=")
                changes[k] = v
            elif e.startswith("@"):
                entries += block(e[1:], changes)
            else:
                entries.append(e)
        args.append("|".join(entries))
    sys.exit(subprocess.run([sys.executable, os.path.join(HERE, "s5_card.py"), dest] + args).returncode)


if __name__ == "__main__":
    main()
