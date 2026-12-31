#!/usr/bin/env python3
"""The overnight memory-checker soak: the headless test scenarios (--drawn: the drawn ones), round after round, on the
AddressSanitizer + UBSan build (CMakePresets.json's headless-asan-<version>, aurora-asan-us; docs/TESTING.md,
"Sanitizer builds"), until a deadline. Every report the sanitizers print is collected, counted and
written up, one entry per place in the code.

  asan_soak.py [--hours 8] [--versions us] [--drawn] [--groups G,...] [--scenarios S,...] [--jobs 4]
               [--tree DIR] [--name NAME] [--undrawn] [--dry-run]

Each round is one testpass run (tools/port/testpass.py run ... --backend headless) of the scenarios
whose backend is headless (online ones too: their games are all headless; "link": "real" ones never,
they spend the real relay's requests), on build-pc-<version>-headless-asan (TESTPASS_HEADLESS_SUFFIX).
With --drawn: the scenarios drawn offscreen, on build-pc-<version>-aurora-asan, three games at a time (the graphics
memory and the checker's own), those that ask for a save state or the second screen's Start menu left out: that build has
neither.
With --undrawn every other round runs as a phone does (TTYD_TEST_UNDRAWN=1). AddressSanitizer stops a
game at its first error (the scenario fails); UBSan's reports go on (halt_on_error=0), so every log is
read for them. The findings, after each round:

  <git-ignored output folder>/asan_soak/<name>/findings.txt   one block per place: how many times, which
                                                              scenarios, the first report's lines
  <git-ignored output folder>/asan_soak/<name>/findings.json  the same, for tools
  <git-ignored output folder>/asan_soak/<name>/rounds.txt     each round's run name, its scenarios' pass count,
                                                              its time

No round starts after --hours; the one running then has --last-round minutes more, then it is ended. A line a minute
says how far the round is. For Paper Cut's hours of play without the memory checker (memory, handles, threads and frame
time over time) see sync_longsoak.py.

Build first: `cmake --preset headless-asan-us && cmake --build --preset headless-asan-us` (or hbsan.sh; --drawn:
aurora-asan-us, and headless-asan-us too for the online scenarios whose guests are headless).
Exit 0: PASS, no sanitizer report and every scenario of every round passed; 1: FAIL, findings or failed scenarios;
2: NOT DONE: can't start, or a round that was ended or whose scenarios didn't all run (skipped ones too).
"""
import argparse
import datetime
import glob
import json
import os
import re
import shutil
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import testpass  # noqa: E402

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
SCENARIOS = os.path.join(REPO, "tests", "port", "testpass")
TESTPASS = os.path.join(REPO, "tools", "port", "testpass.py")
SUFFIX = "-asan"

# a report's first line, and where it ends
REPORT_START = re.compile(r"(ERROR: AddressSanitizer|runtime error:|WARNING: AddressSanitizer|"
                          r"ERROR: LeakSanitizer|SUMMARY: UndefinedBehaviorSanitizer)")
FRAME = re.compile(r"^\s*#\d+ 0x[0-9a-fA-F]+ in (\S+)(?: (\S+))?")


# what the checked drawn build hasn't got: save states, all that is made of them (rewind, turn replays, Practice states), and
# the Start menu on the second screen, which runs in their sections (port/include/port/companion_section.h)
LEFT_OUT = re.compile(r"savestate|\b[Ss]ave states?\b|(Saved|Loaded) state|\bstate (save|load)\b|Practice states|"
                      r"\[rewind\]|^\s*rewind \d|TTYD_REWIND|turnreplay|[Tt]urn replay|[Ii]nstant replay|"
                      r"\[companion\] menu|TTYD_COMPANION_VIEW=menu", re.M)


def words(value):
    """every text of a row's value, a pair as KEY=VALUE, a pattern without its backslashes"""
    if isinstance(value, dict):
        for k, v in value.items():
            yield from words(v) if isinstance(v, (dict, list)) else [f"{k}={v}"]
    elif isinstance(value, list):
        for v in value:
            yield from words(v)
    elif isinstance(value, str):
        yield value.replace("\\", "")


