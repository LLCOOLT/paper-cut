#!/usr/bin/env python3
"""Whose progress crosses online, without a game: a player's own file never gets another's progress, nor gives its own, but
in a room where each plays their own game (port/include/port/progress_share.h, docs/STATE_SYNC.md). Seconds.

  1. tests/port/online_files_test.c: the sync itself (port/src/common/statesync_pc.c), one side at a time, every pick a room
     can have against what each game has in memory.
  2. The rule can't be gone around: in the sync's sources a message of a file's progress is sent by progressOut alone, and
     taken behind progressTaken alone; a race room and its courses send none.

  3. tests/port/online_party_test.c: what the room plays after each party game (together_aurora.c), which card a Bingo is,
     and that only the file's own doing marks its squares (bingo_aurora.c); a race room's runner who comes back into the
     race (race_room_pc.c) and one who can't start its time trial (courses_aurora.c); from where a guest is taken into the
     host's raid, and where they are after it (raid_aurora.c).
     Also Trick practice's warp, which moves the story (tricks_aurora.c): never in a room.
  4. tests/port/online_scene_test.c: one player's scene (statesync_battle_pc.c): only where they play together is anybody
     taken into its room, and what the others sent on the way there is still in the pouch after it.
  5. Every kind of message in port/include/port/statesync.h and statesync_modes_pc.inc says where it may go (relKind,
     statesync_pc.c): one that doesn't is refused in a room where each is in their own game, so it is judged before it ships.
  6. tests/port/online_floors_test.c: two players on different floors of the Pit, whose rooms are one map (statesync_pc.c with
     statesync_room_pc.c and statesync_battle_pc.c linked to it): what is beaten or gone on one floor is not on the other,
     and a fight there takes nobody from here.
  7. tests/port/online_bingo_test.cpp: which squares a lockout Bingo claims from its room (port/settings/features/bingo.cpp).
  8. tests/port/online_sleep_test.cpp: a guest's Steam Deck goes to sleep (port/settings/features/sleep_save.cpp): the others
     are told, whether it saves before or not. A race room is served while the picture is held (3's).

  python tests/port/online_files_check.py [--clang PATH] [--tree DIR] [-v]

--tree: another copy of the repository whose sync is tested (one from before the rule fails)."""
import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import stub_undefined  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
PROGRESS = ("SNAPSHOT", "GSWF", "GSW", "GSW0", "LSWF", "LSW", "ITEMS", "COUNTS", "STATS", "DIGEST", "COUNTS_ABS")


def flags(tree):
    lib = os.path.join(tree, "libs")
    return ["-std=gnu11", "-O1", "-g", "-w", "-Werror=implicit-function-declaration", "-Werror=incompatible-pointer-types",
            "-funsigned-char", "-fno-strict-aliasing", "-fwrapv", "-D_CRT_SECURE_NO_WARNINGS", "-DTARGET_PC=1", "-DNDEBUG=1",
            "-DNONMATCHING=1", "-DBUILD_VERSION=1", "-DSDK_REVISION=1", "-DVERSION_G8ME01", '-DPORT_GAME_ID="G8ME01"',
            "-DPORT_ONLINE_WS=1", "-I" + os.path.join(tree, "port", "include"), "-I" + os.path.join(tree, "include"),
            "-I" + os.path.join(lib, "dolsdk2004", "include"), "-I" + os.path.join(lib, "musyx", "include"),
            "-include", os.path.join(tree, "port", "include", "port_prefix.h"), "-iquote", os.path.join(tree, "include", "sdk")]


