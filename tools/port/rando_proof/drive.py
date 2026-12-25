"""Drives whole seeds from the end of the prologue to the Shadow Queen by the scripts' own rules, without the game: the
seed's items in their places (dump.cpp, the generator's real code), the rooms' scripts run on one state (interp.py), every
harmless thing taken as soon as it is there, a story step only when nothing harmless is left near, the smallest first.

Where Mario has to jump, fly or swim to is the generator's word (its rules for the place, the ways between regions); what a
door, a lock, a talk or a scene asks and does is the scripts'. When nothing goes on, the report says what is shut and why."""
import collections
import json
import sys

from interp import Machine, Room, State, Work, Unknown, fs_of
from parts import BEHIND, BLOCK, CASE, PARTS, THING
from world import OpenWorld

SUPER = {7: 8, 10: 11}  # (filled from the constants: a second Super Boots is the Ultra Boots...)
PARTNER_PLACES = {1: "Rogueport Center: Goombella", 2: "Petal Meadows Bridge Room: Koops",
                  5: "Boggly Woods Flurrie's House: Flurrie", 4: "Glitzville Minor-League Room: Yoshi",
                  6: "Twilight Town Leftside: Vivian", 3: "Keelhaul Key Grotto Entrance: Bobbery",
                  7: "Rogueport Center: Ms. Mowz"}
CURSE_PLACES = {2: "Hooktail's Castle Prison Entrance: Paper Mode", 3: "Twilight Town Rightside: Tube Mode",
                4: "Rogueport Sewers Black Chest Room: Plane Mode", 5: "Pirate's Grotto Chest Boat: Boat Mode"}


# talks that only trade (their places are the generator's word, as the shops'): nothing in them reaches a door
SKIPPED = {"starmaniac_talk"}


class DriveWorld(OpenWorld):
    """open_world_pc.c with the whole file's state: every chapter's story, Rogueport's stretches, the shared rooms"""

    def __init__(self, game, places):
        OpenWorld.__init__(self, game)
        self.by_name = {n: i for i, n in enumerate(places.names)}
        self.d = None
        self.egg_first = True

    def egg_done(self):
        return self.by_name[PARTNER_PLACES[4]] in self.d.h.got

    def stars(self, st):
        return sum(1 for k, v in dict(st.took).items() if isinstance(k, tuple) and k[0] == "star")

    def chapters_done(self, s):
        return sum(s[c] >= self.done[c] for c in range(1, 9))

    def catch_up(self, s):
        k = self.stretch(s[0])
        return k + 1 < len(self.stretch_start) and self.chapters_done(s) > k

    def at_rest(self, s):
        return s[0] == self.stretch_rest[self.stretch(s[0])]

    def goal_held(self, st):
        o = self.d.options
        if o[2]:
            return self.d.shines(st) >= o[2]
        return self.stars(st) >= (o[1] or 7)

    def track_of(self, room, entered, st, chapter=0):
        s = st.story
        c = self.c
        if s[0] < c["STORY_STG0_19_BLOOPER_BATTLE"]:
            return -1
        for k in range(1, 9):
            a, b = self.interlude[k]
            if self.d.sticky == k and (a < s[k] < b or (s[k] == a and room.startswith("aji_"))):
                return k
        if s[8] == c["STORY_STG8_15_GRODUS"] and entered in ("sekai_yami1", "sekai_yami2", "minnnanokoe"):
            return 8
        if s[7] == self.hunt and room in self.hunt_maps:
            return 7
        if room == "gor_00":
            if s[0] == c["STORY_STG2_44_FINDING_DON_PIANTA"]:
                return 0
            letter = self.d.letter
            return 5 if s[5] > self.start[5] or (self.at_rest(s) and dict(st.took).get(letter, 0)) else 0
        if room == "gor_04":
            return chapter or (6 if entered in ("resha_return", "n_bero") else 3)
        settled = self.at_rest(s) and not self.catch_up(s)
        if room == "tik_07":
            return 7 if settled else 0
        if room in ("tik_00", "tik_05"):
            return 8 if settled and (s[8] > self.start[8] or self.goal_held(st)) else 0
        for p, k in self.maps:
            if room.startswith(p):
                return k
        return self.d.sticky if room.startswith("sys_") else 0

    def here(self, m):
        return self.track_of(m.room.name, m.room.entered, m.st, m.room.vars.get("chapter", 0))

    def story_get(self, m):
        t = self.here(m)
        s = m.st.story
        if t == -1:
            return s[0]
        if t == 0:
            if m.room.name == "gor_00" and s[0] >= self.c["STORY_STG5_58_FAIR_WINDS"]:
                return self.stretch_rest[4]
            return s[0]
        for room, c, step, flag in self.chest:
            if c == t and room == m.room.name and s[t] >= step and not m.flag(("GSWF", flag)):
                return step - 1
        return s[t]

    def story_set(self, m, v):
        t = self.here(m)
        s = m.st.story
        c = self.c
        if t == -1:
            s[0] = v
            return
        if t == 7 and s[7] == self.hunt and m.room.name in self.hunt_maps and not self.start[7] <= v < self.start[8]:
            t = next((k for p, k in self.maps if m.room.name.startswith(p)), 0)
        if t == 0:
            if c["STORY_STG1_32_PUNI_ENCOUNTER_2"] <= v < c["STORY_STG1_END_TO_STAGE_2"]:
                s[0] = c["STORY_STG1_END_TO_STAGE_2"]
                return
            if m.room.name == "gor_00" and s[0] >= c["STORY_STG5_58_FAIR_WINDS"]:
                return
            if v > self.stretch_rest[self.stretch(s[0])] and v > s[0]:
                return
            s[0] = v
            return
        if t == 4 and s[4] < c["STORY_STG4_13_VIVIAN_JOINS"] and v in (
                c["STORY_STG4_13_03_BREAKING_THE_FLOOR"], c["STORY_STG4_13_04_THE_LETTER_P"]):
            return
        for room, ch, step, flag in self.chest:
            if ch == t and room == m.room.name and v == step and s[t] > v:
                return
        s[t] = v

    def lecture(self, m, partner):
        if not isinstance(partner, int):
            return False
        m.notes.append(("place", self.by_name[PARTNER_PLACES[partner]]))
        return True

    def call(self, m, f, n, a, lw, line):
        if n == "portEvtOpenRoomChapter":
            m.room.vars["chapter"] = m.val(f, a[0], lw, line)
        elif n == "portEvtOpenTripReady":
            t = m.val(f, a[0], lw, line)
            ok = 1
            if isinstance(t, int) and 0 <= t <= 2 and (t != 1 or m.st.story[6] == self.start[6]):
                ok = int(self.d.trip_ok(t))
                m.notes.append(("asks trip", t, ok))
            m.put(f, a[1], ok, lw, line)
        elif n == "portEvtOpenChest":
            curse = m.val(f, a[0], lw, line)
            m.notes.append(("place", self.by_name[CURSE_PLACES[curse]]))
            m.put(f, a[1], 0, lw, line)
        else:
            return OpenWorld.call(self, m, f, n, a, lw, line)
        return True


