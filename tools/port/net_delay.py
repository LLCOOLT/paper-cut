#!/usr/bin/env python3
"""Online co-op's input delay, from the games' delay logs ($TTYD_NET_DELAY_LOG=1; the online_netdelay_* scenarios).

  python tools/port/net_delay.py row --line far-ws      (plays a delayed two-player row, prints the online table: below)
  python tools/port/net_delay.py DIR [DIR ...]

Reads every log under each DIR (a test pass run's scenario folder holds both games'), matches each guest press to
the host's lines for the same controller frame, and prints the median (and range) of each step, in milliseconds:

  read->out     the guest's controller read until it went onto the wire (send cadence, a room's batching, the
                faults' delay when a test adds one)
  out->arrived  the network (and the relay) to the host
  arrived->applied  the host's queue: played as the seat's controller
  applied->state out  the host's game moving the character, and its word going out
  state out->in  the network back
  in->seen      the guest drawing it (the ghost's interpolation or buffer)
  total         press to seen, and in frames
  press->other's screen    a guest's press until its character moves on the host's screen

and, whatever was pressed:

  player N drawn late    how long after the other game's own moment player N is drawn here: the way there and the
                smoothing (each game's)
  seat N played back late    the same for a guest's own character in the host's game
  relay a min   each game's relay messages a minute of play
  odd looks     what TTYD_LOOK_CHECK=1 found (walking in place, sliding, stuttering), how often

The games run on one computer, so every line's time is the same clock (QueryPerformanceCounter / CLOCK_MONOTONIC).
With --mode local (phase 2: the guest moves its own character) the guest logs "seen" from its own simulation.

The one way to measure how online play feels, so that every number is taken alike:

  python tools/port/net_delay.py row --line clean|good|good-udp|far|far-ws|stall|stall-ws [...]    play it, print the table
  python tools/port/net_delay.py compare BEFORE.json AFTER.json [...]                        them side by side

  python tools/port/net_delay.py turns --line far --parts NPC [row's options]                 off, on, off, on: the way to
                                                                                            say what a part changes

  --tree DIR       whose headless US build plays (this checkout's); it must have the recorder ($TTYD_FEEL_LOG)
  --game DIR       another worktree's game, played and kept from --tree's folder ($TESTPASS_HEADLESS_SUFFIX: a copy's name)
  --on A,B  --off  parts of 0.7.1's online work switched on (or off) in both games: NET, NPC, HOLD, MARIO, ... (none: today's way)
  --who luigi|partner|mario   whom the guest plays (luigi: Brothers mode's, who walks and jumps)
  --minutes M      of play, 5.5: the table calls less than 5 "not proven"; 1.5 is enough to see whether something works
  --map M[,DOOR]   the room (gor_01,s_bero); --story N; --host-script FILE, --guest-script FILE: input lines instead of
                   the walking about (docs/TESTING.md)
  --host-fps N  --guest-fps N   a game slower than 60 frames a second
  --plant KIND:S   pop, correction or hold: the guest's recorder is given one every S seconds (is each found?)
  --look           both games also log each pop, correction and throw-back as it happens ("look: FEEL:")
  --name NAME      the run's folder and file: feel/NAME.json (the line's name)
  --detail         every character apart (each enemy: frames walked, frames still, its pops)

  One at a time, on a quiet PC: a busy one stands still itself, which the table says ("that device itself stood still").
  UNUSABLE is said of a run whose round trip was more than half above the line's own, whose processor load was over 50%, or
  where a game made under 97% of its frames or stood still a second or more in all. Its numbers count for nothing.
  The line's clock begins with each game's connection. Exit as net_feel.py: 0 every line passed, 1 not, 2 not proven, 3 it
  didn't play."""
import argparse
import ctypes
import glob
import json
import os
import re
import shutil
import statistics
import subprocess
import sys
import threading
import time

GUEST = re.compile(r"netdelay: guest (?:press )?pad (\d+) (read|out|state in|seen) (\d+)(?:: (\d+) ms, (\d+) frames)?")
HOST = re.compile(r"netdelay: host pad (\d+) from player (\d+) (arrived|applied|state out) (\d+)(?: as frame \d+ \(queued (\d+)\))?")


LATE = re.compile(r"netdelay: (player|seat) (\d) (drawn|played back) (-?\d+) ms late")
RELAY = re.compile(r"net: relay messages: (\d+) in all over (\d+) frames, ([0-9.]+) a minute of play")
BAD = re.compile(r"look: BAD:(\S+) (\S+)")


