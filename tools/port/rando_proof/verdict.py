"""A solver of its own over the generator's seeds: dump.cpp's JSON in, the seeds that can't be finished out. It shares no
code with the generator; the rules, ways and one-way trips are read from the dump. Each seed is played twice:

  best    everything that can be had is had. A one-way trip is taken only when it can be ended from what is held on
          boarding and what lies on the way; the one that is made once (the moon) as late as can be, and what is left
          there is gone.
  worst   the same, but what a player can miss for good was missed: the places of the file $MISS names (their numbers,
          one a line); with MOON=1 also all on the trip made once but its last scene's (the game opens that way again
          after its chapter, so this is no loss there).

    python verdict.py <dump exe> <first> <count> [dump's options...]   # RANDO_LOGIC=0: the classic randomizer
    python verdict.py --plant <dump exe> <first> <count> [options...]  # seeds broken on purpose: each must fail

A planted seed: one of the goal's Crystal Stars changed places with something in the Palace of Shadow's last part, behind
the door it opens; and each thing the end can't be reached without, moved to a place out of reach without it.

A classic seed plays the game's own story, so it is judged by what moved: MOVED=file.json writes every item id that left a
place and every id put somewhere, for asked.py to hold against what the scripts ask for."""
import collections
import json
import os
import random
import subprocess
import sys

TROUBLE, COOKING, DAZZLE, PIT, STAR = 2, 4, 8, 16, 256
NEVER = TROUBLE | COOKING | DAZZLE | PIT  # nothing is counted on there
STEP = 50
END = "Shadow Queen"
LAST = "Palace of Shadow (Post-Riddle Tower)"
_made = {}


def rule(r):
    """a rule as a function of the state: H what is held, P the places had, G the regions open, Q the goal's door"""
    key = json.dumps(r)
    if key not in _made:
        _made[key] = eval("lambda H, P, G, Q: " + text(r))
    return _made[key]


def text(r):
    k = r[0]
    if k == "yes":
        return "True"
    if k == "has":
        return "H[%r] >= %d" % (r[1], r[2])
    if k == "place":
        return "%d in P" % r[1]
    if k == "region":
        return "%d in G" % r[1]
    if k == "goal":
        return "Q(H)"
    if not r[2:]:
        return "False" if r[1] else "True"
    if r[1] == len(r) - 2:
        return "(" + " and ".join(map(text, r[2:])) + ")"
    if r[1] == 1:
        return "(" + " or ".join(map(text, r[2:])) + ")"
    return "(" + " + ".join("bool(%s)" % text(x) for x in r[2:]) + " >= %d)" % r[1]


class State:
    def __init__(self, held=None, places=(), regions=()):
        self.H, self.P, self.G = collections.Counter(held or {}), set(places), set(regions)

    def copy(self):
        return State(self.H, self.P, self.G)


class Logic:
    def __init__(self, d, logic):
        self.R, self.items, self.raw = d["regions"], {int(k): v for k, v in d["items"].items()}, logic
        self.out = collections.defaultdict(list)
        for a, b, r in logic["edges"]:
            self.out[a].append((b, rule(r), r))
        self.places = {int(p): (v[0], rule(v[1]), v[2], v[3], v[1]) for p, v in logic["places"].items()}
        self.goal = set(logic["goal"])
        self.trips = [(t["entry"], frozenset(t["inside"]), t["exitPlace"], t["exitRegion"], t["revisit"]) for t in logic["trips"]]
        self.once = set().union(*(t[1] for t in self.trips if not t[4]))
        self.onceEnd = {t[2] for t in self.trips if not t[4]}