class Logic:
    """the generator's rules for a seed (dump.cpp): the ways between regions and what each place asks"""

    def __init__(self, d, dump):
        self.edges = [(a, b, self.compile(r)) for a, b, r in d["edges"]]
        self.places = {int(k): (v[0], self.compile(v[1]), v[2], v[3]) for k, v in d["places"].items()}
        self.trips = d["trips"]
        self.raw = {int(k): v[1] for k, v in d["places"].items()}
        self.raw_edges = d["edges"]

    def compile(self, r):
        k = r[0]
        if k == "yes":
            return lambda s: True
        if k == "has":
            n, c = r[1], r[2]
            return lambda s: s.have.get(n, 0) >= c
        if k == "place":
            p = r[1]
            return lambda s: p in s.got
        if k == "region":
            q = r[1]
            return lambda s: q in s.open
        if k == "goal":
            return lambda s: s.goal()
        kids, n = [self.compile(x) for x in r[2:]], r[1]
        if n == len(kids):
            return lambda s: all(x(s) for x in kids)
        if n == 1:
            return lambda s: any(x(s) for x in kids)
        return lambda s: sum(bool(x(s)) for x in kids) >= n


class Holding:
    """what the generator's rules look at: items by its names, places got, regions open"""

    def __init__(self, drive):
        self.d = drive
        self.have, self.got, self.open = collections.Counter(), set(), set()
        self.trips = set()

    def copy(self):
        h = Holding(self.d)
        h.have, h.got, h.open, h.trips = self.have.copy(), set(self.got), set(self.open), set(self.trips)
        return h

    def goal(self):
        o = self.d.options
        return self.have["Shine Sprite"] >= o[2] if o[2] else self.have["stars"] >= (o[1] or 7)

    def take(self, p):
        self.got.add(p)
        item = self.d.at.get(p, 0)
        name = self.d.items.get(item, ("?", 0, 0, 0))
        self.have[name[0]] += 1
        if name[3]:
            self.have["stars"] += 1

    def ways(self, L, trips=True):
        self.open.add(0)
        go = True
        while go:
            go = False
            for a, b, r in L.edges:
                if a in self.open and b not in self.open and r(self):
                    k = next((i for i, t in enumerate(L.trips) if t["entry"] == b), None)
                    if k is not None and k not in self.trips:
                        if not trips or not self.trip(L, k):
                            continue
                    self.open.add(b)
                    go = True

    def trip(self, L, k):
        """as the generator: whether trip k can be finished from here with what lies on the way"""
        t = L.trips[k]
        s = self.copy()
        s.open.add(t["entry"])
        inside = set(t["inside"])
        go = True
        while go:
            go = False
            for a, b, r in L.edges:
                if a in s.open and a in inside and r(s):
                    if b == t["exitRegion"]:
                        return True
                    if b in inside and b not in s.open:
                        s.open.add(b)
                        go = True
            for p, (reg, rule, _, _) in L.places.items():
                if reg in inside and p not in s.got and reg in s.open and rule(s):
                    s.take(p)
                    go = True
        return t["exitPlace"] in s.got

    def place_open(self, L, p):
        q = L.places.get(p)
        return q is None or (q[0] in self.open and q[1](self))


