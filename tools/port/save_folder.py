#!/usr/bin/env python3
"""A folder of saves played on this build, on copies: every file of every card is loaded from the file select, saved at
once, played a room and saved again; then the game is started anew, each is loaded and saved once more, and what the
saves hold is compared at each step.

  save_folder.py FOLDER [--tree DIR] [--out DIR] [--minutes 60] [--jobs 3]
  save_folder.py FOLDER --list          what would be played; no game
  save_folder.py --selftest             the comparison against made-up losses; no game

FOLDER (and the folders in it) may hold .gci card files, raw card images (.raw) and slot files of Paper Cut's own
library (save.bin). A card in a copied user folder (<folder>/USA/Card A/x.gci) is played with that folder's
settings.txt, else with a new player's. Nothing in FOLDER is changed: it is only read, and checked at the end.
US saves need build-pc-us-<backend> in --tree, JP and EU ones theirs; --iso-us, --iso-jp and --iso-eu name the discs.

A file fails when it can't be loaded or played, when a save doesn't verify, when loading and saving loses something
(the story, an item, a badge, a partner, a rank, coins, one of the game's saved flags, its name or Paper Cut's id and
settings in it), when playing a room loses something that can't be used up, or when it is another file after the
restart. Paper Cut's own additions and what the game itself moved on are listed as notes.
Exit 0: every file passed. 1: at least one failed. 2: not all were played (time, a missing build or disc, no save)."""
import argparse
import collections
import concurrent.futures
import glob
import hashlib
import json
import os
import re
import shutil
import struct
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import full_run  # noqa: E402
import game_runs  # noqa: E402
import gcmemcard  # noqa: E402
import save_diff  # noqa: E402

HEADER, META, SLOT, EXTRA = full_run.GCI_HEADER, full_run.META, full_run.SLOT, 0x3800
GAME_GSW, GAME_GSWF = 1474, 5666  # (port/include/port/save_words.h: the game's own last ones)
PAUSE = "pause 1500"
SETTINGS = {"skip_intro": 1, "fullscreen": 0, "discord_status": 0, "settings_hint_shown": 1, "update_check": 0,
            "title_menu": 0, "quick_resume": 0, "autosave": 0, "background_input": 1, "pause_unfocused": 0}
MAX_CARDS = 500


# --- saves ---

def slot_of(card, n):
    return card[HEADER + META + SLOT * n:][:SLOT]


def verifies(s):
    size = struct.unpack_from(">I", s, 0x3FF4)[0]
    a, b = struct.unpack_from(">II", s, 0x3FF8)
    return size in (0x2140, 0x2260) and a == sum(s[:size]) and a ^ b == 0xFFFFFFFF


def used(card):
    """the card's files: [slot number]. A file that doesn't verify is taken along: the game must say so, not we"""
    return [n for n in range(4) if not struct.unpack_from(">H", slot_of(card, n), 0)[0] & 1
            and any(slot_of(card, n)[:0x2140])]


def block(s):
    """Paper Cut's lines in a slot: {key: value}"""
    text = s[EXTRA:EXTRA + 0x7F0].split(b"\0")[0].decode("utf-8", "replace")
    return dict(line.split("=", 1) for line in text.splitlines()[1:] if "=" in line) if text.startswith("pcx") else {}


def fields(s):
    out = save_diff.fields(s)
    out["player's name"] = s[8 + 0x11BC:8 + 0x11CC].split(b"\0")[0].hex()
    return out


def number(key):
    m = re.match(r"(?:wrapped\.)?(GSWF?|LSWF?)\((\d+)\)", key)
    return (m.group(1), int(m.group(2))) if m else (None, 0)


LISTS = ("pouch.keyItems", "pouch.badges", "pouch.emails")
BAG = ("pouch.heldItems", "pouch.storedItems")
KEEP = ("pouch.level", "pouch.rank", "pouch.baseMaxHP", "pouch.baseMaxFP", "pouch.maximumBP", "pouch.maximumSP",
        "pouch.jumpLevel", "pouch.hammerLevel", "pouch.shineSprites", "pouch.starPieces", "story GSW(0)")


