#!/usr/bin/env python3
"""How online play felt, from both players' recordings (test builds write one each; port/include/port/net_feel_core.h):
their clocks lined up, and each line of the online table with pass or fail.

  python tools/port/net_feel.py HOST_FILE GUEST_FILE [MORE_GUESTS ...]
      [--line good|far|far-ws|stall|stall-ws]   the column to hold it to (else: the one the measured line is like)
      [--json FILE]                             the numbers as JSON ("-": printed instead of the table)
      [--detail]                                every character, and the round trip minute by minute

One file alone works too: how late the others are drawn is then a guess (half the round trip each way), and says so.

A session that was on the WebSocket and on UDP is judged in two parts, each held to its own column. A player's silence
while that player's own device stood still (a load, a locked phone) isn't the line's: it is reported apart, and doesn't make
the line one with stalls.

  exit 0  every line of the table passed
       1  one or more failed
       2  none failed, but something isn't proven: too little of it was recorded, the line was milder than the column's, a
          file was cut off or lacks lines, or there is only one file
       3  the files can't be read, or aren't of one session

What it can't see: a stall while the other player stands still or has a menu open and their game had said no word would come
for a while (nobody notices one then); a jump out and back within 12 ms; a line that is slower one way than the other. Clocks are lined up as if both ways took the same time, so
"drawn late" may be off by half the difference (never by more than half the round trip)."""
import argparse
import bisect
import collections
import json
import os
import statistics
import sys

MAGIC = b"PCFEEL 1"
MAX_BYTES = 17 << 20
MAX_LINE = 8192
MAX_T = 7 * 86400000  # ms: a week; no session is longer
MAX_JUMPS = 300  # of either clock: a real evening has a few
ROUTES = ["none", "relay (WebSocket)", "direct", "relay (UDP)", "address"]
RELAY = 1
PRESSES = ["walk", "jump", "hammer", "spin", "partner", "swap", "talk", "other"]
COUNTS = ["sessions lost", "seats lost", "characters lost", "refused: too far", "refused", "bundles refused",
          "door waits (ms)", "host's place won", "leading switched off", "not leading (ms)", "pit jumps settled",
          "battle faster than 2x (ms)", "battle waited (ms)"]
WINDOW = 30000  # ms: a clock offset for each, so clocks that drift apart cost nothing

# what online play is held to: 95 of 100 cases, on three lines
#          drawn late, corrections a minute, enemy still %, own character moved (units), the line it is meant for
COLUMNS = {
    "good": dict(title="Good", late=60, corr=0, still=2, own=0, rtt=(0, 60), loss=0, stall=False),
    "far": dict(title="Far, UDP", late=160, corr=1, still=5, own=10, rtt=(120, 1e9), loss=3, stall=False),
    "far-ws": dict(title="Far, WebSocket", late=475, corr=2, still=5, own=10, rtt=(120, 1e9), loss=0, stall=False),
    "stall": dict(title="Stall (UDP)", late=160, corr=1, still=5, own=10, rtt=(120, 1e9), loss=3, stall=True),
    "stall-ws": dict(title="Stall (WebSocket)", late=475, corr=2, still=5, own=10, rtt=(120, 1e9), loss=0, stall=True),
}
KINDS = {"udp": "UDP", "ws": "WebSocket"}
TWINS = {"ws": {"far": "far-ws", "stall": "stall-ws"}, "udp": {"far-ws": "far", "stall-ws": "stall"}}
NEVER = 99  # frames: a press that showed nothing is later than any limit
WATCHED = 5.0  # minutes the other player's character must have been watched before "none" says anything
ASKED = 100  # ... and how often a newer place must have been held against where it was drawn


class Bad(Exception):
    pass


def s32(v):
    return ((v + 0x80000000) & 0xFFFFFFFF) - 0x80000000


def number(tok, lo=-(1 << 31), hi=(1 << 32) - 1):
    if not tok or len(tok) > 11 or not (tok.isdigit() or (tok[0] == "-" and tok[1:].isdigit())):
        raise ValueError(tok[:12])
    v = int(tok)
    if not lo <= v <= hi:
        raise ValueError(tok)
    return v


def hist(toks, top):
    h = {}
    for tok in toks:
        b, _, n = tok.partition(":")
        b = number(b, 0, top)
        h[b] = h.get(b, 0) + number(n, 1)
    return h


def add(into, h):
    for k, n in h.items():
        into[k] = into.get(k, 0) + n


def kind_of(route):
    return "ws" if route == RELAY else "udp"


def pct(h, p=95.0):
    """the value that p percent of a {value: how many} are at or under"""
    total, seen = sum(h.values()), 0
    for v in sorted(h):
        seen += h[v]
        if seen * 100.0 >= total * p:
            return v
    return None


