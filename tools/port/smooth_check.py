#!/usr/bin/env python3
"""Smoothness on the real clock, from a run's $TTYD_SMOOTH_LOG lines (smooth_log_aurora.c).

Each line is one frame shown: when it was handed to the screen, when it was due, its place in its game frame, and
the camera's eye and Mario's position it drew. On a screen of R Hz with vsync every frame shown is one refresh, so in
a steady pan or walk every frame must move the same step; and each must reach the screen on its own refresh.

    python tools/port/smooth_check.py <log> [--rate 144] [--json] [--max-step-cv 0.15] [--max-late-share 0.02]

Numbers (over the frames that move: a step over --moving units):
  step_cv     the spread of the frame-to-frame steps (std / mean, over a sliding window of 12 frames shown, the
              walk's or pan's own speed changes left out), camera eye and Mario apart
  step_worst  the largest single step against its window's mean (2.0: a frame moved twice as far as its neighbours;
              0.0: a frame that didn't move at all)
  still       frames that moved nothing between two that moved (a frame shown twice)
  back        frames that moved backwards in a forward motion
  t_grid      frames whose due time is off the display's even grid (more than 0.6 ms from it): a frame whose place
              isn't one of the screen's refreshes
  pace_ms     the frames' hand-over intervals: mean, std, min, max; late: the share handed over more than 2 ms
              after they were due (a refresh missed with vsync)
Exits 1 when a limit is passed (--max-step-cv, --max-worst, --max-late-share, --max-off-grid).
"""
import argparse
import json
import math
import re
import statistics
import sys

LINE = re.compile(r"^\[smooth\] r (\d+) k (\d) t ([\d.]+) ns (\d+) due (-?\d+) pres (-?\d+)(?: slack (-?\d+))? cam (\S+) (\S+) (\S+) "
                  r"at (\S+) (\S+) (\S+) mario (\S+) (\S+) (\S+)")


OBJ = re.compile(r"^\[smooth\] obj (\S+) (\S+) (\S+) uv (\S+) (\S+)")


def read(path):
    rows = []
    with open(path, encoding="utf-8", errors="replace") as f:
        for ln in f:
            o = OBJ.match(ln.strip())
            if o and rows:
                g = list(map(float, o.groups()))
                rows[-1]["obj"] = tuple(g[0:3])
                rows[-1]["uv"] = (g[3], g[4], 0.0)
                continue
            m = LINE.match(ln.strip())
            if m:
                g = m.groups()
                rows.append({"r": int(g[0]), "k": int(g[1]), "t": float(g[2]), "ns": int(g[3]), "due": int(g[4]),
                             "pres": int(g[5]), "slack": int(g[6]) if g[6] is not None else None,
                             "cam": tuple(map(float, g[7:10])), "at": tuple(map(float, g[10:13])),
                             "mario": tuple(map(float, g[13:16]))})
    return rows


def steps(rows, key):
    out = []
    for a, b in zip(rows, rows[1:]):
        out.append(tuple(y - x for x, y in zip(a[key], b[key])))
    return out


def norm(v):
    return math.sqrt(sum(c * c for c in v))


