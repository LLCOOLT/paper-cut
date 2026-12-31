#!/usr/bin/env python3
"""No way to start the game anew loses where the player is.

A restart (port/settings/features/restart.cpp) ends the running game at once when the card is idle, so everything
since the last save is gone unless quick resume's save was written first (keepPlay there: a restart is refused when
that can't be) or the player was asked. CALLS below is the list of every place that ends the running game to start it
anew, with which of the two it does. This lint (ctest restart_lint) fails when

- a place isn't in the list, or one of the list is gone (say what a new one does, and add it);
- a plain restart drops quick resume's save: portRestartRequest(0) with no card replaced;
- restart.cpp no longer writes where the player is before it ends the game;
- a variable for the next program is set after the call that starts it, where it never comes;
- the leaving of an old start's save variables, or Android's hold of a start during a move, is gone.

  python tools/port/restart_lint.py [repo root]
  python tools/port/restart_lint.py --self-test
"""
import os
import re
import sys

WRITES = "writes quick resume's save first (keepPlay)"
ASKED = "asked first: another card or save is put in place, so quick resume's save would be of the old one"
SAVE = "asked first: for a save file, quick resume's save left alone"
LAUNCHER = "from the launcher, or before the game: none runs"
BACK = "asked first (Back to the launcher), quick resume's save written"
LOST = "the graphics gone: quick resume's save written before if it can be, never refused, the online room kept"
OWN = "restart.cpp itself"

# (file, call with its first argument): (how often, what it does)
CALLS = {
    ("port/settings/features/archipelago_page.cpp", "portRestartRequest(1"): (1, WRITES),
    ("port/settings/features/lang_packs.cpp", "portRestartRequest(1"): (1, WRITES),
    ("port/settings/features/mods_manager.cpp", "portRestartRequest(1"): (3, WRITES),
    ("port/settings/features/randomizer_menu.cpp", "portRestartRequest(1"): (1, WRITES),
    ("port/settings/features/restart.cpp", "portRestartRequest(1"): (1, WRITES),
    ("port/settings/features/update_check.cpp", "portRestartRequest(1"): (2, WRITES),
    ("port/src/aurora/pause_settings_aurora.c", "portRestartRequest(1"): (1, WRITES),
    ("port/settings/features/daily.cpp", "portRestartRequest(PORT_RESTART_TITLE"): (1, WRITES),
    ("port/src/aurora/adventure_setup_aurora.c", "portRestartRequest(PORT_RESTART_TITLE"): (1, WRITES),
    ("port/settings/features/replay.cpp", "portRestartForReplay("): (5, WRITES),
    ("port/settings/features/save_files.cpp", "portRestartRequest(PORT_RESTART_KEEP"): (1, SAVE),
    ("port/settings/features/save_transfer.cpp", "portRestartRequestWith(resumeTaken() ? PORT_RESTART_KEEP : 0"): (1, SAVE),
    ("port/settings/features/save_files.cpp", "portRestartRequestWith(0"): (1, ASKED),
    ("port/settings/features/save_manager.cpp", "portRestartRequestWith(0"): (2, ASKED),
    ("port/settings/features/saves.cpp", "portRestartRequestWith(0"): (3, ASKED),
    ("port/src/aurora/launcher_back_aurora.c", "portRestartToLauncher("): (1, BACK),
    ("port/settings/features/hd_textures.cpp", "portRestartAfterLoss(!inGame"): (1, LOST),
    ("port/settings/features/gpu_lost.cpp", "portRestartAfterLoss(portLauncherUp()"): (1, LOST),
    ("port/settings/launcher_ui.cpp", "portEndForStarted(nullptr"): (1, LAUNCHER),
    ("port/settings/launcher_ui.cpp", "portEndForStarted(process"): (2, LAUNCHER),
    ("port/settings/features/app_move.cpp", "portEndForStarted(nullptr"): (2, LAUNCHER),
    ("port/settings/features/update_install.cpp", "portEndForStarted(process"): (1, LAUNCHER),
    ("port/src/aurora/boot_fail_aurora.c", "portEndForStarted(process"): (1, LAUNCHER),
    ("port/settings/features/restart.cpp", "portEndForStarted(process"): (1, OWN),
    ("port/settings/features/restart.cpp", "portRestartRequestWith(resume"): (1, OWN),
    ("port/settings/features/restart.cpp", "portRestartRequestWith(kReplay"): (1, OWN),
}
NAMES = r"portRestartAfterLoss|portRestartRequestWith|portRestartRequest|portRestartToLauncher|portRestartForReplay|portEndForStarted"
CALL = re.compile(r"\b(%s)\s*\(((?:[^,()]|\(\))*)" % NAMES)
STARTS = re.compile(r"\b(?:%s|restart(?:Recording|Playing|Racing|Exporting|Leaving))\s*\(" % NAMES)  # (the last: replay.cpp's)
FUNCTION = re.compile(r"^(?![#/ }\t])[^;=]*?([A-Za-z_]\w*)\s*\([^;]*$")
DECLARED = re.compile(r"^(?:extern|void|int)\s[^{]*(?:\)\s*;|\{)")
LATE = re.compile(r"\b(?:sNextEnv|nextEnv\s*\()")
JAVA = "port/android/app/src/main/java/dev/ttyd/port/"


