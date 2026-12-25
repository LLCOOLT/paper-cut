#!/usr/bin/env python3
"""What the long checks before a release share (settings_fuzz.py, sync_longsoak.py, save_folder.py): starting a test
game in a shared slot with nothing of this computer's in it, following its log, ending it by its own process id,
measuring it while it runs, and telling steady growth from noise.

  game_runs.py --selftest      the growth judge against made-up runs (no game)
"""
import ctypes
import os
import re
import statistics
import subprocess
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import testpass  # noqa: E402

REPO = testpass.REPO
REGION = {"us": ("G8ME", "USA"), "jp": ("G8MJ", "JAP"), "eu": ("G8MP", "EUR")}
FAIL_PATTERNS = [
    (re.compile(r"\*\*\* crash"), "crash"),
    (re.compile(r"\*\*\* stall"), "hang (watchdog)"),
    (re.compile(r"OSPanic"), "panic"),
    (re.compile(r"AddressSanitizer|runtime error:"), "sanitizer report"),
    (re.compile(r"Assertion failed|assertion .* failed|\bassert\b.*fail", re.I), "assert"),
    (re.compile(r"\[input\] FAIL"), "input script didn't get there"),
    (re.compile(r"\[story\] STUCK"), "story stuck"),
    (re.compile(r"settings: no room"), "settings table full"),
]
EXIT_NAMES = {2: "script error", 3: "warp not reached", 4: "crash or watchdog", 5: "input FAIL", 6: "stuck",
              7: "game over"}
FRAME = re.compile(r"\[input\] frame (\d+):")


def is_aurora(exe):
    return "aurora" in os.path.basename(os.path.dirname(os.path.abspath(exe))).lower()


def exe_of(tree, version="us", backend="headless"):
    return os.path.join(tree, f"build-pc-{version}-{backend}", f"ttyd-{version}" + (".exe" if os.name == "nt" else ""))


def disc(version="us", iso=None):
    """the disc image: the one named, else the checkout's own, else the main checkout's beside this one"""
    if iso:
        return os.path.abspath(iso)
    for root in (REPO, os.path.join(os.path.dirname(REPO), "ttyd-port")):
        got = testpass.disc_of(root, version, None)
        if got and os.path.isfile(got):
            return got
    return None


def game_env(exe, user, cache=None, watchdog=60):
    """a test game's environment: none of the caller's TTYD_ switches, no real controller, no live service, no STUN
    server on the internet, nothing on the screen"""
    env = {k: v for k, v in os.environ.items() if not k.startswith("TTYD_")}
    env.update(TTYD_FAST="1", TTYD_USER_DIR=user, TTYD_CACHE_DIR=cache or os.path.join(user, "_cache"),
               TTYD_SHOT_DIR=os.path.join(user, "_shots"), TTYD_NO_LAUNCHER="1", TTYD_WATCHDOG=str(watchdog),
               TTYD_WINDOW_POS="-5000,-5000", SDL_WINDOW_ACTIVATE_WHEN_SHOWN="0", TTYD_WARP_LIMIT="900",
               TTYD_SYNC_STUN="none", TTYD_SYNC_DIRECT="off", **testpass.NO_HOST_PADS, **testpass.NO_LIVE_SERVICES)
    if is_aurora(exe):
        env.update(TTYD_OFFSCREEN="1", TTYD_WARMUP="1")
    return env


class Slots:
    """`with Slots(n):` n of the shared game slots held (none without a slot script)"""
    def __init__(self, n=1):
        self.n = n

    def __enter__(self):
        self.held = testpass.hold_slots(self.n)

    def __exit__(self, *_):
        testpass.release_slots(self.held)


def stop(p):
    """the game and what it started, by its process id"""
    if p.poll() is None:
        testpass.kill_pid(p.pid)
        try:
            p.wait(timeout=30)
        except subprocess.TimeoutExpired:
            pass


def run_game(exe, iso, env, log, timeout, on_text=None, held=False):
    """one game to its end: (exit code or None when the time limit ended it, its log's text, its seconds).
    The limit counts from the game's start, not the wait for a slot. on_text(text so far) is called as the log grows"""
    if not held:
        with Slots():
            return run_game(exe, iso, env, log, timeout, on_text, True)
    os.makedirs(os.path.dirname(log), exist_ok=True)
    began, size = time.time(), -1
    with open(log, "wb") as out:
        p = subprocess.Popen([os.path.abspath(exe), os.path.abspath(iso)], env=env, cwd=os.path.dirname(log),
                             stdout=out, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL)
        try:
            while p.poll() is None and time.time() - began < timeout:
                time.sleep(0.05 if on_text else 0.2)
                if on_text and os.path.getsize(log) != size:
                    size = os.path.getsize(log)
                    on_text(read_text(log))
            code = p.poll()
        finally:
            stop(p)
    return code, read_text(log), time.time() - began