def analyse_motion(rows, key, moving, win=12, jump=0):
    st = steps(rows, key)
    mags = [norm(s) for s in st]
    cvs, worst, worst_dev, still, back = [], 1.0, 0.0, 0, 0
    worst_at = None
    for i in range(len(st)):
        lo, hi = max(0, i - win // 2), min(len(st), i + win // 2)
        w = mags[lo:hi]
        mean = sum(w) / len(w)
        if mean < moving:
            continue
        # the window's own motion: its direction (a sum of steps) and its spread
        d = [sum(s[c] for s in st[lo:hi]) for c in range(3)]
        dn = norm(d) or 1.0
        proj = sum(st[i][c] * d[c] for c in range(3)) / dn
        # (a frame still between two that move; not beside a jump: a window put back off screen, then waiting a
        # game frame before it slides, is the game's own pause)
        med = statistics.median([m for m in w if m >= moving] or [moving])  # (the window's moving steps)
        top = min(4 * max(med, moving), jump * moving) if jump else 4 * max(med, moving)
        if (mags[i] < moving * 0.1 and 0 < i < len(st) - 1 and moving <= mags[i - 1] <= top
                and moving <= mags[i + 1] <= top):
            still += 1
        if proj < -moving * 0.5:
            back += 1
        if i % (win // 2) == 0 and hi - lo >= win // 2:
            sd = statistics.pstdev(w)
            cvs.append(sd / mean)
        ratio = mags[i] / mean
        if abs(ratio - 1.0) > worst_dev:
            worst_dev, worst, worst_at = abs(ratio - 1.0), ratio, rows[i + 1]["r"]
    return {"frames_moving": sum(1 for m in mags if m >= moving), "step_cv": round(max(cvs), 3) if cvs else None,
            "step_cv_mean": round(sum(cvs) / len(cvs), 3) if cvs else None, "step_worst": round(worst, 2),
            "step_worst_at": worst_at, "still": still, "back": back}


def analyse_pace(rows, rate):
    period = 1e9 / rate
    iv = [(b["ns"] - a["ns"]) / 1e6 for a, b in zip(rows, rows[1:])]
    base = rows[0]["due"]
    off = 0
    for r in rows:
        ph = ((r["due"] - base) % period)
        ph = min(ph, period - ph)
        if ph > 0.6e6:
            off += 1
    # hand-over against due (the two clocks' offset: the median difference)
    lag = sorted(r["ns"] - r["due"] for r in rows)
    med = lag[len(lag) // 2]
    late = sum(1 for r in rows if r["ns"] - r["due"] - med > 2e6)
    by_t = {}
    for r in rows:
        if r["slack"] is not None:
            by_t.setdefault(f"{r['k']}:{r['t']:.4f}", []).append(r["slack"] / 1000.0)
    slack = {k: {"n": len(v), "median_ms": round(statistics.median(v), 2),
                 "late_share": round(sum(1 for x in v if x < 0) / len(v), 3)} for k, v in sorted(by_t.items())}
    allslack = [x for v in by_t.values() for x in v]
    return {"slack": slack, "slack_late_share": round(sum(1 for x in allslack if x < 0) / len(allslack), 4)
            if allslack else None,
            "pace_ms": {"mean": round(statistics.mean(iv), 3), "std": round(statistics.pstdev(iv), 3),
                        "min": round(min(iv), 3), "max": round(max(iv), 3)},
            "late_share": round(late / len(rows), 4), "off_grid": off, "off_grid_share": round(off / len(rows), 4),
            "present_us_max": max(r["pres"] for r in rows), "frames": len(rows),
            "kinds": {k: sum(1 for r in rows if r["k"] == k) for k in (0, 1, 2)}}


def content(r):
    """the game time a frame shown draws: its game frame, plus t for an in-between frame (the game's own frame is the
    state its snapshot holds: smooth_log_aurora.c)"""
    return r["r"] + (r["t"] if r["k"] else 0.0)


def vsync_sim(rows, rate, gpu_ms=1.0, phases=8):
    """What a vsync (FIFO) screen of rate Hz shows: each frame, ready gpu_ms after its hand-over, takes the first
    refresh after that and after the frame before it's; each refresh shows the last frame taken. Over the refreshes,
    the game time shown advances 60/rate a refresh when smooth: "judder" is the share of refreshes whose step is off
    that by more than a quarter (a frame shown twice, or one skipped ahead), averaged over phases of the refresh grid
    against the hand-overs (which the log can't know)."""
    period = 1e9 / rate
    ideal = 60.0 / rate
    out = []
    t0 = rows[0]["ns"]
    for ph in range(phases):
        phase = period * ph / phases
        last_v = None
        shown = []  # (refresh index, content)
        for r in rows:
            ready = r["ns"] - t0 + gpu_ms * 1e6
            v = math.ceil((ready - phase) / period)
            if last_v is not None and v <= last_v:
                v = last_v + 1
            shown.append((v, content(r)))
            last_v = v
        # each refresh from the first to the last: the content of the last frame taken at or before it
        steps, i, cur = [], 0, None
        for v in range(shown[0][0], shown[-1][0] + 1):
            while i < len(shown) and shown[i][0] <= v:
                cur = shown[i][1]
                i += 1
            steps.append(cur)
        d = [b - a for a, b in zip(steps, steps[1:])]
        bad = sum(1 for x in d if abs(x - ideal) > ideal * 0.25)
        out.append(bad / max(1, len(d)))
    return {"judder_share": round(sum(out) / len(out), 4), "judder_worst_phase": round(max(out), 4)}


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("log")
    ap.add_argument("--rate", type=float, default=144)
    ap.add_argument("--moving", type=float, default=0.05, help="a step that moves (game units)")
    ap.add_argument("--json", action="store_true")
    ap.add_argument("--max-step-cv", type=float)
    ap.add_argument("--max-worst", type=float, help="largest |step / window mean - 1|")
    ap.add_argument("--max-late-share", type=float)
    ap.add_argument("--max-off-grid", type=float, help="share of frames off the display's grid")
    ap.add_argument("--min-moving", type=int, default=0)
    ap.add_argument("--max-judder", type=float, help="share of a vsync screen's refreshes stepping unevenly")
    ap.add_argument("--max-judder-due", type=float, help="the same with every frame handed over at its due time")
    ap.add_argument("--max-part-still", type=int, help="map part / menu: frames that repeat the one before mid-motion")
    ap.add_argument("--max-part-back", type=int, help="map part / menu: steps back (a loop's wrap is one)")
    ap.add_argument("--min-part-moving", type=int, default=0, help="map part / menu: frames it moves in")
    a = ap.parse_args()
    rows = read(a.log)
    if len(rows) < 10:
        print(f"smooth_check: {len(rows)} [smooth] lines in {a.log}")
        return 1
    # $TTYD_SMOOTH_MAPOBJ / $TTYD_SMOOTH_MENU: a map part's point and texture scroll, or the pause menu's places;
    # what moves is told from its own steps (a fifth of its median step), a loop's wrap is one step back
    objrows = [r for r in rows if "obj" in r]
    extra = {}
    if len(objrows) >= 10:
        for name, key in (("map_part", "obj"), ("map_uv", "uv")):
            mags = sorted(m for m in (norm(s) for s in steps(objrows, key)) if m > 1e-7)
            if len(mags) >= 10:
                extra[name] = analyse_motion(objrows, key, mags[len(mags) // 2] * 0.2, jump=25)
    res = {"pace": analyse_pace(rows, a.rate), "vsync": vsync_sim(rows, a.rate), **extra,
           "vsync_due": vsync_sim([dict(r, ns=r["due"]) for r in rows], a.rate), "camera": analyse_motion(rows, "cam", a.moving),
           "mario": analyse_motion(rows, "mario", a.moving)}
    why = []
    parts = [w for w in ("map_part", "map_uv") if w in res]
    if (a.min_part_moving or a.max_part_still is not None) and not parts:
        why.append("no map part / menu lines moved ($TTYD_SMOOTH_MAPOBJ, $TTYD_SMOOTH_MENU)")
    if a.min_part_moving and parts and max(res[w]["frames_moving"] for w in parts) < a.min_part_moving:
        why.append(f"the map part / menu moves in only {max(res[w]['frames_moving'] for w in parts)} frames, "
                   f"{a.min_part_moving} wanted")
    for what in parts:
        m = res[what]
        if a.max_part_still is not None and m["still"] > a.max_part_still:
            why.append(f"{what}: {m['still']} frames repeat the one before mid-motion (stepping at the game's rate)")
        if a.max_part_back is not None and m["back"] > a.max_part_back:
            why.append(f"{what}: {m['back']} steps back")
    for what in ("camera", "mario"):
        m = res[what]
        if a.max_step_cv is not None and m["step_cv"] is not None and m["step_cv"] > a.max_step_cv:
            why.append(f"{what}: step spread {m['step_cv']} over {a.max_step_cv}")
        if a.max_worst is not None and m["frames_moving"] and abs(m["step_worst"] - 1.0) > a.max_worst:
            why.append(f"{what}: a step {m['step_worst']}x its neighbours' (game frame {m['step_worst_at']})")
        if a.max_step_cv is not None and (m["still"] or m["back"]):
            why.append(f"{what}: {m['still']} frames still and {m['back']} back in the motion")
    if a.min_moving and max(res["camera"]["frames_moving"], res["mario"]["frames_moving"]) < a.min_moving:
        why.append(f"only {max(res['camera']['frames_moving'], res['mario']['frames_moving'])} frames move, "
                   f"{a.min_moving} wanted")
    if a.max_late_share is not None and res["pace"]["late_share"] > a.max_late_share:
        why.append(f"{res['pace']['late_share']:.1%} of the frames handed over late")
    if a.max_off_grid is not None and res["pace"]["off_grid_share"] > a.max_off_grid:
        why.append(f"{res['pace']['off_grid_share']:.1%} of the frames off the display's grid")
    if a.max_judder is not None and res["vsync"]["judder_share"] > a.max_judder:
        why.append(f"{res['vsync']['judder_share']:.1%} of a vsync screen's refreshes step unevenly")
    if a.max_judder_due is not None and res["vsync_due"]["judder_share"] > a.max_judder_due:
        why.append(f"{res['vsync_due']['judder_share']:.1%} of refreshes step unevenly with frames on time "
                   f"(the schedule itself)")
    res["why"] = why
    if a.json:
        print(json.dumps(res, indent=1))
    else:
        p = res["pace"]
        print(f"{p['frames']} frames shown (own {p['kinds'][0]}, in-between {p['kinds'][1]}, standing in "
              f"{p['kinds'][2]}); hand-over every {p['pace_ms']['mean']} ms (std {p['pace_ms']['std']}, "
              f"{p['pace_ms']['min']}..{p['pace_ms']['max']}); late {p['late_share']:.1%}; off the grid "
              f"{p['off_grid']}; longest present {p['present_us_max']} us")
        print(f"on a {a.rate:g} Hz vsync screen: {res['vsync']['judder_share']:.1%} of refreshes step unevenly "
              f"(worst phase {res['vsync']['judder_worst_phase']:.1%}); with every frame handed over on time: "
              f"{res['vsync_due']['judder_share']:.1%}")
        if p["slack_late_share"] is not None:
            print(f"drawn too late for their slot: {p['slack_late_share']:.1%}; by kind:t (median slack ms, "
                  f"late share): " + ", ".join(f"{k} {v['median_ms']}/{v['late_share']:.0%}"
                                               for k, v in p["slack"].items()))
        for what in ("camera", "mario", "map_part", "map_uv"):
            if what not in res:
                continue
            m = res[what]
            print(f"{what}: {m['frames_moving']} frames move; step spread max {m['step_cv']} mean "
                  f"{m['step_cv_mean']}; worst step {m['step_worst']}x (frame {m['step_worst_at']}); still "
                  f"{m['still']}, back {m['back']}")
        for w in why:
            print("FAIL " + w)
    return 1 if why else 0


if __name__ == "__main__":
    sys.exit(main())
