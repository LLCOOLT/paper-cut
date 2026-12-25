#!/usr/bin/env python3
"""docs/MUSIC_TRACKS.md: every name a music file can take, in the music folder or a mod's music/ folder
(port/include/port/music.h, docs/MODDING.md "music/: music packs"), made from the code: the game's track list
(src/pmario_sound.c psbgmlist, the release's table), Paper Cut's readable names (port/src/common/music_names_pc.c),
Paper Mario 64's songs (port/src/common/pm64_music_pc.c kSongNames, named as portPm64SongFileName names them) and
Super Paper Mario's streams (port/src/common/spm_pc.c kSpmFileNames). Only names: nothing of any game's music.

  gen_music_tracks.py            write docs/MUSIC_TRACKS.md
  gen_music_tracks.py --check    fail if it is out of date
"""
import argparse
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
OUT = os.path.join(REPO, "docs", "MUSIC_TRACKS.md")


def read(rel):
    with open(os.path.join(REPO, rel), encoding="utf-8") as f:
        return f.read()


def game_tracks():
    src = read("src/pmario_sound.c")
    tables = [m.start() for m in re.finditer(r"SoundBGMEntry psbgmlist\[\] = \{", src)]
    if not tables:
        sys.exit("gen_music_tracks: no psbgmlist in src/pmario_sound.c")
    body = src[tables[-1]:src.index("};", tables[-1])]  # (the release's: the demo's comes first)
    out = []
    for name in re.findall(r'\{\s*"(BGM_[A-Z0-9_]+)"', body):
        if name not in out:
            out.append(name)
    return out


def readable_names():
    src = read("port/src/common/music_names_pc.c")
    return dict(re.findall(r'\{"(BGM_[A-Z0-9_]+)", "([a-z0-9-]+)"\}', src))


def kind_of(name):
    """music_pc.c kindOf"""
    if name.startswith(("BGM_STG", "BGM_M_STG")):
        return 1
    if name.startswith(("BGM_ZAKO_BATTLE", "BGM_KOBOSS_BATTLE", "BGM_CHUBOSS_BATTLE", "BGM_BOSS_")):
        return 2
    if name.startswith(("BGM_FF_", "BGM_BATTLE_")):
        return 3
    return 0


def pm64_file_name(n):
    """pm64_music_pc.c portPm64SongFileName"""
    out, gap = "PM64_", False
    for c in n:
        if c.isascii() and (c.isupper() or c.isdigit()):
            if gap and out[-1] != "_":
                out += "_"
            out += c
            gap = False
        elif c.isascii() and c.islower():
            if gap and out[-1] != "_":
                out += "_"
            out += c.upper()
            gap = False
        elif c not in "'.":
            gap = True
    return out


def pm64_songs():
    src = read("port/src/common/pm64_music_pc.c")
    start = src.index("kSongNames[] = {")
    body = src[start:src.index("};", start)]
    return [(n, pm64_file_name(n)) for _, n in re.findall(r'\{(0x[0-9A-Fa-f]+), "([^"]+)"\}', body)]


def spm_streams():
    src = read("port/src/common/spm_pc.c")
    start = src.index("kSpmFileNames[] = {")
    body = src[start:src.index("};", start)]
    return re.findall(r'\{"[^"]+", [01], "(SPM_[A-Z0-9_]+)"\}', body)


def generate():
    tracks = game_tracks()
    names = readable_names()
    missing = sorted(set(names) - set(tracks))
    if missing:
        sys.exit(f"gen_music_tracks: readable names for tracks the game hasn't: {', '.join(missing)}")
    lines = [
        "Music tracks",
        "============",
        "",
        "<!-- Made by tools/port/gen_music_tracks.py from the code; don't edit by hand. -->",
        "",
        "The names a music file can take, in the music folder (Settings > Audio > Music folder) or a mod's `music/`",
        "folder ([MODDING.md](MODDING.md#music-music-packs)). A file named after a track plays in its place: the game's",
        "name or Paper Cut's readable name, in any case (`BGM_STG1_NOK1.ogg`, `petalburg.opus` and `Petalburg.flac` are",
        "the same track). A track no file names plays as it always does.",
        "",
        "Formats: WAV, OGG Vorbis, Ogg Opus (`.opus`), FLAC and MP3. A file loops at a",
        "`<name>.loop` file's lines, else its own `LOOPSTART` and `LOOPLENGTH` (or `LOOPEND`) tags, else a WAV's",
        "sampler loop, else as a whole; the numbers are in the file's own samples (48 kHz ones for Opus). Fanfares play",
        "once.",
        "",
        "```",
        "LOOPSTART=441000",
        "LOOPLENGTH=2646000",
        "```",
        "",
        "Names starting `BGM_M_` are a place's music as heard walking between its rooms. Other names (a file named",
        "after nothing here) join Music shuffle's field music, or its battle music in a `battle/` folder, when",
        "Soundtrack is set to shuffle your music with the game's.",
        "",
    ]
    heads = {1: "Field music", 2: "Battle music", 3: "Fanfares (play once)", 0: "Scenes, menus and the rest"}
    for kind in (1, 2, 3, 0):
        lines += [f"## {heads[kind]}", "", "| Track | Readable name |", "|---|---|"]
        for t in tracks:
            if kind_of(t) == kind:
                lines.append(f"| `{t}` | {'`' + names[t] + '`' if t in names else ''} |")
        lines.append("")
    lines += [
        "## The remake's tracks",
        "",
        "With the remake's music linked, a file named as the remake names its own track (its stream's file name), or",
        "after the track's title as your copy of the remake gives it, plays where that track would. The titles are",
        "read from your own files, so they aren't listed here.",
        "",
        "## Paper Mario 64",
        "",
        "With Paper Mario 64 linked, a file named after one of its songs plays wherever Paper Cut plays that song.",
        "",
        "| Song | File name |",
        "|---|---|",
    ]
    lines += [f"| {n} | `{f}` |" for n, f in pm64_songs()]
    lines += [
        "",
        "## Super Paper Mario",
        "",
        "With Super Paper Mario linked, a file named after one of its streams: these, or `SPM_` and any stream's own",
        "name.",
        "",
    ]
    lines += [f"- `{s}`" for s in spm_streams()]
    lines.append("")
    return "\n".join(lines)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--check", action="store_true")
    a = ap.parse_args()
    text = generate()
    have = open(OUT, encoding="utf-8", newline="").read() if os.path.exists(OUT) else None
    if a.check:
        if have != text:
            sys.exit("gen_music_tracks: docs/MUSIC_TRACKS.md is out of date: run tools/port/gen_music_tracks.py")
        print("gen_music_tracks: docs/MUSIC_TRACKS.md is current")
        return
    if have != text:
        with open(OUT, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
    print(f"gen_music_tracks: {OUT}")


if __name__ == "__main__":
    main()
