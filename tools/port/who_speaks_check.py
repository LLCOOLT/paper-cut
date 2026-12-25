#!/usr/bin/env python3
"""Who's speaking's named people against the discs' own text (port/src/common/who_speaks_people_pc.c, compiled alone:
tests/port/who_speaks_people_test.c).

Fails when
  - a line the tables say names someone (kKnownBy: the map and tag in each row's comment; a Trouble's "Want to take on
    ...'s trouble?" for kTroubles) doesn't name them in one of the languages the row is for;
  - the save's mark or the story value of a row doesn't make them known, or a new file knows anybody;
  - someone with a name in a language is named by no line of it that is ever shown (the client names of the Trouble
    Center's list aside): their tag could never be their name.

  python tools/port/who_speaks_check.py [--iso-dir orig] [--sweep]
  --sweep: who a finished file (story 405) without any mark names, and who it doesn't
"""
import argparse
import ctypes
import glob
import os
import re
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
from gcdisc import Disc  # noqa: E402

SRC = os.path.join(REPO, "port", "src", "common", "who_speaks_people_pc.c")
LANGS = ["en", "de", "fr", "es", "it", "ja"]
FOLDERS = {"G8ME01": [(0, "msg/US/")], "G8MJ01": [(5, "msg/")],
           "G8MP01": [(1, "msg/DE/"), (2, "msg/FR/"), (3, "msg/SP/"), (4, "msg/IT/")]}
# a row's language whose line has the person introduce himself by his office alone (the row's comment says so)
BY_OFFICE = {("stg4_usu_10", 3), ("stg4_usu_10", 4)}


def load_messages(iso_dir):
    out = {}
    for game, langs in FOLDERS.items():
        for iso in glob.glob(os.path.join(iso_dir, game, "*.iso"))[:1]:
            disc = Disc(iso)
            for lang, folder in langs:
                out[lang] = {}
                for n in disc.files:
                    if n.startswith(folder) and n.endswith(".txt") and "/" not in n[len(folder):]:
                        p = disc.read(n).split(b"\0")
                        out[lang][n[len(folder):-4]] = {p[i]: p[i + 1] for i in range(0, len(p) - 1, 2)}
    return out


def build(tmp):
    lib = os.path.join(tmp, "who.dll" if os.name == "nt" else "who.so")
    inc = ["port/include", "include", "libs/dolsdk2004/include", "libs/musyx/include", "port/include/no_disc_assets"]
    cmd = ["clang", "-shared", "-std=gnu11", "-funsigned-char", "-fcommon", "-w", "-DBUILD_VERSION=1", "-DVERSION_G8ME01",
           "-DTARGET_PC=1", "-DNONMATCHING=1", "-DSDK_REVISION=1", "-DPORT_DIRECT=1", "-D_CRT_SECURE_NO_WARNINGS=1",
           "-include", os.path.join(REPO, "port/include/port_prefix.h"), "-iquote", os.path.join(REPO, "include/sdk")]
    cmd += ["-I" + os.path.join(REPO, i) for i in inc]
    if os.name != "nt":
        cmd.append("-fPIC")
    subprocess.run(cmd + [os.path.join(REPO, "tests", "port", "who_speaks_people_test.c"), "-o", lib], check=True)
    d = ctypes.CDLL(lib)
    d.testName.restype = ctypes.c_char_p
    return d


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--iso-dir", default=os.path.join(REPO, "orig"))
    ap.add_argument("--sweep", action="store_true")
    a = ap.parse_args()
    msgs = load_messages(a.iso_dir)
    if 0 not in msgs:
        print("who_speaks_check: no US disc (--iso-dir)")
        return 2
    src = open(SRC, encoding="utf-8").read()
    table = src[src.index("} kKnownBy[] = {"):]
    lines = re.findall(r"^    \{\d+, .*?/\* .*?: (\w+) (\w+)", table[:table.index("\n};")], re.M)
    tmp = tempfile.mkdtemp()
    d = build(tmp)
    bad = []

    def language(lang):
        g = msgs[lang]["global"]
        for i, tag in enumerate((b"btl_un_monban", b"btl_un_powan", b"btl_un_batten_leader", b"btl_un_sanders")):
            d.testText(i, tag, g[tag])

    def name(i):
        return d.testName(i, 0).decode("latin-1")

    known = []
    out = (ctypes.c_int * 4)()
    while d.testKnownBy(len(known), out):
        known.append(tuple(out))
    troubles = []
    while d.testTrouble(len(troubles), out):
        troubles.append((out[0], out[1]))
    if len(lines) != len(known):
        bad.append(f"kKnownBy: {len(known)} rows, {len(lines)} with their line in the comment")
    people = d.testPeople()
    for lang in sorted(msgs):
        language(lang)
        d.testNew(0)
        bad += [f"{LANGS[lang]}: a new file knows {name(i)}" for i in range(people) if d.testHeard(i, lang)]
        for (who, langs, story, flag), (mp, tag) in zip(known, lines):
            if not langs >> lang & 1:
                continue
            d.testNew(0)
            d.testHear(msgs[lang][mp].get(tag.encode()), lang)
            if not d.testHeard(who, lang) and (tag, lang) not in BY_OFFICE:
                bad.append(f"{LANGS[lang]}: {mp} {tag} doesn't name {name(who)}")
            d.testNew(max(story, 0))
            if flag >= 0:
                d.testFlag(flag)
            if not d.testHeard(who, lang):
                bad.append(f"{LANGS[lang]}: {name(who)} unknown past {tag}")
            if story > 0:
                d.testNew(story - 1)
                if d.testHeard(who, lang):
                    bad.append(f"{LANGS[lang]}: {name(who)} known before {tag}")
        for who, n in troubles:
            d.testNew(0)
            for mp, tag in (("gor_02", f"irai_{42 + n}"), ("gor_01", "irai_02_00"), ("gor_01", "irai_04_001"),
                            ("nok_01", "irai_14_00")):
                if tag.startswith(f"irai_{n:02d}_") or tag == f"irai_{42 + n}":
                    d.testHear(msgs[lang][mp].get(tag.encode()), lang)
            if not d.testHeard(who, lang):
                bad.append(f"{LANGS[lang]}: Trouble {n} doesn't name {name(who)}")
        d.testNew(0)
        for mp, m in msgs[lang].items():
            for tag, text in m.items():
                if not tag.startswith(b"irai_client_"):
                    d.testHear(text, lang)
        for i in range(people):
            if d.testName(i, lang) and not d.testHeard(i, lang):
                bad.append(f"{LANGS[lang]}: no line names {name(i)}")
    if a.sweep:
        language(0)
        d.testNew(405)
        yes = [name(i) for i in range(people) if d.testHeard(i, 0)]
        no = [name(i) for i in range(people) if not d.testHeard(i, 0)]
        print(f"story 405 alone names {len(yes)}: {', '.join(yes)}\nnot {len(no)}: {', '.join(no)}")
        for f in [k[3] for k in known if k[3] >= 0] + [5374 + n for n in range(1, 31)]:
            d.testFlag(f)
        no = [name(i) for i in range(people) if not d.testHeard(i, 0)]
        print(f"with every first talk and Trouble done, not {len(no)}: {', '.join(no)}")
    for b in bad:
        print("who_speaks_check:", b)
    print(f"who_speaks_check: {'FAIL ' + str(len(bad)) if bad else 'ok'} ({people} people, {len(known)} marks, "
          f"{len(troubles)} Troubles, {', '.join(LANGS[i] for i in sorted(msgs))})")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
