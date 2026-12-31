#!/usr/bin/env python3
"""A full-run segment's start card for a test pass scenario (tests/port/testpass/fullrun_*, pm64run_*:
tools/port/gen_fullrun_scenarios.py writes them; their "user_gen" runs this): the game's card file holding the
segment's checkpoint as file 1 (tools/port/full_run.py's checkpoint and gci_from_slot), written to DEST, which
the scenario names twice: the card in the user folder (the segment's own save writes there) and the save warp's
start ($TTYD_LOAD_SAVE). Segment 00 (a new file): an empty card.

usage: full_run_card.py DEST SEGMENT [--pm64|--hands] [--kit] [--region us] [--gsw N:V,...] [--gswf N,...]
--gsw, --gswf: saved values and flags set in it (0 is the story): a row that needs a real file at some state, since
a game booted into a map ($TTYD_MAP) has no file whose own records count
"""
import argparse
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import full_run  # noqa: E402


def with_words(slot, gsw, gswf):
    """The slot with saved values (N:V,...; 0 the story) and flags (N,...) set, its checksum again."""
    import save_diff
    s = bytearray(slot)
    for word in filter(None, gsw.split(",")):
        n, v = (int(x) for x in word.split(":"))
        if n == 0:
            struct.pack_into(">i", s, save_diff.G + save_diff.GW["gsw0"], v)
        else:
            s[save_diff.G + save_diff.GW["gsw"] + n] = v
    for n in (int(x) for x in filter(None, gswf.split(","))):
        s[save_diff.G + save_diff.GW["gswf"] + (n // 32) * 4 + 3 - (n % 32) // 8] |= 1 << (n % 8)
    total = sum(s[:0x3FF0]) & 0xFFFFFFFF
    struct.pack_into(">II", s, 0x3FF8, total, total ^ 0xFFFFFFFF)
    return bytes(s)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("dest")
    ap.add_argument("segment", help="its name (02_frankly) or index")
    ap.add_argument("--pm64", action="store_true")
    ap.add_argument("--hands", action="store_true",
                    help="the hands set's checkpoint (full_run.py --hands), else the TTYD set's")
    ap.add_argument("--kit", action="store_true",
                    help="any set's checkpoint with a normal player's badges, partner ranks, level-ups and items "
                         "(full_run.hands_kit)")
    ap.add_argument("--region", default="us", choices=sorted(full_run.REGIONS))
    ap.add_argument("--gsw", default="", help="saved values set in it, N:V,... (0 the story)")
    ap.add_argument("--gswf", default="", help="saved flags set in it, N,...")
    a = ap.parse_args()
    full_run.PM64 = a.pm64
    full_run.HANDS = a.hands and not a.pm64
    segs = [s for s in full_run.segments() if a.segment in (s[1], str(s[0]))]
    if not segs:
        sys.exit(f"full_run_card: no segment {a.segment}")
    idx, name, script = segs[0]
    slot = None
    if idx > 0:
        ck = full_run.checkpoint(a.region, name, script)
        if ck is None:
            sys.exit(f"full_run_card: {name} has no checkpoint (full_run.py --record, or --gen)")
        with open(ck, "rb") as f:
            slot = f.read()
        if full_run.HANDS or a.kit:  # (a normal player's badges, ranks, level-ups and items there: full_run.hands_kit)
            slot = full_run.hands_kit(slot, script if full_run.HANDS else None)
    if a.gsw or a.gswf:
        if slot is None:
            sys.exit(f"full_run_card: {name} starts a new file: no save to set words in")
        slot = with_words(slot, a.gsw, a.gswf)
    os.makedirs(os.path.dirname(os.path.abspath(a.dest)), exist_ok=True)
    with open(a.dest, "wb") as f:
        f.write(full_run.gci_from_slot(slot, a.region))


if __name__ == "__main__":
    main()
