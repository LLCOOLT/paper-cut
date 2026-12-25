"""What every room does at every step of its story, with everything in hand: which step each trigger writes from which one,
and which places can be got at which. From that table (early_read.py): what a trigger taken at once closes.

    python early.py <game pickle> <dump json> <out json> <chapter 0-8> [room prefix]"""
import collections
import ctypes
import json
import os
import pickle
import sys
import time

from drive import Drive
from interp import Room, Slices, State
from places import Places
from scripts import ROOT


def steps_of(d, c):
    """the story's values that mean something in a chapter (0: Rogueport's)"""
    vals = sorted({v for k, v in d.g.consts.items() if k.startswith("STORY_STG")})
    if c == 0:
        return [v for v in vals if v >= d.g.consts["STORY_STG0_19_BLOOPER_BATTLE"]
                and any(a <= v <= b for a, b in zip(d.w.stretch_start, d.w.stretch_rest))]
    return [v for v in vals if d.w.start[c] <= v <= d.w.done[c]]


def story_at(d, c, v):
    s = [d.w.stretch_rest[0]] + [d.w.start[k] for k in range(1, 9)]
    if c == 0:
        s[0] = v
        for k in range(1, d.w.stretch(v) + 1):
            s[k] = d.w.done[k]
    else:
        s[c] = v
    return s


def full(d, story):
    took = {i: 9 for i in range(1, 0x160)}
    took.update({("partner", p): 1 for p in range(1, 8)})
    return State(tuple(story), (), tuple(sorted(took.items(), key=repr)), (), frozenset(), frozenset(), frozenset())


def walk(d, room, c, v, seconds):
    """the harmless moves of one room at one step, taken until nothing new shows; [(what, story after)], places"""
    f = d.g.inits[room][0]
    names = [""]
    for n, (t, rows) in f.tables.items():
        if "BeroEntry" in str(t):
            names += [r[0][1] for r in rows if isinstance(r, list) and r and isinstance(r[0], list) and r[0][0] == "S"]
    trans, places, over = set(), set(), False
    d.wrote.clear()
    t0 = time.time()
    for name in dict.fromkeys(names):
        d.shown, d.things, d.many = set(), {}, {}
        d.sticky = c or 1
        st = full(d, story_at(d, c, v))
        queue = collections.deque()

        def take(what, outs):
            for s2, r2, notes in outs:
                places.update(n[1] for n in notes if n[0] == "place" and isinstance(n[1], int))
                if s2.story != st.story:
                    trans.add((repr(what), tuple(s2.story)))
                elif r2.name == room and what[0] != "door" and d.news(r2):
                    queue.append((s2, r2))
        take(("comes in", name), d.enter(st, room, name))
        while queue:
            if time.time() - t0 > seconds:
                over = True
                break
            s, r = queue.popleft()
            d.enter = lambda st, name, bero, depth=0: [(st, Room(name, bero), ())]  # (the next room has its own line)
            for what, s2, r2, notes in d.moves(s, r):
                take(what, [(s2, r2, notes)])
            del d.enter
    return trans, places, over


def note_writes(d):
    """every write of a chapter's story as it runs: file, line, the story before it, the value written (also where a move
    writes twice, or where the port keeps the story as it is)"""
    d.wrote, set_story = set(), d.w.story_set

    def story_set(m, v):
        fr, at = sys._getframe(1), None
        while fr and at is None:
            s, f = fr.f_locals.get("s"), fr.f_locals.get("f")
            if isinstance(s, list) and len(s) > 1 and isinstance(s[1], int) and hasattr(f, "path"):
                at = (f.path, s[1])
            fr = fr.f_back
        a = m.st.story
        a = tuple(a)
        set_story(m, v)
        k = next((i for i, (x, y) in enumerate(zip(a, tuple(m.st.story))) if x != y), None)
        d.wrote.add((*(at or ("?", 0)), a if k is None else a[k], v if isinstance(v, int) else repr(v)))
    d.w.story_set = story_set


def main():
    game, dump, out, c = sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4])
    if sys.platform == "win32":  # below normal: a long run beside other work
        k = ctypes.windll.kernel32
        k.GetCurrentProcess.restype = ctypes.c_void_p
        k.SetPriorityClass(ctypes.c_void_p(k.GetCurrentProcess()), 0x4000)
    g = pickle.load(open(game, "rb"))
    D = json.load(open(dump))
    P = Places(g)
    d = Drive(g, P, Slices(g, P.at, None), D)
    d.load(D["seeds"][0])
    d.st, d.sticky = None, 0
    from drive import Holding
    d.h, d.shut_rooms, d.missing = Holding(d), set(), collections.Counter()
    d.h.open = set(range(len(D["regions"])))
    d.h.trips = set(range(len(d.L.trips)))
    d.version = d.facts_at = 0
    d.facts_now = (True, True, (True, True, True))
    d.trip_ok = lambda k: True
    note_writes(d)
    d.can = lambda b, room, words=None, can=d.can: can(b, room)
    for p, v in d.L.places.items():
        d.h.have[D["items"].get(str(d.at.get(p, 0)), ["?"])[0]] = 9
    for n in ("Progressive Boots", "Progressive Hammer", "Yoshi", "Koops", "Flurrie", "Vivian", "Bobbery", "Goombella", "Ms. Mowz",
              "Paper Mode", "Plane Mode", "Tube Mode", "Boat Mode", "stars"):
        d.h.have[n] = 9
    rooms = [r for r in sorted(g.inits) if d.w.track_of(r, "", full(d, story_at(d, c, steps_of(d, c)[-2 if c else 0]))) == c
             or c == 0 and r[:3] in ("gor", "tik")]
    if len(sys.argv) > 5:
        rooms = [r for r in rooms if r.startswith(sys.argv[5])]
    res = {}
    for r in rooms:
        t = time.time()
        res[r] = {}
        for v in steps_of(d, c):
            while os.path.exists(ROOT + "/../.game-quiet"):  # a quiet window for a measurement on this PC
                time.sleep(20)
            try:
                tr, pl, over = walk(d, r, c, v, 4)
            except RecursionError:
                tr, pl, over = set(), set(), True
            res[r][v] = [sorted(tr), sorted(pl), over, sorted(d.wrote, key=repr)]
        print(r, round(time.time() - t, 1), sum(x[2] for x in res[r].values()), "steps cut short", flush=True)
        json.dump(res, open(out, "w"))


if __name__ == "__main__":
    main()
