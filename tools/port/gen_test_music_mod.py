#!/usr/bin/env python3
"""A stand-in music pack made from nothing, for the music-pack rows (docs/MODDING.md "music/: music packs"): a mod
folder (or .ttydmod zip) with a mod.json and music/ files of generated plucked notes (tools/port/gen_test_music_wav.py:
seeded tones, none of anyone's music), each in its own format with its loop as that format carries one: a WAV's smpl
chunk, an OGG, FLAC or Opus file's LOOPSTART/LOOPLENGTH tags (encoded by ffmpeg), or a .loop file beside it.

  gen_test_music_mod.py DEST --id test.musicpack --name "Test music pack" \\
      --track BGM_STG0_GOR1.opus:24:3.5,21 --track rogueport-sewers.flac:24:3.5,21:sidecar [--zip]

A track is FILE:SECONDS:LOOP[:sidecar] (LOOP "start,end" in seconds, or "none"; sidecar: the loop in FILE's .loop,
not its tags). An Opus track's last field may instead change its comment header (before its loop's tags):
cover=BYTES a picture of that many bytes in it, as an encoder puts a cover there; or a damaged one: badlength=BYTES
that picture's comment says 4 GB, endless=BYTES the header goes on to the file's end, that many bytes, no music after. A file under battle/ goes to music/battle/. --rate sets the rate of the non-Opus files (Opus: 48 kHz).
--extra NAME:BYTES adds a file of that many zero bytes to music/ (the loader's checks: a file it must leave out).
--listed appends the mod's id to mods.txt beside DEST (the mods folder's order: each row's mods in the order made).
"""
import argparse
import base64
import json
import os
import random
import shutil
import subprocess
import sys
import tempfile
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))


def crc_step(crc):
    for _ in range(8):
        crc = ((crc << 1) ^ (0x04C11DB7 if crc & 0x80000000 else 0)) & 0xFFFFFFFF
    return crc


CRC = [crc_step(i << 24) for i in range(256)]


def ogg_crc(data):
    crc = 0
    for b in data:
        crc = ((crc << 8) & 0xFFFFFFFF) ^ CRC[(crc >> 24) ^ b]
    return crc