def wants_left_out(s):
    """the row, or a player of it, asks for one of those: in its lines, its environment, its script (a file's too)"""
    for g in [s] + list((s.get("online") or {}).get("players") or []):
        texts = list(words({k: v for k, v in g.items() if k not in ("desc", "groups", "online", "log_must_not", "file_must_not")}))
        for path in (g.get("input"), g.get("input_pre")):
            if isinstance(path, str) and os.path.isfile(os.path.join(REPO, path)):
                texts.append(open(os.path.join(REPO, path), encoding="utf-8").read())
        if any(LEFT_OUT.search(t) for t in texts):
            return True
    return False


def scenarios(groups, names, drawn=False):
    """the headless scenarios, or the drawn ones (all of them, or those in groups / named)"""
    out = []
    for path in sorted(glob.glob(os.path.join(SCENARIOS, "*.json"))):
        name = os.path.splitext(os.path.basename(path))[0]
        try:
            s = json.load(open(path, encoding="utf-8"))
        except (OSError, ValueError):
            continue
        online = s.get("online") if isinstance(s.get("online"), dict) else None
        if online is not None:
            # every game headless (an online player's backend defaults to headless); never the real relay
            players = online.get("players") or []
            headless = bool(players) and all(
                p.get("backend", s.get("backend", "headless")) == "headless" for p in players)
            if online.get("link") == "real":
                continue
        else:
            headless = s.get("backend") == "headless"
        if headless == drawn or drawn and (wants_left_out(s) or s.get("build")):
            continue
        if names and name not in names:
            continue
        if groups and not set(groups) & set(s.get("groups", [])):
            continue
        out.append(name)
    return out


def clang_runtime():
    """clang's runtime folder (clang_rt.asan_dynamic-x86_64.dll on Windows), or None"""
    clang = shutil.which("clang") or (r"C:\Program Files\LLVM\bin\clang.exe" if os.name == "nt" else None)
    if not clang or not os.path.exists(clang):
        return None
    res = subprocess.run([clang, "-print-resource-dir"], capture_output=True, text=True).stdout.strip()
    for sub in ("lib/windows", "lib/darwin", "lib/linux"):
        d = os.path.join(res, *sub.split("/"))
        if os.path.isdir(d):
            return d
    return None


def place(lines):
    """where a report is: its kind and the first frame in Paper Cut's own code (not the runtime's)"""
    kind = REPORT_START.search(lines[0]).group(1)
    m = re.search(r"([\w./\\:-]+\.(?:c|cpp|h|hpp|inc)):(\d+)(?::\d+)?: runtime error: (.*)", lines[0])
    if m:  # UBSan: file:line: runtime error: what
        what = re.sub(r"0x[0-9a-fA-F]+|-?\d+", "N", m.group(3))
        return f"UBSan {os.path.basename(m.group(1))}:{m.group(2)}: {what}"
    what = lines[0].split(kind, 1)[1].strip()
    what = re.sub(r"0x[0-9a-fA-F]+", "", what).split(" on ")[0].split(" at pc")[0].strip(" :")
    for line in lines[1:]:
        f = FRAME.match(line)
        if f and not f.group(1).startswith(("__asan", "__sanitizer", "__interceptor", "_asan", "asan_")):
            src = re.match(r"(.*?\.(?:c|cc|cpp|h|hpp|inc))(?::(\d+))?", f.group(2) or "")
            loc = f"{os.path.basename(src.group(1))}:{src.group(2) or '?'}" if src else ""
            return f"ASan {what} in {f.group(1)} {loc}".strip()
    return f"ASan {what}"


def reports(text):
    """each sanitizer report in a log: its lines (the first, then up to 40 of its stack)"""
    lines = text.splitlines()
    out = []
    for i, line in enumerate(lines):
        if REPORT_START.search(line) and not line.startswith("SUMMARY"):
            block = [line]
            for nxt in lines[i + 1:i + 41]:
                if REPORT_START.search(nxt) and not nxt.startswith("SUMMARY"):
                    break
                block.append(nxt)
            out.append(block)
    return out