def bare(text):
    """without its comments, lines kept"""
    keep = lambda m: re.sub(r"[^\n]", " ", m[0])
    return re.sub(r"(?<![:\"])//[^\n]*", keep, re.sub(r"/\*.*?\*/", keep, text, flags=re.S))


def calls(name, text):
    """[(line, call with its first argument)], and the late variables"""
    out, late, started = [], [], 0
    for i, line in enumerate(bare(text).split("\n"), 1):
        if FUNCTION.match(line) or re.match(r"^\}", line):
            started = 0
        if DECLARED.match(line):
            line = line.split("{", 1)[1] if "{" in line else ""
        if started and LATE.search(line):
            late.append("%s:%d: set for the next program after line %d started it: never comes" % (name, i, started))
        for m in CALL.finditer(line):
            out.append((i, re.sub(r"\s+", " ", "%s(%s" % (m[1], m[2].strip()))))
        if STARTS.search(line) and not FUNCTION.match(line):
            started = i
    return out, late


def body(text, function):
    """the function's lines, up to the first line that is its closing brace"""
    m = re.search(r"^[ \t]*[^\n;]*\b%s\s*\([^\n;]*\{[ \t]*(?:\n|$)" % re.escape(function), text, re.M)
    if m is None:
        return ""
    indent = re.match(r"[ \t]*", m[0])[0]
    end = re.search(r"^%s\}" % indent, text[m.end():], re.M)
    return text[m.end():m.end() + (end.start() if end else 0)]


def ordered(text, *parts):
    """each of the parts found, one after the other"""
    at = 0
    for p in parts:
        m = re.compile(p).search(text, at)
        if m is None:
            return False
        at = m.end()
    return True