class Side:
    """one file. It comes from another player: every line is checked, a wrong one is left out and counted"""

    def __init__(self, path):
        self.path = path
        self.name = os.path.basename(path)
        size = os.path.getsize(path)
        if size > MAX_BYTES:
            raise Bad(f"{self.name}: {size} bytes, more than a recording can have")
        with open(path, "rb") as f:
            data = f.read(MAX_BYTES + 1)
        rows = data.split(b"\n")
        if rows[0].rstrip(b"\r") != MAGIC:
            raise Bad(f"{self.name}: not a recording of online play")
        self.cut = bool(rows.pop())  # (what follows the last whole line)
        self.stands, self.files_known = [], False  # (end, ms, files the game's own thread wrote in it, ms in those calls)
        self.way, self.room, self.freezes, self.watched, self.lines = {}, [], [], {}, 0
        self.links, self.drawn, self.chars, self.stalls, self.opened, self.presses, self.counts = [], [], [], [], [], [], []
        self.held, self.steps, self.judged, self.jumps, self.moved = {}, {}, [0, 0, 0], [], []
        self.ended = self.wrong = self.dropped = self.missing = self.hitches = self.hitch_ms = self.file_hitches = self.file_ms = 0
        self.t = 0
        self.head = None
        for row in rows[1:]:
            try:
                if len(row) > MAX_LINE:
                    raise ValueError("long")
                self.row(row.decode("ascii").split())
            except (ValueError, IndexError):
                self.wrong += 1
                if self.head is None:
                    raise Bad(f"{self.name}: its first line isn't a recording's") from None
        if self.head is None:
            raise Bad(f"{self.name}: cut off before anything was recorded")
        self.build, self.me, self.host, clock, _ = self.head
        self.clocks = [(0, clock)] + self.jumps
        self.starts = [a for a, _ in self.clocks]
        self.jump_ts, self.moved_ts = [a for a, _ in self.jumps], [a for a, _ in self.moved]
        for i in range(1, len(self.clocks)):  # (a clock that went on through a sleep says how long that was)
            t0, c0 = self.clocks[i - 1]
            t1, c1 = self.clocks[i]
            slept = s32(c1 - (c0 + t1 - 1 - t0))
            if slept > 0:
                self.freezes.append((t1, slept))
        self.freezes.sort()
        self.by_id = {}
        for c in self.chars:
            self.by_id.setdefault(c["id"], []).append(c)
        if self.ended:
            self.missing = abs(self.lines - len(rows) + 2)  # (it says how many it had before its end)
        self.minutes = max(self.t / 60000.0, 1e-9)

    def row(self, w):
        kind = w[0]
        if self.head is None:
            if kind != "H" or len(w) != 6:
                raise ValueError("head")
            self.head = [number(w[1]), number(w[2], 0, 4), number(w[3], 0, 1), number(w[4], 0), number(w[5], 0)]
            return
        t = number(w[1], 0)
        if t < self.t or t > MAX_T or self.ended:
            raise ValueError("time")
        if kind == "L":
            v = [number(x) for x in w[2:]]
            if len(v) != 18 or not 1 <= v[0] <= 4 or not 1 <= v[1] < len(ROUTES) or v[2] < 0:
                raise ValueError("L")
            k = ("who route ms rtt_n rtt rtt_max heard base clocked diff jitter spread gap got lost lost_stall "
                 "reordered again").split()
            self.links.append(dict(zip(k, v, strict=True), t=t))
            self.way[v[0]] = kind_of(v[1])
        elif kind in "DN":
            bar, who = w.index("|"), number(w[2], 1, 4)
            (self.drawn if kind == "D" else self.room).append(dict(
                t=t, who=who, base=number(w[3]), hist=hist(w[4:bar], 319), stall=hist(w[bar + 1:], 319),
                kind=self.way.get(who)))  # (right after that player's L)
        elif kind == "C":
            v = [number(x, 0) for x in w[2:]]
            if len(v) not in (7, 14) or v[0] > 71 or v[4] > v[3] or (len(v) == 14 and v[9] > v[8]):
                raise ValueError("C")
            v += [0] * (14 - len(v))
            c = dict(zip("id ms asked walk still corr pops ms_s walk_s still_s corr_s pops_s corr_max pop_max".split(), v),
                     t=t, way=dict(self.way))
            if self.watched.get(v[0], 0) + c["ms"] + c["ms_s"] > t + 1000:
                raise ValueError("watched longer than there was")
            self.watched[v[0]] = self.watched.get(v[0], 0) + c["ms"] + c["ms_s"]
            self.chars.append(c)
        elif kind == "U":
            self.opened.append((t, number(w[2], 1, 4)))
        elif kind == "S":
            x = dict(t=t, who=number(w[2], 1, 4), began=number(w[3], 0), ms=number(w[4], 0), back=number(w[5], -1),
                     corr=number(w[6], 0), pops=number(w[7], 0))
            if x["began"] + x["ms"] > t:
                raise ValueError("a stall over later than now")
            self.stalls.append(x)
        elif kind in "OV":
            add(self.held if kind == "O" else self.steps, {b if b < 64 else 64 + 32 * (b - 64): n for b, n in hist(w[2:], 95).items()})
        elif kind == "P":
            self.presses.append(dict(kind=number(w[2], 0, len(PRESSES) - 1), never=number(w[3], 0), ms=number(w[4], 0),
                                     hist=hist(w[5:], 16)))
        elif kind == "G":
            v = [number(x, 0) for x in w[2:5]]
            self.judged = [a + b for a, b in zip(self.judged, v, strict=True)]
        elif kind == "K":
            self.counts.append((number(w[2], 0, 99), number(w[3], 0, 4), number(w[4], 0)))
        elif kind == "I":
            self.hitches += number(w[2], 0)
            self.hitch_ms += number(w[3], 0)
            if len(w) >= 6:  # (0.7.1's first test builds don't say)
                self.file_hitches += number(w[4], 0)
                self.file_ms += number(w[5], 0)
                self.files_known = True
        elif kind == "F":
            ms = number(w[2], 0)
            if ms > t:
                raise ValueError("stood still longer than there was")
            self.freezes.append((t, ms))
            if len(w) >= 5:
                self.stands.append((t, ms, number(w[3], 0), number(w[4], 0)))
        elif kind == "J":
            self.jumps.append((t, number(w[2], 0)))
        elif kind == "B":
            self.moved.append((t, number(w[2], 1, 4)))
        elif kind == "E":
            self.dropped, self.lines = number(w[2], 0), number(w[3], 0)
            self.ended = 1
        else:
            raise ValueError("kind")
        if len(self.jumps) + len(self.moved) > MAX_JUMPS:
            raise Bad(f"{self.name}: its clocks jumped over {MAX_JUMPS} times: no real session does that")
        self.t = t

    def title(self):
        return f"player {self.me or '?'}{' (host)' if self.host else ''}"

    def clock(self, t):
        """this device's clock (32 bits) at t"""
        i = max(bisect.bisect_right(self.starts, t) - 1, 0)
        return (self.clocks[i][1] + t - self.clocks[i][0]) & 0xFFFFFFFF

    def times(self, clock):
        """the t (one for each stretch between jumps that has one, or nearly) at which this device's clock said so"""
        for i, (a, c) in enumerate(self.clocks):
            t = a + s32(clock - c)
            end = self.starts[i + 1] if i + 1 < len(self.starts) else self.t
            if a - 2 * WINDOW <= t <= end + 2 * WINDOW:
                yield t

    def segment(self, t):
        """which stretch between the clock's jumps, and the other's, t is in"""
        return bisect.bisect_right(self.jump_ts, t), bisect.bisect_left(self.moved_ts, t)

    def count(self, kind):
        return sum(n for k, _, n in self.counts if k == kind)

    def windows(self, who):
        """[(t, the soonest a word took by the two clocks, the round trip then, UDP or not)] in time's order, one for each
        WINDOW, none across a jump of either clock or a change of route"""
        w = {}
        for x in self.links:
            if x["who"] == who:
                w.setdefault((x["t"] // WINDOW, self.segment(x["t"] - 1), kind_of(x["route"])), []).append(x)
        out = []
        for key, all_ in w.items():
            xs = [x for x in all_ if x["clocked"]]
            if xs:
                ref = xs[0]["diff"]
                r = [x["rtt"] for x in all_ if x["rtt_n"]]
                out.append((sum(x["t"] for x in xs) / len(xs), ref + min(s32(x["diff"] - ref) for x in xs),
                            min(r) if r else None, key[2]))
        return sorted(out, key=lambda x: x[0])


Offset = collections.namedtuple("Offset", "t d both rtt t_b")


def line_up(a, b):
    """[Offset: a's t, a's clock less b's, the two ways' soonest together, the round trip, b's t] in time's order, for each
    stretch both recorded"""
    theirs = b.windows(a.me)
    ts = [x[0] for x in theirs]
    clocks = [b.clock(int(t)) for t in ts]
    out = []
    for t, d, rtt, kind in a.windows(b.me):
        # the other's stretch at the same moment: its clock then was this one's less d (and the way here). By the same route
        # if it can be: half the difference of two routes would go into every number
        at = (a.clock(int(t)) - d) & 0xFFFFFFFF
        best = None
        for t_b in b.times(at):
            i = bisect.bisect_left(ts, t_b)
            for k in range(max(i - 4, 0), min(i + 4, len(ts))):
                far = abs(s32(clocks[k] - at))
                if far <= 2 * WINDOW and (best is None or (theirs[k][3] != kind, far) < best[:2]):
                    best = (theirs[k][3] != kind, far, k)
        if best is not None:
            _, d_b, rtt_b, _ = theirs[best[2]]
            both = s32(d + d_b)
            out.append((best[0], Offset(t, s32(d - both // 2), both, rtt if rtt is not None else rtt_b, ts[best[2]])))
    same = [o for other, o in out if not other]
    return same or [o for _, o in out]


def nearest(ts, t):
    """the places in a sorted list on either side of t"""
    i = bisect.bisect_left(ts, t)
    return [k for k in (i - 1, i) if 0 <= k < len(ts)]


def stood_still(side, who, offsets, others):
    """{number of one of side's stalls of player who: "load" or "slept"} for those that were a device standing still, not
    the line. others: [(a file, side's offsets to it)] of the devices the words pass"""
    out = {}
    spans = []
    for b, off in others:
        off = sorted(off, key=lambda o: o.t_b)
        ts = [o.t_b for o in off]
        for end, ms in b.freezes if off else []:
            o = off[min(nearest(ts, end), key=lambda k: abs(ts[k] - end))]
            e = o.t + s32(b.clock(end) + o.d - side.clock(int(o.t)))
            spans.append((e, ms))
    spans.sort()
    ends = [e for e, _ in spans]
    moved = [t for t, w in side.moved if w == who]
    for n, s in enumerate(side.stalls):
        if s["who"] != who:
            continue
        a, z = s["began"], s["began"] + s["ms"]
        covered, longest = 0, 0
        first = bisect.bisect_left(ends, a)
        for e, ms in spans[first:first + 100]:
            both = min(e, z) - max(e - ms, a)
            if both > 0:
                covered += both
                longest = max(longest, ms)
        i = bisect.bisect_left(moved, z)
        if i < len(moved) and moved[i] <= z + 2000:
            out[n] = "slept"  # (its clock stood too: a locked phone, whose own file can't know)
        elif covered and s["ms"] - covered <= 750:  # (less than a stall is left for the line)
            out[n] = "slept" if longest >= 10000 else "load"
    return out


def lateness(rows, side, who, offsets, kind=None):
    """({ms late: frames} outside stalls, frames past what the file can say, how it was lined up); rows: side.drawn, the
    player's own character, or side.room, the enemies it runs; kind: by one route only"""
    h, over = {}, 0
    rtts = [x["rtt"] for x in side.links if x["who"] == who and x["rtt_n"]]
    half = min(rtts) / 2.0 if rtts else None
    how = "both"
    ts = [o.t for o in offsets]
    segs = [side.segment(t) for t in ts]
    for d in rows:
        if d["who"] != who or kind not in (None, d["kind"]):
            continue
        if offsets:
            seg = side.segment(d["t"] - 1)
            o = offsets[min(nearest(ts, d["t"]), key=lambda k: (segs[k] != seg, abs(ts[k] - d["t"])))]
            way = s32(d["base"] - o.d)  # the soonest way here, in real time
        elif half is not None:
            way, how = half, "guess"
        else:
            return {}, 0, "none"
        for b, n in d["hist"].items():
            v = round((b - 64) * 4 + 2 + way)
            h[v] = h.get(v, 0) + n
            over += n if b in (0, 319) else 0
    return h, over, how


def corrections(side, who, ids, kind):
    """[(corrections, minutes watched, {corrections: how many of its minutes had so many})] of each of these characters while
    player who's words came by this kind of route. Its own minutes: time alone, or in another room, thins nothing out"""
    out = []
    for i in ids:
        cs = [c for c in side.by_id.get(i, []) if c["way"].get(who) == kind]
        if not cs:
            continue
        minutes = sum(c["ms"] for c in cs) / 60000.0
        m, before = [0] * max(1, int(minutes)), 0.0
        for c in cs:
            after = before + c["ms"] / 60000.0
            if c["corr"]:
                # (a full file's lines are minutes long: its corrections are spread over the minutes they may be of)
                a, z = min(int(before), len(m) - 1), min(int(max(after - 1e-9, before)), len(m) - 1)
                n, more = divmod(c["corr"], z - a + 1)
                for k in range(a, z + 1):
                    m[k] += n + (k - a < more)
            before = after
        out.append([sum(m), minutes, dict(collections.Counter(m)), i])
    # an enemy seen for a moment has few minutes of its own: one correction there isn't "in all its minutes"
    longest = max([len_ for _, len_, _, i in out if i >= 8], default=0)
    for x in out:
        if x[3] >= 8:
            x[2][0] = x[2].get(0, 0) + max(0, int(longest) - max(1, int(x[1])))
    return [(c, m, h) for c, m, h, _ in out]


def link_facts(side, who, own=(), kind=None):
    """what the line to player who was like, by one kind of route or all. own: the stalls that weren't the line's"""
    xs = [x for x in side.links if x["who"] == who and kind in (None, kind_of(x["route"]))]
    if not xs:
        return None
    ms = {}
    for x in xs:
        ms[x["route"]] = ms.get(x["route"], 0) + x["ms"]
    rtts = {}
    for x in xs:
        if x["rtt_n"]:
            rtts[x["rtt"]] = rtts.get(x["rtt"], 0) + x["rtt_n"]
    got, lost = sum(x["got"] for x in xs), sum(x["lost"] for x in xs)
    jit = [x["jitter"] / 10.0 for x in xs if x["clocked"]]
    seen = [(n, s) for n, s in enumerate(side.stalls) if s["who"] == who]
    st = [s for n, s in seen if n not in own]
    return dict(route=max(ms, key=ms.get), routes={ROUTES[k]: round(v / 60000, 1) for k, v in ms.items()},
                minutes=sum(ms.values()) / 60000.0, rtt=pct(rtts, 50), rtt_max=max((x["rtt_max"] for x in xs), default=0),
                jitter=statistics.median(jit) if jit else None,
                loss=100.0 * max(lost, 0) / (got + max(lost, 0)) if got else None,
                reordered=sum(x["reordered"] for x in xs), stalls=len(st), still=len(seen) - len(st),
                unfinished=sum(1 for _, w in side.opened if w == who) - len(seen),
                longest=max([s["ms"] for s in st] or [0]), gap=max(x["gap"] for x in xs))


def stalls_often(facts):
    return all(f["stalls"] >= 2 and f["stalls"] >= f["minutes"] * 0.5 for f in facts)


def column_for(kind, facts, often):
    """the column whose line the measured one is like. facts: of this kind of route; often: the whole session stalls"""
    rtt = [f["rtt"] for f in facts if f["rtt"] is not None]
    loss = [f["loss"] for f in facts if f["loss"] is not None]
    if often:
        return "stall-ws" if kind == "ws" else "stall"
    if rtt and max(rtt) <= 60 and (not loss or max(loss) < 1):
        return "good"
    return "far-ws" if kind == "ws" else "far"


def milder(col, facts, often):
    """why the measured line proves less than the column asks, or ''"""
    c, why = COLUMNS[col], []
    rtt = [f["rtt"] for f in facts if f["rtt"] is not None]
    if not rtt:
        why.append("no round trip was recorded")
    elif max(rtt) < c["rtt"][0]:
        why.append(f"a round trip of {max(rtt)} ms, not {150}")
    if c["loss"]:
        loss = [f["loss"] for f in facts if f["loss"] is not None]
        if not loss or max(loss) < c["loss"]:
            why.append("%s loss, not 5%%" % (f"{max(loss):.1f}%" if loss else "no count of the"))
    if c["stall"] and not often:
        why.append("fewer than a stall every 2 minutes")
    return "; ".join(why)


PASS, FAIL, OPEN, NONE = "pass", "FAIL", "not proven", "-"


def judge(side, who, cols, main, offsets, own, whole=True):
    """[(measure, what was measured, the limit, verdict, note)] of how side saw player who. cols: {kind of route: column},
    main: the one most of it was on; own: the stalls that were a device's own; whole: with what isn't about one player (its
    own character, the enemies, its fights, what it lost), so once a file"""
    c = COLUMNS[cols[main]]
    rows = []

    def row(name, value, limit, ok, enough=True, note=""):
        rows.append((name, value, limit, FAIL if not ok else PASS if enough else OPEN, note))

    def none(name, limit, note, needed=True):
        rows.append((name, "nothing recorded", limit, OPEN if needed else NONE, note))

    def named(name, kind):
        return f"{name} ({KINDS[kind]})" if len(cols) > 1 else name

    # own walk and jump: a press that never showed anything is the latest of all
    keys = {0: {}, 1: {}}
    never = 0
    for p in side.presses:
        if p["kind"] < 2:
            add(keys[p["kind"]], p["hist"])
            if p["never"]:
                add(keys[p["kind"]], {NEVER: p["never"]})
                never += p["never"]
    seen = {k: h for k, h in keys.items() if h}
    if seen and whole:
        worst = max(seen, key=lambda k: pct(seen[k]))
        v, n = pct(seen[worst]), sum(sum(h.values()) for h in seen.values())
        few = [PRESSES[k] for k, h in keys.items() if sum(h.values()) < 10]
        row("Own walk and jump", f"{'never' if v == NEVER else f'{v} frames'} ({PRESSES[worst]})", "same frame", v == 0,
            not few, f"{n} presses" + (f", {never} never seen" if never else "") +
            (f", too few of: {', '.join(few)}" if few else ""))
    elif whole:
        none("Own walk and jump", "same frame", "", not side.host)

    # the others drawn late, and the enemies their games run; by each route apart
    for what, data in (("Others drawn late", side.drawn), ("Enemies drawn late", side.room)):
        parts = {k: lateness(data, side, who, offsets, k) for k in cols}
        most = max(sum(h.values()) for h, _, _ in parts.values())
        for kind, (h, over, how) in parts.items():
            n, limit = sum(h.values()), COLUMNS[cols[kind]]["late"]
            if not n:
                continue
            v = pct(h)
            if n < 600 <= most:
                rows.append((named(what, kind), f"{v} ms", f"{limit} ms", NONE, "too short to judge"))
                continue
            row(named(what, kind), f"{'about ' if how == 'guess' else ''}{v} ms", f"{limit} ms", v <= limit,
                n >= 600 and how == "both", "one file: half the round trip guessed" if how == "guess" else
                f"half of them {pct(h, 50)} ms" + (f", {100.0 * over / n:.1f}% past what the file can say" if over else ""))
        if not most:
            if data is side.drawn:
                none(what, f"{c['late']} ms", "")
            elif whole:
                none(what, f"{c['late']} ms", "the host runs them" if side.host else "", not side.host)
    st = [(own.get(n), s) for n, s in enumerate(side.stalls) if s["who"] == who]
    backs = [s["back"] for _, s in st if s["back"] >= 0]
    if backs:
        v = pct(collections.Counter(backs))
        row("... normal again after a stall", f"{v} ms", "1000 ms", v <= 1000, len(backs) >= 2, f"{len(backs)} stalls")
    elif c["stall"]:
        none("... normal again after a stall", "1000 ms", "no stall was seen to its end")

    # corrections, pops: this player's own two characters, and the enemies another's game runs (the host's too, when a guest
    # has a room of its own: only what others move is in the file)
    ids = [who - 1, who + 3] + (list(range(8, 72)) if whole else [])
    mine = side.by_id.get(who - 1, [])
    watched = sum(x["ms"] + x["ms_s"] for x in mine) / 60000.0
    asked = sum(x["asked"] for x in mine)
    few = f"watched for {watched:.1f} min only" if watched < WATCHED else ""
    blind = few or (f"its places were held against it {asked} times only" if asked < ASKED else "")
    largest = max([x["corr_max"] for i in ids for x in side.by_id.get(i, [])], default=0)
    for kind, col in cols.items():
        limit = COLUMNS[col]["corr"]
        cs = corrections(side, who, ids, kind)
        if not cs and kind != main:
            continue
        cs = cs or [(0, 0.0, {0: 1})]
        # (none at all: in 95 of 100 minutes; else as many a minute as the column allows, over all it was watched)
        rate, (n, minutes, h) = max(((x[0] / max(x[1], 1.0), x) for x in cs), key=lambda x: x[0])
        ok = rate <= limit if limit else all(pct(x[2]) == 0 for x in cs)
        row(named("Visible corrections a minute", kind), f"{rate:.1f}", str(limit), ok, not blind,
            blind or f"the worst character: {n} in {minutes:.0f} min, its worst minute {max(h)}, the largest (stalls too) "
            f"{largest} units")
    pops = sum(x["pops"] for i in ids for x in side.by_id.get(i, []))
    row("Pops", str(pops), "0", pops == 0, not few, f"the largest "
        f"{max([x['pop_max'] for i in ids for x in side.by_id.get(i, [])], default=0)} units" if pops else few)
    line = [s for why, s in st if why != "load"]
    load = [s for why, s in st if why == "load"]
    # (of the character that had the most)
    for xs, what, limits, need in ((line, "stall", (1, 1), 2), (load, "load of theirs", (min(c["corr"], 1), 0), 1)):
        for name, k, limit in (("Corrections", "corr", limits[0]), ("Pops", "pops", limits[1])):
            if xs:
                v = pct(collections.Counter(s[k] for s in xs))
                row(f"{name} a {what}", str(v), str(limit), v <= limit, len(xs) >= need, f"{len(xs)} {what.split()[0]}s")

    if not whole:
        return rows

    # enemies standing in a walk
    foes = {}
    for x in side.chars:
        if x["id"] >= 8:
            f = foes.setdefault(x["id"], [0, 0])
            f[0] += x["walk"]
            f[1] += x["still"]
    walk = sum(f[0] for f in foes.values())
    if walk:
        shares = [(100.0 * sum(f[1] for f in foes.values()) / walk, "all of them")]
        shares += [(100.0 * f[1] / f[0], f"number {i - 8}") for i, f in foes.items() if f[0] >= 600]
        v, which = max(shares)
        row("Enemies standing in a walk", f"{v:.1f}%", f"under {c['still']}%", v < c["still"], walk >= 600,
            f"the worst: {which}")
    else:
        none("Enemies standing in a walk", f"under {c['still']}%", "the host runs them" if side.host else "", not side.host)

    if side.held:
        v, n = pct(side.held), sum(side.held.values())
        limit = "0" if c["own"] == 0 else f"under {c['own']} units"
        row("Own character moved by the host", f"{v} units", limit, v == 0 if c["own"] == 0 else v < c["own"], n >= 10,
            f"{n} times, the most {max(side.held)}" +
            (f"; in one frame {pct(side.steps)}, the most {max(side.steps)}" if side.steps else ""))
    else:
        none("Own character moved by the host", str(c["own"]), "", not side.host)
    good, missed, late = side.judged
    if good + missed + late:
        row("Good presses called a miss", str(missed), "0", missed == 0, good + missed >= 10,
            f"of {good + missed}" + (f", and {late} in stalls over 4 s" if late else ""))
    else:
        none("Good presses called a miss", "0", "", not side.host)
    lost = [(COUNTS[k], side.count(k)) for k in range(3)]
    n = sum(x for _, x in lost)
    row("Lost sessions, seats, characters", str(n), "0", n == 0, bool(side.ended),
        ", ".join(f"{x} {k}" for k, x in lost if x) or ("" if side.ended else "the file has no end: cut off, or the game died"))
    return rows


def analyse(paths, line=None):
    sides = [Side(p) for p in paths]
    seats = [s.me for s in sides]
    if len(set(seats)) != len(seats) or 0 in seats:
        raise Bad("the files are of the same player, or don't say which: one file each, please")
    if sum(s.host for s in sides) > 1:
        raise Bad("both files are a host's: not one session")
    out, notes = [], []
    host = next((s.me for s in sides if s.host), 1)
    for a in sides:
        seen = sorted({x["who"] for x in a.links})
        first = host if host in seen else seen[0] if seen else 0
        others = [b for b in sides if b is not a]
        for who in seen:
            b = next((b for b in others if b.me == who), None)
            offsets = line_up(a, b) if b else []
            if b:
                if any(x["who"] == a.me and x["clocked"] for x in b.links) and any(
                        x["who"] == who and x["clocked"] for x in a.links):
                    # both ways' soonest together can't be negative, nor longer than the round trip measured
                    fits = [x for x in offsets if -10 <= x.both <= (x.rtt if x.rtt is not None else 1000) + 150]
                    if len(fits) * 2 < max(1, len(offsets)):
                        raise Bad(f"{a.name} and {b.name} aren't of the same session: their clocks can't be lined up")
                    offsets = fits
            elif len(sides) > 1:
                notes.append(f"{a.title()} played with player {who}, whose file isn't here")
            via_host = next((s for s in sides if s.me == host), None) if host not in (a.me, who) else None

            def owns(x, y, y_file, x_offsets):
                """the stalls x saw of player y that weren't the line's"""
                on = [(y_file, x_offsets)] if y_file else []
                return stood_still(x, y, x_offsets, on + ([(via_host, line_up(x, via_host))] if via_host else []))

            own = owns(a, who, b, offsets)
            own_b = owns(b, a.me, a, line_up(b, a)) if b else {}
            facts = [f for f in (link_facts(a, who, own), link_facts(b, a.me, own_b) if b else None) if f]
            often = stalls_often(facts)
            kinds = {}
            for x in a.links:
                if x["who"] == who:
                    kinds[kind_of(x["route"])] = kinds.get(kind_of(x["route"]), 0) + x["ms"]
            main_kind = max(kinds, key=kinds.get)
            parts = {k: [f for f in (link_facts(a, who, own, k), link_facts(b, a.me, own_b, k) if b else None) if f]
                     for k in sorted(kinds, key=kinds.get, reverse=True)}
            if host not in (a.me, who):
                # two guests: their words pass the host, who alone measures round trips and loss with each
                via = [f for f in (link_facts(a, host), link_facts(b, host) if b else None) if f]
                trips = [x.both for x in offsets] or [sum(f["rtt"] or 0 for f in via)]
                for f in facts + [f for fs in parts.values() for f in fs]:
                    f["rtt"] = f["rtt"] if f["rtt"] is not None else round(statistics.median(trips))
                    if f["loss"] is None:
                        f["loss"] = max((v["loss"] for v in via if v["loss"] is not None), default=None)
            for fs in parts.values():
                if all(f["rtt"] is None for f in fs):  # (a moment on it, between two pings)
                    for f in fs:
                        f["rtt"] = facts[0]["rtt"]
            cols = {k: TWINS[k].get(line, line) if line else column_for(k, fs, often) for k, fs in parts.items()}
            why = "; ".join(dict.fromkeys(w for w in (milder(cols[k], fs, often) for k, fs in parts.items()
                                                      if k == main_kind or kinds[k] >= 60000) if w))
            rows = judge(a, who, cols, main_kind, offsets, own, who == first)
            out.append(dict(side=a, who=who, column=cols[main_kind], columns=cols, milder=why, facts=facts[0], rows=rows,
                            offsets=offsets, late=lateness(a.drawn, a, who, offsets)[0], own=own))
            if own:
                loads = sum(1 for x in own.values() if x == "load")
                notes.append(f"{a.name}: {len(own)} silences of player {who} were a device standing still, not the line "
                             f"({loads} loads, {len(own) - loads} asleep)")
        if a.cut or not a.ended:
            notes.append(f"{a.name}: cut off after {a.minutes:.1f} minutes; what came before counts")
        if a.wrong:
            notes.append(f"{a.name}: {a.wrong} lines make no sense and were left out")
        if a.dropped:
            notes.append(f"{a.name}: full, {a.dropped} lines were left out near its end")
        if a.missing:
            notes.append(f"{a.name}: it doesn't have as many lines as it says: damaged on its way here")
        if a.hitches:
            notes.append(f"{a.name}: that device itself stood still {a.hitches} times, {a.hitch_ms / 1000:.0f} s in all "
                         "(loads, slow frames: not the line)")
            if a.files_known:
                notes.append(f"{a.name}: {a.file_hitches} of them had a file written on the game's own thread "
                             f"({a.file_ms / 1000:.1f} s in those calls)")
            for end, ms, files, file_ms in a.stands:
                if files:
                    notes.append(f"{a.name}: FILE WRITE, not lag: stood {ms / 1000:.1f} s until {end / 1000:.0f} s, "
                                 f"{files} file(s) written in it, {file_ms / 1000:.1f} s in those calls")
        if a.jumps or a.moved:
            notes.append(f"{a.name}: a clock jumped {len(a.jumps) + len(a.moved)} times (a device slept)")
    if not out:
        raise Bad("nobody else is in these files: there was no online play")
    verdicts = [r[3] for o in out for r in o["rows"]]
    lacks = any(s.cut or not s.ended or s.wrong or s.dropped or s.missing for s in sides)
    code = 1 if FAIL in verdicts else 2 if (OPEN in verdicts or any(o["milder"] for o in out) or len(sides) < 2 or
                                            lacks) else 0
    return sides, out, notes, code


def show(sides, out, notes, code, detail):
    for o in out:
        a, f = o["side"], o["facts"]
        print(f"{a.title()} seeing player {o['who']}, {f['minutes']:.1f} minutes ({a.name})")
        ways = ", ".join(f"{k} {v:g} min" for k, v in f["routes"].items())
        jitter = f"{f['jitter']:.1f} ms" if f["jitter"] is not None else "?"
        loss = f"{f['loss']:.1f}%" if f["loss"] is not None else "not countable here"
        print(f"  the line: {ways}; round trip {f['rtt'] if f['rtt'] is not None else '?'} ms (longest {f['rtt_max']}), "
              f"from word to word {jitter} uneven, loss {loss}, {f['stalls']} stalls (longest {f['longest'] / 1000:.1f} s)" +
              (f" and {f['still']} times that device itself stood still" if f["still"] else "") +
              (", and one never over" if f["unfinished"] > 0 else ""))
        held = ", and ".join(COLUMNS[x]["title"] for x in dict.fromkeys(o["columns"].values()))
        print(f"  held to: {held}" + (f" -- the line was milder: {o['milder']}" if o["milder"] else ""))
        for name, value, limit, verdict, note in o["rows"]:
            print(f"    {verdict:10}  {name:40} {value:>18}   (limit {limit})" + (f"  {note}" if note else ""))
        if detail:
            for x in a.links:
                if x["who"] == o["who"] and x["t"] % 60000 < x["ms"]:
                    print(f"      {x['t'] / 60000:5.1f} min: {ROUTES[x['route']]}, {x['rtt']} ms, silent {x['gap']} ms")
            for i, cs in sorted(a.by_id.items()):
                who = f"player {i + 1}" if i < 4 else f"player {i - 3}'s partner" if i < 8 else f"enemy {i - 8}"
                print(f"      {who}: watched {sum(c['ms'] + c['ms_s'] for c in cs) / 60000:.1f} min, walked {sum(c['walk'] for c in cs)} frames, still in {sum(c['still'] for c in cs)}; "
                      f"corrections {sum(c['corr'] for c in cs)}, pops {sum(c['pops'] for c in cs)}")
        for k, name in enumerate(COUNTS[3:], 3):
            if a.count(k):
                print(f"    also        {name}: {a.count(k)}")
        print()
    for n in notes:
        print("note:", n)
    print(["PASS: every line of the table", "FAIL", "NOT PROVEN: nothing failed, but see above"][code])


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("files", nargs="+")
    ap.add_argument("--line", choices=sorted(COLUMNS))
    ap.add_argument("--json")
    ap.add_argument("--detail", action="store_true")
    a = ap.parse_args()
    try:
        sides, out, notes, code = analyse(a.files, a.line)
    except (Bad, OSError) as e:
        print(f"net_feel: {e}")
        return 3
    if a.json:
        d = dict(code=code, notes=notes, sides=[
            dict(player=o["side"].me, host=bool(o["side"].host), sees=o["who"], column=o["column"], columns=o["columns"],
                 milder=o["milder"],
                 line=o["facts"], late=pct(o["late"]),
                 rows=[dict(zip(("measure", "value", "limit", "verdict", "note"), r)) for r in o["rows"]]) for o in out])
        text = json.dumps(d, indent=1)
        if a.json == "-":
            print(text)
        else:
            with open(a.json, "w", encoding="utf-8") as f:
                f.write(text + "\n")
    if a.json != "-":
        show(sides, out, notes, code, a.detail)
    return code


if __name__ == "__main__":
    sys.exit(main())
