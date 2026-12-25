#!/usr/bin/env python3
"""Hours of play (docs/TESTING.md, "Hours of play"): one long session of headless games, alone and online, measured
while they run.

  sync_longsoak.py [--tree DIR] [--game-hours 4] [--players 2] [--alone] [--minutes 120] [--out DIR]

--alone adds a game played by itself beside the online ones; --players 0 plays only that one, --players 1 only a host
waiting in its room. The online games (2 to 4) play together through a room on the local stand-in relay
(sync_test_relay.py), never the players' relay: every other service points at nothing on this computer. Each game walks
about, changes rooms (hei_03 and hei_02, through their doors), opens and closes the Start menu, the host and the one
alone meet the rooms' enemies, the one alone saves, and the guests leave the room and join it again on a schedule, all
under mild network faults ($TTYD_NET_FAULTS: drops, duplicates, reordering, delays; the relay's quiet drops too with
--relay-faults). sync_soak.py plays many short rounds; this plays one session for hours of game time.

Every --every seconds each game's private memory, open handles, threads and processor time per frame are taken (the
time a frame costs, however busy the computer is), and from its "[sync] status:" lines whether it's linked, what it sent
and got, resends, gaps, reconnects and unacknowledged messages. Results: <out>/samples.jsonl, <out>/summary.json and
the games' logs. Fails (exit 1) on:

  - memory, handles, threads or time per frame that grow steadily (game_runs.growth: the warm-up left out, eight parts
    compared by their medians, so noise, one step, a sawtooth or a warm-up that levels off are no failure)
  - a crash, a panic, a hang (still running at the time limit), a game that ended with a fault
  - the message rate growing past 1.5x, a game linked less than 80% of the time (the guests' own planned absences
    aside), or unacked messages that keep growing
Exit 2: NOT DONE: no build, or too few samples to judge the growth (a session too short)."""

from __future__ import annotations

import argparse
import json
import os
import random
import re
import shutil
import subprocess
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import game_runs  # noqa: E402
import testpass  # noqa: E402

CODE = "2TST-RXYM"
STATUS = re.compile(r"status: (\w+) seq (-?\d+) map (\S+) .*?peer (linked|not linked) .*?\| me (\d) with (\S+) \| "
                     r"sent (\d+) got (\d+) resent (\d+) dupes (\d+) gaps (\d+) reconnects (\d+) unacked (\d+)")
ERRORS = {"crash": "*** crash", "hang": "*** stall", "panic": "OSPanic", "asan": "AddressSanitizer", "drift": "DRIFT", "wire": "WIRE:",
          "bad": "bad message", "refused": "refused:", "too big": "message too big", "fuzz": "fuzz:"}
FAULTS = "drop:1,dup:1,reorder:1,delay:0-25"
# the games' own test exits (port/src/aurora/story_test_aurora.c, port/src/common/input_pc.c)
EXIT_CODES = {6: " (a test step failed: a battle the auto battler couldn't end, \"[story] STUCK\" in its log, or a "
                 "scripted step that couldn't run)"}