def compare(a, b, stage):
    """(what was lost, what else differs) from slot a to slot b. Stage "load": loaded and saved at once; "play": a room
    played between; "again": loaded in a new start and saved at once"""
    lost, other, own = [], [], 0
    fa, fb = fields(a), fields(b)
    ba, bb = block(a), block(b)
    if not verifies(b):
        lost.append("the save doesn't verify")
    if stage != "play" and fa["map"] != fb["map"]:
        lost.append(f"the room: {fa['map']} -> {fb['map']}")
    if fa["player's name"] != fb["player's name"]:
        lost.append("the player's name")
    for k in KEEP:
        if fb[k] < fa[k]:
            lost.append(f"{k}: {fa[k]} -> {fb[k]}")
    if fa["pouch.starPowers"] & ~fb["pouch.starPowers"]:
        lost.append(f"pouch.starPowers: {fa['pouch.starPowers']:#x} -> {fb['pouch.starPowers']:#x}")
    if stage != "play" and fb["pouch.coins"] < fa["pouch.coins"]:
        lost.append(f"pouch.coins: {fa['pouch.coins']} -> {fb['pouch.coins']}")
    for k in LISTS + (() if stage == "play" else BAG):
        gone = collections.Counter(map(str, fa[k])) - collections.Counter(map(str, fb[k]))
        if gone:
            lost.append(f"{k}: gone " + ", ".join(sorted(gone.elements())))
    for i in range(8):
        k = f"partner {i}"
        pa, pb = fa.get(k), fb.get(k)
        if pa and (not pb or pa[0] & 1 & ~pb[0] or any(pb[j] < pa[j] for j in (1, 2, 4, 5, 6))):
            lost.append(f"{k}: {pa} -> {pb}")
    for k in list(fa) + [k for k in fb if k not in fa]:
        kind, n = number(k)
        if fa.get(k) == fb.get(k) or k in KEEP + LISTS or k in save_diff.DEFAULT_IGNORE | {"savePos", "map", "area"}:
            continue
        if kind == "GSWF" and n <= GAME_GSWF and k in fa and k not in fb:
            lost.append(f"{k} cleared")
        elif kind in ("GSW", "GSWF") and stage == "again" and n <= (GAME_GSW if kind == "GSW" else GAME_GSWF):
            lost.append(f"{k}: {fa.get(k)} -> {fb.get(k)}")
        elif kind in ("GSW", "GSWF") and n > (GAME_GSW if kind == "GSW" else GAME_GSWF):
            own += 1
        elif not (stage == "play" and (kind in ("LSW", "LSWF") or k.startswith("pouch.current"))):
            other.append(f"{k}: {fa.get(k)} -> {fb.get(k)}")
    if own:
        other.append(f"{own} of Paper Cut's own saved words set or changed")
    if ba.get("id") and ba["id"] != bb.get("id"):
        lost.append(f"Paper Cut's id: {ba['id']} -> {bb.get('id')}")
    if ba.get("char") and ba["char"] != bb.get("char"):
        lost.append(f"who is played: {ba['char']} -> {bb.get('char')}")
    for k in ba:
        if k in ("id", "char"):
            continue
        if k not in bb:
            other.append(f"its line {k} is gone")
        elif stage == "again" and k.startswith("s.") and ba[k] != bb[k]:
            lost.append(f"its setting {k[2:]}: {ba[k]} -> {bb[k]}")
    return lost, other


# --- the folder ---