def play(clang, tree, args, test, source, defs, also=()):
    """compiles a test with the game's source it includes (also: more of them, linked), every function it doesn't play a stub
    (0), and runs it"""
    nm = os.path.join(os.path.dirname(clang), "llvm-nm" + (".exe" if os.name == "nt" else ""))
    nm = nm if os.path.exists(nm) else shutil.which("llvm-nm") or "nm"
    with tempfile.TemporaryDirectory() as d:
        obj, stubs, exe = (os.path.join(d, n) for n in ("test.o", "stubs.c", "test.exe"))
        path = os.path.join(tree, "port", "src", *source).replace("\\", "/")
        subprocess.run([clang, "-c", os.path.join(ROOT, "tests", "port", test), "-o", obj, '-DTREE_SOURCE="%s"' % path] +
                       defs + flags(tree), check=True)
        objs = [obj]
        for name in also:
            objs.append(os.path.join(d, name + ".o"))
            subprocess.run([clang, "-c", os.path.join(tree, "port", "src", "common", name), "-o", objs[-1]] + defs + flags(tree),
                           check=True)
        used, defined = stub_undefined.symbols(nm, objs)
        if sys.platform == "darwin":
            used, defined = {u[1:] for u in used}, {n[1:] for n in defined}
        need = sorted(u for u in used - defined if u not in stub_undefined.LIBC and not stub_undefined.COMPILER.match(u))
        with open(stubs, "w", encoding="utf-8", newline="\n") as f:
            f.writelines("long long %s(void) { return 0; }\n" % n for n in need)
        subprocess.run([clang, "-w", "-g"] + objs + [stubs, "-o", exe] + ([] if os.name == "nt" else ["-lm"]), check=True)
        return subprocess.run([exe] + args).returncode


def plays(clang, tree, args):
    before = [] if os.path.exists(os.path.join(tree, "port", "include", "port", "progress_share.h")) else ["-DBEFORE_RULE"]
    share = os.path.join(tree, "port", "include", "port", "progress_share.h")
    if not before:
        with open(share, encoding="utf-8") as f:
            before = [] if "PORT_SHARE_K_" in f.read() else ["-DBEFORE_KINDS"]
    lent = ["-DPORT_MODE_HOLDS_TEST"]
    with open(os.path.join(tree, "port", "include", "port", "statesync.h"), encoding="utf-8") as f:
        if not re.search(r"portStateSyncPaid\(int \w+, int", f.read()):
            lent.append("-DBEFORE_PAID_COINS")
        f.seek(0)
        if "portStateSyncPaid(int starPieces, int week" not in f.read():
            lent.append("-DBEFORE_PAID_WEEK")
    with open(os.path.join(tree, "port", "src", "common", "statesync_modes_pc.inc"), encoding="utf-8") as f:
        if "sRaidOut" not in f.read():
            lent.append("-DBEFORE_RAID_TOLD")
    with open(os.path.join(tree, "port", "include", "port", "race_room.h"), encoding="utf-8") as f:
        held = [] if "portRaceHeld" in f.read() else ["-DBEFORE_HELD"]
    return play(clang, tree, args, "online_files_test.c", ("common", "statesync_pc.c"), before + lent) | \
        play(clang, tree, args, "online_party_test.c", ("aurora", "together_aurora.c"), ["-DPART=1"] + lent) | \
        play(clang, tree, args, "online_party_test.c", ("aurora", "bingo_aurora.c"), ["-DPART=2"] + lent) | \
        play(clang, tree, args, "online_party_test.c", ("common", "race_room_pc.c"), ["-DPART=3"] + before + held) | \
        play(clang, tree, args, "online_party_test.c", ("aurora", "courses_aurora.c"), ["-DPART=4"]) | \
        play(clang, tree, args, "online_party_test.c", ("aurora", "raid_aurora.c"), ["-DPART=5"] + lent) | \
        play(clang, tree, args, "online_party_test.c", ("aurora", "tricks_aurora.c"), ["-DPART=6"]) | \
        play(clang, tree, args, "online_scene_test.c", ("common", "statesync_battle_pc.c"), []) | \
        play(clang, tree, args, "online_floors_test.c", ("common", "statesync_pc.c"), [],
             ("statesync_room_pc.c", "statesync_battle_pc.c")) | \
        play(clang, tree, args, "online_notice_test.c", ("common", "second_player_pc.c"), [])