def read(dirs, late, relay, bad):
    g, h, queued = {}, {}, []
    for d in dirs:
        for path in glob.glob(os.path.join(d, "**", "*"), recursive=True):
            if not os.path.isfile(path) or os.path.getsize(path) > 200 << 20:
                continue
            try:
                text = open(path, encoding="utf-8", errors="replace").read()
            except OSError:
                continue
            if "netdelay:" not in text:
                continue
            who = "host" if re.search(r"status: host", text) else "guest"
            for m in LATE.finditer(text):
                late.setdefault(f"{who}: {m.group(1)} {m.group(2)}", []).append(int(m.group(4)))
            for m in list(RELAY.finditer(text))[-1:]:
                relay.setdefault(who, []).append(float(m.group(3)))
            for m in BAD.finditer(text):
                k = f"{who}: {m.group(1)} {m.group(2)}"
                bad[k] = bad.get(k, 0) + 1
            key = os.path.dirname(path)
            for m in GUEST.finditer(text):
                e = g.setdefault((key, int(m.group(1))), {})
                e[m.group(2)] = int(m.group(3))
                if m.group(2) == "seen":
                    e["frames"] = int(m.group(5))
            for m in HOST.finditer(text):
                e = h.setdefault((int(m.group(1)),), {})
                e[m.group(3)] = int(m.group(4))
                if m.group(5) is not None:
                    queued.append(int(m.group(5)))
    return g, h, queued


def stat(xs):
    if not xs:
        return "-"
    return f"{statistics.median(xs):7.1f}  ({min(xs)}..{max(xs)}, n={len(xs)})"


# ---- the row ----

HERE = os.path.dirname(os.path.abspath(__file__))
# the relay's line, the direct way's (None: the row stays on the relay), net_feel.py's column
ROW_LINES = {"clean": ("", None, "good"), "good": ("line:good", None, "good"), "good-udp": ("line:good", "line:good", "good"),
             "far": ("line:far", "line:far", "far"), "far-ws": ("line:far", None, "far-ws"),
             "stall": ("line:stall", "line:stall", "stall"), "stall-ws": ("line:stall", None, "stall-ws")}


def host_script(frames):
    """the host walks about, stands, and opens its Start menu every 15 s or so (its game takes the guest's character)"""
    out, n, k = ["wait 900"], 900, 0
    ways = [(-127, 60), (127, -60), (127, 60), (-127, -60), (-100, 0), (100, 0)]
    while n < frames:
        x, y = ways[k % len(ways)]
        out += [f"stick {x} {y} {40 + 7 * (k % 4)}", f"wait {50 + 13 * (k % 3)}"]
        n += 90 + 7 * (k % 4) + 13 * (k % 3)
        x, y = -x, -y
        out += [f"stick {x} {y} {40 + 7 * (k % 4)}", "wait 40"]
        n += 80 + 7 * (k % 4)
        k += 1
        if k % 4 == 0:
            out += ["press start", "wait 100", "press b", "wait 60"]
            n += 170
    return out