def collect(folder, out):
    """each card once: [{name, source, card (bytes), version, settings}], and what couldn't be read"""
    cards, bad, seen = [], [], set()
    paths = sorted(p for p in glob.glob(os.path.join(glob.escape(folder), "**", "*"), recursive=True)
                   if os.path.isfile(p) and (p.lower().endswith((".gci", ".raw")) or os.path.basename(p) == "save.bin"))
    codes = {c: v for v, (c, _) in game_runs.REGION.items()}

    def add(path, name, data):
        version = codes.get(data[:4].decode("latin-1"))
        h = hashlib.sha256(data).hexdigest()
        if version is None or len(data) < HEADER + META + SLOT * 4:
            bad.append(f"{name}: no save of this game ({data[:6]!r}, {len(data)} bytes)")
        elif h not in seen:
            seen.add(h)
            home = os.path.dirname(os.path.dirname(os.path.dirname(path)))
            own = os.path.join(home, "settings.txt")
            inside = os.path.commonpath([os.path.abspath(home), os.path.abspath(folder)]) == os.path.abspath(folder)
            cards.append({"name": name, "source": path, "card": data, "version": version, "files": used(data),
                          "settings": own if inside and os.path.isfile(own) else None})

    for path in paths[:MAX_CARDS]:
        name = os.path.relpath(path, folder).replace(os.sep, "/")
        try:
            data = open(path, "rb").read()
            if path.lower().endswith(".raw"):
                found = [(e, c) for e, *c in gcmemcard.entries(data)]
                for e, (code, title, first, count) in found:
                    if code in codes and "mariost_save_file" in title:
                        add(path, f"{name}:{code}", e + gcmemcard.blocks(data, first, count))
            elif len(data) == SLOT:
                region = next((v for v, (_, r) in game_runs.REGION.items() if f"/{r}/" in f"/{name}"), "us")
                add(path, name, full_run.gci_from_slot(data, region))
            else:
                add(path, name, data)
        except (OSError, ValueError, struct.error, IndexError) as e:
            bad.append(f"{name}: can't be read: {e}")
    if len(paths) > MAX_CARDS:
        bad.append(f"{len(paths)} files in the folder: only the first {MAX_CARDS} are looked at")
    return cards, bad, {p: hashlib.sha256(open(p, "rb").read()).hexdigest() for p in paths}


# --- the game's part ---

def pick(at, to):
    """the file select's cursor from file `at` to file `to` (two by two)"""
    out = []
    if at // 2 != to // 2:
        out += ["hold down 6" if to > 1 else "hold up 6", "wait 30"]
    if at % 2 != to % 2:
        out += ["hold right 6", "wait 30"]
    return out


def script(n, at, again):
    out = ["press_until_seq a 1 4800", "press_until_seq start 6 1200", "wait 720"] + pick(at, n)
    out += ["press_until_seq a 2 4000", "until map ready 3000", "press_until_control a 9000", "wait 60", "where",
            "save", PAUSE]
    if not again:
        # a room played: a walk about, a jump, the Start menu, and whatever comes to Mario on the way
        out += ["hold right 45", "wait 20", "press a", "hold left 60", "wait 20", "hold down 30", "hold up 30",
                "press_until_control b 9000", "press start", "wait 60", "press b", "wait 60",
                "press_until_control b 9000", "wait 600", "press_until_control b 9000", "where", "save", PAUSE]
    return "\n".join(out + ["wait 30", "end"]) + "\n"