# (file, function, what must stand there in this order, what is lost without it)
KEPT = [
    ("port/settings/features/restart.cpp", "tryRestart", [r"if \(!keepPlay\(\) && !sAfterLoss\)", r"\brestartNow\(\)"],
     "the game ends without where the player is written, or though it couldn't be"),
    ("port/settings/features/restart.cpp", "keepPlay", [r"portResumeWriteNow\(\)"],
     "nothing writes where the player is before a restart"),
    ("port/settings/features/hd_textures.cpp", "takeLost", [r"portGpuLostKeep\(", r"portResumeKeepNow\(\)",
                                                            r"portRestartAfterLoss\("],
     "graphics lost while HD textures are made: a restart that a full disk refuses unseen, or that leaves the online room"),
    ("port/settings/features/gpu_lost.cpp", "act", [r"portResumeKeepNow\(\)", r"\bhand\(true\)", r"portRestartAfterLoss\("],
     "with settings.txt held the started program knows of no loss: started again and again, and Safe graphics isn't on"),
    ("port/settings/features/safe_graphics.cpp", "portSafeGraphicsStart", [r"portGpuLostTaken\(\)", r"portSafeGraphicsAtStart\(\)"],
     "the program started after lost graphics doesn't take what the one before handed over"),
    ("port/settings/features/restart.cpp", "restartNow", [r"portFreezeReportAside\(\)", r"SDL_CreateProcess\("],
     "the started program takes a freeze's report of this run for a crash"),
    ("port/src/aurora/disc_aurora.c", "pickDisc", [r"pickerWaits\(\)", r"pickDiscShown\(", r"pickerDone\("],
     "a disc looked for longer than 30 s in the system's dialog is reported as a freeze"),
    ("port/src/aurora/disc_aurora.c", "pickDiscIos", [r"pickerWaits\(\)", r"pickDiscIosShown\(", r"pickerDone\("],
     "a disc looked for longer than 30 s in the phone's picker is reported as a freeze"),
    ("port/src/aurora/disc_aurora.c", "pickerWaits", [r"portFreezeWatchHold\(1\)"], "a picker's wait is reported as a freeze"),
    ("port/src/aurora/launcher_back_aurora.c", "launcherHere", [r"portStartSaveForget\(\)", r"portLauncherRun\("],
     "the launcher's next plain Play loads the last Continue's save again"),
    ("port/src/aurora/launcher_back_aurora.c", "portStartSaveForget", [r"\"TTYD_LOAD_SAVE\"", r"SDL_UnsetEnvironmentVariable\("],
     "the launcher's next plain Play loads the last Continue's save again"),
    ("port/src/aurora/disc_aurora.c", "portAuroraOpenDisc", [r"openDisc\(given", r"portStartSaveForget\(\)", r"portLauncherRun\("],
     "after a Continue whose disc can't be opened, another image's Play loads its save"),
    ("port/settings/features/boards.cpp", "overlay", [r"playedOn\("],
     "a downloaded run starts over a game played on meanwhile"),
    (JAVA + "MoveImportActivity.java", "moveLocked", [r"closeGame\(\)", r"MoveWords\.BOTH_HEAD", r"closeGame\(\)",
                                                      r"AppData\.backup\(", r"AppData\.commit\("],
     "saves are moved in under a running game, whose next save goes over them"),
    (JAVA + "TtydActivity.java", "onCreate", [r"if \(!AppData\.atStart\(this\)\)", r"relaunch\(this\)", r"super\.onCreate"],
     "the game starts in the middle of a move"),
    (JAVA + "PrepareActivity.java", "onCreate", [r"if \(sWorking\) \{\s*return;", r"while \(!AppData\.atStart\(",
                                                r"GameLibrary\.unpack\("],
     "the game starts in the middle of a move, or its library is unpacked with an empty window, or by two at once"),
    (JAVA + "MoveImportActivity.java", "onDestroy", [r"gone = true;", r"countDown\(\)"],
     "a move screen swiped away keeps Paper Cut from starting (tests/port/move_screen_test.py plays it)"),
]


def look(root):
    finds, seen, n = [], {}, 0
    for top in ("port", "src"):
        for folder, _, files in os.walk(os.path.join(root, top)):
            for f in files:
                if not f.endswith((".c", ".cpp", ".inc", ".m", ".mm")):
                    continue
                path = os.path.join(folder, f)
                with open(path, encoding="utf-8", errors="replace") as h:
                    text = h.read()
                n += 1
                name = os.path.relpath(path, root).replace("\\", "/")
                found, late = calls(name, text)
                finds += late
                for line, call in found:
                    seen.setdefault((name, call), []).append(line)
    finds += judge(seen)
    for name, function, parts, lost in KEPT:
        path = os.path.join(root, name)
        text = open(path, encoding="utf-8", errors="replace").read() if os.path.exists(path) else ""
        if not ordered(bare(body(text.replace("\r\n", "\n"), function)), *parts):
            finds.append("%s: %s() no longer has, in this order: %s. Without it %s" % (name, function, "  ".join(parts), lost))
    return finds, n, sum(len(v) for v in seen.values())