class Drive:
    def __init__(self, game, places, slices, dump):
        self.g, self.P, self.dump = game, places, dump
        fixed = next(x for x in game.shared if x.path.endswith("open_world_pc.c")).tables.get("kKeyPlaces")
        if fixed:
            from fixed import FixedWorld
            self.w = FixedWorld(game, places)
        else:
            self.w = DriveWorld(game, places)
        self.w.d = self
        self.m = Machine(game, self.w, places.at, slices)
        self.m.real = True
        slices.soft = set()
        self.options = dump["options"]
        self.items = {int(k): v for k, v in dump["items"].items()}
        self.regions = dump["regions"]
        self.letter = game.consts["ITEM_OLD_LETTER"]
        c = game.consts
        self.second = {c["ITEM_SUPER_BOOTS"]: c["ITEM_ULTRA_BOOTS"], c["ITEM_SUPER_HAMMER"]: c["ITEM_ULTRA_HAMMER"]}
        self.logic0, self.snaps, self.loose = None, [], False
        self.room_regions = collections.defaultdict(collections.Counter)
        self.log = None

    def load(self, seed):
        self.seed = seed
        if "logic" in seed:
            L = Logic(seed["logic"], self.dump)
            if self.logic0 is None:
                self.logic0 = L
                self.map_rooms(L)
        else:
            L = self.logic0
        self.L = L
        self.at = {p: v[2] for p, v in L.places.items()}
        for p, item, _ in seed["at"]:
            self.at[p] = item

    def walked_room(self, p):
        paths = {w for w, _ in self.P.where.get(p, ())}
        return sorted(r for r in self.walked if self.g.inits[r][0].path in paths)

    def map_rooms(self, L):
        by_prefix = collections.defaultdict(collections.Counter)
        inits = collections.defaultdict(list)
        for r, (f, _) in self.g.inits.items():
            inits[f.path].append(r)
        for p, ws in self.P.where.items():
            if p in L.places:
                for path, _ in ws:
                    for r in inits.get(path, ()):
                        self.room_regions[r][L.places[p][0]] += 1
                        by_prefix[r[:3]][L.places[p][0]] += 1
        for r in self.g.inits:
            if r not in self.room_regions and by_prefix[r[:3]]:
                self.room_regions[r][by_prefix[r[:3]].most_common(1)[0][0]] += 1

    def trip_ok(self, k):
        return k >= len(self.L.trips) or k in self.h.trips or self.h.trip(self.L, k)

    def facts(self):
        """what the rules around the scripts look at beside the state itself: a run made under the same is not made again"""
        if self.facts_at != self.version:
            self.facts_at = self.version
            took = dict(self.st.took) if self.st else {}
            self.facts_now = (self.h.goal(), took.get(self.letter, 0) > 0, self.w.egg_done(), tuple(self.trip_ok(k) for k in range(3)))
        return self.facts_now

    def shines(self, st):
        return self.h.have["Shine Sprite"]

    # --- one state's moves ---
    def enter(self, st, name, bero, depth=0):
        """[(state, room, notes)] of coming into a room"""
        if name == "sys_01":
            to = CARDS.get(bero)
            return self.enter(st, to[0], to[1], depth + 1) if to else []
        k = self.sticky
        if name[:4] in ("aji_", "kpa_") and 1 <= k < 7 and self.w.interlude[k][0] <= st.story[k] < self.w.interlude[k][1]:
            # Peach's and Bowser's scenes after a chapter's boss: nothing in them hangs on the seed, and the last one writes
            # the chapter's end before Mario can move (the interlude's window)
            s = list(st.story)
            s[k] = self.w.interlude[k][1]
            return self.enter(with_story(st, s), AFTER[k], "", depth + 1)
        f, init = self.g.inits.get(name, (None, None))
        if f is None:
            self.missing[name] += 1
            return []
        room = Room(name, bero)
        t = self.w.track_of(name, bero, st)
        if t > 0:
            self.sticky_next = t
            for r, c, flag in self.w.way_in:
                if r == name and c == t:
                    st = with_flag(st, ("GSWF", flag))
        elif t == 0:
            s = list(st.story)
            k = self.w.stretch(s[0])
            if s[0] == self.w.stretch_rest[k] and self.w.catch_up(s):
                s[0] = self.w.stretch_start[k + 1]
                st = with_story(st, s)
        st = self.w.on_enter(name, bero, st, t)
        was, out = self.sticky, []
        if t > 0:
            self.sticky = t
        for o in self.m.outcomes(f, init, st, room, tag=("in", self.sticky, self.facts())):
            if o.goto:
                if depth < 40:
                    for s2, r2, notes in self.enter(o.state, *o.goto, depth + 1):
                        out.append((s2, r2, o.notes + (("goes", *o.goto),) + notes))
            else:
                out.append((o.state, o.room, o.notes + (("chapter", self.sticky),)))
        self.sticky = was
        return out

    def can(self, b, room, words=None):
        """whether Mario can work a thing: where he came in, and the move or partner it answers to"""
        if room.entered not in PARTS.get(room.name, {}).get(b.name, (room.entered,)):
            return False
        if room.vars.get(("away", b.name)):
            return False
        n = BEHIND.get((room.name, b.name))
        if n and words is not None and not words.get(("GSWF", self.g.consts[n]), 0):
            return False
        ask = THING.get(b.kind)
        if b.kind == "object" and b.extra:
            ask = THING.get(b.extra[0]) or next((v for k, v in BLOCK.items() if b.extra[1].startswith(k)), None)
        elif b.extra and b.extra[0] == "case":
            ask = CASE.get(b.extra[1])
        return ask is None or self.h.have[ask[0]] >= ask[1]

    def moves(self, st, room):
        """[(what, state, room, notes)]: each thing Mario can do here, by the scripts"""
        m = self.m
        m.room = room
        es = m.entries() if room.table else []
        out = []

        def add(what, outs):
            for o in outs:
                if o.goto:
                    if o.goto[0] in self.shut_rooms:
                        continue
                    for s2, r2, notes in self.enter(o.state, *o.goto):
                        out.append((what, s2, r2, o.notes + (("goes", *o.goto),) + notes))
                else:
                    out.append((what, o.state, o.room, o.notes))
        for d in sorted(room.doors):
            e = es[d] if d < len(es) else None
            if not e or not isinstance(e[4], tuple) and not isinstance(e[5], tuple):
                continue
            if room.entered not in PARTS.get(room.name, {}).get(e[1][1], (room.entered,)):
                continue
            if not isinstance(e[4], tuple):  # a pipe pair in one room: only the other end's own script runs
                end = next((x for x in es if x and x[1][1] == e[5][1]), None)
                if end:
                    def there(m, to=e[5][1]):
                        m.room.entered = to
                    s2 = end[2] if isinstance(end[2], str) and m.sl.matters(end[0], end[2]) else None
                    if s2 or room.name in PARTS:
                        add(("door", e[1][1], room.name), m.outcomes(end[0], s2, st, room, None, there, ("pipe", d, self.sticky, self.facts())))
                continue
            to = (e[4][1], e[5][1] if isinstance(e[5], tuple) else "")

            def after(m, to=to):
                if not m.test("INT_EQUAL", (m.lw0 or {}).get(("LW", 0), 0), 1):
                    m.goto = to
            script = e[3] if isinstance(e[3], str) and m.sl.matters(e[0], e[3]) else None
            add(("door", e[1][1], to[0]), m.outcomes(e[0], script, st, room, {("LW", 1): d}, after, ("door", d, self.sticky, self.facts())))
        for n, p in self.w.late(st, room):
            if p not in self.h.got:
                out.append((("comes to Mario", n), st, room, (("place", p),)))
        for b in room.things:
            if b.kind in ("save", "shop") or any(x in str(b.script) for x in SKIPPED) or (b.item is not None and b.item in self.h.got and not b.script):
                continue
            if not self.can(b, room, dict(st.words)):
                continue
            add((b.kind, b.name, b.line), self.do(b, st, room))
        return out

    def do(self, b, st, room):
        m = self.m
        f = fs_of(self.g, b.path)

        def named(x):
            p, n = x.split("::")
            m.run(fs_of(self.g, p), n, {})
        if b.kind == "item":
            def go(m):
                m.room.things.remove(b)
                m.take(b)
        elif b.kind == "lock":
            def go(m):
                if b.script[0]:
                    named(b.script[0])
                if m.cancel or not b.extra:
                    return
                k = b.extra[m.choose(len(b.extra))]
                m.need(k)
                m.st.used[k] = m.st.used.get(k, 0) + 1
                m.notes.append(("uses", k))
                if b.flag:
                    m.set_flag(b.flag)
                m.room.things.remove(b)
                if b.script[1]:
                    named(b.script[1])
        elif b.kind == "object":
            def go(m):
                if b.item is not None:
                    m.give(b.item, f, b.line)
                m.room.things.remove(b)
                if b.flag:
                    m.set_flag(b.flag)
                for x in b.script:
                    named(x)
                if b.flag is None:
                    m.thing(b)
        else:
            m.me, m.top = b.name, b
            gone = None
            if "cloud_ent" in b.kind or "iwamove" in b.kind:  # blown or pushed away: not there any more in this visit
                def gone(m):
                    if b in m.room.things:
                        m.room.things.remove(b)
            return m.outcomes(f, b.script, st, room, None, gone, ("on", b.name, self.sticky, self.facts()))
        return m.outcomes(f, None, st, room, None, go, (b, self.sticky, self.facts()))

    # --- the drive ---
    def run(self, seed, start=None, say=False, limit=3000):
        self.load(seed)
        self.h = Holding(self)
        self.sticky, self.version, self.facts_at, self.st = 0, 0, -1, None
        self.missing = collections.Counter()
        self.shut_rooms = {r for r in self.g.inits if r.startswith("jon_")}  # (the Pit: its floors are the generator's word)
        self.trace, self.refused, self.walked, self.shut = [], {}, set(), {}
        self.st, self.room, self.sticky, notes = start(self)
        self.collect(notes)
        self.seen, self.turns, self.worn = {self.st}, collections.Counter(), collections.Counter()
        self.vals = set()
        self.via, self.uncounted = {}, collections.Counter()
        self.steps = 0
        return self.go(limit, say)

    def keep(self):
        """where the drive stands, to go on from later"""
        return (self.st, self.room, self.sticky, self.h.have.copy(), set(self.h.got), set(self.h.open), set(self.h.trips),
                list(self.trace), set(self.seen))

    def back(self, seed, k):
        self.load(seed)
        self.h, self.version, self.facts_at, self.missing = Holding(self), 0, -1, collections.Counter()
        self.shut_rooms = {r for r in self.g.inits if r.startswith("jon_")}
        self.refused, self.walked, self.shut, self.via = {}, set(), {}, {}
        self.worn = collections.Counter()
        self.turns, self.uncounted, self.steps = collections.Counter(), collections.Counter(), 0
        (self.st, self.room, self.sticky, self.h.have, self.h.got, self.h.open, self.h.trips, self.trace, self.seen) = k
        self.vals = {v for s in self.seen for v in s.words}

    def go(self, limit, say=False):
        while self.steps < limit:
            self.steps += 1
            if say:
                print(self.steps, self.st.story, self.room.name, len(self.h.got), len(self.walked), str(self.trace[-1:])[:200], flush=True)
            self.vals.update(self.st.words)
            if self.done():
                return "goal"
            if say:
                self.snaps.append(self.keep())
            # what is known to shut something (LATER) only once nothing else goes on anywhere
            if not any(self.pass_over(True, cap) or self.pass_over(False, cap) or self.wide(cap) for cap in (5000, 10 ** 9)):
                # the scripts give a place the generator's logic doesn't count on yet (it asks more than they do): taken only now
                self.loose = True
                on = self.pass_over(False, 10 ** 9) or self.wide(10 ** 9)
                self.loose = False
                if not on:
                    return "stuck"
                self.trace.append(("past the logic", self.room.name))
        return "limit"

    def done(self):
        return self.st.story[8] >= self.g.consts["STORY_STG8_16_SHADOW_QUEEN"]

    def allowed(self, notes):
        """the generator's word on the places a move gives"""
        for n in notes:
            if n[0] == "place" and isinstance(n[1], int) and n[1] not in self.h.got and not self.h.place_open(self.L, n[1]):
                self.refused[n[1]] = self.refused.get(n[1], 0) + 1
                if not self.loose:
                    return False
        return True

    def region_open(self, name):
        rs = self.room_regions.get(name)
        return not rs or any(r in self.h.open for r in rs)

    @staticmethod
    def leads(what, r2, notes):
        """the room behind a door; where a scene there takes Mario on to (Hooktail beaten: Petalburg) is no way of his"""
        return next((n[1] for n in notes if n[0] == "goes"), r2.name) if what[0] == "door" else r2.name

    def way_open(self, a, b, door):
        """whether Mario can cross from room a to room b: b's part of the world open, and for a door that leaves a's part,
        a way between the two the generator counts and opens (a pipe room's far pipe isn't reached because its other end is)"""
        if not self.region_open(b):
            return False
        ra, rb = self.room_regions.get(a), self.room_regions.get(b)
        if not door or not ra or not rb or set(ra) & set(rb) or any(self.regions[r].startswith("Rogueport") for r in rb):
            return True
        town = any(self.regions[r].startswith("Rogueport") for r in ra)  # (the sewers' rooms aren't cut the way its regions are)
        for x, y, rule in self.L.edges:
            if (x in ra or town and self.regions[x].startswith("Rogueport") and x in self.h.open) and y in rb and rule(self.h) \
                    or x in rb and y in ra:
                return True
        self.uncounted[(a, b)] += 1
        return False

    def collect(self, notes):
        """what the places a move took hold"""
        got = [n[1] for n in notes if n[0] == "place" and isinstance(n[1], int) and n[1] not in self.h.got]
        for p in dict.fromkeys(got):
            self.gain(p)
        return got

    def gain(self, p):
        self.h.take(p)
        self.version += 1
        name, item, partner, star = self.items.get(self.at.get(p, 0), ("?", 0, 0, 0))
        took = dict(self.st.took)
        if star:
            took[("star", self.at[p])] = took[item] = 1
        elif partner:
            took[("partner", partner)] = 1
        elif item:
            item = self.w.alias(item)
            if item in self.second and took.get(item):
                item = self.second[item]
            took[item] = took.get(item, 0) + 1
        s = self.st
        self.st = State(s.story, s.words, sorted(took.items(), key=repr), s.used, s.taken, s.party, s.away)
        self.trace.append(("got", self.P.names[p], name))

    def counts(self, st):
        """whether all a move changes is a count that goes on for ever (Whacka's bumps): 40 values of a word, or 40 turns to one with nothing new since, are enough"""
        if st.story != self.st.story or st.used != self.st.used or st.away != self.st.away or st.taken != self.st.taken:
            return False
        a, b = dict(self.st.words), dict(st.words)
        ks = {k for k in a.keys() | b.keys() if a.get(k, 0) != b.get(k, 0)}
        if all(self.turns[k] >= 40 or self.worn[(k, b.get(k, 0))] >= 40 for k in ks):
            return True
        new = [(k, b.get(k, 0)) for k in ks if (k, b.get(k, 0)) not in self.turns and self.turns[k] < 40]
        if new:
            self.worn.clear()  # (something never seen: a league's match booked and fought twenty times over is no circle)
        for v in new:
            self.turns[v] = 1
            self.turns[v[0]] += 1
        for k in ks:
            self.worn[(k, b.get(k, 0))] += 1
        return False

    def news(self, room):
        """whether a room as it now stands shows anything not seen on this walk: a door open, a thing there or gone, a
        switch set. (Without this a room with ten talks is walked in every order of them.)"""
        now = {(room.name, "in", self.sticky, room.entered if room.name in PARTS else 0)} | {(room.name, "door", d) for d in room.doors}
        for k, v in room.vars.items():
            many = self.many.setdefault((room.name, k), set())  # (a counter that only runs on: 100 values of it are enough)
            if repr(v) in many or len(many) < 100:
                many.add(repr(v))
                now.add((room.name, "var", k, repr(v)))
        here = {(b.kind, b.name, b.line, b.script) for b in room.things}
        all_here = self.things.setdefault(room.name, set())
        now |= {(room.name, "thing", x) for x in here} | {(room.name, "gone", x) for x in all_here - here}
        all_here |= here
        new = not now <= self.shown
        self.shown |= now
        return new

    def pass_over(self, local, cap):
        """walks every room it can from here, taking what is harmless; then one step that isn't. False: nothing goes on"""
        while True:
            before = len(self.h.open)
            self.h.ways(self.L)
            for p, (reg, rule, _, tags) in self.L.places.items():
                # places no script line gives (shops, cooking...): the generator's word
                if p not in self.h.got and p not in self.P.where and reg in self.h.open and rule(self.h):
                    self.gain(p)
                    before = -1
            if len(self.h.open) == before:
                break
        home = self.w.track_of(self.room.name, self.room.entered, self.st, self.room.vars.get("chapter", 0))
        self.shown, self.things, self.many, here = set(), {}, {}, {self.st}
        self.news(self.room)
        queue = collections.deque([(self.room, self.sticky)])
        here_sticky = self.sticky
        steps, moved, novel = [], False, False
        known = self.known = getattr(self, "known", set()) | {v[0] for v in self.vals}
        self.walked = set()
        self.shut = {}
        while queue:
            room, sticky = queue.popleft()
            self.walked.add(room.name)
            again = True
            while again:
                again = False
                self.sticky = sticky
                for what, st, r2, notes in self.moves(self.st, room):
                    if what[0] == "door" or r2.name != room.name:
                        self.via.setdefault(r2.name, (room.name, what, st.story))
                        if not self.way_open(room.name, self.leads(what, r2, notes), what[0] == "door"):
                            self.shut[r2.name] = what
                            continue
                        if local and self.w.track_of(r2.name, r2.entered, st, r2.vars.get("chapter", 0)) != home:
                            continue
                    if not self.allowed(notes):
                        continue
                    new = [n for n in notes if n[0] == "place" and isinstance(n[1], int) and n[1] not in self.h.got]
                    if not new and dict(st.words).get(WINS, 0) < dict(self.st.words).get(WINS, 0):
                        continue  # (a match lost only has to be fought again)
                    chapter = next((n[1] for n in reversed(notes) if n[0] == "chapter"), sticky)
                    if st == self.st and not new:
                        if self.news(r2):
                            queue.append((r2, chapter))
                        continue
                    if st != self.st and not new and st in here and not self.news(r2):
                        continue
                    if st.story != self.st.story or st.used != self.st.used or st.away != self.st.away:
                        steps.append((self.cost(st), len(steps), what, st, r2, notes, chapter, room.name))
                        continue
                    if not new and self.counts(st):
                        continue
                    moved = moved or bool(new) or st not in self.seen
                    keys = {w[0] for w in st.words}
                    novel = novel or bool(new) or not keys <= known
                    known |= keys
                    self.st = st
                    self.collect(notes)
                    self.seen.add(self.st)
                    here.add(self.st)
                    if what[0] == "door" or r2.name != room.name:
                        if self.news(r2):
                            queue.append((r2, chapter))
                    else:
                        room = r2
                        self.news(r2)
                    again = True
                    break
        self.sticky = here_sticky
        self.last = (novel, len(steps), len(self.walked))
        if novel:
            return True
        steps = [s for s in steps if s[3] not in self.seen and s[0] < cap]
        if not steps:
            return moved
        # (only flags set one way and the other since: the train's rides there and back would go on for hours)
        _, _, what, st, r2, notes, chapter, where = min(steps, key=lambda s: s[:2])
        self.trace.append(("step", where, what, tuple((i, a, b) for i, (a, b) in enumerate(zip(self.st.story, st.story)) if a != b),
                           [n for n in notes if n[0] in ("uses", "goes")]))
        for i, t in enumerate(self.L.trips):
            if any(r in t["inside"] for r in self.room_regions.get(r2.name, ())):
                self.h.trips.add(i)
        self.st, self.room, self.sticky = st, r2, chapter
        self.collect(notes)
        self.seen.add(self.st)
        return True

    def wide(self, cap, limit=20000):
        """nothing went on from this very state: every state around it, back through ones seen before (a match booked shuts
        the locker room until it's fought), to the nearest move that brings something new"""
        start = (self.st, self.room, self.sticky)
        queue, best, n = collections.deque([start]), None, 0
        shown = {}

        def fresh(st, room):
            self.shown, self.things, self.many = shown.setdefault(st, (set(), {}, {}))
            return self.news(room)
        fresh(self.st, self.room)
        while queue and n < limit:
            st0, room, sticky = queue.popleft()
            n += 1
            self.st, self.sticky = st0, sticky
            for what, st, r2, notes in self.moves(st0, room):
                if (what[0] == "door" or r2.name != room.name) and not self.way_open(room.name, self.leads(what, r2, notes), what[0] == "door"):
                    continue
                if not self.allowed(notes):
                    continue
                chapter = next((x[1] for x in reversed(notes) if x[0] == "chapter"), sticky)
                new = any(x[0] == "place" and isinstance(x[1], int) and x[1] not in self.h.got for x in notes)
                if (st.story != st0.story or st.used != st0.used or st.away != st0.away) and st in self.seen and not new:
                    continue
                if new or st not in self.seen and (st.story != st0.story or st.used != st0.used or not set(st.words) <= self.vals):
                    c = self.cost(st) if st.story != st0.story else 0
                    if c >= cap:
                        continue
                    if best is None or c < best[0]:
                        best = (c, what, st, r2, notes, chapter, room.name, st0)
                    if c < 100:
                        queue.clear()
                        break
                    continue
                self.sticky = chapter
                if fresh(st, r2):
                    queue.append((st, r2, chapter))
                self.sticky = sticky
        self.st, self.room, self.sticky = start
        if best is None:
            return False
        c, what, st, r2, notes, chapter, where, st0 = best
        self.trace.append(("step", where, what, tuple((i, a, b) for i, (a, b) in enumerate(zip(st0.story, st.story)) if a != b), "wide"))
        self.st, self.room, self.sticky = st, r2, chapter
        self.collect(notes)
        self.seen.add(self.st)
        return True

    def cost(self, st):
        """the order of steps: the story's smallest one forward first; back, last"""
        c = 0
        for a, b in zip(self.st.story, st.story):
            if b > a:
                c += b - a
            elif b < a:
                c += 1000 + a - b
        for k, v, below in LATER:
            if self.st.story[k] < below and st.story[k] >= v:
                c += 5000
        return c


