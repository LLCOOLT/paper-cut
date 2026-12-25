#!/usr/bin/env python3
"""The save checker held against the real game: a sample of orders played by the game itself (testpass.py, offscreen, the
file select's own buttons) from the same user folder, and what each leaves on the card compared, word by word."""
import argparse, json, os, shutil, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
SELECT = ["press_until_seq a 1 4800", "press_until_seq start 6 1200", "wait 420"]
FIELD = ["press_until_seq a 2 2400", "wait 400"]
QUIT = ["wait 120", "end"]
YES = ["press up", "wait 20", "press a", "wait 400"]
LOAD1 = SELECT + ["press a", "wait 60"] + FIELD
LOAD2 = SELECT + ["press right", "wait 30", "press a", "wait 60"] + FIELD
# name: the checker's order (after the start both share), the game's settings, its script, its environment and "but": what
# may differ, and why
# (always: marks a feature the checker leaves out makes once in a file, the Pixls' join and the run rules; the field's own
# list of enemies, made anew by each area)
ALWAYS = ["the story's flags (+0x375", "the story's words (+0x73E", "the enemies beaten"]
SAMPLES = {
    "load_save": {"order": "1:0,4:0,8:0", "input": LOAD1 + ["save", "wait 60"] + QUIT},
    "autosave": {"order": "1:0,4:1,9:0", "input": LOAD2 + ["travel 1", "wait 900"] + QUIT,
                 "but": ["the room", "the area's flags and words"]},  # (another hub than the checker's next room)
    "erase": {"order": "1:0,16:0", "input": SELECT + ["press down", "wait 30", "press down", "wait 30", "press a",
                                                      "wait 60", "press a", "wait 90"] + YES + QUIT},
    "copy_over": {"order": "1:0,15:1", "input": SELECT + ["press down", "wait 30", "press down", "wait 30",
                                                          "press right", "wait 30", "press a", "wait 60", "shot c0", "press a",
                                                          "wait 60", "shot c1", "press a", "wait 90", "shot c2"] + YES +
                  ["shot c3"] + QUIT},
    "chapter_save": {"order": "1:0,4:0,12:0,8:0", "env": {"TTYD_CHAPTER_TEST": "1"},
                     "input": LOAD1 + ["press_until_map a hei_00 12000", "wait 120", "save", "wait 60"] + QUIT},
}


def run(cmd, **kw):
    return subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, errors="replace", **kw)


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--checker", required=True, help="the folder savecheck.py made the library in (--out)")
    ap.add_argument("--tree", default=REPO, help="the checkout whose Aurora build is played")
    ap.add_argument("--iso-dir", default=os.path.join(REPO, "orig", "G8ME01"))
    ap.add_argument("names", nargs="*")
    a = ap.parse_args()
    exe, dll = os.path.join(a.checker, "savecheck.exe"), os.path.join(a.checker, "sc_game.dll")
    work = os.path.join(a.checker, "real")
    shutil.rmtree(work, ignore_errors=True)
    start, rows = os.path.join(work, "start"), os.path.join(work, "rows")
    os.makedirs(start)
    os.makedirs(rows)
    r = run([exe, "--dll", dll, "--world", "1", "--dump", start])
    if r.returncode:
        sys.exit("savecheck_real: no start: " + r.stdout[-1000:])
    names = a.names or list(SAMPLES)
    settings = {"quick_resume": 1, "autosave": 1, "background_input": 1}
    for n in names:
        s = SAMPLES[n]
        with open(os.path.join(rows, "savecheck_real_%s.json" % n), "w") as f:
            json.dump({"desc": "The save checker's order %s, played" % s["order"], "groups": ["savecheck"], "versions": ["us"],
                       "backend": "offscreen", "new": True, "user_files": [start.replace("\\", "/") + "/"],
                       "settings": settings, "env": dict({"TTYD_EXIT_FRAMES": 40000, "TTYD_AUTO_TEXT": 1}, **s.get("env", {})),
                       "input": s["input"], "log_must": ["^\\[input\\] end"], "timeout": 600}, f, indent=1)
    env = dict(os.environ, TESTPASS_EXTRA_SCENARIOS=rows)
    r = run([sys.executable, os.path.join(HERE, "testpass.py"), "run"] + ["savecheck_real_" + n for n in names] +
            ["--run", "savecheck_real", "--tree", a.tree, "--jobs", "1", "--keep-user", "--iso-dir", a.iso_dir], env=env)
    print("\n".join(l for l in r.stdout.splitlines() if l.startswith(("PASS", "FAIL"))))
    bad = r.stdout.count("\nFAIL") # (a row that didn't get to its end proves nothing)
    for n in names:
        s = SAMPLES[n]
        model = os.path.join(work, "model-" + n)
        with_settings = os.path.join(work, "from-" + n)
        shutil.copytree(start, with_settings)
        with open(os.path.join(with_settings, "settings.txt"), "w", newline="\n") as f:
            f.writelines("%s=%d\n" % kv for kv in settings.items())
        r = run([exe, "--dll", dll, "--disk", with_settings, "--order", s["order"], "--dump", model])
        if not os.path.isdir(model):
            print("%s: the checker didn't get to its end: %s" % (n, r.stdout[-600:]))
            bad += 1
            continue
        real = os.path.join(REPO, "local-docs", "testpass", "savecheck_real", "savecheck_real_" + n, "us", "user")
        r = run([exe, "--compare", real, model])
        print("%s (the game, then the checker):" % n)
        for line in r.stdout.splitlines():
            file, _, what = line.partition(": ")
            left = [w for w in what.split("), ") if not any(w.startswith(b if "(" in b else b + " (") for b in s.get("but", []) + ALWAYS)]
            same = what in ("the same", "empty in both") or not left or (what.startswith("id ") and n == "copy_over")
            bad += not same
            print("  %s: %s%s" % (file, what, "" if same else "   <-- DIFFERENT"))
    print("%s" % ("the game and the checker agree" if not bad else "%d differences" % bad))
    return bad != 0


if __name__ == "__main__":
    sys.exit(main())