def judge(seen):
    finds = []
    for (name, call), lines in sorted(seen.items()):
        if call == "portRestartRequest(0":
            finds.append("%s:%d: a restart to the title that drops quick resume's save, no card replaced: "
                         "PORT_RESTART_TITLE keeps where the player is" % (name, lines[0]))
        elif len(lines) != CALLS.get((name, call), (0,))[0]:
            finds.append("%s:%s: %s...) is %d time(s) here, the list in tools/port/restart_lint.py has %d: does it write "
                         "quick resume's save, or ask first?" % (name, ",".join(map(str, lines)), call, len(lines),
                                                                 CALLS.get((name, call), (0,))[0]))
    for (name, call), (count, _) in sorted(CALLS.items()):
        if (name, call) not in seen:
            finds.append("%s: %s...) is in the list %d time(s) and no longer there: take it out" % (name, call, count))
    return finds


def self_test():
    wrong = []
    full = {k: [1] * v[0] for k, v in CALLS.items()}
    if judge(full):
        wrong.append("the list against itself")
    for change in ({("port/a.cpp", "portRestartRequest(0"): [3]}, {("port/a.cpp", "portRestartRequest(1"): [3]},
                   {("port/settings/features/lang_packs.cpp", "portRestartRequest(1"): [3, 9]}):
        if len(judge({**full, **change})) != 1:
            wrong.append(str(change))
    if len(judge({k: v for k, v in full.items() if "daily" not in k[0]})) != 1:
        wrong.append("one gone")
    late = "void f(void) {\n  portRestartForReplay();\n  sNextEnv.emplace_back(\"A\", \"b\");\n}\n"
    if len(calls("a", late.replace("portRestartForReplay();", "restartLeaving();"))[1]) != 1:
        wrong.append("late variables behind the replay's own")
    good = "void f(void) {\n  sNextEnv.emplace_back(\"A\", \"b\");\n  portRestartForReplay();\n}\nvoid g(void) {\n  sNextEnv.clear();\n}\n"
    if len(calls("a", late)[1]) != 1 or calls("a", good)[1] or calls("a", good)[0] != [(3, "portRestartForReplay(")]:
        wrong.append("late variables")
    if calls("a", "void portRestartForReplay(void); // restart.cpp\n// portRestartRequest(0)\n")[0]:
        wrong.append("a declaration, a comment")
    if calls("a", "  portRestartRequestWith(0, [] { return place() ? 1 : 0; });\n")[0] != [(1, "portRestartRequestWith(0")]:
        wrong.append("a call with work")
    java = "class A {\n    void run() {\n        if (!close()) {\n        }\n        commit();\n    }\n    void b() {\n        late();\n    }\n}\n"
    if not ordered(body(java, "run"), r"close\(", r"commit\(") or ordered(body(java, "run"), r"late\("):
        wrong.append("a function's body")
    print("\n".join("self-test: judged wrongly: " + w for w in wrong))
    print("restart_lint: self-test %s" % ("FAILED" if wrong else "ok"))
    return 1 if wrong else 0


def main():
    if "--self-test" in sys.argv:
        return self_test()
    root = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
    finds, n, found = look(root)
    if finds:
        print("\n".join(finds))
    print("restart_lint: %d files, %d restarts, %d finds" % (n, found, len(finds)))
    return 1 if finds else 0


if __name__ == "__main__":
    sys.exit(main())