def claims(clang, tree):
    """the lockout room's half of bingo.cpp, cut out of it (the page and the tracker want SDL and ImGui), against a room"""
    page = os.path.join(tree, "port", "settings", "features", "bingo.cpp")
    with open(page, encoding="utf-8") as f:
        text = f.read()
    parts = re.search(r"(?s)(// --- the room -.*?)// --- the page -.*?(// The Multiplayer page's Bingo .*)", text)
    top = re.search(r"(?s)(constexpr int kPollMs.*?)// --- the room -", text)
    if not parts or not top:
        print("online_files_check: the lockout room's part of %s wasn't found: is this cut out of date?" % page)
        return 1
    tail = parts.group(2)
    if "int team)" not in tail:  # (sources from before the team's card)
        tail = 'extern "C" void portBingoTeam(const char*, int) {}\n' + tail.replace("portBingoTeam(const char* seed)", "x(const char* seed)")
    with tempfile.TemporaryDirectory() as d:
        room, exe = os.path.join(d, "room.inc"), os.path.join(d, "test.exe")
        with open(room, "w", encoding="utf-8", newline="\n") as f:
            f.write("namespace {\n%s%s}\n%s" % (top.group(1), parts.group(1), tail))
        subprocess.run([re.sub(r"clang(\.exe)?$", r"clang++\1", clang, flags=re.I), "-std=gnu++20", "-O0", "-w",
                        "-D_CRT_SECURE_NO_WARNINGS", "-DTARGET_PC=1", "-I" + os.path.join(ROOT, "port", "include"),
                        "-I" + os.path.join(tree, "port", "settings"), '-DBINGO_ROOM="%s"' % room.replace("\\", "/"),
                        os.path.join(ROOT, "tests", "port", "online_bingo_test.cpp"), "-o", exe], check=True)
        return subprocess.run([exe]).returncode


def sleep(clang, tree):
    """a Steam Deck's sleep: the source as a Linux build has it, SDL's and ImGui's headers empty files (the test plays them)"""
    source = os.path.join(tree, "port", "settings", "features", "sleep_save.cpp").replace("\\", "/")
    with tempfile.TemporaryDirectory() as d:
        exe = os.path.join(d, "test.exe")
        os.mkdir(os.path.join(d, "SDL3"))
        open(os.path.join(d, "SDL3", "SDL.h"), "w").close()
        open(os.path.join(d, "imgui.h"), "w").close()
        subprocess.run([re.sub(r"clang(\.exe)?$", r"clang++\1", clang, flags=re.I), "-std=gnu++20", "-O0", "-w",
                        "-D_CRT_SECURE_NO_WARNINGS", "-DTARGET_PC=1", "-I" + d, "-I" + os.path.join(tree, "port", "include"),
                        '-DSLEEP_SOURCE="%s"' % source, os.path.join(ROOT, "tests", "port", "online_sleep_test.cpp"), "-o", exe],
                       check=True)
        return subprocess.run([exe]).returncode


def bare(text):
    """without comments and the text of strings"""
    def blank(m):
        s = m.group(0)
        return '""' if s[0] == '"' else re.sub(r"[^\n]", " ", s)
    return re.sub(r'/\*.*?\*/|//[^\n]*|"(?:[^"\\\n]|\\.)*"', blank, text, flags=re.S)