# where Mario takes over again after a chapter's intermission
AFTER = {1: "nok_01", 2: "mri_00", 3: "tou_01", 4: "usu_00", 5: "gor_00", 6: "gor_04"}
# steps known to shut something when taken early (the ways to get stuck known so far, and Skull Rock): (chapter, the story it goes to, from
# below). The drive to the end takes them last; the early ones (step B) take them first.
LATER = [(1, 34, 32), (1, 42, 41), (1, 47, 46), (1, 54, 53), (2, 88, 86), (3, 142, 141), (3, 147, 146), (3, 155, 154), (4, 185, 184), (4, 188, 187),
         (4, 199, 198), (5, 242, 241), (5, 245, 241), (5, 247, 241), (5, 248, 241), (6, 315, 314), (6, 320, 319), (7, 354, 354), (7, 363, 362), (7, 368, 367)]
WINS = ("W", "wins")
CARDS = {"stg_1": ("hei_00", "dokan_2"), "stg_2": ("win_06", "dokan1"), "stg_3": ("tou_20", ""),
         "stg_4": ("usu_00", "dokan_1"), "stg_5": ("muj_20", ""), "stg_6": ("rsh_02_a", ""), "stg_7": ("bom_00", "dokan"),
         "stg_8": ("las_00", "w_bero"), "prologue": ("gor_10", "")}