def read_text(path):
    with open(path, encoding="utf-8", errors="replace") as f:
        return f.read()


def problems_of(code, text):
    """what went wrong in a run, by its exit code and its log"""
    out = []
    if code is None:
        out.append("hang (time limit)")
    elif code != 0:
        out.append(f"exit {code} ({EXIT_NAMES.get(code, 'failed')})")
    for rx, what in FAIL_PATTERNS:
        m = rx.search(text)
        if m:
            line = text[text.rfind("\n", 0, m.start()) + 1:(text.find("\n", m.end()) + 1 or len(text) + 1) - 1]
            out.append(f"{what}: {line.strip()[:200]}")
    return out


# --- measuring a running game ---

class _Mem(ctypes.Structure):
    _fields_ = [("cb", ctypes.c_ulong), ("faults", ctypes.c_ulong)] + [
        (n, ctypes.c_size_t) for n in ("peak_ws", "ws", "q1", "q2", "q3", "q4", "pagefile", "peak_pagefile", "private")]


def _windows():
    k = ctypes.WinDLL("kernel32", use_last_error=True)
    h, u32, p = ctypes.c_void_p, ctypes.c_uint32, ctypes.c_void_p
    k.OpenProcess.restype, k.OpenProcess.argtypes = h, [u32, ctypes.c_int, u32]
    k.GetCurrentProcess.restype = h
    for name, args in (("CloseHandle", [h]), ("GetProcessHandleCount", [h, p]), ("GetProcessTimes", [h, p, p, p, p]),
                       ("PssCaptureSnapshot", [h, u32, u32, p]), ("PssQuerySnapshot", [h, u32, p, u32]),
                       ("PssFreeSnapshot", [h, h]), ("K32GetProcessMemoryInfo", [h, p, u32])):
        getattr(k, name).argtypes = args
    return k


def measure(pid):
    """{private_mb, handles, threads, cpu_s} of one process, asked of that process alone; {} when it is gone.
    (Linux: resident memory for private_mb, open files for handles)"""
    if os.name != "nt":
        try:
            st = open(f"/proc/{pid}/status").read()
            f = open(f"/proc/{pid}/stat").read().rsplit(")", 1)[1].split()
            return {"private_mb": int(re.search(r"VmRSS:\s+(\d+)", st).group(1)) / 1024,
                    "handles": len(os.listdir(f"/proc/{pid}/fd")), "threads": int(f[17]),
                    "cpu_s": (int(f[11]) + int(f[12])) / os.sysconf("SC_CLK_TCK")}
        except (OSError, AttributeError, IndexError):
            return {}
    k = _windows()
    h = k.OpenProcess(0x0400 | 0x0010, False, pid)  # (query information, read memory)
    if not h:
        return {}
    out = {}
    try:
        m = _Mem()
        m.cb = ctypes.sizeof(_Mem)
        if k.K32GetProcessMemoryInfo(h, ctypes.byref(m), m.cb):
            out["private_mb"] = m.private / 1048576
        n = ctypes.c_uint32()
        if k.GetProcessHandleCount(h, ctypes.byref(n)):
            out["handles"] = n.value
        t = [ctypes.c_ulonglong() for _ in range(4)]
        if k.GetProcessTimes(h, *(ctypes.byref(x) for x in t)):
            out["cpu_s"] = (t[2].value + t[3].value) / 1e7
        snap = ctypes.c_void_p()
        if k.PssCaptureSnapshot(h, 0x80, 0, ctypes.byref(snap)) == 0:  # PSS_CAPTURE_THREADS: this process's alone
            info = (ctypes.c_uint32 * 2)()
            if k.PssQuerySnapshot(snap, 5, info, 8) == 0:  # PSS_QUERY_THREAD_INFORMATION
                out["threads"] = info[0]
            k.PssFreeSnapshot(k.GetCurrentProcess(), snap)
    finally:
        k.CloseHandle(h)
    return out


def last_frame(text):
    """the newest frame number a log names (None: none yet)"""
    m = None
    for m in FRAME.finditer(text):
        pass
    return int(m.group(1)) if m else None


# --- steady growth ---

# per measure: (the least growth over the judged part that counts, the least as a share of its start,
# the least a game-hour)
LIMITS = {"private_mb": (8.0, 0.02, 2.0), "handles": (24, 0.05, 12), "threads": (4, 0.05, 2),
          "ms_a_frame": (0.15, 0.25, 0.0)}
