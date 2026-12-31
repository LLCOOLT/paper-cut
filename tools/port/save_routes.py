#!/usr/bin/env python3
"""A save that leaves this device and comes back, or goes to another one, with its files' records: the achievements,
the places visited and the rest Paper Cut keeps beside a save (port/settings/features/save_records.h, docs/SAVE_FILES.md).
Each case is a few games started one after the other, each with a user folder of its own ("a device"), driven by the pages'
own buttons; what is there after each is compared. A test pass row's "tool" (tests/port/testpass/save_routes_*.json).

  export     Export with achievements, Import on a device that has another save there; loaded from the file select
  old        a plain .gci (any release's export): the save comes in alone, the records there before are set aside
  own        a plain .gci of the same file: that file keeps its own records
  same       the very save that is here put over itself: the achievements and places of both
  damaged    the export with its records damaged, and cut short: the save comes in, the records don't
  slot       an imported save put in another of the card's files: its records go along
  back       the import undone with Restore a backup: the save before it and its records are back
  backup     Back up all saves, restored on a new device, and on one that has another save there
  send       Send and Receive between two devices; one file chosen of the card's
  other      a European save imported while the American game runs (--region eu)
  oldapp     with an older release's program (--old EXE): it imports what this one exports, and sends to this one

usage: save_routes.py --build BUILD --out DIR CASE... [--region us|eu] [--iso DISC] [--old EXE]
exit 0 every check held, 1 one didn't (each said), 2 it couldn't run
"""
import argparse
import os
import re
import shutil
import struct
import subprocess
import sys
import time
import urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import testpass  # noqa: E402

REPO = os.path.dirname(os.path.dirname(HERE))
A, B = "dd44ee55ff66", "aa11bb22cc33"  # the two saves' ids: the one that travels, and the one it meets
BAD = []


def check(ok, what):
    print(("ok    " if ok else "FAIL  ") + what, flush=True)
    if not ok:
        BAD.append(what)


class Region:
    def __init__(self, name):
        self.name = name
        self.game, self.dir = {"us": ("G8ME01", "USA"), "eu": ("G8MP01", "EUR")}[name]
        self.card = f"{self.dir}/Card A/01-{self.game[:4]}-mariost_save_file.gci"