def scan(run_dir, findings):
    for log in glob.glob(os.path.join(run_dir, "**", "log.txt"), recursive=True):
        rel = os.path.relpath(os.path.dirname(log), run_dir).replace(os.sep, "/")
        text = open(log, encoding="utf-8", errors="replace").read()
        for block in reports(text):
            key = place(block)
            f = findings.setdefault(key, {"count": 0, "where": [], "first": block, "run": run_dir})
            f["count"] += 1
            if rel not in f["where"] and len(f["where"]) < 20:
                f["where"].append(rel)


def passed(run_dir):
    ok = bad = 0
    for res in glob.glob(os.path.join(run_dir, "**", "result.json"), recursive=True):
        try:
            if json.load(open(res)).get("ok"):
                ok += 1
            else:
                bad += 1
        except (OSError, ValueError):
            bad += 1
    return ok, bad


def write(out, findings):
    os.makedirs(out, exist_ok=True)
    order = sorted(findings.items(), key=lambda kv: -kv[1]["count"])
    with open(os.path.join(out, "findings.txt"), "w", encoding="utf-8", newline="\n") as f:
        if not order:
            f.write("No sanitizer reports.\n")
        for key, v in order:
            f.write(f"{key}\n  {v['count']} report(s); in: {', '.join(v['where'])}\n")
            f.write("".join(f"    {line}\n" for line in v["first"][:24]))
            f.write("\n")
    json.dump({k: v for k, v in order}, open(os.path.join(out, "findings.json"), "w", encoding="utf-8"), indent=1)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--hours", type=float, default=8.0, help="no round starts after this long (default 8)")
    ap.add_argument("--rounds", type=int, default=0, help="at most this many rounds (default: until --hours)")
    ap.add_argument("--versions", default="us", help="us,jp,eu (each needs its -asan build)")
    ap.add_argument("--groups", help="only scenarios in these groups (comma-separated)")
    ap.add_argument("--scenarios", help="only these scenarios (comma-separated)")
    ap.add_argument("--drawn", action="store_true", help="the drawn scenarios, on the drawn checked build")
    ap.add_argument("--jobs", type=int, help="games at once (default 4, --drawn 3)")
    ap.add_argument("--tree", default=REPO, help="the checkout whose -asan builds are run")
    ap.add_argument("--name", default="soak-" + datetime.datetime.now().strftime("%Y%m%d-%H%M"))
    ap.add_argument("--undrawn", action="store_true", help="every other round with TTYD_TEST_UNDRAWN=1 (a phone's)")
    ap.add_argument("--timeout-scale", type=float, default=3.0,
                    help="testpass's --timeout-scale (default 3: the checked build runs about 2-3x slower)")
    ap.add_argument("--last-round", type=float, default=60, help="minutes a round may go on past --hours (default 60)")
    ap.add_argument("--dry-run", action="store_true", help="say what would run, and stop")
    a = ap.parse_args()

    groups = [g for g in (a.groups or "").split(",") if g]
    names = [n for n in (a.scenarios or "").split(",") if n]
    kind = "aurora" if a.drawn else "headless"
    a.jobs = a.jobs or (3 if a.drawn else 4)
    picked = scenarios(groups, names, a.drawn)
    if not picked:
        print(f"asan_soak: NOT DONE: no {'drawn' if a.drawn else 'headless'} scenario selected")
        return 2
    versions = [v for v in a.versions.split(",") if v]
    missing = []
    for v in versions:
        exe = os.path.join(a.tree, f"build-pc-{v}-{kind}{SUFFIX}", f"ttyd-{v}" + (".exe" if os.name == "nt" else ""))
        if not os.path.exists(exe):
            missing.append(exe)
    runtime = clang_runtime()
    print(f"asan_soak: {len(picked)} scenarios x {', '.join(versions)}, rounds until {a.hours} h"
          + (f" (at most {a.rounds})" if a.rounds else "") + f"; clang runtime {runtime or 'not found'}")
    if a.dry_run:
        print(" ".join(picked))
        for m in missing:
            print(f"  (not built yet: {m})")
        return 0
    if missing:
        print(f"asan_soak: NOT DONE: build it first (cmake --preset {kind}-asan-<version>, or hbsan.sh):\n  " + "\n  ".join(missing))
        return 2

    env = dict(os.environ)
    env["TESTPASS_HEADLESS_SUFFIX"] = SUFFIX
    if a.drawn:
        env["TESTPASS_AURORA_SUFFIX"] = SUFFIX
    if runtime and os.name == "nt":
        env["PATH"] = runtime + os.pathsep + env.get("PATH", "")
    # ASan: stop at the first error (the scenario fails), no leak checks (the game never frees its arenas);
    # UBSan: report and go on, with the stack
    env.setdefault("ASAN_OPTIONS", "halt_on_error=1:detect_leaks=0:allocator_may_return_null=1:"
                                   "handle_abort=1:print_summary=1")
    env.setdefault("UBSAN_OPTIONS", "print_stacktrace=1:halt_on_error=0:report_error_type=1")

    out = os.path.join(REPO, "local-docs", "asan_soak", a.name)
    os.makedirs(out, exist_ok=True)
    findings = {}
    failed_rounds, not_done = 0, []
    expected = len(picked) * len(versions)
    deadline = time.time() + a.hours * 3600
    n = 0
    while time.time() < deadline and (not a.rounds or n < a.rounds):
        n += 1
        run = f"{a.name}-r{n:02d}"
        cmd = [sys.executable, TESTPASS, "run", *picked, "--run", run, *([] if a.drawn else ["--backend", "headless"]),
               "--versions", ",".join(versions), "--jobs", str(a.jobs), "--tree", a.tree,
               "--timeout-scale", str(a.timeout_scale)]
        undrawn = a.undrawn and n % 2 == 0
        if undrawn:
            cmd += ["--env", "TTYD_TEST_UNDRAWN=1"]
        began = time.time()
        print(f"asan_soak: round {n} ({run}{', undrawn frames' if undrawn else ''})", flush=True)
        run_dir = os.path.join(testpass.OUT_ROOT, run)
        p, ended, said = subprocess.Popen(cmd, env=env, cwd=REPO), False, time.time()
        while p.poll() is None:
            time.sleep(0.5)
            if time.time() - said >= 60:
                said = time.time()
                ok, bad = passed(run_dir)
                print(f"asan_soak: round {n}, {(said - began) / 60:.0f} min: {ok} passed, {bad} failed of {expected}; "
                      f"{max(0, deadline - said) / 3600:.1f} h until the last round", flush=True)
            if time.time() > deadline + a.last_round * 60:
                ended = True
                testpass.kill_pid(p.pid)  # (this round and the games it started)
                p.wait()
        scan(run_dir, findings)
        ok, bad = passed(run_dir)
        failed_rounds += bad > 0
        if ended or ok + bad < expected:
            not_done.append(f"round {n}: {ok + bad} of {expected} scenarios have a result"
                            + (", ended at the time limit" if ended else ""))
        with open(os.path.join(out, "rounds.txt"), "a", encoding="utf-8", newline="\n") as f:
            f.write(f"{run}: {ok} passed, {bad} failed, {int(time.time() - began) // 60} min"
                    f"{' (undrawn)' if undrawn else ''}; {len(findings)} sanitizer places so far\n")
        write(out, findings)
        print(f"asan_soak: round {n}: {ok} passed, {bad} failed; {len(findings)} sanitizer places so far", flush=True)
    verdict = "FAIL" if findings or failed_rounds else "NOT DONE" if not_done or not n else "PASS"
    for line in not_done:
        print("  " + line)
    print(f"asan_soak: {verdict}: {n} round(s), {failed_rounds} with failed scenarios, {len(findings)} sanitizer places; "
          f"findings in {out}")
    return {"PASS": 0, "FAIL": 1, "NOT DONE": 2}[verdict]


if __name__ == "__main__":
    sys.exit(main())