def guest_script(frames, jumps):
    """the guest walks from standing again and again, turns, and jumps"""
    out, n, k = ["wait 900"], 900, 0
    while n < frames:
        s = 1 if k % 2 == 0 else -1
        d = 24 + 6 * (k // 2 % 5)
        out += [f"stick {127 * s} 0 {d}", "wait 33"]
        n += d + 33
        if jumps and k % 3 == 2:
            out += ["press a", "wait 55"]
            n += 60
        if k % 7 == 6:
            out += ["stick 0 100 20", "stick 0 -100 20", "wait 30"]
            n += 70
        k += 1
    return out


class Programs:
    """which programs use the processor, in seconds by name; this row's own (this one and all it started) apart. Windows
    only; a program that comes and goes between two looks isn't seen: "unseen" is what the whole load has over the sum"""

    class Entry(ctypes.Structure):
        _fields_ = [("size", ctypes.c_uint32), ("usage", ctypes.c_uint32), ("pid", ctypes.c_uint32),
                    ("heap", ctypes.c_size_t), ("module", ctypes.c_uint32), ("threads", ctypes.c_uint32),
                    ("parent", ctypes.c_uint32), ("prio", ctypes.c_int32), ("flags", ctypes.c_uint32),
                    ("name", ctypes.c_wchar * 260)]

    def __init__(self):
        self.last, self.mine, self.used = {}, {os.getpid()}, {}
        self.own = 0.0
        self.k = ctypes.windll.kernel32 if os.name == "nt" else None
        if self.k:
            self.k.CreateToolhelp32Snapshot.restype = ctypes.c_void_p
            self.k.OpenProcess.restype = ctypes.c_void_p

    def look(self, count):
        if not self.k:
            return
        snap = ctypes.c_void_p(self.k.CreateToolhelp32Snapshot(2, 0))
        e = self.Entry()
        e.size = ctypes.sizeof(e)
        got = []
        ok = self.k.Process32FirstW(snap, ctypes.byref(e))
        while ok:
            got.append((e.pid, e.parent, e.name))
            ok = self.k.Process32NextW(snap, ctypes.byref(e))
        self.k.CloseHandle(snap)
        now = {}
        for pid, parent, name in got:
            if parent in self.mine:
                self.mine.add(pid)
            h = self.k.OpenProcess(0x1000, False, pid)  # (only what it used, nothing of what it does)
            if not h or pid == 0:
                continue
            h = ctypes.c_void_p(h)
            t = [ctypes.c_uint64() for _ in range(4)]
            if self.k.GetProcessTimes(h, *(ctypes.byref(x) for x in t)):
                key, cpu = (pid, t[0].value), (t[2].value + t[3].value) / 1e7
                now[key] = cpu
                d = cpu - self.last.get(key, 0.0 if self.last else cpu)
                if count and d > 0:
                    if pid in self.mine:
                        self.own += d
                    else:
                        name = name.lower().removesuffix(".exe")
                        self.used[name] = self.used.get(name, 0.0) + d
            self.k.CloseHandle(h)
        self.last = now


# a row counts for nothing beyond these (set 2026-12-23, before the owner's numbers were taken)
MAX_LOAD, MAX_FROZEN_MS, MIN_FRAMES, MAX_RTT = 50, 1000, 97.0, 1.5


class Load(threading.Thread):
    """how busy the whole computer is while a row plays (percent of every core, once a second): a number taken on a busy
    one is worth less"""

    def __init__(self, logs):
        super().__init__(daemon=True)
        self.seen, self.over = [], threading.Event()
        self.programs, self.secs = Programs(), 0.0
        self.logs, self.began = logs, None  # (from when these are there: a row may wait long for its turn)

    @staticmethod
    def times():
        """(idle, all), or None where it can't be had"""
        if os.name == "nt":
            t = [ctypes.c_uint64() for _ in range(3)]
            if not ctypes.windll.kernel32.GetSystemTimes(*(ctypes.byref(x) for x in t)):
                return None
            return t[0].value, t[1].value + t[2].value  # (the kernel's has the idle in it)
        try:
            with open("/proc/stat", encoding="ascii") as f:
                n = [int(x) for x in f.readline().split()[1:9]]
            return n[3] + n[4], sum(n)
        except (OSError, ValueError, IndexError):
            return None

    def run(self):
        while not all(os.path.exists(p) for p in self.logs):
            if self.over.wait(1.0):
                return
        self.began = time.strftime("%Y-%m-%d %H:%M")
        was = self.times()
        self.programs.look(False)
        start = looked = time.monotonic()
        while was and not self.over.wait(1.0):
            if time.monotonic() - looked >= 5:
                self.programs.look(True)
                looked = time.monotonic()
                self.secs = looked - start
            now = self.times()
            if now and now[1] > was[1]:
                self.seen.append(100.0 * (1 - (now[0] - was[0]) / (now[1] - was[1])))
                was = now

    def end(self):
        self.over.set()
        self.join(3)
        s = sorted(self.seen)
        if not s:
            return None
        mean = sum(s) / len(s)
        d = {"mean": round(mean), "p95": round(s[int(0.95 * (len(s) - 1))])}
        d["minutes"] = [round(sum(m) / len(m)) for m in (self.seen[i:i + 60] for i in range(0, len(self.seen), 60))]
        if self.secs > 0:
            cores = {k: v / self.secs for k, v in self.programs.used.items()}
            own = self.programs.own / self.secs
            d["cores"] = os.cpu_count()
            d["own"] = round(own, 1)
            d["others"] = {k: round(v, 1) for k, v in sorted(cores.items(), key=lambda x: -x[1])[:8] if v >= 0.05}
            d["unseen"] = round(max(mean / 100 * os.cpu_count() - own - sum(cores.values()), 0), 1)
        return d


def frames_of(log, recording):
    """(percent of 60 frames a second a game made while it recorded, ms it stood still in all), None where not known"""
    try:
        with open(log, encoding="utf-8", errors="replace") as f:
            n = [int(x) for x in re.findall(r"^\[sync\] f(\d+) ", f.read(), re.M)]
        t = still = 0
        with open(recording, encoding="utf-8", errors="replace") as f:
            for w in map(str.split, f):
                if w and w[0] == "E":
                    t = int(w[1])
                elif w and w[0] == "I":
                    still += int(w[3])
        return (round(min(100.0, 100.0 * n[-1] / (t * 0.06)), 1) if n and t else None), still
    except (OSError, ValueError, IndexError):
        return None, None


def by_minute(files):
    """{measure: a value a minute}: what climbs through a session doesn't show in one number for all of it"""
    import net_feel as nf  # (beside this file)
    a, b = (nf.Side(p) for p in files)
    out = {}
    for s, o, who in ((a, b, b.me), (b, a, a.me)):
        offsets, n = nf.line_up(s, o), int(s.t // 60000) + 1

        def minute(rows, m):
            return [x for x in rows if m * 60000 < x["t"] <= (m + 1) * 60000]

        def late(rows, m):
            return nf.pct(nf.lateness(minute(rows, m), s, who, offsets)[0]) if minute(rows, m) else None

        sees = f"player {s.me} seeing player {who}"
        out[f"{sees}: drawn late, ms"] = [late(s.drawn, m) for m in range(n)]
        if s.room:
            out[f"{sees}: its enemies late, ms"] = [late(s.room, m) for m in range(n)]
        out[f"{sees}: round trip, ms"] = [
            max((x["rtt"] for x in minute(s.links, m) if x["who"] == who and x["rtt_n"]), default=None) for m in range(n)]
    return out


CLIMB = 1.25  # the last two whole minutes over the first two: it climbs


def climbs(d):
    """the lateness of a player's character that grows through a run: [(what, first ms, last ms)], None: too short to say"""
    whole = int(((d.get("row") or {}).get("minutes") or 0))
    if whole < 5:
        return None
    out = []
    for k, v in (d.get("minutes") or {}).items():
        a, b = [x for x in v[:2] if x is not None], [x for x in v[whole - 2:whole] if x is not None]
        if k.endswith("drawn late, ms") and a and b and sum(b) / len(b) > CLIMB * sum(a) / len(a):
            out.append((k, round(sum(a) / len(a)), round(sum(b) / len(b))))
    return out


def unusable(d):
    """why a run counts for nothing: [] it counts"""
    why, busy = [], d.get("load")
    rtts = [s["line"]["rtt"] for s in d["sides"] if s["line"].get("rtt") is not None]
    own = LINE_RTT.get(d["sides"][0]["column"], 0)
    if (d.get("row") or {}).get("line") != "clean" and rtts and own and max(rtts) > own * MAX_RTT:
        why.append(f"round trip {max(rtts)} ms on a line of {own}")
    if busy and busy["mean"] > MAX_LOAD:
        why.append(f"processor load {busy['mean']}%, over {MAX_LOAD}%")
    for role, (share, still) in (d.get("frames") or {}).items():
        want = (d.get("row") or {}).get(role + "_fps") or 60
        if share is None:
            why.append(f"the {role}'s frames aren't known")
        elif share < MIN_FRAMES * want / 60:
            why.append(f"the {role} made {share}% of its frames, under {MIN_FRAMES * want / 60:.0f}%")
        if still is not None and still >= MAX_FROZEN_MS:
            why.append(f"the {role}'s game stood still {still / 1000:.1f} s in all: play it again; if it comes back only "
                       "with a part on, that is a finding")
    return why


def row_scenario(a, name):
    relay, udp, _ = ROW_LINES[a.line]
    frames = int(a.minutes * 3600) + 900
    env = {"TTYD_MAP": a.map, "TTYD_STORY": str(a.story), "TTYD_PARTY": "1", "TTYD_EXIT_FRAMES": frames + 600,
           "TTYD_AUTO_TEXT": 1, "TTYD_GOD": 1, "TTYD_ONL_SEE": 1}
    if a.who == "luigi":
        env["TTYD_SET_brothers_mode"] = 1
    if a.look:
        env["TTYD_LOOK_CHECK"] = 3
    for part, on in [(p, 1) for p in a.on.split(",") if p] + [(p, 0) for p in a.off.split(",") if p]:
        env["TTYD_ONL_" + part.strip().upper()] = on
    if udp:
        env["TTYD_SYNC_DIRECT"] = "force"
        env["TTYD_SYNC_UDP_FAULTS"] = f"{udp},seed:{a.seed}"

    def script(path, made):
        return open(path, encoding="utf-8").read().splitlines() if path else made

    guest_env = {"TTYD_SYNC_PACE": a.guest_fps} if a.guest_fps else {}
    host_env = {"TTYD_SYNC_PICK": 1, **({"TTYD_SYNC_PACE": a.host_fps} if a.host_fps else {})}
    if a.plant:
        guest_env["TTYD_FEEL_PLANT"] = a.plant
    if a.who == "mario":
        guest_env["TTYD_SYNC_SEAT_ASK_AT"] = "700:1"
        host_env["TTYD_SYNC_SEAT_YES"] = 1
    return {"name": name, "desc": f"how online play feels on the line {a.line} (tools/port/net_delay.py row)",
            "groups": ["online_feel"], "versions": ["us"], "backend": "headless", "env": env,
            "online": {"pace": 60, "link": "relay", "relay_args": ["--net", relay, "--seed", str(a.seed)],
                       "check": {"progress": False},
                       "players": [
                           {"role": "host", "env": host_env, "input": script(a.host_script, host_script(frames)),
                            "log_must": ["feel: recording"]},
                           {"role": "guest", "env": guest_env, "input": script(a.guest_script, guest_script(frames, a.who != "partner")),
                            "log_must": ["feel: recording"]}]},
            "timeout": int(a.minutes * 60 * 2.5) + 240}


def disc(tree):
    """a worktree has no disc of its own: the main checkout's then"""
    if glob.glob(os.path.join(tree, "orig", "G8ME01", "*.iso")):
        return []
    r = subprocess.run(["git", "-C", tree, "rev-parse", "--path-format=absolute", "--git-common-dir"], capture_output=True,
                       text=True)
    d = os.path.join(os.path.dirname(r.stdout.strip()), "orig", "G8ME01")
    return ["--iso-dir", d] if glob.glob(os.path.join(d, "*.iso")) else []


def row(argv):
    ap = argparse.ArgumentParser(prog="net_delay.py row", description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--line", choices=list(ROW_LINES), required=True)
    ap.add_argument("--tree", default=os.path.dirname(os.path.dirname(HERE)))
    ap.add_argument("--game")
    ap.add_argument("--on", default="")
    ap.add_argument("--off", default="")
    ap.add_argument("--who", choices=("luigi", "partner", "mario"), default="luigi")
    ap.add_argument("--minutes", type=float, default=5.5)
    ap.add_argument("--map", default="gor_01,s_bero")
    ap.add_argument("--story", type=int, default=21)
    ap.add_argument("--host-script")
    ap.add_argument("--guest-script")
    ap.add_argument("--host-fps", type=int, default=0)
    ap.add_argument("--guest-fps", type=int, default=0)
    ap.add_argument("--seed", type=int, default=7)
    ap.add_argument("--plant", default="")
    ap.add_argument("--look", action="store_true")
    ap.add_argument("--detail", action="store_true")
    ap.add_argument("--name")
    a = ap.parse_args(argv)
    tree = os.path.abspath(a.tree)
    out = os.path.join(tree, "local-docs", "feel")
    name = a.name or a.line
    if not re.fullmatch(r"[A-Za-z0-9_.-]+", name):
        ap.error("--name: letters, digits, _ . -")
    rows = os.path.join(out, "rows", name)
    os.makedirs(rows, exist_ok=True)
    s = row_scenario(a, "feel_" + name)
    with open(os.path.join(rows, "feel_" + name + ".json"), "w", encoding="utf-8", newline="\n") as f:
        json.dump(s, f, indent=1)
    env = dict(os.environ, TESTPASS_EXTRA_SCENARIOS=rows)
    print(f"{name}: about {a.minutes + 1:.0f} minutes on the line {a.line}", flush=True)
    d = os.path.join(tree, "local-docs", "testpass", "feel_" + name, "feel_" + name, "us")
    logs = [os.path.join(d, role, "log.txt") for role in ("host", "guest")]
    for p in logs:
        if os.path.exists(p):
            os.remove(p)  # (an earlier run's of that name)
    load = Load(logs)
    load.start()
    r = subprocess.run([sys.executable, os.path.join(tree, "tools", "port", "testpass.py"), "run", "feel_" + name, "--run",
                        "feel_" + name, "--versions", "us", "--keep-user", "--tree",
                        os.path.abspath(a.game or tree)] + disc(tree), cwd=tree, env=env, capture_output=True,
                       text=True, encoding="utf-8", errors="replace")
    busy = load.end()
    try:
        with open(os.path.join(d, "result.json"), encoding="utf-8") as f:
            res = json.load(f)
        if not res.get("ok"):
            print("the row itself:", res.get("why"))
    except (OSError, ValueError):
        print((r.stdout + r.stderr)[-2000:])
    files = []
    for role in ("host", "guest"):
        got = sorted(glob.glob(os.path.join(d, role, "user", "online_recordings", "*.txt")), key=os.path.getsize)
        if not got:
            print(f"no recording of the {role}'s: does that build have the recorder? (its log: {os.path.join(d, role, 'log.txt')})")
            return 3
        files.append(shutil.copyfile(got[-1], os.path.join(rows, role + ".txt")))
    js = os.path.join(out, name + ".json")
    code = subprocess.run([sys.executable, os.path.join(HERE, "net_feel.py"), *files, "--line", ROW_LINES[a.line][2], "--json",
                           js] + (["--detail"] if a.detail else [])).returncode
    print("this computer's processor load meanwhile: " + (f"{busy['mean']}% (95 of 100 seconds under {busy['p95']}%)" if busy
                                                          else "not known"))
    if code != 3:
        with open(js, encoding="utf-8") as f:
            got = json.load(f)
        got["frames"] = {role: frames_of(logs[i], files[i]) for i, role in enumerate(("host", "guest"))}
        got["minutes"] = by_minute(files)
        got.update(load=busy, began=load.began or "?", row={k: v for k, v in vars(a).items() if k not in ("tree", "game")})
        with open(js, "w", encoding="utf-8", newline="\n") as f:
            json.dump(got, f, indent=1)
        print("played " + conditions(got))
    return code


LINE_RTT = {"good": 40, "far": 150, "far-ws": 150, "stall": 150, "stall-ws": 150}


def conditions(d):
    """what a run was played under: its measured round trip, the processor's load, and "busy PC" where that spoils it"""
    rtts = [s["line"]["rtt"] for s in d["sides"] if s["line"].get("rtt") is not None]
    busy, rtt = d.get("load"), max(rtts) if rtts else None
    line = (d.get("row") or {}).get("line", "")
    own = 0 if line == "clean" else LINE_RTT.get(d["sides"][0]["column"], 0)
    why = unusable(d)
    mark = "\n    UNUSABLE: " + "; ".join(why) if why else ""
    more = "".join(f", {role} {share if share is not None else '?'}% of its frames, still {still if still is not None else '?'} ms"
                   for role, (share, still) in (d.get("frames") or {}).items())
    if busy and "own" in busy:
        more += (f"\n    processor, in cores of {busy['cores']}: this row {busy['own']}; others " +
                 (", ".join(f"{k} {v}" for k, v in busy["others"].items()) or "none") +
                 f"; unseen (short programs) {busy['unseen']}")
    if d.get("minutes"):
        more += "\n    minute by minute" + "".join(
            f"\n      {k:46}" + "".join(f"{x if x is not None else '-':>6}" for x in v) for k, v in d["minutes"].items())
        up = climbs(d)
        more += "\n    " + ("lateness over time: under 5 minutes, not said" if up is None else "lateness doesn't climb" if not up else
                            "".join(f"CLIMBS: {k.split(':')[0]}, {a} ms in minutes 1-2, {b} ms in the last two; " for k, a, b in up))
        if busy and busy.get("minutes"):
            more += f"\n      {'processor load, %':46}" + "".join(f"{x:>6}" for x in busy["minutes"])
    return (f"{d.get('began', '?')}, round trip {rtt if rtt is not None else '?'} ms (the line's own {own}), "
            f"processor load {str(busy['mean']) + '%' if busy else 'not known'}{more}{mark}")


def cell(r):
    return "-" if r is None or r["value"] == "nothing recorded" else f"{r['value']} {r['verdict']}"


def compare(argv):
    if len(argv) < 2:
        sys.exit("net_delay.py compare BEFORE.json AFTER.json [...]")
    runs = []
    for p in argv:
        with open(p, encoding="utf-8") as f:
            runs.append(json.load(f))
    names = [os.path.splitext(os.path.basename(p))[0] for p in argv]
    marks = [conditions(d) for d in runs]
    for n, m in zip(names, marks):
        print(f"{n}: {m}")
    if len({"UNUSABLE" in m for m in marks}) > 1:
        print("NOT COMPARABLE: some of these count and some don't")
    tables = [{(f"player {s['player']} seeing player {s['sees']}", r["measure"]): r for s in d["sides"] for r in s["rows"]}
              for d in runs]
    keys = list(dict.fromkeys(k for t in tables for k in t))
    head = None
    for k in keys:
        if k[0] != head:
            head = k[0]
            print(f"{head:38}" + "".join(f"{n[-22:]:>24}" for n in names))
        got = [t.get(k) for t in tables]
        limit = next(x["limit"] for x in got if x)
        print(f"  {k[1]:36}" + "".join(f"{cell(x):>24}" for x in got) +
              f"   (limit {limit})")
    return 0


def turns(argv):
    """row, without the parts and with them, twice in turns: what else the computer does meanwhile falls on both"""
    ap = argparse.ArgumentParser(prog="net_delay.py turns", add_help=False)
    ap.add_argument("--parts", required=True)
    ap.add_argument("--name", default="turns")
    ap.add_argument("--tree", default=os.path.dirname(os.path.dirname(HERE)))
    a, rest = ap.parse_known_args(argv)
    got = []
    for i, way in enumerate(("off", "on", "off", "on")):
        name = f"{a.name}_{way}{i // 2 + 1}"
        js = os.path.join(os.path.abspath(a.tree), "local-docs", "feel", name + ".json")
        if os.path.exists(js):
            os.remove(js)  # (an earlier time's: never taken for this one's)
        row(rest + ["--tree", a.tree, "--" + way, a.parts, "--name", name])
        if not os.path.exists(js):
            print(f"{name} didn't play: no comparison")
            return 3
        got.append(js)
    print()
    return compare(got)


def main():
    if sys.argv[1:2] == ["row"]:
        return row(sys.argv[2:])
    if sys.argv[1:2] == ["turns"]:
        return turns(sys.argv[2:])
    if sys.argv[1:2] == ["compare"]:
        return compare(sys.argv[2:])
    dirs = [a for a in sys.argv[1:] if not a.startswith("-")]
    if not dirs:
        sys.exit(__doc__)
    late, relay, bad = {}, {}, {}
    g, h, queued = read(dirs, late, relay, bad)
    steps = {k: [] for k in ("read->out", "out->arrived", "arrived->applied", "applied->state out",
                             "state out->in", "in->seen", "total", "frames", "press->other's screen")}
    for (_, f), e in sorted(g.items()):
        if "read" not in e or "seen" not in e:
            continue
        he = h.get((f,), {})
        steps["total"].append(e["seen"] - e["read"])
        steps["frames"].append(e.get("frames", 0))
        if "out" in e:
            steps["read->out"].append(e["out"] - e["read"])
        if "out" in e and "arrived" in he:
            steps["out->arrived"].append(he["arrived"] - e["out"])
        if "arrived" in he and "applied" in he:
            steps["arrived->applied"].append(he["applied"] - he["arrived"])
        if "state out" in he:
            steps["press->other's screen"].append(he["state out"] - e["read"])
        if "applied" in he and "state out" in he:
            steps["applied->state out"].append(he["state out"] - he["applied"])
        if "state out" in he and "state in" in e:
            steps["state out->in"].append(e["state in"] - he["state out"])
        if "state in" in e:
            steps["in->seen"].append(e["seen"] - e["state in"])
    for k, xs in steps.items():
        print(f"{k:20} {stat(xs)}")
    if queued:
        print(f"{'host queue depth':20} {stat(queued)}")
    for k in sorted(late):
        print(f"{k + ' late':20} {stat(late[k])}")
    for k in sorted(relay):
        print(f"{'relay a min, ' + k:20} {', '.join('%.0f' % x for x in relay[k])}")
    print(f"{'odd looks':20} {', '.join('%s x%d' % x for x in sorted(bad.items())) or 'none'}")
    return 0 if steps["total"] or late else 1


if __name__ == "__main__":
    sys.exit(main())