class Seed:
    moon = os.environ.get("MOON") == "1"

    def __init__(self, L, at, need, shines, missed=None):
        self.L, self.missed = L, missed
        self.at = {p: v[2] for p, v in L.places.items()}
        self.at.update(at)
        n = need if 0 < need < len(L.goal) else len(L.goal)
        self.Q = (lambda H: H["Shine Sprite"] >= shines) if shines else (lambda H: H["*star"] >= n)

    def take(self, p, s, inside=False):
        s.P.add(p)
        if p in self.L.goal:
            s.H["stars"] += 1  # (a rule's "stars" are chapters done; the Crystal Stars themselves are "*star")
        if self.missed is not None and p in self.missed and not inside:
            return
        x = self.L.items.get(self.at[p])
        if x:
            s.H[x[0]] += 1
            if x[3]:
                s.H["*star"] += 1

    def grow(self, s, only=None):
        """everything to be had from here; only: within these regions, nothing else taken"""
        L, more = self.L, True
        while more:
            more = False
            for a in list(s.G):
                if only is not None and a not in only:
                    continue
                for b, r, _ in L.out[a]:
                    if b in s.G or only is not None and b not in only or not r(s.H, s.P, s.G, self.Q):
                        continue
                    if only is None and any(b in t[1] and a not in t[1] and (not t[4] or not self.ends(t, s, b)) for t in L.trips):
                        continue
                    s.G.add(b)
                    more = True
            for p, (reg, r, _, tags, _) in L.places.items():
                if p not in s.P and reg in s.G and (only is None or reg in only) and not tags & NEVER and r(s.H, s.P, s.G, self.Q):
                    self.take(p, s, only is not None)
                    more = True
        return s

    def ends(self, trip, s, b):
        """the state the trip leaves Mario in, or None when he never gets out"""
        _, inside, place, region, _ = trip
        t = s.copy()
        t.G.add(b)
        self.grow(t, inside)
        if place >= 0 and place in t.P:
            return t
        if region >= 0 and any(y == region and r(t.H, t.P, t.G, self.Q) for x in t.G & inside for y, r, _ in self.L.out[x]):
            return t
        return None

    def solve(self):
        L, s, done = self.L, State(), set()
        s.G.add(L.R.index("Menu"))
        while True:
            self.grow(s)
            for k, t in enumerate(L.trips):  # the trip made once: only when nothing else is left to do
                if t[4] or k in done:
                    continue
                way = next((b for a in s.G if a not in t[1] for b, r, _ in L.out[a] if b in t[1] and r(s.H, s.P, s.G, self.Q)), None)
                after = self.ends(t, s, way) if way is not None else None
                if after is None:
                    continue
                done.add(k)
                got = after.P - s.P
                if self.missed is None or not self.moon:
                    s.H, s.P = after.H, after.P
                else:  # (all but its last scene's left lying)
                    s.P |= got
                    for p in got & {t[2]} | got & L.goal:
                        s.P.discard(p)
                        self.take(p, s)
                if t[3] >= 0:
                    s.G.add(t[3])
                break
            else:
                return s

    def lack(self, r, s):
        if rule(r)(s.H, s.P, s.G, self.Q):
            return ""
        if r[0] == "of":
            return "%d of [%s]" % (r[1], ", ".join(x for x in (self.lack(y, s) for y in r[2:]) if x))
        if r[0] == "has":
            return "%s x%d (has %d)" % (r[1], r[2], s.H[r[1]])
        return "%s %s" % (r[0], self.L.R[r[1]] if r[0] == "region" else r[1] if len(r) > 1 else "")

    def why(self, s):
        """what stands before the regions still shut, and where the things asked for lie"""
        L, out = self.L, []
        for a in sorted(s.G):
            for b, _, r in L.out[a]:
                if b not in s.G and b not in L.once:
                    out.append("%s -> %s: %s" % (L.R[a], L.R[b], self.lack(r, s) or "a trip that never ends"))
        lost = [(L.items[i][0], p) for p, i in self.at.items() if i in L.items and p not in s.P and not L.places[p][3] & NEVER
                and (L.items[i][3] or i in self.keys)]
        return out[:8], lost[:40]


def read(exe, first, count, opts):
    out = subprocess.run([exe, str(first), str(count)] + opts, capture_output=True, check=True,
                         env=dict(os.environ, RANDO_NO_ORDER="1")).stdout
    return json.loads(out)


def seeds(exe, first, count, opts):
    for at in range(first, first + count, STEP):
        d = read(exe, at, min(STEP, first + count - at), opts)
        L = None
        for x in d["seeds"]:
            if "logic" in x:
                L = Logic(d, x["logic"])
            yield d, L, x


def named(L):
    """the items some rule names: key items, partners, stars"""
    names = set()

    def walk(r):
        if r[0] == "has":
            names.add(r[1])
        elif r[0] == "of":
            for y in r[2:]:
                walk(y)
    for e in L.raw["edges"]:
        walk(e[2])
    for v in L.raw["places"].values():
        if not v[3] & NEVER:
            walk(v[1])
    return {i for i, v in L.items.items() if v[0] in names or v[3]}


def tried(L, q, a, b, get, end, lose=False):
    """the seed with the things of two places changed over; lose: b's own thing gone (it could open another way to b)"""
    at = dict(q.at)
    at[a], at[b] = -1 if lose else at[b], at[a]
    return "still finishable" if end in Seed(L, at, get(1), get(2)).solve().G else "fails"