def play(a, c, d, files, again, deadline):
    """each file played in a start of its own (the cursor starts where the card's header says, and only a new start
    reads it): ({file: [slot bytes after each save]}, {file: problems})"""
    user = os.path.join(d, "user")
    card = os.path.join(user, game_runs.REGION[c["version"]][1], "Card A",
                        f"01-{c['card'][:4].decode()}-mariost_save_file.gci")
    per = 1 if again else 2
    saves, why = {}, {}
    for n in files:
        room = deadline - time.time()
        if room < 30:
            break
        tag = f"file{n + 1}_{'again' if again else 'play'}"
        at = struct.unpack_from(">H", open(card, "rb").read(), HEADER + 0x1E44)[0]
        ipath = os.path.join(d, tag + ".txt")
        with open(ipath, "w", newline="\n") as f:
            f.write(script(n, at if at < 4 else 0, again))
        taken = []

        def look(text):
            begun, ended = text.count(f": {PAUSE}"), len(re.findall(r"\[input\] paused \d+ ms", text))
            if begun > len(taken):
                # the game stands still for a second and a half: the card as this save left it
                data = open(card, "rb").read()
                taken.append(data if begun == len(taken) + 1 and ended < begun else None)

        env = game_runs.game_env(c["exe"], user, cache=a.cache(c["exe"]))
        env.update(TTYD_INPUT=ipath, TTYD_AUTO_TEXT="1", TTYD_AUTO_BATTLE="1", TTYD_GOD="1")
        with game_runs.Slots():
            room = deadline - time.time()
            if room < 30:
                break
            code, text, _ = game_runs.run_game(c["exe"], c["iso"], env, os.path.join(d, tag + ".log"),
                                               min(a.timeout, room), look, held=True)
        said = [int(x) for x in re.findall(r"\[input\] save: slot (-?\d+)", text)]
        problems = game_runs.problems_of(code, text)
        if code == 0 and "[input] end" not in text:
            problems.append("the input script never reached its end")
        if not problems and (len(taken) != per or None in taken):
            problems.append("the card wasn't caught in time after a save: play it again")
        if said and set(said) != {n}:
            problems.append(f"the game had another file open: {[x + 1 for x in said]}")
        if problems:
            why[n] = [f"{tag}: {p}" for p in problems]
        elif taken:
            saves[n] = [slot_of(x, n) for x in taken]
    return saves, why


def one_card(a, i, c, deadline):
    d = os.path.join(a.out, f"{i + 1:03d}_" + re.sub(r"[^\w.]+", "_", c["name"])[-60:])
    shutil.rmtree(d, ignore_errors=True)
    folder = os.path.join(d, "user", game_runs.REGION[c["version"]][1], "Card A")
    os.makedirs(folder)
    with open(os.path.join(folder, f"01-{c['card'][:4].decode()}-mariost_save_file.gci"), "wb") as f:
        f.write(c["card"])
    lines = {}
    if c["settings"]:
        lines = dict(x.split("=", 1) for x in game_runs.read_text(c["settings"]).splitlines() if "=" in x)
    lines.update(SETTINGS)
    with open(os.path.join(d, "user", "settings.txt"), "w", encoding="utf-8", newline="\n") as f:
        f.write("".join(f"{k}={v}\n" for k, v in lines.items()))
    first, why = play(a, c, d, c["files"], False, deadline)
    second, why2 = play(a, c, d, [n for n in c["files"] if n in first], True, deadline)
    rows = []
    for n in c["files"]:
        s0 = slot_of(c["card"], n)
        stages = [("load", s0, first[n][0]), ("play", first[n][0], first[n][1])] if n in first else []
        if n in second:
            stages.append(("again", first[n][1], second[n][0]))
        bad, notes = list(why.get(n, [])) + why2.get(n, []), []
        if not verifies(s0):
            notes.append("the save given doesn't verify")
        for stage, x, y in stages:
            lost, other = compare(x, y, stage)
            what = {"load": "loaded and saved", "play": "a room played", "again": "loaded again after a restart"}[stage]
            bad += [f"{what}: LOST {x}" for x in lost]
            notes += [f"{what}: {x}" for x in other]
        for k, x in enumerate([s0] + first.get(n, []) + second.get(n, [])):
            with open(os.path.join(d, f"file{n + 1}_{k}.sav"), "wb") as f:
                f.write(x)
        f0 = fields(s0)
        rows.append({"card": c["name"], "file": n + 1, "map": f0["map"], "story": f0["story GSW(0)"], "problems": bad,
                     "notes": notes, "played": len(stages) == 3 or bool(bad), "folder": d})
    return rows