def script(role: str, frames: int, rng: random.Random, rejoin_every: int) -> str:
    """a role's input: walking, rooms, menus, (the host) battles, (the guests) leaving and coming back"""
    out, t, room, next_leave = [], 0, "hei_03", rejoin_every + rng.randrange(rejoin_every // 2 + 1)
    if role == "alone":
        next_leave = 3600
    out.append("wait 600")
    t += 600
    while t < frames - 1200 and len(out) < 2600:  # (a press is two steps: under the 4095 a script holds)
        r = rng.random()
        if role == "alone" and t >= next_leave:
            out += ["save", "wait 60"]
            t += 75
            next_leave = t + 36000
        elif role.startswith("guest") and rejoin_every and t >= next_leave:
            away = rng.choice([300, 900, 1800])
            out += ["online leave", "wait %d" % away, "online join %s" % CODE, "wait 600"]
            t += away + 600
            next_leave = t + rejoin_every + rng.randrange(rejoin_every // 2 + 1)
        elif r < 0.45:
            n = rng.choice([30, 60, 120, 240])
            out.append("stick %d %d %d" % (rng.choice([-127, -90, 0, 90, 127]), rng.choice([-127, -90, 0, 90, 127]), n))
            t += n
        elif r < 0.58:
            out += ["press start", "wait 40", "press right", "wait 30", "press b", "wait 30", "press b", "wait 30"]
            t += 130
        elif r < 0.72:
            # through a door: hei_03's west to hei_02, hei_02's east back
            out += ["goto %s" % ("w_bero" if room == "hei_03" else "e_bero"),
                    "stick %d 0 90" % (-127 if room == "hei_03" else 127), "wait 300"]
            room = "hei_02" if room == "hei_03" else "hei_03"
            t += 390
        elif r < 0.78:
            # (a while in the room: its enemies come for Mario, a field battle; a script's battle or fight
            # ends the game when the room has no enemy left, so none here)
            n = rng.choice([300, 600, 900])
            out += ["stick %d 0 %d" % (rng.choice([-127, 127]), n // 3), "wait %d" % (n - n // 3)]
            t += n
        elif r < 0.82:
            out += ["press a", "wait 60", "press b", "wait 30"]
            t += 90
        else:
            n = rng.choice([60, 200, 600])
            out.append("wait %d" % n)
            t += n
    if t < frames - 1200:
        # (the steps a script holds used up short of the run (2 game-hours: about 55% of it): from the top
        # again, $TTYD_EXIT_FRAMES then ends it. A last long wait stood every game still for the rest, and the
        # last quarter's message rate measured idle games: seed 101 "grew" from 77 to 188 a status)
        return "\n".join(out) + "\nloop\n"
    out.append("wait %d" % max(60, frames - t))
    return "\n".join(out) + "\nend\n"


def last_status(path: Path, at: int) -> tuple[list[dict], int]:
    """the status lines after byte `at` of a log, parsed; where it ends"""
    try:
        with open(path, "rb") as f:
            f.seek(at)
            data = f.read()
    except OSError:
        return [], at
    keep = data.rfind(b"\n") + 1
    out = []
    for line in data[:keep].decode("utf-8", errors="replace").splitlines():
        m = STATUS.search(line)
        if m:
            out.append({"role": m.group(1), "seq": int(m.group(2)), "map": m.group(3),
                        "linked": m.group(4) == "linked", "with": m.group(6), "sent": int(m.group(7)),
                        "got": int(m.group(8)), "resent": int(m.group(9)), "gaps": int(m.group(11)),
                        "reconnects": int(m.group(12)), "unacked": int(m.group(13))})
    return out, at + keep


def judge(role: str, samples: list[dict], frames: int) -> tuple[dict, list[str], bool]:
    """a game's measures over its session: (a line each, what grew, whether there was enough to judge)"""
    seen, grew, enough = {}, [], True
    # (the time a frame took, between two samples)
    cost = []
    for a, b in zip(samples, samples[1:]):
        if b.get("frame") and a.get("frame") and b["frame"] - a["frame"] >= 300 and "cpu_s" in a and "cpu_s" in b:
            cost.append((b["frame"] / 216000.0, 1000.0 * (b["cpu_s"] - a["cpu_s"]) / (b["frame"] - a["frame"])))
    for name, limit in game_runs.LIMITS.items():
        points = cost if name == "ms_a_frame" else [
            (s["frame"] / 216000.0, s[name]) for s in samples if s.get("frame") and name in s]
        bad, line = game_runs.growth(points, limit)
        seen[name] = line
        if bad:
            grew.append("%s: %s grows steadily: %s" % (role, name, line))
        enough = enough and bad is not None
    return seen, grew, enough


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--tree", default=game_runs.REPO, help="the checkout whose headless US build is played")
    ap.add_argument("--exe", help="another build than --tree's")
    ap.add_argument("--iso")
    ap.add_argument("--out", default=os.path.join(game_runs.REPO, "local-docs", "soak"))
    ap.add_argument("--players", type=int, default=2, choices=[0, 1, 2, 3, 4], help="online, together (0: none)")
    ap.add_argument("--alone", action="store_true", help="a game played by itself too")
    ap.add_argument("--game-hours", type=float, default=1.0)
    ap.add_argument("--rejoin-minutes", type=float, default=12, help="a guest leaves and comes back about this often "
                                                                       "(game minutes; 0 never)")
    ap.add_argument("--faults", default=FAULTS, help="$TTYD_NET_FAULTS for every online game ('' none)")
    ap.add_argument("--relay-faults", action="store_true", help="the relay's quiet drops too, now and then")
    ap.add_argument("--every", type=float, default=5.0, help="seconds between samples")
    ap.add_argument("--seed", type=int, default=int(time.time()) & 0xFFFFFF)
    ap.add_argument("--port", type=int, default=0, help="the local relay's (default: a free one)")
    ap.add_argument("--minutes", type=float, default=0, help="time limit (default: the game time + 20 minutes)")
    a = ap.parse_args()
    exe = Path(a.exe or game_runs.exe_of(a.tree)).resolve()
    found = game_runs.disc("us", a.iso)
    roles = (["alone"] if a.alone or not a.players else []) + ["host", "guest", "guest2", "guest3"][:a.players]
    if not exe.is_file() or not found or not os.path.isfile(found):
        print("long soak: NOT DONE: no build (%s) or no disc image (%s)" % (exe, found))
        return 2
    iso = Path(found).resolve()
    port = a.port or testpass.next_ports()[1]
    out = Path(a.out).resolve()
    out.mkdir(parents=True, exist_ok=True)
    print("long soak: waiting for %d game slots" % len(roles), flush=True)
    with game_runs.Slots(len(roles)):
        return session(a, exe, iso, out, port, roles)


def session(a, exe: Path, iso: Path, out: Path, port: int, roles: list[str]) -> int:
    frames = int(a.game_hours * 3600 * 60)
    wall = a.minutes * 60 if a.minutes else a.game_hours * 3600 + 1200
    rejoin = int(a.rejoin_minutes * 3600) if a.rejoin_minutes else 0
    online = [r for r in roles if r != "alone"]
    run = exe.with_name("%s-longsoak-%d%s" % (exe.stem, port, exe.suffix))
    procs, logs, relay = {}, {}, None
    status, samples, at = {r: [] for r in roles}, {r: [] for r in roles}, {r: 0 for r in roles}
    start = time.time()
    try:
        run.write_bytes(exe.read_bytes())
        if online:
            relay_args = [sys.executable, str(HERE / "sync_test_relay.py"), str(port), "--log", str(out / "relay.txt"),
                          "--seconds", str(int(wall) + 120)]
            if a.relay_faults:
                relay_args += ["--quiet"] + ["%s:%d:3" % (
                    r if r in ("host", "guest") else "peer%d" % (online.index(r) - 2), 600 + 900 * i)
                    for i, r in enumerate(online)]
            relay = subprocess.Popen(relay_args)
            time.sleep(1.0)
            if relay.poll() is not None:
                print("long soak: NOT DONE: the local relay didn't start (exit %s)" % relay.returncode)
                return 2
        for i, role in enumerate(roles):
            user = out / role
            shutil.rmtree(user, ignore_errors=True)
            user.mkdir(parents=True)
            (user / "settings.txt").write_text(
                "skip_intro=1\nfullscreen=0\ndiscord_status=0\nsettings_hint_shown=1\nupdate_check=0\npaper_notes=0\n",
                encoding="utf-8")
            (user / "input.txt").write_text(script(role, frames, random.Random(a.seed + i), rejoin), encoding="utf-8")
            env = game_runs.game_env(str(exe), str(user))
            env.update({"TTYD_PAD2": "1", "TTYD_MAP": "hei_03", "TTYD_STORY": "11", "TTYD_EXIT_FRAMES": str(frames),
                        "TTYD_WARP_LIMIT": "100000", "TTYD_INPUT": str(user / "input.txt"), "TTYD_AUTO_BATTLE": "1",
                        "TTYD_GOD": "1", "TTYD_AUTO_TEXT": "1"})
            if role == "alone":
                subprocess.run([sys.executable, str(HERE / "save_card.py"),
                                str(user / "USA" / "Card A" / "01-G8ME-mariost_save_file.gci"),
                                "06_petalburg,id=00000000f0220002,char=mario"], check=True)
            else:
                env.update({"TTYD_ONLINE_MODE": "sync", "TTYD_SYNC_LOG": "600",
                            "TTYD_SYNC_NAME": "Soak %s" % role.capitalize(),
                            "TTYD_SYNC_TEST_RELAY": "127.0.0.1:%d" % port})
                env["TTYD_SYNC_HOST_ROOM" if role == "host" else "TTYD_SYNC_JOIN_ROOM"] = CODE
                if role == "host":
                    env["TTYD_SYNC_PICK"] = "-1"
                if a.faults:
                    env["TTYD_NET_FAULTS"] = a.faults
                    env["TTYD_NET_FAULTS_SEED"] = str(a.seed + i)
            logs[role] = open(user / "log.txt", "w", encoding="utf-8", errors="replace")
            procs[role] = subprocess.Popen([str(run), str(iso)], env=env, stdout=logs[role], stderr=subprocess.STDOUT,
                                           stdin=subprocess.DEVNULL, cwd=str(run.parent))
            time.sleep(0.5)
        start = time.time()
        said = 0.0
        print("long soak: %s, %.2f game hours (%d frames), seed %d, faults %s, at most %.0f minutes" % (
            ", ".join(roles), a.game_hours, frames, a.seed, a.faults or "none", wall / 60), flush=True)

        def on() -> bool:
            # (the online session ends with its host; the game alone at its own end)
            return any(procs[r].poll() is None for r in ("alone", "host") if r in procs)

        with open(out / "samples.jsonl", "w", encoding="utf-8") as f:
            while on() and time.time() - start < wall:
                time.sleep(a.every)
                now = time.time() - start
                for role, p in procs.items():
                    if p.poll() is not None:
                        continue
                    s = {"t": round(now, 1), "role": role, **game_runs.measure(p.pid)}
                    log = out / role / "log.txt"
                    with open(log, "rb") as g:  # (the newest frame number is near the end)
                        g.seek(max(0, log.stat().st_size - 65536))
                        s["frame"] = game_runs.last_frame(g.read().decode("utf-8", errors="replace"))
                    s["log_kb"] = log.stat().st_size // 1024
                    if role != "alone":
                        new, at[role] = last_status(log, at[role])
                        status[role] += new
                        if status[role]:
                            s.update({k: status[role][-1][k] for k in ("sent", "got", "resent", "gaps", "reconnects",
                                                                       "unacked", "linked", "map")})
                    samples[role].append(s)
                    f.write(json.dumps(s) + "\n")
                f.flush()
                if now - said >= 30 or not on():
                    said = now
                    print("[%.1f of %.0f min] " % (now / 60, wall / 60) + "; ".join(
                        "%s %.0f%%, %.0f MB, %d handles, %d threads" % (
                            r, 100.0 * ((v[-1]["frame"] or 0) if v else 0) / frames, v[-1].get("private_mb", 0),
                            v[-1].get("handles", 0), v[-1].get("threads", 0)) for r, v in samples.items() if v),
                        flush=True)
    finally:
        over = time.time() - start >= wall
        timed_out = [r for r, p in procs.items() if p.poll() is None and over and r in ("alone", "host")]
        # (the games the soak stops itself, the host's game over: their kill's exit code 1 is no failure of theirs)
        stopped = [r for r, p in procs.items() if p.poll() is None and r not in timed_out]
        for p in procs.values():
            game_runs.stop(p)
        for f in logs.values():
            f.close()
        if relay is not None:
            relay.kill()
            relay.wait()
        try:
            run.unlink()
        except OSError:
            pass
    summary, problems = {"seed": a.seed, "players": a.players, "alone": "alone" in roles, "frames": frames,
                         "wall_s": round(time.time() - start), "games": {}}, []
    enough = True
    for role in roles:
        text = (out / role / "log.txt").read_text(encoding="utf-8", errors="replace")
        errs = {k: text.count(v) for k, v in ERRORS.items() if v in text}
        g = {"samples": len(samples[role]), "errors": errs, "exit": procs[role].returncode}
        g["measures"], grew, ok = judge(role, samples[role], frames)
        problems += grew
        enough = enough and ok
        faults = [k for k in ("crash", "hang", "panic", "asan") if k in errs]
        if faults:
            problems.append("%s: %s (in its log)" % (role, ", ".join(faults)))
        elif procs[role].returncode not in (0, None) and role not in timed_out and role not in stopped:
            problems.append("%s: ended with exit code %s%s" % (role, procs[role].returncode,
                                                                EXIT_CODES.get(procs[role].returncode, "")))
        if role in stopped:
            g["stopped"] = "by the soak, the host's game over"
        if role in timed_out:
            problems.append("%s: still running at the time limit, %d of %d frames in (a hang, or --minutes is too "
                            "short)" % (role, game_runs.last_frame(text) or 0, frames))
        if role != "alone":
            new, _ = last_status(out / role / "log.txt", at[role])
            problems += online_problems(role, status[role] + new, errs, g, a.players > 1)
        summary["games"][role] = g
    verdict = "FAIL" if problems else "PASS" if enough else "NOT DONE"
    summary.update(problems=problems, verdict=verdict)
    (out / "summary.json").write_text(json.dumps(summary, indent=1), encoding="utf-8")
    for role, g in summary["games"].items():
        print("  %s: exit %s, %d samples%s" % (role, g["exit"], g["samples"], ", errors %s" % g["errors"] if g["errors"]
                                                else ""))
        for name, line in g["measures"].items():
            print("    %-11s %s" % (name, line))
        if role != "alone":
            print("    online      " + ", ".join("%s %s" % (k, g[k]) for k in (
                "statuses", "linked_share", "rate_first", "rate_last", "unacked_max", "reconnects") if k in g))
    for p in problems:
        print("  " + p)
    print("long soak: %s%s; details in %s" % (verdict, "" if enough else " (too few samples to judge the growth)",
                                               out / "summary.json"))
    return {"PASS": 0, "FAIL": 1, "NOT DONE": 2}[verdict]


def online_problems(role: str, st: list[dict], errs: dict, g: dict, together: bool) -> list[str]:
    """what an online game's status lines show"""
    problems = []
    g["statuses"] = len(st)
    if not st:
        return ["%s: no [sync] status line: it never was online" % role]
    q = max(1, len(st) // 4)

    # messages sent per status line (600 frames) in the first and the last quarter
    # (counts reset with a new session, a guest's rejoin: the status after it counts from 0. Measured only
    # from the quarter's last reset, a guest's quarter was the few statuses after its last rejoin, a
    # burst or a lull: seed 202's guest "grew" from 38 to 92 with 87 and 85 a status in all)
    def rate(part):
        steps = [b["sent"] - a["sent"] if b["sent"] >= a["sent"] else b["sent"] for a, b in zip(part, part[1:])]
        return sum(steps) / len(steps) if steps else 0.0

    g["rate_first"] = round(rate(st[:q]), 1)
    g["rate_last"] = round(rate(st[-q:]), 1)
    g["linked_share"] = round(sum(1 for s in st if s["linked"]) / len(st), 3)
    g["unacked_max"] = max(s["unacked"] for s in st)
    g["unacked_last_quarter_min"] = min(s["unacked"] for s in st[-q:])
    g["reconnects"] = st[-1]["reconnects"]
    if g["rate_last"] > 1.5 * g["rate_first"] + 20:
        problems.append("%s: messages a status grew from %.0f to %.0f" % (role, g["rate_first"], g["rate_last"]))
    # (a guest away by plan is not linked a while: 80% is the bar)
    if together and g["linked_share"] < 0.8:
        problems.append("%s: linked only %.0f%% of the time" % (role, 100 * g["linked_share"]))
    if g["unacked_last_quarter_min"] > 64:
        problems.append("%s: never fewer than %d unacknowledged in the last quarter" % (
            role, g["unacked_last_quarter_min"]))
    if errs.get("drift"):
        problems.append("%s: %d DRIFT lines" % (role, errs["drift"]))
    return problems


if __name__ == "__main__":
    sys.exit(main())
