#!/usr/bin/env python3
"""Every way to start a mode asks the same refusal, portModeStartRefusal (port/src/aurora/modes_aurora.c): another mode
running, indoors, and the stretches of the story Mario mustn't be taken out of (the Excess Express, Keelhaul Key, the
Moon, someone following him). The Pit in co-op had a check of its own without the story's part, and its end left Mario
in Rogueport with the train gone.

A way to start is a function that takes `const char** why` (the reason it says no) and is named ...Start..., ...Visit,
...Warp, ...Go or ...Net...: it must reach the refusal itself or through a function it calls (followed by name through
the port's C files, comments left out). One that has no need to is in KEPT with the reason; a KEPT name that asks after
all is noted, one that is gone is an error, so the list stays true. And every file of ours that sends Mario to another
room at all asks the story, or is in MOVES with the reason (a new trip is written down there or asks).

A start that is asked for is taken on a later frame, once the field is free: the file that takes it asks
portModeStartWaits there (a scene, a talk or Peach's part has Mario: the start waits), or is in FREE with the reason.

usage: mode_starts.py [--list]
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
DIRS = ("port/src/aurora", "port/src/common")
REFUSAL = "portModeStartRefusal"
NAME = re.compile(r"^port\w*(Start|Visit|Warp|Go$|Net)\w*$")

KEPT = {
    "portCourseStart": "a time trial: the whole game is kept in a save state first and put back as it is left",
    "portFieldTrialStart": "a field trial: kept in a save state and put back, as the time trials",
    "portDarkBooTripGo": "asks portTravelStoryKeeps itself; a walk to one of the file's own rooms, no mode",
    "portTrophyRoomVisit": "asks portTravelStoryKeeps itself; its room leads on into the screening room, a mode's map",
    "portScreeningRoomVisit": "asks portTravelStoryKeeps itself; visited from the trophy room, a mode's map",
    "portPitMoverGo": "only beside the Pit's own pipe, and down it",
    "portQuizStart": "a party game over the room Mario stands in: no room change",
    "portQuizShowStart": "a party game over the room Mario stands in: no room change",
    "portRaceStart": "a race's clock: no room change",
    "portTrickWarp": "a practice tool, as the practice menu's room list: goes where it is told",
}

# Files of ours that move Mario to another room (seqSetSeq SEQ_MAP_CHANGE) and ask the story nothing, with the reason
MOVES = {
    "port/src/aurora/cards_stage_aurora.c": "a duel's stage and back to the same room and spot",
    "port/src/aurora/courses_aurora.c": "in a save state put back; see portCourseStart",
    "port/src/aurora/curtain_call_aurora.c": "after the credits only, and back to the same spot",
    "port/src/aurora/field_study_aurora.c": "after the story only, and back to the same spot",
    "port/src/aurora/field_trials_aurora.c": "in a save state put back; see portFieldTrialStart",
    "port/src/aurora/pit_whacka_aurora.c": "see portPitMoverGo",
    "port/src/aurora/rogue_chapters_aurora.c": "inside a roguelike run, whose start asks",
    "port/src/aurora/spm_bosses_aurora.c": "a test's",
    "port/src/aurora/ss_bosses_aurora.c": "a test's",
    "port/src/aurora/ss_things_aurora.c": "a test's",
    "port/src/aurora/story_test_aurora.c": "a test's",
    "port/src/aurora/title_menu_aurora.c": "the title's temporary file, never the player's",
    "port/src/aurora/tricks_aurora.c": "see portTrickWarp",
    "port/src/common/practice_jump_pc.c": "the practice menu's story jump: sets the story with the room",
    "port/src/common/practice_more_pc.c": "the practice menu's room list",
    "port/src/common/rando_fullrun_pc.c": "a test's",
    "port/src/common/screening_pc.c": "a scene shown again, the file put back after it",
    "port/src/common/share_cure_pc.c": "the Riddle Tower's room again, by its scene's own way in",
    "port/src/common/soft_reset_pc.c": "to the title",
    "port/src/common/statesync_battle_pc.c": "online: to the room the host is in",
    "port/src/common/statesync_coop_pc.inc": "online: to the room the host is in",
    "port/src/common/statesync_modes_pc.inc": "online: to the room the host is in",
    "port/src/common/statesync_pc.c": "online: to the room the host is in",
    "port/src/common/statesync_resync_pc.inc": "online: to the room the host is in",
    "port/src/common/statesync_spectate_pc.inc": "online: a watcher, whose file is put aside",
    "port/src/common/story_line_pc.c": "takes Mario back to where the story is",
    "port/src/common/trace_pc.c": "a test's",
}
# Files that ask portModeStartRefusal and take their start without portModeStartWaits, with the reason
FREE = {
    "port/src/aurora/pm64_dojo_aurora.c": "the talk's own answer; its fight starts through modes_aurora.c, which waits",
    "port/src/aurora/pm64_story_aurora.c": "an ordinary battle in the room Mario stands in: no room change",
    "port/src/aurora/raid_aurora.c": "waits for portPartyFieldReady, which asks Mario's keys and control itself",
}
ASKS = re.compile(r"\b(portModeStartRefusal|portTravelStoryKeeps|portTravelDepartRefusal)\s*\(")

FUNC = re.compile(r"^(?:static\s+)?(?:inline\s+)?[A-Za-z_][\w \*]*?\b(\w+)\s*\(([^;{}()]*)\)\s*\{", re.M)
WORDS = {"if", "for", "while", "switch", "return", "sizeof", "defined"}


def strip(text):
    """comments and strings out, the lines kept"""
    def keep(m):
        s = m.group(0)
        return "\n" * s.count("\n") if s.startswith("/") else '""'
    return re.sub(r'/\*.*?\*/|//[^\n]*|"(?:\\.|[^"\\\n])*"', keep, text, flags=re.S)


def body(text, at):
    depth, i = 0, at
    while i < len(text):
        depth += {"{": 1, "}": -1}.get(text[i], 0)
        i += 1
        if depth == 0:
            break
    return text[at:i]


def functions():
    """name -> [(file, line, args, calls)]; a static function only counts for its own file"""
    out = {}
    for d in DIRS:
        for name in sorted(os.listdir(os.path.join(ROOT, d))):
            if not name.endswith((".c", ".cpp", ".inc")):
                continue
            path = d + "/" + name
            with open(os.path.join(ROOT, path), encoding="utf-8", errors="replace") as f:
                text = strip(f.read())
            for m in FUNC.finditer(text):
                if m.group(1) in WORDS:
                    continue
                calls = set(re.findall(r"\b(\w+)\s*\(", body(text, m.end() - 1))) - WORDS
                static = m.group(0).startswith("static")
                out.setdefault(m.group(1), []).append(
                    (path, text.count("\n", 0, m.start()) + 1, m.group(2), calls, static))
    return out


def asks(funcs, name, path, seen):
    if name == REFUSAL:
        return True
    for where, _line, _args, calls, static in funcs.get(name, []):
        if (static and where != path) or (name, where) in seen:
            continue
        seen.add((name, where))
        if any(asks(funcs, c, where, seen) for c in calls):
            return True
    return False


def main():
    funcs = functions()
    if REFUSAL not in funcs:
        print("mode_starts: %s is gone: this check must follow it" % REFUSAL)
        return 1
    bad, starts = [], 0
    names = set()
    for name, defs in sorted(funcs.items()):
        for path, line, args, _calls, static in defs:
            if static or "char** why" not in args or not NAME.match(name) or name.endswith("Refusal"):
                continue
            starts += 1
            names.add(name)
            ok = asks(funcs, name, path, set())
            if "--list" in sys.argv:
                print("%-5s %s (%s:%d)%s" % ("asks" if ok else "no", name, path, line,
                                            ": " + KEPT[name] if name in KEPT else ""))
            if not ok and name not in KEPT:
                bad.append("%s:%d: %s starts without asking %s (or say why it needn't in KEPT)" %
                           (path, line, name, REFUSAL))
            if ok and name in KEPT:
                print("mode_starts: note: %s:%d: %s asks: take it off KEPT" % (path, line, name))
    bad += ["KEPT names %s, which is gone" % n for n in sorted(set(KEPT) - names)]
    moves, free = set(), set()
    for d in DIRS:
        for name in sorted(os.listdir(os.path.join(ROOT, d))):
            path = d + "/" + name
            if name.endswith((".c", ".cpp", ".inc")):
                with open(os.path.join(ROOT, path), encoding="utf-8", errors="replace") as f:
                    text = strip(f.read())
                if re.search(r"\bseqSetSeq\s*\(\s*SEQ_MAP_CHANGE", text) and not ASKS.search(text):
                    moves.add(path)
                if re.search(r"\b(portModeStartRefusal|portModeSceneRefusal)\s*\(", text) and not re.search(
                        r"\bportModeStartWaits\s*\(", text):
                    free.add(path)
    bad += ["%s sends Mario to another room and never asks the story (portModeStartRefusal, portTravelStoryKeeps): ask, "
            "or say in MOVES why it needn't" % p for p in sorted(moves - set(MOVES))]
    bad += ["MOVES names %s, which asks now or moves nobody: take it off" % p for p in sorted(set(MOVES) - moves)]
    bad += ["%s asks whether a mode may start and takes the start without portModeStartWaits: ask it there, or say in "
            "FREE why it needn't" % p for p in sorted(free - set(FREE))]
    bad += ["FREE names %s, which waits now or asks no more: take it off" % p for p in sorted(set(FREE) - free)]
    if starts < 25:
        bad.append("only %d ways to start found: the check no longer reads the code" % starts)
    for b in bad:
        print("mode_starts: " + b)
    if not bad:
        print("mode_starts: %d ways to start a mode, %d on the list of exceptions, all right" % (starts, len(KEPT)))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
