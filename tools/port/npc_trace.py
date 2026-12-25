#!/usr/bin/env python3
"""How the room's NPCs look on a guest's screen against where the host has them ($TTYD_NPC_TRACE).

  python tools/port/npc_trace.py row <net_delay.py row's arguments>   its row, with both games' traces, then the numbers;
                                          --host-env K=V, as often as needed, first
  python tools/port/npc_trace.py HOST.txt GUEST.txt                   the numbers alone

Both games run on one computer, so their lines have one clock.

  drawn late     how long after the host the guest draws the NPCs (the delay that fits best)
  still          frames an NPC stands on the guest's screen while the host's walks
  hops a minute  a step at least 2.5 times the host's largest around then, and over 3 units, an NPC's walking minute
  pops           steps over 30 units, and over 1.5 times what the host's NPC goes at its fastest around then in the frame's
                 time (none over 20 of its own within 0.7 s): a fast one's step in a long frame isn't one
  largest        the largest step that wasn't the host's own
  hit gap        the host judges a guest's touch with the character where the guest's game had it a moment ago: how far
                 the NPC it judges is from the one the guest saw then (walking NPCs)
  touches        the guest's character touching an enemy by the game's own measure (half of both widths, and their heights),
                 on its screen and in the host's game at the same moment of the character's way: "looked only" was on the
                 guest's screen and never within 0.1 s in the host's game, "counted only" the other way round; and the
                 time that only one of the two had it, of all the time either did. With $TTYD_NPC_TRACE_NOFIGHT=1 no
                 touch starts a battle, and those the host's game itself counted are said beside it. With
                 TTYD_ONL_MARIO the host judges a guest's Mario by what the guest saw, which this doesn't know"""
import bisect
import os
import statistics
import sys

HERE = os.path.dirname(os.path.abspath(__file__))


def read(path):
    """{name: [(ms, x, y, z, flags)]}, 'P0'.. the partners, 'M' Mario; the frames' times"""
    who, times, t = {}, [], None
    sizes, judged = {}, []
    room, last = "", {}
    for line in open(path, encoding="utf-8", errors="replace"):
        f = line.split()
        if not f:
            continue
        try:
            if f[0] == "F":
                t, room = int(f[1]), f[4]
                times.append(t)
                last = {}
                continue
            if f[0] == "T":
                judged.append((t, f[1], f[3] == "1"))
                continue
            if f[0] == "N":
                k, p, fl = f[1], f[2:5], int(f[5])
                if len(f) > 8:
                    sizes[k] = float(f[7]), float(f[8])
            elif f[0] == "P":
                k, p, fl = "*P" + f[1], f[2:5], 0
                if len(f) > 6:
                    sizes[k] = float(f[5]), float(f[6])
            else:
                k, p, fl = "*M", f[1:4], 0
            if t is None or k in last:
                continue
            last[k] = 1
            who.setdefault((room, k), []).append((t, *map(float, p), fl))
        except (ValueError, IndexError):
            continue  # (the last line, cut short)
    read.sizes, read.judged = sizes, judged
    return who, times


def dist(a, b):
    return sum((a[i] - b[i]) ** 2 for i in (1, 2, 3)) ** 0.5


class Track:
    def __init__(self, s):
        self.s = s
        self.t = [q[0] for q in s]

    def at(self, t):
        """its place at t, or None (not there then)"""
        i = bisect.bisect_right(self.t, t) - 1
        if i < 0 or i + 1 >= len(self.t) or self.t[i + 1] - self.t[i] > 150:
            return None
        a, b = self.s[i], self.s[i + 1]
        if (a[4] | b[4]) & 3:
            return None
        k = (t - a[0]) / max(b[0] - a[0], 1)
        if dist(a, b) > 20:
            k = 0
        return (t, *(a[j] + (b[j] - a[j]) * k for j in (1, 2, 3)))

    def pace(self, t, side=100):
        """units a ms around t: the least, and its largest step within side ms; (None, 0) not known"""
        i, j = bisect.bisect_left(self.t, t - side), bisect.bisect_right(self.t, t + side)
        if j - i < 4:
            return None, 0.0
        steps = [dist(self.s[k], self.s[k + 1]) for k in range(i, j - 1)]
        # (over 50 ms each: a slow or paired frame isn't a stop)
        least = min((dist(self.s[k], self.s[min(k + 3, j - 1)]) / max(self.t[min(k + 3, j - 1)] - self.t[k], 1)
                     for k in range(i, max(j - 3, i + 1))), default=0.0)
        return least, max(steps)

    def fastest(self, t, side=250):
        """units a ms around t, the most (over three frames: a late one isn't a dash)"""
        i, j = bisect.bisect_left(self.t, t - side), bisect.bisect_right(self.t, t + side)
        return max((dist(self.s[k], self.s[k + 3]) / max(self.t[k + 3] - self.t[k], 1) for k in range(i, j - 3)), default=0.0)