def lint(tree):
    common = os.path.join(tree, "port", "src", "common")
    bad = []
    seen = {"out": 0, "taken": 0}
    kinds = "|".join(PROGRESS)
    names = sorted(n for n in os.listdir(common) if n.startswith("statesync_") and n.endswith((".c", ".inc")))
    others = [os.path.join("port", "src", "common", n) for n in ("race_room_pc.c",)] + \
        [os.path.join("port", "src", "aurora", n) for n in ("courses_aurora.c", "raid_aurora.c", "bingo_aurora.c",
                                                            "together_aurora.c", "title_menu_aurora.c")]
    for name in [os.path.join("port", "src", "common", n) for n in names] + others:
        with open(os.path.join(tree, name), encoding="utf-8") as f:
            text = bare(f.read())
        for m in re.finditer(r"\b(\w+)\s*\(([^;{}]*?)\bSS_R_(%s)\b" % kinds, text):
            call, line = m.group(1), text.count("\n", 0, m.start(3)) + 1
            if re.search(r"\bssNet\w*Send\w*\s*\([^;{}]*$", text[:m.start(3)][-300:]):
                bad.append("%s:%d: SS_R_%s is sent past progressOut (whose progress crosses)" % (name, line, m.group(3)))
            seen["out"] += call in ("progressOut", "diffOut")
        for m in re.finditer(r"(?<!static void )\bapplyRel\s*\(", text):
            line = text.count("\n", 0, m.start()) + 1
            if not re.search(r"if \(progressTaken\([^{}]*\)\) \{[^{}]*$", text[:m.start()]):
                bad.append("%s:%d: a file's progress is taken without asking progressTaken" % (name, line))
            seen["taken"] += 1
        if name in others and re.search(r"\bprogressOut\b|\bapplyRel\b|\bSS_R_(%s)\b" % kinds, text):
            bad.append("%s: speaks of a file's progress: only the sync does" % name)
    if not seen["out"] or not seen["taken"]:
        bad.append("the sync's sends (%(out)d) or its taking (%(taken)d) weren't found: is this lint out of date?" % seen)
    for b in bad:
        print(b)
    print("online_files_check: %d sends of a file's progress, %d taking: %s" %
          (seen["out"], seen["taken"], "all by the rule" if not bad else "FAILED"))
    return 1 if bad else 0


def messages(tree):
    """every kind of message has its line in relKind"""
    def read(*path):
        with open(os.path.join(tree, *path), encoding="utf-8") as f:
            return bare(f.read())
    same = {"SS_R_MODES": "M_PARTY_STATE", "SS_R_FRIEND": "M_FRIEND"}  # (one number, two names)
    names = re.findall(r"(?m)^\s*(SS_R_\w+)\s*=\s*\d+", read("port", "include", "port", "statesync.h"))
    modes = re.search(r"M_PARTY_STATE = SS_R_MODES.*?\};", read("port", "src", "common", "statesync_modes_pc.inc"), re.S)
    names += re.findall(r"\b(M_\w+)\s*[,=\n}]", modes.group(0)) if modes else []
    judged = re.search(r"static PortShareKind relKind\(int type\) \{.*?\n\}", read("port", "src", "common", "statesync_pc.c"), re.S)
    cases = re.findall(r"case (\w+):", judged.group(0)) if judged else []
    bad = [n for n in names if n != "SS_R_MODES_END" and same.get(n, n) not in cases]
    for n in bad:
        print("port/include/port/statesync.h: %s: relKind (statesync_pc.c) doesn't say where it may go" % n)
    if len(names) < 40 or not modes:
        print("online_files_check: the messages weren't found (%d): is this lint out of date?" % len(names))
        return 1
    print("online_files_check: %d kinds of message: %s" % (len(names), "each has its place" if not bad else "FAILED"))
    return 1 if bad else 0


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--clang")
    ap.add_argument("--tree", default=ROOT)
    ap.add_argument("-v", action="store_true", dest="verbose")
    a = ap.parse_args()
    clang = a.clang or shutil.which("clang") or r"C:\Program Files\LLVM\bin\clang.exe"
    return lint(a.tree) | messages(a.tree) | plays(clang, a.tree, ["-v"] if a.verbose else []) | \
        claims(clang, a.tree) | sleep(clang, a.tree)


if __name__ == "__main__":
    sys.exit(main())