def with_flag(st, k):
    w = dict(st.words)
    w[k] = 1
    return State(st.story, sorted(w.items()), st.took, st.used, st.taken, st.party, st.away)


def with_story(st, s):
    return State(s, st.words, st.took, st.used, st.taken, st.party, st.away)


def from_start(d):
    """the game's own beginning: the prologue is played too"""
    outs = d.enter(State([0] + d.w.start[1:9]), "gor_10", "")
    st, room, notes = outs[0]
    return st, room, 0, notes


def text(r, d):
    """a rule of the generator in words"""
    k = r[0]
    if k == "yes":
        return "-"
    if k == "has":
        return r[1] + (f" x{r[2]}" if r[2] > 1 else "")
    if k == "place":
        return f"<{d.P.names[r[1]]}>"
    if k == "region":
        return f"({d.regions[r[1]]})"
    if k == "goal":
        return "GOAL"
    kids = [t for t in (text(x, d) for x in r[2:]) if t != "-"]
    if r[1] == len(r) - 2:
        return " & ".join(kids) or "-"
    if len(kids) < len(r) - 2:
        return "-"
    return ("(" if r[1] == 1 else f"({r[1]} of ") + " | ".join(kids) + ")"


def report(d):
    """where a drive ended: what the generator says can be had next and isn't, what is held, the ways shut"""
    out = [f"seed {d.seed['seed']}: stopped at story {d.st.story} in {d.room.name} after {d.steps} steps, {len(d.h.got)} places"]
    out.append("regions open: " + ", ".join(d.regions[r] for r in sorted(d.h.open)))
    out.append("held: " + ", ".join(f"{n}{' x%d' % c if c > 1 else ''}" for n, c in sorted(d.h.have.items())))
    want = [p for p in sorted(d.L.places) if p not in d.h.got and d.h.place_open(d.L, p) and p in d.P.where]
    for p in want[:60]:
        out.append(f"  open by the generator, not got: {d.P.names[p]} [{d.regions[d.L.places[p][0]]}] at {d.P.where[p][0]} asks {text(d.L.raw[p], d)[:200]}; its room walked: {d.walked_room(p)}")
    for a, b, r in d.L.raw_edges:
        if a in d.h.open and b not in d.h.open:
            out.append(f"  way shut: {d.regions[a]} -> {d.regions[b]} asks {text(r, d)[:260]}")
    out.append(f"rooms not entered, their region shut: {d.shut}")
    out.append(f"doors the generator counts no way through: {sorted(d.uncounted)}")
    return "\n".join(out)