def main(argv):
    plant = argv[0] == "--plant"
    argv = argv[plant:]
    exe, first, count, opts = argv[0], int(argv[1]), int(argv[2]), argv[3:]
    classic = os.environ.get("RANDO_LOGIC") == "0"
    get = lambda k: int(opts[k], 0) if len(opts) > k else 0
    miss = {int(x.split()[0]) for x in open(os.environ["MISS"]) if x.strip()} if os.environ.get("MISS") else set()
    n, bad, worst, shut, unmade = 0, [], [], collections.Counter(), []
    left, put, never, hurt = collections.Counter(), collections.Counter(), collections.Counter(), collections.Counter()
    planted, rng, held, moon = collections.Counter(), random.Random(1), [], Seed.moon
    for d, L, x in seeds(exe, first, count, opts):
        n += 1
        if not x["ok"]:
            unmade.append((x["seed"], x["error"]))
            continue
        at = {p: i for p, i, _ in x["at"]}
        if classic:
            for p, i, _ in x["at"]:
                put[(p, i)] += 1
            continue
        Seed.keys = keys = named(L)
        end = L.R.index(END)
        q = Seed(L, at, get(1), get(2))
        s = q.solve()
        if plant:
            if end not in s.G:
                bad.append((x["seed"], "not finishable before anything was planted", ""))
            back = [p for p, v in L.places.items() if L.R[v[0]] == LAST and not v[3] & NEVER]
            stars = [p for p, v in q.at.items() if v in L.items and L.items[v][3]]
            if not get(2) and not 0 < get(1) < len(L.goal):
                a, b = rng.choice(stars), rng.choice(back)
                planted["a star behind the last door", tried(L, q, a, b, get, end)] += 1
                if tried(L, q, a, b, get, end) != "fails":
                    held.append((x["seed"], a, b))
            for i in sorted(keys):
                where = [p for p, v in q.at.items() if v == i and not L.places[p][3] & NEVER]
                if not where or L.items[i][3]:
                    continue
                gone = dict(q.at)
                for p in where:
                    gone[p] = -1
                t = Seed(L, gone, get(1), get(2)).solve()
                if end in t.G:
                    planted["not needed", L.items[i][0]] += 1
                    continue
                planted["needed", L.items[i][0]] += 1
                out = [p for p in q.at if p not in t.P and p not in where and not L.places[p][3] & NEVER
                       and not any(L.places[p][0] in v[1] for v in L.trips)]  # (on a trip it may be found and the trip ended)
                if len(where) == 1 and out:
                    b = rng.choice(out)
                    planted["a needed thing behind its own lock", tried(L, q, where[0], b, get, end, True)] += 1
                    if tried(L, q, where[0], b, get, end, True) != "fails":
                        held.append((x["seed"], where[0], b))
            continue
        shut.update(L.R[r] for r in range(len(L.R)) if r not in s.G and r not in L.once)
        never.update(p for p in at if p not in s.P and not L.places[p][3] & NEVER)
        if end not in s.G:
            bad.append((x["seed"],) + q.why(s))
        if not miss and not moon:
            continue
        w = Seed(L, at, get(1), get(2), miss | {p for p, v in L.places.items() if moon and v[0] in L.once and p not in L.onceEnd})
        t = w.solve()
        if end not in t.G:
            gone = [(p, L.items[w.at[p]][0]) for p in w.missed if w.at[p] in keys]
            worst.append((x["seed"],) + (w.why(t)[0], gone))
            hurt.update(gone)
    print("%s seeds %d-%d, options %s: %d, not made %d, NOT FINISHABLE %d, only when nothing missable is missed %d" % (
        "classic" if classic else "open", first, first + count - 1, " ".join(opts), n, len(unmade), len(bad), len(worst)))
    for b in unmade[:10] + bad[:10] + worst[:int(os.environ.get("SHOW", 3))]:
        print("  ", str(b)[:1500])
    for k, v in (("regions left shut", shut), ("places of the shuffle never reached", never), ("things the logic names at missable places of a seed that needs them", hurt), ("planted", planted)):
        if v:
            print("   %s:" % k, dict(v.most_common(150)))
    if classic:
        json.dump([[p, i, v] for (p, i), v in put.items()], open(os.environ["MOVED"], "w"))
    if plant:
        print("   planted seeds that didn't fail:", held[:20])
    return bool(bad or held)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