def selftest():
    bad = []
    a = bytearray(open(os.path.join(full_run.SEG_DIR, "checkpoints", "us", "30_dark_figure.sav"), "rb").read())
    a[EXTRA:EXTRA + 60] = b"pcx1\nid=1\nchar=mario\ns.difficulty=2\n".ljust(60, b"\0")
    G, P = save_diff.G, save_diff.P

    def edit(*writes):
        b = bytearray(a)
        for fmt, at, v in writes:
            struct.pack_into(fmt, b, at, v)
        size = struct.unpack_from(">I", b, 0x3FF4)[0]
        struct.pack_into(">II", b, 0x3FF8, sum(b[:size]), sum(b[:size]) ^ 0xFFFFFFFF)
        return bytes(b)

    same = edit()
    story = struct.unpack_from(">i", a, G + save_diff.GW["gsw0"])[0]
    byte = G + save_diff.GW["gswf"]
    byte += next(i for i in range(600) if a[byte + i])
    broken = bytearray(same)
    broken[0x3FF9] ^= 1
    for name, b, stages in [
            ("nothing", same, ()),
            ("the story back", edit((">i", G + save_diff.GW["gsw0"], story - 1)), ("load", "play", "again")),
            ("a badge gone", edit((">h", P + 0x1FA, 0)), ("load", "play", "again")),
            ("a key item gone", edit((">h", P + 0xA0, 0)), ("load", "play", "again")),
            ("a partner gone", edit((">H", P + 14, 0)), ("load", "play", "again")),
            ("a coin gone", edit((">h", P + 0x78, struct.unpack_from(">h", a, P + 0x78)[0] - 1)), ("load", "again")),
            ("a saved flag cleared", edit((">B", byte, 0)), ("load", "play", "again")),
            ("another room", edit((">B", G + save_diff.GW["map"], 0x78)), ("load", "again")),
            ("its id", edit((">B", EXTRA + 8, 0x32)), ("load", "play", "again")),
            ("its setting", edit((">B", EXTRA + 34, 0x31)), ("again",)),
            ("a flag set", edit((">B", byte, 0xFF)), ("again",)),
            ("a wrong checksum", bytes(broken), ("load", "play", "again"))]:
        got = tuple(s for s in ("load", "play", "again") if compare(same, b, s)[0])
        if got != stages:
            bad.append(f"{name}: found lost in {got}, not {stages}: {[compare(same, b, s) for s in got]}")
    if [pick(x, y) for x, y in ((0, 0), (0, 1), (0, 2), (3, 0))] != [
            [], ["hold right 6", "wait 30"], ["hold down 6", "wait 30"],
            ["hold up 6", "wait 30", "hold right 6", "wait 30"]]:
        bad.append("the file select's way")
    print("\n".join(bad) if bad else "save_folder: 11 made-up faults found where they belong, none where nothing changed")
    return 1 if bad else 0