def lag(late, early, names, step=4, most=900):
    """the delay (ms) at which the late game's places fit the early one's best, and the mean distance then"""
    probes = []
    for k in names:
        s = late[k].s
        for q in s[::7]:
            if not q[4] & 3:
                probes.append((k, q))
    probes = probes[:: max(1, len(probes) // 3000)]
    best = (None, 1e9)
    for d in range(0, most, step):
        got = [min(dist(q, p), 40.0) for k, q in probes if (p := early[k].at(q[0] - d)) is not None]
        if len(got) > 50 and (m := statistics.fmean(got)) < best[1]:
            best = (d, m)
    return best


def pct(xs, p):
    xs = sorted(xs)
    return xs[min(len(xs) - 1, int(len(xs) * p))] if xs else float("nan")


def runs(near, gap=100):
    """[(from, to)] of the times something was near, pauses up to gap ms left out"""
    out = []
    for t in near:
        if out and t - out[-1][1] <= gap:
            out[-1][1] = t
        else:
            out.append([t, t])
    return out


def touch(a, b, sa, sb):
    """as npcdrv.c fbatHitCheck and portCoopFieldTouch measure it"""
    return (((a[1] - b[1]) ** 2 + (a[3] - b[3]) ** 2) ** 0.5 <= (sa[0] + sb[0]) / 2 and
            a[2] < b[2] + sb[1] and a[2] + sa[1] > b[2])


def touches(h, g, npcs, me, up, sizes, slack=100):
    """the guest's character and each enemy: touches on the guest's screen, of these never in the host's game, touches in
    the host's game, of these never seen; ms on the screen alone, in the host's game alone, in both"""
    seen = looked = counted = unseen = 0
    ms = [0, 0, 0]
    for k in npcs:
        if k[0] != me[0] or k[1] not in sizes or me[1] not in sizes:
            continue
        a, b, last = [], [], None
        for q in g[me].s:
            hp, hn, gn = h[me].at(q[0] + up), h[k].at(q[0] + up), g[k].at(q[0])
            if hp is None or hn is None or gn is None:
                last = None
                continue  # (both games must have both, or it isn't a difference in place)
            on, there = touch(q, gn, sizes[me[1]], sizes[k[1]]), touch(hp, hn, sizes[me[1]], sizes[k[1]])
            if on:
                a.append(q[0])
            if there:
                b.append(q[0])
            if last is not None and (on or there):
                ms[2 if on and there else 0 if on else 1] += min(q[0] - last, 100)
            last = q[0]
        a, b = runs(a), runs(b)

        def alone(xs, ys):
            return sum(not any(x[0] - slack <= y[1] and y[0] <= x[1] + slack for y in ys) for x in xs)
        seen, counted = seen + len(a), counted + len(b)
        looked, unseen = looked + alone(a, b), unseen + alone(b, a)
    return seen, looked, counted, unseen, ms


def numbers(host_path, guest_path):
    h, _ = read(host_path)
    sizes, judged = read.sizes, read.judged
    foes = {k for k in h if any(q[4] & 4 for q in h[k][:50])}
    g, _ = read(guest_path)
    h = {k: Track(v) for k, v in h.items() if len(v) > 60}
    g = {k: Track(v) for k, v in g.items() if len(v) > 60}
    npcs = [k for k in g if k in h and not k[1].startswith("*")]
    moving = [k for k in npcs if sum(dist(a, b) for a, b in zip(h[k].s[::6], h[k].s[6::6])) > 100]
    if not moving:
        print("npc_trace: no NPC walked in both games")
        return 2
    d, fit = lag(g, h, moving)
    if d is None:
        print("npc_trace: the two traces don't overlap")
        return 2
    walk = still = hops = pops = walk_ms = 0
    largest, who = 0.0, ""
    per = {}
    for k in moving:
        a = g[k].s
        n = per.setdefault(k[1], [0, 0, 0, 0, 0.0])
        for p, q in zip(a, a[1:]):
            dt = q[0] - p[0]
            if dt <= 0 or dt > 150 or (p[4] | q[4]) & 3:
                continue
            t, went = q[0] - d, dist(p, q)
            least, top = h[k].pace(t)
            if least is None:
                continue
            own = h[k].pace(t, 700)[1]
            if own <= 20:
                if went > largest:
                    largest, who = went, k[1]
                n[4] = max(n[4], went)
                if went > 30 and went > 1.5 * h[k].fastest(t) * max(dt, 17):
                    pops += 1
                    n[3] += 1
                if least > 0.03:  # (half a unit a frame, all along)
                    walk += 1
                    walk_ms += dt
                    n[0] += 1
                    still += went < 0.25 * least * dt
                    n[1] += went < 0.25 * least * dt
                    hop = went > 3 and went > 2.5 * max(top, least * dt)
                    hops += hop
                    n[2] += hop
    print(f"NPCs walking: {len(moving)} of {len(npcs)}; walked frames {walk} ({walk_ms / 60000:.1f} minutes of one NPC)")
    print(f"drawn late      {d} ms (off by {fit:.1f} units on average at that)")
    print(f"still           {100 * still / max(walk, 1):.1f}%")
    print(f"hops a minute   {hops * 60000 / max(walk_ms, 1):.1f}")
    print(f"pops            {pops}")
    print(f"largest         {largest:.1f} units ({who})")
    # the guest's own character, played back in the host's game
    best = None
    for k in g:
        if k in h and k[1].startswith("*P"):
            went = sum(dist(a, b) for a, b in zip(g[k].s[::6], g[k].s[6::6]))
            if went > 200:
                up = lag(h, g, [k])
                if up[0] is not None and (best is None or up[1] < best[1]):
                    best, me = up, k
    if best is None or best[1] > 8:
        print("hit gap         not known (the guest's character wasn't followed)")
    else:
        gaps = []
        for k in moving:
            for q in h[k].s[::3]:
                p = g[k].at(q[0] - best[0])
                least = h[k].pace(q[0])[0]
                if p is not None and least is not None and least > 0.03 and not q[4] & 3 and h[k].pace(q[0], 700)[1] <= 20:
                    gaps.append(dist(p, q))
        print(f"hit gap         mean {statistics.fmean(gaps) if gaps else float('nan'):.1f}, 95% under {pct(gaps, .95):.1f} "
              f"units (the character {best[0]} ms late in the host's game)")
        near = [k for k in npcs if k in foes] or npcs
        seen, looked, counted, unseen, ms = touches(h, g, near, me, best[0], sizes)
        if not sizes:
            print("touches         not known (a game that doesn't write the sizes)")
        else:
            print(f"touches         {seen} on the guest's screen, {looked} of them looked only; {counted} in the host's game, "
                  f"{unseen} of them counted only ({'enemies' if near[0] in foes else 'townsfolk'})")
            print(f"touching time   {ms[2] / 1000:.1f} s in both, {ms[0] / 1000:.1f} s only on the guest's screen, "
                  f"{ms[1] / 1000:.1f} s only in the host's game")
            by = {}
            for t, name, seat in judged:
                if seat:
                    by.setdefault(name, []).append(t)
            print(f"                {sum(len(runs(v)) for v in by.values())} counted by the host's game itself")
    for name, n in sorted(per.items(), key=lambda x: -x[1][0])[:12]:
        print(f"    {name[:24]:24} walked {n[0]:5}  still {100 * n[1] / max(n[0], 1):5.1f}%  hops {n[2]:4}  pops {n[3]:3}  largest {n[4]:.1f}")
    return 0


def main():
    if sys.argv[1:2] == ["row"]:
        import net_delay
        made = net_delay.row_scenario
        args, host = sys.argv[2:], {}
        while args[:1] == ["--host-env"]:
            k, _, v = args[1].partition("=")
            host[k] = v
            args = args[2:]

        def traced(a, name):
            s = made(a, name)
            s["env"]["TTYD_NPC_TRACE"] = "{out}/npc.txt"
            s["online"]["players"][0]["env"].update(host)
            traced.at = os.path.join(os.path.abspath(a.tree), "local-docs", "testpass", name, name, "us")
            return s
        net_delay.row_scenario = traced
        code = net_delay.row(args)
        paths = [os.path.join(traced.at, r, "npc.txt") for r in ("host", "guest")]
        if not all(os.path.isfile(p) for p in paths):
            print("npc_trace: a game wrote no trace")
            return code or 3
        print()
        numbers(*paths)
        return code
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    return numbers(*sys.argv[1:])


if __name__ == "__main__":
    sys.exit(main())