class Device:
    """a user folder"""

    def __init__(self, a, name):
        self.a, self.name, self.r = a, name, a.r
        self.user = os.path.join(a.out, name, "user")
        shutil.rmtree(os.path.join(a.out, name), ignore_errors=True)
        os.makedirs(self.user)
        self.runs = 0

    def path(self, rel):
        return os.path.join(self.user, rel)

    def text(self, rel):
        try:
            with open(self.path(rel), "rb") as f:
                return f.read().decode("latin-1").replace("\r\n", "\n")
        except OSError:
            return ""

    def seed(self, save_id, segment, earned, places):
        """a played file 1: the save, and records of its own"""
        py = [sys.executable]
        card = self.path(self.r.card)
        subprocess.run(py + [os.path.join(HERE, "full_run_card.py"), card, segment], check=True)
        if self.r.name == "eu":  # (the same save's layout; its card entry is the European game's)
            with open(card, "r+b") as f:
                f.seek(3)
                f.write(b"P")
        subprocess.run(py + [os.path.join(HERE, "records_seed.py"), self.path("seeded.txt"), "--name", "A", "--card-id", save_id,
                             "--owner", save_id, "--game", self.r.game], check=True)
        for rel, text in ((f"Achievements/{self.r.game}/file1.txt", ["name=A"] + [f"{n} 2026-01-01" for n in earned]),
                          (f"AreaMaps/{self.r.game}/file1.txt", ["name=A"] + [f"{k} {p}" for p in places for k in "vm"]),
                          (f"AreaMaps/{self.r.game}/file1.saved.txt", ["name=A"] + [f"{k} {p}" for p in places for k in "vm"])):
            with open(self.path(rel), "wb") as f:
                f.write(("\n".join(text) + "\n").encode())
        return self

    def earned(self, slot=1):
        return {m for m in re.findall(r"(?m)^(\w+) 20\d\d-\d\d-\d\d", self.text(f"Achievements/{self.r.game}/file{slot}.txt"))}

    def places(self, slot=1):
        return set(re.findall(r"(?m)^v (\w+)", self.text(f"AreaMaps/{self.r.game}/file{slot}.txt")))

    def owner(self, slot=1):
        m = re.search(rf"(?m)^file{slot}=(\w*)", self.text(f"Save files/{self.r.dir}/record_owners.txt"))
        return m.group(1) if m else ""

    def start(self, env, script, exe=None, iso=None, page="Saves/Move to another device", play=False):
        """the game started: (process, its log's path)"""
        self.runs += 1
        out = os.path.join(self.a.out, self.name)
        log = os.path.join(out, f"log{self.runs}.txt")
        have = self.text("settings.txt")
        with open(self.path("settings.txt"), "w", newline="\n") as f:
            f.write(have + "".join(f"{k}={v}\n" for k, v in dict(testpass.HOUSE_SETTINGS, background_input=1).items()
                                   if f"\n{k}=" not in "\n" + have))
        e = {k: v for k, v in os.environ.items() if not k.startswith("TTYD_") or k == "TTYD_GAME_SLOT"}
        e.update(TTYD_FAST="1", TTYD_USER_DIR=self.user, TTYD_CACHE_DIR=os.path.join(self.a.out, "cache"), TTYD_NO_LAUNCHER="1",
                 TTYD_SHOT_DIR=os.path.join(out, "shots"), TTYD_OFFSCREEN="1", TTYD_WATCHDOG="60", TTYD_WARMUP="1",
                 TTYD_WINDOW_POS="-5000,-5000", SDL_WINDOW_ACTIVATE_WHEN_SHOWN="0", TTYD_SETUP_BASELINE="1", TTYD_AUTO_TEXT="1",
                 TTYD_RESTART_WAIT="1", TTYD_SHOT_UI="1", **testpass.NO_HOST_PADS, **testpass.NO_LIVE_SERVICES)
        os.makedirs(e["TTYD_SHOT_DIR"], exist_ok=True)
        if page:  # (at the title; play: over a game that runs, one booted into a room, which counts as a new game in file 1)
            if play:
                e.update(TTYD_MAP="gor_01", TTYD_STORY="405")
            e.update(TTYD_SETTINGS_OPEN="1", TTYD_SETTINGS_TAB=page, TTYD_EXIT_FRAMES="2400")
        e.update(env)
        path = os.path.join(out, f"input{self.runs}.txt")
        with open(path, "w", newline="\n") as f:
            f.write("\n".join(script) + "\n")
        e["TTYD_INPUT"] = path
        cmd = [exe or self.a.exe, iso or self.a.iso]
        if os.path.exists(testpass.GAME_SLOT):
            cmd = [testpass.bash(), testpass.GAME_SLOT, "timeout", "-k", "10", "400"] + cmd
        return subprocess.Popen(cmd, env=e, stdout=open(log, "wb"), stderr=subprocess.STDOUT, cwd=out), log

    def play(self, env, script, **kw):
        p, log = self.start(env, script, **kw)
        p.wait(timeout=900)
        with open(log, "rb") as f:
            text = f.read().decode("latin-1").replace("\r\n", "\n")
        if "failed to run command" in text or len(text) < 400:
            raise SystemExit(f"save_routes: the game didn't run: {log}")
        for bad in ("OSPanic", "*** crash"):
            check(bad not in text, f"{self.name} run {self.runs}: no {bad}")
        return text

    def load(self, slot=1):
        """file slot loaded from the file select, as a player does"""
        down = ["press right", "wait 60"] * ((slot - 1) % 2) + ["press down", "wait 60"] * ((slot - 1) // 2)
        return self.play({"TTYD_EXIT_FRAMES": "30000"},
                         ["wait_seq 1 4800", "press_until_seq start 6 1200", "wait 420"] + down +
                         ["press a", "wait 90", "press a", "wait_seq 2 3000", "until map ready 1800", "wait 200", "end"], page=None)

    def export(self, what="exp_all"):
        to = os.path.join(self.a.out, self.name, "exported")
        shutil.rmtree(to, ignore_errors=True)
        self.play({"TTYD_SAVES_EXPORT_TO": to}, ["wait 300", "shot export_page", f"ui_click {what}", "wait 60", "shot exported", "end"])
        files = os.listdir(to) if os.path.isdir(to) else []
        check(len(files) == 1, f"{self.name}: {what} wrote one file: {files}")
        return os.path.join(to, files[0]) if files else ""

    def take(self, path, replaces=True, **kw):
        """Import a save... with that file picked, Import (asked again over a save), and the game started again"""
        return self.play({"TTYD_SAVES_PICK": path},
                         ["wait 300", "ui_click import_pick", "wait 60", "shot import_found", "ui_click imp", "wait 60"] +
                         (["shot import_ask", "ui_click imp"] if replaces else []) + ["wait 600", "shot import_done", "end"], **kw)

    def aside(self):
        """the records kept beside a card's dated backup"""
        d = self.path(f"Backups/{self.r.dir}")
        return [n for n in os.listdir(d) if n.endswith(".records")] if os.path.isdir(d) else []


EARNED_A, PLACES_A = ["2", "10", "15"], ["gor_01", "gor_02", "hei_00", "nok_00"]
EARNED_B, PLACES_B = ["20", "21"], ["gor_01", "muj_00"]


def first(a):
    return Device(a, "first").seed(A, "92_ending", EARNED_A, PLACES_A)


def second(a, name="second"):
    return Device(a, name).seed(B, "02_frankly", EARNED_B, PLACES_B)


def came(d, what, slot=1):
    check(d.owner(slot) == A, f"{what}: file {slot}'s records are the save's that came ({d.owner(slot)})")
    check(set(EARNED_A) <= d.earned(slot), f"{what}: its achievements: {sorted(d.earned(slot))}")
    check(not set(EARNED_B) & d.earned(slot), f"{what}: none of the other save's")
    check(set(PLACES_A) <= d.places(slot) and "muj_00" not in d.places(slot), f"{what}: its places: {sorted(d.places(slot))}")


def alone(d, what):
    check(d.owner() == A, f"{what}: file 1's records are the save's that came ({d.owner()})")
    check(not d.earned() and not d.places(), f"{what}: none of the save's before it: {sorted(d.earned())} {sorted(d.places())}")
    kept = d.text(f"Save files/{d.r.dir}/{B}/slot/achievements.txt")
    check(all(f"{n} 2026-01-01" in kept for n in EARNED_B), f"{what}: the one's before are kept under its own id")
    check(len(d.aside()) == 1, f"{what}: and beside its backup: {d.aside()}")


def case_export(a):
    d, e = first(a), second(a)
    before = d.text(d.r.card)
    log = e.take(d.export(), play=True)
    check("[saves] imported 1: records too" in log, "export: the import says the records came")
    check(d.text(d.r.card) == before, "export: the card it was made from is as it was")
    came(e, "export")
    check("chapter 1 32" in e.text(f"Seals/{e.r.game}/file1.txt"), "export: its seals")
    check("t1 99" in e.text(f"TattleCounts/{e.r.game}/file1.txt"), "export: its Tattle Log counts")
    log = e.load()
    m = re.search(r"\[achievement\] record loaded: (\d+) earned", log)
    check(m is not None and int(m.group(1)) >= len(EARNED_A), f"export: the game loads them: {m and m.group(0)}")
    m = re.search(r"\[areamaps\] file 1 loaded: (\d+) places", log)
    check(m is not None and int(m.group(1)) >= len(PLACES_A), f"export: and the places: {m and m.group(0)}")
    came(e, "export, loaded")
    new = Device(a, "new")
    new.take(os.path.join(a.out, "first", "exported", os.listdir(os.path.join(a.out, "first", "exported"))[0]), replaces=False)
    came(new, "export, a device with no save")


def case_other(a):
    """a save of another release than the one that runs: the records wait for that release's next start"""
    here = os.path.join(os.path.dirname(a.build.rstrip("/\\")), "build-pc-us-aurora", "ttyd-us" + (".exe" if os.name == "nt" else ""))
    d, e = first(a), second(a)
    sav = d.export()
    e.take(sav, replaces=True, exe=here, iso=disc("G8ME01"))
    check(e.owner() == B and e.earned() == set(EARNED_B), "other: nothing moved yet")
    check(e.text(e.r.card)[0x2040:] == d.text(d.r.card)[0x2040:], "other: the save is in")
    e.take(sav, replaces=True, exe=here, iso=disc("G8ME01"))
    e.load()
    came(e, "other, as its release starts")
    check(len(e.aside()) == 2, f"other: both backups have records: {e.aside()}")


def case_old(a):
    d, e = first(a), second(a)
    gci = d.export("exp")
    with open(gci, "rb") as f:
        check(f.read() == open(d.path(d.r.card), "rb").read(), "old: Export .gci is the card's save, byte for byte")
    log = e.take(gci)
    check("[saves] imported 1: no records" in log, "old: the import says none came")
    alone(e, "old")
    e.load()
    check("muj_00" not in e.places(), f"old, loaded: none of the other's places: {sorted(e.places())}")


def case_own(a):
    d = first(a)
    d.take(d.export("exp"))
    came(d, "own")


def case_same(a):
    """the very save that is here put over itself: what was won since stays, what was lost here comes back"""
    d = first(a)
    sav = d.export()
    for rel, text in ((f"Achievements/{d.r.game}/file1.txt", "name=A\n2 2026-01-01\n20 2026-01-02\n"),
                      (f"AreaMaps/{d.r.game}/file1.txt", "name=A\nv gor_01\nm gor_01\nv muj_00\nm muj_00\n")):
        with open(d.path(rel), "wb") as f:
            f.write(text.encode())
    d.take(sav)
    check(d.earned() == set(EARNED_A) | {"20"}, f"same: the achievements of both: {sorted(d.earned())}")
    check(d.places() == set(PLACES_A) | {"muj_00"}, f"same: the places of both: {sorted(d.places())}")


def case_damaged(a):
    d = first(a)
    with open(d.export(), "rb") as f:
        good = f.read()
    at = good.index(b"PCRECPAK")
    for name, bytes_ in (("byte", good[:at + 300] + b"\xff\xfe" + good[at + 302:]), ("cut", good[:at + 5000]),
                         ("size", good[:at + 12] + struct.pack("<I", 0x7FFFFFFF) + good[at + 16:])):
        path = os.path.join(a.out, f"{name}.sav")
        with open(path, "wb") as f:
            f.write(bytes_)
        e = second(a, f"damaged_{name}")
        log = e.take(path)
        check("[saves] imported 1: records damaged" in log, f"damaged ({name}): said so")
        check(e.text(e.r.card)[0x2040:] == d.text(d.r.card)[0x2040:], f"damaged ({name}): the save came in whole")
        alone(e, f"damaged ({name})")


def case_slot(a):
    d, e = first(a), second(a)
    e.take(d.export())
    log = e.play({}, ["wait 300", "ui_click library_add", "wait 60", "end"], page="Saves/Saving")
    log = e.play({"TTYD_SAVE_PUT": f"{A}:3", "TTYD_EXIT_FRAMES": "600"}, ["wait 200", "end"], page=None)
    check(": done" in log, "slot: put in file 3")
    check(set(EARNED_A) == e.earned(3) and set(PLACES_A) == e.places(3), f"slot: its records in file 3: {sorted(e.earned(3))}")
    came(e, "slot, file 1 as before")


def case_back(a):
    d, e = first(a), second(a)
    card = e.text(e.r.card)
    e.take(d.export())
    came(e, "back, first in")
    log = e.play({}, ["wait 300", "shot backups", "ui_click restore", "wait 60", "ui_click restore", "wait 600", "end"],
                 page="Saves/Backups and sync")
    check(e.text(e.r.card) == card, "back: the save before the import is back")
    check(e.owner() == B and e.earned() == set(EARNED_B) and e.places() == set(PLACES_B),
          f"back: with its records: {e.owner()} {sorted(e.earned())} {sorted(e.places())}")
    check(len(e.aside()) == 2, f"back: and the import's are kept in turn: {e.aside()}")


def case_backup(a):
    d = first(a)
    log = d.play({}, ["wait 300", "ui_click backup_all", "wait 60", "shot backup_made", "end"], page="Saves/Backups and sync")
    check(re.search(r"\[backup all\] All .*: made", log) is not None, "backup: made")
    for name in ("new", "second"):
        e = second(a) if name == "second" else Device(a, "new")
        shutil.copytree(d.path("Backups"), e.path("Backups"))
        e.play({}, ["wait 300", "ui_click all", "wait 60", "ui_click all", "wait 600", "end"], page="Saves/Backups and sync")
        came(e, f"backup on {name}")
        check("039_1_1.png" in e.text(f"Scrapbook/{e.r.game}/file1/book.txt") and
              os.path.exists(e.path(f"Scrapbook/{e.r.game}/file1/039_1_1.png")), f"backup on {name}: the Scrapbook with its picture")
        e.load()
        came(e, f"backup on {name}, loaded")
    # one made before 0.7.2: no records in it
    e = second(a, "older")
    shutil.copytree(d.path("Backups"), e.path("Backups"))
    for folder, _, files in os.walk(e.path("Backups")):
        for f in files:
            if f == "records.bin":
                os.remove(os.path.join(folder, f))
    e.play({}, ["wait 300", "ui_click all", "wait 60", "ui_click all", "wait 600", "end"], page="Saves/Backups and sync")
    check(e.owner() == A and not set(EARNED_B) & e.earned(), f"backup of an older release: none of the other's ({sorted(e.earned())})")


def case_send(a):
    d = first(a)
    for name, files in (("second", "1234"), ("one", "1"), ("none", "2")):
        e = second(a, name)
        log = transfer(d, e, files)
        if files == "2":
            check(e.owner() == B and e.earned() == set(EARNED_B), "send: a file not chosen keeps its records")
        else:
            check("with its records" in log, "send: the receiver has the records")
            came(e, f"send, files {files}")
    # a phone's browser: the page's first link is the save with its records, which Import takes
    p, url = sending(d)
    with urllib.request.urlopen(url, timeout=10) as f:
        page = f.read().decode()
    link = re.search(r'href="(/[^"]+)"', page).group(1)
    check("/s/" in link, "send: the page offers the save with its records first")
    with urllib.request.urlopen(url[:url.index("/", 8)] + link, timeout=10) as f:
        check(".sav" in f.headers["Content-Disposition"], "send: as a .sav")
        with open(os.path.join(a.out, "browser.sav"), "wb") as g:
            g.write(f.read())
    p.wait(timeout=600)
    e = second(a, "browser")
    e.take(os.path.join(a.out, "browser.sav"))
    came(e, "send, by a browser and Import")


def sending(d, exe=None):
    p, log = d.start({"TTYD_SAVE_SEND": "1", "TTYD_SAVE_SEND_BIND": "127.0.0.1", "TTYD_EXIT_FRAMES": "9000"},
                     ["wait 8000", "end"], exe=exe, page=None)
    until = time.time() + 300
    while time.time() < until and p.poll() is None:
        with open(log, "rb") as f:
            m = re.search(rb"sending at (http://\S+)", f.read())
        if m:
            return p, m.group(1).decode()
        time.sleep(0.3)
    raise SystemExit("save_routes: the sender never said its address: " + log)


def transfer(d, e, files, send_exe=None, receive_exe=None):
    p, url = sending(d, send_exe)
    log = e.play({"TTYD_SAVE_RECEIVE": url, "TTYD_SAVE_RECEIVE_FILES": files, "TTYD_EXIT_FRAMES": "3000"}, ["wait 900", "end"], exe=receive_exe)
    p.wait(timeout=600)
    return log


def case_oldapp(a):
    if not a.old:
        sys.exit("save_routes: oldapp needs --old EXE")
    d = first(a)
    sav = d.export()
    e = Device(a, "oldapp_imports")
    log = e.play({"TTYD_SAVES_ROUNDTRIP": os.path.join(a.out, "rt"), "TTYD_SAVES_IMPORT": sav, "TTYD_EXIT_FRAMES": "400"},
                 ["wait 300", "end"], exe=a.old)
    check(re.search(r"\[saves\] import .*\.sav: 1 saves", log) is not None, "oldapp: it reads the .sav as a save")
    e = second(a, "oldapp_receives")
    transfer(d, e, "1234", receive_exe=a.old)
    check(e.text(e.r.card) == d.text(d.r.card), "oldapp: it receives the save from this one")
    e = second(a)
    log = transfer(d, e, "1234", send_exe=a.old)
    check("without records" in log, "oldapp: what it sends comes in as the save alone")
    alone(e, "oldapp sends")


def disc(game):
    for repo in (REPO, os.path.join(os.path.dirname(REPO), "ttyd-port")):
        folder = os.path.join(repo, "orig", game)
        discs = sorted(f for f in (os.listdir(folder) if os.path.isdir(folder) else [])
                       if f.lower().endswith((".iso", ".gcm", ".rvz", ".ciso", ".wia")))
        if discs:
            return os.path.join(folder, discs[0])
    return ""


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("cases", nargs="+", choices=[n[5:] for n in globals() if n.startswith("case_")])
    ap.add_argument("--build", required=True, help="a build folder, or its program")
    ap.add_argument("--out", required=True)
    ap.add_argument("--region", default="us", choices=("us", "eu"))
    ap.add_argument("--iso", default="")
    ap.add_argument("--old", default=os.environ.get("PAPERCUT_OLD_EXE", ""))
    a = ap.parse_args()
    a.r, a.out = Region(a.region), os.path.abspath(a.out)
    a.build = os.path.abspath(a.build)
    a.old = a.old and os.path.abspath(a.old)
    a.exe = a.build if os.path.isfile(a.build) else os.path.join(a.build, f"ttyd-{a.region}" + (".exe" if os.name == "nt" else ""))
    a.iso = a.iso or disc(a.r.game)
    if not os.path.exists(a.exe) or not a.iso:
        print(f"save_routes: no program ({a.exe}) or disc ({a.iso})")
        return 2
    top = a.out
    for case in a.cases:
        print(f"== {case} ({a.region})", flush=True)
        a.out = os.path.join(top, case)
        os.makedirs(a.out, exist_ok=True)
        globals()["case_" + case](a)
    print(f"save_routes: {'OK' if not BAD else str(len(BAD)) + ' FAILED'}")
    return 1 if BAD else 0


if __name__ == "__main__":
    sys.exit(main())