def main():
    if sys.argv[1:] == ["--selftest"]:
        return selftest()
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("folder")
    ap.add_argument("--tree", default=game_runs.REPO, help="the checkout whose builds are played")
    ap.add_argument("--backend", default="headless", choices=("headless", "aurora"))
    ap.add_argument("--out", default=os.path.join(game_runs.REPO, "local-docs", "save_folder"))
    ap.add_argument("--minutes", type=float, default=60, help="no longer than this in all")
    ap.add_argument("--timeout", type=int, default=240, help="seconds a file may take in one start")
    ap.add_argument("--jobs", type=int, default=3)
    ap.add_argument("--list", action="store_true")
    for v in game_runs.REGION:
        ap.add_argument(f"--iso-{v}")
        ap.add_argument(f"--exe-{v}", help="another build than --tree's")
    a = ap.parse_args()
    a.out = os.path.abspath(a.out)
    if not os.path.isdir(a.folder):
        print(f"save_folder: no such folder: {a.folder}")
        return 2
    src = os.path.abspath(a.folder)
    if os.path.commonpath([src, a.out]) == src if os.path.splitdrive(src)[0].lower() == os.path.splitdrive(a.out)[0].lower() else False:
        print("save_folder: --out may not be inside the folder of saves")
        return 2
    cards, skipped, before = collect(src, a.out)
    ready = []
    for c in cards:
        v = c["version"]
        c["exe"] = getattr(a, f"exe_{v}") or game_runs.exe_of(a.tree, v, a.backend)
        c["iso"] = game_runs.disc(v, getattr(a, f"iso_{v}"))
        print(f"  {c['name']}: {v.upper()}, " + (", ".join(
            f"File {n + 1} ({fields(slot_of(c['card'], n))['map']}, story {fields(slot_of(c['card'], n))['story GSW(0)']})"
            for n in c["files"]) or "no file on it") + (", its own settings" if c["settings"] else ""))
        if not c["files"]:
            continue
        if not os.path.isfile(c["exe"]) or not c["iso"]:
            skipped.append(f"{c['name']}: not played: no {v.upper()} build ({c['exe']}) or disc ({c['iso']})")
        else:
            ready.append(c)
    total = sum(len(c["files"]) for c in ready)
    print(f"save_folder: {len(ready)} cards with {total} files, at most {a.minutes:g} minutes"
          + "".join(f"\n  {s}" for s in skipped), flush=True)
    if a.list:
        return 0
    if not ready:
        print("save_folder: NOT PLAYED: no save to play")
        return 2
    os.makedirs(a.out, exist_ok=True)
    # one pipeline cache per game at a time (Aurora)
    caches = {}
    lock = __import__("threading").Lock()

    def cache(_):
        with lock:
            me = caches.setdefault(__import__("threading").get_ident(), len(caches))
        return os.path.join(a.out, "_cache", str(me))

    a.cache = cache
    began = time.time()
    deadline = began + a.minutes * 60
    rows, n = [], 0
    with concurrent.futures.ThreadPoolExecutor(max(1, a.jobs)) as pool:
        jobs = {pool.submit(one_card, a, i, c, deadline): c for i, c in enumerate(ready)}
        for f in concurrent.futures.as_completed(jobs):
            n += 1
            try:
                got = f.result()
            except Exception as e:  # (one card's trouble isn't the others')
                got = [{"card": jobs[f]["name"], "file": 0, "map": "", "story": 0, "notes": [], "played": True,
                        "problems": [f"the tool's own error: {e!r}"], "folder": ""}]
            rows += got
            failed = sum(bool(r["problems"]) for r in rows)
            print(f"[{n}/{len(ready)} cards, {(time.time() - began) / 60:.1f} min, {failed} files failed] "
                  f"{jobs[f]['name']}", flush=True)
            for r in got:
                state = "FAIL" if r["problems"] else "ok" if r["played"] else "NOT PLAYED"
                print(f"    File {r['file']} ({r['map']}, story {r['story']}): {state}, {len(r['notes'])} notes"
                      + "".join(f"\n      {p}" for p in r["problems"][:12]), flush=True)
    changed = [p for p, h in before.items()
               if not os.path.isfile(p) or hashlib.sha256(open(p, "rb").read()).hexdigest() != h]
    with open(os.path.join(a.out, "results.json"), "w", encoding="utf-8") as f:
        json.dump({"files": rows, "not_played": skipped, "source_changed": changed}, f, indent=1)
    failed = [r for r in rows if r["problems"]]
    open_ = [r for r in rows if not r["played"]]
    for p in changed:
        print(f"  the source changed while this ran: {p}")
    verdict = "FAIL" if failed or changed else "NOT PLAYED" if open_ or skipped else "PASS"
    print(f"save_folder: {verdict}: {len(rows) - len(failed) - len(open_)} of {len(rows)} files passed, {len(failed)} failed, "
          f"{len(open_) + len(skipped)} not played; details in {os.path.join(a.out, 'results.json')}")
    return {"FAIL": 1, "NOT PLAYED": 2, "PASS": 0}[verdict]


if __name__ == "__main__":
    sys.exit(main())