MIN_SAMPLES = 24


def growth(points, limit):
    """a measure's samples [(game hours, value)]: (steady growth or None, a line saying what was seen).
    The first fifth is left out (rooms, sounds and pictures loaded for the first time). The rest in eight parts, the
    median of each: noise and single steps go. It grows steadily when the later parts nearly always lie above the
    earlier ones, the second half still climbs, and the climb is over the limits. One step up, a warm-up that levels
    off and a sawtooth are none"""
    pts = points[len(points) // 5:]
    if len(pts) < MIN_SAMPLES:
        return None, f"only {len(pts)} samples after the warm-up, {MIN_SAMPLES} are needed: not judged"
    parts = [pts[len(pts) * i // 8:len(pts) * (i + 1) // 8] for i in range(8)]
    mid = [statistics.median(v for _, v in p) for p in parts]
    at = [statistics.median(t for t, _ in p) for p in parts]
    pairs = [(i, j) for i in range(8) for j in range(i + 1, 8)]
    slope = statistics.median((mid[j] - mid[i]) / max(at[j] - at[i], 1e-9) for i, j in pairs)
    rising = sum(mid[j] > mid[i] for i, j in pairs) / len(pairs)
    hours = at[-1] - at[0]
    total = slope * hours
    late = statistics.median((mid[j] - mid[i]) / max(at[j] - at[i], 1e-9) for i, j in pairs if i >= 4)
    steps = [mid[i + 1] - mid[i] for i in range(7)]
    one_step = max(steps) > 0.6 * max(mid[-1] - mid[0], 1e-9)
    least, share, hourly = limit
    grows = (total > max(least, share * abs(mid[0])) and slope > hourly and rising >= 0.85
             and late > 0.35 * slope and not one_step)
    line = f"{mid[0]:.4g} -> {mid[-1]:.4g} over {hours:.2f} game hours ({slope:+.3g} an hour)"
    return grows, line


def selftest():
    import random
    bad = []

    def case(name, want, f, n=200, limit="private_mb"):
        for seed in range(20):
            rng = random.Random(seed)
            got, line = growth([(i / n * 4, f(i / n * 4, rng)) for i in range(n)], LIMITS[limit])
            if got is not want:
                bad.append(f"{name} (seed {seed}): {got}, not {want}: {line}")
                break

    case("flat with noise", False, lambda t, r: 400 + r.gauss(0, 15))
    case("a warm-up that levels off", False, lambda t, r: 400 + 200 * (1 - 2.718 ** (-3 * t)) + r.gauss(0, 3))
    case("one step up", False, lambda t, r: 400 + (120 if t > 2 else 0) + r.gauss(0, 3))
    case("a sawtooth", False, lambda t, r: 400 + 80 * (t * 3 % 1) + r.gauss(0, 3))
    case("a room's memory now and then", False, lambda t, r: 400 + (150 if r.random() < 0.3 else 0))
    case("falling", False, lambda t, r: 600 - 30 * t + r.gauss(0, 3))
    case("a leak", True, lambda t, r: 400 + 15 * t + r.gauss(0, 3))
    case("a leak under a sawtooth", True, lambda t, r: 400 + 40 * t + 40 * (t * 5 % 1) + r.gauss(0, 5))
    case("a leak in steps", True, lambda t, r: 400 + 10 * int(t * 5))
    case("steady handles", False, lambda t, r: 300 + r.randrange(20), limit="handles")
    case("leaking handles", True, lambda t, r: 300 + 60 * t + r.randrange(10), limit="handles")
    case("steady threads", False, lambda t, r: 30 + r.randrange(3), limit="threads")
    case("leaking threads", True, lambda t, r: 30 + int(5 * t), limit="threads")
    case("noisy frame time", False, lambda t, r: 1 + abs(r.gauss(0, 0.3)), limit="ms_a_frame")
    case("frames getting slower", True, lambda t, r: 1 + 0.25 * t + abs(r.gauss(0, 0.1)), limit="ms_a_frame")
    case("too few samples", None, lambda t, r: 400 + 50 * t, n=20)
    here = measure(os.getpid())
    if any(here.get(k, 0) <= 0 for k in ("private_mb", "handles", "threads", "cpu_s")):
        bad.append(f"this process could not be measured: {here}")
    print("\n".join(bad) if bad else f"game_runs: the growth judge is right on 16 kinds of run; measuring works: {here}")
    return 1 if bad else 0


if __name__ == "__main__":
    if sys.argv[1:] == ["--selftest"]:
        sys.exit(selftest())
    print(__doc__)
    sys.exit(2)