def opus_comments(path, how, size):
    """the Ogg Opus file's comment header with a picture's comment first in it (how: cover, badlength, endless)"""
    data = open(path, "rb").read()
    pages, at = [], 0
    while at < len(data):  # (each page: its header, its lacing, its body)
        n = data[at + 26]
        body = sum(data[at + 27:at + 27 + n])
        pages.append((data[at:at + 27], data[at + 27:at + 27 + n], data[at + 27 + n:at + 27 + n + body]))
        at += 27 + n + body
    tags, last = b"", 1
    while True:  # (the header's packet: from the second page to the lacing value under 255)
        tags += pages[last][2]
        last += 1
        if pages[last - 1][1][-1] < 255:
            break
    after = 12 + int.from_bytes(tags[8:12], "little")
    count = int.from_bytes(tags[after:after + 4], "little")
    block = (3).to_bytes(4, "big") + (9).to_bytes(4, "big") + b"image/png" + bytes(20) + size.to_bytes(4, "big")
    pic = b"METADATA_BLOCK_PICTURE=" + base64.b64encode(block + random.Random(size).randbytes(size))
    said = 0xFFFFFFFF if how == "badlength" else len(pic)
    tags = tags[:after] + (count + 1).to_bytes(4, "little") + said.to_bytes(4, "little") + pic + tags[after + 4:]
    lacing = bytes([255] * (len(tags) // 255) + [len(tags) % 255])
    if how == "endless":
        lacing = lacing[:-1]
    made, off = [], 0
    for i in range(0, len(lacing), 255):
        lace = lacing[i:i + 255]
        n = sum(lace)
        head = b"OggS\0" + bytes([1 if i else 0]) + (bytes(8) if lace[-1] < 255 else b"\xff" * 8) + pages[0][0][14:18]
        made.append((head + bytes(8) + bytes([len(lace)]), lace, tags[off:off + n]))
        off += n
    with open(path, "wb") as f:
        for seq, (head, lace, body) in enumerate(pages[:1] + made + ([] if how == "endless" else pages[last:])):
            page = head[:18] + seq.to_bytes(4, "little") + bytes(4) + head[26:27] + lace + body
            f.write(page[:22] + ogg_crc(page).to_bytes(4, "little") + page[26:])


def make_track(music, spec, rate, seed_base):
    parts = spec.split(":")
    if len(parts) < 3:
        sys.exit(f"gen_test_music_mod: a track is FILE:SECONDS:LOOP[:sidecar], not {spec!r}")
    name, seconds, loop = parts[0], float(parts[1]), parts[2]
    sidecar = len(parts) > 3 and parts[3] == "sidecar"
    comments = parts[3].split("=") if len(parts) > 3 and not sidecar else None
    ext = os.path.splitext(name)[1].lower()
    file_rate = 48000 if ext == ".opus" else rate
    out = os.path.join(music, name.replace("/", os.sep))
    os.makedirs(os.path.dirname(out), exist_ok=True)
    seed = f"{seed_base}/{name}"
    gen = [sys.executable, os.path.join(HERE, "gen_test_music_wav.py")]
    if ext == ".wav" and not sidecar:
        subprocess.run(gen + [out, "--seconds", str(seconds), "--rate", str(file_rate), "--loop", loop, "--seed", seed],
                       check=True)
        return
    with tempfile.TemporaryDirectory() as tmp:
        wav = os.path.join(tmp, "plain.wav")
        subprocess.run(gen + [wav, "--seconds", str(seconds), "--rate", str(file_rate), "--loop", "none", "--seed",
                              seed], check=True)
        ls = le = None
        if loop != "none":
            ls, le = (int(round(float(x) * file_rate)) for x in loop.split(","))
        if ext == ".wav":
            shutil.copyfile(wav, out)
        else:
            codec = {".opus": ["-c:a", "libopus", "-b:a", "160k"], ".flac": ["-c:a", "flac"],
                     ".ogg": ["-c:a", "libvorbis", "-q:a", "6"]}.get(ext)
            if codec is None:
                sys.exit(f"gen_test_music_mod: no encoding for {ext}")
            meta = []
            if ls is not None and not sidecar:
                meta = ["-metadata", f"LOOPSTART={ls}", "-metadata", f"LOOPLENGTH={le - ls}"]
            r = subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", wav] + codec + meta + [out],
                               capture_output=True, text=True)
            if r.returncode != 0:
                sys.exit(f"gen_test_music_mod: ffmpeg: {r.stderr.strip()[-300:]}")
            if comments is not None:
                if ext != ".opus" or comments[0] not in ("cover", "badlength", "endless"):
                    sys.exit(f"gen_test_music_mod: {parts[3]!r} isn't a field of {name}")
                opus_comments(out, comments[0], int(comments[1]))
        if ls is not None and sidecar:
            with open(os.path.splitext(out)[0] + ".loop", "w", encoding="ascii", newline="\n") as f:
                f.write(f"# the loop, in the file's own samples\nLOOPSTART={ls}\nLOOPLENGTH={le - ls}\n")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("dest")
    ap.add_argument("--id", default="test.musicpack")
    ap.add_argument("--name", default="Test music pack")
    ap.add_argument("--track", action="append", default=[])
    ap.add_argument("--rate", type=int, default=44100)
    ap.add_argument("--extra", action="append", default=[])
    ap.add_argument("--zip", action="store_true", help="dest is a .ttydmod (zip) of the mod")
    ap.add_argument("--listed", action="store_true")
    a = ap.parse_args()
    build = tempfile.mkdtemp() if a.zip else a.dest
    try:
        music = os.path.join(build, "music")
        os.makedirs(music, exist_ok=True)
        with open(os.path.join(build, "mod.json"), "w", encoding="utf-8") as f:
            json.dump({"id": a.id, "name": a.name, "version": "1.0", "author": "Paper Cut tests",
                       "description": "Generated test tones in place of a few tracks."}, f, indent=1)
        for spec in a.track:
            make_track(music, spec, a.rate, a.id)
        for spec in a.extra:
            name, size = spec.rsplit(":", 1)
            p = os.path.join(music, name.replace("/", os.sep))
            os.makedirs(os.path.dirname(p), exist_ok=True)
            with open(p, "wb") as f:
                f.truncate(int(size))
        if a.zip:
            with zipfile.ZipFile(a.dest, "w", zipfile.ZIP_DEFLATED) as z:
                for root, _, files in os.walk(build):
                    for fn in files:
                        full = os.path.join(root, fn)
                        z.write(full, os.path.relpath(full, build).replace(os.sep, "/"))
    finally:
        if a.zip:
            shutil.rmtree(build, ignore_errors=True)
    if a.listed:
        with open(os.path.join(os.path.dirname(os.path.abspath(a.dest)), "mods.txt"), "a", encoding="utf-8",
                  newline="\n") as f:
            f.write(a.id + "\n")


if __name__ == "__main__":
    main()
